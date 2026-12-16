///
/// @file    oqtopus_api.cpp
/// @brief   OQTOPUS REST API definitions.
///

#include "backends/oqtopus/oqtopus_api.hpp"

#include <utility>

#include "core/response.hpp"
#include "core/http.hpp"
#include "core/json.hpp"

namespace rexapis::oqtopus {

namespace {

/// @brief   Header carrying the API token.
constexpr const char* kTokenHeader = "q-api-token";
/// @brief   Header the API Gateway authorizer requires to equal q-api-token.
constexpr const char* kAuthorizationHeader = "Authorization";
/// @brief   Path of the job collection.
constexpr const char* kJobsPath = "jobs";
/// @brief   qprogram key holding the job definition to upload.
constexpr const char* kJobInfoKey = "job_info";
/// @brief   Key of the program array.
constexpr const char* kProgramKey = "program";
/// @brief   multipart boundary for the presigned upload.
constexpr const char* kBoundary = "--------------------------GenerateS3MultipartBody0987654321";

///
/// @brief   Create a request with the token header.
///
/// @param[in]     method       An HTTP method.
/// @param[in]     url          An absolute URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
///
/// @return  A request without body.
///
http::Request MakeRequest(http::Method method, std::string url, const Credentials& credentials) {
    http::Request request;
    request.method = method;
    request.url = std::move(url);
    request.headers.emplace_back(kTokenHeader, credentials.token);
    request.headers.emplace_back(kAuthorizationHeader, credentials.token);
    return request;
}

///
/// @brief   Build a job URL.
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     jobId        A QC job ID.
/// @param[in]     action       A trailing path segment, or empty.
///
/// @return  {base}/jobs/{jobId}[/{action}].
///
std::string JobUrl(std::string_view baseUrl, std::string_view jobId, std::string_view action = "") {
    return http::JoinUrl(baseUrl, {kJobsPath, jobId, action});
}

///
/// @brief   Get a string value of a key into a variable.
///
/// @param[in]     json         A JSON object.
/// @param[in]     key          A key.
/// @param[out]    out          Receives the value on success.
///
/// @return  Unit, or ErrorCode::kInvalidJson naming the key.
///
Result<Unit> GetStringTo(const Json& json, std::string_view key, std::string& out) {
    auto value = json.GetString(key);
    if (!value) {
        return std::move(value).error();
    }

    out = std::move(value).value();

    return Unit{};
}

///
/// @brief   Create an invalid qprogram error.
///
/// @param[in]     message      A detail message.
///
/// @return  ErrorCode::kInvalidArgs at the prepare stage.
///
Error InvalidQProgram(const std::string& message) {
    return MakeError(ErrorCode::kInvalidArgs, "prepare", "qprogram: " + message);
}

///
/// @brief   Parse a registration response.
///
/// @param[in]     response     An HTTP response.
///
/// @return  RegisterOut, or ErrorCode::kInvalidJson naming the missing key.
///
Result<RegisterOut> ParseRegister(const http::Response& response) {
    auto json = response::AsJson(response);
    if (!json) {
        return std::move(json).error();
    }

    auto presigned = json->Get("presigned_url");
    if (!presigned) {
        return std::move(presigned).error();
    }

    auto fields = presigned->Get("fields");
    if (!fields) {
        return std::move(fields).error();
    }

    RegisterOut out;
    if (auto r = GetStringTo(*json, "job_id", out.jobId); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*presigned, "url", out.uploadUrl); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*fields, "key", out.key); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*fields, "AWSAccessKeyId", out.awsAccessKeyId); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*fields, "x-amz-security-token", out.amzSecurityToken); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*fields, "policy", out.policy); !r) {
        return std::move(r).error();
    }

    if (auto r = GetStringTo(*fields, "signature", out.signature); !r) {
        return std::move(r).error();
    }

    return out;
}

///
/// @brief   Parse a status response.
///
/// @param[in]     response     An HTTP response.
///
/// @return  The "status" string, or ErrorCode::kInvalidJson.
///
Result<std::string> ParseStatus(const http::Response& response) {
    auto json = response::AsJson(response);
    if (!json) {
        return std::move(json).error();
    }
    return json->GetString("status");
}

}  // namespace

Result<SplitProgram> SplitQProgram(std::string_view qprogram) {
    auto json = Json::Parse(qprogram);
    if (!json) {
        return InvalidQProgram(json.error().message);
    }

    auto jobInfo = json->Get(kJobInfoKey);
    if (!jobInfo) {
        return InvalidQProgram(jobInfo.error().message);
    }

    auto program = jobInfo->Get(kProgramKey);
    if (!program) {
        return InvalidQProgram(program.error().message);
    }

    Json uploaded = Json::Object();
    uploaded.Set(kProgramKey, std::move(program).value());
    json->Erase(kJobInfoKey);
    return SplitProgram{uploaded.Dump(), json->Dump()};
}

ApiCallSpec<RegisterOut> RegisterCall(std::string_view baseUrl, const Credentials& credentials) {
    ApiCallSpec<RegisterOut> call;
    call.stage = "register";
    call.request = MakeRequest(http::Method::kPost, http::JoinUrl(baseUrl, {kJobsPath}), credentials);
    call.successStatus = {200};
    call.parse = ParseRegister;
    return call;
}

ApiCallSpec<Unit> UploadCall(const RegisterOut& reg, std::string_view zip) {
    const http::Headers fields = {
        {"key", reg.key},
        {"AWSAccessKeyId", reg.awsAccessKeyId},
        {"x-amz-security-token", reg.amzSecurityToken},
        {"policy", reg.policy},
        {"signature", reg.signature},
    };
    ApiCallSpec<Unit> call;
    call.stage = "upload";
    call.request.method = http::Method::kPost;
    call.request.url = reg.uploadUrl;
    call.request.headers.emplace_back("Content-Type", std::string("multipart/form-data; boundary=") + kBoundary);
    call.request.body = http::BuildMultipart(kBoundary, fields, "file", reg.jobId + ".zip", "application/zip", zip);
    call.successStatus = {204};
    call.parse = response::Ignore;
    return call;
}

ApiCallSpec<Unit> SubmitCall(std::string_view baseUrl, const Credentials& credentials,
                             std::string_view jobId, std::string body) {
    ApiCallSpec<Unit> call;
    call.stage = "submit";
    call.request = MakeRequest(http::Method::kPost, JobUrl(baseUrl, jobId, "submit"), credentials);
    call.request.headers.emplace_back("Content-Type", "application/json");
    call.request.body = std::move(body);
    call.successStatus = {200};
    call.parse = response::Ignore;
    return call;
}

ApiCallSpec<std::string> StatusCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId) {
    ApiCallSpec<std::string> call;
    call.stage = "status";
    call.request = MakeRequest(http::Method::kGet, JobUrl(baseUrl, jobId, "status"), credentials);
    call.successStatus = {200};
    call.parse = ParseStatus;
    return call;
}

ApiCallSpec<Json> ResultCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId) {
    ApiCallSpec<Json> call;
    call.stage = "result";
    call.request = MakeRequest(http::Method::kGet, JobUrl(baseUrl, jobId), credentials);
    call.successStatus = {200};
    call.parse = response::AsJson;
    return call;
}

ApiCallSpec<std::string> DownloadCall(std::string url) {
    ApiCallSpec<std::string> call;
    call.stage = "download";
    // No auth headers: S3 rejects Authorization on presigned URLs
    call.request.method = http::Method::kGet;
    call.request.url = std::move(url);
    call.successStatus = {200};
    call.parse = response::AsText;
    return call;
}

JobStatus ToJobStatus(std::string_view raw) {
    static constexpr std::pair<std::string_view, JobStatus> kStatuses[] = {
        {"submitted", JobStatus::kRunning},
        {"ready", JobStatus::kRunning},
        {"running", JobStatus::kRunning},
        {"succeeded", JobStatus::kSucceeded},
        {"failed", JobStatus::kFailed},
        {"cancelled", JobStatus::kCancelled},
    };

    for (const auto& [name, status] : kStatuses) {
        if (raw == name) {
            return status;
        }
    }

    return JobStatus::kUnknown;
}

ApiCallSpec<Unit> CancelCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId) {
    ApiCallSpec<Unit> call;
    call.stage = "cancel";
    call.request = MakeRequest(http::Method::kPost, JobUrl(baseUrl, jobId, "cancel"), credentials);
    call.successStatus = {200, 204};
    call.parse = response::Ignore;
    return call;
}

ApiCallSpec<Unit> DeleteCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId) {
    ApiCallSpec<Unit> call;
    call.stage = "delete";
    call.request = MakeRequest(http::Method::kDelete, JobUrl(baseUrl, jobId), credentials);
    call.successStatus = {200, 204};
    call.parse = response::Ignore;
    return call;
}

}  // namespace rexapis::oqtopus
