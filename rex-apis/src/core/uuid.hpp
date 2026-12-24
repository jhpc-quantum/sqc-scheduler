#ifndef REXAPIS_CORE_UUID_HPP_
#define REXAPIS_CORE_UUID_HPP_

///
/// @file    uuid.hpp
/// @brief   Library-independent UUID generation port.
///

#include <string>

#include "core/result.hpp"

namespace rexapis {

///
/// @brief   Generate a random UUID (version 4).
///
/// @return  A lowercase "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx" string,
///          or ErrorCode::kInternal (without stage) on failure; defined in src/adapters.
///
Result<std::string> NewUuidV4();

}  // namespace rexapis

#endif // REXAPIS_CORE_UUID_HPP_
