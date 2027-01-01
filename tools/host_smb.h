// SPDX-License-Identifier: GPL-2.0-or-later
// A shared folder of a file server (SMB 2 and 3) as a drive of Windows: the
// provider of src/volume.h over the network, with libsmb2. The computer Neo98
// runs on needs no mount for it, and Windows 98, whose own client only knows
// the first version of SMB, sees what it always saw: names in its code page,
// 8.3 aliases, sizes and times.
#pragma once
#include "../src/volume.h"
#include <memory>
#include <string>
#include <vector>

namespace HostSmb
{
using U = unsigned;
// Win32 error numbers a connection ends with.
constexpr U AccessDenied = 5, BadNetPath = 53, NetNameDeleted = 64, BadNetName = 67, LogonFailure = 1326;

struct Login
{
    // Without a name: as the guest of the server. "DOMAIN\\name" names a
    // domain as well.
    std::string user, password;
};
struct ShareInfo
{
    std::string name, comment; // UTF-8
    U type = 0;                // 0 disk, 1 printer, 2 device, 3 IPC
    bool special = false;      // an administrative share such as C$
};
// `address` is what the network finds the server under (a name, an address,
// or one of them with ":port"); `server` is the name Windows calls it by.
// Every call returns 0 or a Win32 error and takes no longer than `seconds`.
U Shares(const std::string &address, const Login &, std::vector<ShareInfo> &, U seconds = 8);
std::unique_ptr<Volume::Backend> Open(const std::string &server, const std::string &address, const std::string &share,
                                      const Login &, U &error, U seconds = 8);
// The names a server keeps in UTF-8 and those Windows keeps in its code page.
std::string FromGuest(const std::string &);
std::string ToGuest(const std::string &);
} // namespace HostSmb
