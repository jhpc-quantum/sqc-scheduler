#include <sys/stat.h>
#include <unistd.h>

#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_group_info.c"
#include "dbmgr_job_info.c"

#include "job_exec_mgr_job_runner.c"
#include "job_exec_mgr.c"

#include "dbmgr_db_common.c"

// Not JSON, so rex-apis rejects it before sending any request
#define S_QPROGRAM "qprogram-data"
#define S_STUB_QC_JOB_ID "stub-qc-job-id"
#define S_STUB_POLL_SLEEP_USEC (5 * 1000)
#define S_DUMMY_EXEC_TIME_MSEC 10  // virtual execution time of the dummy driver
#define S_DUMMY_RESULT_MESSAGE "SUCCESS!(dummy)"
#define S_WAIT_TIMEOUT_NSEC (5LL * 1000LL * 1000LL * 1000LL)
#define S_WAIT_STEP_USEC (1 * 1000)
#define S_STUB_POLL_SLOW_USEC (50 * 1000)

static job_exec_mgr_qc_ops_t s_saved_qc_ops;
static dbmgr_job_info_t s_stub_ji_ptr = NULL;
// Stubs run on worker threads, so the counters and flags are accessed atomically
static int s_stub_poll_count = 0;
static int s_stub_cancel_count = 0;
static int s_stub_fetch_count = 0;
static bool s_stub_released = false;
static bool s_stub_error = false;
static sqc_result_t s_stub_cancel_rc = SQC_RESULT_OK;
static int s_stub_cleanup_count = 0;
static qc_invoker_cleanup_reason_t s_stub_cleanup_reason = QC_INVOKER_CLEANUP_POLL_FAILED;
static sqc_rpc_sched_job_status_t s_stub_cleanup_db_status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

/* Stub submit: returns a fixed qc_job_id without any QC */
static sqc_result_t
s_stub_submit(qc_invoker_job_t *job, const char **qc_job_id) {
  (void)job;
  *qc_job_id = S_STUB_QC_JOB_ID;
  return SQC_RESULT_OK;
}

/* Stub polling settings: enough polls to see a cancel request */
static void
s_stub_job_get_polling(const qc_invoker_job_t *job, uint32_t *interval_msec, uint32_t *max_count) {
  (void)job;
  *interval_msec = 1;
  *max_count = 10;
}

/* Stub poll: cancels and deletes the DB job at the first poll, then keeps running */
static sqc_result_t
s_stub_poll_then_delete(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  usleep(S_STUB_POLL_SLEEP_USEC);
  if (__atomic_load_n(&s_stub_poll_count, __ATOMIC_SEQ_CST) == 0) {
    // Unity asserts must not run on a worker thread
    if (dbmgr_set_job_status_cancelled(s_stub_ji_ptr) != SQC_RESULT_OK ||
        dbmgr_set_job_status_deleted(s_stub_ji_ptr) != SQC_RESULT_OK) {
      __atomic_store_n(&s_stub_error, true, __ATOMIC_SEQ_CST);
    }
  }
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  *st = QC_INVOKER_QC_STATUS_RUNNING;
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

/* Stub poll: blocks until released, then succeeds */
static sqc_result_t
s_stub_poll_block(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  while (__atomic_load_n(&s_stub_released, __ATOMIC_SEQ_CST) == false) {
    usleep(S_WAIT_STEP_USEC);
  }
  *st = QC_INVOKER_QC_STATUS_SUCCEEDED;
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

/* Stub poll: succeeds after a while */
static sqc_result_t
s_stub_poll_slow(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  usleep(S_STUB_POLL_SLOW_USEC);
  *st = QC_INVOKER_QC_STATUS_SUCCEEDED;
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

/* Stub poll: always running */
static sqc_result_t
s_stub_poll_running(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  *st = QC_INVOKER_QC_STATUS_RUNNING;
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

/* Stub polling settings: a long interval to be interrupted by shutdown */
static void
s_stub_job_get_polling_long(const qc_invoker_job_t *job, uint32_t *interval_msec, uint32_t *max_count) {
  (void)job;
  *interval_msec = 60 * 1000;
  *max_count = 10;
}

static sqc_result_t
s_stub_cancel(qc_invoker_job_t *job) {
  (void)job;
  __atomic_add_fetch(&s_stub_cancel_count, 1, __ATOMIC_SEQ_CST);
  return s_stub_cancel_rc;
}

/* Stub cancel: the user cancels the DB job during the cancel on the QC */
static sqc_result_t
s_stub_cancel_with_user_cancel(qc_invoker_job_t *job) {
  (void)job;
  if (dbmgr_set_job_status_cancelled(s_stub_ji_ptr) != SQC_RESULT_OK) {
    __atomic_store_n(&s_stub_error, true, __ATOMIC_SEQ_CST);
  }
  __atomic_add_fetch(&s_stub_cancel_count, 1, __ATOMIC_SEQ_CST);
  return SQC_RESULT_OK;
}

/* Stub poll: running at the first poll, then succeeded */
static sqc_result_t
s_stub_poll_running_then_succeeded(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  if (__atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST) == 1) {
    *st = QC_INVOKER_QC_STATUS_RUNNING;
  } else {
    *st = QC_INVOKER_QC_STATUS_SUCCEEDED;
  }
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

static sqc_result_t
s_stub_fetch(qc_invoker_job_t *job, char **result, size_t *result_len) {
  (void)job;
  __atomic_add_fetch(&s_stub_fetch_count, 1, __ATOMIC_SEQ_CST);
  *result = strdup("stub-result");
  *result_len = strlen("stub-result");
  return SQC_RESULT_OK;
}

/* Stub poll: getting the status fails */
static sqc_result_t
s_stub_poll_fail(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  (void)st;
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  *qc_status = NULL;
  return SQC_RESULT_ANY_FAILURES;
}

/* Stub poll: failed on the QC */
static sqc_result_t
s_stub_poll_qc_failed(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  (void)job;
  __atomic_add_fetch(&s_stub_poll_count, 1, __ATOMIC_SEQ_CST);
  *st = QC_INVOKER_QC_STATUS_FAILED;
  *qc_status = NULL;
  return SQC_RESULT_OK;
}

/* Stub fetch: getting the result fails */
static sqc_result_t
s_stub_fetch_fail(qc_invoker_job_t *job, char **result, size_t *result_len) {
  (void)job;
  __atomic_add_fetch(&s_stub_fetch_count, 1, __ATOMIC_SEQ_CST);
  *result = NULL;
  *result_len = 0;
  return SQC_RESULT_ANY_FAILURES;
}

/* Stub submit: fails */
static sqc_result_t
s_stub_submit_fail(qc_invoker_job_t *job, const char **qc_job_id) {
  (void)job;
  *qc_job_id = NULL;
  return SQC_RESULT_ANY_FAILURES;
}

/* Stub cleanup: records the reason and the DB job status at the call */
static void
s_stub_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason) {
  (void)job;
  s_stub_cleanup_reason = reason;
  if (s_stub_ji_ptr != NULL &&
      dbmgr_ji_get_status(s_stub_ji_ptr, &s_stub_cleanup_db_status) != SQC_RESULT_OK) {
    __atomic_store_n(&s_stub_error, true, __ATOMIC_SEQ_CST);
  }
  __atomic_add_fetch(&s_stub_cleanup_count, 1, __ATOMIC_SEQ_CST);
}

void setUp(void) {
  dbmgr_group_info_t gi_ptr = NULL;

  s_saved_qc_ops = s_qc_ops;
  s_stub_ji_ptr = NULL;
  s_stub_poll_count = 0;
  s_stub_cancel_count = 0;
  s_stub_fetch_count = 0;
  s_stub_released = false;
  s_stub_error = false;
  s_stub_cancel_rc = SQC_RESULT_OK;
  s_stub_cleanup_count = 0;
  s_stub_cleanup_reason = QC_INVOKER_CLEANUP_POLL_FAILED;
  s_stub_cleanup_db_status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  s_qc_ops.cleanup = s_stub_cleanup;

  // Only the client of this qc_type is created, at the first job creation
  sqc_rpc_sched_conf_set_qc_type(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);

  remove_db_files("setUp - job_exec_mgr");
  create_db_files("setUp - job_exec_mgr");

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_group_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_job_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));
}

void tearDown(void) {
  // Stop the workers left by a failed test before the DB is finalized
  __atomic_store_n(&s_stub_released, true, __ATOMIC_SEQ_CST);
  s_job_exec_mgr_worker_pool_destroy();

  s_qc_ops = s_saved_qc_ops;

  s_dbmgr_job_info_finalize();
  s_dbmgr_group_info_finalize();
  s_dbmgr_db_finalize();

  remove_db_files("tearDown - job_exec_mgr");
}

/* Create a queued job (cancelled if cancel) */
static dbmgr_job_info_t
s_create_job(sqc_rpc_sched_qc_type_t qc_type, const char *remark, const char *user_token, bool cancel) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", 0, S_QPROGRAM,
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000, qc_type,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        remark, user_token, &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));
  if (cancel) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_cancelled(ji_ptr));
  }

  return ji_ptr;
}

/* Create and start the workers */
static void
s_start_workers(uint32_t max_parallel) {
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_create(max_parallel, false));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_start());
}

/* Create and start the workers with preemption enabled */
static void
s_start_preempt_workers(uint32_t max_parallel) {
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_create(max_parallel, true));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_start());
}

/* Number of running jobs */
static uint32_t
s_count_running(void) {
  uint32_t n;

  (void)sqc_mutex_lock(&s_worker_pool.mtx);
  {
    n = s_worker_pool.running;
  }
  (void)sqc_mutex_unlock(&s_worker_pool.mtx);

  return n;
}

/* Wait until no job is running */
static void
s_wait_no_running(void) {
  for (int i = 0; i < 5000 && s_count_running() > 0; i++) {
    usleep(S_WAIT_STEP_USEC);
  }
  TEST_ASSERT_EQUAL(0, s_count_running());
}

/* Run a job on one worker and wait for it to end */
static void
s_exec_job(dbmgr_job_info_t ji_ptr) {
  s_start_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_wait_slot(0));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    job_exec_mgr_start_job(ji_ptr));
  s_wait_no_running();
  s_job_exec_mgr_worker_pool_destroy();
}

/* Run a new job and return the resulting status */
static sqc_rpc_sched_job_status_t
s_run_job(sqc_rpc_sched_qc_type_t qc_type, const char *remark, const char *user_token, bool cancel) {
  dbmgr_job_info_t ji_ptr = s_create_job(qc_type, remark, user_token, cancel);
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  s_exec_job(ji_ptr);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));

  return status;
}

/* Wait until the stub poll is called n times in total */
static void
s_wait_poll_count(int n) {
  for (int i = 0; i < 5000 && __atomic_load_n(&s_stub_poll_count, __ATOMIC_SEQ_CST) < n; i++) {
    usleep(S_WAIT_STEP_USEC);
  }
  TEST_ASSERT_EQUAL(n, __atomic_load_n(&s_stub_poll_count, __ATOMIC_SEQ_CST));
}

/* Use the stubs that block in poll until released */
static void
s_use_blocking_stubs(void) {
  s_qc_ops.job_get_polling = s_stub_job_get_polling;
  s_qc_ops.submit = s_stub_submit;
  s_qc_ops.poll = s_stub_poll_block;
  s_qc_ops.cancel = s_stub_cancel;
  s_qc_ops.fetch = s_stub_fetch;
}

/* Assert the job status */
static void
s_assert_status(dbmgr_job_info_t ji_ptr, sqc_rpc_sched_job_status_t expected) {
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(expected, status);
}

/* Create a queued job with the priority */
static dbmgr_job_info_t
s_create_job_with_priority(uint8_t priority) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", priority, S_QPROGRAM,
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000, SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "", &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));

  return ji_ptr;
}

/* Use the stubs that keep a job running in a long polling wait */
static void
s_use_long_wait_stubs(void) {
  s_qc_ops.job_get_polling = s_stub_job_get_polling_long;
  s_qc_ops.submit = s_stub_submit;
  s_qc_ops.poll = s_stub_poll_running;
  s_qc_ops.cancel = s_stub_cancel;
  s_qc_ops.fetch = s_stub_fetch;
}

/* Start a low priority job on a preemptible worker and wait for its first poll */
static dbmgr_job_info_t
s_start_low_priority_job(void) {
  dbmgr_job_info_t ji_ptr = s_create_job_with_priority(0);

  s_stub_ji_ptr = ji_ptr;
  s_start_preempt_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_start_job(ji_ptr));
  s_wait_poll_count(1);

  return ji_ptr;
}

/* Run a job with a short polling on the stubs */
static void
s_run_stub_job(void) {
  s_stub_ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
  s_qc_ops.job_get_polling = s_stub_job_get_polling;
  s_exec_job(s_stub_ji_ptr);
}

/* Assert one cleanup for the reason, called after the DB job status was settled and not changing it */
static void
s_assert_cleanup(qc_invoker_cleanup_reason_t reason, sqc_rpc_sched_job_status_t status) {
  TEST_ASSERT_FALSE(s_stub_error);
  TEST_ASSERT_EQUAL(1, s_stub_cleanup_count);
  TEST_ASSERT_EQUAL(reason, s_stub_cleanup_reason);
  TEST_ASSERT_EQUAL(status, s_stub_cleanup_db_status);
  s_assert_status(s_stub_ji_ptr, status);
}

/* Group exec_time_total_msec of grp0 */
static uint64_t
s_group_exec_time_total_msec(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  uint64_t total = 0;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_group_find("grp0", &gi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_get_exec_time_total_msec(gi_ptr, &total));

  return total;
}

/* Assert that no preempted job is handed back */
static void
s_assert_no_preempted_job(void) {
  dbmgr_job_info_t got = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND, job_exec_mgr_get_preempted_job(&got));
  TEST_ASSERT_NULL(got);
}

void test_job_exec_mgr_run_job_dummy_done(void) {
  dbmgr_job_info_t ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  char *result = NULL;
  uint64_t exec_time_msec = 0;

  s_exec_job(ji_ptr);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_DONE, status);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_result(ji_ptr, &result));
  TEST_ASSERT_NOT_NULL(strstr(result, S_DUMMY_RESULT_MESSAGE));

  // The virtual execution time of the dummy job is recorded
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_exec_time_msec(ji_ptr, &exec_time_msec));
  TEST_ASSERT_GREATER_OR_EQUAL(S_DUMMY_EXEC_TIME_MSEC, exec_time_msec);

  free(result);
}

void test_job_exec_mgr_run_job_cancelled_job_skipped(void) {
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_CANCELLED,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", true));
}

void test_job_exec_mgr_run_job_deleted_while_running(void) {
  dbmgr_job_info_t ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  size_t result_len = 0;
  uint64_t exec_time_msec = 0;

  s_stub_ji_ptr = ji_ptr;
  s_qc_ops.job_get_polling = s_stub_job_get_polling;
  s_qc_ops.submit = s_stub_submit;
  s_qc_ops.poll = s_stub_poll_then_delete;
  s_qc_ops.cancel = s_stub_cancel;
  s_qc_ops.fetch = s_stub_fetch;

  s_exec_job(ji_ptr);

  TEST_ASSERT_FALSE(s_stub_error);
  // DELETED is detected as a cancel request: cancelled on the QC, no result saved
  TEST_ASSERT_EQUAL(1, s_stub_poll_count);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_DELETED, status);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_result_len(ji_ptr, &result_len));
  TEST_ASSERT_EQUAL(0, result_len);

  // The execution time until the cancellation is charged
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_exec_time_msec(ji_ptr, &exec_time_msec));
  TEST_ASSERT_GREATER_OR_EQUAL(S_STUB_POLL_SLEEP_USEC / 1000, exec_time_msec);
}

void test_s_job_exec_mgr_is_cancel_requested(void) {
  // DELETED is reached via CANCELLED, so both mean a cancel request
  TEST_ASSERT_TRUE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_CANCELLED));
  TEST_ASSERT_TRUE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_DELETED));

  TEST_ASSERT_FALSE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_QUEUED));
  TEST_ASSERT_FALSE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_RUNNING));
  TEST_ASSERT_FALSE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_DONE));
  TEST_ASSERT_FALSE(s_job_exec_mgr_is_cancel_requested(SQC_RPC_SCHED_JOB_STATUS_ERROR));
}

/* Up to max_parallel jobs run at the same time; a slot is freed when a job ends */
void test_job_exec_mgr_parallel_limit(void) {
  dbmgr_job_info_t jobs[3];

  s_use_blocking_stubs();
  s_start_workers(3);
  for (int i = 0; i < 3; i++) {
    jobs[i] = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_wait_slot(0));
    TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                      job_exec_mgr_start_job(jobs[i]));
  }
  s_wait_poll_count(3);

  // All slots are in use
  TEST_ASSERT_EQUAL(SQC_RESULT_TIMEDOUT, job_exec_mgr_wait_slot(10LL * 1000LL * 1000LL));
  TEST_ASSERT_EQUAL(3, s_count_running());

  __atomic_store_n(&s_stub_released, true, __ATOMIC_SEQ_CST);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_wait_slot(S_WAIT_TIMEOUT_NSEC));
  s_wait_no_running();
  s_job_exec_mgr_worker_pool_destroy();

  for (int i = 0; i < 3; i++) {
    s_assert_status(jobs[i], SQC_RPC_SCHED_JOB_STATUS_DONE);
  }
  TEST_ASSERT_EQUAL(3, s_stub_fetch_count);
}

/* Shutdown interrupts the polling wait; the job is left running in the DB */
void test_job_exec_mgr_shutdown_interrupts_polling_wait(void) {
  dbmgr_job_info_t ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
  size_t result_len = 0;

  s_qc_ops.job_get_polling = s_stub_job_get_polling_long;
  s_qc_ops.submit = s_stub_submit;
  s_qc_ops.poll = s_stub_poll_running;
  s_qc_ops.fetch = s_stub_fetch;

  s_start_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    job_exec_mgr_start_job(ji_ptr));
  s_wait_poll_count(1);

  s_job_exec_mgr_worker_pool_request_stop();
  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_RUNNING);
  TEST_ASSERT_EQUAL(1, s_stub_poll_count);
  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_result_len(ji_ptr, &result_len));
  TEST_ASSERT_EQUAL(0, result_len);
}

/* Destroying the worker pool waits for a running job, which then completes in the DB */
void test_job_exec_mgr_worker_pool_destroy_waits_for_running_job(void) {
  dbmgr_job_info_t ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);

  s_use_blocking_stubs();
  s_qc_ops.poll = s_stub_poll_slow;
  s_start_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    job_exec_mgr_start_job(ji_ptr));
  s_wait_poll_count(1);

  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_DONE);
  TEST_ASSERT_EQUAL(1, s_stub_fetch_count);
}

/* Preemption cancels the QC job, queues the job again, hands it back and frees the slot */
void test_job_exec_mgr_preempt_jobs_requeues_job(void) {
  dbmgr_job_info_t ji_ptr;
  dbmgr_job_info_t got = NULL;
  uint64_t group_total = s_group_exec_time_total_msec();
  uint64_t exec_time_msec = 1;
  size_t qc_job_id_len = 1;
  uint32_t preempted_count = 0;

  s_use_long_wait_stubs();
  ji_ptr = s_start_low_priority_job();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_wait_slot(S_WAIT_TIMEOUT_NSEC));
  TEST_ASSERT_EQUAL(0, s_count_running());

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_get_preempted_job(&got));
  TEST_ASSERT_EQUAL_PTR(ji_ptr, got);
  s_assert_no_preempted_job();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_QUEUED);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_qc_job_id_len(ji_ptr, &qc_job_id_len));
  TEST_ASSERT_EQUAL(0, qc_job_id_len);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_preempted_count(ji_ptr, &preempted_count));
  TEST_ASSERT_EQUAL(1, preempted_count);

  // The preempted run is charged neither to the job nor to the group
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_exec_time_msec(ji_ptr, &exec_time_msec));
  TEST_ASSERT_EQUAL(0, exec_time_msec);
  TEST_ASSERT_EQUAL(group_total, s_group_exec_time_total_msec());
}

/*
 * Jobs at or above below_priority and jobs already requested are skipped
 * a request is dropped if the job ends before its next polling wait
 */
void test_job_exec_mgr_preempt_jobs_skips_high_priority_and_requested(void) {
  dbmgr_job_info_t ji_low = s_create_job_with_priority(SQC_RPC_SCHED_HIGH_PRIORITY_MIN - 1);
  dbmgr_job_info_t ji_high = s_create_job_with_priority(SQC_RPC_SCHED_HIGH_PRIORITY_MIN);

  s_use_blocking_stubs();
  s_start_preempt_workers(2);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_start_job(ji_low));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_start_job(ji_high));
  s_wait_poll_count(2);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));

  // The jobs succeed in the blocked poll, before seeing the request
  __atomic_store_n(&s_stub_released, true, __ATOMIC_SEQ_CST);
  s_wait_no_running();

  s_assert_status(ji_low, SQC_RPC_SCHED_JOB_STATUS_DONE);
  s_assert_status(ji_high, SQC_RPC_SCHED_JOB_STATUS_DONE);
  TEST_ASSERT_EQUAL(0, s_stub_cancel_count);
  s_assert_no_preempted_job();
}

/* Stopping takes precedence over a preemption request, which is returned only once */
void test_job_exec_mgr_wait_interval_result(void) {
  job_exec_mgr_worker_t *worker;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_create(1, true));
  worker = s_worker_pool.workers[0];

  TEST_ASSERT_EQUAL(JOB_EXEC_MGR_WAIT_ELAPSED, s_job_exec_mgr_wait_interval(worker, 1));

  worker->preempt = JOB_EXEC_MGR_PREEMPT_REQUESTED;
  s_worker_pool.stopping = true;
  TEST_ASSERT_EQUAL(JOB_EXEC_MGR_WAIT_STOPPING, s_job_exec_mgr_wait_interval(worker, 1));

  s_worker_pool.stopping = false;
  TEST_ASSERT_EQUAL(JOB_EXEC_MGR_WAIT_PREEMPTED, s_job_exec_mgr_wait_interval(worker, 60 * 1000));
  TEST_ASSERT_EQUAL(JOB_EXEC_MGR_PREEMPT_ACCEPTED, worker->preempt);
  TEST_ASSERT_EQUAL(JOB_EXEC_MGR_WAIT_ELAPSED, s_job_exec_mgr_wait_interval(worker, 1));

  s_job_exec_mgr_worker_pool_destroy();
}

/* A job cancelled by the user before the preemption stays cancelled */
void test_job_exec_mgr_preempt_jobs_after_user_cancel(void) {
  dbmgr_job_info_t ji_ptr;

  s_use_long_wait_stubs();
  ji_ptr = s_start_low_priority_job();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_cancelled(ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_wait_no_running();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_CANCELLED);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  s_assert_no_preempted_job();
}

/* A job cancelled by the user during the cancel on the QC stays cancelled */
void test_job_exec_mgr_preempt_jobs_user_cancel_during_cancel(void) {
  dbmgr_job_info_t ji_ptr;

  s_use_long_wait_stubs();
  s_qc_ops.cancel = s_stub_cancel_with_user_cancel;
  ji_ptr = s_start_low_priority_job();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_wait_no_running();

  TEST_ASSERT_FALSE(s_stub_error);
  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_CANCELLED);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  s_assert_no_preempted_job();
}

/* A cancel failure keeps the result of a QC job that has already succeeded */
void test_job_exec_mgr_preempt_jobs_cancel_fails_after_qc_done(void) {
  dbmgr_job_info_t ji_ptr;

  s_use_long_wait_stubs();
  s_qc_ops.poll = s_stub_poll_running_then_succeeded;
  s_stub_cancel_rc = SQC_RESULT_ANY_FAILURES;
  ji_ptr = s_start_low_priority_job();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_wait_no_running();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_DONE);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  TEST_ASSERT_EQUAL(1, s_stub_fetch_count);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
  s_assert_no_preempted_job();
}

/*
 * Negative test cases
 */

/* A cancel failure with the QC job not finished -> ERROR */
void test_negative_job_exec_mgr_preempt_jobs_cancel_fails(void) {
  dbmgr_job_info_t ji_ptr;

  s_use_long_wait_stubs();
  s_stub_cancel_rc = SQC_RESULT_ANY_FAILURES;
  ji_ptr = s_start_low_priority_job();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_wait_no_running();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_ERROR);
  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_CANCEL_FAILED, SQC_RPC_SCHED_JOB_STATUS_ERROR);
  s_assert_no_preempted_job();
}

/* Polling timed out with the QC job running */
void test_negative_job_exec_mgr_run_job_polling_timed_out(void) {
  s_use_long_wait_stubs();
  s_run_stub_job();

  TEST_ASSERT_EQUAL(10, s_stub_poll_count);
  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_TIMED_OUT, SQC_RPC_SCHED_JOB_STATUS_ERROR);
}

void test_negative_job_exec_mgr_run_job_poll_fails(void) {
  s_use_blocking_stubs();
  s_qc_ops.poll = s_stub_poll_fail;
  s_run_stub_job();

  TEST_ASSERT_EQUAL(1, s_stub_poll_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_POLL_FAILED, SQC_RPC_SCHED_JOB_STATUS_ERROR);
}

void test_negative_job_exec_mgr_run_job_qc_failed(void) {
  s_use_blocking_stubs();
  s_qc_ops.poll = s_stub_poll_qc_failed;
  s_run_stub_job();

  TEST_ASSERT_EQUAL(0, s_stub_fetch_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_QC_FAILED, SQC_RPC_SCHED_JOB_STATUS_ERROR);
}

void test_negative_job_exec_mgr_run_job_fetch_fails(void) {
  s_use_blocking_stubs();
  s_qc_ops.poll = s_stub_poll_slow;
  s_qc_ops.fetch = s_stub_fetch_fail;
  s_run_stub_job();

  TEST_ASSERT_EQUAL(1, s_stub_fetch_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_FETCH_FAILED, SQC_RPC_SCHED_JOB_STATUS_ERROR);
}

/* A job cancelled (and deleted) by the user keeps its status when the cancel on the QC fails */
void test_negative_job_exec_mgr_run_job_user_cancel_fails(void) {
  s_use_blocking_stubs();
  s_qc_ops.poll = s_stub_poll_then_delete;
  s_stub_cancel_rc = SQC_RESULT_ANY_FAILURES;
  s_run_stub_job();

  TEST_ASSERT_EQUAL(1, s_stub_cancel_count);
  s_assert_cleanup(QC_INVOKER_CLEANUP_CANCEL_FAILED, SQC_RPC_SCHED_JOB_STATUS_DELETED);
}

/* Nothing is cleaned up when the submission fails */
void test_negative_job_exec_mgr_run_job_submit_fails_without_cleanup(void) {
  s_use_blocking_stubs();
  s_qc_ops.submit = s_stub_submit_fail;
  s_run_stub_job();

  s_assert_status(s_stub_ji_ptr, SQC_RPC_SCHED_JOB_STATUS_ERROR);
  TEST_ASSERT_EQUAL(0, s_stub_poll_count);
  TEST_ASSERT_EQUAL(0, s_stub_cleanup_count);
}

void test_negative_job_exec_mgr_preempt_jobs_disabled(void) {
  dbmgr_job_info_t ji_ptr = s_create_job_with_priority(0);

  s_use_long_wait_stubs();
  s_start_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, job_exec_mgr_start_job(ji_ptr));
  s_wait_poll_count(1);

  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_RUNNING);
  TEST_ASSERT_EQUAL(0, s_stub_cancel_count);
}

void test_negative_job_exec_mgr_preempt_jobs_after_shutdown(void) {
  dbmgr_job_info_t ji_ptr;

  s_use_long_wait_stubs();
  ji_ptr = s_start_low_priority_job();

  s_job_exec_mgr_worker_pool_request_stop();
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_OPERATIONAL, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_RUNNING);
  TEST_ASSERT_EQUAL(0, s_stub_cancel_count);
}

void test_negative_job_exec_mgr_preempt_not_initialized(void) {
  dbmgr_job_info_t got = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_OPERATIONAL, job_exec_mgr_preempt_jobs(SQC_RPC_SCHED_HIGH_PRIORITY_MIN));
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_OPERATIONAL, job_exec_mgr_get_preempted_job(&got));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, job_exec_mgr_get_preempted_job(NULL));
}

void test_negative_job_exec_mgr_start_job_null(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    job_exec_mgr_start_job(NULL));
}

void test_negative_job_exec_mgr_worker_pool_create_zero(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, s_job_exec_mgr_worker_pool_create(0, false));
}

void test_negative_job_exec_mgr_worker_pool_create_twice(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_job_exec_mgr_worker_pool_create(1, true));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_STATE_TRANSITION, s_job_exec_mgr_worker_pool_create(1, false));
  TEST_ASSERT_TRUE(s_worker_pool.preempt_enabled);
  s_job_exec_mgr_worker_pool_destroy();
}

void test_negative_job_exec_mgr_start_job_without_slot(void) {
  dbmgr_job_info_t ji_running = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);
  dbmgr_job_info_t ji_waiting = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);

  s_use_blocking_stubs();
  s_start_workers(1);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    job_exec_mgr_start_job(ji_running));
  s_wait_poll_count(1);

  TEST_ASSERT_EQUAL(SQC_RESULT_BUSY,
                    job_exec_mgr_start_job(ji_waiting));
  TEST_ASSERT_EQUAL(SQC_RESULT_TIMEDOUT, job_exec_mgr_wait_slot(0));

  __atomic_store_n(&s_stub_released, true, __ATOMIC_SEQ_CST);
  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_running, SQC_RPC_SCHED_JOB_STATUS_DONE);
  s_assert_status(ji_waiting, SQC_RPC_SCHED_JOB_STATUS_QUEUED);
}

void test_negative_job_exec_mgr_start_job_after_shutdown(void) {
  dbmgr_job_info_t ji_ptr = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "", false);

  s_start_workers(1);
  s_job_exec_mgr_worker_pool_request_stop();

  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_OPERATIONAL, job_exec_mgr_wait_slot(0));
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_OPERATIONAL,
                    job_exec_mgr_start_job(ji_ptr));
  s_job_exec_mgr_worker_pool_destroy();

  s_assert_status(ji_ptr, SQC_RPC_SCHED_JOB_STATUS_QUEUED);
}

void test_negative_job_exec_mgr_run_job_dummy_fail(void) {
  // "fail" in remark makes the dummy job fail
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "fail", "", false));
}

void test_negative_job_exec_mgr_run_job_unsupported_qc_type(void) {
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_RQC_REST, "remark", "", false));
}

void test_negative_job_exec_mgr_run_job_oqtopus_user_token_missing(void) {
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN, "remark", "", false));
}

void test_negative_job_exec_mgr_run_job_slurm_user_token_missing(void) {
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN, "remark", "", false));
}

void test_negative_job_exec_mgr_run_job_oqtopus_submit_fails(void) {
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, "remark", "", false));
}

void test_negative_job_exec_mgr_run_job_client_unavailable(void) {
  // No client for a qc_type other than the configured one
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_ERROR,
                    s_run_job(SQC_RPC_SCHED_QC_TYPE_IBM_DACC, "remark", "", false));
}
