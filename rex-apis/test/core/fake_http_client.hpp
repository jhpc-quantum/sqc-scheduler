#ifndef REXAPIS_TEST_CORE_FAKE_HTTP_CLIENT_HPP_
#define REXAPIS_TEST_CORE_FAKE_HTTP_CLIENT_HPP_

#include <deque>
#include <mutex>
#include <vector>

#include "core/http.hpp"

namespace rexapis::test {

// Returns scripted responses in order and records sent requests
class FakeHttpClient : public http::Client {
public:
    void Push(http::Response response) {
        std::lock_guard<std::mutex> lock(mutex_);
        replies_.emplace_back(std::move(response));
    }

    void Push(int status, std::string body) {
        Push(http::Response{status, std::move(body)});
    }

    void PushError(Error error) {
        std::lock_guard<std::mutex> lock(mutex_);
        replies_.emplace_back(std::move(error));
    }

    Result<http::Response> Send(const http::Request& request) override {
        std::lock_guard<std::mutex> lock(mutex_);
        requests_.push_back(request);
        if (replies_.empty()) {
            return MakeError(ErrorCode::kInternal, "", "FakeHttpClient: no scripted reply");
        }
        auto reply = std::move(replies_.front());
        replies_.pop_front();
        return reply;
    }

    std::vector<http::Request> Requests() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return requests_;
    }

private:
    mutable std::mutex mutex_;
    std::deque<Result<http::Response>> replies_;
    std::vector<http::Request> requests_;
};

}  // namespace rexapis::test

#endif // REXAPIS_TEST_CORE_FAKE_HTTP_CLIENT_HPP_
