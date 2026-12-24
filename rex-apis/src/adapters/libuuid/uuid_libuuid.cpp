///
/// @file    uuid_libuuid.cpp
/// @brief   UUID generation with libuuid (util-linux).
///

#include <uuid.h>

#include "core/uuid.hpp"

namespace rexapis {

Result<std::string> NewUuidV4() {
    uuid_t uuid;
    char text[UUID_STR_LEN];

    uuid_generate_random(uuid);
    uuid_unparse_lower(uuid, text);

    return std::string(text);
}

}  // namespace rexapis
