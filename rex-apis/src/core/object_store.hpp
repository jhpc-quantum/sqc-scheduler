#ifndef REXAPIS_CORE_OBJECT_STORE_HPP_
#define REXAPIS_CORE_OBJECT_STORE_HPP_

///
/// @file    object_store.hpp
/// @brief   Library-independent object storage port.
///

#include <memory>
#include <string>

#include "core/result.hpp"

namespace rexapis::object_store {

///
/// @brief   Connection options of an S3-compatible store.
///
struct Options {
    std::string host;           ///< Host name and port only (no scheme).
    bool https = false;         ///< Whether to use HTTPS.
    std::string region;         ///< Region; may be empty.
    std::string accessKey;      ///< Access key.
    std::string secretKey;      ///< Secret key.
    std::string caCertFile;     ///< PEM file of the only CAs to trust for HTTPS; empty for the default CAs.
};

///
/// @brief   Object storage.
///
/// @details Implementations never throw; failures are returned as Error.
///
class Store {
public:
    virtual ~Store() = default;

    ///
    /// @brief   Fetch a whole object into memory.
    ///
    /// @param[in]     bucket     A bucket name.
    /// @param[in]     object     An object name.
    ///
    /// @return  Object content, or ErrorCode::kTransport (without stage).
    ///
    virtual Result<std::string> Fetch(const std::string& bucket, const std::string& object) = 0;

    ///
    /// @brief   Store a whole object from memory, replacing any object of the same name.
    ///
    /// @param[in]     bucket     A bucket name.
    /// @param[in]     object     An object name.
    /// @param[in]     content    Object content.
    ///
    /// @return  Unit, or ErrorCode::kTransport (without stage).
    ///
    virtual Result<Unit> Put(const std::string& bucket, const std::string& object, const std::string& content) = 0;
};

///
/// @brief   Create the default store.
///
/// @param[in]     options    Connection options.
///
/// @return  A store; defined in src/adapters.
///
std::shared_ptr<Store> CreateDefaultStore(const Options& options);

}  // namespace rexapis::object_store

#endif // REXAPIS_CORE_OBJECT_STORE_HPP_
