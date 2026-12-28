#ifndef REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_
#define REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_

///
/// @file    slurm_job.hpp
/// @brief   Slurm job JSON parsing and per-job environment (no I/O).
///

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "backends/slurm/slurm_config.hpp"
#include "core/result.hpp"

namespace rexapis::slurm {

/// @brief   Maximum size of "program.source" in bytes.
constexpr std::size_t kMaxSourceBytes = 64 * 1024;

///
/// @brief   A job parsed from the user's JSON.
///
struct ParsedJobJson {
    std::string format;           ///< "program.format".
    std::string source;           ///< "program.source".
    ResourceRequest resourceReq;  ///< Format defaults overridden by "resources.<system>".
};

///
/// @brief   Parse and validate the user's job JSON.
///
/// @details Expected form:
/// {"version": 1, "program": {"format": "...", "source": "..."}, "resources": {"<system>": {...}}}.
/// Unknown top-level keys and blocks of other systems are ignored.
///
/// @param[in]     sysSettings  Settings of the target Slurm system (name, formats, resourceKeys).
/// @param[in]     qprogram     The user's job JSON.
///
/// @return  The parsed job, or ErrorCode::kInvalidArgs with the submit stage naming the key.
///
Result<ParsedJobJson> ParseJobJson(const SystemSettings& sysSettings, std::string_view qprogram);

///
/// @brief   Build the object name of an uploaded input.
///
/// @param[in]     id         A unique ID (e.g. a UUID).
/// @param[in]     format     An accepted "program.format".
///
/// @return  "inputs/<id>.<format>".
///
std::string InputObjectName(const std::string& id, const std::string& format);

///
/// @brief   Build per-job environment variables for BuildSubmitBody's jobEnv.
///
/// @param[in]     sysSettings  Settings of the target Slurm system (storage).
/// @param[in]     parsedJob    A parsed job.
/// @param[in]     shots        Number of shots.
/// @param[in]     inputObject  Object name of the uploaded input, or std::nullopt to pass the source itself.
/// @param[in]     caCert       CA certificates in PEM for the object storage, or empty for the default CAs.
///
/// @return  "NAME=value" in this order: SQC_FORMAT, SQC_SHOTS, SQC_INPUT_OBJECT if inputObject is set
///          (else SQC_SOURCE), and if sysSettings.storage is set, SQC_OBJECT_STORAGE_ENDPOINT
///          ("http(s)://host:port"), SQC_OBJECT_STORAGE_REGION, SQC_OBJECT_STORAGE_BUCKET,
///          SQC_OBJECT_STORAGE_ACCESS_KEY, SQC_OBJECT_STORAGE_SECRET_KEY, and
///          SQC_OBJECT_STORAGE_CA_CERT if caCert is not empty.
///          The values are not checked; see HasRequiredObjectStorageValues().
///
/// @note    The result holds credentials; do not log it.
///
std::vector<std::string> BuildJobEnv(const SystemSettings& sysSettings, const ParsedJobJson& parsedJob,
                                     std::uint32_t shots,
                                     const std::optional<std::string>& inputObject = std::nullopt,
                                     const std::string& caCert = "");

}  // namespace rexapis::slurm

#endif // REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_
