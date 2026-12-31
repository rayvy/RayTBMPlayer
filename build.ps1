$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$cc = "$env:ProgramFiles\Windhawk\Compiler\bin\clang++.exe"
$flags = @('-std=c++23','-O2','-static','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00','ray-tbm-player.wh.cpp','-lgdi32','-luser32')
& $cc @flags -DWH_MOD -include windhawk_api.h -shared -o check.dll
if ($LASTEXITCODE) { throw 'Mod compilation failed' }
& $cc @flags -mwindows -o RayTBMPlayer.exe
if ($LASTEXITCODE) { throw 'Standalone compilation failed' }
& $cc @($flags -replace '^ray-tbm-player.wh.cpp$', 'tests.cpp') -o tests.exe
if ($LASTEXITCODE) { throw 'Tests compilation failed' }
& .\tests.exe
if ($LASTEXITCODE) { throw 'Tests failed' }
