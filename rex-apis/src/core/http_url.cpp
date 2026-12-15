///
/// @file    http_url.cpp
/// @brief   URL helpers.
///

#include "core/http.hpp"

namespace rexapis::http {

namespace {

///
/// @brief   Trim slashes from a URL part.
///
/// @param[in]     s          A URL part.
/// @param[in]     leading    Whether to trim leading slashes too.
///
/// @return  The trimmed view; trailing slashes are always trimmed.
///
std::string_view TrimSlashes(std::string_view s, bool leading) {
    while (leading && !s.empty() && s.front() == '/') {
        s.remove_prefix(1);
    }
    while (!s.empty() && s.back() == '/') {
        s.remove_suffix(1);
    }
    return s;
}

}  // namespace

std::string JoinUrl(std::string_view base, std::initializer_list<std::string_view> segments) {
    std::string url(TrimSlashes(base, false));
    for (auto segment : segments) {
        segment = TrimSlashes(segment, true);
        if (segment.empty()) {
            continue;
        }
        url += '/';
        url += segment;
    }
    return url;
}

}  // namespace rexapis::http
