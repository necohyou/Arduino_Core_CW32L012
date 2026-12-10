#requires -Version 7.0
<#
  run_bus_stress.ps1 — compile/upload/run the UART+SPI+I2C stress firmware
  for every clock-menu entry, in boards.txt order.

  Default: 15 frequencies x 30 minutes = 7.5 hours.
  The DAPLink VCP is COM7 at 9600 8N1; upload uses the OpenOCD recipe.
#>

[CmdletBinding()]
param(
    [ValidateRange(1, 1440)]
    [int]$Minutes = 30,

    [string]$SerialPort = 'COM7',
    [string]$UploadPort = 'COM13',

    [string]$ArduinoCli = 'C:\Users\86574\AppData\Local\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe',

    # Empty = the board's default upload recipe (on-board DAPLink).  Pass
    # "jlink" when the board is wired to a Segger probe instead.
    [string]$Programmer = '',

    [string[]]$Only = @(),

    # Run the selected clocks from the fastest to the slowest instead of menu order.
    [switch]$Descending,

    [switch]$SkipWiringCheck,
    [switch]$KeepBuilds
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Here      = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root      = (Resolve-Path (Join-Path $Here '..\..')).Path
$BoardsTxt = Join-Path $Root 'boards.txt'
$StressIno = Join-Path $Here 'bus_stress\bus_stress.ino'
$WireIno   = Join-Path $Here 'wire_check\wire_check.ino'
$RunStamp  = Get-Date -Format 'yyyyMMdd-HHmmss'
$RunDir    = Join-Path $Here "results\$RunStamp"
$BuildRoot = Join-Path $RunDir 'build'
$SummaryCsv = Join-Path $RunDir 'summary.csv'
$SummaryTxt = Join-Path $RunDir 'summary.txt'
$Transcript = Join-Path $RunDir 'run.log'

if (-not (Test-Path -LiteralPath $ArduinoCli)) {
    $cmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
    if ($null -eq $cmd) {
        throw "arduino-cli not found: $ArduinoCli (use -ArduinoCli)"
    }
    $ArduinoCli = $cmd.Source
}

foreach ($path in @($BoardsTxt, $StressIno)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "Required file missing: $path"
    }
}

# "-P jlink" picks programmers.txt:jlink -> openocd-jlink, i.e. interface/jlink.cfg
# instead of the on-board DAPLink recipe.
$uploadArgs = @()
if ($Programmer -ne '') { $uploadArgs = @('-P', $Programmer) }

New-Item -ItemType Directory -Path $BuildRoot -Force | Out-Null

function Write-Step($text) {
    Write-Host $text
}

function Read-LinesUntil {
    param(
        [System.IO.Ports.SerialPort]$Port,
        [string]$Pattern,
        [int]$Seconds
    )

    $lines = [System.Collections.Generic.List[string]]::new()
    $sw = [System.Diagnostics.Stopwatch]::StartNew()

    while ($sw.Elapsed.TotalSeconds -lt $Seconds) {
        try {
            $line = $Port.ReadLine()
            if ($null -ne $line) {
                $line = $line.Trim()
                if ($line.Length -gt 0) {
                    $lines.Add($line)
                    if ($line -match $Pattern) {
                        break
                    }
                }
            }
        }
        catch [TimeoutException] {
        }
        catch [System.IO.IOException] {
            break
        }
    }

    return $lines
}

function Open-SerialPort {
    param([string]$Name, [bool]$Dtr = $true)

    $port = [System.IO.Ports.SerialPort]::new($Name, 9600, 'None', 8, 'One')
    $port.ReadTimeout = 500
    $port.WriteTimeout = 1000
    $port.NewLine = "`n"
    # A CDC bridge is not obliged to implement the modem control lines; the
    # J-Link CDC ACKs them, but do not let a refusal kill the run.
    try { $port.DtrEnable = $Dtr } catch { }
    try { $port.RtsEnable = $false } catch { }
    $port.Open()
    $port.DiscardInBuffer()
    return $port
}

# The DAPLink VCP can stop delivering bytes mid-run while the target keeps
# running happily (seen at t=1320 s of a 30-minute run: the peer log proved the
# firmware was still clocking I2C at the usual rate).  Reopening the port is
# enough to get the stream back, and the firmware re-prints its state on 'R'.
function Reset-SerialPort {
    param(
        [System.IO.Ports.SerialPort]$Port,
        [string]$Name
    )

    if ($null -ne $Port) {
        try { if ($Port.IsOpen) { $Port.Close() } } catch { }
        try { $Port.Dispose() } catch { }
    }
    Start-Sleep -Milliseconds 300
    # No DTR here: toggling it mid-run could reset the target over the
    # DAPLink and throw away the run we are trying to rescue.
    return (Open-SerialPort $Name -Dtr $false)
}

function Invoke-WireCheck {
    param([string]$BuildPath)

    Write-Step '--- wiring check ---'
    $log = Join-Path $RunDir 'wire_check.log'

    $wireFqbn = 'WHXY:CW32L012:generic:clock=24m,uart1=on,spi1=on,i2c1=on'
    & $ArduinoCli compile --fqbn $wireFqbn --build-path $BuildPath $WireIno *> $log
    $compileCode = $LASTEXITCODE
    if ($compileCode -ne 0) {
        Get-Content -LiteralPath $log | Select-Object -Last 20 | ForEach-Object { Write-Step $_ }
        throw "wire_check compile failed (exit $compileCode)"
    }

    & $ArduinoCli upload @uploadArgs -p $UploadPort --fqbn $wireFqbn --build-path $BuildPath *>> $log
    $uploadCode = $LASTEXITCODE
    if ($uploadCode -ne 0) {
        Get-Content -LiteralPath $log | Select-Object -Last 20 | ForEach-Object { Write-Step $_ }
        throw "wire_check upload failed (exit $uploadCode)"
    }

    $port = Open-SerialPort $SerialPort
    $all = [System.Collections.Generic.List[string]]::new()
    try {
        for ($attempt = 0; $attempt -lt 4; $attempt++) {
            $port.WriteLine('GO')
            $part = Read-LinesUntil $port 'WIRE_CHECK_END' 3
            foreach ($line in $part) {
                $all.Add($line)
                Write-Step $line
            }
            if (@($part | Where-Object { $_ -match 'WIRE_CHECK_END' }).Count -gt 0) {
                break
            }
        }
    }
    finally {
        $port.Close()
    }

    $pass = @($all | Where-Object { $_ -match 'WIRE_CHECK_RESULT PASS' }).Count -gt 0
    if (-not $pass) {
        Write-Step ''
        Write-Step 'Wiring check failed. Required connections:'
        Write-Step '  UART1: PA02 (TX)  <-> PA03 (RX)          local jumper'
        Write-Step '  SPI1 : PA07 (MOSI) -> RP2040 GP07, GP06 -> PA06 (MISO)'
        Write-Step '  I2C  : PB06 (SCL)  -> RP2040 GP20, PB07 (SDA) <-> GP21'
        Write-Step '  RP2040 peer firmware must be running (cw32-bus-peer)'
        Write-Step ''
        Write-Step 'Fix the wiring, then rerun; no frequency was tested.'
        return $false
    }

    Write-Step 'Wiring check PASS'
    return $true
}

function Invoke-OneFrequency {
    param(
        [int]$Order,
        [int]$Total,
        [string]$Id,
        [string]$Label,
        [int]$Hz
    )

    $fqbn = "WHXY:CW32L012:generic:clock=$Id,uart1=on,spi1=on,i2c1=on,i2c2=on"
    $buildPath = Join-Path $BuildRoot $Id
    $logPath = Join-Path $RunDir ("$Id.log")
    $compileLog = Join-Path $RunDir ("$Id.compile.log")
    $uploadLog = Join-Path $RunDir ("$Id.upload.log")

    $row = [pscustomobject]@{
        Order       = $Order
        Id          = $Id
        Label       = $Label
        Hz          = $Hz
        Compile     = 'FAIL'
        Upload      = 'FAIL'
        Status      = 'NOT_RUN'
        Seconds     = 0
        Rounds      = 0
        UartBytes   = 0
        SpiBytes    = 0
        I2cBytes    = 0
        UartBps     = 0.0
        SpiBps      = 0.0
        I2cBps      = 0.0
        ConcurrentRounds = 0
        ConcurrentPct    = 0.0
        I2cSoft     = 0
        Errors      = 0
        FirstError  = ''
        Note        = ''
    }

    Write-Step ''
    Write-Step ("[{0}/{1}] {2} ({3} Hz) — {4}-minute concurrent UART+SPI+I2C stress" -f $Order, $Total, $Label, $Hz, $Minutes)

    Remove-Item -LiteralPath $buildPath -Recurse -Force -ErrorAction SilentlyContinue

    & $ArduinoCli compile --fqbn $fqbn --build-path $buildPath $StressIno *> $compileLog
    if ($LASTEXITCODE -ne 0) {
        $row.Note = "compile failed (exit $LASTEXITCODE)"
        Get-Content -LiteralPath $compileLog | Select-Object -Last 10 | ForEach-Object { Write-Step $_ }
        return $row
    }
    $row.Compile = 'PASS'

    & $ArduinoCli upload @uploadArgs -p $UploadPort --fqbn $fqbn --build-path $buildPath *> $uploadLog
    if ($LASTEXITCODE -ne 0) {
        $row.Note = "upload failed (exit $LASTEXITCODE)"
        Get-Content -LiteralPath $uploadLog | Select-Object -Last 10 | ForEach-Object { Write-Step $_ }
        return $row
    }
    $row.Upload = 'PASS'
    $row.Status = 'NO_ACK'

    Start-Sleep -Seconds 1
    try {
        $port = Open-SerialPort $SerialPort
    }
    catch {
        $row.Note = "serial open failed: $($_.Exception.Message)"
        return $row
    }

    $doneLine = $null
    $lastStat = $null
    $allLines = [System.Collections.Generic.List[string]]::new()
    try {
        $port.DiscardInBuffer()

        # Send START until the firmware acknowledges.  The board may still
        # be in setup() when the first byte arrives; its UART RX ring holds
        # the command, and repeats cover a reset that happened at open().
        $ack = $false
        $ackDeadline = (Get-Date).AddSeconds(20)
        while ((Get-Date) -lt $ackDeadline -and -not $ack) {
            $port.WriteLine("START $($Minutes * 60)")
            $part = Read-LinesUntil $port 'STRESS_RUNNING' 2
            foreach ($line in $part) {
                $allLines.Add($line)
                Add-Content -LiteralPath $logPath -Value $line
                if ($line -match '^STAT|^ERR|^STRESS_') {
                    Write-Step $line
                }
                if ($line -match 'STRESS_RUNNING') {
                    $ack = $true
                    break
                }
            }
        }

        if (-not $ack) {
            $row.Note = 'no STRESS_RUNNING acknowledgement'
            $row.Status = 'NO_ACK'
        }
        else {
            $runStart = Get-Date
            $deadline = $runStart.AddSeconds($Minutes * 60)
            $stopSent = $false
            $stopTime = $null
            $lastData = Get-Date

            while ($true) {
                $line = $null
                try {
                    $line = $port.ReadLine().Trim()
                }
                catch [TimeoutException] {
                }
                catch [System.IO.IOException] {
                    $line = $null
                }

                if ($null -ne $line -and $line.Length -gt 0) {
                    $lastData = Get-Date
                    $allLines.Add($line)
                    Add-Content -LiteralPath $logPath -Value $line
                    if ($line -match '^STAT') {
                        $lastStat = $line
                    }
                    if ($line -match '^STAT|^ERR|^STRESS_') {
                        Write-Step $line
                    }
                    if ($line -match '^STRESS_DONE') {
                        $doneLine = $line
                        break
                    }
                }
                else {
                    # watchdog: reopen the bridge and ask the firmware to replay
                    # its counters instead of losing the rest of the run
                    if (((Get-Date) - $lastData).TotalSeconds -ge 70) {
                        Write-Step 'serial quiet for 70 s - reopening port'
                        $port = Reset-SerialPort $port $SerialPort
                        $lastData = Get-Date
                        try {
                            $port.WriteLine('R')
                        }
                        catch {
                        }
                        $lastData = Get-Date
                    }
                }

                $now = Get-Date
                if (-not $stopSent -and $now -ge $deadline) {
                    try {
                        $port.WriteLine('STOP')
                    }
                    catch {
                    }
                    $stopSent = $true
                    $stopTime = $now
                    Write-Step 'host STOP sent at run boundary'
                }
                if ($stopSent -and $now -ge $stopTime.AddSeconds(20)) {
                    Write-Step 'no STRESS_DONE yet - reopening port and asking for replay'
                    $port = Reset-SerialPort $port $SerialPort
                    try {
                        $port.WriteLine('R')
                    }
                    catch {
                    }
                    $replay = Read-LinesUntil $port 'STRESS_DONE' 15
                    foreach ($rl in $replay) {
                        $allLines.Add($rl)
                        Add-Content -LiteralPath $logPath -Value $rl
                        if ($rl -match '^STAT') {
                            $lastStat = $rl
                        }
                        if ($rl -match '^STAT|^ERR|^STRESS_') {
                            Write-Step $rl
                        }
                        if ($rl -match '^STRESS_DONE') {
                            $doneLine = $rl
                        }
                    }
                    if ($null -eq $doneLine) {
                        $row.Note = 'no STRESS_DONE after STOP'
                    }
                    break
                }
            }

            if ($null -ne $doneLine) {
                if ($doneLine -match 'cpu=(\d+) seconds=(\d+) rounds=(\d+) uart_bytes=(\d+) spi_bytes=(\d+) i2c_bytes=(\d+) uart_err=(\d+) spi_err=(\d+) i2c_err=(\d+) i2c_soft=(\d+) concurrent=(\d+) .*status=(PASS|FAIL)') {
                    $row.Seconds = [int]$Matches[2]
                    $row.Rounds = [int]$Matches[3]
                    $row.UartBytes = [int]$Matches[4]
                    $row.SpiBytes = [int]$Matches[5]
                    $row.I2cBytes = [int]$Matches[6]
                    $row.Errors = [int]$Matches[7] + [int]$Matches[8] + [int]$Matches[9]
                    $row.I2cSoft = [int]$Matches[10]
                    $row.ConcurrentRounds = [int]$Matches[11]
                    $row.Status = $Matches[12]
                    if ($row.Rounds -gt 0) {
                        $row.ConcurrentPct = [math]::Round(100.0 * $row.ConcurrentRounds / $row.Rounds, 1)
                    }
                    if ($row.Seconds -gt 0) {
                        $row.UartBps = [math]::Round($row.UartBytes / $row.Seconds, 1)
                        $row.SpiBps  = [math]::Round($row.SpiBytes  / $row.Seconds, 1)
                        $row.I2cBps  = [math]::Round($row.I2cBytes  / $row.Seconds, 1)
                    }
                    if ($row.Status -ne 'PASS') {
                        $row.Note = "uart_err=$($Matches[7]) spi_err=$($Matches[8]) i2c_err=$($Matches[9]) i2c_soft=$($Matches[10]) concurrent=$($row.ConcurrentRounds)/$($row.Rounds)"
                    }
                }
                else {
                    $row.Status = 'FAIL'
                    $row.Note = 'STRESS_DONE format not parsed'
                }
            }
            elseif ($null -ne $lastStat) {
                # the bridge dropped before STRESS_DONE: keep the throughput
                # numbers of the last STAT instead of throwing the run away
                if ($lastStat -match 'cpu=(\d+) t=(\d+) rounds=(\d+) uart_bytes=(\d+) spi_bytes=(\d+) i2c_bytes=(\d+) uart_err=(\d+) spi_err=(\d+) i2c_err=(\d+) i2c_soft=(\d+) concurrent=(\d+)') {
                    $row.Seconds = [int]$Matches[2]
                    $row.Rounds = [int]$Matches[3]
                    $row.UartBytes = [int]$Matches[4]
                    $row.SpiBytes = [int]$Matches[5]
                    $row.I2cBytes = [int]$Matches[6]
                    $row.Errors = [int]$Matches[7] + [int]$Matches[8] + [int]$Matches[9]
                    $row.I2cSoft = [int]$Matches[10]
                    $row.ConcurrentRounds = [int]$Matches[11]
                    $row.Status = 'PARTIAL'
                    if ($row.Rounds -gt 0) {
                        $row.ConcurrentPct = [math]::Round(100.0 * $row.ConcurrentRounds / $row.Rounds, 1)
                    }
                    if ($row.Seconds -gt 0) {
                        $row.UartBps = [math]::Round($row.UartBytes / $row.Seconds, 1)
                        $row.SpiBps  = [math]::Round($row.SpiBytes  / $row.Seconds, 1)
                        $row.I2cBps  = [math]::Round($row.I2cBytes  / $row.Seconds, 1)
                    }
                    if ($row.Note.Length -eq 0) {
                        $row.Note = "partial: last STAT at t=$($row.Seconds)s"
                    }
                }
                else {
                    $row.Status = 'TIMEOUT'
                }
            }
            elseif ($row.Status -ne 'NO_ACK') {
                $row.Status = 'TIMEOUT'
            }
        }
    }
    finally {
        if ($null -ne $port -and $port.IsOpen) {
            $port.Close()
        }
    }

    return $row
}

# ---------------------------------------------------------------- frequency table
$frequencies = [System.Collections.Generic.List[object]]::new()
$byId = @{}

foreach ($line in Get-Content -LiteralPath $BoardsTxt) {
    if ($line -match '^generic\.menu\.clock\.([A-Za-z0-9]+)=(.+)$') {
        $id = $Matches[1]
        if (-not $byId.ContainsKey($id)) {
            $entry = [pscustomobject]@{
                Id    = $id
                Label = $Matches[2].Trim()
                Hz    = 0
            }
            $byId[$id] = $entry
            $frequencies.Add($entry)
        }
    }
    elseif ($line -match '^generic\.menu\.clock\.([A-Za-z0-9]+)\.build\.f_cpu=(\d+)L?$') {
        $id = $Matches[1]
        if ($byId.ContainsKey($id)) {
            $byId[$id].Hz = [int]$Matches[2]
        }
    }
}

if ($frequencies.Count -eq 0) {
    throw "No generic.menu.clock entries found in $BoardsTxt"
}
foreach ($f in $frequencies) {
    if ($f.Hz -le 0) {
        throw "No build.f_cpu for clock menu $($f.Id)"
    }
}

if ($Only.Count -gt 0) {
    # Tolerate "-Only 24m,96m" arriving as one comma-joined token from pwsh -File.
    $Only = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ -ne '' })
    $selected = [System.Collections.Generic.List[object]]::new()
    foreach ($f in $frequencies) {
        foreach ($o in $Only) {
            if ($f.Id -eq $o -or [string]$f.Hz -eq $o -or $f.Label -like "*$o*") {
                $selected.Add($f)
                break
            }
        }
    }
    if ($selected.Count -eq 0) {
        throw "No frequency matched -Only: $($Only -join ', ')"
    }
    $frequencies = $selected
}

if ($Descending) {
    $sorted = $frequencies | Sort-Object -Property Hz -Descending
    $frequencies = [System.Collections.Generic.List[object]]::new()
    foreach ($f in $sorted) { $frequencies.Add($f) }
}

Write-Step "Frequency sweep: $($frequencies.Count) entries x $Minutes minute(s)"
Write-Step "Results: $RunDir"
Write-Step "Serial: $SerialPort  upload: $UploadPort"

$rows = [System.Collections.Generic.List[object]]::new()
$exitCode = 0
$transcriptStarted = $false

try {
    try {
        Start-Transcript -Path $Transcript -Append | Out-Null
        $transcriptStarted = $true
    }
    catch {
        Write-Step "warning: transcript unavailable: $($_.Exception.Message)"
    }

    if (-not $SkipWiringCheck) {
        $wireOk = Invoke-WireCheck (Join-Path $BuildRoot '_wire_check')
        if (-not $wireOk) {
            $exitCode = 2
        }
    }

    if ($exitCode -eq 0) {
        $total = $frequencies.Count
        $index = 0
        foreach ($f in $frequencies) {
            $index++
            $row = Invoke-OneFrequency $index $total $f.Id $f.Label $f.Hz
            $rows.Add($row)

            if ($row.Status -ne 'PASS') {
                $exitCode = 1
            }

            Write-Step ("  => {0}: compile={1} upload={2} status={3} rounds={4} bytes={5}/{6}/{7} bps={8}/{9}/{10} concurrent={11}/{12} errors={13}" -f `
                $f.Id, $row.Compile, $row.Upload, $row.Status, $row.Rounds,
                $row.UartBytes, $row.SpiBytes, $row.I2cBytes,
                $row.UartBps, $row.SpiBps, $row.I2cBps,
                $row.ConcurrentRounds, $row.Rounds, $row.Errors)
        }
    }
}
finally {
    if ($transcriptStarted) {
        Stop-Transcript | Out-Null
    }
}

if ($rows.Count -gt 0) {
    $rows | Export-Csv -LiteralPath $SummaryCsv -NoTypeInformation -Encoding utf8
    $rows | Format-Table Order, Id, Label, Hz, Compile, Upload, Status, Seconds, Rounds, UartBytes, SpiBytes, I2cBytes, UartBps, SpiBps, I2cBps, ConcurrentPct, I2cSoft, Errors, Note -AutoSize |
        Out-String -Width 400 | Set-Content -LiteralPath $SummaryTxt -Encoding utf8
    $rows | Format-Table Order, Id, Label, Compile, Upload, Status, Rounds, UartBytes, SpiBytes, I2cBytes, UartBps, SpiBps, I2cBps, ConcurrentPct, I2cSoft, Errors -AutoSize |
        Out-String -Width 400 | Write-Host
}
else {
    Set-Content -LiteralPath $SummaryTxt -Value 'No frequency completed.' -Encoding utf8
}

if (-not $KeepBuilds) {
    Remove-Item -LiteralPath $BuildRoot -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Step ''
Write-Step "Summary: $SummaryCsv"
Write-Step "Logs: $RunDir"
exit $exitCode
