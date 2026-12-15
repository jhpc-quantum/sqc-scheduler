#!/usr/bin/env bash
#
# build-rex-apis-deps.sh - Build and install the third-party libraries
#                          required by rex-apis.
#
# Installed dependencies:
#   * vcpkg + minio-cpp + libzippp + curl + nlohmann-json
#
# Usage:
#   ./build-rex-apis-deps.sh
#

# Load common path definitions and helper functions.
. "$(cd "$(dirname "$0")" && pwd)/build-common.sh"

# ---------------------------------------------------------------------------
# vcpkg + minio-cpp + libzippp + curl + nlohmann-json
# ---------------------------------------------------------------------------
build_vcpkg_packages() {
    log_step "Installing minio-cpp, libzippp, curl and nlohmann-json via vcpkg"

    clone_repo "https://github.com/microsoft/vcpkg.git" "${VCPKG_ROOT}"

    # Bootstrap vcpkg only when the executable does not exist yet.
    if [ ! -x "${VCPKG_ROOT}/vcpkg" ]; then
        log_info "bootstrapping vcpkg"
        (cd "${VCPKG_ROOT}" && ./bootstrap-vcpkg.sh) \
            || die "failed to bootstrap vcpkg"
    else
        log_info "vcpkg already bootstrapped (skip)"
    fi

    log_info "installing minio-cpp, libzippp, curl and nlohmann-json via vcpkg"
    (
        export VCPKG_ROOT
        export PATH="${VCPKG_ROOT}:${PATH}"
        vcpkg install minio-cpp libzippp curl nlohmann-json
    ) || die "vcpkg install of rex-apis dependencies failed"
}

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------
build_vcpkg_packages

log_info "all rex-apis dependencies were built and installed successfully"
