#include <sys/stat.h>
#include <unistd.h>

#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_group_info.c"
#include "dbmgr_job_info.c"
#include "dbmgr_user_group_info.c"
#include "dbmgr_weight_info.c"

#include "job_sched.c"

#include "dbmgr_db_common.c"

#define S_QPROGRAM "qprogram-data"

// Stub state of job_exec_mgr and the scheduling algorithm
static sqc_result_t s_stub_wait_slot_rc;
static dbmgr_job_info_t s_stub_next_job;
static sqc_result_t s_stub_start_rc;
static int s_stub_select_count;
static uint8_t s_stub_min_priority;
static int s_stub_start_count;
#define S_STUB_PREEMPTED_MAX 4
#define S_SUBMIT_GROUP_TOTAL_MSEC 5000
static dbmgr_job_info_t s_stub_preempted[S_STUB_PREEMPTED_MAX];
static int s_stub_preempted_count;
static int s_stub_preempted_taken;
static dbmgr_job_info_t s_stub_requeued[S_STUB_PREEMPTED_MAX];
static int s_stub_requeue_count;
static sqc_result_t s_stub_requeue_rc;
static bool s_stub_has_queued;
static int s_stub_has_queued_count;
static uint8_t s_stub_has_queued_min_priority;
static sqc_result_t s_stub_preempt_rc;
static int s_stub_preempt_count;
static uint8_t s_stub_preempt_below_priority;
static sqc_result_t s_stub_submit_rc;
static bool s_stub_submit_cancels_job;
static int s_stub_submit_count;
// Job state seen by the scheduling algorithm at submission
static sqc_rpc_sched_job_status_t s_stub_submit_status;
static uint64_t s_stub_submit_estimate_msec;
static uint64_t s_stub_submit_group_total_msec;

/* Group exec_time_total_msec of grp1 */
static uint64_t
s_submit_group_total_msec(void) {
  dbmgr_group_info_t gi_ptr = NULL;
  uint64_t total = 0;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_group_find("grp1", &gi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_get_exec_time_total_msec(gi_ptr, &total));

  return total;
}

/*
 * stubs
 */

sqc_result_t
job_exec_mgr_wait_slot(sqc_chrono_t nsec) {
  (void)nsec;
  return s_stub_wait_slot_rc;
}

sqc_result_t
job_exec_mgr_start_job(dbmgr_job_info_t ji_ptr) {
  (void)ji_ptr;
  s_stub_start_count++;
  return s_stub_start_rc;
}

sqc_result_t
job_exec_mgr_preempt_jobs(uint8_t below_priority) {
  s_stub_preempt_count++;
  s_stub_preempt_below_priority = below_priority;
  return s_stub_preempt_rc;
}

sqc_result_t
job_exec_mgr_get_preempted_job(dbmgr_job_info_t *ji_ptr) {
  if (s_stub_preempted_taken >= s_stub_preempted_count) {
    *ji_ptr = NULL;
    return SQC_RESULT_NOT_FOUND;
  }
  *ji_ptr = s_stub_preempted[s_stub_preempted_taken++];
  return SQC_RESULT_OK;
}

sqc_result_t
job_sched_scheduling_algo_requeue(const dbmgr_job_info_t ji_ptr) {
  if (s_stub_requeue_count < S_STUB_PREEMPTED_MAX) {
    s_stub_requeued[s_stub_requeue_count] = ji_ptr;
  }
  s_stub_requeue_count++;
  return s_stub_requeue_rc;
}

bool
job_sched_scheduling_algo_has_queued(uint8_t min_priority) {
  s_stub_has_queued_count++;
  s_stub_has_queued_min_priority = min_priority;
  return s_stub_has_queued;
}

sqc_result_t
job_sched_scheduling_algo_initialize(void) {
  return SQC_RESULT_OK;
}

void
job_sched_scheduling_algo_finalize(void) {
}

sqc_result_t
job_sched_scheduling_algo_submit(const dbmgr_job_info_t ji_ptr) {
  s_stub_submit_count++;
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &s_stub_submit_status));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_get_exec_time_estimate_msec(ji_ptr, &s_stub_submit_estimate_msec));
  s_stub_submit_group_total_msec = s_submit_group_total_msec();

  if (s_stub_submit_cancels_job == true) {
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_cancelled(ji_ptr));
  }

  return s_stub_submit_rc;
}

sqc_result_t
job_sched_scheduling_algo_select_next(uint8_t min_priority, dbmgr_job_info_t *ji_ptr) {
  s_stub_select_count++;
  s_stub_min_priority = min_priority;
  *ji_ptr = s_stub_next_job;
  if (s_stub_next_job == NULL) {
    return SQC_RESULT_NOT_FOUND;
  }
  return SQC_RESULT_OK;
}

/*
 * helpers
 */

/* Create a queued job with the priority */
static dbmgr_job_info_t
s_create_job(uint8_t priority) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", "grp0", priority, S_QPROGRAM,
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                                        SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        "remark", "", &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));

  return ji_ptr;
}

/* Dispatch a job of the priority and assert it is selected from all priorities and started */
static void
s_assert_dispatch(uint8_t priority) {
  s_stub_next_job = s_create_job(priority);
  s_stub_start_count = 0;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(0, s_stub_min_priority);
  TEST_ASSERT_EQUAL(1, s_stub_start_count);
}

/* Assert the job is queued in the DB */
static void
s_assert_status_queued(dbmgr_job_info_t ji_ptr) {
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);
}

/* Submit a job to grp1 (priority 0 has no weight in the test DB); free the job ID after use */
static sqc_result_t
s_submit_job(char **job_id) {
  sqc_result_t rc;
  char *reply_msg = NULL;

  rc = job_sched_submit_job("user1", "grp1", 1, S_QPROGRAM, SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000,
                            SQC_RPC_SCHED_QC_TYPE_DUMMY, SQC_RPC_SCHED_TRANSPILER_NORMAL,
                            "remark", "", job_id, &reply_msg);
  free(reply_msg);

  return rc;
}

/* Assert the failed submission left the job record in the status and the group total unchanged */
static void
s_assert_submit_failed(const char *job_id, sqc_rpc_sched_job_status_t expected_status) {
  dbmgr_job_info_t ji_ptr = NULL;
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  TEST_ASSERT_EQUAL(1, s_stub_submit_count);
  TEST_ASSERT_NOT_NULL(job_id);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_job_find(job_id, &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(expected_status, status);
  TEST_ASSERT_EQUAL_UINT64(S_SUBMIT_GROUP_TOTAL_MSEC, s_submit_group_total_msec());
}

void setUp(void) {
  dbmgr_group_info_t gi_ptr = NULL;

  s_stub_wait_slot_rc = SQC_RESULT_OK;
  s_stub_next_job = NULL;
  s_stub_start_rc = SQC_RESULT_OK;
  s_stub_select_count = 0;
  s_stub_min_priority = UINT8_MAX;
  s_stub_start_count = 0;
  memset(s_stub_preempted, 0, sizeof(s_stub_preempted));
  s_stub_preempted_count = 0;
  s_stub_preempted_taken = 0;
  memset(s_stub_requeued, 0, sizeof(s_stub_requeued));
  s_stub_requeue_count = 0;
  s_stub_requeue_rc = SQC_RESULT_OK;
  s_stub_has_queued = false;
  s_stub_has_queued_count = 0;
  s_stub_has_queued_min_priority = UINT8_MAX;
  s_stub_preempt_rc = SQC_RESULT_OK;
  s_stub_preempt_count = 0;
  s_stub_preempt_below_priority = UINT8_MAX;
  s_stub_submit_rc = SQC_RESULT_OK;
  s_stub_submit_cancels_job = false;
  s_stub_submit_count = 0;
  s_stub_submit_status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  s_stub_submit_estimate_msec = 0;
  s_stub_submit_group_total_msec = 0;

  remove_db_files("setUp - job_sched");
  create_db_files("setUp - job_sched");

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_group_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_job_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));

  // For job_sched_submit_job()
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_weight_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_user_group_info_initialize());
  gi_ptr = NULL;
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_gi_create_group("grp1", UINT32_MAX, S_SUBMIT_GROUP_TOTAL_MSEC, &gi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ugi_add_user_to_group("user1", "grp1"));
  sqc_rpc_sched_conf_set_qc_type(SQC_RPC_SCHED_QC_TYPE_DUMMY);
}

void tearDown(void) {
  s_dbmgr_user_group_info_finalize();
  s_dbmgr_weight_info_finalize();
  s_dbmgr_job_info_finalize();
  s_dbmgr_group_info_finalize();
  s_dbmgr_db_finalize();

  remove_db_files("tearDown - job_sched");
}

/*
 * tests
 */

/* A free slot: a low priority job is selected from all priorities and started */
void test_job_sched_dispatch_low_priority_job(void) {
  s_assert_dispatch(0);
}

/* A free slot: a high priority job is selected from all priorities and started */
void test_job_sched_dispatch_high_priority_job(void) {
  s_assert_dispatch(SQC_RPC_SCHED_MAX_PRIORITY);

  // A free slot never preempts
  TEST_ASSERT_EQUAL(0, s_stub_has_queued_count);
  TEST_ASSERT_EQUAL(0, s_stub_preempt_count);
}

/* Preempted jobs are all requeued in the handed-back order before a job is started */
void test_job_sched_dispatch_requeues_preempted_jobs(void) {
  s_stub_preempted[0] = s_create_job(0);
  s_stub_preempted[1] = s_create_job(1);
  s_stub_preempted_count = 2;
  s_stub_wait_slot_rc = SQC_RESULT_TIMEDOUT;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(2, s_stub_requeue_count);
  TEST_ASSERT_EQUAL_PTR(s_stub_preempted[0], s_stub_requeued[0]);
  TEST_ASSERT_EQUAL_PTR(s_stub_preempted[1], s_stub_requeued[1]);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* No free slot and a high priority job queued: lower priority jobs are preempted */
void test_job_sched_dispatch_preempts_for_high_priority_job(void) {
  s_stub_wait_slot_rc = SQC_RESULT_TIMEDOUT;
  s_stub_has_queued = true;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_HIGH_PRIORITY_MIN, s_stub_has_queued_min_priority);
  TEST_ASSERT_EQUAL(1, s_stub_preempt_count);
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_HIGH_PRIORITY_MIN, s_stub_preempt_below_priority);
  TEST_ASSERT_EQUAL(0, s_stub_select_count);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* No free slot and no high priority job: nothing is preempted */
void test_job_sched_dispatch_no_preempt_without_high_priority_job(void) {
  s_stub_wait_slot_rc = SQC_RESULT_TIMEDOUT;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(1, s_stub_has_queued_count);
  TEST_ASSERT_EQUAL(0, s_stub_preempt_count);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* A free slot and no queued job: nothing is started */
void test_job_sched_dispatch_no_job(void) {
  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(1, s_stub_select_count);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* No free slot: no job is selected */
void test_negative_job_sched_dispatch_wait_slot_timedout(void) {
  s_stub_wait_slot_rc = SQC_RESULT_TIMEDOUT;
  s_stub_next_job = s_create_job(0);

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(0, s_stub_select_count);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* Preemption disabled for the QC: nothing else is done */
void test_negative_job_sched_dispatch_preempt_unsupported(void) {
  s_stub_wait_slot_rc = SQC_RESULT_TIMEDOUT;
  s_stub_has_queued = true;
  s_stub_preempt_rc = SQC_RESULT_UNSUPPORTED;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(1, s_stub_preempt_count);
  TEST_ASSERT_EQUAL(0, s_stub_select_count);
  TEST_ASSERT_EQUAL(0, s_stub_start_count);
}

/* Stopping: neither preempted nor started */
void test_negative_job_sched_dispatch_not_operational(void) {
  s_stub_wait_slot_rc = SQC_RESULT_NOT_OPERATIONAL;
  s_stub_has_queued = true;

  s_job_sched_dispatch();

  TEST_ASSERT_EQUAL(0, s_stub_preempt_count);
  TEST_ASSERT_EQUAL(0, s_stub_select_count);
}

/* A requeue failure goes on with the next preempted job; the job stays queued in the DB */
void test_negative_job_sched_dispatch_requeue_failed(void) {
  s_stub_preempted[0] = s_create_job(0);
  s_stub_preempted[1] = s_create_job(0);
  s_stub_preempted_count = 2;
  s_stub_requeue_rc = SQC_RESULT_ANY_FAILURES;

  s_assert_dispatch(0);

  TEST_ASSERT_EQUAL(2, s_stub_requeue_count);
  s_assert_status_queued(s_stub_preempted[0]);
}

/* A start failure leaves the job queued in the DB */
void test_negative_job_sched_dispatch_start_failed(void) {
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;

  s_stub_start_rc = SQC_RESULT_BUSY;
  s_assert_dispatch(0);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(s_stub_next_job, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);
}

/* The job is QUEUED and its estimated time is charged before it is enqueued */
void test_job_sched_submit_job_is_ready_before_enqueue(void) {
  char *job_id = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_submit_job(&job_id));
  TEST_ASSERT_NOT_NULL(job_id);
  free(job_id);

  TEST_ASSERT_EQUAL(1, s_stub_submit_count);
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, s_stub_submit_status);
  TEST_ASSERT_TRUE(s_stub_submit_estimate_msec > 0);
  TEST_ASSERT_EQUAL_UINT64(S_SUBMIT_GROUP_TOTAL_MSEC + s_stub_submit_estimate_msec,
                           s_stub_submit_group_total_msec);

  // Not charged twice
  TEST_ASSERT_EQUAL_UINT64(s_stub_submit_group_total_msec, s_submit_group_total_msec());
}

/* An enqueue failure is returned; the job becomes ERROR and the estimated time is returned */
void test_negative_job_sched_submit_job_enqueue_failed(void) {
  char *job_id = NULL;

  s_stub_submit_rc = SQC_RESULT_TIMEDOUT;

  TEST_ASSERT_EQUAL(SQC_RESULT_TIMEDOUT, s_submit_job(&job_id));
  s_assert_submit_failed(job_id, SQC_RPC_SCHED_JOB_STATUS_ERROR);
  free(job_id);
}

/* An enqueue failure of a job cancelled meanwhile is still returned; the job stays CANCELLED */
void test_negative_job_sched_submit_job_cancelled_and_enqueue_failed(void) {
  char *job_id = NULL;

  s_stub_submit_rc = SQC_RESULT_TIMEDOUT;
  s_stub_submit_cancels_job = true;

  TEST_ASSERT_EQUAL(SQC_RESULT_TIMEDOUT, s_submit_job(&job_id));
  s_assert_submit_failed(job_id, SQC_RPC_SCHED_JOB_STATUS_CANCELLED);
  free(job_id);
}
