/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
 * Copyright (C) 2011-2013 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2026 MATE Developers
 *
 * Based on gsd-color-manager.c from gnome-settings-daemon: the night light
 * part and its D-Bus interface, which is org.gnome.SettingsDaemon.Color
 * there and org.mate.SettingsDaemon.Color here. Color profiles and
 * calibration (colord) are not ported.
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

#include "config.h"

#include <math.h>
#include <gio/gio.h>

#include "msd-color-manager.h"
#include "msd-color-state.h"
#include "msd-night-light.h"

#define MSD_DBUS_NAME "org.mate.SettingsDaemon"
#define MSD_DBUS_PATH "/org/mate/SettingsDaemon"
#define MSD_DBUS_BASE_INTERFACE "org.mate.SettingsDaemon"

#define MSD_COLOR_DBUS_NAME                     MSD_DBUS_NAME ".Color"
#define MSD_COLOR_DBUS_PATH                     MSD_DBUS_PATH "/Color"
#define MSD_COLOR_DBUS_INTERFACE                MSD_DBUS_BASE_INTERFACE ".Color"

static const gchar introspection_xml[] =
"<node>"
"  <interface name='org.mate.SettingsDaemon.Color'>"
"    <method name='NightLightPreview'>"
"      <arg type='u' name='duration' direction='in'/>"
"    </method>"
"    <property name='NightLightActive' type='b' access='read'/>"
"    <property name='Temperature' type='u' access='readwrite'/>"
"    <property name='DisabledUntilTomorrow' type='b' access='readwrite'/>"
"    <property name='Sunrise' type='d' access='read'/>"
"    <property name='Sunset' type='d' access='read'/>"
"  </interface>"
"</node>";

struct _MsdColorManager
{
        GObject            parent;

        /* D-Bus */
        guint              name_id;
        guint              object_id;
        GDBusNodeInfo     *introspection_data;
        GDBusConnection   *connection;
        GCancellable      *bus_cancellable;

        MsdColorState     *state;
        MsdNightLight     *nlight;

        guint              nlight_forced_timeout_id;
};

G_DEFINE_TYPE (MsdColorManager, msd_color_manager, G_TYPE_OBJECT)

static void
emit_property_changed (MsdColorManager *manager,
                       const gchar *property_name,
                       GVariant *property_value)
{
        GVariantBuilder builder;
        GVariantBuilder invalidated_builder;

        /* not yet connected */
        if (manager->connection == NULL) {
                g_variant_unref (g_variant_ref_sink (property_value));
                return;
        }

        /* build the dict */
        g_variant_builder_init (&invalidated_builder, G_VARIANT_TYPE ("as"));
        g_variant_builder_init (&builder, G_VARIANT_TYPE_ARRAY);
        g_variant_builder_add (&builder,
                               "{sv}",
                               property_name,
                               property_value);
        g_dbus_connection_emit_signal (manager->connection,
                                       NULL,
                                       MSD_COLOR_DBUS_PATH,
                                       "org.freedesktop.DBus.Properties",
                                       "PropertiesChanged",
                                       g_variant_new ("(sa{sv}as)",
                                       MSD_COLOR_DBUS_INTERFACE,
                                       &builder,
                                       &invalidated_builder),
                                       NULL);
        g_variant_builder_clear (&builder);
        g_variant_builder_clear (&invalidated_builder);
}

static void
on_active_notify (MsdNightLight *nlight,
                  GParamSpec      *pspec,
                  gpointer         user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);
        emit_property_changed (manager, "NightLightActive",
                               g_variant_new_boolean (msd_night_light_get_active (manager->nlight)));
}

static void
on_sunset_notify (MsdNightLight *nlight,
                  GParamSpec      *pspec,
                  gpointer         user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);
        emit_property_changed (manager, "Sunset",
                               g_variant_new_double (msd_night_light_get_sunset (manager->nlight)));
}

static void
on_sunrise_notify (MsdNightLight *nlight,
                   GParamSpec      *pspec,
                   gpointer         user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);
        emit_property_changed (manager, "Sunrise",
                               g_variant_new_double (msd_night_light_get_sunrise (manager->nlight)));
}

static void
on_disabled_until_tmw_notify (MsdNightLight *nlight,
                              GParamSpec      *pspec,
                              gpointer         user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);
        emit_property_changed (manager, "DisabledUntilTomorrow",
                               g_variant_new_boolean (msd_night_light_get_disabled_until_tmw (manager->nlight)));
}

static void
on_temperature_notify (MsdNightLight *nlight,
                       GParamSpec      *pspec,
                       gpointer         user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);
        gdouble temperature = msd_night_light_get_temperature (manager->nlight);
        msd_color_state_set_temperature (manager->state, roundf (temperature));
        emit_property_changed (manager, "Temperature",
                               g_variant_new_uint32 (roundf (temperature)));
}

static gboolean
nlight_forced_timeout_cb (gpointer user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);

        manager->nlight_forced_timeout_id = 0;
        msd_night_light_set_forced (manager->nlight, FALSE);

        return G_SOURCE_REMOVE;
}

static void
handle_method_call (GDBusConnection       *connection,
                    const gchar           *sender,
                    const gchar           *object_path,
                    const gchar           *interface_name,
                    const gchar           *method_name,
                    GVariant              *parameters,
                    GDBusMethodInvocation *invocation,
                    gpointer               user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);

        if (g_strcmp0 (method_name, "NightLightPreview") == 0) {
                guint32 duration = 0;

                if (!manager->nlight || !msd_color_state_is_available (manager->state)) {
                        g_dbus_method_invocation_return_error_literal (invocation,
                                                                       G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED,
                                                                       "Night-light is currently unavailable");

                        return;
                }

                g_variant_get (parameters, "(u)", &duration);

                if (duration == 0 || duration > 120) {
                        g_dbus_method_invocation_return_error_literal (invocation,
                                                                       G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                                                                       "Duration is out of the range (0-120].");

                        return;
                }

                if (manager->nlight_forced_timeout_id)
                        g_source_remove (manager->nlight_forced_timeout_id);
                manager->nlight_forced_timeout_id = g_timeout_add_seconds (duration, nlight_forced_timeout_cb, manager);

                msd_night_light_set_forced (manager->nlight, TRUE);

                g_dbus_method_invocation_return_value (invocation, NULL);
        } else {
                g_assert_not_reached ();
        }
}

static GVariant *
handle_get_property (GDBusConnection *connection,
                     const gchar *sender,
                     const gchar *object_path,
                     const gchar *interface_name,
                     const gchar *property_name,
                     GError **error, gpointer user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);

        if (g_strcmp0 (interface_name, MSD_COLOR_DBUS_INTERFACE) != 0) {
                g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                             "No such interface: %s", interface_name);
                return NULL;
        }

        if (g_strcmp0 (property_name, "NightLightActive") == 0)
                return g_variant_new_boolean (msd_night_light_get_active (manager->nlight));

        if (g_strcmp0 (property_name, "Temperature") == 0) {
                guint temperature;
                temperature = msd_color_state_get_temperature (manager->state);
                return g_variant_new_uint32 (temperature);
        }

        if (g_strcmp0 (property_name, "DisabledUntilTomorrow") == 0)
                return g_variant_new_boolean (msd_night_light_get_disabled_until_tmw (manager->nlight));

        if (g_strcmp0 (property_name, "Sunrise") == 0)
                return g_variant_new_double (msd_night_light_get_sunrise (manager->nlight));

        if (g_strcmp0 (property_name, "Sunset") == 0)
                return g_variant_new_double (msd_night_light_get_sunset (manager->nlight));

        g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                     "Failed to get property: %s", property_name);
        return NULL;
}

static gboolean
handle_set_property (GDBusConnection *connection,
                     const gchar *sender,
                     const gchar *object_path,
                     const gchar *interface_name,
                     const gchar *property_name,
                     GVariant *value,
                     GError **error, gpointer user_data)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (user_data);

        if (g_strcmp0 (interface_name, MSD_COLOR_DBUS_INTERFACE) != 0) {
                g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                             "No such interface: %s", interface_name);
                return FALSE;
        }

        if (g_strcmp0 (property_name, "Temperature") == 0) {
                guint32 temperature;
                g_variant_get (value, "u", &temperature);
                if (temperature < MSD_COLOR_TEMPERATURE_MIN) {
                        g_set_error (error,
                                     G_IO_ERROR,
                                     G_IO_ERROR_INVALID_ARGUMENT,
                                     "%" G_GUINT32_FORMAT "K is < min %" G_GUINT32_FORMAT "K",
                                     temperature, MSD_COLOR_TEMPERATURE_MIN);
                        return FALSE;
                }
                if (temperature > MSD_COLOR_TEMPERATURE_MAX) {
                        g_set_error (error,
                                     G_IO_ERROR,
                                     G_IO_ERROR_INVALID_ARGUMENT,
                                     "%" G_GUINT32_FORMAT "K is > max %" G_GUINT32_FORMAT "K",
                                     temperature, MSD_COLOR_TEMPERATURE_MAX);
                        return FALSE;
                }
                msd_color_state_set_temperature (manager->state, temperature);
                return TRUE;
        }

        if (g_strcmp0 (property_name, "DisabledUntilTomorrow") == 0) {
                msd_night_light_set_disabled_until_tmw (manager->nlight,
                                                        g_variant_get_boolean (value));
                return TRUE;
        }

        g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                     "No such property: %s", property_name);
        return FALSE;
}

static const GDBusInterfaceVTable interface_vtable =
{
        handle_method_call,
        handle_get_property,
        handle_set_property
};

static void
on_bus_gotten (GObject      *source_object,
               GAsyncResult *res,
               gpointer      user_data)
{
        MsdColorManager *manager;
        GDBusConnection *connection;
        g_autoptr(GError) error = NULL;

        connection = g_bus_get_finish (res, &error);
        if (connection == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        g_warning ("Could not get session bus: %s", error->message);
                return;
        }

        manager = MSD_COLOR_MANAGER (user_data);
        manager->connection = connection;

        manager->object_id =
                g_dbus_connection_register_object (connection,
                                                   MSD_COLOR_DBUS_PATH,
                                                   manager->introspection_data->interfaces[0],
                                                   &interface_vtable,
                                                   manager,
                                                   NULL,
                                                   &error);
        if (manager->object_id == 0) {
                g_warning ("Could not register %s: %s", MSD_COLOR_DBUS_PATH, error->message);
                return;
        }

        manager->name_id = g_bus_own_name_on_connection (connection,
                                                         MSD_COLOR_DBUS_NAME,
                                                         G_BUS_NAME_OWNER_FLAGS_NONE,
                                                         NULL,
                                                         NULL,
                                                         NULL,
                                                         NULL);
}

gboolean
msd_color_manager_start (MsdColorManager  *manager,
                         GError          **error)
{
        g_autoptr(GError) local_error = NULL;

        g_debug ("Starting color manager");

        /* take over the gamma ramps */
        msd_color_state_start (manager->state);

        /* setup night light module */
        if (!msd_night_light_start (manager->nlight, &local_error))
                g_warning ("Could not start night light module: %s", local_error->message);

        manager->introspection_data = g_dbus_node_info_new_for_xml (introspection_xml, NULL);
        g_assert (manager->introspection_data != NULL);

        manager->bus_cancellable = g_cancellable_new ();
        g_bus_get (G_BUS_TYPE_SESSION, manager->bus_cancellable, on_bus_gotten, manager);

        return TRUE;
}

void
msd_color_manager_stop (MsdColorManager *manager)
{
        g_debug ("Stopping color manager");

        if (manager->bus_cancellable != NULL) {
                g_cancellable_cancel (manager->bus_cancellable);
                g_clear_object (&manager->bus_cancellable);
        }
        if (manager->name_id != 0) {
                g_bus_unown_name (manager->name_id);
                manager->name_id = 0;
        }
        if (manager->object_id != 0) {
                g_dbus_connection_unregister_object (manager->connection, manager->object_id);
                manager->object_id = 0;
        }
        g_clear_object (&manager->connection);
        g_clear_pointer (&manager->introspection_data, g_dbus_node_info_unref);

        if (manager->nlight_forced_timeout_id != 0) {
                g_source_remove (manager->nlight_forced_timeout_id);
                manager->nlight_forced_timeout_id = 0;
        }

        /* gives the outputs their original ramps back */
        msd_color_state_stop (manager->state);
}

static void
msd_color_manager_init (MsdColorManager *manager)
{
        manager->state = msd_color_state_new ();

        /* night light features */
        manager->nlight = msd_night_light_new ();
        g_signal_connect (manager->nlight, "notify::active",
                          G_CALLBACK (on_active_notify), manager);
        g_signal_connect (manager->nlight, "notify::sunset",
                          G_CALLBACK (on_sunset_notify), manager);
        g_signal_connect (manager->nlight, "notify::sunrise",
                          G_CALLBACK (on_sunrise_notify), manager);
        g_signal_connect (manager->nlight, "notify::temperature",
                          G_CALLBACK (on_temperature_notify), manager);
        g_signal_connect (manager->nlight, "notify::disabled-until-tmw",
                          G_CALLBACK (on_disabled_until_tmw_notify), manager);
}

static void
msd_color_manager_finalize (GObject *object)
{
        MsdColorManager *manager = MSD_COLOR_MANAGER (object);

        msd_color_manager_stop (manager);

        g_signal_handlers_disconnect_by_data (manager->nlight, manager);
        g_clear_object (&manager->nlight);
        g_clear_object (&manager->state);

        G_OBJECT_CLASS (msd_color_manager_parent_class)->finalize (object);
}

static void
msd_color_manager_class_init (MsdColorManagerClass *klass)
{
        GObjectClass *object_class = G_OBJECT_CLASS (klass);

        object_class->finalize = msd_color_manager_finalize;
}

MsdColorManager *
msd_color_manager_new (void)
{
        return g_object_new (MSD_TYPE_COLOR_MANAGER, NULL);
}
