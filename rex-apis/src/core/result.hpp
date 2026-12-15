#ifndef REXAPIS_CORE_RESULT_HPP_
#define REXAPIS_CORE_RESULT_HPP_

///
/// @file    result.hpp
/// @brief   Structured error and value-or-error result types.
///

#include <string>
#include <utility>
#include <variant>

namespace rexapis {

///
/// @brief   Error category.
///
/// @details Mapped to REXAPIS_RESULT_* at the C ABI boundary.
///
enum class ErrorCode {
    kInvalidArgs,       ///< Invalid arguments from the caller.
    kUnsupported,       ///< Operation not supported by the QC.
    kInvalidJson,       ///< JSON parse failure or missing/mistyped key.
    kTransport,         ///< Network or HTTP library failure.
    kHttp,              ///< Unexpected HTTP status.
    kInternal,          ///< Any other failure.
};

///
/// @brief   Structured error carried through all layers.
///
struct Error {
    ErrorCode code = ErrorCode::kInternal;  ///< Error category.
    int httpStatus = 0;                     ///< HTTP status, 0 if not an HTTP status error.
    std::string stage;                      ///< Failed step (e.g. "register", "submit").
    std::string message;                    ///< Human readable message.
    std::string qcJobId;                    ///< QC job ID if a remote job may already exist.
    std::string request;                    ///< "METHOD URL" of the failed HTTP call; for logs only.
    std::string detail;                     ///< Details such as a response body excerpt; for logs only.
};

///
/// @brief   Create an error.
///
/// @param[in]     code       An error category.
/// @param[in]     stage      A failed step, or empty.
/// @param[in]     message    A human readable message.
///
/// @return  The created error.
///
Error MakeError(ErrorCode code, std::string stage, std::string message);

///
/// @brief   Format an error for callers.
///
/// @param[in]     error      An error.
///
/// @return  "[stage] message", or "message" if the stage is empty.
///
std::string ToString(const Error& error);

///
/// @brief   Empty value for operations without output.
///
struct Unit {};

///
/// @brief   Value or error (C++17 substitute for std::expected).
///
/// @tparam  T   A value type; must not be Error.
///
template <class T>
class Result {
public:
    ///
    /// @brief   Construct with a value.
    ///
    /// @param[in]     value      A value.
    ///
    Result(T value) : v_(std::in_place_index<0>, std::move(value)) {}
    ///
    /// @brief   Construct with an error.
    ///
    /// @param[in]     error      An error.
    ///
    Result(Error error) : v_(std::in_place_index<1>, std::move(error)) {}

    ///
    /// @brief   Whether a value is held.
    ///
    /// @return  true if a value is held.
    ///
    bool ok() const { return v_.index() == 0; }
    ///
    /// @brief   Whether a value is held.
    ///
    /// @return  Same as ok().
    ///
    explicit operator bool() const { return ok(); }

    ///
    /// @brief   Get the held value.
    ///
    /// @return  The value; must be ok().
    ///
    T& value() & { return std::get<0>(v_); }
    ///
    /// @brief   Get the held value.
    ///
    /// @return  The value; must be ok().
    ///
    const T& value() const& { return std::get<0>(v_); }
    ///
    /// @brief   Move out the held value.
    ///
    /// @return  The value; must be ok().
    ///
    T&& value() && { return std::get<0>(std::move(v_)); }

    ///
    /// @brief   Get the held error.
    ///
    /// @return  The error; must not be ok().
    ///
    const Error& error() const& { return std::get<1>(v_); }
    ///
    /// @brief   Move out the held error.
    ///
    /// @return  The error; must not be ok().
    ///
    Error&& error() && { return std::get<1>(std::move(v_)); }

    ///
    /// @brief   Get the held value.
    ///
    /// @return  The value; must be ok().
    ///
    T& operator*() & { return value(); }
    ///
    /// @brief   Get the held value.
    ///
    /// @return  The value; must be ok().
    ///
    const T& operator*() const& { return value(); }
    ///
    /// @brief   Access members of the held value.
    ///
    /// @return  A pointer to the value; must be ok().
    ///
    T* operator->() { return &value(); }
    ///
    /// @brief   Access members of the held value.
    ///
    /// @return  A pointer to the value; must be ok().
    ///
    const T* operator->() const { return &value(); }

private:
    std::variant<T, Error> v_;  ///< Value (index 0) or error (index 1).
};

}  // namespace rexapis

#endif // REXAPIS_CORE_RESULT_HPP_
