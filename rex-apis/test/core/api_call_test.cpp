#include <string>

#include "gtest/gtest.h"

#include "core/response.hpp"
#include "core/api_call.hpp"
#include "core/fake_http_client.hpp"

namespace {

using rexapis::ErrorCode;
using rexapis::ApiCallSpec;
using rexapis::Json;
using rexapis::Result;
using rexapis::Unit;
using rexapis::http::Method;
using rexapis::http::Response;
using rexapis::test::FakeHttpClient;

// Example parser: extract job id from JSON body
Result<std::string> ParseJobId(const Response& response) {
    auto json = rexapis::response::AsJson(response);
    if (!json) {
        return std::move(json).error();
    }
    return json->GetString("job_id");
}

ApiCallSpec<std::string> SubmitCall() {
    ApiCallSpec<std::string> call;
    call.stage = "submit";
    call.request.method = Method::kPost;
    call.request.url = "http://host/jobs";
    call.request.headers = {{"Content-Type", "application/json"}};
    call.request.body = R"({"shots":10})";
    call.successStatus = {200, 201};
    call.parse = ParseJobId;
    return call;
}

TEST(CoreApiCall, Success) {
    FakeHttpClient client;
    client.Push(201, R"({"job_id": "abc"})");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_TRUE(r.ok());
    ASSERT_EQ("abc", *r);
    auto requests = client.Requests();
    ASSERT_EQ(1u, requests.size());
    ASSERT_EQ(Method::kPost, requests[0].method);
    ASSERT_EQ("http://host/jobs", requests[0].url);
    ASSERT_EQ(R"({"shots":10})", requests[0].body);
}

TEST(CoreApiCall, NoContentWithIgnore) {
    FakeHttpClient client;
    client.Push(204, "");
    ApiCallSpec<Unit> call{"cancel", {Method::kPost, "http://host/jobs/1/cancel", {}, ""}, {204}, rexapis::response::Ignore};

    ASSERT_TRUE(rexapis::Execute(client, call).ok());
    ASSERT_TRUE(client.Requests()[0].body.empty());
}

TEST(CoreApiCall, TransportErrorGetsStage) {
    FakeHttpClient client;
    client.PushError(rexapis::MakeError(ErrorCode::kTransport, "", "connection refused"));

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_EQ("submit", r.error().stage);
    ASSERT_EQ("connection refused", r.error().message);
}

TEST(CoreApiCall, UnexpectedStatus) {
    FakeHttpClient client;
    client.Push(404, R"({"detail": "not found"})");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ(404, r.error().httpStatus);
    ASSERT_EQ("submit", r.error().stage);
    ASSERT_EQ("HTTP 404", r.error().message);
    ASSERT_EQ(R"({"detail": "not found"})", r.error().detail);
}

TEST(CoreApiCall, UnexpectedStatusEmptyBody) {
    FakeHttpClient client;
    client.Push(500, "");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_EQ("HTTP 500", r.error().message);
    ASSERT_TRUE(r.error().detail.empty());
}

TEST(CoreApiCall, UnexpectedStatusLongBodyTruncated) {
    FakeHttpClient client;
    client.Push(502, std::string(2000, 'x'));

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_LT(r.error().detail.size(), 600u);
    ASSERT_NE(std::string::npos, r.error().detail.find("(truncated)"));
}

TEST(CoreApiCall, ParseErrorGetsStage) {
    FakeHttpClient client;
    client.Push(200, R"({"id": "abc"})");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("submit", r.error().stage);
    ASSERT_NE(std::string::npos, r.error().message.find("'job_id'"));
}

TEST(CoreApiCall, ParserNotSet) {
    FakeHttpClient client;
    client.Push(200, "");
    ApiCallSpec<Unit> call{"status", {Method::kGet, "http://host/jobs/1", {}, ""}, {200}, nullptr};

    auto r = rexapis::Execute(client, call);

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInternal, r.error().code);
}

TEST(CoreApiCall, TransportErrorGetsRequest) {
    FakeHttpClient client;
    client.PushError(rexapis::MakeError(ErrorCode::kTransport, "", "connection refused"));

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("POST http://host/jobs", r.error().request);
    // err_msg is built from stage and message only
    ASSERT_EQ("[submit] connection refused", rexapis::ToString(r.error()));
}

TEST(CoreApiCall, UnexpectedStatusGetsRequest) {
    FakeHttpClient client;
    client.Push(500, "");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("POST http://host/jobs", r.error().request);
}

TEST(CoreApiCall, ParseErrorGetsRequest) {
    FakeHttpClient client;
    client.Push(200, R"({"id": "abc"})");

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("POST http://host/jobs", r.error().request);
}

TEST(CoreApiCall, RequestKeepsExistingValue) {
    FakeHttpClient client;
    auto error = rexapis::MakeError(ErrorCode::kTransport, "", "refused");
    error.request = "GET http://other/x";
    client.PushError(error);

    auto r = rexapis::Execute(client, SubmitCall());

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("GET http://other/x", r.error().request);
}

TEST(CoreApiCall, DescribeRequestDropsQuery) {
    rexapis::http::Request request;
    request.method = Method::kGet;
    request.url = "http://host/jobs/1?signature=secret&x=1";

    ASSERT_EQ("GET http://host/jobs/1", rexapis::DescribeRequest(request));
}

}  // namespace
