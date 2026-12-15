///
/// @file    object_store_minio.cpp
/// @brief   object_store::Store implementation with minio-cpp.
///

#include <exception>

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

private:
    const Options options_;     ///< Connection options.
};

}  // namespace

std::shared_ptr<Store> CreateDefaultStore(const Options& options) {
    return std::make_shared<MinioStore>(options);
}

}  // namespace rexapis::object_store
