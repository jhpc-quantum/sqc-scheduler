/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"
#include "sqc_pipeline_stage_internal.h"





typedef struct {
  sqc_pipeline_stage_record m_stg;

  sqc_mutex_t m_lock;

  size_t m_n_max_count;
  size_t m_mod;

  size_t *m_counts;
} test_stage_record;
typedef test_stage_record 	*test_stage_t;





static void
s_pre_pause(const sqc_pipeline_stage_t *sptr) {
  (void)sptr;

  sqc_msg_debug(1, "called.\n");
}


static sqc_result_t
s_setup(const sqc_pipeline_stage_t *sptr) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  test_stage_t t = (test_stage_t)(*sptr);

  sqc_msg_debug(1, "called.\n");

  t->m_counts = (size_t *)malloc(sizeof(size_t) *
                                 t->m_stg.m_n_workers);
  if (t->m_counts != NULL &&
      (ret = sqc_mutex_create(&(t->m_lock))) == SQC_RESULT_OK) {
    size_t i;

    for (i = 0; i < t->m_stg.m_n_workers; i++) {
      t->m_counts[i] = 0LL;
    }

    ret = SQC_RESULT_OK;
  } else {
    if (t->m_counts == NULL) {
      ret = SQC_RESULT_NO_MEMORY;
    }
  }

  return ret;
}


static sqc_result_t
s_fetch(const sqc_pipeline_stage_t *sptr,
        size_t idx, void *buf, size_t max) {
  test_stage_t t = (test_stage_t)(*sptr);

  (void)buf;
  (void)max;

  if (t->m_counts[idx] < t->m_n_max_count) {
    return (sqc_result_t)max;
  } else {
    return 0LL;
  }
}


static sqc_result_t
s_main(const sqc_pipeline_stage_t *sptr,
       size_t idx, void *buf, size_t n) {
  test_stage_t t = (test_stage_t)(*sptr);

  (void)buf;

  if (t->m_counts[idx] < t->m_n_max_count) {

#if 0
    if (t->m_mod > 0 && (t->m_counts[idx] % t->m_mod) == 0) {
      (void)sqc_mutex_lock(&(t->m_lock));
      fprintf(stderr, "idx " PFSZ(u) ": " PFSZ(u) "\n",
              idx, t->m_counts[idx]);
      (void)sqc_mutex_unlock(&(t->m_lock));
    }
#endif

    t->m_counts[idx]++;

    return (sqc_result_t)n;
  } else {
    (void)sqc_mutex_lock(&(t->m_lock));
    fprintf(stderr, "idx " PFSZ(u) ": " PFSZ(u) "\n",
            idx, t->m_counts[idx]);
    (void)sqc_mutex_unlock(&(t->m_lock));
    return 0LL;
  }
}


static sqc_result_t
s_throw(const sqc_pipeline_stage_t *sptr,
        size_t idx, void *buf, size_t n) {
  test_stage_t t = (test_stage_t)(*sptr);

  (void)buf;

  if (t->m_counts[idx] < t->m_n_max_count) {
    return (sqc_result_t)n;
  } else {
    return 0LL;
  }
}


static sqc_result_t
s_sched(const sqc_pipeline_stage_t *sptr,
        void *buf, size_t n, void *hint) {
  (void)sptr;
  (void)buf;
  (void)hint;

  sqc_msg_debug(1, "called.\n");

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





int
main(int argc, const char *const argv[]) {
  sqc_result_t st = SQC_RESULT_ANY_FAILURES;
  test_stage_t t = NULL;
  size_t tmp;

  size_t nthd = 1;
  size_t c_max = 1000LL * 1000LL * 100LL;
  size_t mod = 0;

  sqc_chrono_t t_begin;
  sqc_chrono_t t_end;
  sqc_chrono_t t_total;

  (void)argc;

  WHAT_TIME_IS_IT_NOW_IN_NSEC(t_begin);

  if (IS_VALID_STRING(argv[1]) == true) {
    if (sqc_str_parse_uint64(argv[1], &tmp) == SQC_RESULT_OK &&
        tmp > 0LL) {
      nthd = tmp;
    }
    if (IS_VALID_STRING(argv[2]) == true) {
      if (sqc_str_parse_uint64(argv[2], &tmp) == SQC_RESULT_OK &&
          tmp > 0LL) {
        c_max = tmp;
      }
      if (IS_VALID_STRING(argv[3]) == true) {
        if (sqc_str_parse_uint64(argv[3], &tmp) == SQC_RESULT_OK) {
          mod = tmp;
        }
      }
    }
  }

  st = sqc_pipeline_stage_create((sqc_pipeline_stage_t *)&t,
                                    sizeof(*t), "a_test",
                                    nthd,
                                    sizeof(void *), 1024,
                                    s_pre_pause,
                                    s_sched,
                                    s_setup,
                                    /* s_fetch, */ NULL,
                                    s_main,
                                    /* s_throw, */ NULL,
                                    s_shutdown,
                                    s_finalize,
                                    s_freeup);
  if (st == SQC_RESULT_OK) {
    t->m_n_max_count = c_max;
    t->m_mod = mod;

    st = sqc_pipeline_stage_setup((sqc_pipeline_stage_t *)&t);
    if (st == SQC_RESULT_OK) {
      st = sqc_pipeline_stage_start((sqc_pipeline_stage_t *)&t);
      if (st == SQC_RESULT_OK) {
        WHAT_TIME_IS_IT_NOW_IN_NSEC(t_begin);
        st = global_state_set(GLOBAL_STATE_STARTED);
        if (st == SQC_RESULT_OK) {
          sleep(1);
          st = sqc_pipeline_stage_shutdown((sqc_pipeline_stage_t *)&t,
                                              SHUTDOWN_GRACEFULLY);
          if (st == SQC_RESULT_OK) {
            st = sqc_pipeline_stage_wait((sqc_pipeline_stage_t *)&t,
                                            -1LL);
          }
        }
      }
    }
  }

  WHAT_TIME_IS_IT_NOW_IN_NSEC(t_end);

  t_total = t_end - t_begin;

  if (st != SQC_RESULT_OK) {
    sqc_perror(st);
  }

  fprintf(stdout,
          "total %f sec.\n\n"
          "single thd throughput: %f Mops/s\n"
          "total throuput:        %f Mops/s\n\n"

          "%f nsec/op\n",

          (double)t_total / 1000.0 / 1000.0 / 1000.0,
          (double)c_max / (double)t_total * 1000.0,
          (double)c_max * (double)nthd / (double)t_total * 1000.0,
          (double)t_total / (double)c_max);

  return (st == SQC_RESULT_OK) ? 0 : 1;
}
