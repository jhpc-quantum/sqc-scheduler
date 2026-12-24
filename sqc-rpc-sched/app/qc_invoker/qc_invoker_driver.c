#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "qc_invoker_driver.h"


/*
 * export
 */


const qc_invoker_driver_t *
qc_invoker_get_driver(sqc_rpc_sched_qc_type_t qc_type) {
  switch (qc_type) {
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_SYSTEM_TOKEN:
    case SQC_RPC_SCHED_QC_TYPE_SLURM_REST_USER_TOKEN: {
      return qc_invoker_get_slurm_driver();
    }
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_SYSTEM_TOKEN:
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_USER_TOKEN:
    case SQC_RPC_SCHED_QC_TYPE_A_OQTOPUSREST_BOTH_TOKEN: {
      return qc_invoker_get_oqtopus_driver();
    }
    case SQC_RPC_SCHED_QC_TYPE_IBM_DACC: {
      return qc_invoker_get_ibm_dacc_driver();
    }
    case SQC_RPC_SCHED_QC_TYPE_DUMMY: {
      return qc_invoker_get_dummy_driver();
    }
    case SQC_RPC_SCHED_QC_TYPE_DUMMY_PARALLEL: {
      return qc_invoker_get_dummy_parallel_driver();
    }
    default: {
      return NULL;
    }
  }
}
