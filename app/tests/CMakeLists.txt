find_package(Qt6 6.12 REQUIRED COMPONENTS Test)

add_executable(test_files test_files.cpp)
target_link_libraries(test_files PRIVATE transparent_files Qt6::Test)
add_test(NAME test_files COMMAND test_files)

qt_add_executable(test_app test_app.cpp)
target_link_libraries(test_app PRIVATE transparent_ui transparent_uiplugin Qt6::Test)
qt_add_resources(test_app icon PREFIX / BASE ../../resources FILES ../../resources/icon.png)
add_dependencies(test_app runtime_files)
add_test(NAME test_app COMMAND test_app)

set_tests_properties(test_files test_app PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;TRANSPARENT_TEST_MODELS=${TRANSPARENT_TEST_MODELS}")
