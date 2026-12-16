#ifndef REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_
#define REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_

///
/// @file    slurm_job.hpp
/// @brief   Slurm job JSON parsing and per-job environment (no I/O).
///

#include <cstddef>
#include <cstdint>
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
/// @brief   Build per-job environment variables for BuildSubmitBody's jobEnv.
///
/// @param[in]     sysSettings  Settings of the target Slurm system (bucketUrl).
/// @param[in]     parsedJob    A parsed job.
/// @param[in]     shots        Number of shots.
///
/// @return  SQC_FORMAT, SQC_SHOTS, SQC_SOURCE and SQC_BUCKET_URL as "NAME=value", in this order.
///
std::vector<std::string> BuildJobEnv(const SystemSettings& sysSettings, const ParsedJobJson& parsedJob,
                                     std::uint32_t shots);

}  // namespace rexapis::slurm

#endif // REXAPIS_BACKENDS_SLURM_SLURM_JOB_HPP_
