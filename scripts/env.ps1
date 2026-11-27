# Uso (desde la raiz del proyecto):  . .\scripts\env.ps1
$DevTools = 'E:\dev-tools'

$env:JAVA_HOME = 'C:\Program Files\Microsoft\jdk-17.0.20.101-hotspot'
$env:ANDROID_HOME = "$DevTools\android-sdk"
$env:GRADLE_USER_HOME = "$DevTools\gradle-home"
$env:ANDROID_USER_HOME = "$DevTools\android-user"

$cmakeBin = "$DevTools\vs2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$env:Path = @(
    $cmakeBin
    "$env:JAVA_HOME\bin"
    "$env:ANDROID_HOME\platform-tools"
    "$env:ANDROID_HOME\cmdline-tools\latest\bin"
    "$DevTools\gradle-9.9.2\bin"
    $env:Path
) -join ';'
