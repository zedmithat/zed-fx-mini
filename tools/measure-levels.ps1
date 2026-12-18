[CmdletBinding()]
param([string]$Python="python",[string]$Fixtures="", [switch]$DelayVoice)
$ErrorActionPreference="Stop"
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    $folder=if ($DelayVoice) { "build-delay-voice" } else { "build-levels" }
    New-Item -ItemType Directory -Path $folder -Force | Out-Null
    $flags = @("/nologo","/LD","/std:c11","/experimental:c11atomics","/O2","/I../audio","/I../board")
    $flags += "SIGNATURE CLUB_UI DUB_DELAY DJ_FILTER BEAT_ROLL STEREO_REVERB PERFORMANCE AUTO_TEMPO".Split(" ") | ForEach-Object { "/DXONE_$_" }
    Push-Location $folder
    try {
        $versions=@("baseline","balanced")
        if ($DelayVoice) { $versions+=@("previous","unmatched") }
        foreach ($version in $versions) {
            $more=@()
            if ($version -ne "baseline") { $more+="/DXONE_RETURN_TRIMS" }
            if ($DelayVoice -and $version -ne "previous") { $more+="/DXONE_DELAY_VOICE" }
            if ($version -eq "unmatched") { $more+="/DXONE_REFERENCE_PAIR" }
            cl @flags @more ../tests/level_render.c ../audio/*.c "/Fe:$version.dll"
            if ($LASTEXITCODE){ throw "Compile failed." }
        }
    } finally { Pop-Location }
    $extra=@()
    if ($Fixtures) { $extra+=@("--fixtures",$Fixtures) }
    foreach ($name in @("baseline","balanced","reference_check","balanced_check")) {
        $version=if ($name.StartsWith("balanced")) {"balanced"} else {"baseline"}
        $offset=if ($name.EndsWith("_check")) {"8.3"} else {"0"}
        & $Python tests/measure_levels.py "$folder/$version.dll" "$folder/$name.csv" --offset $offset @extra
        if ($LASTEXITCODE){ throw "Measurement failed." }
    }
    if ($Fixtures) {
        $checks=@()
        if ($DelayVoice) { $checks+="--delay-voice" }
        & $Python tests/check_levels.py $folder @checks
        if ($LASTEXITCODE){ throw "Level regression." }
    }
    if ($DelayVoice) {
        & $Python tests/compare_delays.py "$folder/previous.dll" $folder --after "$folder/balanced.dll"
        if ($LASTEXITCODE){ throw "Delay regression." }
        & $Python tests/compare_chain.py $folder @extra
        if ($LASTEXITCODE){ throw "Series gain regression." }
        return
    }
    & $Python tests/render_comparison.py build-levels/baseline.dll build-levels/balanced.dll build-levels/demo
    if ($LASTEXITCODE){ throw "Rendering failed." }
} finally { Pop-Location }
