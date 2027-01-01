/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fixed-width, pointer-free interface between the host, which speaks to the
   file servers of the network, and NEO98NP.DLL (tools/network_provider/), the
   network provider of Windows. Names are in the code page of Windows. */
#ifndef NEO98_NETWORK_SHARES_ABI_H
#define NEO98_NETWORK_SHARES_ABI_H
#define NS_VERSION 1u
/* A question goes in as an NS_Request and is answered with a ticket; the
   answer is fetched with the ticket, as often as it says NS_PENDING. So a
   server that takes its time does not stop Windows. */
#define NS_IOCTL_BEGIN  0x4e530001u
#define NS_IOCTL_RESULT 0x4e530002u
#define NS_PENDING 997u /* ERROR_IO_PENDING */
#define NS_ITEMS 200
enum NS_Operation {
    NS_SERVERS = 1,  /* the computers of the network with shared folders */
    NS_SHARES,       /* the shared folders and printers of `server` */
    NS_CONNECT,      /* `server`, `share`, and `letter` or 0; flags NS_LOGIN: with `user` and `password` */
    NS_DISCONNECT,   /* `letter`, or `server` and `share`; flags NS_FORCE: with files open */
    NS_CONNECTIONS   /* what is connected: the letters, and the shares used by their name */
};
enum NS_Flags { NS_LOGIN = 1, NS_FORCE = 2 };
enum NS_Type { NS_DISK = 0, NS_PRINTER = 1 };
#pragma pack(push, 4)
typedef struct NS_Request {
    unsigned version, operation, flags, letter;
    char server[64], share[84], user[128], password[128];
} NS_Request;
/* A computer (name, comment), a share (name, comment, type) or a connection
   (name is "\\SERVER\SHARE", comment the user, letter 0 without one). */
typedef struct NS_Item { char name[148], comment[128]; unsigned type, letter; } NS_Item;
typedef struct NS_Answer { unsigned error, count; NS_Item item[NS_ITEMS]; } NS_Answer;
#pragma pack(pop)
#endif
