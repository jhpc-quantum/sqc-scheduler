///
/// @file    slurm_job.cpp
/// @brief   Slurm job JSON parsing and per-job environment.
///

#include "backends/slurm/slurm_job.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "core/json.hpp"

namespace rexapis::slurm {

namespace {

/// @brief   Stage name of job submission.
constexpr const char* kSubmitStage = "submit";

///
/// @brief   A JSON key in "resources.<system>" and its ResourceRequest field.
///
struct ResourceKey {
    const char* key;                                    ///< JSON key (sbatch option name).
    std::optional<std::uint32_t> ResourceRequest::*field;   ///< Target field.
};

/// @brief   Mapping of JSON keys to ResourceRequest fields, common to all systems.
constexpr ResourceKey kResourceKeys[] = {
    {"nodes", &ResourceRequest::nodes},
    {"gres", &ResourceRequest::gres},
    {"ntasks-per-node", &ResourceRequest::tasksPerNode},
    {"cpus-per-task", &ResourceRequest::cpusPerTask},
};

///
/// @brief   Create an invalid-argument error of the submit stage.
///
/// @param[in]     message    A message naming the key.
///
/// @return  The error.
///
Error InvalidArgs(std::string message) {
    return MakeError(ErrorCode::kInvalidArgs, kSubmitStage, std::move(message));
}

///
/// @brief   Join names for messages.
///
/// @param[in]     names      Names taken from the system settings (never user values).
///
/// @return  The names joined with ", ", or empty if there are none.
///
std::string JoinNames(const std::vector<std::string>& names) {
    std::string text;
    for (const auto& name : names) {
        if (!text.empty()) {
            text += ", ";
        }
        text += name;
    }
    return text;
}

///
/// @brief   Get a required string member.
///
/// @param[in]     object     A JSON object.
/// @param[in]     key        A key.
/// @param[in]     path       The key's path for messages (e.g. "program.format").
///
/// @return  The string, or kInvalidArgs if missing or not a string.
///
Result<std::string> RequiredString(const Json& object, std::string_view key, const std::string& path) {
    auto value = object.Get(key);
    if (!value || !value->IsString()) {
        return InvalidArgs(path + " must be a string");
    }
    return value->AsString();
}

///
/// @brief   Find the format defaults of a system.
///
/// @param[in]     sysSettings  Settings of the target Slurm system.
/// @param[in]     format       A program format.
///
/// @return  The entry, or nullptr if the format is not accepted.
///
const FormatDefaults* FindFormat(const SystemSettings& sysSettings, const std::string& format) {
    auto it = std::find_if(sysSettings.formats.begin(), sysSettings.formats.end(),
                           [&](const FormatDefaults& entry) { return entry.format == format; });
    return it == sysSettings.formats.end() ? nullptr : &*it;
}

///
/// @brief   Find the ResourceRequest field of an accepted key.
///
/// @param[in]     sysSettings  Settings of the target Slurm system.
/// @param[in]     key          A key in "resources.<system>".
///
/// @return  The mapping, or nullptr if the system does not accept the key or it has no field.
///
const ResourceKey* FindResourceKey(const SystemSettings& sysSettings, const std::string& key) {
    const auto& accepted = sysSettings.resourceKeys;
    if (std::find(accepted.begin(), accepted.end(), key) == accepted.end()) {
        return nullptr;
    }
    for (const auto& entry : kResourceKeys) {
        if (key == entry.key) {
            return &entry;
        }
    }
    return nullptr;
}

///
/// @brief   Apply "resources.<system>" over format defaults.
///
/// @param[in]     sysSettings  Settings of the target Slurm system.
/// @param[in]     root         The whole job JSON.
/// @param[in,out] resourceReq  Defaults on input; overridden values on output.
///
/// @return  Unit, or kInvalidArgs (checks 6-8).
///
Result<Unit> ApplyResources(const SystemSettings& sysSettings, const Json& root, ResourceRequest& resourceReq) {
    if (!root.Has("resources")) {
        return Unit{};
    }
    auto resources = root.Get("resources");
    if (!resources->IsObject()) {
        return InvalidArgs("resources must be an object");
    }
    if (!resources->Has(sysSettings.name)) {
        return Unit{};
    }
    const std::string path = "resources." + sysSettings.name;
    auto block = resources->Get(sysSettings.name);
    if (!block->IsObject()) {
        return InvalidArgs(path + " must be an object");
    }
    for (const auto& key : block->Keys()) {
        const ResourceKey* mapping = FindResourceKey(sysSettings, key);
        if (mapping == nullptr) {
            // The key is a user value; list the accepted keys instead of echoing it
            if (sysSettings.resourceKeys.empty()) {
                return InvalidArgs(path + " accepts no keys");
            }
            return InvalidArgs(path + " accepts only: " + JoinNames(sysSettings.resourceKeys));
        }
        auto value = block->Get(key);
        auto number = value->AsInt();
        if (!value->IsInt() || !number || *number <= 0 ||
            *number > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) {
            return InvalidArgs(path + "." + key + " must be a positive integer");
        }
        resourceReq.*(mapping->field) = static_cast<std::uint32_t>(*number);
    }
    return Unit{};
}

}  // namespace

Result<ParsedJobJson> ParseJobJson(const SystemSettings& sysSettings, std::string_view qprogram) {
    // Check 2: valid JSON object
    auto root = Json::Parse(qprogram);
    if (!root || !root->IsObject()) {
        return InvalidArgs("Invalid job JSON");
    }

    // Check 3: version is 1
    auto version = root->Get("version");
    if (!version || !version->IsInt() || *version->AsInt() != 1) {
        return InvalidArgs("version must be 1");
    }

    // Check 4: program.format and program.source are strings
    auto program = root->Get("program");
    if (!program || !program->IsObject()) {
        return InvalidArgs("program must be an object");
    }
    auto format = RequiredString(*program, "format", "program.format");
    if (!format) {
        return std::move(format).error();
    }
    auto source = RequiredString(*program, "source", "program.source");
    if (!source) {
        return std::move(source).error();
    }

    // Check 5: format accepted by the system
    const FormatDefaults* defaults = FindFormat(sysSettings, *format);
    if (defaults == nullptr) {
        // The format is a user value; list the accepted formats instead of echoing it
        std::vector<std::string> accepted;
        for (const auto& entry : sysSettings.formats) {
            accepted.push_back(entry.format);
        }
        if (accepted.empty()) {
            return InvalidArgs("program.format is not accepted by this system");
        }
        return InvalidArgs("program.format must be one of: " + JoinNames(accepted));
    }

    // Checks 9 and 10: source size and NUL
    if (source->size() > kMaxSourceBytes) {
        return InvalidArgs("program.source exceeds " + std::to_string(kMaxSourceBytes) + " bytes");
    }
    if (source->find('\0') != std::string::npos) {
        return InvalidArgs("program.source contains NUL");
    }

    // Checks 6-8: resources of the target system over format defaults
    ParsedJobJson parsedJob{*format, *source, defaults->defaults};
    auto applied = ApplyResources(sysSettings, *root, parsedJob.resourceReq);
    if (!applied) {
        return std::move(applied).error();
    }
    return parsedJob;
}

std::string InputObjectName(const std::string& id, const std::string& format) {
    return "inputs/" + id + "." + format;
}

std::vector<std::string> BuildJobEnv(const SystemSettings& sysSettings, const ParsedJobJson& parsedJob,
                                     std::uint32_t shots, const std::optional<std::string>& inputObject,
                                     const std::string& caCert) {
    std::vector<std::string> env = {
        "SQC_FORMAT=" + parsedJob.format,
        "SQC_SHOTS=" + std::to_string(shots),
        // Exactly one of the input object name and the source
        inputObject ? "SQC_INPUT_OBJECT=" + *inputObject : "SQC_SOURCE=" + parsedJob.source,
    };

    // Without an object storage, the job keeps the result only in its working directory
    if (!sysSettings.storage) {
        return env;
    }

    const ObjectStorageSettings& storage = *sysSettings.storage;
    const object_store::Options& conn = storage.connection;
    env.push_back("SQC_OBJECT_STORAGE_ENDPOINT=" + std::string(conn.https ? "https://" : "http://") + conn.host);
    env.push_back("SQC_OBJECT_STORAGE_REGION=" + conn.region);
    env.push_back("SQC_OBJECT_STORAGE_BUCKET=" + storage.bucket);
    // The job uses the same keys as rex-apis
    env.push_back("SQC_OBJECT_STORAGE_ACCESS_KEY=" + conn.accessKey);
    env.push_back("SQC_OBJECT_STORAGE_SECRET_KEY=" + conn.secretKey);
    if (!caCert.empty()) {
        env.push_back("SQC_OBJECT_STORAGE_CA_CERT=" + caCert);
    }

    return env;
}

}  // namespace rexapis::slurm
