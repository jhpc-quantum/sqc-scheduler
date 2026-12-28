#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "backends/slurm/slurm_job.hpp"

namespace {

using rexapis::ErrorCode;
using rexapis::slurm::BuildJobEnv;
using rexapis::slurm::InputObjectName;
using rexapis::slurm::ObjectStorageSettings;
using rexapis::slurm::ParsedJobJson;
using rexapis::slurm::ParseJobJson;
using rexapis::slurm::ResourceRequest;
using rexapis::slurm::SystemSettings;

// A system accepting all four resource keys, with qcx and qasm defaults
SystemSettings FourKeySystem() {
    SystemSettings sysSettings;
    sysSettings.name = "roquo";
    sysSettings.resourceKeys = {"nodes", "gres", "ntasks-per-node", "cpus-per-task"};
    sysSettings.formats = {{"qcx", ResourceRequest{1, 1, 1, 36}},
                           {"qasm", ResourceRequest{1, 4, 4, 36}}};
    return sysSettings;
}

// Builds a job JSON with the given program format and source and an optional extra part
std::string JobJson(const std::string& format, const std::string& extra = "") {
    return R"({"version":1,"program":{"format":")" + format + R"(","source":"QUBITS 4"})" + extra + "}";
}

// Asserts kInvalidArgs of the submit stage whose message contains the text
void ExpectInvalid(const SystemSettings& sysSettings, const std::string& json, const std::string& text) {
    auto r = ParseJobJson(sysSettings, json);
    ASSERT_FALSE(r.ok()) << json;
    EXPECT_EQ(ErrorCode::kInvalidArgs, r.error().code) << json;
    EXPECT_EQ("submit", r.error().stage) << json;
    EXPECT_NE(std::string::npos, r.error().message.find(text)) << r.error().message;
}

TEST(SlurmJobTest, ParseDefaultsOnly) {
    auto r = ParseJobJson(FourKeySystem(), JobJson("qasm"));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ("qasm", r->format);
    EXPECT_EQ("QUBITS 4", r->source);
    EXPECT_EQ(1u, r->resourceReq.nodes);
    EXPECT_EQ(4u, r->resourceReq.gres);
    EXPECT_EQ(4u, r->resourceReq.tasksPerNode);
    EXPECT_EQ(36u, r->resourceReq.cpusPerTask);
}

TEST(SlurmJobTest, ParseOverridesSomeResources) {
    auto r = ParseJobJson(FourKeySystem(), JobJson("qcx", R"(,"resources":{"roquo":{"gres":2,"ntasks-per-node":2}})"));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ(1u, r->resourceReq.nodes);
    EXPECT_EQ(2u, r->resourceReq.gres);
    EXPECT_EQ(2u, r->resourceReq.tasksPerNode);
    EXPECT_EQ(36u, r->resourceReq.cpusPerTask);
}

TEST(SlurmJobTest, ParseOverridesAllResources) {
    auto r = ParseJobJson(FourKeySystem(), JobJson("qcx",
        R"(,"resources":{"roquo":{"nodes":2,"gres":4,"ntasks-per-node":4,"cpus-per-task":4294967295}})"));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ(2u, r->resourceReq.nodes);
    EXPECT_EQ(4u, r->resourceReq.gres);
    EXPECT_EQ(4u, r->resourceReq.tasksPerNode);
    EXPECT_EQ(4294967295u, r->resourceReq.cpusPerTask);
}

TEST(SlurmJobTest, ParseRccsCloudDefaults) {
    auto r = ParseJobJson(rexapis::slurm::RccsCloudSettings(), JobJson("qasm"));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ("qasm", r->format);
    EXPECT_FALSE(r->resourceReq.nodes);
    EXPECT_FALSE(r->resourceReq.gres);
    EXPECT_FALSE(r->resourceReq.tasksPerNode);
    EXPECT_FALSE(r->resourceReq.cpusPerTask);
}

TEST(SlurmJobTest, ParseIgnoresUnknownTopLevelKeysAndOtherSystems) {
    auto r = ParseJobJson(FourKeySystem(),
        JobJson("qasm", R"(,"comment":"x","resources":{"rccs_cloud":"not an object","other":{"mem":1}})"));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ(4u, r->resourceReq.gres);
}

TEST(SlurmJobTest, ParseSourceAtLimit) {
    const std::string source(rexapis::slurm::kMaxSourceBytes, 'a');
    auto r = ParseJobJson(FourKeySystem(), R"({"version":1,"program":{"format":"qasm","source":")" + source + R"("}})");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    EXPECT_EQ(source.size(), r->source.size());
}

TEST(SlurmJobTest, test_negative_ParseInvalidJson) {
    ExpectInvalid(FourKeySystem(), "{", "Invalid job JSON");
    ExpectInvalid(FourKeySystem(), "[]", "Invalid job JSON");
}

TEST(SlurmJobTest, test_negative_ParseVersion) {
    ExpectInvalid(FourKeySystem(), R"({"program":{"format":"qasm","source":"s"}})", "version must be 1");
    ExpectInvalid(FourKeySystem(), R"({"version":2,"program":{"format":"qasm","source":"s"}})", "version must be 1");
    ExpectInvalid(FourKeySystem(), R"({"version":"1","program":{"format":"qasm","source":"s"}})", "version must be 1");
}

TEST(SlurmJobTest, test_negative_ParseProgram) {
    ExpectInvalid(FourKeySystem(), R"({"version":1})", "program must be an object");
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":"s"})", "program must be an object");
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"source":"s"}})", "program.format must be a string");
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"format":1,"source":"s"}})",
                  "program.format must be a string");
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"format":"qasm"}})", "program.source must be a string");
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"format":"qasm","source":1}})",
                  "program.source must be a string");
}

TEST(SlurmJobTest, test_negative_ParseUnsupportedFormat) {
    ExpectInvalid(FourKeySystem(), JobJson("qir"), "program.format must be one of: qcx, qasm");
    ExpectInvalid(rexapis::slurm::RccsCloudSettings(), JobJson("qcx"), "program.format must be one of: qasm");
}

TEST(SlurmJobTest, test_negative_ParseResourcesNotObject) {
    ExpectInvalid(FourKeySystem(), JobJson("qasm", R"(,"resources":1)"), "resources must be an object");
    ExpectInvalid(FourKeySystem(), JobJson("qasm", R"(,"resources":{"roquo":[]})"),
                  "resources.roquo must be an object");
}

TEST(SlurmJobTest, test_negative_ParseUnknownKey) {
    ExpectInvalid(FourKeySystem(), JobJson("qasm", R"(,"resources":{"roquo":{"mem":1}})"),
                  "resources.roquo accepts only: nodes, gres, ntasks-per-node, cpus-per-task");
    // R-CCS Cloud accepts no resource keys
    ExpectInvalid(rexapis::slurm::RccsCloudSettings(), JobJson("qasm", R"(,"resources":{"rccs_cloud":{"nodes":1}})"),
                  "resources.rccs_cloud accepts no keys");
}

TEST(SlurmJobTest, test_negative_ParseErrorsOmitUserValues) {
    // A user string with a newline and a long tail must not reach the message
    const std::string userValue = R"(x\nINJECTED)" + std::string(1000, 'y');  // "\n" is a JSON escape

    auto format = ParseJobJson(FourKeySystem(), JobJson(userValue));
    ASSERT_FALSE(format.ok());
    ASSERT_EQ("program.format must be one of: qcx, qasm", format.error().message);

    auto key = ParseJobJson(FourKeySystem(), JobJson("qasm", R"(,"resources":{"roquo":{")" + userValue + R"(":1}})"));
    ASSERT_FALSE(key.ok());
    ASSERT_EQ("resources.roquo accepts only: nodes, gres, ntasks-per-node, cpus-per-task", key.error().message);
}

TEST(SlurmJobTest, test_negative_ParseResourceValue) {
    for (const char* value : {"0", "-1", "\"1\"", "1.5", "4294967296", "true"}) {
        ExpectInvalid(FourKeySystem(), JobJson("qasm", std::string(R"(,"resources":{"roquo":{"gres":)") + value + "}}"),
                      "resources.roquo.gres must be a positive integer");
    }
}

TEST(SlurmJobTest, test_negative_ParseSourceTooLarge) {
    const std::string source(rexapis::slurm::kMaxSourceBytes + 1, 'a');
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"format":"qasm","source":")" + source + R"("}})",
                  "program.source exceeds 65536 bytes");
}

TEST(SlurmJobTest, test_negative_ParseSourceWithNul) {
    ExpectInvalid(FourKeySystem(), R"({"version":1,"program":{"format":"qasm","source":"a\u0000b"}})",
                  "program.source contains NUL");
}

TEST(SlurmJobTest, BuildJobEnvWithoutObjectStorage) {
    SystemSettings sysSettings;  // storage is std::nullopt
    ParsedJobJson parsedJob{"qasm", "it's $(rm -rf /)\n\"x\"", ResourceRequest{}};

    std::vector<std::string> env = BuildJobEnv(sysSettings, parsedJob, 1024);

    ASSERT_EQ((std::vector<std::string>{"SQC_FORMAT=qasm", "SQC_SHOTS=1024",
                                        "SQC_SOURCE=it's $(rm -rf /)\n\"x\""}),
              env);
}

TEST(SlurmJobTest, BuildJobEnvWithObjectStorage) {
    SystemSettings sysSettings;
    sysSettings.storage = ObjectStorageSettings{{"s3.example.com:9000", true, "us-east-1", "AK", "SK"}, "results"};
    ParsedJobJson parsedJob{"qcx", "Q", ResourceRequest{}};

    std::vector<std::string> env = BuildJobEnv(sysSettings, parsedJob, 5);

    ASSERT_EQ((std::vector<std::string>{"SQC_FORMAT=qcx", "SQC_SHOTS=5", "SQC_SOURCE=Q",
                                        "SQC_OBJECT_STORAGE_ENDPOINT=https://s3.example.com:9000",
                                        "SQC_OBJECT_STORAGE_REGION=us-east-1", "SQC_OBJECT_STORAGE_BUCKET=results",
                                        "SQC_OBJECT_STORAGE_ACCESS_KEY=AK", "SQC_OBJECT_STORAGE_SECRET_KEY=SK"}),
              env);
}

TEST(SlurmJobTest, BuildJobEnvWithInputObject) {
    SystemSettings sysSettings;
    sysSettings.storage = ObjectStorageSettings{{"minio:9000", false, "r", "AK", "SK"}, "results"};
    ParsedJobJson parsedJob{"qasm", "Q", ResourceRequest{}};

    std::vector<std::string> env = BuildJobEnv(sysSettings, parsedJob, 5, std::string("inputs/id.qasm"));

    // The source itself is not sent
    ASSERT_EQ((std::vector<std::string>{"SQC_FORMAT=qasm", "SQC_SHOTS=5", "SQC_INPUT_OBJECT=inputs/id.qasm",
                                        "SQC_OBJECT_STORAGE_ENDPOINT=http://minio:9000",
                                        "SQC_OBJECT_STORAGE_REGION=r", "SQC_OBJECT_STORAGE_BUCKET=results",
                                        "SQC_OBJECT_STORAGE_ACCESS_KEY=AK", "SQC_OBJECT_STORAGE_SECRET_KEY=SK"}),
              env);
}

TEST(SlurmJobTest, BuildJobEnvWithCaCert) {
    SystemSettings sysSettings;
    sysSettings.storage = ObjectStorageSettings{{"minio:9000", true, "r", "AK", "SK"}, "results"};
    ParsedJobJson parsedJob{"qasm", "Q", ResourceRequest{}};
    const std::string caCert = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";

    std::vector<std::string> env = BuildJobEnv(sysSettings, parsedJob, 5, std::nullopt, caCert);

    ASSERT_EQ(9u, env.size());
    ASSERT_EQ("SQC_OBJECT_STORAGE_CA_CERT=" + caCert, env.back());

    // Not given to a job without an object storage
    sysSettings.storage.reset();
    ASSERT_EQ(3u, BuildJobEnv(sysSettings, parsedJob, 5, std::nullopt, caCert).size());
}

TEST(SlurmJobTest, InputObjectName) {
    ASSERT_EQ("inputs/abc.qcx", InputObjectName("abc", "qcx"));
}

TEST(SlurmJobTest, BuildJobEnvSendsEmptyRegion) {
    SystemSettings sysSettings;
    sysSettings.storage = ObjectStorageSettings{{"minio:9000", false, "", "AK", "SK"}, "results"};
    ParsedJobJson parsedJob{"qcx", "Q", ResourceRequest{}};

    std::vector<std::string> env = BuildJobEnv(sysSettings, parsedJob, 5);

    ASSERT_EQ((std::vector<std::string>{"SQC_FORMAT=qcx", "SQC_SHOTS=5", "SQC_SOURCE=Q",
                                        "SQC_OBJECT_STORAGE_ENDPOINT=http://minio:9000",
                                        "SQC_OBJECT_STORAGE_REGION=", "SQC_OBJECT_STORAGE_BUCKET=results",
                                        "SQC_OBJECT_STORAGE_ACCESS_KEY=AK", "SQC_OBJECT_STORAGE_SECRET_KEY=SK"}),
              env);
}

}  // namespace
