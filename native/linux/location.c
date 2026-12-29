// <location> on Linux: GeoClue 2 (org.freedesktop.GeoClue2), the desktop's location service,
// over D-Bus with GIO, which GTK already links. location_start gets a client for the app's id
// (its .desktop file's name: the desktop's agent asks the user once, by that name), sets the
// accuracy and starts it; each LocationUpdated becomes a "fix" on the "location" channel.
// "denied" when GeoClue or its agent refuses the app, "unavailable" when there is no GeoClue
// (or no session and system bus to reach it).
#include <float.h>
#include <stdio.h>
#include <string.h>
#include "ui_native.h"

static const char *kName = "org.freedesktop.GeoClue2";

static GDBusConnection *bus;
static char *client;         // the client's object path, once GeoClue gave one
static int running, precise;
static int asking;           // a GetClient is on its way
static guint updates;        // the subscription to the client's LocationUpdated
static guint generation;     // a start or stop makes the answers of earlier calls stale

static void emitFailure(GError *error) {
    int denied = error && (g_dbus_error_is_remote_error(error) &&
                           strstr(g_dbus_error_get_remote_error(error), "AccessDenied") != NULL);
    ui_native_emit("location", denied ? "denied" : "unavailable");
}

static double property(GVariant *properties, const char *name, double unknown) {
    double value = unknown;
    if (!g_variant_lookup(properties, name, "d", &value)) return unknown;
    return value;
}

// A Location object's properties, read at once, as a fix.
static void readLocation(GObject *source, GAsyncResult *result, gpointer data) {
    guint asked = GPOINTER_TO_UINT(data);
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    if (!reply) return;
    if (running && asked == generation) {
        GVariant *properties = NULL;
        g_variant_get(reply, "(@a{sv})", &properties);
        double altitude = property(properties, "Altitude", -DBL_MAX);
        double speed = property(properties, "Speed", -1), heading = property(properties, "Heading", -1);
        guint64 seconds = 0, micros = 0;
        GVariant *stamp = g_variant_lookup_value(properties, "Timestamp", G_VARIANT_TYPE("(tt)"));
        if (stamp) {
            g_variant_get(stamp, "(tt)", &seconds, &micros);
            g_variant_unref(stamp);
        }
        char height[32];
        if (altitude > -DBL_MAX) snprintf(height, sizeof height, "%.2f", altitude);
        else snprintf(height, sizeof height, "-");
        char payload[256];
        snprintf(payload, sizeof payload, "fix %.7f %.7f %.2f %s %.2f %.2f %lld", property(properties, "Latitude", 0),
                 property(properties, "Longitude", 0), property(properties, "Accuracy", 0), height,
                 speed >= 0 ? speed : -1.0, heading >= 0 ? heading : -1.0,
                 (long long)(seconds * 1000 + micros / 1000));
        ui_native_emit("location", payload);
        g_variant_unref(properties);
    }
    g_variant_unref(reply);
}

static void onUpdated(GDBusConnection *connection, const char *sender, const char *path, const char *interface,
                      const char *signal, GVariant *parameters, gpointer data) {
    (void)connection; (void)sender; (void)path; (void)interface; (void)signal; (void)data;
    const char *before = NULL, *now = NULL;
    g_variant_get(parameters, "(&o&o)", &before, &now);
    if (!running || !now) return;
    g_dbus_connection_call(bus, kName, now, "org.freedesktop.DBus.Properties", "GetAll",
                           g_variant_new("(s)", "org.freedesktop.GeoClue2.Location"), G_VARIANT_TYPE("(a{sv})"),
                           G_DBUS_CALL_FLAGS_NONE, 5000, NULL, readLocation, GUINT_TO_POINTER(generation));
}

static void started(GObject *source, GAsyncResult *result, gpointer data) {
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    if (reply) g_variant_unref(reply);
    else if (running && GPOINTER_TO_UINT(data) == generation) emitFailure(error);
    if (error) g_error_free(error);
}

static void setProperty(const char *name, GVariant *value) {
    g_dbus_connection_call(bus, kName, client, "org.freedesktop.DBus.Properties", "Set",
                           g_variant_new("(ssv)", "org.freedesktop.GeoClue2.Client", name, value), NULL,
                           G_DBUS_CALL_FLAGS_NONE, 5000, NULL, NULL, NULL);
}

// Start the client: its id, the accuracy (8 exact, 5 street level), then Start, in order on
// the bus.
static void startClient(void) {
    const char *app = g_get_prgname();
    setProperty("DesktopId", g_variant_new_string(app ? app : "org.eskiu.app"));
    setProperty("RequestedAccuracyLevel", g_variant_new_uint32(precise ? 8 : 5));
    g_dbus_connection_call(bus, kName, client, "org.freedesktop.GeoClue2.Client", "Start", NULL, NULL,
                           G_DBUS_CALL_FLAGS_NONE, 30000, NULL, started, GUINT_TO_POINTER(generation));
}

static void dropClient(void) {
    if (updates) g_dbus_connection_signal_unsubscribe(bus, updates);
    updates = 0;
    g_free(client);
    client = NULL;
}

static void gotClient(GObject *source, GAsyncResult *result, gpointer data) {
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    (void)data;
    asking = 0;
    if (!reply) {
        if (running) emitFailure(error);
        g_error_free(error);
        return;
    }
    const char *path = NULL;
    g_variant_get(reply, "(&o)", &path);
    dropClient();
    client = g_strdup(path);
    g_variant_unref(reply);
    updates = g_dbus_connection_signal_subscribe(bus, kName, "org.freedesktop.GeoClue2.Client", "LocationUpdated",
                                                 client, NULL, G_DBUS_SIGNAL_FLAGS_NONE, onUpdated, NULL, NULL);
    // Started since, or stopped and started again: this client serves the latest start.
    if (running) startClient();
}

static void askClient(void) {
    if (asking) return;
    asking = 1;
    g_dbus_connection_call(bus, kName, "/org/freedesktop/GeoClue2/Manager", "org.freedesktop.GeoClue2.Manager",
                           "GetClient", NULL, G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, 10000, NULL, gotClient, NULL);
}

// GeoClue is there: at the start, or again after onGone.
static void onThere(GDBusConnection *connection, const char *name, const char *owner, gpointer data) {
    (void)connection; (void)name; (void)owner; (void)data;
    if (running && !client) askClient();
}

// GeoClue ended (it does when idle, or was updated): its client went with it.
static void onGone(GDBusConnection *connection, const char *name, gpointer data) {
    (void)connection; (void)name; (void)data;
    if (!client) return;
    dropClient();
    if (running) askClient();
}

// location_supported: GeoClue runs or D-Bus can start it on the system bus. Asked once.
int location_native_supported(void) {
    static int answer = -1;
    if (answer >= 0) return answer;
    answer = 0;
    GDBusConnection *system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
    if (!system) return 0;
    const char *calls[] = {"NameHasOwner", "ListActivatableNames"};
    for (int i = 0; i < 2 && !answer; i++) {
        GVariant *reply = g_dbus_connection_call_sync(system, "org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                      "org.freedesktop.DBus", calls[i],
                                                      i == 0 ? g_variant_new("(s)", kName) : NULL, NULL,
                                                      G_DBUS_CALL_FLAGS_NONE, 2000, NULL, NULL);
        if (!reply) continue;
        if (i == 0) {
            gboolean owned = FALSE;
            g_variant_get(reply, "(b)", &owned);
            answer = owned ? 1 : 0;
        } else {
            GVariantIter *names = NULL;
            const char *name = NULL;
            g_variant_get(reply, "(as)", &names);
            while (g_variant_iter_next(names, "&s", &name)) {
                if (!strcmp(name, kName)) answer = 1;
            }
            g_variant_iter_free(names);
        }
        g_variant_unref(reply);
    }
    g_object_unref(system);
    return answer;
}

void location_start(int wanted) {
    running = 1;
    precise = wanted;
    generation++;
    if (!bus) {
        bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
        if (bus) g_bus_watch_name_on_connection(bus, kName, G_BUS_NAME_WATCHER_FLAGS_NONE, onThere, onGone, NULL, NULL);
    }
    if (!bus) {
        ui_native_emit("location", "unavailable");
        return;
    }
    if (client) {
        startClient();
        return;
    }
    askClient();
}

void location_stop(void) {
    running = 0;
    generation++;
    if (!bus || !client) return;
    g_dbus_connection_call(bus, kName, client, "org.freedesktop.GeoClue2.Client", "Stop", NULL, NULL,
                           G_DBUS_CALL_FLAGS_NONE, 5000, NULL, NULL, NULL);
}
