///
/// @file    quantum_system_qsclient.cpp
/// @brief   Quantum System ports implemented with quantum-system-client (CXX bridge to Rust).
///
/// @details The only file that includes quantum-system-client headers.
/// Rust types and exceptions never leave this file.
///

#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "backends/ibm_dacc/quantum_system.hpp"
#include "quantum-system-cxxapi/src/lib.rs.h"
#include "rust/cxx.h"

namespace rexapis::ibm_dacc {

namespace {

namespace qs = ::quantum_system_api;
namespace qs_s3 = ::quantum_system_api::utils::storages;

/// @brief   Text in S3 errors meaning that the key does not exist.
constexpr const char* kNoSuchKey = "NoSuchKey";
/// @brief   Beginning of Quantum System errors meaning that the job does not exist.
constexpr const char* kJobNotFound = "job not found";

///
/// @brief   Deleter of Rust-owned objects.
///
/// @details Their destroy() releases the allocation; C++ delete must never be used.
///
struct RustDestroy {
    template <class T>
    void operator()(T* object) const noexcept {
        if (object != nullptr) {
            object->destroy();
        }
    }
};

/// @brief   Owner of a Rust object.
template <class T>
using RustOwner = std::unique_ptr<T, RustDestroy>;

/// @brief   Initialize the library once per process.
void InitializeOnce() {
    static std::once_flag initialized;
    std::call_once(initialized, [] { qs::initialize(); });
}

///
/// @brief   Run a library call and convert exceptions to an error.
///
/// @param[in]     what       A description of the call for messages.
/// @param[in]     call       A callable returning Result<T>.
///
/// @return  The call result; kTransport for rust::Error, kInternal for other exceptions.
///
template <class F>
auto Guard(const std::string& what, F&& call) -> decltype(call()) {
    try {
        return call();
    } catch (const rust::Error& e) {
        return MakeError(ErrorCode::kTransport, "", what + ": " + e.what());
    } catch (const std::exception& e) {
        return MakeError(ErrorCode::kInternal, "", what + ": " + e.what());
    } catch (...) {
        return MakeError(ErrorCode::kInternal, "", what + ": unknown exception");
    }
}

///
/// @brief   Quantum System connection.
///
class QsClientSystem : public QuantumSystem {
public:
    ///
    /// @brief   Construct with a client.
    ///
    /// @param[in]     client     A client; must not be null.
    ///
    explicit QsClientSystem(RustOwner<qs::Client> client) : client_(std::move(client)) {}

    Result<std::string> NewJobId() override {
        return Guard("new_v4", []() -> Result<std::string> {
            return std::string(qs::utils::uuid::new_v4());
        });
    }

    Result<std::string> RunJob(const std::string& jobJson) override {
        return Guard("run_job", [&]() -> Result<std::string> {
            return std::string(client_->run_job(jobJson));
        });
    }

    Result<std::string> GetJob(const std::string& jobId) override {
        return Guard("get_job " + jobId, [&]() -> Result<std::string> {
            return std::string(client_->get_job(jobId));
        });
    }

    Result<bool> JobExists(const std::string& jobId) override {
        return Guard("get_job " + jobId, [&]() -> Result<bool> {
            try {
                (void)client_->get_job(jobId);
                return true;
            } catch (const rust::Error& e) {
                // The library reports a missing job only through the message
                if (std::string(e.what()).rfind(kJobNotFound, 0) == 0) {
                    return false;
                }
                throw;
            }
        });
    }

    Result<Unit> CancelJob(const std::string& jobId) override {
        return Guard("cancel_job " + jobId, [&]() -> Result<Unit> {
            client_->cancel_job(jobId, false);
            return Unit{};
        });
    }

    Result<Unit> DeleteJob(const std::string& jobId) override {
        return Guard("delete_job " + jobId, [&]() -> Result<Unit> {
            client_->delete_job(jobId);
            return Unit{};
        });
    }

    Result<std::string> GetBackendConfiguration(const std::string& backend) override {
        return Guard("get_backend_configuration " + backend, [&]() -> Result<std::string> {
            return std::string(client_->get_backend_configuration(backend));
        });
    }

    Result<std::string> GetBackendProperties(const std::string& backend) override {
        return Guard("get_backend_properties " + backend, [&]() -> Result<std::string> {
            return std::string(client_->get_backend_properties(backend));
        });
    }

private:
    RustOwner<qs::Client> client_;      ///< Client.
};

///
/// @brief   S3 connection bound to one bucket.
///
class QsClientStorage : public JobStorage {
public:
    ///
    /// @brief   Construct with a client.
    ///
    /// @param[in]     s3         An S3 client; must not be null.
    /// @param[in]     options    Storage options.
    ///
    QsClientStorage(RustOwner<qs_s3::S3Client> s3, StorageOptions options)
        : s3_(std::move(s3)), options_(std::move(options)) {}

    Result<Unit> Put(const std::string& key, const std::string& body) override {
        return Guard("put_object " + key, [&]() -> Result<Unit> {
            s3_->put_object_as_str(options_.bucket, key, body);
            return Unit{};
        });
    }

    Result<std::optional<std::string>> GetIfExists(const std::string& key) override {
        return Guard("get_object " + key, [&]() -> Result<std::optional<std::string>> {
            try {
                return std::optional<std::string>(std::string(s3_->get_object_as_str(options_.bucket, key)));
            } catch (const rust::Error& e) {
                // The library reports a missing key only through the message
                if (std::string(e.what()).find(kNoSuchKey) != std::string::npos) {
                    return std::optional<std::string>();
                }
                throw;
            }
        });
    }

    Result<Unit> Delete(const std::string& key) override {
        return Guard("delete_object " + key, [&]() -> Result<Unit> {
            s3_->delete_object(options_.bucket, key);
            return Unit{};
        });
    }

    Result<std::string> PresignGet(const std::string& key) override {
        return Guard("presign GET " + key, [&]() -> Result<std::string> {
            return std::string(s3_->get_presigned_url_for_get(options_.bucket, key, options_.presignExpiresSecs));
        });
    }

    Result<std::string> PresignPut(const std::string& key) override {
        return Guard("presign PUT " + key, [&]() -> Result<std::string> {
            return std::string(s3_->get_presigned_url_for_put(options_.bucket, key, options_.presignExpiresSecs));
        });
    }

private:
    RustOwner<qs_s3::S3Client> s3_;     ///< S3 client.
    const StorageOptions options_;      ///< Storage options.
};

///
/// @brief   Connect to the Quantum System API.
///
/// @param[in]     options    Connection options.
///
/// @return  A connection, or an error.
///
Result<std::unique_ptr<QuantumSystem>> ConnectSystem(const ClientOptions& options) {
    return Guard("create client", [&]() -> Result<std::unique_ptr<QuantumSystem>> {
        InitializeOnce();
        RustOwner<qs::ClientBuilder> builder(qs::create_client_builder(options.endpoint));
        if (!builder) {
            return MakeError(ErrorCode::kInternal, "", "Failed to create Quantum System client builder");
        }
        if (options.auth == Auth::kIam) {
            builder->with_ibmcloud_iam_bearer_token_auth(options.apiKey, options.serviceCrn, options.iamEndpoint);
        }
        builder->with_timeout(static_cast<double>(options.requestTimeoutSecs));
        builder->with_exponential_backoff_retry(options.retry.retries, options.retry.base,
                                                options.retry.minSecs, options.retry.maxSecs);
        RustOwner<qs::Client> client(builder->build());
        if (!client) {
            return MakeError(ErrorCode::kInternal, "", "Failed to create Quantum System client");
        }
        return std::unique_ptr<QuantumSystem>(std::make_unique<QsClientSystem>(std::move(client)));
    });
}

///
/// @brief   Connect to the S3-compatible storage.
///
/// @param[in]     options    Storage options.
///
/// @return  A connection, or an error.
///
Result<std::unique_ptr<JobStorage>> ConnectStorage(const StorageOptions& options) {
    return Guard("create S3 client", [&]() -> Result<std::unique_ptr<JobStorage>> {
        InitializeOnce();
        RustOwner<qs_s3::S3Client> s3(qs_s3::create_s3client(options.endpoint, options.accessKey,
                                                             options.secretKey, options.region));
        if (!s3) {
            return MakeError(ErrorCode::kInternal, "", "Failed to create Quantum System S3 client");
        }
        return std::unique_ptr<JobStorage>(std::make_unique<QsClientStorage>(std::move(s3), options));
    });
}

}  // namespace

QuantumSystemFactory DefaultQuantumSystemFactory() {
    return ConnectSystem;
}

JobStorageFactory DefaultJobStorageFactory() {
    return ConnectStorage;
}

}  // namespace rexapis::ibm_dacc
