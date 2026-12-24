#include "unity.h"

#include "qc_invoker.c"
#include "qc_invoker_driver.c"
#include "qc_invoker_rexapis.c"
#include "qc_invoker_slurm_driver.c"
#include "qc_invoker_oqtopus_driver.c"
#include "qc_invoker_ibm_dacc_driver.c"
#include "qc_invoker_dummy_driver.c"

void setUp(void) {
}

void tearDown(void) {
}

void test_qc_invoker_get_driver(void) {
  const qc_invoker_driver_t *driver = NULL;

  // slurm (both token types share one driver)
  {
    driver = qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN);
    TEST_ASSERT_NOT_NULL(driver);
    TEST_ASSERT_EQUAL_STRING("slurm", driver->name);
    TEST_ASSERT_NOT_NULL(driver->initialize);
    TEST_ASSERT_NOT_NULL(driver->select_token);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_submit, driver->submit);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_poll, driver->poll);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_cancel, driver->cancel);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_fetch, driver->fetch);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_cleanup, driver->cleanup);
    TEST_ASSERT_NULL(driver->get_backend_info);
    // Default polling is 5 s x 60 (5 minutes) with one job at a time
    TEST_ASSERT_EQUAL(5000, driver->polling_interval_msec);
    TEST_ASSERT_EQUAL(60, driver->max_polling_count);
    TEST_ASSERT_EQUAL(1, driver->max_parallel_jobs);
    TEST_ASSERT_EQUAL_PTR(driver,
                          qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN));
  }

  // oqtopus (all token types share one driver)
  {
    driver = qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    TEST_ASSERT_NOT_NULL(driver);
    TEST_ASSERT_EQUAL_STRING("oqtopus", driver->name);
    TEST_ASSERT_NOT_NULL(driver->initialize);
    TEST_ASSERT_NOT_NULL(driver->select_token);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_submit, driver->submit);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_poll, driver->poll);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_cancel, driver->cancel);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_fetch, driver->fetch);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_cleanup, driver->cleanup);
    TEST_ASSERT_NULL(driver->get_backend_info);
    TEST_ASSERT_EQUAL_PTR(driver,
                          qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN));
    TEST_ASSERT_EQUAL_PTR(driver,
                          qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN));
  }

  // ibm_dacc
  {
    driver = qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_IBM_DACC);
    TEST_ASSERT_NOT_NULL(driver);
    TEST_ASSERT_EQUAL_STRING("ibm_dacc", driver->name);
    TEST_ASSERT_NOT_NULL(driver->initialize);
    TEST_ASSERT_NOT_NULL(driver->select_token);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_submit, driver->submit);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_poll, driver->poll);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_cancel, driver->cancel);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_rexapis_fetch, driver->fetch);
    TEST_ASSERT_EQUAL_PTR(s_ibm_dacc_cleanup, driver->cleanup);
    TEST_ASSERT_NOT_NULL(driver->get_backend_info);
  }

  // dummy
  {
    driver = qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_DUMMY);
    TEST_ASSERT_NOT_NULL(driver);
    TEST_ASSERT_EQUAL_STRING("dummy", driver->name);
    TEST_ASSERT_NULL(driver->initialize);
    TEST_ASSERT_NULL(driver->select_token);
    TEST_ASSERT_NOT_NULL(driver->submit);
    TEST_ASSERT_NOT_NULL(driver->poll);
    TEST_ASSERT_NOT_NULL(driver->cancel);
    TEST_ASSERT_NOT_NULL(driver->fetch);
    TEST_ASSERT_NULL(driver->cleanup);
    TEST_ASSERT_NOT_NULL(driver->get_backend_info);
  }

  // dummy-parallel (same functions as dummy, runs jobs in parallel)
  {
    driver = qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL);
    TEST_ASSERT_NOT_NULL(driver);
    TEST_ASSERT_EQUAL_STRING("dummy-parallel", driver->name);
    TEST_ASSERT_NULL(driver->initialize);
    TEST_ASSERT_NULL(driver->select_token);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver()->submit, driver->submit);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver()->poll, driver->poll);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver()->cancel, driver->cancel);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver()->fetch, driver->fetch);
    TEST_ASSERT_NULL(driver->cleanup);
    TEST_ASSERT_EQUAL_PTR(qc_invoker_get_dummy_driver()->get_backend_info, driver->get_backend_info);
    TEST_ASSERT_EQUAL(4, driver->max_parallel_jobs);
    TEST_ASSERT_TRUE(driver->preempt_enabled);
  }
}

void test_qc_invoker_get_backend_info_dummy(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *info = NULL;
  char *msg = NULL;

  // configuration
  {
    rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                     SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, rc);
    TEST_ASSERT_EQUAL_STRING(DUMMY_BACKEND_CONFIGURATION, info);
    TEST_ASSERT_NULL(msg);
    free(info);
    info = NULL;
  }

  // properties
  {
    rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                     SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, rc);
    TEST_ASSERT_EQUAL_STRING(DUMMY_BACKEND_PROPERTIES, info);
    TEST_ASSERT_NULL(msg);
    free(info);
    info = NULL;
  }
}

void test_qc_invoker_get_max_parallel_jobs(void) {
  static const struct {
    sqc_rpc_sched_qc_type_t qc_type;
    uint32_t expected;
  } cases[] = {
    { SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, SLURM_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN, SLURM_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, OQTOPUS_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN, OQTOPUS_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN, OQTOPUS_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_IBM_DACC, IBM_DACC_REST_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_DUMMY, DUMMY_MAX_PARALLEL_JOBS },
    { SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL, DUMMY_PARALLEL_MAX_PARALLEL_JOBS },
  };

  // The value defined in the driver of each qc_type
  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    uint32_t n = 0;

    TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_get_max_parallel_jobs(cases[i].qc_type, &n));
    TEST_ASSERT_EQUAL(cases[i].expected, n);
  }
}

void test_qc_invoker_get_preempt_enabled(void) {
  static const struct {
    sqc_rpc_sched_qc_type_t qc_type;
    bool expected;
  } cases[] = {
    { SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, false },
    { SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN, false },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN, false },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN, false },
    { SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN, false },
    { SQC_RPC_SCHED_QC_TYPE_IBM_DACC, true },
    { SQC_RPC_SCHED_QC_TYPE_DUMMY, false },
    { SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL, true },
  };

  // Enabled only on IBM DACC and dummy-parallel (for the integration test)
  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    bool enabled = !cases[i].expected;

    TEST_ASSERT_EQUAL(SQC_RESULT_OK, qc_invoker_get_preempt_enabled(cases[i].qc_type, &enabled));
    TEST_ASSERT_EQUAL(cases[i].expected, enabled);
  }
}

/*
 * Negative test cases
 */

void test_negative_qc_invoker_driver_get_unsupported_qc_type(void) {
  // qc_types without a driver
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_UNKNOWN));
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_RQC_REST));
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_IBM_REST));
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_QTM_GRPC));
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_QTM_SIM_GRPC));

  // out of range qc_types
  TEST_ASSERT_NULL(qc_invoker_get_driver(SQC_RPC_SCHED_QC_TYPE_NUM));
  TEST_ASSERT_NULL(qc_invoker_get_driver((sqc_rpc_sched_qc_type_t) (SQC_RPC_SCHED_QC_TYPE_DUMMY + 1)));
  TEST_ASSERT_NULL(qc_invoker_get_driver((sqc_rpc_sched_qc_type_t) -1));
}

void test_negative_qc_invoker_get_max_parallel_jobs_unsupported_qc_type(void) {
  uint32_t n = 0;

  // qc_types without a driver
  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    qc_invoker_get_max_parallel_jobs(SQC_RPC_SCHED_QC_TYPE_RQC_REST, &n));
  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    qc_invoker_get_max_parallel_jobs(SQC_RPC_SCHED_QC_TYPE_NUM, &n));
}

void test_negative_qc_invoker_get_max_parallel_jobs_null(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_get_max_parallel_jobs(SQC_RPC_SCHED_QC_TYPE_DUMMY, NULL));
}

void test_negative_qc_invoker_get_preempt_enabled_unsupported_qc_type(void) {
  bool enabled = false;

  // qc_types without a driver
  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    qc_invoker_get_preempt_enabled(SQC_RPC_SCHED_QC_TYPE_RQC_REST, &enabled));
  TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED,
                    qc_invoker_get_preempt_enabled(SQC_RPC_SCHED_QC_TYPE_NUM, &enabled));
}

void test_negative_qc_invoker_get_preempt_enabled_null(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    qc_invoker_get_preempt_enabled(SQC_RPC_SCHED_QC_TYPE_DUMMY, NULL));
}

void test_negative_qc_invoker_get_backend_info_unsupported_qc_type(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *info = NULL;
  char *msg = NULL;

  // qc_type without backend info support
  {
    rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN,
                                     SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED, rc);
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }

  // out of range qc_type
  {
    rc = qc_invoker_get_backend_info((sqc_rpc_sched_qc_type_t) (SQC_RPC_SCHED_QC_TYPE_DUMMY + 1),
                                     SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_UNSUPPORTED, rc);
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }
}

void test_negative_qc_invoker_get_backend_info_invalid_kind(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *info = NULL;
  char *msg = NULL;

  // unknown
  {
    rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                     SQC_RPC_SCHED_BACKEND_INFO_KIND_UNKNOWN, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, rc);
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }

  // out of range
  {
    rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                     (sqc_rpc_sched_backend_info_kind_t) 3, &info, &msg);
    TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, rc);
    TEST_ASSERT_NULL(info);
    TEST_ASSERT_NOT_NULL(msg);
    free(msg);
    msg = NULL;
  }
}

void test_negative_qc_invoker_get_backend_info_null_args(void) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  char *info = NULL;
  char *msg = NULL;

  rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                   SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, NULL, &msg);
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, rc);
  TEST_ASSERT_NULL(msg);

  rc = qc_invoker_get_backend_info(SQC_RPC_SCHED_QC_TYPE_DUMMY,
                                   SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION, &info, NULL);
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, rc);
  TEST_ASSERT_NULL(info);
}
