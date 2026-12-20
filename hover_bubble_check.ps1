# hover_bubble_check.ps1 - verify hover bubble appears on mouse-over (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Hv {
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
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
    public struct POINT { public int X, Y; }
    public struct RECT { public int L, T, R, B; }
}
"@
[Hv]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Hv]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Hv]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Hv+EnumProc]{ param($h, $l)
            if ([Hv]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Hv]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Hv]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Hv+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Hv]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Count-Dark([IntPtr]$canvas) {
    $r = New-Object Hv+RECT
    [Hv]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    # 使用 PrintWindow 离屏渲染(不受窗口遮挡/前台状态影响)
    [Hv]::PrintWindow($canvas, $hdc, 1) | Out-Null   # PW_CLIENTONLY
    $g.ReleaseHdc($hdc)
    $g.Dispose()
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle(0,0,$cw,$ch)),
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object byte[] ($data.Stride * $ch)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $bmp.UnlockBits($data)
    $bmp.Dispose()
    $dark = 0
    for ($y = 0; $y -lt $ch; $y++) {
        for ($x = 0; $x -lt $cw; $x++) {
            if ($bytes[$y * $data.Stride + $x * 4] -lt 150) { $dark++ }
        }
    }
    return $dark
}

$env:EP4MP_HOVER_TEST = '1'   # 悬停测试模式: 悬停只由消息驱动, 不依赖物理光标
$p = Start-Process -FilePath $exe -PassThru
# 等待主窗口出现(新构建的 exe 首次启动可能被杀毒软件扫描而变慢)
$main = [IntPtr]::Zero
$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.ElapsedMilliseconds -lt 10000) {
    $p.Refresh()
    if ($p.HasExited) { throw "app exited early" }
    $main = $p.MainWindowHandle
    if ($main -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 200
}
if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
try {
    # 新建 6 点(新构建的 exe 首次启动可能被杀毒软件扫描, 对话框出现较慢, 重试几次)
    $form = [IntPtr]::Zero
    for ($try = 0; $try -lt 4 -and $form -eq [IntPtr]::Zero; $try++) {
        [Hv]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
        $sw2 = [System.Diagnostics.Stopwatch]::StartNew()
        while ($sw2.ElapsedMilliseconds -lt 5000) {
            $script:hit2 = [IntPtr]::Zero
            $cb2 = [Hv+EnumProc]{ param($h, $l)
                if ([Hv]::IsWindowVisible($h)) {
                    [uint32]$wpid2 = 0; [Hv]::GetWindowThreadProcessId($h, [ref]$wpid2) | Out-Null
                    if ($wpid2 -eq $p.Id -and (Get-Class $h) -eq 'TraverseInputForm') { $script:hit2 = $h; return $false }
                }
                return $true
            }
            [Hv]::EnumWindows($cb2, [IntPtr]::Zero) | Out-Null
            if ($script:hit2 -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 200
        }
        $form = $script:hit2
    }
    if ($form -eq [IntPtr]::Zero) { throw 'new-traverse dialog did not appear' }
    $kids = Get-Children $form
    [Hv]::SendMessageStr(($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    [Hv]::SendMessage(($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500

    $canvas = (Get-Children $main | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    # 环境加固: 把主窗口移到已知屏幕位置并置顶, 保证真实光标能落到画布上
    # (TrackMouseEvent 依赖真实光标位置, 光标不在窗口上会立即补发 WM_MOUSELEAVE)
    [Hv]::SetWindowPos($main, [IntPtr](-1), 120, 80, 1600, 900, 0x0004) | Out-Null   # SWP_NOZORDER
    Start-Sleep -Milliseconds 500
    $r = New-Object Hv+RECT
    [Hv]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $availH = [Math]::Max(20, $ch - 70)
    $p0x = 70; $p0y = [int](40 + $availH / 2.0)
    $lp = [IntPtr](($p0y -shl 16) -bor ($p0x -band 0xFFFF))

    # 激活主窗口并等待画面合成(避免冷启动时序导致的误判)
    [Hv]::SetForegroundWindow($main) | Out-Null
    Start-Sleep -Milliseconds 800
    $base = Count-Dark $canvas
    if ($base -gt 30000) {
        # 画面可能未合成完成, 等待后重试一次
        Start-Sleep -Milliseconds 1200
        $base = Count-Dark $canvas
    }
    Start-Sleep -Milliseconds 200
    # Test mode EP4MP_HOVER_TEST=1: the app skips TrackMouseEvent, so hover is
    # driven purely by WM_MOUSEMOVE / WM_MOUSELEAVE messages (no physical
    # cursor dependency; immune to desktop drift).
    $hoverPoint = $base
    for ($attempt = 0; $attempt -lt 3; $attempt++) {
        [Hv]::PostMessage($canvas, 0x0200, [IntPtr]0, $lp) | Out-Null   # WM_MOUSEMOVE
        Start-Sleep -Milliseconds 400
        $hoverPoint = Count-Dark $canvas
        if (($hoverPoint - $base) -gt 100) { break }
    }
    # Hover segment 0 midpoint.
    $midX = [int](70 + ($cw - 140) / 10.0)
    $lp2 = [IntPtr](($p0y -shl 16) -bor ($midX -band 0xFFFF))
    $hoverSeg = $base
    for ($attempt = 0; $attempt -lt 3; $attempt++) {
        [Hv]::PostMessage($canvas, 0x0200, [IntPtr]0, $lp2) | Out-Null
        Start-Sleep -Milliseconds 400
        $hoverSeg = Count-Dark $canvas
        if (($hoverSeg - $base) -gt 100) { break }
    }
    # Mouse leave.
    [Hv]::PostMessage($canvas, 0x02A3, [IntPtr]0, [IntPtr]::Zero) | Out-Null   # WM_MOUSELEAVE
    Start-Sleep -Milliseconds 500
    $afterLeave = Count-Dark $canvas

    Write-Output ("dark pixels: base={0} hoverPoint={1} hoverSeg={2} afterLeave={3}" -f $base, $hoverPoint, $hoverSeg, $afterLeave)
    if (($hoverPoint - $base) -gt 100 -and ($hoverSeg - $base) -gt 100 -and ($afterLeave - $base) -lt 50) {
        Write-Output "===== HOVER BUBBLE TEST PASSED ====="
    } else {
        throw "hover bubble behavior unexpected"
    }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
