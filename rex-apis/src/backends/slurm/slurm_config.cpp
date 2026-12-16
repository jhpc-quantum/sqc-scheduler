///
/// @file    slurm_config.cpp
/// @brief   Settings of each Slurm system.
///

#include "backends/slurm/slurm_config.hpp"

namespace rexapis::slurm {

SystemSettings RccsCloudSettings() {
    SystemSettings sysSettings;
    sysSettings.name = rccs_cloud::kName;
    sysSettings.formats = {{rccs_cloud::kFormat, {}}};
    sysSettings.tokenHeader = rccs_cloud::kTokenHeader;
    sysSettings.partition = rccs_cloud::kPartition;
    sysSettings.workingDir = rccs_cloud::kCurrentWorkingDirectory;
    sysSettings.jobName = rccs_cloud::kJobName;
    sysSettings.standardOutput = rccs_cloud::kStandardOutput;
    sysSettings.standardError = rccs_cloud::kStandardError;
    sysSettings.environment.assign(std::begin(rccs_cloud::kEnvironment), std::end(rccs_cloud::kEnvironment));
    sysSettings.bucketUrl = rccs_cloud::kBucketUrl;
    sysSettings.script = rccs_cloud::kScript;
    sysSettings.download = rccs_cloud::kDownload;
    sysSettings.readLocalResult = rccs_cloud::kReadLocalResult;
    sysSettings.storage = {rccs_cloud::kMinioHost, rccs_cloud::kMinioHttps, rccs_cloud::kMinioRegion,
                           rccs_cloud::kMinioAccessKey, rccs_cloud::kMinioSecretKey};
    sysSettings.bucket = rccs_cloud::kMinioBucket;
    return sysSettings;
}

SystemSettings RoquoSettings() {
    SystemSettings sysSettings;
    sysSettings.name = roquo::kName;
    sysSettings.resourceKeys.assign(std::begin(roquo::kResourceKeys), std::end(roquo::kResourceKeys));
    sysSettings.formats = {{roquo::kQcxFormat, roquo::kQcxDefaults}, {roquo::kQasmFormat, roquo::kQasmDefaults}};
    sysSettings.tokenHeader = roquo::kTokenHeader;
    sysSettings.partition = roquo::kPartition;
    sysSettings.workingDir = roquo::kCurrentWorkingDirectory;
    sysSettings.jobName = roquo::kJobName;
    sysSettings.standardOutput = roquo::kStandardOutput;
    sysSettings.standardError = roquo::kStandardError;
    sysSettings.environment.assign(std::begin(roquo::kEnvironment), std::end(roquo::kEnvironment));
    sysSettings.account = roquo::kAccount;
    sysSettings.qos = roquo::kQos;
    sysSettings.timeLimitMinutes = roquo::kTimeLimitMinutes;
    sysSettings.bucketUrl = roquo::kBucketUrl;
    // The wrapper path is a build-time constant; user values come only from SQC_* variables
    sysSettings.script = std::string("#!/bin/bash\n") +
                         "exec \"" + roquo::kWrapperPath + "\" --format \"$SQC_FORMAT\" --shots \"$SQC_SHOTS\""
                         " --bucket-url \"$SQC_BUCKET_URL\" --object \"results/result-$SLURM_JOB_ID.json\""
                         " -- \"$SQC_SOURCE\"\n";
    sysSettings.download = roquo::kDownload;
    sysSettings.readLocalResult = roquo::kReadLocalResult;
    sysSettings.storage = {roquo::kMinioHost, roquo::kMinioHttps, roquo::kMinioRegion,
                           roquo::kMinioAccessKey, roquo::kMinioSecretKey};
    sysSettings.bucket = roquo::kMinioBucket;
    return sysSettings;
}

Result<SystemSettings> FindSystemSettings(std::string_view name) {
    if (name.empty()) {
        return MakeError(ErrorCode::kInvalidArgs, "", "Slurm system is required");
    } else if (name == rccs_cloud::kName) {
        return RccsCloudSettings();
    } else if (name == roquo::kName) {
        return RoquoSettings();
    } else {
        return MakeError(ErrorCode::kInvalidArgs, "", "Unknown Slurm system: " + std::string(name));
    }
}

}  // namespace rexapis::slurm
