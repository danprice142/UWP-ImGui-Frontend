[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$kitRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$failures = [System.Collections.Generic.List[string]]::new()

$mirrors = @(
	@{ Primary = "vcpkg.json"; Mirror = "UWP-ImGuiFrontend/vcpkg.json" }
)

foreach ($pair in $mirrors)
{
	$primary = Join-Path $kitRoot $pair.Primary
	$mirror = Join-Path $kitRoot $pair.Mirror
	if (-not (Test-Path -LiteralPath $primary -PathType Leaf))
	{
		$failures.Add("Missing file: $($pair.Primary)")
		continue
	}
	if (-not (Test-Path -LiteralPath $mirror -PathType Leaf))
	{
		$failures.Add("Missing file: $($pair.Mirror)")
		continue
	}

	$primaryHash = (Get-FileHash -LiteralPath $primary -Algorithm SHA256).Hash
	$mirrorHash = (Get-FileHash -LiteralPath $mirror -Algorithm SHA256).Hash
	if ($primaryHash -ne $mirrorHash)
	{
		$failures.Add("Mirrored files differ: $($pair.Primary) and $($pair.Mirror)")
	}
}

$requiredFiles = @(
	"Build.ps1",
	"CMakeLists.txt",
	"cmake/triplets/x64-uwp-static.cmake",
	"dependencies/imgui/imgui.h",
	"UWP-ImGuiFrontend/CMakeLists.txt",
	"UWP-ImGuiFrontend/include/UwpImGuiFrontend/UwpImGuiFrontend.h",
	"UWP-ImGuiFrontend/assets/controller-previews/xbox-one-series.png",
	"UWP-ImGuiFrontend/assets/controller-previews/wii-u-gamepad.png",
	"UWP-ImGuiFrontend/assets/controller-previews/wii-u-pro-controller.png",
	"UWP-ImGuiFrontend/assets/controller-previews/wii-remote.png",
	"UWP-SampleApp/CMakeLists.txt",
	"UWP-SampleApp/UWP-App/Package.appxmanifest"
)

foreach ($relativePath in $requiredFiles)
{
	if (-not (Test-Path -LiteralPath (Join-Path $kitRoot $relativePath) -PathType Leaf))
	{
		$failures.Add("Missing required file: $relativePath")
	}
}

foreach ($relativePath in @("vcpkg.json", "UWP-ImGuiFrontend/vcpkg.json"))
{
	try
	{
		Get-Content -LiteralPath (Join-Path $kitRoot $relativePath) -Raw |
			ConvertFrom-Json -ErrorAction Stop | Out-Null
	}
	catch
	{
		$failures.Add("Invalid JSON: $relativePath")
	}
}

try
{
	$manifestPath = Join-Path $kitRoot "UWP-SampleApp/UWP-App/Package.appxmanifest"
	[xml](Get-Content -LiteralPath $manifestPath -Raw) | Out-Null
}
catch
{
	$failures.Add("Invalid XML: UWP-SampleApp/UWP-App/Package.appxmanifest")
}

if ($failures.Count -ne 0)
{
	$failures | ForEach-Object { Write-Error $_ }
	exit 1
}

$pairLabel = if ($mirrors.Count -eq 1) { "pair" } else { "pairs" }
Write-Host "Verified $($mirrors.Count) mirrored $pairLabel and $($requiredFiles.Count) required kit files."
