# El instalador debe detectar el programa abierto y no llevar adb dentro.
# Uso: cmake -DROOT=<raiz del proyecto> -P este_archivo
cmake_minimum_required(VERSION 3.25)

file(READ "${ROOT}/pc/app/main.cpp" main)
if(NOT main MATCHES "CreateMutexW\\([^\"]*L\"([^\"]+)\"")
    message(FATAL_ERROR "main.cpp: no se encontro el mutex del programa.")
endif()
string(REPLACE "\\\\" "\\" mutex "${CMAKE_MATCH_1}")

file(READ "${ROOT}/installer/easycam.iss" script)
foreach(line "#define AppMutexName \"${mutex}\"" "AppMutex={#AppMutexName}")
    string(FIND "${script}" "${line}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "easycam.iss: falta la linea ${line}")
    endif()
endforeach()

string(FIND "${script}" "\n[Files]" begin)
if(begin EQUAL -1)
    message(FATAL_ERROR "easycam.iss: no tiene la seccion [Files].")
endif()
math(EXPR begin "${begin} + 1")
string(SUBSTRING "${script}" ${begin} -1 files)
string(FIND "${files}" "\n[" end)
string(SUBSTRING "${files}" 0 ${end} files)
if(files MATCHES "adb\\.exe|AdbWinApi|AdbWinUsbApi")
    message(FATAL_ERROR "easycam.iss: adb no puede ir dentro del instalador.")
endif()
