#Requires -RunAsAdministrator
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
if ($PSScriptRoot -ne 'C:\Tools\RayTBMPlayer') {throw 'Expected C:\Tools\RayTBMPlayer'}
$id='local@ray-tbm-player'
$key="HKLM:\SOFTWARE\Windhawk\Engine\Mods\$id"
$dir="$env:ProgramData\Windhawk"
$lib="$id"+"_"+(Get-Date -Format yyyyMMddHHmmss)+'.dll'
if (!(Test-Path "$dir\Engine\Mods\64")) {throw 'Windhawk x64 missing'}
.\build.ps1 -StageOnly
$previouslyOn=(Test-Path $key) -and !(Get-ItemPropertyValue $key Disabled)
if (Test-Path $key) {
    Set-ItemProperty $key Disabled 1
    Start-Sleep -Milliseconds 1200
}
try { Move-Item -LiteralPath .\staged.exe -Destination .\RayTBMPlayer.exe -Force } catch { if($previouslyOn){Set-ItemProperty $key Disabled 0}; throw }
New-Item -Force -ItemType Directory "$dir\ModsSource" | Out-Null
Copy-Item ray-tbm-player.wh.cpp "$dir\ModsSource\$id.wh.cpp" -Force
Copy-Item check.dll "$dir\Engine\Mods\64\$lib"
if (!(Test-Path $key)) {New-Item $key | Out-Null}
New-ItemProperty $key Disabled -PropertyType DWord -Value 1 -Force | Out-Null
$values=@{Include='explorer.exe';Architecture='x86-64';Version='0.5.0';LibraryFileName=$lib}
foreach ($entry in $values.GetEnumerator()) {
    New-ItemProperty $key $entry.Key -PropertyType String -Value $entry.Value -Force | Out-Null
}
Set-ItemProperty $key Disabled 0
