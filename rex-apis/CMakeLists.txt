cmake_minimum_required(VERSION 3.16 FATAL_ERROR)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_VERBOSE_MAKEFILE 1)
set(CMAKE_FIND_DEBUG_MODE 0)

if(NOT DEFINED VCPKG_TARGET_TRIPLET AND DEFINED ENV{VCPKG_DEFAULT_TRIPLET})
  set(VCPKG_TARGET_TRIPLET "$ENV{VCPKG_DEFAULT_TRIPLET}")
endif()

project(rexapis VERSION "1.0.0")

set(PROJECT_INCLUDE_DIR     ${PROJECT_SOURCE_DIR}/include)

message(STATUS "VARIABLES")
message(STATUS "  CMAKE_SOURCE_DIR        = ${CMAKE_SOURCE_DIR}")
message(STATUS "  CMAKE_BINARY_DIR        = ${CMAKE_BINARY_DIR}")
message(STATUS "  CMAKE_MODULE_PATH       = ${CMAKE_MODULE_PATH}")
message(STATUS "  PROJECT_NAME            = ${PROJECT_NAME}")
message(STATUS "  PROJECT_VERSION         = ${PROJECT_VERSION}")
message(STATUS "  PROJECT_VERSION_MAJOR   = ${PROJECT_VERSION_MAJOR}")
message(STATUS "  PROJECT_VERSION_MINOR   = ${PROJECT_VERSION_MINOR}")
message(STATUS "  PROJECT_VERSION_PATCH   = ${PROJECT_VERSION_PATCH}")
message(STATUS "  PROJECT_SOURCE_DIR      = ${PROJECT_SOURCE_DIR}")
message(STATUS "  PROJECT_BINARY_DIR      = ${PROJECT_BINARY_DIR}")
message(STATUS "  PROJECT_INCLUDE_DIR     = ${PROJECT_INCLUDE_DIR}")
message(STATUS "  VCPKG_DEFAULT_TRIPLET   = ${VCPKG_DEFAULT_TRIPLET}")
message(STATUS "  VCPKG_TARGET_TRIPLET    = ${VCPKG_TARGET_TRIPLET}")

find_package(miniocpp CONFIG REQUIRED)
find_package(libzippp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)

# libuuid (util-linux) is a system package, not from vcpkg
find_package(PkgConfig REQUIRED)
pkg_check_modules(UUID REQUIRED IMPORTED_TARGET uuid)

# IBM DACC backend; quantum-system-client is installed separately
option(REXAPIS_WITH_IBM_DACC "Build the IBM DACC backend with quantum-system-client" OFF)
if(REXAPIS_WITH_IBM_DACC)
  set(QUANTUM_SYSTEM_CLIENT_ROOT "$ENV{HOME}/.local/quantum-system-client"
      CACHE PATH "Install prefix of quantum-system-client")
  list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
  find_package(QuantumSystemClient REQUIRED)
endif()
message(STATUS "  REXAPIS_WITH_IBM_DACC   = ${REXAPIS_WITH_IBM_DACC}")

add_subdirectory(src)
add_subdirectory(app)

if (${CMAKE_BUILD_TYPE} MATCHES Debug)
  add_subdirectory(test)
endif()

