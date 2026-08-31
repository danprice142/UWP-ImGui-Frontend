[CmdletBinding()]
param(
	[ValidateSet("Debug", "Release")]
	[string]$Configuration = "Release",
	[string]$VcpkgRoot = $env:VCPKG_ROOT,
	[string]$BuildDirectory = (Join-Path $PSScriptRoot "build"),
	[switch]$BuildTests
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($VcpkgRoot))
{
	throw "Pass -VcpkgRoot or set VCPKG_ROOT to a vcpkg checkout."
}

$toolchain = Join-Path $VcpkgRoot "scripts/buildsystems/vcpkg.cmake"
if (-not (Test-Path -LiteralPath $toolchain -PathType Leaf))
{
	throw "The vcpkg toolchain was not found at $toolchain"
}

$buildTestsValue = if ($BuildTests.IsPresent) { "ON" } else { "OFF" }
$configureArguments = @(
	"-S", $PSScriptRoot,
	"-B", $BuildDirectory,
	"-A", "x64",
	"-DCMAKE_TOOLCHAIN_FILE=$toolchain",
	"-DVCPKG_TARGET_TRIPLET=x64-uwp-static",
	"-DVCPKG_OVERLAY_TRIPLETS=$(Join-Path $PSScriptRoot 'cmake/triplets')",
	"-DUWP_IMGUI_FRONTEND_KIT_BUILD_TESTS=$buildTestsValue"
)

& cmake @configureArguments
if ($LASTEXITCODE -ne 0)
{
	exit $LASTEXITCODE
}

$targets = @("UwpImGuiFrontendSampleApp")
if ($BuildTests.IsPresent)
{
	$targets += "UwpImGuiFrontendTests"
}

$buildArguments = @("--build", $BuildDirectory, "--config", $Configuration, "--target")
$buildArguments += $targets
$buildArguments += @("--", "/m")
& cmake @buildArguments
exit $LASTEXITCODE
