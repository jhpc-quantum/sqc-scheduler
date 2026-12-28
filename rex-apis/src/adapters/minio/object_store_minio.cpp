///
/// @file    object_store_minio.cpp
/// @brief   object_store::Store implementation with minio-cpp.
///

#include <exception>
#include <sstream>

#include <miniocpp/client.h>

#include "core/object_store.hpp"

namespace rexapis::object_store {

namespace {

///
/// @brief   minio-cpp implementation of object_store::Store.
///
/// @details Creates a minio client per request; holds only immutable options.
///
class MinioStore : public Store {
public:
    ///
    /// @brief   Construct a store.
    ///
    /// @param[in]     options    Connection options.
    ///
    explicit MinioStore(const Options& options) : options_(options) {}

    /// @copydoc rexapis::object_store::Store::Fetch
    Result<std::string> Fetch(const std::string& bucket, const std::string& object) override {
        try {
            minio::s3::BaseUrl baseUrl(options_.host, options_.https, options_.region);
            minio::creds::StaticProvider provider(options_.accessKey, options_.secretKey);
            minio::s3::Client client(baseUrl, &provider);
            if (!options_.caCertFile.empty()) {
                client.SetSslCertFile(options_.caCertFile);
            }

            std::string content;
            minio::s3::GetObjectArgs args;
            args.bucket = bucket;
            args.object = object;
            args.datafunc = [&content](minio::http::DataFunctionArgs data) {
                content += data.datachunk;
                return true;
            };

            minio::s3::GetObjectResponse resp = client.GetObject(args);
            if (!resp) {
                return MakeError(ErrorCode::kTransport, "",
                                 "object store: failed to get " + bucket + "/" + object + ": " + resp.Error().String());
            }
            return content;
        } catch (const std::exception& e) {
            return MakeError(ErrorCode::kTransport, "", std::string("object store: ") + e.what());
        }
    }

    /// @copydoc rexapis::object_store::Store::Put
    Result<Unit> Put(const std::string& bucket, const std::string& object, const std::string& content) override {
        try {
            minio::s3::BaseUrl baseUrl(options_.host, options_.https, options_.region);
            minio::creds::StaticProvider provider(options_.accessKey, options_.secretKey);
            minio::s3::Client client(baseUrl, &provider);
            if (!options_.caCertFile.empty()) {
                client.SetSslCertFile(options_.caCertFile);
            }

            std::istringstream stream(content);
            // Part size 0 lets minio-cpp choose it; small objects go in a single PUT
            minio::s3::PutObjectArgs args(stream, static_cast<long>(content.size()), 0);
            args.bucket = bucket;
            args.object = object;

            minio::s3::PutObjectResponse resp = client.PutObject(args);
            if (!resp) {
                return MakeError(ErrorCode::kTransport, "",
                                 "object store: failed to put " + bucket + "/" + object + ": " + resp.Error().String());
            }
            return Unit{};
        } catch (const std::exception& e) {
            return MakeError(ErrorCode::kTransport, "", std::string("object store: ") + e.what());
        }
    }

private:
    const Options options_;     ///< Connection options.
};

}  // namespace

std::shared_ptr<Store> CreateDefaultStore(const Options& options) {
    return std::make_shared<MinioStore>(options);
}

}  // namespace rexapis::object_store
