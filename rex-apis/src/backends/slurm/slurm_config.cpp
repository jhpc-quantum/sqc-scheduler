///
/// @file    slurm_config.cpp
/// @brief   Settings of each Slurm system.
///

#include "backends/slurm/slurm_config.hpp"

#include <utility>

namespace rexapis::slurm {

bool HasRequiredObjectStorageValues(const ObjectStorageSettings& storage) {
    return !storage.connection.host.empty() && !storage.bucket.empty() &&
           !storage.connection.accessKey.empty() && !storage.connection.secretKey.empty();
}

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
    sysSettings.script = rccs_cloud::kScript;
    sysSettings.download = rccs_cloud::kDownload;
    sysSettings.readLocalResult = rccs_cloud::kReadLocalResult;
    // sim.py reads only SQC_SOURCE; follow kUseObjectStorage once it reads SQC_INPUT_OBJECT
    sysSettings.uploadInput = false;
    if (rccs_cloud::kUseObjectStorage) {
        ObjectStorageSettings storage;
        storage.connection = {rccs_cloud::kObjectStorageHost, rccs_cloud::kObjectStorageHttps,
                              rccs_cloud::kObjectStorageRegion, rccs_cloud::kObjectStorageAccessKey,
                              rccs_cloud::kObjectStorageSecretKey};
        storage.bucket = rccs_cloud::kObjectStorageBucket;
        sysSettings.storage = std::move(storage);
    }
    return sysSettings;
}

std::string RoquoScript(bool uploadInput) {
    // The wrapper path is a build-time constant; user values come only from SQC_* variables
    return std::string("#!/bin/bash\n") +
           "exec \"" + roquo::kWrapperPath + "\" --format \"$SQC_FORMAT\" --shots \"$SQC_SHOTS\""
           " --object \"results/result-$SLURM_JOB_ID.json\"" +
           (uploadInput ? " --input-object \"$SQC_INPUT_OBJECT\"\n" : " -- \"$SQC_SOURCE\"\n");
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
    sysSettings.qos = roquo::kQos;
    sysSettings.timeLimitMinutes = roquo::kTimeLimitMinutes;
    // The input goes through the object storage whenever there is one
    sysSettings.uploadInput = roquo::kUseObjectStorage;
    sysSettings.script = RoquoScript(sysSettings.uploadInput);
    sysSettings.download = roquo::kDownload;
    sysSettings.readLocalResult = roquo::kReadLocalResult;
    if (roquo::kUseObjectStorage) {
        ObjectStorageSettings storage;
        storage.connection = {roquo::kObjectStorageHost, roquo::kObjectStorageHttps, roquo::kObjectStorageRegion,
                              roquo::kObjectStorageAccessKey, roquo::kObjectStorageSecretKey,
                              roquo::kObjectStorageCaCertFile};
        storage.bucket = roquo::kObjectStorageBucket;
        sysSettings.storage = std::move(storage);
    }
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
