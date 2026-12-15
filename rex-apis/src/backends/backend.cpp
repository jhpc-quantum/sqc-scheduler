///
/// @file    backend.cpp
/// @brief   Default implementations of the QC backend interface.
///

#include "backends/backend.hpp"

namespace rexapis {

Result<Unit> Backend::Cancel(const OperationContext& ctx, const std::string& qcJobId) {
    (void)ctx;
    (void)qcJobId;
    return MakeError(ErrorCode::kUnsupported, "cancel", "operation is not supported");
}

Result<Unit> Backend::Delete(const OperationContext& ctx, const std::string& qcJobId) {
    (void)ctx;
    (void)qcJobId;
    return MakeError(ErrorCode::kUnsupported, "delete", "operation is not supported");
}

Result<std::string> Backend::GetBackendInfo(const OperationContext& ctx, BackendInfoKind kind) {
    (void)ctx;
    (void)kind;
    return MakeError(ErrorCode::kUnsupported, "backend_info", "operation is not supported");
}

}  // namespace rexapis
