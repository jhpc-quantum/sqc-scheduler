#pragma once


///
/// @file        qc_invoker_rexapis.h
///
/// @brief       Common processing of drivers that use rex-apis.
///

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_driver.h"

__BEGIN_DECLS

///
/// @brief   Connection settings of a driver via rex-apis.
///
typedef struct qc_invoker_rexapis_conf {
  const char *base_url;             ///< A base URL of the QC API.
  const char *slurm_system;         ///< A Slurm system; required for Slurm, NULL for others.
} qc_invoker_rexapis_conf_t;

///
/// @brief   Initialize rex-apis for a QC type by creating its client.
///
/// @param[in]     qc_type    A QC type.
/// @param[in]     conf       Settings of the client.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, qc_type out of range, conf is NULL or invalid settings.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, rex-apis does not support qc_type (e.g. built without it).
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Call at initialization; not thread-safe. Does nothing if the client of qc_type already exists.
/// Also sets the rex-apis log handler.
///
sqc_result_t
qc_invoker_rexapis_initialize(sqc_rpc_sched_qc_type_t qc_type,
                              const qc_invoker_rexapis_conf_t *conf);

///
/// @brief   Finalize rex-apis for a QC type by destroying its client.
///
/// @param[in]     qc_type    A QC type.
///
/// @details Call at finalization after all calls on the client have returned; not thread-safe.
/// Does nothing if qc_type is out of range or has no client.
///
void
qc_invoker_rexapis_finalize(sqc_rpc_sched_qc_type_t qc_type);

///
/// @brief   Submit a job via rex-apis; driver function of qc_invoker_submit().
///
/// @param[in]     job        A job; job->token must not be NULL (may be empty).
///
/// @retval SQC_RESULT_OK              Succeeded; job->qc_job_id is set.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, job->token is NULL or rex-apis rejected the request.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, the client is not available.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
sqc_result_t
qc_invoker_rexapis_submit(qc_invoker_job_t *job);

///
/// @brief   Get the job status once via rex-apis; driver function of qc_invoker_poll().
///
/// @param[in]     job        A submitted job.
/// @param[out]    st         A job status on success.
/// @param[out]    qc_status  A raw QC status on success, or NULL.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, or other values converted from rex-apis.
///
sqc_result_t
qc_invoker_rexapis_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status);

///
/// @brief   Cancel a job via rex-apis; driver function of qc_invoker_cancel().
///
/// @param[in]     job        A submitted job.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, or other values converted from rex-apis.
///
sqc_result_t
qc_invoker_rexapis_cancel(qc_invoker_job_t *job);

///
/// @brief   Delete a job via rex-apis.
///
/// @param[in]     job        A submitted job.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, the QC does not support it.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, or other values converted from rex-apis.
///
sqc_result_t
qc_invoker_rexapis_delete(qc_invoker_job_t *job);

///
/// @brief   Cancel a job that may be running; driver function of qc_invoker_cleanup().
///
/// @param[in]     job        A submitted job.
/// @param[in]     reason     Why the job is cleaned up; does nothing if the job is not running.
///
void
qc_invoker_rexapis_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason);

///
/// @brief   Get the job result via rex-apis; driver function of qc_invoker_fetch().
///
/// @param[in]     job          A succeeded job.
/// @param[out]    result       A result on success.
/// @param[out]    result_len   A length of the result on success.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, or other values converted from rex-apis.
///
sqc_result_t
qc_invoker_rexapis_fetch(qc_invoker_job_t *job, char **result, size_t *result_len);

///
/// @brief   Get backend info via rex-apis.
///
/// @param[in]     qc_type    A QC type.
/// @param[in]     token      An API token to use; must not be NULL (may be empty).
/// @param[in]     kind       A kind of backend info.
/// @param[out]    info       Backend info JSON on success.
/// @param[out]    msg        An error message on failure, or NULL.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, token is NULL, invalid kind or arguments.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, the client is not available or the QC does not support it.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details The caller frees *info and *msg.
///
sqc_result_t
qc_invoker_rexapis_get_backend_info(sqc_rpc_sched_qc_type_t qc_type, const char *token,
                                    sqc_rpc_sched_backend_info_kind_t kind,
                                    char **info, char **msg);

__END_DECLS
