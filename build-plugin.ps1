param(
    [string]$Name = "all",
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$PluginsDir = Join-Path $Root "plugins"
$ScenesDir = Join-Path $Root "scenes"
New-Item -ItemType Directory -Force -Path $ScenesDir | Out-Null

$CxxFlags = @(
    "-std=c++17",
    "-fno-exceptions", "-fno-rtti",
    "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-finput-charset=UTF-8",
    "-I$Root\src"
)

if ($Config -eq "Release") {
    $CxxFlags += @("-O2", "-DNDEBUG", "-ffunction-sections", "-fdata-sections")
    $LinkFlags = @("-shared", "-static", "-Wl,--gc-sections", "-s")
} else {
    $CxxFlags += @("-O0", "-g")
    $LinkFlags = @("-shared", "-static", "-g")
}

$Libs = @("-ld2d1", "-ldwrite", "-lole32", "-luser32")

$Targets = @()
if ($Name -eq "all") {
    if (Test-Path $PluginsDir) {
        $Targets = Get-ChildItem -Path $PluginsDir -Directory
    }
} else {
    $dir = Join-Path $PluginsDir $Name
    if (-not (Test-Path $dir)) {
        Write-Error "Eklenti klasoru bulunamadi: $dir"
        exit 1
    }
    $Targets = @(Get-Item $dir)
}

foreach ($dir in $Targets) {
    $srcs = @(Get-ChildItem -Path $dir.FullName -Filter "*.cpp" | ForEach-Object { $_.FullName })
    if (-not $srcs) { continue }
    $expDir = Join-Path $ScenesDir "deneysel"
    $isExp = (Test-Path (Join-Path $expDir "$($dir.Name).ini")) -or (Test-Path (Join-Path $expDir "$($dir.Name).dll"))
    $outDir = if ($isExp) { $expDir } else { $ScenesDir }
    $outDll = Join-Path $outDir "$($dir.Name).dll"
    $relOut = if ($isExp) { "scenes\deneysel\$($dir.Name).dll" } else { "scenes\$($dir.Name).dll" }
    Write-Host "[PLUGIN] $($dir.Name) -> $relOut ($Config)"
    & clang++ @CxxFlags @srcs @LinkFlags @Libs -o $outDll
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $sizeKB = [math]::Round((Get-Item $outDll).Length / 1KB, 1)
    Write-Host "  Tamamlandi: $outDll ($sizeKB KB)"
}
