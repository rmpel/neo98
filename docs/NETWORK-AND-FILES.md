# The network, and getting files into Windows

Windows in Neo98 uses the network of your computer. There is nothing to set
up: when your Mac or Linux PC is online, so is Windows.

## Getting files into Windows

The network is not needed for this. Windows' drives are ordinary folders of
your computer, and both sides can use them at the same time.

- **Drive C:** is the folder `Neo98/C` in your home folder. Copy files into
  it with Finder or your file manager; Windows sees them at once.
- **Drive D:** is any folder you choose with **Machine → Choose drive D:…**
  (on Linux in the **Drives** menu).
- **A file server or NAS**, and the shared folders of other computers, are in
  the **Network Neighborhood** of Windows: see [below](#shared-folders-of-your-network).
- **CD images** and folders can be a CD-ROM: **Machine → Mount ISO, CUE, NRG
  or folder as CD-ROM…**
- **Copy and paste** works for text and pictures between Windows and your
  other apps.
- **From the internet or your local network**, Internet Explorer and `ftp`
  fetch files over HTTP and FTP.

## Shared folders of your network

(From Neo98 0.2.46 on.) Windows opens the shared folders of a NAS, a Mac, a
Linux computer and a Windows PC as it did in 1998:

- **Network Neighborhood** on the desktop shows the computers of your local
  network that share folders. A computer that is not shown opens by its name
  or its address: **Start → Run**, `\\server` or `\\192.168.1.20`.
- **`\\server\share`** works wherever Windows takes a path: in Start → Run, in
  the address bar, in the Open and Save windows of programs, in shortcuts.
- **Map Network Drive**, with the right mouse button on the folder or on My
  Computer, gives a share a letter. With **Reconnect at logon** it is there at
  the next start too.
- **DOS programs and Windows programs of 16 bits** see a mapped drive under its
  letter. One that is started from a folder without a letter gets a letter for
  as long as it runs.

Windows asks for a user name and a password when a share wants one: the user
of the server, not of Windows 98. **Save this password in your password list**
keeps it in the password file of Windows 98 (`C:\WINDOWS\*.PWL`). Whoever has
that file can read it: do not save a password there that opens more than this
share.

Your Mac asks once whether Neo98 may find devices on the local network. Without
that, no computer is found and no share opens (**System Settings → Privacy &
Security → Local Network**).

What it does not do:

- **Old computers.** Neo98 speaks versions 2 and 3 of SMB. Windows 95 to XP and
  some old network drives know only the first version, which the systems of
  today have switched off.
- **Sharing folders of Windows 98** with others. Drive C: is a folder of your
  computer: share that one, or a folder in it, there.
- **Printers** of other computers. Add the printer to your computer instead.
- **`net use` and `net view`**, and names like `\\server\share` typed at the
  MS-DOS Prompt. Map the share to a letter in Windows first.
- **Files above 4 GB** show the size of 4 GB, the most Windows 98 knows.

When a server goes away, or **Network → Internet connected** is off, Windows
says that the folder is not accessible. It finds the files again as soon as
the server is back.

## What works

- **TCP and UDP** for Windows programs: browsers, mail, chat, FTP, games over
  TCP/IP. 16-bit programs use the same connection.
- **The tools of the MS-DOS Prompt:** `ping`, `tracert`, `ipconfig`, `route
  print` and `ftp`, with `>` and `|` as in Windows 98. (From Neo98 0.2.43 on. Older
  versions ran them, but showed none of what they wrote.)
- **DOS programs** go online with a modem or a network card that you give
  them: [DOS-NETWORK.md](DOS-NETWORK.md).
- **Servers in Windows**, such as a game you host, can be reached from your
  own computer. Other computers of your local network reach them after
  **Network → Allow LAN connections**; start the server again after that. Your
  computer's firewall has a say too.
- **Network → Internet connected** pulls the network cable out of Windows and
  puts it back.

Windows shows one network card with the address of your computer. It is your
computer that makes the connections, so its VPN, its firewall and its name
servers count for Windows as well. There is no virtual network with addresses
of its own.

On Linux, `ping` and `tracert` need the right to send pings without being
root. Most distributions grant it; if yours does not,
`sudo sysctl net.ipv4.ping_group_range="0 2147483647"` does until the next
start of the computer.

## What does not work

- **IPX.** Games that only know IPX/SPX for their network play find no
  network.
- **Most websites of today** in the Internet Explorer of Windows 98. It knows
  neither their encryption (HTTPS with TLS 1.2 and newer) nor their pages.
  Sites made for old computers, such as `http://frogfind.com`, work. It is
  easier to download a file with the browser of your computer and to put it
  into drive C:.
- **IPv6**, which Windows 98 does not know. A name with only an IPv6 address
  is not found.
- **`netstat`, `arp` and `nbtstat`** run but know little: the first two list
  nothing, the last says that it finds no NetBIOS.

## Behind it

`src/x86_wsock2.cpp` is the socket layer of Windows (WSOCK2.VXD) and hands
every socket to one of the host (`src/net_host.h`, `tools/host_net.h`), so
there is no packet driver and no virtual card below it. The shared folders of
the network are drives of the host as well (`src/network_shares.h`,
`tools/host_network/`): Neo98 speaks SMB with the server through libsmb2, and
`NEO98NP.DLL` tells Windows about computers and shares. The Client for
Microsoft Networks of Windows 98 (VREDIR) is not used. The Network applet of
the Control Panel: [NETWORK-APPLET.md](NETWORK-APPLET.md). Console programs in
a window: [DOS-WINDOW-CONSOLE.md](DOS-WINDOW-CONSOLE.md).
