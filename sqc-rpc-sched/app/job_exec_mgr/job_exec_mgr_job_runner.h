#pragma once

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "dbmgr.h"

__BEGIN_DECLS

///
/// @brief   A worker thread running a job; opaque, defined in job_exec_mgr.c.
///
typedef struct job_exec_mgr_worker job_exec_mgr_worker_t;

///
/// @brief   Outcome of waiting for the polling interval.
///
typedef enum {
  JOB_EXEC_MGR_WAIT_ELAPSED,    ///< The interval passed.
  JOB_EXEC_MGR_WAIT_STOPPING,   ///< Stopping; the job is left running in the DB.
  JOB_EXEC_MGR_WAIT_PREEMPTED,  ///< Preemption was requested; returned once per job.
} job_exec_mgr_wait_result_t;

///
/// @brief   Wait for the polling interval.
///
/// @param[in]     worker         A worker given to job_exec_mgr_job_runner_run().
/// @param[in]     interval_msec  A polling interval (millisec).
///
/// @return  Why the wait ended; stopping takes precedence over preemption.
///
typedef job_exec_mgr_wait_result_t (*job_exec_mgr_job_runner_wait_fn)(job_exec_mgr_worker_t *worker,
                                                                      uint32_t interval_msec);

///
/// @brief   Run a job on the QC and update the DB; skips it if cancelled, deleted or not queued.
///
/// @param[in]     ji_ptr     A job.
/// @param[in]     wait_fn    A function to wait for the polling interval.
/// @param[in]     worker     A worker running the job, passed to wait_fn.
/// @param[out]    preempted  true if the job was preempted and is queued again in the DB.
///
/// @retval SQC_RESULT_OK  Run or skipped; errors are recorded as the job status.
/// @retval others         Failed before running.
///
/// @details A preempted job is cancelled on the QC and its run is not charged to the group.
///
sqc_result_t
job_exec_mgr_job_runner_run(const dbmgr_job_info_t ji_ptr,
                            job_exec_mgr_job_runner_wait_fn wait_fn, job_exec_mgr_worker_t *worker,
                            bool *preempted);

__END_DECLS
