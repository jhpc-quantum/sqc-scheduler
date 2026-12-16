#include "gtest/gtest.h"

#include "core/http.hpp"

namespace {

using rexapis::http::JoinUrl;

TEST(CoreHttpUrl, JoinSegments) {
    ASSERT_EQ("http://host:8080/api/jobs/123/status",
              JoinUrl("http://host:8080/api", {"jobs", "123", "status"}));
}

TEST(CoreHttpUrl, NormalizeSlashes) {
    ASSERT_EQ("http://host/api/jobs/123",
              JoinUrl("http://host/api/", {"/jobs/", "/123"}));
}

TEST(CoreHttpUrl, SkipEmptySegments) {
    ASSERT_EQ("http://host/jobs", JoinUrl("http://host", {"", "jobs", "/"}));
}

TEST(CoreHttpUrl, NoSegments) {
    ASSERT_EQ("http://host", JoinUrl("http://host/", {}));
}

}  // namespace
