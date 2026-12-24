#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"

#include "rexapis.h"

namespace {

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

// Records at or above a level
std::vector<Record> AtLeast(int level) {
    std::vector<Record> out;
    for (const auto& r : g_records) {
        if (r.level >= level) {
            out.push_back(r);
        }
    }
    return out;
}

bool Contains(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

class CapiLogTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_records.clear();
        rexapis_set_log_handler(Capture);
    }
    void TearDown() override {
        rexapis_set_log_handler(nullptr);
        g_records.clear();
    }
};

TEST(CapiJobStatusTest, JobStatusName) {
    ASSERT_STREQ("UNKNOW", rexapis_job_status_name(REXAPIS_JOB_STATUS_UNKNOW));
    ASSERT_STREQ("RUNNING", rexapis_job_status_name(REXAPIS_JOB_STATUS_RUNNING));
    ASSERT_STREQ("SUCCEEDED", rexapis_job_status_name(REXAPIS_JOB_STATUS_SUCCEEDED));
    ASSERT_STREQ("FAILED", rexapis_job_status_name(REXAPIS_JOB_STATUS_FAILED));
    ASSERT_STREQ("CANCELLED", rexapis_job_status_name(REXAPIS_JOB_STATUS_CANCELLED));
}

TEST(CapiJobStatusTest, test_negative_JobStatusNameOutOfRange) {
    ASSERT_STREQ("UNKNOW", rexapis_job_status_name(REXAPIS_JOB_STATUS_NUM));
    ASSERT_STREQ("UNKNOW", rexapis_job_status_name(UINT32_MAX));
}

TEST(CapiOptionsTest, OptionsInitializers) {
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    ASSERT_EQ(static_cast<uint32_t>(REXAPIS_QC_TYPE_UNKNOW), opts.qc_type);
    ASSERT_EQ(nullptr, opts.base_url);
    ASSERT_EQ(nullptr, opts.default_token);
    ASSERT_EQ(0u, opts.timeout_msec);
    ASSERT_EQ(nullptr, opts.slurm_system);

    rexapis_submit_request_t req = REXAPIS_SUBMIT_REQUEST_INIT;
    ASSERT_EQ(nullptr, req.qprogram);
    ASSERT_EQ(static_cast<uint32_t>(REXAPIS_CIRCUIT_FMT_UNKNOW), req.circuit_fmt);
    ASSERT_EQ(0u, req.shots);
    ASSERT_EQ(static_cast<uint32_t>(REXAPIS_TRANSPILER_UNKNOW), req.transpiler);
    ASSERT_EQ(nullptr, req.remark);
    ASSERT_EQ(nullptr, req.account);
}

TEST(CapiErrorTest, DestroyAcceptsNull) {
    rexapis_error_destroy(nullptr);
}

// Client API tests; logs are captured by the fixture
class CapiClientTest : public CapiLogTest {
protected:
    void TearDown() override {
        rexapis_client_destroy(cli_);
        ResetError();
        CapiLogTest::TearDown();
    }

    // Create a client; nothing listens on 127.0.0.1:1 so calls fail at once
    void Create(uint32_t qc_type) {
        rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
        opts.qc_type = qc_type;
        opts.base_url = "http://127.0.0.1:1";
        opts.default_token = "secret-token";
        ASSERT_EQ(REXAPIS_RESULT_OK, rexapis_client_create(&opts, &cli_, &err_));
        ASSERT_NE(nullptr, cli_);
    }

    // Destroy the error details so that err_ can be passed again
    void ResetError() {
        rexapis_error_destroy(err_);
        err_ = nullptr;
    }

    rexapis_client_t* cli_ = nullptr;
    rexapis_error_t* err_ = nullptr;
};

TEST_F(CapiClientTest, CreateAndDestroy) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    // No error details on success
    ASSERT_EQ(nullptr, err_);
    rexapis_client_destroy(nullptr);
}

TEST_F(CapiClientTest, test_negative_CreateInvalidArgs) {
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_client_create(nullptr, &cli_, &err_));
    ASSERT_NE(nullptr, err_);
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, err_->code);
    ASSERT_NE(nullptr, err_->message);
    ResetError();

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_client_create(&opts, nullptr, nullptr));
    ASSERT_EQ(nullptr, cli_);
}

TEST_F(CapiClientTest, test_negative_CreateUnsupportedQcType) {
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = 99;
    opts.base_url = "http://host";

    ASSERT_EQ(REXAPIS_RESULT_UNSUPPORTED, rexapis_client_create(&opts, &cli_, &err_));
    ASSERT_EQ(nullptr, cli_);
    ASSERT_NE(nullptr, err_);
    ASSERT_EQ(REXAPIS_RESULT_UNSUPPORTED, err_->code);
    // Same message as the original implementation
    ASSERT_STREQ("Unsupported QC type: 99", err_->message);

    ASSERT_EQ(2u, g_records.size());
    ASSERT_EQ(REXAPIS_LOG_LEVEL_DEBUG, g_records[0].level);
    ASSERT_EQ("rexapis_client_create", g_records[0].func);
    ASSERT_EQ("rexapis_client_create request: qc_type=99, base_url=http://host, timeout_msec=0, slurm_system=",
              g_records[0].msg);
    ASSERT_EQ(REXAPIS_LOG_LEVEL_ERROR, g_records[1].level);
    ASSERT_EQ("rexapis_client_create failed: result=" + std::to_string(REXAPIS_RESULT_UNSUPPORTED) +
              ", qc_type=99: Unsupported QC type: 99", g_records[1].msg);
}

TEST_F(CapiClientTest, CreateSlurmWithKnownSystem) {
    for (const char* name : {"rccs_cloud", "roquo"}) {
        rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
        opts.qc_type = REXAPIS_QC_TYPE_SLURM_REST;
        opts.slurm_system = name;

        ASSERT_EQ(REXAPIS_RESULT_OK, rexapis_client_create(&opts, &cli_, &err_)) << name;
        ASSERT_NE(nullptr, cli_);
        rexapis_client_destroy(cli_);
        cli_ = nullptr;
    }
}

TEST_F(CapiClientTest, test_negative_CreateSlurmWithUnknownSystem) {
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = REXAPIS_QC_TYPE_SLURM_REST;
    opts.slurm_system = "unknown";

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_client_create(&opts, &cli_, &err_));
    ASSERT_EQ(nullptr, cli_);
    ASSERT_NE(nullptr, err_);
    ASSERT_STREQ("Unknown Slurm system: unknown", err_->message);
}

TEST_F(CapiClientTest, test_negative_CreateSlurmWithoutSystem) {
    for (const char* name : {static_cast<const char*>(nullptr), ""}) {
        rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
        opts.qc_type = REXAPIS_QC_TYPE_SLURM_REST;
        opts.slurm_system = name;

        ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_client_create(&opts, &cli_, &err_)) << (name ? name : "NULL");
        ASSERT_EQ(nullptr, cli_);
        ASSERT_STREQ("Slurm system is required", err_->message);
        ResetError();
    }
}

TEST_F(CapiClientTest, CreateIgnoresSlurmSystemForOtherQcTypes) {
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;
    opts.slurm_system = "unknown";

    ASSERT_EQ(REXAPIS_RESULT_OK, rexapis_client_create(&opts, &cli_, &err_));
    ASSERT_NE(nullptr, cli_);
}

TEST_F(CapiClientTest, TransportErrorSetsErrorDetails) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    uint32_t status = REXAPIS_JOB_STATUS_NUM;
    char* qc_status = nullptr;

    int rc = rexapis_get_job_status(cli_, nullptr, "x", &status, &qc_status, &err_);

    ASSERT_EQ(REXAPIS_RESULT_RUNTIME_ERROR, rc);
    ASSERT_NE(nullptr, err_);
    ASSERT_EQ(REXAPIS_RESULT_RUNTIME_ERROR, err_->code);
    ASSERT_EQ(0, err_->http_status);
    ASSERT_EQ(nullptr, err_->qc_job_id);
    ASSERT_TRUE(Contains(err_->message, "Failed to GetJobStatus: HTTP request failed")) << err_->message;
    // URL goes to the log only
    ASSERT_FALSE(Contains(err_->message, "http://127.0.0.1:1")) << err_->message;
    // Outputs are left untouched on failure
    ASSERT_EQ(static_cast<uint32_t>(REXAPIS_JOB_STATUS_NUM), status);
    ASSERT_EQ(nullptr, qc_status);

    // g_records[0] is the request of rexapis_client_create; get_job_status logs its request at debug level
    ASSERT_EQ(REXAPIS_LOG_LEVEL_DEBUG, g_records[1].level);
    ASSERT_EQ("rexapis_get_job_status request: qc_type=7, qc_job_id=x", g_records[1].msg);
    auto errors = AtLeast(REXAPIS_LOG_LEVEL_ERROR);
    ASSERT_EQ(1u, errors.size());
    ASSERT_EQ(0u, errors[0].msg.rfind("rexapis_get_job_status failed: ", 0)) << errors[0].msg;
    ASSERT_TRUE(Contains(errors[0].msg, "qc_job_id=x")) << errors[0].msg;
    ASSERT_TRUE(Contains(errors[0].msg, "request=GET http://127.0.0.1:1/jobs/x/status")) << errors[0].msg;
    for (const auto& r : g_records) {
        ASSERT_FALSE(Contains(r.msg, "secret-token")) << r.msg;
    }
}

TEST_F(CapiClientTest, FailureWithoutErrorDetails) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);

    ASSERT_EQ(REXAPIS_RESULT_RUNTIME_ERROR, rexapis_cancel_job(cli_, "user-token", "x", nullptr));
    ASSERT_EQ(1u, AtLeast(REXAPIS_LOG_LEVEL_ERROR).size());
}

TEST_F(CapiClientTest, test_negative_ErrorInUseIsNotOverwritten) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    uint32_t status = 0;
    ASSERT_EQ(REXAPIS_RESULT_RUNTIME_ERROR, rexapis_get_job_status(cli_, nullptr, "x", &status, nullptr, &err_));
    rexapis_error_t* first = err_;

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_cancel_job(cli_, nullptr, "x", &err_));

    ASSERT_EQ(first, err_);
    ASSERT_EQ(REXAPIS_RESULT_RUNTIME_ERROR, err_->code);
}

TEST_F(CapiClientTest, test_negative_NullArguments) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    rexapis_submit_request_t req = REXAPIS_SUBMIT_REQUEST_INIT;
    char* out = nullptr;
    uint32_t status = 0;

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_submit_job(cli_, nullptr, &req, &out, nullptr));   // qprogram
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_submit_job(nullptr, nullptr, &req, &out, nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_get_job_status(cli_, nullptr, nullptr, &status, nullptr, nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_get_job_status(cli_, nullptr, "x", nullptr, nullptr, nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_get_job_result(cli_, nullptr, "x", nullptr, nullptr, nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_cancel_job(cli_, nullptr, nullptr, nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_delete_job(nullptr, nullptr, "x", nullptr));
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS,
              rexapis_get_backend_info(cli_, nullptr, REXAPIS_BACKEND_INFO_CONFIGURATION, nullptr, nullptr, &err_));
    ASSERT_EQ(nullptr, out);
    ASSERT_NE(nullptr, err_);
    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, err_->code);
}

TEST_F(CapiClientTest, GetBackendInfoUnsupportedBackend) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    char* info = nullptr;

    ASSERT_EQ(REXAPIS_RESULT_UNSUPPORTED,
              rexapis_get_backend_info(cli_, nullptr, REXAPIS_BACKEND_INFO_PROPERTIES, &info, nullptr, &err_));
    ASSERT_EQ(nullptr, info);
    ASSERT_NE(nullptr, err_);
    ASSERT_STREQ("Failed to GetBackendInfo: operation is not supported", err_->message);
    ASSERT_EQ("rexapis_get_backend_info request: qc_type=7, kind=1", g_records[1].msg);
}

TEST_F(CapiClientTest, test_negative_GetBackendInfoInvalidKind) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    char* info = nullptr;

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_get_backend_info(cli_, nullptr, 99, &info, nullptr, &err_));
    ASSERT_EQ(nullptr, info);
    ASSERT_NE(nullptr, err_);
    ASSERT_STREQ("Failed to GetBackendInfo: Invalid backend info kind: 99", err_->message);
}

TEST_F(CapiClientTest, test_negative_InvalidQProgramUsesOperationName) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    rexapis_submit_request_t req = REXAPIS_SUBMIT_REQUEST_INIT;
    req.qprogram = "not json";
    req.shots = 10;
    char* out = nullptr;

    ASSERT_EQ(REXAPIS_RESULT_INVALID_ARGS, rexapis_submit_job(cli_, nullptr, &req, &out, &err_));
    ASSERT_EQ(nullptr, out);
    ASSERT_NE(nullptr, err_);
    ASSERT_TRUE(Contains(err_->message, "Failed to SubmitJob: qprogram: ")) << err_->message;

    auto errors = AtLeast(REXAPIS_LOG_LEVEL_ERROR);
    ASSERT_EQ(1u, errors.size());
    ASSERT_TRUE(Contains(errors[0].msg, err_->message)) << errors[0].msg;
    // Tokens and programs must never be logged
    for (const auto& r : g_records) {
        ASSERT_FALSE(Contains(r.msg, "secret-token")) << r.msg;
        ASSERT_FALSE(Contains(r.msg, "not json")) << r.msg;
    }
}

// Each log names its API function
TEST_F(CapiClientTest, LogsNameApiFunction) {
    Create(REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN);
    rexapis_submit_request_t req = REXAPIS_SUBMIT_REQUEST_INIT;
    req.qprogram = "not json";
    char* out = nullptr;
    g_records.clear();

    rexapis_submit_job(cli_, nullptr, &req, &out, nullptr);
    rexapis_cancel_job(cli_, nullptr, "x", nullptr);

    // Skip the debug logs of the core layer
    std::vector<Record> api;
    for (const auto& r : g_records) {
        if (Contains(r.file, "rexapis.cpp")) {
            api.push_back(r);
        }
    }
    ASSERT_EQ(4u, api.size());
    // Requests are logged in the API function
    ASSERT_EQ("rexapis_submit_job", api[0].func);
    ASSERT_EQ("rexapis_cancel_job", api[2].func);
    ASSERT_EQ(REXAPIS_LOG_LEVEL_INFO, api[2].level);
    // Errors are logged by a helper; the message names the API function
    ASSERT_EQ(0u, api[1].msg.rfind("rexapis_submit_job failed: ", 0)) << api[1].msg;
    ASSERT_EQ(0u, api[3].msg.rfind("rexapis_cancel_job failed: ", 0)) << api[3].msg;
}

void Discard(int, const char*, int, const char*, const char*) {}

// One client is shared by many threads; the log handler must not race
TEST(CapiClientConcurrencyTest, SharedClientFromThreads) {
    rexapis_set_log_handler(Discard);
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;
    opts.base_url = "http://127.0.0.1:1";
    rexapis_client_t* cli = nullptr;
    ASSERT_EQ(REXAPIS_RESULT_OK, rexapis_client_create(&opts, &cli, nullptr));

    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < 10; ++j) {
                rexapis_error_t* err = nullptr;
                uint32_t status = 0;
                if (rexapis_get_job_status(cli, nullptr, "x", &status, nullptr, &err) == REXAPIS_RESULT_RUNTIME_ERROR &&
                    err != nullptr && err->code == REXAPIS_RESULT_RUNTIME_ERROR) {
                    failures++;
                }
                rexapis_error_destroy(err);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    rexapis_client_destroy(cli);
    rexapis_set_log_handler(nullptr);
    ASSERT_EQ(80, failures.load());
}

// Loopback HTTP server that answers every connection with a fixed JSON body
class LoopbackServer {
public:
    explicit LoopbackServer(std::string body) : body_(std::move(body)) {
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        ::bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        ::listen(fd_, 128);
        socklen_t len = sizeof(addr);
        ::getsockname(fd_, reinterpret_cast<sockaddr*>(&addr), &len);
        port_ = ntohs(addr.sin_port);
        thread_ = std::thread([this] { Serve(); });
    }

    ~LoopbackServer() {
        // Unblock accept() and wait for all connections
        ::shutdown(fd_, SHUT_RDWR);
        thread_.join();
        for (auto& t : conns_) {
            t.join();
        }
        ::close(fd_);
    }

    std::string BaseUrl() const {
        return "http://127.0.0.1:" + std::to_string(port_);
    }

private:
    void Serve() {
        while (true) {
            int conn = ::accept(fd_, nullptr, nullptr);
            if (conn < 0) {
                return;
            }
            conns_.emplace_back([this, conn] { Answer(conn); });
        }
    }

    // Read one request (head and Content-Length body), then send the fixed response
    void Answer(int conn) {
        std::string data;
        char buf[4096];
        std::size_t need = std::string::npos;
        while (need == std::string::npos || data.size() < need) {
            ssize_t n = ::recv(conn, buf, sizeof(buf), 0);
            if (n <= 0) {
                break;
            }
            data.append(buf, static_cast<std::size_t>(n));
            auto end = data.find("\r\n\r\n");
            if (need == std::string::npos && end != std::string::npos) {
                std::size_t length = 0;
                auto pos = data.find("Content-Length: ");
                if (pos != std::string::npos && pos < end) {
                    length = std::stoul(data.substr(pos + 16));
                }
                need = end + 4 + length;
            }
        }
        std::string response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\n"
                               "Content-Length: " + std::to_string(body_.size()) + "\r\n\r\n" + body_;
        ::send(conn, response.data(), response.size(), 0);
        ::close(conn);
    }

    std::string body_;
    int fd_ = -1;
    int port_ = 0;
    std::thread thread_;
    // Only touched by thread_ until it is joined
    std::vector<std::thread> conns_;
};

// One client is shared by many threads; every request succeeds
TEST(CapiClientConcurrencyTest, SharedClientFromThreadsSucceeds) {
    LoopbackServer server(R"({"job_id": "job-1", "status": "running"})");
    rexapis_set_log_handler(Discard);
    rexapis_client_options_t opts = REXAPIS_CLIENT_OPTIONS_INIT;
    opts.qc_type = REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN;
    std::string baseUrl = server.BaseUrl();
    opts.base_url = baseUrl.c_str();
    opts.default_token = "token";
    rexapis_client_t* cli = nullptr;
    ASSERT_EQ(REXAPIS_RESULT_OK, rexapis_client_create(&opts, &cli, nullptr));

    std::atomic<int> successes{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < 25; ++j) {
                rexapis_error_t* err = nullptr;
                uint32_t status = 0;
                char* qcStatus = nullptr;
                if (rexapis_get_job_status(cli, nullptr, "job-1", &status, &qcStatus, &err) == REXAPIS_RESULT_OK &&
                    status == REXAPIS_JOB_STATUS_RUNNING && qcStatus != nullptr &&
                    std::string(qcStatus) == "running") {
                    successes++;
                }
                free(qcStatus);
                rexapis_error_destroy(err);

                err = nullptr;
                if (rexapis_cancel_job(cli, nullptr, "job-1", &err) == REXAPIS_RESULT_OK) {
                    successes++;
                }
                rexapis_error_destroy(err);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    rexapis_client_destroy(cli);
    rexapis_set_log_handler(nullptr);
    ASSERT_EQ(400, successes.load());
}

}  // namespace
