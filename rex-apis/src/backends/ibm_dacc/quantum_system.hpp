#ifndef REXAPIS_BACKENDS_IBM_DACC_QUANTUM_SYSTEM_HPP_
#define REXAPIS_BACKENDS_IBM_DACC_QUANTUM_SYSTEM_HPP_

///
/// @file    quantum_system.hpp
/// @brief   Library-independent ports of the IBM Quantum System API and its S3 storage.
///
/// @details Owned by the IBM DACC backend and implemented in src/adapters/qsclient.
/// Implementations never throw; failures are returned as Error without stage.
///

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "core/result.hpp"

namespace rexapis::ibm_dacc {

///
/// @brief   Authentication method of the Quantum System API.
///
enum class Auth {
    kIam,       ///< IBM Cloud IAM bearer token (API key and service CRN).
    kNone,      ///< No authentication.
};

///
/// @brief   Exponential backoff retry of API requests.
///
struct RetryOptions {
    std::uint32_t retries = 5;      ///< Maximum number of retries.
    std::uint32_t base = 2;         ///< Backoff base.
    double minSecs = 1;             ///< Minimum delay in seconds.
    double maxSecs = 10;            ///< Maximum delay in seconds.
};

///
/// @brief   Connection options of the Quantum System API.
///
struct ClientOptions {
    std::string endpoint;           ///< API base URL.
    Auth auth = Auth::kIam;         ///< Authentication method.
    std::string apiKey;             ///< IBM Cloud API key (kIam only).
    std::string serviceCrn;         ///< Service CRN (kIam only).
    std::string iamEndpoint;        ///< IAM endpoint URL (kIam only).
    std::uint64_t requestTimeoutSecs = 60;  ///< Timeout of one request.
    RetryOptions retry;             ///< Retry of requests.
};

///
/// @brief   Connection options of the S3-compatible storage shared with the Quantum System.
///
struct StorageOptions {
    std::string endpoint;           ///< Endpoint URL (with scheme).
    std::string region;             ///< Region.
    std::string accessKey;          ///< Access key.
    std::string secretKey;          ///< Secret key.
    std::string bucket;             ///< Bucket holding job input, results and logs.
    std::uint64_t presignExpiresSecs = 86400;   ///< Lifetime of presigned URLs.
};

///
/// @brief   Quantum System job API.
///
/// @details One instance serves one operation; it need not be thread-safe.
///
class QuantumSystem {
public:
    virtual ~QuantumSystem() = default;

    ///
    /// @brief   Generate a new job ID.
    ///
    /// @return  A UUID v4 string, or an error.
    ///
    virtual Result<std::string> NewJobId() = 0;

    ///
    /// @brief   Run a job.
    ///
    /// @param[in]     jobJson    A job definition (JSON text).
    ///
    /// @return  The job ID accepted by the system, or an error.
    ///
    virtual Result<std::string> RunJob(const std::string& jobJson) = 0;

    ///
    /// @brief   Get job details.
    ///
    /// @param[in]     jobId      A job ID.
    ///
    /// @return  Job details (JSON text), or an error.
    ///
    virtual Result<std::string> GetJob(const std::string& jobId) = 0;

    ///
    /// @brief   Check whether a job exists.
    ///
    /// @param[in]     jobId      A job ID.
    ///
    /// @return  True if the job exists, false if it is not found, or an error if unknown.
    ///
    virtual Result<bool> JobExists(const std::string& jobId) = 0;

    ///
    /// @brief   Cancel a job without deleting it.
    ///
    /// @param[in]     jobId      A job ID.
    ///
    /// @return  Unit, or an error.
    ///
    virtual Result<Unit> CancelJob(const std::string& jobId) = 0;

    ///
    /// @brief   Delete a job.
    ///
    /// @param[in]     jobId      A job ID.
    ///
    /// @return  Unit, or an error.
    ///
    virtual Result<Unit> DeleteJob(const std::string& jobId) = 0;

    ///
    /// @brief   Get a backend configuration.
    ///
    /// @param[in]     backend    A backend name.
    ///
    /// @return  Configuration (JSON text), or an error.
    ///
    virtual Result<std::string> GetBackendConfiguration(const std::string& backend) = 0;

    ///
    /// @brief   Get backend properties.
    ///
    /// @param[in]     backend    A backend name.
    ///
    /// @return  Properties (JSON text), or an error.
    ///
    virtual Result<std::string> GetBackendProperties(const std::string& backend) = 0;
};

///
/// @brief   S3 operations on the configured bucket.
///
/// @details One instance serves one operation; it need not be thread-safe.
///
class JobStorage {
public:
    virtual ~JobStorage() = default;

    ///
    /// @brief   Store an object.
    ///
    /// @param[in]     key        An object key.
    /// @param[in]     body       Object content.
    ///
    /// @return  Unit, or an error.
    ///
    virtual Result<Unit> Put(const std::string& key, const std::string& body) = 0;

    ///
    /// @brief   Fetch an object if it exists.
    ///
    /// @param[in]     key        An object key.
    ///
    /// @return  Object content, std::nullopt if the key does not exist, or an error.
    ///
    virtual Result<std::optional<std::string>> GetIfExists(const std::string& key) = 0;

    ///
    /// @brief   Delete an object.
    ///
    /// @param[in]     key        An object key.
    ///
    /// @return  Unit, or an error.
    ///
    virtual Result<Unit> Delete(const std::string& key) = 0;

    ///
    /// @brief   Create a presigned URL for GET.
    ///
    /// @param[in]     key        An object key.
    ///
    /// @return  A URL, or an error.
    ///
    virtual Result<std::string> PresignGet(const std::string& key) = 0;

    ///
    /// @brief   Create a presigned URL for PUT.
    ///
    /// @param[in]     key        An object key.
    ///
    /// @return  A URL, or an error.
    ///
    virtual Result<std::string> PresignPut(const std::string& key) = 0;
};

/// @brief   Connects to the Quantum System API.
using QuantumSystemFactory = std::function<Result<std::unique_ptr<QuantumSystem>>(const ClientOptions&)>;
/// @brief   Connects to the S3-compatible storage.
using JobStorageFactory = std::function<Result<std::unique_ptr<JobStorage>>(const StorageOptions&)>;

///
/// @brief   Default Quantum System factory.
///
/// @return  A factory; defined in src/adapters.
///
QuantumSystemFactory DefaultQuantumSystemFactory();

///
/// @brief   Default storage factory.
///
/// @return  A factory; defined in src/adapters.
///
JobStorageFactory DefaultJobStorageFactory();

}  // namespace rexapis::ibm_dacc

#endif // REXAPIS_BACKENDS_IBM_DACC_QUANTUM_SYSTEM_HPP_
