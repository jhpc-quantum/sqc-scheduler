///
/// @file    rexapis.cpp
/// @brief   C API implementation; converts results to C types and logs each call.
///
/// @details No exception reaches the C caller.
///

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "rexapis.h"
#include "backends/backend.hpp"
#include "backends/oqtopus/oqtopus_backend.hpp"
#include "backends/slurm/slurm_backend.hpp"
#include "backends/slurm/slurm_config.hpp"
#ifdef REXAPIS_WITH_IBM_DACC
#include "backends/ibm_dacc/ibm_dacc_backend.hpp"
#endif
#include "core/log.hpp"

// Public log levels must match the internal ones
static_assert(REXAPIS_LOG_LEVEL_DEBUG == static_cast<int>(rexapis::log::Level::kDebug));
static_assert(REXAPIS_LOG_LEVEL_INFO == static_cast<int>(rexapis::log::Level::kInfo));
static_assert(REXAPIS_LOG_LEVEL_NOTICE == static_cast<int>(rexapis::log::Level::kNotice));
static_assert(REXAPIS_LOG_LEVEL_WARNING == static_cast<int>(rexapis::log::Level::kWarning));
static_assert(REXAPIS_LOG_LEVEL_ERROR == static_cast<int>(rexapis::log::Level::kError));
static_assert(REXAPIS_LOG_LEVEL_FATAL == static_cast<int>(rexapis::log::Level::kFatal));

///
/// @brief   Client; immutable settings for one QC endpoint.
///
struct rexapis_client {
    uint32_t qcType;                    ///< QC type.
    std::string baseUrl;                ///< Base URL.
    std::string defaultToken;           ///< Token used when a call passes NULL.
    std::chrono::milliseconds timeout;  ///< HTTP request timeout.
    std::string slurmSystem;            ///< Slurm system name; empty for other QC types.
};

namespace {

/// @brief   Default HTTP request timeout.
constexpr std::chrono::milliseconds kDefaultTimeout{30000};

///
/// @brief   Convert a C string to std::string.
///
/// @param[in]     s          A C string or NULL.
///
/// @return  The string, or empty for NULL.
///
std::string NullToEmpty(const char *s) {
    return s != nullptr ? s : "";
}

///
/// @brief   Convert an error code to REXAPIS_RESULT_*.
///
/// @param[in]     code       An error code.
///
/// @return  The corresponding REXAPIS_RESULT_* value.
///
int ToResultCode(rexapis::ErrorCode code) {
    switch (code) {
        case rexapis::ErrorCode::kInvalidArgs: {
            return REXAPIS_RESULT_INVALID_ARGS;
        }
        case rexapis::ErrorCode::kUnsupported: {
            return REXAPIS_RESULT_UNSUPPORTED;
        }
        case rexapis::ErrorCode::kInvalidJson: {
            return REXAPIS_RESULT_INVALID_JSON;
        }
        case rexapis::ErrorCode::kTransport: {
            return REXAPIS_RESULT_RUNTIME_ERROR;
        }
        case rexapis::ErrorCode::kHttp: {
            return REXAPIS_RESULT_RUNTIME_ERROR;
        }
        case rexapis::ErrorCode::kInternal: {
            return REXAPIS_RESULT_ANY_FAILURES;
        }
    }
    return REXAPIS_RESULT_ANY_FAILURES;
}

///
/// @brief   Convert a job status to REXAPIS_JOB_STATUS_*.
///
/// @param[in]     status     A normalized job status.
///
/// @return  The corresponding REXAPIS_JOB_STATUS_* value.
///
uint32_t ToJobStatusCode(rexapis::JobStatus status) {
    switch (status) {
        case rexapis::JobStatus::kUnknown: {
            return REXAPIS_JOB_STATUS_UNKNOW;
        }
        case rexapis::JobStatus::kRunning: {
            return REXAPIS_JOB_STATUS_RUNNING;
        }
        case rexapis::JobStatus::kSucceeded: {
            return REXAPIS_JOB_STATUS_SUCCEEDED;
        }
        case rexapis::JobStatus::kFailed: {
            return REXAPIS_JOB_STATUS_FAILED;
        }
        case rexapis::JobStatus::kCancelled: {
            return REXAPIS_JOB_STATUS_CANCELLED;
        }
    }
    return REXAPIS_JOB_STATUS_UNKNOW;
}

///
/// @brief   Copy a string into a malloc-ed C string.
///
/// @param[in]     src        A source string.
/// @param[out]    out        A malloc-ed copy; the caller frees it.
/// @param[out]    out_len    A length of the copy, or NULL not to receive it.
///
/// @retval REXAPIS_RESULT_OK          Succeeded.
/// @retval REXAPIS_RESULT_NO_MEMORY   Failed, no memory.
///
int CopyOut(const std::string& src, char **out, size_t *out_len) {
    *out = static_cast<char*>(std::malloc(src.size() + 1));
    if (*out == nullptr) {
        return REXAPIS_RESULT_NO_MEMORY;
    }

    std::memcpy(*out, src.c_str(), src.size() + 1);

    if (out_len != nullptr) {
        *out_len = src.size();
    }

    return REXAPIS_RESULT_OK;
}

///
/// @brief   Format the call arguments common to all logs.
///
/// @param[in]     qc_type    A QC type.
/// @param[in]     qc_job_id  A QC job ID, or NULL.
///
/// @return  "qc_type=N[, qc_job_id=J]".
///
std::string FormatArgs(uint32_t qc_type, const char *qc_job_id) {
    std::string text = "qc_type=" + std::to_string(qc_type);
    if (qc_job_id != nullptr) {
        text += ", qc_job_id=" + std::string(qc_job_id);
    }
    return text;
}

///
/// @brief   Format the client options logged by rexapis_client_create().
///
/// @param[in]     opts       Client options, or NULL.
///
/// @return  ", base_url=U, timeout_msec=N, slurm_system=S", or empty for NULL.
///
/// @details The base URL is logged only here; later logs omit it.
///
std::string FormatClientOptions(const rexapis_client_options_t *opts) {
    if (opts == nullptr) {
        return "";
    }
    return ", base_url=" + NullToEmpty(opts->base_url) + ", timeout_msec=" + std::to_string(opts->timeout_msec) +
           ", slurm_system=" + NullToEmpty(opts->slurm_system);
}

///
/// @brief   Format the submission request logged by rexapis_submit_job().
///
/// @param[in]     req        A submission request, or NULL.
///
/// @return  ", circuit_fmt=F, shots=S, transpiler=T, qprogram_len=N", or empty for NULL.
///
/// @details qprogram and remark are not logged.
///
std::string FormatSubmitRequest(const rexapis_submit_request_t *req) {
    if (req == nullptr) {
        return "";
    }
    return ", circuit_fmt=" + std::to_string(req->circuit_fmt) + ", shots=" + std::to_string(req->shots) +
           ", transpiler=" + std::to_string(req->transpiler) +
           ", qprogram_len=" + std::to_string(req->qprogram != nullptr ? std::strlen(req->qprogram) : 0);
}

///
/// @brief   Format the message of an error without the QC job ID.
///
/// @param[in]     error      An error.
///
/// @return  `Failed to <operation>: message`, or the message if no stage.
///
/// @details `<operation>` is the name used by the original implementation (e.g. "SubmitJob").
///
std::string FormatErrorMessage(const rexapis::Error& error) {
    static const std::pair<const char*, const char*> kOperations[] = {
        {"prepare", "SubmitJob"},
        {"register", "RegisterJob"},
        {"upload", "UploadJob"},
        {"submit", "SubmitJob"},
        {"status", "GetJobStatus"},
        {"result", "GetJobResult"},
        {"cancel", "CancelJob"},
        {"delete", "DeleteJob"},
        {"backend_info", "GetBackendInfo"},
    };

    if (error.stage.empty()) {
        return error.message;
    }

    std::string operation = error.stage;
    for (const auto& [stage, name] : kOperations) {
        if (error.stage == stage) {
            operation = name;
            break;
        }
    }
    return "Failed to " + operation + ": " + error.message;
}

///
/// @brief   Format the error message written to the log.
///
/// @param[in]     error      An error.
///
/// @return  FormatErrorMessage() plus ` (qc_job_id=J)` if set.
///
std::string FormatErrorLogMessage(const rexapis::Error& error) {
    std::string msg = FormatErrorMessage(error);
    if (!error.qcJobId.empty()) {
        msg += " (qc_job_id=" + error.qcJobId + ")";
    }
    return msg;
}

///
/// @brief   Make the HTTP client options shared by all backends.
///
/// @param[in]     timeout    An HTTP request timeout.
///
/// @return  The options (set proxyUrl etc. here).
///
rexapis::http::ClientOptions MakeClientOptions(std::chrono::milliseconds timeout) {
    rexapis::http::ClientOptions options;
    options.timeout = timeout;
    options.proxyUrl = "";   // empty means no proxy
    return options;
}

///
/// @brief   Create an OQTOPUS backend.
///
/// @param[in]     cli        A client.
///
/// @return  A backend using the default HTTP client.
///
std::unique_ptr<rexapis::Backend> CreateOqtopusBackend(const rexapis_client& cli) {
    return std::make_unique<rexapis::oqtopus::OqtopusBackend>(
        cli.baseUrl, rexapis::http::CreateDefaultClient(MakeClientOptions(cli.timeout)));
}

///
/// @brief   Create a Slurm backend.
///
/// @param[in]     cli        A client.
///
/// @return  A backend using the default HTTP client, object store and the settings of the client's
///          Slurm system, or ErrorCode::kInvalidArgs for an unknown system.
///
rexapis::Result<std::unique_ptr<rexapis::Backend>> CreateSlurmBackend(const rexapis_client& cli) {
    auto sysSettings = rexapis::slurm::FindSystemSettings(cli.slurmSystem);
    if (!sysSettings) {
        return std::move(sysSettings).error();
    }

    std::shared_ptr<rexapis::object_store::Store> store;  // none if the system has no object storage
    if (sysSettings->storage) {
        store = rexapis::object_store::CreateDefaultStore(sysSettings->storage->connection);
    }

    return std::unique_ptr<rexapis::Backend>(std::make_unique<rexapis::slurm::SlurmBackend>(
        cli.baseUrl, rexapis::http::CreateDefaultClient(MakeClientOptions(cli.timeout)), std::move(store),
        std::move(*sysSettings)));
}

#ifdef REXAPIS_WITH_IBM_DACC
///
/// @brief   Create an IBM DACC backend.
///
/// @param[in]     cli        A client; the base URL is an endpoint URL of the Quantum System API.
///
/// @return  A backend using quantum-system-client and the default settings.
///
std::unique_ptr<rexapis::Backend> CreateIbmDaccBackend(const rexapis_client& cli) {
    return std::make_unique<rexapis::ibm_dacc::IbmDaccBackend>(
        cli.baseUrl, rexapis::ibm_dacc::DefaultQuantumSystemFactory(), rexapis::ibm_dacc::DefaultJobStorageFactory());
}
#endif

///
/// @brief   Create the backend of a client.
///
/// @param[in]     cli        A client.
///
/// @return  A backend, or ErrorCode::kUnsupported for an unknown QC type.
///
rexapis::Result<std::unique_ptr<rexapis::Backend>> CreateBackend(const rexapis_client& cli) {
    switch (cli.qcType) {
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN:
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_USER_TOKEN:
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN: {
            return CreateOqtopusBackend(cli);
        }
        case REXAPIS_QC_TYPE_SLURM_REST: {
            return CreateSlurmBackend(cli);
        }
#ifdef REXAPIS_WITH_IBM_DACC
        case REXAPIS_QC_TYPE_IBM_DACC: {
            return CreateIbmDaccBackend(cli);
        }
#endif
    }
    return rexapis::MakeError(rexapis::ErrorCode::kUnsupported, "",
                              "Unsupported QC type: " + std::to_string(cli.qcType));
}

///
/// @brief   Whether a QC type is supported by this build.
///
/// @param[in]     qc_type    A QC type.
///
/// @return  true if CreateBackend() accepts the QC type.
///
bool IsSupportedQcType(uint32_t qc_type) {
    switch (qc_type) {
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN:
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_USER_TOKEN:
        case REXAPIS_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN:
        case REXAPIS_QC_TYPE_SLURM_REST: {
            return true;
        }
#ifdef REXAPIS_WITH_IBM_DACC
        case REXAPIS_QC_TYPE_IBM_DACC: {
            return true;
        }
#endif
    }
    return false;
}

///
/// @brief   Create an operation context.
///
/// @param[in]     cli        A client.
/// @param[in]     token      An API token, or NULL for the default token of the client.
///
/// @return  The context.
///
rexapis::OperationContext MakeContext(const rexapis_client& cli, const char *token) {
    return rexapis::OperationContext{rexapis::Credentials{token != nullptr ? std::string(token) : cli.defaultToken}};
}

///
/// @brief   Export an error as error details and log it.
///
/// @param[in]     error      An error.
/// @param[in]     func       The API function name.
/// @param[in]     args       The call arguments from FormatArgs().
/// @param[out]    err        Created error details, or NULL not to export them; kept if *err is not NULL.
///
/// @return  REXAPIS_RESULT_* for the error, or REXAPIS_RESULT_NO_MEMORY (*err is not set).
///
/// @details Logs `<fn> failed: result=R, <args>[, http_status=S][, request=METHOD URL][, detail=D]: <msg>`.
///          Never throws.
///
int ExportErrorDetail(const rexapis::Error& error, const char *func, const std::string& args,
                      rexapis_error_t **err) noexcept {
    const int code = ToResultCode(error.code);
    try {
        std::string log = std::string(func) + " failed: result=" + std::to_string(code) + ", " + args;
        if (error.httpStatus != 0) {
            log += ", http_status=" + std::to_string(error.httpStatus);
        }

        if (!error.request.empty()) {
            log += ", request=" + error.request;
        }

        if (!error.detail.empty()) {
            log += ", detail=" + error.detail;
        }

        REXAPIS_LOG_ERROR(log + ": " + FormatErrorLogMessage(error));

        if (err == nullptr || *err != nullptr) {
            // Do not overwrite the caller's error details
            return code;
        }

        auto *detail = static_cast<rexapis_error_t*>(std::calloc(1, sizeof(rexapis_error_t)));
        if (detail == nullptr) {
            REXAPIS_LOG_ERROR(std::string(func) + " failed: out of memory while creating err");
            return REXAPIS_RESULT_NO_MEMORY;
        }

        detail->code = code;
        detail->http_status = error.httpStatus;
        if (CopyOut(FormatErrorMessage(error), &detail->message, nullptr) != REXAPIS_RESULT_OK ||
            (!error.qcJobId.empty() && CopyOut(error.qcJobId, &detail->qc_job_id, nullptr) != REXAPIS_RESULT_OK)) {
            rexapis_error_destroy(detail);
            REXAPIS_LOG_ERROR(std::string(func) + " failed: out of memory while creating err");
            return REXAPIS_RESULT_NO_MEMORY;
        }

        *err = detail;
        return code;
    } catch (...) {
        // Only allocation can fail here
        return REXAPIS_RESULT_NO_MEMORY;
    }
}

///
/// @brief   Whether an error output already holds error details.
///
/// @param[in]     err        An error output, or NULL.
///
/// @return  true if *err is not NULL; it must not be overwritten.
///
bool IsErrorInUse(rexapis_error_t **err) {
    return err != nullptr && *err != nullptr;
}

///
/// @brief   Convert the exception being handled to an error.
///
/// @param[in]     func       The API function name.
///
/// @return  An ErrorCode::kInternal error: `Failed to <function words>: <what>` as in the original implementation.
///
/// @details Call only inside a catch block. May throw std::bad_alloc.
///
rexapis::Error CurrentExceptionError(const char *func) {
    std::string what = "unknown exception";
    try {
        throw;
    } catch (const std::exception& e) {
        what = e.what();
    } catch (...) {
    }

    // "rexapis_submit_job" -> "submit job", as in the original messages
    std::string operation = func;
    const std::string prefix = "rexapis_";
    if (operation.compare(0, prefix.size(), prefix) == 0) {
        operation.erase(0, prefix.size());
    }

    std::replace(operation.begin(), operation.end(), '_', ' ');

    return rexapis::MakeError(rexapis::ErrorCode::kInternal, "", "Failed to " + operation + ": " + what);
}

///
/// @brief   Export the exception being handled as error details and log it.
///
/// @param[in]     func       The API function name.
/// @param[in]     args       The call arguments from FormatArgs(), or empty.
/// @param[out]    err        Created error details, or NULL; kept if *err is not NULL.
///
/// @return  REXAPIS_RESULT_* for ErrorCode::kInternal, or REXAPIS_RESULT_NO_MEMORY.
///
/// @details Call only inside a catch block. Never throws.
///
int ExportCurrentExceptionDetail(const char *func, const std::string& args, rexapis_error_t **err) noexcept {
    rexapis::Error error;
    try {
        error = CurrentExceptionError(func);
    } catch (...) {
        // Only allocation can fail here
        return REXAPIS_RESULT_NO_MEMORY;
    }
    return ExportErrorDetail(error, func, args, err);
}

///
/// @brief   Export an invalid argument error as error details and log it.
///
/// @param[in]     message    A message.
/// @param[in]     func       The API function name.
/// @param[in]     args       The call arguments from FormatArgs().
/// @param[out]    err        Created error details, or NULL; kept if *err is not NULL.
///
/// @return  REXAPIS_RESULT_INVALID_ARGS, or REXAPIS_RESULT_NO_MEMORY.
///
int ExportInvalidArgs(const char *message, const char *func, const std::string& args,
                      rexapis_error_t **err) noexcept {
    try {
        return ExportErrorDetail(rexapis::MakeError(rexapis::ErrorCode::kInvalidArgs, "", message), func, args, err);
    } catch (...) {
        return ExportCurrentExceptionDetail(func, args, err);
    }
}

///
/// @brief   Export a string output to the C caller.
///
/// @param[in]     value      An output value.
/// @param[in]     func       The API function name.
/// @param[out]    out        A malloc-ed copy of the value.
/// @param[out]    out_len    A length of the copy, or NULL not to receive it.
///
/// @return  REXAPIS_RESULT_OK, or REXAPIS_RESULT_NO_MEMORY.
///
/// @details Must be the last step of a call; it must not be followed by anything that can throw.
///
int ExportOutput(const std::string& value, const char *func, char **out, size_t *out_len) noexcept {
    if (CopyOut(value, out, out_len) != REXAPIS_RESULT_OK) {
        try {
            REXAPIS_LOG_ERROR(std::string(func) + " failed: out of memory while copying output");
        } catch (...) {
            // Logging must not change the result returned to the C caller
        }
        return REXAPIS_RESULT_NO_MEMORY;
    }
    return REXAPIS_RESULT_OK;
}

///
/// @brief   Export a job status to the C caller.
///
/// @param[in]     state          A job status.
/// @param[in]     func           The API function name.
/// @param[out]    status         A normalized status.
/// @param[out]    qc_status      A malloc-ed QC status string, or NULL not to export it.
///
/// @return  REXAPIS_RESULT_OK, or REXAPIS_RESULT_NO_MEMORY; status is set only on success.
///
int ExportStatus(const rexapis::StatusOut& state, const char *func, uint32_t *status, char **qc_status) noexcept {
    if (qc_status != nullptr) {
        const int rc = ExportOutput(state.qcStatus, func, qc_status, nullptr);
        if (rc != REXAPIS_RESULT_OK) {
            return rc;
        }
    }

    *status = ToJobStatusCode(state.status);

    return REXAPIS_RESULT_OK;
}

}  // namespace

void rexapis_set_log_handler(rexapis_log_handler_t handler) {
    rexapis::log::SetHandler(handler);
}

const char *rexapis_job_status_name(uint32_t status) {
    switch (status) {
        case REXAPIS_JOB_STATUS_UNKNOW: {
            return "UNKNOW";
        }
        case REXAPIS_JOB_STATUS_RUNNING: {
            return "RUNNING";
        }
        case REXAPIS_JOB_STATUS_SUCCEEDED: {
            return "SUCCEEDED";
        }
        case REXAPIS_JOB_STATUS_FAILED: {
            return "FAILED";
        }
        case REXAPIS_JOB_STATUS_CANCELLED: {
            return "CANCELLED";
        }
    }
    return "UNKNOW";
}

int rexapis_client_create(const rexapis_client_options_t *opts, rexapis_client_t **cli, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(opts != nullptr ? opts->qc_type : 0, nullptr);

        REXAPIS_LOG_DEBUG(std::string(__func__) + " request: " + args + FormatClientOptions(opts));

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }
        if (opts == nullptr || cli == nullptr) {
            return ExportInvalidArgs("opts and cli must not be NULL", __func__, args, err);
        }

        if (!IsSupportedQcType(opts->qc_type)) {
            return ExportErrorDetail(rexapis::MakeError(rexapis::ErrorCode::kUnsupported, "",
                                                        "Unsupported QC type: " + std::to_string(opts->qc_type)),
                                     __func__, args, err);
        }

        const std::string slurmSystem = NullToEmpty(opts->slurm_system);
        if (opts->qc_type == REXAPIS_QC_TYPE_SLURM_REST) {
            auto sysSettings = rexapis::slurm::FindSystemSettings(slurmSystem);
            if (!sysSettings) {
                return ExportErrorDetail(sysSettings.error(), __func__, args, err);
            }
        }

        const auto timeout = opts->timeout_msec != 0 ? std::chrono::milliseconds(opts->timeout_msec) : kDefaultTimeout;
        *cli = new rexapis_client{opts->qc_type, NullToEmpty(opts->base_url), NullToEmpty(opts->default_token), timeout,
                                  slurmSystem};

        return REXAPIS_RESULT_OK;
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

void rexapis_client_destroy(rexapis_client_t *cli) {
    delete cli;
}

void rexapis_error_destroy(rexapis_error_t *err) {
    if (err == nullptr) {
        return;
    }
    std::free(err->qc_job_id);
    std::free(err->message);
    std::free(err);
}

int rexapis_submit_job(rexapis_client_t *cli, const char *token, const rexapis_submit_request_t *req,
                       char **qc_job_id, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, nullptr);

        REXAPIS_LOG_INFO(std::string(__func__) + " request: " + args + FormatSubmitRequest(req));

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || req == nullptr || qc_job_id == nullptr) {
            return ExportInvalidArgs("cli, req and qc_job_id must not be NULL", __func__, args, err);
        }

        if (req->qprogram == nullptr) {
            return ExportInvalidArgs("qprogram must not be NULL", __func__, args, err);
        }

        rexapis::SubmitInput input{req->qprogram, req->circuit_fmt,
                                   req->shots, req->transpiler,
                                   NullToEmpty(req->remark), NullToEmpty(req->account)};

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        auto result = (*backend)->Submit(MakeContext(*cli, token), input);
        if (!result) {
            return ExportErrorDetail(result.error(), __func__, args, err);
        }

        REXAPIS_LOG_INFO(std::string(__func__) + " response: " + args + ", qc_job_id=" + *result);

        return ExportOutput(*result, __func__, qc_job_id, nullptr);
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

int rexapis_get_job_status(rexapis_client_t *cli, const char *token, const char *qc_job_id,
                           uint32_t *status, char **qc_status, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, qc_job_id);

        REXAPIS_LOG_DEBUG(std::string(__func__) + " request: " + args);

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || qc_job_id == nullptr || status == nullptr) {
            return ExportInvalidArgs("cli, qc_job_id and status must not be NULL", __func__, args, err);
        }

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        auto state = (*backend)->GetStatus(MakeContext(*cli, token), qc_job_id);
        if (!state) {
            return ExportErrorDetail(state.error(), __func__, args, err);
        }

        if (state->status == rexapis::JobStatus::kUnknown) {
            REXAPIS_LOG_WARNING(std::string(__func__) + " unmapped QC status: " + args +
                                ", qc_status=" + state->qcStatus);
        }

        REXAPIS_LOG_DEBUG(std::string(__func__) + " response: " + args +
                          ", status=" + rexapis_job_status_name(ToJobStatusCode(state->status)) +
                          ", qc_status=" + state->qcStatus);

        return ExportStatus(*state, __func__, status, qc_status);
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

int rexapis_get_job_result(rexapis_client_t *cli, const char *token, const char *qc_job_id,
                           char **result, size_t *result_len, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, qc_job_id);

        REXAPIS_LOG_INFO(std::string(__func__) + " request: " + args);

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || qc_job_id == nullptr || result == nullptr) {
            return ExportInvalidArgs("cli, qc_job_id and result must not be NULL", __func__, args, err);
        }

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        auto value = (*backend)->GetResult(MakeContext(*cli, token), qc_job_id);
        if (!value) {
            return ExportErrorDetail(value.error(), __func__, args, err);
        }

        // Result content is not logged
        REXAPIS_LOG_INFO(std::string(__func__) + " response: " + args +
                         ", result_len=" + std::to_string(value->size()));

        return ExportOutput(*value, __func__, result, result_len);
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

int rexapis_cancel_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, qc_job_id);

        REXAPIS_LOG_INFO(std::string(__func__) + " request: " + args);

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || qc_job_id == nullptr) {
            return ExportInvalidArgs("cli and qc_job_id must not be NULL", __func__, args, err);
        }

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        auto result = (*backend)->Cancel(MakeContext(*cli, token), qc_job_id);
        if (!result) {
            return ExportErrorDetail(result.error(), __func__, args, err);
        }

        REXAPIS_LOG_INFO(std::string(__func__) + " response: " + args);

        return REXAPIS_RESULT_OK;
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

int rexapis_delete_job(rexapis_client_t *cli, const char *token, const char *qc_job_id, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, qc_job_id);

        REXAPIS_LOG_INFO(std::string(__func__) + " request: " + args);

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || qc_job_id == nullptr) {
            return ExportInvalidArgs("cli and qc_job_id must not be NULL", __func__, args, err);
        }

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        auto result = (*backend)->Delete(MakeContext(*cli, token), qc_job_id);
        if (!result) {
            return ExportErrorDetail(result.error(), __func__, args, err);
        }

        REXAPIS_LOG_INFO(std::string(__func__) + " response: " + args);

        return REXAPIS_RESULT_OK;
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}

int rexapis_get_backend_info(rexapis_client_t *cli, const char *token, uint32_t kind,
                             char **info, size_t *info_len, rexapis_error_t **err) {
    std::string args;  // filled first so every log has the arguments
    try {
        args = FormatArgs(cli != nullptr ? cli->qcType : 0, nullptr);

        REXAPIS_LOG_DEBUG(std::string(__func__) + " request: " + args + ", kind=" + std::to_string(kind));

        if (IsErrorInUse(err)) {
            // Do not overwrite the caller's error details
            return ExportInvalidArgs("*err must be NULL", __func__, args, nullptr);
        }

        if (cli == nullptr || info == nullptr) {
            return ExportInvalidArgs("cli and info must not be NULL", __func__, args, err);
        }

        if (kind != REXAPIS_BACKEND_INFO_CONFIGURATION && kind != REXAPIS_BACKEND_INFO_PROPERTIES) {
            return ExportErrorDetail(rexapis::MakeError(rexapis::ErrorCode::kInvalidArgs, "backend_info",
                                                        "Invalid backend info kind: " + std::to_string(kind)),
                                     __func__, args, err);
        }

        auto backend = CreateBackend(*cli);
        if (!backend) {
            return ExportErrorDetail(backend.error(), __func__, args, err);
        }

        const auto infoKind = kind == REXAPIS_BACKEND_INFO_PROPERTIES ? rexapis::BackendInfoKind::kProperties
                                                                      : rexapis::BackendInfoKind::kConfiguration;
        auto value = (*backend)->GetBackendInfo(MakeContext(*cli, token), infoKind);
        if (!value) {
            return ExportErrorDetail(value.error(), __func__, args, err);
        }

        // Information content is not logged
        REXAPIS_LOG_DEBUG(std::string(__func__) + " response: " + args + ", info_len=" + std::to_string(value->size()));

        return ExportOutput(*value, __func__, info, info_len);
    } catch (...) {
        return ExportCurrentExceptionDetail(__func__, args, err);
    }
}
