// SPDX-License-Identifier: GPL-2.0-or-later
// Writable volume provider for src/files.h.
// A drive letter of the NEO98 volume can be backed by a provider that stores
// its entries somewhere durable. The provider sees normalized guest paths such
// as "C:\\WINDOWS\\SYSTEM\\USER32.DLL" and answers with Win32 error numbers.
// Everything the guest can observe (sharing modes, open-handle rules, the
// handle table, change notifications, the enumeration contract) stays in
// Files::Store; the provider only holds names, metadata and bytes.
// Nothing here touches a host: the POSIX implementation lives outside src/ in
// tools/host_volume.h, the same way tools/system_tree_host.h implements the
// read-only system tree.
#pragma once
#include "files.h"
namespace Volume
{
using U = unsigned;
// Drive classes as GetDriveType names them; Files::Store passes them on.
constexpr U Fixed = 3, Cdrom = 5;
struct Entry
{
    char name[256] = {};   // long name, as the volume spells it
    char alias[14] = {};   // 8.3 alias, empty when the long name already is one
    U attributes = 0, size = 0;
    Files::TimeStamp times[3];
    // A removed entry of a layer below this one. The provider keeps the record
    // so the deletion survives a restart; Files::Store turns it into the
    // tombstone node it already uses for the read-only system tree.
    bool tombstone = false;
    // A directory of this layer that the guest created again after removing
    // the directory of the same name below. Like the new directory of Win98 it
    // starts empty: nothing of the layer below shows through.
    bool opaque = false;
};
// A read that a thread of the host makes while Windows goes on. Gone with the
// object; the medium may leave the drive before.
struct Reading
{
    virtual ~Reading() {}
    // Whether it is over, after a wait of up to so many microseconds.
    virtual bool Ready(U microseconds) = 0;
    // The bytes and a Win32 error, once it is over.
    virtual U Result(void *buffer, U &done) = 0;
};
struct Backend
{
    virtual ~Backend() {}
    virtual bool Find(const char *absolute, Entry &out) = 0;
    virtual bool Child(const char *directory, U index, Entry &out) = 0;
    virtual U Read(const char *absolute, U offset, void *buffer, U size, U &done) = 0;
    // Starts a read of a medium that has shown to be slow. Null otherwise: the
    // caller uses Read.
    virtual Reading *Begin(const char *absolute, U offset, U size) { (void)absolute; (void)offset; (void)size; return nullptr; }
    virtual U Write(const char *absolute, U offset, const void *buffer, U size, U &done) = 0;
    virtual U Resize(const char *absolute, U size) = 0;
    // Creates the entry and reports the metadata it received, including the
    // 8.3 alias the provider generated for it.
    virtual U Create(const char *absolute, U attributes, bool directory, Entry &out) = 0;
    // Removes the entry. An entry that only exists in a layer below becomes a
    // tombstone instead, so the deletion is durable as well.
    virtual U Remove(const char *absolute, bool directory, bool tombstone) = 0;
    virtual U Rename(const char *source, const char *destination) = 0;
    // Copy on write of a file the layer below this volume holds, after Create
    // made its entry here: the provider fetches the bytes itself, as a block
    // clone where the medium can, so a large file neither passes through the
    // node table nor costs its size. False when the provider cannot; the
    // caller then writes the bytes (Files::Store::Promote).
    virtual bool Import(const char *absolute) { (void)absolute; return false; }
    // A provider whose entries can change behind the node table of
    // Files::Store: the write layer of a game machine, whose drive below
    // belongs to another machine and whose DOS programs reach it from their
    // own thread. The store then asks the provider
    // again at every lookup by name, and at the start of every listing
    // whether the directory is still the one it listed (Stamp: a number that
    // changes when the directory changed other than through the store).
    virtual bool Volatile() { return false; }
    virtual U Stamp(const char *directory) { (void)directory; return 0; }
    // Asked after a Stamp of 0: why the directory can't be listed, as a Win32
    // error. A shared folder has a server that may not answer.
    virtual U Refusal(const char *directory) { (void)directory; return 0; }
    // A handle of the store opened the file, or closed it. A volatile
    // provider keeps a file of the drive below readable for as long as it is
    // open, whatever happens to it there, and refuses to remove or rename a
    // file another side has open.
    virtual void Retain(const char *absolute) { (void)absolute; }
    virtual void Release(const char *absolute) { (void)absolute; }
    virtual U SetAttributes(const char *absolute, U attributes) = 0;
    virtual U SetTimes(const char *absolute, const Files::TimeStamp *times) = 0;
    // Real figures of the medium in bytes, before any FAT32 capping.
    virtual void Space(unsigned long long &total, unsigned long long &available) = 0;
    virtual const char *Label() = 0;
    virtual bool SetLabel(const char *) = 0;
    virtual U Serial() = 0;
    // Writes out whatever the provider still holds in memory, such as the
    // directory sidecars. FlushFileBuffers and a closing handle call it.
    virtual void Flush() = 0;
    virtual const char *Description() const = 0;
};
// Registration before the first use of Files::System. Files::Store reads this
// table in its constructor, so a runner mounts its drives during start-up and
// a test constructs its own Store afterwards.
void Mount(char letter, Backend *, U type = Fixed, bool writable = true);
Backend *Mounted(char letter);
// Whether the letter is a drive at all. A CD-ROM drive stays a drive while it
// holds no disc: Mount(letter, nullptr, Cdrom, false).
bool Exists(char letter);
U Type(char letter);
bool Writable(char letter);
void Clear();
// A shared folder of a file server (src/network_shares.h) stands under a
// letter of this table as well. A path names it "\\\\SERVER\\SHARE\\..."
// or, when a person connected a drive letter to it, with that letter. A share
// that is only used by its name takes a letter from the end of the alphabet
// that Windows does not see: it is hidden, and moves away when the letter is
// wanted for a drive.
constexpr U RemoteCapacity = 148; // two backslashes, 63, a backslash, 80
// "\\\\SERVER\\SHARE" of the letter, or an empty text for every other drive.
const char *Remote(char letter);
bool Hidden(char letter);
void SetRemote(char letter, const char *name, bool hidden);
// DOS programs and those of 16 bits know a folder by a drive letter only. One
// that starts on a share known by its name is lent the hidden letter: from
// then on the letter is a drive for whoever names it, and stays the share's.
// The list of the drives (GetLogicalDrives, My Computer) goes without it.
bool Lent(char letter);
void Lend(char letter);
// The host hears of a share that became a drive, for its DOS machines.
extern void (*SharesChanged)();
// The letter a provider is mounted under, 0 for none.
char LetterOf(const Backend *);
// The two questions of the file store to src/network_shares.cpp; unset, a
// name with two backslashes is no file. FindShare answers the letter of the
// share a path begins with, and connects to it when it has to.
extern U (*FindShare)(const char *name, char &letter);
extern void (*MakeRoom)(char letter);
// The length of "\\\\SERVER\\SHARE" at the start of a path, 0 when it has none.
U ShareLength(const char *path);
} // namespace Volume
