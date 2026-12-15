#include <memory>
#include <string>

#include <libzippp.h>

#include "gtest/gtest.h"

#include "core/archive.hpp"

namespace {

using rexapis::ErrorCode;

TEST(CoreArchive, ZipSingleFileRoundTrip) {
    const std::string content = R"({"program":["OPENQASM 3.0; qubit[2] q;"]})";

    auto zip = rexapis::archive::ZipSingleFile("job-1.json", content);

    ASSERT_TRUE(zip.ok()) << zip.error().message;
    ASSERT_EQ("PK", zip->substr(0, 2));

    // Read back with libzippp to verify the entry
    std::unique_ptr<libzippp::ZipArchive, void (*)(libzippp::ZipArchive*)> archive(
        libzippp::ZipArchive::fromBuffer(zip->data(), static_cast<libzippp_uint32>(zip->size())),
        libzippp::ZipArchive::free);
    ASSERT_NE(nullptr, archive);
    ASSERT_EQ(1, archive->getNbEntries());
    auto entry = archive->getEntry("job-1.json");
    ASSERT_FALSE(entry.isNull());
    ASSERT_EQ(content, entry.readAsText());
}

TEST(CoreArchive, BinaryContent) {
    const std::string content("a\0b\xff", 4);

    auto zip = rexapis::archive::ZipSingleFile("bin", content);

    ASSERT_TRUE(zip.ok());
    std::unique_ptr<libzippp::ZipArchive, void (*)(libzippp::ZipArchive*)> archive(
        libzippp::ZipArchive::fromBuffer(zip->data(), static_cast<libzippp_uint32>(zip->size())),
        libzippp::ZipArchive::free);
    ASSERT_EQ(content, archive->getEntry("bin").readAsText());
}

TEST(CoreArchive, EmptyEntryName) {
    auto zip = rexapis::archive::ZipSingleFile("", "x");

    ASSERT_FALSE(zip.ok());
    ASSERT_EQ(ErrorCode::kInvalidArgs, zip.error().code);
}

TEST(CoreArchive, UnzipFileRoundTrip) {
    const std::string content("{\"a\":1}\0\xff", 9);
    auto zip = rexapis::archive::ZipSingleFile("result.json", content);
    ASSERT_TRUE(zip.ok());

    auto r = rexapis::archive::UnzipFile(*zip, "result.json");

    ASSERT_TRUE(r.ok()) << r.error().message;
    ASSERT_EQ(content, *r);
}

TEST(CoreArchive, UnzipFileEntryNotFound) {
    auto zip = rexapis::archive::ZipSingleFile("result.json", "{}");
    ASSERT_TRUE(zip.ok());

    auto r = rexapis::archive::UnzipFile(*zip, "transpile_result.json");

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("zip: entry not found: transpile_result.json", r.error().message);
}

TEST(CoreArchive, UnzipFileInvalidArchive) {
    auto r = rexapis::archive::UnzipFile("not a zip", "result.json");

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInternal, r.error().code);
}

TEST(CoreArchive, UnzipFileEmptyArchive) {
    auto r = rexapis::archive::UnzipFile("", "result.json");

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
}

TEST(CoreArchive, UnzipFileEmptyEntryName) {
    auto zip = rexapis::archive::ZipSingleFile("result.json", "{}");
    ASSERT_TRUE(zip.ok());

    auto r = rexapis::archive::UnzipFile(*zip, "");

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
}

}  // namespace
