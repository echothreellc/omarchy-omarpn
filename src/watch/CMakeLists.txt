cmake_minimum_required(VERSION 3.25)
project(OmaRPNWatch LANGUAGES CXX OBJCXX Swift)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "watchOS" OR NOT CMAKE_GENERATOR STREQUAL "Xcode")
  message(FATAL_ERROR "Use the Xcode generator and a watchOS SDK to build OmaRPNWatch.")
endif()

find_package(Qt6 6.12.1 EXACT REQUIRED COMPONENTS Core)
set(OMARPN_WATCH_MATH_PREFIX "" CACHE PATH "Prefix with math libraries for the selected watchOS SDK")
set(OMARPN_WATCH_BUILD_NUMBER "1" CACHE STRING "Apple Watch bundle build number")
set(math_include "${OMARPN_WATCH_MATH_PREFIX}/include")
if(NOT EXISTS "${math_include}/mpc.h")
  message(FATAL_ERROR "Missing watchOS math headers in OMARPN_WATCH_MATH_PREFIX.")
endif()
set(math_libraries)
foreach(lib IN ITEMS mpc mpfr gmpxx gmp)
  set(archive "${OMARPN_WATCH_MATH_PREFIX}/lib/lib${lib}.a")
  if(NOT EXISTS "${archive}")
    message(FATAL_ERROR "Missing watchOS math archive: ${archive}")
  endif()
  list(APPEND math_libraries "${archive}")
endforeach()

add_library(watch_calculator STATIC WatchCalculator.mm
  ../backend.cpp ../program.cpp ../algebra.cpp ../decimal.cpp ../keypad.cpp ../restricted.cpp)
set_target_properties(watch_calculator PROPERTIES
  AUTOMOC ON CXX_STANDARD 17 OBJCXX_STANDARD 17
  XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES)
target_include_directories(watch_calculator PRIVATE .. "${math_include}")
target_link_libraries(watch_calculator PRIVATE Qt6::Core ${math_libraries})

add_executable(OmaRPNWatch MACOSX_BUNDLE WatchApp.swift)
target_link_libraries(OmaRPNWatch PRIVATE watch_calculator)
set(watch_bundle_id com.echothree.omarpn.watch.watchkitapp)
set_target_properties(OmaRPNWatch PROPERTIES
  QT_NO_ENTRYPOINT TRUE
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
  MACOSX_BUNDLE_GUI_IDENTIFIER "${watch_bundle_id}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${OMARPN_WATCH_VERSION}"
  XCODE_GENERATE_SCHEME TRUE
  XCODE_ATTRIBUTE_INSTALL_PATH /Applications
  XCODE_ATTRIBUTE_SKIP_INSTALL NO
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${watch_bundle_id}"
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY 4
  XCODE_ATTRIBUTE_SWIFT_VERSION 5.0
  XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/WatchCalculator.h")
if(CMAKE_OSX_SYSROOT MATCHES "[Ww]atch[Ss]imulator")
  set_target_properties(OmaRPNWatch PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/apple/AppIcon.cmake")
omarpn_mobile_app_icon(OmaRPNWatch watchos)
