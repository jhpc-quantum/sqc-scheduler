/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"





/*
 * A large key.
 */
typedef struct {
  uint64_t key;
  char name[256];
} aPair;





static inline aPair *
new_pair(uint64_t key, const char *name) {
  aPair *ret = (aPair *)malloc(sizeof(aPair));
  if (ret != NULL) {
    memset((void *)ret, 0, sizeof(aPair));
    ret->key = key;
    if (IS_VALID_STRING(name) == true) {
      snprintf(ret->name, sizeof(ret->name), "%s", name);
    }
  }
  return ret;
}


static void
delete_pair(void *p) {
  free(p);
}


static inline void
dump_pair(aPair *pPtr) {
  sqc_msg_debug(1, "Key: " PF64S(20, u) ",\tval: '%s'\n",
                   pPtr->key,
                   (IS_VALID_STRING(pPtr->name) == true) ?
                   pPtr->name : "");
}


static bool
iter_proc(const void *key, void *val, sqc_hashentry_t he, void *arg) {
  aPair *pPtr;
  bool ret = false;
  size_t *cPtr = (size_t *)arg;
  (void)key;
  (void)he;

  if (val != NULL) {
    pPtr = (aPair *)val;
    dump_pair(pPtr);
    if (cPtr != NULL) {
      *cPtr = *cPtr + 1;
    }
    ret = true;
  }

  if (ret == false) {
    sqc_msg_error("?????\n");
  }
  return ret;
}


static inline void
llrand(uint64_t *vPtr) {
  uint64_t r0 = (uint64_t)random();
  uint64_t r1 = (uint64_t)random();
  *vPtr = (r0 << 32) | r1;
}





int
main(int argc, const char *const argv[]) {
  int ret = 1;
  aPair *pPtr;
  aPair *val;
  sqc_result_t rc;
  sqc_hashmap_t ht = NULL;
  size_t i;
  uint64_t key;
  size_t iter_count = 0;
  char valbuf[1024];
  size_t n_entry = 1000000;
  aPair *pairs = NULL;
  const char *msg = NULL;
  sqc_chrono_t start, end;

  (void)argc;

  if (IS_VALID_STRING(argv[1]) == true) {
    int64_t tmp;
    if (sqc_str_parse_int64(argv[1], &tmp) == SQC_RESULT_OK) {
      if (tmp > 0) {
        n_entry = (size_t)tmp;
      }
    }
  }
  pairs = (aPair *)malloc(sizeof(aPair) * n_entry);
  if (pairs == NULL) {
    goto done;
  }

  srand((unsigned int)time(NULL));

  /*
   * Creation
   */
  if ((rc = sqc_hashmap_create(&ht,
                                  sizeof(aPair),
                                  delete_pair)) != SQC_RESULT_OK) {
    sqc_perror(rc);
    goto done;
  }

  /*
   * Insertion
   */
  for (i = 0; i < n_entry; i++) {
    llrand(&key);
    snprintf(valbuf, sizeof(valbuf), PF64(u), key);
    val = pPtr = new_pair(key, valbuf);
    rc = sqc_hashmap_add(&ht, (void *)pPtr, (void **)&val, false);
    if (rc != SQC_RESULT_OK) {
      sqc_perror(rc);
      goto done;
    } else {
      if (val != NULL) {
        sqc_exit_fatal("val must be NULL.\n");
      }
    }
    pairs[i] = *pPtr;
  }

  /*
   * Iteration
   */
  start = sqc_chrono_now();
  rc = sqc_hashmap_iterate(&ht, iter_proc, &iter_count);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("iter_count: " PFSZS(20, u) "\n", iter_count);
    sqc_perror(rc);
    goto done;
  }
  end = sqc_chrono_now();
  fprintf(stdout,
          "Full iteration for " PFSZ(u) " entries:\t%15.3f usec.\n"
          "\t\t\t\t\t\t(%f nsec/iter)\n",
          n_entry, (double)(end - start) / 1000.0,
          (double)(end - start) / (double)n_entry);

  if (iter_count != n_entry) {
    sqc_exit_fatal("# of entry and # of iteration mismatched.\n");
  }

  /*
   * Full match serch
   */
  start = sqc_chrono_now();
  for (i = 0; i < n_entry; i++) {
    rc = sqc_hashmap_find(&ht, (void *)&pairs[i], (void **)&pPtr);
    if (rc != SQC_RESULT_OK) {
      sqc_perror(rc);
      sqc_exit_fatal("rc must be SQC_RESULT_OK.\n");
    }
  }
  end = sqc_chrono_now();
  fprintf(stdout,
          "Full-match search for " PFSZ(u) " entries:\t%15.3f usec.\n"
          "\t\t\t\t\t\t(%f nsec/search)\n",
          n_entry, (double)(end - start) / 1000.0,
          (double)(end - start) / (double)n_entry);

  /*
   * Random key search
   */
  for (i = 0; i < n_entry; i++) {
    llrand(&(pairs[i].key));
    snprintf(pairs[i].name, sizeof(pairs[i].name), PF64(u), pairs[i].key);
  }

  start = sqc_chrono_now();
  for (i = 0; i < n_entry; i++) {
    rc = sqc_hashmap_find(&ht, (void *)&pairs[i], (void **)&pPtr);
    if (rc != SQC_RESULT_OK && rc != SQC_RESULT_NOT_FOUND) {
      sqc_perror(rc);
      sqc_exit_fatal("rc must be SQC_RESULT_OK.\n");
    }
  }
  end = sqc_chrono_now();
  fprintf(stdout,
          "Random key search for " PFSZ(u) " entries:\t%15.3f usec.\n"
          "\t\t\t\t\t\t(%f nsec/search)\n",
          n_entry, (double)(end - start) / 1000.0,
          (double)(end - start) / (double)n_entry);


  /*
   * Statistics
   */
  rc = sqc_hashmap_statistics(&ht, &msg);
  if (rc != SQC_RESULT_OK) {
    sqc_perror(rc);
  }
  fprintf(stdout, "%s\n", msg);
  free((void *)msg);

  ret = 0;

done:
  if (ht != NULL) {
    sqc_hashmap_destroy(&ht, true);
  }
  free((void *)pairs);
  return ret;
}
