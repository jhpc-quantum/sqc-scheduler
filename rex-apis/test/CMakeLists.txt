find_package(GTest REQUIRED)
message(STATUS "  GTEST_INCLUDE_DIRS    = ${GTEST_INCLUDE_DIRS}")
message(STATUS "  GTEST_LIBRARIES       = ${GTEST_LIBRARIES}")
message(STATUS "  GTEST_MAIN_LIBRARIES  = ${GTEST_MAIN_LIBRARIES}")
message(STATUS "  GTEST_BOTH_LIBRARIES  = ${GTEST_BOTH_LIBRARIES}")

set(REXAPIS_CORE_TEST_SOURCE_FILES
    core/result_test.cpp
    core/http_url_test.cpp
    core/json_test.cpp
    core/response_test.cpp
    core/api_call_test.cpp
    core/http_client_curl_test.cpp
    core/http_multipart_test.cpp
    core/archive_test.cpp
    core/log_test.cpp
    core/uuid_test.cpp
)
add_executable(rexapis-core-test ${REXAPIS_CORE_TEST_SOURCE_FILES})
add_dependencies(rexapis-core-test GTest::gtest)
target_include_directories(rexapis-core-test PRIVATE
                           ${PROJECT_SOURCE_DIR}/test
)
target_link_libraries(rexapis-core-test PRIVATE
                      GTest::gtest_main
                      rexapis_adapters
                      libzippp::libzippp
)

# Offline tests (no network access)
set(REXAPIS_BACKENDS_OFFLINE_TEST_SOURCE_FILES
    backends/oqtopus_backend_offline_test.cpp
    backends/slurm_backend_offline_test.cpp
    backends/slurm_job_test.cpp
    backends/ibm_dacc_backend_offline_test.cpp
)
add_executable(rexapis-backends-offline-test ${REXAPIS_BACKENDS_OFFLINE_TEST_SOURCE_FILES})
add_dependencies(rexapis-backends-offline-test GTest::gtest)
target_include_directories(rexapis-backends-offline-test PRIVATE
                           ${PROJECT_SOURCE_DIR}/test
                           ${PROJECT_INCLUDE_DIR}
)
target_link_libraries(rexapis-backends-offline-test PRIVATE
                      GTest::gtest_main
                      rexapis_backends
                      rexapis_adapters
                      libzippp::libzippp
)

# Tests against real environments (skipped when kBaseUrl is empty)
add_executable(rexapis-oqtopus-backend-test
               backends/oqtopus_backend_test.cpp
)
add_dependencies(rexapis-oqtopus-backend-test GTest::gtest)
target_include_directories(rexapis-oqtopus-backend-test PRIVATE
                           ${PROJECT_SOURCE_DIR}/test
)
target_link_libraries(rexapis-oqtopus-backend-test PRIVATE
                      GTest::gtest_main
                      rexapis_backends
                      rexapis_adapters
)

add_executable(rexapis-slurm-backend-test
               backends/slurm_backend_test.cpp
)
add_dependencies(rexapis-slurm-backend-test GTest::gtest)
target_include_directories(rexapis-slurm-backend-test PRIVATE
                           ${PROJECT_SOURCE_DIR}/test
                           ${PROJECT_INCLUDE_DIR}
)
target_link_libraries(rexapis-slurm-backend-test PRIVATE
                      GTest::gtest_main
                      rexapis_backends
                      rexapis_adapters
)

if(REXAPIS_WITH_IBM_DACC)
  add_executable(rexapis-ibm-dacc-backend-test
                 backends/ibm_dacc_backend_test.cpp
  )
  add_dependencies(rexapis-ibm-dacc-backend-test GTest::gtest)
  target_include_directories(rexapis-ibm-dacc-backend-test PRIVATE
                             ${PROJECT_SOURCE_DIR}/test
                             ${PROJECT_INCLUDE_DIR}
  )
  target_link_libraries(rexapis-ibm-dacc-backend-test PRIVATE
                        GTest::gtest_main
                        rexapis_backends
                        rexapis_qsclient
                        rexapis_adapters
  )
endif()

# C API tests through the shared library (localhost only)
set(REXAPIS_CAPI_TEST_SOURCE_FILES
    capi/rexapis_capi_test.cpp
)
add_executable(rexapis-capi-test ${REXAPIS_CAPI_TEST_SOURCE_FILES})
add_dependencies(rexapis-capi-test GTest::gtest)
target_include_directories(rexapis-capi-test PRIVATE
                           ${PROJECT_INCLUDE_DIR}
)
target_link_libraries(rexapis-capi-test PRIVATE
                      GTest::gtest_main
                      rexapis
)
