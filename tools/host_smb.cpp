// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_smb.h"
#include "../src/win98_code_pages.h"
#include "../src/win98_short_alias.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <sys/time.h>
#include <time.h>
#include <unordered_map>
extern "C"
{
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-share-enum.h>
}

namespace HostSmb
{
namespace
{
using Clock = std::chrono::steady_clock;
double Age(Clock::time_point since) { return std::chrono::duration<double>(Clock::now() - since).count(); }

void Append(std::string &out, unsigned code)
{
    if (code < 0x80) out += char(code);
    else if (code < 0x800) { out += char(0xc0 | code >> 6); out += char(0x80 | (code & 0x3f)); }
    else { out += char(0xe0 | code >> 12); out += char(0x80 | ((code >> 6) & 0x3f)); out += char(0x80 | (code & 0x3f)); }
}
std::string Upper(const std::string &text)
{
    std::string out = text;
    for (auto &c : out) c = char(Win98ShortAlias::NameFold((unsigned char)c));
    return out;
}
// The error Windows gives a program for the answer of a server.
U ErrorOf(unsigned status)
{
    switch (status)
    {
    case 0xc0000022: case 0xc0000056: return AccessDenied;              // ACCESS_DENIED, DELETE_PENDING
    case 0xc0000121: return AccessDenied;                               // CANNOT_DELETE
    case 0xc0000043: return 32;                                         // SHARING_VIOLATION
    case 0xc0000054: case 0xc0000055: return 33;                        // FILE_LOCK_CONFLICT, LOCK_NOT_GRANTED
    case 0xc0000034: case 0xc000000f: return 2;                         // OBJECT_NAME_NOT_FOUND, NO_SUCH_FILE
    case 0xc000003a: case 0xc0000039: return 3;                         // OBJECT_PATH_NOT_FOUND
    case 0xc0000033: return 123;                                        // OBJECT_NAME_INVALID
    case 0xc0000035: return 183;                                        // OBJECT_NAME_COLLISION
    case 0xc000007f: case 0xc0000044: return 112;                       // DISK_FULL, QUOTA_EXCEEDED
    case 0xc0000101: return 145;                                        // DIRECTORY_NOT_EMPTY
    case 0xc0000103: return 267;                                        // NOT_A_DIRECTORY
    case 0xc00000ba: return AccessDenied;                               // FILE_IS_A_DIRECTORY
    case 0xc00000a2: return 19;                                         // MEDIA_WRITE_PROTECTED
    case 0xc00000cc: return BadNetName;                                 // BAD_NETWORK_NAME
    case 0xc00000be: return BadNetPath;                                 // BAD_NETWORK_PATH
    case 0xc000006d: case 0xc000006a: case 0xc0000064: return LogonFailure; // LOGON_FAILURE, WRONG_PASSWORD, NO_SUCH_USER
    case 0xc000006e: return 1327;                                       // ACCOUNT_RESTRICTION
    case 0xc0000071: return 1330;                                       // PASSWORD_EXPIRED
    case 0xc0000072: return 1331;                                       // ACCOUNT_DISABLED
    case 0xc0000234: return 1909;                                       // ACCOUNT_LOCKED_OUT
    case 0xc00000bb: return 50;                                         // NOT_SUPPORTED
    default: return 59;                                                 // an unexpected network error
    }
}
// The answers after which the session or the connection has to be made anew.
bool Gone(unsigned status)
{
    return status == 0xc0000203 || status == 0xc00000c9 || status == 0xc000035c || status == 0xc00000b5 ||
           status == 0xc0000128 || status == 0xc000020c || status == 0xc000020d;
}
void Login1(smb2_context *smb, const Login &login)
{
    const size_t slash = login.user.find('\\');
    if (slash != std::string::npos) smb2_set_domain(smb, login.user.substr(0, slash).c_str());
    smb2_set_user(smb, login.user.empty() ? "guest" : login.user.substr(slash == std::string::npos ? 0 : slash + 1).c_str());
    smb2_set_password(smb, login.password.c_str());
}
// One answer of the library, awaited until a deadline of our own: the
// synchronous calls of the library wait whole seconds.
struct Reply
{
    bool finished = false;
    int status = 0;
    unsigned code = 0; // the status of the server, where the library does not keep it
    void *data = nullptr;
    static void Done(smb2_context *, int status, void *data, void *self)
    {
        auto *reply = static_cast<Reply *>(self);
        reply->finished = true; reply->status = status; reply->data = data;
    }
};
// False when the connection failed under it, or the time is over.
bool Wait(smb2_context *smb, const Reply &reply, double seconds)
{
    const auto start = Clock::now();
    while (!reply.finished)
    {
        size_t count = 0;
        int timeout = -1;
        const t_socket *sockets = smb2_get_fds(smb, &count, &timeout);
        pollfd list[8];
        const size_t used = std::min<size_t>(count, 8);
        for (size_t i = 0; i < used; ++i) list[i] = {sockets[i], short(smb2_which_events(smb)), 0};
        const double left = seconds - Age(start);
        if (left <= 0) return false;
        int wait = std::min(200, int(left * 1000) + 1);
        if (timeout >= 0) wait = std::min(wait, timeout);
        const int ready = poll(list, nfds_t(used), wait);
        if (ready < 0 && errno != EINTR) return false;
        if (ready <= 0)
        {
            if (!used && smb2_service_fd(smb, -1, 0) < 0) return reply.finished;
            if (used && timeout >= 0 && smb2_service_fd(smb, -1, 0) < 0) return reply.finished;
            continue;
        }
        for (size_t i = 0; i < used; ++i)
            if (list[i].revents && smb2_service_fd(smb, list[i].fd, list[i].revents) < 0) return reply.finished;
    }
    return true;
}
// The library keeps a list of its connections without a lock of its own.
std::recursive_mutex &Contexts() { static auto *lock = new std::recursive_mutex; return *lock; }
smb2_context *NewContext() { std::lock_guard<std::recursive_mutex> guard(Contexts()); return smb2_init_context(); }
void EndContext(smb2_context *smb) { std::lock_guard<std::recursive_mutex> guard(Contexts()); smb2_destroy_context(smb); }
// A connection with its session and its share, or null and the error.
smb2_context *Connect(const std::string &address, const std::string &share, const Login &login, U &error, double seconds)
{
    const auto start = Clock::now();
    // A guest cannot sign, and a server that speaks 3.1.1 wants the request
    // for the share signed: guests get in with 3.0.2 at most.
    for (int attempt = login.user.empty() ? 0 : 1; attempt < 2; ++attempt)
    {
        const bool guest = login.user.empty(), old = guest && attempt;
        smb2_context *smb = NewContext();
        if (!smb) { error = 8; return nullptr; }
        if (old) smb2_set_version(smb, SMB2_VERSION_0302);
        Login1(smb, login);
        smb2_set_timeout(smb, std::max(1, int(seconds)));
        Reply reply;
        bool answered = !smb2_connect_share_async(smb, address.c_str(), share.c_str(), nullptr, Reply::Done, &reply) &&
                        Wait(smb, reply, seconds - Age(start));
        if (answered && !reply.status) { error = 0; return smb; }
        const unsigned status = answered ? unsigned(smb2_get_nterror(smb)) : 0;
        error = status ? ErrorOf(status) : BadNetPath;
        if (getenv("NEO98_TRACE_SMB"))
            fprintf(stderr, "SMB connect %s share %s: %s (status %08x, error %u)\n", address.c_str(), share.c_str(), smb2_get_error(smb), status, error);
        EndContext(smb);
        if (!status || !guest) return nullptr;
    }
    return nullptr;
}
// Windows' time of a time of the server, in the time zone of this computer.
Files::TimeStamp StampOf(uint64_t seconds, uint64_t nanoseconds)
{
    const time_t when = time_t(seconds);
    struct tm parts = {};
    if (!seconds || !localtime_r(&when, &parts) || parts.tm_year < 80) return {33, 0, 0}; // 1 January 1980
    return {U((parts.tm_year - 80) << 9 | (parts.tm_mon + 1) << 5 | parts.tm_mday),
            U(parts.tm_hour << 11 | parts.tm_min << 5 | parts.tm_sec / 2), U(parts.tm_sec % 2 * 100 + nanoseconds / 10000000)};
}
smb2_timeval TimeOf(const Files::TimeStamp &stamp)
{
    struct tm parts = {};
    parts.tm_year = int(stamp.date >> 9 & 127) + 80; parts.tm_mon = int(stamp.date >> 5 & 15) - 1; parts.tm_mday = int(stamp.date & 31);
    parts.tm_hour = int(stamp.time >> 11 & 31); parts.tm_min = int(stamp.time >> 5 & 63);
    parts.tm_sec = int((stamp.time & 31) * 2 + stamp.hundredths / 100); parts.tm_isdst = -1;
    smb2_timeval out = {};
    out.tv_sec = mktime(&parts); out.tv_usec = decltype(out.tv_usec)(stamp.hundredths % 100 * 10000);
    return out;
}

class Share final : public Volume::Backend
{
    // A name of a directory: how Windows sees it and how the server spells it.
    struct Item { std::string spelled; Volume::Entry entry; };
    struct Listing
    {
        Clock::time_point read, used;
        std::vector<Item> items;
        std::unordered_map<std::string, size_t> names; // capitals, long names and aliases
        U stamp = 1;
        const Item *Find(const std::string &name) const
        {
            const auto found = names.find(name);
            return found == names.end() ? nullptr : &items[found->second];
        }
    };
    // A file the server has open for us. Programs read and write in small
    // pieces, so one open file serves them until nobody has used it for a while.
    struct OpenFile
    {
        smb2fh *file = nullptr;
        bool writable = false;
        unsigned long long size = 0, next = 0, ahead_at = 0;
        std::vector<unsigned char> ahead;
        Clock::time_point used, filled;
    };
    // A listing is what the server has for as long as `Fresh`; a program that
    // goes through a large one gets all of it from the same listing.
    static constexpr double Fresh = 1.5, Walk = 0.5, Longest = 20, Idle = 2, Offline = 8, Answer = 15;
    static constexpr size_t AheadBytes = 1u << 20, Directories = 64, FilesOpen = 24;

    std::recursive_mutex lock;
    std::string server, address, share, description, title;
    Login login;
    smb2_context *smb = nullptr;
    Clock::time_point refused{};
    bool away = false;
    double patience;
    std::unordered_map<std::string, Listing> listings;
    std::unordered_map<std::string, OpenFile> files;
    std::unordered_map<std::string, unsigned> held;
    unsigned long long total_bytes = 0, free_bytes = 0;
    Clock::time_point measured{};
    U refusal = 0; // why the last directory could not be listed

    // The connection is gone, and with it every open file of the server.
    void Lose()
    {
        files.clear();
        if (smb) EndContext(smb);
        smb = nullptr;
    }
    U Ready()
    {
        if (smb) return 0;
        // A server that did not answer is not asked again for every file a
        // program looks for.
        if (away && Age(refused) < Offline) return BadNetPath;
        U error = 0;
        smb = Connect(address, share, login, error, patience);
        away = !smb;
        if (away) refused = Clock::now();
        return error;
    }
    // Runs one request: 0, or the error Windows gets. A request that ended
    // with its connection is made once more on a new one.
    template <class Start> U Ask(Start start, Reply *result = nullptr)
    {
        U error = 0;
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if ((error = Ready())) return error;
            Reply reply;
            const int queued = start(smb, reply);
            const bool answered = queued >= 0 && Wait(smb, reply, Answer);
            if (answered && reply.status >= 0) { if (result) *result = reply; return 0; }
            const unsigned status = !answered ? 0 : reply.code ? reply.code : unsigned(smb2_get_nterror(smb));
            if (getenv("NEO98_TRACE_SMB")) fprintf(stderr, "SMB \\\\%s\\%s: %s (status %08x)\n", server.c_str(), share.c_str(), smb2_get_error(smb), status);
            if (answered && status && !Gone(status)) return ErrorOf(status);
            Lose();
            error = NetNameDeleted;
        }
        away = true; refused = Clock::now();
        return error;
    }

    // "Y:\\DIR\\FILE" or "\\\\SERVER\\SHARE\\DIR\\FILE" of the store as "DIR\\FILE".
    static std::string Inside(const char *absolute)
    {
        const size_t length = strlen(absolute), named = Volume::ShareLength(absolute), top = named ? named + 1 : 3;
        return length > top ? std::string(absolute + top) : std::string();
    }
    static std::string Parent(const std::string &path)
    {
        const size_t slash = path.rfind('\\');
        return slash == std::string::npos ? std::string() : path.substr(0, slash);
    }
    static std::string Leaf(const std::string &path)
    {
        const size_t slash = path.rfind('\\');
        return slash == std::string::npos ? path : path.substr(slash + 1);
    }
    // Whether the letters alone say how the server spells the name. An
    // accent can be a letter of its own there.
    static bool Plain(const std::string &name)
    {
        for (unsigned char c : name) if (c == '~' || c == '_' || c >= 0x80) return false;
        return true;
    }
    // What the listings and the open files are kept by: the long names in
    // capitals. A DOS program names a folder by its alias, sometimes by both
    // names in one call.
    std::string Key(const std::string &path)
    {
        if (path.find('~') == std::string::npos) return Upper(path);
        std::string key;
        Follow(path, [&](const std::string &part, const Item *item) { Add(key, item ? Upper(item->entry.name) : Upper(part), '\\'); });
        return key;
    }
    // The path on the server. An alias, or a name with a letter that Windows'
    // code page does not have, is looked up in the listing of its directory.
    std::string Spelled(const std::string &path)
    {
        std::string out;
        Follow(path, [&](const std::string &part, const Item *item) { Add(out, item ? item->spelled : FromGuest(part), '/'); });
        return out;
    }
    static void Add(std::string &path, const std::string &part, char slash)
    {
        if (!path.empty()) path += slash;
        path += part;
    }
    // Each name of a path with what the listing of its directory knows of it.
    template <class Visit> void Follow(const std::string &path, Visit visit)
    {
        std::string walked;
        for (size_t at = 0; at < path.size();)
        {
            size_t end = path.find('\\', at);
            if (end == std::string::npos) end = path.size();
            const std::string part = path.substr(at, end - at), capital = Upper(part);
            const auto known = listings.find(walked);
            const Item *item = known == listings.end() ? nullptr : known->second.Find(capital);
            if (!item && !Plain(part))
                if (const auto *listing = List(walked)) item = listing->Find(capital);
            visit(part, item);
            Add(walked, item ? Upper(item->entry.name) : capital, '\\');
            at = end + 1;
        }
    }
    static U Attributes(const smb2_stat_64 &info)
    {
        U out = info.smb2_attributes & 0x27;
        if (info.smb2_type == SMB2_TYPE_DIRECTORY) out |= 16;
        return out ? out : 128;
    }
    // The alias comes from the name alone, so it is the same with and without
    // a listing: four letters, a tilde and three digits of a sum of the name.
    static void Alias(const std::string &name, char (&out)[14])
    {
        out[0] = 0;
        if (Win98ShortAlias::Short(name.c_str())) return;
        char first[13];
        Win98ShortAlias::Candidate(name.c_str(), 1, first);
        U sum = 2166136261u;
        for (unsigned char c : Upper(name)) sum = (sum ^ c) * 16777619u;
        const char *tilde = strchr(first, '~'), *dot = strchr(first, '.');
        size_t kept = std::min<size_t>(tilde ? size_t(tilde - first) : 0, 4);
        memcpy(out, first, kept);
        out[kept++] = '~';
        for (int i = 0; i < 3; ++i, sum /= 36) out[kept++] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[sum % 36];
        snprintf(out + kept, sizeof out - kept, "%s", dot ? dot : "");
    }
    static void Describe(const std::string &name, const smb2_stat_64 &info, Volume::Entry &out)
    {
        out = Volume::Entry{};
        snprintf(out.name, sizeof out.name, "%s", name.c_str());
        Alias(name, out.alias);
        out.attributes = Attributes(info);
        out.size = out.attributes & 16 ? 0 : U(std::min<unsigned long long>(info.smb2_size, 0xffffffffull));
        out.times[0] = StampOf(info.smb2_btime, info.smb2_btime_nsec);
        out.times[1] = StampOf(info.smb2_atime, info.smb2_atime_nsec);
        out.times[2] = StampOf(info.smb2_mtime, info.smb2_mtime_nsec);
    }
    static bool Recent(Listing &listing)
    {
        const double age = Age(listing.read);
        if (age >= Fresh && (age >= Longest || Age(listing.used) >= Walk)) return false;
        listing.used = Clock::now();
        return true;
    }
    // The directory as the server has it now, or not longer ago than `Fresh`.
    const Listing *List(const std::string &path)
    {
        const std::string key = Key(path);
        const auto known = listings.find(key);
        const bool again = known != listings.end();
        if (again && Recent(known->second)) return &known->second;
        const std::string spelled = Spelled(path);
        Reply reply;
        const U error = Ask([&](smb2_context *c, Reply &r) { return smb2_opendir_async(c, spelled.c_str(), Reply::Done, &r); }, &reply);
        if (error || !reply.data) { refusal = error == 2 ? 3 : error ? error : 5; listings.erase(key); return nullptr; }
        Listing next;
        next.read = next.used = Clock::now();
        auto *directory = static_cast<smb2dir *>(reply.data);
        U sum = 2166136261u;
        auto add = [&](const void *bytes, size_t count) { for (size_t i = 0; i < count; ++i) sum = (sum ^ static_cast<const unsigned char *>(bytes)[i]) * 16777619u; };
        while (const smb2dirent *found = smb2_readdir(smb, directory))
        {
            if (!strcmp(found->name, ".") || !strcmp(found->name, "..")) continue;
            Item item{found->name, {}};
            std::string name = ToGuest(item.spelled);
            if (name.empty() || name.size() > 255) continue;
            // Two names of the server can be one for Windows: letters its
            // code page does not have, and capitals on a server that tells
            // them apart. The second one gets a number.
            for (unsigned number = 2; next.names.count(Upper(name)) && number < 100; ++number)
            {
                const std::string whole = ToGuest(item.spelled);
                const size_t dot = whole.rfind('.');
                char tail[12];
                snprintf(tail, sizeof tail, "_%u", number);
                name = dot == std::string::npos || !dot ? whole + tail : whole.substr(0, dot) + tail + whole.substr(dot);
            }
            if (next.names.count(Upper(name))) continue;
            Describe(name, found->st, item.entry);
            Current(key.empty() ? Upper(name) : key + "\\" + Upper(name), item.entry);
            add(item.entry.name, strlen(item.entry.name)); add(&item.entry.size, 4); add(&item.entry.attributes, 4); add(&item.entry.times[2], sizeof item.entry.times[2]);
            next.names.emplace(Upper(name), next.items.size());
            next.items.push_back(std::move(item));
        }
        smb2_closedir(smb, directory);
        for (size_t i = 0; i < next.items.size(); ++i)
            if (next.items[i].entry.alias[0]) next.names.emplace(Upper(next.items[i].entry.alias), i);
        next.stamp = sum | 1;
        if (listings.size() >= Directories && !again)
            listings.erase(std::min_element(listings.begin(), listings.end(), [](const auto &a, const auto &b) { return a.second.read < b.second.read; }));
        return &(listings[key] = std::move(next));
    }
    // The size of a file we write is known here before the server puts it
    // into its directory.
    void Current(const std::string &key, Volume::Entry &entry) const
    {
        const auto open = files.find(key);
        if (open != files.end() && open->second.writable) entry.size = U(std::min<unsigned long long>(open->second.size, 0xffffffffull));
    }
    void Changed(const std::string &path)
    {
        listings.erase(Key(Parent(path)));
        measured = {};
    }
    void Close(std::unordered_map<std::string, OpenFile>::iterator which)
    {
        smb2fh *file = which->second.file;
        files.erase(which);
        if (smb && file)
        {
            Reply reply;
            if (smb2_close_async(smb, file, Reply::Done, &reply) < 0 || !Wait(smb, reply, Answer)) Lose();
        }
    }
    // Files nobody uses any more, and the oldest one when there are too many.
    void Tidy(bool room = false)
    {
        for (bool again = true; again;)
        {
            again = false;
            for (auto i = files.begin(); i != files.end(); ++i)
                if (Age(i->second.used) > Idle && !held.count(i->first)) { Close(i); again = true; break; }
        }
        while (room && files.size() >= FilesOpen)
        {
            const size_t before = files.size();
            Close(std::min_element(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.second.used < b.second.used; }));
            if (files.size() >= before) break;
        }
    }
    void Leave(const std::string &path)
    {
        const std::string key = Key(path);
        for (bool again = true; again;)
        {
            again = false;
            for (auto i = files.begin(); i != files.end(); ++i)
                if (i->first == key || (i->first.size() > key.size() && i->first[key.size()] == '\\' && !i->first.compare(0, key.size(), key)))
                { Close(i); again = true; break; }
        }
    }
    U Handle(const std::string &path, bool write, OpenFile *&out)
    {
        const std::string key = Key(path);
        auto found = files.find(key);
        if (found != files.end() && smb && (found->second.writable || !write))
        {
            found->second.used = Clock::now();
            out = &found->second;
            return 0;
        }
        if (found != files.end()) Close(found);
        Tidy(true);
        const std::string spelled = Spelled(path);
        Reply reply;
        U error = Ask([&](smb2_context *c, Reply &r) { return smb2_open_async(c, spelled.c_str(), write ? O_RDWR : O_RDONLY, Reply::Done, &r); }, &reply);
        if (error) return error;
        OpenFile file;
        file.file = static_cast<smb2fh *>(reply.data);
        file.writable = write;
        file.used = Clock::now();
        smb2_stat_64 info = {};
        Reply sized;
        if (smb2_fstat_async(smb, file.file, &info, Reply::Done, &sized) < 0 || !Wait(smb, sized, Answer) || sized.status < 0) { Lose(); return NetNameDeleted; }
        file.size = info.smb2_size;
        out = &(files[key] = std::move(file));
        return 0;
    }
    // A request on an open file: 0 and the count, or an error. When the
    // connection was lost the file is opened again, once.
    template <class Start> U Transfer(const std::string &path, bool write, Start start, U &count)
    {
        U error = 0;
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            OpenFile *file = nullptr;
            if ((error = Handle(path, write, file))) return error;
            Reply reply;
            if (start(smb, file->file, reply) >= 0 && Wait(smb, reply, Answer))
            {
                if (reply.status >= 0) { count = U(reply.status); return 0; }
                const unsigned status = unsigned(smb2_get_nterror(smb));
                if (status == 0xc0000011) { count = 0; return 0; } // END_OF_FILE
                if (status && !Gone(status)) return ErrorOf(status);
            }
            Lose();
            error = NetNameDeleted;
        }
        return error;
    }
    // Attributes and times of an entry: opened for that alone, set and closed
    // in one message.
    U Basic(const std::string &path, const smb2_file_basic_info &info)
    {
        const std::string spelled = Spelled(path);
        std::string windows = spelled;
        std::replace(windows.begin(), windows.end(), '/', '\\');
        return Ask([&](smb2_context *c, Reply &reply) {
            smb2_create_request create = {};
            create.requested_oplock_level = SMB2_OPLOCK_LEVEL_NONE;
            create.impersonation_level = SMB2_IMPERSONATION_IMPERSONATION;
            create.desired_access = SMB2_FILE_WRITE_ATTRIBUTES;
            create.share_access = SMB2_FILE_SHARE_READ | SMB2_FILE_SHARE_WRITE | SMB2_FILE_SHARE_DELETE;
            create.create_disposition = SMB2_FILE_OPEN;
            create.name = windows.c_str();
            auto ignore = [](smb2_context *, int, void *, void *) {};
            smb2_pdu *pdu = smb2_cmd_create_async(c, &create, ignore, nullptr);
            if (!pdu) return -ENOMEM;
            smb2_set_info_request set = {};
            smb2_file_basic_info copy = info;
            set.info_type = SMB2_0_INFO_FILE;
            set.file_info_class = SMB2_FILE_BASIC_INFORMATION;
            memcpy(set.file_id, compound_file_id, SMB2_FD_SIZE);
            set.input_data = &copy;
            // The answer to this one is what counts.
            auto answer = [](smb2_context *, int status, void *, void *self) {
                auto *r = static_cast<Reply *>(self);
                r->status = status ? -EIO : 0;
                r->code = unsigned(status);
                r->finished = true;
            };
            smb2_pdu *next = smb2_cmd_set_info_async(c, &set, answer, &reply);
            if (!next) { smb2_free_pdu(c, pdu); return -ENOMEM; }
            smb2_add_compound_pdu(c, pdu, next);
            smb2_close_request close = {};
            memcpy(close.file_id, compound_file_id, SMB2_FD_SIZE);
            next = smb2_cmd_close_async(c, &close, ignore, nullptr);
            if (!next) { smb2_free_pdu(c, pdu); return -ENOMEM; }
            smb2_add_compound_pdu(c, pdu, next);
            smb2_queue_pdu(c, pdu);
            return 0;
        });
    }

  public:
    Share(std::string server_name, std::string where, std::string share_name, Login who, smb2_context *connection, double seconds)
        : server(std::move(server_name)), address(std::move(where)), share(std::move(share_name)), login(std::move(who)), smb(connection), patience(seconds)
    {
        description = "\\\\" + server + "\\" + share;
        title = ToGuest(share).substr(0, 11);
    }
    ~Share() override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        while (smb && !files.empty()) Close(files.begin());
        Reply reply; // the last answers of a connection come while it is taken down
        if (smb && smb2_disconnect_share_async(smb, Reply::Done, &reply) >= 0) Wait(smb, reply, 1);
        Lose();
    }
    bool Volatile() override { return true; }
    U Stamp(const char *directory) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        Tidy();
        // Asked at the start of every listing, which is new unless another one
        // of the same moment is there.
        const std::string path = Inside(directory);
        if (const auto known = listings.find(Key(path)); known != listings.end()) known->second.used = {};
        const auto *listing = List(path);
        return listing ? listing->stamp : 0;
    }
    U Refusal(const char *directory) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        return List(Inside(directory)) ? 0 : refusal;
    }
    bool Find(const char *absolute, Volume::Entry &out) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute);
        if (path.empty()) { out = {}; out.attributes = 16; return true; }
        const std::string name = Leaf(path), parent = Parent(path);
        const auto known = listings.find(Key(parent));
        const bool fresh = known != listings.end() && Recent(known->second);
        const auto listed = [&](const Listing *listing)
        {
            const auto *item = listing ? listing->Find(Upper(name)) : nullptr;
            if (!item) return false;
            out = item->entry;
            Current(Key(path), out);
            return true;
        };
        if (fresh || !Plain(name)) return listed(fresh ? &known->second : List(parent));
        smb2_stat_64 info = {};
        const std::string spelled = Spelled(path);
        const U error = Ask([&](smb2_context *c, Reply &r) { return smb2_stat_async(c, spelled.c_str(), &info, Reply::Done, &r); });
        // What this user may not open is there all the same.
        if (error == AccessDenied) return listed(List(parent));
        if (error) return false;
        Describe(name, info, out);
        Current(Key(path), out);
        return true;
    }
    bool Child(const char *directory, U index, Volume::Entry &out) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(directory), key = Key(path);
        const auto known = listings.find(key);
        // The rest of a listing comes from the one its beginning came from.
        const auto *listing = index && known != listings.end() ? &known->second : List(path);
        if (!listing || index >= listing->items.size()) return false;
        out = listing->items[index].entry;
        return true;
    }
    U Read(const char *absolute, U offset, void *buffer, U size, U &done) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        done = 0;
        const std::string path = Inside(absolute);
        while (done < size)
        {
            OpenFile *file = nullptr;
            if (const U error = Handle(path, false, file)) return done ? 0 : error;
            const unsigned long long at = (unsigned long long)offset + done;
            if (at >= file->ahead_at && at < file->ahead_at + file->ahead.size() && Age(file->filled) < Idle)
            {
                const U part = U(std::min<unsigned long long>(size - done, file->ahead_at + file->ahead.size() - at));
                memcpy(static_cast<unsigned char *>(buffer) + done, file->ahead.data() + (at - file->ahead_at), part);
                done += part;
                file->next = at + part;
                continue;
            }
            // Read on in large pieces once a program reads one piece after
            // the other.
            const U most = std::max(65536u, unsigned(smb2_get_max_read_size(smb)));
            const bool onward = at && at == file->next;
            const U want = U(std::min<size_t>(most, onward ? AheadBytes : std::max<size_t>(size - done, 32768)));
            std::vector<unsigned char> bytes(want);
            U count = 0;
            const U error = Transfer(path, false, [&](smb2_context *c, smb2fh *f, Reply &r) { return smb2_pread_async(c, f, bytes.data(), want, at, Reply::Done, &r); }, count);
            if (error) return done ? 0 : error;
            if (!count) break;
            bytes.resize(count);
            const auto kept = files.find(Key(path));
            if (kept == files.end()) return NetNameDeleted;
            kept->second.ahead = std::move(bytes);
            kept->second.ahead_at = at;
            kept->second.filled = Clock::now();
        }
        return 0;
    }
    U Write(const char *absolute, U offset, const void *buffer, U size, U &done) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        done = 0;
        const std::string path = Inside(absolute);
        while (done < size)
        {
            OpenFile *file = nullptr;
            if (const U error = Handle(path, true, file)) return error;
            const U part = std::min(size - done, std::max(65536u, unsigned(smb2_get_max_write_size(smb))));
            const unsigned long long at = (unsigned long long)offset + done;
            U count = 0;
            const U error = Transfer(path, true, [&](smb2_context *c, smb2fh *f, Reply &r) { return smb2_pwrite_async(c, f, static_cast<const unsigned char *>(buffer) + done, part, at, Reply::Done, &r); }, count);
            if (error) return error;
            if (!count) return 29; // write fault
            const auto kept = files.find(Key(path));
            if (kept != files.end()) { kept->second.ahead.clear(); kept->second.size = std::max(kept->second.size, at + count); }
            done += count;
        }
        if (const auto known = listings.find(Key(Parent(path))); known != listings.end()) known->second.read = known->second.used = {};
        measured = {};
        return 0;
    }
    U Resize(const char *absolute, U size) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute);
        U count = 0;
        const U error = Transfer(path, true, [&](smb2_context *c, smb2fh *f, Reply &r) { return smb2_ftruncate_async(c, f, size, Reply::Done, &r); }, count);
        if (error) return error;
        const auto kept = files.find(Key(path));
        if (kept != files.end()) { kept->second.ahead.clear(); kept->second.size = size; }
        Changed(path);
        return 0;
    }
    U Create(const char *absolute, U attributes, bool directory, Volume::Entry &out) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute), spelled = Spelled(path);
        U error;
        if (directory)
            error = Ask([&](smb2_context *c, Reply &r) { return smb2_mkdir_async(c, spelled.c_str(), Reply::Done, &r); });
        else
        {
            Tidy(true);
            Reply reply;
            error = Ask([&](smb2_context *c, Reply &r) { return smb2_open_async(c, spelled.c_str(), O_RDWR | O_CREAT | O_EXCL, Reply::Done, &r); }, &reply);
            if (!error)
            {
                OpenFile file;
                file.file = static_cast<smb2fh *>(reply.data);
                file.writable = true;
                file.used = Clock::now();
                files[Key(path)] = std::move(file);
            }
        }
        Changed(path);
        if (error) return error;
        if (attributes & 7) SetAttributes(absolute, attributes);
        if (!Find(absolute, out))
        {
            out = {};
            snprintf(out.name, sizeof out.name, "%s", Leaf(path).c_str());
            Alias(Leaf(path), out.alias);
            out.attributes = directory ? 16 : 32;
        }
        return 0;
    }
    U Remove(const char *absolute, bool directory, bool) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute), spelled = Spelled(path), key = Key(path);
        Leave(path);
        const U error = Ask([&](smb2_context *c, Reply &r) { return directory ? smb2_rmdir_async(c, spelled.c_str(), Reply::Done, &r) : smb2_unlink_async(c, spelled.c_str(), Reply::Done, &r); });
        Changed(path);
        listings.erase(key);
        return error;
    }
    U Rename(const char *source, const char *destination) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string from = Inside(source), to = Inside(destination);
        const std::string old_name = Spelled(from), parent = Spelled(Parent(to)), leaf = FromGuest(Leaf(to));
        const std::string new_name = parent.empty() ? leaf : parent + "/" + leaf;
        Leave(from);
        Leave(to);
        const U error = Ask([&](smb2_context *c, Reply &r) { return smb2_rename_async(c, old_name.c_str(), new_name.c_str(), Reply::Done, &r); });
        // What was below a renamed directory has another path now.
        listings.clear();
        measured = {};
        return error;
    }
    void Retain(const char *absolute) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        ++held[Key(Inside(absolute))];
    }
    void Release(const char *absolute) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string key = Key(Inside(absolute));
        const auto found = held.find(key);
        if (found == held.end() || --found->second) return;
        held.erase(found);
        // Others can write the file as soon as the program has closed it.
        if (const auto open = files.find(key); open != files.end()) Close(open);
    }
    U SetAttributes(const char *absolute, U attributes) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute);
        smb2_file_basic_info info = {};
        const U bits = attributes & 0x27;
        info.file_attributes = bits ? bits : SMB2_FILE_ATTRIBUTE_NORMAL;
        const U error = Basic(path, info);
        Changed(path);
        return error;
    }
    U SetTimes(const char *absolute, const Files::TimeStamp *times) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        const std::string path = Inside(absolute);
        smb2_file_basic_info info = {};
        if (times[0].date) info.creation_time = TimeOf(times[0]);
        if (times[1].date) info.last_access_time = TimeOf(times[1]);
        if (times[2].date) info.last_write_time = TimeOf(times[2]);
        const U error = Basic(path, info);
        Changed(path);
        return error;
    }
    void Space(unsigned long long &total, unsigned long long &available) override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        if (measured == Clock::time_point{} || Age(measured) > 5)
        {
            struct smb2_statvfs info = {};
            if (!Ask([&](smb2_context *c, Reply &r) { return smb2_statvfs_async(c, "", &info, Reply::Done, &r); }))
            {
                const unsigned long long unit = info.f_bsize;
                total_bytes = unit * info.f_blocks;
                free_bytes = unit * info.f_bavail;
            }
            measured = Clock::now();
        }
        total = total_bytes;
        available = free_bytes;
    }
    const char *Label() override { return title.c_str(); }
    bool SetLabel(const char *) override { return false; }
    U Serial() override
    {
        U sum = 2166136261u;
        for (unsigned char c : Upper(description)) sum = (sum ^ c) * 16777619u;
        return sum;
    }
    void Flush() override
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        Tidy();
    }
    const char *Description() const override { return description.c_str(); }
};
} // namespace

std::string FromGuest(const std::string &guest)
{
    std::string out;
    for (unsigned char c : guest) Append(out, Win98CodePages::Wide(*Win98CodePages::session.ansi, c));
    return out;
}
std::string ToGuest(const std::string &text)
{
    const auto &page = *Win98CodePages::session.ansi;
    std::string out;
    for (size_t i = 0; i < text.size();)
    {
        const unsigned char c = (unsigned char)text[i++];
        unsigned code = c, more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 0;
        if (more) code = c & (0x3f >> more);
        while (more && i < text.size() && ((unsigned char)text[i] & 0xc0) == 0x80) { code = code << 6 | ((unsigned char)text[i++] & 0x3f); --more; }
        // A letter and its accent apart, as a Mac writes them.
        if (code >= 0x300 && code < 0x370 && !out.empty())
        {
            const unsigned whole = Win98CodePages::Compose(Win98CodePages::Wide(page, (unsigned char)out.back()), code);
            if (const unsigned byte = whole ? Win98CodePages::Narrow(page, whole) : 0) out.back() = char(byte);
            continue;
        }
        const unsigned byte = Win98CodePages::Narrow(page, code);
        // The characters a name of Windows cannot have.
        out += byte >= 32 && !strchr("\\/:*?\"<>|", int(byte)) ? char(byte) : '_';
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.back() = '_';
    return out;
}
U Shares(const std::string &address, const Login &login, std::vector<ShareInfo> &out, U seconds)
{
    U error = 0;
    smb2_context *smb = Connect(address, "IPC$", login, error, seconds);
    if (!smb) return error;
    Reply reply;
    const bool answered = !smb2_share_enum_async(smb, SMB2_SHARE_INFO_1, Reply::Done, &reply) && Wait(smb, reply, seconds);
    if (answered && !reply.status && reply.data)
    {
        auto *list = static_cast<smb2_share_enum_reply *>(reply.data);
        for (uint32_t i = 0; i < list->entries_read; ++i)
        {
            const auto &one = list->share_info.info_1[i];
            ShareInfo info;
            info.name = one.netname ? one.netname : "";
            info.comment = one.remark ? one.remark : "";
            info.type = one.type & 3;
            info.special = (one.type & 0x80000000u) != 0 || (!info.name.empty() && info.name.back() == '$');
            out.push_back(std::move(info));
        }
        smb2_free_data(smb, list);
    }
    else
    {
        const unsigned status = answered ? unsigned(smb2_get_nterror(smb)) : 0;
        error = status ? ErrorOf(status) : 59;
    }
    EndContext(smb);
    return error;
}
std::unique_ptr<Volume::Backend> Open(const std::string &server, const std::string &address, const std::string &share, const Login &login, U &error, U seconds)
{
    smb2_context *smb = Connect(address, share, login, error, seconds);
    if (!smb) return nullptr;
    return std::unique_ptr<Volume::Backend>(new Share(server, address, share, login, smb, seconds));
}
} // namespace HostSmb
