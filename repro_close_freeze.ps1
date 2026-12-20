# repro_close_freeze.ps1 - reproduce the X-close freeze (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Rp {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SetText(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Rp]::SetProcessDPIAware() | Out-Null
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Rp]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Rp]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Find-Dlg([int]$procId, [string]$cls) {
    $script:hit = [IntPtr]::Zero
    $cb = [Rp+EnumProc]{ param($h, $l)
        if ([Rp]::IsWindowVisible($h)) {
            [uint32]$wpid = 0; [Rp]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
            if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
        }
        return $true
    }
    [Rp]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
    return $script:hit
}

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 1
try {
    $main = $p.MainWindowHandle
    # 先新建 6 点导线
    [Rp]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 700
    $form = Find-Dlg $p.Id 'TraverseInputForm'
    if ($form -eq [IntPtr]::Zero) { throw 'new traverse dialog not opened' }
    $kids = New-Object System.Collections.Generic.List[object]
    $cb2 = [Rp+EnumProc]{ param($w, $l) $kids.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Rp]::EnumChildWindows($form, $cb2, [IntPtr]::Zero) | Out-Null
    $ed = ($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h
    $ok = ($kids | Where-Object { $_.cls -eq 'Button' -and $_.text -eq "$([char]0x786E)$([char]0x5B9A)" } | Select-Object -First 1).h
    [Rp]::SetText($ed, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    [Rp]::SendMessage($ok, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    # 等待新建导线对话框关闭(避免点击被防重入守卫吞掉)
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt 5000) {
        $still = Find-Dlg $p.Id 'TraverseInputForm'
        if ($still -eq [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 100
    }
    Start-Sleep -Milliseconds 300

    # 打开点属性对话框
    [Rp]::PostMessage($main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 700
    $dlg = Find-Dlg $p.Id 'TraversePointDlg'
    if ($dlg -eq [IntPtr]::Zero) { throw 'point dialog not opened' }
    Write-Output "point dialog opened, main enabled=$([Rp]::IsWindowEnabled($main))"

    # 模拟用户点击对话框右上角 X 按钮(WM_CLOSE)
    [Rp]::PostMessage($dlg, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800

    $r = [IntPtr]::Zero
    [Rp]::SendMessageTimeout($main, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero, 0x0002, 500, [ref]$r) | Out-Null
    $stillVisible = [Rp]::IsWindowVisible($dlg)
    $mainEnabled = [Rp]::IsWindowEnabled($main)
    Write-Output "after WM_CLOSE: dialog visible=$stillVisible, main window enabled=$mainEnabled"
    if (-not $mainEnabled) {
        Write-Output "REPRODUCED: main window left DISABLED (frozen)"
    } else {
        Write-Output "OK: main window re-enabled"
    }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
