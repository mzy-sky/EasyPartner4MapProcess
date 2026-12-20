# gui_test_zoompan.ps1 - canvas zoom / pan / reset-view test (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Zp {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageStr(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    public struct RECT { public int L, T, R, B; }
}
"@
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Zp]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Zp]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Zp+EnumProc]{ param($h, $l)
            if ([Zp]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Zp]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Zp]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Zp+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Zp]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Snap([IntPtr]$canvas) {
    $r = New-Object Zp+RECT
    [Zp]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [Zp]::PrintWindow($canvas, $hdc, 1) | Out-Null
    $g.ReleaseHdc($hdc); $g.Dispose()
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle(0,0,$cw,$ch)),
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object byte[] ($data.Stride * $ch)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $bmp.UnlockBits($data); $bmp.Dispose()
    $dark = 0; $sumX = 0; $sumY = 0; $minX = 999999; $maxX = -1
    $y0 = 80; $y1 = $ch - 60   # 只统计中部区域(排除顶部标题/图例与底部提示)
    if ($y1 -le $y0) { $y0 = 0; $y1 = $ch }
    for ($y = $y0; $y -lt $y1; $y++) {
        for ($x = 0; $x -lt $cw; $x++) {
            if ($bytes[$y * $data.Stride + $x * 4] -lt 150) {
                $dark++
                $sumX += $x; $sumY += $y
                if ($x -lt $minX) { $minX = $x }
                if ($x -gt $maxX) { $maxX = $x }
            }
        }
    }
    if ($dark -eq 0) { return @{ dark = 0; comY = 0.0; minX = 0; maxX = 0 } }
    return @{ dark = $dark; comY = $sumY / $dark; minX = $minX; maxX = $maxX }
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
    [Zp]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = Find-Window 'TraverseInputForm' $p.Id
    $kids = Get-Children $form
    [Zp]::SendMessageStr(($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    [Zp]::SendMessage(($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    $canvas = (Get-Children $main | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 400
    $b0 = Snap $canvas
    Write-Output ("[1] base: dark={0} comY={1:N1} extent={2}-{3}" -f $b0.dark, $b0.comY, $b0.minX, $b0.maxX)
    # 滚轮放大(光标位于画布中心)
    $r = New-Object Zp+RECT
    [Zp]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cx = [int](($r.R - $r.L) / 2); $cy = [int](($r.B - $r.T) / 2)
    $lpc = [IntPtr](($cy -shl 16) -bor ($cx -band 0xFFFF))
    $wp = [IntPtr]((-120 -shl 16) -bor 0)
    for ($i = 0; $i -lt 4; $i++) {
        [Zp]::PostMessage($canvas, 0x020A, $wp, $lpc) | Out-Null   # WM_MOUSEWHEEL -120 x4 (缩小)
        Start-Sleep -Milliseconds 120
    }
    Start-Sleep -Milliseconds 400
    $b1 = Snap $canvas
    $e0 = $b0.maxX - $b0.minX
    $e1 = $b1.maxX - $b1.minX
    Write-Output ("[2] after wheel-zoom-out: extent={0}-{1} (base {2})" -f $b1.minX, $b1.maxX, $e0)
    if ($e1 -gt $e0 * 0.85) { throw "zoom-out did not shrink the traverse (extent $e0 -> $e1)" }
    # 中键拖动平移(向右下平移 60,40)
    $x1 = $cx; $y1 = $cy; $x2 = $cx + 60; $y2 = $cy + 40
    $lp1 = [IntPtr](($y1 -shl 16) -bor ($x1 -band 0xFFFF))
    $lp2 = [IntPtr](($y2 -shl 16) -bor ($x2 -band 0xFFFF))
    [Zp]::PostMessage($canvas, 0x0207, [IntPtr]0x10, $lp1) | Out-Null   # WM_MBUTTONDOWN
    [Zp]::PostMessage($canvas, 0x0200, [IntPtr]0x10, $lp2) | Out-Null   # WM_MOUSEMOVE
    [Zp]::PostMessage($canvas, 0x0208, [IntPtr]0, [IntPtr]::Zero) | Out-Null   # WM_MBUTTONUP
    Start-Sleep -Milliseconds 400
    $b2 = Snap $canvas
    Write-Output ("[3] after pan: comY={0:N1} (before {1:N1})" -f $b2.comY, $b1.comY)
    if ([math]::Abs($b2.comY - $b1.comY) -lt 25) { throw "pan did not move the traverse (comY $($b1.comY) -> $($b2.comY))" }
    # 双击空白处复位视图
    $lp3 = [IntPtr]((10 -shl 16) -bor (10 -band 0xFFFF))
    [Zp]::PostMessage($canvas, 0x0203, [IntPtr]1, $lp3) | Out-Null   # WM_LBUTTONDBLCLK
    Start-Sleep -Milliseconds 600
    # 复位后把逻辑光标移回空白处, 确定性地清除可能残留的悬停气泡(消除高负载下的重绘竞态)
    [Zp]::PostMessage($canvas, 0x0200, [IntPtr]0, $lp3) | Out-Null   # WM_MOUSEMOVE (10,10)
    Start-Sleep -Milliseconds 400
    $b3 = Snap $canvas
    $ok = ([math]::Abs($b3.dark - $b0.dark) -le 80) -and ([math]::Abs($b3.comY - $b0.comY) -le 6)
    if (-not $ok) {
        # 允许一次重绘竞态: 等待后重取再判定
        Start-Sleep -Milliseconds 800
        $b3 = Snap $canvas
        $ok = ([math]::Abs($b3.dark - $b0.dark) -le 80) -and ([math]::Abs($b3.comY - $b0.comY) -le 6)
    }
    Write-Output ("[4] after reset: dark={0} comY={1:N1} extent={2}-{3}" -f $b3.dark, $b3.comY, $b3.minX, $b3.maxX)
    if (-not $ok) {
        throw "reset view did not restore (base dark=$($b0.dark) comY=$($b0.comY); now dark=$($b3.dark) comY=$($b3.comY))"
    }
    Write-Output ""
    Write-Output "===== ZOOM / PAN / RESET TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
