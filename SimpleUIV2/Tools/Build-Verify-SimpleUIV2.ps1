param([ValidateSet("Debug", "Release")][string] $Configuration = "Release")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
if (-not $msbuild) { throw "MSBuild was not found." }
& $msbuild (Join-Path $root "Tests\SimpleUIV2Probe.vcxproj") /m /nr:false /t:Build "/p:Configuration=$Configuration" /p:Platform=x64 /v:minimal
if ($LASTEXITCODE -ne 0) { throw "Probe build failed: $LASTEXITCODE" }
& (Join-Path $root "Builds\$Configuration\SimpleUIV2Probe.exe")
if ($LASTEXITCODE -ne 0) { throw "Probe failed: $LASTEXITCODE" }
