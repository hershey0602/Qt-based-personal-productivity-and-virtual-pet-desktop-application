# Re-capture ONLY the FocusGarden window into a PNG.
# Use it while the app is open, e.g.:
#   powershell -ExecutionPolicy Bypass -File D_T12_capture.ps1 -Path .\04_music_playing.png
# It does not touch the rest of the evidence folder.

param(
    [string]$Path = ".\00_capture.png",
    [string]$ProcessName = "FocusGarden",
    [switch]$NoPause
)

$ErrorActionPreference = "Stop"

trap {
    Write-Host ""
    Write-Host "[ERROR] " + $_.Exception.Message
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WCap2 {
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@

$procs = @(Get-Process $ProcessName -ErrorAction SilentlyContinue)
if ($procs.Count -eq 0) {
    Write-Host "[FAIL] process '$ProcessName' is not running. Start FocusGarden.exe first."
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}
$proc = $procs | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $proc) {
    Write-Host "[FAIL] the app is running but has no visible main window (minimized?). Restore it and retry."
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}

$h = $proc.MainWindowHandle
Write-Host ("window title : " + $proc.MainWindowTitle)
[void][WCap2]::ShowWindow($h, 9)
[void][WCap2]::SetForegroundWindow($h)
Start-Sleep -Milliseconds 900

$r = New-Object WCap2+RECT
[void][WCap2]::GetWindowRect($h, [ref]$r)
$w = $r.Right - $r.Left
$hh = $r.Bottom - $r.Top
if ($w -le 0 -or $hh -le 0) {
    Write-Host "[FAIL] window size is 0, restore the window and retry."
    if (-not $NoPause) { Read-Host "Press Enter to close" }
    exit 1
}

$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
$ok = [WCap2]::PrintWindow($h, $hdc, 2)
$g.ReleaseHdc($hdc); $g.Dispose()
if (-not $ok) {
    $g2 = [System.Drawing.Graphics]::FromImage($bmp)
    $g2.CopyFromScreen($r.Left, $r.Top, 0, 0, $bmp.Size)
    $g2.Dispose()
}
if ([System.IO.Path]::IsPathRooted($Path)) {
    $full = [System.IO.Path]::GetFullPath($Path)
} else {
    $full = [System.IO.Path]::GetFullPath((Join-Path (Get-Location).Path $Path))
}
$dir = Split-Path -Parent $full
if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
$bmp.Save($full, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()

$size = (Get-Item $full).Length
Write-Host ("saved        : " + $full)
Write-Host ("resolution   : " + $w + "x" + $hh + ", " + $size + " bytes")
if ($size -lt 20000) {
    Write-Host "[WARN] file looks too small - the window may be blank. Bring the app to front and retry."
}
if (-not $NoPause) { Read-Host "Press Enter to close" }
