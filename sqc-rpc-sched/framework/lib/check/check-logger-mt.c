/*
 * $__Copyright__$
 */
#include "sqc_apis.h"

#define MAX_THREADS	64
#define DEFAULT_THREADS	8
#define DEFAULT_LOOPS	20000

/*
 * Stress test for logging from multiple threads with log rotation.
 *
 * Usage:
 *   touch /tmp/t.log
 *   exp=$(SQC_LOG_FILE=/tmp/t.log SQC_LOG_ROTATESIZE=64k \
 *         ./check-logger-mt [threads(1-64) [loops]])
 *   cat /tmp/t.log* | grep -c 'check-logger-mt thread'   # equals $exp
 *
 * helgrind (check-logger-mt is a libtool wrapper):
 *   SQC_LOG_FILE=/tmp/t.log SQC_LOG_ROTATESIZE=64k \
 *     ../../../libtool --mode=execute valgrind --tool=helgrind \
 *     ./check-logger-mt 2 5000
 */

static long s_loops = DEFAULT_LOOPS;

static void *
s_worker(void *arg) {
  long id = (long)arg;

  for (long i = 0; i < s_loops; i++) {
    sqc_msg_info("check-logger-mt thread %ld line %ld\n", id, i);
  }

  return NULL;
}

int
main(int argc, const char *const argv[]) {
  pthread_t tids[MAX_THREADS];
  long nthreads = DEFAULT_THREADS;
  long i;

  if (argc > 1) {
    nthreads = strtol(argv[1], NULL, 10);
  }

  if (argc > 2) {
    s_loops = strtol(argv[2], NULL, 10);
  }

  if (nthreads < 1 || nthreads > MAX_THREADS || s_loops < 1) {
    fprintf(stderr, "usage: %s [threads(1-%d) [loops]]\n", argv[0], MAX_THREADS);
    return 1;
  }

  for (i = 0; i < nthreads; i++) {
    if (pthread_create(&tids[i], NULL, s_worker, (void *)i) != 0) {
      fprintf(stderr, "pthread_create failed.\n");
      return 1;
    }
  }

  for (i = 0; i < nthreads; i++) {
    (void)pthread_join(tids[i], NULL);
  }

  // Expected number of "check-logger-mt" lines in all log files
  printf("%ld\n", nthreads * s_loops);

  return 0;
}
