# gui_test_terminal.ps1 - built-in terminal command test (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
$libDir = Join-Path $env:LOCALAPPDATA 'EP4MP'
$libFile = Join-Path $libDir '已知点库.txt'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Tm {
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
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 2048; [Tm]::GetWindowText($h, $s, 2048) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 8192; [Tm]::SendMessageSb($h, 0x000D, [IntPtr]8192, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Tm]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Tm+EnumProc]{ param($h, $l)
            if ([Tm]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Tm]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Tm]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Tm+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Tm]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

# 备份已知点库
$bak = $null
if (Test-Path $libFile) { $bak = [System.IO.File]::ReadAllBytes($libFile) }
if (-not (Test-Path $libDir)) { New-Item -ItemType Directory -Path $libDir | Out-Null }
[System.IO.File]::WriteAllText($libFile, "", (New-Object System.Text.UTF8Encoding $true))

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
    # 打开内置终端
    [Tm]::PostMessage($main, 0x0111, [IntPtr]1009, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseTerminalDlg' $p.Id
    Start-Sleep -Milliseconds 300
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 2) { throw "terminal dialog edits wrong: $($edits.Count)" }
    $out = $edits[0].h; $inp = $edits[1].h
    function Run-Cmd([string]$cmdline) {
        [Tm]::SendMessageStr($inp, 0x000C, [IntPtr]::Zero, $cmdline) | Out-Null
        # 回车: 对话框默认按钮(运行)处理; 直接向对话框发送 WM_COMMAND IDOK
        [Tm]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 350
    }
    Write-Output "[1] terminal opened"
    Run-Cmd "echo hello-terminal"
    $txt = Get-EditText $out
    if ($txt.IndexOf('hello-terminal') -lt 0) { throw "echo failed: $txt" }
    Write-Output "[2] echo command OK"
    Run-Cmd "new 6"
    $txt = Get-EditText $out
    if ($txt.IndexOf('6') -lt 0) { throw "new command failed: $txt" }
    Write-Output "[3] new command OK"
    Run-Cmd "known add KT1 111.222 333.444 55.666"
    $txt = Get-EditText $out
    if ($txt.IndexOf('KT1') -lt 0) { throw "known add failed: $txt" }
    Run-Cmd "known list"
    $txt = Get-EditText $out
    if ($txt.IndexOf('111.222') -lt 0) { throw "known list failed: $txt" }
    Write-Output "[4] known add/list OK"
    Run-Cmd "standard 3"
    $txt = Get-EditText $out
    if ($txt.IndexOf('2') -lt 0) { throw "standard command failed: $txt" }
    Write-Output "[5] standard command OK"
    Run-Cmd "help"
    $txt = Get-EditText $out
    if ($txt.IndexOf('compute') -lt 0) { throw "help command failed" }
    Write-Output "[6] help command OK"
    Run-Cmd "errorpct 40"
    $txt = Get-EditText $out
    if ($txt.IndexOf('40') -lt 0) { throw "errorpct command failed: $txt" }
    Run-Cmd "errorpct"
    $txt = Get-EditText $out
    if ($txt.IndexOf('40%') -lt 0) { throw "errorpct query failed: $txt" }
    Write-Output "[6b] errorpct command OK"
    $rdir = Join-Path $env:TEMP 'EP4MP结果测试'
    Run-Cmd ("resultdir `"" + $rdir + "`"")
    $txt = Get-EditText $out
    if ($txt.IndexOf($rdir) -lt 0) { throw "resultdir command failed: $txt" }
    Run-Cmd "resultdir"
    $txt = Get-EditText $out
    if ($txt.IndexOf($rdir) -lt 0) { throw "resultdir query failed: $txt" }
    Write-Output "[6c] resultdir command OK"
    Run-Cmd "resultdir `"`""   # 恢复默认结果目录, 不影响后续测试
    Remove-Item $rdir -Recurse -Force -ErrorAction SilentlyContinue
    # Python 自动化: py 运行脚本(脚本内部调用 EP4MP.exe --compute)
    $py = Join-Path $PSScriptRoot 'test_automation.py'
    Run-Cmd ("py `"" + $py + "`"")
    $txt = Get-EditText $out
    if ($txt.IndexOf('PY-AUTOMATION-OK') -lt 0) { throw "py command failed: $txt" }
    Write-Output "[7] py automation OK"
    # 关闭终端
    $close = $kids | Where-Object { $_.text -eq "$([char]0x5173)$([char]0x95ED)" } | Select-Object -First 1
    [Tm]::PostMessage($dlg, 0x0111, [IntPtr]2, [IntPtr]::Zero) | Out-Null   # IDCANCEL=2
    Start-Sleep -Milliseconds 300
    Write-Output ""
    Write-Output "===== TERMINAL TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    if ($null -ne $bak) { [System.IO.File]::WriteAllBytes($libFile, $bak) }
    else { Remove-Item $libFile -ErrorAction SilentlyContinue }
}
