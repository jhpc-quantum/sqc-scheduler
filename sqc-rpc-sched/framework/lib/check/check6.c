/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"
#include "sqc_thread_internal.h"





#define NTHDS	8


static sqc_bbq_t s_q = NULL;
static sqc_thread_t s_thds[NTHDS] = { 0 };


static sqc_result_t
s_main(const sqc_thread_t *tptr, void *arg) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;

  (void)arg;

  if (tptr != NULL) {
    sqc_result_t r;
    void *val;

    while (true) {
      val = (void *)false;
      if ((r = sqc_bbq_get(&s_q, &val, bool, -1LL)) !=
          SQC_RESULT_OK) {
        if (r == SQC_RESULT_NOT_OPERATIONAL) {
          r = SQC_RESULT_OK;
        } else {
          sqc_perror(r);
        }
        break;
      }
    }

    ret = r;
  } else {
    ret = SQC_RESULT_INVALID_ARGS;
  }

  return ret;
}


static void
s_finalize(const sqc_thread_t *tptr, bool is_canceled, void *arg) {
  (void)arg;
  (void)tptr;

  sqc_msg_debug(1, "called. %s.\n",
                   (is_canceled == false) ? "finished" : "canceled");
  if (is_canceled == true) {
    sqc_bbq_cancel_janitor(&s_q);
  }
}


int
main(int argc, const char *const argv[]) {
  int ret = 1;
  sqc_result_t r;

  (void)argc;
  (void)argv;

  /*
   * Following both two cases must succeeded.
   */

  /*
   * 1) Shutdown the queue makes threads exit normally.
   */
  if ((r = sqc_bbq_create(&s_q, bool, 20, NULL)) == SQC_RESULT_OK) {
    size_t i;

    for (i = 0; i < NTHDS; i++) {
      s_thds[i] = NULL;
      if ((r = sqc_thread_create(&s_thds[i],
                                    s_main,
                                    s_finalize,
                                    NULL,
                                    "getter", NULL)) != SQC_RESULT_OK) {
        sqc_perror(r);
        goto done;
      }
    }

    for (i = 0; i < NTHDS; i++) {
      if ((r = sqc_thread_start(&s_thds[i], false)) != SQC_RESULT_OK) {
        sqc_perror(r);
        goto done;
      }
    }

    sleep(1);

    /*
     * Shutdown the queue.
     */
    sqc_bbq_shutdown(&s_q, true);

    /*
     * Then threads exit. Delete all of them.
     */
    for (i = 0; i < NTHDS; i++) {
      if ((r = sqc_thread_wait(&s_thds[i], -1LL)) == SQC_RESULT_OK) {
        sqc_thread_destroy(&s_thds[i]);
      }
    }

    /*
     * Delete the queue.
     */
    sqc_bbq_destroy(&s_q, true);
  }

  /*
   * 2) Cancel all the threads and delete the queue.
   */
  s_q = NULL;
  if ((r = sqc_bbq_create(&s_q, bool, 20, NULL)) == SQC_RESULT_OK) {
    size_t i;

    for (i = 0; i < NTHDS; i++) {
      s_thds[i] = NULL;
      if ((r = sqc_thread_create(&s_thds[i],
                                    s_main,
                                    s_finalize,
                                    NULL,
                                    "getter", NULL)) != SQC_RESULT_OK) {
        sqc_perror(r);
        goto done;
      }
    }

    for (i = 0; i < NTHDS; i++) {
      if ((r = sqc_thread_start(&s_thds[i], false)) != SQC_RESULT_OK) {
        sqc_perror(r);
        goto done;
      }
    }

    sleep(1);

    /*
     * Cancel and destroy all the thread.
     */
    for (i = 0; i < NTHDS; i++) {
      if ((r = sqc_thread_cancel(&s_thds[i])) == SQC_RESULT_OK) {
        sqc_thread_destroy(&s_thds[i]);
      }
    }

    /*
     * Delete the queue.
     */
    sqc_bbq_destroy(&s_q, true);
  }

  ret = 0;

done:
  return ret;
}
