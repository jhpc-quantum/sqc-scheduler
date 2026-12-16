///
/// @file    oqtopus_backend.cpp
/// @brief   OQTOPUS backend.
///

#include "backends/oqtopus/oqtopus_backend.hpp"

#include "backends/oqtopus/oqtopus_api.hpp"
#include "core/archive.hpp"
#include "core/api_call.hpp"
#include "core/json.hpp"
#include "core/log.hpp"

namespace rexapis::oqtopus {

namespace {

///
/// @brief   Attach a registered job ID to an error.
///
/// @param[in]     error      An error.
/// @param[in]     jobId      A registered QC job ID.
///
/// @return  The error with qcJobId set.
///
Error WithJobId(Error error, const std::string& jobId) {
    error.qcJobId = jobId;
    return error;
}

///
/// @brief   Check whether a job was accepted although its submission failed.
///
/// @param[in]     client       An HTTP client.
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials.
/// @param[in]     jobId        A registered QC job ID.
/// @param[in]     error        The submission error.
///
/// @return  True if accepted, false if not or unknown.
///
bool WasAccepted(http::Client& client, const std::string& baseUrl, const Credentials& credentials,
                 const std::string& jobId, const Error& error) {
    // Other HTTP errors are definite rejections
    if (error.code != ErrorCode::kTransport && error.httpStatus < 500) {
        return false;
    }

    auto qcStatus = Execute(client, StatusCall(baseUrl, credentials, jobId));
    if (!qcStatus) {
        REXAPIS_LOG_WARNING("Failed to check OQTOPUS job " + jobId + ": " + ToString(qcStatus.error()));
        return false;
    }

    // A job not accepted stays "registered", which is not a known status
    return ToJobStatus(*qcStatus) != JobStatus::kUnknown;
}

/// @brief   Key of the job information.
constexpr const char* kJobInfoKey = "job_info";
///
/// @brief   job_info key whose value may be a presigned URL of a zip.
///
struct ZippedKey {
    const char* key;            ///< job_info key.
    bool entryIsJobId;          ///< Entry name is <job id>.json if true, otherwise <key>.json.
};

/// @brief   job_info keys to expand.
constexpr ZippedKey kZippedKeys[] = {
    {"result", false},
    {"transpile_result", false},
    {"input", true},
};
/// @brief   Stage of downloading zipped job information.
constexpr const char* kDownloadStage = "download";

///
/// @brief   Download a zip and parse one entry.
///
/// @param[in]     client     An HTTP client.
/// @param[in]     url        A presigned URL.
/// @param[in]     entryName  An entry name in the zip.
///
/// @return  The parsed JSON, or an error at the download stage.
///
Result<Json> FetchZippedJson(http::Client& client, const std::string& url, const std::string& entryName) {
    auto body = Execute(client, DownloadCall(url));
    if (!body) {
        return std::move(body).error();
    }

    auto entry = archive::UnzipFile(*body, entryName);
    if (!entry) {
        return WithStage(std::move(entry).error(), kDownloadStage);
    }

    auto json = Json::Parse(*entry);
    if (!json) {
        return WithStage(std::move(json).error(), kDownloadStage);
    }

    return json;
}

///
/// @brief   Replace presigned URLs in job_info with the zipped JSON.
///
/// @param[in]     client     An HTTP client.
/// @param[in]     qcJobId    A QC job ID; used as the input entry name and in logs.
/// @param[in,out] job        A job JSON from GET /jobs/{id}.
///
/// @details Absent, null, empty or inline values are kept as is.
/// A value that fails to be fetched is set to null with a warning.
///
void ExpandJobInfo(http::Client& client, const std::string& qcJobId, Json& job) {
    auto jobInfo = job.Get(kJobInfoKey);
    if (!jobInfo) {
        return;
    }

    for (const auto& [key, entryIsJobId] : kZippedKeys) {
        auto value = jobInfo->Get(key);
        if (!value || !value->IsString()) {
            continue;
        }

        auto url = value->AsString();
        if (!url || url->empty()) {
            continue;
        }

        const std::string entryName = (entryIsJobId ? qcJobId : std::string(key)) + ".json";
        auto expanded = FetchZippedJson(client, *url, entryName);
        if (!expanded) {
            REXAPIS_LOG_WARNING("Failed to get OQTOPUS job " + qcJobId + " " + key + ": " +
                                ToString(expanded.error()));
            jobInfo->Set(key, Json());
            continue;
        }

        jobInfo->Set(key, std::move(expanded).value());
    }

    job.Set(kJobInfoKey, std::move(jobInfo).value());
}

}  // namespace

OqtopusBackend::OqtopusBackend(std::string baseUrl, std::shared_ptr<http::Client> client)
    : baseUrl_(std::move(baseUrl)), client_(std::move(client)) {}

Result<std::string> OqtopusBackend::Submit(const OperationContext& ctx, const SubmitInput& input) {
    // Pre-process: split qprogram before any request
    auto split = SplitQProgram(input.qprogram);
    if (!split) {
        return std::move(split).error();
    }

    auto reg = Execute(*client_, RegisterCall(baseUrl_, ctx.credentials));
    if (!reg) {
        return std::move(reg).error();
    }

    auto zip = archive::ZipSingleFile(reg->jobId + ".json", split->program);
    if (!zip) {
        Error error = std::move(zip).error();
        error.stage = "upload";
        return WithJobId(std::move(error), reg->jobId);
    }

    auto up = Execute(*client_, UploadCall(*reg, *zip));
    if (!up) {
        return WithJobId(std::move(up).error(), reg->jobId);
    }

    auto sub = Execute(*client_, SubmitCall(baseUrl_, ctx.credentials, reg->jobId, std::move(split->submitBody)));
    if (!sub) {
        // The job may have been accepted even if the response was lost
        if (WasAccepted(*client_, baseUrl_, ctx.credentials, reg->jobId, sub.error())) {
            REXAPIS_LOG_WARNING("OQTOPUS job " + reg->jobId + " was accepted despite an error: " +
                                ToString(sub.error()));
            return reg->jobId;
        }
        return WithJobId(std::move(sub).error(), reg->jobId);
    }

    return reg->jobId;
}

Result<StatusOut> OqtopusBackend::GetStatus(const OperationContext& ctx, const std::string& qcJobId) {
    auto qcStatus = Execute(*client_, StatusCall(baseUrl_, ctx.credentials, qcJobId));
    if (!qcStatus) {
        return std::move(qcStatus).error();
    }
    return StatusOut{ToJobStatus(*qcStatus), std::move(*qcStatus)};
}

Result<std::string> OqtopusBackend::GetResult(const OperationContext& ctx, const std::string& qcJobId) {
    auto job = Execute(*client_, ResultCall(baseUrl_, ctx.credentials, qcJobId));
    if (!job) {
        return std::move(job).error();
    }

    ExpandJobInfo(*client_, qcJobId, *job);

    return job->Dump();
}

Result<Unit> OqtopusBackend::Cancel(const OperationContext& ctx, const std::string& qcJobId) {
    return Execute(*client_, CancelCall(baseUrl_, ctx.credentials, qcJobId));
}

Result<Unit> OqtopusBackend::Delete(const OperationContext& ctx, const std::string& qcJobId) {
    return Execute(*client_, DeleteCall(baseUrl_, ctx.credentials, qcJobId));
}

}  // namespace rexapis::oqtopus
