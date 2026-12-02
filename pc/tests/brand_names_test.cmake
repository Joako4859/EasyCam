# Todo lo que ve la persona se llama EasyCam y lleva la misma version.
# Uso: cmake -DPROGRAM=<nombre del exe> -DROOT=<raiz del proyecto> -P este_archivo
cmake_minimum_required(VERSION 3.25)
set(problems "")

if(NOT PROGRAM STREQUAL "EasyCam")
    list(APPEND problems "el programa se llama '${PROGRAM}' y debe ser 'EasyCam'")
endif()

file(GLOB_RECURSE visible "${ROOT}/pc/app/*" "${ROOT}/android/app/src/main/*.kt"
    "${ROOT}/android/app/src/main/*.xml")
foreach(path IN LISTS visible)
    if(path MATCHES "\\.ico$")
        continue()
    endif()
    file(READ "${path}" text)
    if(text MATCHES "Webcam USB")
        list(APPEND problems "${path} todavia dice 'Webcam USB'")
    endif()
    # Los scripts de instalacion de la 1.0 ya no existen.
    if(text MATCHES "install\.ps1")
        list(APPEND problems "${path} todavia manda a ejecutar install.ps1")
    endif()
endforeach()

# require(archivo expresion explicacion)
function(require file expression why)
    file(READ "${ROOT}/${file}" text)
    if(NOT text MATCHES "${expression}")
        set(problems "${problems};${file}: ${why}" PARENT_SCOPE)
    endif()
endfunction()

require(android/app/src/main/AndroidManifest.xml "android:label=\"EasyCam\""
    "la app no se llama EasyCam")
require(android/app/build.gradle.kts "versionName = \"1\\.1\\.0\"" "falta versionName 1.1.0")
require(android/app/build.gradle.kts "versionCode = 2[\r\n]" "falta versionCode 2")
require(pc/app/app.rc "\"EasyCam\"" "el exe no declara el nombre EasyCam")
require(pc/app/app.rc "\"1\\.1\\.0\"" "el exe no declara la version 1.1.0")

if(problems)
    string(REPLACE ";" "\n  " report "${problems}")
    message(FATAL_ERROR "Nombres visibles:\n  ${report}")
endif()
