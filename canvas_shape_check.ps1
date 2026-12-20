# =====================================================================
# canvas_shape_check.ps1 - verify the traverse is drawn in its REAL
# shape (non-straight) after full data entry + compute (ASCII only)
# =====================================================================
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Sh {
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
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    public struct RECT { public int L, T, R, B; }
}
"@
[Sh]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
$KNOWN_TXT = "$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)"
$CHK_BACKL = "$([char]0x2460)$([char]0x540E)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
$CHK_FOREL = "$([char]0x2461)$([char]0x524D)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Sh]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Sh]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Sh+EnumProc]{ param($h, $l)
            if ([Sh]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Sh]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Sh]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Sh+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Sh]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click-Button($h) { [Sh]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Set-Edit($h, [string]$v) { [Sh]::SendMessageStr($h, 0x000C, [IntPtr]::Zero, $v) | Out-Null }

$p = Start-Process -FilePath $exe -PassThru
# 等待主窗口出现(新构建的 exe 首次启动可能被杀毒软件扫描而变慢)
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
    if ($script:main -eq [IntPtr]::Zero) { throw 'main window not found' }
    # 新建 6 点(首次启动较慢, 失败时重试)
    [Sh]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = $null
    for ($try = 0; $try -lt 4 -and $null -eq $form; $try++) {
        try { $form = Find-Window 'TraverseInputForm' $p.Id 3000 }
        catch { Start-Sleep -Milliseconds 500; [Sh]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null }
    }
    if ($null -eq $form) { throw 'new traverse dialog did not appear' }
    $kids = Get-Children $form
    Set-Edit ($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h "6"
    Click-Button ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 300

    # 点属性(方位角与后视盘左HR为度/分/秒三栏; 录入前先勾选[①后视盘左])
    function Set-Point([int]$idx, [string]$name, [bool]$known, [string]$x, [string]$y, [string]$h,
                       [string]$azD, [string]$azM, [string]$azS, [string]$hrD, [string]$hrM, [string]$hrS) {
        [Sh]::PostMessage($script:main, 0x8001, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
        $dlg = Find-Window 'TraversePointDlg' $p.Id
        $kids = Get-Children $dlg
        $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
        Set-Edit $edits[0].h $name
        if ($known) {
            Click-Button ($kids | Where-Object { $_.text -eq $KNOWN_TXT } | Select-Object -First 1).h
            Set-Edit $edits[1].h $x; Set-Edit $edits[2].h $y; Set-Edit $edits[3].h $h
            if ($azD) { Set-Edit $edits[4].h $azD; Set-Edit $edits[5].h $azM; Set-Edit $edits[6].h $azS }
        }
        if ($hrD) {
            $chk = $kids | Where-Object { $_.text -eq $CHK_BACKL } | Select-Object -First 1
            Click-Button $chk.h
            Set-Edit $edits[7].h $hrD; Set-Edit $edits[8].h $hrM; Set-Edit $edits[9].h $hrS
        }
        Click-Button ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
        Start-Sleep -Milliseconds 200
    }
    # 测段(点击测段打开测站ABBA对话框; 首点 idx=0 的索引后移 2; 先勾选[②前视盘左]/[HD]/[VD])
    function Set-Seg([int]$idx, [string]$hrD, [string]$hrM, [string]$hrS, [string]$hd, [string]$vd) {
        [Sh]::PostMessage($script:main, 0x8002, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
        $dlg = Find-Window 'TraversePointDlg' $p.Id
        $kids = Get-Children $dlg
        $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
        $o = 0
        if ($idx -eq 0) { $o = 2 }
        if ($hrD) {
            $chk = $kids | Where-Object { $_.text -eq $CHK_FOREL } | Select-Object -First 1
            Click-Button $chk.h
            Set-Edit $edits[13 + $o].h $hrD; Set-Edit $edits[14 + $o].h $hrM; Set-Edit $edits[15 + $o].h $hrS
        }
        if ($hd) {
            $chk = $kids | Where-Object { $_.text -eq 'HD(m)' } | Select-Object -First 1
            Click-Button $chk.h
            Set-Edit $edits[32 + $o].h $hd
        }
        if ($vd) {
            $chk = $kids | Where-Object { $_.text -eq 'VD(m)' } | Select-Object -First 1
            Click-Button $chk.h
            Set-Edit $edits[33 + $o].h $vd
        }
        Click-Button ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
        Start-Sleep -Milliseconds 200
    }

    Set-Point 0 "A" $true "2507.687" "1215.630" "50.000" "237" "59" "30" $null $null $null
    Set-Point 1 "T1" $false $null $null $null $null $null $null "0" "0" "0"
    Set-Point 2 "T2" $false $null $null $null $null $null $null "45" "30" "0"
    Set-Point 3 "T3" $false $null $null $null $null $null $null "300" "10" "20"
    Set-Point 4 "T4" $false $null $null $null $null $null $null "10" "0" "0"
    Set-Point 5 "B" $true "2178.358" "1352.055" "50.032" "46" "45" "24" $null $null $null
    Set-Seg 0 "237" "59" "30" "225.853" "-3.215"
    Set-Seg 1 "99" "1" "10"  "139.032" "-1.576"
    Set-Seg 2 "213" "15" "40" "172.571" "4.215"
    Set-Seg 3 "71" "40" "20" "100.074" "-2.451"
    Set-Seg 4 "140" "29" "20" "102.485" "3.027"
    # 平差计算
    [Sh]::PostMessage($script:main, 0x0111, [IntPtr]1002, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Seconds 1

    # After compute the app auto-switches to the results view;
    # click the first tab (graph) like a real user so TCN_SELCHANGE fires
    # (programmatic TCM_SETCURSEL does not notify the app).
    $tabs = (Get-Children $script:main | Where-Object { $_.cls -eq 'SysTabControl32' } | Select-Object -First 1).h
    if ($tabs) {
        $lp = [IntPtr]((15 -shl 16) -bor 30)   # client (30,15): first tab area
        [Sh]::PostMessage($tabs, 0x0201, [IntPtr]1, $lp) | Out-Null   # WM_LBUTTONDOWN
        [Sh]::PostMessage($tabs, 0x0202, [IntPtr]0, $lp) | Out-Null   # WM_LBUTTONUP
        Start-Sleep -Milliseconds 400
    }

    # 抓屏画布(PrintWindow 离屏渲染, 不受窗口遮挡影响)
    $canvas = (Get-Children $script:main | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    $r = New-Object Sh+RECT
    [Sh]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [Sh]::PrintWindow($canvas, $hdc, 1) | Out-Null   # PW_CLIENTONLY
    $g.ReleaseHdc($hdc)
    $g.Dispose()
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle(0,0,$cw,$ch)),
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object byte[] ($data.Stride * $ch)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $bmp.UnlockBits($data)
    $bmp.Save((Join-Path $PSScriptRoot 'canvas_shape_dump.png'))
    $bmp.Dispose()

    # 统计: 深色行分布(折线)与红色像素(已知点 A、B 实心红圆)
    $rowCounts = New-Object int[] $ch
    $red = 0
    $minDarkY = -1; $maxDarkY = -1
    for ($y = 0; $y -lt $ch; $y++) {
        $c = 0
        for ($x = 0; $x -lt $cw; $x++) {
            $i = $y * $data.Stride + $x * 4
            $b = $bytes[$i]; $gr = $bytes[$i+1]; $rr = $bytes[$i+2]
            if ($b -lt 150) { $c++ }
            if ($rr -gt 150 -and $gr -lt 120 -and $b -lt 120) { $red++ }
        }
        $rowCounts[$y] = $c
        if ($c -gt 5 -and $y -gt 40 -and $y -lt ($ch - 30)) {
            if ($minDarkY -lt 0) { $minDarkY = $y }
            $maxDarkY = $y
        }
    }
    $span = $maxDarkY - $minDarkY
    Write-Output ("dark content vertical span: $span px (from y=$minDarkY to y=$maxDarkY)")
    Write-Output ("red pixels (known points A/B): $red")
    if ($span -gt 80 -and $red -gt 150) {
        Write-Output "RESULT: traverse painted in REAL shape with known points marked"
    } elseif ($span -gt 4 -and $red -gt 150) {
        Write-Output "RESULT: painted but span small (may still be straight)"
    } else {
        Write-Output "RESULT: shape NOT painted correctly"
    }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
