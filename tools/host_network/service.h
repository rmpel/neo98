// SPDX-License-Identifier: GPL-2.0-or-later
// The shared folders of the network for Windows (src/network_shares.h): finds
// the computers, connects to their shares with tools/host_smb.h and keeps the
// volumes. A connection that Windows asked for through its network provider
// is made on a thread; one that a program causes with a path is waited for,
// but not longer than a few seconds.
#pragma once
#include "../../src/network_shares.h"
#include <functional>
#include <memory>
namespace HostNetwork
{
class Service final : public NetworkShares::Provider
{
  public:
    using U = NetworkShares::U;
    Service();
    ~Service() override;
    // Installs itself. NEO98NP.DLL goes to C:\WINDOWS\SYSTEM and is entered
    // in the registry as a network provider, so that MPR.DLL loads it; call
    // it before the first program runs. `online`: the cable of the menu.
    void Install(std::function<bool()> online);
    Volume::Backend *Connect(const char *server, const char *share, U &error) override;
    void Release(Volume::Backend *) override;
    void User(const Volume::Backend *, char (&out)[128]) override;
    U Begin(const NS_Request &) override;
    U Result(U ticket, NS_Answer &, NS_Request &asked, Volume::Backend *&volume) override;

  private:
    struct Shared;
    std::shared_ptr<Shared> shared;
};
} // namespace HostNetwork
