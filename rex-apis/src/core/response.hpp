#ifndef REXAPIS_CORE_RESPONSE_HPP_
#define REXAPIS_CORE_RESPONSE_HPP_

///
/// @file    response.hpp
/// @brief   Generic HTTP response parsers.
///
/// @details Header-only to keep core free of link cycles with src/adapters.
///

#include <string>

#include "core/http.hpp"
#include "core/json.hpp"
#include "core/result.hpp"

namespace rexapis::response {

///
/// @brief   Parse the body as JSON.
///
/// @param[in]     response   An HTTP response.
///
/// @return  A parsed value, or ErrorCode::kInvalidJson.
///
inline Result<Json> AsJson(const http::Response& response) {
    return Json::Parse(response.body);
}

///
/// @brief   Return the body as plain text.
///
/// @param[in]     response   An HTTP response.
///
/// @return  The body as is.
///
inline Result<std::string> AsText(const http::Response& response) {
    return response.body;
}

///
/// @brief   Ignore the body (e.g. 204 No Content).
///
/// @param[in]     response   An HTTP response (unused).
///
/// @return  Unit.
///
inline Result<Unit> Ignore(const http::Response& response) {
    (void)response;
    return Unit{};
}

}  // namespace rexapis::response

#endif // REXAPIS_CORE_RESPONSE_HPP_
