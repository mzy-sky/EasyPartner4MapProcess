# gui_test_library_sync.ps1 - known-point library auto-sync prompt test (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Ls {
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
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageSb(IntPtr h, uint m, IntPtr w, StringBuilder l);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 2048; [Ls]::GetWindowText($h, $s, 2048) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 262144; [Ls]::SendMessageSb($h, 0x000D, [IntPtr]262144, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Ls]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 8000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Ls+EnumProc]{ param($h, $l)
            if ([Ls]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Ls]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Ls]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
# 查找文本匹配的弹窗(标题或子静态文本)
function Find-Box([int]$procId, [string]$needle, [int]$timeoutMs = 8000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Ls+EnumProc]{ param($h, $l)
            if ([Ls]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Ls]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq '#32770') {
                    if ((Get-Text $h).IndexOf($needle) -ge 0) { $script:hit = $h; return $false }
                    $st = Get-Children $h | Where-Object { $_.cls -eq 'Static' -and $_.text.IndexOf($needle) -ge 0 } | Select-Object -First 1
                    if ($null -ne $st) { $script:hit = $h; return $false }
                }
            }
            return $true
        }
        [Ls]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for message box [$needle]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Ls+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w); id = [Ls]::GetDlgCtrlID($w) }); return $true }
    [Ls]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

# 备份并清空已知点库
$libDir = Join-Path $env:LOCALAPPDATA 'EP4MP'
$libFile = Join-Path $libDir '已知点库.txt'
$libBak = $null
if (Test-Path $libFile) { $libBak = [System.IO.File]::ReadAllBytes($libFile) }
if (-not (Test-Path $libDir)) { New-Item -ItemType Directory -Path $libDir | Out-Null }
[System.IO.File]::WriteAllText($libFile, "", (New-Object System.Text.UTF8Encoding $true))

$proj = Join-Path $env:LOCALAPPDATA 'EP4MP\工程往返测试.ecppfm'
$pt = Start-Process -FilePath $exe -ArgumentList '--projecttest' -Wait -PassThru
if ($pt.ExitCode -ne 0) { throw "projecttest failed" }
$perfectProj = Join-Path $PSScriptRoot 'sync_export_test.ecppfm'
Remove-Item $perfectProj, "$($perfectProj.Substring(0,$perfectProj.Length-7)).csv" -ErrorAction SilentlyContinue

$p = Start-Process -FilePath $exe -PassThru
$main = [IntPtr]::Zero
$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.ElapsedMilliseconds -lt 10000) { $p.Refresh(); $main = $p.MainWindowHandle; if ($main -ne [IntPtr]::Zero) { break }; Start-Sleep -Milliseconds 200 }
try {
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
    # 终端打开工程(设置一级标准以触发迭代)
    [Ls]::PostMessage($main, 0x0111, [IntPtr]1009, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseTerminalDlg' $p.Id
    Start-Sleep -Milliseconds 300
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $inp = $edits[1].h
    [Ls]::SendMessageStr($inp, 0x000C, [IntPtr]::Zero, ("open `"" + $proj + "`"")) | Out-Null
    [Ls]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    [Ls]::SendMessageStr($inp, 0x000C, [IntPtr]::Zero, "standard 4") | Out-Null
    [Ls]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    [Ls]::PostMessage($dlg, 0x0111, [IntPtr]2, [IntPtr]::Zero) | Out-Null   # 关闭终端
    Start-Sleep -Milliseconds 300
    Write-Output "[1] project opened via terminal"
    # 点击【迭代精算】按钮 → 选择结果保存文件夹(文件夹浏览对话框)
    $exportDir = Join-Path $PSScriptRoot 'sync_export_test_dir'
    New-Item -ItemType Directory -Path $exportDir -Force | Out-Null
    Remove-Item (Join-Path $exportDir '*') -Force -ErrorAction SilentlyContinue
    [Ls]::PostMessage($main, 0x0111, [IntPtr]1016, [IntPtr]::Zero) | Out-Null
    $dlg2 = Find-Window '#32770' $p.Id
    Start-Sleep -Milliseconds 500
    $kids = Get-Children $dlg2
    $fedit = $kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1
    [Ls]::SendMessageStr($fedit.h, 0x000C, [IntPtr]::Zero, $exportDir) | Out-Null
    Start-Sleep -Milliseconds 300
    # 文件夹浏览对话框的确定按钮(含"确定"文字; 部分系统为"选择文件夹")
    $okBtn = $kids | Where-Object { $_.cls -eq 'Button' -and ($_.text.IndexOf("$([char]0x786E)$([char]0x5B9A)") -ge 0 -or $_.text.IndexOf("$([char]0x9009)$([char]0x62E9)") -ge 0) } | Select-Object -First 1
    if ($null -eq $okBtn) { $okBtn = $kids | Where-Object { $_.cls -eq 'Button' -and $_.id -eq 1 } | Select-Object -First 1 }
    if ($null -eq $okBtn) { throw 'folder dialog ok button not found' }
    [Ls]::SendMessage($okBtn.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400
    # 若对话框未关闭, 直接向对话框发送 IDOK
    if ([Ls]::IsWindowVisible($dlg2)) {
        [Ls]::PostMessage($dlg2, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 400
    }
    Write-Output "[2] perfect iteration triggered via button"
    # 完成弹窗 → 确定
    $done = Find-Box $p.Id "$([char]0x8FED)$([char]0x4EE3)$([char]0x7CBE)$([char]0x7B97)$([char]0x5B8C)$([char]0x6210)" 15000
    $kids = Get-Children $done
    $ok = $kids | Where-Object { $_.cls -eq 'Button' -and $_.id -eq 1 } | Select-Object -First 1
    if ($null -eq $ok) { $ok = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x786E)$([char]0x5B9A)") -ge 0 } | Select-Object -First 1 }
    if ($null -eq $ok) { throw 'ok button not found' }
    [Ls]::SendMessage($ok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400
    Write-Output "[3] completion dialog closed"
    # 已知点库比对弹窗 → 是
    $ask = Find-Box $p.Id "$([char]0x662F)$([char]0x5426)$([char]0x6DFB)$([char]0x52A0)$([char]0x5230)$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)$([char]0x5E93)" 10000
    $kids = Get-Children $ask
    $yes = $kids | Where-Object { $_.cls -eq 'Button' -and $_.id -eq 6 } | Select-Object -First 1
    if ($null -eq $yes) { $yes = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x662F)") -ge 0 } | Select-Object -First 1 }
    if ($null -eq $yes) { throw 'yes button not found' }
    [Ls]::SendMessage($yes.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    Write-Output "[4] library sync prompt answered YES"
    # 校验库文件: 应包含全部 6 个点(A、T1~T4、B)
    $lib = Get-Content $libFile -Encoding UTF8 -Raw
    foreach ($nm in 'A', 'T1', 'T2', 'T3', 'T4', 'B') {
        if ($lib.IndexOf($nm + ',') -lt 0) { throw "library missing point $nm : $lib" }
    }
    Write-Output "[5] library contains all traverse points"
    Write-Output ""
    Write-Output "===== LIBRARY SYNC PROMPT TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    Remove-Item $perfectProj -ErrorAction SilentlyContinue
    Remove-Item ($perfectProj.Substring(0, $perfectProj.Length - 7) + '.csv') -ErrorAction SilentlyContinue
    if ($null -ne $libBak) { [System.IO.File]::WriteAllBytes($libFile, $libBak) }
    else { Remove-Item $libFile -ErrorAction SilentlyContinue }
}
