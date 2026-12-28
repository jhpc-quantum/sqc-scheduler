///
/// @file    slurm_backend.cpp
/// @brief   Slurm backend.
///

#include "backends/slurm/slurm_backend.hpp"

#include <fstream>
#include <iterator>
#include <optional>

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
/// @brief   Read the CA certificates given to the job.
///
/// @param[in]     path       A PEM file.
///
/// @return  File content, or ErrorCode::kInvalidArgs with the submit stage if the file cannot be read,
///          has no certificate, or has a private key (which must not be sent to the job).
///
Result<std::string> ReadCaCert(const std::string& path) {
    std::string content;
    std::string reason;
    if (!ReadFile(path, content)) {
        reason = "cannot read";
    } else if (content.find("-----BEGIN CERTIFICATE-----") == std::string::npos) {
        reason = "no PEM certificate in";
    } else if (content.find("PRIVATE KEY-----") != std::string::npos) {
        reason = "private key found in";
    } else {
        return content;
    }
    // The path is for logs only
    Error error = MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "Invalid object storage setting value");
    error.detail = reason + " the CA certificate file: " + path;
    return error;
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
                           std::shared_ptr<object_store::Store> store, SystemSettings sysSettings,
                           std::function<Result<std::string>()> newId)
    : baseUrl_(std::move(baseUrl)), client_(std::move(client)),
      store_(std::move(store)), sysSettings_(std::move(sysSettings)), newId_(std::move(newId)) {}

Result<std::string> SlurmBackend::Submit(const OperationContext& ctx, const SubmitInput& input) {
    // Slurm accepts only the job JSON
    if (input.circuitFmt != REXAPIS_CIRCUIT_FMT_JSON) {
        return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "circuit_fmt must be JSON");
    }

    // An object storage must be usable by both rex-apis and the job
    if (sysSettings_.storage && !HasRequiredObjectStorageValues(*sysSettings_.storage)) {
        return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "Invalid object storage setting value");
    }

    // Uploading the input needs an object storage and a store
    if (sysSettings_.uploadInput && (!sysSettings_.storage || store_ == nullptr)) {
        return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, "Invalid object storage setting value");
    }

    auto parsedJob = ParseJobJson(sysSettings_, input.qprogram);
    if (!parsedJob) {
        return std::move(parsedJob).error();
    }

    // Read for every job, so that the file can be replaced without a restart
    std::string caCert;
    if (sysSettings_.storage && !sysSettings_.storage->connection.caCertFile.empty()) {
        auto content = ReadCaCert(sysSettings_.storage->connection.caCertFile);
        if (!content) {
            return std::move(content).error();
        }
        caCert = std::move(*content);
    }

    std::optional<std::string> inputObject;
    if (sysSettings_.uploadInput) {
        auto uploaded = UploadInput(*parsedJob);
        if (!uploaded) {
            return std::move(uploaded).error();
        }
        inputObject = std::move(*uploaded);
    }

    const auto jobEnv = BuildJobEnv(sysSettings_, *parsedJob, input.shots, inputObject, caCert);

    return Execute(*client_, SubmitCall(baseUrl_, ctx.credentials, sysSettings_.tokenHeader,
                                        BuildSubmitBody(sysSettings_, jobEnv, sysSettings_.script,
                                                        parsedJob->resourceReq, input.account)));
}

Result<std::string> SlurmBackend::UploadInput(const ParsedJobJson& parsedJob) {
    auto id = newId_();
    if (!id) {
        Error error = MakeError(ErrorCode::kInternal, kSubmitStage, "Failed to upload input");
        error.detail = ToString(id.error());
        return error;
    }

    // The input is left in the storage; it expires by the storage's lifecycle rule
    std::string objectName = InputObjectName(*id, parsedJob.format);

    auto put = store_->Put(sysSettings_.storage->bucket, objectName, parsedJob.source);
    if (!put) {
        // The store error is for logs only
        Error error = MakeError(ErrorCode::kTransport, kSubmitStage, "Failed to upload input");
        error.detail = ToString(put.error());
        return error;
    }

    REXAPIS_LOG_DEBUG("input uploaded: " + sysSettings_.storage->bucket + "/" + objectName);
    return objectName;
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
        if (!storage) {
            return MakeError(ErrorCode::kInvalidArgs, kResultStage, "No object storage for the result location");
        }
        Json location = Json::Object();
        location.Set("url", (storage->connection.https ? "https://" : "http://") + storage->connection.host);
        location.Set("region", storage->connection.region);
        location.Set("bucket", storage->bucket);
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

    if (!storage) {
        // Only the working directory holds results, and the result is not there
        return MakeError(ErrorCode::kInternal, kResultStage, "Result not found: " + qcJobId);
    }
    if (store_ == nullptr || !HasRequiredObjectStorageValues(*storage)) {
        return MakeError(ErrorCode::kInvalidArgs, kResultStage, "Invalid object storage setting value");
    }

    REXAPIS_LOG_DEBUG("result from object store: " + storage->bucket + "/" + objectName);

    auto fetched = store_->Fetch(storage->bucket, objectName);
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
