#include "rexapis.h"

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_rexapis.h"

static const uint32_t s_rexapis_qc_type_map[SQC_RPC_SCHED_QC_TYPE_NUM] = {
  [SQC_RPC_SCHED_QC_TYPE_UNKNOWN]                    = REXAPIS_QC_TYPE_UNKNOW,
  [SQC_RPC_SCHED_QC_TYPE_RQC_REST]                   = REXAPIS_QC_TYPE_RQC_REST,
  [SQC_RPC_SCHED_QC_TYPE_IBM_REST]                   = REXAPIS_QC_TYPE_IBM_REST,
  [SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN]    = REXAPIS_QC_TYPE_SLURM_REST,
  [SQC_RPC_SCHED_QC_TYPE_QTM_GRPC]                   = REXAPIS_QC_TYPE_QTM_GRPC,
  [SQC_RPC_SCHED_QC_TYPE_QTM_SIM_GRPC]               = REXAPIS_QC_TYPE_QTM_SIM_GRPC,
  [SQC_RPC_SCHED_QC_TYPE_IBM_DACC]                   = REXAPIS_QC_TYPE_IBM_DACC,
  [SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN] = REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN,
  [SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN]   = REXAPIS_QC_TYPE_A_OQTOPUSREST_USER_TOKEN,
  [SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN]   = REXAPIS_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN,
  [SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN]      = REXAPIS_QC_TYPE_SLURM_REST
};

static const uint32_t s_rexapis_circuit_fmt_map[SQC_RPC_SCHED_CIRCUIT_FMT_JSON_NUM] = {
  [SQC_RPC_SCHED_CIRCUIT_FMT_UNKNOWN] = REXAPIS_CIRCUIT_FMT_UNKNOW,
  [SQC_RPC_SCHED_CIRCUIT_FMT_QASM]    = REXAPIS_CIRCUIT_FMT_QASM,
  [SQC_RPC_SCHED_CIRCUIT_FMT_QIR]     = REXAPIS_CIRCUIT_FMT_QIR,
  [SQC_RPC_SCHED_CIRCUIT_FMT_QPY]     = REXAPIS_CIRCUIT_FMT_QPY,
  [SQC_RPC_SCHED_CIRCUIT_FMT_JSON]    = REXAPIS_CIRCUIT_FMT_JSON
};

static const uint32_t s_rexapis_transpiler_map[SQC_RPC_SCHED_TRANSPILER_NUM] = {
  [SQC_RPC_SCHED_TRANSPILER_UNKNOWN] = REXAPIS_TRANSPILER_UNKNOW,
  [SQC_RPC_SCHED_TRANSPILER_NONE]    = REXAPIS_TRANSPILER_NONE,
  [SQC_RPC_SCHED_TRANSPILER_PASS]    = REXAPIS_TRANSPILER_PASS,
  [SQC_RPC_SCHED_TRANSPILER_NORMAL]  = REXAPIS_TRANSPILER_NORMAL
};

static inline uint32_t
s_to_rexapis_qc_type(sqc_rpc_sched_qc_type_t qc_type) {
    if ((uint32_t)qc_type >= SQC_RPC_SCHED_QC_TYPE_NUM) {
        sqc_msg_warning("Failed to qc_type convert: %d\n", qc_type);
        return REXAPIS_QC_TYPE_UNKNOW;
    }

    return s_rexapis_qc_type_map[qc_type];
}

static inline uint32_t
s_to_rexapis_circuit_fmt(sqc_rpc_sched_circuit_fmt_t circuit_fmt) {
    if ((uint32_t)circuit_fmt >= SQC_RPC_SCHED_CIRCUIT_FMT_JSON_NUM) {
        sqc_msg_warning("Failed to circuit_fmt convert: %d\n", circuit_fmt);
        return REXAPIS_CIRCUIT_FMT_UNKNOW;
    }

    return s_rexapis_circuit_fmt_map[circuit_fmt];
}

static inline uint32_t
s_to_rexapis_transpiler(sqc_rpc_sched_transpiler_t transpiler) {
    if ((uint32_t)transpiler >= SQC_RPC_SCHED_TRANSPILER_NUM) {
        sqc_msg_warning("Failed to transpiler convert: %d\n", transpiler);
        return REXAPIS_TRANSPILER_UNKNOW;
    }

    return s_rexapis_transpiler_map[transpiler];
}

static inline sqc_result_t
s_rexapis_result_to_sqc_result(int ret) {
  switch (ret) {
    case REXAPIS_RESULT_OK: {
      return SQC_RESULT_OK;
    }
    case REXAPIS_RESULT_INVALID_ARGS: {
      return SQC_RESULT_INVALID_ARGS;
    }
    case REXAPIS_RESULT_NO_MEMORY: {
      return SQC_RESULT_NO_MEMORY;
    }
    case REXAPIS_RESULT_UNSUPPORTED: {
      return SQC_RESULT_UNSUPPORTED;
    }
    default: {
      return SQC_RESULT_ANY_FAILURES;
    }
  }
}

/* Forward rex-apis logs to the sqc logger; REXAPIS_LOG_LEVEL_* match sqc_log_level_t */
static void
s_rexapis_log(int level, const char *file, int line, const char *func, const char *msg) {
  sqc_log_level_t lv = (level >= SQC_LOG_LEVEL_DEBUG && level <= SQC_LOG_LEVEL_FATAL) ?
                       (sqc_log_level_t)level : SQC_LOG_LEVEL_UNKNOWN;
  /* Pass msg via "%s" so that '%' in msg is not interpreted */
  sqc_log_emit(lv, 1, file, line, func, "%s\n", msg);
}

/* Message of a failed rex-apis call; err is NULL on no memory */
static inline const char *
s_rexapis_err_msg(const rexapis_error_t *err) {
  return err != NULL ? err->message : "(no message)";
}

/* rex-apis clients by qc_type; created at initialization and destroyed at finalization */
static rexapis_client_t *s_rexapis_clients[SQC_RPC_SCHED_QC_TYPE_NUM];

static inline rexapis_client_t *
s_rexapis_get_client(sqc_rpc_sched_qc_type_t qc_type) {
  if ((uint32_t)qc_type >= SQC_RPC_SCHED_QC_TYPE_NUM) {
    return NULL;
  }

  return s_rexapis_clients[qc_type];
}

/* Map a rex-apis job status to qc_invoker's; anything but running/succeeded is a failure */
static inline qc_invoker_qc_status_t
s_rexapis_status_to_qc_status(uint32_t rexapis_status) {
  switch (rexapis_status) {
    case REXAPIS_JOB_STATUS_RUNNING: {
      return QC_INVOKER_QC_STATUS_RUNNING;
    }
    case REXAPIS_JOB_STATUS_SUCCEEDED: {
      return QC_INVOKER_QC_STATUS_SUCCEEDED;
    }
    default: {
      return QC_INVOKER_QC_STATUS_FAILED;
    }
  }
}


/*
 * export
 */


sqc_result_t
qc_invoker_rexapis_initialize(sqc_rpc_sched_qc_type_t qc_type,
                              const qc_invoker_rexapis_conf_t *conf) {
  rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
  rexapis_error_t *err = NULL;
  int ret;

  if ((uint32_t)qc_type >= SQC_RPC_SCHED_QC_TYPE_NUM || conf == NULL) {
    return SQC_RESULT_INVALID_ARGS;
  }

  // Keep the existing client so that it does not leak
  if (s_rexapis_clients[qc_type] != NULL) {
    return SQC_RESULT_OK;
  }

  rexapis_set_log_handler(s_rexapis_log);

  opts.qc_type = s_to_rexapis_qc_type(qc_type);
  opts.base_url = conf->base_url;
  opts.slurm_system = conf->slurm_system;
  ret = rexapis_client_create(&opts, &s_rexapis_clients[qc_type], &err);
  if (ret != REXAPIS_RESULT_OK) {
    /* e.g. IBM DACC when rex-apis is built without it */
    sqc_msg_warning("Failed to create rex-apis client: qc_type=%d, result=%d, err_msg=%s\n",
                    qc_type, ret, s_rexapis_err_msg(err));
    s_rexapis_clients[qc_type] = NULL;
  }
  rexapis_error_destroy(err);

  return s_rexapis_result_to_sqc_result(ret);
}

void
qc_invoker_rexapis_finalize(sqc_rpc_sched_qc_type_t qc_type) {
  if ((uint32_t)qc_type >= SQC_RPC_SCHED_QC_TYPE_NUM) {
    return;
  }

  rexapis_client_destroy(s_rexapis_clients[qc_type]);
  s_rexapis_clients[qc_type] = NULL;
}

sqc_result_t
qc_invoker_rexapis_submit(qc_invoker_job_t *job) {
  rexapis_submit_request_t submit_req = REXAPIS_SUBMIT_REQUEST_INIT;
  rexapis_client_t *cli = NULL;
  rexapis_error_t *err = NULL;
  int ret;

  if (job->token == NULL) {
    sqc_msg_error("Invalid arguments for submission: token must not be NULL: job_id=%s\n", job->job_id);
    return SQC_RESULT_INVALID_ARGS;
  }

  cli = s_rexapis_get_client(job->qc_type);
  if (cli == NULL) {
    sqc_msg_error("rex-apis client is not available: job_id=%s, qc_type=%d\n", job->job_id, job->qc_type);
    return SQC_RESULT_UNSUPPORTED;
  }

  submit_req.qprogram = job->qprogram;
  submit_req.circuit_fmt = s_to_rexapis_circuit_fmt(job->circuit_fmt);
  submit_req.shots = (uint32_t) job->shots;
  submit_req.transpiler = s_to_rexapis_transpiler(job->transpiler);
  submit_req.remark = job->remark;
  submit_req.account = job->account;
  ret = rexapis_submit_job(cli, job->token, &submit_req, &job->qc_job_id, &err);
  if (ret != REXAPIS_RESULT_OK) {
    // err->qc_job_id is set when a remote job may remain
    sqc_msg_error("Failed to submit_job: job_id=%s, qc_job_id=%s, err_msg=%s\n", job->job_id,
                  err != NULL && err->qc_job_id != NULL ? err->qc_job_id : "(none)", s_rexapis_err_msg(err));
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  sqc_msg_info("submit_job succeeded: job_id=%s, qc_job_id=%s\n", job->job_id, job->qc_job_id);

  return SQC_RESULT_OK;
}

sqc_result_t
qc_invoker_rexapis_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status) {
  uint32_t rexapis_status = REXAPIS_JOB_STATUS_UNKNOW;
  rexapis_error_t *err = NULL;
  int ret;

  ret = rexapis_get_job_status(s_rexapis_get_client(job->qc_type), job->token, job->qc_job_id,
                               &rexapis_status, qc_status, &err);
  if (ret != REXAPIS_RESULT_OK) {
    sqc_msg_error("Failed to get_job_status: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                  job->job_id, job->qc_job_id, s_rexapis_err_msg(err));
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  sqc_msg_debug(5, "get_job_status succeeded: job_id=%s, qc_job_id=%s, status=%s, qc_status=%s\n",
                job->job_id, job->qc_job_id, rexapis_job_status_name(rexapis_status), *qc_status);
  *st = s_rexapis_status_to_qc_status(rexapis_status);

  return SQC_RESULT_OK;
}

sqc_result_t
qc_invoker_rexapis_cancel(qc_invoker_job_t *job) {
  rexapis_error_t *err = NULL;
  int ret;

  ret = rexapis_cancel_job(s_rexapis_get_client(job->qc_type), job->token, job->qc_job_id, &err);
  if (ret != REXAPIS_RESULT_OK) {
    sqc_msg_error("Failed to cancel_job: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                  job->job_id, job->qc_job_id, s_rexapis_err_msg(err));
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  sqc_msg_info("cancel_job succeeded: job_id=%s, qc_job_id=%s\n", job->job_id, job->qc_job_id);

  return SQC_RESULT_OK;
}

sqc_result_t
qc_invoker_rexapis_delete(qc_invoker_job_t *job) {
  rexapis_error_t *err = NULL;
  int ret;

  ret = rexapis_delete_job(s_rexapis_get_client(job->qc_type), job->token, job->qc_job_id, &err);
  if (ret != REXAPIS_RESULT_OK) {
    sqc_msg_error("Failed to delete_job: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                  job->job_id, job->qc_job_id, s_rexapis_err_msg(err));
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  sqc_msg_info("delete_job succeeded: job_id=%s, qc_job_id=%s\n", job->job_id, job->qc_job_id);

  return SQC_RESULT_OK;
}

void
qc_invoker_rexapis_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason) {
  switch (reason) {
    case QC_INVOKER_CLEANUP_POLL_FAILED:
    case QC_INVOKER_CLEANUP_TIMED_OUT: {
      (void)qc_invoker_rexapis_cancel(job);
      break;
    }
    default: {
      // Finished on the QC, or the cancel has already failed
      break;
    }
  }
}

sqc_result_t
qc_invoker_rexapis_fetch(qc_invoker_job_t *job, char **result, size_t *result_len) {
  rexapis_error_t *err = NULL;
  int ret;

  ret = rexapis_get_job_result(s_rexapis_get_client(job->qc_type), job->token, job->qc_job_id,
                               result, result_len, &err);
  if (ret != REXAPIS_RESULT_OK) {
    sqc_msg_error("Failed to get_job_result: job_id=%s, qc_job_id=%s, err_msg=%s\n",
                  job->job_id, job->qc_job_id, s_rexapis_err_msg(err));
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  sqc_msg_info("get_job_result succeeded: job_id=%s, qc_job_id=%s, result_len=%zu\n",
               job->job_id, job->qc_job_id, *result_len);

  return SQC_RESULT_OK;
}

sqc_result_t
qc_invoker_rexapis_get_backend_info(sqc_rpc_sched_qc_type_t qc_type, const char *token,
                                    sqc_rpc_sched_backend_info_kind_t kind,
                                    char **info, char **msg) {
  uint32_t rexapis_kind;
  rexapis_client_t *cli = NULL;
  rexapis_error_t *err = NULL;
  int ret;

  if (token == NULL) {
    if (asprintf(msg, "token must not be NULL: qc_type=%d", (int) qc_type) < 0) {
      *msg = NULL;
    }
    return SQC_RESULT_INVALID_ARGS;
  }

  switch (kind) {
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_CONFIGURATION: {
      rexapis_kind = REXAPIS_BACKEND_INFO_CONFIGURATION;
      break;
    }
    case SQC_RPC_SCHED_BACKEND_INFO_KIND_PROPERTIES: {
      rexapis_kind = REXAPIS_BACKEND_INFO_PROPERTIES;
      break;
    }
    default: {
      return SQC_RESULT_INVALID_ARGS;
    }
  }

  cli = s_rexapis_get_client(qc_type);
  if (cli == NULL) {
    if (asprintf(msg, "rex-apis client is not available: qc_type=%d", (int) qc_type) < 0) {
      *msg = NULL;
    }
    return SQC_RESULT_UNSUPPORTED;
  }

  ret = rexapis_get_backend_info(cli, token, rexapis_kind, info, NULL, &err);
  if (ret != REXAPIS_RESULT_OK) {
    *msg = strdup(s_rexapis_err_msg(err)); // the caller frees it
    rexapis_error_destroy(err);
    return s_rexapis_result_to_sqc_result(ret);
  }

  return SQC_RESULT_OK;
}
