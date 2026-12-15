#ifndef REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_API_HPP_
#define REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_API_HPP_

///
/// @file    oqtopus_api.hpp
/// @brief   OQTOPUS REST API definitions: request builders and response parsers (no I/O).
///

#include <string>
#include <string_view>

#include "backends/backend.hpp"
#include "core/api_call.hpp"
#include "core/json.hpp"
#include "core/result.hpp"

namespace rexapis::oqtopus {

///
/// @brief   qprogram split into the uploaded program and the submit body.
///
struct SplitProgram {
    std::string program;        ///< {"program": job_info.program} as JSON text.
    std::string submitBody;     ///< qprogram without job_info as JSON text.
};

///
/// @brief   Output of job registration.
///
struct RegisterOut {
    std::string jobId;              ///< Registered QC job ID.
    std::string uploadUrl;          ///< Presigned upload URL.
    std::string key;                ///< Presigned field "key".
    std::string awsAccessKeyId;     ///< Presigned field "AWSAccessKeyId".
    std::string amzSecurityToken;   ///< Presigned field "x-amz-security-token".
    std::string policy;             ///< Presigned field "policy".
    std::string signature;          ///< Presigned field "signature".
};

///
/// @brief   Split a qprogram.
///
/// @param[in]     qprogram     A qprogram JSON with job_info.program.
///
/// @return  The split program, or ErrorCode::kInvalidArgs.
///
Result<SplitProgram> SplitQProgram(std::string_view qprogram);

///
/// @brief   Build the register API call (POST /jobs).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
///
/// @return  An API call parsing RegisterOut.
///
ApiCallSpec<RegisterOut> RegisterCall(std::string_view baseUrl, const Credentials& credentials);

///
/// @brief   Build the upload API call (POST presigned URL).
///
/// @param[in]     reg          A registration output.
/// @param[in]     zip          Zipped program bytes.
///
/// @return  An API call expecting 204.
///
ApiCallSpec<Unit> UploadCall(const RegisterOut& reg, std::string_view zip);

///
/// @brief   Build the submit API call (POST /jobs/{id}/submit).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
/// @param[in]     jobId        A QC job ID.
/// @param[in]     body         A submit body (JSON text).
///
/// @return  An API call expecting 200.
///
ApiCallSpec<Unit> SubmitCall(std::string_view baseUrl, const Credentials& credentials,
                             std::string_view jobId, std::string body);

///
/// @brief   Build the status API call (GET /jobs/{id}/status).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call parsing the "status" string.
///
ApiCallSpec<std::string> StatusCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId);

///
/// @brief   Normalize an OQTOPUS job status.
///
/// @param[in]     raw          A "status" value (e.g. "running").
///
/// @return  The normalized status; JobStatus::kUnknown if unmapped (case-sensitive).
///
JobStatus ToJobStatus(std::string_view raw);

///
/// @brief   Build the result API call (GET /jobs/{id}).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call parsing the whole JSON.
///
ApiCallSpec<Json> ResultCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId);

///
/// @brief   Build the download API call (GET presigned URL).
///
/// @param[in]     url          A presigned URL; no auth headers are sent.
///
/// @return  An API call returning the raw body.
///
ApiCallSpec<std::string> DownloadCall(std::string url);

///
/// @brief   Build the cancel API call (POST /jobs/{id}/cancel).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call expecting 200 or 204.
///
ApiCallSpec<Unit> CancelCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId);

///
/// @brief   Build the delete API call (DELETE /jobs/{id}).
///
/// @param[in]     baseUrl      A base URL.
/// @param[in]     credentials  Credentials; token is sent as q-api-token and Authorization.
/// @param[in]     jobId        A QC job ID.
///
/// @return  An API call expecting 200 or 204.
///
ApiCallSpec<Unit> DeleteCall(std::string_view baseUrl, const Credentials& credentials, std::string_view jobId);

}  // namespace rexapis::oqtopus

#endif // REXAPIS_BACKENDS_OQTOPUS_OQTOPUS_API_HPP_
