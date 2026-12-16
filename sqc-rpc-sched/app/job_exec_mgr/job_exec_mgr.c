#include "sqc_apis.h"
#include "sqc_thread_internal.h"
#include "sqc_rpc_sched_conf.h"
#include "qc_invoker.h"

#include "job_exec_mgr.h"
#include "job_exec_mgr_job_runner.h"

#define JOB_EXEC_MGR_THREAD_INTERVAL (100LL * 1000LL * 1000LL)
#define JOB_EXEC_MGR_WORKER_NAME_FMT "job_exec_wkr%03u"  // pthread name is max 15 chars

// Preemption request state of a worker's job
typedef enum {
  JOB_EXEC_MGR_PREEMPT_NONE,       // not requested
  JOB_EXEC_MGR_PREEMPT_REQUESTED,  // requested; seen at the next polling wait
  JOB_EXEC_MGR_PREEMPT_ACCEPTED,   // seen by the worker; not requested again
} job_exec_mgr_preempt_state_t;

// A worker thread; runs one job at a time
struct job_exec_mgr_worker {
  struct sqc_thread_record thd;  // first member (sqc_thread_create_with_size)
  sqc_cond_t cnd;                // job handoff / polling wait
  dbmgr_job_info_t ji_ptr;       // NULL = idle
  job_exec_mgr_preempt_state_t preempt;  // reset when the job ends
};

// Worker threads and their slots
typedef struct job_exec_mgr_worker_pool {
  sqc_mutex_t mtx;      // guards everything below
  sqc_cond_t slot_cnd;  // slot freed / stopping
  job_exec_mgr_worker_t **workers;
  uint32_t max_parallel;
  uint32_t running;
  bool preempt_enabled;  // whether high priority jobs may preempt low priority jobs
  bool stopping;
  // Preempted jobs handed back to job_sched (FIFO ring of max_parallel)
  dbmgr_job_info_t *preempted;
  uint32_t preempted_head;
  uint32_t preempted_count;
} job_exec_mgr_worker_pool_t;

static job_exec_mgr_worker_pool_t s_worker_pool;

typedef struct job_exec_mgr_thread_record {
  struct sqc_thread_record thd_;

  sqc_chrono_t interval_;

  sqc_rwlock_t rwlck_;

  volatile bool do_loop_;
  volatile bool is_started_;
  volatile shutdown_grace_level_t shutdown_level_;
} job_exec_mgr_thread_record;
typedef job_exec_mgr_thread_record *job_exec_mgr_thread_t;

static job_exec_mgr_thread_t s_mthd = NULL;
static bool s_mod_inited = false;

/* Whether the worker pool is stopping */
static inline bool
s_job_exec_mgr_worker_pool_is_stopping(void) {
  bool stopping;

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    stopping = s_worker_pool.stopping;
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return stopping;
}

/* Wait for the polling interval on the worker; ends early on stopping or a preemption request */
static job_exec_mgr_wait_result_t
s_job_exec_mgr_wait_interval(job_exec_mgr_worker_t *worker, uint32_t interval_msec) {
  sqc_chrono_t deadline = sqc_chrono_now() + (sqc_chrono_t)interval_msec * 1000LL * 1000LL;
  job_exec_mgr_wait_result_t rc = JOB_EXEC_MGR_WAIT_ELAPSED;

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    while (s_worker_pool.stopping == false && worker->preempt != JOB_EXEC_MGR_PREEMPT_REQUESTED) {
      sqc_chrono_t rest = deadline - sqc_chrono_now();

      if (rest <= 0) {
        break;
      }

      (void)sqc_cond_wait(&worker->cnd, &s_worker_pool.mtx, rest);
    }

    if (s_worker_pool.stopping == true) {
      rc = JOB_EXEC_MGR_WAIT_STOPPING;
    } else if (worker->preempt == JOB_EXEC_MGR_PREEMPT_REQUESTED) {
      worker->preempt = JOB_EXEC_MGR_PREEMPT_ACCEPTED;
      rc = JOB_EXEC_MGR_WAIT_PREEMPTED;
    }
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return rc;
}

/* Hand a preempted job back to job_sched; call with mtx held */
static void
s_job_exec_mgr_push_preempted(dbmgr_job_info_t ji_ptr) {
  uint32_t tail;

  // Never full: only running jobs are preempted, and job_sched takes them before starting a job
  if (s_worker_pool.preempted_count >= s_worker_pool.max_parallel) {
    sqc_msg_error("Preempted job list is full; the job is restored at the next start\n");
    return;
  }

  tail = (s_worker_pool.preempted_head + s_worker_pool.preempted_count) % s_worker_pool.max_parallel;
  s_worker_pool.preempted[tail] = ji_ptr;
  s_worker_pool.preempted_count++;
}

/* Worker thread: run handed jobs until stopping */
static sqc_result_t
s_job_exec_mgr_worker_main(const sqc_thread_t *tptr, void *arg) {
  job_exec_mgr_worker_t *worker = (job_exec_mgr_worker_t *)*tptr;
  dbmgr_job_info_t ji_ptr;
  bool preempted;

  (void)arg;

  while (true) {
    (void)sqc_mutex_lock(&s_worker_pool.mtx);
    {
      while (worker->ji_ptr == NULL && s_worker_pool.stopping == false) {
        (void)sqc_cond_wait(&worker->cnd, &s_worker_pool.mtx, -1LL);
      }
      ji_ptr = worker->ji_ptr;
    }
    (void)sqc_mutex_unlock(&s_worker_pool.mtx);

    if (ji_ptr == NULL) {
      break;
    }

    preempted = false;

    // Not started if stopping; the job stays queued in the DB and is restored at the next start
    if (s_job_exec_mgr_worker_pool_is_stopping() == false) {
      // Errors are logged and recorded as the job status inside
      (void)job_exec_mgr_job_runner_run(ji_ptr, s_job_exec_mgr_wait_interval, worker, &preempted);
    }

    // Hand back and free the slot together so that job_sched sees the job before a new one starts
    (void)sqc_mutex_lock(&s_worker_pool.mtx);
    {
      if (preempted == true) {
        s_job_exec_mgr_push_preempted(ji_ptr);
      }
      s_worker_pool.running--;
      worker->ji_ptr = NULL;
      worker->preempt = JOB_EXEC_MGR_PREEMPT_NONE;
      (void)sqc_cond_notify(&s_worker_pool.slot_cnd, true);
    }
    (void)sqc_mutex_unlock(&s_worker_pool.mtx);
  }

  return SQC_RESULT_OK;
}

/* Free the resources of a worker thread */
static void
s_job_exec_mgr_worker_freeup(const sqc_thread_t *tptr, void *arg) {
  job_exec_mgr_worker_t *worker = (job_exec_mgr_worker_t *)*tptr;

  (void)arg;

  if (worker != NULL && worker->cnd != NULL) {
    sqc_cond_destroy(&worker->cnd);
  }
}

/* Wake all threads waiting in job_exec_mgr; call with mtx held */
static void
s_job_exec_mgr_worker_pool_notify_all(void) {
  for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
    if (s_worker_pool.workers[i] != NULL) {
      (void)sqc_cond_notify(&s_worker_pool.workers[i]->cnd, true);
    }
  }

  (void)sqc_cond_notify(&s_worker_pool.slot_cnd, true);
}

/* Start stopping; no new job is accepted and the polling waits are interrupted */
static void
s_job_exec_mgr_worker_pool_request_stop(void) {
  if (s_worker_pool.workers == NULL) {
    return;
  }

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    s_worker_pool.stopping = true;
    s_job_exec_mgr_worker_pool_notify_all();
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);
}

/* Wait for the workers to exit; returns at once for a worker not started */
static void
s_job_exec_mgr_worker_pool_join(void) {
  for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
    if (s_worker_pool.workers[i] != NULL) {
      (void)sqc_thread_wait((sqc_thread_t *)&s_worker_pool.workers[i], -1LL);
    }
  }
}

/* Stop and join the workers (waiting for running jobs) and free everything */
static void
s_job_exec_mgr_worker_pool_destroy(void) {
  if (s_worker_pool.workers != NULL) {
    s_job_exec_mgr_worker_pool_request_stop();
    s_job_exec_mgr_worker_pool_join();

    for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
      if (s_worker_pool.workers[i] != NULL) {
        sqc_thread_destroy((sqc_thread_t *)&s_worker_pool.workers[i]);
      }
    }

    free(s_worker_pool.workers);
  }

  // Jobs left here are queued in the DB and restored at the next start
  free(s_worker_pool.preempted);

  if (s_worker_pool.slot_cnd != NULL) {
    sqc_cond_destroy(&s_worker_pool.slot_cnd);
  }

  if (s_worker_pool.mtx != NULL) {
    sqc_mutex_destroy(&s_worker_pool.mtx);
  }

  memset(&s_worker_pool, 0, sizeof(s_worker_pool));
}

/* Create the locks and the worker threads (not started yet) */
static sqc_result_t
s_job_exec_mgr_worker_pool_create(uint32_t max_parallel, bool preempt_enabled) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;

  if (max_parallel == 0) {
    sqc_msg_error("Invalid max parallel jobs: %u\n", max_parallel);
    return SQC_RESULT_INVALID_ARGS;
  }

  if (s_worker_pool.workers != NULL) {
    sqc_msg_error("job_exec_mgr is already initialized\n");
    return SQC_RESULT_INVALID_STATE_TRANSITION;
  }

  if ((rc = sqc_mutex_create(&s_worker_pool.mtx)) != SQC_RESULT_OK ||
      (rc = sqc_cond_create(&s_worker_pool.slot_cnd)) != SQC_RESULT_OK) {
    sqc_msg_error("Failed to create locks: %s\n", sqc_error_get_string(rc));
    goto error;
  }

  s_worker_pool.workers = (job_exec_mgr_worker_t **)calloc(max_parallel,
                                                           sizeof(*s_worker_pool.workers));
  if (s_worker_pool.workers == NULL) {
    rc = SQC_RESULT_NO_MEMORY;
    sqc_msg_error("Memory allocation failed for workers\n");
    goto error;
  }
  s_worker_pool.max_parallel = max_parallel;
  s_worker_pool.preempt_enabled = preempt_enabled;

  s_worker_pool.preempted = (dbmgr_job_info_t *)calloc(max_parallel, sizeof(*s_worker_pool.preempted));
  if (s_worker_pool.preempted == NULL) {
    rc = SQC_RESULT_NO_MEMORY;
    sqc_msg_error("Memory allocation failed for preempted jobs\n");
    goto error;
  }

  for (uint32_t i = 0; i < max_parallel; i++) {
    sqc_thread_t *tptr = (sqc_thread_t *)&s_worker_pool.workers[i];
    char name[32];  // Truncated to 15 chars by sqc_thread

    // A distinct name per worker so that each log line shows the worker
    (void)snprintf(name, sizeof(name), JOB_EXEC_MGR_WORKER_NAME_FMT, i + 1);
    rc = sqc_thread_create_with_size(tptr, sizeof(job_exec_mgr_worker_t),
                                     s_job_exec_mgr_worker_main, NULL,
                                     s_job_exec_mgr_worker_freeup,
                                     name, NULL);
    if (rc != SQC_RESULT_OK) {
      s_worker_pool.workers[i] = NULL;
      sqc_msg_error("Failed to create worker thread: %s\n", sqc_error_get_string(rc));
      goto error;
    }

    s_worker_pool.workers[i]->cnd = NULL;
    s_worker_pool.workers[i]->ji_ptr = NULL;
    s_worker_pool.workers[i]->preempt = JOB_EXEC_MGR_PREEMPT_NONE;

    if ((rc = sqc_cond_create(&s_worker_pool.workers[i]->cnd)) != SQC_RESULT_OK) {
      sqc_msg_error("Failed to create worker cond: %s\n", sqc_error_get_string(rc));
      goto error;
    }
  }

  sqc_msg_info("job_exec_mgr initialized: max_parallel_jobs=%u, preempt_enabled=%s\n",
               max_parallel, preempt_enabled ? "true" : "false");

  return SQC_RESULT_OK;

error:
  s_job_exec_mgr_worker_pool_destroy();
  return rc;
}

/* Start the worker threads; on failure the jobs handed to the workers not started stay queued */
static sqc_result_t
s_job_exec_mgr_worker_pool_start(void) {
  sqc_result_t rc = SQC_RESULT_OK;

  for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
    rc = sqc_thread_start((sqc_thread_t *)&s_worker_pool.workers[i], false);
    if (rc != SQC_RESULT_OK) {
      sqc_msg_error("Failed to start worker thread: %s\n", sqc_error_get_string(rc));
      break;
    }
  }

  return rc;
}


/*
 * module thread methods
 */


static inline void
s_job_exec_mgr_rlock(job_exec_mgr_thread_t mt) {
  if (likely(mt != NULL)) {
    (void)sqc_rwlock_reader_lock(&(mt->rwlck_));
  }
}


static inline void
s_job_exec_mgr_wlock(job_exec_mgr_thread_t mt) {
  if (likely(mt != NULL)) {
    (void)sqc_rwlock_writer_lock(&(mt->rwlck_));
  }
}


static inline void
s_job_exec_mgr_unlock(job_exec_mgr_thread_t mt) {
  if (likely(mt != NULL)) {
    (void)sqc_rwlock_unlock(&(mt->rwlck_));
  }
}


static void
s_job_exec_mgr_thd_finalize(const sqc_thread_t *tptr, bool is_canceled,
                            void *arg) {
  job_exec_mgr_thread_t mt = (job_exec_mgr_thread_t)*tptr;
  (void)arg;

  sqc_msg_debug(5, "called.\n");

  if (likely(mt != NULL)) {

    if (is_canceled == true) {
      if (mt->is_started_ == false) {
        /*
         * Means this thread is canceled while waiting for the global
         * state change.
         */
        global_state_cancel_janitor();
        s_job_exec_mgr_unlock(mt);
      }
    }
  }

  sqc_msg_debug(5, "called with %s self and the thread is %s.\n",
                ((mt != NULL) ? "valid" : "invalid (NULL)"),
                ((is_canceled == true) ? "canceled" : "exited"));
}


static void
s_job_exec_mgr_thd_freeup(const sqc_thread_t *tptr, void *arg) {
  job_exec_mgr_thread_t mt = (job_exec_mgr_thread_t)*tptr;

  (void)arg;

  sqc_msg_debug(5, "called with %s self.\n",
                ((mt != NULL) ? "valid" : "invalid (NULL)"));
  if (mt != NULL) {
    /*
     * Here we can free up all the resource related to this thread.
     */
    if (mt->rwlck_ != NULL) {
      (void)sqc_rwlock_destroy(&(mt->rwlck_));
    }
  }
}


static sqc_result_t
s_job_exec_mgr_thd_main(const sqc_thread_t *tptr, void *arg) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  global_state_t s;
  shutdown_grace_level_t l;
  job_exec_mgr_thread_t mt = (job_exec_mgr_thread_t)*tptr;

  (void)arg;

  sqc_msg_debug(5, "waiting for the gala opening...\n");

  ret = global_state_wait_for(GLOBAL_STATE_STARTED, &s, &l, -1LL);
  if (ret == SQC_RESULT_OK && s == GLOBAL_STATE_STARTED) {
    s_job_exec_mgr_wlock(mt);
    {
      mt->is_started_ = true;
    }
    s_job_exec_mgr_unlock(mt);

    sqc_msg_debug(5, "gala opening.\n");

    // The workers run the jobs handed by job_sched until stopping
    ret = s_job_exec_mgr_worker_pool_start();

    /*
     * The main loop.
     */
    do {
      sqc_msg_debug(100, "looping...\n");

      (void)sqc_chrono_nanosleep(mt->interval_, NULL);

      /*
       * Create an explicit cancalation point since this loop has
       * none of it.
       */
      pthread_testcancel();

    } while (mt->do_loop_ == true);

    /*
     * Reaching here means someone called a shutdown request.
     * Interrupt the polling waits and wait for the running jobs.
     */
    s_job_exec_mgr_worker_pool_request_stop();
    s_job_exec_mgr_worker_pool_join();
  }

  return ret;
}


static inline sqc_result_t
s_job_exec_mgr_thd_create(job_exec_mgr_thread_t *tptr, sqc_chrono_t interval) {
  sqc_result_t ret = SQC_RESULT_INVALID_ARGS;

  sqc_msg_debug(5, "called.\n");

  if (likely(interval >= 1000 * 1000)) {
    if ((ret = sqc_thread_create_with_size((sqc_thread_t *)tptr,
                                           sizeof(job_exec_mgr_thread_record),
                                           s_job_exec_mgr_thd_main,
                                           s_job_exec_mgr_thd_finalize,
                                           s_job_exec_mgr_thd_freeup,
                                           "job_exec_mgr_thd",
                                           NULL)) == SQC_RESULT_OK) {
      (*tptr)->rwlck_ = NULL;
      if ((ret = sqc_rwlock_create(&((*tptr)->rwlck_))) == SQC_RESULT_OK) {
        (*tptr)->interval_ = interval;
        (*tptr)->do_loop_ = false;
        (*tptr)->is_started_ = false;
        (*tptr)->shutdown_level_ = SHUTDOWN_UNKNOWN;
        goto done;
      }

      sqc_thread_destroy((sqc_thread_t *)tptr);
    }
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

done:
  return ret;
}


static inline void
s_job_exec_mgr_thd_destroy(job_exec_mgr_thread_t tptr) {
  sqc_msg_debug(5, "called.\n");

  sqc_thread_destroy((sqc_thread_t *)tptr);
}


/*
 * module methods
 */


static sqc_result_t
s_job_exec_mgr_initialize(int argc, const char *const argv[], void *extarg,
                          sqc_thread_t **thdptr) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  sqc_rpc_sched_qc_type_t qc_type = sqc_rpc_sched_conf_get_qc_type();
  uint32_t max_parallel_jobs = 0;
  bool preempt_enabled = false;

  (void)argc;
  (void)argv;
  (void)extarg;

  sqc_msg_debug(5, "called.\n");

  if (thdptr != NULL) {
    *thdptr = NULL;
  }

  if (likely((ret = s_job_exec_mgr_thd_create(&s_mthd,
                                              JOB_EXEC_MGR_THREAD_INTERVAL)) ==
             SQC_RESULT_OK)) {
    *thdptr = (sqc_thread_t *)&s_mthd;
    s_mod_inited = true;
  } else {
    sqc_perror(ret);
    return ret;
  }

  ret = qc_invoker_get_max_parallel_jobs(qc_type, &max_parallel_jobs);
  if (ret != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get max parallel jobs: qc_type=%d, %s\n",
                  (int)qc_type, sqc_error_get_string(ret));
    return ret;
  }

  ret = qc_invoker_get_preempt_enabled(qc_type, &preempt_enabled);
  if (ret != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get preempt enabled: qc_type=%d, %s\n",
                  (int)qc_type, sqc_error_get_string(ret));
    return ret;
  }

  ret = s_job_exec_mgr_worker_pool_create(max_parallel_jobs, preempt_enabled);
  if (ret != SQC_RESULT_OK) {
    sqc_perror(ret);
  }

  return ret;
}


static sqc_result_t
s_job_exec_mgr_start(void) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  sqc_msg_debug(5, "called.\n");

  if (likely(s_mod_inited == true)) {
    if (likely(s_mthd != NULL)) {
      if (likely((ret = sqc_thread_start((sqc_thread_t *)&s_mthd, false)) ==
                 SQC_RESULT_OK)) {

        s_job_exec_mgr_wlock(s_mthd);
        {
          s_mthd->do_loop_ = true;
        }
        s_job_exec_mgr_unlock(s_mthd);

      }
    } else {
      ret = SQC_RESULT_INVALID_OBJECT;
    }
  } else {
    ret = SQC_RESULT_INVALID_STATE_TRANSITION;
  }

  return ret;
}


static sqc_result_t
s_job_exec_mgr_shutdown(shutdown_grace_level_t l) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  sqc_msg_debug(5, "called.\n");

  if (likely(s_mod_inited == true)) {
    if (likely(s_mthd != NULL)) {

      s_job_exec_mgr_wlock(s_mthd);
      {
        if (s_mthd->is_started_ == true) {
          s_mthd->shutdown_level_ = l;
          s_mthd->do_loop_ = false;
          ret = SQC_RESULT_OK;
        } else {
          ret = SQC_RESULT_INVALID_STATE_TRANSITION;
        }
      }
      s_job_exec_mgr_unlock(s_mthd);

    } else {
      ret = SQC_RESULT_INVALID_OBJECT;
    }
  } else {
    ret = SQC_RESULT_INVALID_STATE_TRANSITION;
  }

  return ret;
}


static sqc_result_t
s_job_exec_mgr_stop(void) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  sqc_msg_debug(5, "called.\n");

  if (likely(s_mod_inited == true)) {
    if (likely(s_mthd != NULL)) {

      s_job_exec_mgr_wlock(s_mthd);
      {
        if (s_mthd->is_started_ == true) {
          ret = sqc_thread_cancel((sqc_thread_t *)&s_mthd);
        } else {
          ret = SQC_RESULT_INVALID_STATE_TRANSITION;
        }
      }
      s_job_exec_mgr_unlock(s_mthd);

    } else {
      ret = SQC_RESULT_INVALID_OBJECT;
    }
  } else {
    ret = SQC_RESULT_INVALID_STATE_TRANSITION;
  }

  return ret;
}


static void
s_job_exec_mgr_finalize(void) {
  sqc_msg_debug(5, "called.\n");

  // Waits for the thread, which may be waiting for the workers
  if (likely(s_mthd != NULL)) {
    s_job_exec_mgr_thd_destroy(s_mthd);
  }

  // Join the workers even if the thread was cancelled or never started
  s_job_exec_mgr_worker_pool_destroy();

  // Modules are finalized in reverse registration order, so job_exec_mgr
  // is the last user of qc_invoker (job_sched, srvsession, grpc_broker)
  qc_invoker_finalize();
}


/*
 * export
 */


sqc_result_t
job_exec_mgr_register(void) {
  return sqc_module_register("job exec mgr",
                             s_job_exec_mgr_initialize,
                             NULL,
                             s_job_exec_mgr_start,
                             s_job_exec_mgr_shutdown,
                             s_job_exec_mgr_stop,
                             s_job_exec_mgr_finalize,
                             NULL);
}


sqc_result_t
job_exec_mgr_wait_slot(sqc_chrono_t nsec) {
  sqc_result_t rc = SQC_RESULT_TIMEDOUT;
  sqc_chrono_t deadline = sqc_chrono_now() + nsec;
  int old_cancel_state;

  if (s_worker_pool.workers == NULL) {
    return SQC_RESULT_NOT_OPERATIONAL;
  }

  // Disable cancel: a cancel in the cond wait would leave mtx locked
  (void)sqc_mutex_enter_critical(&s_worker_pool.mtx, &old_cancel_state);
  {
    while (s_worker_pool.stopping == false &&
           s_worker_pool.running >= s_worker_pool.max_parallel) {
      sqc_chrono_t rest = -1LL;

      if (nsec >= 0) {
        rest = deadline - sqc_chrono_now();
        if (rest <= 0) {
          break;
        }
      }

      (void)sqc_cond_wait(&s_worker_pool.slot_cnd, &s_worker_pool.mtx, rest);
    }

    if (s_worker_pool.stopping == true) {
      rc = SQC_RESULT_NOT_OPERATIONAL;
    } else if (s_worker_pool.running < s_worker_pool.max_parallel) {
      rc = SQC_RESULT_OK;
    }
  }
  (void)sqc_mutex_leave_critical(&s_worker_pool.mtx, old_cancel_state);

  return rc;
}


sqc_result_t
job_exec_mgr_start_job(dbmgr_job_info_t ji_ptr) {
  sqc_result_t rc = SQC_RESULT_BUSY;

  if (ji_ptr == NULL) {
    sqc_msg_error("Invalid args: ji_ptr is NULL\n");
    return SQC_RESULT_INVALID_ARGS;
  }

  if (s_worker_pool.workers == NULL) {
    return SQC_RESULT_NOT_OPERATIONAL;
  }

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    if (s_worker_pool.stopping == true) {
      rc = SQC_RESULT_NOT_OPERATIONAL;
    } else {
      for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
        job_exec_mgr_worker_t *worker = s_worker_pool.workers[i];

        if (worker->ji_ptr == NULL) {
          worker->ji_ptr = ji_ptr;
          s_worker_pool.running++;
          (void)sqc_cond_notify(&worker->cnd, false);
          rc = SQC_RESULT_OK;
          break;
        }
      }
    }
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return rc;
}


sqc_result_t
job_exec_mgr_preempt_jobs(uint8_t below_priority) {
  sqc_result_t rc = SQC_RESULT_NOT_FOUND;

  if (s_worker_pool.workers == NULL) {
    return SQC_RESULT_NOT_OPERATIONAL;
  }

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    if (s_worker_pool.stopping == true) {
      rc = SQC_RESULT_NOT_OPERATIONAL;
    } else if (s_worker_pool.preempt_enabled == false) {
      rc = SQC_RESULT_UNSUPPORTED;
    } else {
      for (uint32_t i = 0; i < s_worker_pool.max_parallel; i++) {
        job_exec_mgr_worker_t *worker = s_worker_pool.workers[i];
        uint8_t priority = 0;
        char *job_id = NULL;

        if (worker->ji_ptr == NULL || worker->preempt != JOB_EXEC_MGR_PREEMPT_NONE) {
          continue;
        }
        if (dbmgr_ji_get_priority(worker->ji_ptr, &priority) != SQC_RESULT_OK ||
            priority >= below_priority) {
          continue;
        }

        worker->preempt = JOB_EXEC_MGR_PREEMPT_REQUESTED;
        (void)sqc_cond_notify(&worker->cnd, false);
        rc = SQC_RESULT_OK;

        if (dbmgr_ji_get_job_id(worker->ji_ptr, &job_id) == SQC_RESULT_OK) {
          sqc_msg_info("Job preemption requested: job_id=%s, priority=%u\n", job_id, priority);
          free(job_id);
        }
      }
    }
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return rc;
}


sqc_result_t
job_exec_mgr_get_preempted_job(dbmgr_job_info_t *ji_ptr) {
  sqc_result_t rc = SQC_RESULT_NOT_FOUND;

  if (ji_ptr == NULL) {
    sqc_msg_error("Invalid args: ji_ptr is NULL\n");
    return SQC_RESULT_INVALID_ARGS;
  }
  *ji_ptr = NULL;

  if (s_worker_pool.workers == NULL) {
    return SQC_RESULT_NOT_OPERATIONAL;
  }

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    if (s_worker_pool.preempted_count > 0) {
      *ji_ptr = s_worker_pool.preempted[s_worker_pool.preempted_head];
      s_worker_pool.preempted_head = (s_worker_pool.preempted_head + 1) % s_worker_pool.max_parallel;
      s_worker_pool.preempted_count--;
      rc = SQC_RESULT_OK;
    }
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return rc;
}
