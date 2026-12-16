#ifndef REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_BACKEND_HPP_
#define REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_BACKEND_HPP_

///
/// @file    oqtopus_backend.hpp
/// @brief   OQTOPUS backend.
///

#include <memory>
#include <string>

#include "backends/backend.hpp"
#include "core/http.hpp"

namespace rexapis::oqtopus {

///
/// @brief   OQTOPUS REST backend.
///
/// @details Holds only immutable state and is safe to share across threads
/// if the HTTP client is thread-safe.
///
class OqtopusBackend : public Backend {
public:
    ///
    /// @brief   Construct a backend.
    ///
    /// @param[in]     baseUrl    A base URL of the OQTOPUS user API.
    /// @param[in]     client     An HTTP client.
    ///
    OqtopusBackend(std::string baseUrl, std::shared_ptr<http::Client> client);

    ///
    /// @brief   Submit a job.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     input      A submission input; only qprogram is used.
    ///
    /// @return  A QC job ID, or an error.
    ///
    /// @details Splits qprogram, registers a job, uploads the zipped program and submits it.
    /// On upload/submit failure, Error::qcJobId holds the registered job ID.
    /// If submitting fails by a transport error or HTTP 5xx, the status is checked because only the
    /// response may have been lost; the job ID is returned if the job was accepted.
    ///
    Result<std::string> Submit(const OperationContext& ctx, const SubmitInput& input) override;

    /// @copydoc rexapis::Backend::GetStatus
    Result<StatusOut> GetStatus(const OperationContext& ctx, const std::string& qcJobId) override;

    /// @copydoc rexapis::Backend::GetResult
    Result<std::string> GetResult(const OperationContext& ctx, const std::string& qcJobId) override;

    /// @copydoc rexapis::Backend::Cancel
    Result<Unit> Cancel(const OperationContext& ctx, const std::string& qcJobId) override;

    /// @copydoc rexapis::Backend::Delete
    Result<Unit> Delete(const OperationContext& ctx, const std::string& qcJobId) override;

private:
    const std::string baseUrl_;                 ///< Base URL of the user API.
    const std::shared_ptr<http::Client> client_;   ///< HTTP client.
};

}  // namespace rexapis::oqtopus

#endif // REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_BACKEND_HPP_
