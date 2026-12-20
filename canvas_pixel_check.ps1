# canvas_pixel_check.ps1 - verify the traverse is actually painted (ASCII only)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Px {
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
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    public struct RECT { public int L, T, R, B; }
}
"@
[Px]::SetProcessDPIAware() | Out-Null
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Px]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Px]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }

$p = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds 1
try {
    $main = $p.MainWindowHandle
    # 新建 6 点导线
    [Px]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 700
    $script:hit = [IntPtr]::Zero
    $cb = [Px+EnumProc]{ param($h, $l)
        if ([Px]::IsWindowVisible($h)) {
            [uint32]$wpid = 0; [Px]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
            if ($wpid -eq $p.Id -and (Get-Class $h) -eq 'TraverseInputForm') { $script:hit = $h; return $false }
        }
        return $true
    }
    [Px]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
    $form = $script:hit
    $kids = New-Object System.Collections.Generic.List[object]
    $cb2 = [Px+EnumProc]{ param($w, $l) $kids.Add([pscustomobject]@{ h = $w; cls = (Get-Class $w); text = (Get-Text $w) }); return $true }
    [Px]::EnumChildWindows($form, $cb2, [IntPtr]::Zero) | Out-Null
    $ed = $kids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1
    [Px]::SendMessageStr($ed.h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    $ok = $kids | Where-Object { $_.text -eq "$([char]0x786E)$([char]0x5B9A)" } | Select-Object -First 1
    [Px]::SendMessage($ok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 600

    # 找画布
    $kids = New-Object System.Collections.Generic.List[object]
    [Px]::EnumChildWindows($main, $cb2, [IntPtr]::Zero) | Out-Null
    $canvas = ($kids | Where-Object { $_.cls -eq 'StationDiagramCtrl' } | Select-Object -First 1).h
    $r = New-Object Px+RECT
    [Px]::GetWindowRect($canvas, [ref]$r) | Out-Null
    $cw = $r.R - $r.L; $ch = $r.B - $r.T
    Write-Output ("canvas {0}x{1}" -f $cw, $ch)

    # 屏幕抓取画布区域(程序为 DPI 感知, 脚本也已设置 DPI 感知, 坐标为物理像素)
    $bmp = New-Object System.Drawing.Bitmap($cw, $ch)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($r.L, $r.T, 0, 0, (New-Object System.Drawing.Size($cw, $ch)))
    $g.Dispose()
    Write-Output "screen capture done"

    # 分析像素: 统计"深色"像素(B<150), 并给出按行分布
    $data = $bmp.LockBits((New-Object System.Drawing.Rectangle(0,0,$cw,$ch)),
        [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object byte[] ($data.Stride * $ch)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $bmp.UnlockBits($data)
    $bmp.Save((Join-Path $PSScriptRoot 'canvas_dump.png'))
    $bmp.Dispose()

    $rowCounts = New-Object int[] $ch
    $total = 0
    for ($y = 0; $y -lt $ch; $y++) {
        $c = 0
        for ($x = 0; $x -lt $cw; $x++) {
            $b = $bytes[$y * $data.Stride + $x * 4]
            if ($b -lt 150) { $c++ }
        }
        $rowCounts[$y] = $c
        $total += $c
    }
    Write-Output ("total dark pixels: $total")
    Write-Output "top rows by dark pixel count (y:count):"
    $top = New-Object System.Collections.Generic.List[int]
    for ($y = 0; $y -lt $ch; $y++) { $top.Add($y) }
    $sorted = $top | Sort-Object { -$rowCounts[$_] } | Select-Object -First 8
    foreach ($y in $sorted) { Write-Output ("  y={0}: {1}" -f $y, $rowCounts[$y]) }
    # 判定: 若中部(60..ch-60)存在 >200 深色像素的行, 说明导线已绘制
    $middleMax = 0
    for ($y = 60; $y -lt ($ch - 60); $y++) { if ($rowCounts[$y] -gt $middleMax) { $middleMax = $rowCounts[$y] } }
    Write-Output ("max dark count in middle band: $middleMax")
    if ($middleMax -gt 200 -and $total -gt 2500) {
        Write-Output "RESULT: traverse IS painted"
    } else {
        Write-Output "RESULT: traverse NOT painted (canvas empty or only texts)"
    }
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
