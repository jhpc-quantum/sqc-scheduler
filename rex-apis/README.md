# REX APIS

`rex-apis` provides a C API (`include/rexapis.h`, the only installed header)
to submit, query, cancel and delete jobs on quantum computers (Slurm, OQTOPUS,
and optionally IBM DACC).

## Architecture

See [Architecture](../docs/ARCHITECTURE.md#rex-apis).

## Dependencies

| Library | Source | Package |
|---|---|---|
| [libcurl](https://curl.se/libcurl/) | vcpkg | `curl` |
| [JSON for Modern C++](https://github.com/nlohmann/json) | vcpkg | `nlohmann-json` |
| [MinIO C++ Client SDK for Amazon S3 Compatible Cloud Storage](https://github.com/minio/minio-cpp) | vcpkg | `minio-cpp` |
| [LIBZIPPP](https://github.com/ctabin/libzippp) | vcpkg | `libzippp` |
| [libuuid (util-linux)](https://github.com/util-linux/util-linux) | OS package | `uuid-dev` (Ubuntu), `libuuid-devel` (Rocky Linux) |

## Build

See [Build and Install REX APIS](../docs/BUILD_MANUAL.md#build-and-install-rex-apis)
for the dependency libraries and the release build.
The following builds also need the dependency libraries and `VCPKG_ROOT` set there.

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
        -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake \
        -DREXAPIS_WITH_IBM_DACC=ON \
        -DQUANTUM_SYSTEM_CLIENT_ROOT=<QUANTUM_SYSTEM_CLIENT_DIR> ..
```

quantum-system-client is linked statically, so the installed library has no extra runtime dependency.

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

### Develop

```
$ mkdir build
$ cd build
$ cmake -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR> \
        -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake ..
$ make
```

