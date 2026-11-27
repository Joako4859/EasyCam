cmake_minimum_required(VERSION 3.25)
project(webcam_usb LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(/W4 /permissive- /utf-8)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

enable_testing()

add_library(wcu_common STATIC
    common/framebus.cpp
    common/image.cpp
    common/protocol.cpp)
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

# Camara virtual (base: VCamSample, ver vcam/NOTICE)
set(WCU_MF_LIBS mfplat mfuuid mfsensorgroup ksuser ole32 oleaut32 advapi32 runtimeobject)
add_library(wcu_vcam_core STATIC
    vcam/formats.cpp
    vcam/frame_source.cpp
    vcam/source.cpp)
target_link_libraries(wcu_vcam_core PUBLIC wcu_common ${WCU_MF_LIBS})
wcu_add_test(vcam_test tests/vcam_test.cpp)
target_link_libraries(vcam_test PRIVATE wcu_vcam_core)

add_library(webcam_vcam SHARED vcam/dllmain.cpp vcam/vcam.def)
set_target_properties(webcam_vcam PROPERTIES OUTPUT_NAME vcam)
target_link_libraries(webcam_vcam PRIVATE wcu_vcam_core)

enable_language(RC)
add_executable(webcam app/main.cpp app/vcam_host.cpp app/window.cpp app/renderer.cpp app/app.rc)
# "webcam.exe" ya lo usa otro programa (Sony Imaging Edge Webcam).
set_target_properties(webcam PROPERTIES OUTPUT_NAME webcam-usb)
# Sin consola; se conserva wmain como entrada.
target_link_options(webcam PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup)
target_link_libraries(webcam PRIVATE wcu_vcam_core d2d1 dwrite dwmapi user32 gdi32)

wcu_add_test(dll_test tests/dll_test.cpp)
target_link_libraries(dll_test PRIVATE wcu_vcam_core)
target_compile_definitions(dll_test PRIVATE WCU_VCAM_DLL=L"$<TARGET_FILE:webcam_vcam>")
add_dependencies(dll_test webcam_vcam)

add_test(NAME installer_names_test COMMAND ${CMAKE_COMMAND}
    -DPROGRAM=$<TARGET_FILE_BASE_NAME:webcam>
    -DINSTALLERS=${CMAKE_CURRENT_SOURCE_DIR}/../installer
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/installer_names_test.cmake)

wcu_add_test(protocol_test tests/protocol_test.cpp)
target_compile_definitions(protocol_test PRIVATE
    WCU_VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/../protocol/vectors")

# Programa de la PC
add_library(wcu_app STATIC
    app/adb.cpp
    app/controller.cpp
    app/decoder.cpp
    app/frame_queue.cpp
    app/performance.cpp
    app/pipeline.cpp
    app/session.cpp
    app/ui_model.cpp
    app/settings.cpp)
target_link_libraries(wcu_app PUBLIC wcu_common ws2_32 winmm d3d11 wmcodecdspuuid ${WCU_MF_LIBS})
target_link_libraries(webcam PRIVATE wcu_app)
wcu_add_test(adb_test tests/adb_test.cpp)
target_link_libraries(adb_test PRIVATE wcu_app)
wcu_add_test(session_test tests/session_test.cpp)
target_link_libraries(session_test PRIVATE wcu_app)
foreach(name frame_queue_test decoder_test pipeline_test performance_test settings_test ui_model_test)
    wcu_add_test(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE wcu_app)
endforeach()
add_test(NAME installer_files_test COMMAND ${CMAKE_COMMAND}
    -DINSTALLERS=${CMAKE_CURRENT_SOURCE_DIR}/../installer
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/installer_files_test.cmake)

wcu_add_test(icon_test tests/icon_test.cpp)
target_compile_definitions(icon_test PRIVATE WCU_APP_EXE=L"$<TARGET_FILE:webcam>")
add_dependencies(icon_test webcam)
