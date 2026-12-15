#include <string>

#include "gtest/gtest.h"

#include "core/result.hpp"

namespace {

using rexapis::Error;
using rexapis::ErrorCode;
using rexapis::Result;

TEST(CoreResult, HoldsValue) {
    Result<std::string> r(std::string("abc"));
    ASSERT_TRUE(r.ok());
    ASSERT_TRUE(static_cast<bool>(r));
    ASSERT_EQ("abc", *r);
    ASSERT_EQ(3u, r->size());
}

TEST(CoreResult, HoldsError) {
    Result<int> r(rexapis::MakeError(ErrorCode::kHttp, "submit", "HTTP 500"));
    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("submit", r.error().stage);
    ASSERT_EQ("HTTP 500", r.error().message);
}

TEST(CoreResult, ToStringWithStage) {
    Error e = rexapis::MakeError(ErrorCode::kTransport, "register", "timeout");
    ASSERT_EQ("[register] timeout", rexapis::ToString(e));
}

TEST(CoreResult, ToStringWithoutStage) {
    Error e = rexapis::MakeError(ErrorCode::kInvalidArgs, "", "qprogram is empty");
    ASSERT_EQ("qprogram is empty", rexapis::ToString(e));
}

}  // namespace
