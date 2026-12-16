///
/// @file    archive_libzippp.cpp
/// @brief   Archive implementation with libzippp.
///

#include <cstdlib>
#include <exception>
#include <limits>
#include <memory>

#include <libzippp.h>

#include "core/archive.hpp"

namespace rexapis::archive {

namespace {

///
/// @brief   Create an archive error.
///
/// @param[in]     message    A message.
///
/// @return  ErrorCode::kInternal without stage.
///
Error ZipError(std::string message) {
    return MakeError(ErrorCode::kInternal, "", "zip: " + std::move(message));
}

///
/// @brief   Output buffer of a zip archive, freed on destruction.
///
/// @details libzippp may realloc it, so it must come from malloc.
///
struct ZipBuffer {
    void* ptr = nullptr;    ///< Buffer; updated by libzippp.

    ZipBuffer() = default;
    ZipBuffer(const ZipBuffer&) = delete;
    ZipBuffer& operator=(const ZipBuffer&) = delete;
    /// @brief   Free the buffer.
    ~ZipBuffer() { std::free(ptr); }
};

/// @brief   Deleter for ZipArchive.
struct ZipDeleter {
    /// @brief   Free an archive.
    /// @param[in]     zip        An archive.
    void operator()(libzippp::ZipArchive* zip) const { libzippp::ZipArchive::free(zip); }
};

///
/// @brief   Zip one entry into a buffer.
///
/// @param[in]     entryName  An entry name.
/// @param[in]     content    Entry content.
///
/// @return  Zip binary, or an error. May throw.
///
Result<std::string> Zip(std::string_view entryName, std::string_view content) {
    // Declared before zip so that it is freed after zip
    ZipBuffer buffer;
    buffer.ptr = std::calloc(1, 1);
    if (buffer.ptr == nullptr) {
        return ZipError("failed to allocate buffer");
    }

    // Initial size must be non-zero; libzippp 7.1 writes nothing for size 0
    std::unique_ptr<libzippp::ZipArchive, ZipDeleter> zip(
        libzippp::ZipArchive::fromWritableBuffer(&buffer.ptr, 1, libzippp::ZipArchive::New));
    if (!zip) {
        return ZipError("failed to open archive");
    }

    if (!zip->addData(std::string(entryName), content.data(), content.size())) {
        return ZipError("failed to add entry");
    }

    int rc = zip->close();
    if (rc != LIBZIPPP_OK) {
        return ZipError("failed to close archive: " + std::to_string(rc));
    }

    return std::string(static_cast<const char*>(buffer.ptr), zip->getBufferLength());
}

///
/// @brief   Read one entry from a buffer.
///
/// @param[in]     zip        Zip bytes.
/// @param[in]     entryName  An entry name.
///
/// @return  Entry content, or an error. May throw.
///
Result<std::string> Unzip(std::string_view zip, std::string_view entryName) {
    // fromBuffer neither copies nor frees the data; zip must outlive archive
    std::unique_ptr<libzippp::ZipArchive, ZipDeleter> archive(
        libzippp::ZipArchive::fromBuffer(zip.data(), static_cast<libzippp_uint32>(zip.size())));
    if (!archive) {
        return ZipError("failed to open archive");
    }

    libzippp::ZipEntry entry = archive->getEntry(std::string(entryName), true);
    if (entry.isNull()) {
        return MakeError(ErrorCode::kInvalidArgs, "", "zip: entry not found: " + std::string(entryName));
    }

    // readAsBinary returns new[]-allocated data owned by the caller
    std::unique_ptr<char[]> data(static_cast<char*>(entry.readAsBinary()));
    if (!data) {
        return ZipError("failed to read entry");
    }

    return std::string(data.get(), entry.getSize());
}

}  // namespace

Result<std::string> ZipSingleFile(std::string_view entryName, std::string_view content) {
    if (entryName.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, "", "zip: entry name is empty");
    }

    try {
        return Zip(entryName, content);
    } catch (const std::exception& e) {
        return ZipError(e.what());
    }
}

Result<std::string> UnzipFile(std::string_view zip, std::string_view entryName) {
    if (entryName.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, "", "zip: entry name is empty");
    }

    if (zip.empty() || zip.size() > std::numeric_limits<libzippp_uint32>::max()) {
        return MakeError(ErrorCode::kInvalidArgs, "", "zip: invalid archive size: " + std::to_string(zip.size()));
    }

    try {
        return Unzip(zip, entryName);
    } catch (const std::exception& e) {
        return ZipError(e.what());
    }
}

}  // namespace rexapis::archive
