/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"





static volatile bool s_do_stop = false;


static void
s_pre_pause(const sqc_pipeline_stage_t *sptr) {
  (void)sptr;

  sqc_msg_debug(1, "called.\n");
}


static sqc_result_t
s_setup(const sqc_pipeline_stage_t *sptr) {
  (void)sptr;

  sqc_msg_debug(1, "called.\n");

  return SQC_RESULT_OK;
}


static sqc_result_t
s_fetch(const sqc_pipeline_stage_t *sptr,
        size_t idx, void *buf, size_t max) {
  (void)sptr;
  (void)idx;
  (void)buf;
  (void)max;

  return (s_do_stop == false) ? 1LL : 0LL;
}


static sqc_result_t
s_main(const sqc_pipeline_stage_t *sptr,
       size_t idx, void *buf, size_t n) {
  (void)sptr;
  (void)buf;

  sqc_msg_debug(1, "called " PFSZ(u) ".\n", idx);

  return (sqc_result_t)n;
}


static sqc_result_t
s_throw(const sqc_pipeline_stage_t *sptr,
        size_t idx, void *buf, size_t n) {
  (void)sptr;
  (void)idx;
  (void)buf;

  return (sqc_result_t)n;
}


static sqc_result_t
s_sched(const sqc_pipeline_stage_t *sptr,
        void *buf, size_t n, void *hint) {
  (void)sptr;
  (void)buf;
  (void)hint;

  return (sqc_result_t)n;
}


static sqc_result_t
s_shutdown(const sqc_pipeline_stage_t *sptr,
           shutdown_grace_level_t l) {
  (void)sptr;

  sqc_msg_debug(1, "called with \"%s\".\n",
                   (l == SHUTDOWN_RIGHT_NOW) ? "right now" : "gracefully");

  return SQC_RESULT_OK;
}


static void
s_finalize(const sqc_pipeline_stage_t *sptr,
           bool is_canceled) {
  (void)sptr;

  sqc_msg_debug(1, "%s.\n",
                   (is_canceled == false) ? "exit normally" : "canceled");
}


static void
s_freeup(const sqc_pipeline_stage_t *sptr) {
  (void)sptr;

  sqc_msg_debug(1, "called.\n");
}


static void
s_post_start(const sqc_pipeline_stage_t *sptr, size_t idx, void *arg) {
  (void)sptr;

  sqc_msg_debug(1, "called for " PFSZ(u) " with %p.\n", idx, arg);
}





int
main(int argc, const char *const argv[]) {
  sqc_result_t st = SQC_RESULT_ANY_FAILURES;
  sqc_pipeline_stage_t s = NULL;

  size_t nthd = 1;

  (void)argc;

  if (IS_VALID_STRING(argv[1]) == true) {
    size_t tmp;
    if (sqc_str_parse_uint64(argv[1], &tmp) == SQC_RESULT_OK &&
        tmp > 0LL) {
      nthd = tmp;
    }
  }

  fprintf(stdout, "Creating...\n");
  st = sqc_pipeline_stage_create(&s, 0, "a_test",
                                    nthd,
                                    sizeof(void *), 1024,
                                    s_pre_pause,
                                    s_sched,
                                    s_setup,
                                    s_fetch,
                                    s_main,
                                    s_throw,
                                    s_shutdown,
                                    s_finalize,
                                    s_freeup);
  if (st == SQC_RESULT_OK) {
    fprintf(stdout, "Created.\n");
    fprintf(stdout, "Setting up...\n");
    st = sqc_pipeline_stage_setup(&s);
    if (st == SQC_RESULT_OK) {
      fprintf(stdout, "Set up.\n");
      fprintf(stdout, "Starting...\n");
      st = sqc_pipeline_stage_start(&s);
      if (st == SQC_RESULT_OK) {
        fprintf(stdout, "Started.\n");
        sleep(1);
        fprintf(stdout, "Opening the front door...\n");
        st = global_state_set(GLOBAL_STATE_STARTED);
        if (st == SQC_RESULT_OK) {
          fprintf(stdout, "The front door is open.\n");
          sleep(1);
          fprintf(stdout, "Shutting down...\n");
          st = sqc_pipeline_stage_shutdown(&s, SHUTDOWN_GRACEFULLY);
          if (st == SQC_RESULT_OK) {
            fprintf(stdout, "Shutdown accepted.\n");
            sleep(1);
            s_do_stop = true;
            fprintf(stdout, "Waiting shutdown...\n");
            st = sqc_pipeline_stage_wait(&s, 1000LL * 1000LL * 1000LL);
            if (st == SQC_RESULT_OK) {
              fprintf(stdout, "OK, Shutdown.\n");
            }
          }
        }
      }
    }
  }

  if (st != SQC_RESULT_OK) {
    sqc_perror(st);
  }

  fprintf(stdout, "Destroying...\n");
  sqc_pipeline_stage_destroy(&s);
  fprintf(stdout, "Destroyed.\nn");

  return (st == SQC_RESULT_OK) ? 0 : 1;
}
