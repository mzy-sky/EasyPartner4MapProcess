# gui_test_knownpoints.ps1 - known-point library auto-fill test (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
$libDir = Join-Path $env:LOCALAPPDATA 'EP4MP'
$libFile = Join-Path $libDir '已知点库.txt'
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Kp {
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
    public static extern IntPtr SendMessageSb(IntPtr h, uint m, IntPtr w, StringBuilder l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Kp]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 512; [Kp]::SendMessageSb($h, 0x000D, [IntPtr]512, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Kp]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Kp+EnumProc]{ param($h, $l)
            if ([Kp]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Kp]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Kp]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for window class [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Kp+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Kp]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click($h) { [Kp]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }

# 备份并植入测试已知点
$bak = $null
if (Test-Path $libFile) { $bak = [System.IO.File]::ReadAllBytes($libFile) }
if (-not (Test-Path $libDir)) { New-Item -ItemType Directory -Path $libDir | Out-Null }
$content = "KP01,1234.567,2345.678,56.789,test point`r`n"
[System.IO.File]::WriteAllText($libFile, $content, (New-Object System.Text.UTF8Encoding $true))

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
    Write-Output "[1] main window created"
    # 新建 6 点
    [Kp]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = Find-Window 'TraverseInputForm' $p.Id
    $kids = Get-Children $form
    [Kp]::SendMessageStr(($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    Click ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 400
    Write-Output "[2] traverse of 6 points created"
    # 打开首点对话框, 输入库中已知点名 KP01
    [Kp]::PostMessage($main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    Start-Sleep -Milliseconds 300
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    [Kp]::SendMessageStr($edits[0].h, 0x000C, [IntPtr]::Zero, "KP01") | Out-Null
    Start-Sleep -Milliseconds 500
    $x = Get-EditText $edits[1].h
    $y = Get-EditText $edits[2].h
    $h = Get-EditText $edits[3].h
    Write-Output "[3] auto-fill result: X=$x Y=$y H=$h"
    if ($x -ne '1234.567' -or $y -ne '2345.678' -or $h -ne '56.789') {
        throw "auto-fill failed: X=$x Y=$y H=$h"
    }
    # 提示标签应包含"已从已知点库填入"(重新枚举, 避免跨进程标题缓存过期)
    $kids2 = Get-Children $dlg
    $hint = $kids2 | Where-Object { $_.cls -eq 'Static' -and $_.text.IndexOf('KP01') -ge 0 } | Select-Object -First 1
    if ($null -eq $hint) { throw "auto-fill hint label missing" }
    Write-Output ("[4] hint label: " + $hint.text)
    # 已知点单选应已自动勾选; 用取消关闭(直接确定会因缺少方位角而弹校验框)
    Write-Output "[5] point dialog auto-fill OK, closing (cancel)"
    $cancel = $kids | Where-Object { $_.text -eq "$([char]0x53D6)$([char]0x6D88)" } | Select-Object -First 1
    Click $cancel.h
    Start-Sleep -Milliseconds 300
    # 主窗口"已知点库"按钮 → 管理对话框应打开且列表含 KP01
    [Kp]::PostMessage($main, 0x0111, [IntPtr]1008, [IntPtr]::Zero) | Out-Null
    $mgr = Find-Window 'TraverseKnownDlg' $p.Id
    $kids = Get-Children $mgr
    $lb = $kids | Where-Object { $_.cls -eq 'ListBox' } | Select-Object -First 1
    if ($null -eq $lb) { throw 'known-point dialog has no list' }
    $cnt = [Kp]::SendMessage($lb.h, 0x018B, [IntPtr]::Zero, [IntPtr]::Zero)  # LB_GETCOUNT
    Write-Output "[6] manager dialog opened, list count=$cnt"
    if ([int64]$cnt -lt 1) { throw 'known-point list is empty' }
    Click ($kids | Where-Object { $_.text -eq "$([char]0x5173)$([char]0x95ED)" } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 300
    Write-Output ""
    Write-Output "===== KNOWN-POINT LIBRARY TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    # 还原库文件
    if ($null -ne $bak) { [System.IO.File]::WriteAllBytes($libFile, $bak) }
    else { Remove-Item $libFile -ErrorAction SilentlyContinue }
}
