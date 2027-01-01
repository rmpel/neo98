// SPDX-License-Identifier: GPL-2.0-or-later
// The shared folders of the network. Windows 98 has a client for them, the
// file system driver VREDIR.VXD with the network provider MSNP32.DLL over it.
// Here the host is the client (tools/host_network/service.h), for the servers
// of today speak another version of the protocol. Two ways lead to it:
//
// - A path "\\SERVER\SHARE\FILE" in any file call. Files::Store finds the
//   share through Volume::FindShare, which connects to it when it must.
// - The network provider NEO98NP.DLL, a DLL of Windows that MPR.DLL asks for
//   the Network Neighborhood, for Map Network Drive and for passwords. It
//   speaks to the device \\.\NEO98NET (src/x86_kernel_pipes.cpp).
//
// src/ holds no network code; the host installs a Provider.
#pragma once
#include "network_shares_abi.h"
#include "volume.h"
namespace X86 { class Application; }
namespace NetworkShares
{
using U = unsigned;
struct Provider
{
    virtual ~Provider() = default;
    // Connects to a share and answers its volume, or null with a Win32 error.
    // It takes no longer than a few seconds. The volume belongs to the
    // provider and stays where it is for the life of the process: a saved
    // state names it.
    virtual Volume::Backend *Connect(const char *server, const char *share, U &error) = 0;
    // A volume nobody uses any more.
    virtual void Release(Volume::Backend *) = 0;
    // The name the server knows the user by.
    virtual void User(const Volume::Backend *, char (&out)[128]) = 0;
    // NS_SERVERS, NS_SHARES and NS_CONNECT are answered from another thread.
    // Begin answers a ticket, 0 when too many are open. Result answers
    // NS_PENDING until the answer is there; the ticket ends with it. A
    // connection made that way comes as `volume`.
    virtual U Begin(const NS_Request &) = 0;
    virtual U Result(U ticket, NS_Answer &, NS_Request &asked, Volume::Backend *&volume) = 0;
};
void Install(Provider *);
Provider *Current();
inline constexpr char DeviceName[] = "NEO98NET";
// The two calls of the device. They answer a Win32 error.
U Begin(X86::Application &, const NS_Request &, U &ticket);
U Result(X86::Application &, U ticket, NS_Answer &);
// "\\SERVER\SHARE" of a drive letter that is connected to one, else "".
const char *Connection(char letter);
} // namespace NetworkShares
