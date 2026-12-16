# Find quantum-system-client (C++ API, static library built from Rust)
#
# Input:  QUANTUM_SYSTEM_CLIENT_ROOT  install prefix holding include/ and lib/
# Output: QuantumSystemClient::cxxapi imported target

find_path(QuantumSystemClient_INCLUDE_DIR quantum-system-cxxapi/src/lib.rs.h
  PATHS
    ${QUANTUM_SYSTEM_CLIENT_ROOT}
  PATH_SUFFIXES
    include
  NO_DEFAULT_PATH
  NO_CMAKE_FIND_ROOT_PATH
)

find_library(QuantumSystemClient_LIBRARY
  NAMES
    libquantum_system_cxxapi.a
  PATHS
    ${QUANTUM_SYSTEM_CLIENT_ROOT}
  PATH_SUFFIXES
    lib
  NO_DEFAULT_PATH
  NO_CMAKE_FIND_ROOT_PATH
)

mark_as_advanced(
  QuantumSystemClient_INCLUDE_DIR
  QuantumSystemClient_LIBRARY
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(QuantumSystemClient
  REQUIRED_VARS
    QuantumSystemClient_LIBRARY
    QuantumSystemClient_INCLUDE_DIR
)

if(QuantumSystemClient_FOUND AND NOT TARGET QuantumSystemClient::cxxapi)
  find_package(Threads REQUIRED)
  add_library(QuantumSystemClient::cxxapi STATIC IMPORTED)
  # Rust std needs threads, dl and libm
  set_target_properties(QuantumSystemClient::cxxapi PROPERTIES
    IMPORTED_LOCATION "${QuantumSystemClient_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${QuantumSystemClient_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES "Threads::Threads;${CMAKE_DL_LIBS};m"
  )
endif()
