#ifndef REXAPIS_CORE_ARCHIVE_HPP_
#define REXAPIS_CORE_ARCHIVE_HPP_

///
/// @file    archive.hpp
/// @brief   Library-independent archive helpers.
///

#include <string>
#include <string_view>

#include "core/result.hpp"

namespace rexapis::archive {

///
/// @brief   Create a zip archive with a single entry in memory.
///
/// @param[in]     entryName  An entry name in the archive.
/// @param[in]     content    Entry content.
///
/// @return  Zip bytes, or ErrorCode::kInvalidArgs / ErrorCode::kInternal.
///
/// @details Defined in src/adapters. No file is created.
///
Result<std::string> ZipSingleFile(std::string_view entryName, std::string_view content);

///
/// @brief   Read one entry of an in-memory zip archive.
///
/// @param[in]     zip        Zip bytes.
/// @param[in]     entryName  An entry name in the archive.
///
/// @return  Entry content, or ErrorCode::kInvalidArgs / ErrorCode::kInternal.
///
/// @details Defined in src/adapters. No file is created.
///
Result<std::string> UnzipFile(std::string_view zip, std::string_view entryName);

}  // namespace rexapis::archive

#endif // REXAPIS_CORE_ARCHIVE_HPP_
