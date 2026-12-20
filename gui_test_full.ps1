# =====================================================================
# gui_test_full.ps1 - FULL GUI end-to-end test (ASCII only)
# Enters the complete demo traverse (6 pts, 5 segments) via the real
# dialogs, clicks "compute", and verifies the results text.
# Usage: powershell -ExecutionPolicy Bypass -File gui_test_full.ps1
# =====================================================================
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found, run build.bat first' }

$OK_TXT = "$([char]0x786E)$([char]0x5B9A)"                      # OK button
$KNOWN_TXT = "$([char]0x5DF2)$([char]0x77E5)$([char]0x70B9)"    # known point radio
$AZCALC_TXT = "$([char]0x5750)$([char]0x6807)$([char]0x53CD)$([char]0x7B97)"  # zuo-biao-fan-suan radio
$FBB = "f$([char]0x03B2)"                                       # f-beta
$MU = "$([char]0x03BC)"                                          # mu
$COMPUTE_OK = "$([char]0x5E73)$([char]0x5DEE)$([char]0x5B8C)$([char]0x6210)"  # ping-cha-wan-cheng
$DMS237 = "237$([char]0xB0)59$([char]0x2032)30$([char]0x2033)"   # 237 deg 59 min 30 sec
$DMS046 = "046$([char]0xB0)45$([char]0x2032)24$([char]0x2033)"   # 046 deg 45 min 24 sec (report, padded)
$DMS46  = "46$([char]0xB0)45$([char]0x2032)24$([char]0x2033)"    # 46 deg 45 min 24 sec (live label, unpadded)
$ENDREF_TXT = "$([char]0x7EC8)$([char]0x8FB9)$([char]0x8D77)$([char]0x70B9)"   # zhong-bian-qi-dian
# 勾选框文字: ①后视盘左 / ②前视盘左 / ③前视盘右 / ④后视盘右 / 直接水平角β / 右角
$CHK_BACKL = "$([char]0x2460)$([char]0x540E)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
$CHK_FOREL = "$([char]0x2461)$([char]0x524D)$([char]0x89C6)$([char]0x76D8)$([char]0x5DE6)"
$CHK_FORER = "$([char]0x2462)$([char]0x524D)$([char]0x89C6)$([char]0x76D8)$([char]0x53F3)"
$CHK_BACKR = "$([char]0x2463)$([char]0x540E)$([char]0x89C6)$([char]0x76D8)$([char]0x53F3)"
$CHK_BETA = "$([char]0x76F4)$([char]0x63A5)$([char]0x6C34)$([char]0x5E73)$([char]0x89D2)$([char]0x03B2)"
$RAD_RIGHT = "$([char]0x53F3)$([char]0x89D2)"
$BETA229 = "229$([char]0xB0)30$([char]0x2032)40$([char]0x2033)"

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public class Ui2 {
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
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@

function Get-Text($h, [int]$cap = 512) { $s = New-Object System.Text.StringBuilder $cap; [Ui2]::GetWindowText($h, $s, $cap) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Ui2]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }

function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 5000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Ui2+EnumProc]{ param($h, $l)
            if ([Ui2]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Ui2]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Ui2]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for window class [$cls]"
}

function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Ui2+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Ui2]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}
function Click-Button($h) { [Ui2]::SendMessage($h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
function Set-Edit($h, [string]$v) { [Ui2]::SendMessageStr($h, 0x000C, [IntPtr]::Zero, $v) | Out-Null }

$script:main = [IntPtr]::Zero

# 设置一个导线点: 已知点需坐标+方位角(度/分/秒三栏), 中间点需后视盘左HR(三栏)
# 观测数据组前有勾选框, 录入前先点击勾选
function Set-Point([int]$idx, [string]$name, [bool]$known, [double]$x, [double]$y, [double]$h,
                   [string]$azD, [string]$azM, [string]$azS, [string]$hrD, [string]$hrM, [string]$hrS) {
    [Ui2]::PostMessage($script:main, 0x8001, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 22) { throw "point dialog edit count wrong: $($edits.Count)" }
    Set-Edit $edits[0].h $name
    if ($known) {
        $radio = $kids | Where-Object { $_.text -eq $KNOWN_TXT } | Select-Object -First 1
        Click-Button $radio.h
        Set-Edit $edits[1].h ([string]$x)
        Set-Edit $edits[2].h ([string]$y)
        Set-Edit $edits[3].h ([string]$h)
        if ($azD) { Set-Edit $edits[4].h $azD; Set-Edit $edits[5].h $azM; Set-Edit $edits[6].h $azS }
    }
    # 后视盘左 HR(度/分/秒三栏, 编辑框序号 7/8/9): 先勾选[①后视盘左]
    if ($hrD) {
        $chk = $kids | Where-Object { $_.text -eq $CHK_BACKL } | Select-Object -First 1
        Click-Button $chk.h
        Set-Edit $edits[7].h $hrD; Set-Edit $edits[8].h $hrM; Set-Edit $edits[9].h $hrS
    }
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 300
}

# 录入一条测段: 打开测站ABBA对话框, ②前视盘左 HR、③前视盘右 HR、HD、VD
# 注意: 首点(idx=0)对话框比其它点多两个"反算坐标"编辑框, 索引整体后移 2
function Set-Seg([int]$idx, [string]$hrD, [string]$hrM, [string]$hrS, [string]$hd, [string]$vd,
                 [string]$rD, [string]$rM, [string]$rS) {
    [Ui2]::PostMessage($script:main, 0x8002, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    if ($edits.Count -lt 37) { throw "station dialog edit count wrong: $($edits.Count)" }
    $o = 0
    if ($idx -eq 0) { $o = 2 }
    if ($hrD) {
        $chk = $kids | Where-Object { $_.text -eq $CHK_FOREL } | Select-Object -First 1
        Click-Button $chk.h
        Set-Edit $edits[13 + $o].h $hrD; Set-Edit $edits[14 + $o].h $hrM; Set-Edit $edits[15 + $o].h $hrS
    }
    if ($rD) {
        $chk = $kids | Where-Object { $_.text -eq $CHK_FORER } | Select-Object -First 1
        Click-Button $chk.h
        Set-Edit $edits[19 + $o].h $rD;  Set-Edit $edits[20 + $o].h $rM;  Set-Edit $edits[21 + $o].h $rS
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
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 300
}

# 补充某测站的④后视盘右 HR(度/分/秒三栏, 编辑框序号 25/26/27)
function Set-BackFaceR([int]$idx, [string]$d, [string]$m, [string]$s) {
    [Ui2]::PostMessage($script:main, 0x8001, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $chk = $kids | Where-Object { $_.text -eq $CHK_BACKR } | Select-Object -First 1
    Click-Button $chk.h
    Set-Edit $edits[25].h $d; Set-Edit $edits[26].h $m; Set-Edit $edits[27].h $s
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 300
}

# 设置测站为右角并录入直接水平角β(验证左/右角计算)
function Set-RightAngleBeta([int]$idx, [string]$d, [string]$m, [string]$s) {
    [Ui2]::PostMessage($script:main, 0x8001, [IntPtr]$idx, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $r = $kids | Where-Object { $_.text -eq $RAD_RIGHT } | Select-Object -First 1
    Click-Button $r.h
    $chk = $kids | Where-Object { $_.text -eq $CHK_BETA } | Select-Object -First 1
    Click-Button $chk.h
    Set-Edit $edits[34].h $d; Set-Edit $edits[35].h $m; Set-Edit $edits[36].h $s
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 300
}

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
    $script:procId = $p.Id
    if ($script:main -eq [IntPtr]::Zero) { throw 'main window not found' }
    Write-Output "[1] main window created"

    # 新建导线(6点; 新构建首次启动较慢, 失败时重试)
    [Ui2]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    $form = $null
    for ($try = 0; $try -lt 4 -and $null -eq $form; $try++) {
        try { $form = Find-Window 'TraverseInputForm' $p.Id 3000 }
        catch { Start-Sleep -Milliseconds 500; [Ui2]::PostMessage($script:main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null }
    }
    if ($null -eq $form) { throw 'new traverse dialog did not appear' }
    $kids = Get-Children $form
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    Set-Edit $edits[0].h "6"
    $ok = $kids | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1
    Click-Button $ok.h
    Start-Sleep -Milliseconds 400
    Write-Output "[2] traverse of 6 points created"

    # 已知点 A(使用"坐标反算"功能: 输入起始边终点坐标自动反算 α起)
    [Ui2]::PostMessage($script:main, 0x8001, [IntPtr]0, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    Set-Edit $edits[0].h "A"
    Click-Button ($kids | Where-Object { $_.text -eq $KNOWN_TXT } | Select-Object -First 1).h
    Set-Edit $edits[1].h "2507.687"; Set-Edit $edits[2].h "1215.630"; Set-Edit $edits[3].h "50.000"
    Click-Button ($kids | Where-Object { $_.text -eq $AZCALC_TXT } | Select-Object -First 1).h
    # 按 α起=237°59′30″、边长 100m 精确计算起始边终点坐标(避免取整引入秒级误差)
    $azDeg = 237.0 + 59.0 / 60.0 + 30.0 / 3600.0
    $azRad = $azDeg * [Math]::PI / 180.0
    $x2 = [Math]::Round(2507.687 + 100.0 * [Math]::Sin($azRad), 5)
    $y2 = [Math]::Round(1215.630 + 100.0 * [Math]::Cos($azRad), 5)
    Set-Edit $edits[7].h ([string]$x2); Set-Edit $edits[8].h ([string]$y2)
    Start-Sleep -Milliseconds 300
    $kids2 = Get-Children $dlg     # 重新枚举以读取实时反算结果标签
    $azlbl = $kids2 | Where-Object { $_.cls -eq 'Static' -and $_.text.IndexOf($DMS237) -ge 0 } | Select-Object -First 1
    if ($null -eq $azlbl) { throw "live azimuth calculation label missing" }
    Write-Output "[3] point A configured via coordinate-based azimuth calc (live label shows 237 59 30)"
    Click-Button ($kids2 | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 300
    # 中间点 T1~T4(后视盘左HR, 度/分/秒)
    Set-Point 1 "T1" $false 0 0 0 $null $null $null "0" "0" "0"
    Set-Point 2 "T2" $false 0 0 0 $null $null $null "45" "30" "0"
    Set-Point 3 "T3" $false 0 0 0 $null $null $null "300" "10" "20"
    Set-Point 4 "T4" $false 0 0 0 $null $null $null "10" "0" "0"
    Write-Output "[4] points T1~T4 configured (back-sight face-left HR)"
    # 已知点 B(使用"坐标反算"功能: 输入终边起点坐标自动反算 α终)
    [Ui2]::PostMessage($script:main, 0x8001, [IntPtr]5, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraversePointDlg' $script:procId
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    Set-Edit $edits[0].h "B"
    Click-Button ($kids | Where-Object { $_.text -eq $KNOWN_TXT } | Select-Object -First 1).h
    Set-Edit $edits[1].h "2644.252"; Set-Edit $edits[2].h "886.171"; Set-Edit $edits[3].h "50.032"
    Click-Button ($kids | Where-Object { $_.text -eq $AZCALC_TXT } | Select-Object -First 1).h
    # 按 α终=46°45′24″、边长 100m 反推终边起点坐标(6 位小数, 反算方位角与原直接输入一致)
    $azDeg = 46.0 + 45.0 / 60.0 + 24.0 / 3600.0
    $azRad = $azDeg * [Math]::PI / 180.0
    $x1 = [Math]::Round(2644.252 - 100.0 * [Math]::Sin($azRad), 6)
    $y1 = [Math]::Round(886.171 - 100.0 * [Math]::Cos($azRad), 6)
    Set-Edit $edits[7].h ([string]$x1); Set-Edit $edits[8].h ([string]$y1)
    Start-Sleep -Milliseconds 300
    $kids2 = Get-Children $dlg   # 重新枚举以读取实时反算结果标签
    $azlbl = $kids2 | Where-Object { $_.cls -eq 'Static' -and $_.text.IndexOf($DMS46) -ge 0 } | Select-Object -First 1
    if ($null -eq $azlbl) { throw "live end-azimuth calc label missing" }
    Write-Output ("[5] point B configured via coordinate-based end azimuth calc (live label: " + $azlbl.text + ")")
    Click-Button ($kids2 | Where-Object { $_.text -eq $OK_TXT } | Select-Object -First 1).h
    Start-Sleep -Milliseconds 300

    # 测段观测数据(前视盘左HR 度/分/秒 + HD + VD; 测段1 增加盘右HR 验证半测回取平均)
    Set-Seg 0 "237" "59" "30" "225.853" "-3.215"
    Set-Seg 1 "99" "1" "8"  "139.032" "-1.576" "279" "1" "14"
    Set-Seg 2 "213" "15" "40" "172.571" "4.215"
    Set-Seg 3 "71" "40" "20" "100.074" "-2.451"
    Set-Seg 4 "140" "29" "20" "102.485" "3.027"
    # T1 补充后视盘右 HR(180°00′02″)
    Set-BackFaceR 1 "180" "0" "2"
    # T4 设为"右角"并录入直接水平角 β右 = 229°30′40″ (= 360° − 130°29′20″), 验证左右角计算
    Set-RightAngleBeta 4 "229" "30" "40"
    Write-Output "[6] all 5 segments entered (seg1+T1 face-right, T4 right-angle 229 30 40)"

    # 平差计算
    [Ui2]::PostMessage($script:main, 0x0111, [IntPtr]1002, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Seconds 1
    $st = Get-Text (Get-Children $script:main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    if ($st.IndexOf($COMPUTE_OK) -lt 0) { throw "compute status unexpected: $st" }
    Write-Output "[7] compute clicked, status: $st"

    # 读取成果文本并校验关键结果(EDIT 控件跨进程读取需用 UI Automation)
    Add-Type -AssemblyName UIAutomationClient
    Add-Type -AssemblyName UIAutomationTypes
    $resEdit = (Get-Children $script:main | Where-Object { $_.cls -eq 'Edit' -or $_.cls -eq 'RICHEDIT50W' } | Select-Object -First 1).h
    $ae = [System.Windows.Automation.AutomationElement]::FromHandle($resEdit)
    $res = $null
    try {
        # 富文本控件: 文本通过 ValuePattern 读取
        $vp = $ae.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
        $res = $vp.Current.Value
    } catch {
        $res = $ae.Current.Name   # 普通只读 EDIT 通过 UIA Name 读取
    }
    $fxm = [regex]::Match($res, 'fx = [^\r\n]*')
    $fym = [regex]::Match($res, 'fy = [^\r\n]*')
    $azm = [regex]::Match($res, '起始边方位角[^\r\n]*')
    Write-Output ("    report: " + $azm.Value)
    Write-Output ("    report: " + $fxm.Value + ", " + $fym.Value)
    $checks = @(
        @('f-beta = +16', "$FBB = +16"),
        @('azimuth T4->B 046 45 24', "046$([char]0xB0)45$([char]0x2032)24$([char]0x2033)"),
        @('fx line', 'fx = '),
        @('relative K 1/578x', '1/578'),
        @('T1 coord X', '2316.201'),
        @('T1 H', '46.795'),
        @('unit weight mu', "$MU = "),
        @('mu value 18.6', '18.6 mm'),
        @('end check 0.000', '0.000'),
        @('azimuth from coord calc in report', '2571.407'),
        @('end azimuth calc marker in report', $ENDREF_TXT),
        @('half-set betaL T1', "099$([char]0xB0)01$([char]0x2032)08$([char]0x2033)"),
        @('half-set betaR T1', "099$([char]0xB0)01$([char]0x2032)12$([char]0x2033)"),
        @('mean beta T1', "099$([char]0xB0)01$([char]0x2032)10$([char]0x2033)"),
        @('2C table', '2C'),
        @('T4 right angle 229 30 40', $BETA229),
        @('right-angle marker', "$([char]0x53F3)$([char]0x89D2)")
    )
    $failed = @()
    foreach ($c in $checks) {
        if ($res.IndexOf($c[1]) -lt 0) { $failed += $c[0] }
    }
    if ($failed.Count -gt 0) {
        Set-Content -Path (Join-Path $PSScriptRoot 'debug_results.txt') -Value $res -Encoding UTF8
        throw "results missing: $($failed -join ', ')"
    }
    Write-Output ("    actual closure: " + $fxm.Value + ", " + $fym.Value)
    Write-Output "[8] results verified in GUI: fB=+16'', K=1/5785, T1=(2316.201, ..., 46.795), mu=18.6mm, end-check=0.000, half-set/2C table OK"

    Write-Output ""
    Write-Output "===== FULL GUI END-TO-END TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
