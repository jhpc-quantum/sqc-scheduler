#pragma once


///
/// @file        job_exec_mgr.h
///
/// @brief       Execution of jobs on the QC: job sequence, status checks and DB updates.
///

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"
#include "dbmgr.h"

__BEGIN_DECLS

///
/// @brief   Register job_exec_mgr as a module.
///
/// @details Register it after dbmgr and before job_sched, so that it is finalized after job_sched
/// and before dbmgr. The worker threads start with the module and are joined at its finalize.
///
sqc_result_t
job_exec_mgr_register(void);

///
/// @brief   Wait until a job can be started.
///
/// @param[in]     nsec       A maximum wait time (nanosec), or negative to wait forever.
///
/// @retval SQC_RESULT_OK              A slot is free.
/// @retval SQC_RESULT_TIMEDOUT        No slot was freed within nsec.
/// @retval SQC_RESULT_NOT_OPERATIONAL Stopping or not initialized.
///
/// @details Only one thread may call this and job_exec_mgr_start_job().
///
sqc_result_t
job_exec_mgr_wait_slot(sqc_chrono_t nsec);

///
/// @brief   Start a queued job on a free worker and return at once.
///
/// @param[in]     ji_ptr     A job.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, ji_ptr is NULL.
/// @retval SQC_RESULT_BUSY            Failed, no free slot.
/// @retval SQC_RESULT_NOT_OPERATIONAL Failed, stopping or not initialized.
///
/// @details A failure of the job itself is recorded as the job status. A job skipped (cancelled,
/// deleted or not queued) or not started due to stopping only frees its slot.
///
sqc_result_t
job_exec_mgr_start_job(dbmgr_job_info_t ji_ptr);

///
/// @brief   Request preemption of the running jobs with priority below below_priority.
///
/// @param[in]     below_priority  Jobs with a lower priority are preempted.
///
/// @retval SQC_RESULT_OK              Requested for at least one job.
/// @retval SQC_RESULT_NOT_FOUND       No job to preempt (already requested ones are skipped).
/// @retval SQC_RESULT_UNSUPPORTED     Preemption is disabled for the QC.
/// @retval SQC_RESULT_NOT_OPERATIONAL Stopping or not initialized.
///
/// @details Returns at once. A worker preempts its job at the next polling wait; a job is
/// cancelled on the QC, queued again in the DB and handed back by job_exec_mgr_get_preempted_job().
///
sqc_result_t
job_exec_mgr_preempt_jobs(uint8_t below_priority);

///
/// @brief   Take a preempted job, which is queued again in the DB.
///
/// @param[out]    ji_ptr     A preempted job, or NULL if none.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_NOT_FOUND       No preempted job.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, ji_ptr is NULL.
/// @retval SQC_RESULT_NOT_OPERATIONAL Failed, not initialized.
///
/// @details A job's slot is freed when it is handed back, so take the jobs before starting a job.
///
sqc_result_t
job_exec_mgr_get_preempted_job(dbmgr_job_info_t *ji_ptr);

__END_DECLS
