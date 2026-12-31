param([Parameter(Mandatory=$true)][string]$Repo)
[Diagnostics.Process]::GetCurrentProcess().PriorityClass='Idle'
$ErrorActionPreference='Stop'
$repoPath=(Resolve-Path -LiteralPath $Repo).Path
$p=$PSScriptRoot
$f="$p/continuaciones"
$tmp=New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
Push-Location $repoPath
try {
  x86_64-w64-mingw32-clang++.exe -std=c++20 -O1 "-I$p" -DVD_LOCAL_TEST -Iruntime/src -Iruntime/include "$f/check.cpp" "$f/bridge.cpp" runtime/src/host_context.cpp runtime/src/netplay/vd_replay.cpp -o "$tmp/check.exe"
  if($LASTEXITCODE){throw "Error al compilar"}
  & "$tmp/check.exe"
  if($LASTEXITCODE){throw "Fallo de reanudacion"}
  x86_64-w64-mingw32-clang++.exe -std=c++20 -O1 "-I$p" -DVD_LOCAL_TEST -Iruntime/src -Iruntime/include "$p/packets.cpp" runtime/src/host_context.cpp runtime/src/netplay/vd_replay.cpp -o "$tmp/packets.exe"
  if($LASTEXITCODE){throw "Error al compilar paquetes"}
  & "$tmp/packets.exe"
  if($LASTEXITCODE){throw "Fallo de paquetes"}
  x86_64-w64-mingw32-clang++.exe -std=c++17 -O1 -Iruntime/src "$p/saves.cpp" -o "$tmp/saves.exe"
  if($LASTEXITCODE){throw "Error al compilar guardado"}
  & "$tmp/saves.exe" "$tmp"
  if($LASTEXITCODE){throw "Fallo de guardado"}
  x86_64-w64-mingw32-clang++.exe -std=c++17 -O1 -Iruntime/src runtime/tests/adaptive_720_test.cpp -o "$tmp/display.exe"
  if($LASTEXITCODE){throw "Error al compilar escala"}
  & "$tmp/display.exe"
  if($LASTEXITCODE){throw "Fallo de escala"}
  x86_64-w64-mingw32-clang++.exe -std=c++20 -O1 -DVD_LOCAL_TEST "-I$p" -Iruntime/src -Iruntime/include "$p/session_save.cpp" -o "$tmp/flow.exe"
  if($LASTEXITCODE){throw "Error al compilar sesion"}
  & "$tmp/flow.exe" "$tmp"
  if($LASTEXITCODE){throw "Fallo de sesion"}
} finally {Pop-Location}