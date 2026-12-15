/* 
 * $__Copyright__$
 */
#include "sqc_apis.h"


#


typedef struct {
  uint64_t key;		/* The key */
  const char *name;
} aPair;





static inline aPair *
new_pair(uint64_t key, const char *name) {
  aPair *ret = (aPair *)malloc(sizeof(aPair));
  if (ret != NULL) {
    ret->key = key;
    ret->name = (IS_VALID_STRING(name) == true ?
                 strdup(name) : NULL);
  }
  return ret;
}


static void
delete_pair(void *p) {
  if (p != NULL) {
    aPair *aPtr = (aPair *)p;
    free((void *)(aPtr->name));
    free(p);
  }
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





#if defined(SQC_ARCH_64_BITS)
#define keyRef(key)	(key)
#elif defined(SQC_ARCH_32_BITS)
#define keyRef(key)	(&(key))
#else
#error Sorry we can not live like this.
#endif /* SQC_ARCH_64_BITS || SQC_ARCH_32_BITS */


int
main(int argc, const char *const argv[]) {
  int ret = 1;
  aPair *pPtr;
  sqc_result_t rc;
  sqc_hashmap_t ht = NULL;
  size_t i;
  uint64_t key;
  size_t iter_count = 0;
  char valbuf[1024];
  size_t n_entry = 1000000;
  uint64_t *keys = NULL;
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
  keys = (uint64_t *)malloc(sizeof(uint64_t) * n_entry);
  if (keys == NULL) {
    goto done;
  }

  srand((unsigned int)time(NULL));

  /*
   * Creation
   */
  if ((rc = sqc_hashmap_create(&ht,
                                  sizeof(uint64_t),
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
    pPtr = new_pair(key, valbuf);
    rc = sqc_hashmap_add(&ht, (void *)keyRef(pPtr->key),
                            (void **)&pPtr, false);
    if (rc != SQC_RESULT_OK) {
      sqc_perror(rc);
      goto done;
    } else {
      if (pPtr != NULL) {
        sqc_exit_fatal("pPtr must be NULL.\n");
      }
    }
    keys[i] = key;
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
    rc = sqc_hashmap_find(&ht, (void *)keyRef(keys[i]),
                             (void **)&pPtr);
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
    llrand(&keys[i]);
  }

  start = sqc_chrono_now();
  for (i = 0; i < n_entry; i++) {
    rc = sqc_hashmap_find(&ht, (void *)keyRef(keys[i]), (void **)&pPtr);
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
  free((void *)keys);
  return ret;
}
