#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "dbmgr.h"

#include "qc_invoker_driver.h"
#include "qc_invoker_rexapis.h"

#define OQTOPUS_REST_BASE_URL "oqtopus-dummy-url"
#define OQTOPUS_REST_TOKEN "oqtopus-dummy-token"
#define OQTOPUS_REST_POLLING_INTERVAL 1000 // msec
#define OQTOPUS_REST_MAX_POLLING_COUNT 60
#define OQTOPUS_REST_MAX_PARALLEL_JOBS 1
#define OQTOPUS_REST_PREEMPT_ENABLED false

static const qc_invoker_rexapis_conf_t s_oqtopus_rexapis_conf = {
  .base_url = OQTOPUS_REST_BASE_URL,
};

static sqc_result_t
s_oqtopus_initialize(sqc_rpc_sched_qc_type_t qc_type);

static sqc_result_t
s_oqtopus_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);

static const qc_invoker_driver_t s_oqtopus_driver = {
  .name = "oqtopus",
  .polling_interval_msec = OQTOPUS_REST_POLLING_INTERVAL,
  .max_polling_count = OQTOPUS_REST_MAX_POLLING_COUNT,
  .max_parallel_jobs = OQTOPUS_REST_MAX_PARALLEL_JOBS,
  .preempt_enabled = OQTOPUS_REST_PREEMPT_ENABLED,
  .initialize = s_oqtopus_initialize,
  .finalize = qc_invoker_rexapis_finalize,
  .select_token = s_oqtopus_select_token,
  .submit = qc_invoker_rexapis_submit,
  .poll = qc_invoker_rexapis_poll,
  .cancel = qc_invoker_rexapis_cancel,
  .fetch = qc_invoker_rexapis_fetch,
  .cleanup = qc_invoker_rexapis_cleanup,
  .get_backend_info = NULL,
};

static sqc_result_t
s_oqtopus_initialize(sqc_rpc_sched_qc_type_t qc_type) {
  return qc_invoker_rexapis_initialize(qc_type, &s_oqtopus_rexapis_conf);
}

/* Get a valid user token into *user_token; false if absent or empty */
static bool
s_oqtopus_get_user_token(const dbmgr_job_info_t ji_ptr, char **user_token) {
  if (dbmgr_ji_get_user_token(ji_ptr, user_token) == SQC_RESULT_OK &&
      IS_VALID_STRING(*user_token) == true) {
    return true;
  }

  free((void *) *user_token);
  *user_token = NULL;
  return false;
}

/* Set job->token by qc_type to the user token or OQTOPUS_REST_TOKEN */
static sqc_result_t
s_oqtopus_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  char *user_token = NULL;

  switch (job->qc_type) {
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN: {
      sqc_msg_info("invoke OQTOPUS REST(system)\n");
      job->token = strdup(OQTOPUS_REST_TOKEN);
      break;
    }
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN: {
      if (s_oqtopus_get_user_token(ji_ptr, &user_token) == false) {
        sqc_msg_error("Failed to oqtopus_invoke: Failed to get user_token.\n");
        return SQC_RESULT_ANY_FAILURES;
      }
      sqc_msg_info("invoke OQTOPUS REST(user)\n");
      job->token = user_token;  // ownership moved to job
      break;
    }
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN: {
      if (s_oqtopus_get_user_token(ji_ptr, &user_token) == true) {
        sqc_msg_info("invoke OQTOPUS REST(both-user)\n");
        job->token = user_token;  // ownership moved to job
      } else {
        sqc_msg_info("invoke OQTOPUS REST(both-system)\n");
        job->token = strdup(OQTOPUS_REST_TOKEN);
      }
      break;
    }
    default: {
      sqc_msg_error("Failed to oqtopus_invoke: Invalid qc-type=%d\n", job->qc_type);
      return SQC_RESULT_ANY_FAILURES;
    }
  }

  return (job->token != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
}


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_oqtopus_driver(void) {
  return &s_oqtopus_driver;
}
