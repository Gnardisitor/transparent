cmake_minimum_required(VERSION 3.28)
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.4 CACHE STRING "Oldest macOS that Qt supports")
project(transparent VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(TRANSPARENT_BUILD_TESTS "Build tests" ON)

if(MSVC)
  set(TRANSPARENT_WARNINGS /W4 /utf-8)
else()
  set(TRANSPARENT_WARNINGS -Wall -Wextra)
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Gui Network Qml Quick QuickControls2 Svg)
qt_standard_project_setup(REQUIRES 6.12)

if(TRANSPARENT_BUILD_TESTS)
  enable_testing()
endif()

include(GNUInstallDirs)
add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(cli)
if(TRANSPARENT_BUILD_TESTS)
  add_subdirectory(engine/tests)
  add_subdirectory(app/tests)
endif()

# packaging/build-macos.sh completes the app bundle instead
if(APPLE)
  return()
endif()

install(TARGETS transparent transparent-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/transparent)
if(UNIX)
  set_target_properties(transparent transparent-cli PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
  install(FILES packaging/transparent.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES resources/icon.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME transparent.svg)
  install(FILES resources/icon.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME transparent.png)
endif()
