///
/// @file    slurm_backend.cpp
/// @brief   Slurm backend.
///

#include "backends/slurm/slurm_backend.hpp"

#include <fstream>
#include <iterator>

#include "backends/slurm/slurm_api.hpp"
#include "backends/slurm/slurm_job.hpp"
#include "core/api_call.hpp"
#include "core/json.hpp"
#include "core/log.hpp"
#include "rexapis.h"

namespace rexapis::slurm {

namespace {

/// @brief   Stage name of job submission.
constexpr const char* kSubmitStage = "submit";

/// @brief   Stage name of result retrieval.
constexpr const char* kResultStage = "result";

///
/// @brief   Read a whole local file.
///
/// @param[in]     path       A file path.
/// @param[out]    content    File content.
///
/// @return  true if the file was opened.
///
bool ReadFile(const std::string& path, std::string& content) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    content.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

///
/// @brief   Re-serialize result JSON in compact form.
///
/// @param[in]     text       Result JSON text.
///
/// @return  Compact JSON, or ErrorCode::kInvalidJson with the result stage.
///
Result<std::string> CompactJson(const std::string& text) {
    auto json = Json::Parse(text);
    if (!json) {
        Error error = std::move(json).error();
        error.stage = kResultStage;
        return error;
    }
    return json->Dump();
}

}  // namespace

SlurmBackend::SlurmBackend(std::string baseUrl, std::shared_ptr<http::Client> client,
                           std::shared_ptr<object_store::Store> store, SystemSettings sysSettings)
    : baseUrl_(std::move(baseUrl)), client_(std::move(client)),
      store_(std::move(store)), sysSettings_(std::move(sysSettings)) {}

Result<std::string> SlurmBackend::Submit(const OperationContext& ctx, const SubmitInput& input) {
    // Slurm accepts only the job JSON
    if (input.circuitFmt != REXAPIS_CIRCUIT_FMT_JSON) {
        return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "circuit_fmt must be JSON");
    }

    auto parsedJob = ParseJobJson(sysSettings_, input.qprogram);
    if (!parsedJob) {
        return std::move(parsedJob).error();
    }

    const auto jobEnv = BuildJobEnv(sysSettings_, *parsedJob, input.shots);

    return Execute(*client_, SubmitCall(baseUrl_, ctx.credentials, sysSettings_.tokenHeader,
                                        BuildSubmitBody(sysSettings_, jobEnv, sysSettings_.script,
                                                        parsedJob->resourceReq)));
}

Result<StatusOut> SlurmBackend::GetStatus(const OperationContext& ctx, const std::string& qcJobId) {
    auto qcStatus = Execute(*client_, StatusCall(baseUrl_, ctx.credentials, sysSettings_.tokenHeader, qcJobId));
    if (!qcStatus) {
        return std::move(qcStatus).error();
    }
    return StatusOut{ToJobStatus(*qcStatus), std::move(*qcStatus)};
}

Result<std::string> SlurmBackend::GetResult(const OperationContext& ctx, const std::string& qcJobId) {
    (void)ctx;
    const std::string objectName = "results/result-" + qcJobId + ".json";
    const auto& storage = sysSettings_.storage;

    if (!sysSettings_.download) {
        Json location = Json::Object();
        location.Set("url", (storage.https ? "https://" : "http://") + storage.host);
        location.Set("region", storage.region);
        location.Set("bucket", sysSettings_.bucket);
        location.Set("object", objectName);
        Json out = Json::Object();
        out.Set("storage_location", std::move(location));
        return out.Dump();
    }

    if (sysSettings_.readLocalResult) {
        std::string content;
        const std::string localPath = sysSettings_.workingDir + "/" + objectName;
        if (ReadFile(localPath, content)) {
            REXAPIS_LOG_DEBUG("result from local file: " + localPath);
            return CompactJson(content);
        }
    }

    if (store_ == nullptr || storage.host.empty() || storage.accessKey.empty() || storage.secretKey.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, kResultStage, "Invalid MinIO setting value");
    }

    REXAPIS_LOG_DEBUG("result from object store: " + sysSettings_.bucket + "/" + objectName);
    auto fetched = store_->Fetch(sysSettings_.bucket, objectName);
    if (!fetched) {
        // The store error is for logs only; the caller sees "Result not found"
        Error error = MakeError(ErrorCode::kInternal, kResultStage, "Result not found: " + qcJobId);
        error.detail = ToString(fetched.error());
        return error;
    }

    return CompactJson(*fetched);
}

Result<Unit> SlurmBackend::Cancel(const OperationContext& ctx, const std::string& qcJobId) {
    return Execute(*client_, CancelCall(baseUrl_, ctx.credentials, sysSettings_.tokenHeader, qcJobId));
}

}  // namespace rexapis::slurm
