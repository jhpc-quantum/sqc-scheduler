#include "sqc_apis.h"
#include "sqc_rpc_sched_util.h"
#include "sqc_rpc_sched_conv_enums.h"
#include "dbmgr.h"
#include "qc_invoker.h"

#include "job_exec_mgr_job_runner.h"

// qc_invoker functions used here; defaults to the real ones, swapped only by white-box unit tests
typedef struct job_exec_mgr_qc_ops {
  sqc_result_t (*job_create)(const dbmgr_job_info_t, qc_invoker_job_t **);
  void (*job_destroy)(qc_invoker_job_t *);
  void (*job_get_polling)(const qc_invoker_job_t *, uint32_t *, uint32_t *);
  sqc_result_t (*submit)(qc_invoker_job_t *, const char **);
  sqc_result_t (*poll)(qc_invoker_job_t *, qc_invoker_qc_status_t *, char **);
  sqc_result_t (*cancel)(qc_invoker_job_t *);
  sqc_result_t (*fetch)(qc_invoker_job_t *, char **, size_t *);
  void (*cleanup)(qc_invoker_job_t *, qc_invoker_cleanup_reason_t);
} job_exec_mgr_qc_ops_t;

static job_exec_mgr_qc_ops_t s_qc_ops = {
  .job_create = qc_invoker_job_create,
  .job_destroy = qc_invoker_job_destroy,
  .job_get_polling = qc_invoker_job_get_polling,
  .submit = qc_invoker_submit,
  .poll = qc_invoker_poll,
  .cancel = qc_invoker_cancel,
  .fetch = qc_invoker_fetch,
  .cleanup = qc_invoker_cleanup,
};

// Outcome of waiting for a QC job
typedef enum {
  JOB_EXEC_MGR_QC_WAIT_FINISHED,    // QC job is no longer running
  JOB_EXEC_MGR_QC_WAIT_TIMED_OUT,   // Polling timed out; the QC job is still running
  JOB_EXEC_MGR_QC_WAIT_CANCELLED,   // QC job was cancelled
  JOB_EXEC_MGR_QC_WAIT_POLL_FAILED,    // Getting the job status failed; job status is set to error
  JOB_EXEC_MGR_QC_WAIT_CANCEL_FAILED,  // Cancel failed; job status is set to error unless cancelled
  JOB_EXEC_MGR_QC_WAIT_STOPPED,     // Stopping; the job is left running in the DB
  JOB_EXEC_MGR_QC_WAIT_PREEMPTED,   // QC job was cancelled by preemption; the job is queued again
  JOB_EXEC_MGR_QC_WAIT_PREEMPT_SKIPPED,  // Not preempted; a cancelled job is handled at the next poll
} job_exec_mgr_qc_wait_result_t;

static inline const char *
s_job_exec_mgr_qc_status_to_string(qc_invoker_qc_status_t st) {
  switch (st) {
    case QC_INVOKER_QC_STATUS_RUNNING: {
      return "RUNNING";
    }
    case QC_INVOKER_QC_STATUS_SUCCEEDED: {
      return "SUCCEEDED";
    }
    case QC_INVOKER_QC_STATUS_FAILED: {
      return "FAILED";
    }
    default: {
      return "UNKNOWN";
    }
  }
}

/* Transition the job to error; a cancelled job keeps its status with a warning */
static void
s_job_exec_mgr_set_job_error(const dbmgr_job_info_t ji_ptr, const char *job_id, const char *qc_job_id) {
  sqc_result_t rc = dbmgr_set_job_status_error(ji_ptr);

  if (rc == SQC_RESULT_OK) {
    return;
  }

  if (rc == SQC_RESULT_INVALID_STATE_TRANSITION) {
    sqc_msg_warning("Job was cancelled before transition to error: job_id=%s, qc_job_id=%s\n",
                    job_id != NULL ? job_id : "(unknown)", qc_job_id != NULL ? qc_job_id : "(none)");
  } else {
    sqc_msg_error("Failed to transition status to error: job_id=%s, qc_job_id=%s\n",
                  job_id != NULL ? job_id : "(unknown)", qc_job_id != NULL ? qc_job_id : "(none)");
  }
}

/* DELETED is reached only via CANCELLED, so treat both as a cancel request */
static inline bool
s_job_exec_mgr_is_cancel_requested(sqc_rpc_sched_job_status_t db_job_status) {
  if (db_job_status == SQC_RPC_SCHED_JOB_STATUS_CANCELLED ||
      db_job_status == SQC_RPC_SCHED_JOB_STATUS_DELETED) {
    return true;
  }

  return false;
}

/* Save the job execution time (nano sec -> milli sec) as exec_time_msec */
static void
s_job_exec_mgr_record_exec_time(const dbmgr_job_info_t ji_ptr, const char *job_id,
                                const char *qc_job_id, sqc_chrono_t exec_time_nsec) {
  uint64_t exec_time_msec = (uint64_t)(exec_time_nsec / 1000000LL);

  if (likely(dbmgr_ji_set_exec_time_msec(ji_ptr, exec_time_msec) == SQC_RESULT_OK)) {
    sqc_msg_info("Save exec_time_msec succeeded: job_id=%s, qc_job_id=%s, exec_time_msec=%" PRIu64 "\n",
                 job_id, qc_job_id != NULL ? qc_job_id : "(none)", exec_time_msec);
  } else {
    sqc_msg_warning("Save exec_time_msec failed: job_id=%s, qc_job_id=%s, exec_time_msec=%" PRIu64 "\n",
                    job_id, qc_job_id != NULL ? qc_job_id : "(none)", exec_time_msec);
  }
}

static inline void
s_job_exec_mgr_update_group_exec_time_total_msec(dbmgr_job_info_t ji_ptr) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *job_id = NULL;
  char *group_id = NULL;
  dbmgr_group_info_t gi_ptr = NULL;
  uint8_t priority;
  uint64_t exec_time_estimate_msec;
  uint64_t exec_time_msec;
  uint64_t weight;
  uint64_t exec_time_diff_msec;

  rc = dbmgr_ji_get_job_id(ji_ptr, &job_id);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: err_msg=%s\n",
                  sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_ji_get_group_id(ji_ptr, &group_id);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, err_msg=%s\n",
                  job_id, sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_gi_group_find(group_id, &gi_ptr);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                  job_id, group_id, sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_ji_get_priority(ji_ptr, &priority);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                  job_id, group_id, sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_ji_get_exec_time_estimate_msec(ji_ptr, &exec_time_estimate_msec);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                  job_id, group_id, sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_ji_get_exec_time_msec(ji_ptr, &exec_time_msec);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                  job_id, group_id, sqc_error_get_string(rc));
    goto done;
  }

  rc = dbmgr_wi_get_weight(priority, &weight);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                  job_id, group_id, sqc_error_get_string(rc));
    goto done;
  }

  exec_time_msec = sqc_rpc_sched_util_calc_weighted_execution_time(exec_time_msec, weight);

  if (exec_time_msec > exec_time_estimate_msec) {
    exec_time_diff_msec = exec_time_msec - exec_time_estimate_msec;
    rc = dbmgr_gi_add_exec_time_total_msec(gi_ptr, exec_time_diff_msec);
    if (rc != SQC_RESULT_OK) {
      sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                    job_id, group_id, sqc_error_get_string(rc));
      goto done;
    }

    sqc_msg_info("Update(add) group exec_time_total_msec: job_id=%s, group_id=%s, exec_time_diff_msec=%" PRIu64 "\n",
                 job_id, group_id, exec_time_diff_msec);
  } else if (exec_time_msec < exec_time_estimate_msec) {
    exec_time_diff_msec = exec_time_estimate_msec - exec_time_msec;
    rc = dbmgr_gi_subtract_exec_time_total_msec(gi_ptr, exec_time_diff_msec);
    if (rc != SQC_RESULT_OK) {
      sqc_msg_error("Failed to update group exec_time_total_msec: job_id=%s, group_id=%s, err_msg=%s\n",
                    job_id, group_id, sqc_error_get_string(rc));
      goto done;
    }

    sqc_msg_info("Update(subtract) group exec_time_total_msec: job_id=%s, group_id=%s, exec_time_diff_msec=%" PRIu64 "\n",
                 job_id, group_id, exec_time_diff_msec);
  } else {
    // Do nothing.
    sqc_msg_info("No Update group exec_time_total_msec: job_id=%s, group_id=%s\n",
                 job_id, group_id);
  }

done:
  free(job_id);
  job_id = NULL;
  free(group_id);
  group_id = NULL;
}

/* Cancel the QC job for preemption and queue the job again; a job cancelled meanwhile stays cancelled */
static job_exec_mgr_qc_wait_result_t
s_job_exec_mgr_preempt_qc_job(const dbmgr_job_info_t ji_ptr, const char *job_id,
                              qc_invoker_job_t *job, const char *qc_job_id,
                              qc_invoker_qc_status_t *qc_st, char **qc_status) {
  sqc_result_t rc;
  uint32_t preempted_count = 0;

  // Fails if the job was cancelled or deleted; the cancel request is handled at the next poll
  rc = dbmgr_set_job_status_preempting(ji_ptr);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_info("Job preemption skipped: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                 job_id, qc_job_id != NULL ? qc_job_id : "(none)", sqc_error_get_string(rc));
    return JOB_EXEC_MGR_QC_WAIT_PREEMPT_SKIPPED;
  }

  if (s_qc_ops.cancel(job) != SQC_RESULT_OK) {
    // The QC job may have finished before the cancel; keep its result if it succeeded
    if (s_qc_ops.poll(job, qc_st, qc_status) == SQC_RESULT_OK &&
        *qc_st == QC_INVOKER_QC_STATUS_SUCCEEDED) {
      sqc_msg_warning("Job finished before preemption: job_id=%s, qc_job_id=%s\n",
                      job_id, qc_job_id != NULL ? qc_job_id : "(none)");
      return JOB_EXEC_MGR_QC_WAIT_FINISHED;
    }
    sqc_msg_error("Failed to cancel job for preemption: job_id=%s, qc_job_id=%s\n",
                  job_id, qc_job_id != NULL ? qc_job_id : "(none)");
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
    return JOB_EXEC_MGR_QC_WAIT_CANCEL_FAILED;
  }

  rc = dbmgr_set_job_status_queued(ji_ptr);
  if (rc != SQC_RESULT_OK) {
    // Cancelled or deleted by the user during the cancel on the QC
    sqc_msg_warning("Job was cancelled during preemption: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                    job_id, qc_job_id != NULL ? qc_job_id : "(none)", sqc_error_get_string(rc));
    return JOB_EXEC_MGR_QC_WAIT_CANCELLED;
  }

  (void)dbmgr_ji_get_preempted_count(ji_ptr, &preempted_count);
  sqc_msg_info("Job preempted: job_id=%s, qc_job_id=%s, preempted_count=%u\n",
               job_id, qc_job_id != NULL ? qc_job_id : "(none)", preempted_count);

  return JOB_EXEC_MGR_QC_WAIT_PREEMPTED;
}

/* Poll the QC job until it leaves RUNNING; cancel it if the DB job is cancelled or deleted */
static job_exec_mgr_qc_wait_result_t
s_job_exec_mgr_wait_qc_job(job_exec_mgr_job_runner_wait_fn wait_fn, job_exec_mgr_worker_t *worker,
                           const dbmgr_job_info_t ji_ptr, const char *job_id,
                           qc_invoker_job_t *job, const char *qc_job_id,
                           qc_invoker_qc_status_t *qc_st, char **qc_status) {
  sqc_rpc_sched_job_status_t db_job_status;
  uint32_t interval_msec = 0;
  uint32_t max_count = 0;
  job_exec_mgr_wait_result_t wait_rc;
  job_exec_mgr_qc_wait_result_t preempt_rc;

  s_qc_ops.job_get_polling(job, &interval_msec, &max_count);

  for (uint32_t i = 0; i < max_count; i++) {
    // check job cancel
    db_job_status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
    if (unlikely(dbmgr_ji_get_status(ji_ptr, &db_job_status) != SQC_RESULT_OK)) {
      sqc_msg_error("Failed to get db job status: job_id=%s, qc_job_id=%s\n",
                    job_id, qc_job_id != NULL ? qc_job_id : "(none)");
      s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
      return JOB_EXEC_MGR_QC_WAIT_POLL_FAILED;
    }

    if (s_job_exec_mgr_is_cancel_requested(db_job_status) == true) {
      if (s_qc_ops.cancel(job) != SQC_RESULT_OK) {
        s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
        return JOB_EXEC_MGR_QC_WAIT_CANCEL_FAILED;
      }
      return JOB_EXEC_MGR_QC_WAIT_CANCELLED;
    }

    if (s_qc_ops.poll(job, qc_st, qc_status) != SQC_RESULT_OK) {
      s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
      return JOB_EXEC_MGR_QC_WAIT_POLL_FAILED;
    }

    if (*qc_st != QC_INVOKER_QC_STATUS_RUNNING) {
      return JOB_EXEC_MGR_QC_WAIT_FINISHED;
    }

    free((void *) *qc_status);
    *qc_status = NULL;
    wait_rc = wait_fn(worker, interval_msec);
    if (wait_rc == JOB_EXEC_MGR_WAIT_STOPPING) {
      sqc_msg_warning("Job polling stopped due to shutdown: job_id=%s, qc_job_id=%s\n",
                      job_id, qc_job_id != NULL ? qc_job_id : "(none)");
      return JOB_EXEC_MGR_QC_WAIT_STOPPED;
    }

    if (wait_rc == JOB_EXEC_MGR_WAIT_PREEMPTED) {
      preempt_rc = s_job_exec_mgr_preempt_qc_job(ji_ptr, job_id, job, qc_job_id, qc_st, qc_status);
      if (preempt_rc != JOB_EXEC_MGR_QC_WAIT_PREEMPT_SKIPPED) {
        return preempt_rc;
      }
    }
  }

  return JOB_EXEC_MGR_QC_WAIT_TIMED_OUT;
}

/* Get the job result, save it and transition the job to done; false if getting the result failed */
static bool
s_job_exec_mgr_complete_job(const dbmgr_job_info_t ji_ptr, const char *job_id, qc_invoker_job_t *job,
                            const char *qc_job_id) {
  char *result = NULL;
  size_t result_len = 0;
  sqc_result_t rc;

  if (s_qc_ops.fetch(job, &result, &result_len) != SQC_RESULT_OK) {
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
    return false;
  }

  // TODO: Add processing for large result sizes
  rc = dbmgr_ji_set_result(ji_ptr, result, result_len);
  if (rc == SQC_RESULT_OK) {
    sqc_msg_info("Save results succeeded: job_id=%s, qc_job_id=%s\n",
                 job_id, qc_job_id != NULL ? qc_job_id : "(none)");

    rc = dbmgr_set_job_status_done(ji_ptr);
    if (rc == SQC_RESULT_INVALID_STATE_TRANSITION) {
      // The job was cancelled after the QC job had finished.
      sqc_msg_warning("Job was cancelled before transition to done: job_id=%s, qc_job_id=%s\n",
                      job_id, qc_job_id != NULL ? qc_job_id : "(none)");
    } else if (rc != SQC_RESULT_OK) {
      sqc_msg_error("Failed to transition status to done: job_id=%s, qc_job_id=%s\n",
                    job_id, qc_job_id != NULL ? qc_job_id : "(none)");
    }
  } else if (rc == SQC_RESULT_INVALID_STATE) {
    sqc_msg_warning("Job was deleted before saving results: job_id=%s, qc_job_id=%s\n",
                    job_id, qc_job_id != NULL ? qc_job_id : "(none)");
  } else {
    sqc_msg_error("Failed to save results: job_id=%s, qc_job_id=%s\n",
                  job_id, qc_job_id != NULL ? qc_job_id : "(none)");
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
  }

  free((void *) result);

  return true;
}

/* Run a queued job on the QC; non-OK only for an unsupported qc_type */
static sqc_result_t
s_job_exec_mgr_execute(job_exec_mgr_job_runner_wait_fn wait_fn, job_exec_mgr_worker_t *worker,
                       const dbmgr_job_info_t ji_ptr, const char *job_id, bool *preempted) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  qc_invoker_job_t *job = NULL;
  const char *qc_job_id = NULL;
  qc_invoker_qc_status_t qc_st = QC_INVOKER_QC_STATUS_RUNNING;
  char *qc_status = NULL;
  job_exec_mgr_qc_wait_result_t wait_rc;
  sqc_chrono_t begin_time_nsec = 0;
  sqc_chrono_t end_time_nsec = 0;
  bool finished = true;  // false if stopped or preempted; the group exec time is then left as is
  bool need_cleanup = false;  // true if the job may remain on the QC
  qc_invoker_cleanup_reason_t cleanup_reason = QC_INVOKER_CLEANUP_POLL_FAILED;

  // Read the job info before running so that an unprepared job never becomes running
  rc = s_qc_ops.job_create(ji_ptr, &job);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to create job for invocation: job_id=%s, err_msg=%s\n",
                  job_id, sqc_error_get_string(rc));
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, NULL);
    rc = (rc == SQC_RESULT_UNSUPPORTED) ? SQC_RESULT_ANY_FAILURES : SQC_RESULT_OK;
    goto done;
  }
  rc = SQC_RESULT_OK;

  if (unlikely(dbmgr_set_job_status_running(ji_ptr) != SQC_RESULT_OK)) {
    sqc_msg_error("Failed to transition status to running: job_id=%s\n", job_id);
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, NULL);
    goto done;
  }

  sqc_msg_info("Invoking job: job_id=%s\n", job_id);

  // Start measuring the job execution time
  begin_time_nsec = sqc_chrono_now();

  if (s_qc_ops.submit(job, &qc_job_id) != SQC_RESULT_OK) {
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, NULL);
    goto done;
  }

  // Save QC job ID
  if (qc_job_id != NULL) {
    if (dbmgr_ji_set_qc_job_id(ji_ptr, qc_job_id) == SQC_RESULT_OK) {
      sqc_msg_info("Save qc job id succeeded: job_id=%s, qc_job_id=%s\n", job_id, qc_job_id);
    } else {
      sqc_msg_error("Failed to save qc job id: job_id=%s, qc_job_id=%s\n", job_id, qc_job_id);
    }
  }

  wait_rc = s_job_exec_mgr_wait_qc_job(wait_fn, worker, ji_ptr, job_id, job, qc_job_id, &qc_st, &qc_status);
  if (wait_rc == JOB_EXEC_MGR_QC_WAIT_POLL_FAILED) {
    need_cleanup = true;
    cleanup_reason = QC_INVOKER_CLEANUP_POLL_FAILED;
    goto done;
  }
  if (wait_rc == JOB_EXEC_MGR_QC_WAIT_CANCEL_FAILED) {
    need_cleanup = true;
    cleanup_reason = QC_INVOKER_CLEANUP_CANCEL_FAILED;
    goto done;
  }
  if (wait_rc == JOB_EXEC_MGR_QC_WAIT_STOPPED) {
    finished = false;
    goto done;
  }
  if (wait_rc == JOB_EXEC_MGR_QC_WAIT_PREEMPTED) {
    // Not charged; the job runs again from the start
    *preempted = true;
    finished = false;
    goto done;
  }

  // Stop measuring the job execution time
  end_time_nsec = sqc_chrono_now();

  if (wait_rc == JOB_EXEC_MGR_QC_WAIT_CANCELLED) {
    // Charge the execution time until the cancellation
    s_job_exec_mgr_record_exec_time(ji_ptr, job_id, qc_job_id, end_time_nsec - begin_time_nsec);
    goto done;
  }

  // check job result
  if (qc_st != QC_INVOKER_QC_STATUS_SUCCEEDED) {
    // RUNNING here means the polling timed out
    need_cleanup = true;
    cleanup_reason = (wait_rc == JOB_EXEC_MGR_QC_WAIT_TIMED_OUT) ?
                     QC_INVOKER_CLEANUP_TIMED_OUT : QC_INVOKER_CLEANUP_QC_FAILED;
    sqc_msg_error("Job execution failed: job_id=%s, qc_job_id=%s, status=%s, qc_status=%s\n",
                  job_id, qc_job_id != NULL ? qc_job_id : "(none)", s_job_exec_mgr_qc_status_to_string(qc_st),
                  qc_status != NULL ? qc_status : "(none)");
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, qc_job_id);
    goto done;
  }
  sqc_msg_info("Job completed successfully: job_id=%s, qc_job_id=%s\n",
               job_id, qc_job_id != NULL ? qc_job_id : "(none)");

  s_job_exec_mgr_record_exec_time(ji_ptr, job_id, qc_job_id, end_time_nsec - begin_time_nsec);

  if (s_job_exec_mgr_complete_job(ji_ptr, job_id, job, qc_job_id) == false) {
    need_cleanup = true;
    cleanup_reason = QC_INVOKER_CLEANUP_FETCH_FAILED;
  }

done:
  // Update group exec_time_total_msec
  if (finished == true) {
    s_job_exec_mgr_update_group_exec_time_total_msec(ji_ptr);
  }

  // After all DB updates because it may take long; the slot is kept until it ends
  if (need_cleanup == true) {
    s_qc_ops.cleanup(job, cleanup_reason);
  }

  free((void *) qc_status);
  qc_status = NULL;
  s_qc_ops.job_destroy(job);
  job = NULL;

  return rc;
}


/*
 * export
 */


sqc_result_t
job_exec_mgr_job_runner_run(const dbmgr_job_info_t ji_ptr,
                            job_exec_mgr_job_runner_wait_fn wait_fn, job_exec_mgr_worker_t *worker,
                            bool *preempted) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *job_id = NULL;
  sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_UNKNOWN;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  if (preempted == NULL) {
    sqc_msg_error("Invalid args: preempted is NULL\n");
    return SQC_RESULT_INVALID_ARGS;
  }
  *preempted = false;

  rc = dbmgr_ji_get_job_id(ji_ptr, &job_id);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get db job id: err_msg=%s\n", sqc_error_get_string(rc));
    s_job_exec_mgr_set_job_error(ji_ptr, NULL, NULL);
    goto done;
  }

  rc = dbmgr_ji_get_qc_type(ji_ptr, &qc_type);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get qc_type: job_id=%s, err_msg=%s\n",
                  job_id, sqc_error_get_string(rc));
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, NULL);
    goto done;
  }

  rc = dbmgr_ji_get_status(ji_ptr, &status);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get db job status: job_id=%s, err_msg=%s\n",
                  job_id, sqc_error_get_string(rc));
    s_job_exec_mgr_set_job_error(ji_ptr, job_id, NULL);
    goto done;
  }

  sqc_msg_info("Starting job invocation: job_id=%s, qc_type=%d status=%d(%s)\n",
               job_id, qc_type, status, sqc_rpc_sched_job_status_to_string(status));

  if (status != SQC_RPC_SCHED_JOB_STATUS_QUEUED) {
    rc = SQC_RESULT_OK;
    if (status == SQC_RPC_SCHED_JOB_STATUS_CANCELLED) {
      sqc_msg_info("Job was canceled and did not run: job_id=%s\n", job_id);
      // Return the estimated time added at submission.
      s_job_exec_mgr_update_group_exec_time_total_msec(ji_ptr);
    } else if (status == SQC_RPC_SCHED_JOB_STATUS_DELETED) {
      // Do nothing.
      sqc_msg_info("Job was deleted and did not run: job_id=%s\n", job_id);
    } else {
      sqc_msg_error("Job did not run due to an invalid status: job_id=%s, status=%d(%s)\n",
                    job_id, status, sqc_rpc_sched_job_status_to_string(status));
      // Return the estimated time added at submission.
      s_job_exec_mgr_update_group_exec_time_total_msec(ji_ptr);
    }

    goto done;
  }

  rc = s_job_exec_mgr_execute(wait_fn, worker, ji_ptr, job_id, preempted);

done:
  free(job_id);
  job_id = NULL;

  return rc;
}

