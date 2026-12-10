# openocd_upload.ps1 — probe-agnostic upload used by the default recipe.
#
# platform.txt hands us the pieces instead of a ready-made command line, so the
# same OpenOCD invocation can be replayed against a different interface file:
#
#   1. DAPLink (CMSIS-DAP, HID backend) — what a stock board has on it;
#   2. J-Link — only tried when step 1 reports that no CMSIS-DAP device exists.
#
# Without this, the plain Upload button is tied to one probe and a board that
# was rewired to a J-Link fails before OpenOCD ever touches the target.

param(
    [string]$ocd,
    [string]$scripts,
    [string]$cfg,
    [string]$speed,
    [string]$elf
)

# OpenOCD writes its whole log to stderr, so native-command stderr must not
# become a terminating error here — the exit code tells us how it went.
$ErrorActionPreference = 'Continue'
if (Test-Path variable:PSNativeCommandUseErrorActionPreference) {
    $PSNativeCommandUseErrorActionPreference = $false
}

if (-not (Test-Path -LiteralPath $ocd)) { Write-Output "Upload: openocd not found: $ocd"; exit 1 }
if (-not (Test-Path -LiteralPath $elf)) { Write-Output "Upload: image not found: $elf"; exit 1 }

function Invoke-OpenOcd {
    param([string[]]$Interface)

    $argv = @('-s', $scripts) + $Interface + @(
        '-d2',
        '-c', "adapter speed $speed",
        '-f', $cfg,
        '-c', "cw32_flash {$elf}",
        '-c', 'shutdown'
    )
    $lines = & $ocd @argv 2>&1
    return [pscustomobject]@{
        Code = $LASTEXITCODE
        Log  = @($lines)
    }
}

function Write-Log {
    param($Lines)
    foreach ($line in $Lines) { Write-Output ([string]$line) }
}

$daplink = @('-f', (Join-Path $scripts 'interface\cmsis-dap.cfg'), '-c', 'cmsis-dap backend hid')
$result = Invoke-OpenOcd -Interface $daplink

# A board that is wired to a J-Link simply has no CMSIS-DAP device, which is an
# expected outcome here rather than a failure — keep that first pass out of the
# log instead of dumping its OpenOCD error and Tcl traceback above the run that
# actually worked.
$noCmsisDap = ($result.Code -ne 0) -and (($result.Log -join "`n") -match 'matching CMSIS-DAP device')

if (-not $noCmsisDap) {
    Write-Log $result.Log
    exit $result.Code
}

Write-Output 'Upload: no CMSIS-DAP probe found, using the J-Link'
$jlink = @('-f', (Join-Path $scripts 'interface\jlink.cfg'))
$retry = Invoke-OpenOcd -Interface $jlink
Write-Log $retry.Log
exit $retry.Code
