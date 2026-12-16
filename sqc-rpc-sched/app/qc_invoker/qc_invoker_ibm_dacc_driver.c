#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_driver.h"
#include "qc_invoker_rexapis.h"

#define IBM_DACC_REST_BASE_URL "ibm-dacc-dummy-url"
#define IBM_DACC_REST_TOKEN "" // empty uses kApiKey in ibm_dacc_config.hpp
#define IBM_DACC_REST_POLLING_INTERVAL 5000 // msec
#define IBM_DACC_REST_MAX_POLLING_COUNT 720 // 1 hour
#define IBM_DACC_REST_MAX_PARALLEL_JOBS 1
#define IBM_DACC_REST_PREEMPT_ENABLED true

static const qc_invoker_rexapis_conf_t s_ibm_dacc_rexapis_conf = {
  .base_url = IBM_DACC_REST_BASE_URL,
};

static sqc_result_t
s_ibm_dacc_initialize(sqc_rpc_sched_qc_type_t qc_type);

static sqc_result_t
s_ibm_dacc_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);

static void
s_ibm_dacc_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason);

static sqc_result_t
s_ibm_dacc_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                            sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg);

static const qc_invoker_driver_t s_ibm_dacc_driver = {
  .name = "ibm_dacc",
  .polling_interval_msec = IBM_DACC_REST_POLLING_INTERVAL,
  .max_polling_count = IBM_DACC_REST_MAX_POLLING_COUNT,
  .max_parallel_jobs = IBM_DACC_REST_MAX_PARALLEL_JOBS,
  .preempt_enabled = IBM_DACC_REST_PREEMPT_ENABLED,
  .initialize = s_ibm_dacc_initialize,
  .finalize = qc_invoker_rexapis_finalize,
  .select_token = s_ibm_dacc_select_token,
  .submit = qc_invoker_rexapis_submit,
  .poll = qc_invoker_rexapis_poll,
  .cancel = qc_invoker_rexapis_cancel,
  .fetch = qc_invoker_rexapis_fetch,
  .cleanup = s_ibm_dacc_cleanup,
  .get_backend_info = s_ibm_dacc_get_backend_info,
};

static sqc_result_t
s_ibm_dacc_initialize(sqc_rpc_sched_qc_type_t qc_type) {
  return qc_invoker_rexapis_initialize(qc_type, &s_ibm_dacc_rexapis_conf);
}

static sqc_result_t
s_ibm_dacc_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  (void)ji_ptr;
  sqc_msg_info("invoke IBM DACC\n");
  job->token = strdup(IBM_DACC_REST_TOKEN);
  return (job->token != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
}

/* Delete the job, after cancelling it if it may be running */
static void
s_ibm_dacc_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason) {
  switch (reason) {
    case QC_INVOKER_CLEANUP_POLL_FAILED:
    case QC_INVOKER_CLEANUP_TIMED_OUT:
    case QC_INVOKER_CLEANUP_QC_FAILED: {
      // A successful cancel has also deleted the job in rex-apis
      if (qc_invoker_rexapis_cancel(job) == SQC_RESULT_OK) {
        return;
      }
      break;
    }
    case QC_INVOKER_CLEANUP_FETCH_FAILED:
    case QC_INVOKER_CLEANUP_CANCEL_FAILED: {
      break;
    }
    default: {
      return;
    }
  }

  (void)qc_invoker_rexapis_delete(job);
}

static sqc_result_t
s_ibm_dacc_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                            sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg) {
  return qc_invoker_rexapis_get_backend_info(qc_type, IBM_DACC_REST_TOKEN, kind, info, msg);
}


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_ibm_dacc_driver(void) {
  return &s_ibm_dacc_driver;
}
