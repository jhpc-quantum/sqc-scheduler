#include "sqc_apis.h"
#include "sqc_thread_internal.h"
#include "sqc_rpc_sched_conf.h"
#include "dbmgr.h"

#include "qc_invoker.h"
#include "qc_invoker_driver.h"

static pthread_once_t s_qc_invoker_init_once = PTHREAD_ONCE_INIT;

/* The driver initialized by s_qc_invoker_init_driver() and its qc_type; finalized by qc_invoker_finalize() */
static const qc_invoker_driver_t *s_qc_invoker_inited_driver = NULL;
static sqc_rpc_sched_qc_type_t s_qc_invoker_inited_qc_type = SQC_RPC_SCHED_QC_TYPE_UNKNOWN;

/* Initialize only the driver of the configured qc_type */
static void
s_qc_invoker_init_driver(void) {
  sqc_rpc_sched_qc_type_t qc_type = sqc_rpc_sched_conf_get_qc_type();
  const qc_invoker_driver_t *driver = qc_invoker_get_driver(qc_type);
  sqc_result_t rc;

  if (driver == NULL) {
    return;
  }

  s_qc_invoker_inited_driver = driver;
  s_qc_invoker_inited_qc_type = qc_type;

  if (driver->initialize == NULL) {
    return;
  }

  rc = driver->initialize(qc_type);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_warning("Failed to initialize driver: qc_type=%d, driver=%s, err_msg=%s\n",
                    qc_type, driver->name, sqc_error_get_string(rc));
  }
}

/* Return the driver of qc_type after initializing the configured one */
static inline const qc_invoker_driver_t *
s_qc_invoker_get_driver(sqc_rpc_sched_qc_type_t qc_type) {
  (void)pthread_once(&s_qc_invoker_init_once, s_qc_invoker_init_driver);

  return qc_invoker_get_driver(qc_type);
}

/* Set up job from the job info (read only); see qc_invoker_job_create() */
static sqc_result_t
s_qc_invoker_job_setup(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;

  rc = dbmgr_ji_get_job_id(ji_ptr, &job->job_id);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get job_id for invocation: err_msg=%s\n", sqc_error_get_string(rc));
    return rc;
  }

  rc = dbmgr_ji_get_qc_type(ji_ptr, &job->qc_type);
  if (rc != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get qc_type: job_id=%s, err_msg=%s\n",
                  job->job_id, sqc_error_get_string(rc));
    return rc;
  }

  job->driver = s_qc_invoker_get_driver(job->qc_type);
  if (job->driver == NULL) {
    sqc_msg_error("Unknown qc_type: job_id=%s, qc_type=%d\n", job->job_id, job->qc_type);
    return SQC_RESULT_UNSUPPORTED;
  }

  if (dbmgr_ji_get_qprogram(ji_ptr, &job->qprogram) != SQC_RESULT_OK ||
      dbmgr_ji_get_circuit_fmt(ji_ptr, &job->circuit_fmt) != SQC_RESULT_OK ||
      dbmgr_ji_get_shots(ji_ptr, &job->shots) != SQC_RESULT_OK ||
      dbmgr_ji_get_transpiler(ji_ptr, &job->transpiler) != SQC_RESULT_OK ||
      dbmgr_ji_get_remark(ji_ptr, &job->remark) != SQC_RESULT_OK) {
    sqc_msg_error("Failed to get job_info for invocation: job_id=%s\n", job->job_id);
    return SQC_RESULT_ANY_FAILURES;
  }

  if (job->driver->select_token != NULL) {
    rc = job->driver->select_token(ji_ptr, job);
    if (rc != SQC_RESULT_OK) {
      return rc;
    }
  }

  if (job->driver->select_account != NULL) {
    rc = job->driver->select_account(ji_ptr, job);
    if (rc != SQC_RESULT_OK) {
      return rc;
    }
  }

  return SQC_RESULT_OK;
}


/*
 * export
 */


void
qc_invoker_finalize(void) {
  const qc_invoker_driver_t *driver = s_qc_invoker_inited_driver;

  if (driver == NULL) {
    return;
  }

  if (driver->finalize != NULL) {
    driver->finalize(s_qc_invoker_inited_qc_type);
  }

  s_qc_invoker_inited_driver = NULL;
  s_qc_invoker_inited_qc_type = SQC_RPC_SCHED_QC_TYPE_UNKNOWN;
}


sqc_result_t
qc_invoker_job_create(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t **job) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  qc_invoker_job_t *new_job = NULL;

  if (ji_ptr == NULL || job == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }
  *job = NULL;

  new_job = (qc_invoker_job_t *) calloc(1, sizeof(*new_job));
  if (new_job == NULL) {
    return SQC_RESULT_NO_MEMORY;
  }

  rc = s_qc_invoker_job_setup(ji_ptr, new_job);
  if (rc != SQC_RESULT_OK) {
    qc_invoker_job_destroy(new_job);
    return rc;
  }

  *job = new_job;
  return SQC_RESULT_OK;
}


void
qc_invoker_job_destroy(qc_invoker_job_t *job) {
  if (job == NULL) {
    return;
  }

  free(job->job_id);
  free(job->qprogram);
  free(job->remark);
  free(job->token);
  free(job->account);
  free(job->qc_job_id);
  free(job);
}


sqc_result_t
qc_invoker_get_max_parallel_jobs(sqc_rpc_sched_qc_type_t qc_type, uint32_t *max_parallel_jobs) {
  const qc_invoker_driver_t *driver = NULL;

  if (max_parallel_jobs == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }

  driver = qc_invoker_get_driver(qc_type);
  if (driver == NULL) {
    return SQC_RESULT_UNSUPPORTED;
  }

  *max_parallel_jobs = driver->max_parallel_jobs;

  return SQC_RESULT_OK;
}


sqc_result_t
qc_invoker_get_preempt_enabled(sqc_rpc_sched_qc_type_t qc_type, bool *enabled) {
  const qc_invoker_driver_t *driver = NULL;

  if (enabled == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }

  driver = qc_invoker_get_driver(qc_type);
  if (driver == NULL) {
    return SQC_RESULT_UNSUPPORTED;
  }

  *enabled = driver->preempt_enabled;

  return SQC_RESULT_OK;
}


void
qc_invoker_job_get_polling(const qc_invoker_job_t *job, uint32_t *interval_msec, uint32_t *max_count) {
  *interval_msec = job->driver->polling_interval_msec;
  *max_count = job->driver->max_polling_count;
}


sqc_result_t
qc_invoker_submit(qc_invoker_job_t *job, const char **qc_job_id) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;

  if (job == NULL || qc_job_id == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }
  *qc_job_id = NULL;

  rc = job->driver->submit(job);
  if (rc == SQC_RESULT_OK) {
    *qc_job_id = job->qc_job_id;
  }

  return rc;
}


sqc_result_t
qc_invoker_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  if (job == NULL || st == NULL || qc_status == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }
  *qc_status = NULL;

  return job->driver->poll(job, st, qc_status);
}


sqc_result_t
qc_invoker_cancel(qc_invoker_job_t *job) {
  if (job == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }

  return job->driver->cancel(job);
}


sqc_result_t
qc_invoker_fetch(qc_invoker_job_t *job, char **result, size_t *result_len) {
  if (job == NULL || result == NULL || result_len == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }
  *result = NULL;
  *result_len = 0;

  return job->driver->fetch(job, result, result_len);
}


void
qc_invoker_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason) {
  if (job == NULL || job->qc_job_id == NULL || job->driver->cleanup == NULL) {
    return;
  }

  sqc_msg_info("Cleaning up job on the QC: job_id=%s, qc_job_id=%s, reason=%d\n",
               job->job_id, job->qc_job_id, (int) reason);

  job->driver->cleanup(job, reason);
}


sqc_result_t
qc_invoker_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                            sqc_rpc_sched_backend_info_kind_t kind,
                            char **info, char **msg) {
  sqc_result_t rc = SQC_RESULT_ANY_FAILURES;
  const qc_invoker_driver_t *driver = NULL;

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
    goto done;
  }

  driver = s_qc_invoker_get_driver(qc_type);
  if (driver == NULL || driver->get_backend_info == NULL) {
    rc = SQC_RESULT_UNSUPPORTED;
    if (asprintf(msg, "Backend info is not supported: qc_type=%d", (int) qc_type) < 0) {
      *msg = NULL;
    }
    goto done;
  }

  sqc_msg_info("Getting backend info: qc_type=%d, kind=%d\n", qc_type, kind);
  rc = driver->get_backend_info(qc_type, kind, info, msg);

done:
  if (rc == SQC_RESULT_OK) {
    sqc_msg_info("Got backend info: qc_type=%d, kind=%d, info_len=%zu\n",
                 qc_type, kind, strlen(*info));
  } else {
    free(*info);
    *info = NULL;
    sqc_msg_error("Failed to get backend info: qc_type=%d, kind=%d, err_msg=%s\n",
                  qc_type, kind, *msg != NULL ? *msg : sqc_error_get_string(rc));
  }

  return rc;
}
