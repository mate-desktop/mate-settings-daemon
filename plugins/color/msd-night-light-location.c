/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2026 Kerem Soke
 * Copyright (C) 2026 MATE Developers
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://www.gnu.org/licenses/>.
 *
 */

/*
 * Where the user is, for the automatic sunset/sunrise schedule.
 *
 * Like gnome-settings-daemon, this asks GeoClue first. GNOME uses
 * libgeoclue; here GeoClue is spoken to over D-Bus so that no new
 * dependency is needed. MATE has no GeoClue agent, so GeoClue only answers
 * if mate-settings-daemon is allowed in its configuration (we install
 * /etc/geoclue/conf.d/mate-settings-daemon.conf for that).
 *
 * When GeoClue is unavailable, has not answered yet, or is turned off,
 * this falls back to the MATE clock applet's home location (the city
 * marked as current in its Locations tab), when that city is in the
 * system timezone, which is what the applet itself requires before using
 * it.
 */

#include "config.h"

#include <string.h>
#include <gio/gio.h>

#include "msd-night-light-location.h"

#define GEOCLUE_BUS_NAME                "org.freedesktop.GeoClue2"
#define GEOCLUE_MANAGER_PATH            "/org/freedesktop/GeoClue2/Manager"
#define GEOCLUE_MANAGER_INTERFACE       "org.freedesktop.GeoClue2.Manager"
#define GEOCLUE_CLIENT_INTERFACE        "org.freedesktop.GeoClue2.Client"
#define GEOCLUE_LOCATION_INTERFACE      "org.freedesktop.GeoClue2.Location"
#define GEOCLUE_ACCURACY_LEVEL_CITY     4
#define DESKTOP_ID                      "mate-settings-daemon"

#define PANEL_SCHEMA                    "org.mate.panel"
#define PANEL_OBJECT_SCHEMA             "org.mate.panel.object"
#define CLOCK_SCHEMA                    "org.mate.panel.applet.clock"

struct _MsdNightLightLocation {
        GObject          parent;

        /* GeoClue */
        GCancellable    *cancellable;
        GDBusConnection *system_bus;
        gchar           *client_path;
        guint            location_updated_id;
        gboolean         geoclue_valid;
        gdouble          geoclue_latitude;
        gdouble          geoclue_longitude;

        /* clock applet */
        GSettings       *panel_settings;
        GPtrArray       *clock_settings;
        GFileMonitor    *localtime_monitor;
        gboolean         clock_valid;
        gdouble          clock_latitude;
        gdouble          clock_longitude;
};

enum {
        CHANGED,
        LAST_SIGNAL
};

static guint signals[LAST_SIGNAL] = { 0 };

G_DEFINE_TYPE (MsdNightLightLocation, msd_night_light_location, G_TYPE_OBJECT)

static gboolean
coordinates_valid (gdouble latitude, gdouble longitude)
{
        return latitude >= -90.f && latitude <= 90.f &&
               longitude >= -180.f && longitude <= 180.f;
}

gboolean
msd_night_light_location_get_coordinates (MsdNightLightLocation *self,
                                          gdouble               *latitude,
                                          gdouble               *longitude)
{
        if (self->geoclue_valid) {
                *latitude = self->geoclue_latitude;
                *longitude = self->geoclue_longitude;
                return TRUE;
        }
        if (self->clock_valid) {
                *latitude = self->clock_latitude;
                *longitude = self->clock_longitude;
                return TRUE;
        }
        return FALSE;
}

/* ---- the clock applet ---- */

/* The system timezone, e.g. "Europe/Istanbul". */
static gchar *
get_system_timezone (void)
{
        const gchar *tz = g_getenv ("TZ");
        g_autofree gchar *link = NULL;
        const gchar *p;

        if (tz != NULL && *tz != '\0')
                return g_strdup (tz[0] == ':' ? tz + 1 : tz);

        link = g_file_read_link ("/etc/localtime", NULL);
        if (link != NULL && (p = strstr (link, "zoneinfo/")) != NULL)
                return g_strdup (p + strlen ("zoneinfo/"));

        return NULL;
}

static gchar *
xml_unescape (const gchar *s)
{
        GString *out = g_string_new (NULL);
        const gchar *p;

        /* the attributes only ever use the five predefined entities */
        for (p = s; *p != '\0'; p++) {
                if (*p != '&') {
                        g_string_append_c (out, *p);
                } else if (g_str_has_prefix (p, "&amp;")) {
                        g_string_append_c (out, '&');
                        p += 4;
                } else if (g_str_has_prefix (p, "&quot;")) {
                        g_string_append_c (out, '"');
                        p += 5;
                } else if (g_str_has_prefix (p, "&apos;")) {
                        g_string_append_c (out, '\'');
                        p += 5;
                } else if (g_str_has_prefix (p, "&lt;")) {
                        g_string_append_c (out, '<');
                        p += 3;
                } else if (g_str_has_prefix (p, "&gt;")) {
                        g_string_append_c (out, '>');
                        p += 3;
                } else {
                        g_string_append_c (out, *p);
                }
        }
        return g_string_free (out, FALSE);
}

/* Parse one entry of the applet's "cities" key, e.g.
 * <location name="" city="Vancouver" timezone="America/Vancouver"
 *  latitude="49.18" longitude="-123.16" code="CYVR" current="true"/> */
gboolean
msd_night_light_location_parse_city (const gchar  *xml,
                                     gchar       **timezone,
                                     gdouble      *latitude,
                                     gdouble      *longitude,
                                     gboolean     *current)
{
        g_autoptr(GRegex) regex = NULL;
        g_autoptr(GMatchInfo) match = NULL;
        g_autofree gchar *tz = NULL;
        gdouble lat = 1000, lon = 1000;
        gboolean cur = FALSE;

        while (g_ascii_isspace (*xml))
                xml++;
        if (!g_str_has_prefix (xml, "<location "))
                return FALSE;

        regex = g_regex_new ("([a-z_]+)=\"([^\"]*)\"", 0, 0, NULL);
        g_regex_match (regex, xml, 0, &match);
        while (g_match_info_matches (match)) {
                g_autofree gchar *key = g_match_info_fetch (match, 1);
                g_autofree gchar *raw = g_match_info_fetch (match, 2);
                g_autofree gchar *value = xml_unescape (raw);

                if (g_strcmp0 (key, "timezone") == 0) {
                        g_free (tz);
                        tz = g_steal_pointer (&value);
                } else if (g_strcmp0 (key, "latitude") == 0) {
                        lat = g_ascii_strtod (value, NULL);
                } else if (g_strcmp0 (key, "longitude") == 0) {
                        lon = g_ascii_strtod (value, NULL);
                } else if (g_strcmp0 (key, "current") == 0) {
                        cur = g_strcmp0 (value, "true") == 0;
                }
                g_match_info_next (match, NULL);
        }

        if (tz == NULL || *tz == '\0' || !coordinates_valid (lat, lon))
                return FALSE;

        if (timezone != NULL)
                *timezone = g_steal_pointer (&tz);
        *latitude = lat;
        *longitude = lon;
        *current = cur;
        return TRUE;
}

static void clock_rescan (MsdNightLightLocation *self);

static void
clock_settings_clear (MsdNightLightLocation *self)
{
        guint i;

        for (i = 0; i < self->clock_settings->len; i++)
                g_signal_handlers_disconnect_by_data (g_ptr_array_index (self->clock_settings, i), self);
        g_ptr_array_set_size (self->clock_settings, 0);
}

static void
clock_cities_changed_cb (GSettings *settings, const gchar *key, gpointer user_data)
{
        clock_rescan (MSD_NIGHT_LIGHT_LOCATION (user_data));
}

static void
clock_rescan (MsdNightLightLocation *self)
{
        g_auto(GStrv) ids = NULL;
        g_autofree gchar *system_tz = NULL;
        gboolean found = FALSE;
        gdouble found_lat = 0, found_lon = 0;
        guint i;

        if (self->panel_settings == NULL)
                return;

        clock_settings_clear (self);
        system_tz = get_system_timezone ();

        ids = g_settings_get_strv (self->panel_settings, "object-id-list");
        for (i = 0; ids[i] != NULL; i++) {
                g_autofree gchar *path = g_strdup_printf ("/org/mate/panel/objects/%s/", ids[i]);
                g_autofree gchar *prefs_path = NULL;
                g_autofree gchar *iid = NULL;
                g_autoptr(GSettings) object = NULL;
                g_auto(GStrv) cities = NULL;
                GSettings *prefs;
                guint j;

                object = g_settings_new_with_path (PANEL_OBJECT_SCHEMA, path);
                iid = g_settings_get_string (object, "applet-iid");
                if (!g_str_has_suffix (iid, "::ClockApplet"))
                        continue;

                prefs_path = g_strconcat (path, "prefs/", NULL);
                prefs = g_settings_new_with_path (CLOCK_SCHEMA, prefs_path);
                g_signal_connect (prefs, "changed::cities",
                                  G_CALLBACK (clock_cities_changed_cb), self);
                g_ptr_array_add (self->clock_settings, prefs);

                cities = g_settings_get_strv (prefs, "cities");
                for (j = 0; !found && cities[j] != NULL; j++) {
                        g_autofree gchar *tz = NULL;
                        gdouble lat, lon;
                        gboolean current;

                        if (msd_night_light_location_parse_city (cities[j], &tz, &lat, &lon, &current) &&
                            current && g_strcmp0 (tz, system_tz) == 0) {
                                found = TRUE;
                                found_lat = lat;
                                found_lon = lon;
                        }
                }
        }

        if (found == self->clock_valid &&
            found_lat == self->clock_latitude && found_lon == self->clock_longitude)
                return;

        g_debug ("clock applet location: %s", found ? "found" : "none");
        self->clock_valid = found;
        self->clock_latitude = found_lat;
        self->clock_longitude = found_lon;
        if (!self->geoclue_valid)
                g_signal_emit (self, signals[CHANGED], 0);
}

static void
localtime_changed_cb (GFileMonitor      *monitor,
                      GFile             *file,
                      GFile             *other_file,
                      GFileMonitorEvent  event_type,
                      gpointer           user_data)
{
        clock_rescan (MSD_NIGHT_LIGHT_LOCATION (user_data));
}

static void
clock_start (MsdNightLightLocation *self)
{
        GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
        g_autoptr(GSettingsSchema) panel = NULL;
        g_autoptr(GSettingsSchema) object = NULL;
        g_autoptr(GSettingsSchema) clock = NULL;
        g_autoptr(GFile) localtime = NULL;

        if (self->panel_settings != NULL)
                return;

        if (source != NULL) {
                panel = g_settings_schema_source_lookup (source, PANEL_SCHEMA, TRUE);
                object = g_settings_schema_source_lookup (source, PANEL_OBJECT_SCHEMA, TRUE);
                clock = g_settings_schema_source_lookup (source, CLOCK_SCHEMA, TRUE);
        }
        if (panel == NULL || object == NULL || clock == NULL) {
                g_debug ("mate-panel schemas not installed, not using the clock applet");
                return;
        }

        self->panel_settings = g_settings_new (PANEL_SCHEMA);
        g_signal_connect_swapped (self->panel_settings, "changed::object-id-list",
                                  G_CALLBACK (clock_rescan), self);

        /* the home city only counts while it is in the system timezone */
        localtime = g_file_new_for_path ("/etc/localtime");
        self->localtime_monitor = g_file_monitor_file (localtime, G_FILE_MONITOR_NONE, NULL, NULL);
        if (self->localtime_monitor != NULL)
                g_signal_connect (self->localtime_monitor, "changed",
                                  G_CALLBACK (localtime_changed_cb), self);

        clock_rescan (self);
}

static void
clock_stop (MsdNightLightLocation *self)
{
        clock_settings_clear (self);
        if (self->panel_settings != NULL)
                g_signal_handlers_disconnect_by_data (self->panel_settings, self);
        g_clear_object (&self->panel_settings);
        if (self->localtime_monitor != NULL) {
                g_file_monitor_cancel (self->localtime_monitor);
                g_clear_object (&self->localtime_monitor);
        }
        self->clock_valid = FALSE;
}

/* ---- GeoClue ---- */

static void
on_location_properties (GObject *source, GAsyncResult *res, gpointer user_data)
{
        MsdNightLightLocation *self;
        g_autoptr(GVariant) result = NULL;
        g_autoptr(GVariant) props = NULL;
        g_autoptr(GError) error = NULL;
        gdouble latitude, longitude;

        result = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), res, &error);
        if (result == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        g_warning ("Failed to read the GeoClue location: %s", error->message);
                return;
        }

        self = MSD_NIGHT_LIGHT_LOCATION (user_data);
        g_variant_get (result, "(@a{sv})", &props);
        if (!g_variant_lookup (props, "Latitude", "d", &latitude) ||
            !g_variant_lookup (props, "Longitude", "d", &longitude) ||
            !coordinates_valid (latitude, longitude))
                return;

        g_debug ("got geoclue latitude %f, longitude %f", latitude, longitude);
        self->geoclue_valid = TRUE;
        self->geoclue_latitude = latitude;
        self->geoclue_longitude = longitude;
        g_signal_emit (self, signals[CHANGED], 0);
}

static void
on_location_updated (GDBusConnection *connection,
                     const gchar     *sender_name,
                     const gchar     *object_path,
                     const gchar     *interface_name,
                     const gchar     *signal_name,
                     GVariant        *parameters,
                     gpointer         user_data)
{
        MsdNightLightLocation *self = MSD_NIGHT_LIGHT_LOCATION (user_data);
        const gchar *new_path;

        g_variant_get (parameters, "(&o&o)", NULL, &new_path);
        g_dbus_connection_call (connection,
                                GEOCLUE_BUS_NAME,
                                new_path,
                                "org.freedesktop.DBus.Properties",
                                "GetAll",
                                g_variant_new ("(s)", GEOCLUE_LOCATION_INTERFACE),
                                G_VARIANT_TYPE ("(a{sv})"),
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                self->cancellable,
                                on_location_properties,
                                self);
}

static void
geoclue_failed (MsdNightLightLocation *self, const GError *error)
{
        /* usually "not allowed": there is no agent, and
         * mate-settings-daemon isn't listed in geoclue's configuration */
        g_message ("GeoClue is unavailable, using the clock applet location: %s",
                   error->message);
        if (self->location_updated_id != 0) {
                g_dbus_connection_signal_unsubscribe (self->system_bus,
                                                      self->location_updated_id);
                self->location_updated_id = 0;
        }
        g_clear_pointer (&self->client_path, g_free);
}

static void
on_client_started (GObject *source, GAsyncResult *res, gpointer user_data)
{
        g_autoptr(GVariant) result = NULL;
        g_autoptr(GError) error = NULL;

        result = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), res, &error);
        if (result == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        geoclue_failed (MSD_NIGHT_LIGHT_LOCATION (user_data), error);
                return;
        }
        g_debug ("GeoClue client started");
}

static void
set_client_property (MsdNightLightLocation *self, const gchar *name, GVariant *value)
{
        /* sent in order on one connection, so they all arrive before Start */
        g_dbus_connection_call (self->system_bus,
                                GEOCLUE_BUS_NAME,
                                self->client_path,
                                "org.freedesktop.DBus.Properties",
                                "Set",
                                g_variant_new ("(ssv)", GEOCLUE_CLIENT_INTERFACE, name, value),
                                NULL,
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                self->cancellable,
                                NULL,
                                NULL);
}

static void
on_get_client (GObject *source, GAsyncResult *res, gpointer user_data)
{
        MsdNightLightLocation *self;
        g_autoptr(GVariant) result = NULL;
        g_autoptr(GError) error = NULL;

        result = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), res, &error);
        if (result == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        geoclue_failed (MSD_NIGHT_LIGHT_LOCATION (user_data), error);
                return;
        }

        self = MSD_NIGHT_LIGHT_LOCATION (user_data);
        g_variant_get (result, "(o)", &self->client_path);

        self->location_updated_id =
                g_dbus_connection_signal_subscribe (self->system_bus,
                                                    GEOCLUE_BUS_NAME,
                                                    GEOCLUE_CLIENT_INTERFACE,
                                                    "LocationUpdated",
                                                    self->client_path,
                                                    NULL,
                                                    G_DBUS_SIGNAL_FLAGS_NONE,
                                                    on_location_updated,
                                                    self, NULL);

        set_client_property (self, "DesktopId", g_variant_new_string (DESKTOP_ID));
        set_client_property (self, "RequestedAccuracyLevel",
                             g_variant_new_uint32 (GEOCLUE_ACCURACY_LEVEL_CITY));
        set_client_property (self, "DistanceThreshold", g_variant_new_uint32 (10000)); /* 10 km */
        set_client_property (self, "TimeThreshold", g_variant_new_uint32 (60 * 60));    /* 1 hour */

        g_dbus_connection_call (self->system_bus,
                                GEOCLUE_BUS_NAME,
                                self->client_path,
                                GEOCLUE_CLIENT_INTERFACE,
                                "Start",
                                NULL,
                                NULL,
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                self->cancellable,
                                on_client_started,
                                self);
}

static void
on_system_bus_ready (GObject *source, GAsyncResult *res, gpointer user_data)
{
        MsdNightLightLocation *self;
        GDBusConnection *bus;
        g_autoptr(GError) error = NULL;

        bus = g_bus_get_finish (res, &error);
        if (bus == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        g_warning ("Cannot connect to the system bus: %s", error->message);
                return;
        }

        self = MSD_NIGHT_LIGHT_LOCATION (user_data);
        self->system_bus = bus;
        g_dbus_connection_call (bus,
                                GEOCLUE_BUS_NAME,
                                GEOCLUE_MANAGER_PATH,
                                GEOCLUE_MANAGER_INTERFACE,
                                "GetClient",
                                NULL,
                                G_VARIANT_TYPE ("(o)"),
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                self->cancellable,
                                on_get_client,
                                self);
}

static void
geoclue_start (MsdNightLightLocation *self)
{
        if (self->cancellable != NULL)
                return;
        self->cancellable = g_cancellable_new ();
        g_bus_get (G_BUS_TYPE_SYSTEM, self->cancellable, on_system_bus_ready, self);
}

static void
geoclue_stop (MsdNightLightLocation *self)
{
        gboolean was_valid = self->geoclue_valid;

        if (self->cancellable != NULL) {
                g_cancellable_cancel (self->cancellable);
                g_clear_object (&self->cancellable);
        }
        if (self->system_bus != NULL) {
                if (self->location_updated_id != 0)
                        g_dbus_connection_signal_unsubscribe (self->system_bus,
                                                              self->location_updated_id);
                if (self->client_path != NULL)
                        g_dbus_connection_call (self->system_bus,
                                                GEOCLUE_BUS_NAME,
                                                self->client_path,
                                                GEOCLUE_CLIENT_INTERFACE,
                                                "Stop",
                                                NULL, NULL,
                                                G_DBUS_CALL_FLAGS_NONE,
                                                -1, NULL, NULL, NULL);
        }
        self->location_updated_id = 0;
        g_clear_pointer (&self->client_path, g_free);
        g_clear_object (&self->system_bus);
        self->geoclue_valid = FALSE;

        /* fall back to the clock applet */
        if (was_valid && self->clock_valid)
                g_signal_emit (self, signals[CHANGED], 0);
}

/* ---- public ---- */

void
msd_night_light_location_start (MsdNightLightLocation *self, gboolean use_geoclue)
{
        clock_start (self);
        if (use_geoclue)
                geoclue_start (self);
        else
                geoclue_stop (self);
}

void
msd_night_light_location_stop (MsdNightLightLocation *self)
{
        geoclue_stop (self);
        clock_stop (self);
}

static void
msd_night_light_location_finalize (GObject *object)
{
        MsdNightLightLocation *self = MSD_NIGHT_LIGHT_LOCATION (object);

        msd_night_light_location_stop (self);
        g_ptr_array_unref (self->clock_settings);

        G_OBJECT_CLASS (msd_night_light_location_parent_class)->finalize (object);
}

static void
msd_night_light_location_class_init (MsdNightLightLocationClass *klass)
{
        GObjectClass *object_class = G_OBJECT_CLASS (klass);

        object_class->finalize = msd_night_light_location_finalize;

        signals[CHANGED] = g_signal_new ("changed",
                                         G_TYPE_FROM_CLASS (klass),
                                         G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL,
                                         G_TYPE_NONE, 0);
}

static void
msd_night_light_location_init (MsdNightLightLocation *self)
{
        self->clock_settings = g_ptr_array_new_with_free_func (g_object_unref);
}

MsdNightLightLocation *
msd_night_light_location_new (void)
{
        return g_object_new (MSD_TYPE_NIGHT_LIGHT_LOCATION, NULL);
}
