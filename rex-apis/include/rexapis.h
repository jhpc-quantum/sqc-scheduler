#ifndef REXAPIS_H_
#define REXAPIS_H_

///
/// @file    rexapis.h
/// @brief   C API to submit and manage jobs on quantum computers (QC).
///
/// @details Output strings are allocated with malloc() and must be freed by the caller with free().
///

#include <stddef.h>
#include <stdint.h>

#define REXAPIS_RESULT_OK (0)                   ///< Succeeded.
#define REXAPIS_RESULT_ANY_FAILURES (-1)        ///< Failed, any other reason (e.g. unexpected exception).
#define REXAPIS_RESULT_INVALID_ARGS (-2)        ///< Failed, invalid arguments or settings.
#define REXAPIS_RESULT_NO_MEMORY (-3)           ///< Failed, no memory.
#define REXAPIS_RESULT_UNSUPPORTED (-4)         ///< Failed, unsupported QC type or operation.
#define REXAPIS_RESULT_INVALID_JSON (-5)        ///< Failed, invalid JSON or missing key in a response.
#define REXAPIS_RESULT_RUNTIME_ERROR (-6)       ///< Failed, communication error or unexpected HTTP status.

///
/// @brief   QC types.
///
/// @details Only SLURM_REST, the three OQTOPUS types and IBM_DACC (when built with
/// REXAPIS_WITH_IBM_DACC) are supported; the others are reserved and return REXAPIS_RESULT_UNSUPPORTED.
/// Values are never renumbered.
///
typedef enum {
  REXAPIS_QC_TYPE_UNKNOW = 0,                       ///< Unknown.
  REXAPIS_QC_TYPE_RQC_REST = 1,                     ///< Reserved (RQC REST; unsupported).
  REXAPIS_QC_TYPE_IBM_REST = 2,                     ///< Reserved (IBM Q REST; unsupported).
  REXAPIS_QC_TYPE_SLURM_REST = 3,                   ///< Slurm REST API.
  REXAPIS_QC_TYPE_QTM_GRPC = 4,                     ///< Reserved (QTM gRPC; unsupported).
  REXAPIS_QC_TYPE_QTM_SIM_GRPC = 5,                 ///< Reserved (QTM simulator gRPC; unsupported).
  REXAPIS_QC_TYPE_IBM_DACC = 6,                     ///< IBM DACC (requires REXAPIS_WITH_IBM_DACC).
  REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN = 7,   ///< OQTOPUS REST API with a system token.
  REXAPIS_QC_TYPE_A_OQTOPUSREST_USER_TOKEN = 8,     ///< OQTOPUS REST API with a user token.
  REXAPIS_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN = 9,     ///< OQTOPUS REST API with both tokens.
  REXAPIS_QC_TYPE_NUM = 10,                         ///< Number of QC types.
} rexapis_qc_type_t;

///
/// @brief   Circuit formats.
///
typedef enum {
  REXAPIS_CIRCUIT_FMT_UNKNOW = 0,   ///< Unknown.
  REXAPIS_CIRCUIT_FMT_QASM = 1,     ///< OpenQASM.
  REXAPIS_CIRCUIT_FMT_QIR = 2,      ///< QIR.
  REXAPIS_CIRCUIT_FMT_QPY = 3,      ///< QPY.
  REXAPIS_CIRCUIT_FMT_JSON = 4,     ///< JSON.
  REXAPIS_CIRCUIT_FMT_NUM = 5,      ///< Number of circuit formats.
} rexapis_circuit_fmt_t;

///
/// @brief   Transpiler settings.
///
typedef enum {
  REXAPIS_TRANSPILER_UNKNOW = 0,    ///< Unknown.
  REXAPIS_TRANSPILER_NONE = 1,      ///< No transpilation.
  REXAPIS_TRANSPILER_PASS = 2,      ///< Pass-through.
  REXAPIS_TRANSPILER_NORMAL = 3,    ///< Normal transpilation.
  REXAPIS_TRANSPILER_NUM = 4,       ///< Number of transpiler settings.
} rexapis_transpiler_t;

///
/// @brief   Normalized job statuses returned by rexapis_get_job_status().
///
typedef enum {
  REXAPIS_JOB_STATUS_UNKNOW = 0,      ///< Unknown; the QC status is not mapped.
  REXAPIS_JOB_STATUS_RUNNING = 1,     ///< Not finished (queued, running, ...).
  REXAPIS_JOB_STATUS_SUCCEEDED = 2,   ///< Finished successfully; the result is available.
  REXAPIS_JOB_STATUS_FAILED = 3,      ///< Finished with failure.
  REXAPIS_JOB_STATUS_CANCELLED = 4,   ///< Cancelled.
  REXAPIS_JOB_STATUS_NUM = 5,         ///< Number of job statuses.
} rexapis_job_status_t;

// Kinds of backend information passed to rexapis_get_backend_info
#define REXAPIS_BACKEND_INFO_CONFIGURATION (0)  ///< Backend configuration.
#define REXAPIS_BACKEND_INFO_PROPERTIES (1)     ///< Backend properties.

// Log levels passed to rexapis_log_handler_t; values match sqc_log_level_t
#define REXAPIS_LOG_LEVEL_DEBUG (1)     ///< Debug.
#define REXAPIS_LOG_LEVEL_INFO (2)      ///< Informative.
#define REXAPIS_LOG_LEVEL_NOTICE (3)    ///< Notice.
#define REXAPIS_LOG_LEVEL_WARNING (4)   ///< Warning.
#define REXAPIS_LOG_LEVEL_ERROR (5)     ///< Error.
#define REXAPIS_LOG_LEVEL_FATAL (6)     ///< Fatal.

///
/// @brief   Log handler.
///
/// @param[in]     level      A log level (REXAPIS_LOG_LEVEL_*).
/// @param[in]     file       A source file name.
/// @param[in]     line       A source line.
/// @param[in]     func       A function name.
/// @param[in]     msg        A NUL-terminated message without trailing newline.
///
/// @details Called from any thread that calls the API; the handler must be thread-safe.
///
typedef void (*rexapis_log_handler_t)(int level, const char *file, int line,
                                      const char *func, const char *msg);

///
/// @brief   Client; holds immutable settings for one QC endpoint.
///
/// @details Opaque. Thread-safe: one client may be used from many threads at once.
/// No connection is kept; each call connects and disconnects.
///
typedef struct rexapis_client rexapis_client_t;

///
/// @brief   Client options.
///
/// @details Initialize with REXAPIS_CLIENT_OPTIONS_INIT.
///
typedef struct {
  uint32_t qc_type;             ///< A QC type (REXAPIS_QC_TYPE_*).
  const char *base_url;         ///< A base URL of the QC API; NULL is treated as empty.
  const char *default_token;    ///< An API token used when a call passes NULL; NULL is treated as empty.
  uint32_t timeout_msec;        ///< HTTP request timeout of OQTOPUS and Slurm; 0 for the default (30000).
  const char *slurm_system;     ///< A Slurm system ("rccs_cloud" or "roquo"); required for Slurm, not used by others.
} rexapis_client_options_t;

/// @brief   Initializer of rexapis_client_options_t.
#define REXAPIS_CLIENT_OPTIONS_INIT { REXAPIS_QC_TYPE_UNKNOW, NULL, NULL, 0, NULL }

///
/// @brief   Job submission request.
///
/// @details Initialize with REXAPIS_SUBMIT_REQUEST_INIT. circuit_fmt is used by IBM DACC and Slurm
/// (Slurm accepts only REXAPIS_CIRCUIT_FMT_JSON); transpiler is used only by IBM DACC;
/// remark is not used by the current QC types; account is used only by Slurm.
///
typedef struct {
  const char *qprogram;         ///< A quantum program (format depends on the QC); required.
  uint32_t circuit_fmt;         ///< A circuit format (REXAPIS_CIRCUIT_FMT_*).
  uint32_t shots;               ///< A number of shots.
  uint32_t transpiler;          ///< A transpiler setting (REXAPIS_TRANSPILER_*).
  const char *remark;           ///< A free text; NULL is treated as empty.
  const char *account;          ///< A Slurm account; not sent if NULL or empty.
} rexapis_submit_request_t;

/// @brief   Initializer of rexapis_submit_request_t.
#define REXAPIS_SUBMIT_REQUEST_INIT { NULL, REXAPIS_CIRCUIT_FMT_UNKNOW, 0, REXAPIS_TRANSPILER_UNKNOW, NULL, NULL }

///
/// @brief   Error details.
///
/// @details Created by the library on failure and returned through an output argument.
/// The caller destroys it with rexapis_error_destroy(). Not created on REXAPIS_RESULT_NO_MEMORY.
///
typedef struct {
  int code;             ///< REXAPIS_RESULT_*; same as the return value.
  int http_status;      ///< HTTP status of an unexpected response; 0 if none.
  char *qc_job_id;      ///< QC job ID if a remote job may remain (e.g. failed after registration); else NULL.
  char *message;        ///< Human readable message; never NULL.
} rexapis_error_t;

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

///
/// @brief   Set the log handler.
///
/// @param[in]     handler    A log handler, or NULL to restore the default (all levels to stderr).
///
/// @details The handler is process-wide.
///
void rexapis_set_log_handler(rexapis_log_handler_t handler);

///
/// @brief   Get the name of a job status.
///
/// @param[in]     status     A job status (REXAPIS_JOB_STATUS_*).
///
/// @return  A static string such as "RUNNING"; "UNKNOW" for an invalid value. Never NULL; do not free.
///
const char *rexapis_job_status_name(uint32_t status);

///
/// @brief   Create a client.
///
/// @param[in]     opts       Client options; strings are copied.
/// @param[out]    cli        A client on success; release with rexapis_client_destroy().
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument or *err not NULL.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_UNSUPPORTED     Failed, unsupported QC type.
///
int rexapis_client_create(const rexapis_client_options_t *opts, rexapis_client_t **cli, rexapis_error_t **err);

///
/// @brief   Destroy a client.
///
/// @param[in]     cli        A client, or NULL.
///
/// @details No call on the client may be in progress.
///
void rexapis_client_destroy(rexapis_client_t *cli);

///
/// @brief   Destroy error details.
///
/// @param[in]     err        Error details, or NULL.
///
void rexapis_error_destroy(rexapis_error_t *err);

///
/// @brief   Submit a job.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     req        A submission request.
/// @param[out]    qc_job_id  A QC job ID on success.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument, *err not NULL or invalid qprogram.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_INVALID_JSON    Failed, invalid response.
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error or unexpected HTTP status.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details If OQTOPUS fails after registering the job, (*err)->qc_job_id is set so that the job can be cleaned up.
/// It is also set if IBM DACC fails and whether the job was accepted is unknown.
/// Succeeds if the QC is found to have accepted the job although its response was lost (OQTOPUS and IBM DACC).
///
int rexapis_submit_job(rexapis_client_t *cli, const char *token, const rexapis_submit_request_t *req,
                       char **qc_job_id, rexapis_error_t **err);

///
/// @brief   Get the status of a job.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     qc_job_id  A QC job ID.
/// @param[out]    status     A normalized status (REXAPIS_JOB_STATUS_*) on success.
/// @param[out]    qc_status  A status string as the QC reports it (e.g. "PENDING") on success; NULL not to receive it.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument or *err not NULL.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_INVALID_JSON    Failed, invalid response or job not found.
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error or unexpected HTTP status.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details A QC status that rex-apis does not map succeeds with REXAPIS_JOB_STATUS_UNKNOW.
///
int rexapis_get_job_status(rexapis_client_t *cli, const char *token, const char *qc_job_id,
                           uint32_t *status, char **qc_status, rexapis_error_t **err);

///
/// @brief   Get the result of a job.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     qc_job_id  A QC job ID.
/// @param[out]    result     A result JSON on success.
/// @param[out]    result_len A length of the result; NULL not to receive it.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument, *err not NULL or invalid result storage settings (Slurm).
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_INVALID_JSON    Failed, invalid response or result.
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error or unexpected HTTP status.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Slurm reads the result from the job working directory first if the system is configured to,
/// then from the object storage. If the result is not found, it fails with REXAPIS_RESULT_ANY_FAILURES
/// and "Result not found: <qc_job_id>".
///
int rexapis_get_job_result(rexapis_client_t *cli, const char *token, const char *qc_job_id,
                           char **result, size_t *result_len, rexapis_error_t **err);

///
/// @brief   Cancel a job.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     qc_job_id  A QC job ID.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument or *err not NULL.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_UNSUPPORTED     Failed, unsupported operation.
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error or unexpected HTTP status.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
int rexapis_cancel_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err);

///
/// @brief   Delete a job.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     qc_job_id  A QC job ID.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument or *err not NULL.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_UNSUPPORTED     Failed, unsupported operation (Slurm).
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error or unexpected HTTP status.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
int rexapis_delete_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err);

///
/// @brief   Get backend information.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL to use the default token of the client.
/// @param[in]     kind       A kind of information (REXAPIS_BACKEND_INFO_*).
/// @param[out]    info       An information JSON on success.
/// @param[out]    info_len   A length of the information; NULL not to receive it.
/// @param[out]    err        Error details on failure; *err must be NULL on entry. NULL not to receive them.
///
/// @retval REXAPIS_RESULT_OK              Succeeded.
/// @retval REXAPIS_RESULT_INVALID_ARGS    Failed, NULL argument, *err not NULL, invalid kind or settings.
/// @retval REXAPIS_RESULT_NO_MEMORY       Failed, no memory.
/// @retval REXAPIS_RESULT_UNSUPPORTED     Failed, unsupported operation.
/// @retval REXAPIS_RESULT_INVALID_JSON    Failed, invalid response.
/// @retval REXAPIS_RESULT_RUNTIME_ERROR   Failed, communication error.
/// @retval REXAPIS_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Only IBM DACC is supported; the backend is the one configured in its settings.
///
int rexapis_get_backend_info(rexapis_client_t *cli, const char *token, uint32_t kind,
                             char **info, size_t *info_len, rexapis_error_t **err);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // REXAPIS_H_

