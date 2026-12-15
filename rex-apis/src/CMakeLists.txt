set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib")
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)

set(SRC_SOURCE_FILES
    capi/rexapis.cpp
)

add_library(rexapis SHARED ${SRC_SOURCE_FILES})

target_include_directories(rexapis PRIVATE
                           ${CMAKE_SOURCE_DIR}/vcpkg/installed/${VCPKG_TARGET_TRIPLET}/include
                           ${PROJECT_INCLUDE_DIR}
)

target_link_libraries(rexapis PRIVATE
                      rexapis_backends
                      rexapis_adapters
                      miniocpp::miniocpp
                      libzippp::libzippp
)

# Export only the C API so that bundled OpenSSL/curl symbols do not clash with the host process
set(REXAPIS_VERSION_SCRIPT ${PROJECT_SOURCE_DIR}/cmake/version.map)
target_link_options(rexapis PRIVATE "LINKER:--version-script=${REXAPIS_VERSION_SCRIPT}")
set_target_properties(rexapis PROPERTIES LINK_DEPENDS ${REXAPIS_VERSION_SCRIPT})

# Library-independent ports and logic (std only, not installed)
set(CORE_SOURCE_FILES
    core/result.cpp
    core/http_url.cpp
    core/api_call.cpp
    core/http_multipart.cpp
    core/log.cpp
)
add_library(rexapis_core STATIC ${CORE_SOURCE_FILES})
set_target_properties(rexapis_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(rexapis_core PUBLIC ${PROJECT_SOURCE_DIR}/src)

# Third-party implementations of core ports (not installed)
set(ADAPTERS_SOURCE_FILES
    adapters/curl/http_client_curl.cpp
    adapters/nlohmann/json_nlohmann.cpp
    adapters/libzippp/archive_libzippp.cpp
    adapters/minio/object_store_minio.cpp
)
add_library(rexapis_adapters STATIC ${ADAPTERS_SOURCE_FILES})
target_compile_definitions(rexapis_adapters PRIVATE REXAPIS_VERSION="${PROJECT_VERSION}")
set_target_properties(rexapis_adapters PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(rexapis_adapters
                      PUBLIC
                        rexapis_core
                      PRIVATE
                        OpenSSL::SSL
                        OpenSSL::Crypto
                        CURL::libcurl
                        nlohmann_json::nlohmann_json
                        libzippp::libzippp
                        miniocpp::miniocpp
)

# QC backends built on core ports (not installed)
set(BACKENDS_SOURCE_FILES
    backends/backend.cpp
    backends/oqtopus/oqtopus_api.cpp
    backends/oqtopus/oqtopus_backend.cpp
    backends/slurm/slurm_api.cpp
    backends/slurm/slurm_config.cpp
    backends/slurm/slurm_job.cpp
    backends/slurm/slurm_backend.cpp
    backends/ibm_dacc/ibm_dacc_api.cpp
    backends/ibm_dacc/ibm_dacc_backend.cpp
)
add_library(rexapis_backends STATIC ${BACKENDS_SOURCE_FILES})
set_target_properties(rexapis_backends PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(rexapis_backends PRIVATE ${PROJECT_INCLUDE_DIR})
target_link_libraries(rexapis_backends PUBLIC rexapis_core)

# IBM DACC ports implemented with quantum-system-client (not installed)
if(REXAPIS_WITH_IBM_DACC)
  add_library(rexapis_qsclient STATIC adapters/qsclient/quantum_system_qsclient.cpp)
  set_target_properties(rexapis_qsclient PROPERTIES
                        POSITION_INDEPENDENT_CODE ON
                        CXX_VISIBILITY_PRESET hidden
                        VISIBILITY_INLINES_HIDDEN ON)
  target_link_libraries(rexapis_qsclient
                        PUBLIC
                          rexapis_core
                        PRIVATE
                          QuantumSystemClient::cxxapi
  )
  target_link_libraries(rexapis PRIVATE rexapis_qsclient)
  target_compile_definitions(rexapis PRIVATE REXAPIS_WITH_IBM_DACC)
  # Keep Rust and quantum-system-client symbols out of the dynamic symbol table
  target_link_options(rexapis PRIVATE "LINKER:--exclude-libs,libquantum_system_cxxapi.a")
endif()

# Only the C API header is public
install(FILES
          ${PROJECT_INCLUDE_DIR}/rexapis.h
        DESTINATION
          include
)

install(TARGETS
          rexapis
        DESTINATION
          lib
)

