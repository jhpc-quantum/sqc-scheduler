#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

#include "gtest/gtest.h"

#include "backends/slurm/slurm_backend.hpp"
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/object_store.hpp"
#include "rexapis.h"

namespace {

using rexapis::Json;
using rexapis::OperationContext;
using rexapis::SubmitInput;
using rexapis::slurm::SystemSettings;
using rexapis::slurm::SlurmBackend;

// Slurm settings; set values before compiling. Tests are skipped while kBaseUrl is empty
// MinIO and job settings come from backends/slurm/slurm_config.hpp
const std::string kBaseUrl = "";    // e.g. http://host:6820/slurm/v0.0.41
const std::string kProxyUrl = "";   // e.g. http://proxy:8080; empty means no proxy
const std::string kToken = "";
const std::chrono::milliseconds kTimeout{30000};

const std::string kQProgram = R"(OPENQASM 2.0;
include "qelib1.inc";
qreg q[2];
creg c[2];
h q[0];
cx q[0],q[1];
measure q -> c;
)";
const std::uint32_t kShots = 1000;

// Builds a JSON submission input for a qasm source and shots
SubmitInput Input(const std::string& source, std::uint32_t shots) {
    Json program = Json::Object();
    program.Set("format", "qasm");
    program.Set("source", source);
    Json job = Json::Object();
    job.Set("version", std::int64_t{1});
    job.Set("program", std::move(program));

    SubmitInput input;
    input.qprogram = job.Dump();
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_JSON;
    input.shots = shots;
    return input;
}

class SlurmBackendTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (kBaseUrl.empty()) {
            GTEST_SKIP() << "kBaseUrl is not set";
        }
        SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();
        backend_ = std::make_unique<SlurmBackend>(
            kBaseUrl, rexapis::http::CreateDefaultClient({kTimeout, kProxyUrl}),
            sysSettings.storage ? rexapis::object_store::CreateDefaultStore(sysSettings.storage->connection) : nullptr,
            sysSettings);
    }

    std::unique_ptr<SlurmBackend> backend_;
    OperationContext ctx_{rexapis::Credentials{kToken}};
};

TEST_F(SlurmBackendTest, SubmitAndGetStatus) {
    auto id = backend_->Submit(ctx_, Input(kQProgram, kShots));
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());

    auto status = backend_->GetStatus(ctx_, *id);
    ASSERT_TRUE(status.ok()) << rexapis::ToString(status.error());
}

// Per-API tests; uncomment and set jobId as needed

//TEST_F(SlurmBackendTest, Submit) {
//    auto r = backend_->Submit(ctx_, Input(kQProgram, kShots));
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(SlurmBackendTest, GetStatus) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetStatus(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(SlurmBackendTest, GetResult) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetResult(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(SlurmBackendTest, Cancel) {
//    const std::string jobId = "";
//
//    auto r = backend_->Cancel(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//}

}  // namespace
