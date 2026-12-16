#ifndef REXAPIS_CORE_JSON_HPP_
#define REXAPIS_CORE_JSON_HPP_

///
/// @file    json.hpp
/// @brief   Library-independent JSON value.
///

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/result.hpp"

namespace rexapis {

///
/// @brief   JSON value with value semantics.
///
/// @details Implemented in src/adapters. Accessor errors use ErrorCode::kInvalidJson
/// and name the key. A moved-from Json may only be assigned to or destroyed.
///
class Json {
public:
    /// @brief   Construct a null value.
    Json();
    ///
    /// @brief   Deep copy.
    ///
    /// @param[in]     other      A source value.
    ///
    Json(const Json& other);
    ///
    /// @brief   Move.
    ///
    /// @param[in]     other      A source value.
    ///
    Json(Json&& other) noexcept;
    ///
    /// @brief   Deep copy.
    ///
    /// @param[in]     other      A source value.
    ///
    /// @return  *this.
    ///
    Json& operator=(const Json& other);
    ///
    /// @brief   Move.
    ///
    /// @param[in]     other      A source value.
    ///
    /// @return  *this.
    ///
    Json& operator=(Json&& other) noexcept;
    ~Json();

    ///
    /// @brief   Parse JSON text.
    ///
    /// @param[in]     text       JSON text.
    ///
    /// @return  A parsed value, or ErrorCode::kInvalidJson.
    ///
    static Result<Json> Parse(std::string_view text);
    ///
    /// @brief   Create an empty object.
    ///
    /// @return  An empty object.
    ///
    static Json Object();
    ///
    /// @brief   Create an empty array.
    ///
    /// @return  An empty array.
    ///
    static Json Array();
    ///
    /// @brief   Create a string value.
    ///
    /// @param[in]     value      A string.
    ///
    /// @return  A string value.
    ///
    static Json String(std::string_view value);
    ///
    /// @brief   Create an integer value.
    ///
    /// @param[in]     value      An integer.
    ///
    /// @return  An integer value.
    ///
    static Json Int(std::int64_t value);
    ///
    /// @brief   Create a boolean value.
    ///
    /// @param[in]     value      A boolean.
    ///
    /// @return  A boolean value.
    ///
    static Json Bool(bool value);

    ///
    /// @brief   Serialize to compact text.
    ///
    /// @return  JSON text; invalid UTF-8 is replaced.
    ///
    std::string Dump() const;

    ///
    /// @brief   Whether the value is null.
    ///
    /// @return  true if null.
    ///
    bool IsNull() const;
    ///
    /// @brief   Whether the value is an object.
    ///
    /// @return  true if an object.
    ///
    bool IsObject() const;
    ///
    /// @brief   Whether the value is an array.
    ///
    /// @return  true if an array.
    ///
    bool IsArray() const;
    ///
    /// @brief   Whether the value is a string.
    ///
    /// @return  true if a string.
    ///
    bool IsString() const;
    ///
    /// @brief   Whether the value is an integer.
    ///
    /// @return  true if an integer.
    ///
    bool IsInt() const;
    ///
    /// @brief   Whether the value is a boolean.
    ///
    /// @return  true if a boolean.
    ///
    bool IsBool() const;

    ///
    /// @brief   Get as a string.
    ///
    /// @return  The string, or an error if not a string.
    ///
    Result<std::string> AsString() const;
    ///
    /// @brief   Get as an integer.
    ///
    /// @return  The integer, or an error if not an integer.
    ///
    Result<std::int64_t> AsInt() const;
    ///
    /// @brief   Get as a boolean.
    ///
    /// @return  The boolean, or an error if not a boolean.
    ///
    Result<bool> AsBool() const;

    ///
    /// @brief   Whether an object has a key.
    ///
    /// @param[in]     key        A key.
    ///
    /// @return  false if not an object or the key is missing.
    ///
    bool Has(std::string_view key) const;

    ///
    /// @brief   Get an object member.
    ///
    /// @param[in]     key        A key.
    ///
    /// @return  A copy of the member, or an error naming the key.
    ///
    Result<Json> Get(std::string_view key) const;
    ///
    /// @brief   Get a string member.
    ///
    /// @param[in]     key        A key.
    ///
    /// @return  The string, or an error naming the key.
    ///
    Result<std::string> GetString(std::string_view key) const;
    ///
    /// @brief   Get an integer member.
    ///
    /// @param[in]     key        A key.
    ///
    /// @return  The integer, or an error naming the key.
    ///
    Result<std::int64_t> GetInt(std::string_view key) const;

    ///
    /// @brief   Set an object member.
    ///
    /// @param[in]     key        A key.
    /// @param[in]     value      A value.
    ///
    /// @return  *this for chaining.
    ///
    /// @details A non-object value is replaced with an object first.
    ///
    Json& Set(std::string_view key, Json value);
    ///
    /// @brief   Set a string member.
    ///
    /// @param[in]     key        A key.
    /// @param[in]     value      A string.
    ///
    /// @return  *this for chaining.
    ///
    Json& Set(std::string_view key, std::string_view value);
    ///
    /// @brief   Set an integer member.
    ///
    /// @param[in]     key        A key.
    /// @param[in]     value      An integer.
    ///
    /// @return  *this for chaining.
    ///
    Json& Set(std::string_view key, std::int64_t value);

    ///
    /// @brief   Erase an object member.
    ///
    /// @param[in]     key        A key.
    ///
    /// @return  true if erased.
    ///
    bool Erase(std::string_view key);

    ///
    /// @brief   Number of elements.
    ///
    /// @return  Elements of an array or object, 0 otherwise.
    ///
    std::size_t Size() const;

    ///
    /// @brief   Keys of an object.
    ///
    /// @return  Keys of an object, empty otherwise.
    ///
    std::vector<std::string> Keys() const;

    ///
    /// @brief   Get an array element.
    ///
    /// @param[in]     index      An index.
    ///
    /// @return  A copy of the element, or an error if not an array or out of range.
    ///
    Result<Json> At(std::size_t index) const;

    ///
    /// @brief   Append an array element.
    ///
    /// @param[in]     value      A value.
    ///
    /// @return  *this for chaining.
    ///
    /// @details A non-array value is replaced with an array first.
    ///
    Json& PushBack(Json value);

    /// @brief   Library-specific representation (defined in src/adapters).
    struct Impl;

private:
    ///
    /// @brief   Construct from a representation.
    ///
    /// @param[in]     impl       A representation.
    ///
    explicit Json(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> impl_;    ///< Representation; null only after move.
};

}  // namespace rexapis

#endif // REXAPIS_CORE_JSON_HPP_
