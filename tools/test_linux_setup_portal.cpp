// SPDX-License-Identifier: GPL-2.0-or-later
// The setup asks a stand-in for the desktop portal on a private bus.
#include "host_setup_linux.h"
#include <thread>

static bool Usable(unsigned version)
{
    char *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    GMainContext *context = g_main_context_new();
    // The objects of a connection answer in the context that registered them.
    g_main_context_push_thread_default(context);
    GDBusConnection *bus = g_dbus_connection_new_for_address_sync(address,
        GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
        nullptr, nullptr, nullptr);
    g_assert_nonnull(bus);
    GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='org.freedesktop.portal.FileChooser'>"
        "<property name='version' type='u' access='read'/></interface></node>", nullptr);
    static const GDBusInterfaceVTable table = {nullptr, +[](GDBusConnection *, const char *, const char *, const char *,
        const char *, GError **, gpointer data) { return g_variant_new_uint32(*static_cast<unsigned *>(data)); }, nullptr, {}};
    g_assert_cmpuint(g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", node->interfaces[0], &table,
        &version, nullptr, nullptr), !=, 0);
    g_main_context_pop_thread_default(context);
    GVariant *owned = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "RequestName", g_variant_new("(su)", "org.freedesktop.portal.Desktop", 0u), nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr);
    g_assert_nonnull(owned); g_variant_unref(owned);
    GMainLoop *loop = g_main_loop_new(context, FALSE);
    std::thread portal([loop] { g_main_loop_run(loop); });
    const bool usable = LinuxSetup::HasFileChooserPortal();
    while (!g_main_loop_is_running(loop)) g_usleep(1000);
    g_main_loop_quit(loop); portal.join();
    g_dbus_connection_close_sync(bus, nullptr, nullptr);
    g_main_loop_unref(loop); g_dbus_node_info_unref(node); g_object_unref(bus); g_main_context_unref(context); g_free(address);
    return usable;
}
int main()
{
    g_assert_false(LinuxSetup::HasFileChooserPortal()); // a bus without a portal
    g_assert_false(Usable(2));                          // picks no folders
    g_assert_true(Usable(3));
    puts("LINUX SETUP PORTAL PASS: none, too old, usable");
}
