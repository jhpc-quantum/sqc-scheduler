#ifndef REXAPIS_BACKENDS_BACKEND_HPP_
#define REXAPIS_BACKENDS_BACKEND_HPP_

///
/// @file    backend.hpp
/// @brief   QC backend interface.
///

#include <cstdint>
#include <string>

#include "core/result.hpp"

namespace rexapis {

///
/// @brief   Credentials for a QC.
///
/// @details Holds values only. How they are applied (header name, signing, ...)
/// is defined by each QC API definition. Extend when a QC needs more fields.
///
struct Credentials {
    std::string token;          ///< API token (e.g. OQTOPUS q-api-token).
};

///
/// @brief   Context of one operation (submit, status, ...).
///
/// @details One library operation, which may consist of several HTTP requests.
///
struct OperationContext {
    Credentials credentials;    ///< Credentials for the operation.
};

///
/// @brief   Input of a job submission.
///
struct SubmitInput {
    std::string qprogram;       ///< Quantum program (format depends on the QC).
    std::uint32_t circuitFmt = 0;   ///< REXAPIS_CIRCUIT_FMT_*.
    std::uint32_t shots = 0;        ///< Number of shots.
    std::uint32_t transpiler = 0;   ///< REXAPIS_TRANSPILER_*.
    std::string remark;         ///< Free text.
    std::string account;        ///< Slurm account; not sent if empty.
};

///
/// @brief   Kind of backend information.
///
enum class BackendInfoKind {
    kConfiguration,     ///< Backend configuration.
    kProperties,        ///< Backend properties.
};

///
/// @brief   Normalized job status.
///
enum class JobStatus {
    kUnknown,       ///< Unmapped QC status.
    kRunning,       ///< Not finished (queued, running, ...).
    kSucceeded,     ///< Finished successfully.
    kFailed,        ///< Finished with failure.
    kCancelled,     ///< Cancelled.
};

///
/// @brief   Output of a job status retrieval.
///
struct StatusOut {
    JobStatus status = JobStatus::kUnknown;     ///< Normalized status.
    std::string qcStatus;                       ///< Status string as the QC reports it.
};

///
/// @brief   QC backend.
///
/// @details An implementation describes each operation as
/// pre-processing, a sequence of API calls and post-processing.
/// Implementations must be stateless per job so that they can be shared across threads.
/// Unsupported operations return ErrorCode::kUnsupported.
///
class Backend {
public:
    virtual ~Backend() = default;

    ///
    /// @brief   Submit a job.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     input      A submission input.
    ///
    /// @return  A QC job ID, or an error.
    ///
    virtual Result<std::string> Submit(const OperationContext& ctx, const SubmitInput& input) = 0;

    ///
    /// @brief   Get a job status.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A QC job ID.
    ///
    /// @return  A normalized status with the QC-specific string, or an error.
    ///
    virtual Result<StatusOut> GetStatus(const OperationContext& ctx, const std::string& qcJobId) = 0;

    ///
    /// @brief   Get a job result.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A QC job ID.
    ///
    /// @return  A QC-specific result text, or an error.
    ///
    virtual Result<std::string> GetResult(const OperationContext& ctx, const std::string& qcJobId) = 0;

    ///
    /// @brief   Cancel a job.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A QC job ID.
    ///
    /// @return  Unit, or an error (ErrorCode::kUnsupported by default).
    ///
    virtual Result<Unit> Cancel(const OperationContext& ctx, const std::string& qcJobId);

    ///
    /// @brief   Delete a job.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A QC job ID.
    ///
    /// @return  Unit, or an error (ErrorCode::kUnsupported by default).
    ///
    virtual Result<Unit> Delete(const OperationContext& ctx, const std::string& qcJobId);

    ///
    /// @brief   Get backend information.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     kind       A kind of information.
    ///
    /// @return  QC-specific information text, or an error (ErrorCode::kUnsupported by default).
    ///
    virtual Result<std::string> GetBackendInfo(const OperationContext& ctx, BackendInfoKind kind);
};

}  // namespace rexapis

#endif // REXAPIS_BACKENDS_BACKEND_HPP_
