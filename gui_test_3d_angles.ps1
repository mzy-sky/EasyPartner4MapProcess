# gui_test_3d_angles.ps1 - verify 3D preview toggle/rotate/reset + angle arcs (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Td {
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
[Td]::SetProcessDPIAware() | Out-Null
$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"
$KNOWN_TXT = "$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)"
$CHK_BACKL = "$([char]0x2460)$([char]0x540E)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
$CHK_FOREL = "$([char]0x2461)$([char]0x524D)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Td]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Td]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Td+EnumProc]{ param($h, $l)
            if ([Td]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Td]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Td]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Td+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Td]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click-Button($h) { [Td]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Set-Edit($h, [string]$v) { [Td]::SendMessageStr($h, 0x000C, [IntPtr]::Zero, $v) | Out-Null }
function Post-LDown($h, $x, $y) {
    $lp = [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF))
    [Td]::PostMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null   # WM_LBUTTONDOWN
    [Td]::PostMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null   # WM_LBUTTONUP
}
function Snap([IntPtr]$canvas) {
    $r = New-Object Td+RECT
    [Td]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [Td]::PrintWindow($canvas, $hdc, 1) | Out-Null
    $g.ReleaseHdc($hdc); $g.Dispose()
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle(0,0,$cw,$ch)),
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object byte[] ($data.Stride * $ch)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $bmp.UnlockBits($data); $bmp.Dispose()
    return @{ w = $cw; h = $ch; stride = $data.Stride; bytes = $bytes }
}
function Bluish($snap, [int]$yFrom, [int]$yTo) {
    # accent-ish blue: B>150, R<80, G<140 (arcs/labels/3D polyline/chip active fill)
    $n = 0
    for ($y = $yFrom; $y -lt [Math]::Min($yTo, $snap.h); $y++) {
        for ($x = 0; $x -lt $snap.w; $x++) {
            $i = $y * $snap.stride + $x * 4
            if ($snap.bytes[$i] -gt 150 -and $snap.bytes[$i+2] -lt 80 -and $snap.bytes[$i+1] -lt 140) { $n++ }
        }
    }
    return $n
}
function DiffPixels($a, $b) {
    $n = 0
    $h = [Math]::Min($a.h, $b.h); $w = [Math]::Min($a.w, $b.w)
    for ($y = 0; $y -lt $h; $y++) {
        for ($x = 0; $x -lt $w; $x++) {
            $i = $y * $a.stride + $x * 4; $j = $y * $b.stride + $x * 4
            $d = [Math]::Abs([int]$a.bytes[$i] - [int]$b.bytes[$j]) +
                 [Math]::Abs([int]$a.bytes[$i+1] - [int]$b.bytes[$j+1]) +
                 [Math]::Abs([int]$a.bytes[$i+2] - [int]$b.bytes[$j+2])
            if ($d -gt 30) { $n++ }
        }
    }
    return $n
}

$p = Start-Process -FilePath $exe -PassThru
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
    # 新建 6 点
    [Td]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = $null
    for ($try = 0; $try -lt 4 -and $null -eq $form; $try++) {
        try { $form = Find-Window 'TraverseInputForm' $p.Id 3000 }
        catch { Start-Sleep -Milliseconds 500; [Td]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null }
    }
    if ($null -eq $form) { throw 'new traverse dialog did not appear' }
    $kids = Get-Children $form
    Set-Edit ($kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1).h "6"
    Click-Button ($kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 300

    function Set-Point([int]$idx, [string]$name, [bool]$known, [string]$x, [string]$y, [string]$h,
                       [string]$azD, [string]$azM, [string]$azS, [string]$hrD, [string]$hrM, [string]$hrS) {
        [Td]::PostMessage($script:main, 0x8001, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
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
    function Set-Seg([int]$idx, [string]$hrD, [string]$hrM, [string]$hrS, [string]$hd, [string]$vd) {
        [Td]::PostMessage($script:main, 0x8002, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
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
    [Td]::PostMessage($script:main, 0x0111, [IntPtr]1002, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Seconds 1

    # After compute the app auto-switches to the results view;
    # click the first tab (graph) like a real user so TCN_SELCHANGE fires.
    $tabs = (Get-Children $script:main | Where-Object { $_.cls -eq 'SysTabControl32' } | Select-Object -First 1).h
    if ($tabs) {
        $tlp = [IntPtr]((15 -shl 16) -bor 30)
        [Td]::PostMessage($tabs, 0x0201, [IntPtr]1, $tlp) | Out-Null
        [Td]::PostMessage($tabs, 0x0202, [IntPtr]0, $tlp) | Out-Null
        Start-Sleep -Milliseconds 400
    }

    $canvas = (Get-Children $script:main | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    $s2d = Snap $canvas
    $blue2d = Bluish $s2d 45 ($s2d.h - 30)
    Write-Output ("[1] 2D angle arcs: blue-ish px (y>45) = {0}" -f $blue2d)
    if ($blue2d -lt 200) { throw "angle arcs/labels not visible in 2D (blue=$blue2d)" }

    # 切换到 3D: 点击顶部"3D预览"控制条(客户区 240..328, 12..38 的中心)
    Post-LDown $canvas 284 25
    Start-Sleep -Milliseconds 500
    $s3d = Snap $canvas
    $chipBlue = Bluish $s3d 12 38
    $diff23 = DiffPixels $s2d $s3d
    Write-Output ("[2] 3D mode: chip blue px = {0}, diff(2D vs 3D) = {1}" -f $chipBlue, $diff23)
    if ($chipBlue -lt 800) { throw "3D toggle chip not active (chipBlue=$chipBlue)" }
    if ($diff23 -lt 2000) { throw "canvas did not change when entering 3D (diff=$diff23)" }

    # 3D 左键拖动旋转视角
    $cx = [int]($s3d.w / 2); $cy = [int]($s3d.h / 2)
    $lp1 = [IntPtr](($cy -shl 16) -bor ($cx -band 0xFFFF))
    $lp2 = [IntPtr]((($cy + 40) -shl 16) -bor (($cx + 70) -band 0xFFFF))
    $lp0 = [IntPtr]((10 -shl 16) -bor 10)
    [Td]::PostMessage($canvas, 0x0201, [IntPtr]1, $lp1) | Out-Null   # down
    Start-Sleep -Milliseconds 120
    [Td]::PostMessage($canvas, 0x0200, [IntPtr]1, $lp2) | Out-Null   # move
    Start-Sleep -Milliseconds 120
    [Td]::PostMessage($canvas, 0x0202, [IntPtr]0, $lp2) | Out-Null   # up
    Start-Sleep -Milliseconds 200
    [Td]::PostMessage($canvas, 0x0200, [IntPtr]0, $lp0) | Out-Null   # move to blank
    Start-Sleep -Milliseconds 400
    $srot = Snap $canvas
    $diffRot = DiffPixels $s3d $srot
    Write-Output ("[3] after rotate: diff = {0}" -f $diffRot)
    if ($diffRot -lt 500) { throw "3D rotate did not change the view (diff=$diffRot)" }

    # 双击空白复位(含 3D 视角复位)
    [Td]::PostMessage($canvas, 0x0203, [IntPtr]1, $lp0) | Out-Null   # WM_LBUTTONDBLCLK
    Start-Sleep -Milliseconds 600
    [Td]::PostMessage($canvas, 0x0200, [IntPtr]0, $lp0) | Out-Null
    Start-Sleep -Milliseconds 400
    $srst = Snap $canvas
    $diffRst = DiffPixels $s3d $srst
    Write-Output ("[4] after reset: diff(vs pre-rotate 3D) = {0}" -f $diffRst)
    if ($diffRst -gt 500) { throw "3D reset did not restore the view (diff=$diffRst)" }

    # 返回 2D, 画面应恢复(含角度圆弧)
    Post-LDown $canvas 284 25
    Start-Sleep -Milliseconds 500
    $s2d2 = Snap $canvas
    $diffBack = DiffPixels $s2d $s2d2
    $blue2d2 = Bluish $s2d2 45 ($s2d2.h - 30)
    Write-Output ("[5] back to 2D: diff = {0}, blue px = {1}" -f $diffBack, $blue2d2)
    if ($diffBack -gt 500) { throw "returning to 2D did not restore the view (diff=$diffBack)" }
    if ($blue2d2 -lt 200) { throw "angle arcs missing after returning to 2D (blue=$blue2d2)" }

    # 角度标注开关: 关闭后圆弧消失, 再开恢复(控制条 334..426, 12..38)
    Post-LDown $canvas 380 25
    Start-Sleep -Milliseconds 400
    $soff = Snap $canvas
    $blueOff = Bluish $soff 45 ($soff.h - 30)
    Write-Output ("[6] angles off: blue px = {0}" -f $blueOff)
    if ($blueOff -gt 120) { throw "angle arcs not hidden when toggled off (blue=$blueOff)" }
    Post-LDown $canvas 380 25
    Start-Sleep -Milliseconds 400
    $son = Snap $canvas
    $blueOn = Bluish $son 45 ($son.h - 30)
    Write-Output ("[7] angles on: blue px = {0}" -f $blueOn)
    if ($blueOn -lt 200) { throw "angle arcs not restored when toggled on (blue=$blueOn)" }

    Write-Output ""
    Write-Output "===== 3D PREVIEW + ANGLE ARCS TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
