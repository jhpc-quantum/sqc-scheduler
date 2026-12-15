#include <chrono>
#include <memory>
#include <string>

#include "gtest/gtest.h"

#include "backends/oqtopus/oqtopus_backend.hpp"
#include "core/http.hpp"

namespace {

using rexapis::OperationContext;
using rexapis::SubmitInput;
using rexapis::oqtopus::OqtopusBackend;

// OQTOPUS settings; set values before compiling. Tests are skipped while kBaseUrl is empty
const std::string kBaseUrl = "";    // e.g. https://host/api
const std::string kProxyUrl = "";   // e.g. http://proxy:8080; empty means no proxy
const std::string kToken = "";
const std::chrono::milliseconds kTimeout{30000};

const std::string kQProgram = R"({
  "name": "",
  "description": "",
  "device_id": "qulacs",
  "shots": 1000,
  "job_type": "sampling",
  "job_info": {
    "program": [
      "OPENQASM 3.0; include 'stdgates.inc'; qubit[2] qubits; bit[2] bits; h qubits[0]; cx qubits[0], qubits[1]; bits = measure qubits;"
    ]
  },
  "transpiler_info": {},
  "simulator_info": {},
  "mitigation_info": {}
})";

// Builds a submission input with only qprogram set
SubmitInput Input(const std::string& qprogram) {
    SubmitInput input;
    input.qprogram = qprogram;
    return input;
}

class OqtopusBackendTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (kBaseUrl.empty()) {
            GTEST_SKIP() << "kBaseUrl is not set";
        }
        backend_ = std::make_unique<OqtopusBackend>(
            kBaseUrl, rexapis::http::CreateDefaultClient({kTimeout, kProxyUrl}));
    }

    std::unique_ptr<OqtopusBackend> backend_;
    OperationContext ctx_{rexapis::Credentials{kToken}};
};

TEST_F(OqtopusBackendTest, SubmitAndGetStatus) {
    auto id = backend_->Submit(ctx_, Input(kQProgram));
    ASSERT_TRUE(id.ok()) << rexapis::ToString(id.error());

    auto status = backend_->GetStatus(ctx_, *id);
    ASSERT_TRUE(status.ok()) << rexapis::ToString(status.error());
}

// Per-API tests; uncomment and set jobId as needed

//TEST_F(OqtopusBackendTest, Submit) {
//    auto r = backend_->Submit(ctx_, Input(kQProgram));
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(OqtopusBackendTest, GetStatus) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetStatus(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(OqtopusBackendTest, GetResult) {
//    const std::string jobId = "";
//
//    auto r = backend_->GetResult(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//    ASSERT_FALSE(r->empty());
//}

//TEST_F(OqtopusBackendTest, Cancel) {
//    const std::string jobId = "";
//
//    auto r = backend_->Cancel(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//}

//TEST_F(OqtopusBackendTest, Delete) {
//    const std::string jobId = "";
//
//    auto r = backend_->Delete(ctx_, jobId);
//
//    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
//}

}  // namespace
