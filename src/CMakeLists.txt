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
  MACOSX_BUNDLE_GUI_IDENTIFIER com.echothreellc.omarpn
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
qt_finalize_target(omarpn)
