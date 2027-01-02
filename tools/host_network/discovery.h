// SPDX-License-Identifier: GPL-2.0-or-later
// The computers of the local network that share folders, and what a name of
// one leads to. Two services say who is there: a Mac, a Linux computer and
// most network drives announce "_smb._tcp" over multicast DNS (Bonjour), a
// Windows of today answers a probe of Web Services on Devices. The names of
// NetBIOS, which Windows 98 used itself, are asked for last.
//
// Everything here waits for the network and belongs on a thread of its own.
#pragma once
#include <string>
#include <vector>
namespace HostNetwork
{
struct Computer
{
    std::string name;    // "NAS": the name of the computer without its domain
    std::string address; // "192.0.2.7", or with ":port" when it is not 445
    std::string comment; // how the computer calls itself, when that is another name
};
// Asks the network and collects answers for so long.
std::vector<Computer> Discover(double seconds);
// The address of a computer by its name, or an empty text.
std::string Resolve(const std::string &name, double seconds);
// NEO98_TEST_SHARES="NAME=ADDRESS:PORT[,NAME=...]" stands for the network in
// a test: only these computers are there. A folder for an ADDRESS is a
// computer whose shares are the folders in it (service.cpp).
bool TestNetwork(std::vector<Computer> &);
} // namespace HostNetwork
