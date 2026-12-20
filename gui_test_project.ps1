# gui_test_project.ps1 - project save/open dialog smoke test (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Pr {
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
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@
[Pr]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Pr]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Pr]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Pr+EnumProc]{ param($h, $l)
            if ([Pr]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Pr]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Pr]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Pr+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Pr]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click-Button($h) { [Pr]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Set-Edit($h, [string]$v) { [Pr]::SendMessageStr($h, 0x000C, [IntPtr]::Zero, $v) | Out-Null }

$p = Start-Process -FilePath $exe -PassThru
# 新构建首次启动可能被杀毒软件扫描而变慢: 轮询等待主窗口
$script:main = [IntPtr]::Zero
$sw0 = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw0.ElapsedMilliseconds -lt 10000) {
    $p.Refresh()
    if ($p.HasExited) { throw "app exited early" }
    $script:main = $p.MainWindowHandle
    if ($script:main -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 200
}
try {
    $main = $script:main
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }

    # 工具栏应至少有 8 个核心按钮(新建/打开/保存工程/平差/保存结果/CSV/记录表/迭代精算;
    # 其余功能位于菜单栏)
    $btns = @(Get-Children $main | Where-Object { $_.cls -eq 'Button' })
    if ($btns.Count -lt 8) { throw "toolbar buttons missing: $($btns.Count)" }
    Write-Output "[1] toolbar has $($btns.Count) buttons"

    # 1) 空导线时点保存工程 -> 应弹提示框(冷启动较慢, 失败时重发命令)
    $mb = $null
    for ($try = 0; $try -lt 3 -and $null -eq $mb; $try++) {
        [Pr]::PostMessage($main, 0x0111, [IntPtr]1007, [IntPtr]::Zero) | Out-Null
        try { $mb = Find-Window '#32770' $p.Id 3000 } catch { $mb = $null }
    }
    if ($null -eq $mb) { throw 'save guard message box did not appear' }
    $mbKids = Get-Children $mb
    $ok = $mbKids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 300
    Write-Output "[2] empty-traverse save guard OK"

    # 2) 新建 6 点导线(失败时重试)
    $form = $null
    for ($try = 0; $try -lt 4 -and $null -eq $form; $try++) {
        [Pr]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
        try { $form = Find-Window 'TraverseInputForm' $p.Id 3000 }
        catch { $form = $null; Start-Sleep -Milliseconds 400 }
    }
    if ($null -eq $form) { throw 'new traverse dialog did not appear' }
    $kids = Get-Children $form
    Set-Edit ($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h "6"
    Click-Button ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 400

    # 3) 保存工程 -> 应弹出"另存为"对话框, 取消
    $dlg = $null
    for ($try = 0; $try -lt 3 -and $null -eq $dlg; $try++) {
        [Pr]::PostMessage($main, 0x0111, [IntPtr]1007, [IntPtr]::Zero) | Out-Null
        try { $dlg = Find-Window '#32770' $p.Id 3000 } catch { $dlg = $null }
    }
    if ($null -eq $dlg) { throw 'save-project dialog did not appear' }
    Write-Output "[3] save-project dialog opened, canceling"
    [Pr]::SendMessage($dlg, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null   # WM_CLOSE = 取消
    Start-Sleep -Milliseconds 300

    # 4) 打开工程 -> 应弹出"打开"对话框, 取消
    $dlg = $null
    for ($try = 0; $try -lt 3 -and $null -eq $dlg; $try++) {
        [Pr]::PostMessage($main, 0x0111, [IntPtr]1006, [IntPtr]::Zero) | Out-Null
        try { $dlg = Find-Window '#32770' $p.Id 3000 } catch { $dlg = $null }
    }
    if ($null -eq $dlg) { throw 'open-project dialog did not appear' }
    Write-Output "[4] open-project dialog opened, canceling"
    [Pr]::SendMessage($dlg, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300

    Write-Output ""
    Write-Output "===== PROJECT DIALOG SMOKE TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
