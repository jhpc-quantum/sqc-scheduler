#include <stdio.h>

#include "sqc_apis.h"

typedef enum {
  SEEMS_UNKNOWN = 0,
  SEEMS_V4 = 1,
  SEEMS_V6 = 2,
} af_guess_t;

sqc_result_t
parse_endpoint(const char *str,
               char *host, size_t hostlen, int *port,
               af_guess_t *guess, bool *is_onlynum);

static void
do_test(const char *str) {
  char host[4096];
  int port = -1;
  af_guess_t guess = SEEMS_UNKNOWN;
  bool is_onlynum;
  sqc_result_t ret = parse_endpoint(str, host, sizeof(host),
                                    &port, &guess, &is_onlynum);
  printf("ret=%d", (int) ret);
  if (ret == SQC_RESULT_OK) {
    const char *guess_name = NULL;
    switch (guess) {
    case SEEMS_V4:
      guess_name = "V4";
      break;
    case SEEMS_V6:
      guess_name = "V6";
      break;
    default:
      guess_name = "UNKNOWN";
      break;
    }
    printf(", host='%s', port=%d, guess=%s, is_onlynum=%d\n",
            host, port, guess_name, (int)is_onlynum);
  }
}

int
main(int argc, char *argv[]) {
  if (argc != 2) {
    fprintf(stderr, "Usage: %s STR\n", argv[0]);
    return 1;
  }
  do_test(argv[1]);
  return 0;
}
             
