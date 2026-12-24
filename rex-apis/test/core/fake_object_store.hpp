#ifndef REXAPIS_TEST_CORE_FAKE_OBJECT_STORE_HPP_
#define REXAPIS_TEST_CORE_FAKE_OBJECT_STORE_HPP_

#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "core/object_store.hpp"

namespace rexapis::test {

// Returns scripted contents in order and records requested and stored objects
class FakeObjectStore : public object_store::Store {
public:
    void Push(Result<std::string> reply) {
        std::lock_guard<std::mutex> lock(mutex_);
        replies_.emplace_back(std::move(reply));
    }

    Result<std::string> Fetch(const std::string& bucket, const std::string& object) override {
        std::lock_guard<std::mutex> lock(mutex_);
        requests_.emplace_back(bucket, object);
        if (replies_.empty()) {
            return MakeError(ErrorCode::kInternal, "", "FakeObjectStore: no scripted reply");
        }
        auto reply = std::move(replies_.front());
        replies_.pop_front();
        return reply;
    }

    // Scripts the result of the next Put; Put succeeds when none is scripted
    void PushPut(Result<Unit> reply) {
        std::lock_guard<std::mutex> lock(mutex_);
        putReplies_.emplace_back(std::move(reply));
    }

    Result<Unit> Put(const std::string& bucket, const std::string& object, const std::string& content) override {
        std::lock_guard<std::mutex> lock(mutex_);
        puts_.push_back({bucket, object, content});
        if (putReplies_.empty()) {
            return Unit{};
        }
        auto reply = std::move(putReplies_.front());
        putReplies_.pop_front();
        return reply;
    }

    // Pairs of (bucket, object)
    std::vector<std::pair<std::string, std::string>> Requests() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return requests_;
    }

    struct PutRequest {
        std::string bucket;
        std::string object;
        std::string content;
    };

    // Put calls in order
    std::vector<PutRequest> Puts() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return puts_;
    }

private:
    mutable std::mutex mutex_;
    std::deque<Result<std::string>> replies_;
    std::vector<std::pair<std::string, std::string>> requests_;
    std::deque<Result<Unit>> putReplies_;
    std::vector<PutRequest> puts_;
};

}  // namespace rexapis::test

#endif // REXAPIS_TEST_CORE_FAKE_OBJECT_STORE_HPP_
