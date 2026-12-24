#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "dbmgr.h"

#include "qc_invoker_driver.h"
#include "qc_invoker_rexapis.h"

#define SLURM_REST_SYSTEM "dummy"
#define SLURM_REST_BASE_URL "slurm-dummy-url"
#define SLURM_REST_TOKEN "slurm-dummy-token"
#define SLURM_REST_ACCOUNT "" // account of system token jobs; not sent if empty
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

static sqc_result_t
s_slurm_select_account(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);

static const qc_invoker_driver_t s_slurm_driver = {
  .name = "slurm",
  .polling_interval_msec = SLURM_REST_POLLING_INTERVAL,
  .max_polling_count = SLURM_REST_MAX_POLLING_COUNT,
  .max_parallel_jobs = SLURM_REST_MAX_PARALLEL_JOBS,
  .preempt_enabled = SLURM_REST_PREEMPT_ENABLED,
  .initialize = s_slurm_initialize,
  .finalize = qc_invoker_rexapis_finalize,
  .select_token = s_slurm_select_token,
  .select_account = s_slurm_select_account,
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

/* Get a valid user token into *user_token; false if absent or empty */
static bool
s_slurm_get_user_token(const dbmgr_job_info_t ji_ptr, char **user_token) {
  if (dbmgr_ji_get_user_token(ji_ptr, user_token) == SQC_RESULT_OK &&
      IS_VALID_STRING(*user_token) == true) {
    return true;
  }

  free((void *) *user_token);
  *user_token = NULL;
  return false;
}

/* Set job->token by qc_type to the user token or SLURM_REST_TOKEN */
static sqc_result_t
s_slurm_select_token(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  char *user_token = NULL;

  switch (job->qc_type) {
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN: {
      sqc_msg_info("invoke Slurm REST(system)\n");
      job->token = strdup(SLURM_REST_TOKEN);
      break;
    }
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN: {
      if (s_slurm_get_user_token(ji_ptr, &user_token) == false) {
        sqc_msg_error("Failed to slurm_invoke: Failed to get user_token.\n");
        return SQC_RESULT_ANY_FAILURES;
      }
      sqc_msg_info("invoke Slurm REST(user)\n");
      job->token = user_token;  // ownership moved to job
      break;
    }
    default: {
      sqc_msg_error("Failed to slurm_invoke: Invalid qc-type=%d\n", job->qc_type);
      return SQC_RESULT_ANY_FAILURES;
    }
  }

  return (job->token != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
}

/* Set job->account by qc_type to SLURM_REST_ACCOUNT or the group ID */
static sqc_result_t
s_slurm_select_account(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;

  switch (job->qc_type) {
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN: {
      job->account = strdup(SLURM_REST_ACCOUNT);
      return (job->account != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
    }
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN: {
      rc = dbmgr_ji_get_group_id(ji_ptr, &job->account);
      if (rc != SQC_RESULT_OK) {
        sqc_msg_error("Failed to slurm_invoke: Failed to get group_id: job_id=%s, err_msg=%s\n",
                      job->job_id, sqc_error_get_string(rc));
        return rc;
      }
      // The default group is used when no group is specified; it is not a Slurm account
      if (IS_VALID_STRING(job->account) == false ||
          strcmp(job->account, SQC_RPC_SCHED_DEFAULT_GROUP_ID) == 0) {
        sqc_msg_error("Failed to slurm_invoke: A group other than '%s' is required: job_id=%s\n",
                      SQC_RPC_SCHED_DEFAULT_GROUP_ID, job->job_id);
        return SQC_RESULT_ANY_FAILURES;
      }
      return SQC_RESULT_OK;
    }
    default: {
      sqc_msg_error("Failed to slurm_invoke: Invalid qc-type=%d\n", job->qc_type);
      return SQC_RESULT_ANY_FAILURES;
    }
  }
}


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_slurm_driver(void) {
  return &s_slurm_driver;
}
