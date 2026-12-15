///
/// @file    ibm_dacc_api.cpp
/// @brief   IBM DACC definitions.
///

#include "backends/ibm_dacc/ibm_dacc_api.hpp"

#include <utility>

#include "core/json.hpp"
#include "rexapis.h"

namespace rexapis::ibm_dacc {

namespace {

/// @brief   Stage name of job submission.
constexpr const char* kSubmitStage = "submit";
/// @brief   Sampler V2 input version.
constexpr std::int64_t kSamplerVersion = 2;
/// @brief   Storage type of presigned URLs.
constexpr const char* kStorageType = "s3_compatible";

///
/// @brief   Build a storage entry of a job definition.
///
/// @param[in]     url        A presigned URL.
///
/// @return  {"presigned_url": url, "type": "s3_compatible"}.
///
Json StorageEntry(const std::string& url) {
    Json entry = Json::Object();
    entry.Set("presigned_url", url);
    entry.Set("type", kStorageType);
    return entry;
}

}  // namespace

std::string ObjectKey(ObjectKind kind, std::string_view jobId) {
    const char* prefix = "input-";
    if (kind == ObjectKind::kResults) {
        prefix = "results-";
    } else if (kind == ObjectKind::kLogs) {
        prefix = "logs-";
    }

    return prefix + std::string(jobId) + ".json";
}

Result<std::string> BuildProgramInput(const SubmitInput& input) {
    if (input.transpiler != 0 && input.transpiler != REXAPIS_TRANSPILER_NONE) {
        return MakeError(ErrorCode::kUnsupported, kSubmitStage, "IBM DACC requires client-side transpilation");
    }
    if (input.qprogram.empty() || input.shots == 0) {
        return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "A circuit and positive shots are required");
    }

    Json payload;
    if (input.circuitFmt == REXAPIS_CIRCUIT_FMT_QASM) {
        payload = Json::Object();
        payload.Set("pubs", Json::Array().PushBack(Json::Array().PushBack(Json::String(input.qprogram))));
        payload.Set("support_qiskit", Json::Bool(false));
        payload.Set("options", Json::Object());
    } else if (input.circuitFmt == REXAPIS_CIRCUIT_FMT_JSON) {
        auto parsed = Json::Parse(input.qprogram);
        if (!parsed) {
            Error error = std::move(parsed).error();
            error.code = ErrorCode::kInvalidArgs;
            error.stage = kSubmitStage;
            return error;
        }
        payload = std::move(*parsed);
        auto pubs = payload.Get("pubs");
        if (!payload.IsObject() || !pubs || !pubs->IsArray() || pubs->Size() == 0) {
            return MakeError(ErrorCode::kInvalidArgs, kSubmitStage,
                             "Expected a Sampler V2 object with a nonempty pubs array");
        }
    } else {
        return MakeError(ErrorCode::kUnsupported, kSubmitStage, "IBM DACC supports QASM or Sampler V2 JSON input");
    }

    payload.Set("version", kSamplerVersion);
    payload.Set("shots", static_cast<std::int64_t>(input.shots));

    return payload.Dump();
}

std::string BuildJobRequest(const JobRequest& request) {
    Json storage = Json::Object();
    storage.Set("input", StorageEntry(request.inputUrl));
    storage.Set("results", StorageEntry(request.resultsUrl));
    storage.Set("logs", StorageEntry(request.logsUrl));

    Json job = Json::Object();
    job.Set("id", request.id);
    job.Set("backend", request.backend);
    job.Set("program_id", request.programId);
    job.Set("log_level", request.logLevel);
    job.Set("timeout_secs", static_cast<std::int64_t>(request.timeoutSecs));
    job.Set("storage", std::move(storage));

    return job.Dump();
}

Result<std::string> ParseJobStatus(std::string_view jobJson) {
    auto json = Json::Parse(jobJson);
    if (!json) {
        return std::move(json).error();
    }

    return json->GetString("status");
}

JobStatus ToJobStatus(std::string_view raw) {
    static constexpr std::pair<std::string_view, JobStatus> kStatuses[] = {
        {"Queued", JobStatus::kRunning},
        {"Running", JobStatus::kRunning},
        {"Completed", JobStatus::kSucceeded},
        {"Failed", JobStatus::kFailed},
        {"Cancelled", JobStatus::kCancelled},
    };

    for (const auto& [name, status] : kStatuses) {
        if (raw == name) {
            return status;
        }
    }

    return JobStatus::kUnknown;
}

Result<std::string> CompactJson(std::string_view text) {
    auto json = Json::Parse(text);
    if (!json) {
        return std::move(json).error();
    }
    return json->Dump();
}

}  // namespace rexapis::ibm_dacc
