# excel_open_check.ps1 - open generated xlsx in real Excel, verify no cell deletion
$ErrorActionPreference = 'Stop'
$x = Join-Path $PSScriptRoot '用户工程_实测_完美_野外观测记录表.xlsx'
$xl = New-Object -ComObject Excel.Application
$xl.Visible = $false
$xl.DisplayAlerts = $false
try {
    $wb = $xl.Workbooks.Open($x)
    $ws = $wb.Worksheets.Item(1)
    $checks = @('A1','M1','Y1','A2','M2','Y2','A7','M7','Y7','A13','M13','Y13','A5','M5','Y5','A6','M6','Y6','A15','M15','Y15','A17','M17','Y17','A19','M19','Y19')
    $missing = @()
    foreach ($ref in $checks) {
        $v = $ws.Range($ref).Text
        if ([string]::IsNullOrEmpty($v)) { $missing += $ref }
    }
    Write-Output "checked cells: $($checks.Count), empty: $($missing.Count)"
    if ($missing.Count -gt 0) { Write-Output ("EMPTY: " + ($missing -join ', ')); throw "cells deleted by Excel" }
    Write-Output "sample A1 = $($ws.Range('A1').Text)"
    Write-Output "sample M1 = $($ws.Range('M1').Text)"
    Write-Output "sample Y1 = $($ws.Range('Y1').Text)"
    Write-Output "sample C5 = $($ws.Range('C5').Text), I5 = $($ws.Range('I5').Text), J5 = $($ws.Range('J5').Text)"
    Write-Output "sample O5 = $($ws.Range('O5').Text), U5 = $($ws.Range('U5').Text), V5 = $($ws.Range('V5').Text)"
    Write-Output "sample AA5 = $($ws.Range('AA5').Text), AG5 = $($ws.Range('AG5').Text), AH5 = $($ws.Range('AH5').Text)"
    Write-Output "sample J15 = $($ws.Range('J15').Text), V15 = $($ws.Range('V15').Text), AH15 = $($ws.Range('AH15').Text)"
    Write-Output "sample J17 = $($ws.Range('J17').Text), V17 = $($ws.Range('V17').Text), AH17 = $($ws.Range('AH17').Text)"
    Write-Output "===== EXCEL OPEN CHECK PASSED: all 3 station groups intact ====="
    $wb.Close($false)
}
finally {
    $xl.Quit()
    [System.Runtime.Interopservices.Marshal]::ReleaseComObject($xl) | Out-Null
}
