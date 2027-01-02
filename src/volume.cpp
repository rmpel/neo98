// SPDX-License-Identifier: GPL-2.0-or-later
#include "volume.h"
#include <string.h>
namespace Volume
{
namespace
{
struct Slot
{
    Backend *backend = nullptr;
    U type = Fixed;
    bool writable = true;
    bool drive = false;
};
Slot slots[26];
struct RemoteName
{
    char name[RemoteCapacity] = {};
    bool hidden = false, lent = false;
};
RemoteName remotes[26];
U Index(char letter)
{
    const unsigned c = (unsigned char)letter;
    const unsigned upper = c >= 'a' && c <= 'z' ? c - 32 : c;
    return upper >= 'A' && upper <= 'Z' ? upper - 'A' : 26;
}
} // namespace
U (*FindShare)(const char *, char &) = nullptr;
void (*MakeRoom)(char) = nullptr;
void (*SharesChanged)() = nullptr;
void Mount(char letter, Backend *backend, U type, bool writable)
{
    const U index = Index(letter);
    if (index < 26 && remotes[index].hidden && backend != slots[index].backend && MakeRoom)
        MakeRoom(letter);
    if (index < 26)
        slots[index] = Slot{backend, type, writable, backend != nullptr || type == Cdrom};
}
Backend *Mounted(char letter)
{
    const U index = Index(letter);
    return index < 26 ? slots[index].backend : nullptr;
}
bool Exists(char letter)
{
    const U index = Index(letter);
    return index < 26 && slots[index].drive;
}
U Type(char letter)
{
    const U index = Index(letter);
    return index < 26 ? slots[index].type : Fixed;
}
bool Writable(char letter)
{
    const U index = Index(letter);
    return index < 26 && slots[index].writable;
}
void Clear()
{
    for (auto &slot : slots)
        slot = Slot{};
    for (auto &remote : remotes)
        remote = RemoteName{};
}
const char *Remote(char letter)
{
    const U index = Index(letter);
    return index < 26 ? remotes[index].name : "";
}
bool Hidden(char letter)
{
    const U index = Index(letter);
    return index < 26 && remotes[index].hidden;
}
void SetRemote(char letter, const char *name, bool hidden)
{
    const U index = Index(letter);
    if (index >= 26 || strlen(name) >= RemoteCapacity)
        return;
    remotes[index] = RemoteName{};
    strcpy(remotes[index].name, name);
    remotes[index].hidden = hidden && *name;
}
bool Lent(char letter)
{
    const U index = Index(letter);
    return index < 26 && remotes[index].lent;
}
void Lend(char letter)
{
    if (!Hidden(letter) || Lent(letter))
        return;
    remotes[Index(letter)].lent = true;
    if (SharesChanged)
        SharesChanged();
}
char LetterOf(const Backend *backend)
{
    for (U i = 0; backend && i < 26; ++i)
        if (slots[i].backend == backend)
            return char('A' + i);
    return 0;
}
U ShareLength(const char *path)
{
    if (!path || path[0] != '\\' || path[1] != '\\')
        return 0;
    U at = 2;
    while (path[at] && path[at] != '\\')
        ++at;
    if (at == 2 || at > 65 || !path[at] || !path[at + 1] || path[at + 1] == '\\')
        return 0;
    U end = at + 1;
    while (path[end] && path[end] != '\\')
        ++end;
    return end - at - 1 > 80 ? 0 : end;
}
} // namespace Volume
