# PC side of the Wi-Fi probe (step R0 of docs/remote-run.html).
#
#   .\probe.ps1 192.168.137.36          # the address the DSi shows on its top screen
#   .\probe.ps1 -Discover               # wait for the DSi's hello broadcast instead
#
# 1. UDP: 20 pings, round-trip times.
# 2. TCP: sends 1 MB, the DSi counts it and answers; transfer speed.
# -Discover listens on UDP 21100; Windows Firewall may ask whether PowerShell may do that.

param(
    [string]$Address,
    [switch]$Discover,
    [int]$Pings = 20,
    [int]$Megabytes = 1
)

$ErrorActionPreference = 'Stop'
$udpPort = 21100
$tcpPort = 21101

if ($Discover) {
    Write-Host "Waiting up to 5 s for the DSi's hello on UDP $udpPort..."
    $listener = New-Object System.Net.Sockets.UdpClient($udpPort)
    $listener.Client.ReceiveTimeout = 5000
    try {
        $from = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
        $bytes = $listener.Receive([ref]$from)
        $text = [System.Text.Encoding]::ASCII.GetString($bytes)
        Write-Host "Heard: '$text' from $($from.Address)"
        if (-not $Address) { $Address = $from.Address.ToString() }
    } catch {
        Write-Host "No hello heard (firewall, or the DSi isn't connected yet)."
    } finally {
        $listener.Close()
    }
}
if (-not $Address) { throw "Give the DSi's address, or -Discover." }

# ---- UDP round trips ----
Write-Host "`nUDP ping to ${Address}:$udpPort"
$udp = New-Object System.Net.Sockets.UdpClient
$udp.Client.ReceiveTimeout = 1000
$udp.Connect($Address, $udpPort)
$times = @()
$lost = 0
for ($i = 1; $i -le $Pings; $i++) {
    $message = [System.Text.Encoding]::ASCII.GetBytes("ping $i")
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    [void]$udp.Send($message, $message.Length)
    try {
        $from = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
        $reply = [System.Text.Encoding]::ASCII.GetString($udp.Receive([ref]$from))
        $watch.Stop()
        if ($reply -eq "pong $i") { $times += $watch.Elapsed.TotalMilliseconds } else { $lost++ }
    } catch {
        $lost++
    }
    Start-Sleep -Milliseconds 50
}
$udp.Close()
if ($times.Count -gt 0) {
    $stats = $times | Measure-Object -Minimum -Maximum -Average
    "  {0} answered, {1} lost; round trip min {2:N1} ms, mean {3:N1} ms, max {4:N1} ms" -f `
        $times.Count, $lost, $stats.Minimum, $stats.Average, $stats.Maximum | Write-Host
} else {
    Write-Host "  No answers."
}

# ---- TCP throughput ----
$size = $Megabytes * 1024 * 1024
Write-Host "`nTCP: sending $Megabytes MB to ${Address}:$tcpPort"
$client = New-Object System.Net.Sockets.TcpClient
$client.Connect($Address, $tcpPort)
$stream = $client.GetStream()
$chunk = New-Object byte[] 16384
(New-Object System.Random 1).NextBytes($chunk)
$watch = [System.Diagnostics.Stopwatch]::StartNew()
for ($sent = 0; $sent -lt $size; $sent += $chunk.Length) {
    $stream.Write($chunk, 0, [Math]::Min($chunk.Length, $size - $sent))
}
$client.Client.Shutdown([System.Net.Sockets.SocketShutdown]::Send)
$reader = New-Object System.IO.StreamReader($stream)
$answer = $reader.ReadLine()
$watch.Stop()
$client.Close()
"  DSi says: {0}" -f $answer | Write-Host
"  {0:N0} KB/s ({1:N1} s for {2} MB)" -f ($size / 1024 / $watch.Elapsed.TotalSeconds), `
    $watch.Elapsed.TotalSeconds, $Megabytes | Write-Host
