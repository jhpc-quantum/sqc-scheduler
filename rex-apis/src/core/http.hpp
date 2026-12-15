#ifndef REXAPIS_CORE_HTTP_HPP_
#define REXAPIS_CORE_HTTP_HPP_

///
/// @file    http.hpp
/// @brief   Library-independent HTTP types and client port.
///

#include <chrono>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/result.hpp"

namespace rexapis::http {

///
/// @brief   HTTP method.
///
enum class Method { kGet, kPost, kPut, kDelete };

///
/// @brief   HTTP headers as name-value pairs.
///
using Headers = std::vector<std::pair<std::string, std::string>>;

///
/// @brief   HTTP request.
///
struct Request {
    Method method = Method::kGet;           ///< HTTP method.
    std::string url;                        ///< Absolute URL.
    Headers headers;                        ///< Request headers.
    std::string body;                       ///< Binary-safe body; empty means no body.
    std::chrono::milliseconds timeout{0};   ///< Timeout; 0 means the client default.
};

///
/// @brief   HTTP response.
///
struct Response {
    int status = 0;                         ///< HTTP status code.
    std::string body;                       ///< Raw body (JSON or text).
};

///
/// @brief   HTTP transport port.
///
/// @details Implementations must be thread-safe and must not throw.
///
class Client {
public:
    virtual ~Client() = default;

    ///
    /// @brief   Send a request.
    ///
    /// @param[in]     request    An HTTP request.
    ///
    /// @return  A response, or ErrorCode::kTransport on transport failure.
    ///
    /// @details The HTTP status is not judged here.
    ///
    virtual Result<Response> Send(const Request& request) = 0;
};

///
/// @brief   Options for the default client.
///
struct ClientOptions {
    std::chrono::milliseconds timeout{30000};   ///< Default timeout.
    std::string proxyUrl;                       ///< Proxy URL; empty means no proxy.
};

///
/// @brief   Create the default HTTP client.
///
/// @param[in]     options    Client options.
///
/// @return  A thread-safe client.
///
/// @details Defined in src/adapters/curl; returns the libcurl client.
///
std::shared_ptr<Client> CreateDefaultClient(const ClientOptions& options = {});

///
/// @brief   Join a base URL and path segments.
///
/// @param[in]     base       A base URL.
/// @param[in]     segments   Path segments; empty ones are skipped.
///
/// @return  The joined URL with single slashes.
///
/// @details Segments are not percent-encoded.
///
std::string JoinUrl(std::string_view base, std::initializer_list<std::string_view> segments);

///
/// @brief   Build a multipart/form-data body with text fields and one file.
///
/// @param[in]     boundary   A boundary string (without leading dashes).
/// @param[in]     fields     Text fields in order.
/// @param[in]     fileField  A form field name of the file.
/// @param[in]     fileName   A file name.
/// @param[in]     fileType   A content type of the file.
/// @param[in]     fileData   Binary-safe file content.
///
/// @return  The body; use `multipart/form-data; boundary=<boundary>` as Content-Type.
///
std::string BuildMultipart(std::string_view boundary, const Headers& fields,
                           std::string_view fileField, std::string_view fileName,
                           std::string_view fileType, std::string_view fileData);

}  // namespace rexapis::http

#endif // REXAPIS_CORE_HTTP_HPP_
