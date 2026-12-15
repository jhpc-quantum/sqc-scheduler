///
/// @file    api_call.cpp
/// @brief   API call helpers.
///

#include "core/api_call.hpp"

#include "core/log.hpp"

namespace rexapis {

namespace {

/// @brief   Maximum body bytes included in an HTTP error detail.
constexpr std::size_t kMaxBodyExcerpt = 512;

///
/// @brief   Get the name of an HTTP method.
///
/// @param[in]     method     An HTTP method.
///
/// @return  The method name.
///
const char* MethodName(http::Method method) {
    switch (method) {
        case http::Method::kGet: {
            return "GET";
        }
        case http::Method::kPost: {
            return "POST";
        }
        case http::Method::kPut: {
            return "PUT";
        }
        case http::Method::kDelete: {
            return "DELETE";
        }
    }
    return "UNKNOWN";
}

}  // namespace

std::string DescribeRequest(const http::Request& request) {
    // Drop the query string; it may carry signatures or other secrets
    const std::string url = request.url.substr(0, request.url.find('?'));
    return std::string(MethodName(request.method)) + " " + url;
}

void LogRequest(const std::string& stage, const http::Request& request) {
    REXAPIS_LOG_DEBUG(stage + " " + DescribeRequest(request));
}

void LogResponse(const std::string& stage, const http::Response& response) {
    REXAPIS_LOG_DEBUG(stage + " -> HTTP " + std::to_string(response.status));
}

Error MakeHttpError(const std::string& stage, const http::Response& response) {
    Error error = MakeError(ErrorCode::kHttp, stage, "HTTP " + std::to_string(response.status));
    error.httpStatus = response.status;
    if (response.body.size() <= kMaxBodyExcerpt) {
        error.detail = response.body;
    } else {
        error.detail = response.body.substr(0, kMaxBodyExcerpt) + "...(truncated)";
    }
    return error;
}

}  // namespace rexapis
