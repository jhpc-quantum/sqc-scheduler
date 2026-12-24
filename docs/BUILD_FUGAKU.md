# Build SQC Scheduler(Fugaku)

See [Build SQC Scheduler Manually](BUILD_MANUAL.md) for the steps the build scripts run.

## Build in Fugaku

### Load the packages needed for the build

```
$ . /vol0004/apps/oss/spack/share/spack/setup-env.sh
$ spack load gcc
$ spack load gcc@14.3.0/x55ohwd
$ spack load python
$ spack load python@3.13.5/xwl6x7i
```

### Set environment variables

```
$ mkdir /data/<gid>/<uid>/sqc
$ export SQC_HOME=/data/<gid>/<uid>/sqc
```

The following files are placed in <SQC_HOME>:

* `sqc-scheduler.tgz`

### Build

1.Extract the .tar.gz file
```
$ cd $SQC_HOME
$ tar zxvf sqc-scheduler.tgz
$ cd sqc-scheduler
```

2.Change the path to the external library directory
```
$ vi scripts/build-common.sh
```
```
-EXTERNAL_ROOT="${EXTERNAL_ROOT:-${HOME}/.local}"
+EXTERNAL_ROOT="${EXTERNAL_ROOT:-${SQC_HOME}}"
```

3.Apply the following patch
```
$ vi sqc-rpc-sched/app/sqc_rpc_sched/Makefile.in
```
```
--- a/sqc-rpc-sched/app/sqc_rpc_sched/Makefile.in
+++ b/sqc-rpc-sched/app/sqc_rpc_sched/Makefile.in
@@ -16,6 +16,8 @@ SRCS          =       main.c modules.c
 CPPFLAGS       +=      -I$(APP_INC_BUILDDIR)
 CPPFLAGS       +=      -I$(APP_INC_SRCDIR)
 
+LDFLAGS                +=      -lssl -lcrypto
+
 DEP_LIBS       =       $(DEP_SQC_UTIL_LIB)
 DEP_LIBS       +=      $(DEP_APP_MODTMPL_LIB)
 DEP_LIBS       +=      $(DEP_APP_DBMGR_LIB)
```

```
$ vi sqc-rpc-sched/app/sqc_rpc_client/Makefile.in
```
```
--- a/sqc-rpc-sched/app/sqc_rpc_client/Makefile.in
+++ b/sqc-rpc-sched/app/sqc_rpc_client/Makefile.in
@@ -16,6 +16,9 @@ SRCS          =       adm_del_jobs.c adm_add_user.c adm_set_user_status.c cancel.c \
 include $(MKRULES_BUILDDIR)/vars.mk
 
 CPPFLAGS       +=      -I$(APP_INC_BUILDDIR) -I$(APP_INC_SRCDIR)
+
+LDFLAGS                +=      -lssl -lcrypto
+
 DEP_LIBS       +=      $(DEP_SQC_UTIL_LIB)
 DEP_LIBS       +=      $(DEP_APP_RPC_LIB)
 DEP_LIBS       +=      $(DEP_APP_SQC_RPC_COMMON_LIB)
```

4.Set the connection settings of the QC to use

See [Build](BUILD.md#build) for the values.
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_slurm_driver.c
```
```
#define SLURM_REST_SYSTEM "dummy"
#define SLURM_REST_BASE_URL "slurm-dummy-url"
#define SLURM_REST_TOKEN "slurm-dummy-token"
#define SLURM_REST_ACCOUNT "" // account of system token jobs; not sent if empty
```
```
$ vi sqc-rpc-sched/app/qc_invoker/qc_invoker_oqtopus_driver.c
```
```
#define OQTOPUS_REST_BASE_URL "oqtopus-dummy-url"
#define OQTOPUS_REST_TOKEN "oqtopus-dummy-token"
```

5.Build (MUNGE is built from source)
```
$ BUILD_MUNGE=ON ./scripts/build-app-sqc-scheduler.sh
```

