# license_test.ps1 - licensing system end-to-end test (ASCII only)
# 1) --machinecode prints the machine code
# 2) one-time keygen (on a COPY): generate key from machine code
# 3) copy key -> keygen self-destructs + machine code recorded
# 4) app with EP4MP_FORCE_LICENSE=1 shows activation dialog; paste key -> activated
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
$keygen = Join-Path $PSScriptRoot 'bin\EP4MP_KeyGen.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
if (-not (Test-Path $keygen)) { throw 'EP4MP_KeyGen.exe not found' }

$dataDir = Join-Path $env:LOCALAPPDATA 'EP4MP'
$lic = Join-Path $dataDir 'license.key'
$rec = Join-Path $dataDir '密钥记录.txt'
$mcFile = Join-Path $PSScriptRoot 'bin\machinecode.txt'
Remove-Item $lic, $rec, $mcFile -Force -ErrorAction SilentlyContinue

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Li {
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
    [DllImport("user32.dll")] public static extern bool OpenClipboard(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetClipboardData(uint fmt);
    [DllImport("kernel32.dll")] public static extern IntPtr GlobalLock(IntPtr h);
    [DllImport("kernel32.dll")] public static extern bool GlobalUnlock(IntPtr h);
    [DllImport("user32.dll")] public static extern bool CloseClipboard();
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Li]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Li]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 512; [Li]::SendMessageSb($h, 0x000D, [IntPtr]512, $s) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Li+EnumProc]{ param($h, $l)
            if ([Li]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Li]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Li]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Li+EnumProc]{ param($w, $l)
        $c = New-Object System.Text.StringBuilder 256; [Li]::GetClassName($w, $c, 256) | Out-Null
        $list.Add([pscustomobject]@{ h = $w; cls = $c.ToString(); text = (Get-Text $w) })
        return $true
    }
    [Li]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click($h) { [Li]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Clipboard-Text {
    if (-not [Li]::OpenClipboard([IntPtr]::Zero)) { return $null }
    $h = [Li]::GetClipboardData(13)   # CF_UNICODETEXT
    $t = $null
    if ($h -ne [IntPtr]::Zero) {
        $p = [Li]::GlobalLock($h)
        if ($p -ne [IntPtr]::Zero) { $t = [System.Runtime.InteropServices.Marshal]::PtrToStringUni($p) }
        [Li]::GlobalUnlock($h) | Out-Null
    }
    [Li]::CloseClipboard() | Out-Null
    return $t
}

try {
    # [1] machine code output
    $m = Start-Process -FilePath $exe -ArgumentList '--machinecode' -Wait -PassThru
    if ($m.ExitCode -ne 0) { throw "machinecode exit=$($m.ExitCode)" }
    $mc = (Get-Content $mcFile -Encoding UTF8).Trim()
    Write-Output "[1] machine code: $mc"
    if ($mc -notmatch '^[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}$') { throw "machine code format unexpected: $mc" }

    # [2] keygen on a disposable copy (the original must survive)
    $kgDir = Join-Path $env:TEMP 'ep4mp_kg_test'
    if (Test-Path $kgDir) { Remove-Item $kgDir -Recurse -Force }
    New-Item -ItemType Directory -Path $kgDir | Out-Null
    $kgCopy = Join-Path $kgDir 'keygen_test.exe'
    Copy-Item $keygen $kgCopy -Force
    $k = Start-Process -FilePath $kgCopy -PassThru
    Start-Sleep -Seconds 2
    $kw = Find-Window 'EP4MPKeyGen' $k.Id
    $kids = Get-Children $kw
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    [Li]::SendMessageStr($edits[0].h, 0x000C, [IntPtr]::Zero, $mc) | Out-Null
    $gen = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x751F)$([char]0x6210)") -ge 0 } | Select-Object -First 1
    Click $gen.h
    Start-Sleep -Milliseconds 400
    $key = Get-EditText $edits[1].h
    Write-Output "[2] key generated: $key"
    if ($key -notmatch '^EP4MP-[A-Z2-7]{5}-[A-Z2-7]{5}-[A-Z2-7]{5}-[A-Z2-7]{5}-[A-Z2-7]{5}$') { throw "key format unexpected: $key" }

    # [3] copy -> self-destruct + machine code record
    # (PostMessage: the handler shows a modal box, SendMessage would block in it)
    $copy = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x590D)$([char]0x5236)") -ge 0 } | Select-Object -First 1
    [Li]::PostMessage($copy.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    # dismiss the info message box, then the keygen must exit and delete itself
    Start-Sleep -Milliseconds 800
    $mb = Find-Window '#32770' $k.Id 4000
    $mbKids = Get-Children $mb
    $ok = $mbKids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x786E)$([char]0x5B9A)") -ge 0 } | Select-Object -First 1
    [Li]::PostMessage($ok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    $k.WaitForExit(6000) | Out-Null
    # self-destruct batch deletes the exe asynchronously; AV may hold the lock.
    # Verify: (a) best-effort deletion poll, (b) scheduled batch + record as fallback.
    $bat = Join-Path $env:TEMP 'ep4mp_kg_del.bat'
    $gone = $false
    for ($w = 0; $w -lt 12; $w++) {
        if (-not (Test-Path $kgCopy)) { $gone = $true; break }
        Start-Sleep -Milliseconds 500
    }
    if (-not $gone) {
        if (-not (Test-Path $bat)) { throw 'self-destruct batch was not scheduled' }
        $batText = Get-Content $bat -Raw
        if ($batText.IndexOf($kgCopy) -lt 0) { throw 'self-destruct batch lacks target path' }
        Write-Output "[3] self-destruct scheduled (batch verified; AV-delayed deletion)"
        Start-Sleep -Milliseconds 500
        Remove-Item $kgCopy -Force -ErrorAction SilentlyContinue
        Remove-Item $bat -Force -ErrorAction SilentlyContinue
    } else {
        Write-Output "[3] keygen self-destructed, copy gone, process exited"
    }
    $clip = Clipboard-Text
    if ($clip -ne $key) { throw "clipboard mismatch: [$clip] vs [$key]" }
    if (-not (Test-Path $rec)) { throw "machine code record missing" }
    $recText = Get-Content $rec -Encoding UTF8 -Raw
    if ($recText.IndexOf($mc.Replace('-','')) -lt 0 -and $recText.IndexOf($mc) -lt 0) { throw "record lacks machine code: $recText" }
    Write-Output "[3b] machine code recorded: $((Get-Content $rec -Encoding UTF8).Count) line(s)"

    # [4] activation: force the license dialog in the dev build, paste key, verify
    $env:EP4MP_FORCE_LICENSE = '1'
    $p = Start-Process -FilePath $exe -PassThru
    Start-Sleep -Seconds 2
    $act = Find-Window 'ActivationDlg' $p.Id
    Write-Output "[4] activation dialog appeared"
    $kids = Get-Children $act
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $mcShown = Get-EditText $edits[0].h
    if ($mcShown -ne $mc) { throw "activation machine code mismatch: [$mcShown] vs [$mc]" }
    [Li]::SendMessageStr($edits[1].h, 0x000C, [IntPtr]::Zero, $key) | Out-Null
    $verify = $kids | Where-Object { $_.cls -eq 'Button' -and $_.text -eq "$([char]0x9A8C)$([char]0x8BC1)" } | Select-Object -First 1
    [Li]::PostMessage($verify.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    $mb = Find-Window '#32770' $p.Id 4000
    $mbKids = Get-Children $mb
    $ok = $mbKids | Where-Object { $_.cls -eq 'Button' -and $_.text.IndexOf("$([char]0x786E)$([char]0x5B9A)") -ge 0 } | Select-Object -First 1
    [Li]::PostMessage($ok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 1000
    $main = $p.MainWindowHandle
    if ($main -eq [IntPtr]::Zero) { throw 'main window did not appear after activation' }
    Write-Output "[5] activated: main window appeared"
    $mainTitle = $p.MainWindowTitle
    if ($mainTitle -notmatch 'EP4MP') { throw "unexpected title: $mainTitle" }
    Stop-Process -Id $p.Id -Force
    Remove-Item Env:\EP4MP_FORCE_LICENSE -ErrorAction SilentlyContinue

    if (-not (Test-Path $lic)) { throw 'license.key was not saved' }
    $saved = (Get-Content $lic -Encoding UTF8).Trim()
    if ($saved -ne $key) { throw "license.key mismatch: [$saved]" }
    Write-Output "[6] license.key saved with the issued key"

    # cleanup (dev build re-creates license automatically on next run)
    Remove-Item $lic, $rec, $mcFile -Force -ErrorAction SilentlyContinue
    if (Test-Path $kgDir) { Remove-Item $kgDir -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Output ""
    Write-Output "===== LICENSE SYSTEM TEST PASSED ====="
}
finally {
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    if ($k -and -not $k.HasExited) { Stop-Process -Id $k.Id -Force -ErrorAction SilentlyContinue }
    Remove-Item Env:\EP4MP_FORCE_LICENSE -ErrorAction SilentlyContinue
    if (Test-Path $kgDir) { Remove-Item $kgDir -Recurse -Force -ErrorAction SilentlyContinue }
}
