# gui_test_csv.ps1 - adjusted-data CSV export + red/green verdict colors (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Cv {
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
    public const int WM_USER = 0x0400;
    public const int EM_GETCHARFORMAT = WM_USER + 58;
    public const int EM_FINDTEXT = WM_USER + 73;
    public const int EM_SETSEL = 0x00B1;
    public const int FR_DOWN = 0x0001;
    public const int SCF_SELECTION = 0x0001;
    public const int CFM_COLOR = 0x40000000;
    public const int CFM_BOLD = 0x00000001;
    public const int CFE_BOLD = 0x00000001;
    public const int LF_FACESIZE = 32;
    [StructLayout(LayoutKind.Sequential)] public struct CHARRANGE { public int cpMin; public int cpMax; }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    public struct FINDTEXTEXW {
        public CHARRANGE chrg;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=64)] public string lpstrText;
        public CHARRANGE chrgText;
    }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    public struct CHARFORMAT2W {
        public int cbSize; public int dwMask; public int dwEffects; public int yHeight;
        public int yOffset; public int crTextColor; public byte bCharSet; public byte bPitchAndFamily;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=32)] public string szFaceName;
        public short wWeight; public short sSpacing; public int crBackColor; public int lcid;
        public int dwReserved; public short sStyle; public short wKerning; public byte bUnderlineType;
        public byte bAnimation; public byte bRevAuthor; public byte bReserved1;
    }
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Cv]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 262144; [Cv]::SendMessageSb($h, 0x000D, [IntPtr]262144, $s) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Cv]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Find-Window([string]$cls, [int]$procId, [int]$timeoutMs = 6000) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        $script:hit = [IntPtr]::Zero
        $cb = [Cv+EnumProc]{ param($h, $l)
            if ([Cv]::IsWindowVisible($h)) {
                [uint32]$wpid = 0; [Cv]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
                if ($wpid -eq $procId -and (Get-Class $h) -eq $cls) { $script:hit = $h; return $false }
            }
            return $true
        }
        [Cv]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
        if ($script:hit -ne [IntPtr]::Zero) { return $script:hit }
        Start-Sleep -Milliseconds 100
    }
    throw "timeout waiting for [$cls]"
}
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Cv+EnumProc]{ param($w, $l) $list.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Cv]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

# 生成往返测试工程文件
$proj = Join-Path $env:LOCALAPPDATA 'EP4MP\工程往返测试.ecppfm'
$pt = Start-Process -FilePath $exe -ArgumentList '--projecttest' -Wait -PassThru
if ($pt.ExitCode -ne 0) { throw "projecttest failed: $($pt.ExitCode)" }

$csvOut = Join-Path $PSScriptRoot 'csv_export_test.csv'
Remove-Item $csvOut -ErrorAction SilentlyContinue
$env:EP4MP_COLOR_DEBUG = '1'
$env:EP4MP_DEBUG_DIR = $PSScriptRoot
Remove-Item (Join-Path $PSScriptRoot 'color_debug.txt') -ErrorAction SilentlyContinue

$p = Start-Process -FilePath $exe -PassThru
$main = [IntPtr]::Zero
$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.ElapsedMilliseconds -lt 10000) { $p.Refresh(); $main = $p.MainWindowHandle; if ($main -ne [IntPtr]::Zero) { break }; Start-Sleep -Milliseconds 200 }
try {
    if ($main -eq [IntPtr]::Zero) { throw 'main window not found' }
    # 打开内置终端
    [Cv]::PostMessage($main, 0x0111, [IntPtr]1009, [IntPtr]::Zero) | Out-Null
    $dlg = Find-Window 'TraverseTerminalDlg' $p.Id
    Start-Sleep -Milliseconds 300
    $kids = Get-Children $dlg
    $edits = @($kids | Where-Object { $_.cls -eq 'Edit' })
    $out = $edits[0].h; $inp = $edits[1].h
    function Run-Cmd([string]$cmdline) {
        [Cv]::SendMessageStr($inp, 0x000C, [IntPtr]::Zero, $cmdline) | Out-Null
        [Cv]::PostMessage($dlg, 0x0111, [IntPtr]1, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 600
    }
    Write-Output "[1] terminal opened"
    Run-Cmd ("open `"" + $proj + "`"")
    Run-Cmd "standard 4"          # 一级导线: K=1/11557 > 1/14000 -> 超限(红), fB=16 < 20 -> 合格(绿)
    Run-Cmd "compute"
    $txt = Get-EditText $out
    if ($txt.IndexOf('平差计算完成') -lt 0) { throw "compute failed: $txt" }
    Write-Output "[2] compute done with grade-1 standard"
    Run-Cmd ("savecsv `"" + $csvOut + "`"")
    $txt = Get-EditText $out
    if ($txt.IndexOf('已保存') -lt 0) { throw "savecsv failed: $txt" }
    Write-Output "[3] CSV saved via terminal"
    [Cv]::PostMessage($dlg, 0x0111, [IntPtr]2, [IntPtr]::Zero) | Out-Null   # IDCANCEL close
    Start-Sleep -Milliseconds 300
    # 校验 CSV 内容
    $csv = Get-Content $csvOut -Encoding UTF8 -Raw
    Write-Output ("    csv chars={0}" -f $csv.Length)
    if ($csv.IndexOf('导线点成果') -lt 0) { throw "CSV missing point section" }
    if ($csv.IndexOf('2316.185') -lt 0) { throw "CSV missing adjusted T1 X" }
    if ($csv.IndexOf('46.795') -lt 0) { throw "CSV missing adjusted T1 H" }
    if ($csv.IndexOf('测站角成果') -lt 0) { throw "CSV missing angle section" }
    if ($csv.IndexOf('超限') -lt 0) { throw "CSV missing over-limit verdict" }
    Write-Output "[4] CSV content verified (points/angles/verdict)"
    # 校验成果区富文本颜色(应用侧自检文件: 超限! -> 红, 合格 -> 绿)
    $dbgFile = Join-Path $PSScriptRoot 'color_debug.txt'
    if (-not (Test-Path $dbgFile)) { throw "color_debug.txt missing" }
    $dbg = Get-Content $dbgFile -Raw
    Write-Output ("    app color self-check: " + $dbg.Trim())
    if ($dbg -notmatch 'red=1973960') { throw "over-limit text not red: $dbg" }
    if ($dbg -notmatch 'green=3968000') { throw "within-limit text not green: $dbg" }
    Write-Output "[5] verdict colors verified (red/green)"
    Write-Output ""
    Write-Output "===== CSV EXPORT + COLOR TEST PASSED ====="
}
finally {
    Remove-Item Env:EP4MP_COLOR_DEBUG -ErrorAction SilentlyContinue
    Remove-Item Env:EP4MP_DEBUG_DIR -ErrorAction SilentlyContinue
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
    Remove-Item $csvOut -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $PSScriptRoot 'color_debug.txt') -ErrorAction SilentlyContinue
}
