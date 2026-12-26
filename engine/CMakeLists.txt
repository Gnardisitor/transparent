include(cmake/OnnxRuntime.cmake)
set(ORT_RUNTIME_FILES ${ORT_LIBRARY} ${ORT_PLUGIN_FILES} PARENT_SCOPE)
set(ORT_PLUGIN_FILES ${ORT_PLUGIN_FILES} PARENT_SCOPE)

find_package(Threads REQUIRED)

add_library(transparent_engine STATIC
  src/Image.cpp
  src/ImageOps.cpp
  src/LensBlur.cpp
  src/Model.cpp
  src/ModelFile.cpp
  src/Pixels.cpp
  src/Plane.cpp
  src/Renderer.cpp
  src/Runtime.cpp
  src/Tiling.cpp
)
target_compile_features(transparent_engine PUBLIC cxx_std_20)
target_include_directories(transparent_engine PUBLIC include PRIVATE src)
target_link_libraries(transparent_engine PRIVATE onnxruntime Threads::Threads)
if(MSVC)
  target_compile_options(transparent_engine PRIVATE /W4 /utf-8)
else()
  target_compile_options(transparent_engine PRIVATE -Wall -Wextra -O3)
endif()

# The runtime loads its GPU plugin from the folder it lives in, so both go next to the programs.
add_custom_target(runtime_files ALL
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${ORT_LIBRARY} ${ORT_PLUGIN_FILES} ${CMAKE_BINARY_DIR}/bin
  COMMENT "Copying ONNX Runtime")
if(WIN32)
  add_custom_command(TARGET runtime_files POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/bin/D3D12
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${ORT_D3D12_FILES} ${CMAKE_BINARY_DIR}/bin/D3D12)
endif()

if(APPLE)
  return()
endif()

# The GPU plugin is looked up next to the program.
install(FILES ${ORT_PLUGIN_FILES} DESTINATION ${CMAKE_INSTALL_BINDIR})
if(WIN32)
  install(FILES ${ORT_LIBRARY} DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES ${ORT_D3D12_FILES} DESTINATION ${CMAKE_INSTALL_BINDIR}/D3D12)
else()
  file(REAL_PATH ${ORT_LIBRARY} ort_file)
  install(FILES ${ort_file} DESTINATION ${CMAKE_INSTALL_LIBDIR} RENAME libonnxruntime.so.1)
endif()
install(FILES ${ORT_LICENSE_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/onnxruntime)
