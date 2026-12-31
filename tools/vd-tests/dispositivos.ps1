param([Parameter(Mandatory=$true)][string]$Repo)
[Diagnostics.Process]::GetCurrentProcess().PriorityClass='Idle'
$ErrorActionPreference='Stop'
$p=$PSScriptRoot
$f="$p/continuaciones"
$tmp=New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
Push-Location $Repo
try {
    $line=(Select-String -Path build-win/build.ninja -Pattern '^build .*unity_gx_bridge_cxx.cxx.obj:' -Context 0,6 | Select-Object -First 1).Context.PostContext | Where-Object {$_ -match '^  INCLUDES = '} | Select-Object -First 1
    if(!$line){throw "No se encuentran las rutas de GX en build-win/build.ninja"}
    $inc=$line.Replace('  INCLUDES = ','').Split(' ')
    x86_64-w64-mingw32-clang++.exe -std=gnu++20 -DNOMINMAX -DAURORA -DAURORA_ENABLE_GX -DTARGET_PC -w -O1 @inc "$p/devices.cpp" runtime/src/host_context.cpp -o "$tmp/devices.exe"
    if($LASTEXITCODE){throw "Error al compilar dispositivos"}
    & "$tmp/devices.exe"
    if($LASTEXITCODE){throw "Fallo en dispositivos"}
    x86_64-w64-mingw32-clang++.exe -std=gnu++20 -DNOMINMAX -DAURORA -DAURORA_ENABLE_GX -DTARGET_PC -DVD_DEVICE_TIMELINE -w -O1 @inc -c "$p/devices.cpp" -o "$tmp/device.obj"
    if($LASTEXITCODE){throw "Error al compilar el adaptador"}
    x86_64-w64-mingw32-clang++.exe -std=c++20 -O2 "-I$p" -DVD_DEVICE_TIMELINE -DVD_LOCAL_TEST "$tmp/device.obj" -Iruntime/src -Iruntime/include "$f/check.cpp" "$f/bridge.cpp" runtime/src/host_context.cpp runtime/src/netplay/vd_replay.cpp -o "$tmp/check.exe"
    if($LASTEXITCODE){throw "Error al enlazar la prueba"}
    & "$tmp/check.exe"
    if($LASTEXITCODE){throw "Fallo de reanudacion con dispositivos"}
    x86_64-w64-mingw32-clang++.exe -std=c++20 -O1 -Iruntime/src -Iruntime/include "$p/io.cpp" -o "$tmp/io.exe"
    if($LASTEXITCODE){throw "Error al compilar colas"}
    & "$tmp/io.exe"
    if($LASTEXITCODE){throw "Fallo de colas"}
} finally {Pop-Location}