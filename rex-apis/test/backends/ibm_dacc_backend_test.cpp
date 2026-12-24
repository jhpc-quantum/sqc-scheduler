#include <chrono>
#include <memory>
#include <string>
#include <thread>

#include "gtest/gtest.h"

#include "backends/ibm_dacc/ibm_dacc_api.hpp"
#include "backends/ibm_dacc/ibm_dacc_backend.hpp"
#include "core/json.hpp"
#include "rexapis.h"

namespace {

using rexapis::OperationContext;
using rexapis::SubmitInput;
using rexapis::ibm_dacc::IbmDaccBackend;

// Quantum System settings; set values before compiling. Tests are skipped while kEndpoint is empty
// Authentication (except the API key), backend and S3 settings come from backends/ibm_dacc/ibm_dacc_config.hpp
const std::string kEndpoint = "";   // e.g. https://host/api
const std::string kToken = "";      // IBM Cloud API key
const std::chrono::seconds kPollingInterval{5};
const int kMaxPollingCount = 120;

const std::string kQProgram = R"(OPENQASM 3.0;
include "stdgates.inc";

bit[2] bits;

// h $0
rz(pi/2) $0;
sx $0;
rz(pi/2) $0;

// cx $0, $1  ==  h $1; cz $0, $1; h $1
rz(pi/2) $1;
sx $1;
rz(pi/2) $1;
cz $0, $1;
rz(pi/2) $1;
sx $1;
rz(pi/2) $1;

bits[0] = measure $0;
bits[1] = measure $1;
)";
const std::uint32_t kShots = 1000;

class IbmDaccBackendTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (kEndpoint.empty()) {
            GTEST_SKIP() << "kEndpoint is not set";
        }
        backend_ = std::make_unique<IbmDaccBackend>(
            kEndpoint, rexapis::ibm_dacc::DefaultQuantumSystemFactory(),
            rexapis::ibm_dacc::DefaultJobStorageFactory());
    }

    SubmitInput Input() const {
        SubmitInput input;
        input.qprogram = kQProgram;
        input.circuitFmt = REXAPIS_CIRCUIT_FMT_QASM;
        input.shots = kShots;
        input.transpiler = REXAPIS_TRANSPILER_NONE;
        return input;
    }

    std::unique_ptr<IbmDaccBackend> backend_;
    OperationContext ctx_{rexapis::Credentials{kToken}};
};

TEST_F(IbmDaccBackendTest, SubmitWaitAndGetResult) {
    auto id = backend_->Submit(ctx_, Input());
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());

    rexapis::StatusOut status;
    for (int i = 0; i < kMaxPollingCount; ++i) {
        auto polled = backend_->GetStatus(ctx_, *id);
        ASSERT_TRUE(polled.ok()) << rexapis::ToString(polled.error());
        status = *polled;
        if (status.status != rexapis::JobStatus::kRunning) {
            break;
        }
        std::this_thread::sleep_for(kPollingInterval);
    }
    if (status.status != rexapis::JobStatus::kSucceeded) {
        auto cancelled = backend_->Cancel(ctx_, *id);
        FAIL() << "job " << *id << " ended as " << status.qcStatus
               << (cancelled.ok() ? "" : "; cleanup failed: " + rexapis::ToString(cancelled.error()));
    }

    auto result = backend_->GetResult(ctx_, *id);
    ASSERT_TRUE(result.ok()) << rexapis::ToString(result.error());
    EXPECT_FALSE(result->empty());
}

TEST_F(IbmDaccBackendTest, SubmitAndCancel) {
    auto id = backend_->Submit(ctx_, Input());
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());
    auto cancelled = backend_->Cancel(ctx_, *id);
    EXPECT_TRUE(cancelled.ok()) << rexapis::ToString(cancelled.error());
}

TEST_F(IbmDaccBackendTest, GetBackendConfiguration) {
    auto info = backend_->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kConfiguration);
    ASSERT_TRUE(info.ok()) << rexapis::ToString(info.error());
    ASSERT_FALSE(info->empty());
    auto json = rexapis::Json::Parse(*info);
    ASSERT_TRUE(json.ok()) << rexapis::ToString(json.error());
    EXPECT_TRUE(json->IsObject());
    std::cout << "configuration: " << info->size() << " bytes" << std::endl;
}

TEST_F(IbmDaccBackendTest, GetBackendProperties) {
    auto info = backend_->GetBackendInfo(ctx_, rexapis::BackendInfoKind::kProperties);
    ASSERT_TRUE(info.ok()) << rexapis::ToString(info.error());
    ASSERT_FALSE(info->empty());
    auto json = rexapis::Json::Parse(*info);
    ASSERT_TRUE(json.ok()) << rexapis::ToString(json.error());
    EXPECT_TRUE(json->IsObject());
    std::cout << "properties: " << info->size() << " bytes" << std::endl;
}

// Per-API tests; uncomment and set jobId as needed

//TEST_F(IbmDaccBackendTest, Submit) {
//    auto r = backend_->Submit(ctx_, Input());
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(IbmDaccBackendTest, GetStatus) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetStatus(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(IbmDaccBackendTest, GetResult) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetResult(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(IbmDaccBackendTest, Cancel) {
//    const std::string jobId = "";
//
//    auto r = backend_->Cancel(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//}

//TEST_F(IbmDaccBackendTest, Delete) {
//    const std::string jobId = "";
//
//    auto r = backend_->Delete(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//}

}  // namespace
