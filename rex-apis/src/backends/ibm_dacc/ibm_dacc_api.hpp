#ifndef REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_API_HPP_
#define REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_API_HPP_

///
/// @file    ibm_dacc_api.hpp
/// @brief   IBM DACC definitions: request builders and response parsers (no I/O).
///

#include <cstdint>
#include <string>
#include <string_view>

#include "backends/backend.hpp"
#include "core/result.hpp"

namespace rexapis::ibm_dacc {

///
/// @brief   Kind of a job object in S3.
///
enum class ObjectKind {
    kInput,     ///< Program input read by the system.
    kResults,   ///< Results written by the system.
    kLogs,      ///< Logs written by the system.
};

/// @brief   All object kinds of a job.
constexpr ObjectKind kAllObjectKinds[] = {ObjectKind::kInput, ObjectKind::kResults, ObjectKind::kLogs};

///
/// @brief   Build the S3 key of a job object.
///
/// @param[in]     kind       An object kind.
/// @param[in]     jobId      A job ID.
///
/// @return  "{input|results|logs}-{jobId}.json".
///
std::string ObjectKey(ObjectKind kind, std::string_view jobId);

///
/// @brief   Build the Sampler V2 program input.
///
/// @param[in]     input      A submission input.
///
/// @return  Program input (JSON text); kUnsupported for transpilation or other formats,
/// kInvalidArgs for an empty program, zero shots or JSON without nonempty pubs.
///
/// @details QASM becomes {"pubs": [[qasm]], "support_qiskit": false, "options": {}}.
/// JSON is used as is. "version": 2 and "shots" are set in both cases.
///
Result<std::string> BuildProgramInput(const SubmitInput& input);

///
/// @brief   Fields of a job definition.
///
struct JobRequest {
    std::string id;             ///< Job ID.
    std::string backend;        ///< Backend name.
    std::string programId;      ///< Program ID.
    std::string logLevel;       ///< Job log level.
    std::uint64_t timeoutSecs = 0;  ///< Job execution timeout.
    std::string inputUrl;       ///< Presigned GET URL of the input.
    std::string resultsUrl;     ///< Presigned PUT URL of the results.
    std::string logsUrl;        ///< Presigned PUT URL of the logs.
};

///
/// @brief   Build a job definition for run_job.
///
/// @param[in]     request    Job fields.
///
/// @return  Job definition (JSON text).
///
std::string BuildJobRequest(const JobRequest& request);

///
/// @brief   Parse the status of job details.
///
/// @param[in]     jobJson    Job details (JSON text).
///
/// @return  The "status" value, or ErrorCode::kInvalidJson.
///
Result<std::string> ParseJobStatus(std::string_view jobJson);

///
/// @brief   Normalize an IBM DACC job status.
///
/// @param[in]     raw        A "status" value (e.g. "Running").
///
/// @return  The normalized status; JobStatus::kUnknown if unmapped (case-sensitive).
///
JobStatus ToJobStatus(std::string_view raw);

///
/// @brief   Validate result JSON and re-serialize it compactly.
///
/// @param[in]     text       Result JSON text.
///
/// @return  Compact JSON, or ErrorCode::kInvalidJson.
///
Result<std::string> CompactJson(std::string_view text);

}  // namespace rexapis::ibm_dacc

#endif // REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_API_HPP_
