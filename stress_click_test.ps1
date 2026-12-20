# =====================================================================
# stress_click_test.ps1 - rapid-click stress test (ASCII only)
# Sends bursts of rapid canvas clicks / button clicks, then probes the
# main thread's message pump with SendMessageTimeout(WM_NULL).
# =====================================================================
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class St {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageStr(IntPtr h, uint m, IntPtr w, string l);
    public struct RECT { public int L, T, R, B; }
}
"@
[St]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
$CANCEL_TXT = "$([char]0x53D6)$([char]0x6D88)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [St]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [St]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Count-Dialogs([int]$procId) {
    $cnt = 0; $script:dlgNames = @()
    $cb = [St+EnumProc]{ param($h, $l)
        if ([St]::IsWindowVisible($h)) {
            [uint32]$wpid = 0; [St]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
            $c = Get-Class $h
            if ($wpid -eq $procId -and ($c -eq 'TraversePointDlg' -or $c -eq 'TraverseInputForm' -or $c -eq 'TraverseLogViewer' -or $c -eq 'TraverseSegmentDlg')) {
                $script:dlgNames += $c; $script:dlgCnt++
            }
        }
        return $true
    }
    $script:dlgCnt = 0
    [St]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
    return $script:dlgCnt
}
function Probe-Alive([IntPtr]$h) {
    $r = [IntPtr]::Zero
    $ret = [St]::SendMessageTimeout($h, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero, 0x0002, 800, [ref]$r)  # SMTO_ABORTIFHUNG
    return $ret -ne [IntPtr]::Zero
}

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 1
try {
    $main = $p.MainWindowHandle

    # ===== 阶段1: 快速连点画布导线点(点0) 8 次 =====
    Write-Output "===== phase 1: rapid canvas point clicks x8 ====="
    [St]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null   # 新建导线
    Start-Sleep -Milliseconds 700
    $script:hit = [IntPtr]::Zero
    $cb = [St+EnumProc]{ param($h, $l)
        if ([St]::IsWindowVisible($h)) {
            [uint32]$wpid = 0; [St]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
            if ($wpid -eq $p.Id -and (Get-Class $h) -eq 'TraverseInputForm') { $script:hit = $h; return $false }
        }
        return $true
    }
    [St]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
    $form = $script:hit
    $kids = New-Object System.Collections.Generic.List[object]
    $cb2 = [St+EnumProc]{ param($w, $l) $kids.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [St]::EnumChildWindows($form, $cb2, [IntPtr]::Zero) | Out-Null
    [St]::SendMessageStr(($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    [St]::SendMessage(($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400

    $kids = New-Object System.Collections.Generic.List[object]
    [St]::EnumChildWindows($main, $cb2, [IntPtr]::Zero) | Out-Null
    $canvas = ($kids | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    $r = New-Object St+RECT
    [St]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $availH = [Math]::Max(20, $ch - 70)
    $p0x = 70; $p0y = [int](40 + $availH / 2.0)
    $lp = [IntPtr](($p0y -shl 16) -bor ($p0x -band 0xFFFF))
    for ($i = 0; $i -lt 8; $i++) {
        [St]::PostMessage($canvas, 0x0201, [IntPtr]0, $lp) | Out-Null
        Start-Sleep -Milliseconds 40
    }
    Start-Sleep -Milliseconds 800
    Write-Output ("dialogs open after burst: " + (Count-Dialogs $p.Id))
    if (Probe-Alive $main) { Write-Output "main thread: ALIVE" } else { Write-Output "main thread: *** HUNG ***" }

    # 关闭所有打开的对话框(逐个点取消)
    for ($k = 0; $k -lt 10; $k++) {
        $cnt = Count-Dialogs $p.Id
        if ($cnt -eq 0) { break }
        $script:hit = [IntPtr]::Zero
        $cb3 = [St+EnumProc]{ param($h, $l)
            if ([St]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [St]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                $c = Get-Class $h
                if ($wpid -eq $p.Id -and ($c -eq 'TraversePointDlg' -or $c -eq 'TraverseInputForm' -or $c -eq 'TraverseSegmentDlg')) { $script:hit = $h; return $false }
            }
            return $true
        }
        [St]::EnumWindows($cb3, [IntPtr]::Zero) | Out-Null
        if ($script:hit -eq [IntPtr]::Zero) { break }
        $dkids = New-Object System.Collections.Generic.List[object]
        $cbD = [St+EnumProc]{ param($w, $l) $dkids.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
        [St]::EnumChildWindows($script:hit, $cbD, [IntPtr]::Zero) | Out-Null
        $cancel = $dkids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
        if ($cancel) { [St]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        Start-Sleep -Milliseconds 250
    }
    Start-Sleep -Milliseconds 500
    Write-Output ("dialogs after cleanup: " + (Count-Dialogs $p.Id))
    if (Probe-Alive $main) { Write-Output "main thread after cleanup: ALIVE" } else { Write-Output "main thread after cleanup: *** HUNG ***" }

    # ===== 阶段2: 快速连点"新建导线"按钮 6 次 =====
    Write-Output "===== phase 2: rapid button clicks x6 ====="
    for ($i = 0; $i -lt 6; $i++) {
        [St]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 40
    }
    Start-Sleep -Milliseconds 800
    Write-Output ("dialogs open after burst: " + (Count-Dialogs $p.Id))
    if (Probe-Alive $main) { Write-Output "main thread: ALIVE" } else { Write-Output "main thread: *** HUNG ***" }
    # 清理
    for ($k = 0; $k -lt 10; $k++) {
        $cnt = Count-Dialogs $p.Id
        if ($cnt -eq 0) { break }
        $script:hit = [IntPtr]::Zero
        $cb3 = [St+EnumProc]{ param($h, $l)
            if ([St]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [St]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                $c = Get-Class $h
                if ($wpid -eq $p.Id -and ($c -eq 'TraversePointDlg' -or $c -eq 'TraverseInputForm' -or $c -eq 'TraverseSegmentDlg')) { $script:hit = $h; return $false }
            }
            return $true
        }
        [St]::EnumWindows($cb3, [IntPtr]::Zero) | Out-Null
        if ($script:hit -eq [IntPtr]::Zero) { break }
        $dkids = New-Object System.Collections.Generic.List[object]
        $cbD2 = [St+EnumProc]{ param($w, $l) $dkids.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
        [St]::EnumChildWindows($script:hit, $cbD2, [IntPtr]::Zero) | Out-Null
        $cancel = $dkids | Where-Object { $_.text -eq $CANCEL_TXT } | Select-Object -First 1
        if ($cancel) { [St]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        Start-Sleep -Milliseconds 250
    }
    Start-Sleep -Milliseconds 500
    Write-Output ("dialogs after cleanup: " + (Count-Dialogs $p.Id))
    if (Probe-Alive $main) { Write-Output "main thread after cleanup: ALIVE" } else { Write-Output "main thread after cleanup: *** HUNG ***" }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
