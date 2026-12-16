#pragma once


///
/// @file        sched_service.h
///
/// @brief       Service layer shared by the RPC and gRPC front ends.
///

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

__BEGIN_DECLS

///
/// @brief   Get backend info of the configured QC type.
///
/// @param[in]     kind       A kind of backend info.
/// @param[out]    info       Backend info JSON on success.
/// @param[out]    msg        An error message on failure, or NULL.
///
/// @retval SQC_RESULT_OK              Succeeded.
/// @retval SQC_RESULT_INVALID_ARGS    Failed, NULL argument or invalid kind.
/// @retval SQC_RESULT_UNSUPPORTED     Failed, qc_type does not support backend info.
/// @retval SQC_RESULT_NO_MEMORY       Failed, no memory.
/// @retval SQC_RESULT_ANY_FAILURES    Failed, any other reason.
///
/// @details Returns cached info while it is within its TTL. The caller frees *info and *msg.
///
sqc_result_t
sched_service_get_backend_info(sqc_rpc_sched_backend_info_kind_t kind, char **info, char **msg);

__END_DECLS
