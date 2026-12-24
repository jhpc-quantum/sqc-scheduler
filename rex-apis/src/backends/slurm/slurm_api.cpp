///
/// @file    slurm_api.cpp
/// @brief   Slurm REST API definitions.
///

#include "backends/slurm/slurm_api.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/http.hpp"
#include "core/json.hpp"
#include "core/response.hpp"

namespace rexapis::slurm {

namespace {

/// @brief   Header carrying the user token for slurmrestd.
constexpr const char* kSlurmUserTokenHeader = "X-SLURM-USER-TOKEN";
/// @brief   Header carrying a bearer token.
constexpr const char* kAuthorizationHeader = "Authorization";
/// @brief   Path of a job.
constexpr const char* kJobPath = "job";

///
/// @brief   Build the variables srun reads for task and CPU counts.
///
/// @details sbatch sets them for a batch job, but a job submitted through slurmrestd does not
/// get them, so srun in the job would start one task per node with all CPUs.
///
/// @param[in]     resourceReq  Resources requested by the user for the job.
///
/// @return  SLURM_NTASKS, SLURM_NTASKS_PER_NODE and SLURM_CPUS_PER_TASK ("NAME=value") for the set fields.
///
std::vector<std::string> BuildSrunEnv(const ResourceRequest& resourceReq) {
    std::vector<std::string> srunEnv;
    if (resourceReq.nodes && resourceReq.tasksPerNode) {
        // 64-bit to avoid overflow of two 32-bit counts
        const std::uint64_t tasks = std::uint64_t{*resourceReq.nodes} * *resourceReq.tasksPerNode;
        srunEnv.push_back("SLURM_NTASKS=" + std::to_string(tasks));
    }
    if (resourceReq.tasksPerNode) {
        srunEnv.push_back("SLURM_NTASKS_PER_NODE=" + std::to_string(*resourceReq.tasksPerNode));
    }
    if (resourceReq.cpusPerTask) {
        srunEnv.push_back("SLURM_CPUS_PER_TASK=" + std::to_string(*resourceReq.cpusPerTask));
    }
    return srunEnv;
}

///
/// @brief   Create a request with the token header.
///
/// @param[in]     method       An HTTP method.
/// @param[in]     url          An absolute URL.
/// @param[in]     credentials  Credentials holding the token.
/// @param[in]     tokenHeader  Header carrying the token; only one of the two headers is sent.
///
/// @return  A request without body.
///
http::Request MakeRequest(http::Method method, std::string url, const Credentials& credentials,
                          TokenHeader tokenHeader) {
    http::Request request;
    request.method = method;
    request.url = std::move(url);
    if (tokenHeader == TokenHeader::kBearer) {
        request.headers.emplace_back(kAuthorizationHeader, "Bearer " + credentials.token);
    } else {
        request.headers.emplace_back(kSlurmUserTokenHeader, credentials.token);
    }
    return request;
}

///
/// @brief   Parse a submission response.
///
/// @param[in]     response     An HTTP response.
///
/// @return  job_id as a string, or ErrorCode::kInvalidJson.
///
Result<std::string> ParseSubmit(const http::Response& response) {
    auto json = response::AsJson(response);
    if (!json) {
        return std::move(json).error();
    }

    auto jobId = json->GetInt("job_id");
    if (!jobId) {
        return std::move(jobId).error();
    }

    return std::to_string(*jobId);
}

///
/// @brief   Get job_id of a job entry as a string.
///
/// @param[in]     job          A job entry.
///
/// @return  job_id (string or integer), or ErrorCode::kInvalidJson.
///
Result<std::string> JobIdOf(const Json& job) {
    auto id = job.Get("job_id");
    if (!id) {
        return std::move(id).error();
    }

    if (id->IsString()) {
        return id->AsString();
    }

    auto number = id->AsInt();
    if (!number) {
        return std::move(number).error();
    }

    return std::to_string(*number);
}

///
/// @brief   Parse a status response.
///
/// @param[in]     response     An HTTP response.
/// @param[in]     jobId        A QC job ID to look for.
///
/// @return  job_state[0] of the matching job, or ErrorCode::kInvalidJson.
///
Result<std::string> ParseStatus(const http::Response& response, const std::string& jobId) {
    auto json = response::AsJson(response);
    if (!json) {
        return std::move(json).error();
    }

    auto jobs = json->Get("jobs");
    if (!jobs) {
        return std::move(jobs).error();
    }

    for (std::size_t i = 0; i < jobs->Size(); ++i) {
        auto job = jobs->At(i);
        if (!job) {
            return std::move(job).error();
        }

        auto id = JobIdOf(*job);
        if (!id) {
            return std::move(id).error();
        }

        if (*id != jobId) {
            continue;
        }

        auto states = job->Get("job_state");
        if (!states) {
            return std::move(states).error();
        }

        auto state = states->At(0);
        if (!state) {
            return std::move(state).error();
        }

        return state->AsString();
    }

    return MakeError(ErrorCode::kInvalidJson, "", "Job not found: " + jobId);
}

}  // namespace

std::string BuildSubmitBody(const SystemSettings& sysSettings, const std::vector<std::string>& jobEnv,
                            std::string_view script, const ResourceRequest& resourceReq,
                            std::string_view account) {
    Json environment = Json::Array();
    for (const auto& variable : sysSettings.environment) {
        environment.PushBack(Json::String(variable));
    }
    for (const auto& variable : BuildSrunEnv(resourceReq)) {
        environment.PushBack(Json::String(variable));
    }
    for (const auto& variable : jobEnv) {
        environment.PushBack(Json::String(variable));
    }

    Json job = Json::Object();
    job.Set("name", std::string_view(sysSettings.jobName));
    job.Set("partition", std::string_view(sysSettings.partition));
    job.Set("current_working_directory", std::string_view(sysSettings.workingDir));
    job.Set("standard_output", std::string_view(sysSettings.standardOutput));
    job.Set("standard_error", std::string_view(sysSettings.standardError));
    job.Set("environment", std::move(environment));
    job.Set("script", script);

    // Optional fields: sent only when set
    if (!account.empty()) {
        job.Set("account", account);
    }
    if (!sysSettings.qos.empty()) {
        job.Set("qos", std::string_view(sysSettings.qos));
    }
    if (sysSettings.timeLimitMinutes) {
        Json timeLimit = Json::Object();
        timeLimit.Set("set", Json::Bool(true));
        timeLimit.Set("number", static_cast<std::int64_t>(*sysSettings.timeLimitMinutes));
        job.Set("time_limit", std::move(timeLimit));
    }
    if (resourceReq.nodes) {
        job.Set("nodes", Json::String(std::to_string(*resourceReq.nodes)));
    }
    if (resourceReq.gres) {
        job.Set("tres_per_node", Json::String("gres/gpu:" + std::to_string(*resourceReq.gres)));
    }
    if (resourceReq.tasksPerNode) {
        job.Set("tasks_per_node", static_cast<std::int64_t>(*resourceReq.tasksPerNode));
    }
    if (resourceReq.cpusPerTask) {
        job.Set("cpus_per_task", static_cast<std::int64_t>(*resourceReq.cpusPerTask));
    }

    Json body = Json::Object();
    body.Set("job", std::move(job));
    return body.Dump();
}

ApiCallSpec<std::string> SubmitCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                                    std::string body) {
    ApiCallSpec<std::string> call;
    call.stage = "submit";
    call.request =
        MakeRequest(http::Method::kPost, http::JoinUrl(baseUrl, {kJobPath, "submit"}), credentials, tokenHeader);
    call.request.headers.emplace_back("Content-Type", "application/json");
    call.request.body = std::move(body);
    call.successStatus = {200};
    call.parse = ParseSubmit;
    return call;
}

ApiCallSpec<std::string> StatusCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                                    const std::string& jobId) {
    ApiCallSpec<std::string> call;
    call.stage = "status";
    call.request = MakeRequest(http::Method::kGet, http::JoinUrl(baseUrl, {kJobPath, jobId}), credentials, tokenHeader);
    call.successStatus = {200};
    // Bind jobId to look up the job in the response
    call.parse = [jobId](const http::Response& response) { return ParseStatus(response, jobId); };
    return call;
}

JobStatus ToJobStatus(std::string_view raw) {
    static constexpr std::pair<std::string_view, JobStatus> kStatuses[] = {
        {"PENDING", JobStatus::kRunning},
        {"RUNNING", JobStatus::kRunning},
        {"SUSPENDED", JobStatus::kRunning},
        {"CONFIGURING", JobStatus::kRunning},
        {"COMPLETING", JobStatus::kRunning},
        {"REQUEUED", JobStatus::kRunning},
        {"RESIZING", JobStatus::kRunning},
        {"COMPLETED", JobStatus::kSucceeded},
        {"FAILED", JobStatus::kFailed},
        {"TIMEOUT", JobStatus::kFailed},
        {"NODE_FAIL", JobStatus::kFailed},
        {"OUT_OF_MEMORY", JobStatus::kFailed},
        {"BOOT_FAIL", JobStatus::kFailed},
        {"DEADLINE", JobStatus::kFailed},
        {"PREEMPTED", JobStatus::kFailed},
        {"CANCELLED", JobStatus::kCancelled},
    };

    for (const auto& [name, status] : kStatuses) {
        if (raw == name) {
            return status;
        }
    }

    return JobStatus::kUnknown;
}

ApiCallSpec<Unit> CancelCall(std::string_view baseUrl, const Credentials& credentials, TokenHeader tokenHeader,
                             std::string_view jobId) {
    ApiCallSpec<Unit> call;
    call.stage = "cancel";
    call.request =
        MakeRequest(http::Method::kDelete, http::JoinUrl(baseUrl, {kJobPath, jobId}), credentials, tokenHeader);
    call.successStatus = {200};
    call.parse = response::Ignore;
    return call;
}

}  // namespace rexapis::slurm
