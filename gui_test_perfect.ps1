# gui_test_perfect.ps1 - iterative adjustment until qualified + export (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Pf {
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
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 2048; [Pf]::GetWindowText($h, $s, 2048) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 262144; [Pf]::SendMessageSb($h, 0x000D, [IntPtr]262144, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Pf]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Pf+EnumProc]{ param($h, $l)
            if ([Pf]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Pf]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Pf]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Pf+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Pf]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

# 生成往返测试工程文件
$proj = Join-Path $env:LOCALAPPDATA 'EP4MP\工程往返测试.ecppfm'
$pt = Start-Process -FilePath $exe -ArgumentList '--projecttest' -Wait -PassThru
if ($pt.ExitCode -ne 0) { throw "projecttest failed: $($pt.ExitCode)" }

$perfectProj = Join-Path $PSScriptRoot 'perfect_export_test.ecppfm'
$perfectCsv = Join-Path $PSScriptRoot 'perfect_export_test.csv'
$perfectProj2 = Join-Path $PSScriptRoot 'perfect_export_test2.ecppfm'
$perfectCsv2 = Join-Path $PSScriptRoot 'perfect_export_test2.csv'
Remove-Item $perfectProj, $perfectCsv, $perfectProj2, $perfectCsv2 -ErrorAction SilentlyContinue
# 备份并清空已知点库(保证 known sync 检查的确定性)
$libDir = Join-Path $env:LOCALAPPDATA 'EP4MP'
$libFile = Join-Path $libDir '已知点库.txt'
$libBak = $null
if (Test-Path $libFile) { $libBak = [System.IO.File]::ReadAllBytes($libFile) }
if (-not (Test-Path $libDir)) { New-Item -ItemType Directory -Path $libDir | Out-Null }
[System.IO.File]::WriteAllText($libFile, "", (New-Object System.Text.UTF8Encoding $true))

$p = Start-Process -FilePath $exe -PassThru
$main = [IntPtr]::Zero
$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.ElapsedMilliseconds -lt 10000) { $p.Refresh(); $main = $p.MainWindowHandle; if ($main -ne [IntPtr]::Zero) { break }; Start-Sleep -Milliseconds 200 }
try {
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
    # 打开内置终端
    [Pf]::PostMessage($main, 0x0111, [IntPtr]1009, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseTerminalDlg' $p.Id
    Start-Sleep -Milliseconds 300
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $out = $edits[0].h; $inp = $edits[1].h
    function Run-Cmd([string]$cmdline) {
        [Pf]::SendMessageStr($inp, 0x000C, [IntPtr]::Zero, $cmdline) | Out-Null
        [Pf]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 700
    }
    Write-Output "[1] terminal opened"
    Run-Cmd ("open `"" + $proj + "`"")
    $txt = Get-EditText $out
    if ($txt.IndexOf('已打开工程') -lt 0) { throw "open failed: $txt" }
    Run-Cmd "standard 4"      # 一级导线: K=1/11557 > 1/14000 -> 超限, 触发迭代修正
    Run-Cmd "errorpct 0"      # 无误差模式: 修正数据严格闭合(fβ=0, K=1/∞)
    $txt = Get-EditText $out
    if ($txt.IndexOf('已设为: 0') -lt 0) { throw "errorpct 0 failed: $txt" }
    Run-Cmd ("perfect `"" + $perfectProj + "`"")
    $txt = Get-EditText $out
    Write-Output "[2] perfect command output tail:"
    ($txt -split "`r`n") | Select-Object -Last 3 | ForEach-Object { Write-Output ("    " + $_) }
    if ($txt.IndexOf('迭代精算完成') -lt 0) { throw "perfect did not complete: $txt" }
    if ($txt -notmatch '第 2 轮合格|第 1 轮合格') { throw "unexpected iteration count: $txt" }
    Write-Output "[3] iteration completed and qualified"
    if (-not (Test-Path $perfectProj)) { throw "perfect project file not exported" }
    if (-not (Test-Path $perfectCsv)) { throw "perfect CSV not exported" }
    $csv = Get-Content $perfectCsv -Encoding UTF8 -Raw
    if ($csv.IndexOf('导线点成果') -lt 0 -or $csv -notmatch '2569\.5\d\d') { throw "CSV content wrong" }
    Write-Output "[4] perfect project + CSV exported and verified"
    # 记录表(XLSX)结构校验: 整表必须只有 19 个 row 元素, 单元格列号升序,
    # 无重复合并区(重复行号/乱序单元格会被 Excel 打开时当作损坏删除)
    $perfectXlsx = Join-Path $PSScriptRoot 'perfect_export_test_野外观测记录表.xlsx'
    if (-not (Test-Path $perfectXlsx)) { throw "perfect XLSX not exported" }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [System.IO.Compression.ZipFile]::OpenRead($perfectXlsx)
    try {
        $entry = $zip.GetEntry('xl/worksheets/sheet1.xml')
        if ($null -eq $entry) { throw "xlsx missing sheet1.xml" }
        $sr = New-Object System.IO.StreamReader($entry.Open(), [System.Text.Encoding]::UTF8)
        $sheet = $sr.ReadToEnd(); $sr.Close()
    } finally { $zip.Dispose() }
    $rowCount = ([regex]::Matches($sheet, '<row ')).Count
    if ($rowCount -ne 19) { throw "xlsx row count wrong: $rowCount (expect 19)" }
    $rowNums = [regex]::Matches($sheet, '<row r="([0-9]+)"') | ForEach-Object { $_.Groups[1].Value }
    if (($rowNums | Sort-Object -Unique).Count -ne 19) { throw "xlsx duplicate row numbers" }
    $badOrder = 0
    foreach ($m in [regex]::Matches($sheet, '<row[^>]*>(.*?)</row>')) {
        $cells = [regex]::Matches($m.Groups[1].Value, '<c r="([A-Z]+)[0-9]+"')
        $prev = 0
        foreach ($c in $cells) {
            $col = 0
            foreach ($ch in $c.Groups[1].Value.ToCharArray()) { $col = $col * 26 + ([int][char]$ch - 64) }
            if ($col -le $prev) { $badOrder++ }
            $prev = $col
        }
    }
    if ($badOrder -gt 0) { throw "xlsx out-of-order cells: $badOrder" }
    Write-Output "[4c] XLSX observation table verified (19 rows, ascending cells)"
    # 已知点坐标保持不变: 完美工程中 A、B 坐标应与原始输入一致(%.17g 浮点表示)
    $projTxt = Get-Content $perfectProj -Encoding UTF8 -Raw
    if ($projTxt -notmatch 'NAME A[\s\S]*?X 2507\.68[\s\S]*?Y 1215\.63') {
        throw "known point A coords changed in perfect project"
    }
    if ($projTxt -notmatch 'NAME B[\s\S]*?X 2644\.202[\s\S]*?Y 886\.210') {
        throw "known point B coords changed in perfect project"
    }
    Write-Output "[4b] known-point coordinates preserved (control condition)"
    # 重新打开完美工程并计算: 无误差模式下应严格闭合(fβ=0, K=1/∞), 各测站 2C/指标差均合限
    Run-Cmd ("open `"" + $perfectProj + "`"")
    Run-Cmd "compute"
    $txt = Get-EditText $out
    Start-Sleep -Milliseconds 300
    $st = Get-Text (Get-Children $main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    Write-Output "[5] recomputed status (zero-error): $st"
    if ($st.IndexOf('全部合格') -lt 0) { throw "perfect project not qualified on recompute: $st" }
    $fbe = "f$([char]0x03B2)=0"
    if ($st.IndexOf($fbe) -lt 0) { throw "zero-error mode: angle closure not zero: $st" }
    if ($st.IndexOf('K=1/∞') -lt 0) { throw "zero-error mode: K not infinite: $st" }
    Write-Output "[5] zero-error mode verified (fB=0, K=1/inf)"
    # 成果区报告: 2C 与指标差超限项均为 0(每个测站合限)
    Add-Type -AssemblyName UIAutomationClient
    Add-Type -AssemblyName UIAutomationTypes
    $re = (Get-Children $main | Where-Object { $_.cls -eq 'RICHEDIT50W' } | Select-Object -First 1).h
    $ae = [System.Windows.Automation.AutomationElement]::FromHandle($re)
    $vp = $ae.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $rep = $vp.Current.Value
    if ($rep.IndexOf('超限项: 0') -lt 0) { throw "per-station over-limit count not zero: $rep" }
    Write-Output "[5b] per-station 2C/index all within limits"
    # 随机误差百分比模式: errorpct 50 → 修正数据含限差 50% 幅度的随机误差, 仍全部合格且非 0 误差
    Run-Cmd "errorpct 50"
    Run-Cmd ("perfect `"" + $perfectProj2 + "`"")
    $txt = Get-EditText $out
    if ($txt.IndexOf('迭代精算完成') -lt 0) { throw "perfect(50%) did not complete: $txt" }
    Run-Cmd ("open `"" + $perfectProj2 + "`"")
    Run-Cmd "compute"
    $txt = Get-EditText $out
    Start-Sleep -Milliseconds 300
    $st = Get-Text (Get-Children $main | Where-Object { $_.cls -eq 'Static' } | Select-Object -First 1).h
    Write-Output "[5d] realistic-error status: $st"
    if ($st.IndexOf('全部合格') -lt 0) { throw "realistic project not qualified: $st" }
    if ($st.IndexOf('K=1/') -lt 0) { throw "relative closure missing: $st" }
    if ($st.IndexOf('K=1/∞') -ge 0) { throw "realistic mode still zero-error: $st" }
    Write-Output "[5d] realistic-error mode verified (qualified, non-zero closure)"
    # 已知点库比对: 库为空时, known sync 应报告全部已知点缺失
    Run-Cmd "known sync"
    $txt = Get-EditText $out
    if ($txt.IndexOf('库中缺失的已知点') -lt 0) { throw "known sync did not report missing: $txt" }
    Write-Output "[5c] known-point library sync check OK"
    [Pf]::PostMessage($dlg, 0x0111, [IntPtr]2, [IntPtr]::Zero) | Out-Null   # close terminal
    Start-Sleep -Milliseconds 300
    Write-Output ""
    Write-Output "===== ITERATIVE PERFECT ADJUSTMENT TEST PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    Remove-Item $perfectProj, $perfectCsv -ErrorAction SilentlyContinue
    Remove-Item $perfectProj2, $perfectCsv2 -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $PSScriptRoot 'perfect_export_test_野外观测记录表.xlsx') -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $PSScriptRoot 'perfect_export_test2_野外观测记录表.xlsx') -ErrorAction SilentlyContinue
    if ($null -ne $libBak) { [System.IO.File]::WriteAllBytes($libFile, $libBak) }
    else { Remove-Item $libFile -ErrorAction SilentlyContinue }
}
