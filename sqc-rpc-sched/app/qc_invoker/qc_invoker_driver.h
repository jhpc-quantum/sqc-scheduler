#pragma once


///
/// @file        qc_invoker_driver.h
///
/// @brief       Driver interface of qc_invoker and lookup by QC type.
///

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "dbmgr.h"
#include "qc_invoker.h"

__BEGIN_DECLS

typedef struct qc_invoker_driver qc_invoker_driver_t;

///
/// @brief   A job prepared for a QC; all values are copies of the job info.
///
struct qc_invoker_job {
  const qc_invoker_driver_t *driver;        ///< The driver of qc_type.
  char *job_id;                             ///< A job ID.
  sqc_rpc_sched_qc_type_t qc_type;          ///< A QC type.
  char *qprogram;                           ///< A quantum program.
  sqc_rpc_sched_circuit_fmt_t circuit_fmt;  ///< A circuit format.
  size_t shots;                             ///< A number of shots.
  sqc_rpc_sched_transpiler_t transpiler;    ///< A transpiler.
  char *remark;                             ///< A remark.
  char *token;                              ///< An API token, or NULL if the driver uses none.
  char *account;                            ///< An account charged on the QC, or NULL if the driver uses none.
  char *qc_job_id;                          ///< A QC job ID after submission, or NULL.
};

///
/// @brief   Driver for one or more QC types.
///
/// @details Each driver file defines one as a static constant and returns it from its getter.
/// The job functions have the same contracts as the qc_invoker_* ones.
///
struct qc_invoker_driver {
  const char *name;                 ///< A driver name.
  uint32_t polling_interval_msec;   ///< An interval of job status polling.
  uint32_t max_polling_count;       ///< A maximum number of polls before timing out.
  uint32_t max_parallel_jobs;       ///< A maximum number of jobs running at the same time.
  bool preempt_enabled;             ///< Whether high priority jobs may preempt running low priority jobs.
  /// Initialize the driver for qc_type; called once for the configured qc_type. NULL if not needed.
  sqc_result_t (*initialize)(sqc_rpc_sched_qc_type_t qc_type);
  /// Release what initialize created for qc_type. NULL if not needed.
  void (*finalize)(sqc_rpc_sched_qc_type_t qc_type);
  /// Set job->token from the job info (read only). NULL if the driver uses no token.
  sqc_result_t (*select_token)(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);
  /// Set job->account from the job info (read only). NULL if the driver uses no account.
  sqc_result_t (*select_account)(const dbmgr_job_info_t ji_ptr, qc_invoker_job_t *job);
  /// Submit a job and set job->qc_job_id (may stay NULL).
  sqc_result_t (*submit)(qc_invoker_job_t *job);
  /// Get the job status once.
  sqc_result_t (*poll)(qc_invoker_job_t *job, qc_invoker_qc_status_t *st, char **qc_status);
  /// Cancel a job.
  sqc_result_t (*cancel)(qc_invoker_job_t *job);
  /// Get the job result.
  sqc_result_t (*fetch)(qc_invoker_job_t *job, char **result, size_t *result_len);
  /// Clean up a job left on the QC; job->qc_job_id is not NULL. NULL to do nothing.
  void (*cleanup)(qc_invoker_job_t *job, qc_invoker_cleanup_reason_t reason);
  /// Get backend info; same contract as qc_invoker_get_backend_info(). NULL if unsupported.
  sqc_result_t (*get_backend_info)(sqc_rpc_sched_qc_type_t qc_type,
                                   sqc_rpc_sched_backend_info_kind_t kind,
                                   char **info, char **msg);
};

///
/// @brief   Get the driver of a QC type.
///
/// @param[in]     qc_type    A QC type.
///
/// @return  The driver, or NULL if qc_type is unsupported or out of range.
///
const qc_invoker_driver_t *
qc_invoker_get_driver(sqc_rpc_sched_qc_type_t qc_type);

///
/// @brief   Get the Slurm REST driver (system and user token types).
///
/// @return  The driver.
///
const qc_invoker_driver_t *
qc_invoker_get_slurm_driver(void);

///
/// @brief   Get the OQTOPUS REST driver (system, user and both token types).
///
/// @return  The driver.
///
const qc_invoker_driver_t *
qc_invoker_get_oqtopus_driver(void);

///
/// @brief   Get the IBM DACC driver.
///
/// @return  The driver.
///
const qc_invoker_driver_t *
qc_invoker_get_ibm_dacc_driver(void);

///
/// @brief   Get the dummy driver.
///
/// @return  The driver.
///
const qc_invoker_driver_t *
qc_invoker_get_dummy_driver(void);

///
/// @brief   Get the dummy driver running jobs in parallel.
///
/// @return  The driver.
///
const qc_invoker_driver_t *
qc_invoker_get_dummy_parallel_driver(void);

__END_DECLS
