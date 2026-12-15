#include "gtest/gtest.h"

#include "core/response.hpp"

namespace {

using rexapis::ErrorCode;
using rexapis::http::Response;
namespace response = rexapis::response;

TEST(CoreResponse, AsJson) {
    auto j = response::AsJson(Response{200, R"({"job_id": 42})"});
    ASSERT_TRUE(j.ok());
    ASSERT_EQ(42, *j->GetInt("job_id"));
}

TEST(CoreResponse, AsJsonInvalid) {
    auto j = response::AsJson(Response{200, "Submitted batch job 42"});
    ASSERT_FALSE(j.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, j.error().code);
}

TEST(CoreResponse, AsText) {
    auto t = response::AsText(Response{200, "Submitted batch job 42"});
    ASSERT_TRUE(t.ok());
    ASSERT_EQ("Submitted batch job 42", *t);
}

TEST(CoreResponse, IgnoreEmptyBody) {
    ASSERT_TRUE(response::Ignore(Response{204, ""}).ok());
}

}  // namespace
