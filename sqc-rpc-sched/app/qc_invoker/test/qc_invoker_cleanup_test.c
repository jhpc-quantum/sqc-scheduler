#include "unity.h"

#include "rexapis.h"

static int
s_stub_cancel_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err);

static int
s_stub_delete_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err);

// Replace the rex-apis calls in the sources included below
#define rexapis_cancel_job s_stub_cancel_job
#define rexapis_delete_job s_stub_delete_job

#include "qc_invoker.c"
#include "qc_invoker_driver.c"
#include "qc_invoker_rexapis.c"
#include "qc_invoker_slurm_driver.c"
#include "qc_invoker_oqtopus_driver.c"
#include "qc_invoker_ibm_dacc_driver.c"
#include "qc_invoker_dummy_driver.c"

#define S_CALLS_SIZE 16

static char s_job_id[] = "job-id";
static char s_token[] = "token";
static char s_qc_job_id[] = "qc-job-id";

// Calls in order: 'C' for cancel, 'D' for delete
static char s_stub_calls[S_CALLS_SIZE];
static int s_stub_cancel_ret = REXAPIS_RESULT_OK;
static int s_stub_delete_ret = REXAPIS_RESULT_OK;

/* Record a call */
static void
s_stub_record(char call, const char *token, const char *qc_job_id) {
  size_t len = strlen(s_stub_calls);

  TEST_ASSERT_LESS_THAN(S_CALLS_SIZE - 1, len);
  TEST_ASSERT_EQUAL_STRING(s_token, token);
  TEST_ASSERT_EQUAL_STRING(s_qc_job_id, qc_job_id);
  s_stub_calls[len] = call;
}

static int
s_stub_cancel_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err) {
  (void)cli;
  (void)err;
  s_stub_record('C', token, qc_job_id);
  return s_stub_cancel_ret;
}

static int
s_stub_delete_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err) {
  (void)cli;
  (void)err;
  s_stub_record('D', token, qc_job_id);
  return s_stub_delete_ret;
}

void setUp(void) {
  memset(s_stub_calls, 0, sizeof(s_stub_calls));
  s_stub_cancel_ret = REXAPIS_RESULT_OK;
  s_stub_delete_ret = REXAPIS_RESULT_OK;
}

void tearDown(void) {
}

/* Clean up a job of qc_type and assert the calls */
static void
s_assert_cleanup(sqc_rpc_sched_qc_type_t qc_type, qc_invoker_cleanup_reason_t reason, const char *expected) {
  qc_invoker_job_t job = {
    .driver = qc_invoker_get_driver(qc_type),
    .job_id = s_job_id,
    .qc_type = qc_type,
    .token = s_token,
    .qc_job_id = s_qc_job_id,
  };

  memset(s_stub_calls, 0, sizeof(s_stub_calls));
  qc_invoker_cleanup(&job, reason);
  TEST_ASSERT_EQUAL_STRING(expected, s_stub_calls);
}

/* A successful cancel has deleted the job in rex-apis, so no delete follows */
void test_qc_invoker_cleanup_ibm_dacc(void) {
  const sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_IBM_DACC;

  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_POLL_FAILED, "C");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_TIMED_OUT, "C");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_QC_FAILED, "C");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_FETCH_FAILED, "D");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_CANCEL_FAILED, "D");
}

/* Only a job that may be running is cancelled; never deleted */
void test_qc_invoker_cleanup_oqtopus_slurm(void) {
  static const sqc_rpc_sched_qc_type_t qc_types[] = {
    SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN,
    SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN,
    SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN,
    SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
    SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN,
  };

  for (size_t i = 0; i < sizeof(qc_types) / sizeof(qc_types[0]); i++) {
    s_assert_cleanup(qc_types[i], QC_INVOKER_CLEANUP_POLL_FAILED, "C");
    s_assert_cleanup(qc_types[i], QC_INVOKER_CLEANUP_TIMED_OUT, "C");
    s_assert_cleanup(qc_types[i], QC_INVOKER_CLEANUP_QC_FAILED, "");
    s_assert_cleanup(qc_types[i], QC_INVOKER_CLEANUP_FETCH_FAILED, "");
    s_assert_cleanup(qc_types[i], QC_INVOKER_CLEANUP_CANCEL_FAILED, "");
  }
}

void test_qc_invoker_cleanup_dummy_does_nothing(void) {
  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_DUMMY, QC_INVOKER_CLEANUP_TIMED_OUT, "");
  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL, QC_INVOKER_CLEANUP_TIMED_OUT, "");
}

/*
 * Negative test cases
 */

/* A failed cancel is followed by one delete, whose failure is only logged */
void test_negative_qc_invoker_cleanup_ibm_dacc_cancel_fails(void) {
  const sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_IBM_DACC;

  s_stub_cancel_ret = REXAPIS_RESULT_RUNTIME_ERROR;
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_POLL_FAILED, "CD");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_TIMED_OUT, "CD");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_QC_FAILED, "CD");

  s_stub_delete_ret = REXAPIS_RESULT_RUNTIME_ERROR;
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_TIMED_OUT, "CD");
  s_assert_cleanup(qc_type, QC_INVOKER_CLEANUP_FETCH_FAILED, "D");
}

void test_negative_qc_invoker_cleanup_oqtopus_slurm_cancel_fails(void) {
  s_stub_cancel_ret = REXAPIS_RESULT_RUNTIME_ERROR;
  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, QC_INVOKER_CLEANUP_TIMED_OUT, "C");
  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, QC_INVOKER_CLEANUP_TIMED_OUT, "C");
}

void test_negative_qc_invoker_cleanup_unknown_reason(void) {
  const qc_invoker_cleanup_reason_t reason =
      (qc_invoker_cleanup_reason_t) (QC_INVOKER_CLEANUP_CANCEL_FAILED + 1);

  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_IBM_DACC, reason, "");
  s_assert_cleanup(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, reason, "");
}

void test_negative_qc_invoker_cleanup_no_job(void) {
  qc_invoker_job_t job = {
    .driver = qc_invoker_get_ibm_dacc_driver(),
    .job_id = s_job_id,
    .qc_type = SQC_RPC_SCHED_QC_TYPE_IBM_DACC,
    .token = s_token,
    .qc_job_id = NULL,
  };

  // NULL is ignored, and so is a job without a QC job ID
  qc_invoker_cleanup(NULL, QC_INVOKER_CLEANUP_TIMED_OUT);
  qc_invoker_cleanup(&job, QC_INVOKER_CLEANUP_TIMED_OUT);
  TEST_ASSERT_EQUAL_STRING("", s_stub_calls);
}
