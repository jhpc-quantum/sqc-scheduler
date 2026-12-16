#ifndef REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_BACKEND_HPP_
#define REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_BACKEND_HPP_

///
/// @file    ibm_dacc_backend.hpp
/// @brief   IBM DACC backend.
///

#include <memory>
#include <string>

#include "backends/backend.hpp"
#include "backends/ibm_dacc/ibm_dacc_config.hpp"
#include "backends/ibm_dacc/quantum_system.hpp"

namespace rexapis::ibm_dacc {

///
/// @brief   IBM DACC backend on the IBM Quantum System API.
///
/// @details Job input, results and logs are exchanged through S3 with presigned URLs.
/// Connections are created per operation; the backend holds only immutable state
/// and is safe to share across threads if the factories are thread-safe.
///
class IbmDaccBackend : public Backend {
public:
    ///
    /// @brief   Construct a backend.
    ///
    /// @param[in]     baseUrl          An endpoint URL of the Quantum System API.
    /// @param[in]     systemFactory    A Quantum System factory.
    /// @param[in]     storageFactory   A storage factory.
    /// @param[in]     settings         Backend settings.
    ///
    IbmDaccBackend(std::string baseUrl, QuantumSystemFactory systemFactory,
                   JobStorageFactory storageFactory, Settings settings = Settings());

    ///
    /// @brief   Submit a job.
    ///
    /// @param[in]     ctx        An operation context; a nonempty token is used as the API key.
    /// @param[in]     input      A submission input.
    ///
    /// @return  A job ID, or an error.
    ///
    /// @details Uploads the input, then runs a job with presigned URLs.
    /// If running the job fails, the job is looked up because only the response may have been lost:
    /// its ID is returned if it exists, and the input is deleted if not. If the lookup also fails,
    /// the input is kept and Error::qcJobId holds the job ID.
    ///
    Result<std::string> Submit(const OperationContext& ctx, const SubmitInput& input) override;

    ///
    /// @brief   Get a job status.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A job ID.
    ///
    /// @return  A normalized status with Running, Completed, Failed or Cancelled; or an error.
    ///
    Result<StatusOut> GetStatus(const OperationContext& ctx, const std::string& qcJobId) override;

    ///
    /// @brief   Get a job result.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A job ID.
    ///
    /// @return  Result JSON as compact text, or an error.
    ///
    /// @details The job must be Completed. Waits until the results appear in S3 and fetches the logs
    /// once if any, then deletes the job and its S3 objects. A cleanup failure is logged
    /// and the result is still returned.
    ///
    Result<std::string> GetResult(const OperationContext& ctx, const std::string& qcJobId) override;

    ///
    /// @brief   Cancel a job, then delete the job and its S3 objects.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A job ID.
    ///
    /// @return  Unit, or an error.
    ///
    Result<Unit> Cancel(const OperationContext& ctx, const std::string& qcJobId) override;

    ///
    /// @brief   Delete a job, then its S3 objects; they are kept if the job deletion fails.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     qcJobId    A job ID.
    ///
    /// @return  Unit, or an error.
    ///
    Result<Unit> Delete(const OperationContext& ctx, const std::string& qcJobId) override;

    ///
    /// @brief   Get the configuration or properties of the configured backend.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     kind       A kind of information.
    ///
    /// @return  Information JSON as compact text, or an error.
    ///
    Result<std::string> GetBackendInfo(const OperationContext& ctx, BackendInfoKind kind) override;

private:
    ///
    /// @brief   Validate settings and connect to the Quantum System API.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     stage      A stage name for errors.
    ///
    /// @return  A connection, or an error.
    ///
    Result<std::unique_ptr<QuantumSystem>> ConnectSystem(const OperationContext& ctx, const char* stage) const;

    ///
    /// @brief   Validate settings and connect to the storage.
    ///
    /// @param[in]     stage      A stage name for errors.
    ///
    /// @return  A connection, or an error.
    ///
    Result<std::unique_ptr<JobStorage>> ConnectStorage(const char* stage) const;

    ///
    /// @brief   Wait until an object appears and fetch it.
    ///
    /// @param[in]     storage    A storage connection.
    /// @param[in]     key        An object key.
    ///
    /// @return  Object content, or an error (kTransport on timeout).
    ///
    Result<std::string> WaitForObject(JobStorage& storage, const std::string& key) const;

    const std::string baseUrl_;                 ///< Endpoint URL of the API.
    const QuantumSystemFactory systemFactory_;  ///< Quantum System factory.
    const JobStorageFactory storageFactory_;    ///< Storage factory.
    const Settings settings_;                   ///< Backend settings.
};

}  // namespace rexapis::ibm_dacc

#endif // REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_BACKEND_HPP_
