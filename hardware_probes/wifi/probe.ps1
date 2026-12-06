# PC side of the Wi-Fi probe (step R0 of docs/learning/remote-run.html).
#
#   .\probe.ps1 192.168.137.36          # the address the DSi shows on its top screen
#   .\probe.ps1 -Discover               # find the DSi instead of typing its address
#
# 1. UDP: 20 pings, round-trip times.
# 2. TCP: sends 1 MB, the DSi counts it and answers; transfer speed.
# -Discover first asks (a broadcast the DSi answers; works without a firewall rule), then also
# listens for the DSi's own hello (needs an inbound firewall rule; without one it hears nothing).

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
    # 1. Ask: broadcast "ping 0" on the hotspot; the DSi answers "pong 0" to us directly. Windows
    #    Firewall lets a unicast answer to our own broadcast in for 3 s, so this needs no rule.
    Write-Host "Asking on the hotspot (broadcast to 192.168.137.255:$udpPort)..."
    $asker = New-Object System.Net.Sockets.UdpClient
    $asker.EnableBroadcast = $true
    $asker.Client.ReceiveTimeout = 2000
    $question = [System.Text.Encoding]::ASCII.GetBytes("ping 0")
    [void]$asker.Send($question, $question.Length, "192.168.137.255", $udpPort)
    try {
        $from = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
        $text = [System.Text.Encoding]::ASCII.GetString($asker.Receive([ref]$from))
        Write-Host "  Answer: '$text' from $($from.Address)"
        if (-not $Address) { $Address = $from.Address.ToString() }
    } catch {
        Write-Host "  No answer."
    } finally {
        $asker.Close()
    }

    # 2. Listen for the DSi's own hello broadcast (needs an inbound firewall rule).
    Write-Host "Listening up to 5 s for the DSi's hello on UDP $udpPort..."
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
