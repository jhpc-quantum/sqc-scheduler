#pragma once

#include "sqc_rpc_sched.h"
#include "dbmgr_types.h"

__BEGIN_DECLS

sqc_result_t
dbmgr_bi_get(const sqc_rpc_sched_qc_type_t qc_type,
             const sqc_rpc_sched_backend_info_kind_t kind,
             char **info, sqc_chrono_t *fetched_time);

sqc_result_t
dbmgr_bi_set(const sqc_rpc_sched_qc_type_t qc_type,
             const sqc_rpc_sched_backend_info_kind_t kind,
             const char *info, const sqc_chrono_t fetched_time);

__END_DECLS
