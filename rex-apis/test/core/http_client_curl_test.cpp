#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <string>
#include <thread>

#include "gtest/gtest.h"

#include "adapters/curl/http_client_curl.hpp"

namespace {

using rexapis::ErrorCode;
using rexapis::http::Method;
using rexapis::http::Request;

// Loopback HTTP server that answers one connection with a fixed response
class OneShotServer {
public:
    // respond == false: accept nothing and never answer (for timeouts)
    explicit OneShotServer(std::string response, bool respond = true) : response_(std::move(response)) {
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        ::bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        ::listen(fd_, 1);
        socklen_t len = sizeof(addr);
        ::getsockname(fd_, reinterpret_cast<sockaddr*>(&addr), &len);
        port_ = ntohs(addr.sin_port);
        if (respond) {
            thread_ = std::thread([this] { Serve(); });
        }
    }

    ~OneShotServer() {
        if (thread_.joinable()) {
            thread_.join();
        }
        ::close(fd_);
    }

    std::string Url(const std::string& path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }

    // Raw request (head and body); valid after the client returned
    std::string Received() {
        if (thread_.joinable()) {
            thread_.join();
        }
        return received_;
    }

private:
    void Serve() {
        int conn = ::accept(fd_, nullptr, nullptr);
        if (conn < 0) {
            return;
        }
        std::string data;
        char buf[4096];
        std::size_t need = std::string::npos;
        while (need == std::string::npos || data.size() < need) {
            ssize_t n = ::recv(conn, buf, sizeof(buf), 0);
            if (n <= 0) {
                break;
            }
            data.append(buf, static_cast<std::size_t>(n));
            auto end = data.find("\r\n\r\n");
            if (need == std::string::npos && end != std::string::npos) {
                std::size_t length = 0;
                auto pos = data.find("Content-Length: ");
                if (pos != std::string::npos && pos < end) {
                    length = std::stoul(data.substr(pos + 16));
                }
                need = end + 4 + length;
            }
        }
        received_ = data;
        ::send(conn, response_.data(), response_.size(), 0);
        ::close(conn);
    }

    std::string response_;
    std::string received_;
    int fd_ = -1;
    int port_ = 0;
    std::thread thread_;
};

// Returns true if the raw request has the header line
bool HasLine(const std::string& raw, const std::string& line) {
    return raw.find("\r\n" + line + "\r\n") != std::string::npos;
}

// Returns the body part of a raw request
std::string BodyOf(const std::string& raw) {
    auto end = raw.find("\r\n\r\n");
    return end == std::string::npos ? "" : raw.substr(end + 4);
}

Request MakeRequest(Method method, const std::string& url) {
    Request request;
    request.method = method;
    request.url = url;
    return request;
}

TEST(CoreHttpClientCurl, GetSendsHeadersAndReadsBody) {
    OneShotServer server("HTTP/1.1 200 OK\r\nContent-Length: 11\r\n\r\n{\"a\":\"ok\"}\n");
    auto client = rexapis::http::CreateCurlClient();
    Request request = MakeRequest(Method::kGet, server.Url("/api/jobs/1"));
    request.headers = {{"q-api-token", "TOKEN"}};

    auto r = client->Send(request);

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(200, r->status);
    ASSERT_EQ("{\"a\":\"ok\"}\n", r->body);
    const std::string raw = server.Received();
    ASSERT_EQ(0u, raw.find("GET /api/jobs/1 HTTP/1.1\r\n"));
    ASSERT_TRUE(HasLine(raw, "q-api-token: TOKEN"));
    ASSERT_EQ(std::string::npos, raw.find("Content-Type"));
}

TEST(CoreHttpClientCurl, SendsDefaultUserAgent) {
    OneShotServer server("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
    auto client = rexapis::http::CreateCurlClient();

    auto r = client->Send(MakeRequest(Method::kPost, server.Url("/jobs")));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_NE(std::string::npos, server.Received().find("\r\nUser-Agent: rexapis/"));
}

TEST(CoreHttpClientCurl, CallerUserAgentOverridesDefault) {
    OneShotServer server("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
    auto client = rexapis::http::CreateCurlClient();
    Request request = MakeRequest(Method::kGet, server.Url("/jobs"));
    request.headers = {{"User-Agent", "custom/1"}};

    auto r = client->Send(request);

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    const std::string raw = server.Received();
    ASSERT_TRUE(HasLine(raw, "User-Agent: custom/1"));
    ASSERT_EQ(std::string::npos, raw.find("rexapis/"));
}

TEST(CoreHttpClientCurl, PostSendsBinaryBodyWithCallerContentType) {
    OneShotServer server("HTTP/1.1 204 No Content\r\n\r\n");
    auto client = rexapis::http::CreateCurlClient();
    Request request = MakeRequest(Method::kPost, server.Url("/upload"));
    request.headers = {{"Content-Type", "multipart/form-data; boundary=b"}};
    request.body = std::string("PK\0\x01\x02zip", 8);

    auto r = client->Send(request);

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(204, r->status);
    ASSERT_TRUE(r->body.empty());
    const std::string raw = server.Received();
    ASSERT_EQ(0u, raw.find("POST /upload HTTP/1.1\r\n"));
    ASSERT_TRUE(HasLine(raw, "Content-Type: multipart/form-data; boundary=b"));
    ASSERT_TRUE(HasLine(raw, "Content-Length: 8"));
    ASSERT_EQ(std::string::npos, raw.find("Expect:"));
    ASSERT_EQ(std::string("PK\0\x01\x02zip", 8), BodyOf(raw));
}

TEST(CoreHttpClientCurl, PostWithoutContentTypeUsesOctetStream) {
    OneShotServer server("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
    auto client = rexapis::http::CreateCurlClient();
    Request request = MakeRequest(Method::kPost, server.Url("/x"));
    request.body = "data";

    ASSERT_TRUE(client->Send(request).ok());
    const std::string raw = server.Received();
    ASSERT_TRUE(HasLine(raw, "Content-Type: application/octet-stream"));
    ASSERT_EQ("data", BodyOf(raw));
}

TEST(CoreHttpClientCurl, PostWithEmptyBodySendsNoContentType) {
    OneShotServer server("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}");
    auto client = rexapis::http::CreateCurlClient();

    auto r = client->Send(MakeRequest(Method::kPost, server.Url("/jobs")));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("{}", r->body);
    const std::string raw = server.Received();
    ASSERT_EQ(0u, raw.find("POST /jobs HTTP/1.1\r\n"));
    ASSERT_TRUE(HasLine(raw, "Content-Length: 0"));
    ASSERT_EQ(std::string::npos, raw.find("Content-Type"));
}

TEST(CoreHttpClientCurl, DeleteAndErrorStatus) {
    OneShotServer server("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found");
    auto client = rexapis::http::CreateCurlClient();

    auto r = client->Send(MakeRequest(Method::kDelete, server.Url("/job/333")));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(404, r->status);
    ASSERT_EQ("not found", r->body);
    ASSERT_EQ(0u, server.Received().find("DELETE /job/333 HTTP/1.1\r\n"));
}

TEST(CoreHttpClientCurl, TimeoutIsTransportError) {
    OneShotServer server("", false);
    auto client = rexapis::http::CreateCurlClient({std::chrono::milliseconds(200), ""});

    auto start = std::chrono::steady_clock::now();
    auto r = client->Send(MakeRequest(Method::kGet, server.Url("/slow")));
    auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_LT(elapsed, std::chrono::seconds(5));
}

TEST(CoreHttpClientCurl, RequestTimeoutOverridesDefault) {
    OneShotServer server("", false);
    auto client = rexapis::http::CreateCurlClient({std::chrono::milliseconds(60000), ""});
    Request request = MakeRequest(Method::kGet, server.Url("/slow"));
    request.timeout = std::chrono::milliseconds(200);

    auto start = std::chrono::steady_clock::now();
    auto r = client->Send(request);
    auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_LT(elapsed, std::chrono::seconds(5));
}

// Port 1 on loopback is expected to refuse connections
TEST(CoreHttpClientCurl, ConnectionRefusedIsTransportError) {
    auto client = rexapis::http::CreateCurlClient({std::chrono::milliseconds(3000), ""});

    auto r = client->Send(MakeRequest(Method::kGet, "http://127.0.0.1:1/jobs"));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_EQ(0u, r.error().message.find("HTTP request failed: "));
}

TEST(CoreHttpClientCurl, InvalidUrlIsTransportError) {
    auto client = rexapis::http::CreateCurlClient();

    auto r = client->Send(MakeRequest(Method::kGet, "not a url"));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
}

}  // namespace
