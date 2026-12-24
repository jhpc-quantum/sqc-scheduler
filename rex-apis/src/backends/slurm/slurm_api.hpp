#ifndef REXAPIS_BACKENDS_SLURM_SLURM_API_HPP_
#define REXAPIS_BACKENDS_SLURM_SLURM_API_HPP_

///
/// @file    slurm_api.hpp
/// @brief   Slurm REST API definitions: request builders and response parsers (no I/O).
///

#include <string>
#include <string_view>
#include <vector>

#include "backends/backend.hpp"
#include "backends/slurm/slurm_config.hpp"
#include "core/api_call.hpp"

namespace rexapis::slurm {

///
/// @brief   Build a job submission body.
///
/// @details name, partition, current_working_directory, standard_output, standard_error,
/// environment and script are always sent. account, qos, time_limit and the requested
/// resources are sent only when set. Arguments are ordered system, backend, then user values.
/// environment is sysSettings.environment, then SLURM_NTASKS, SLURM_NTASKS_PER_NODE and
/// SLURM_CPUS_PER_TASK from the set resources (slurmrestd does not set them as sbatch does,
/// and srun in the job needs them), then jobEnv.
///
/// @param[in]     sysSettings  Settings of the target Slurm system.
/// @param[in]     jobEnv       Per-job variables built by the backend (SQC_*),
///                             appended last to environment ("NAME=value").
/// @param[in]     script       A job script.
/// @param[in]     resourceReq  Resources requested by the user for the job.
/// @param[in]     account      Slurm account of the job, given by the caller of the API; not sent if empty.
///
/// @return  {"job": {...}} as JSON text.
///
std::string BuildSubmitBody(const SystemSettings& sysSettings, const std::vector<std::string>& jobEnv,
                            std::string_view script, const ResourceRequest& resourceReq,
                            std::string_view account = {});

///
/// @brief   Build the submit API call (POST /job/submit).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials holding the token.
/// @param[in]     tokenHeader  Header carrying the token.
/// @param[in]     body         A submission body (JSON text).
///
/// @return  An API call parsing job_id as a string.
///
ApiCallSpec<std::string> SubmitCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                                    std::string body);

///
/// @brief   Build the status API call (GET /job/{id}).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials holding the token.
/// @param[in]     tokenHeader  Header carrying the token.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call parsing job_state[0] of the matching job.
///
ApiCallSpec<std::string> StatusCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                                    const std::string& jobId);

///
/// @brief   Normalize a Slurm job state.
///
/// @param[in]     raw          A job_state value (e.g. "RUNNING").
///
/// @return  The normalized status; JobStatus::kUnknown if unmapped (case-sensitive).
///
JobStatus ToJobStatus(std::string_view raw);

///
/// @brief   Build the cancel API call (DELETE /job/{id}).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials holding the token.
/// @param[in]     tokenHeader  Header carrying the token.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call expecting 200.
///
ApiCallSpec<Unit> CancelCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                             std::string_view jobId);

}  // namespace rexapis::slurm

#endif // REXAPIS_BACKENDS_SLURM_SLURM_API_HPP_
