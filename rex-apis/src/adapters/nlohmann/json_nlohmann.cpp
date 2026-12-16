///
/// @file    json_nlohmann.cpp
/// @brief   Json implementation with nlohmann/json.
///

#include <nlohmann/json.hpp>

#include "core/json.hpp"

namespace rexapis {

///
/// @brief   nlohmann/json representation of Json.
///
struct Json::Impl {
    nlohmann::json value;   ///< Held value.
};

namespace {

///
/// @brief   Create a JSON error.
///
/// @param[in]     message    A message.
///
/// @return  ErrorCode::kInvalidJson without stage.
///
Error JsonError(std::string message) {
    return MakeError(ErrorCode::kInvalidJson, "", std::move(message));
}

///
/// @brief   Quote a key for error messages.
///
/// @param[in]     key        A key.
///
/// @return  The key in single quotes.
///
std::string KeyOf(std::string_view key) {
    return "'" + std::string(key) + "'";
}

}  // namespace

Json::Json() : impl_(std::make_unique<Impl>()) {}
Json::Json(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Json::Json(const Json& other) : impl_(std::make_unique<Impl>(*other.impl_)) {}
Json::Json(Json&& other) noexcept : impl_(std::move(other.impl_)) {}
Json::~Json() = default;

Json& Json::operator=(const Json& other) {
    if (this != &other) {
        impl_ = std::make_unique<Impl>(*other.impl_);
    }
    return *this;
}

Json& Json::operator=(Json&& other) noexcept {
    impl_ = std::move(other.impl_);
    return *this;
}

Result<Json> Json::Parse(std::string_view text) {
    auto value = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (value.is_discarded()) {
        return JsonError("invalid JSON text");
    }
    return Json(std::make_unique<Impl>(Impl{std::move(value)}));
}

Json Json::Object() { return Json(std::make_unique<Impl>(Impl{nlohmann::json::object()})); }
Json Json::Array() { return Json(std::make_unique<Impl>(Impl{nlohmann::json::array()})); }
Json Json::String(std::string_view value) { return Json(std::make_unique<Impl>(Impl{nlohmann::json(value)})); }
Json Json::Int(std::int64_t value) { return Json(std::make_unique<Impl>(Impl{nlohmann::json(value)})); }
Json Json::Bool(bool value) { return Json(std::make_unique<Impl>(Impl{nlohmann::json(value)})); }

std::string Json::Dump() const {
    // Replace invalid UTF-8 instead of throwing
    return impl_->value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

bool Json::IsNull() const { return impl_->value.is_null(); }
bool Json::IsObject() const { return impl_->value.is_object(); }
bool Json::IsArray() const { return impl_->value.is_array(); }
bool Json::IsString() const { return impl_->value.is_string(); }
bool Json::IsInt() const { return impl_->value.is_number_integer(); }
bool Json::IsBool() const { return impl_->value.is_boolean(); }

Result<std::string> Json::AsString() const {
    if (!IsString()) {
        return JsonError("value is not a string");
    }
    return impl_->value.get<std::string>();
}

Result<std::int64_t> Json::AsInt() const {
    if (!IsInt()) {
        return JsonError("value is not an integer");
    }
    return impl_->value.get<std::int64_t>();
}

Result<bool> Json::AsBool() const {
    if (!IsBool()) {
        return JsonError("value is not a boolean");
    }
    return impl_->value.get<bool>();
}

bool Json::Has(std::string_view key) const {
    return IsObject() && impl_->value.find(key) != impl_->value.end();
}

Result<Json> Json::Get(std::string_view key) const {
    if (!IsObject()) {
        return JsonError("value is not an object (key " + KeyOf(key) + ")");
    }
    auto it = impl_->value.find(key);
    if (it == impl_->value.end()) {
        return JsonError("missing key " + KeyOf(key));
    }
    return Json(std::make_unique<Impl>(Impl{*it}));
}

Result<std::string> Json::GetString(std::string_view key) const {
    auto child = Get(key);
    if (!child) {
        return std::move(child).error();
    }
    if (!child->IsString()) {
        return JsonError("key " + KeyOf(key) + " is not a string");
    }
    return child->impl_->value.get<std::string>();
}

Result<std::int64_t> Json::GetInt(std::string_view key) const {
    auto child = Get(key);
    if (!child) {
        return std::move(child).error();
    }
    if (!child->IsInt()) {
        return JsonError("key " + KeyOf(key) + " is not an integer");
    }
    return child->impl_->value.get<std::int64_t>();
}

Json& Json::Set(std::string_view key, Json value) {
    if (!IsObject()) {
        impl_->value = nlohmann::json::object();
    }
    impl_->value[std::string(key)] = std::move(value.impl_->value);
    return *this;
}

Json& Json::Set(std::string_view key, std::string_view value) {
    return Set(key, String(value));
}

Json& Json::Set(std::string_view key, std::int64_t value) {
    return Set(key, Int(value));
}

bool Json::Erase(std::string_view key) {
    if (!IsObject()) {
        return false;
    }
    return impl_->value.erase(std::string(key)) > 0;
}

std::size_t Json::Size() const {
    if (IsArray() || IsObject()) {
        return impl_->value.size();
    }
    return 0;
}

std::vector<std::string> Json::Keys() const {
    std::vector<std::string> keys;
    if (IsObject()) {
        for (const auto& item : impl_->value.items()) {
            keys.push_back(item.key());
        }
    }
    return keys;
}

Result<Json> Json::At(std::size_t index) const {
    if (!IsArray()) {
        return JsonError("value is not an array");
    }
    if (index >= impl_->value.size()) {
        return JsonError("index " + std::to_string(index) + " is out of range");
    }
    return Json(std::make_unique<Impl>(Impl{impl_->value[index]}));
}

Json& Json::PushBack(Json value) {
    if (!IsArray()) {
        impl_->value = nlohmann::json::array();
    }
    impl_->value.push_back(std::move(value.impl_->value));
    return *this;
}

}  // namespace rexapis
