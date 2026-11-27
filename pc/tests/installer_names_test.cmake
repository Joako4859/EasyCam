# Los instaladores solo deben detectar NUESTRO programa. "webcam" lo usan otros
# (Sony Imaging Edge Webcam ejecuta Webcam.exe como servicio) y bloqueaba la instalacion.
# Uso: cmake -DPROGRAM=<nombre del exe> -DINSTALLERS=<carpeta> -P este_archivo
string(TOLOWER "${PROGRAM}" program)
if(program STREQUAL "webcam")
    message(FATAL_ERROR "El programa no puede llamarse 'webcam': choca con otros procesos.")
endif()

foreach(script install.ps1 uninstall.ps1)
    file(READ "${INSTALLERS}/${script}" text)
    string(REGEX MATCHALL "Get-Process -Name '[^']+'" calls "${text}")
    if(NOT calls)
        message(FATAL_ERROR "${script}: no comprueba si el programa esta abierto.")
    endif()
    foreach(call IN LISTS calls)
        if(NOT call STREQUAL "Get-Process -Name '${PROGRAM}'")
            message(FATAL_ERROR "${script}: ${call} no coincide con el programa '${PROGRAM}'.")
        endif()
    endforeach()
endforeach()
