function(omarpn_mobile_app_icon target platform)
  find_program(RSVG_CONVERT rsvg-convert REQUIRED)
  set(icon_template "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../share/omarpn.svg.tpl")
  if(platform STREQUAL "watchos")
    set(icon_template "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/watch-icon.svg.tpl")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${icon_template}")
  file(READ "${icon_template}" icon)
  string(REPLACE "{{ background }}" "#18232e" icon "${icon}")
  string(REPLACE "{{ foreground }}" "#ecf1f6" icon "${icon}")
  string(REPLACE "{{ accent }}" "#65d5e8" icon "${icon}")

  set(catalog "${CMAKE_CURRENT_BINARY_DIR}/OmaRPN.xcassets")
  set(icon_set "${catalog}/AppIcon.appiconset")
  set(svg "${CMAKE_CURRENT_BINARY_DIR}/omarpn-app-icon.svg")
  set(png "${icon_set}/OmaRPN.png")
  file(CONFIGURE OUTPUT "${svg}" CONTENT "${icon}")
  file(CONFIGURE OUTPUT "${catalog}/Contents.json" CONTENT [=[
{
  "info": { "author": "xcode", "version": 1 }
}
]=])
  file(CONFIGURE OUTPUT "${icon_set}/Contents.json" CONTENT [=[
{
  "images": [
    { "filename": "OmaRPN.png", "idiom": "universal", "platform": "@platform@", "size": "1024x1024" }
  ],
  "info": { "author": "xcode", "version": 1 }
}
]=] @ONLY)
  add_custom_command(OUTPUT "${png}"
    COMMAND "${RSVG_CONVERT}" --width 1024 --height 1024 --background-color "#18232e" --output "${png}" "${svg}"
    DEPENDS "${svg}"
    VERBATIM)
  add_custom_target(${target}_app_icon DEPENDS "${png}")
  add_dependencies(${target} ${target}_app_icon)

  set_source_files_properties("${catalog}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(${target} PRIVATE "${catalog}")
  set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
endfunction()
