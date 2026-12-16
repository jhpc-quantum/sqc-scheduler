#ifndef REXAPIS_CORE_API_CALL_HPP_
#define REXAPIS_CORE_API_CALL_HPP_

///
/// @file    api_call.hpp
/// @brief   One API call (HTTP round trip) and its executor.
///

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/http.hpp"
#include "core/result.hpp"

namespace rexapis {

///
/// @brief   Specification of one API call: request, success statuses and response parser.
///
/// @tparam  Out   A parsed output type.
///
template <class Out>
struct ApiCallSpec {
    std::string stage;                                          ///< Step name for errors.
    http::Request request;                                      ///< Request to send.
    std::vector<int> successStatus;                             ///< HTTP statuses treated as success.
    std::function<Result<Out>(const http::Response&)> parse;    ///< Response parser.
};

///
/// @brief   Create an unexpected HTTP status error.
///
/// @param[in]     stage      A step name.
/// @param[in]     response   An HTTP response.
///
/// @return  ErrorCode::kHttp with `HTTP <status>` in the message and a truncated body in the detail.
///
Error MakeHttpError(const std::string& stage, const http::Response& response);

///
/// @brief   Describe a request for logs.
///
/// @param[in]     request    An HTTP request.
///
/// @return  "METHOD URL" with the query string removed.
///
std::string DescribeRequest(const http::Request& request);

///
/// @brief   Log a request at debug level (method and URL only).
///
/// @param[in]     stage      A step name.
/// @param[in]     request    An HTTP request.
///
void LogRequest(const std::string& stage, const http::Request& request);

///
/// @brief   Log a response status at debug level.
///
/// @param[in]     stage      A step name.
/// @param[in]     response   An HTTP response.
///
void LogResponse(const std::string& stage, const http::Response& response);

///
/// @brief   Set the stage of an error if not set yet.
///
/// @param[in]     error      An error.
/// @param[in]     stage      A step name.
///
/// @return  The error with the stage.
///
inline Error WithStage(Error error, const std::string& stage) {
    if (error.stage.empty()) {
        error.stage = stage;
    }
    return error;
}

///
/// @brief   Set the failed request of an error if not set yet.
///
/// @param[in]     error      An error.
/// @param[in]     request    An HTTP request.
///
/// @return  The error with Error::request.
///
inline Error WithRequest(Error error, const http::Request& request) {
    if (error.request.empty()) {
        error.request = DescribeRequest(request);
    }
    return error;
}

///
/// @brief   Execute an API call.
///
/// @param[in]     client     An HTTP client.
/// @param[in]     call       An API call.
///
/// @return  The parsed output, or an error whose stage and request are set.
///
/// @details Sends the request, checks the status against successStatus and parses the body.
/// Never throws.
///
template <class Out>
Result<Out> Execute(http::Client& client, const ApiCallSpec<Out>& call) {
    LogRequest(call.stage, call.request);
    auto response = client.Send(call.request);
    if (!response) {
        return WithRequest(WithStage(std::move(response).error(), call.stage), call.request);
    }
    LogResponse(call.stage, *response);

    const auto& successStatus = call.successStatus;
    if (std::find(successStatus.begin(), successStatus.end(), response->status) == successStatus.end()) {
        return WithRequest(MakeHttpError(call.stage, *response), call.request);
    }

    if (!call.parse) {
        return WithRequest(MakeError(ErrorCode::kInternal, call.stage, "parser is not set"), call.request);
    }

    auto out = call.parse(*response);
    if (!out) {
        return WithRequest(WithStage(std::move(out).error(), call.stage), call.request);
    }

    return out;
}

}  // namespace rexapis

#endif // REXAPIS_CORE_API_CALL_HPP_
