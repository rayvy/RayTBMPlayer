param([switch]$StageOnly)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$cc="$env:ProgramFiles\Windhawk\Compiler\bin\clang++.exe"
$flags=@('-target','x86_64-w64-mingw32','-std=c++23','-O2','-static','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00','-DWINVER=0x0A00')
$libs=@('-lkernel32','-lpropsys','-lwindowscodecs','-lgdi32','-luser32','-lwinmm','-lmfplat','-lmfreadwrite','-lmfuuid','-lole32','-lshell32','-lruntimeobject','-lwindowsapp','media.o','-luuid','-ldwmapi','-luxtheme','-ladvapi32')
$engine=(Get-Content "$env:ProgramFiles\Windhawk\windhawk.ini" | Where-Object { $_ -match '^EnginePath=' }) -replace '^EnginePath=',''
& $cc @flags -DWH_MOD -include windhawk_api.h -shared ray-tbm-player.wh.cpp "$env:ProgramFiles\Windhawk\$engine\64\windhawk.lib" '-Wl,--export-all-symbols' -o check.dll
if ($LASTEXITCODE) {throw 'Mod compilation failed'}
& $cc @flags -c media.cpp -o media.o
if ($LASTEXITCODE) {throw 'Media compilation failed'}
& $cc @flags player.cpp @libs -mwindows -o staged.exe
if ($LASTEXITCODE) {throw 'Player compilation failed'}
& $cc @flags tests.cpp -municode @libs -o tests.exe
if ($LASTEXITCODE) {throw 'Test compilation failed'}
& .\tests.exe
if ($LASTEXITCODE) {throw 'Tests failed'}
if (!$StageOnly) { Move-Item -LiteralPath .\staged.exe -Destination .\RayTBMPlayer.exe -Force }
