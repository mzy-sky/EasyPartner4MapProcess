# trust_cert.ps1 - install the local code-signing certificate into the
# current user's Trusted Publishers + Root stores, so Windows Defender /
# SmartScreen stop flagging locally built (self-signed) exes as suspicious.
# Optional: run once per machine.
# Usage: powershell -ExecutionPolicy Bypass -File tools\trust_cert.ps1
$ErrorActionPreference = 'Stop'
$subject = 'CN=TraverseDev'
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.Subject -eq $subject } | Select-Object -First 1
if ($null -eq $cert) { throw "certificate $subject not found; run make_cert.ps1 first" }
$bytes = $cert.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Cert)
$c2 = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2(, $bytes)
$root = Get-Item Cert:\CurrentUser\Root -ErrorAction SilentlyContinue
if ($root) { $root.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite); $root.Add($c2); $root.Close(); Write-Output 'added to CurrentUser\Root' }
$tp = Get-Item Cert:\CurrentUser\TrustedPublisher -ErrorAction SilentlyContinue
if ($tp) { $tp.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite); $tp.Add($c2); $tp.Close(); Write-Output 'added to CurrentUser\TrustedPublisher' }
Write-Output 'done (local trust only; end users still see Unknown Publisher)'
