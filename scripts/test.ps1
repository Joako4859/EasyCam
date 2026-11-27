# Compila y prueba. Uso:  .\scripts\test.ps1 [pc|android|all]
param([ValidateSet('pc', 'android', 'all')][string]$Target = 'all')

. "$PSScriptRoot\env.ps1"
$root = Split-Path $PSScriptRoot -Parent

function Invoke-Step([scriptblock]$Step) {
    & $Step
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($Target -ne 'android') {
    if (-not (Test-Path "$root\pc\build\CMakeCache.txt")) {
        Invoke-Step { cmake --preset x64 -S "$root\pc" }
    }
    Invoke-Step { cmake --build "$root\pc\build" --config Release -- /nologo /verbosity:quiet }
    Invoke-Step { ctest --test-dir "$root\pc\build" -C Release --output-on-failure }
}

if ($Target -ne 'pc') {
    Invoke-Step { & "$root\android\gradlew.bat" -p "$root\android" testDebugUnitTest assembleDebug --console=plain -q }
}
