# Stages a runnable uncooked Windows game folder.
# Usage: .\Scripts\Package.ps1 -Project .\MyGame\MyGame.luma -Output D:\Packages\MyGame
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [Parameter(Mandatory = $true)][string]$Output,
    [string]$Config = "Development",
    [switch]$Overwrite
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$envBat = Join-Path $PSScriptRoot "_env.bat"
$projectPath = [IO.Path]::GetFullPath($Project)
$outputPath = [IO.Path]::GetFullPath($Output)
Push-Location $root
try {
    if (-not (Test-Path "build")) {
        & $envBat cmake --preset msvc
        if ($LASTEXITCODE -ne 0) { throw "Configure failed ($LASTEXITCODE)" }
    }
    & $envBat cmake --build build --config $Config --target LumaEngine LumaPack
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
    $bin = Join-Path $root "build/bin/$Config"
    $args = @("--project", $projectPath, "--runtime", (Join-Path $bin "LumaEngine.exe"),
              "--engine-root", $root, "--output", $outputPath)
    if ($Overwrite) { $args += "--overwrite" }
    & (Join-Path $bin "LumaPack.exe") @args
    if ($LASTEXITCODE -ne 0) { throw "Packaging failed ($LASTEXITCODE)" }
} finally { Pop-Location }
