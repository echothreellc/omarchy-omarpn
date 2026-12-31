# Qt's static QML import scanner starts in this directory, away from build/.
enable_language(OBJCXX)
qt_add_executable(omarpn MANUAL_FINALIZATION MACOSX_BUNDLE main.cpp iosfold.mm resources.qrc catalogs.qrc)
find_library(UIKit UIKit REQUIRED)
target_link_libraries(omarpn PRIVATE omarpn_desktop "${UIKit}")
target_compile_definitions(omarpn PRIVATE OMARPN_VERSION="${PROJECT_VERSION}")
set_target_properties(omarpn PROPERTIES
  OUTPUT_NAME OmaRPN
  RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
  MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/packaging/ios/Info.plist.in"
  MACOSX_BUNDLE_GUI_IDENTIFIER "${omarpn_bundle_id}"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  XCODE_GENERATE_SCHEME TRUE
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${omarpn_bundle_id}"
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
if(CMAKE_OSX_SYSROOT MATCHES "[Ii][Pp]hone[Ss]imulator")
  set_target_properties(omarpn PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../packaging/apple/AppIcon.cmake")
omarpn_mobile_app_icon(omarpn ios)
qt_finalize_target(omarpn)
