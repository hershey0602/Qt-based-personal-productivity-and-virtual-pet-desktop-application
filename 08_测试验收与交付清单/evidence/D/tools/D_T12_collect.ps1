# D-T12 cross-machine acceptance evidence collector
# Usage (on the target Windows PC, no Qt installed):
#   1) copy the whole deploy-output folder to e.g. D:\FocusGarden
#   2) open this script in the same folder (or pass -AppDir)
#   3) right click -> "Run with PowerShell", or:
#        powershell -ExecutionPolicy Bypass -File D_T12_collect.ps1
# Output: .\D_T12_<PCNAME>_<time>\ plus a .zip next to it.
# Nothing is uploaded anywhere; everything stays in the output folder.

param(
    [string]$AppDir = "",
    [string]$OutDir = "",
    [switch]$SkipManual,
    [switch]$NoPause
)

$ErrorActionPreference = "Stop"

# 任何终止性错误都不要让窗口一闪而过
trap {
    Write-Host ""
    Write-Host "[ERROR] " + $_.Exception.Message
    Write-Host "        " + $_.InvocationInfo.PositionMessage
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}

function Write-Utf8($path, $text) {
    $dir = Split-Path -Parent $path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    [System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
}
function Add-Log($path, $text) {
    [System.IO.File]::AppendAllText($path, $text + "`r`n", (New-Object System.Text.UTF8Encoding($false)))
}

# ---------- 0. resolve paths ----------
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$candidates = @()
if ($AppDir -ne "") {
    $candidates += $AppDir
} else {
    # 右键“使用 PowerShell 运行”时工作目录不一定是脚本目录，这里逐一尝试
    $candidates += $scriptDir
    $candidates += (Get-Location).Path
    $parent = Split-Path -Parent $scriptDir
    if ($parent) { $candidates += $parent }
}
$found = $null
foreach ($c in $candidates) {
    if ($c -and (Test-Path (Join-Path $c "FocusGarden.exe"))) { $found = (Resolve-Path $c).Path; break }
}
if (-not $found) {
    Write-Host "[FAIL] FocusGarden.exe not found."
    Write-Host "       Tried: " + (($candidates | Where-Object { $_ }) -join " | ")
    Write-Host ""
    Write-Host "       Fix: copy this script INTO the deploy-output folder"
    Write-Host "            (the one that contains FocusGarden.exe), then run it again."
    Write-Host "       Or run:"
    Write-Host "            powershell -ExecutionPolicy Bypass -File `"$($MyInvocation.MyCommand.Path)`" -AppDir `"D:\FocusGarden`""
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}
$AppDir = $found
$exe = Join-Path $AppDir "FocusGarden.exe"
if ($OutDir -eq "") {
    $stamp = Get-Date -Format "yyyyMMdd_HHmmss"
    $OutDir = Join-Path (Split-Path -Parent $AppDir) ("D_T12_" + $env:COMPUTERNAME + "_" + $stamp)
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "screens") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "data") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "audio") | Out-Null
$report = Join-Path $OutDir "00_report.txt"
Write-Host "Output folder: $OutDir"

# ---------- 1. machine environment ----------
$lines = @()
$lines += "D-T12 cross-machine acceptance - machine and environment"
$lines += "collected at : " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss zzz")
$lines += "computer     : " + $env:COMPUTERNAME
$lines += "user         : " + $env:USERNAME
$lines += "app dir      : " + $AppDir
$lines += ""
try {
    $os = Get-CimInstance Win32_OperatingSystem
    $cs = Get-CimInstance Win32_ComputerSystem
    $cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
    $lines += "OS           : " + $os.Caption + " (build " + $os.BuildNumber + ")"
    $lines += "Architecture : " + $os.OSArchitecture
    $lines += "CPU          : " + $cpu.Name
    $lines += "Cores        : " + $cpu.NumberOfCores + " / logical " + $cpu.NumberOfLogicalProcessors
    $lines += "RAM (GB)     : " + [math]::Round($cs.TotalPhysicalMemory / 1GB, 1)
    $lines += "Model        : " + $cs.Manufacturer + " " + $cs.Model
} catch {
    $lines += "OS info failed: " + $_.Exception.Message
}
Add-Type -AssemblyName System.Windows.Forms
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$lines += "Screen       : " + $screen.Width + "x" + $screen.Height
try {
    $dpi = (Get-ItemProperty "HKCU:\Control Panel\Desktop\WindowMetrics" -ErrorAction SilentlyContinue).AppliedDPI
    if ($dpi) { $lines += "DPI scaling  : " + [math]::Round($dpi / 96 * 100) + "%" }
} catch {}
$lines += "Locale       : " + (Get-Culture).Name
$lines += ""

# Qt must NOT be installed - prove it
$lines += "--- Qt presence checks (all should be 'not found') ---"
$qtCmd = Get-Command windeployqt -ErrorAction SilentlyContinue
$lines += "windeployqt on PATH : " + $(if ($qtCmd) { "FOUND " + $qtCmd.Source } else { "not found" })
$lines += "C:\Qt exists        : " + (Test-Path "C:\Qt")
$lines += "C:\Qt6 exists       : " + (Test-Path "C:\Qt6")
$pathQt = @($env:PATH -split ';' | Where-Object { $_ -match 'Qt' })
$lines += "PATH entries with Qt: " + $(if ($pathQt.Count -eq 0) { "none" } else { $pathQt -join ' | ' })
$qtReg = @()
try {
    $qtReg += Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*" -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -match 'Qt' } | ForEach-Object { $_.DisplayName }
    $qtReg += Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*" -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -match 'Qt' } | ForEach-Object { $_.DisplayName }
} catch {}
$lines += "Qt in uninstall list: " + $(if ($qtReg.Count -eq 0) { "none" } else { $qtReg -join ' | ' })
$lines += ""

# ---------- 2. package contents ----------
$lines += "--- packaged files ---"
$rootFiles = Get-ChildItem $AppDir -File | Sort-Object Name
$lines += "root file count : " + $rootFiles.Count
foreach ($f in $rootFiles) { $lines += ("  {0,-24} {1,10}" -f $f.Name, $f.Length) }
foreach ($d in Get-ChildItem $AppDir -Directory) {
    $lines += ("  [{0}] {1} files" -f $d.Name, (Get-ChildItem $d.FullName -Recurse -File).Count)
}
$lines += ""
Write-Utf8 (Join-Path $OutDir "01_machine.txt") ($lines -join "`r`n")
Write-Host "[1/6] machine environment -> 01_machine.txt"

# ---------- 3. generate a test wav (no copyrighted audio shipped) ----------
$wav = Join-Path $OutDir "audio\d_t12_test.wav"
try {
    $rate = 22050; $seconds = 60
    $fs = [System.IO.File]::Create($wav)
    $bw = New-Object System.IO.BinaryWriter($fs)
    $dataBytes = $rate * 2 * $seconds
    $bw.Write([System.Text.Encoding]::ASCII.GetBytes("RIFF"))
    $bw.Write([int](36 + $dataBytes))
    $bw.Write([System.Text.Encoding]::ASCII.GetBytes("WAVEfmt "))
    $bw.Write([int]16); $bw.Write([int16]1); $bw.Write([int16]1)
    $bw.Write([int]$rate); $bw.Write([int]($rate * 2)); $bw.Write([int16]2); $bw.Write([int16]16)
    $bw.Write([System.Text.Encoding]::ASCII.GetBytes("data"))
    $bw.Write([int]$dataBytes)
    for ($i = 0; $i -lt $rate * $seconds; $i++) {
        $bw.Write([int16](8000 * [math]::Sin(2 * [math]::PI * 440 * $i / $rate)))
    }
    $bw.Close(); $fs.Close()
    Write-Host "[2/6] test audio generated -> audio\d_t12_test.wav (60s, 440Hz)"
} catch {
    Write-Host "[2/6] test wav generation failed: $($_.Exception.Message)"
}

# ---------- 4. run the app in capture mode (startup / images / db init) ----------
$screens = Join-Path $OutDir "screens"
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $exe
$psi.Arguments = "--live --capture `"$screens`""
$psi.WorkingDirectory = $AppDir
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true
$psi.EnvironmentVariables["QT_FORCE_STDERR_LOGGING"] = "1"
$t0 = Get-Date
$p = [System.Diagnostics.Process]::Start($psi)
$stdout = $p.StandardOutput.ReadToEnd()
$stderr = $p.StandardError.ReadToEnd()
$p.WaitForExit(120000) | Out-Null
$runLog = @()
$runLog += "command : FocusGarden.exe --live --capture `"$screens`""
$runLog += "started : " + $t0.ToString("yyyy-MM-dd HH:mm:ss")
$runLog += "exited  : " + $(if ($p.HasExited) { "yes" } else { "no (killed)" })
$runLog += "exitcode: " + $(if ($p.HasExited) { $p.ExitCode } else { "n/a" })
$runLog += "note    : exitcode 0 means Live mode initialized and all pages rendered"
$runLog += ""
$runLog += "--- stdout ---"; $runLog += $stdout
$runLog += "--- stderr (Qt / FFmpeg) ---"; $runLog += $stderr
$shots = @(Get-ChildItem $screens -Filter *.png -ErrorAction SilentlyContinue)
$runLog += ""
$runLog += "screenshots: " + $shots.Count
foreach ($s in $shots) { $runLog += ("  " + $s.Name) }
Write-Utf8 (Join-Path $OutDir "02_run.txt") ($runLog -join "`r`n")
Write-Host "[3/6] Live startup + screenshots -> 02_run.txt, screens\ ($($shots.Count) png)"
if ($stderr -match "ffmpeg") { Write-Host "      FFmpeg backend detected in stderr (audio engine loaded)" }

# ---------- 5. database + settings written on this machine ----------
$data = @()
$appData = Join-Path $env:APPDATA "FocusGardenStudentTeam\FocusGarden"
$data += "application data folder: " + $appData
$data += "exists: " + (Test-Path $appData)
if (Test-Path $appData) {
    foreach ($f in Get-ChildItem $appData -File) {
        $data += ("  {0,-20} {1,10} bytes  {2}" -f $f.Name, $f.Length, $f.LastWriteTime)
    }
    $ini = Join-Path $appData "app.ini"
    if (Test-Path $ini) {
        Copy-Item $ini (Join-Path $OutDir "data\app.ini") -Force
        $data += ""
        $data += "--- app.ini ---"
        $data += (Get-Content $ini -Encoding UTF8)
    }
    $db = Join-Path $appData "focusgarden.sqlite"
    if (Test-Path $db) {
        Copy-Item $db (Join-Path $OutDir "data\focusgarden.sqlite") -Force
        $bytes = [System.IO.File]::ReadAllBytes($db)
        $n = [Math]::Min(16, $bytes.Length)
        $header = [System.Text.Encoding]::ASCII.GetString($bytes, 0, $n)
        $data += ""
        $data += "sqlite size  : " + $bytes.Length + " bytes"
        $data += "sqlite header: " + $header + "  (valid if 'SQLite format 3')"
    } else {
        $data += "focusgarden.sqlite: NOT FOUND"
    }
}
Write-Utf8 (Join-Path $OutDir "03_data.txt") ($data -join "`r`n")
Write-Host "[4/6] database + settings snapshot -> 03_data.txt, data\"

# ---------- 6. manual audio / settings / restart captures ----------
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WCap {
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
function Capture-AppWindow($path) {
    $proc = Get-Process FocusGarden -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $proc) {
        Write-Host "      no FocusGarden window found - make sure the app is running and not minimized"
        return $false
    }
    $h = $proc.MainWindowHandle
    [void][WCap]::ShowWindow($h, 9)
    [void][WCap]::SetForegroundWindow($h)
    Start-Sleep -Milliseconds 900
    $r = New-Object WCap+RECT
    [void][WCap]::GetWindowRect($h, [ref]$r)
    $w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
    if ($w -le 0 -or $hh -le 0) { return $false }
    $bmp = New-Object System.Drawing.Bitmap($w, $hh)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    $ok = [WCap]::PrintWindow($h, $hdc, 2)
    $g.ReleaseHdc($hdc); $g.Dispose()
    if (-not $ok) {
        $g2 = [System.Drawing.Graphics]::FromImage($bmp)
        $g2.CopyFromScreen($r.Left, $r.Top, 0, 0, $bmp.Size)
        $g2.Dispose()
    }
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "      saved " + (Split-Path -Leaf $path)
    return $true
}
function Start-App {
    Start-Process -FilePath $exe -ArgumentList "--live" -WorkingDirectory $AppDir | Out-Null
    Start-Sleep -Seconds 4
}

if ($SkipManual) {
    Write-Host "[5/6] manual captures skipped (-SkipManual)"
} else {
    Write-Host ""
    Write-Host "================ manual part ================"
    Write-Host "The app will start now. Please do the following in the window:"
    Write-Host "  Music page -> 'Add local music' -> paste this path:"
    Write-Host "  $wav"
    Write-Host "  then double-click the track to play it."
    Start-App
    Read-Host "Press Enter AFTER the track is playing"
    [void](Capture-AppWindow (Join-Path $OutDir "screens\04_music_playing.png"))

    Write-Host ""
    Write-Host "Now switch to Settings: change focus 25 -> 50, rest 5 -> 10, turn completion sound OFF."
    Read-Host "Press Enter when done"
    [void](Capture-AppWindow (Join-Path $OutDir "screens\05_settings_changed.png"))

    Write-Host ""
    Write-Host "Close the app window completely, then the script will start it again."
    Read-Host "Press Enter after the app is closed"
    Start-Sleep -Seconds 2
    Start-App
    Write-Host "Reopen Settings page in the restarted app."
    Read-Host "Press Enter when the Settings page is visible"
    [void](Capture-AppWindow (Join-Path $OutDir "screens\06_settings_after_restart.png"))

    Write-Host ""
    Write-Host "Go back to Music and play the track again (proves audio + playlist restore)."
    Read-Host "Press Enter while it is playing"
    [void](Capture-AppWindow (Join-Path $OutDir "screens\07_audio_after_restart.png"))
    Write-Host "[5/6] manual captures done"
}

# ---------- 7. pack ----------
$zip = "$OutDir.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zip -Force
Write-Host "[6/6] packed -> $zip"
Write-Host ""
Write-Host "Send back BOTH: the folder $OutDir (or the zip)."
Write-Host "Do not edit anything inside; screenshots and logs are the evidence."
Start-Process explorer.exe $OutDir
if (-not $NoPause) { Read-Host "All done. Press Enter to close this window" }
