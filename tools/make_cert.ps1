# make_cert.ps1 - ensure a local code-signing certificate exists (idempotent)
# Creates a self-signed cert in the current user's personal store if missing.
# Usage: powershell -ExecutionPolicy Bypass -File tools\make_cert.ps1
$subject = 'CN=TraverseDev'
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.Subject -eq $subject } | Select-Object -First 1
if ($null -eq $cert) {
    Write-Output "Creating self-signed code-signing certificate: $subject"
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject `
        -KeyUsage DigitalSignature -FriendlyName 'EP4MP Code Signing' `
        -NotAfter (Get-Date).AddYears(10) `
        -CertStoreLocation Cert:\CurrentUser\My
}
Write-Output "Thumbprint=$($cert.Thumbprint)"
