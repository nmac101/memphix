# The network, and getting files into Windows

Windows uses the network of the computer. There is nothing to set up: when
Linux is online, so is Windows.

## Getting files into Windows

The network is not needed for this. The drives of Windows are folders of
Linux, and both sides can use them at the same time: the home folder is H:,
and Z: is all of Linux, to look at ([DESKTOP-SESSION.md](DESKTOP-SESSION.md)).
A file server or NAS that is mounted in Linux is in Z: too, or in H: when it
is mounted in the home folder.

## What works

- **TCP and UDP** for Windows programs: browsers, mail, chat, FTP, games over
  TCP/IP. 16-bit programs use the same connection.
- **The tools of the MS-DOS Prompt:** `ping`, `tracert`, `ipconfig`, `route
  print` and `ftp`, with `>` and `|` as in Windows 98.
- **DOS programs** go online with a modem or a network card that you give
  them: [DOS-NETWORK.md](DOS-NETWORK.md).
- **Servers in Windows**, such as a game you host, can be reached from your
  own computer. Other computers of your local network reach them after
  **Network → Allow LAN connections**; start the server again after that. Your
  computer's firewall has a say too.
- **Network → Connected** pulls the network cable out of Windows and
  puts it back.

Windows shows one network card with the address of your computer. It is your
computer that makes the connections, so its VPN, its firewall and its name
servers count for Windows as well. There is no virtual network with addresses
of its own.

`ping` and `tracert` need the right to send pings without being
root. Most distributions grant it; if yours does not,
`sudo sysctl net.ipv4.ping_group_range="0 2147483647"` does until the next
start of the computer.

## What does not work

- **Windows file sharing.** Network Neighborhood, `\\server\share`, `net use`
  and shared folders and printers of Windows itself need the Client for
  Microsoft Networks and NetBIOS, which YesterDesk does not have. Even with them,
  Windows 98 could not talk to most servers of today: it knows only the first
  version of SMB, which Windows and Samba have switched off. Mount the share
  in Linux as described above.
- **IPX.** Games that only know IPX/SPX for their network play find no
  network.
- **Most websites of today** in the Internet Explorer of Windows 98. It knows
  neither their encryption (HTTPS with TLS 1.2 and newer) nor their pages.
  Sites made for old computers, such as `http://frogfind.com`, work. It is
  easier to download a file with a browser of Linux.
- **IPv6**, which Windows 98 does not know. A name with only an IPv6 address
  is not found.
- **`netstat`, `arp` and `nbtstat`** run but know little: the first two list
  nothing, the last says that it finds no NetBIOS.

## Behind it

`src/x86_wsock2.cpp` is the socket layer of Windows (WSOCK2.VXD) and hands
every socket to one of the host (`src/net_host.h`, `tools/host_net.h`), so
there is no packet driver and no virtual card below it. The Network applet of
the Control Panel: [NETWORK-APPLET.md](NETWORK-APPLET.md). Console programs in
a window: [DOS-WINDOW-CONSOLE.md](DOS-WINDOW-CONSOLE.md).
