# patch_crc.ps1 - write the real CRC32 of an exe into its embedded "CRC:00000000"
# integrity slot (self-integrity check against patching). Run after link, before sign.
# Usage: powershell -ExecutionPolicy Bypass -File tools\patch_crc.ps1 bin\EP4MP.exe
param([Parameter(Mandatory=$true)][string]$Exe)
$ErrorActionPreference = 'Stop'
$path = (Resolve-Path $Exe).Path
if (-not (Test-Path $path)) { throw "file not found: $Exe" }

$full = [System.IO.File]::ReadAllBytes($path)
$marker = [System.Text.Encoding]::ASCII.GetBytes('CRC:')
$idx = -1
for ($i = 0; $i -le $full.Length - $marker.Length; $i++) {
    $m = $true
    for ($j = 0; $j -lt $marker.Length; $j++) {
        if ($full[$i + $j] -ne $marker[$j]) { $m = $false; break }
    }
    if ($m) { $idx = $i; break }
}
if ($idx -lt 0) { throw "CRC slot not found in $Exe (missing g_integritySlot?)" }

# compute over a working copy: slot zeroed, cert region excluded.
# (do NOT touch CheckSum/Security-directory here — signtool recomputes those,
#  the runtime check zeroes them for comparison instead)
$calc = [byte[]]$full.Clone()
for ($k = 0; $k -lt 8; $k++) { $calc[$idx + 4 + $k] = 0x30 }  # '0'

if ($calc.Length -ge 64) {
    $e_lfanew = [BitConverter]::ToInt32($calc, 0x3C)
    if ($e_lfanew -gt 0 -and ($e_lfanew + 24 + 172) -le $calc.Length) {
        $sig = [BitConverter]::ToUInt32($calc, $e_lfanew)
        if ($sig -eq 0x00004550) {   # "PE\0\0"
            $secOff = [BitConverter]::ToInt32($calc, $e_lfanew + 168 + 0)
            $secLen = [BitConverter]::ToInt32($calc, $e_lfanew + 168 + 4)
            if ($secOff -gt 0 -and $secLen -gt 0 -and ($secOff + $secLen) -le $calc.Length) {
                $calc = $calc[0..($secOff - 1)]   # truncate at cert start
            }
        }
    }
}

# CRC32 (IEEE 802.3)
$table = New-Object uint32[] 256
for ($i = 0; $i -lt 256; $i++) {
    $c = [uint32]$i
    for ($k = 0; $k -lt 8; $k++) {
        if (($c -band 1) -ne 0) { $c = [uint32](0xEDB88320 -bxor ($c -shr 1)) }
        else { $c = $c -shr 1 }
    }
    $table[$i] = $c
}
$crc = [uint32]4294967295
foreach ($b in $calc) {
    $crc = [uint32]($table[($crc -bxor [uint32]$b) -band 0xFF] -bxor ($crc -shr 8))
}
$crc = $crc -bxor [uint32]4294967295
$hex = ('{0:X8}' -f $crc)
Write-Output "CRC32 of $Exe = $hex"

# write hex digits into the slot of the FULL file and save
$digits = [System.Text.Encoding]::ASCII.GetBytes($hex)
for ($k = 0; $k -lt 8; $k++) { $full[$idx + 4 + $k] = $digits[$k] }
[System.IO.File]::WriteAllBytes($path, $full)
