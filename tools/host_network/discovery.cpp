// SPDX-License-Identifier: GPL-2.0-or-later
#include "discovery.h"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <future>
#include <ifaddrs.h>
#include <map>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <random>
#include <set>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
namespace HostNetwork
{
namespace
{
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<unsigned char>;
double Left(Clock::time_point until) { return std::chrono::duration<double>(until - Clock::now()).count(); }

struct Socket
{
    int fd = -1;
    explicit Socket(int handle = -1) : fd(handle) {}
    Socket(Socket &&other) noexcept : fd(other.fd) { other.fd = -1; }
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;
    ~Socket() { if (fd >= 0) close(fd); }
};
struct Interface { in_addr address{}, broadcast{}; };
// The networks this computer is in; not itself, and no line to a single
// other end, as a VPN has.
std::vector<Interface> Interfaces()
{
    std::vector<Interface> out;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list)) return out;
    for (auto *i = list; i; i = i->ifa_next)
    {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT)) || !(i->ifa_flags & IFF_MULTICAST)) continue;
        Interface one;
        one.address = reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr;
        if (i->ifa_broadaddr) one.broadcast = reinterpret_cast<sockaddr_in *>(i->ifa_broadaddr)->sin_addr;
        out.push_back(one);
    }
    freeifaddrs(list);
    return out;
}
Socket Datagram(in_addr from, bool broadcast = false)
{
    Socket out(socket(AF_INET, SOCK_DGRAM, 0));
    if (out.fd < 0) return out;
    fcntl(out.fd, F_SETFL, fcntl(out.fd, F_GETFL) | O_NONBLOCK);
    fcntl(out.fd, F_SETFD, FD_CLOEXEC);
    sockaddr_in local{};
    local.sin_family = AF_INET; local.sin_addr = from;
    if (bind(out.fd, reinterpret_cast<sockaddr *>(&local), sizeof local)) { close(out.fd); out.fd = -1; return out; }
    if (broadcast) { int on = 1; setsockopt(out.fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof on); }
    else setsockopt(out.fd, IPPROTO_IP, IP_MULTICAST_IF, &from, sizeof from);
    return out;
}
void Send(const Socket &socket, const char *address, unsigned short port, const void *data, size_t size)
{
    sockaddr_in to{};
    to.sin_family = AF_INET; to.sin_port = htons(port); inet_pton(AF_INET, address, &to.sin_addr);
    if (sendto(socket.fd, data, size, 0, reinterpret_cast<sockaddr *>(&to), sizeof to) < 0) {}
}
std::string Text(in_addr address) { char out[INET_ADDRSTRLEN] = {}; inet_ntop(AF_INET, &address, out, sizeof out); return out; }

// ---- Multicast DNS ----------------------------------------------------------
void Word(Bytes &out, unsigned value) { out.push_back((unsigned char)(value >> 8)); out.push_back((unsigned char)value); }
void Name(Bytes &out, const std::vector<std::string> &labels)
{
    for (const auto &label : labels) { out.push_back((unsigned char)label.size()); out.insert(out.end(), label.begin(), label.end()); }
    out.push_back(0);
}
Bytes Question(const std::vector<std::vector<std::string>> &names, unsigned type)
{
    Bytes out;
    Word(out, 0); Word(out, 0); Word(out, unsigned(names.size())); Word(out, 0); Word(out, 0); Word(out, 0);
    for (const auto &name : names) { Name(out, name); Word(out, type); Word(out, 0x8001); } // the answer to this socket
    return out;
}
// The labels of a name in a message; `at` goes behind it.
bool ReadName(const unsigned char *data, size_t size, size_t &at, std::vector<std::string> &labels)
{
    size_t p = at, total = 0;
    bool jumped = false;
    labels.clear();
    for (unsigned hops = 0; p < size;)
    {
        const unsigned n = data[p];
        if ((n & 0xc0) == 0xc0)
        {
            if (p + 1 >= size || ++hops > 16) return false;
            if (!jumped) at = p + 2;
            jumped = true;
            p = (n & 0x3f) << 8 | data[p + 1];
            continue;
        }
        if (n & 0xc0) return false;
        ++p;
        if (!n) { if (!jumped) at = p; return true; }
        if (p + n > size || (total += n + 1) > 255) return false;
        labels.emplace_back(reinterpret_cast<const char *>(data + p), n);
        p += n;
    }
    return false;
}
std::string Joined(const std::vector<std::string> &labels)
{
    std::string out;
    for (const auto &label : labels) { if (!out.empty()) out += '.'; for (char c : label) out += c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
    return out;
}
struct Found
{
    struct Service { std::string title; std::vector<std::string> name, target; unsigned port = 0; };
    std::map<std::string, Service> services;
    std::map<std::string, in_addr> hosts;
    void Read(const unsigned char *data, size_t size, const std::string &wanted)
    {
        if (size < 12 || !(data[2] & 0x80)) return;
        const auto word = [&](size_t p) { return unsigned(data[p] << 8 | data[p + 1]); };
        const unsigned questions = word(4), records = word(6) + word(8) + word(10);
        size_t at = 12;
        std::vector<std::string> name;
        for (unsigned i = 0; i < questions; ++i) { if (!ReadName(data, size, at, name) || (at += 4) > size) return; }
        for (unsigned i = 0; i < records; ++i)
        {
            if (!ReadName(data, size, at, name) || at + 10 > size) return;
            const unsigned type = word(at), length = word(at + 8);
            at += 10;
            if (at + length > size) return;
            size_t inside = at;
            at += length;
            const std::string key = Joined(name);
            std::vector<std::string> other;
            if (type == 12 && key == wanted && ReadName(data, size, inside, other) && other.size() > 1)
            {
                auto &service = services[Joined(other)];
                service.name = other; service.title = other[0];
            }
            else if (type == 33 && length > 7 && name.size() > 1 && (inside += 6, ReadName(data, size, inside, other)) && !other.empty())
            {
                if (key.size() <= wanted.size() || key.compare(key.size() - wanted.size(), wanted.size(), wanted)) continue;
                auto &service = services[key];
                service.name = name; service.title = name[0]; service.target = other; service.port = word(at - length + 4);
            }
            else if (type == 1 && length == 4) memcpy(&hosts[key], data + inside, 4);
        }
    }
};

// ---- Web Services on Devices ------------------------------------------------
std::string Uuid()
{
    std::random_device random;
    unsigned v[4] = {random(), random(), random(), random()};
    char out[48];
    snprintf(out, sizeof out, "%08x-%04x-4%03x-a%03x-%04x%08x", v[0], v[1] >> 16, v[1] & 0xfff, v[2] >> 20, v[2] & 0xffff, v[3]);
    return out;
}
std::string Soap(const std::string &action, const std::string &to, const std::string &body)
{
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?><soap:Envelope xmlns:soap=\"http://www.w3.org/2003/05/soap-envelope\" "
           "xmlns:wsa=\"http://schemas.xmlsoap.org/ws/2004/08/addressing\" xmlns:wsd=\"http://schemas.xmlsoap.org/ws/2005/04/discovery\" "
           "xmlns:wsdp=\"http://schemas.xmlsoap.org/ws/2006/02/devprof\"><soap:Header><wsa:To>" + to + "</wsa:To><wsa:Action>" + action +
           "</wsa:Action><wsa:MessageID>urn:uuid:" + Uuid() + "</wsa:MessageID><wsa:ReplyTo><wsa:Address>"
           "http://schemas.xmlsoap.org/ws/2004/08/addressing/role/anonymous</wsa:Address></wsa:ReplyTo></soap:Header><soap:Body>" + body + "</soap:Body></soap:Envelope>";
}
// The text of the first element of that name, whatever its prefix.
std::string Element(const std::string &xml, const std::string &name, size_t from = 0)
{
    for (size_t at = from; (at = xml.find(name, at)) != std::string::npos; at += name.size())
    {
        size_t start = at;
        while (start && xml[start - 1] != '<' && xml[start - 1] != ' ' && xml[start - 1] != '/' && xml[start - 1] != '>') --start;
        if (!start || xml[start - 1] != '<' || (start != at && xml[at - 1] != ':')) continue;
        const char after = at + name.size() < xml.size() ? xml[at + name.size()] : 0;
        if (after != '>' && after != ' ' && after != '\r' && after != '\n') continue;
        const size_t open = xml.find('>', at), end = open == std::string::npos ? open : xml.find("</", open);
        if (end == std::string::npos || xml[open - 1] == '/') return {};
        std::string text = xml.substr(open + 1, end - open - 1);
        while (!text.empty() && isspace((unsigned char)text.back())) text.pop_back();
        size_t skip = 0;
        while (skip < text.size() && isspace((unsigned char)text[skip])) ++skip;
        return text.substr(skip);
    }
    return {};
}
Socket Connected(in_addr address, unsigned port, Clock::time_point until)
{
    Socket out(socket(AF_INET, SOCK_STREAM, 0));
    if (out.fd < 0) return out;
    fcntl(out.fd, F_SETFL, fcntl(out.fd, F_GETFL) | O_NONBLOCK);
    fcntl(out.fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int on = 1; setsockopt(out.fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    sockaddr_in to{};
    to.sin_family = AF_INET; to.sin_port = htons((unsigned short)port); to.sin_addr = address;
    if (!connect(out.fd, reinterpret_cast<sockaddr *>(&to), sizeof to)) return out;
    pollfd wait{out.fd, POLLOUT, 0};
    int error = errno == EINPROGRESS ? 0 : errno;
    socklen_t size = sizeof error;
    if (error || poll(&wait, 1, std::max(0, int(Left(until) * 1000))) <= 0 || getsockopt(out.fd, SOL_SOCKET, SO_ERROR, &error, &size) || error)
        return Socket();
    return out;
}
// What a Windows computer says about itself: "NAME/Workgroup:HOME". Only a
// computer that answered from this very address is asked.
std::string Metadata(in_addr address, const std::string &where, const std::string &device, Clock::time_point until)
{
    size_t start = where.find("http://");
    if (start == std::string::npos) return {};
    const size_t host = start + 7, slash = where.find('/', host), space = where.find(' ', host);
    const std::string place = where.substr(host, std::min(slash, space) - host);
    const std::string path = slash == std::string::npos || slash > space ? "/" : where.substr(slash, space == std::string::npos ? space : space - slash);
    const size_t colon = place.rfind(':');
    const unsigned port = colon == std::string::npos ? 80 : unsigned(atoi(place.c_str() + colon + 1));
    if (!port || port > 65535) return {};
    Socket socket = Connected(address, port, until);
    if (socket.fd < 0) return {};
    const std::string body = Soap("http://schemas.xmlsoap.org/ws/2004/09/transfer/Get", device, "");
    const std::string request = "POST " + path + " HTTP/1.1\r\nHost: " + place + "\r\nContent-Type: application/soap+xml\r\nConnection: close\r\nContent-Length: " +
                                std::to_string(body.size()) + "\r\n\r\n" + body;
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    if (send(socket.fd, request.data(), request.size(), flags) != ssize_t(request.size())) return {};
    std::string answer;
    while (answer.size() < 65536 && Left(until) > 0)
    {
        pollfd wait{socket.fd, POLLIN, 0};
        if (poll(&wait, 1, std::max(1, int(Left(until) * 1000))) <= 0) break;
        char part[4096];
        const ssize_t n = recv(socket.fd, part, sizeof part, 0);
        if (n <= 0) break;
        answer.append(part, size_t(n));
        if (answer.find("Envelope>", answer.find("Body>")) != std::string::npos && answer.find(":Envelope>", answer.size() > 32 ? answer.size() - 32 : 0) != std::string::npos) break;
    }
    return Element(answer, "Computer");
}

// ---- NetBIOS ----------------------------------------------------------------
Bytes NameQuery(const std::string &name)
{
    Bytes out;
    Word(out, 0x9898); Word(out, 0x0110); Word(out, 1); Word(out, 0); Word(out, 0); Word(out, 0);
    out.push_back(32);
    for (unsigned i = 0; i < 16; ++i)
    {
        const unsigned char c = i == 15 ? 0x20 : i < name.size() ? (unsigned char)toupper((unsigned char)name[i]) : ' ';
        out.push_back((unsigned char)('A' + (c >> 4))); out.push_back((unsigned char)('A' + (c & 15)));
    }
    out.push_back(0); Word(out, 0x20); Word(out, 1);
    return out;
}
std::string NetBios(const std::string &name, Clock::time_point until)
{
    if (name.empty() || name.size() > 15) return {};
    std::vector<Socket> sockets;
    const Bytes question = NameQuery(name);
    for (const auto &net : Interfaces())
        if (net.broadcast.s_addr)
            if (Socket one = Datagram(net.address, true); one.fd >= 0)
            {
                Send(one, Text(net.broadcast).c_str(), 137, question.data(), question.size());
                sockets.push_back(std::move(one));
            }
    while (!sockets.empty() && Left(until) > 0)
    {
        std::vector<pollfd> wait;
        for (const auto &one : sockets) wait.push_back({one.fd, POLLIN, 0});
        if (poll(wait.data(), nfds_t(wait.size()), std::max(1, int(Left(until) * 1000))) <= 0) break;
        for (const auto &one : wait)
        {
            unsigned char data[1500];
            const ssize_t n = one.revents ? recv(one.fd, data, sizeof data, 0) : 0;
            // Header, the name (34 bytes), type, class, time, length, flags, address.
            if (n >= 62 && data[0] == 0x98 && data[1] == 0x98 && (data[2] & 0x80) && !(data[3] & 15) && data[12] == 32)
            {
                in_addr address;
                memcpy(&address, data + 58, 4);
                return Text(address);
            }
        }
    }
    return {};
}
std::string Capitals(std::string text)
{
    for (auto &c : text) if (c >= 'a' && c <= 'z') c = char(c - 32);
    return text;
}
} // namespace
bool TestNetwork(std::vector<Computer> &out)
{
    const char *list = getenv("NEO98_TEST_SHARES");
    if (!list) return false;
    const std::string text = list;
    for (size_t at = 0; at < text.size();)
    {
        const size_t end = std::min(text.find(',', at), text.size()), equal = text.find('=', at);
        if (equal < end) out.push_back({text.substr(at, equal - at), text.substr(equal + 1, end - equal - 1), "Test server"});
        at = end + 1;
    }
    return true;
}
std::vector<Computer> Discover(double seconds)
{
    std::vector<Computer> out;
    if (TestNetwork(out)) return out;
    const auto until = Clock::now() + std::chrono::microseconds((long long)(seconds * 1e6));
    const std::string wanted = "_smb._tcp.local";
    const std::vector<std::string> service = {"_smb", "_tcp", "local"};
    const Bytes browse = Question({service}, 12);
    const std::string probe = Soap("http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe", "urn:schemas-xmlsoap-org:ws:2005:04:discovery",
                                   "<wsd:Probe><wsd:Types>wsdp:Device</wsd:Types></wsd:Probe>");
    struct Line { Socket names, devices; };
    std::vector<Line> lines;
    for (const auto &net : Interfaces())
    {
        Line line{Datagram(net.address), Datagram(net.address)};
        if (line.names.fd < 0 || line.devices.fd < 0) continue;
        Send(line.names, "224.0.0.251", 5353, browse.data(), browse.size());
        Send(line.devices, "239.255.255.250", 3702, probe.data(), probe.size());
        lines.push_back(std::move(line));
    }
    Found found;
    std::map<std::string, std::future<std::string>> windows; // address: what it said about itself
    std::set<std::string> asked;
    bool again = false;
    while (!lines.empty() && Left(until) > 0)
    {
        // A datagram can be lost: everything is asked twice.
        if (!again && Left(until) < seconds * 0.6)
        {
            again = true;
            for (const auto &line : lines)
            {
                Send(line.names, "224.0.0.251", 5353, browse.data(), browse.size());
                Send(line.devices, "239.255.255.250", 3702, probe.data(), probe.size());
            }
        }
        std::vector<pollfd> wait;
        for (const auto &line : lines) { wait.push_back({line.names.fd, POLLIN, 0}); wait.push_back({line.devices.fd, POLLIN, 0}); }
        if (poll(wait.data(), nfds_t(wait.size()), std::clamp(int(Left(until) * 1000), 1, 100)) <= 0) continue;
        for (size_t i = 0; i < wait.size(); ++i)
        {
            if (!wait[i].revents) continue;
            unsigned char data[9000];
            sockaddr_in from{};
            socklen_t length = sizeof from;
            const ssize_t n = recvfrom(wait[i].fd, data, sizeof data, 0, reinterpret_cast<sockaddr *>(&from), &length);
            if (n <= 0) continue;
            const std::string sender = Text(from.sin_addr);
            if (i % 2)
            {
                const std::string text(reinterpret_cast<const char *>(data), size_t(n));
                const std::string where = Element(text, "XAddrs"), device = Element(text, "Address", text.find("EndpointReference"));
                // Printers and cameras answer as well; a computer says "Computer".
                if (where.empty() || windows.count(sender) || windows.size() > 60 || text.find("Computer") == std::string::npos) continue;
                windows[sender] = std::async(std::launch::async, Metadata, from.sin_addr, where, device, until);
                continue;
            }
            found.Read(data, size_t(n), wanted);
            // What the first answer left out.
            for (auto &[key, one] : found.services)
            {
                if (one.target.empty() && asked.insert("s" + key).second)
                { const Bytes q = Question({one.name}, 33); Send(lines[i / 2].names, "224.0.0.251", 5353, q.data(), q.size()); }
                else if (!one.target.empty() && !found.hosts.count(Joined(one.target)) && asked.insert("a" + Joined(one.target)).second)
                { const Bytes q = Question({one.target}, 1); Send(lines[i / 2].names, "224.0.0.251", 5353, q.data(), q.size()); }
            }
        }
    }
    std::set<std::string> known;
    for (const auto &[key, one] : found.services)
    {
        if (one.target.empty()) continue;
        const auto host = found.hosts.find(Joined(one.target));
        if (host == found.hosts.end()) continue;
        Computer computer;
        computer.name = Capitals(one.target[0]);
        computer.address = Text(host->second) + (one.port && one.port != 445 ? ":" + std::to_string(one.port) : "");
        if (Capitals(one.title) != computer.name) computer.comment = one.title;
        if (known.insert(computer.name).second) out.push_back(std::move(computer));
    }
    for (auto &[address, said] : windows)
    {
        const std::string text = said.get();
        const std::string name = Capitals(text.substr(0, text.find('/')));
        if (!name.empty() && known.insert(name).second) out.push_back({name, address, {}});
    }
    std::sort(out.begin(), out.end(), [](const Computer &a, const Computer &b) { return a.name < b.name; });
    return out;
}
std::string Resolve(const std::string &name, double seconds)
{
    std::vector<Computer> test;
    if (TestNetwork(test))
    {
        for (const auto &one : test) if (Capitals(one.name) == Capitals(name)) return one.address;
        return {};
    }
    in_addr number;
    if (inet_pton(AF_INET, name.c_str(), &number) == 1) return name;
    const auto until = Clock::now() + std::chrono::microseconds((long long)(seconds * 1e6));
    // The resolver of the system waits as long as it likes, so each question
    // has a thread that may outlive this call.
    struct Answers
    {
        std::mutex lock;
        std::condition_variable wake;
        std::string address[3];
        bool done[3] = {};
    };
    auto answers = std::make_shared<Answers>();
    const auto ask = [&](int index, std::string text, bool broadcast) {
        std::thread([answers, index, text, broadcast, until] {
            std::string address;
            if (broadcast) address = NetBios(text, until);
            else
            {
                addrinfo hints{}, *list = nullptr;
                hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
                if (!getaddrinfo(text.c_str(), nullptr, &hints, &list) && list) address = Text(reinterpret_cast<sockaddr_in *>(list->ai_addr)->sin_addr);
                if (list) freeaddrinfo(list);
            }
            std::lock_guard<std::mutex> guard(answers->lock);
            answers->address[index] = address; answers->done[index] = true;
            answers->wake.notify_all();
        }).detach();
    };
    const bool whole = name.find('.') != std::string::npos;
    if (whole) answers->done[1] = answers->done[2] = true;
    ask(0, name, false);
    if (!whole) { ask(1, name + ".local", false); ask(2, name, true); }
    std::unique_lock<std::mutex> guard(answers->lock);
    for (;;)
    {
        // The local network goes before what a name server of the provider
        // may answer for a name without a domain.
        for (int i : {1, 2}) if (!answers->address[i].empty()) return answers->address[i];
        if (!answers->address[0].empty() && ((answers->done[1] && answers->done[2]) || Left(until) < seconds * 0.5)) return answers->address[0];
        if ((answers->done[0] && answers->done[1] && answers->done[2]) || Left(until) <= 0) return answers->address[0];
        answers->wake.wait_for(guard, std::chrono::milliseconds(50));
    }
}
} // namespace HostNetwork
