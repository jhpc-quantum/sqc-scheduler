///
/// @file    http_multipart.cpp
/// @brief   multipart/form-data builder.
///

#include "core/http.hpp"

namespace rexapis::http {

std::string BuildMultipart(std::string_view boundary, const Headers& fields,
                           std::string_view fileField, std::string_view fileName,
                           std::string_view fileType, std::string_view fileData) {
    const std::string delimiter = "--" + std::string(boundary) + "\r\n";

    std::string body;
    for (const auto& [name, value] : fields) {
        body += delimiter;
        body += "Content-Disposition: form-data; name=\"" + name + "\"\r\n\r\n";
        body += value + "\r\n";
    }

    body += delimiter;
    body += "Content-Disposition: form-data; name=\"" + std::string(fileField) +
            "\"; filename=\"" + std::string(fileName) + "\"\r\n";
    body += "Content-Type: " + std::string(fileType) + "\r\n\r\n";
    body.append(fileData.data(), fileData.size());
    body += "\r\n--" + std::string(boundary) + "--\r\n";
    return body;
}

}  // namespace rexapis::http
