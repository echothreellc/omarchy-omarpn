option(OMARPN_MCP_HTTP "Enable MCP over loopback HTTP" ON)
if(NOT OMARPN_MCP_HTTP)
  message(FATAL_ERROR "Enable at least one MCP transport (OMARPN_MCP_HTTP)")
endif()

add_executable(omarpn-mcp main.cpp)
set_target_properties(omarpn-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(omarpn-mcp PRIVATE Qt6::Core Qt6::Network)
target_compile_options(omarpn-mcp PRIVATE -Wall -Wextra)
target_compile_definitions(omarpn-mcp PRIVATE OMARPN_VERSION="${PROJECT_VERSION}")
install(TARGETS omarpn-mcp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
add_test(NAME version-omarpn-mcp COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/version.py
         $<TARGET_FILE:omarpn-mcp> ${PROJECT_VERSION})
add_test(NAME mcp-options COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/mcp_options.py
         $<TARGET_FILE:omarpn-mcp>)
