#include <string>

#include "gtest/gtest.h"

#include "core/uuid.hpp"

namespace {

TEST(CoreUuid, NewUuidV4Format) {
    auto r = rexapis::NewUuidV4();

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    const std::string& uuid = *r;
    ASSERT_EQ(36u, uuid.size());
    for (std::size_t i = 0; i < uuid.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            ASSERT_EQ('-', uuid[i]) << uuid;
        } else {
            ASSERT_NE(std::string::npos, std::string("0123456789abcdef").find(uuid[i])) << uuid;
        }
    }
    ASSERT_EQ('4', uuid[14]) << uuid;                                    // version 4
    ASSERT_NE(std::string::npos, std::string("89ab").find(uuid[19])) << uuid;  // RFC 4122 variant
}

TEST(CoreUuid, NewUuidV4IsRandom) {
    auto first = rexapis::NewUuidV4();
    auto second = rexapis::NewUuidV4();

    ASSERT_TRUE(first.ok());
    ASSERT_TRUE(second.ok());
    ASSERT_NE(*first, *second);
}

}  // namespace
