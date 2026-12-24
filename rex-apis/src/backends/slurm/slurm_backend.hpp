#ifndef REXAPIS_BACKENDS_SLURM_SLURM_BACKEND_HPP_
#define REXAPIS_BACKENDS_SLURM_SLURM_BACKEND_HPP_

///
/// @file    slurm_backend.hpp
/// @brief   Slurm backend.
///

#include <functional>
#include <memory>
#include <string>

#include "backends/backend.hpp"
#include "backends/slurm/slurm_config.hpp"
#include "backends/slurm/slurm_job.hpp"
#include "core/http.hpp"
#include "core/object_store.hpp"
#include "core/uuid.hpp"

namespace rexapis::slurm {

///
/// @brief   Slurm REST backend.
///
/// @details Results are read from the job working directory or object storage;
/// inputs may be uploaded to the object storage before submission.
/// Holds only immutable state and is safe to share across threads
/// if the HTTP client and the store are thread-safe.
///
class SlurmBackend : public Backend {
public:
    ///
    /// @brief   Construct a backend.
    ///
    /// @param[in]     baseUrl      A base URL of slurmrestd.
    /// @param[in]     client       An HTTP client.
    /// @param[in]     store        An object store for inputs and results; may be null.
    /// @param[in]     sysSettings  Settings of the target Slurm system.
    /// @param[in]     newId        Generator of unique input IDs (replaceable for tests).
    ///
    SlurmBackend(std::string baseUrl, std::shared_ptr<http::Client> client,
                 std::shared_ptr<object_store::Store> store, SystemSettings sysSettings,
                 std::function<Result<std::string>()> newId = NewUuidV4);

    ///
    /// @brief   Submit a job.
    ///
    /// @param[in]     ctx        An operation context.
    /// @param[in]     input      A submission input; qprogram and shots are used.
    ///
    /// @return  A Slurm job ID, or an error.
    ///
    /// @details If SystemSettings::uploadInput is true, "program.source" is stored as
    /// inputs/<id>.<format> before the submission, and the job is not submitted if that fails.
    /// The uploaded input is not deleted here.
    ///
    Result<std::string> Submit(const OperationContext& ctx, const SubmitInput& input) override;

    /// @copydoc rexapis::Backend::GetStatus
    Result<StatusOut> GetStatus(const OperationContext& ctx, const std::string& qcJobId) override;

    ///
    /// @brief   Get a job result.
    ///
    /// @param[in]     ctx        An operation context (unused).
    /// @param[in]     qcJobId    A QC job ID.
    ///
    /// @return  Result JSON as compact text, or its storage location JSON
    /// when SystemSettings::download is false; or an error.
    ///
    /// @details Reads {workingDir}/results/result-{id}.json first,
    /// then the same object name from the store.
    ///
    Result<std::string> GetResult(const OperationContext& ctx, const std::string& qcJobId) override;

    /// @copydoc rexapis::Backend::Cancel
    Result<Unit> Cancel(const OperationContext& ctx, const std::string& qcJobId) override;

private:
    ///
    /// @brief   Upload "program.source" to the object storage.
    ///
    /// @param[in]     parsedJob  A parsed job.
    ///
    /// @return  The object name, or an error of the submit stage ("Failed to upload input").
    ///
    /// @pre     sysSettings_.storage and store_ are set.
    ///
    Result<std::string> UploadInput(const ParsedJobJson& parsedJob);

    const std::string baseUrl_;                         ///< Base URL of slurmrestd.
    const std::shared_ptr<http::Client> client_;        ///< HTTP client.
    const std::shared_ptr<object_store::Store> store_;  ///< Object store for inputs and results.
    const SystemSettings sysSettings_;                  ///< Settings of the target Slurm system.
    const std::function<Result<std::string>()> newId_;  ///< Generator of unique input IDs.
};

}  // namespace rexapis::slurm

#endif // REXAPIS_BACKENDS_SLURM_SLURM_BACKEND_HPP_
