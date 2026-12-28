#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include <unistd.h>

#include "gtest/gtest.h"

#include "backends/slurm/slurm_api.hpp"
#include "backends/slurm/slurm_backend.hpp"
#include "backends/slurm/slurm_job.hpp"
#include "core/fake_http_client.hpp"
#include "core/fake_object_store.hpp"
#include "core/json.hpp"
#include "rexapis.h"

namespace {

using rexapis::ErrorCode;
using rexapis::JobStatus;
using rexapis::OperationContext;
using rexapis::Json;
using rexapis::SubmitInput;
using rexapis::http::Method;
using rexapis::http::Request;
using rexapis::slurm::ObjectStorageSettings;
using rexapis::slurm::SystemSettings;
using rexapis::slurm::SlurmBackend;
using rexapis::test::FakeHttpClient;
using rexapis::test::FakeObjectStore;

const std::string kBaseUrl = "http://slurm:6820/slurm/v0.0.41";
const std::string kToken = "TOKEN";
const std::string kScript = "#!/bin/bash\nrun\n";

// Actual response of POST {base}/job/submit, Slurm 24.05 v0.0.41 (from slurm_json_test.cpp)
const std::string kActualSubmitBody = R"(
{
  "result": {
    "job_id": 333,
    "step_id": "batch",
    "error_code": 0,
    "error": "No error",
    "job_submit_user_msg": ""
  },
  "job_id": 333,
  "step_id": "batch",
  "job_submit_user_msg": "",
  "meta": {
    "plugin": {
      "type": "openapi\/slurmctld",
      "name": "Slurm OpenAPI slurmctld",
      "data_parser": "data_parser\/v0.0.41",
      "accounting_storage": "accounting_storage\/slurmdbd"
    },
    "client": {
      "source": "[hostname]:43210",
      "user": "root",
      "group": "root"
    },
    "command": [
    ],
    "slurm": {
      "version": {
        "major": "24",
        "micro": "3",
        "minor": "05"
      },
      "release": "24.05.3",
      "cluster": "cluster"
    }
  },
  "errors": [
  ],
  "warnings": [
  ]
}
)";

// Actual response of GET {base}/job/333, Slurm 24.05 v0.0.41 (from slurm_json_test.cpp)
const std::string kActualStatusBody = R"(
 {
  "jobs": [
    {
      "account": "",
      "accrue_time": {
        "set": true,
        "infinite": false,
        "number": 1746693311
      },
      "admin_comment": "",
      "allocating_node": "localhost",
      "array_job_id": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "array_task_id": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "array_max_tasks": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "array_task_string": "",
      "association_id": 0,
      "batch_features": "",
      "batch_flag": true,
      "batch_host": "hostname1",
      "flags": [
        "USING_DEFAULT_ACCOUNT",
        "USING_DEFAULT_QOS",
        "USING_DEFAULT_WCKEY"
      ],
      "burst_buffer": "",
      "burst_buffer_state": "",
      "cluster": "cluster",
      "cluster_features": "",
      "command": "",
      "comment": "",
      "container": "",
      "container_id": "",
      "contiguous": false,
      "core_spec": 0,
      "thread_spec": 32766,
      "cores_per_socket": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "billable_tres": {
        "set": true,
        "infinite": false,
        "number": 1.0
      },
      "cpus_per_task": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "cpu_frequency_minimum": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "cpu_frequency_maximum": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "cpu_frequency_governor": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "cpus_per_tres": "",
      "cron": "",
      "deadline": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "delay_boot": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "dependency": "",
      "derived_exit_code": {
        "status": [
          "SUCCESS"
        ],
        "return_code": {
          "set": true,
          "infinite": false,
          "number": 0
        },
        "signal": {
          "id": {
            "set": false,
            "infinite": false,
            "number": 0
          },
          "name": ""
        }
      },
      "eligible_time": {
        "set": true,
        "infinite": false,
        "number": 1746693311
      },
      "end_time": {
        "set": true,
        "infinite": false,
        "number": 1746693312
      },
      "excluded_nodes": "",
      "exit_code": {
        "status": [
          "SUCCESS"
        ],
        "return_code": {
          "set": true,
          "infinite": false,
          "number": 0
        },
        "signal": {
          "id": {
            "set": false,
            "infinite": false,
            "number": 0
          },
          "name": ""
        }
      },
      "extra": "",
      "failed_node": "",
      "features": "",
      "federation_origin": "",
      "federation_siblings_active": "",
      "federation_siblings_viable": "",
      "gres_detail": [
      ],
      "group_id": 1000,
      "group_name": "group",
      "het_job_id": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "het_job_id_set": "",
      "het_job_offset": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "job_id": 333,
      "job_resources": {
        "select_type": [
          "CORE"
        ],
        "nodes": {
          "count": 1,
          "select_type": [
            "ONE_ROW"
          ],
          "list": "hostname",
          "whole": false,
          "allocation": [
            {
              "index": 0,
              "name": "hostname",
              "cpus": {
                "count": 1,
                "used": 0
              },
              "memory": {
                "used": 0,
                "allocated": 15737
              },
              "sockets": [
                {
                  "index": 0,
                  "cores": [
                    {
                      "index": 0,
                      "status": [
                        "ALLOCATED"
                      ]
                    }
                  ]
                },
                {
                  "index": 1,
                  "cores": [
                    {
                      "index": 0,
                      "status": [
                        "UNALLOCATED"
                      ]
                    }
                  ]
                },
                {
                  "index": 2,
                  "cores": [
                    {
                      "index": 0,
                      "status": [
                        "UNALLOCATED"
                      ]
                    }
                  ]
                },
                {
                  "index": 3,
                  "cores": [
                    {
                      "index": 0,
                      "status": [
                        "UNALLOCATED"
                      ]
                    }
                  ]
                }
              ]
            }
          ]
        },
        "cpus": 1,
        "threads_per_core": {
          "set": false,
          "infinite": false,
          "number": 0
        }
      },
      "job_size_str": [
      ],
      "job_state": [
        "COMPLETED"
      ],
      "last_sched_evaluation": {
        "set": true,
        "infinite": false,
        "number": 1746693312
      },
      "licenses": "",
      "mail_type": [
      ],
      "mail_user": "qc-rest",
      "max_cpus": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "max_nodes": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "mcs_label": "",
      "memory_per_tres": "",
      "name": "REX REST JOB",
      "network": "",
      "nodes": "node1",
      "nice": 0,
      "tasks_per_core": {
        "set": false,
        "infinite": true,
        "number": 0
      },
      "tasks_per_tres": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "tasks_per_node": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "tasks_per_socket": {
        "set": false,
        "infinite": true,
        "number": 0
      },
      "tasks_per_board": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "cpus": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "node_count": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "tasks": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "partition": "rocky",
      "prefer": "",
      "memory_per_cpu": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "memory_per_node": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "minimum_cpus_per_node": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "minimum_tmp_disk_per_node": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "power": {
        "flags": [
        ]
      },
      "preempt_time": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "preemptable_time": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "pre_sus_time": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "hold": false,
      "priority": {
        "set": true,
        "infinite": false,
        "number": 1
      },
      "profile": [
        "NOT_SET"
      ],
      "qos": "normal",
      "reboot": false,
      "required_nodes": "",
      "minimum_switches": 0,
      "requeue": true,
      "resize_time": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "restart_cnt": 0,
      "resv_name": "",
      "scheduled_nodes": "",
      "selinux_context": "",
      "shared": [
      ],
      "exclusive": [
      ],
      "oversubscribe": true,
      "show_flags": [
        "ALL",
        "DETAIL",
        "LOCAL"
      ],
      "sockets_per_board": 0,
      "sockets_per_node": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "start_time": {
        "set": true,
        "infinite": false,
        "number": 1746693312
      },
      "state_description": "",
      "state_reason": "None",
      "standard_error": "\/home\/user\/test\/results\/myjob-308.stderr",
      "standard_input": "\/dev\/null",
      "standard_output": "\/home\/user\/test\/results\/myjob-308.stdout",
      "submit_time": {
        "set": true,
        "infinite": false,
        "number": 1746693311
      },
      "suspend_time": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "system_comment": "",
      "time_limit": {
        "set": false,
        "infinite": true,
        "number": 0
      },
      "time_minimum": {
        "set": true,
        "infinite": false,
        "number": 0
      },
      "threads_per_core": {
        "set": false,
        "infinite": false,
        "number": 0
      },
      "tres_bind": "",
      "tres_freq": "",
      "tres_per_job": "",
      "tres_per_node": "",
      "tres_per_socket": "",
      "tres_per_task": "",
      "tres_req_str": "cpu=1,mem=15737M,node=1,billing=1",
      "tres_alloc_str": "cpu=1,mem=15737M,node=1,billing=1",
      "user_id": 1000,
      "user_name": "qc-rest",
      "maximum_switch_wait_time": 0,
      "wckey": "",
      "current_working_directory": "\/home\/user\/test"
    }
  ],
  "last_backfill": {
    "set": true,
    "infinite": false,
    "number": 1746670919
  },
  "last_update": {
    "set": true,
    "infinite": false,
    "number": 1746693325
  },
  "meta": {
    "plugin": {
      "type": "openapi\/slurmctld",
      "name": "Slurm OpenAPI slurmctld",
      "data_parser": "data_parser\/v0.0.41",
      "accounting_storage": "accounting_storage\/slurmdbd"
    },
    "client": {
      "source": "[hostname]:9876",
      "user": "root",
      "group": "root"
    },
    "command": [
    ],
    "slurm": {
      "version": {
        "major": "24",
        "micro": "3",
        "minor": "05"
      },
      "release": "24.05.3",
      "cluster": "cluster"
    }
  },
  "errors": [
  ],
  "warnings": [
  ]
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

// Builds a job JSON with a qasm program
std::string JobJson(const std::string& source) {
    Json program = Json::Object();
    program.Set("format", "qasm");
    program.Set("source", source);
    Json job = Json::Object();
    job.Set("version", std::int64_t{1});
    job.Set("program", std::move(program));
    return job.Dump();
}

// Builds a JSON submission input for a qasm source and shots
SubmitInput Input(const std::string& source, std::uint32_t shots) {
    SubmitInput input;
    input.qprogram = JobJson(source);
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_JSON;
    input.shots = shots;
    return input;
}

class SlurmBackendOfflineTest : public ::testing::Test {
protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        workDir_ = std::filesystem::temp_directory_path() /
                   (std::string("rexapis-slurm-") + info->name() + "-" + std::to_string(::getpid()));
        std::filesystem::create_directories(workDir_ / "results");

        sysSettings_.partition = "debug";
        sysSettings_.workingDir = workDir_.string();
        sysSettings_.script = kScript;
        sysSettings_.download = true;
        sysSettings_.storage = ObjectStorageSettings{
            {"minio:9000", false, "us-east-1", "AK", "SK"}, "results-bucket"};
    }

    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(workDir_, ec);
    }

    SlurmBackend Backend() const {
        return SlurmBackend(kBaseUrl, client_, store_, sysSettings_);
    }

    void WriteResult(const std::string& jobId, const std::string& content) const {
        std::ofstream(workDir_ / "results" / ("result-" + jobId + ".json")) << content;
    }

    std::shared_ptr<FakeHttpClient> client_ = std::make_shared<FakeHttpClient>();
    std::shared_ptr<FakeObjectStore> store_ = std::make_shared<FakeObjectStore>();
    SystemSettings sysSettings_ = rexapis::slurm::RccsCloudSettings();
    std::filesystem::path workDir_;
    OperationContext ctx_{rexapis::Credentials{kToken}};
};

TEST_F(SlurmBackendOfflineTest, SubmitSuccess) {
    client_->Push(200, R"({"job_id": 333, "step_id": "batch"})");

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 1000));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("333", *r);
    auto requests = client_->Requests();
    ASSERT_EQ(1u, requests.size());
    ASSERT_EQ(Method::kPost, requests[0].method);
    ASSERT_EQ("http://slurm:6820/slurm/v0.0.41/job/submit", requests[0].url);
    ASSERT_EQ(kToken, HeaderOf(requests[0], "X-SLURM-USER-TOKEN"));
    ASSERT_EQ("", HeaderOf(requests[0], "Authorization"));
    ASSERT_EQ("application/json", HeaderOf(requests[0], "Content-Type"));

    auto body = Json::Parse(requests[0].body);
    ASSERT_TRUE(body.ok());
    auto job = body->Get("job");
    ASSERT_TRUE(job.ok());
    ASSERT_EQ("REX REST JOB", *job->GetString("name"));
    ASSERT_EQ("debug", *job->GetString("partition"));
    ASSERT_EQ(workDir_.string(), *job->GetString("current_working_directory"));
    ASSERT_EQ("results/myjob-%j.stdout", *job->GetString("standard_output"));
    ASSERT_EQ("results/myjob-%j.stderr", *job->GetString("standard_error"));
    auto env = job->Get("environment");
    ASSERT_EQ(10u, env->Size());
    ASSERT_EQ("SQC_FORMAT=qasm", *env->At(2)->AsString());
    ASSERT_EQ("SQC_SHOTS=1000", *env->At(3)->AsString());
    ASSERT_EQ("SQC_SOURCE=OPENQASM 2.0;", *env->At(4)->AsString());
    ASSERT_EQ("SQC_OBJECT_STORAGE_ENDPOINT=http://minio:9000", *env->At(5)->AsString());
    ASSERT_EQ("SQC_OBJECT_STORAGE_REGION=us-east-1", *env->At(6)->AsString());
    ASSERT_EQ("SQC_OBJECT_STORAGE_BUCKET=results-bucket", *env->At(7)->AsString());
    ASSERT_EQ("SQC_OBJECT_STORAGE_ACCESS_KEY=AK", *env->At(8)->AsString());
    ASSERT_EQ("SQC_OBJECT_STORAGE_SECRET_KEY=SK", *env->At(9)->AsString());
    ASSERT_EQ(kScript, *job->GetString("script"));
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitRejectsNonJsonCircuitFmt) {
    SubmitInput input = Input("OPENQASM 2.0;", 1);
    input.qprogram = "OPENQASM 2.0;";
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_QASM;

    auto r = Backend().Submit(ctx_, input);

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[submit] circuit_fmt must be JSON", rexapis::ToString(r.error()));
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitRejectsInvalidJobJson) {
    SubmitInput input = Input("OPENQASM 2.0;", 1);
    input.qprogram = R"({"version": 2, "program": {"format": "qasm", "source": "q"}})";

    auto r = Backend().Submit(ctx_, input);

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[submit] version must be 1", rexapis::ToString(r.error()));
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, SubmitHttpError) {
    client_->Push(500, "slurmctld down");

    auto r = Backend().Submit(ctx_, Input("q", 1));

    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("[submit] HTTP 500", rexapis::ToString(r.error()));
    ASSERT_EQ("slurmctld down", r.error().detail);
}

TEST_F(SlurmBackendOfflineTest, SubmitMissingJobId) {
    client_->Push(200, R"({"errors": []})");

    auto r = Backend().Submit(ctx_, Input("q", 1));

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("submit", r.error().stage);
}

TEST_F(SlurmBackendOfflineTest, GetStatusMatchesIntAndStringJobId) {
    const std::string body = R"({"jobs": [
        {"job_id": 1, "job_state": ["COMPLETED"]},
        {"job_id": "333", "job_state": ["RUNNING"]}]})";
    client_->Push(200, body);
    client_->Push(200, body);

    auto running = Backend().GetStatus(ctx_, "333");
    auto completed = Backend().GetStatus(ctx_, "1");

    ASSERT_TRUE(running.ok()) << rexapis::ToString(running.error());
    ASSERT_EQ(JobStatus::kRunning, running->status);
    ASSERT_EQ("RUNNING", running->qcStatus);
    ASSERT_TRUE(completed.ok()) << rexapis::ToString(completed.error());
    ASSERT_EQ(JobStatus::kSucceeded, completed->status);
    ASSERT_EQ("COMPLETED", completed->qcStatus);
    auto requests = client_->Requests();
    ASSERT_EQ(Method::kGet, requests[0].method);
    ASSERT_EQ("http://slurm:6820/slurm/v0.0.41/job/333", requests[0].url);
    ASSERT_EQ(kToken, HeaderOf(requests[0], "X-SLURM-USER-TOKEN"));
    ASSERT_EQ("", HeaderOf(requests[0], "Authorization"));
}

TEST_F(SlurmBackendOfflineTest, BearerTokenHeader) {
    sysSettings_.tokenHeader = rexapis::slurm::TokenHeader::kBearer;
    client_->Push(200, R"({"job_id": 333})");
    client_->Push(200, R"({"jobs": [{"job_id": 333, "job_state": ["RUNNING"]}]})");
    client_->Push(200, "{}");

    ASSERT_TRUE(Backend().Submit(ctx_, Input("OPENQASM 2.0;", 1000)).ok());
    ASSERT_TRUE(Backend().GetStatus(ctx_, "333").ok());
    ASSERT_TRUE(Backend().Cancel(ctx_, "333").ok());

    // Submit, status and cancel all send only the bearer header
    auto requests = client_->Requests();
    ASSERT_EQ(3u, requests.size());
    for (const auto& request : requests) {
        EXPECT_EQ(std::string("Bearer ") + kToken, HeaderOf(request, "Authorization")) << request.url;
        EXPECT_EQ("", HeaderOf(request, "X-SLURM-USER-TOKEN")) << request.url;
    }
}

TEST(SlurmApiTest, ToJobStatus) {
    using rexapis::slurm::ToJobStatus;
    for (const char* raw : {"PENDING", "RUNNING", "SUSPENDED", "CONFIGURING", "COMPLETING", "REQUEUED", "RESIZING"}) {
        EXPECT_EQ(JobStatus::kRunning, ToJobStatus(raw)) << raw;
    }
    EXPECT_EQ(JobStatus::kSucceeded, ToJobStatus("COMPLETED"));
    for (const char* raw : {"FAILED", "TIMEOUT", "NODE_FAIL", "OUT_OF_MEMORY", "BOOT_FAIL", "DEADLINE", "PREEMPTED"}) {
        EXPECT_EQ(JobStatus::kFailed, ToJobStatus(raw)) << raw;
    }
    EXPECT_EQ(JobStatus::kCancelled, ToJobStatus("CANCELLED"));
}

TEST(SlurmApiTest, test_negative_ToJobStatusUnmapped) {
    using rexapis::slurm::ToJobStatus;
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus(""));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("running"));
    EXPECT_EQ(JobStatus::kUnknown, ToJobStatus("RUNNING_X"));
}

namespace {

/// Optional fields that BuildSubmitBody adds only when set.
constexpr const char* kOptionalJobKeys[] = {"account", "qos", "time_limit", "nodes",
                                            "tres_per_node", "tasks_per_node", "cpus_per_task"};

/// Parse a submission body and return its "job" object.
Json JobOf(const std::string& body) {
    auto root = Json::Parse(body);
    if (!root.ok()) {
        ADD_FAILURE() << "invalid body: " << body;
        return Json::Object();
    }
    auto job = root->Get("job");
    if (!job.ok()) {
        ADD_FAILURE() << "no job: " << body;
        return Json::Object();
    }
    return *job;
}

}  // namespace

TEST(SlurmApiTest, BuildSubmitBodyDefault) {
    using rexapis::slurm::BuildSubmitBody;
    using rexapis::slurm::ResourceRequest;
    SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();
    sysSettings.partition = "debug";
    sysSettings.workingDir = "/work";

    Json job = JobOf(BuildSubmitBody(sysSettings, {}, "#!/bin/bash", ResourceRequest{}));

    ASSERT_EQ("REX REST JOB", *job.GetString("name"));
    ASSERT_EQ("debug", *job.GetString("partition"));
    ASSERT_EQ("/work", *job.GetString("current_working_directory"));
    ASSERT_EQ("results/myjob-%j.stdout", *job.GetString("standard_output"));
    ASSERT_EQ("results/myjob-%j.stderr", *job.GetString("standard_error"));
    ASSERT_EQ(R"(["PATH=/usr/bin:/usr/local/bin","PYTHONPATH=$PYTHONPATH:site-packages/"])",
              job.Get("environment")->Dump());
    ASSERT_EQ("#!/bin/bash", *job.GetString("script"));
    for (const char* key : kOptionalJobKeys) {
        EXPECT_FALSE(job.Get(key).ok()) << key;
    }
}

TEST(SlurmApiTest, BuildSubmitBodyWithSettingsAndResources) {
    using rexapis::slurm::BuildSubmitBody;
    using rexapis::slurm::ResourceRequest;
    SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();
    sysSettings.qos = "normal";
    sysSettings.timeLimitMinutes = 4320;
    ResourceRequest resourceReq;
    resourceReq.nodes = 1;
    resourceReq.gres = 4;
    resourceReq.tasksPerNode = 4;
    resourceReq.cpusPerTask = 36;

    Json job = JobOf(BuildSubmitBody(sysSettings, {}, "s", resourceReq, "proj01"));

    ASSERT_EQ("proj01", *job.GetString("account"));
    ASSERT_EQ("normal", *job.GetString("qos"));
    ASSERT_EQ(R"({"number":4320,"set":true})", job.Get("time_limit")->Dump());
    ASSERT_EQ("1", *job.GetString("nodes"));
    ASSERT_EQ("gres/gpu:4", *job.GetString("tres_per_node"));
    ASSERT_EQ(4, *job.GetInt("tasks_per_node"));
    ASSERT_EQ(36, *job.GetInt("cpus_per_task"));
    ASSERT_EQ(R"(["PATH=/usr/bin:/usr/local/bin","PYTHONPATH=$PYTHONPATH:site-packages/",)"
              R"("SLURM_NTASKS=4","SLURM_NTASKS_PER_NODE=4","SLURM_CPUS_PER_TASK=36"])",
              job.Get("environment")->Dump());
    EXPECT_FALSE(job.Get("required_switches").ok());
}

TEST(SlurmApiTest, BuildSubmitBodyPartialResources) {
    using rexapis::slurm::BuildSubmitBody;
    using rexapis::slurm::ResourceRequest;
    ResourceRequest resourceReq;
    resourceReq.gres = 1;

    Json job = JobOf(BuildSubmitBody(rexapis::slurm::RccsCloudSettings(), {}, "s", resourceReq));

    ASSERT_EQ("gres/gpu:1", *job.GetString("tres_per_node"));
    for (const char* key : {"account", "qos", "time_limit", "nodes", "tasks_per_node", "cpus_per_task"}) {
        EXPECT_FALSE(job.Get(key).ok()) << key;
    }
    // gres alone adds no srun variables
    EXPECT_EQ(std::string::npos, job.Get("environment")->Dump().find("SLURM_"));
}

TEST(SlurmApiTest, BuildSubmitBodyTasksWithoutNodes) {
    using rexapis::slurm::BuildSubmitBody;
    using rexapis::slurm::ResourceRequest;
    SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();
    sysSettings.environment = {"A=1"};
    ResourceRequest resourceReq;
    resourceReq.tasksPerNode = 4;

    Json job = JobOf(BuildSubmitBody(sysSettings, {"B=2"}, "s", resourceReq));

    // SLURM_NTASKS needs the node count, so only SLURM_NTASKS_PER_NODE is added
    ASSERT_EQ(R"(["A=1","SLURM_NTASKS_PER_NODE=4","B=2"])", job.Get("environment")->Dump());
}

TEST(SlurmApiTest, BuildSubmitBodyJobEnv) {
    using rexapis::slurm::BuildSubmitBody;
    using rexapis::slurm::ResourceRequest;
    SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();
    sysSettings.environment = {"A=1"};

    Json job = JobOf(BuildSubmitBody(sysSettings, {"B=2", "C=3"}, "s", ResourceRequest{}));

    ASSERT_EQ(R"(["A=1","B=2","C=3"])", job.Get("environment")->Dump());
    EXPECT_FALSE(job.Get("required_switches").ok());
}

TEST_F(SlurmBackendOfflineTest, GetStatusJobNotFound) {
    client_->Push(200, R"({"jobs": [{"job_id": 1, "job_state": ["COMPLETED"]}]})");

    auto r = Backend().GetStatus(ctx_, "999");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("[status] Job not found: 999", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, GetStatusMissingJobState) {
    client_->Push(200, R"({"jobs": [{"job_id": 333}]})");

    auto r = Backend().GetStatus(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("status", r.error().stage);
}

TEST_F(SlurmBackendOfflineTest, GetResultFromLocalFile) {
    WriteResult("333", R"({ "counts" : { "00" : 500 } })");

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"counts":{"00":500}})", *r);
    ASSERT_TRUE(store_->Requests().empty());
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, GetResultFallsBackToStore) {
    store_->Push(std::string(R"({ "counts" : { "11" : 1 } })"));

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"counts":{"11":1}})", *r);
    auto requests = store_->Requests();
    ASSERT_EQ(1u, requests.size());
    ASSERT_EQ("results-bucket", requests[0].first);
    ASSERT_EQ("results/result-333.json", requests[0].second);
}

TEST_F(SlurmBackendOfflineTest, GetResultStoreError) {
    store_->Push(rexapis::MakeError(ErrorCode::kTransport, "", "object store: NoSuchKey"));

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInternal, r.error().code);
    ASSERT_EQ("[result] Result not found: 333", rexapis::ToString(r.error()));
    ASSERT_EQ("object store: NoSuchKey", r.error().detail);
}

TEST_F(SlurmBackendOfflineTest, GetResultWithoutObjectStorage) {
    sysSettings_.storage.reset();

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInternal, r.error().code);
    ASSERT_EQ("[result] Result not found: 333", rexapis::ToString(r.error()));
    ASSERT_TRUE(store_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, GetResultFromLocalFileWithoutObjectStorage) {
    sysSettings_.storage.reset();
    WriteResult("333", R"({"counts":{"00":1}})");

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"counts":{"00":1}})", *r);
}

TEST_F(SlurmBackendOfflineTest, test_negative_GetResultLocationWithoutObjectStorage) {
    sysSettings_.storage.reset();
    sysSettings_.download = false;

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[result] No object storage for the result location", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, SubmitWithoutObjectStorage) {
    sysSettings_.storage.reset();
    client_->Push(200, R"({"job_id": 333})");

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 1000));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto body = Json::Parse(client_->Requests()[0].body);
    ASSERT_TRUE(body.ok());
    const std::string env = body->Get("job")->Get("environment")->Dump();
    ASSERT_NE(std::string::npos, env.find("SQC_SOURCE="));
    ASSERT_EQ(std::string::npos, env.find("SQC_OBJECT_STORAGE_"));
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitInvalidObjectStorage) {
    sysSettings_.storage->connection.secretKey.clear();

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 1000));

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[submit] Invalid object storage setting value", rexapis::ToString(r.error()));
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, GetResultSkipsLocalFileWhenDisabled) {
    sysSettings_.readLocalResult = false;
    WriteResult("333", R"({"counts":{"00":1}})");
    store_->Push(std::string(R"({"counts":{"11":1}})"));

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"counts":{"11":1}})", *r);
    ASSERT_EQ(1u, store_->Requests().size());
}

TEST_F(SlurmBackendOfflineTest, GetResultInvalidJson) {
    WriteResult("333", "not json");

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("result", r.error().stage);
}

TEST_F(SlurmBackendOfflineTest, GetResultEmptyObjectStorageHost) {
    sysSettings_.storage->connection.host = "";

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[result] Invalid object storage setting value", rexapis::ToString(r.error()));
    ASSERT_TRUE(store_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, GetResultLocationWhenDownloadDisabled) {
    sysSettings_.download = false;
    WriteResult("333", "{}");

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(R"({"storage_location":{"bucket":"results-bucket","object":"results/result-333.json",)"
              R"("region":"us-east-1","url":"http://minio:9000"}})", *r);
    ASSERT_TRUE(store_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, CancelSuccess) {
    client_->Push(200, R"({"errors": []})");

    auto r = Backend().Cancel(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto requests = client_->Requests();
    ASSERT_EQ(Method::kDelete, requests[0].method);
    ASSERT_EQ("http://slurm:6820/slurm/v0.0.41/job/333", requests[0].url);
    ASSERT_EQ(kToken, HeaderOf(requests[0], "X-SLURM-USER-TOKEN"));
    ASSERT_EQ("", HeaderOf(requests[0], "Authorization"));
}

TEST_F(SlurmBackendOfflineTest, CancelHttpError) {
    client_->Push(404, "");

    auto r = Backend().Cancel(ctx_, "333");

    ASSERT_EQ(ErrorCode::kHttp, r.error().code);
    ASSERT_EQ("[cancel] HTTP 404", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, DeleteUnsupported) {
    auto r = Backend().Delete(ctx_, "333");

    ASSERT_EQ(ErrorCode::kUnsupported, r.error().code);
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, SubmitParsesActualResponse) {
    client_->Push(200, kActualSubmitBody);

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 1000));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ("333", *r);
}

TEST_F(SlurmBackendOfflineTest, GetStatusParsesActualResponse) {
    client_->Push(200, kActualStatusBody);

    auto r = Backend().GetStatus(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    ASSERT_EQ(JobStatus::kSucceeded, r->status);
    ASSERT_EQ("COMPLETED", r->qcStatus);
}

TEST_F(SlurmBackendOfflineTest, GetStatusActualResponseJobNotFound) {
    client_->Push(200, kActualStatusBody);

    auto r = Backend().GetStatus(ctx_, "999");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("[status] Job not found: 999", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, GetStatusEmptyJobs) {
    client_->Push(200, R"({"jobs": []})");

    auto r = Backend().GetStatus(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("[status] Job not found: 333", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, GetStatusMissingJobs) {
    client_->Push(200, "{}");

    auto r = Backend().GetStatus(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("status", r.error().stage);
}

TEST_F(SlurmBackendOfflineTest, GetStatusEmptyJobState) {
    client_->Push(200, R"({"jobs": [{"job_id": 333, "job_state": []}]})");

    auto r = Backend().GetStatus(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidJson, r.error().code);
    ASSERT_EQ("status", r.error().stage);
}

TEST_F(SlurmBackendOfflineTest, GetResultEmptyObjectStorageCredentials) {
    const SystemSettings base = sysSettings_;
    for (const char* key : {"accessKey", "secretKey"}) {
        sysSettings_ = base;
        if (std::string(key) == "accessKey") {
            sysSettings_.storage->connection.accessKey = "";
        } else {
            sysSettings_.storage->connection.secretKey = "";
        }

        auto r = Backend().GetResult(ctx_, "333");

        ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code) << key;
        ASSERT_EQ("[result] Invalid object storage setting value", rexapis::ToString(r.error())) << key;
    }
    ASSERT_TRUE(store_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, GetResultNullStore) {
    SlurmBackend backend(kBaseUrl, client_, nullptr, sysSettings_);

    auto r = backend.GetResult(ctx_, "333");

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[result] Invalid object storage setting value", rexapis::ToString(r.error()));
}

TEST_F(SlurmBackendOfflineTest, GetResultLocationUsesHttps) {
    sysSettings_.download = false;
    sysSettings_.storage->connection.https = true;

    auto r = Backend().GetResult(ctx_, "333");

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto json = Json::Parse(*r);
    ASSERT_TRUE(json.ok());
    ASSERT_EQ("https://minio:9000", *json->Get("storage_location")->GetString("url"));
}

TEST_F(SlurmBackendOfflineTest, SubmitEscapesQProgramInBody) {
    const std::string qprogram = "say \"hi\"\nC:\\path";
    client_->Push(200, R"({"job_id": 333})");

    auto r = Backend().Submit(ctx_, Input(qprogram, 1));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto body = Json::Parse(client_->Requests()[0].body);
    ASSERT_TRUE(body.ok()) << rexapis::ToString(body.error());
    auto job = body->Get("job");
    ASSERT_EQ("SQC_SOURCE=" + qprogram, *job->Get("environment")->At(4)->AsString());
    ASSERT_EQ(kScript, *job->GetString("script"));
}

TEST(SlurmConfigTest, FindSystemSettings) {
    using rexapis::slurm::FindSystemSettings;
    auto rccsCloud = FindSystemSettings("rccs_cloud");
    ASSERT_TRUE(rccsCloud.ok());
    ASSERT_EQ("rccs_cloud", rccsCloud->name);
    ASSERT_TRUE(rccsCloud->readLocalResult);

    auto roquo = FindSystemSettings("roquo");
    ASSERT_TRUE(roquo.ok());
    ASSERT_EQ("roquo", roquo->name);
    ASSERT_FALSE(roquo->readLocalResult);
}

TEST(SlurmConfigTest, DefaultSettingsAreEmpty) {
    const SystemSettings sysSettings;

    ASSERT_TRUE(sysSettings.name.empty());
    ASSERT_TRUE(sysSettings.formats.empty());
    ASSERT_TRUE(sysSettings.environment.empty());
    ASSERT_TRUE(sysSettings.script.empty());
    ASSERT_FALSE(sysSettings.readLocalResult);
    // No format is accepted, so any job JSON is rejected
    auto r = rexapis::slurm::ParseJobJson(sysSettings, R"({"version":1,"program":{"format":"qasm","source":"q"}})");
    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
}

TEST(SlurmConfigTest, RccsCloudSettingsUseConstants) {
    namespace rccs = rexapis::slurm::rccs_cloud;
    const SystemSettings sysSettings = rexapis::slurm::RccsCloudSettings();

    ASSERT_EQ(rccs::kName, sysSettings.name);
    ASSERT_TRUE(sysSettings.resourceKeys.empty());
    ASSERT_EQ(1u, sysSettings.formats.size());
    ASSERT_EQ(rccs::kFormat, sysSettings.formats[0].format);
    ASSERT_EQ(rexapis::slurm::TokenHeader::kSlurmUserToken, sysSettings.tokenHeader);
    ASSERT_EQ(rccs::kPartition, sysSettings.partition);
    ASSERT_EQ(rccs::kCurrentWorkingDirectory, sysSettings.workingDir);
    ASSERT_EQ(rccs::kJobName, sysSettings.jobName);
    ASSERT_EQ(rccs::kStandardOutput, sysSettings.standardOutput);
    ASSERT_EQ(rccs::kStandardError, sysSettings.standardError);
    ASSERT_EQ((std::vector<std::string>(std::begin(rccs::kEnvironment), std::end(rccs::kEnvironment))),
              sysSettings.environment);
    ASSERT_TRUE(sysSettings.qos.empty());
    ASSERT_FALSE(sysSettings.timeLimitMinutes);
    ASSERT_EQ(rccs::kScript, sysSettings.script);
    ASSERT_EQ(rccs::kDownload, sysSettings.download);
    ASSERT_EQ(rccs::kReadLocalResult, sysSettings.readLocalResult);
    ASSERT_EQ(rccs::kUseObjectStorage, sysSettings.storage.has_value());
}

TEST(SlurmConfigTest, RoquoSettingsUseObjectStorageConstants) {
    namespace roquo = rexapis::slurm::roquo;
    const SystemSettings sysSettings = rexapis::slurm::RoquoSettings();

    ASSERT_TRUE(roquo::kUseObjectStorage);
    ASSERT_TRUE(sysSettings.storage.has_value());
    ASSERT_EQ(roquo::kObjectStorageHost, sysSettings.storage->connection.host);
    ASSERT_EQ(roquo::kObjectStorageHttps, sysSettings.storage->connection.https);
    ASSERT_EQ(roquo::kObjectStorageRegion, sysSettings.storage->connection.region);
    ASSERT_EQ(roquo::kObjectStorageAccessKey, sysSettings.storage->connection.accessKey);
    ASSERT_EQ(roquo::kObjectStorageSecretKey, sysSettings.storage->connection.secretKey);
    ASSERT_EQ(roquo::kObjectStorageBucket, sysSettings.storage->bucket);
    ASSERT_EQ(roquo::kObjectStorageCaCertFile, sysSettings.storage->connection.caCertFile);
}

TEST(SlurmConfigTest, HasRequiredObjectStorageValues) {
    const ObjectStorageSettings full{{"minio:9000", false, "", "AK", "SK"}, "bucket"};
    ASSERT_TRUE(rexapis::slurm::HasRequiredObjectStorageValues(full));  // region may be empty

    const std::vector<void (*)(ObjectStorageSettings&)> clears = {
        +[](ObjectStorageSettings& s) { s.connection.host.clear(); },
        +[](ObjectStorageSettings& s) { s.connection.accessKey.clear(); },
        +[](ObjectStorageSettings& s) { s.connection.secretKey.clear(); },
        +[](ObjectStorageSettings& s) { s.bucket.clear(); },
    };
    for (std::size_t i = 0; i < clears.size(); ++i) {
        ObjectStorageSettings storage = full;
        clears[i](storage);
        ASSERT_FALSE(rexapis::slurm::HasRequiredObjectStorageValues(storage)) << i;
    }
}

TEST(SlurmConfigTest, ScriptsDoNotPassBucketUrl) {
    // The object storage is given to the job only as SQC_OBJECT_STORAGE_* variables
    ASSERT_EQ(std::string::npos, rexapis::slurm::RccsCloudSettings().script.find("bucket-url"));
    ASSERT_EQ(std::string::npos, rexapis::slurm::RoquoSettings().script.find("bucket-url"));
}

TEST(SlurmConfigTest, RoquoSettingsUseBearerToken) {
    ASSERT_EQ(rexapis::slurm::TokenHeader::kBearer, rexapis::slurm::RoquoSettings().tokenHeader);
}

TEST(SlurmConfigTest, test_negative_FindSystemSettingsUnknown) {
    auto r = rexapis::slurm::FindSystemSettings("unknown");

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("Unknown Slurm system: unknown", rexapis::ToString(r.error()));
}

TEST(SlurmConfigTest, test_negative_FindSystemSettingsEmpty) {
    auto r = rexapis::slurm::FindSystemSettings("");

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("Slurm system is required", rexapis::ToString(r.error()));
}

// Input ID generator returning a fixed value
rexapis::Result<std::string> FixedId() {
    return std::string("00000000-0000-4000-8000-000000000001");
}

// Submits a job JSON with the ROQUO settings and returns the "job" object sent
Json SubmitToRoquo(const std::shared_ptr<FakeHttpClient>& client, const std::string& qprogram,
                   const std::shared_ptr<FakeObjectStore>& store = std::make_shared<FakeObjectStore>()) {
    SystemSettings sysSettings = rexapis::slurm::RoquoSettings();
    sysSettings.workingDir = "/work";
    // The object storage constants are empty in the source
    sysSettings.storage = ObjectStorageSettings{{"minio:9000", false, "", "AK", "SK"}, "bucket"};
    client->Push(200, R"({"job_id": 333})");
    SubmitInput input;
    input.qprogram = qprogram;
    input.circuitFmt = REXAPIS_CIRCUIT_FMT_JSON;
    input.shots = 100;

    auto r = SlurmBackend(kBaseUrl, client, store, sysSettings, FixedId).Submit(OperationContext{}, input);

    EXPECT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto body = Json::Parse(client->Requests().back().body);
    EXPECT_TRUE(body.ok());
    return *body->Get("job");
}

TEST_F(SlurmBackendOfflineTest, SubmitWithAccount) {
    SystemSettings roquo = rexapis::slurm::RoquoSettings();
    roquo.storage = sysSettings_.storage;

    // R-CCS Cloud and ROQUO
    for (const auto& sysSettings : {sysSettings_, roquo}) {
        client_->Push(200, R"({"job_id": 333})");
        SubmitInput input = Input("q", 1);
        input.account = "group01";

        auto r = SlurmBackend(kBaseUrl, client_, store_, sysSettings, FixedId).Submit(ctx_, input);

        ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
        auto body = Json::Parse(client_->Requests().back().body);
        ASSERT_TRUE(body.ok());
        ASSERT_EQ("group01", *body->Get("job")->GetString("account")) << sysSettings.name;
    }
}

TEST_F(SlurmBackendOfflineTest, SubmitRoquoQasmDefaults) {
    Json job = SubmitToRoquo(client_, R"({"version": 1, "program": {"format": "qasm", "source": "Q"}})", store_);

    ASSERT_EQ("roquo", *job.GetString("partition"));
    ASSERT_EQ("normal", *job.GetString("qos"));
    ASSERT_EQ(R"({"number":4320,"set":true})", job.Get("time_limit")->Dump());
    ASSERT_EQ("1", *job.GetString("nodes"));
    ASSERT_EQ("gres/gpu:4", *job.GetString("tres_per_node"));
    ASSERT_EQ(4, *job.GetInt("tasks_per_node"));
    ASSERT_EQ(36, *job.GetInt("cpus_per_task"));
    ASSERT_FALSE(job.Get("account").ok());
    ASSERT_EQ("/work", *job.GetString("current_working_directory"));

    const std::string script = *job.GetString("script");
    ASSERT_EQ(0u, script.find("#!/bin/bash\nexec \""));
    ASSERT_NE(std::string::npos, script.find(R"(--format "$SQC_FORMAT")"));
    ASSERT_NE(std::string::npos, script.find(R"(--input-object "$SQC_INPUT_OBJECT")"));
    ASSERT_EQ(std::string::npos, script.find("SQC_SOURCE"));
    ASSERT_EQ(R"(["PATH=/usr/bin:/bin","SLURM_NTASKS=4","SLURM_NTASKS_PER_NODE=4","SLURM_CPUS_PER_TASK=36",)"
              R"("SQC_FORMAT=qasm","SQC_SHOTS=100",)"
              R"("SQC_INPUT_OBJECT=inputs/00000000-0000-4000-8000-000000000001.qasm",)"
              R"("SQC_OBJECT_STORAGE_ENDPOINT=http://minio:9000","SQC_OBJECT_STORAGE_REGION=",)"
              R"("SQC_OBJECT_STORAGE_BUCKET=bucket","SQC_OBJECT_STORAGE_ACCESS_KEY=AK",)"
              R"("SQC_OBJECT_STORAGE_SECRET_KEY=SK"])",
              job.Get("environment")->Dump());

    // The source is uploaded before the submission
    auto puts = store_->Puts();
    ASSERT_EQ(1u, puts.size());
    ASSERT_EQ("bucket", puts[0].bucket);
    ASSERT_EQ("inputs/00000000-0000-4000-8000-000000000001.qasm", puts[0].object);
    ASSERT_EQ("Q", puts[0].content);
}

TEST_F(SlurmBackendOfflineTest, SubmitRoquoQcxDefaults) {
    Json job = SubmitToRoquo(client_, R"({"version": 1, "program": {"format": "qcx", "source": "X"}})");

    ASSERT_EQ("1", *job.GetString("nodes"));
    ASSERT_EQ("gres/gpu:1", *job.GetString("tres_per_node"));
    ASSERT_EQ(1, *job.GetInt("tasks_per_node"));
    ASSERT_EQ(36, *job.GetInt("cpus_per_task"));
}

TEST_F(SlurmBackendOfflineTest, SubmitRoquoOverridesResources) {
    Json job = SubmitToRoquo(client_, R"({"version": 1, "program": {"format": "qasm", "source": "Q"},)"
                                      R"( "resources": {"roquo": {"nodes": 2, "gres": 2}}})");

    ASSERT_EQ("2", *job.GetString("nodes"));
    ASSERT_EQ("gres/gpu:2", *job.GetString("tres_per_node"));
    ASSERT_EQ(4, *job.GetInt("tasks_per_node"));
    // 2 nodes x 4 tasks per node
    ASSERT_NE(std::string::npos, job.Get("environment")->Dump().find(R"("SLURM_NTASKS=8")"));
}

TEST_F(SlurmBackendOfflineTest, SubmitRoquoQcxUploadsWithFormatExtension) {
    Json job = SubmitToRoquo(client_, R"({"version": 1, "program": {"format": "qcx", "source": "X"}})", store_);

    ASSERT_EQ("inputs/00000000-0000-4000-8000-000000000001.qcx", store_->Puts().at(0).object);
    ASSERT_NE(std::string::npos,
              job.Get("environment")->Dump().find(
                  R"("SQC_INPUT_OBJECT=inputs/00000000-0000-4000-8000-000000000001.qcx")"));
}

TEST_F(SlurmBackendOfflineTest, SubmitUploadsInputWithGeneratedId) {
    sysSettings_.uploadInput = true;
    client_->Push(200, R"({"job_id": 333})");

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 10));

    ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
    auto puts = store_->Puts();
    ASSERT_EQ(1u, puts.size());
    ASSERT_EQ("results-bucket", puts[0].bucket);
    ASSERT_EQ("OPENQASM 2.0;", puts[0].content);
    // inputs/<uuid>.qasm with the default generator
    ASSERT_EQ(0u, puts[0].object.find("inputs/"));
    ASSERT_EQ(std::string("inputs/").size() + 36 + std::string(".qasm").size(), puts[0].object.size());
    ASSERT_EQ(".qasm", puts[0].object.substr(puts[0].object.size() - 5));

    auto body = Json::Parse(client_->Requests()[0].body);
    const std::string env = body->Get("job")->Get("environment")->Dump();
    ASSERT_NE(std::string::npos, env.find("\"SQC_INPUT_OBJECT=" + puts[0].object + "\""));
    ASSERT_EQ(std::string::npos, env.find("SQC_SOURCE="));
}

TEST_F(SlurmBackendOfflineTest, SubmitSendsCaCert) {
    const auto caFile = workDir_ / "ca.pem";
    sysSettings_.storage->connection.caCertFile = caFile.string();
    SlurmBackend backend = Backend();

    // The file is read for every job, so the second job gets the replaced content
    for (const std::string body : {"AAAA", "BBBB"}) {
        const std::string pem = "-----BEGIN CERTIFICATE-----\n" + body + "\n-----END CERTIFICATE-----\n";
        std::ofstream(caFile) << pem;
        client_->Push(200, R"({"job_id": 333})");

        auto r = backend.Submit(ctx_, Input("OPENQASM 2.0;", 10));

        ASSERT_TRUE(r.ok()) << rexapis::ToString(r.error());
        auto request = Json::Parse(client_->Requests().back().body);
        auto env = request->Get("job")->Get("environment");
        ASSERT_EQ("SQC_OBJECT_STORAGE_CA_CERT=" + pem, *env->At(env->Size() - 1)->AsString());
    }
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitInvalidCaCertFile) {
    const std::string cert = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";
    const auto caFile = workDir_ / "ca.pem";
    sysSettings_.uploadInput = true;
    sysSettings_.storage->connection.caCertFile = caFile.string();

    // {content (std::nullopt for no file), start of the detail}
    const std::vector<std::pair<std::optional<std::string>, std::string>> cases = {
        {std::nullopt, "cannot read"},
        {"", "no PEM certificate in"},
        {"junk", "no PEM certificate in"},
        {cert + "-----BEGIN PRIVATE KEY-----\nSECRET\n", "private key found in"},
    };
    for (const auto& [content, reason] : cases) {
        std::filesystem::remove(caFile);
        if (content) {
            std::ofstream(caFile) << *content;
        }

        auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 10));

        ASSERT_FALSE(r.ok()) << reason;
        ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
        ASSERT_EQ("[submit] Invalid object storage setting value", rexapis::ToString(r.error()));
        ASSERT_EQ(reason + " the CA certificate file: " + caFile.string(), r.error().detail);
        ASSERT_TRUE(store_->Puts().empty());
        ASSERT_TRUE(client_->Requests().empty());
    }
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitNotSentWhenUploadFails) {
    sysSettings_.uploadInput = true;
    store_->PushPut(rexapis::MakeError(ErrorCode::kTransport, "", "object store: connection refused"));

    auto r = Backend().Submit(ctx_, Input("OPENQASM 2.0;", 10));

    ASSERT_EQ(ErrorCode::kTransport, r.error().code);
    ASSERT_EQ("[submit] Failed to upload input", rexapis::ToString(r.error()));
    ASSERT_EQ("object store: connection refused", r.error().detail);
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitNotSentWhenIdFails) {
    sysSettings_.uploadInput = true;
    auto failingId = []() -> rexapis::Result<std::string> {
        return rexapis::MakeError(ErrorCode::kInternal, "", "uuid: no entropy");
    };

    auto r = SlurmBackend(kBaseUrl, client_, store_, sysSettings_, failingId).Submit(ctx_, Input("q", 1));

    ASSERT_EQ(ErrorCode::kInternal, r.error().code);
    ASSERT_EQ("[submit] Failed to upload input", rexapis::ToString(r.error()));
    ASSERT_EQ("uuid: no entropy", r.error().detail);
    ASSERT_TRUE(store_->Puts().empty());
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitInvalidJobJsonDoesNotUpload) {
    sysSettings_.uploadInput = true;
    SubmitInput input = Input("q", 1);
    input.qprogram = R"({"version": 2, "program": {"format": "qasm", "source": "q"}})";

    auto r = Backend().Submit(ctx_, input);

    ASSERT_EQ("[submit] version must be 1", rexapis::ToString(r.error()));
    ASSERT_TRUE(store_->Puts().empty());
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitUploadWithoutStorage) {
    sysSettings_.uploadInput = true;
    sysSettings_.storage.reset();

    auto r = Backend().Submit(ctx_, Input("q", 1));

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[submit] Invalid object storage setting value", rexapis::ToString(r.error()));
    ASSERT_TRUE(store_->Puts().empty());
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitUploadWithoutStore) {
    sysSettings_.uploadInput = true;

    auto r = SlurmBackend(kBaseUrl, client_, nullptr, sysSettings_).Submit(ctx_, Input("q", 1));

    ASSERT_EQ(ErrorCode::kInvalidArgs, r.error().code);
    ASSERT_EQ("[submit] Invalid object storage setting value", rexapis::ToString(r.error()));
    ASSERT_TRUE(client_->Requests().empty());
}

TEST_F(SlurmBackendOfflineTest, test_negative_SubmitUploadWithEmptyStorageValue) {
    sysSettings_.uploadInput = true;
    sysSettings_.storage->bucket.clear();

    auto r = Backend().Submit(ctx_, Input("q", 1));

    ASSERT_EQ("[submit] Invalid object storage setting value", rexapis::ToString(r.error()));
    ASSERT_TRUE(store_->Puts().empty());
    ASSERT_TRUE(client_->Requests().empty());
}

TEST(SlurmConfigTest, UploadInputFollowsSystem) {
    ASSERT_EQ(rexapis::slurm::roquo::kUseObjectStorage, rexapis::slurm::RoquoSettings().uploadInput);
    // sim.py on R-CCS Cloud reads only SQC_SOURCE
    ASSERT_FALSE(rexapis::slurm::RccsCloudSettings().uploadInput);
    ASSERT_EQ(std::string::npos, rexapis::slurm::RccsCloudSettings().script.find("SQC_INPUT_OBJECT"));
}

TEST(SlurmConfigTest, RoquoScriptPassesInputObjectOrSource) {
    const std::string upload = rexapis::slurm::RoquoScript(true);
    ASSERT_NE(std::string::npos, upload.find(R"( --input-object "$SQC_INPUT_OBJECT")"));
    ASSERT_EQ(std::string::npos, upload.find("SQC_SOURCE"));

    const std::string source = rexapis::slurm::RoquoScript(false);
    ASSERT_NE(std::string::npos, source.find(R"( -- "$SQC_SOURCE")"));
    ASSERT_EQ(std::string::npos, source.find("SQC_INPUT_OBJECT"));

    ASSERT_EQ(rexapis::slurm::RoquoScript(rexapis::slurm::roquo::kUseObjectStorage),
              rexapis::slurm::RoquoSettings().script);
}

}  // namespace
