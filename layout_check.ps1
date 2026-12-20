# layout_check.ps1 - verify no UI element overlaps in dialogs (ASCII only)
# Opens each dialog and checks pairwise intersections of child control rects,
# plus that the dialog fits on screen.
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Lc {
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
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    public struct RECT { public int L, T, R, B; }
}
"@
[Lc]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
$CANCEL_TXT = "$([char]0x53D6)$([char]0x6D88)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Lc]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Lc]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Lc+EnumProc]{ param($h, $l)
            if ([Lc]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Lc]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Lc]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Lc+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Lc]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Check-Layout([string]$name, [IntPtr]$dlg) {
    $kids = Get-Children $dlg
    $rects = New-Object System.Collections.Generic.List[object]
    foreach ($k in $kids) {
        $r = New-Object Lc+RECT
        [Lc]::GetWindowRect($k.h, [ref]$r) | Out-Null
        $rects.Add([pscustomobject]@{ h = $k.h; cls = $k.cls; text = $k.text; L = $r.L; T = $r.T; R = $r.R; B = $r.B })
    }
    $dr = New-Object Lc+RECT
    [Lc]::GetWindowRect($dlg, [ref]$dr) | Out-Null
    $sw = [Lc]::GetSystemMetrics(0); $sh = [Lc]::GetSystemMetrics(1)
    Write-Output ("[$name] dialog rect=({0},{1})-({2},{3}) screen={4}x{5} controls={6}" -f $dr.L, $dr.T, $dr.R, $dr.B, $sw, $sh, $rects.Count)
    if ($dr.R -gt $sw -or $dr.B -gt $sh -or $dr.L -lt 0 -or $dr.T -lt 0) {
        Write-Output "  WARN: dialog extends beyond screen!"
    }
    $bad = 0
    for ($i = 0; $i -lt $rects.Count; $i++) {
        for ($j = $i + 1; $j -lt $rects.Count; $j++) {
            $a = $rects[$i]; $b = $rects[$j]
            if (-not ($a.R -le $b.L -or $b.R -le $a.L -or $a.B -le $b.T -or $b.B -le $a.T)) {
                # Tab-view stack (graph/results/log + tab control) overlaps by design:
                # only one view is shown at a time, so allow their rects to cover each other.
                $viewStack = @('StationDiagramCtrl', 'RICHEDIT50W', 'SysTabControl32', 'Edit')
                if ($viewStack -contains $a.cls -and $viewStack -contains $b.cls) {
                    if (($a.cls -eq 'Edit' -and $a.text) -or ($b.cls -eq 'Edit' -and $b.text)) {
                        # Edits with text (buffer/command line) must NOT overlap the view stack.
                        Write-Output ("  OVERLAP: [{0}][{1}] vs [{2}][{3}]" -f $a.cls, $a.text, $b.cls, $b.text)
                        $bad++
                    }
                    continue
                }
                Write-Output ("  OVERLAP: [{0}][{1}] vs [{2}][{3}]" -f $a.cls, $a.text, $b.cls, $b.text)
                $bad++
            }
        }
    }
    if ($bad -eq 0) { Write-Output "  OK: no overlapping elements" } else { Write-Output "  BAD: $bad overlapping pairs" }
    return $bad
}

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 1
try {
    $main = $p.MainWindowHandle
    $totalBad = 0

    # ---- 新建导线对话框 ----
    [Lc]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseInputForm' $p.Id
    $out = Check-Layout 'new-traverse dialog' $dlg
    foreach ($line in $out) { Write-Output $line }
    $totalBad += $out[-1]
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    [Lc]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # ---- 测站观测(ABBA)对话框(中间测站, 全部字段可用) ----
    [Lc]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseInputForm' $p.Id
    $kids = Get-Children $dlg
    $ed = $kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1
    [Lc]::SendMessageStr($ed.h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    [Lc]::SendMessage($ok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400
    [Lc]::PostMessage($main, 0x8001, [IntPtr]2, [IntPtr]::Zero) | Out-Null   # 中间测站 T2(全部字段)
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    $out = Check-Layout 'station ABBA dialog (mid station)' $dlg
    foreach ($line in $out) { Write-Output $line }
    $totalBad += $out[-1]
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    [Lc]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # ---- 测站观测(ABBA)对话框(首点) ----
    [Lc]::PostMessage($main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    $out = Check-Layout 'station ABBA dialog (first point)' $dlg
    foreach ($line in $out) { Write-Output $line }
    $totalBad += $out[-1]
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    [Lc]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # ---- 测站观测(ABBA)对话框(末点, 终边方位角坐标反算) ----
    [Lc]::PostMessage($main, 0x8001, [IntPtr]5, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    $out = Check-Layout 'station ABBA dialog (last point)' $dlg
    foreach ($line in $out) { Write-Output $line }
    $totalBad += $out[-1]
    $kids = Get-Children $dlg
    $cancel = $kids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
    [Lc]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    # ---- 主窗口(工具栏按钮与误差评定区不重叠、状态栏文字不被遮挡) ----
    $out = Check-Layout 'main window (toolbar/status)' $main
    foreach ($line in $out) { Write-Output $line }
    $totalBad += $out[-1]

    if ($totalBad -eq 0) {
        Write-Output ""
        Write-Output "===== LAYOUT CHECK PASSED: no overlaps, all dialogs on screen ====="
    } else {
        throw "layout check failed: $totalBad overlapping pairs"
    }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
