/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"


static sqc_result_t
s_main_proc(const sqc_thread_t *selfptr, void *arg) {
  volatile size_t a = 0;

  (void)selfptr;
  (void)arg;

  while (true) {
    a++;
  }

  return SQC_RESULT_OK;
}


int
main(int argc, char const *const argv[]) {
  sqc_result_t ret = SQC_RESULT_ANY_FAILURES;
  int cpu = 0;
  sqc_thread_t thd = NULL;

  if (argc > 1) {
    int tmp;
    if (sqc_str_parse_int32(argv[1], &tmp) == SQC_RESULT_OK &&
        tmp > 0) {
      cpu = tmp;
    }
  }

  if ((ret = sqc_thread_create(&thd,
                                  s_main_proc,
                                  NULL,
                                  NULL,
                                  (const char *) "thread",
                                  (void *) NULL)) == SQC_RESULT_OK) {
    if ((ret = sqc_thread_set_cpu_affinity(&thd,
               -1)) == SQC_RESULT_OK &&
        (ret = sqc_thread_set_cpu_affinity(&thd,
               cpu)) == SQC_RESULT_OK) {
      if ((ret = sqc_thread_start(&thd, false)) == SQC_RESULT_OK) {
        ret = sqc_thread_wait(&thd, -1LL);
      }
    }
  }

  if (ret != SQC_RESULT_OK) {
    sqc_perror(ret);
    return 1;
  } else {
    return 0;
  }
}
