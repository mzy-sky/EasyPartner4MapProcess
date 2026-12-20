# ui_structure_check.ps1 - verify the industrial-style UI structure (ASCII only)
# Checks: menu bar present, tree populated, 3 tabs, bottom buffer, command line works.
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'bin\EP4MP.exe'
if (-not (Test-Path $exe)) { throw 'EP4MP.exe not found' }
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public class Us {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageStr(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")]
    public static extern IntPtr SendMessageSb(IntPtr h, uint m, IntPtr w, StringBuilder l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
}
"@
function Get-Text($h) { $s = New-Object System.Text.StringBuilder 512; [Us]::GetWindowText($h, $s, 512) | Out-Null; $s.ToString() }
function Get-Class($h) { $s = New-Object System.Text.StringBuilder 256; [Us]::GetClassName($h, $s, 256) | Out-Null; $s.ToString() }
function Get-EditText($h) { $s = New-Object System.Text.StringBuilder 4096; [Us]::SendMessageSb($h, 0x000D, [IntPtr]4096, $s) | Out-Null; $s.ToString() }
function Get-Children($h) {
    $list = New-Object System.Collections.Generic.List[object]
    $cb = [Us+EnumProc]{ param($w, $l)
        $s = New-Object System.Text.StringBuilder 256; [Us]::GetClassName($w, $s, 256) | Out-Null
        $list.Add([pscustomobject]@{ h = $w; cls = $s.ToString(); text = (Get-Text $w); id = [Us]::GetDlgCtrlID($w) })
        return $true
    }
    [Us]::EnumChildWindows($h, $cb, [IntPtr]::Zero) | Out-Null
    return $list
}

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
    $kids = Get-Children $main

    # 1) menu bar
    $menu = [Us]::GetMenu($main)
    if ($menu -eq [IntPtr]::Zero) { throw 'menu bar missing' }
    $cnt = [Us]::GetMenuItemCount($menu)
    Write-Output "[1] menu bar OK: $cnt top-level menus (expect 5: file/view/calc/tools/help)"
    if ($cnt -lt 5) { throw "expected >=5 menus, got $cnt" }

    # 2) tree + tabs + buffer + command edit present
    $tree = $kids | Where-Object { $_.cls -eq 'SysTreeView32' } | Select-Object -First 1
    $tabs = $kids | Where-Object { $_.cls -eq 'SysTabControl32' } | Select-Object -First 1
    if ($null -eq $tree) { throw 'tree view missing' }
    if ($null -eq $tabs) { throw 'tab control missing' }
    Write-Output "[2] left tree + view tabs present"

    # 3) tabs count = 3
    $tc = [int][Us]::SendMessage($tabs.h, 0x1304, [IntPtr]::Zero, [IntPtr]::Zero)  # TCM_GETITEMCOUNT
    Write-Output "[3] tab count = $tc (expect 3)"
    if ($tc -ne 3) { throw "expected 3 tabs, got $tc" }

    # 4) create 6-point traverse -> tree should contain point nodes
    [Us]::PostMessage($main, 0x0111, [IntPtr]1001, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
    $formKids = $null
    $cbF = [Us+EnumProc]{ param($h, $l)
        if ([Us]::IsWindowVisible($h)) { return $true } else { return $true }
    }
    $hit = [IntPtr]::Zero
    $cbW = [Us+EnumProc]{ param($h, $l)
        $c = New-Object System.Text.StringBuilder 256; [Us]::GetClassName($h, $c, 256) | Out-Null
        if ($c.ToString() -eq 'TraverseInputForm') { $script:hitF = $h; return $false }
        return $true
    }
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class Us2 {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
}
"@
    $script:hitF = [IntPtr]::Zero
    $cbW2 = [Us2+EnumProc]{ param($h, $l)
        $c = New-Object System.Text.StringBuilder 256; [Us]::GetClassName($h, $c, 256) | Out-Null
        if ($c.ToString() -eq 'TraverseInputForm' -and [Us2]::IsWindowVisible($h)) { $script:hitF = $h; return $false }
        return $true
    }
    [Us2]::EnumWindows($cbW2, [IntPtr]::Zero) | Out-Null
    if ($script:hitF -eq [IntPtr]::Zero) { throw 'new traverse dialog did not appear' }
    $fkids = Get-Children $script:hitF
    $fed = $fkids | Where-Object { $_.cls -eq 'Edit' } | Select-Object -First 1
    [Us]::SendMessageStr($fed.h, 0x000C, [IntPtr]::Zero, "6") | Out-Null
    $fok = $fkids | Where-Object { $_.cls -eq 'Button' -and $_.text -eq "$([char]0x786E)$([char]0x5B9A)" } | Select-Object -First 1
    [Us]::SendMessage($fok.h, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
    $kids2 = Get-Children $main
    $tree2 = $kids2 | Where-Object { $_.cls -eq 'SysTreeView32' } | Select-Object -First 1
    $tcnt = [int][Us]::SendMessage($tree2.h, 0x1105, [IntPtr]::Zero, [IntPtr]::Zero)  # TVM_GETCOUNT
    Write-Output "[4] tree nodes after new traverse = $tcnt (expect >= 7: root+6 points)"
    if ($tcnt -lt 7) { throw "tree not populated: $tcnt" }

    # 5) bottom buffer + command line
    $buffer = $kids2 | Where-Object { $_.id -eq 1023 } | Select-Object -First 1
    $cmd = $kids2 | Where-Object { $_.id -eq 1025 } | Select-Object -First 1
    if ($null -eq $buffer) { throw 'bottom buffer (ID 1023) missing' }
    if ($null -eq $cmd) { throw 'command edit (ID 1025) missing' }
    Write-Output "[5] fixed bottom buffer + command line present"

    # 5b) CAD status bar panels (1028..1031) with captions
    $pn = $kids2 | Where-Object { $_.id -eq 1029 } | Select-Object -First 1
    if ($null -eq $pn) { throw 'status panel (ID 1029) missing' }
    $pnText = Get-Text $pn.h
    Write-Output "[5b] CAD status panels present (standard panel: $pnText)"
    if ($pnText.IndexOf("$([char]0x6807)$([char]0x51C6)") -lt 0) { throw 'standard panel caption unexpected' }
    # Ribbon toolbar: >= 9 icon buttons (8 core + detail points)
    $rbtns = @($kids2 | Where-Object { $_.cls -eq 'Button' })
    if ($rbtns.Count -lt 9) { throw "ribbon buttons missing: $($rbtns.Count)" }
    Write-Output "[5c] ribbon toolbar has $($rbtns.Count) buttons"

    # 6) command execution: type 'status' into the command line and press Enter
    [Us]::SendMessageStr($cmd.h, 0x000C, [IntPtr]::Zero, "status") | Out-Null
    [Us]::SendMessage($cmd.h, 0x0100, [IntPtr]0x0D, [IntPtr]::Zero) | Out-Null   # WM_KEYDOWN VK_RETURN
    Start-Sleep -Milliseconds 600
    $bufText = Get-EditText $buffer.h
    Write-Output "[6] buffer after 'status': $($bufText.Length) chars"
    if ($bufText.IndexOf('> status') -lt 0) { throw 'command echo missing in buffer' }

    # 7) command 'view' switches tabs: run 'view log', check log edit visible
    $viewLogCmd = "view $([char]0x65E5)$([char]0x5FD7)"   # view ri-zhi
    [Us]::SendMessageStr($cmd.h, 0x000C, [IntPtr]::Zero, $viewLogCmd) | Out-Null
    [Us]::SendMessage($cmd.h, 0x0100, [IntPtr]0x0D, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
    $kids3 = Get-Children $main
    $logView = $kids3 | Where-Object { $_.id -eq 1022 } | Select-Object -First 1
    if ($null -eq $logView -or -not [Us]::IsWindowVisible($logView.h)) { throw 'log view not shown after view command' }
    Write-Output "[7] command 'view' switches tabs OK"

    Write-Output ""
    Write-Output "===== UI STRUCTURE CHECK PASSED ====="
}
finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}
