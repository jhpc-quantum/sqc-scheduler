///
/// @file    result.cpp
/// @brief   Error helpers.
///

#include "core/result.hpp"

namespace rexapis {

Error MakeError(ErrorCode code, std::string stage, std::string message) {
    Error error;
    error.code = code;
    error.stage = std::move(stage);
    error.message = std::move(message);
    return error;
}

std::string ToString(const Error& error) {
    if (error.stage.empty()) {
        return error.message;
    }
    return "[" + error.stage + "] " + error.message;
}

}  // namespace rexapis
