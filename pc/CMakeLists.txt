cmake_minimum_required(VERSION 3.25)
project(webcam_usb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(/W4 /permissive- /utf-8)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

enable_testing()

add_library(wcu_common STATIC
    common/framebus.cpp
    common/image.cpp)
target_include_directories(wcu_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wcu_common PUBLIC shell32 ole32)

# wcu_add_test(nombre fuentes...)
function(wcu_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(${name} PRIVATE wcu_common)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

wcu_add_test(smoke_test tests/smoke_test.cpp)
wcu_add_test(framebus_test tests/framebus_test.cpp)
wcu_add_test(image_test tests/image_test.cpp)
