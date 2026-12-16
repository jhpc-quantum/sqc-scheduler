#ifndef REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_CONFIG_HPP_
#define REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_CONFIG_HPP_

///
/// @file    ibm_dacc_config.hpp
/// @brief   Compile-time settings of the IBM DACC backend.
///
/// @details Set values before compiling. The API endpoint is the base URL of each call.
///

#include <chrono>
#include <cstdint>
#include <string>

#include "backends/ibm_dacc/quantum_system.hpp"

namespace rexapis::ibm_dacc {

/// @brief   Authentication method.
constexpr Auth kAuth = Auth::kIam;
/// @brief   IBM Cloud API key; used when the call token is empty.
constexpr const char* kApiKey = "";
/// @brief   Service CRN.
constexpr const char* kServiceCrn = "";
/// @brief   IAM endpoint URL.
constexpr const char* kIamEndpoint = "https://iam.cloud.ibm.com";

/// @brief   Backend name.
constexpr const char* kBackendName = "ibm_backend";
/// @brief   Program ID of submitted jobs.
constexpr const char* kProgramId = "sampler";
/// @brief   Log level of submitted jobs.
constexpr const char* kJobLogLevel = "info";
/// @brief   Execution timeout of a job in seconds.
constexpr std::uint64_t kJobTimeoutSecs = 3600;

/// @brief   Timeout of one API request in seconds.
constexpr std::uint64_t kRequestTimeoutSecs = 60;
/// @brief   Maximum number of retries of an API request.
constexpr std::uint32_t kRetryCount = 5;
/// @brief   Backoff base of retries.
constexpr std::uint32_t kRetryBase = 2;
/// @brief   Minimum retry delay in seconds.
constexpr double kRetryMinSecs = 1;
/// @brief   Maximum retry delay in seconds.
constexpr double kRetryMaxSecs = 10;

/// @brief   S3 endpoint URL (with scheme).
constexpr const char* kS3Endpoint = "";
/// @brief   S3 region.
constexpr const char* kS3Region = "";
/// @brief   S3 access key.
constexpr const char* kS3AccessKey = "";
/// @brief   S3 secret key.
constexpr const char* kS3SecretKey = "";
/// @brief   S3 bucket.
constexpr const char* kS3Bucket = "";
/// @brief   Lifetime of presigned URLs in seconds.
constexpr std::uint64_t kS3PresignExpiresSecs = 86400;

/// @brief   Maximum wait for results and logs to appear in S3 after completion.
constexpr std::chrono::milliseconds kResultWaitTimeout{60000};
/// @brief   Polling interval while waiting for results and logs.
constexpr std::chrono::milliseconds kResultPollInterval{500};

/// @brief   Upper limit of presigned URL lifetime in seconds (7 days, the SigV4 limit).
constexpr std::uint64_t kMaxPresignExpiresSecs = 604800;
static_assert(kJobTimeoutSecs > 0, "kJobTimeoutSecs must be positive");
static_assert(kRequestTimeoutSecs > 0, "kRequestTimeoutSecs must be positive");
static_assert(kS3PresignExpiresSecs > 0 && kS3PresignExpiresSecs <= kMaxPresignExpiresSecs,
              "kS3PresignExpiresSecs out of range");
static_assert(kRetryMinSecs >= 0 && kRetryMinSecs <= kRetryMaxSecs, "Invalid retry delays");
static_assert(kResultPollInterval.count() > 0 && kResultPollInterval <= kResultWaitTimeout,
              "Invalid result polling");

///
/// @brief   Settings of the IBM DACC backend.
///
struct Settings {
    Auth auth = kAuth;                          ///< Authentication method.
    std::string apiKey = kApiKey;               ///< API key used when the token is empty.
    std::string serviceCrn = kServiceCrn;       ///< Service CRN.
    std::string iamEndpoint = kIamEndpoint;     ///< IAM endpoint URL.
    std::string backendName = kBackendName;     ///< Backend name.
    std::string programId = kProgramId;         ///< Program ID of jobs.
    std::string jobLogLevel = kJobLogLevel;     ///< Log level of jobs.
    std::uint64_t jobTimeoutSecs = kJobTimeoutSecs;             ///< Job execution timeout.
    std::uint64_t requestTimeoutSecs = kRequestTimeoutSecs;     ///< Request timeout.
    RetryOptions retry{kRetryCount, kRetryBase, kRetryMinSecs, kRetryMaxSecs};  ///< Request retry.
    StorageOptions storage{kS3Endpoint, kS3Region, kS3AccessKey, kS3SecretKey,
                           kS3Bucket, kS3PresignExpiresSecs};  ///< S3 connection.
    std::chrono::milliseconds resultWaitTimeout = kResultWaitTimeout;   ///< Result wait limit.
    std::chrono::milliseconds resultPollInterval = kResultPollInterval; ///< Result polling interval.
};

}  // namespace rexapis::ibm_dacc

#endif // REXAPIS_BACKENDS_IBM_DACC_IBM_DACC_CONFIG_HPP_
