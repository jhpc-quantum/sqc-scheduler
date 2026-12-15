# sources
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)

set(SLURM_APP_SOURCE_FILES
    slurm_app.c
)
add_executable(slurm-app ${SLURM_APP_SOURCE_FILES})
target_include_directories(slurm-app PRIVATE
                           ${PROJECT_INCLUDE_DIR}
)
target_link_libraries(slurm-app PRIVATE
                      rexapis
)

set(OQTOPUS_APP_SOURCE_FILES
    oqtopus_app.c
)
add_executable(oqtopus-app ${OQTOPUS_APP_SOURCE_FILES})
target_include_directories(oqtopus-app PRIVATE
                           ${PROJECT_INCLUDE_DIR}
)
target_link_libraries(oqtopus-app PRIVATE
                      rexapis
)

# IBM DACC is available only when built with REXAPIS_WITH_IBM_DACC
if(REXAPIS_WITH_IBM_DACC)
  set(IBMDACC_APP_SOURCE_FILES
      ibmdacc_app.c
  )
  add_executable(ibmdacc-app ${IBMDACC_APP_SOURCE_FILES})
  target_include_directories(ibmdacc-app PRIVATE
                             ${PROJECT_INCLUDE_DIR}
  )
  target_link_libraries(ibmdacc-app PRIVATE
                        rexapis
  )
endif()
