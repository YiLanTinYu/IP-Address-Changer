param(
    [ValidateSet("x86", "x64", "all")]
    [string]$Architecture = "all",
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "Visual Studio Installer (vswhere.exe) was not found."
}
$vsInstall = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath
if (-not $vsInstall) {
    throw "Visual Studio C++ tools were not found."
}

$cmake = Join-Path $vsInstall "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninja = Join-Path $vsInstall "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
$vcvars = Join-Path $vsInstall "VC\Auxiliary\Build\vcvarsall.bat"
if (-not (Test-Path $cmake) -or -not (Test-Path $ninja) -or -not (Test-Path $vcvars)) {
    throw "CMake, Ninja, or vcvarsall.bat is missing from Visual Studio."
}

$targets = if ($Architecture -eq "all") { @("x86", "x64") } else { @($Architecture) }
foreach ($target in $targets) {
    $vcArchitecture = if ($target -eq "x86") { "x86" } else { "x64" }
    $buildDirectory = Join-Path $projectRoot "build\portable-$target"
    $command = "call `"$vcvars`" $vcArchitecture >nul && " +
        "`"$cmake`" -S `"$projectRoot`" -B `"$buildDirectory`" -G Ninja " +
        "-DCMAKE_BUILD_TYPE=$Configuration -DCMAKE_MAKE_PROGRAM=`"$ninja`" && " +
        "`"$cmake`" --build `"$buildDirectory`" --parallel && " +
        "`"$cmake`" -E env CTEST_OUTPUT_ON_FAILURE=1 " +
        "`"$cmake`" --build `"$buildDirectory`" --target test"
    & cmd.exe /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw "Configure, build, or tests failed: $target" }

    $outputDirectory = Join-Path $projectRoot "dist\$target"
    New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $buildDirectory "IpAddressChanger.exe") `
        -Destination $outputDirectory -Force
    Copy-Item -LiteralPath (Join-Path $projectRoot "assets\app.ico") `
        -Destination (Join-Path $outputDirectory "IP地址修改器.ico") -Force
    Copy-Item -LiteralPath (Join-Path $projectRoot "assets\app-icon.png") `
        -Destination (Join-Path $outputDirectory "IP地址修改器.png") -Force
}

$distDirectory = Join-Path $projectRoot "dist"
Copy-Item -LiteralPath (Join-Path $projectRoot "README.md") `
    -Destination $distDirectory -Force
$builtExecutables = Get-ChildItem -Path (Join-Path $distDirectory "*\IpAddressChanger.exe") `
    -File | Sort-Object FullName
$checksumLines = Get-FileHash -LiteralPath $builtExecutables.FullName `
    -Algorithm SHA256 | ForEach-Object {
        "$($_.Hash)  $($_.Path.Substring($distDirectory.Length + 1))"
    }
Set-Content -LiteralPath (Join-Path $distDirectory "SHA256SUMS.txt") `
    -Value $checksumLines -Encoding Ascii

Write-Host "Build complete. Output: $(Join-Path $projectRoot 'dist')"
