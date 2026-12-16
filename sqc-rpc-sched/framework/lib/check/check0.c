/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"
#include "../logger.c"

static inline const char *
myname(const char *argv0) {
  const char *p = (const char *)strrchr(argv0, '/');
  if (p != NULL) {
    p++;
  } else {
    p = argv0;
  }
  return p;
}


int
main(int argc, const char *const argv[]) {
  const char *nm = myname(argv[0]);
  (void)argc;

  sqc_msg("this should emitted to stderr.\n");

  /*
   * log to stderr.
   */
  if (IS_SQC_RESULT_OK(
        sqc_log_initialize(SQC_LOG_EMIT_TO_UNKNOWN, NULL, false, true,
                              sqc_log_get_log_level(), sqc_log_get_debug_level(), sqc_log_get_rotate_size())) == false) {
    sqc_msg_fatal("what's wrong??\n");
    /* not reached. */
  }
  sqc_dprint("debug to stderr.\n");

  /*
   * log to file.
   */
  if (IS_SQC_RESULT_OK(
        sqc_log_initialize(SQC_LOG_EMIT_TO_FILE, "./testlog.txt", false, true,
                              sqc_log_get_log_level(), 5, sqc_log_get_rotate_size())) == false) {
    sqc_msg_fatal("what's wrong??\n");
    /* not reached. */
  }
  sqc_dprint("debug to file.\n");
  sqc_msg_debug(5, "debug to file, again.\n");
  sqc_msg_debug(5, "log rotate size %d\n", (int) s_rotate_size);
  s_rotate_size = 1;
  sqc_msg_debug(5, "change to log rotate size %d but this log is not splitted.\n", (int) s_rotate_size);
  sqc_msg_debug(5, "change to log rotate size %d but this log is not splitted again.\n", (int) s_rotate_size);

  if (IS_SQC_RESULT_OK(
        sqc_log_initialize(SQC_LOG_EMIT_TO_SYSLOG, nm, false, false,
                              sqc_log_get_log_level(), sqc_log_get_debug_level(), sqc_log_get_rotate_size())) == false) {
    sqc_msg_fatal("what's wrong??\n");
    /* not reached. */
  }
  sqc_msg_debug(5, "debug to syslog.\n");

  /*
   * log to stderr, again.
   */
  if (IS_SQC_RESULT_OK(
        sqc_log_initialize(SQC_LOG_EMIT_TO_UNKNOWN, NULL, false, true,
                              sqc_log_get_log_level(), sqc_log_get_debug_level(), sqc_log_get_rotate_size())) == false) {
    sqc_msg_fatal("what's wrong??\n");
    /* not reached. */
  }
  sqc_dprint("log rotate size %d\n", (int) s_rotate_size);
  sqc_dprint("will exit 1 ...\n");
  sqc_exit_error(1, "exit 1 on purpose.\n");

  return 0;
}
