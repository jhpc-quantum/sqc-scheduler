# Build SQC Scheduler

See [Build SQC Scheduler Manually](BUILD_MANUAL.md) for the steps the build scripts run.

## Prerequisites

### Ubuntu 24.04/26.04

```
$ sudo apt install build-essential cmake libtool pkg-config libssl-dev zip unzip munge libmunge-dev libgmp-dev uuid-dev libsqlite3-dev sqlite3 nkf openssl
```

### Rocky Linux 10.2

```
$ sudo dnf install epel-release
$ sudo dnf config-manager --set-enabled crb
$ sudo dnf groupinstall "Development Tools"
$ sudo dnf install cmake openssl openssl-devel perl perl-devel python3-devel nkf munge munge-devel gmp-devel libsqlite3x-devel libuuid-devel
```

## Build

1.Set the connection settings of the QC to use

For Slurm, set the system name (`rccs_cloud` or `roquo`), the URL, the token and the account.
The token and the account are used only with `slurm-rest-system-token`.
Leave `SLURM_REST_ACCOUNT` empty if the system does not need an account.
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_slurm_driver.c
```
```
#define SLURM_REST_SYSTEM "dummy"
#define SLURM_REST_BASE_URL "slurm-dummy-url"
#define SLURM_REST_TOKEN "slurm-dummy-token"
#define SLURM_REST_ACCOUNT "" // account of system token jobs; not sent if empty
```

For OQTOPUS, set the URL and the token.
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

2.Set the authentication, backend and S3 settings

Set the following values.
```
$ vi rex-apis/src/backends/ibm_dacc/ibm_dacc_config.hpp
```
```
constexpr const char* kServiceCrn = "";

constexpr const char* kBackendName = "ibm_backend";

constexpr const char* kS3Endpoint = "";
constexpr const char* kS3Region = "";
constexpr const char* kS3AccessKey = "";
constexpr const char* kS3SecretKey = "";
constexpr const char* kS3Bucket = "";
```

3.Set the URL and the API key of IBM DACC

`IBM_DACC_REST_TOKEN` is the IBM Cloud API key, required for the IAM authentication (default).
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_ibm_dacc_driver.c
```
```
#define IBM_DACC_REST_BASE_URL "ibm-dacc-dummy-url"
#define IBM_DACC_REST_TOKEN "" // IBM Cloud API key
```

4.Build
```
$ REXAPIS_WITH_IBM_DACC=ON ./scripts/build-app-sqc-scheduler.sh
```

Note: running IBM DACC jobs through sqc-rpc-sched has not been verified on the real system yet.
