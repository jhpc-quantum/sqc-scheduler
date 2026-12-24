#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "backends/ibm_dacc/ibm_dacc_api.hpp"
#include "backends/ibm_dacc/ibm_dacc_backend.hpp"
#include "core/json.hpp"
#include "rexapis.h"

namespace {

using rexapis::Error;
using rexapis::ErrorCode;
using rexapis::JobStatus;
using rexapis::Json;
using rexapis::MakeError;
using rexapis::OperationContext;
using rexapis::Result;
using rexapis::SubmitInput;
using rexapis::Unit;
using namespace rexapis::ibm_dacc;

const std::string kEndpoint = "https://qs.example.com";
const std::string kJobId = "00000000-0000-4000-8000-000000000000";
const std::string kQasm = "OPENQASM 3.0; qubit[1] q; bit[1] c; h q[0]; c[0] = measure q[0];";

// Shared state of the fakes: scripted replies and a call log
struct FakeState {
    std::vector<std::string> calls;
    std::optional<ClientOptions> clientOptions;
    std::map<std::string, std::string> objects;
    std::map<std::string, int> missingCount;    // GetIfExists misses before the object appears
    std::set<std::string> failing;              // call names that fail
    std::string runJobId = kJobId;
    bool jobExists = false;                     // JobExists reply
    std::string job = R"({"id":")" + kJobId + R"(","status":"Completed"})";
    std::string submittedJob;
    std::string backendInfo = R"({ "backend_name" : "test" })";

    // Returns an error if the call is scripted to fail
    std::optional<Error> Record(const std::string& call) {
        calls.push_back(call);
        if (failing.count(call) != 0) {
            return MakeError(ErrorCode::kTransport, "", call + " failed");
        }
        return std::nullopt;
    }
};

class FakeSystem : public QuantumSystem {
public:
    explicit FakeSystem(FakeState& state) : state_(state) {}
    Result<std::string> NewJobId() override {
        if (auto e = state_.Record("new_id")) {
            return *e;
        }
        return kJobId;
    }
    Result<std::string> RunJob(const std::string& jobJson) override {
        state_.submittedJob = jobJson;
        if (auto e = state_.Record("run_job")) {
            return *e;
        }
        return state_.runJobId;
    }
    Result<std::string> GetJob(const std::string& jobId) override {
        if (auto e = state_.Record("get_job " + jobId)) {
            return *e;
        }
        return state_.job;
    }
    Result<bool> JobExists(const std::string& jobId) override {
        if (auto e = state_.Record("job_exists " + jobId)) {
            return *e;
        }
        return state_.jobExists;
    }
    Result<Unit> CancelJob(const std::string& jobId) override {
        if (auto e = state_.Record("cancel_job " + jobId)) {
            return *e;
        }
        return Unit{};
    }
    Result<Unit> DeleteJob(const std::string& jobId) override {
        if (auto e = state_.Record("delete_job " + jobId)) {
            return *e;
        }
        return Unit{};
    }
    Result<std::string> GetBackendConfiguration(const std::string& backend) override {
        if (auto e = state_.Record("get_backend_configuration " + backend)) {
            return *e;
        }
        return state_.backendInfo;
    }
    Result<std::string> GetBackendProperties(const std::string& backend) override {
        if (auto e = state_.Record("get_backend_properties " + backend)) {
            return *e;
        }
        return state_.backendInfo;
    }

private:
    FakeState& state_;
};

class FakeStorage : public JobStorage {
public:
    explicit FakeStorage(FakeState& state) : state_(state) {}
    Result<Unit> Put(const std::string& key, const std::string& body) override {
        if (auto e = state_.Record("put " + key)) {
            return *e;
        }
        state_.objects[key] = body;
        return Unit{};
    }
    Result<std::optional<std::string>> GetIfExists(const std::string& key) override {
        if (auto e = state_.Record("get " + key)) {
            return *e;
        }
        if (state_.missingCount[key] > 0) {
            --state_.missingCount[key];
            return std::optional<std::string>();
        }
        auto it = state_.objects.find(key);
        if (it == state_.objects.end()) {
            return std::optional<std::string>();
        }
        return std::optional<std::string>(it->second);
    }
    Result<Unit> Delete(const std::string& key) override {
        if (auto e = state_.Record("delete " + key)) {
            return *e;
        }
        state_.objects.erase(key);
        return Unit{};
    }
    Result<std::string> PresignGet(const std::string& key) override {
        if (auto e = state_.Record("presign_get " + key)) {
            return *e;
        }
        return "https://s3/get/" + key;
    }
    Result<std::string> PresignPut(const std::string& key) override {
        if (auto e = state_.Record("presign_put " + key)) {
            return *e;
        }
        return "https://s3/put/" + key;
    }

private:
    FakeState& state_;
};

std::string Key(ObjectKind kind) {
    return ObjectKey(kind, kJobId);
}

Settings TestSettings() {
    Settings settings;
    settings.auth = Auth::kIam;
    settings.serviceCrn = "crn:v1:test";
    settings.storage = StorageOptions{"https://s3", "us-east", "AK", "SK", "bucket", 600};
    settings.resultWaitTimeout = std::chrono::milliseconds(50);
    settings.resultPollInterval = std::chrono::milliseconds(1);
    return settings;
}

SubmitInput QasmInput() {
    SubmitInput input;
    input.qprogram = kQasm;
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_QASM;
    input.shots = 100;
    input.transpiler = REXAPIS_TRANSPILER_NONE;
    return input;
}

class IbmDaccBackendOfflineTest : public ::testing::Test {
protected:
    std::unique_ptr<IbmDaccBackend> Make(Settings settings = TestSettings()) {
        return std::make_unique<IbmDaccBackend>(
            kEndpoint,
            [this](const ClientOptions& options) -> Result<std::unique_ptr<QuantumSystem>> {
                state_.clientOptions = options;
                if (auto e = state_.Record("connect")) {
                    return *e;
                }
                return std::unique_ptr<QuantumSystem>(std::make_unique<FakeSystem>(state_));
            },
            [this](const StorageOptions&) -> Result<std::unique_ptr<JobStorage>> {
                if (auto e = state_.Record("connect_storage")) {
                    return *e;
                }
                return std::unique_ptr<JobStorage>(std::make_unique<FakeStorage>(state_));
            },
            std::move(settings));
    }

    void PublishOutputs() {
        state_.objects[Key(ObjectKind::kResults)] = R"({ "results" : [1, 2] })";
        state_.objects[Key(ObjectKind::kLogs)] = "log lines";
    }

    FakeState state_;
    OperationContext ctx_{rexapis::Credentials{"TOKEN-KEY"}};
};

// ---- ibm_dacc_api ----

TEST(IbmDaccApi, ObjectKey) {
    EXPECT_EQ(ObjectKey(ObjectKind::kInput, "id"), "input-id.json");
    EXPECT_EQ(ObjectKey(ObjectKind::kResults, "id"), "results-id.json");
    EXPECT_EQ(ObjectKey(ObjectKind::kLogs, "id"), "logs-id.json");
}

TEST(IbmDaccApi, BuildProgramInputFromQasm) {
    auto text = BuildProgramInput(QasmInput());
    ASSERT_TRUE(text.ok()) << rexapis::ToString(text.error());
    auto json = Json::Parse(*text);
    ASSERT_TRUE(json.ok());
    EXPECT_EQ(json->GetInt("version").value(), 2);
    EXPECT_EQ(json->GetInt("shots").value(), 100);
    EXPECT_FALSE(json->Get("support_qiskit")->AsBool().value());
    EXPECT_TRUE(json->Get("options")->IsObject());
    EXPECT_EQ(json->Get("pubs")->At(0)->At(0)->AsString().value(), kQasm);
}

TEST(IbmDaccApi, BuildProgramInputFromJsonKeepsFields) {
    SubmitInput input = QasmInput();
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_JSON;
    input.qprogram = R"({"pubs":[["c"]],"options":{"x":1},"shots":1})";
    auto text = BuildProgramInput(input);
    ASSERT_TRUE(text.ok());
    auto json = Json::Parse(*text);
    EXPECT_EQ(json->GetInt("shots").value(), 100);
    EXPECT_EQ(json->GetInt("version").value(), 2);
    EXPECT_EQ(json->Get("options")->GetInt("x").value(), 1);
}

TEST(IbmDaccApi, BuildProgramInputRejectsInvalidInput) {
    SubmitInput input = QasmInput();
    input.transpiler = REXAPIS_TRANSPILER_NORMAL;
    EXPECT_EQ(BuildProgramInput(input).error().code, ErrorCode::kUnsupported);

    input = QasmInput();
    input.shots = 0;
    EXPECT_EQ(BuildProgramInput(input).error().code, ErrorCode::kInvalidArgs);

    input = QasmInput();
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_QPY;
    EXPECT_EQ(BuildProgramInput(input).error().code, ErrorCode::kUnsupported);

    input = QasmInput();
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_JSON;
    for (const char* text : {"not json", "[]", R"({"pubs":[]})", R"({"pubs":{}})"}) {
        input.qprogram = text;
        auto result = BuildProgramInput(input);
        ASSERT_FALSE(result.ok()) << text;
        EXPECT_EQ(result.error().code, ErrorCode::kInvalidArgs) << text;
        EXPECT_EQ(result.error().stage, "submit");
    }
}

TEST(IbmDaccApi, BuildJobRequest) {
    auto json = Json::Parse(BuildJobRequest({"id", "be", "sampler", "info", 30, "g", "r", "l"}));
    ASSERT_TRUE(json.ok());
    EXPECT_EQ(json->GetString("id").value(), "id");
    EXPECT_EQ(json->GetString("backend").value(), "be");
    EXPECT_EQ(json->GetString("program_id").value(), "sampler");
    EXPECT_EQ(json->GetString("log_level").value(), "info");
    EXPECT_EQ(json->GetInt("timeout_secs").value(), 30);
    auto storage = json->Get("storage");
    EXPECT_EQ(storage->Get("input")->GetString("presigned_url").value(), "g");
    EXPECT_EQ(storage->Get("results")->GetString("presigned_url").value(), "r");
    EXPECT_EQ(storage->Get("logs")->GetString("presigned_url").value(), "l");
    EXPECT_EQ(storage->Get("logs")->GetString("type").value(), "s3_compatible");
}

TEST(IbmDaccApi, ParseJobStatus) {
    EXPECT_EQ(ParseJobStatus(R"({"status":"Running"})").value(), "Running");
    EXPECT_EQ(ParseJobStatus("{}").error().code, ErrorCode::kInvalidJson);
    EXPECT_EQ(ParseJobStatus("x").error().code, ErrorCode::kInvalidJson);
}

// ---- Submit ----

TEST_F(IbmDaccBackendOfflineTest, SubmitSuccess) {
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());
    EXPECT_EQ(*id, kJobId);
    EXPECT_EQ(state_.clientOptions->endpoint, kEndpoint);
    EXPECT_EQ(state_.clientOptions->apiKey, "TOKEN-KEY");
    EXPECT_TRUE(state_.objects.count(Key(ObjectKind::kInput)) == 1);

    auto job = Json::Parse(state_.submittedJob);
    ASSERT_TRUE(job.ok());
    EXPECT_EQ(job->GetString("id").value(), kJobId);
    EXPECT_EQ(job->GetString("backend").value(), kBackendName);
    EXPECT_EQ(job->GetInt("timeout_secs").value(), static_cast<std::int64_t>(kJobTimeoutSecs));
    EXPECT_EQ(job->Get("storage")->Get("input")->GetString("presigned_url").value(),
              "https://s3/get/" + Key(ObjectKind::kInput));
    EXPECT_EQ(job->Get("storage")->Get("results")->GetString("presigned_url").value(),
              "https://s3/put/" + Key(ObjectKind::kResults));
}

TEST_F(IbmDaccBackendOfflineTest, SubmitWithoutTokenMakesNoCall) {
    ctx_.credentials.token.clear();
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().code, ErrorCode::kInvalidArgs);
    EXPECT_EQ(id.error().stage, "submit");
    EXPECT_TRUE(state_.calls.empty());
}

TEST_F(IbmDaccBackendOfflineTest, SubmitInvalidInputMakesNoCall) {
    SubmitInput input = QasmInput();
    input.qprogram.clear();
    auto id = Make()->Submit(ctx_, input);
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().code, ErrorCode::kInvalidArgs);
    EXPECT_TRUE(state_.calls.empty());
}

TEST_F(IbmDaccBackendOfflineTest, SubmitMissingSettingMakesNoCall) {
    for (auto clear : {+[](Settings& s) { s.serviceCrn.clear(); },
                       +[](Settings& s) { s.backendName.clear(); },
                       +[](Settings& s) { s.storage.bucket.clear(); },
                       +[](Settings& s) { s.storage.secretKey.clear(); }}) {
        Settings settings = TestSettings();
        clear(settings);
        state_.calls.clear();
        auto id = Make(settings)->Submit(ctx_, QasmInput());
        ASSERT_FALSE(id.ok());
        EXPECT_EQ(id.error().code, ErrorCode::kInvalidArgs);
        EXPECT_EQ(id.error().stage, "submit");
        EXPECT_TRUE(state_.calls.empty() || state_.calls == std::vector<std::string>{"connect"});
    }
}

TEST_F(IbmDaccBackendOfflineTest, SubmitWithoutAuthNeedsNoApiKey) {
    Settings settings = TestSettings();
    settings.auth = Auth::kNone;
    ctx_.credentials.token.clear();
    settings.serviceCrn.clear();
    EXPECT_TRUE(Make(settings)->Submit(ctx_, QasmInput()).ok());
}

TEST_F(IbmDaccBackendOfflineTest, SubmitRunJobFailureDeletesInput) {
    state_.failing.insert("run_job");
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().code, ErrorCode::kTransport);
    EXPECT_EQ(id.error().stage, "submit");
    EXPECT_TRUE(id.error().qcJobId.empty());
    const std::vector<std::string> tail(state_.calls.end() - 3, state_.calls.end());
    EXPECT_EQ(tail, (std::vector<std::string>{
        "run_job", "job_exists " + kJobId, "delete " + Key(ObjectKind::kInput)}));
    EXPECT_TRUE(state_.objects.empty());
}

TEST_F(IbmDaccBackendOfflineTest, SubmitLostResponseOfAcceptedJobSucceeds) {
    state_.failing.insert("run_job");
    state_.jobExists = true;
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());
    EXPECT_EQ(*id, kJobId);
    EXPECT_EQ(state_.calls.back(), "job_exists " + kJobId);
    EXPECT_EQ(state_.objects.count(Key(ObjectKind::kInput)), 1u);
}

TEST_F(IbmDaccBackendOfflineTest, test_negative_SubmitJobCheckFailsKeepsInput) {
    state_.failing = {"run_job", "job_exists " + kJobId};
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(rexapis::ToString(id.error()), "[submit] run_job failed");
    EXPECT_EQ(id.error().qcJobId, kJobId);
    EXPECT_EQ(state_.calls.back(), "job_exists " + kJobId);
    EXPECT_EQ(state_.objects.count(Key(ObjectKind::kInput)), 1u);
}

TEST_F(IbmDaccBackendOfflineTest, SubmitPresignFailureDeletesInput) {
    state_.failing.insert("presign_put " + Key(ObjectKind::kLogs));
    ASSERT_FALSE(Make()->Submit(ctx_, QasmInput()).ok());
    EXPECT_EQ(state_.calls.back(), "delete " + Key(ObjectKind::kInput));
}

TEST_F(IbmDaccBackendOfflineTest, SubmitPutFailure) {
    state_.failing.insert("put " + Key(ObjectKind::kInput));
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().stage, "submit");
    EXPECT_EQ(state_.calls.back(), "put " + Key(ObjectKind::kInput));
}

TEST_F(IbmDaccBackendOfflineTest, SubmitDifferentJobId) {
    state_.runJobId = "other";
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().code, ErrorCode::kInvalidJson);
    EXPECT_EQ(id.error().qcJobId, "other");
    EXPECT_EQ(state_.calls.back(), "run_job");
}

TEST_F(IbmDaccBackendOfflineTest, SubmitConnectFailure) {
    state_.failing.insert("connect");
    auto id = Make()->Submit(ctx_, QasmInput());
    ASSERT_FALSE(id.ok());
    EXPECT_EQ(id.error().stage, "submit");
}

// ---- GetStatus ----

TEST_F(IbmDaccBackendOfflineTest, GetStatusReturnsStatusOnly) {
    state_.job = R"({"id":"x","status":"Failed","reason":"boom"})";
    auto status = Make()->GetStatus(ctx_, kJobId);
    ASSERT_TRUE(status.ok());
    EXPECT_EQ(status->status, JobStatus::kFailed);
    EXPECT_EQ(status->qcStatus, "Failed");
    EXPECT_EQ(state_.calls, (std::vector<std::string>{"connect", "get_job " + kJobId}));
}

TEST(IbmDaccApiTest, ToJobStatus) {
    EXPECT_EQ(JobStatus::kRunning, ToJobStatus("Queued"));
    EXPECT_EQ(JobStatus::kRunning, ToJobStatus("Running"));
    EXPECT_EQ(JobStatus::kSucceeded, ToJobStatus("Completed"));
    EXPECT_EQ(JobStatus::kFailed, ToJobStatus("Failed"));
    EXPECT_EQ(JobStatus::kCancelled, ToJobStatus("Cancelled"));
}

TEST(IbmDaccApiTest, test_negative_ToJobStatusUnmapped) {
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus(""));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("running"));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("CompletedX"));
}

TEST_F(IbmDaccBackendOfflineTest, GetStatusNeedsNoStorageSetting) {
    Settings settings = TestSettings();
    settings.storage = StorageOptions{};
    EXPECT_TRUE(Make(settings)->GetStatus(ctx_, kJobId).ok());
}

TEST_F(IbmDaccBackendOfflineTest, GetStatusErrors) {
    EXPECT_EQ(Make()->GetStatus(ctx_, "").error().code, ErrorCode::kInvalidArgs);
    state_.job = "{}";
    auto status = Make()->GetStatus(ctx_, kJobId);
    EXPECT_EQ(status.error().code, ErrorCode::kInvalidJson);
    EXPECT_EQ(status.error().stage, "status");
    state_.failing.insert("get_job " + kJobId);
    EXPECT_EQ(Make()->GetStatus(ctx_, kJobId).error().code, ErrorCode::kTransport);
}

// ---- GetResult ----

TEST_F(IbmDaccBackendOfflineTest, GetResultSuccessCleansUp) {
    PublishOutputs();
    state_.objects[Key(ObjectKind::kInput)] = "{}";
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_TRUE(result.ok()) << rexapis::ToString(result.error());
    EXPECT_EQ(*result, R"({"results":[1,2]})");
    EXPECT_TRUE(state_.objects.empty());
    // The job is deleted before its objects
    const std::vector<std::string> cleanup(state_.calls.end() - 4, state_.calls.end());
    EXPECT_EQ(cleanup, (std::vector<std::string>{
        "delete_job " + kJobId, "delete " + Key(ObjectKind::kInput),
        "delete " + Key(ObjectKind::kResults), "delete " + Key(ObjectKind::kLogs)}));
}

TEST_F(IbmDaccBackendOfflineTest, GetResultWithoutLogsSucceeds) {
    state_.objects[Key(ObjectKind::kResults)] = R"({ "results" : [1, 2] })";
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_TRUE(result.ok()) << rexapis::ToString(result.error());
    EXPECT_EQ(*result, R"({"results":[1,2]})");
    // Logs are fetched once without waiting
    int gets = 0;
    for (const auto& call : state_.calls) {
        gets += call == "get " + Key(ObjectKind::kLogs) ? 1 : 0;
    }
    EXPECT_EQ(gets, 1);
    EXPECT_EQ(state_.calls.back(), "delete " + Key(ObjectKind::kLogs));
}

TEST_F(IbmDaccBackendOfflineTest, GetResultLogsFailureSucceeds) {
    PublishOutputs();
    state_.failing.insert("get " + Key(ObjectKind::kLogs));
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_TRUE(result.ok()) << rexapis::ToString(result.error());
    EXPECT_EQ(*result, R"({"results":[1,2]})");
}

TEST_F(IbmDaccBackendOfflineTest, GetResultWaitsForPublication) {
    PublishOutputs();
    state_.missingCount[Key(ObjectKind::kResults)] = 3;
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_TRUE(result.ok());
    int gets = 0;
    for (const auto& call : state_.calls) {
        gets += call == "get " + Key(ObjectKind::kResults) ? 1 : 0;
    }
    EXPECT_EQ(gets, 4);
}

TEST_F(IbmDaccBackendOfflineTest, GetResultTimeoutKeepsJob) {
    state_.objects[Key(ObjectKind::kLogs)] = "log lines";
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_FALSE(result.ok());
    EXPECT_EQ(result.error().code, ErrorCode::kTransport);
    EXPECT_EQ(result.error().stage, "result");
    for (const auto& call : state_.calls) {
        EXPECT_NE(call.rfind("delete ", 0), 0u) << call;
        EXPECT_NE(call.rfind("delete_job", 0), 0u) << call;
    }
}

TEST_F(IbmDaccBackendOfflineTest, GetResultNotCompleted) {
    state_.job = R"({"status":"Running"})";
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_FALSE(result.ok());
    EXPECT_EQ(result.error().code, ErrorCode::kInvalidArgs);
    EXPECT_NE(result.error().message.find("Running"), std::string::npos);
}

TEST_F(IbmDaccBackendOfflineTest, GetResultInvalidJsonKeepsJob) {
    PublishOutputs();
    state_.objects[Key(ObjectKind::kResults)] = "not json";
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_FALSE(result.ok());
    EXPECT_EQ(result.error().code, ErrorCode::kInvalidJson);
    EXPECT_EQ(state_.objects.count(Key(ObjectKind::kResults)), 1u);
}

TEST_F(IbmDaccBackendOfflineTest, GetResultCleanupFailureStillReturnsResult) {
    PublishOutputs();
    state_.failing.insert("delete " + Key(ObjectKind::kInput));
    state_.failing.insert("delete_job " + kJobId);
    auto result = Make()->GetResult(ctx_, kJobId);
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(*result, R"({"results":[1,2]})");
}

// ---- Cancel / Delete ----

TEST_F(IbmDaccBackendOfflineTest, CancelDeletesJob) {
    ASSERT_TRUE(Make()->Cancel(ctx_, kJobId).ok());
    EXPECT_EQ(state_.calls, (std::vector<std::string>{
        "connect", "connect_storage", "cancel_job " + kJobId, "delete_job " + kJobId,
        "delete " + Key(ObjectKind::kInput), "delete " + Key(ObjectKind::kResults),
        "delete " + Key(ObjectKind::kLogs)}));
}

TEST_F(IbmDaccBackendOfflineTest, CancelFailureKeepsJob) {
    state_.failing.insert("cancel_job " + kJobId);
    auto cancelled = Make()->Cancel(ctx_, kJobId);
    ASSERT_FALSE(cancelled.ok());
    EXPECT_EQ(cancelled.error().stage, "cancel");
    EXPECT_EQ(state_.calls.back(), "cancel_job " + kJobId);
}

TEST_F(IbmDaccBackendOfflineTest, DeleteAttemptsEveryRemoval) {
    state_.failing.insert("delete " + Key(ObjectKind::kInput));
    auto deleted = Make()->Delete(ctx_, kJobId);
    ASSERT_FALSE(deleted.ok());
    EXPECT_EQ(deleted.error().stage, "delete");
    EXPECT_NE(deleted.error().message.find("delete " + Key(ObjectKind::kInput)), std::string::npos);
    EXPECT_EQ(state_.calls, (std::vector<std::string>{
        "connect", "connect_storage", "delete_job " + kJobId,
        "delete " + Key(ObjectKind::kInput), "delete " + Key(ObjectKind::kResults),
        "delete " + Key(ObjectKind::kLogs)}));
}

TEST_F(IbmDaccBackendOfflineTest, test_negative_DeleteJobFailureKeepsObjects) {
    PublishOutputs();
    state_.objects[Key(ObjectKind::kInput)] = "{}";
    state_.failing.insert("delete_job " + kJobId);
    auto deleted = Make()->Delete(ctx_, kJobId);
    ASSERT_FALSE(deleted.ok());
    EXPECT_EQ(deleted.error().stage, "delete");
    EXPECT_EQ(deleted.error().qcJobId, kJobId);
    EXPECT_EQ(state_.objects.size(), 3u);
    EXPECT_EQ(state_.calls, (std::vector<std::string>{"connect", "connect_storage", "delete_job " + kJobId}));
}

TEST_F(IbmDaccBackendOfflineTest, DeleteMissingJobId) {
    auto deleted = Make()->Delete(ctx_, "");
    ASSERT_FALSE(deleted.ok());
    EXPECT_EQ(deleted.error().code, ErrorCode::kInvalidArgs);
    EXPECT_TRUE(state_.calls.empty());
}

// ---- GetBackendInfo ----

TEST_F(IbmDaccBackendOfflineTest, GetBackendInfoConfiguration) {
    Settings settings = TestSettings();
    settings.backendName = "my_backend";
    auto info = Make(settings)->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration);
    ASSERT_TRUE(info.ok()) << rexapis::ToString(info.error());
    EXPECT_EQ(*info, R"({"backend_name":"test"})");
    EXPECT_EQ(state_.calls, (std::vector<std::string>{"connect", "get_backend_configuration my_backend"}));
}

TEST_F(IbmDaccBackendOfflineTest, GetBackendInfoProperties) {
    Settings settings = TestSettings();
    settings.backendName = "my_backend";
    auto info = Make(settings)->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kProperties);
    ASSERT_TRUE(info.ok()) << rexapis::ToString(info.error());
    EXPECT_EQ(*info, R"({"backend_name":"test"})");
    EXPECT_EQ(state_.calls, (std::vector<std::string>{"connect", "get_backend_properties my_backend"}));
}

TEST_F(IbmDaccBackendOfflineTest, GetBackendInfoNeedsNoStorageSetting) {
    Settings settings = TestSettings();
    settings.storage = StorageOptions{};
    EXPECT_TRUE(Make(settings)->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration).ok());
}

TEST_F(IbmDaccBackendOfflineTest, GetBackendInfoMissingBackendNameMakesNoCall) {
    Settings settings = TestSettings();
    settings.backendName = "";
    auto info = Make(settings)->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration);
    ASSERT_FALSE(info.ok());
    EXPECT_EQ(info.error().code, ErrorCode::kInvalidArgs);
    EXPECT_EQ(info.error().stage, "backend_info");
    EXPECT_TRUE(state_.calls.empty());
}

TEST_F(IbmDaccBackendOfflineTest, GetBackendInfoErrors) {
    state_.failing.insert("connect");
    auto info = Make()->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration);
    EXPECT_EQ(info.error().code, ErrorCode::kTransport);
    EXPECT_EQ(info.error().stage, "backend_info");
    state_.failing.clear();

    state_.failing.insert("get_backend_properties ibm_backend");
    info = Make()->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kProperties);
    EXPECT_EQ(info.error().code, ErrorCode::kTransport);
    EXPECT_EQ(info.error().stage, "backend_info");
    state_.failing.clear();

    state_.backendInfo = "not json";
    info = Make()->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration);
    EXPECT_EQ(info.error().code, ErrorCode::kInvalidJson);
    EXPECT_EQ(info.error().stage, "backend_info");
}

}  // namespace
