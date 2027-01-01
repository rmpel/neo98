// SPDX-License-Identifier: GPL-2.0-or-later
#include "network_shares.h"
#include "win98_short_alias.h"
#include "x86_app.h"
#include <stdio.h>
#include <string.h>
namespace NetworkShares
{
namespace
{
Provider *provider = nullptr;
// Answers of the calls that need no server, until Result fetches them. Their
// tickets have the high bit.
struct Ready
{
    U ticket = 0;
    NS_Request request{};
} ready[8];
U next_ready = 0;

bool Same(const char *a, const char *b, U length)
{
    for (U i = 0; i < length; ++i)
        if (Win98ShortAlias::NameFold((unsigned char)a[i]) != Win98ShortAlias::NameFold((unsigned char)b[i]))
            return false;
    return true;
}
// The letter of the share a path begins with; a drive of Windows goes before
// a letter only this table knows.
char Known(const char *path, U length)
{
    char hidden = 0;
    for (char letter = 'A'; letter <= 'Z'; ++letter)
    {
        const char *name = Volume::Remote(letter);
        if (strlen(name) != length || !Same(name, path, length))
            continue;
        if (!Volume::Hidden(letter))
            return letter;
        hidden = letter;
    }
    return hidden;
}
// The volumes of the drives changed.
void Changed()
{
    if (Volume::SharesChanged)
        Volume::SharesChanged();
}
// A letter that is no drive, from the end of the alphabet, where neither
// Windows nor a person looks for the next one. Z: comes last: in a DOS
// machine it is the machine's own. When every letter is taken, the share that
// nothing has open gives way.
constexpr char Places[] = "YXWVUTSRQPONMLKJIHGFEDZ";
char Free()
{
    for (const char *letter = Places; *letter; ++letter)
        if (!Volume::Exists(*letter))
            return *letter;
    for (const char *letter = Places; *letter; ++letter)
        if (Volume::Hidden(*letter) && !Volume::Lent(*letter) && !Files::System().Busy(*letter))
        {
            auto *volume = Volume::Mounted(*letter);
            Volume::SetRemote(*letter, "", false);
            Volume::Mount(*letter, nullptr, 4);
            Files::System().ChangeMedium(*letter);
            if (provider && volume)
                provider->Release(volume);
            return *letter;
        }
    return 0;
}
bool Put(char letter, const char *name, U length, Volume::Backend *volume, bool hidden)
{
    char whole[Volume::RemoteCapacity];
    memcpy(whole, name, length);
    whole[length] = 0;
    Volume::Mount(letter, volume, 4);
    Volume::SetRemote(letter, whole, hidden);
    if (!Files::System().ChangeMedium(letter))
        return true;
    Volume::SetRemote(letter, "", false);
    Volume::Mount(letter, nullptr, 4);
    return false;
}
// Volume::FindShare.
U Find(const char *path, char &letter)
{
    const U length = Volume::ShareLength(path);
    if (!length || !provider)
        return 53;
    if ((letter = Known(path, length)))
        return 0;
    char server[64] = {}, share[84] = {};
    const char *middle = strchr(path + 2, '\\');
    memcpy(server, path + 2, middle - path - 2);
    memcpy(share, middle + 1, path + length - middle - 1);
    U error = 0;
    auto *volume = provider->Connect(server, share, error);
    if (!volume)
        return error ? error : 53;
    if (!(letter = Free()) || !Put(letter, path, length, volume, true))
    {
        provider->Release(volume);
        return 8;
    }
    return 0;
}
// Volume::MakeRoom: a drive takes the letter of a share that Windows only
// knows by its name.
void Yield(char letter)
{
    if (!Volume::Hidden(letter))
        return;
    char name[Volume::RemoteCapacity];
    strcpy(name, Volume::Remote(letter));
    auto *volume = Volume::Mounted(letter);
    char other = 0;
    for (const char *c = Places; *c && !other; ++c)
        if (!Volume::Exists(*c))
            other = *c;
    Volume::SetRemote(letter, "", false); // before Mount, which asks here again
    if (!other)
    {
        Volume::Mount(letter, nullptr, 4);
        Files::System().ChangeMedium(letter);
        if (provider && volume)
            provider->Release(volume);
        return;
    }
    Volume::Mount(letter, nullptr, 4);
    Volume::Mount(other, volume, 4);
    Volume::SetRemote(other, name, true);
    Files::System().MoveDrive(letter, other);
}
U Disconnect(X86::Application &app, const NS_Request &request)
{
    char letter = char(request.letter);
    if (!letter)
    {
        char name[Volume::RemoteCapacity];
        snprintf(name, sizeof name, "\\\\%s\\%s", request.server, request.share);
        for (char c = 'A'; c <= 'Z'; ++c)
            if (Volume::Hidden(c) && strlen(Volume::Remote(c)) == strlen(name) && Same(Volume::Remote(c), name, strlen(name)))
                letter = c;
    }
    if (!letter || !*Volume::Remote(letter))
        return 2250; // ERROR_NOT_CONNECTED
    if (!(request.flags & NS_FORCE) && Files::System().Busy(letter))
        return 2401; // ERROR_OPEN_FILES
    auto *volume = Volume::Mounted(letter);
    const bool hidden = Volume::Hidden(letter);
    Volume::SetRemote(letter, "", false);
    Volume::Mount(letter, nullptr, 4);
    // Where the letter was a drive, its programs hear that it went.
    if (hidden)
        Files::System().ChangeMedium(letter);
    else
        app.ChangeMedium(letter);
    Changed();
    if (provider && volume)
        provider->Release(volume);
    return 0;
}
void Connections(NS_Answer &answer)
{
    for (char letter = 'A'; letter <= 'Z' && answer.count < NS_ITEMS; ++letter)
    {
        if (!*Volume::Remote(letter))
            continue;
        auto &item = answer.item[answer.count++];
        snprintf(item.name, sizeof item.name, "%s", Volume::Remote(letter));
        item.letter = Volume::Hidden(letter) ? 0 : letter;
        if (provider)
            provider->User(Volume::Mounted(letter), item.comment);
    }
}
// A connection is made: the share becomes a drive, or stays one that is known
// by its name.
U Connected(X86::Application &app, const NS_Request &request, Volume::Backend *volume)
{
    char name[Volume::RemoteCapacity];
    const U length = U(snprintf(name, sizeof name, "\\\\%s\\%s", request.server, request.share));
    const char letter = char(request.letter);
    // The share with the login before this one: its open files belong to it.
    char hidden = 0;
    for (char c = 'A'; c <= 'Z'; ++c)
        if (Volume::Hidden(c) && strlen(Volume::Remote(c)) == length && Same(Volume::Remote(c), name, length))
            hidden = c;
    if (hidden && !Files::System().Busy(hidden))
    {
        NS_Request old = request;
        old.letter = hidden;
        Disconnect(app, old);
        hidden = 0;
    }
    if (!letter)
    {
        if (hidden)
        {
            provider->Release(volume);
            return 0;
        }
        const char place = Free();
        if (place && Put(place, name, length, volume, true))
            return 0;
        provider->Release(volume);
        return 8;
    }
    if (letter < 'A' || letter > 'Z' || letter == 'C' || (Volume::Exists(letter) && (!Volume::Hidden(letter) || Volume::Lent(letter))))
    {
        provider->Release(volume);
        return 85; // ERROR_ALREADY_ASSIGNED
    }
    Volume::Mount(letter, volume, 4); // a hidden share moves away here
    Volume::SetRemote(letter, name, false);
    if (app.ChangeMedium(letter))
    {
        Changed();
        return 0;
    }
    Volume::SetRemote(letter, "", false);
    Volume::Mount(letter, nullptr, 4);
    provider->Release(volume);
    return 8;
}
} // namespace
void Install(Provider *installed)
{
    provider = installed;
    Volume::FindShare = installed ? Find : nullptr;
    Volume::MakeRoom = installed ? Yield : nullptr;
}
Provider *Current() { return provider; }
const char *Connection(char letter) { return Volume::Hidden(letter) ? "" : Volume::Remote(letter); }
U Begin(X86::Application &, const NS_Request &given, U &ticket)
{
    ticket = 0;
    if (!provider)
        return 1222; // ERROR_NO_NETWORK
    NS_Request request = given;
    request.server[sizeof request.server - 1] = request.share[sizeof request.share - 1] = 0;
    request.user[sizeof request.user - 1] = request.password[sizeof request.password - 1] = 0;
    if (request.version != NS_VERSION || request.operation < NS_SERVERS || request.operation > NS_CONNECTIONS)
        return 87;
    if (request.operation == NS_DISCONNECT || request.operation == NS_CONNECTIONS)
    {
        auto &slot = ready[next_ready % 8];
        slot.request = request;
        slot.ticket = ticket = 0x80000000u | (++next_ready & 0x7fffffff);
        return 0;
    }
    ticket = provider->Begin(request);
    return ticket ? 0 : 170; // ERROR_BUSY
}
U Result(X86::Application &app, U ticket, NS_Answer &answer)
{
    if (!provider)
        return 1222;
    if (ticket & 0x80000000u)
    {
        for (auto &slot : ready)
            if (slot.ticket == ticket)
            {
                slot.ticket = 0;
                if (slot.request.operation == NS_CONNECTIONS)
                    Connections(answer);
                else
                    answer.error = Disconnect(app, slot.request);
                return 0;
            }
        return 87;
    }
    NS_Request asked{};
    Volume::Backend *volume = nullptr;
    const U state = provider->Result(ticket, answer, asked, volume);
    if (!state && !answer.error && asked.operation == NS_CONNECT)
        answer.error = volume ? Connected(app, asked, volume) : 59;
    return state;
}
} // namespace NetworkShares
