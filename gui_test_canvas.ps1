# =====================================================================
# gui_test_canvas.ps1 - canvas hit-test smoke test (ASCII only)
# Creates a 6-point traverse, then sends REAL WM_LBUTTONDOWN messages to
# the StationDiagram canvas at the first point position and at the first
# segment midpoint, verifying the point dialog / segment dialog open.
# =====================================================================
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found, run build.bat first' }
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"                      # OK
$CANCEL_TXT = "$([char]0x53D6)$([char]0x6D88)"                  # cancel

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Ui3 {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageStr(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    public struct RECT { public int L, T, R, B; }
}
"@
# 与程序保持一致(程序为 DPI 感知), 使 GetWindowRect 返回物理像素
[Ui3]::SetProcessDPIAware() | Out-Null
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Ui3]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Ui3]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Ui3+EnumProc]{ param($h, $l)
            if ([Ui3]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Ui3]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Ui3]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for window class [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Ui3+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Ui3]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click-Button($h) { [Ui3]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Set-Edit($h, [string]$v) { [Ui3]::SendMessageStr($h, 0x000C, [IntPtr]::Zero, $v) | Out-Null }

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 1
try {
    $main = $p.MainWindowHandle
    # 新建 6 点导线
    [Ui3]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = Find-Window 'TraverseInputForm' $p.Id
    $kids = Get-Children $form
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    Set-Edit $edits[0].h "6"
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 400

    # 找到测站图控件及其客户区
    $canvas = (Get-Children $main | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    $r = New-Object Ui3+RECT
    [Ui3]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    Write-Output "[1] canvas size: ${cw}x${ch}"

    # 初始直线布局(物理像素): 点i 位于 (70 + i*step, 40 + availH/2)
    $availW = [Math]::Max(20, $cw - 140); $availH = [Math]::Max(20, $ch - 70)
    $step = $availW / 5.0
    $p0x = [int](70); $p0y = [int](40 + $availH / 2.0)
    $segMidX = [int](70 + $step / 2.0); $segMidY = $p0y
    Write-Output ("[2] point0=({0},{1}) segMid=({2},{3})" -f $p0x, $p0y, $segMidX, $segMidY)

    # 点击第 1 个导线点 -> 应弹出点属性对话框
    # (用 PostMessage: 不做跨进程坐标转换, lParam 为画布物理客户区坐标)
    [Ui3]::PostMessage($canvas, 0x0201, [IntPtr]0, [IntPtr](($p0y -shl 16) -bor ($p0x -band 0xFFFF))) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    Write-Output "[3] point hit-test OK: point dialog opened"
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    Click-Button $cancel.h
    Start-Sleep -Milliseconds 300

    # 点击第 1 段中点 -> 应弹出测站ABBA观测对话框
    [Ui3]::PostMessage($canvas, 0x0201, [IntPtr]0, [IntPtr](($segMidY -shl 16) -bor ($segMidX -band 0xFFFF))) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    Write-Output "[4] segment hit-test OK: ABBA station dialog opened"
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    Click-Button $cancel.h
    Start-Sleep -Milliseconds 300

    Write-Output ""
    Write-Output "===== CANVAS HIT-TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
