# Architecture

This document describes the roles of the components, how a job flows through them,
and the rules to keep when changing them.
See the header files for the details of each function.

## Overview

```
clients                 sqc_rpc_client, gRPC clients
  |
sqc-rpc-sched           accepts jobs, schedules them and runs them on a quantum computer (QC)
  |    \
  |     grpc-job-broker gRPC server library used by the gRPC front end
  |
rex-apis                C API to submit, query, cancel and delete jobs on QCs
  |
quantum computers       Slurm, OQTOPUS, IBM DACC
```

## sqc-rpc-sched

### Modules

```
srv_session + rpc, grpc_broker       front ends
  |                  |
job_sched          sched_service     jobs / backend info
  |                  |
job_exec_mgr         |               worker pool
  |                  |
qc_invoker <---------+               one driver per QC
```

`dbmgr` holds the records and is used by all of these modules except `srv_session`.

| Directory (`app/`) | Role |
|---|---|
| `sqc_rpc_sched` | The daemon; registers and starts the modules. |
| `srv_session` | Accepts RPC connections and runs one session per connection. |
| `rpc` | RPC messages, authentication, and the server and client sides of a session. |
| `grpc_broker` | Handles gRPC requests received by `grpc-job-broker`. |
| `sched_service` | Service layer shared by the RPC and gRPC front ends (backend info and its cache). |
| `job_sched` | Checks the quota, creates and enqueues jobs, and dispatches them to free slots. |
| `job_exec_mgr` | Worker pool; runs jobs in parallel, polls them and handles preemption. |
| `qc_invoker` | Runs a job on a QC through the driver of the QC type. |
| `dbmgr` | Job, user, group, weight and backend info records, kept in memory and in SQLite. |
| `sqc_rpc_common` | Configuration, conversions and utilities. |
| `sqc_rpc_client` | Command line client. |

### Job scheduling and execution

```
rpc / grpc_broker        receive requests from clients
  |
job_sched                check the quota, create and enqueue jobs; dispatch them to free slots
  |  scheduling_algo     pluggable interface (submit / select_next / requeue / has_queued)
  |    fair_share        queues per priority and group, round-robin among groups
  |
job_exec_mgr             worker pool; runs jobs in parallel and handles preemption
  |
qc_invoker               one driver per QC; submit, poll, cancel and fetch
  |
rex-apis                 API calls to the QC

dbmgr                    job, group and user records (memory + SQLite), used from rpc to qc_invoker
```

A job goes through the following steps:

1. **Submit**: a front end calls `job_sched`, which checks the user, the group and the quota,
   creates the job, adds its estimated time to the group total, sets it to QUEUED and enqueues it.
2. **Dispatch**: the `job_sched` thread waits for a free slot, selects the next job
   and hands it to a worker of `job_exec_mgr`.
3. **Run**: the worker submits the job to the QC, polls it, and saves the result.
   A cancel request only changes the job status; the worker finds it at the next poll
   and cancels the job on the QC.
4. **Settle**: the worker replaces the estimated time in the group total with the actual time.

### Scheduling algorithm

`job_sched` uses a scheduling algorithm only through `job_sched_scheduling_algo_t`
(submit, select the next job, requeue, check for queued jobs), so it can be replaced.
The current algorithm is `fair_share`:

* Each priority has one queue per group. Higher priorities are always selected first.
* Groups of the same priority are selected in round-robin order.
* Preempted jobs are selected before the other jobs of the same priority, in creation order.

### Preemption

If no slot is free and a high priority job is queued, running jobs below the high priority
range are cancelled on the QC and queued again. They run again from the start.
Each QC driver decides whether preemption is enabled and how many jobs run in parallel.

### Job status

The transitions are defined by `s_dbmgr_is_state_transition_possible()` in `dbmgr`.

```mermaid
stateDiagram-v2
    [*] --> CREATED
    CREATED --> QUEUED
    QUEUED --> RUNNING
    RUNNING --> DONE
    RUNNING --> PREEMPTING
    PREEMPTING --> QUEUED
    PREEMPTING --> DONE
```

The diagram omits the following transitions:

* CREATED, QUEUED, RUNNING and PREEMPTING can change to CANCELLED or ERROR.
* All statuses except RUNNING can change to DELETED, which is final.

When the daemon starts, jobs left by the previous run are restored as follows:

| Status | Action |
|---|---|
| QUEUED | Enqueued again in creation order. Cancelled if the QC type needs a user token, because the token is not saved. |
| PREEMPTING | Set to QUEUED and enqueued again. |
| RUNNING | Cancelled. |

### Rules

* **Set a job to QUEUED before enqueuing it.** A worker may take the job at once,
  and it runs only QUEUED jobs. A job enqueued earlier can be dropped without running.
* **Do not touch a job after enqueuing it.** From then on it belongs to the workers.
* **Add the estimated time before enqueuing.** If the submission fails, the submitter returns it;
  after the enqueue, the worker settles it. Otherwise the estimated time can remain in the group total.

## rex-apis

`rex-apis` provides a C API (`include/rexapis.h`, the only installed header)
to submit, query, cancel and delete jobs on quantum computers (Slurm, OQTOPUS,
and optionally IBM DACC).

```
C API (src/capi)        rexapis_client_* / rexapis_submit_job / rexapis_get_job_status / ...
  |
Backends (src/backends) one Backend per QC; pre-processing, API calls, post-processing
  |                     <qc>_api: request builders and response parsers (ApiCallSpec)
Core (src/core)         ports and helpers in standard C++ only
  ^                     (Result/Error, http::Client, Json, archive, object_store, uuid)
Adapters (src/adapters) third-party implementations of the core ports
                        (libcurl, nlohmann/json, libzippp, minio-cpp, libuuid, quantum-system-client)
```

* One HTTP round trip is an `ApiCallSpec` (request, success statuses, parser), run by `Execute()`.
* IBM DACC does not use `ApiCallSpec`; it calls quantum-system-client through the ports in
  `src/backends/ibm_dacc/quantum_system.hpp`.
* Errors are returned as `Result<T>` (no exceptions) and reported to the caller
  as `REXAPIS_RESULT_*` with a message `[stage] message (qc_job_id=...)`.
* Backends and core do not include third-party headers; libraries can be replaced in `src/adapters`.
