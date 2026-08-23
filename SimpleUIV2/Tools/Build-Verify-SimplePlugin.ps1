param(
    [string] $RootDir = "E:\Workspace\Production\JUCE_projects",
    [ValidateSet("ECHO-TR", "FREQ-TR", "DISP-TR", "GRA-TR", "STRE-TR")]
    [string] $Plugin = "ECHO-TR",
    [ValidateSet("Debug", "Release")]
    [string] $Configuration = "Release",
    [string] $Platform = "x64",
    [int] $TimeoutSeconds = 600,
    [switch] $Clean
)

$ErrorActionPreference = "Stop"

function Resolve-MSBuild {
    $candidates = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
    )
    $fromPath = Get-Command "vswhere.exe" -ErrorAction SilentlyContinue
    if ($fromPath) { $candidates = @($fromPath.Source) + $candidates }

    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) {
            $found = & $candidate -latest -products * -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
            if ($found -and (Test-Path -LiteralPath $found)) { return $found }
        }
    }

    foreach ($candidate in @(
        "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
    )) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    throw "MSBuild.exe not found"
}

function Stop-ProcessTree {
    param([int] $ProcessId)
    $children = Get-CimInstance Win32_Process -Filter "ParentProcessId=$ProcessId" -ErrorAction SilentlyContinue
    foreach ($child in $children) { Stop-ProcessTree -ProcessId $child.ProcessId }
    Stop-Process -Id $ProcessId -Force -ErrorAction SilentlyContinue
}

function Invoke-MSBuildStep {
    param(
        [string] $MSBuild,
        [string] $Project,
        [string] $Target,
        [string] $LogBase
    )

    $stdout = "$LogBase.stdout.log"
    $stderr = "$LogBase.stderr.log"
    $fileLog = "$LogBase.msbuild.log"
    $arguments = @(
        "`"$Project`"",
        "/t:$Target",
        "/p:Configuration=$Configuration",
        "/p:Platform=$Platform",
        "/m:1",
        "/nr:false",
        "/v:minimal",
        "/nologo",
        "/fl",
        "/flp:logfile=`"$fileLog`";verbosity=diagnostic"
    )

    Write-Host "==> $Target $([IO.Path]::GetFileName($Project))"
    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $MSBuild
    $startInfo.Arguments = $arguments -join ' '
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $startInfo
    if (-not $process.Start()) { throw "Could not start MSBuild" }
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
        Stop-ProcessTree -ProcessId $process.Id
        $process.WaitForExit()
        [IO.File]::WriteAllText($stdout, $stdoutTask.Result)
        [IO.File]::WriteAllText($stderr, $stderrTask.Result)
        throw "Build timed out after $TimeoutSeconds seconds. Log: $fileLog"
    }
    $process.WaitForExit()
    [IO.File]::WriteAllText($stdout, $stdoutTask.Result)
    [IO.File]::WriteAllText($stderr, $stderrTask.Result)
    $exitCode = $process.ExitCode
    if ($exitCode -ne 0) {
        $tail = if (Test-Path -LiteralPath $stdout) { Get-Content -LiteralPath $stdout -Tail 50 } else { @() }
        if ($tail) { $tail | Write-Host }
        throw "MSBuild failed with exit code $exitCode. Log: $fileLog"
    }
}

$pluginDir = Join-Path $RootDir $Plugin
$vsDir = Join-Path $pluginDir "Builds\VisualStudio2022"
$sharedProject = Join-Path $vsDir "$($Plugin)_SharedCode.vcxproj"
$manifestProject = Join-Path $vsDir "$($Plugin)_VST3ManifestHelper.vcxproj"
$vstProject = Join-Path $vsDir "$($Plugin)_VST3.vcxproj"
$bundleContents = Join-Path $vsDir "$Platform\$Configuration\VST3\$Plugin.vst3\Contents"
$bundleBinaryDir = Join-Path $bundleContents "x86_64-win"
$bundleResourcesDir = Join-Path $bundleContents "Resources"
$artifact = Join-Path $bundleBinaryDir "$Plugin.vst3"
$logDir = Join-Path $vsDir "BuildLogs\Verify"

foreach ($required in @($sharedProject, $manifestProject, $vstProject)) {
    if (-not (Test-Path -LiteralPath $required)) { throw "Missing project: $required" }
}
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$msbuild = Resolve-MSBuild

if ($Clean) {
    Invoke-MSBuildStep -MSBuild $msbuild -Project $vstProject -Target "Clean" -LogBase (Join-Path $logDir "$Plugin-vst3-clean")
    Invoke-MSBuildStep -MSBuild $msbuild -Project $manifestProject -Target "Clean" -LogBase (Join-Path $logDir "$Plugin-manifest-clean")
    Invoke-MSBuildStep -MSBuild $msbuild -Project $sharedProject -Target "Clean" -LogBase (Join-Path $logDir "$Plugin-shared-clean")
}

Invoke-MSBuildStep -MSBuild $msbuild -Project $sharedProject -Target "Build" -LogBase (Join-Path $logDir "$Plugin-shared-build")
Invoke-MSBuildStep -MSBuild $msbuild -Project $manifestProject -Target "Build" -LogBase (Join-Path $logDir "$Plugin-manifest-build")
New-Item -ItemType Directory -Path $bundleBinaryDir -Force | Out-Null
New-Item -ItemType Directory -Path $bundleResourcesDir -Force | Out-Null
Invoke-MSBuildStep -MSBuild $msbuild -Project $vstProject -Target "Build" -LogBase (Join-Path $logDir "$Plugin-vst3-build")

if (-not (Test-Path -LiteralPath $artifact)) { throw "Expected VST3 artifact not found: $artifact" }
$item = Get-Item -LiteralPath $artifact
Write-Host "OK $Plugin ${Configuration}: $($item.FullName) ($($item.Length) bytes)" -ForegroundColor Green
