# Prove that an untrusted HTTPS endpoint cannot supply a map to the downloader.
# Only a loopback connection is made. The test does not install a certificate.
# Run in PowerShell 7 on Windows with the matching SDKTests.exe.
[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$Tests)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$exe = (Get-Item -LiteralPath $Tests).FullName
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$key = [Security.Cryptography.RSA]::Create(2048)
try {
    $request = [Security.Cryptography.X509Certificates.CertificateRequest]::new(
        'CN=localhost', $key, [Security.Cryptography.HashAlgorithmName]::SHA256,
        [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $san = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new()
    $san.AddIpAddress([Net.IPAddress]::Loopback)
    $request.CertificateExtensions.Add($san.Build())
    $now = [DateTimeOffset]::UtcNow
    # Windows Schannel needs a key container for a server certificate. Import
    # a temporary key without PersistKeySet and release it in the finally block.
    $generated = $request.CreateSelfSigned($now.AddMinutes(-1), $now.AddMinutes(5))
    try {
        $pfx = $generated.Export([Security.Cryptography.X509Certificates.X509ContentType]::Pfx)
        try {
            $cert = [Security.Cryptography.X509Certificates.X509Certificate2]::new(
                $pfx, [string]::Empty, [Security.Cryptography.X509Certificates.X509KeyStorageFlags]::DefaultKeySet)
        } finally { [Array]::Clear($pfx, 0, $pfx.Length) }
    } finally { $generated.Dispose() }
    try {
        $listener.Start()
        $port = $listener.LocalEndpoint.Port
        $accept = $listener.AcceptTcpClientAsync()
        $trace = [IO.Path]::GetTempFileName()
        $client = Start-Process -FilePath $exe -ArgumentList '--reject-certificate', $port -PassThru -WindowStyle Hidden -RedirectStandardError $trace
        try {
            if (!$accept.Wait(20000)) { throw 'No loopback connection from the test program.' }
            $socket = $accept.Result
            try {
                $ssl = [Net.Security.SslStream]::new($socket.GetStream(), $false)
                try {
                    $ssl.ReadTimeout = 10000
                    $ssl.WriteTimeout = 10000
                    try {
                        $ssl.AuthenticateAsServer($cert, $false, [Security.Authentication.SslProtocols]::Tls12, $false)
                        if ($ssl.ReadByte() -ge 0) { throw 'The client sent HTTP data over an untrusted connection.' }
                    } catch [System.Security.Authentication.AuthenticationException] {
                        Write-Verbose ("Server handshake ended. " + $_.Exception.GetBaseException().Message)
                    } catch [System.IO.IOException] {
                        Write-Verbose ("Client disconnected. " + $_.Exception.GetBaseException().Message)
                    }
                } finally { $ssl.Dispose() }
            } finally { $socket.Dispose() }
            if (!$client.WaitForExit(20000)) { throw 'Test client timed out.' }
            $client.WaitForExit()
            if ($client.ExitCode -ne 0) {
                throw "Certificate check exited with $($client.ExitCode). $([IO.File]::ReadAllText($trace))"
            }
        } finally {
            $client.Dispose()
            [IO.File]::Delete($trace)
        }
    } finally { $cert.Dispose() }
} finally {
    $listener.Stop()
    $key.Dispose()
}
Write-Output 'Untrusted certificate rejected. No HTTP request data sent.'
