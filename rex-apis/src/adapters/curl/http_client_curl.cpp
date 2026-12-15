///
/// @file    http_client_curl.cpp
/// @brief   http::Client implementation with libcurl.
///

#include <cctype>
#include <exception>
#include <memory>
#include <mutex>

#include <curl/curl.h>

#include "adapters/curl/http_client_curl.hpp"

namespace rexapis::http {

namespace {

/// @brief   User-Agent sent unless the request sets one; some gateways (e.g. AWS WAF) reject requests without it.
constexpr const char* kUserAgent = "rexapis/" REXAPIS_VERSION;

///
/// @brief   Initialize libcurl once per process.
///
/// @return  CURLE_OK, or the error of curl_global_init.
///
CURLcode GlobalInit() {
    static std::once_flag once;
    static CURLcode code = CURLE_OK;

    std::call_once(once, [] { code = curl_global_init(CURL_GLOBAL_DEFAULT); });

    return code;
}

///
/// @brief   Whether a header name is Content-Type (case-insensitive).
///
/// @param[in]     name       A header name.
///
/// @return  true if Content-Type.
///
bool IsContentType(const std::string& name) {
    static const std::string kContentType = "content-type";
    if (name.size() != kContentType.size()) {
        return false;
    }

    for (std::size_t i = 0; i < name.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(name[i])) != kContentType[i]) {
            return false;
        }
    }

    return true;
}

///
/// @brief   libcurl write callback appending data to a std::string.
///
/// @param[in]     data       Received data.
/// @param[in]     size       Always 1.
/// @param[in]     count      Number of bytes.
/// @param[in]     userdata   A std::string to append to.
///
/// @return  Number of bytes handled; 0 aborts the transfer with CURLE_WRITE_ERROR.
///
/// @details Must not throw: an exception must not cross libcurl's C frames.
///
std::size_t AppendBody(char* data, std::size_t size, std::size_t count, void* userdata) noexcept {
    try {
        static_cast<std::string*>(userdata)->append(data, size * count);
    } catch (...) {
        return 0;
    }
    return size * count;
}

/// @brief   Deleter for CURL handles.
struct EasyDeleter {
    /// @brief   Clean up a handle.
    /// @param[in]     handle     A handle.
    void operator()(CURL* handle) const { curl_easy_cleanup(handle); }
};

/// @brief   Deleter for curl header lists.
struct SlistDeleter {
    /// @brief   Free a list.
    /// @param[in]     list       A list.
    void operator()(curl_slist* list) const { curl_slist_free_all(list); }
};

/// @brief   Owned curl header list.
using HeaderList = std::unique_ptr<curl_slist, SlistDeleter>;

///
/// @brief   Append a header line to a list.
///
/// @param[in,out] list       A header list; unchanged on failure.
/// @param[in]     line       A header line.
///
/// @return  false if out of memory.
///
bool AppendHeader(HeaderList& list, const std::string& line) {
    curl_slist* next = curl_slist_append(list.get(), line.c_str());
    if (next == nullptr) {
        return false;
    }
    list.release();
    list.reset(next);
    return true;
}

///
/// @brief   Build the header list of a request.
///
/// @details Adds a default Content-Type unless given, and removes Expect.
///
/// @param[in]     request    An HTTP request.
///
/// @return  A header list, or nullptr if out of memory.
///
HeaderList BuildHeaders(const Request& request) {
    HeaderList headers;
    bool hasContentType = false;
    for (const auto& [name, value] : request.headers) {
        if (IsContentType(name)) {
            hasContentType = true;
        }
        // "Name;" sends a header with an empty value
        const std::string line = value.empty() ? name + ";" : name + ": " + value;
        if (!AppendHeader(headers, line)) {
            return nullptr;
        }
    }

    if (!hasContentType) {
        // Default Content-Type: none for an empty body, octet-stream otherwise
        const char* line = request.body.empty() ? "Content-Type:" : "Content-Type: application/octet-stream";
        if (!AppendHeader(headers, line)) {
            return nullptr;
        }
    }

    if (!AppendHeader(headers, "Expect:")) {
        return nullptr;
    }

    return headers;
}

///
/// @brief   Set the method and body of a request to a handle.
///
/// @param[in]     h          A curl handle.
/// @param[in]     request    An HTTP request; its body must outlive the transfer.
///
void SetMethodAndBody(CURL* h, const Request& request) {
    switch (request.method) {
        case Method::kGet: {
            break;
        }
        case Method::kPost: {
            curl_easy_setopt(h, CURLOPT_POST, 1L);
            break;
        }
        case Method::kPut: {
            curl_easy_setopt(h, CURLOPT_CUSTOMREQUEST, "PUT");
            break;
        }
        case Method::kDelete: {
            curl_easy_setopt(h, CURLOPT_CUSTOMREQUEST, "DELETE");
            break;
        }
    }

    if (request.method != Method::kGet || !request.body.empty()) {
        curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
        curl_easy_setopt(h, CURLOPT_POSTFIELDS, request.body.data());
    }
}

///
/// @brief   libcurl implementation of http::Client.
///
/// @details Uses a new easy handle per request; holds only immutable options.
/// Settings: no redirects, HTTP/1.1, User-Agent "rexapis/<version>",
/// no proxy unless configured (proxy environment variables are ignored).
///
class CurlClient : public Client {
public:
    ///
    /// @brief   Construct a client.
    ///
    /// @param[in]     options    Client options.
    ///
    explicit CurlClient(const ClientOptions& options) : options_(options) {}

    /// @copydoc rexapis::http::Client::Send
    Result<Response> Send(const Request& request) override {
        try {
            return Perform(request);
        } catch (const std::exception& e) {
            return Failure(std::string("HTTP request failed: ") + e.what());
        }
    }

private:
    ///
    /// @brief   Create a transport error.
    ///
    /// @param[in]     message    A message.
    ///
    /// @return  ErrorCode::kTransport without stage.
    ///
    static Error Failure(std::string message) {
        return MakeError(ErrorCode::kTransport, "", std::move(message));
    }

    ///
    /// @brief   Send a request with libcurl.
    ///
    /// @param[in]     request    An HTTP request.
    ///
    /// @return  A response, or ErrorCode::kTransport.
    ///
    Result<Response> Perform(const Request& request) const {
        if (CURLcode init = GlobalInit(); init != CURLE_OK) {
            return Failure(std::string("HTTP request failed: ") + curl_easy_strerror(init));
        }

        std::unique_ptr<CURL, EasyDeleter> curl(curl_easy_init());
        if (!curl) {
            return Failure("HTTP request failed: curl_easy_init failed");
        }
        CURL* h = curl.get();

        char errbuf[CURL_ERROR_SIZE] = {};
        std::string body;
        const auto timeout = request.timeout.count() > 0 ? request.timeout : options_.timeout;

        curl_easy_setopt(h, CURLOPT_ERRORBUFFER, errbuf);
        curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(h, CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(h, CURLOPT_HTTP_VERSION, static_cast<long>(CURL_HTTP_VERSION_1_1));
        curl_easy_setopt(h, CURLOPT_USERAGENT, kUserAgent);
        curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, static_cast<long>(timeout.count()));
        // Empty string disables proxies, including http_proxy etc. in the environment
        curl_easy_setopt(h, CURLOPT_PROXY, options_.proxyUrl.c_str());
        curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, AppendBody);
        curl_easy_setopt(h, CURLOPT_WRITEDATA, &body);

        SetMethodAndBody(h, request);

        HeaderList headers = BuildHeaders(request);
        if (!headers) {
            return Failure("HTTP request failed: failed to build headers");
        }
        curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers.get());

        CURLcode rc = curl_easy_perform(h);
        if (rc != CURLE_OK) {
            std::string message = std::string("HTTP request failed: ") + curl_easy_strerror(rc);
            if (errbuf[0] != '\0') {
                message += std::string(" (") + errbuf + ")";
            }
            return Failure(std::move(message));
        }

        long status = 0;
        curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
        Response response;
        response.status = static_cast<int>(status);
        response.body = std::move(body);
        return response;
    }

    const ClientOptions options_;   ///< Client options.
};

}  // namespace

std::shared_ptr<Client> CreateCurlClient(const ClientOptions& options) {
    return std::make_shared<CurlClient>(options);
}

std::shared_ptr<Client> CreateDefaultClient(const ClientOptions& options) {
    return CreateCurlClient(options);
}

}  // namespace rexapis::http
