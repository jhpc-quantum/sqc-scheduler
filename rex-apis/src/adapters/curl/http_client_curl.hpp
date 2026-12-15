#ifndef REXAPIS_ADAPTERS_CURL_HTTP_CLIENT_CURL_HPP_
#define REXAPIS_ADAPTERS_CURL_HTTP_CLIENT_CURL_HPP_

///
/// @file    http_client_curl.hpp
/// @brief   http::Client implementation with libcurl.
///
/// @details The default client; CreateDefaultClient() returns this.
///

#include <memory>

#include "core/http.hpp"

namespace rexapis::http {

///
/// @brief   Create an HTTP client using libcurl.
///
/// @param[in]     options    Client options.
///
/// @return  A thread-safe client.
///
std::shared_ptr<Client> CreateCurlClient(const ClientOptions& options = {});

}  // namespace rexapis::http

#endif // REXAPIS_ADAPTERS_CURL_HTTP_CLIENT_CURL_HPP_
