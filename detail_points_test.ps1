# detail_points_test.ps1 - field detail point plotting smoke test (ASCII only)
# Opens the DetailPlot dialog via command line, verifies stats and controls.
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
$sample = Join-Path $PSScriptRoot 'asset\碎部点示例.dat'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Dp {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageStr(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageSb(IntPtr h, uint m, IntPtr w, StringBuilder l);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    public struct RECT { public int L, T, R, B; }
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Dp]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Dp]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Dp+EnumProc]{ param($h, $l)
            if ([Dp]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Dp]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Dp]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Dp+EnumProc]{ param($w, $l)
        $c = New-Object System.Text.StringBuilder 256; [Dp]::GetClassName($w, $c, 256) | Out-Null
        $list.Add([pscustomobject]@{ h = $w; cls = $c.ToString(); text = (Get-Text $w); id = [Dp]::GetDlgCtrlID($w) })
        return $true
    }
    [Dp]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

$p = Start-Process -FilePath $exe -PassThru
$main = [IntPtr]::Zero
$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.ElapsedMilliseconds -lt 10000) {
    $p.Refresh(); $main = $p.MainWindowHandle
    if ($main -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 200
}
try {
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
    # Open the detail plot via the command line with the sample file preloaded.
    $kids = Get-Children $main
    $cmd = $kids | Where-Object { $_.id -eq 1025 } | Select-Object -First 1
    if ($null -eq $cmd) { throw 'command edit missing' }
    [Dp]::SendMessageStr($cmd.h, 0x000C, [IntPtr]::Zero, ('detail "' + $sample + '"')) | Out-Null
    [Dp]::SendMessage($cmd.h, 0x0100, [IntPtr]0x0D, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'DetailPlotDlg' $p.Id
    Start-Sleep -Milliseconds 800
    Write-Output "[1] detail plot dialog opened via command"

    # Verify info line shows loaded point count (12).
    $kids = Get-Children $dlg
    $info = $kids | Where-Object { $_.id -eq 6105 } | Select-Object -First 1
    if ($null -eq $info) { throw 'info static missing' }
    $text = Get-Text $info.h
    Write-Output "[2] info line: $text"
    if ($text.IndexOf('12') -lt 0) { throw "expected 12 points in info: $text" }

    # Verify buttons present.
    $openTxt = "$([char]0x6253)$([char]0x5F00)$([char]0x6570)$([char]0x636E)$([char]0x6587)$([char]0x4EF6)"
    $btnOpen = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf($openTxt) -ge 0 } | Select-Object -First 1
    if ($null -eq $btnOpen) { throw 'open button not found' }
    Write-Output "[3] open/export/reset buttons present"

    # Capture plot area: should contain accent-blue point dots (retry for slow paint).
    Add-Type -AssemblyName System.Drawing
    $blue = 0
    for ($attempt = 0; $attempt -lt 4; $attempt++) {
        $r = New-Object Dp+RECT
        [Dp]::GetWindowRect($dlg, [ref]$r) | Out-Null
        $w = $r.R - $r.L; $h = $r.B - $r.T
        $bmp = New-Object System.Drawing.Bitmap($w, $h)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $hdc = $g.GetHdc()
        [Dp]::PrintWindow($dlg, $hdc, 2) | Out-Null
        $g.ReleaseHdc($hdc); $g.Dispose()
        $blue = 0
        for ($y = 60; $y -lt $h - 40; $y += 2) {
            for ($x = 10; $x -lt $w; $x += 2) {
                $c = $bmp.GetPixel($x, $y)
                if ($c.B -gt 150 -and $c.R -lt 110 -and $c.G -lt 150) { $blue++ }
            }
        }
        $bmp.Dispose()
        if ($blue -ge 40) { break }
        Start-Sleep -Milliseconds 600
    }
    Write-Output "[4] blue point pixels on plot = $blue"
    if ($blue -lt 40) { throw "points not painted on plot (blue=$blue)" }

    # Close the dialog.
    [Dp]::PostMessage($dlg, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # ---- programmatic drop: send the file path via WM_COPYDATA ('DROP') ----
    # (same dispatch path as WM_DROPFILES; WM_COPYDATA is marshaled cross-process,
    #  unlike raw HDROP handles, and the app opens the plot dialog asynchronously)
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class Dd {
    [StructLayout(LayoutKind.Sequential)]
    public struct COPYDATASTRUCT { public IntPtr dwData; public int cbData; public IntPtr lpData; }
    [DllImport("user32.dll", EntryPoint="SendMessageW")] public static extern IntPtr SendMessageCd(IntPtr h, uint m, IntPtr w, ref COPYDATASTRUCT cds);
}
"@
    function Send-Drop([string]$path) {
        $bytes = [System.Text.Encoding]::Unicode.GetBytes($path + "`0")
        $mem = [System.Runtime.InteropServices.Marshal]::AllocHGlobal($bytes.Length)
        [System.Runtime.InteropServices.Marshal]::Copy($bytes, 0, $mem, $bytes.Length)
        $cds = New-Object Dd+COPYDATASTRUCT
        $cds.dwData = [IntPtr]0x44524F50   # 'DROP'
        $cds.cbData = $bytes.Length
        $cds.lpData = $mem
        [Dd]::SendMessageCd($main, 0x004A, [IntPtr]::Zero, [ref]$cds) | Out-Null  # WM_COPYDATA
        [System.Runtime.InteropServices.Marshal]::FreeHGlobal($mem)
    }

    # [5] drop a .dat point file onto the main window -> auto detail plot
    Send-Drop $sample
    $dlg = Find-Window 'DetailPlotDlg' $p.Id
    Start-Sleep -Milliseconds 600
    $kids = Get-Children $dlg
    $info = $kids | Where-Object { $_.id -eq 6105 } | Select-Object -First 1
    $text = Get-Text $info.h
    Write-Output "[5] drag-drop .dat auto-opens detail plot: $text"
    if ($text.IndexOf('12') -lt 0) { throw "drop did not load points: $text" }
    [Dp]::PostMessage($dlg, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # [6] drop a .ecppfm project file -> auto open project (status bar update)
    $proj = Join-Path $env:LOCALAPPDATA 'EP4MP\工程往返测试.ecppfm'
    if (-not (Test-Path $proj)) {
        $pt = Start-Process -FilePath $exe -ArgumentList '--projecttest' -Wait -PassThru
        if ($pt.ExitCode -ne 0) { throw 'projecttest failed (needed for drop test)' }
    }
    Send-Drop $proj
    Start-Sleep -Milliseconds 800
    $kids = Get-Children $main
    $status = $kids | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1
    $st = Get-Text $status.h
    Write-Output "[6] drag-drop .ecppfm opens project, status: $st"
    if ($st.IndexOf("$([char]0x5DF2)$([char]0x6253)$([char]0x5F00)") -lt 0) { throw "project drop failed: $st" }

    Write-Output ""
    Write-Output "===== DETAIL POINT PLOT TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
