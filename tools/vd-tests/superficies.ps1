param([Parameter(Mandatory=$true)][string]$Repo,[Parameter(Mandatory=$true)][string]$Dawn)
[Diagnostics.Process]::GetCurrentProcess().PriorityClass='Idle'
$ErrorActionPreference='Stop'
$p=$PSScriptRoot
$f="$p/continuaciones"
$d=(Resolve-Path $Dawn).Path
$tmp=New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
Push-Location $Repo
try {
    $line=(Select-String -Path build-win/build.ninja -Pattern '^build .*unity_gx_bridge_cxx.cxx.obj:' -Context 0,6 | Select-Object -First 1).Context.PostContext | Where-Object {$_ -match '^  INCLUDES = '} | Select-Object -First 1
    if(!$line){throw "Faltan las rutas de GX en build-win/build.ninja"}
    $inc=$line.Replace('  INCLUDES = ','').Split(' ')
    Copy-Item -LiteralPath build-win/webgpu_dawn.dll -Destination $tmp
    x86_64-w64-mingw32-clang++.exe -std=c++20 -O1 -Iruntime/src -Iruntime/include "$p/returns.cpp" runtime/src/host_context.cpp -o "$tmp/returns.exe"
    if($LASTEXITCODE){throw "Error al compilar retornos"}
    & "$tmp/returns.exe"
    if($LASTEXITCODE){throw "Fallo en retornos"}
    $gpu=@('-std=c++20','-O1','-DWEBGPU_DAWN','-Iaurora-main/lib/webgpu','-Iruntime/src','-Iruntime/include',"-I$d/include")
    x86_64-w64-mingw32-clang++.exe @gpu "$p/surface.cpp" "$d/lib/webgpu_dawn.lib" -o "$tmp/surface.exe"
    if($LASTEXITCODE){throw "Error al compilar superficies"}
    & "$tmp/surface.exe"
    if($LASTEXITCODE){throw "Fallo de superficies"}
    x86_64-w64-mingw32-clang++.exe -std=gnu++20 -DNOMINMAX -DAURORA -DAURORA_ENABLE_GX -DTARGET_PC -DVD_GPU_TIMELINE -DVD_DEVICE_TIMELINE -w -O1 @inc -c "$p/devices.cpp" -o "$tmp/device.obj"
    if($LASTEXITCODE){throw "Error al compilar los dispositivos"}
    x86_64-w64-mingw32-clang++.exe @gpu -c "$p/surface_timeline.cpp" -o "$tmp/timeline.obj"
    if($LASTEXITCODE){throw "Error al compilar la prueba con GPU"}
    x86_64-w64-mingw32-clang++.exe -std=c++20 -O2 "-I$p" -DVD_GPU_TIMELINE -DVD_DEVICE_TIMELINE -DVD_LOCAL_TEST "$tmp/device.obj" -Iruntime/src -Iruntime/include "$f/check.cpp" "$f/bridge.cpp" runtime/src/host_context.cpp runtime/src/netplay/vd_replay.cpp "$tmp/timeline.obj" "$d/lib/webgpu_dawn.lib" -o "$tmp/combo.exe"
    if($LASTEXITCODE){throw "Error al enlazar la prueba"}
    & "$tmp/combo.exe"
    if($LASTEXITCODE){throw "Fallo de reanudacion con WebGPU"}
} finally {Pop-Location}