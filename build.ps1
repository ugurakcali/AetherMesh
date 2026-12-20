param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [switch]$Clean,
    [switch]$SkipPlugins,
    [string]$Out = "AetherMesh.exe"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$ObjDir = Join-Path $Root "build\$Config"
$OutExe = if ([System.IO.Path]::IsPathRooted($Out)) { $Out } else { Join-Path $Root $Out }

if ($Clean -and (Test-Path (Join-Path $Root "build"))) {
    Remove-Item -Recurse -Force (Join-Path $Root "build")
}
New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null

$Sources = @(
    "src/core/theme.cpp",
    "src/core/diag.cpp",
    "src/audio/audio.cpp",
    "src/platform/desktop.cpp",
    "src/platform/config.cpp",
    "src/platform/tray.cpp",
    "src/render/renderer.cpp",
    "src/render/hud.cpp",
    "src/plugins/ini_config.cpp",
    "src/plugins/plugin_manager.cpp",
    "src/scenes/sky_helpers.cpp",
    "src/scenes/neon_mesh.cpp",
    "src/scenes/fireflies.cpp",
    "src/scenes/synthwave.cpp",
    "src/scenes/aurora.cpp",
    "src/scenes/rainy_city.cpp",
    "src/scenes/scene_engine.cpp",
    "src/app/app.cpp",
    "src/app/main.cpp"
)

$CxxFlags = @(
    "-std=c++17",
    "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-finput-charset=UTF-8",
    "-I$Root\src"
)

if ($Config -eq "Release") {
    $CxxFlags += @("-O2", "-DNDEBUG", "-ffunction-sections", "-fdata-sections")
    $LinkFlags = @("-mwindows", "-municode", "-static", "-Wl,--gc-sections", "-s")
} else {
    $CxxFlags += @("-O0", "-g")
    $LinkFlags = @("-mwindows", "-municode", "-static", "-g")
}

$Libs = @(
    "-ld2d1", "-ldwrite", "-ldwmapi", "-lole32", "-lwindowscodecs",
    "-lpsapi", "-lshell32", "-lgdi32", "-luser32", "-ladvapi32", "-luuid"
)

$NewestHeader = (Get-ChildItem -Path (Join-Path $Root "src") -Recurse -Filter "*.h" | Measure-Object -Property LastWriteTimeUtc -Maximum).Maximum

$Objects = @()
foreach ($src in $Sources) {
    $srcPath = Join-Path $Root $src
    $objName = ($src -replace '[\\/]', '_') -replace '\.cpp$', '.o'
    $objPath = Join-Path $ObjDir $objName
    $Objects += $objPath

    $needBuild = $Clean -or -not (Test-Path $objPath) -or
                 ((Get-Item $srcPath).LastWriteTimeUtc -gt (Get-Item $objPath).LastWriteTimeUtc) -or
                 ($NewestHeader -and ($NewestHeader -gt (Get-Item $objPath).LastWriteTimeUtc))
    if ($needBuild) {
        Write-Host "[CXX] $src"
        & clang++ @CxxFlags -c $srcPath -o $objPath
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
}

Write-Host "[RC] src/app/app.rc"
$ResObj = Join-Path $ObjDir "app_res.o"
& llvm-windres (Join-Path $Root "src/app/app.rc") -O coff -o $ResObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$Objects += $ResObj

Write-Host "[LINK] AetherMesh.exe ($Config)"
& clang++ @Objects @LinkFlags @Libs -o $OutExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sizeKB = [math]::Round((Get-Item $OutExe).Length / 1KB, 1)
Write-Host "Tamamlandi: $OutExe ($sizeKB KB)"

if (-not $SkipPlugins) {
    & (Join-Path $Root "build-plugin.ps1") -Name "all" -Config $Config
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
