#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_backend_info.c"

#include "sched_service.c"

#include "dbmgr_db_common.c"

#define S_NSEC_PER_SEC (1000LL * 1000LL * 1000LL)
#define S_STUB_INFO "stub-info"
#define S_CACHED_INFO "cached-info"

static bool s_initialized = false;
static int s_stub_called = 0;
static sqc_result_t s_stub_rc = SQC_RESULT_OK;

/* Stub of qc_invoker_get_backend_info that counts calls */
static sqc_result_t
s_stub_get_backend_info(sqc_rpc_sched_qc_type_t qc_type, sqc_rpc_sched_backend_info_kind_t kind,
                        char **info, char **msg) {
  (void)qc_type;
  (void)kind;
  s_stub_called++;
  if (s_stub_rc != SQC_RESULT_OK) {
    *msg = strdup("stub failure");
    return s_stub_rc;
  }
  *info = strdup(S_STUB_INFO);
  return SQC_RESULT_OK;
}

/* Set qc_type and initialize the DB and backend_info cache */
static void
s_ut_initialize(sqc_rpc_sched_qc_type_t qc_type) {
  sqc_rpc_sched_conf_set_qc_type(qc_type);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_initialize());
  s_initialized = true;
}

/* Get the cached info of IBM DACC configuration, or NULL */
static char *
s_cached_info(void) {
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;

  if (dbmgr_bi_get(SQC_RPC_SCHED_QC_TYPE_IBM_DACC, SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                   &info, &fetched_time) != SQC_RESULT_OK) {
    return NULL;
  }
  return info;
}

void setUp(void) {
  s_stub_called = 0;
  s_stub_rc = SQC_RESULT_OK;
  remove_db_files("setUp - sched_service");
  create_db_files("setUp - sched_service");
}

void tearDown(void) {
  s_qc_invoker_get_backend_info = qc_invoker_get_backend_info;
  if (s_initialized == true) {
    s_dbmgr_backend_info_finalize();
    s_dbmgr_db_finalize();
    s_initialized = false;
  }
  remove_db_files("tearDown - sched_service");
}

void test_sched_service_get_backend_info_dummy(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_DUMMY);

  // configuration
  {
    rc = sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, rc);
    TEST_ASSERT_NOT_NULL(strstr(info, "configuration(dummy)"));
    TEST_ASSERT_NULL(msg);
    free(info);
    info = NULL;
  }

  // properties
  {
    rc = sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, rc);
    TEST_ASSERT_NOT_NULL(strstr(info, "properties(dummy)"));
    TEST_ASSERT_NULL(msg);
    free(info);
    info = NULL;
  }
}

void test_sched_service_get_backend_info_cache_miss(void) {
  char *info = NULL;
  char *msg = NULL;
  char *cached = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_IBM_DACC);
  s_qc_invoker_get_backend_info = s_stub_get_backend_info;

  // Fetched from the QC and saved to the cache
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, &msg));
  TEST_ASSERT_EQUAL(1, s_stub_called);
  TEST_ASSERT_EQUAL_STRING(S_STUB_INFO, info);
  TEST_ASSERT_NULL(msg);

  cached = s_cached_info();
  TEST_ASSERT_EQUAL_STRING(S_STUB_INFO, cached);

  free(info);
  free(cached);
}

void test_sched_service_get_backend_info_cache_hit(void) {
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_IBM_DACC);
  s_qc_invoker_get_backend_info = s_stub_get_backend_info;
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_bi_set(SQC_RPC_SCHED_QC_TYPE_IBM_DACC,
                                 SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                 S_CACHED_INFO, sqc_chrono_now()));

  // Returned from the cache without contacting the QC
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, &msg));
  TEST_ASSERT_EQUAL(0, s_stub_called);
  TEST_ASSERT_EQUAL_STRING(S_CACHED_INFO, info);
  TEST_ASSERT_NULL(msg);

  free(info);
}

void test_sched_service_get_backend_info_cache_expired(void) {
  char *info = NULL;
  char *msg = NULL;
  char *cached = NULL;
  sqc_chrono_t expired_time = sqc_chrono_now() - SQC_RPC_SCHED_BACKEND_INFO_CONFIGURATION_TTL -
                              S_NSEC_PER_SEC;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_IBM_DACC);
  s_qc_invoker_get_backend_info = s_stub_get_backend_info;
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    dbmgr_bi_set(SQC_RPC_SCHED_QC_TYPE_IBM_DACC,
                                 SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                 S_CACHED_INFO, expired_time));

  // Fetched again from the QC and the cache is overwritten
  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, &msg));
  TEST_ASSERT_EQUAL(1, s_stub_called);
  TEST_ASSERT_EQUAL_STRING(S_STUB_INFO, info);

  cached = s_cached_info();
  TEST_ASSERT_EQUAL_STRING(S_STUB_INFO, cached);

  free(info);
  free(cached);
}

/*
 * Negative test cases
 */

void test_negative_sched_service_get_backend_info_fetch_failure(void) {
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_IBM_DACC);
  s_qc_invoker_get_backend_info = s_stub_get_backend_info;
  s_stub_rc = SQC_RESULT_ANY_FAILURES;

  // The failure is returned and nothing is cached
  TEST_ASSERT_EQUAL(SQC_RESULT_ANY_FAILURES,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, &msg));
  TEST_ASSERT_EQUAL(1, s_stub_called);
  TEST_ASSERT_NULL(info);
  TEST_ASSERT_NOT_NULL(msg);
  TEST_ASSERT_NULL(s_cached_info());

  free(msg);
}

void test_negative_sched_service_get_backend_info_unsupported_qc_type(void) {
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN);

  // qc_type without backend info support
  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, &msg));
  TEST_ASSERT_NULL(info);
  TEST_ASSERT_NOT_NULL(msg);

  free(msg);
}

void test_negative_sched_service_get_backend_info_invalid_kind(void) {
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_DUMMY);

  // unknown
  {
    TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                      sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_UNKNOWN,
                                                     &info, &msg));
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }

  // out of range
  {
    TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                      sched_service_get_backend_info((sqc_rpc_sched_backend_info_kind_t) 3,
                                                     &info, &msg));
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }
}

void test_negative_sched_service_get_backend_info_null_args(void) {
  char *info = NULL;
  char *msg = NULL;

  s_ut_initialize(SQC_RPC_SCHED_QC_TYPE_DUMMY);

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   NULL, &msg));
  TEST_ASSERT_NULL(msg);

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    sched_service_get_backend_info(SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION,
                                                   &info, NULL));
  TEST_ASSERT_NULL(info);
}
