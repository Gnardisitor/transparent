# Shared with the command line, needs no window system.
add_library(transparent_files STATIC ImageFile.cpp Gif.cpp ModelStore.cpp)
target_include_directories(transparent_files PUBLIC .)
target_link_libraries(transparent_files PUBLIC transparent_engine Qt6::Gui Qt6::Network)
target_compile_options(transparent_files PRIVATE ${TRANSPARENT_WARNINGS})

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
file(GLOB QML_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
file(GLOB ICON_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} icons/*.svg)
foreach(file ${QML_FILES})
  get_filename_component(name ${file} NAME)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

qt_add_library(transparent_ui STATIC)
qt_add_qml_module(transparent_ui
  URI Transparent
  RESOURCE_PREFIX /qt/qml
  OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Transparent
  SOURCES
    Editor.cpp Editor.h
    ImageCanvas.cpp ImageCanvas.h
    PhotoList.cpp PhotoList.h
    Picture.cpp Picture.h
    Worker.cpp Worker.h
  QML_FILES ${QML_FILES}
  RESOURCES ${ICON_FILES}
)
target_include_directories(transparent_ui PUBLIC .)
target_link_libraries(transparent_ui PUBLIC transparent_files Qt6::Quick Qt6::QuickControls2)
target_compile_options(transparent_ui PRIVATE ${TRANSPARENT_WARNINGS})

qt_add_executable(transparent main.cpp)
qt_add_resources(transparent icon PREFIX / BASE ../resources FILES ../resources/icon.png)
target_link_libraries(transparent PRIVATE transparent_ui transparent_uiplugin)
target_compile_definitions(transparent PRIVATE TRANSPARENT_VERSION="${PROJECT_VERSION}")
set_target_properties(transparent PROPERTIES WIN32_EXECUTABLE TRUE)
if(WIN32)
  target_sources(transparent PRIVATE ../resources/app.rc)
endif()
if(APPLE)
  target_sources(transparent PRIVATE ../resources/icon.icns ${ORT_PLUGIN_FILES})
  set_source_files_properties(../resources/icon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_source_files_properties(${ORT_PLUGIN_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION MacOS)
  set_target_properties(transparent PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME Transparent
    MACOSX_BUNDLE_GUI_IDENTIFIER com.transparent.transparent
    MACOSX_BUNDLE_ICON_FILE icon.icns
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
endif()
add_dependencies(transparent runtime_files)
