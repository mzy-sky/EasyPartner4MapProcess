# =====================================================================
# gui_test.ps1 - GUI smoke test script (ASCII only for PS 5.1 compat)
# Steps: new traverse(6 pts) -> set first point A (known + start az) ->
#        enter segment 0 observations -> verify status bar texts.
# Usage: powershell -ExecutionPolicy Bypass -File gui_test.ps1
# =====================================================================
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found, run build.bat first' }

# Chinese strings via char codes: OK=que-ding, Known=yi-zhi-dian
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"                      # que ding
$KNOWN_TXT = "$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)"    # yi zhi dian

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public class Ui {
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
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageSb(IntPtr h, uint m, IntPtr w, System.Text.StringBuilder l);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@

function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Ui]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
# Cross-process EDIT text read: GetWindowText only returns the stale caption
# cache for windows in another process; WM_GETTEXT (marshaled by the system)
# is required to read the live text.
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 512; [Ui]::SendMessageSb($h, 0x000D, [IntPtr]512, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Ui]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }

# Find top-level window by class name + process id (polling)
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Ui+EnumProc]{ param($h, $l)
            if ([Ui]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Ui]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Ui]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for window class [$cls]"
}

# Enumerate child controls
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Ui+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w); id = [Ui]::GetDlgCtrlID($w) }); return $true }
    [Ui]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

# Poll until the dialog has created at least $minEdits edit controls
function Wait-Children($h, [int]$minEdits, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $kids = Get-Children $h
        $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
        if ($edits.Count -ge $minEdits) { return $kids }
        Start-Sleep -Milliseconds 100
    }
    return (Get-Children $h)
}

function Click-Button($h) { [Ui]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }  # BM_CLICK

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
try {
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
    Write-Output "[1/4] main window created (hwnd $main)"

    # ---- new traverse (must use PostMessage to avoid blocking on modal loop) ----
    [Ui]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null   # WM_COMMAND new
    $form = $null
    for ($try = 0; $try -lt 4 -and $null -eq $form; $try++) {
        try { $form = Find-Window 'TraverseInputForm' $p.Id 3000 }
        catch { Start-Sleep -Milliseconds 500; [Ui]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null }
    }
    if ($null -eq $form) { throw 'new traverse dialog did not appear' }
    $kids = Get-Children $form
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 1) { throw 'new traverse dialog has no edit' }
    [Ui]::SendMessageStr($edits[0].h, 0x000C, [IntPtr]::Zero, "6") | Out-Null  # WM_SETTEXT
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 500
    $st = Get-Text (Get-Children $main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    if ($st -notmatch '6') { throw "status after new traverse unexpected: $st" }
    Write-Output "[2/4] new traverse (6 pts) OK: $st"

    # ---- configure first point A ----
    [Ui]::PostMessage($main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null   # SDM_POINT_CLICK idx 0
    $ptdlg = Find-Window 'TraversePointDlg' $p.Id
    $kids = Wait-Children $ptdlg 22
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 22) { throw "point dialog edit count wrong: $($edits.Count)" }
    [Ui]::SendMessageStr($edits[0].h, 0x000C, [IntPtr]::Zero, "A") | Out-Null        # name
    $radio = $kids | Where-Object { $_.text -eq $KNOWN_TXT } | Select-Object -First 1
    Click-Button $radio.h
    [Ui]::SendMessageStr($edits[1].h, 0x000C, [IntPtr]::Zero, "2507.687") | Out-Null  # X
    [Ui]::SendMessageStr($edits[2].h, 0x000C, [IntPtr]::Zero, "1215.630") | Out-Null  # Y
    [Ui]::SendMessageStr($edits[3].h, 0x000C, [IntPtr]::Zero, "50.000") | Out-Null    # H
    # X/Y swap test: click swap, X/Y contents exchange; click again to restore.
    # Match by control ID (5201 = X/Y swap) to avoid cross-process caption
    # cache races right after control creation.
    $kids = Get-Children $ptdlg
    $swap = $kids | Where-Object { $_.cls -eq 'Button' -and $_.id -eq 5201 } | Select-Object -First 1
    if ($null -eq $swap) { throw "swap button not found" }
    Click-Button $swap.h
    Start-Sleep -Milliseconds 200
    if ((Get-EditText $edits[1].h) -ne '1215.630' -or (Get-EditText $edits[2].h) -ne '2507.687') {
        throw "swap failed: X=$(Get-EditText $edits[1].h) Y=$(Get-EditText $edits[2].h)"
    }
    Click-Button $swap.h
    Start-Sleep -Milliseconds 200
    if ((Get-EditText $edits[1].h) -ne '2507.687') { throw "swap restore failed" }
    Write-Output "    X/Y swap button verified"
    # 起始方位角(度/分/秒三栏)
    [Ui]::SendMessageStr($edits[4].h, 0x000C, [IntPtr]::Zero, "237") | Out-Null
    [Ui]::SendMessageStr($edits[5].h, 0x000C, [IntPtr]::Zero, "59") | Out-Null
    [Ui]::SendMessageStr($edits[6].h, 0x000C, [IntPtr]::Zero, "30") | Out-Null
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 500
    $st = Get-Text (Get-Children $main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    if ($st -notmatch 'A') { throw "status after point setup unexpected: $st" }
    Write-Output "[3/4] point A (known + start azimuth) OK: $st"

    # ---- enter segment 0 observations (segment click opens the ABBA station dialog) ----
    [Ui]::PostMessage($main, 0x8002, [IntPtr]0, [IntPtr]::Zero) | Out-Null   # SDM_SEG_CLICK idx 0
    $form = Find-Window 'TraversePointDlg' $p.Id
    $kids = Wait-Children $form 37
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 37) { throw "station dialog edit count wrong: $($edits.Count)" }
    # 先勾选数据组: ②前视盘左 / HD / VD
    $chkForeL = "$([char]0x2461)$([char]0x524D)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
    $chk = $kids | Where-Object { $_.text -eq $chkForeL } | Select-Object -First 1
    Click-Button $chk.h
    $chk = $kids | Where-Object { $_.text -eq 'HD(m)' } | Select-Object -First 1
    Click-Button $chk.h
    $chk = $kids | Where-Object { $_.text -eq 'VD(m)' } | Select-Object -First 1
    Click-Button $chk.h
    # ②前视盘左 HR(度/分/秒三栏; 首点对话框多两个反算编辑框, 索引后移 2 → 15/16/17)
    [Ui]::SendMessageStr($edits[15].h, 0x000C, [IntPtr]::Zero, "237") | Out-Null
    [Ui]::SendMessageStr($edits[16].h, 0x000C, [IntPtr]::Zero, "59") | Out-Null
    [Ui]::SendMessageStr($edits[17].h, 0x000C, [IntPtr]::Zero, "30") | Out-Null
    [Ui]::SendMessageStr($edits[34].h, 0x000C, [IntPtr]::Zero, "225.853") | Out-Null   # HD
    [Ui]::SendMessageStr($edits[35].h, 0x000C, [IntPtr]::Zero, "-3.215") | Out-Null    # VD
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 500
    $st = Get-Text (Get-Children $main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    if ($st -notmatch "$([char]0x524D)$([char]0x89C6)") { throw "status after segment entry unexpected: $st" }
    Write-Output "[4/4] segment 0 observations OK: $st"

    Write-Output ""
    Write-Output "===== ALL GUI SMOKE TESTS PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
