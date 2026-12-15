#include "sqc_apis.h"
#include "sqc_rpc_sched.h"
#include "sqc_rpc_sched_conf.h"
#include "dbmgr.h"
#include "qc_invoker.h"

#include "sched_service.h"

// signature matches qc_invoker_get_backend_info()
typedef sqc_result_t (*sched_service_get_backend_info_fn_t)(sqc_rpc_sched_qc_type_t,
                                                            sqc_rpc_sched_backend_info_kind_t,
                                                            char **, char **);

// defaults to the real qc_invoker; swapped only by white-box unit tests
static sched_service_get_backend_info_fn_t s_qc_invoker_get_backend_info =
    qc_invoker_get_backend_info;

/* TTL of cached backend info; 0 for an invalid kind */
static inline sqc_chrono_t
s_sched_service_backend_info_ttl(sqc_rpc_sched_backend_info_kind_t kind) {
  switch (kind) {
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION: {
      return SQC_RPC_SCHED_BACKEND_INFO_CONFIGURATION_TTL;
    }
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES: {
      return SQC_RPC_SCHED_BACKEND_INFO_PROPERTIES_TTL;
    }
    default: {
      return 0;
    }
  }
}


/*
 * export
 */


sqc_result_t
sched_service_get_backend_info(sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  sqc_result_t cache_rc;
  sqc_rpc_sched_qc_type_t qc_type = sqc_rpc_sched_conf_get_qc_type();
  sqc_chrono_t fetched_time = 0;
  sqc_chrono_t age;
  char *cached = NULL;

  if (info == NULL || msg == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }
  *info = NULL;
  *msg = NULL;

  if (kind != SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION &&
      kind != SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES) {
    rc = SQC_RESULT_INVALID_ARGS;
    if (asprintf(msg, "Invalid backend info kind: %d", (int) kind) < 0) {
      *msg = NULL;
    }
    sqc_msg_error("Failed to get backend info: qc_type=%d, kind=%d, err_msg=%s\n",
                  qc_type, kind, *msg != NULL ? *msg : sqc_error_get_string(rc));
    return rc;
  }

  // Use the cached info only while it is within its TTL
  cache_rc = dbmgr_bi_get(qc_type, kind, &cached, &fetched_time);
  age = sqc_chrono_now() - fetched_time;
  if (cache_rc == SQC_RESULT_OK && age >= 0 && age < s_sched_service_backend_info_ttl(kind)) {
    sqc_msg_info("Backend info cache hit: qc_type=%d, kind=%d, age_sec=%lld\n",
                 qc_type, kind, (long long)(age / (1000LL * 1000LL * 1000LL)));
    sqc_msg_info("Got backend info: qc_type=%d, kind=%d, info_len=%zu\n",
                 qc_type, kind, strlen(cached));
    *info = cached;
    return SQC_RESULT_OK;  // ownership moved to *info
  }
  free(cached);  // stale or missing cache
  cached = NULL;

  rc = s_qc_invoker_get_backend_info(qc_type, kind, info, msg);
  if (rc == SQC_RESULT_OK) {
    cache_rc = dbmgr_bi_set(qc_type, kind, *info, sqc_chrono_now());
    if (cache_rc != SQC_RESULT_OK) {
      sqc_msg_warning("Failed to cache backend info: qc_type=%d, kind=%d, err=%s\n",
                      qc_type, kind, sqc_error_get_string(cache_rc));
    }
  }

  return rc;
}
