[CmdletBinding()]
param([string]$Python = "python", [int]$Jobs = 6, [switch]$ReferenceLevels, [switch]$ReferenceDelays, [switch]$ReferenceSeries)
$ErrorActionPreference = "Stop"
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    if (-not $env:CUBE_F7_ROOT) { throw "Set CUBE_F7_ROOT before building." }
    foreach ($tool in @("cmake","ninja","arm-none-eabi-gcc","arm-none-eabi-nm","arm-none-eabi-size","arm-none-eabi-objdump",$Python)) {
        Get-Command $tool -ErrorAction Stop | Out-Null
    }
    foreach ($mode in @("flash","sram","profile")) {
        $build = if ($ReferenceLevels) { "build-reference-levels-$mode" } elseif ($ReferenceDelays) { "build-reference-delays-$mode" } elseif ($ReferenceSeries) { "build-reference-series-$mode" } else { "build-v2-$mode" }
        $series = if ($ReferenceSeries) { "OFF" } else { "ON" }
        $voice = if ($ReferenceLevels -or $ReferenceDelays) { "OFF" } else { "ON" }
        $trims = if ($ReferenceLevels) { "OFF" } else { "ON" }
        $ram = if ($mode -eq "flash") { "OFF" } else { "ON" }
        $profile = if ($mode -eq "profile") { "ON" } else { "OFF" }
        $configure = @("-S",".","-B",$build,"-G","Ninja")
        if (-not (Test-Path -LiteralPath "$build/CMakeCache.txt")) {
            $configure += "-DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake"
        }
        cmake @configure "-DCUBE_F7_ROOT=$env:CUBE_F7_ROOT" "-DXONE_CLUB_UI=ON" "-DPHASE1_SRAM=$ram" "-DSIGNATURE_BOARD_PROFILE=$profile" "-DPHASE1_LATENCY_TEST=OFF" "-DTEST_DMA_RESYNC=OFF" "-DTEST_ANALOG_LOOP=OFF" "-DXONE_RETURN_TRIMS=$trims" "-DXONE_DELAY_VOICE=$voice" "-DXONE_SERIES_MATCH=$series"
        if ($LASTEXITCODE) { throw "Configuration failed for $mode" }
        cmake --build $build --parallel $Jobs
        if ($LASTEXITCODE) { throw "Build failed for $mode" }
        & $Python tests/verify_image.py "$build/xone_club.elf"
        if ($LASTEXITCODE) { throw "Image verification failed for $mode" }
        arm-none-eabi-size -A "$build/xone_club.elf"
        if ($LASTEXITCODE) { throw "Size report failed for $mode" }
        $image = Get-Item -LiteralPath "$build/xone_club.bin"
        $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $image.FullName).Hash
        Write-Output "$mode $($image.Length) bytes SHA256 $hash"
    }
} finally {
    Pop-Location
}
