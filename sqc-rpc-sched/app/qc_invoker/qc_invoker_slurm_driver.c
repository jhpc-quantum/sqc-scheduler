#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_driver.h"
#include "qc_invoker_rexapis.h"

#define SLURM_REST_SYSTEM "dummy"
#define SLURM_REST_BASE_URL "slurm-dummy-url"
#define SLURM_REST_TOKEN "slurm-dummy-token"
#define SLURM_REST_POLLING_INTERVAL 5000 // msec
#define SLURM_REST_MAX_POLLING_COUNT 60
#define SLURM_REST_MAX_PARALLEL_JOBS 1
#define SLURM_REST_PREEMPT_ENABLED false

static const qc_invoker_rexapis_conf_t s_slurm_rexapis_conf = {
  .base_url = SLURM_REST_BASE_URL,
  .slurm_system = SLURM_REST_SYSTEM,
};

static sqc_result_t
s_slurm_initialize(sqc_rpc_sched_qc_type_t qc_type);

static sqc_result_t
s_slurm_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);

static const qc_invoker_driver_t s_slurm_driver = {
  .name = "slurm",
  .polling_interval_msec = SLURM_REST_POLLING_INTERVAL,
  .max_polling_count = SLURM_REST_MAX_POLLING_COUNT,
  .max_parallel_jobs = SLURM_REST_MAX_PARALLEL_JOBS,
  .preempt_enabled = SLURM_REST_PREEMPT_ENABLED,
  .initialize = s_slurm_initialize,
  .finalize = qc_invoker_rexapis_finalize,
  .select_token = s_slurm_select_token,
  .submit = qc_invoker_rexapis_submit,
  .poll = qc_invoker_rexapis_poll,
  .cancel = qc_invoker_rexapis_cancel,
  .fetch = qc_invoker_rexapis_fetch,
  .cleanup = qc_invoker_rexapis_cleanup,
  .get_backend_info = NULL,
};

static sqc_result_t
s_slurm_initialize(sqc_rpc_sched_qc_type_t qc_type) {
  return qc_invoker_rexapis_initialize(qc_type, &s_slurm_rexapis_conf);
}

static sqc_result_t
s_slurm_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  (void)ji_ptr;
  sqc_msg_info("invoke Slurm REST\n");
  job->token = strdup(SLURM_REST_TOKEN);
  return (job->token != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
}


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_slurm_driver(void) {
  return &s_slurm_driver;
}
