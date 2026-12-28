#ifndef REXAPIS_BACKENDS_SLURM_SLURM_CONFIG_HPP_
#define REXAPIS_BACKENDS_SLURM_SLURM_CONFIG_HPP_

///
/// @file    slurm_config.hpp
/// @brief   Compile-time settings of the Slurm backend.
///
/// @details Moved as is from SlurmJobRestClient and MinioClient.
/// Set values before compiling.
///

#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/object_store.hpp"
#include "core/result.hpp"

namespace rexapis::slurm {

///
/// @brief   How the token is sent to slurmrestd.
///
enum class TokenHeader {
    kSlurmUserToken,  ///< X-SLURM-USER-TOKEN: <token> (slurmrestd itself).
    kBearer,          ///< Authorization: Bearer <token> (a gateway in front of slurmrestd).
};

}  // namespace rexapis::slurm

namespace rexapis::slurm::rccs_cloud {

// System
constexpr const char* kName   = "rccs_cloud";  ///< System name; key of "resources.<name>" in the job JSON.
constexpr const char* kFormat = "qasm";        ///< Accepted "program.format".

// REST API
constexpr TokenHeader kTokenHeader = TokenHeader::kSlurmUserToken;  ///< Header carrying the token.

// Slurm job
constexpr const char* kPartition               = "";                         ///< Slurm partition.
constexpr const char* kCurrentWorkingDirectory = "";                         ///< Job working directory.
constexpr const char* kJobName                 = "REX REST JOB";             ///< Job name.
constexpr const char* kStandardOutput          = "results/myjob-%j.stdout";  ///< Standard output path.
constexpr const char* kStandardError           = "results/myjob-%j.stderr";  ///< Standard error path.

/// @brief   Job environment variables.
constexpr const char* kEnvironment[] = {"PATH=/usr/bin:/usr/local/bin",
                                        "PYTHONPATH=$PYTHONPATH:site-packages/"};

/// @brief   Job script; user values are passed as SQC_* environment variables, not embedded.
constexpr const char* kScript = R"(#!/bin/bash
srun python3 sim.py --shots="$SQC_SHOTS" --path="results/result-$SLURM_JOB_ID.json" -- "$SQC_SOURCE"
)";

// Result
constexpr bool kDownload        = true;  ///< Return content (true) or location (false).
constexpr bool kReadLocalResult = true;  ///< Read {dir}/results/ before the object store.

// Object storage (S3 compatible); also passed to the job as SQC_OBJECT_STORAGE_* variables
constexpr bool        kUseObjectStorage       = false;  ///< No object storage; results are read locally.
constexpr const char* kObjectStorageHost      = "";     ///< Host name and port only.
constexpr bool        kObjectStorageHttps     = false;  ///< Whether the object storage uses HTTPS.
constexpr const char* kObjectStorageRegion    = "";     ///< Region.
constexpr const char* kObjectStorageAccessKey = "";     ///< Access key; used by rex-apis and given to the job.
constexpr const char* kObjectStorageSecretKey = "";     ///< Secret key; used by rex-apis and given to the job.
constexpr const char* kObjectStorageBucket    = "";     ///< Bucket holding results.

}  // namespace rexapis::slurm::rccs_cloud

namespace rexapis::slurm::roquo {

// System
constexpr const char* kName       = "roquo";  ///< System name; key of "resources.<name>" in the job JSON.
constexpr const char* kQcxFormat  = "qcx";    ///< Accepted "program.format" for QCX.
constexpr const char* kQasmFormat = "qasm";   ///< Accepted "program.format" for OpenQASM.

/// @brief   Keys accepted in "resources.roquo".
constexpr const char* kResourceKeys[] = {"nodes", "gres", "ntasks-per-node", "cpus-per-task"};

// REST API
constexpr TokenHeader kTokenHeader = TokenHeader::kBearer;  ///< Header carrying the token (required by the gateway).

// Slurm job
constexpr const char*   kPartition               = "roquo";                    ///< Slurm partition.
constexpr const char*   kQos                     = "normal";                   ///< Slurm QOS.
constexpr std::uint32_t kTimeLimitMinutes        = 4320;                       ///< Time limit (3 days).
constexpr const char*   kCurrentWorkingDirectory = "";                         ///< Job working directory.
constexpr const char*   kJobName                 = "REX REST JOB";             ///< Job name (tentative).
constexpr const char*   kStandardOutput          = "results/myjob-%j.stdout";  ///< Stdout path (tentative).
constexpr const char*   kStandardError           = "results/myjob-%j.stderr";  ///< Stderr path (tentative).
constexpr const char*   kWrapperPath             = "";                         ///< Wrapper run by the job.

/// @brief   Job environment variables (tentative).
constexpr const char* kEnvironment[] = {"PATH=/usr/bin:/bin"};

// Result
constexpr bool kDownload        = true;   ///< Return content (true) or location (false).
constexpr bool kReadLocalResult = false;  ///< Results are read only from the object store.

// Object storage (S3 compatible); also passed to the job as SQC_OBJECT_STORAGE_* variables
constexpr bool        kUseObjectStorage       = true;   ///< Results are read only from the object storage.
constexpr const char* kObjectStorageHost      = "";     ///< Host name and port only.
constexpr bool        kObjectStorageHttps     = false;  ///< Whether the object storage uses HTTPS.
constexpr const char* kObjectStorageRegion    = "";     ///< Region.
constexpr const char* kObjectStorageAccessKey = "";     ///< Access key; used by rex-apis and given to the job.
constexpr const char* kObjectStorageSecretKey = "";     ///< Secret key; used by rex-apis and given to the job.
constexpr const char* kObjectStorageBucket    = "";     ///< Bucket holding results.
/// @brief   PEM file of a private CA on the machine running rex-apis; empty for a storage with a public CA.
/// @details rex-apis trusts only this file, and the job gets its content as SQC_OBJECT_STORAGE_CA_CERT.
constexpr const char* kObjectStorageCaCertFile = "";

}  // namespace rexapis::slurm::roquo

namespace rexapis::slurm {

///
/// @brief   Resources requested by the user for one job.
///
/// @details Built from "resources.<system>" in the job JSON. A field left as std::nullopt
/// is not sent, so Slurm (or the partition) default applies.
/// The struct holds the union of fields used by all systems; which fields a user may set
/// is decided by SystemSettings::resourceKeys (R-CCS Cloud: none, ROQUO: all four).
/// tasksPerNode and cpusPerTask are also sent as SLURM_* variables in the job environment
/// for srun, because a job submitted through slurmrestd does not get them from sbatch.
///
struct ResourceRequest {
    std::optional<std::uint32_t> nodes;         ///< Node count (sbatch --nodes); sent as "nodes" string. Ranges are not supported.
    std::optional<std::uint32_t> gres;          ///< GPUs per node (sbatch --gres=gpu:N); sent as "tres_per_node" "gres/gpu:N".
                                                ///< Assumes the GRES name "gpu" without a type.
    std::optional<std::uint32_t> tasksPerNode;  ///< Tasks per node (sbatch --ntasks-per-node); sent as "tasks_per_node".
    std::optional<std::uint32_t> cpusPerTask;   ///< CPUs per task (sbatch --cpus-per-task); sent as "cpus_per_task".
};

namespace roquo {

/// @brief   Default resources of "qcx": nodes, gres, ntasks-per-node, cpus-per-task.
constexpr ResourceRequest kQcxDefaults{1, 1, 1, 36};
/// @brief   Default resources of "qasm": nodes, gres, ntasks-per-node, cpus-per-task.
constexpr ResourceRequest kQasmDefaults{1, 4, 4, 36};

}  // namespace roquo

///
/// @brief   A program format accepted by a system and its default resources.
///
struct FormatDefaults {
    std::string format;           ///< Value of "program.format".
    ResourceRequest defaults;     ///< Used for fields the user leaves out.
};

///
/// @brief   Object storage settings of one Slurm system.
///
/// @details rex-apis reads results with connection; the job gets the same connection and
/// bucket, including the keys, as SQC_OBJECT_STORAGE_* variables (see BuildJobEnv).
///
struct ObjectStorageSettings {
    object_store::Options connection;  ///< Endpoint and keys, shared by rex-apis and the job;
                                       ///< passed to CreateDefaultStore.
    std::string bucket;                ///< Bucket holding results.
};

///
/// @brief   Whether the object storage settings have all required values.
///
/// @param[in]     storage    Object storage settings.
///
/// @return  true if the host, bucket, access key and secret key are not empty (region may be empty).
///
bool HasRequiredObjectStorageValues(const ObjectStorageSettings& storage);

///
/// @brief   Per-system settings of the Slurm backend (fixed values of one Slurm environment).
///
/// @details Empty by default: no format is accepted and no local result is read.
/// Use RccsCloudSettings(), RoquoSettings() or FindSystemSettings() for the values of a system.
///
struct SystemSettings {
    std::string name;                           ///< System name ("resources.<name>").
    std::vector<std::string> resourceKeys;      ///< Keys accepted in "resources.<name>".
    std::vector<FormatDefaults> formats;        ///< Accepted formats and default resources.
    TokenHeader tokenHeader = TokenHeader::kSlurmUserToken;  ///< Header carrying the token.
    std::string partition;                      ///< Slurm partition.
    std::string workingDir;                     ///< Job working directory.
    std::string jobName;                        ///< Job name.
    std::string standardOutput;                 ///< Standard output path.
    std::string standardError;                  ///< Standard error path.
    std::vector<std::string> environment;       ///< Job environment.
    std::string qos;                            ///< Slurm QOS; not sent if empty.
    std::optional<std::uint32_t> timeLimitMinutes;  ///< Time limit in minutes; not sent if unset.
    std::string script;                         ///< Job script (fixed content).
    bool download = true;                       ///< Return content (true) or location (false).
    bool readLocalResult = false;               ///< Read {workingDir}/results/ before the object store.
    std::optional<ObjectStorageSettings> storage;  ///< Object storage holding results; std::nullopt if none.
    bool uploadInput = false;                   ///< Upload "program.source" to storage before submitting and
                                                ///< pass its name as SQC_INPUT_OBJECT instead of SQC_SOURCE;
                                                ///< the script must read SQC_INPUT_OBJECT.
};

///
/// @brief   Settings of R-CCS Cloud.
///
/// @return  Settings from the rexapis::slurm::rccs_cloud constants.
///
SystemSettings RccsCloudSettings();

///
/// @brief   Build the ROQUO job script.
///
/// @param[in]     uploadInput  Whether the input is passed as SQC_INPUT_OBJECT (true) or SQC_SOURCE (false).
///
/// @return  A script running roquo::kWrapperPath; user values come only from SQC_* variables.
///
std::string RoquoScript(bool uploadInput);

///
/// @brief   Settings of ROQUO.
///
/// @return  Settings from the rexapis::slurm::roquo constants.
///
SystemSettings RoquoSettings();

///
/// @brief   Find the settings of a Slurm system by name.
///
/// @param[in]     name       "rccs_cloud" or "roquo".
///
/// @return  The settings, or ErrorCode::kInvalidArgs for an empty or unknown name.
///
Result<SystemSettings> FindSystemSettings(std::string_view name);

}  // namespace rexapis::slurm

#endif // REXAPIS_BACKENDS_SLURM_SLURM_CONFIG_HPP_
