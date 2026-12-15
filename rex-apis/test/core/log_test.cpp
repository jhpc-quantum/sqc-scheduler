#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "core/api_call.hpp"
#include "core/fake_http_client.hpp"
#include "core/log.hpp"
#include "core/response.hpp"

namespace {

using rexapis::ApiCallSpec;
using rexapis::Unit;
using rexapis::http::Method;
using rexapis::log::Level;
using rexapis::test::FakeHttpClient;

// One captured log record
struct Record {
    int level;
    std::string file;
    int line;
    std::string func;
    std::string msg;
};

std::vector<Record> g_records;

void Capture(int level, const char* file, int line, const char* func, const char* msg) {
    g_records.push_back({level, file, line, func, msg});
}

class CoreLogTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_records.clear();
        rexapis::log::SetHandler(Capture);
    }
    void TearDown() override {
        rexapis::log::SetHandler(nullptr);
        g_records.clear();
    }
};

TEST_F(CoreLogTest, HandlerReceivesRecord) {
    const int line = __LINE__ + 1;
    REXAPIS_LOG_WARNING("disk 100% full");

    ASSERT_EQ(1u, g_records.size());
    ASSERT_EQ(static_cast<int>(Level::kWarning), g_records[0].level);
    ASSERT_NE(std::string::npos, g_records[0].file.find("log_test.cpp"));
    ASSERT_EQ(line, g_records[0].line);
    ASSERT_NE(std::string::npos, g_records[0].func.find("TestBody"));
    ASSERT_EQ("disk 100% full", g_records[0].msg);
}

TEST_F(CoreLogTest, LevelValuesMatchSqcLogger) {
    REXAPIS_LOG_DEBUG("d");
    REXAPIS_LOG_INFO("i");
    REXAPIS_LOG_NOTICE("n");
    REXAPIS_LOG_WARNING("w");
    REXAPIS_LOG_ERROR("e");
    REXAPIS_LOG_FATAL("f");

    ASSERT_EQ(6u, g_records.size());
    for (int i = 0; i < 6; ++i) {
        ASSERT_EQ(i + 1, g_records[i].level);
    }
}

TEST_F(CoreLogTest, NullRestoresStderrHandler) {
    rexapis::log::SetHandler(nullptr);

    ::testing::internal::CaptureStderr();
    REXAPIS_LOG_DEBUG("to stderr");
    const std::string err = ::testing::internal::GetCapturedStderr();

    ASSERT_TRUE(g_records.empty());
    ASSERT_EQ(0u, err.find("[DEBUG] "));
    ASSERT_NE(std::string::npos, err.find(": to stderr\n"));
}

TEST_F(CoreLogTest, ExecuteLogsMethodUrlAndStatusWithoutToken) {
    auto client = std::make_shared<FakeHttpClient>();
    client->Push(204, "");
    ApiCallSpec<Unit> call;
    call.stage = "cancel";
    call.request.method = Method::kPost;
    call.request.url = "http://host/jobs/1/cancel";
    call.request.headers = {{"q-api-token", "SECRET"}};
    call.request.body = "SECRET-BODY";
    call.successStatus = {204};
    call.parse = rexapis::response::Ignore;

    ASSERT_TRUE(rexapis::Execute(*client, call).ok());

    ASSERT_EQ(2u, g_records.size());
    ASSERT_EQ(static_cast<int>(Level::kDebug), g_records[0].level);
    ASSERT_EQ("cancel POST http://host/jobs/1/cancel", g_records[0].msg);
    ASSERT_EQ("cancel -> HTTP 204", g_records[1].msg);
    for (const auto& r : g_records) {
        ASSERT_EQ(std::string::npos, r.msg.find("SECRET"));
    }
}

TEST_F(CoreLogTest, ExecuteTransportErrorLogsOnlyRequest) {
    auto client = std::make_shared<FakeHttpClient>();
    client->PushError(rexapis::MakeError(rexapis::ErrorCode::kTransport, "", "refused"));
    ApiCallSpec<Unit> call;
    call.stage = "status";
    call.request.url = "http://host/x";
    call.successStatus = {200};
    call.parse = rexapis::response::Ignore;

    ASSERT_FALSE(rexapis::Execute(*client, call).ok());

    ASSERT_EQ(1u, g_records.size());
    ASSERT_EQ("status GET http://host/x", g_records[0].msg);
}

}  // namespace
