#include "sqc_apis.h"
#include "unity.h"

#include "../logger.c"

void
setUp(void) {
}


void
tearDown(void) {
  unlink("hogehoge");
}

void
test_s_once_proc(void) {
  setenv("SQC_LOG_LEVEL", "2", 1);
  setenv("SQC_LOG_DEBUGLEVEL", "10", 1);
  setenv("SQC_LOG_FILE", "hogehoge", 1);
  setenv("SQC_LOG_ROTATESIZE", "512k", 1);
  s_once_proc();
  TEST_ASSERT_EQUAL(2, s_log_level);
  TEST_ASSERT_EQUAL(10, s_dbg_level);
  TEST_ASSERT_EQUAL(512*1024, s_rotate_size);
  unsetenv("SQC_LOG_LEVEL");
  unsetenv("SQC_LOG_DEBUGLEVEL");
  unsetenv("SQC_LOG_FILE");
  unsetenv("SQC_LOG_ROTATESIZE");
}

void
test_s_get_date_str(void) {
  int ret;
  char buf[BUFSIZ];
  ret = s_get_rotate_str(buf, 19, "hoge", 0);
  TEST_ASSERT_EQUAL(-1, ret);

  ret = s_get_rotate_str(buf, 21, "hoge", 1);
  TEST_ASSERT_EQUAL(-1, ret);
}

void
test_s_get_date_str_fail(void) {
  int ret;
  char buf[BUFSIZ];
  const char *fn = "hoge.";
  ret = s_get_rotate_str(buf, sizeof(buf), "hoge", 0);
  TEST_ASSERT_EQUAL(20, ret);
  TEST_ASSERT_EQUAL_STRING_LEN(fn, buf, strlen(fn));

  ret = s_get_rotate_str(buf, sizeof(buf), "hoge", 1);
  TEST_ASSERT_EQUAL(22, ret);
  TEST_ASSERT_EQUAL_STRING_LEN(fn, buf, strlen(fn));
  TEST_ASSERT_EQUAL('-', buf[ret - 2]);
  TEST_ASSERT_EQUAL('1', buf[ret - 1]);
}

void
test_s_get_date_str_checked(void) {
  int ret;
  char buf[BUFSIZ];
  char buf1[BUFSIZ];
  ret = s_get_rotate_str_checked(buf, sizeof(buf), "hoge");
  TEST_ASSERT_EQUAL(0, ret);
  s_get_rotate_str(buf, sizeof(buf), "hoge", 0);
  fopen(buf, "w");
  ret = s_get_rotate_str_checked(buf1, sizeof(buf1), "hoge");
  TEST_ASSERT_EQUAL(0, ret);
  TEST_ASSERT_EQUAL('-', buf1[strlen(buf1) - 2]);
  TEST_ASSERT_EQUAL('1', buf1[strlen(buf1) - 1]);
  remove(buf);
}

void
test_s_get_date_str_checked_fail(void) {
  int ret, o;
  char buf[BUFSIZ];
  char buf1[BUFSIZ];
  s_get_rotate_str(buf, sizeof(buf), "hoge", 0);
  fopen(buf, "w");
  o = s_max_rotate_suffix;
  s_max_rotate_suffix = 1;
  ret = s_get_rotate_str_checked(buf1, sizeof(buf1), "hoge");
  TEST_ASSERT_EQUAL(-1, ret);
  remove(buf);
  s_max_rotate_suffix = o;
}

void
test_s_get_magnification(void) {
  char units[] = "kKmMgG ";
  int mags[] = {1024, 1024, 1024*1024, 1024*1024, 1024*1024*1024, 1024*1024*1024, 1};
  for(int i = 0; i < (int) sizeof(units) - 1;i++) {
    TEST_ASSERT_EQUAL(mags[i], s_get_magnification(units[i]));
  }
}

void
test_sqc_log_set_get_log_level(void) {
  int ret;

  sqc_log_set_log_level(4);
  ret = sqc_log_get_log_level();

  TEST_ASSERT_EQUAL(4, ret);
}

void
test_sqc_log_set_get_rotate_size(void) {
  size_t ret;

  sqc_log_set_rotate_size(4*1024);
  ret = sqc_log_get_rotate_size();

  TEST_ASSERT_EQUAL(4*1024, ret);
}

void
test_sqc_log_set_get_filename(void) {
  const char *fn = "hoge.";
  const char *rfn;

  sqc_log_set_filename(fn);
  rfn = sqc_log_get_filename();

  TEST_ASSERT_EQUAL_STRING_LEN(fn, rfn, strlen(fn));
}

void
test_s_lock_single_process(void) {
  bool o = s_do_multi_process;
  int ret;

  // s_lock() must hold the mutex even in single-process mode
  s_do_multi_process = false;
  s_lock();
  ret = pthread_mutex_trylock(&s_log_lock);
  if (ret == 0) {
    (void)pthread_mutex_unlock(&s_log_lock);
  }
  s_unlock();
  s_do_multi_process = o;

  TEST_ASSERT_EQUAL(EBUSY, ret);
}

void
test_negative_s_do_log_rotate_rename_fail(void) {
  char dir[] = "logger_test_XXXXXX";
  char path[PATH_MAX];
  char line[BUFSIZ];
  FILE *fp;
  int nlines = 0;
  bool is_fd_valid;
  sqc_result_t ret;

  if (geteuid() == 0) {
    TEST_IGNORE_MESSAGE("rename never fails for root.");
  }

  TEST_ASSERT_NOT_NULL(mkdtemp(dir));
  (void)snprintf(path, sizeof(path), "%s/test.log", dir);
  fp = fopen(path, "w");
  TEST_ASSERT_NOT_NULL(fp);
  (void)fclose(fp);

  ret = sqc_log_initialize(SQC_LOG_EMIT_TO_FILE, path, false, false,
                           sqc_log_get_log_level(), 0, 0);
  TEST_ASSERT_EQUAL(SQC_RESULT_OK, ret);

  // Make rename() in rotation fail
  (void)chmod(dir, 0555);
  s_rotate_size = 1;
  s_do_log(SQC_LOG_LEVEL_INFO, "first\n");
  s_do_log(SQC_LOG_LEVEL_INFO, "second\n");
  is_fd_valid = (s_log_fd != NULL);

  (void)sqc_log_initialize(SQC_LOG_EMIT_TO_UNKNOWN, NULL, false, true,
                           sqc_log_get_log_level(), 0, s_rotate_size_default);
  (void)chmod(dir, 0755);

  fp = fopen(path, "r");
  TEST_ASSERT_NOT_NULL(fp);
  while (fgets(line, sizeof(line), fp) != NULL) {
    if (strcmp(line, "first\n") == 0 || strcmp(line, "second\n") == 0) {
      nlines++;
    }
  }
  (void)fclose(fp);
  (void)unlink(path);
  (void)rmdir(dir);

  TEST_ASSERT_TRUE(is_fd_valid);
  TEST_ASSERT_EQUAL(2, nlines);
}
