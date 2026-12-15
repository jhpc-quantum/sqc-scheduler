#include <string>

#include "gtest/gtest.h"

#include "core/http.hpp"

namespace {

using rexapis::http::BuildMultipart;

// Same layout as GenerateS3MultipartBody in src/rexapis_util.cpp
TEST(CoreHttpMultipart, FieldsAndFile) {
    const std::string fileData("PK\0\x01", 4);

    auto body = BuildMultipart("B", {{"key", "k"}, {"policy", "p"}}, "file", "job.zip", "application/zip", fileData);

    const std::string expected =
        "--B\r\n"
        "Content-Disposition: form-data; name=\"key\"\r\n\r\n"
        "k\r\n"
        "--B\r\n"
        "Content-Disposition: form-data; name=\"policy\"\r\n\r\n"
        "p\r\n"
        "--B\r\n"
        "Content-Disposition: form-data; name=\"file\"; filename=\"job.zip\"\r\n"
        "Content-Type: application/zip\r\n\r\n" +
        fileData +
        "\r\n--B--\r\n";
    ASSERT_EQ(expected, body);
}

TEST(CoreHttpMultipart, NoFields) {
    auto body = BuildMultipart("B", {}, "f", "a.txt", "text/plain", "x");

    ASSERT_EQ("--B\r\n"
              "Content-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n"
              "Content-Type: text/plain\r\n\r\n"
              "x\r\n--B--\r\n",
              body);
}

}  // namespace
