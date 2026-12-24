#include "unity.h"

#include "dbmgr_util.c"
#include "dbmgr_db.c"
#include "dbmgr_backend_info.c"

#include "dbmgr_db_common.c"

#define UT_QC_TYPE SQC_RPC_SCHED_QC_TYPE_IBM_DACC
#define UT_KIND_CFG SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION
#define UT_KIND_PRP SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES
#define S_CONCURRENT_THREAD_NUM 4
#define S_CONCURRENT_LOOP_NUM 50

void setUp(void) {
  sqc_rpc_sched_conf_set_qc_type(UT_QC_TYPE);
  remove_db_files("setUp - backend_info");
  create_db_files("setUp - backend_info");
}

void tearDown(void) {
  remove_db_files("tearDown - backend_info");
}

static void
s_ut_initialize(void) {
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_initialize());
}

static void
s_ut_finalize(void) {
  s_dbmgr_backend_info_finalize();
  s_dbmgr_db_finalize();
}

/*
 * Positive test cases for private methods
 */

void test_s_dbmgr_backend_info_initialize_finalize(void) {
  // initialize
  {
    s_ut_initialize();
    TEST_ASSERT_NOT_NULL(sqc_rpc_sched_db);
    TEST_ASSERT_NOT_NULL(backend_info_hashmap);
  }

  // finalize
  {
    s_ut_finalize();
    TEST_ASSERT_NULL(backend_info_hashmap);
    TEST_ASSERT_NULL(sqc_rpc_sched_db);
  }
}

void test_s_dbmgr_backend_info_initialize_empty_records(void) {
  dbmgr_backend_info_t bi_ptr = NULL;
  dbmgr_backend_info_t db_bi_ptr = NULL;

  s_ut_initialize();

  // Empty records for the configured qc_type exist only in the hashmap
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_record_find(UT_QC_TYPE, UT_KIND_CFG, &bi_ptr));
  TEST_ASSERT_EQUAL(0, bi_ptr->info_len);
  TEST_ASSERT_EQUAL_INT64(0, bi_ptr->fetched_time);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_record_find(UT_QC_TYPE, UT_KIND_PRP, &bi_ptr));
  TEST_ASSERT_EQUAL(0, bi_ptr->info_len);
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                    s_dbmgr_db_backend_info_select(UT_QC_TYPE, UT_KIND_CFG, &db_bi_ptr));

  s_ut_finalize();
}

void test_s_dbmgr_backend_info_initialize_unused_qc_type(void) {
  sqlite3 *db = NULL;
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;

  sqc_rpc_sched_conf_set_qc_type(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN);

  // The backend_info table is not required
  TEST_ASSERT_EQUAL(SQLITE_OK, sqlite3_open(SQC_RPC_SCHED_UT_DB_FILE, &db));
  TEST_ASSERT_EQUAL(SQLITE_OK, sqlite3_exec(db, "DROP TABLE backend_info;", NULL, NULL, NULL));
  sqlite3_close(db);

  s_ut_initialize();

  TEST_ASSERT_NOT_NULL(backend_info_hashmap);
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                    dbmgr_bi_get(SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN, UT_KIND_CFG, &info, &fetched_time));
  TEST_ASSERT_NULL(info);

  s_ut_finalize();
}

void test_s_dbmgr_backend_info_record_create_destroy(void) {
  dbmgr_backend_info_t bi_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK,
                    s_dbmgr_backend_info_record_create(UT_QC_TYPE, UT_KIND_CFG, "{}", 10, &bi_ptr));
  TEST_ASSERT_NOT_NULL(bi_ptr->rwlck_);
  TEST_ASSERT_EQUAL(UT_QC_TYPE, bi_ptr->qc_type);
  TEST_ASSERT_EQUAL(UT_KIND_CFG, bi_ptr->kind);
  TEST_ASSERT_EQUAL_STRING("{}", bi_ptr->info);
  TEST_ASSERT_EQUAL(2, bi_ptr->info_len);
  TEST_ASSERT_EQUAL_INT64(10, bi_ptr->fetched_time);
  TEST_ASSERT_EQUAL(bi_ptr->created_time, bi_ptr->update_time);

  s_dbmgr_backend_info_record_destroy(bi_ptr);
}

/*
 * Positive test cases for public methods
 */

void test_dbmgr_bi_set_get(void) {
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;

  s_ut_initialize();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{\"a\":1}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, &fetched_time));
  TEST_ASSERT_EQUAL_STRING("{\"a\":1}", info);
  TEST_ASSERT_EQUAL_INT64(100, fetched_time);
  free(info);

  s_ut_finalize();
}

void test_dbmgr_bi_set_overwrite(void) {
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;
  dbmgr_backend_info_t db_bi_ptr = NULL;

  s_ut_initialize();

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{\"a\":1}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{\"a\":2}", 200));

  // Hashmap
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, &fetched_time));
  TEST_ASSERT_EQUAL_STRING("{\"a\":2}", info);
  TEST_ASSERT_EQUAL_INT64(200, fetched_time);
  free(info);

  // DB
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_backend_info_select(UT_QC_TYPE, UT_KIND_CFG, &db_bi_ptr));
  TEST_ASSERT_EQUAL_STRING("{\"a\":2}", db_bi_ptr->info);
  TEST_ASSERT_EQUAL_INT64(200, db_bi_ptr->fetched_time);
  s_dbmgr_backend_info_destroy(db_bi_ptr);

  s_ut_finalize();
}

void test_dbmgr_bi_deserialize(void) {
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;

  s_ut_initialize();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{\"c\":1}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_PRP, "{\"p\":1}", 200));
  s_ut_finalize();

  // Reload from DB
  s_ut_initialize();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, &fetched_time));
  TEST_ASSERT_EQUAL_STRING("{\"c\":1}", info);
  TEST_ASSERT_EQUAL_INT64(100, fetched_time);
  free(info);
  info = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, UT_KIND_PRP, &info, &fetched_time));
  TEST_ASSERT_EQUAL_STRING("{\"p\":1}", info);
  TEST_ASSERT_EQUAL_INT64(200, fetched_time);
  free(info);
  s_ut_finalize();
}

void test_dbmgr_bi_deserialize_partial(void) {
  const sqc_rpc_sched_backend_info_kind_t kinds[] = { UT_KIND_CFG, UT_KIND_PRP };

  for (size_t i = 0; i < 2; i++) {
    const sqc_rpc_sched_backend_info_kind_t saved = kinds[i];
    const sqc_rpc_sched_backend_info_kind_t missing = kinds[1 - i];
    char *info = NULL;
    sqc_chrono_t fetched_time = 0;

    remove_db_files("partial");
    create_db_files("partial");

    // Only one kind is saved in DB
    s_ut_initialize();
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, saved, "{\"s\":1}", 100));
    s_ut_finalize();

    // Reload: saved kind is loaded, missing kind gets an empty record
    s_ut_initialize();
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, saved, &info, &fetched_time));
    TEST_ASSERT_EQUAL_STRING("{\"s\":1}", info);
    TEST_ASSERT_EQUAL_INT64(100, fetched_time);
    free(info);
    info = NULL;

    TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                      dbmgr_bi_get(UT_QC_TYPE, missing, &info, &fetched_time));
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, missing, "{\"m\":1}", 200));
    TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, missing, &info, &fetched_time));
    TEST_ASSERT_EQUAL_STRING("{\"m\":1}", info);
    TEST_ASSERT_EQUAL_INT64(200, fetched_time);
    free(info);
    s_ut_finalize();
  }
}

void test_dbmgr_bi_set_max_size(void) {
  char *big = malloc(SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE + 1);
  char *info = NULL;
  sqc_chrono_t fetched_time = 0;

  TEST_ASSERT_NOT_NULL(big);
  memset(big, 'x', SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE);
  big[SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE] = '\0';

  s_ut_initialize();
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_PRP, big, 300));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_get(UT_QC_TYPE, UT_KIND_PRP, &info, &fetched_time));
  TEST_ASSERT_EQUAL(SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE, strlen(info));
  free(info);
  s_ut_finalize();

  free(big);
}

/*
 * Negative test cases
 */

void test_negative_s_dbmgr_backend_info_record_create(void) {
  dbmgr_backend_info_t bi_ptr = NULL;

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    s_dbmgr_backend_info_record_create(UT_QC_TYPE, UT_KIND_CFG, NULL, 0, &bi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    s_dbmgr_backend_info_record_create(UT_QC_TYPE,
                                                       SQC_RPC_SCHED_BACKEND_INFO_KIND_UNKNOWN,
                                                       "{}", 0, &bi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    s_dbmgr_backend_info_record_create(UT_QC_TYPE, UT_KIND_CFG, "{}", 0, NULL));
}

void test_negative_dbmgr_bi_get(void) {
  char *info = NULL;
  char dummy[] = "x";
  char *not_null = dummy;
  sqc_chrono_t fetched_time = 0;

  // Not started
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_STARTED,
                    dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, &fetched_time));

  s_ut_initialize();

  // Not found (empty record)
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                    dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, &fetched_time));
  TEST_ASSERT_NULL(info);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                    dbmgr_bi_get(SQC_RPC_SCHED_QC_TYPE_DUMMY, UT_KIND_CFG, &info, &fetched_time));

  // Invalid args
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    dbmgr_bi_get(UT_QC_TYPE, SQC_RPC_SCHED_BACKEND_INFO_KIND_UNKNOWN,
                                 &info, &fetched_time));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, NULL, &fetched_time));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &not_null, &fetched_time));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    dbmgr_bi_get(UT_QC_TYPE, UT_KIND_CFG, &info, NULL));

  s_ut_finalize();
}

void test_negative_dbmgr_bi_set(void) {
  char *big = malloc(SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE + 2);

  TEST_ASSERT_NOT_NULL(big);
  memset(big, 'x', SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE + 1);
  big[SQC_RPC_SCHED_BACKEND_INFO_MAX_SIZE + 1] = '\0';

  // Not started
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_STARTED, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, "{}", 100));

  s_ut_initialize();

  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, NULL, 100));

  // Not configured qc_type
  TEST_ASSERT_EQUAL(SQC_RESULT_NOT_FOUND,
                    dbmgr_bi_set(SQC_RPC_SCHED_QC_TYPE_DUMMY, UT_KIND_CFG, "{}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_INVALID_ARGS,
                    dbmgr_bi_set(UT_QC_TYPE, SQC_RPC_SCHED_BACKEND_INFO_KIND_UNKNOWN, "{}", 100));

  // Too long: both new and existing entries
  TEST_ASSERT_EQUAL(SQC_RESULT_TOO_LONG, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_PRP, big, 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_PRP, "{}", 100));
  TEST_ASSERT_EQUAL(SQC_RESULT_TOO_LONG, dbmgr_bi_set(UT_QC_TYPE, UT_KIND_PRP, big, 200));

  s_ut_finalize();
  free(big);
}

void test_negative_s_dbmgr_backend_info_initialize_no_table(void) {
  sqlite3 *db = NULL;

  // Drop the table to emulate an old DB
  TEST_ASSERT_EQUAL(SQLITE_OK, sqlite3_open(SQC_RPC_SCHED_UT_DB_FILE, &db));
  TEST_ASSERT_EQUAL(SQLITE_OK, sqlite3_exec(db, "DROP TABLE backend_info;", NULL, NULL, NULL));
  sqlite3_close(db);

  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_initialize(SQC_RPC_SCHED_UT_DB_FILE));
  TEST_ASSERT_NOT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_initialize());

  s_ut_finalize();
}

/* Repeat dbmgr_bi_set with a thread-specific info */
static void *
s_concurrent_bi_set(void *arg) {
  intptr_t id = (intptr_t)arg;
  char info[32];

  snprintf(info, sizeof(info), "{\"t\":%d}", (int)id);
  for (int i = 0; i < S_CONCURRENT_LOOP_NUM; i++) {
    (void)dbmgr_bi_set(UT_QC_TYPE, UT_KIND_CFG, info, 100 + (sqc_chrono_t)id);
  }

  return NULL;
}

void test_dbmgr_bi_set_concurrent(void) {
  pthread_t thds[S_CONCURRENT_THREAD_NUM];
  dbmgr_backend_info_t bi_ptr = NULL;
  dbmgr_backend_info_t db_bi_ptr = NULL;

  s_ut_initialize();

  // set from multiple threads
  for (int i = 0; i < S_CONCURRENT_THREAD_NUM; i++) {
    TEST_ASSERT_EQUAL(0, pthread_create(&thds[i], NULL, s_concurrent_bi_set, (void *)(intptr_t)i));
  }
  for (int i = 0; i < S_CONCURRENT_THREAD_NUM; i++) {
    TEST_ASSERT_EQUAL(0, pthread_join(thds[i], NULL));
  }

  // memory and DB hold the same final values
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_backend_info_record_find(UT_QC_TYPE, UT_KIND_CFG, &bi_ptr));
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, s_dbmgr_db_backend_info_select(UT_QC_TYPE, UT_KIND_CFG, &db_bi_ptr));
  TEST_ASSERT_EQUAL_STRING(bi_ptr->info, db_bi_ptr->info);
  TEST_ASSERT_EQUAL_INT64(bi_ptr->fetched_time, db_bi_ptr->fetched_time);
  TEST_ASSERT_EQUAL_INT64(bi_ptr->update_time, db_bi_ptr->update_time);
  s_dbmgr_backend_info_destroy(db_bi_ptr);

  s_ut_finalize();
}
