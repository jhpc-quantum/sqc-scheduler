# Build SQC Scheduler Manually

This document describes the steps that `scripts/build-app-sqc-scheduler.sh` runs.
Use the script for a normal build: see [Build SQC Scheduler](BUILD.md) or
[Build SQC Scheduler(Fugaku)](BUILD_FUGAKU.md).
If a version or an option differs from the scripts (`scripts/build-*.sh`), the scripts are correct.

## Prerequisites

Install the packages listed in [Build SQC Scheduler](BUILD.md#prerequisites).

On Fugaku, load the packages and apply the patches described in
[Build SQC Scheduler(Fugaku)](BUILD_FUGAKU.md).

## Set environment variables

| Variable | Description |
|---|---|
| `SQC_SRC` | Top directory of the SQC Scheduler source. |
| `SQC_WORK` | Directory for the source of the external libraries. |
| `SQC_EXTERN_LIB_HOME` | Install directory of the libraries. |

```
$ export SQC_SRC=<SQC_SCHEDULER_SOURCE_DIR>
$ export SQC_WORK=<WORK_DIR>
$ export SQC_EXTERN_LIB_HOME=/usr/local
```

On Fugaku, set `SQC_EXTERN_LIB_HOME` to a directory such as
`/data/<gid>/<uid>/sqc_extern_lib`, and run `make install` without `sudo`.

## Build and Install REX APIS

1.Install the dependency libraries
```
$ cd $SQC_WORK
$ git clone https://github.com/microsoft/vcpkg.git
$ cd vcpkg
$ ./bootstrap-vcpkg.sh
$ export VCPKG_ROOT=$(pwd)
$ export PATH=$VCPKG_ROOT:$PATH
$ export VCPKG_DEFAULT_TRIPLET=x64-linux
$ vcpkg install minio-cpp libzippp curl nlohmann-json
```

2.Build and Install
```
$ cd $SQC_SRC/rex-apis
$ mkdir build
$ cd build
$ cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=$SQC_EXTERN_LIB_HOME/rex-apis \
        -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake ..
$ make
$ sudo make install
```

See [REX APIS](../rex-apis/README.md#build) for the IBM DACC backend and the debug build.

## Build and Install gRPC Job Broker

1.Build and Install gRPC
```
$ cd $SQC_WORK
$ git clone --recurse-submodules -b v1.66.0 --depth 1 --shallow-submodules https://github.com/grpc/grpc
$ mkdir -p grpc/cmake/build
$ cd grpc/cmake/build
$ cmake -DgRPC_INSTALL=ON -DgRPC_BUILD_TESTS=OFF \
        -DCMAKE_INSTALL_PREFIX=$SQC_EXTERN_LIB_HOME/grpc ../..
$ make
$ sudo make install
```

protobuf is also installed under `$SQC_EXTERN_LIB_HOME/grpc`.
gRPC does not work correctly with other versions of protobuf, so use
`$SQC_EXTERN_LIB_HOME/grpc/bin/protoc` to compile the `*.proto` files of gRPC.

2.Build and Install gRPC Job Broker
```
$ export PATH=$SQC_EXTERN_LIB_HOME/grpc/bin:$PATH
$ cd $SQC_SRC/grpc-job-broker
$ mkdir build
$ cd build
$ cmake -DCMAKE_INSTALL_PREFIX=$SQC_EXTERN_LIB_HOME/grpc-job-broker \
        -DCMAKE_PREFIX_PATH=$SQC_EXTERN_LIB_HOME/grpc ..
$ make
$ sudo make install
```

## Build Super Quantum Computer RPC Scheduler

1.Build and Install MUNGE (only if the OS package is not available, e.g. on Fugaku)
```
$ cd $SQC_WORK
$ git clone https://github.com/dun/munge.git
$ cd munge
$ git checkout munge-0.5.16
$ ./bootstrap
$ ./configure --prefix=$SQC_EXTERN_LIB_HOME/munge
$ make
$ sudo make install
```

2.Build and Install protobuf
```
$ cd $SQC_WORK
$ git clone https://github.com/protocolbuffers/protobuf.git
$ cd protobuf
$ git checkout v22.5
$ git submodule update --init --recursive
$ sed -i '71,73d' third_party/abseil-cpp/CMakeLists.txt
$ mkdir build
$ cd build
$ cmake -DCMAKE_INSTALL_PREFIX=$SQC_EXTERN_LIB_HOME/protobuf -Dprotobuf_BUILD_TESTS=OFF ..
$ make
$ sudo make install
```

3.Build and Install protobuf-c

Set `PKG_CONFIG_PATH` to the directory that exists: `lib/pkgconfig` on Ubuntu,
`lib64/pkgconfig` on Rocky Linux and Fugaku.
```
$ cd $SQC_WORK
$ git clone https://github.com/protobuf-c/protobuf-c.git
$ cd protobuf-c
$ git checkout v1.5.0
$ export PKG_CONFIG=/usr/bin/pkg-config
$ export PKG_CONFIG_PATH=$SQC_EXTERN_LIB_HOME/protobuf/lib/pkgconfig
$ ./autogen.sh
$ ./configure --prefix=$SQC_EXTERN_LIB_HOME/protobuf-c
$ make
$ make check
$ sudo make install
```

4.Install jwt-cpp
```
$ cd $SQC_WORK
$ git clone https://github.com/Thalhammer/jwt-cpp.git
$ sudo mkdir -p $SQC_EXTERN_LIB_HOME/jwt-cpp
$ sudo cp -r jwt-cpp/include $SQC_EXTERN_LIB_HOME/jwt-cpp
```

5.Set the URL and token to use QC

See [Build SQC Scheduler](BUILD.md#build).

6.Set the DB file (optional)

The default is `$SQC_EXTERN_LIB_HOME/var/sqc-scheduler/sqc-scheduler.db` with the `configure` options in step 8.
To change it, edit the following definition.
```
$ vi $SQC_SRC/sqc-rpc-sched/app/include/sqc_rpc_sched_macros.h
```
```
#define SQC_RPC_SCHED_DB_FILE "<DB_FILE_PATH>"
```

7.Delete old libraries, if installed
```
$ sudo rm -f /usr/local/lib/libsqc_dbmgr.* \
             /usr/local/lib/libsqc_modtmpl.* \
             /usr/local/lib/libsqc_util.*
```

8.Build and Install `sqc_rpc_sched`

Add `--with-munge=$SQC_EXTERN_LIB_HOME/munge` if MUNGE was built in step 1.
```
$ cd $SQC_SRC/sqc-rpc-sched
$ ./configure --prefix=$SQC_EXTERN_LIB_HOME \
              --with-protobuf_c=$SQC_EXTERN_LIB_HOME/protobuf-c \
              --with-rexapis=$SQC_EXTERN_LIB_HOME/rex-apis \
              --with-jobbroker=$SQC_EXTERN_LIB_HOME/grpc-job-broker \
              --with-jwt-cpp=$SQC_EXTERN_LIB_HOME/jwt-cpp
$ make
$ sudo make install
```

To install and configure the server, see
[Install and Configure SQC Scheduler(Server)](INSTALL_SERVER.md) with `SQC_HOME` set to `$SQC_EXTERN_LIB_HOME`.

## Unit Test

1.Install Unity
```
$ cd $SQC_WORK
$ git clone https://github.com/ThrowTheSwitch/Unity.git
$ cd Unity
$ mkdir build
$ cd build
$ cmake -DCMAKE_INSTALL_PREFIX=$SQC_EXTERN_LIB_HOME/Unity ..
$ make
$ sudo make install
```

2.Build
```
$ cd $SQC_SRC/sqc-rpc-sched
$ ./configure --enable-developer --with-unity=$SQC_EXTERN_LIB_HOME/Unity \
              --with-protobuf_c=$SQC_EXTERN_LIB_HOME/protobuf-c \
              --with-rexapis=$SQC_EXTERN_LIB_HOME/rex-apis \
              --with-jobbroker=$SQC_EXTERN_LIB_HOME/grpc-job-broker \
              --with-jwt-cpp=$SQC_EXTERN_LIB_HOME/jwt-cpp
$ make
```

3.Run Test
```
$ make ut-run
```
