#pragma once

#include "sqc_apis.h"
#include "sqc_rpc_sched.h"

#include "dbmgr.h"

__BEGIN_DECLS

/*
 * A scheduling algorithm implementation (e.g. fair-share) plugs itself in by
 * providing one of these. Selected once at startup; never swapped while
 * running.
 */
typedef struct job_sched_scheduling_algo {
  const char *name;
  sqc_result_t (*initialize)(void);
  void (*finalize)(void);
  // Put a new job (already QUEUED in DB) into the queue; it may run before this returns
  sqc_result_t (*submit)(const dbmgr_job_info_t ji_ptr);
  // Pick the next job with priority >= min_priority; may wait briefly if none
  sqc_result_t (*select_next)(uint8_t min_priority, dbmgr_job_info_t *ji_ptr);
  // Put a preempted job back at its original position (creation order), ahead of new jobs
  sqc_result_t (*requeue)(const dbmgr_job_info_t ji_ptr);
  // Whether a job with priority >= min_priority is queued; never takes or waits
  bool (*has_queued)(uint8_t min_priority);
} job_sched_scheduling_algo_t;

sqc_result_t
job_sched_scheduling_algo_initialize(void);

void
job_sched_scheduling_algo_finalize(void);

sqc_result_t
job_sched_scheduling_algo_submit(const dbmgr_job_info_t ji_ptr);

sqc_result_t
job_sched_scheduling_algo_select_next(uint8_t min_priority, dbmgr_job_info_t *ji_ptr);

sqc_result_t
job_sched_scheduling_algo_requeue(const dbmgr_job_info_t ji_ptr);

bool
job_sched_scheduling_algo_has_queued(uint8_t min_priority);

__END_DECLS

