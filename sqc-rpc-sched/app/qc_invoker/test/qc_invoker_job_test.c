#include <sys/stat.h>
#include <unistd.h>

#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_group_info.c"
#include "dbmgr_job_info.c"

#include "qc_invoker.c"
#include "qc_invoker_driver.c"
#include "qc_invoker_rexapis.c"
#include "qc_invoker_slurm_driver.c"
#include "qc_invoker_oqtopus_driver.c"
#include "qc_invoker_ibm_dacc_driver.c"
#include "qc_invoker_dummy_driver.c"

#include "dbmgr_db_common.c"

// Not JSON, so rex-apis rejects it before sending any request
#define S_QPROGRAM "qprogram-data"
#define S_USER_TOKEN "user-token"

static const qc_invoker_rexapis_conf_t s_slurm_test_conf = {
  .base_url = "test-dummy-url",
  .slurm_system = "dummy-system",
};

static const qc_invoker_rexapis_conf_t s_oqtopus_test_conf = {
  .base_url = "test-dummy-url",
};

void setUp(void) {
  dbmgr_group_info_t gi_ptr = NULL;

  // Only the client of this qc_type is created, at the first job creation
  sqc_rpc_sched_conf_set_qc_type(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);

  remove_db_files("setUp - qc_invoker_job");
  create_db_files("setUp - qc_invoker_job");

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_group_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_job_info_initialize());
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_gi_create_group("grp0", 0, 0, &gi_ptr));
}

void tearDown(void) {
  s_dbmgr_job_info_finalize();
  s_dbmgr_group_info_finalize();
  s_dbmgr_db_finalize();

  remove_db_files("tearDown - qc_invoker_job");
}

/* Create a queued job of a group in dbmgr */
static dbmgr_job_info_t
s_create_db_job_in_group(const char *group_id, sqc_rpc_sched_qc_type_t qc_type,
                         const char *remark, const char *user_token) {
  dbmgr_job_info_t ji_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_ji_create_job("user1", group_id, 0, S_QPROGRAM,
                                        SQC_RPC_SCHED_CIRCUIT_FMT_QIR, 1000, qc_type,
                                        SQC_RPC_SCHED_TRANSPILER_NORMAL,
                                        remark, user_token, &ji_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_set_job_status_queued(ji_ptr));

  return ji_ptr;
}

/* Create a queued job in dbmgr */
static dbmgr_job_info_t
s_create_db_job(sqc_rpc_sched_qc_type_t qc_type, const char *remark, const char *user_token) {
  return s_create_db_job_in_group("grp0", qc_type, remark, user_token);
}

/* Create a job for the QC from a new queued job */
static qc_invoker_job_t *
s_create_job(sqc_rpc_sched_qc_type_t qc_type, const char *remark, const char *user_token) {
  qc_invoker_job_t *job = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    qc_invoker_job_create(s_create_db_job(qc_type, remark, user_token), &job));
  TEST_ASSERT_NOT_NULL(job);

  return job;
}

void test_qc_invoker_job_create_copies_job_info(void) {
  dbmgr_job_info_t ji_ptr = s_create_db_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "");
  sqc_rpc_sched_job_status_t status = SQC_RPC_SCHED_JOB_STATUS_UNKNOWN;
  qc_invoker_job_t *job = NULL;
  char *job_id = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_job_create(ji_ptr, &job));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_job_id(ji_ptr, &job_id));

  TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver(), job->driver);
  TEST_ASSERT_EQUAL_STRING(job_id, job->job_id);
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_QC_TYPE_DUMMY, job->qc_type);
  TEST_ASSERT_EQUAL_STRING(S_QPROGRAM, job->qprogram);
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_CIRCUIT_FMT_QIR, job->circuit_fmt);
  TEST_ASSERT_EQUAL(1000, job->shots);
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_TRANSPILER_NORMAL, job->transpiler);
  TEST_ASSERT_EQUAL_STRING("remark", job->remark);
  TEST_ASSERT_NULL(job->token);
  TEST_ASSERT_NULL(job->account);
  TEST_ASSERT_NULL(job->qc_job_id);

  // Read only: the job status is unchanged
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_ji_get_status(ji_ptr, &status));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_JOB_STATUS_QUEUED, status);

  free(job_id);
  qc_invoker_job_destroy(job);
}

void test_qc_invoker_job_create_oqtopus_token(void) {
  qc_invoker_job_t *job = NULL;

  // system
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_STRING(OQTOPUS_REST_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }

  // user
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_STRING(S_USER_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }

  // both, with a user token
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_STRING(S_USER_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }

  // both, without a user token
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN, "remark", "");
    TEST_ASSERT_EQUAL_STRING(OQTOPUS_REST_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }
}

void test_qc_invoker_job_create_slurm_token(void) {
  qc_invoker_job_t *job = NULL;

  // system
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_slurm_driver(), job->driver);
    TEST_ASSERT_EQUAL_STRING(SLURM_REST_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }

  // user
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_slurm_driver(), job->driver);
    TEST_ASSERT_EQUAL_STRING(S_USER_TOKEN, job->token);
    qc_invoker_job_destroy(job);
  }
}

void test_qc_invoker_job_create_slurm_account(void) {
  qc_invoker_job_t *job = NULL;

  // system: the fixed account is used
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_STRING(SLURM_REST_ACCOUNT, job->account);
    qc_invoker_job_destroy(job);
  }

  // system, with the default group
  {
    job = NULL;
    TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                      qc_invoker_job_create(s_create_db_job_in_group(SQC_RPC_SCHED_DEFAULT_GROUP_ID,
                                                                     SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                                                     "remark", ""), &job));
    TEST_ASSERT_EQUAL_STRING(SLURM_REST_ACCOUNT, job->account);
    qc_invoker_job_destroy(job);
  }

  // user: the group ID is used
  {
    job = s_create_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN, "remark", S_USER_TOKEN);
    TEST_ASSERT_EQUAL_STRING("grp0", job->account);
    qc_invoker_job_destroy(job);
  }
}

void test_qc_invoker_job_get_polling(void) {
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, "remark", "");
  uint32_t interval_msec = 0;
  uint32_t max_count = 0;

  qc_invoker_job_get_polling(job, &interval_msec, &max_count);
  TEST_ASSERT_EQUAL(OQTOPUS_REST_POLLING_INTERVAL, interval_msec);
  TEST_ASSERT_EQUAL(OQTOPUS_REST_MAX_POLLING_COUNT, max_count);

  qc_invoker_job_destroy(job);
}

void test_qc_invoker_dummy_job(void) {
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "");
  const char *qc_job_id = "not-null";
  qc_invoker_qc_status_t st = QC_INVOKER_QC_STATUS_RUNNING;
  char *qc_status = NULL;
  char *result = NULL;
  size_t result_len = 0;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_submit(job, &qc_job_id));
  TEST_ASSERT_NULL(qc_job_id);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_poll(job, &st, &qc_status));
  TEST_ASSERT_EQUAL(QC_INVOKER_QC_STATUS_SUCCEEDED, st);
  TEST_ASSERT_NULL(qc_status);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_fetch(job, &result, &result_len));
  TEST_ASSERT_EQUAL_STRING(DUMMY_RESULT, result);
  TEST_ASSERT_EQUAL(strlen(DUMMY_RESULT), result_len);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_cancel(job));

  free(result);
  qc_invoker_job_destroy(job);
}

void test_qc_invoker_rexapis_initialize_twice(void) {
  // OQTOPUS does not validate its settings when creating a client, so dummy values work
  const sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;
  rexapis_client_t *first = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_rexapis_initialize(qc_type, &s_oqtopus_test_conf));
  first = s_rexapis_clients[qc_type];
  TEST_ASSERT_NOT_NULL(first);

  // The existing client is kept
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_rexapis_initialize(qc_type, &s_oqtopus_test_conf));
  TEST_ASSERT_EQUAL_PTR(first, s_rexapis_clients[qc_type]);
}

void test_qc_invoker_finalize_destroys_client(void) {
  const sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;

  // Getting a driver initializes the configured qc_type on first use
  (void)s_qc_invoker_get_driver(qc_type);
  TEST_ASSERT_NOT_NULL(s_rexapis_clients[qc_type]);

  qc_invoker_finalize();
  TEST_ASSERT_NULL(s_rexapis_clients[qc_type]);

  // Finalizing twice does nothing
  qc_invoker_finalize();
  TEST_ASSERT_NULL(s_rexapis_clients[qc_type]);

  // Restore the client for the other tests; pthread_once does not run again
  s_qc_invoker_init_driver();
  TEST_ASSERT_NOT_NULL(s_rexapis_clients[qc_type]);
}

/*
 * Negative test cases
 */

void test_negative_qc_invoker_job_create_null_args(void) {
  qc_invoker_job_t *job = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_job_create(NULL, &job));
  TEST_ASSERT_NULL(job);
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_job_create(s_create_db_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", ""),
                                          NULL));
}

void test_negative_qc_invoker_job_create_unsupported_qc_type(void) {
  qc_invoker_job_t *job = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    qc_invoker_job_create(s_create_db_job(SQC_RPC_SCHED_QC_TYPE_RQC_REST, "remark", ""),
                                          &job));
  TEST_ASSERT_NULL(job);
}

void test_negative_qc_invoker_job_create_oqtopus_user_token_missing(void) {
  qc_invoker_job_t *job = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_ANY_FAILURES,
                    qc_invoker_job_create(s_create_db_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN,
                                                          "remark", ""), &job));
  TEST_ASSERT_NULL(job);
}

void test_negative_qc_invoker_job_create_slurm_user_token_missing(void) {
  qc_invoker_job_t *job = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_ANY_FAILURES,
                    qc_invoker_job_create(s_create_db_job(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN,
                                                          "remark", ""), &job));
  TEST_ASSERT_NULL(job);
}

void test_negative_qc_invoker_job_create_slurm_user_default_group(void) {
  qc_invoker_job_t *job = NULL;

  // The default group is not a Slurm account
  TEST_ASSERT_EQUAL(SQC_RESULT_ANY_FAILURES,
                    qc_invoker_job_create(s_create_db_job_in_group(SQC_RPC_SCHED_DEFAULT_GROUP_ID,
                                                                   SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN,
                                                                   "remark", S_USER_TOKEN), &job));
  TEST_ASSERT_NULL(job);
}

void test_negative_qc_invoker_submit_oqtopus_rejected(void) {
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, "remark", "");
  const char *qc_job_id = NULL;

  // rex-apis rejects the non-JSON qprogram before sending any request
  TEST_ASSERT_NOT_EQUAL(SQC_RESULT_OK, qc_invoker_submit(job, &qc_job_id));
  TEST_ASSERT_NULL(qc_job_id);

  qc_invoker_job_destroy(job);
}

void test_negative_qc_invoker_submit_client_unavailable(void) {
  // No client for a qc_type other than the configured one
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_IBM_DACC, "remark", "");
  const char *qc_job_id = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED, qc_invoker_submit(job, &qc_job_id));
  TEST_ASSERT_NULL(qc_job_id);

  qc_invoker_job_destroy(job);
}

void test_negative_qc_invoker_dummy_job_fail(void) {
  // "fail" in remark makes the dummy job fail
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "fail", "");
  qc_invoker_qc_status_t st = QC_INVOKER_QC_STATUS_RUNNING;
  char *qc_status = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_poll(job, &st, &qc_status));
  TEST_ASSERT_EQUAL(QC_INVOKER_QC_STATUS_FAILED, st);

  qc_invoker_job_destroy(job);
}

void test_negative_qc_invoker_job_null_args(void) {
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_DUMMY, "remark", "");
  const char *qc_job_id = NULL;
  qc_invoker_qc_status_t st = QC_INVOKER_QC_STATUS_RUNNING;
  char *qc_status = NULL;
  char *result = NULL;
  size_t result_len = 0;

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_submit(NULL, &qc_job_id));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_submit(job, NULL));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_poll(NULL, &st, &qc_status));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_poll(job, NULL, &qc_status));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_poll(job, &st, NULL));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_cancel(NULL));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_fetch(NULL, &result, &result_len));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_fetch(job, NULL, &result_len));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_fetch(job, &result, NULL));

  // NULL is ignored
  qc_invoker_job_destroy(NULL);
  qc_invoker_job_destroy(job);
}

void test_negative_qc_invoker_rexapis_initialize_invalid_args(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_rexapis_initialize(SQC_RPC_SCHED_QC_TYPE_NUM,
                                                  &s_slurm_test_conf));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_rexapis_initialize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, NULL));
}

void test_negative_qc_invoker_rexapis_initialize_slurm_without_system(void) {
  static const qc_invoker_rexapis_conf_t conf = {
    .base_url = "test-dummy-url",
  };

  // Remove a client left by an earlier test; an existing client is kept as is
  qc_invoker_rexapis_finalize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN);

  // rex-apis requires slurm_system for Slurm
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_rexapis_initialize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, &conf));
  TEST_ASSERT_NULL(s_rexapis_clients[SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN]);
}

void test_negative_qc_invoker_rexapis_initialize_slurm_unknown_system(void) {
  // Remove a client left by an earlier test; an existing client is kept as is
  qc_invoker_rexapis_finalize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN);

  // rex-apis rejects a Slurm system it does not know
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_rexapis_initialize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                                  &s_slurm_test_conf));
  TEST_ASSERT_NULL(s_rexapis_clients[SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN]);
}

void test_negative_qc_invoker_rexapis_finalize_invalid_qc_type(void) {
  const sqc_rpc_sched_qc_type_t qc_type = SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;

  (void)s_qc_invoker_get_driver(qc_type);
  TEST_ASSERT_NOT_NULL(s_rexapis_clients[qc_type]);

  // Out of range does nothing; the existing client is kept
  qc_invoker_rexapis_finalize(SQC_RPC_SCHED_QC_TYPE_NUM);
  TEST_ASSERT_NOT_NULL(s_rexapis_clients[qc_type]);
}

void test_negative_qc_invoker_rexapis_submit_null_token(void) {
  qc_invoker_job_t *job = s_create_job(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, "remark", "");

  free(job->token);
  job->token = NULL;
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, qc_invoker_rexapis_submit(job));

  qc_invoker_job_destroy(job);
}

void test_negative_qc_invoker_rexapis_get_backend_info_null_token(void) {
  char *info = NULL;
  char *msg = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_rexapis_get_backend_info(SQC_RPC_SCHED_QC_TYPE_IBM_DACC, NULL,
                                                        SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                        &info, &msg));
  TEST_ASSERT_NULL(info);
  TEST_ASSERT_NOT_NULL(msg);
  free(msg);
  msg = NULL;
}
