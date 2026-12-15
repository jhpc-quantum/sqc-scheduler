# Build SQC Scheduler

## Prerequisites

### Ubuntu 24.04/26.04

```
$ sudo apt install build-essential cmake libtool pkg-config libssl-dev libcurl4-openssl-dev zip unzip
```

### Rocky Linux 10.2

```
$ sudo dnf install epel-release
$ sudo dnf config-manager --set-enabled crb
$ sudo dnf groupinstall "Development Tools"
$ sudo dnf install cmake openssl openssl-devel python3-devel perl perl-devel nkf munge-devel gmp-devel libsqlite3x-devel libuuid-devel
```

## Build

1.Set the URL and token to use QC
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_slurm_driver.c
```
```
#define SLURM_REST_BASE_URL "slurm-dummy-url"
#define SLURM_REST_TOKEN "slurm-dummy-token"
```
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_oqtopus_driver.c
```
```
#define OQTOPUS_REST_BASE_URL "oqtopus-dummy-url"
#define OQTOPUS_REST_TOKEN "oqtopus-dummy-token"
```

2.Build
```
$ ./scripts/build-app-sqc-scheduler.sh
```

## Enable IBM DACC (optional)

1.Install quantum-system-client into `~/.local/quantum-system-client`
(or set `QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX`)

2.Set the IBM DACC settings
```
$ vi rex-apis/src/backends/ibm_dacc/ibm_dacc_config.hpp
```

3.Build
```
$ REXAPIS_WITH_IBM_DACC=ON ./scripts/build-app-sqc-scheduler.sh
```

Note: sqc-rpc-sched does not support IBM DACC jobs yet.
