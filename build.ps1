param([switch]$StageOnly)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$cc="$env:ProgramFiles\Windhawk\Compiler\bin\clang++.exe"
if (!(Test-Path 'build/deps/lib/libtag.a')) { .\deps.ps1 }
$flags=@('-DTAGLIB_STATIC','-Ibuild/deps/include/taglib','-target','x86_64-w64-mingw32','-std=c++23','-O2','-static','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00','-DWINVER=0x0A00')
$libs=@('build/deps/lib/libtag.a','-lcomdlg32','-lshlwapi','-lkernel32','-lpropsys','-lwindowscodecs','-lgdi32','-luser32','-lwinmm','-lmfplat','-lmfreadwrite','-lmfuuid','-lole32','-lshell32','-lruntimeobject','-lwindowsapp','media.o','-luuid','-ldwmapi','-luxtheme','-ladvapi32')
$rc=Get-ChildItem "$([Environment]::GetFolderPath('ProgramFilesX86'))\Windows Kits\10\bin\*\x64\rc.exe" | Sort-Object FullName -Descending | Select-Object -First 1
if (!$rc) { throw 'Windows SDK rc.exe required to embed layered child compatibility manifest' }
& $rc.FullName /nologo /fo player.res player.rc
if ($LASTEXITCODE) { throw 'Manifest compilation failed' }
$engine=(Get-Content "$env:ProgramFiles\Windhawk\windhawk.ini" | Where-Object { $_ -match '^EnginePath=' }) -replace '^EnginePath=',''
& $cc @flags -DWH_MOD -include windhawk_api.h -shared ray-tbm-player.wh.cpp "$env:ProgramFiles\Windhawk\$engine\64\windhawk.lib" '-Wl,--export-all-symbols' -o check.dll
if ($LASTEXITCODE) {throw 'Mod compilation failed'}
& $cc @flags -c media.cpp -o media.o
if ($LASTEXITCODE) {throw 'Media compilation failed'}
& $cc @flags player.cpp player.res @libs -mwindows -o staged.exe
if ($LASTEXITCODE) {throw 'Player compilation failed'}
& $cc @flags tests.cpp player.res -municode @libs -o tests.exe
if ($LASTEXITCODE) {throw 'Test compilation failed'}
& .\tests.exe
if ($LASTEXITCODE) {throw 'Tests failed'}
if (!$StageOnly) { Move-Item -LiteralPath .\staged.exe -Destination .\RayTBMPlayer.exe -Force }
