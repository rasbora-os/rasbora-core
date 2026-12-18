cmake_minimum_required(VERSION 3.22)
project(auto_brightness_test LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(CutefishToolkit REQUIRED)
find_package(GTest REQUIRED)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
set(SERVICE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../cutefish-services)
add_executable(auto_brightness_test auto_brightness_test.cpp
    ${SERVICE_DIR}/log.cpp
    ${SERVICE_DIR}/brightness/autobrightness.cpp
    ${SERVICE_DIR}/brightness/lightsensor.cpp)
target_include_directories(auto_brightness_test PRIVATE ${SERVICE_DIR} ${SERVICE_DIR}/brightness
    ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(auto_brightness_test PRIVATE Cutefish::ToolkitBase GTest::gtest_main)
enable_testing()
add_test(NAME auto_brightness_test COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:auto_brightness_test>)
