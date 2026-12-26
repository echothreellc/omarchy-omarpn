cmake_minimum_required(VERSION 3.21)
project(omarpn VERSION 0.8.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(OMARPN_BUILD_GUI "Build the Omarchy desktop application" ON)
option(OMARPN_BUILD_TUI "Build the full-screen terminal calculator" ${OMARPN_BUILD_GUI})
find_package(Qt6 REQUIRED COMPONENTS Core Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPFR REQUIRED IMPORTED_TARGET mpfr>=4.2)
find_path(MPC_INCLUDE_DIR mpc.h REQUIRED)
find_library(MPC_LIBRARY NAMES mpc REQUIRED)
pkg_check_modules(GMPXX REQUIRED IMPORTED_TARGET gmpxx)
pkg_check_modules(LIBEDIT REQUIRED IMPORTED_TARGET libedit)

add_library(omarpn_core STATIC src/restricted.cpp src/backend.cpp src/program.cpp src/algebra.cpp src/decimal.cpp src/keypad.cpp)
target_include_directories(omarpn_core PUBLIC src PRIVATE ${MPC_INCLUDE_DIR})
target_link_libraries(omarpn_core PUBLIC Qt6::Core PRIVATE ${MPC_LIBRARY} PkgConfig::MPFR PkgConfig::GMPXX)
target_compile_options(omarpn_core PUBLIC -Wall -Wextra)

add_library(omarpn_terminal STATIC src/vectorcache.cpp src/retrieval.cpp src/knowledge.cpp src/knowledge.qrc src/solver.cpp src/llm.cpp src/llmtransport.cpp src/transfer.cpp src/shellcompletion.cpp src/arraygrid.cpp src/terminal.cpp src/terminalconfig.cpp src/terminalinput.cpp src/clisessions.cpp)
target_link_libraries(omarpn_terminal PUBLIC omarpn_core Qt6::Network)
find_package(SQLite3 3.31 QUIET)
if(SQLite3_FOUND)
  target_link_libraries(omarpn_terminal PRIVATE SQLite::SQLite3)
  target_compile_definitions(omarpn_terminal PRIVATE OMARPN_SQLITE)
endif()

function(omarpn_version target)
  target_compile_definitions(${target} PRIVATE OMARPN_VERSION="${PROJECT_VERSION}")
  add_test(NAME version-${target} COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/version.py
           $<TARGET_FILE:${target}> ${PROJECT_VERSION})
endfunction()

add_executable(omarpn-cli src/cli.cpp src/hp48.cpp src/clieditor.cpp)
target_link_libraries(omarpn-cli PRIVATE omarpn_terminal PkgConfig::LIBEDIT)
add_executable(omarpn_numeric EXCLUDE_FROM_ALL tests/numeric_driver.cpp)
target_link_libraries(omarpn_numeric PRIVATE omarpn_core)
enable_testing()
if(SQLite3_FOUND)
  add_executable(omarpn_cache_tests tests/vectorcache.cpp)
  target_link_libraries(omarpn_cache_tests PRIVATE omarpn_terminal SQLite::SQLite3)
  add_test(NAME vectorcache COMMAND omarpn_cache_tests)
endif()
omarpn_version(omarpn-cli)
add_executable(omarpn_terminal_tests tests/terminal_tests.cpp)
target_link_libraries(omarpn_terminal_tests PRIVATE omarpn_terminal)
add_test(NAME terminal COMMAND omarpn_terminal_tests $<TARGET_FILE:omarpn-cli>)
add_executable(omarpn_llm_driver tests/llm_driver.cpp)
target_link_libraries(omarpn_llm_driver PRIVATE omarpn_terminal)
add_test(NAME llm-evaluation COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/llm_evaluation.py $<TARGET_FILE:omarpn_llm_driver>)
add_executable(omarpn_llm_tests tests/llm_tests.cpp)
target_link_libraries(omarpn_llm_tests PRIVATE omarpn_terminal)
add_test(NAME llm COMMAND omarpn_llm_tests)
add_executable(omarpn_knowledge_tests tests/knowledge.cpp)
target_link_libraries(omarpn_knowledge_tests PRIVATE omarpn_terminal)
add_test(NAME knowledge COMMAND omarpn_knowledge_tests ${CMAKE_CURRENT_SOURCE_DIR}/src/knowledge.json)
add_test(NAME llm-cli COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/llm.py $<TARGET_FILE:omarpn-cli>)
add_test(NAME cli COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.sh $<TARGET_FILE:omarpn-cli>)
add_test(NAME completion-cli COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/completion.py $<TARGET_FILE:omarpn-cli>)
add_test(NAME headless COMMAND omarpn-cli --keys 3 enter 4 + left sqrt)
set_tests_properties(headless PROPERTIES PASS_REGULAR_EXPRESSION [=["rows":\["49"\]]=])

include(GNUInstallDirs)
install(TARGETS omarpn-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(OMARPN_BUILD_TUI)
  pkg_check_modules(NCURSESW REQUIRED IMPORTED_TARGET ncursesw)
  add_executable(omarpn-tui src/tui.cpp src/tuistory.cpp src/tuieditor.cpp src/tuiworkspace.cpp src/tuimenu.cpp src/tuipanel.cpp src/tuisource.cpp src/tuidebug.cpp
    src/tuiexternal.cpp src/tuiprogram.cpp src/tuimouse.cpp src/tuiscreen.cpp src/translator.cpp src/catalogs.qrc)
  omarpn_version(omarpn-tui)
  target_link_libraries(omarpn-tui PRIVATE omarpn_terminal PkgConfig::NCURSESW)
  install(TARGETS omarpn-tui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  add_test(NAME tui COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/tui.py $<TARGET_FILE:omarpn-tui>)
  add_test(NAME llm-tui COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/llm.py $<TARGET_FILE:omarpn-tui>)
  add_test(NAME completion-tui COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/completion.py $<TARGET_FILE:omarpn-tui>)
  # Allow for process startup under emulation. Individual PTY waits stay bounded.
  set_tests_properties(tui PROPERTIES TIMEOUT 60)
endif()

# Generate independent adapters so CLI-only installs never advertise the TUI.
function(omarpn_completion client shell destination name)
  set(file "${CMAKE_CURRENT_BINARY_DIR}/completions/${destination}/${name}")
  configure_file(share/completions/${shell}.in "${file}" @ONLY)
  install(FILES "${file}" DESTINATION "${CMAKE_INSTALL_DATADIR}/${destination}")
endfunction()

set(shell_clients)
foreach(client IN ITEMS omarpn-cli omarpn-tui)
  if(TARGET ${client})
    list(APPEND shell_clients $<TARGET_FILE:${client}>)
    omarpn_completion(${client} bash bash-completion/completions ${client})
    omarpn_completion(${client} zsh zsh/site-functions _${client})
    omarpn_completion(${client} fish fish/vendor_completions.d ${client}.fish)
  endif()
endforeach()
foreach(shell IN ITEMS bash zsh fish)
  add_test(NAME completion-${shell} COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/shell_completion.py
           ${shell} ${CMAKE_CURRENT_BINARY_DIR}/completions ${shell_clients})
  set_tests_properties(completion-${shell} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endforeach()

if(NOT OMARPN_BUILD_GUI)
  install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omarpn-cli)
  return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network Qml Quick QuickControls2 DBus Test)
add_library(omarpn_desktop STATIC src/desktopsession.cpp src/calculatorview.cpp src/theme.cpp src/translator.cpp src/floating.cpp)
target_link_libraries(omarpn_desktop PUBLIC omarpn_core
  Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)

add_executable(omarpn src/main.cpp src/resources.qrc src/catalogs.qrc)
target_link_libraries(omarpn PRIVATE omarpn_desktop)
omarpn_version(omarpn)

# The tests load the real Main.qml, so they carry the resources too.
add_executable(omarpn_tests tests/omarpn_tests.cpp src/resources.qrc src/catalogs.qrc)
add_dependencies(omarpn_tests omarpn)
target_link_libraries(omarpn_tests PRIVATE omarpn_desktop Qt6::Test)
add_test(NAME omarpn_tests COMMAND omarpn_tests)
# A desktop platform theme can activate a second Wayland portal even
# with offscreen rendering when the test runs under dbus-run-session.
set_tests_properties(omarpn_tests PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=generic;QT_IM_MODULE=compose;QT_IM_MODULES=compose")

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
install(TARGETS omarpn RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES README.md DEVELOPMENT.md ROADMAP.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY docs DESTINATION ${CMAKE_INSTALL_DOCDIR} USE_SOURCE_PERMISSIONS)
install(FILES share/omarpn.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Use one drawing for the Omarchy template, Qt window and standalone icon.
set(icon_template "${CMAKE_CURRENT_SOURCE_DIR}/share/omarpn.svg.tpl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${icon_template}")
file(READ "${icon_template}" icon)
string(REPLACE "{{ background }}" "#18232e" icon "${icon}")
string(REPLACE "{{ foreground }}" "#ecf1f6" icon "${icon}")
string(REPLACE "{{ accent }}" "#65d5e8" icon "${icon}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/omarpn.svg" CONTENT "${icon}")
install(FILES "${icon_template}" DESTINATION ${CMAKE_INSTALL_DATADIR}/omarpn)
install(PROGRAMS bin/omarpn-theme-icon DESTINATION ${CMAKE_INSTALL_BINDIR})
# Omarchy manages the user hicolor link. Keep a local fallback in pixmaps
# so reinstalling cannot replace that link or write through it.
install(CODE "
  set(icon_dir \"icons/hicolor/scalable/apps\")
  if(\"\${CMAKE_INSTALL_PREFIX}\" STREQUAL \"\$ENV{HOME}/.local\")
    set(icon_dir pixmaps)
  endif()
  file(INSTALL DESTINATION \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/\${icon_dir}\"
       TYPE FILE FILES \"${CMAKE_CURRENT_BINARY_DIR}/omarpn.svg\")
")
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omarpn)
