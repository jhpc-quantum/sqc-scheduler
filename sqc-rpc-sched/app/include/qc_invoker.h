#pragma once


///
/// @file        qc_invoker.h
///
/// @brief       Communication with the QC of each QC type (jobs and backend info).
///

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"
#include "dbmgr.h"

__BEGIN_DECLS

///
/// @brief   A job prepared for a QC (opaque).
///
typedef struct qc_invoker_job qc_invoker_job_t;

///
/// @brief   Job status on the QC side.
///
typedef enum {
  QC_INVOKER_QC_STATUS_RUNNING = 0,   ///< Not finished.
  QC_INVOKER_QC_STATUS_SUCCEEDED,     ///< Finished successfully; the result is available.
  QC_INVOKER_QC_STATUS_FAILED,        ///< Failed, cancelled or unknown on the QC side.
} qc_invoker_qc_status_t;

///
/// @brief   Why a job left on the QC is cleaned up.
///
typedef enum {
  QC_INVOKER_CLEANUP_POLL_FAILED = 0,   ///< The job status could not be got; the job may be running.
  QC_INVOKER_CLEANUP_TIMED_OUT,         ///< Polling timed out; the job is running.
  QC_INVOKER_CLEANUP_QC_FAILED,         ///< The job failed or was cancelled on the QC, or its status is unknown.
  QC_INVOKER_CLEANUP_FETCH_FAILED,      ///< The job succeeded but its result could not be got.
  QC_INVOKER_CLEANUP_CANCEL_FAILED,     ///< Cancelling the job (on request or for preemption) failed.
} qc_invoker_cleanup_reason_t;

///
/// @brief   Finalize the driver of the configured QC type (e.g. destroy its rex-apis client).
///
/// @details Call once at process finalization after all calls to qc_invoker have returned;
/// not thread-safe. Does nothing if the driver has not been initialized (it is initialized on
/// first use). qc_invoker must not be used afterward.
///
void
qc_invoker_finalize(void);

///
/// @brief   Get the maximum number of jobs running at the same time on the QC of a QC type.
///
/// @param[in]     qc_type            A QC type.
/// @param[out]    max_parallel_jobs  The number on success.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, unsupported qc_type.
///
sqc_result_t
qc_invoker_get_max_parallel_jobs(sqc_rpc_sched_qc_type_t qc_type, uint32_t *max_parallel_jobs);

///
/// @brief   Get whether high priority jobs may preempt running low priority jobs on the QC of a QC type.
///
/// @param[in]     qc_type        A QC type.
/// @param[out]    enabled        true if enabled, on success.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, unsupported qc_type.
///
sqc_result_t
qc_invoker_get_preempt_enabled(sqc_rpc_sched_qc_type_t qc_type, bool *enabled);

///
/// @brief   Create a job for the QC from a job in dbmgr.
///
/// @param[in]     ji_ptr     A job.
/// @param[out]    job        A created job on success.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, unsupported qc_type.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason (e.g. no user token).
///
/// @details Only reads dbmgr and copies the values; ji_ptr is not kept.
/// Other values may be returned when getting the job info from dbmgr fails.
/// The caller destroys *job with qc_invoker_job_destroy().
///
sqc_result_t
qc_invoker_job_create(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t **job);

///
/// @brief   Destroy a job.
///
/// @param[in]     job        A job, or NULL.
///
void
qc_invoker_job_destroy(qc_invoker_job_t *job);

///
/// @brief   Get the polling settings of a job.
///
/// @param[in]     job              A job.
/// @param[out]    interval_msec    An interval of job status polling.
/// @param[out]    max_count        A maximum number of polls before timing out.
///
void
qc_invoker_job_get_polling(const qc_invoker_job_t *job, uint32_t *interval_msec, uint32_t *max_count);

///
/// @brief   Submit a job to the QC.
///
/// @param[in]     job        A job.
/// @param[out]    qc_job_id  A QC job ID on success, or NULL if the QC has none.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument or invalid job.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, the client is not available.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details *qc_job_id points into job and is valid until the job is destroyed.
///
sqc_result_t
qc_invoker_submit(qc_invoker_job_t *job, const char **qc_job_id);

///
/// @brief   Get the status of a submitted job from the QC once.
///
/// @param[in]     job        A job.
/// @param[out]    st         A job status on success.
/// @param[out]    qc_status  A raw QC status on success, or NULL.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Does not wait. The caller frees *qc_status.
///
sqc_result_t
qc_invoker_poll(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status);

///
/// @brief   Cancel a submitted job on the QC.
///
/// @param[in]     job        A job.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
sqc_result_t
qc_invoker_cancel(qc_invoker_job_t *job);

///
/// @brief   Get the result of a succeeded job from the QC.
///
/// @param[in]     job          A job.
/// @param[out]    result       A result on success.
/// @param[out]    result_len   A length of the result on success.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details The caller frees *result.
///
sqc_result_t
qc_invoker_fetch(qc_invoker_job_t *job, char **result, size_t *result_len);

///
/// @brief   Clean up a job left on the QC (cancel, delete or nothing, as the driver decides).
///
/// @param[in]     job        A job.
/// @param[in]     reason     Why the job is cleaned up.
///
/// @details Best effort; failures are only logged. Does nothing if job is NULL or has no QC job ID.
///
void
qc_invoker_cleanup(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason);

///
/// @brief   Get backend info of a QC type.
///
/// @param[in]     qc_type    A QC type.
/// @param[in]     kind       A kind of backend info.
/// @param[out]    info       Backend info JSON on success.
/// @param[out]    msg        An error message on failure, or NULL.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument or invalid kind.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, qc_type does not support backend info.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Gets the info from the QC every time (no cache). The caller frees *info and *msg.
///
sqc_result_t
qc_invoker_get_backend_info(sqc_rpc_sched_qc_type_t qc_type,
                            sqc_rpc_sched_backend_info_kind_t kind,
                            char **info, char **msg);

__END_DECLS
