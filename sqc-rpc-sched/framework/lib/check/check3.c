/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"

static sqc_result_t
s_main_proc(sqc_thread_t *selfptr, void *arg) {
  sqc_msg("Called with (%p, %p)\n", *selfptr, arg);
  return SQC_RESULT_OK;
}


static sqc_result_t
s_main_proc_with_sleep(sqc_thread_t *selfptr, void *arg) {
  sqc_msg("Called with (%p, %p)\n", *selfptr, arg);
  sleep(10);
  return SQC_RESULT_OK;
}

static void
s_freeup_proc(sqc_thread_t *selfptr, void *arg) {
  sqc_msg("Called with (%p, %p)\n", *selfptr, arg);
}

static void
s_finalize_proc(sqc_thread_t *selfptr,
                bool is_canceled, void *arg) {
  sqc_msg("Called with (%p, %s, %p)\n",
             *selfptr, BOOL_TO_STR(is_canceled), arg);
}

static void
s_check_cancelled(sqc_thread_t *thread, bool require) {
  bool canceled = !require;
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  if ((ret = sqc_thread_is_canceled(thread, &canceled))
      != SQC_RESULT_OK) {
    sqc_perror(ret);
    sqc_msg_error("Can't check is_cancelled.\n");
  } else if (canceled != require) {
    sqc_msg_error(
      "is_cancelled() required %s, but %s.\n",
      BOOL_TO_STR(require), BOOL_TO_STR(canceled));
  }
}

int
main(int argc, char const *const argv[]) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  int i;
  int n = 10000;
  sqc_thread_t thread = NULL;
  pthread_t tid = SQC_INVALID_THREAD;

  sqc_log_set_debug_level(10);

  if (argc > 1) {
    int tmp;
    if (sqc_str_parse_int32(argv[1], &tmp) == SQC_RESULT_OK &&
        tmp > 0) {
      n = tmp;
    }
  }

  /* create, start, wait, destroy */
  for (i = 0; i < n; i++) {
    thread = NULL;

    if ((ret = sqc_thread_create(
                 (sqc_thread_t *)&thread,
                 (sqc_thread_main_proc_t)s_main_proc,
                 (sqc_thread_finalize_proc_t)s_finalize_proc,
                 (sqc_thread_freeup_proc_t)s_freeup_proc,
                 (const char *) "thread",
                 (void *) NULL)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't create a thread.\n");
    } else {
      fprintf(stderr, "create a thread [%d]\n", i);
      if ((ret = sqc_thread_get_pthread_id(&thread, &tid))
          != SQC_RESULT_NOT_STARTED) {
        sqc_perror(ret);
        goto done;
      }
    }

    if ((ret = sqc_thread_start(&thread, false)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't start the thread.\n");
    } else {
      ret = sqc_thread_get_pthread_id(&thread, &tid);
      if (ret == SQC_RESULT_OK ||
          ret == SQC_RESULT_ALREADY_HALTED) {
        fprintf(stderr, " start thread:  %lu\n", tid);
      } else {
        sqc_perror(ret);
        goto done;
      }
    }

    s_check_cancelled(&thread, false);

    if ((ret = sqc_thread_wait(&thread, 1000LL * 1000LL * 1000LL)) !=
        SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_msg_error("Can't wait the thread.\n");
    } else {
      if ((ret = sqc_thread_get_pthread_id(&thread, &tid))
          == SQC_RESULT_OK) {
        sqc_msg_error(
          "Thread has been completed, but I can get thread ID, %lu\n",
          tid);
      } else if (ret != SQC_RESULT_ALREADY_HALTED) {
        sqc_perror(ret);
        goto done;
      }
    }

    s_check_cancelled(&thread, false);

    sqc_thread_destroy(&thread);
    fprintf(stderr, "destroy the thread [%d]\n", i);

    fprintf(stderr, "\n");
  }

  /* create, start, cancel, destroy */
  for (i = 0; i < n; i++) {
    thread = NULL;

    if ((ret = sqc_thread_create(
                 (sqc_thread_t *)&thread,
                 (sqc_thread_main_proc_t)s_main_proc_with_sleep,
                 (sqc_thread_finalize_proc_t)s_finalize_proc,
                 (sqc_thread_freeup_proc_t)s_freeup_proc,
                 (const char *) "thread",
                 (void *) NULL)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't create a thread.\n");
    } else {
      fprintf(stderr, "create a thread [%d]\n", i);

      if ((ret = sqc_thread_get_pthread_id(&thread, &tid))
          != SQC_RESULT_NOT_STARTED) {
        sqc_perror(ret);
        goto done;
      }
    }

    if ((ret = sqc_thread_start(&thread, false)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't start the thread.\n");
    } else {
      ret = sqc_thread_get_pthread_id(&thread, &tid);
      if (ret == SQC_RESULT_OK ||
          ret == SQC_RESULT_ALREADY_HALTED) {
        fprintf(stderr, " start thread:  %lu\n", tid);
      } else {
        sqc_perror(ret);
        goto done;
      }
    }

    s_check_cancelled(&thread, false);

    if ((ret = sqc_thread_cancel(&thread)) !=
        SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_msg_error("Can't cancel the thread.\n");
    } else {
      if ((ret = sqc_thread_get_pthread_id(&thread, &tid))
          == SQC_RESULT_OK) {
        sqc_msg_error(
          "Thread has been canceled, but I can get thread ID, %lu\n",
          tid);
      } else if (ret != SQC_RESULT_NOT_STARTED &&
                 ret != SQC_RESULT_ALREADY_HALTED) {
        sqc_perror(ret);
        goto done;
      }
    }

    s_check_cancelled(&thread, true);

    sqc_thread_destroy(&thread);
    fprintf(stderr, "destroy the thread [%d]\n", i);

    fprintf(stderr, "\n");
  }

  /* create, start, destroy */
  for (i = 0; i < n; i++) {
    thread = NULL;

    if ((ret = sqc_thread_create(
                 (sqc_thread_t *)&thread,
                 (sqc_thread_main_proc_t)s_main_proc_with_sleep,
                 (sqc_thread_finalize_proc_t)s_finalize_proc,
                 (sqc_thread_freeup_proc_t)s_freeup_proc,
                 (const char *) "thread",
                 (void *) NULL)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't create a thread.\n");
    } else {
      fprintf(stderr, "create a thread [%d]\n", i);

      if ((ret = sqc_thread_get_pthread_id(&thread, &tid))
          != SQC_RESULT_NOT_STARTED) {
        sqc_perror(ret);
        goto done;
      }
    }

    if ((ret = sqc_thread_start(&thread, false)) != SQC_RESULT_OK) {
      sqc_perror(ret);
      sqc_exit_fatal("Can't start the thread.\n");
    } else {
      ret = sqc_thread_get_pthread_id(&thread, &tid);
      if (ret == SQC_RESULT_OK ||
          ret == SQC_RESULT_ALREADY_HALTED) {
        fprintf(stderr, " start thread:  %lu\n", tid);
      } else {
        sqc_perror(ret);
        goto done;
      }
    }

    sqc_thread_destroy(&thread);
    fprintf(stderr, "destroy the thread [%d]\n", i);

    fprintf(stderr, "\n");
  }

done:
  return (ret == SQC_RESULT_OK) ? 0 : 1;
}
