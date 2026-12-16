///
/// @file    ibm_dacc_backend.cpp
/// @brief   IBM DACC backend.
///

#include "backends/ibm_dacc/ibm_dacc_backend.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <thread>
#include <utility>

#include "backends/ibm_dacc/ibm_dacc_api.hpp"
#include "core/log.hpp"

namespace rexapis::ibm_dacc {

namespace {

/// @brief   Stage name of job submission.
constexpr const char* kSubmitStage = "submit";
/// @brief   Stage name of status retrieval.
constexpr const char* kStatusStage = "status";
/// @brief   Stage name of result retrieval.
constexpr const char* kResultStage = "result";
/// @brief   Stage name of cancellation.
constexpr const char* kCancelStage = "cancel";
/// @brief   Stage name of deletion.
constexpr const char* kDeleteStage = "delete";
/// @brief   Stage name of backend information retrieval.
constexpr const char* kBackendInfoStage = "backend_info";

///
/// @brief   Attach a stage to an error.
///
/// @param[in]     error      An error.
/// @param[in]     stage      A stage name.
/// @param[in]     qcJobId    A job ID that may exist remotely, or empty.
///
/// @return  The error with the stage (and job ID) set.
///
Error Staged(Error error, const char* stage, const std::string& qcJobId = "") {
    error.stage = stage;
    if (!qcJobId.empty()) {
        error.qcJobId = qcJobId;
    }
    return error;
}

///
/// @brief   Check that a required setting is not empty.
///
/// @param[in]     value      A setting value.
/// @param[in]     label      A setting name for the message.
/// @param[in]     stage      A stage name.
///
/// @return  An error if empty.
///
std::optional<Error> RequireSetting(const std::string& value, const char* label, const char* stage) {
    if (value.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, stage, std::string("Missing IBM DACC setting: ") + label);
    }
    return std::nullopt;
}

///
/// @brief   Check that a job ID is given.
///
/// @param[in]     qcJobId    A job ID.
/// @param[in]     stage      A stage name.
///
/// @return  An error if empty.
///
std::optional<Error> RequireJobId(const std::string& qcJobId, const char* stage) {
    if (qcJobId.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, stage, "Missing IBM DACC job ID");
    }
    return std::nullopt;
}

///
/// @brief   Delete the job, then its S3 objects.
///
/// @param[in]     system     A Quantum System connection.
/// @param[in]     storage    A storage connection.
/// @param[in]     qcJobId    A job ID.
/// @param[in]     stage      A stage name.
///
/// @return  Unit, or an error; S3 objects are kept if the job deletion fails, otherwise every deletion is attempted.
///
Result<Unit> DeleteJobAndObjects(QuantumSystem& system, JobStorage& storage, const std::string& qcJobId, const char* stage) {
    // A remaining job may still write to its objects, so they are kept for a retry
    auto deleted = system.DeleteJob(qcJobId);
    if (!deleted) {
        return Staged(std::move(deleted).error(), stage, qcJobId);
    }

    std::optional<Error> first;
    for (ObjectKind kind : kAllObjectKinds) {
        auto objectDeleted = storage.Delete(ObjectKey(kind, qcJobId));
        if (!objectDeleted && !first) {
            first = Staged(std::move(objectDeleted).error(), stage, qcJobId);
        }
    }

    if (first) {
        return std::move(*first);
    }

    return Unit{};
}

}  // namespace

IbmDaccBackend::IbmDaccBackend(std::string baseUrl, QuantumSystemFactory systemFactory,
                               JobStorageFactory storageFactory, Settings settings)
    : baseUrl_(std::move(baseUrl)), systemFactory_(std::move(systemFactory)),
      storageFactory_(std::move(storageFactory)), settings_(std::move(settings)) {}

Result<std::unique_ptr<QuantumSystem>> IbmDaccBackend::ConnectSystem(const OperationContext& ctx,
                                                                     const char* stage) const {
    ClientOptions options;
    options.endpoint = baseUrl_;
    options.auth = settings_.auth;
    options.apiKey = ctx.credentials.token.empty() ? settings_.apiKey : ctx.credentials.token;
    options.serviceCrn = settings_.serviceCrn;
    options.iamEndpoint = settings_.iamEndpoint;
    options.requestTimeoutSecs = settings_.requestTimeoutSecs;
    options.retry = settings_.retry;

    if (auto error = RequireSetting(options.endpoint, "endpoint", stage)) {
        return std::move(*error);
    }

    if (options.auth == Auth::kIam) {
        for (auto error : {RequireSetting(options.apiKey, "API key", stage),
                           RequireSetting(options.serviceCrn, "service CRN", stage),
                           RequireSetting(options.iamEndpoint, "IAM endpoint", stage)}) {
            if (error) {
                return std::move(*error);
            }
        }
    }

    if (!systemFactory_) {
        return MakeError(ErrorCode::kInternal, stage, "No Quantum System factory");
    }

    auto system = systemFactory_(options);
    if (!system) {
        return Staged(std::move(system).error(), stage);
    }

    return system;
}

Result<std::unique_ptr<JobStorage>> IbmDaccBackend::ConnectStorage(const char* stage) const {
    const StorageOptions& options = settings_.storage;
    for (auto error : {RequireSetting(options.endpoint, "S3 endpoint", stage),
                       RequireSetting(options.region, "S3 region", stage),
                       RequireSetting(options.accessKey, "S3 access key", stage),
                       RequireSetting(options.secretKey, "S3 secret key", stage),
                       RequireSetting(options.bucket, "S3 bucket", stage)}) {
        if (error) {
            return std::move(*error);
        }
    }

    if (!storageFactory_) {
        return MakeError(ErrorCode::kInternal, stage, "No storage factory");
    }

    auto storage = storageFactory_(options);
    if (!storage) {
        return Staged(std::move(storage).error(), stage);
    }

    return storage;
}

Result<std::string> IbmDaccBackend::WaitForObject(JobStorage& storage, const std::string& key) const {
    const auto deadline = std::chrono::steady_clock::now() + settings_.resultWaitTimeout;
    for (unsigned attempt = 1; ; ++attempt) {
        auto fetched = storage.GetIfExists(key);
        if (!fetched) {
            return Staged(std::move(fetched).error(), kResultStage);
        }

        if (fetched->has_value()) {
            return std::move(**fetched);
        }

        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return MakeError(ErrorCode::kTransport, kResultStage,
                             "S3 object " + key + " was not published within " +
                             std::to_string(settings_.resultWaitTimeout.count()) + " ms");
        }

        REXAPIS_LOG_DEBUG("S3 object " + key + " is not ready (attempt " + std::to_string(attempt) + ")");

        std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(
            settings_.resultPollInterval, deadline - now));
    }
}

Result<std::string> IbmDaccBackend::Submit(const OperationContext& ctx, const SubmitInput& input) {
    auto program = BuildProgramInput(input);

    if (!program) {
        return std::move(program).error();
    }

    if (auto error = RequireSetting(settings_.backendName, "backend name", kSubmitStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kSubmitStage);
    if (!system) {
        return std::move(system).error();
    }

    auto storage = ConnectStorage(kSubmitStage);
    if (!storage) {
        return std::move(storage).error();
    }

    auto id = (*system)->NewJobId();
    if (!id) {
        return Staged(std::move(id).error(), kSubmitStage);
    }

    const std::string inputKey = ObjectKey(ObjectKind::kInput, *id);

    auto put = (*storage)->Put(inputKey, *program);
    if (!put) {
        return Staged(std::move(put).error(), kSubmitStage);
    }

    // Deletes the uploaded input when no job was run
    auto failAndDeleteInput = [&](Error error) -> Error {
        auto deleted = (*storage)->Delete(inputKey);
        if (!deleted) {
            REXAPIS_LOG_WARNING("Failed to delete S3 object " + inputKey + ": " + ToString(deleted.error()));
        }
        return Staged(std::move(error), kSubmitStage);
    };

    JobRequest request{*id, settings_.backendName, settings_.programId, settings_.jobLogLevel,
                       settings_.jobTimeoutSecs, "", "", ""};

    auto inputUrl = (*storage)->PresignGet(inputKey);
    if (!inputUrl) {
        return failAndDeleteInput(std::move(inputUrl).error());
    }
    request.inputUrl = std::move(*inputUrl);

    auto resultsUrl = (*storage)->PresignPut(ObjectKey(ObjectKind::kResults, *id));
    if (!resultsUrl) {
        return failAndDeleteInput(std::move(resultsUrl).error());
    }
    request.resultsUrl = std::move(*resultsUrl);

    auto logsUrl = (*storage)->PresignPut(ObjectKey(ObjectKind::kLogs, *id));
    if (!logsUrl) {
        return failAndDeleteInput(std::move(logsUrl).error());
    }
    request.logsUrl = std::move(*logsUrl);

    auto submitted = (*system)->RunJob(BuildJobRequest(request));
    if (!submitted) {
        // The job may have been accepted even if the response was lost
        auto exists = (*system)->JobExists(*id);
        if (!exists) {
            REXAPIS_LOG_WARNING("Failed to check IBM DACC job " + *id + ": " + ToString(exists.error()));
            // The job may still read its input, so it is kept
            return Staged(std::move(submitted).error(), kSubmitStage, *id);
        }

        if (!*exists) {
            return failAndDeleteInput(std::move(submitted).error());
        }

        REXAPIS_LOG_WARNING("IBM DACC job " + *id + " was accepted despite an error: " +
                            ToString(submitted.error()));

        return std::move(*id);
    }

    if (*submitted != *id) {
        // Which ID is valid is unknown, so nothing is deleted
        return Staged(MakeError(ErrorCode::kInvalidJson, "",
                                "Quantum System returned a different job ID: " + *submitted +
                                " (expected " + *id + ")"),
                      kSubmitStage, *submitted);
    }

    return std::move(*submitted);
}

Result<StatusOut> IbmDaccBackend::GetStatus(const OperationContext& ctx, const std::string& qcJobId) {
    if (auto error = RequireJobId(qcJobId, kStatusStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kStatusStage);
    if (!system) {
        return std::move(system).error();
    }

    auto job = (*system)->GetJob(qcJobId);
    if (!job) {
        return Staged(std::move(job).error(), kStatusStage);
    }

    auto status = ParseJobStatus(*job);
    if (!status) {
        return Staged(std::move(status).error(), kStatusStage);
    }

    const JobStatus normalized = ToJobStatus(*status);
    if (normalized != JobStatus::kSucceeded && normalized != JobStatus::kRunning) {
        // Keeps failure reasons available for diagnosis
        REXAPIS_LOG_DEBUG("IBM DACC job " + qcJobId + " details: " + *job);
    }

    return StatusOut{normalized, std::move(*status)};
}

Result<std::string> IbmDaccBackend::GetResult(const OperationContext& ctx, const std::string& qcJobId) {
    if (auto error = RequireJobId(qcJobId, kResultStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kResultStage);
    if (!system) {
        return std::move(system).error();
    }

    auto storage = ConnectStorage(kResultStage);
    if (!storage) {
        return std::move(storage).error();
    }

    auto job = (*system)->GetJob(qcJobId);
    if (!job) {
        return Staged(std::move(job).error(), kResultStage);
    }

    auto status = ParseJobStatus(*job);
    if (!status) {
        return Staged(std::move(status).error(), kResultStage);
    }
    if (ToJobStatus(*status) != JobStatus::kSucceeded) {
        return MakeError(ErrorCode::kInvalidArgs, kResultStage, "Job is not completed: " + *status);
    }

    // Completed can precede publication of the results in S3
    auto results = WaitForObject(**storage, ObjectKey(ObjectKind::kResults, qcJobId));
    if (!results) {
        return std::move(results).error();
    }

    // Logs are for diagnosis only, so they are fetched once without waiting
    auto logs = (*storage)->GetIfExists(ObjectKey(ObjectKind::kLogs, qcJobId));
    if (!logs) {
        REXAPIS_LOG_WARNING("Failed to get IBM DACC job " + qcJobId + " logs: " + ToString(logs.error()));
    } else if (!logs->has_value()) {
        REXAPIS_LOG_WARNING("IBM DACC job " + qcJobId + " logs are not published");
    } else {
        REXAPIS_LOG_DEBUG("IBM DACC job " + qcJobId + " logs: " + **logs);
    }

    // Validate the result before removing remote artifacts
    auto compact = CompactJson(*results);
    if (!compact) {
        return Staged(std::move(compact).error(), kResultStage);
    }

    auto deleted = DeleteJobAndObjects(**system, **storage, qcJobId, kResultStage);
    if (!deleted) {
        REXAPIS_LOG_WARNING("Failed to clean up IBM DACC job " + qcJobId + ": " + ToString(deleted.error()));
    }

    return compact;
}

Result<Unit> IbmDaccBackend::Cancel(const OperationContext& ctx, const std::string& qcJobId) {
    if (auto error = RequireJobId(qcJobId, kCancelStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kCancelStage);
    if (!system) {
        return std::move(system).error();
    }

    auto storage = ConnectStorage(kCancelStage);
    if (!storage) {
        return std::move(storage).error();
    }

    auto cancelled = (*system)->CancelJob(qcJobId);
    if (!cancelled) {
        return Staged(std::move(cancelled).error(), kCancelStage, qcJobId);
    }

    return DeleteJobAndObjects(**system, **storage, qcJobId, kCancelStage);
}

Result<Unit> IbmDaccBackend::Delete(const OperationContext& ctx, const std::string& qcJobId) {
    if (auto error = RequireJobId(qcJobId, kDeleteStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kDeleteStage);
    if (!system) {
        return std::move(system).error();
    }

    auto storage = ConnectStorage(kDeleteStage);
    if (!storage) {
        return std::move(storage).error();
    }

    return DeleteJobAndObjects(**system, **storage, qcJobId, kDeleteStage);
}

Result<std::string> IbmDaccBackend::GetBackendInfo(const OperationContext& ctx, BackendInfoKind kind) {
    if (auto error = RequireSetting(settings_.backendName, "backend name", kBackendInfoStage)) {
        return std::move(*error);
    }

    auto system = ConnectSystem(ctx, kBackendInfoStage);
    if (!system) {
        return std::move(system).error();
    }

    auto info = kind == BackendInfoKind::kProperties ? (*system)->GetBackendProperties(settings_.backendName)
                                                     : (*system)->GetBackendConfiguration(settings_.backendName);
    if (!info) {
        return Staged(std::move(info).error(), kBackendInfoStage);
    }

    auto compact = CompactJson(*info);
    if (!compact) {
        return Staged(std::move(compact).error(), kBackendInfoStage);
    }

    return compact;
}

}  // namespace rexapis::ibm_dacc
