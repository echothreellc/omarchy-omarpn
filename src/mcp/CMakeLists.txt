option(OMARPN_MCP_HTTP "Enable MCP over loopback HTTP" ON)
option(OMARPN_MCP_STDIO "Enable MCP over standard streams" ON)
option(OMARPN_MCP_UNIX "Enable MCP over private Unix sockets" ON)
if(NOT OMARPN_MCP_HTTP AND NOT OMARPN_MCP_STDIO AND NOT OMARPN_MCP_UNIX)
  message(FATAL_ERROR "Enable at least one MCP transport")
endif()

add_executable(omarpn-mcp main.cpp)
set_target_properties(omarpn-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(omarpn-mcp PRIVATE Qt6::Core)
target_compile_options(omarpn-mcp PRIVATE -Wall -Wextra)
target_compile_definitions(omarpn-mcp PRIVATE
    MCP_UNIX=$<BOOL:${OMARPN_MCP_UNIX}>
    MCP_HTTP=$<BOOL:${OMARPN_MCP_HTTP}> MCP_STDIO=$<BOOL:${OMARPN_MCP_STDIO}>
    OMARPN_VERSION="${PROJECT_VERSION}")
install(TARGETS omarpn-mcp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT mcp)
add_test(NAME version-omarpn-mcp COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/version.py
         $<TARGET_FILE:omarpn-mcp> ${PROJECT_VERSION})
add_test(NAME mcp-options COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/mcp_options.py
         $<TARGET_FILE:omarpn-mcp> ${OMARPN_MCP_HTTP} ${OMARPN_MCP_STDIO} ${OMARPN_MCP_UNIX})

target_sources(omarpn-mcp PRIVATE console.cpp)
pkg_check_modules(SIMDJSON REQUIRED IMPORTED_TARGET simdjson>=5)
target_sources(omarpn-mcp PRIVATE protocol.cpp)
target_link_libraries(omarpn-mcp PRIVATE PkgConfig::SIMDJSON)
target_sources(omarpn-mcp PRIVATE calculate.cpp typed.cpp)
qt_add_resources(omarpn-mcp "mcp_tool" PREFIX "/mcp" FILES calculate.json)
target_link_libraries(omarpn-mcp PRIVATE omarpn_core PkgConfig::MPFR PkgConfig::GMPXX)
add_executable(omarpn-mcp-spectrum-test ${PROJECT_SOURCE_DIR}/tests/mcp_spectrum.cpp)
target_include_directories(omarpn-mcp-spectrum-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(omarpn-mcp-spectrum-test PRIVATE Qt6::Core)
add_test(NAME mcp-spectrum COMMAND omarpn-mcp-spectrum-test)
if(OMARPN_MCP_HTTP OR OMARPN_MCP_UNIX)
  target_sources(omarpn-mcp PRIVATE runtime.cpp)
endif()
if(OMARPN_MCP_STDIO OR OMARPN_MCP_UNIX)
  target_sources(omarpn-mcp PRIVATE channel.cpp)
endif()
if(OMARPN_MCP_UNIX)
  target_sources(omarpn-mcp PRIVATE local.cpp)
  add_executable(omarpn-mcp-peer-test ${PROJECT_SOURCE_DIR}/tests/mcp_peer.cpp)
  set_target_properties(omarpn-mcp-peer-test PROPERTIES AUTOMOC OFF)
  add_test(NAME mcp-peer COMMAND omarpn-mcp-peer-test)
  add_test(NAME mcp-harness-unix COMMAND ${PROJECT_SOURCE_DIR}/bin/mcp-test
           --spawn $<TARGET_FILE:omarpn-mcp> --transport unix --group all)
  add_test(NAME mcp-unix COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_unix.py
           $<TARGET_FILE:omarpn-mcp>)
  set_tests_properties(mcp-unix PROPERTIES TIMEOUT 45)
endif()
if(OMARPN_MCP_STDIO)
  add_test(NAME mcp-harness-stdio COMMAND ${PROJECT_SOURCE_DIR}/bin/mcp-test
           --spawn $<TARGET_FILE:omarpn-mcp> --group all)
  add_test(NAME mcp-complex-arrays COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_complex.py
           $<TARGET_FILE:omarpn-mcp>)
  add_test(NAME mcp-stdio COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_stdio.py
           $<TARGET_FILE:omarpn-mcp>)
endif()
foreach(transport IN ITEMS HTTP STDIO UNIX)
  if(OMARPN_MCP_${transport})
    string(TOLOWER "${transport}" mode)
    add_test(NAME mcp-math-${mode} COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_math.py
             $<TARGET_FILE:omarpn-mcp> ${mode})
    set_tests_properties(mcp-math-${mode} PROPERTIES TIMEOUT 60)
  endif()
endforeach()
option(OMARPN_MCP_PILOT "Build a separate experimental stdio tool catalog" OFF)
if(OMARPN_MCP_PILOT)
  if(NOT OMARPN_MCP_STDIO)
    message(FATAL_ERROR "The interface pilot requires stdio")
  endif()
  add_executable(omarpn-mcp-pilot main.cpp console.cpp protocol.cpp channel.cpp calculate.cpp typed.cpp pilot.cpp)
  set_target_properties(omarpn-mcp-pilot PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  target_compile_definitions(omarpn-mcp-pilot PRIVATE MCP_STDIO=1 MCP_HTTP=0 MCP_UNIX=0
      MCP_PILOT=1 OMARPN_VERSION="${PROJECT_VERSION}")
  target_compile_options(omarpn-mcp-pilot PRIVATE -Wall -Wextra)
  target_link_libraries(omarpn-mcp-pilot PRIVATE omarpn_core PkgConfig::MPFR PkgConfig::GMPXX Qt6::Core PkgConfig::SIMDJSON)
  qt_add_resources(omarpn-mcp-pilot "pilot_tool" PREFIX "/mcp" FILES calculate.json)
  add_test(NAME mcp-pilot-agent COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_agent_test.py
      $<TARGET_FILE:omarpn-mcp> $<TARGET_FILE:omarpn-mcp-pilot>)
  add_test(NAME mcp-pilot COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_pilot.py
      $<TARGET_FILE:omarpn-mcp> $<TARGET_FILE:omarpn-mcp-pilot>)
endif()
if(NOT OMARPN_MCP_HTTP)
  return()
endif()
pkg_check_modules(LLHTTP REQUIRED IMPORTED_TARGET libllhttp>=9)
add_library(omarpn_mcp_http STATIC http.cpp)
target_compile_options(omarpn_mcp_http PRIVATE -Wall -Wextra)
target_include_directories(omarpn_mcp_http PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(omarpn_mcp_http PUBLIC Qt6::Network PRIVATE PkgConfig::LLHTTP)
add_executable(omarpn-mcp-probe ${PROJECT_SOURCE_DIR}/tests/mcp_probe.cpp)
target_link_libraries(omarpn-mcp-probe PRIVATE omarpn_mcp_http)
add_test(NAME mcp-admission COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/mcp_admission.py
         $<TARGET_FILE:omarpn-mcp-probe>)
set_tests_properties(mcp-admission PROPERTIES TIMEOUT 45)

pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
target_sources(omarpn-mcp PRIVATE credential.cpp admission.cpp)
target_link_libraries(omarpn-mcp PRIVATE omarpn_mcp_http PkgConfig::SODIUM)
add_test(NAME mcp-lifecycle COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_lifecycle.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-lifecycle PROPERTIES TIMEOUT 60)
add_test(NAME mcp-auth COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_auth.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-auth PROPERTIES TIMEOUT 45)
add_test(NAME mcp-console COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_console.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-console PROPERTIES TIMEOUT 45)

add_test(NAME mcp-protocol COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_protocol.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-protocol PROPERTIES TIMEOUT 45)

add_test(NAME mcp-calculate COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_calculate.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-calculate PROPERTIES TIMEOUT 45)
add_test(NAME mcp-parallel COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_parallel.py
         $<TARGET_FILE:omarpn-mcp> $<TARGET_FILE:omarpn-mcp-probe>)
set_tests_properties(mcp-parallel PROPERTIES TIMEOUT 45)
add_test(NAME mcp-legacy COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_legacy.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-legacy PROPERTIES TIMEOUT 45)
add_test(NAME mcp-trace COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_trace.py
         $<TARGET_FILE:omarpn-mcp>)
set_tests_properties(mcp-trace PROPERTIES TIMEOUT 45)
add_test(NAME mcp-harness-http COMMAND ${PROJECT_SOURCE_DIR}/bin/mcp-test
         --spawn $<TARGET_FILE:omarpn-mcp> --transport http --group all)
add_test(NAME mcp-harness-options COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tests/mcp_harness_test.py
         $<TARGET_FILE:omarpn-mcp> ${OMARPN_MCP_STDIO})

add_executable(omarpn-mcp-benchmark EXCLUDE_FROM_ALL ${PROJECT_SOURCE_DIR}/tests/mcp_bench.cpp)
target_link_libraries(omarpn-mcp-benchmark PRIVATE omarpn_core PkgConfig::MPFR PkgConfig::GMPXX)
