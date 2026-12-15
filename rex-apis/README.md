# REX APIS

## Architecture

`rex-apis` provides a C API (`include/rexapis.h`, the only installed header)
to submit, query, cancel and delete jobs on quantum computers (Slurm, OQTOPUS).

```
C API (src/capi)        rexapis_client_* / rexapis_submit_job / rexapis_get_job_status / ...
  |
Backends (src/backends) one Backend per QC; pre-processing, API calls, post-processing
  |                     <qc>_api: request builders and response parsers (ApiCallSpec)
Core (src/core)         ports and helpers in standard C++ only
  ^                     (Result/Error, http::Client, Json, archive, object_store)
Adapters (src/adapters) third-party implementations of the core ports
                        (libcurl, nlohmann/json, libzippp, minio-cpp)
```

* One HTTP round trip is an `ApiCallSpec` (request, success statuses, parser), run by `Execute()`.
* Errors are returned as `Result<T>` (no exceptions) and reported to the caller
  as `REXAPIS_RESULT_*` with a message `[stage] message (qc_job_id=...)`.
* Backends and core do not include third-party headers; libraries can be replaced in `src/adapters`.

## Dependencies

- [libcurl](https://curl.se/libcurl/)
- [JSON for Modern C++](https://github.com/nlohmann/json)
- [MinIO C++ Client SDK for Amazon S3 Compatible Cloud Storage](https://github.com/minio/minio-cpp)
- [LIBZIPPP](https://github.com/ctabin/libzippp)

## Preprocessing
### Ubuntu 24.04 Environment

```
$ sudo apt -y install build-essential cmake
```

### Rocky Linux 10.2 Environment

```
$ sudo dnf install epel-release
$ sudo dnf config-manager --set-enabled crb
$ sudo dnf groupinstall "Development Tools"
$ sudo dnf install cmake
```

## Build and Install Dependency Libraries
### MinIO C++ Client SDK, LIBZIPPP

```
$ git clone https://github.com/microsoft/vcpkg.git
$ cd vcpkg
$ ./bootstrap-vcpkg.sh
$ export VCPKG_ROOT=<VCPKG_INSTALL_DIR>
$ export PATH=$VCPKG_ROOT:$PATH
$ export VCPKG_DEFAULT_TRIPLET=x64-linux
$ vcpkg install minio-cpp libzippp
```

### GoogleTest(Development Only)

```
$ git clone https://github.com/google/googletest.git
$ cd googletest
$ git checkout v1.14.0
$ mkdir build
$ cd build
$ cmake -DCMAKE_INSTALL_PREFIX=<GOOGLETEST_INSTALL_DIR> ..
$ make
$ make install
```

## Getting started

Build and install after installing the required libraries.

### Release

```
$ mkdir build
$ cd build
$ cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR> \
        -DCMAKE_TOOLCHAIN_FILE=../vcpkg/scripts/buildsystems/vcpkg.cmake ..
$ make
$ make install
```

### IBM DACC backend (optional)

The IBM DACC backend requires quantum-system-client (C++ API) installed separately.
Set the backend settings in `src/backends/ibm_dacc/ibm_dacc_config.hpp` before building.

| Option | Default | Description |
|---|---|---|
| `REXAPIS_WITH_IBM_DACC` | `OFF` | Build the IBM DACC backend (`REXAPIS_QC_TYPE_IBM_DACC`). |
| `QUANTUM_SYSTEM_CLIENT_ROOT` | `$HOME/.local/quantum-system-client` | Install prefix of quantum-system-client (`include/` and `lib/libquantum_system_cxxapi.a`). |

```
$ cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR> \
        -DCMAKE_TOOLCHAIN_FILE=../vcpkg/scripts/buildsystems/vcpkg.cmake \
        -DREXAPIS_WITH_IBM_DACC=ON \
        -DQUANTUM_SYSTEM_CLIENT_ROOT=<QUANTUM_SYSTEM_CLIENT_DIR> ..
```

quantum-system-client is linked statically, so the installed library has no extra runtime dependency.

### Develop

```
$ mkdir build
$ cd build
$ cmake -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR> \
        -DCMAKE_TOOLCHAIN_FILE=../vcpkg/scripts/buildsystems/vcpkg.cmake ..
$ make
```

