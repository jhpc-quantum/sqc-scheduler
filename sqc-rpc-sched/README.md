# Super Quantum Computer RPC Scheduler

`sqc-rpc-sched` accepts jobs from clients over RPC or gRPC, schedules them by
priority and group, and runs them on a quantum computer through `rex-apis`.

* `sqc_rpc_sched`: the scheduler daemon
* `sqc_rpc_client`: the command line client

## Architecture

See [Architecture](../docs/ARCHITECTURE.md#sqc-rpc-sched).

## Build

* [Build SQC Scheduler](../docs/BUILD.md)
* [Build SQC Scheduler(Fugaku)](../docs/BUILD_FUGAKU.md)
* [Build SQC Scheduler Manually](../docs/BUILD_MANUAL.md) (without the build scripts, and unit tests)

## Install

* [Install and Configure SQC Scheduler(Server)](../docs/INSTALL_SERVER.md)
* [Install and Configure SQC Scheduler(Client)](../docs/INSTALL_CLIENT.md)
