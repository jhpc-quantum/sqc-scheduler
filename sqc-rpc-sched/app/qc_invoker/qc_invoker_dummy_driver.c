#include <unistd.h>

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_driver.h"

#define SQC_RPC_SCHED_DUMMY_JOB_EXE_TIME 10 * 1000
#define DUMMY_MAX_PARALLEL_JOBS 1
#define DUMMY_PREEMPT_ENABLED false
#define DUMMY_PARALLEL_JOB_EXE_TIME (3 * 1000 * 1000)  // usec
#define DUMMY_PARALLEL_MAX_PARALLEL_JOBS 4
#define DUMMY_PARALLEL_PREEMPT_ENABLED true

#define DUMMY_RESULT "{" \
                     "   \"counts\": {" \
                     "      \"0011\": 227," \
                     "      \"0100\": 273," \
                     "      \"1001\": 257," \
                     "      \"1010\": 267 " \
                     "    }," \
                     "   \"properties\": {" \
                     "     \"0\": {" \
                     "       \"qubit_index\": 0," \
                     "       \"measurement_window_index\": 0" \
                     "     }," \
                     "     \"1\": {" \
                     "       \"qubit_index\": 1," \
                     "       \"measurement_window_index\": 0" \
                     "     }," \
                     "     \"2\": {" \
                     "       \"qubit_index\": 2," \
                     "       \"measurement_window_index\": 0" \
                     "     }," \
                     "     \"3\": {" \
                     "       \"qubit_index\": 3," \
                     "       \"measurement_window_index\": 0" \
                     "     }" \
                     "   }," \
                     "   \"transpiler_info\": {" \
                     "     \"physical_virtual_mapping\": {" \
                     "       \"0\": 3," \
                     "       \"1\": 1," \
                     "       \"2\": 0," \
                     "       \"3\": 2 " \
                     "     }" \
                     "   }," \
                     "   \"message\": \"SUCCESS!(dummy)\"" \
                     "}"

#define DUMMY_BACKEND_CONFIGURATION "{" \
                                    "  \"backend_name\": \"dummy_backend\"," \
                                    "  \"n_qubits\": 4," \
                                    "  \"message\": \"configuration(dummy)\"" \
                                    "}"

#define DUMMY_BACKEND_PROPERTIES "{" \
                                 "  \"backend_name\": \"dummy_backend\"," \
                                 "  \"qubits\": []," \
                                 "  \"message\": \"properties(dummy)\"" \
                                 "}"

static sqc_result_t
s_dummy_submit(qc_invoker_job_t *job);

static sqc_result_t
s_dummy_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status);

static sqc_result_t
s_dummy_cancel(qc_invoker_job_t *job);

static sqc_result_t
s_dummy_fetch(qc_invoker_job_t *job, char **result, size_t *result_len);

static sqc_result_t
s_dummy_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                         sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg);

static const qc_invoker_driver_t s_dummy_driver = {
  .name = "dummy",
  .polling_interval_msec = 0,  // poll never returns RUNNING
  .max_polling_count = 1,
  .max_parallel_jobs = DUMMY_MAX_PARALLEL_JOBS,
  .preempt_enabled = DUMMY_PREEMPT_ENABLED,
  .initialize = NULL,
  .select_token = NULL,
  .submit = s_dummy_submit,
  .poll = s_dummy_poll,
  .cancel = s_dummy_cancel,
  .fetch = s_dummy_fetch,
  .cleanup = NULL,
  .get_backend_info = s_dummy_get_backend_info,
};

// Same as the dummy driver but runs jobs in parallel and takes longer per job
static const qc_invoker_driver_t s_dummy_parallel_driver = {
  .name = "dummy-parallel",
  .polling_interval_msec = 0,  // poll never returns RUNNING
  .max_polling_count = 1,
  .max_parallel_jobs = DUMMY_PARALLEL_MAX_PARALLEL_JOBS,
  .preempt_enabled = DUMMY_PARALLEL_PREEMPT_ENABLED,
  .initialize = NULL,
  .select_token = NULL,
  .submit = s_dummy_submit,
  .poll = s_dummy_poll,
  .cancel = s_dummy_cancel,
  .fetch = s_dummy_fetch,
  .cleanup = NULL,
  .get_backend_info = s_dummy_get_backend_info,
};

/* No QC; the job has no qc_job_id */
static sqc_result_t
s_dummy_submit(qc_invoker_job_t *job) {
  (void)job;
  return SQC_RESULT_OK;
}

/* Finish after the virtual execution time; "fail" in remark makes the job fail */
static sqc_result_t
s_dummy_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  // Sleep for the virtual job's execution time.
  if (job->qc_type == SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL) {
    usleep(DUMMY_PARALLEL_JOB_EXE_TIME);
  } else {
    usleep(SQC_RPC_SCHED_DUMMY_JOB_EXE_TIME);
  }

  *qc_status = NULL;
  if (IS_VALID_STRING(job->remark) == true && strcmp(job->remark, "fail") == 0) {
    sqc_msg_error("Failed to retrieve information to calculate: job_id=%s\n", job->job_id);
    *st = QC_INVOKER_QC_STATUS_FAILED;
  } else {
    *st = QC_INVOKER_QC_STATUS_SUCCEEDED;
  }

  return SQC_RESULT_OK;
}

static sqc_result_t
s_dummy_cancel(qc_invoker_job_t *job) {
  (void)job;
  return SQC_RESULT_OK;
}

static sqc_result_t
s_dummy_fetch(qc_invoker_job_t *job, char **result, size_t *result_len) {
  (void)job;
  *result = strdup(DUMMY_RESULT);
  if (*result == NULL) {
    return SQC_RESULT_NO_MEMORY;
  }
  *result_len = strlen(DUMMY_RESULT);

  return SQC_RESULT_OK;
}

static sqc_result_t
s_dummy_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                         sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg) {
  const char *src;

  (void)qc_type;
  (void)msg;
  switch (kind) {
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION: {
      src = DUMMY_BACKEND_CONFIGURATION;
      break;
    }
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES: {
      src = DUMMY_BACKEND_PROPERTIES;
      break;
    }
    default: {
      return SQC_RESULT_INVALID_ARGS;
    }
  }

  *info = strdup(src);
  return (*info != NULL) ? SQC_RESULT_OK : SQC_RESULT_NO_MEMORY;
}


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_dummy_driver(void) {
  return &s_dummy_driver;
}


const qc_invoker_driver_t *
qc_invoker_get_dummy_parallel_driver(void) {
  return &s_dummy_parallel_driver;
}
