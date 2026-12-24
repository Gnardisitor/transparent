set(TRANSPARENT_TEST_MODELS "" CACHE PATH "Folder with converted models, enables the model tests")

add_executable(test_engine_image test_engine_image.cpp)
target_include_directories(test_engine_image PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(test_engine_image PRIVATE transparent_engine)
add_test(NAME test_engine_image COMMAND test_engine_image)

add_executable(test_engine_models test_engine_models.cpp)
target_include_directories(test_engine_models PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(test_engine_models PRIVATE transparent_engine)
add_dependencies(test_engine_models runtime_files)
if(TRANSPARENT_TEST_MODELS)
  foreach(backend cpu gpu)
    add_test(NAME test_engine_models_${backend} COMMAND test_engine_models
      ${CMAKE_BINARY_DIR}/bin ${TRANSPARENT_TEST_MODELS} ${backend})
  endforeach()
endif()
