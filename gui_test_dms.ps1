# gui_test_dms.ps1 - DMS input auto-jump / arrow keys / Enter forward-delete (ASCII only)
# Uses EP4MP_DMS_DEBUG=1 app-side markers (focus cannot be observed cross-process
# for background windows in this environment).
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Dm {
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
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Dm]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 512; [Dm]::SendMessageSb($h, 0x000D, [IntPtr]512, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Dm]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Dm+EnumProc]{ param($h, $l)
            if ([Dm]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Dm]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Dm]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Dm+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Dm]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Type-Char($h, [int]$c) {
    [Dm]::PostMessage($h, 0x0102, [IntPtr]$c, [IntPtr]::Zero) | Out-Null  # WM_CHAR
    Start-Sleep -Milliseconds 150
}

$env:EP4MP_DMS_DEBUG = '1'
$env:EP4MP_DEBUG_DIR = $PSScriptRoot
Remove-Item (Join-Path $PSScriptRoot 'dms_debug.txt') -ErrorAction SilentlyContinue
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
    [Dm]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = Find-Window 'TraverseInputForm' $p.Id
    $kids = Get-Children $form
    [Dm]::SendMessageStr(($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    [Dm]::SendMessage(($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 400
    # 首点对话框: azDms = edits[4]/[5]/[6]
    [Dm]::PostMessage($main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $p.Id
    Start-Sleep -Milliseconds 400
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $deg = $edits[4].h; $min = $edits[5].h; $sec = $edits[6].h
    # 先切到已知点(启用方位角三栏)
    $radioKnown = $kids | Where-Object { $_.text -eq "$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)" } | Select-Object -First 1
    [Dm]::SendMessage($radioKnown.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 200
    # 1) 度栏输满 3 位自动跳到分栏
    Type-Char $deg 50; Type-Char $deg 51; Type-Char $deg 55   # '2','3','7'
    # 2) 分栏输满 2 位自动跳到秒栏
    Type-Char $min 53; Type-Char $min 57   # '5','9'
    # 3) 秒栏输入(不自动跳)
    Type-Char $sec 51; Type-Char $sec 48   # '3','0'
    # 4) 秒栏光标在开头时按左方向键 -> 跳到分栏
    [Dm]::SendMessage($sec, 0x00B1, [IntPtr]0, [IntPtr]0) | Out-Null   # EM_SETSEL 0,0
    [Dm]::PostMessage($sec, 0x0100, [IntPtr]0x25, [IntPtr]::Zero) | Out-Null  # VK_LEFT
    Start-Sleep -Milliseconds 200
    # 5) 分栏末尾按右方向键 -> 跳到秒栏
    [Dm]::SendMessage($min, 0x00B1, [IntPtr]2, [IntPtr]2) | Out-Null
    [Dm]::PostMessage($min, 0x0100, [IntPtr]0x27, [IntPtr]::Zero) | Out-Null  # VK_RIGHT
    Start-Sleep -Milliseconds 200
    # 6) 回车向前删除: 度栏 "237", 光标在开头, 回车删除 '2' -> "37"
    [Dm]::SendMessageStr($deg, 0x000C, [IntPtr]::Zero, "237") | Out-Null
    [Dm]::SendMessage($deg, 0x00B1, [IntPtr]0, [IntPtr]0) | Out-Null
    [Dm]::PostMessage($deg, 0x0100, [IntPtr]0x0D, [IntPtr]::Zero) | Out-Null  # VK_RETURN
    Start-Sleep -Milliseconds 200
    # 读取应用侧标记并校验
    $dbg = Get-Content (Join-Path $PSScriptRoot 'dms_debug.txt') -ErrorAction SilentlyContinue
    if ($null -eq $dbg) { throw 'dms_debug.txt missing' }
    $txt = $dbg -join ' '
    Write-Output $dbg
    if (($txt -split 'JUMP ok=1').Count -lt 3) { throw "auto-jump markers missing: $txt" }
    if ($txt -notmatch 'LEFT ok=1') { throw "left-arrow marker missing: $txt" }
    if ($txt -notmatch 'RIGHT ok=1') { throw "right-arrow marker missing: $txt" }
    if ($txt -notmatch 'ENTERDEL text=\[37\]') { throw "enter forward-delete failed: $txt" }
    # 关闭对话框(取消)
    $cancel = $kids | Where-Object { $_.text -eq "$([char]0x53D6)$([char]0x6D88)" } | Select-Object -First 1
    [Dm]::SendMessage($cancel.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 300
    Write-Output ""
    Write-Output "===== DMS INPUT UX TEST PASSED ====="
}
finally {
    Remove-Item Env:EP4MP_DMS_DEBUG -ErrorAction SilentlyContinue
    Remove-Item Env:EP4MP_DEBUG_DIR -ErrorAction SilentlyContinue
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    Remove-Item (Join-Path $PSScriptRoot 'dms_debug.txt') -ErrorAction SilentlyContinue
}
