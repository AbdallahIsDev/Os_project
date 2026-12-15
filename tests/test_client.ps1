# Quick test: send one message to the server (change the IP if the server is on another PC)
$c = New-Object System.Net.Sockets.TcpClient("127.0.0.1", 5000)
$s = $c.GetStream()
$b = [System.Text.Encoding]::UTF8.GetBytes("Ali: hello`n")
$s.Write($b, 0, $b.Length)
Start-Sleep -Seconds 2
$c.Close()
