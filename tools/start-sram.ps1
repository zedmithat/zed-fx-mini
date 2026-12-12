param(
    [Parameter(Mandatory)][string]$Serial,
    [string]$Image = "build-ram/xone_phase1.bin",
    [string]$Programmer = "STM32_Programmer_CLI"
)
$ErrorActionPreference = "Stop"
$base = 0x20010400
$file = (Resolve-Path -LiteralPath $Image).Path
$bytes = [IO.File]::ReadAllBytes($file)
if ($bytes.Length -lt 456 -or $base + $bytes.Length -gt 0x2004C000) {
    throw "Image exceeds the test SRAM region."
}
$stack = [BitConverter]::ToUInt32($bytes, 0)
$resetVector = [BitConverter]::ToUInt32($bytes, 4)
$entry = $resetVector - ($resetVector -band 1)
if ($stack -ne 0x20010000 -or ($resetVector -band 1) -ne 1 -or
    $entry -lt $base -or $entry -ge $base + $bytes.Length) {
    throw "Expected a Phase 1 SRAM vector table."
}
$pc = "PC=0x{0:X8}" -f $entry
# CubeProgrammer rejects non-ASCII arguments even when only a parent directory
# contains non-ASCII characters. Pass the image relative to the current folder.
$programmerImage = Resolve-Path -LiteralPath $Image -Relative
& $Programmer -c port=SWD "sn=$Serial" mode=UR reset=HWrst freq=4000 -halt `
    -d $programmerImage 0x20010400 -v -coreReg MSP=0x20010000 $pc XPSR=0x01000000 `
    CONTROL=0 PRIMASK=0 BASEPRI=0 FAULTMASK=0 -run
if ($LASTEXITCODE -ne 0) { throw "SRAM load or verification failed." }
