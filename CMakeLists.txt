cmake_minimum_required(VERSION 3.21)
project(rpncalc VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(RPNCALC_BUILD_GUI "Build the Omarchy desktop application" ON)
find_package(Qt6 REQUIRED COMPONENTS Core)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPFR REQUIRED IMPORTED_TARGET mpfr>=4.2)

add_library(rpncalc_core STATIC src/backend.cpp src/decimal.cpp src/keypad.cpp)
target_include_directories(rpncalc_core PUBLIC src)
target_link_libraries(rpncalc_core PUBLIC Qt6::Core PRIVATE PkgConfig::MPFR)
target_compile_options(rpncalc_core PUBLIC -Wall -Wextra)

add_executable(rpncalc-cli src/cli.cpp)
target_link_libraries(rpncalc-cli PRIVATE rpncalc_core)
enable_testing()
add_test(NAME headless COMMAND rpncalc-cli 3 enter 4 + left sqrt)
set_tests_properties(headless PROPERTIES PASS_REGULAR_EXPRESSION [=["rows":\["49"\]]=])

if(NOT RPNCALC_BUILD_GUI)
  return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network Qml Quick QuickControls2 DBus Test)
add_library(rpncalc_desktop STATIC src/calculatorview.cpp src/theme.cpp src/translator.cpp src/floating.cpp)
target_link_libraries(rpncalc_desktop PUBLIC rpncalc_core
  Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)

add_executable(rpncalc src/main.cpp src/resources.qrc)
target_link_libraries(rpncalc PRIVATE rpncalc_desktop)
target_compile_definitions(rpncalc PRIVATE RPNCALC_VERSION="${PROJECT_VERSION}")

# The tests load the real Main.qml, so they carry the resources too.
add_executable(rpncalc_tests tests/rpncalc_tests.cpp src/resources.qrc)
target_link_libraries(rpncalc_tests PRIVATE rpncalc_desktop Qt6::Test)
add_test(NAME rpncalc_tests COMMAND rpncalc_tests)
set_tests_properties(rpncalc_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS rpncalc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/rpncalc.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Use one drawing for the Omarchy template, Qt window and standalone icon.
set(icon_template "${CMAKE_CURRENT_SOURCE_DIR}/share/rpncalc.svg.tpl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${icon_template}")
file(READ "${icon_template}" icon)
string(REPLACE "{{ background }}" "#18232e" icon "${icon}")
string(REPLACE "{{ foreground }}" "#ecf1f6" icon "${icon}")
string(REPLACE "{{ accent }}" "#65d5e8" icon "${icon}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/rpncalc.svg" CONTENT "${icon}")
install(FILES "${icon_template}" DESTINATION ${CMAKE_INSTALL_DATADIR}/rpncalc)
install(PROGRAMS bin/rpncalc-theme-icon DESTINATION ${CMAKE_INSTALL_BINDIR})
# Omarchy manages the user hicolor link. Keep a local fallback in pixmaps
# so reinstalling cannot replace that link or write through it.
install(CODE "
  set(icon_dir \"icons/hicolor/scalable/apps\")
  if(\"\${CMAKE_INSTALL_PREFIX}\" STREQUAL \"\$ENV{HOME}/.local\")
    set(icon_dir pixmaps)
  endif()
  file(INSTALL DESTINATION \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/\${icon_dir}\"
       TYPE FILE FILES \"${CMAKE_CURRENT_BINARY_DIR}/rpncalc.svg\")
")
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/rpncalc)
