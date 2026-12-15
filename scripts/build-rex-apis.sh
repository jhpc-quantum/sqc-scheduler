#!/usr/bin/env bash
#
# build-rex-apis.sh - Build and install rex-apis (REX APIS) itself.
#
# This script builds only the rex-apis source tree.
# The dependency libraries must already be installed by build-rex-apis-deps.sh,
# so this script alone is sufficient to rebuild rex-apis after modifying its source code.
#
# Usage:
#   ./build-rex-apis.sh [build_type]
#
# Arguments:
#   build_type             CMAKE_BUILD_TYPE (default: Release).
#                          Release, Debug, RelWithDebInfo or MinSizeRel.
#                          Debug also builds the rex-apis tests (requires GoogleTest).
#
# Environment variables:
#   REXAPIS_WITH_IBM_DACC  ON to build the IBM DACC backend (default: OFF).
#                          Requires quantum-system-client installed in
#                          QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX.
#

# Load common path definitions and helper functions.
. "$(cd "$(dirname "$0")" && pwd)/build-common.sh"

# Build type given as the first argument (default: Release).
BUILD_TYPE="${1:-Release}"

# IBM DACC backend (optional).
REXAPIS_WITH_IBM_DACC="${REXAPIS_WITH_IBM_DACC:-OFF}"
IBM_DACC_CMAKE_ARGS=("-DREXAPIS_WITH_IBM_DACC=${REXAPIS_WITH_IBM_DACC}")
case "${REXAPIS_WITH_IBM_DACC}" in
    ON)
        IBM_DACC_CMAKE_ARGS+=("-DQUANTUM_SYSTEM_CLIENT_ROOT=${QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX}")
        [ -f "${QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX}/include/quantum-system-cxxapi/src/lib.rs.h" ] \
            && [ -f "${QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX}/lib/libquantum_system_cxxapi.a" ] \
            || die "quantum-system-client not found: ${QUANTUM_SYSTEM_CLIENT_INSTALL_PREFIX}"
        ;;
    OFF) ;;
    *) die "REXAPIS_WITH_IBM_DACC must be ON or OFF: ${REXAPIS_WITH_IBM_DACC}" ;;
esac

[ -d "${REX_APIS_SRC_DIR}" ] || die "rex-apis source not found: ${REX_APIS_SRC_DIR}"
[ -f "${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" ] \
    || die "vcpkg toolchain not found: run build-rex-apis-deps.sh first"

BUILD_DIR="${REX_APIS_SRC_DIR}/build"
if [ -d "${BUILD_DIR}" ]; then
    log_info "Removing existing build directory: ${BUILD_DIR}"
    rm -rf "${BUILD_DIR}"
fi

ensure_dir "${BUILD_DIR}"
cd "${BUILD_DIR}" || die "failed to cd into build directory: ${BUILD_DIR}"

cmake -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
      -DCMAKE_INSTALL_PREFIX="${REX_APIS_INSTALL_PREFIX}" \
      -DCMAKE_TOOLCHAIN_FILE="${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" \
      "${IBM_DACC_CMAKE_ARGS[@]}" \
      .. || die "cmake configuration of rex-apis failed"

make -j "${MAKE_JOBS}" || die "build of rex-apis failed"

# Install so that sqc-rpc-sched can link against the rex-apis library.
make install || die "installation of rex-apis failed"

log_info "rex-apis (${BUILD_TYPE}, IBM DACC ${REXAPIS_WITH_IBM_DACC}) was built and installed into ${REX_APIS_INSTALL_PREFIX}"
