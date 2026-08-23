param(
    [ValidateSet("Debug", "Release")]
    [string] $Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$familyRoot = Split-Path -Parent $PSScriptRoot
$project = Join-Path $familyRoot "Tests\LoaderUIV2Probe.vcxproj"
$binary = Join-Path $familyRoot "Builds\$Configuration\LoaderUIV2Probe.exe"
$vswhere = "C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
if (-not $msbuild) { throw "MSBuild not found" }

& $msbuild $project /t:Rebuild /p:Configuration=$Configuration /p:Platform=x64 /m:1 /v:minimal /nologo
if ($LASTEXITCODE -ne 0) { throw "LoaderUIV2 probe build failed" }
& $binary
if ($LASTEXITCODE -ne 0) { throw "LoaderUIV2 probe failed" }

python (Join-Path $PSScriptRoot "generate_loader_parameter_manifest.py")
if ($LASTEXITCODE -ne 0) { throw "Loader manifest generation failed" }
python (Join-Path $PSScriptRoot "audit_loader_ui_v2_contract.py")
if ($LASTEXITCODE -ne 0) { throw "Loader contract audit failed" }

Write-Host "LoaderUIV2 verification passed." -ForegroundColor Green
