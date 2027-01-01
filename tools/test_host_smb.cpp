// SPDX-License-Identifier: GPL-2.0-or-later
// tools/test_host_smb.py: a share of a Samba server as drive Y: of the file
// store Windows programs use. ADDRESS USER PASSWORD FOLDER, where FOLDER is
// what the server shares as "files": every change is looked at from both sides.
#include "host_smb.h"
#include "../src/files.h"
#include "../src/win98_code_pages.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>
using U = unsigned;
static unsigned failures = 0;
#define CHECK(what, ...) do { const bool okay = (what); if (!okay) ++failures; printf("%s   ", okay ? "ok" : "FAIL"); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
static std::string Slurp(const std::string &path) { std::ifstream in(path, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::string Names(Files::Store &store, const char *directory)
{
    U node = 0, cursor = 0, child = 0;
    std::string out;
    if (const U error = store.Lookup(directory, node)) return "error " + std::to_string(error);
    if (const U error = store.Reach(node)) return "error " + std::to_string(error);
    while (!store.EnumerateNext(node, cursor, child)) out += std::string(out.empty() ? "" : "|") + store.Get(child)->name;
    return out;
}
int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    const std::string address = argv[1], folder = argv[4];
    const HostSmb::Login user{argv[2], argv[3]}, guest;
    std::vector<HostSmb::ShareInfo> shares;
    // Samba starts the program that lists them at the first question.
    U error = 59;
    for (int attempt = 0; attempt < 5 && error; ++attempt) error = HostSmb::Shares(address, guest, shares);
    std::string seen;
    for (const auto &share : shares) seen += share.name + (share.special ? "* " : " ");
    CHECK(!error && seen.find("files ") != std::string::npos && seen.find("open ") != std::string::npos && seen.find("hidden$* ") != std::string::npos, "shares for a guest: %s(error %u)", seen.c_str(), error);
    CHECK(!HostSmb::Open("SRV", address, "files", {user.user, "wrong"}, error) && error == HostSmb::LogonFailure, "a wrong password: error %u", error);
    CHECK(!HostSmb::Open("SRV", address, "files", guest, error) && error == HostSmb::AccessDenied, "a guest where only a user may: error %u", error);
    CHECK(!HostSmb::Open("SRV", address, "nothere", user, error) && error == HostSmb::BadNetName, "a share there is not: error %u", error);
    CHECK(HostSmb::Open("SRV", address, "open", guest, error) != nullptr, "a guest in the open share: error %u", error);
    auto began = std::chrono::steady_clock::now();
    CHECK(!HostSmb::Open("SRV", "127.0.0.1:1", "files", user, error) && error == HostSmb::BadNetPath, "no server: error %u", error);
    CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() < 3, "said at once");

    auto drive = HostSmb::Open("SRV", address, "files", user, error);
    CHECK(drive != nullptr, "the share of the user: error %u", error);
    if (!drive) return 1;
    Files::Configure(4096, 64u << 20);
    Volume::Mount('Y', drive.get(), 4, true);
    Files::Store store;
    Files::Session files(store);
    CHECK(store.DriveType('Y') == 4 && !strcmp(store.DriveLabel('Y'), "files"), "drive Y: is a remote drive named %s", store.DriveLabel('Y'));
    unsigned long long total = 0, room = 0;
    store.DriveSpace('Y', total, room);
    CHECK(total > (1u << 20) && room && room <= total, "space: %llu MB of %llu MB", room >> 20, total >> 20);

    // A file written by Windows is on the server, byte by byte.
    std::string text;
    for (int i = 0; i < 300000; ++i) text += char('A' + i * 7 % 26);
    U h = 0, status = 0, done = 0, whole = 0;
    CHECK(!files.Open("Y:\\Letter to Bob.txt", 3, 0, 2, 32, h, status), "a new file");
    for (U at = 0; at < text.size(); at += done) if (files.Write(h, text.data() + at, std::min<U>(4096, U(text.size()) - at), done) || !done) break;
    Files::TimeStamp when{(2001 - 1980) << 9 | 2 << 5 | 3, 4 << 11 | 5 << 5 | 3, 0};
    CHECK(!files.SetTime(h, 2, when), "its time");
    CHECK(!files.Close(h), "closed");
    CHECK(Slurp(folder + "/Letter to Bob.txt") == text, "the server has all %zu bytes", text.size());
    struct stat info = {};
    stat((folder + "/Letter to Bob.txt").c_str(), &info);
    const struct tm parts = *localtime(&info.st_mtime);
    CHECK(parts.tm_year == 101 && parts.tm_mon == 1 && parts.tm_mday == 3 && parts.tm_hour == 4 && parts.tm_min == 5 && parts.tm_sec == 6, "with the time of Windows");
    // The alias opens it, and reading gives the same bytes.
    U node = 0;
    CHECK(!store.Lookup("Y:\\letter to bob.TXT", node), "found without regard to capitals");
    const std::string alias = store.Get(node)->alias;
    CHECK(alias.size() == 12 && alias[4] == '~' && alias.substr(8) == ".TXT", "its alias %s", alias.c_str());
    CHECK(!files.Open(("Y:\\" + alias).c_str(), 1, 1, 3, 0, h, status) && !files.Size(h, whole) && whole == text.size(), "opened by the alias, %u bytes", whole);
    std::string back(text.size(), 0);
    for (U at = 0; at < back.size(); at += done) if (files.Read(h, &back[at], 1000, done) || !done) break;
    CHECK(back == text, "the bytes come back");
    U position = 0;
    CHECK(!files.Seek(h, 123456, 0, position) && !files.Read(h, &back[0], 10, done) && done == 10 && !back.compare(0, 10, text, 123456, 10), "and from the middle");
    files.Close(h);

    // What others put on the server appears, and what they take away is gone.
    CHECK(Names(store, "Y:\\").find("New from the server") == std::string::npos, "before");
    std::ofstream(folder + "/New from the server.doc") << "hello";
    std::this_thread::sleep_for(std::chrono::milliseconds(1700));
    CHECK(Names(store, "Y:\\").find("New from the server.doc") != std::string::npos, "a file another computer wrote is listed");
    CHECK(!store.Lookup("Y:\\New from the server.doc", node) && store.Get(node)->size == 5, "with its size");
    std::ofstream(folder + "/New from the server.doc") << "hello again";
    std::this_thread::sleep_for(std::chrono::milliseconds(1700));
    Names(store, "Y:\\");
    CHECK(!store.Lookup("Y:\\New from the server.doc", node) && store.Get(node)->size == 11, "a changed one has its new size");
    unlink((folder + "/New from the server.doc").c_str());
    std::this_thread::sleep_for(std::chrono::milliseconds(1700));
    CHECK(Names(store, "Y:\\").find("New from the server") == std::string::npos && store.Lookup("Y:\\New from the server.doc", node) == 2, "and one it removed is gone");

    // Folders, names with accents, renaming, attributes, removing.
    CHECK(!store.MakeDirectory("Y:\\Papers \xe9") && !stat((folder + "/Papers é").c_str(), &info) && S_ISDIR(info.st_mode), "a folder with an accent");
    CHECK(!store.Seed("Y:\\Papers \xe9\\Price 5\x80.bmp", "BM", 2) && Slurp(folder + "/Papers é/Price 5€.bmp") == "BM", "a file with a euro sign in it");
    CHECK(store.MakeDirectory("Y:\\Papers \xe9") == 183, "a folder that is there already");
    std::ofstream(folder + "/Papers é/\xe6\x97\xa5\xe6\x9c\xac.txt") << "nihon";
    std::ofstream(folder + "/Papers é/e\xcc\x81te\xcc\x81.txt") << "summer";
    std::this_thread::sleep_for(std::chrono::milliseconds(1700));
    const std::string listed = Names(store, "Y:\\Papers \xe9");
    CHECK(listed.find("__.txt") != std::string::npos && listed.find("\xe9t\xe9.txt") != std::string::npos, "names Windows cannot write and names of a Mac");
    CHECK(!files.Open("Y:\\Papers \xe9\\__.txt", 1, 1, 3, 0, h, status) && !files.Read(h, &back[0], 10, done) && back.substr(0, done) == "nihon", "still open");
    files.Close(h);
    // A DOS program names a folder by its alias and by its name in turn.
    CHECK(!store.Lookup("Y:\\Papers \xe9", node) && store.Get(node)->alias[0], "the folder's alias %s", store.Get(node)->alias);
    const std::string shorter = std::string("Y:\\") + store.Get(node)->alias, longer = "Y:\\Papers \xe9";
    Volume::Entry entry;
    drive->Stamp(longer.c_str());
    drive->Stamp(shorter.c_str());
    CHECK(!drive->Create((longer + "\\both.txt").c_str(), 32, false, entry) && drive->Find((shorter + "\\BOTH.TXT").c_str(), entry), "a file made in the one is in the other");
    CHECK(!drive->Write((shorter + "\\BOTH.TXT").c_str(), 0, "both", 4, done) && drive->Find((longer + "\\both.txt").c_str(), entry) && entry.size == 4, "with its size");
    CHECK(!drive->Remove((shorter + "\\BOTH.TXT").c_str(), false, false) && !drive->Find((longer + "\\both.txt").c_str(), entry), "and gone from both");
    CHECK(!store.Rename("Y:\\Letter to Bob.txt", "Y:\\Papers \xe9\\Letter.txt") && Slurp(folder + "/Papers é/Letter.txt") == text && access((folder + "/Letter to Bob.txt").c_str(), F_OK), "moved into the folder");
    CHECK(!store.Attributes("Y:\\Papers \xe9\\Letter.txt", 33), "read-only");
    CHECK(store.Remove("Y:\\Papers \xe9\\Letter.txt", false) == 5, "cannot be removed then");
    CHECK(!store.Attributes("Y:\\Papers \xe9\\Letter.txt", 32) && !store.Remove("Y:\\Papers \xe9\\Letter.txt", false) && access((folder + "/Papers é/Letter.txt").c_str(), F_OK), "and now it can");
    CHECK(store.Remove("Y:\\Papers \xe9", true) == 145, "a folder with files in it stays");
    CHECK(!files.Copy("Y:\\Papers \xe9\\Price 5\x80.bmp", "C:\\P.BMP", false) && !files.Copy("C:\\P.BMP", "Y:\\Copy.bmp", true) && Slurp(folder + "/Copy.bmp") == "BM", "copied to C: and back");
    CHECK(!files.Open("Y:\\Copy.bmp", 2, 0, 3, 0, h, status) && !files.Seek(h, 1, 0, position) && !files.Truncate(h) && !files.Close(h) && Slurp(folder + "/Copy.bmp") == "B", "shortened");
    for (const char *name : {"Y:\\Papers \xe9\\Price 5\x80.bmp", "Y:\\Papers \xe9\\__.txt", "Y:\\Papers \xe9\\\xe9t\xe9.txt", "Y:\\Copy.bmp"}) if (const U left = store.Remove(name, false)) printf("     %s: %u\n", name, left);
    CHECK(!store.Remove("Y:\\Papers \xe9", true) && access((folder + "/Papers é").c_str(), F_OK), "an empty one goes");
    CHECK(store.MakeDirectory("Y:\\no\\such") == 3 && files.Open("Y:\\nothing.txt", 1, 1, 3, 0, h, status) == 2, "what is not there");

    // Speed, and one file held open while its connection ends (the script
    // ends the server's process for it when it reads the line).
    std::string big(8u << 20, 'x');
    began = std::chrono::steady_clock::now();
    files.Open("Y:\\big.bin", 3, 0, 2, 32, h, status);
    for (U at = 0; at < big.size(); at += done) if (files.Write(h, big.data() + at, 32768, done) || !done) break;
    files.Close(h);
    const double writing = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    began = std::chrono::steady_clock::now();
    U sum = 0;
    files.Open("Y:\\big.bin", 1, 1, 3, 0, h, status);
    while (!files.Read(h, &big[0], 4096, done) && done) sum += done;
    const double reading = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    CHECK(sum == big.size(), "8 MB written in %.2f s and read in %.2f s", writing, reading);
    files.Seek(h, 0, 0, position);
    printf("END THE CONNECTION\n"); fflush(stdout);
    getchar();
    std::this_thread::sleep_for(std::chrono::milliseconds(2200));
    CHECK(!files.Read(h, &big[0], 4096, done) && done == 4096, "the file is read on over a new connection");
    files.Close(h);
    CHECK(!store.Remove("Y:\\big.bin", false), "removed");
    // Nothing in a folder, and a folder nobody may look into, are not the same.
    mkdir((folder + "/empty").c_str(), 0755); mkdir((folder + "/locked").c_str(), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(2200));
    CHECK(Names(store, "Y:\\empty").empty(), "an empty folder: '%s'", Names(store, "Y:\\empty").c_str());
    const std::string locked = Names(store, "Y:\\locked"), there = Names(store, "Y:\\");
    CHECK(locked == "error 5", "a locked folder: %s", locked.c_str());
    printf("END THE SERVER\n"); fflush(stdout);
    getchar();
    std::this_thread::sleep_for(std::chrono::milliseconds(2200));
    began = std::chrono::steady_clock::now();
    const std::string gone = Names(store, "Y:\\");
    CHECK(there.find("locked") != std::string::npos && (gone == "error 53" || gone == "error 64"), "the server is gone: %s, before %s", gone.c_str(), there.c_str());
    CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() < 5, "said soon");
    printf("%s\n", failures ? "HOST SMB FAIL" : "HOST SMB PASS");
    return failures != 0;
}
