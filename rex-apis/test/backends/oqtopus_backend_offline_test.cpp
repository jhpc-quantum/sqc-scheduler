#include <memory>
#include <string>

#include <libzippp.h>

#include "gtest/gtest.h"

#include "backends/oqtopus/oqtopus_backend.hpp"
#include "backends/oqtopus/oqtopus_api.hpp"
#include "core/archive.hpp"
#include "core/fake_http_client.hpp"
#include "core/json.hpp"

namespace {

using rexapis::OperationContext;
using rexapis::ErrorCode;
using rexapis::JobStatus;
using rexapis::Json;
using rexapis::SubmitInput;
using rexapis::http::Method;
using rexapis::http::Request;
using rexapis::oqtopus::OqtopusBackend;
using rexapis::test::FakeHttpClient;

const std::string kBaseUrl = "http://oqtopus/api";
const std::string kToken = "TOKEN";

const std::string kQProgram = R"({
  "name": "n",
  "device_id": "qulacs",
  "shots": 1000,
  "job_info": {"program": ["OPENQASM 3.0; qubit[2] q;"]},
  "transpiler_info": {}
})";

const std::string kRegisterBody = R"({
  "job_id": "job-1",
  "presigned_url": {
    "url": "http://s3/bucket",
    "fields": {
      "key": "k",
      "AWSAccessKeyId": "a",
      "x-amz-security-token": "t",
      "policy": "p",
      "signature": "s"
    }
  }
})";

// Actual response of POST {base}/jobs (from oqtopus_json_test.cpp)
const std::string kActualRegisterBody = R"(
{
  "job_id": "dummy-id",
  "presigned_url": {
    "url": "dummy-url",
    "fields": {
      "key": "dummy-key",
      "AWSAccessKeyId": "dummy-AWSAccessKeyId",
      "x-amz-security-token": "dummy-x-amz-security-token",
      "policy": "dummy-policy",
      "signature": "dummy-signature"
    }
  }
}
)";

// Actual response of POST {base}/jobs/{id}/submit (from oqtopus_json_test.cpp)
const std::string kActualSubmitBody = R"(
{
  "job_id":"dummy-id"
}
)";

// Actual response of GET {base}/jobs/{id}/status (from oqtopus_json_test.cpp)
const std::string kActualStatusBody = R"(
{
  "job_id":"dummy-id",
  "status":"succeeded"
}
)";

// Actual response of GET {base}/jobs/{id} (from oqtopus_json_test.cpp)
const std::string kActualResultBody = R"(
{
  "job_id": "dummy-id",
  "name": "",
  "description": "",
  "job_type": "sampling",
  "status": "succeeded",
  "device_id": "qulacs",
  "shots": 1000,
  "job_info": {
    "program": [
      "OPENQASM 3.0; include 'stdgates.inc'; qubit[2] qubits; bit[2] bits; h qubits[0]; cx qubits[0], qubits[1]; bits = measure qubits;"
    ],
    "result": {
      "sampling": {
        "counts": {
          "11": 530,
          "00": 470
        }
      }
    },
    "transpile_result": {
      "transpiled_program": "OPENQASM 3.0;\ninclude \"stdgates.inc\";\nbit[2] bits;\nrz(pi/2) $0;\nsx $0;\nrz(pi/2) $0;\ncx $0, $1;\nbits[0] = measure $0;\nbits[1] = measure $1;\n",
      "stats": {
        "before": {
          "n_qubits": 2,
          "n_gates": 4,
          "n_gates_1q": 3,
          "n_gates_2q": 1,
          "depth": 3
        },
        "after": {
          "n_qubits": 16,
          "n_gates": 6,
          "n_gates_1q": 5,
          "n_gates_2q": 1,
          "depth": 5
        }
      },
      "virtual_physical_mapping": {
        "qubit_mapping": {
          "0": 0,
          "1": 1
        },
        "bit_mapping": {
          "0": 0,
          "1": 1
        }
      }
    },
    "message": "job is succeeded"
  },
  "transpiler_info": {
    "transpiler_lib": "qiskit",
    "transpiler_options": {
      "optimization_level": 1
    }
  },
  "simulator_info": {},
  "mitigation_info": {},
  "execution_time": 0.013,
  "submitted_at": "2026-05-11T00:40:16Z",
  "ready_at": "2026-05-11T00:40:17Z",
  "running_at": "2026-05-11T00:40:18Z",
  "ended_at": "2026-05-11T00:40:18Z"
}
)";

// Actual response of POST {base}/jobs/{id}/cancel (from oqtopus_json_test.cpp)
const std::string kActualCancelBody = R"(
{
  "message":"job canceled"
}
)";

// Actual response of DELETE {base}/jobs/{id} (from oqtopus_json_test.cpp)
const std::string kActualDeleteBody = R"(
{
  "message":"job deleted"
}
)";

// Returns the value of a header, or empty if missing
std::string HeaderOf(const Request& request, const std::string& name) {
    for (const auto& [n, v] : request.headers) {
        if (n == name) {
            return v;
        }
    }
    return "";
}

// Builds a submission input with only qprogram set
SubmitInput Input(const std::string& qprogram) {
    SubmitInput input;
    input.qprogram = qprogram;
    return input;
}

class OqtopusBackendOfflineTest : public ::testing::Test {
protected:
    std::shared_ptr<FakeHttpClient> client_ = std::make_shared<FakeHttpClient>();
    OqtopusBackend backend_{kBaseUrl, client_};
    OperationContext ctx_{rexapis::Credentials{kToken}};
};

TEST_F(OqtopusBackendOfflineTest, SubmitSuccess) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->Push(200, R"({"message": "submitted"})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("job-1", *r);
    auto requests = client_->Requests();
    ASSERT_EQ(3u, requests.size());

    // register
    ASSERT_EQ(Method::kPost, requests[0].method);
    ASSERT_EQ("http://oqtopus/api/jobs", requests[0].url);
    ASSERT_EQ(kToken, HeaderOf(requests[0], "q-api-token"));
    ASSERT_EQ(kToken, HeaderOf(requests[0], "Authorization"));
    ASSERT_TRUE(requests[0].body.empty());

    // upload
    ASSERT_EQ(Method::kPost, requests[1].method);
    ASSERT_EQ("http://s3/bucket", requests[1].url);
    ASSERT_EQ("", HeaderOf(requests[1], "q-api-token"));
    ASSERT_EQ("", HeaderOf(requests[1], "Authorization"));
    ASSERT_EQ(0u, HeaderOf(requests[1], "Content-Type").find("multipart/form-data; boundary="));
    const auto& upload = requests[1].body;
    ASSERT_NE(std::string::npos, upload.find("name=\"key\"\r\n\r\nk\r\n"));
    ASSERT_NE(std::string::npos, upload.find("name=\"x-amz-security-token\"\r\n\r\nt\r\n"));
    ASSERT_NE(std::string::npos, upload.find("name=\"file\"; filename=\"job-1.zip\""));
    ASSERT_NE(std::string::npos, upload.find("Content-Type: application/zip\r\n\r\nPK"));

    // submit
    ASSERT_EQ(Method::kPost, requests[2].method);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1/submit", requests[2].url);
    ASSERT_EQ("application/json", HeaderOf(requests[2], "Content-Type"));
    auto body = Json::Parse(requests[2].body);
    ASSERT_TRUE(body.ok());
    ASSERT_FALSE(body->Has("job_info"));
    ASSERT_EQ("qulacs", *body->GetString("device_id"));
    ASSERT_EQ(1000, *body->GetInt("shots"));
}

TEST_F(OqtopusBackendOfflineTest, SubmitInvalidQProgramSendsNothing) {
    for (const std::string q : {"not json", R"({"shots": 1})", R"({"job_info": {}})"}) {
        auto r = backend_.Submit(ctx_, Input(q));

        ASSERT_FALSE(r.ok()) << q;
        ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code) << q;
        ASSERT_EQ("prepare", r.error().stage);
    }
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(OqtopusBackendOfflineTest, SubmitRegisterHttpError) {
    client_->Push(401, R"({"detail": "unauthorized"})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ(401, r.error().httpStatus);
    ASSERT_EQ("register", r.error().stage);
    ASSERT_TRUE(r.error().qcJobId.empty());
    ASSERT_EQ(1u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, SubmitRegisterMissingField) {
    client_->Push(200, R"({"job_id": "job-1", "presigned_url": {"url": "u", "fields": {"key": "k"}}})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("register", r.error().stage);
    ASSERT_NE(std::string::npos, r.error().message.find("'AWSAccessKeyId'"));
}

TEST_F(OqtopusBackendOfflineTest, SubmitUploadErrorKeepsJobId) {
    client_->Push(200, kRegisterBody);
    client_->Push(403, "<Error>AccessDenied</Error>");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("upload", r.error().stage);
    ASSERT_EQ("job-1", r.error().qcJobId);
    ASSERT_EQ(2u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, SubmitSubmitErrorKeepsJobId) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->Push(500, "");
    client_->Push(200, R"({"job_id": "job-1", "status": "registered"})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("submit", r.error().stage);
    ASSERT_EQ("job-1", r.error().qcJobId);
    ASSERT_EQ("[submit] HTTP 500", rexapis::ToString(r.error()));
    ASSERT_EQ(4u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, SubmitLostResponseOfAcceptedJobSucceeds) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->PushError(rexapis::MakeError(ErrorCode::kTransport, "", "timeout"));
    client_->Push(200, R"({"job_id": "job-1", "status": "submitted"})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("job-1", *r);
    auto requests = client_->Requests();
    ASSERT_EQ(4u, requests.size());
    ASSERT_EQ(Method::kGet, requests[3].method);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1/status", requests[3].url);
    ASSERT_EQ(kToken, HeaderOf(requests[3], "q-api-token"));
}

TEST_F(OqtopusBackendOfflineTest, test_negative_SubmitStatusCheckFails) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->PushError(rexapis::MakeError(ErrorCode::kTransport, "", "timeout"));
    client_->PushError(rexapis::MakeError(ErrorCode::kTransport, "", "connection refused"));

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ("[submit] timeout", rexapis::ToString(r.error()));
    ASSERT_EQ("job-1", r.error().qcJobId);
}

TEST_F(OqtopusBackendOfflineTest, test_negative_SubmitRejectedIsNotChecked) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->Push(400, "");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_FALSE(r.ok());
    ASSERT_EQ(400, r.error().httpStatus);
    ASSERT_EQ("job-1", r.error().qcJobId);
    ASSERT_EQ(3u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, SubmitTransportError) {
    client_->PushError(rexapis::MakeError(ErrorCode::kTransport, "", "connection refused"));

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_EQ("register", r.error().stage);
}

TEST_F(OqtopusBackendOfflineTest, GetStatus) {
    client_->Push(200, R"({"job_id": "job-1", "status": "running"})");

    auto r = backend_.GetStatus(ctx_, "job-1");

    ASSERT_TRUE(r.ok());
    ASSERT_EQ(JobStatus::kRunning, r->status);
    ASSERT_EQ("running", r->qcStatus);
    auto requests = client_->Requests();
    ASSERT_EQ(Method::kGet, requests[0].method);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1/status", requests[0].url);
    ASSERT_EQ(kToken, HeaderOf(requests[0], "q-api-token"));
    ASSERT_EQ(kToken, HeaderOf(requests[0], "Authorization"));
}

TEST(OqtopusApiTest, ToJobStatus) {
    using rexapis::oqtopus::ToJobStatus;
    EXPECT_EQ(JobStatus::kRunning, ToJobStatus("submitted"));
    EXPECT_EQ(JobStatus::kRunning, ToJobStatus("ready"));
    EXPECT_EQ(JobStatus::kRunning, ToJobStatus("running"));
    EXPECT_EQ(JobStatus::kSucceeded, ToJobStatus("succeeded"));
    EXPECT_EQ(JobStatus::kFailed, ToJobStatus("failed"));
    EXPECT_EQ(JobStatus::kCancelled, ToJobStatus("cancelled"));
}

TEST(OqtopusApiTest, test_negative_ToJobStatusUnmapped) {
    using rexapis::oqtopus::ToJobStatus;
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus(""));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("RUNNING"));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("running_x"));
}

TEST_F(OqtopusBackendOfflineTest, GetStatusUnmapped) {
    client_->Push(200, R"({"job_id": "job-1", "status": "transpiling"})");

    auto r = backend_.GetStatus(ctx_, "job-1");

    ASSERT_TRUE(r.ok());
    ASSERT_EQ(JobStatus::kUnknown, r->status);
    ASSERT_EQ("transpiling", r->qcStatus);
}

TEST_F(OqtopusBackendOfflineTest, GetStatusMissingKey) {
    client_->Push(200, R"({"job_id": "job-1"})");

    auto r = backend_.GetStatus(ctx_, "job-1");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("status", r.error().stage);
}

TEST_F(OqtopusBackendOfflineTest, GetStatusNotFound) {
    client_->Push(404, R"({"detail": "job not found"})");

    auto r = backend_.GetStatus(ctx_, "job-x");

    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("[status] HTTP 404", rexapis::ToString(r.error()));
    ASSERT_EQ(R"({"detail": "job not found"})", r.error().detail);
}

TEST_F(OqtopusBackendOfflineTest, GetResultReturnsCompactJson) {
    client_->Push(200, R"({ "job_id" : "job-1", "result" : { "counts" : { "00" : 500, "11" : 500 } } })");

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok());
    ASSERT_EQ(R"({"job_id":"job-1","result":{"counts":{"00":500,"11":500}}})", *r);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1", client_->Requests()[0].url);
}

TEST_F(OqtopusBackendOfflineTest, GetResultInvalidJson) {
    client_->Push(200, "oops");

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("result", r.error().stage);
}

// GET {base}/jobs/{id} whose result and transpile_result are presigned URLs
const std::string kZippedResultBody = R"({
  "job_id": "job-1",
  "status": "succeeded",
  "job_info": {
    "program": ["OPENQASM 3.0;"],
    "result": "https://s3/job-1/result.zip?AWSAccessKeyId=K&Signature=S",
    "transpile_result": "https://s3/job-1/transpile_result.zip?AWSAccessKeyId=K&Signature=S"
  }
})";

const std::string kResultJson =
    R"({"sampling": {"counts": {"11": 501, "00": 499}, "divided_counts": null}, "estimation": null})";
const std::string kTranspileResultJson = R"({"transpiled_program": "OPENQASM 3.0;"})";

// Zips content as a single entry
std::string ZipOf(const std::string& entryName, const std::string& content) {
    auto zip = rexapis::archive::ZipSingleFile(entryName, content);
    EXPECT_TRUE(zip.ok());
    return zip.ok() ? *zip : std::string();
}

TEST_F(OqtopusBackendOfflineTest, GetResultExpandsZippedJobInfo) {
    client_->Push(200, kZippedResultBody);
    client_->Push(200, ZipOf("result.json", kResultJson));
    client_->Push(200, ZipOf("transpile_result.json", kTranspileResultJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_id":"job-1","job_info":{"program":["OPENQASM 3.0;"],)"
              R"("result":{"estimation":null,"sampling":{"counts":{"00":499,"11":501},"divided_counts":null}},)"
              R"("transpile_result":{"transpiled_program":"OPENQASM 3.0;"}},"status":"succeeded"})",
              *r);
    auto requests = client_->Requests();
    ASSERT_EQ(3u, requests.size());
    ASSERT_EQ(Method::kGet, requests[1].method);
    ASSERT_EQ("https://s3/job-1/result.zip?AWSAccessKeyId=K&Signature=S", requests[1].url);
    ASSERT_EQ("https://s3/job-1/transpile_result.zip?AWSAccessKeyId=K&Signature=S", requests[2].url);
    for (std::size_t i = 1; i < requests.size(); ++i) {
        ASSERT_EQ("", HeaderOf(requests[i], "Authorization"));
        ASSERT_EQ("", HeaderOf(requests[i], "q-api-token"));
    }
}

TEST_F(OqtopusBackendOfflineTest, GetResultKeepsInlineAndNullJobInfo) {
    client_->Push(200, R"({"job_info": {"result": {"sampling": null}, "transpile_result": null}})");

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_info":{"result":{"sampling":null},"transpile_result":null}})", *r);
    ASSERT_EQ(1u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, GetResultSkipsEmptyUrl) {
    client_->Push(200, R"({"job_info": {"result": "https://s3/job-1/result.zip", "transpile_result": ""}})");
    client_->Push(200, ZipOf("result.json", "{}"));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_info":{"result":{},"transpile_result":""}})", *r);
    ASSERT_EQ(2u, client_->Requests().size());
}

// Expected GetResult output when result and transpile_result are given as JSON text
std::string ExpandedResult(const std::string& result, const std::string& transpileResult) {
    return R"({"job_id":"job-1","job_info":{"program":["OPENQASM 3.0;"],"result":)" + result +
           R"(,"transpile_result":)" + transpileResult + R"(},"status":"succeeded"})";
}

const std::string kTranspileResultDump = R"({"transpiled_program":"OPENQASM 3.0;"})";

TEST_F(OqtopusBackendOfflineTest, GetResultDownloadForbiddenSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(403, "<Error><Code>AccessDenied</Code></Error>");
    client_->Push(200, ZipOf("transpile_result.json", kTranspileResultJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("null", kTranspileResultDump), *r);
    ASSERT_EQ(3u, client_->Requests().size());
}

TEST_F(OqtopusBackendOfflineTest, GetResultDownloadConnectFailureSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(200, ZipOf("result.json", "{}"));
    client_->PushError(rexapis::MakeError(ErrorCode::kTransport, "", "connection refused"));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("{}", "null"), *r);
}

TEST_F(OqtopusBackendOfflineTest, GetResultBothDownloadsFailSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(404, "");
    client_->Push(404, "");

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("null", "null"), *r);
}

TEST_F(OqtopusBackendOfflineTest, GetResultEntryNotFoundSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(200, ZipOf("other.json", kResultJson));
    client_->Push(200, ZipOf("transpile_result.json", kTranspileResultJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("null", kTranspileResultDump), *r);
}

TEST_F(OqtopusBackendOfflineTest, GetResultInvalidZipSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(200, "not a zip");
    client_->Push(200, ZipOf("transpile_result.json", kTranspileResultJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("null", kTranspileResultDump), *r);
}

TEST_F(OqtopusBackendOfflineTest, GetResultZippedInvalidJsonSetsNull) {
    client_->Push(200, kZippedResultBody);
    client_->Push(200, ZipOf("result.json", "{}"));
    client_->Push(200, ZipOf("transpile_result.json", "oops"));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(ExpandedResult("{}", "null"), *r);
}

// GET {base}/jobs/{id} whose input, result and transpile_result are presigned URLs
const std::string kZippedInputBody = R"({
  "job_id": "job-1",
  "job_info": {
    "input": "https://s3/job-1/input.zip?AWSAccessKeyId=K&Signature=S",
    "result": "https://s3/job-1/result.zip?AWSAccessKeyId=K&Signature=S",
    "transpile_result": "https://s3/job-1/transpile_result.zip?AWSAccessKeyId=K&Signature=S"
  }
})";

const std::string kInputJson = R"({"program": ["OPENQASM 3.0;"]})";

TEST_F(OqtopusBackendOfflineTest, GetResultExpandsZippedInput) {
    client_->Push(200, kZippedInputBody);
    client_->Push(200, ZipOf("result.json", "{}"));
    client_->Push(200, ZipOf("transpile_result.json", "{}"));
    client_->Push(200, ZipOf("job-1.json", kInputJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_id":"job-1","job_info":{"input":{"program":["OPENQASM 3.0;"]},)"
              R"("result":{},"transpile_result":{}}})",
              *r);
    auto requests = client_->Requests();
    ASSERT_EQ(4u, requests.size());
    ASSERT_EQ("https://s3/job-1/input.zip?AWSAccessKeyId=K&Signature=S", requests[3].url);
    ASSERT_EQ("", HeaderOf(requests[3], "Authorization"));
    ASSERT_EQ("", HeaderOf(requests[3], "q-api-token"));
}

TEST_F(OqtopusBackendOfflineTest, GetResultInputEntryNotFoundSetsNull) {
    client_->Push(200, kZippedInputBody);
    client_->Push(200, ZipOf("result.json", "{}"));
    client_->Push(200, ZipOf("transpile_result.json", "{}"));
    client_->Push(200, ZipOf("input.json", kInputJson));

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_id":"job-1","job_info":{"input":null,"result":{},"transpile_result":{}}})", *r);
}

TEST_F(OqtopusBackendOfflineTest, GetResultInputDownloadFailureSetsNull) {
    client_->Push(200, kZippedInputBody);
    client_->Push(200, ZipOf("result.json", "{}"));
    client_->Push(200, ZipOf("transpile_result.json", "{}"));
    client_->Push(403, "");

    auto r = backend_.GetResult(ctx_, "job-1");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"job_id":"job-1","job_info":{"input":null,"result":{},"transpile_result":{}}})", *r);
}

TEST_F(OqtopusBackendOfflineTest, CancelAccepts200And204) {
    client_->Push(200, R"({"message": "job canceled"})");
    client_->Push(204, "");

    ASSERT_TRUE(backend_.Cancel(ctx_, "job-1").ok());
    ASSERT_TRUE(backend_.Cancel(ctx_, "job-1").ok());
    auto requests = client_->Requests();
    ASSERT_EQ(Method::kPost, requests[0].method);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1/cancel", requests[0].url);
}

TEST_F(OqtopusBackendOfflineTest, CancelConflict) {
    client_->Push(409, R"({"detail": "already finished"})");

    auto r = backend_.Cancel(ctx_, "job-1");

    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("cancel", r.error().stage);
}

TEST_F(OqtopusBackendOfflineTest, DeleteAccepts200And204) {
    client_->Push(200, R"({"message": "job deleted"})");
    client_->Push(204, "");

    ASSERT_TRUE(backend_.Delete(ctx_, "job-1").ok());
    ASSERT_TRUE(backend_.Delete(ctx_, "job-1").ok());
    auto requests = client_->Requests();
    ASSERT_EQ(Method::kDelete, requests[0].method);
    ASSERT_EQ("http://oqtopus/api/jobs/job-1", requests[0].url);
}

TEST(OqtopusApi, SplitQProgram) {
    auto split = rexapis::oqtopus::SplitQProgram(kQProgram);

    ASSERT_TRUE(split.ok());
    ASSERT_EQ(R"({"program":["OPENQASM 3.0; qubit[2] q;"]})", split->program);
    ASSERT_EQ(R"({"device_id":"qulacs","name":"n","shots":1000,"transpiler_info":{}})", split->submitBody);
}

TEST_F(OqtopusBackendOfflineTest, SubmitParsesActualResponses) {
    client_->Push(200, kActualRegisterBody);
    client_->Push(204, "");
    client_->Push(200, kActualSubmitBody);

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("dummy-id", *r);
    auto requests = client_->Requests();
    ASSERT_EQ(3u, requests.size());
    ASSERT_EQ("dummy-url", requests[1].url);
    const auto& upload = requests[1].body;
    ASSERT_NE(std::string::npos, upload.find("name=\"key\"\r\n\r\ndummy-key\r\n"));
    ASSERT_NE(std::string::npos, upload.find("name=\"AWSAccessKeyId\"\r\n\r\ndummy-AWSAccessKeyId\r\n"));
    ASSERT_NE(std::string::npos,
              upload.find("name=\"x-amz-security-token\"\r\n\r\ndummy-x-amz-security-token\r\n"));
    ASSERT_NE(std::string::npos, upload.find("name=\"policy\"\r\n\r\ndummy-policy\r\n"));
    ASSERT_NE(std::string::npos, upload.find("name=\"signature\"\r\n\r\ndummy-signature\r\n"));
    ASSERT_NE(std::string::npos, upload.find("filename=\"dummy-id.zip\""));
    ASSERT_EQ("http://oqtopus/api/jobs/dummy-id/submit", requests[2].url);
}

TEST_F(OqtopusBackendOfflineTest, GetStatusParsesActualResponse) {
    client_->Push(200, kActualStatusBody);

    auto r = backend_.GetStatus(ctx_, "dummy-id");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(JobStatus::kSucceeded, r->status);
    ASSERT_EQ("succeeded", r->qcStatus);
}

TEST_F(OqtopusBackendOfflineTest, GetResultParsesActualResponse) {
    client_->Push(200, kActualResultBody);

    auto r = backend_.GetResult(ctx_, "dummy-id");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto expected = Json::Parse(kActualResultBody);
    ASSERT_TRUE(expected.ok());
    ASSERT_EQ(expected->Dump(), *r);
}

TEST_F(OqtopusBackendOfflineTest, CancelParsesActualResponse) {
    client_->Push(200, kActualCancelBody);

    auto r = backend_.Cancel(ctx_, "dummy-id");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("http://oqtopus/api/jobs/dummy-id/cancel", client_->Requests()[0].url);
}

TEST_F(OqtopusBackendOfflineTest, DeleteParsesActualResponse) {
    client_->Push(200, kActualDeleteBody);

    auto r = backend_.Delete(ctx_, "dummy-id");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(Method::kDelete, client_->Requests()[0].method);
    ASSERT_EQ("http://oqtopus/api/jobs/dummy-id", client_->Requests()[0].url);
}

TEST_F(OqtopusBackendOfflineTest, SubmitUploadsZippedProgram) {
    client_->Push(200, kRegisterBody);
    client_->Push(204, "");
    client_->Push(200, R"({"message": "submitted"})");

    auto r = backend_.Submit(ctx_, Input(kQProgram));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    // Cut the zip out of the file part: after its header, before the closing boundary
    const std::string upload = client_->Requests()[1].body;
    const std::string fileHeader = "Content-Type: application/zip\r\n\r\n";
    const auto begin = upload.find(fileHeader);
    const auto end = upload.rfind("\r\n--");
    ASSERT_NE(std::string::npos, begin);
    ASSERT_NE(std::string::npos, end);
    const std::string zip = upload.substr(begin + fileHeader.size(), end - begin - fileHeader.size());

    std::unique_ptr<libzippp::ZipArchive, void (*)(libzippp::ZipArchive*)> archive(
        libzippp::ZipArchive::fromBuffer(zip.data(), static_cast<libzippp_uint32>(zip.size())),
        libzippp::ZipArchive::free);
    ASSERT_NE(nullptr, archive);
    ASSERT_EQ(1, archive->getNbEntries());
    auto entry = archive->getEntry("job-1.json");
    ASSERT_FALSE(entry.isNull());
    auto split = rexapis::oqtopus::SplitQProgram(kQProgram);
    ASSERT_TRUE(split.ok());
    ASSERT_EQ(split->program, entry.readAsText());
}

}  // namespace
