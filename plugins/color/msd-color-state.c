/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
 * Copyright (C) 2011-2013 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2020 NVIDIA CORPORATION
 * Copyright (C) 2026 MATE Developers
 *
 * Based on gsd-color-state.c from gnome-settings-daemon. In GNOME the
 * compositor applies the temperature; MATE has no such compositor, so
 * here the color state writes the gamma ramps itself: RandR CRTC gamma on
 * X11 and wlr-gamma-control on Wayland (see msd-gamma.h).
 *
 * The whitepoint table is Redshift's (src/colorramp.c, provided by Ingo
 * Thies, 2013; GPL-3.0-or-later), which is why this file is GPL-3.0+.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "config.h"

#include <glib-unix.h>
#include <gio/gio.h>
#include <gdk/gdk.h>
#ifdef HAVE_WAYLAND
#include <gdk/gdkwayland.h>
#endif

#include "msd-color-state.h"
#include "msd-gamma.h"

/* How often to check that nobody else changed the ramps (X11 games and
 * video players often reset them when they exit). */
#define MSD_COLOR_STATE_VERIFY_TIMEOUT  2       /* seconds */

struct _MsdColorState
{
        GObject          parent;

        guint            color_temperature;
        MsdGamma        *gamma;
        guint            gamma_watch_id;
        guint            verify_id;
        gboolean         tinted;
        GDBusConnection *system_bus;
        guint            sleep_signal_id;
        GCancellable    *cancellable;
};

G_DEFINE_TYPE (MsdColorState, msd_color_state, G_TYPE_OBJECT)

/* Whitepoints at 100K intervals from 1000K to 10000K. */
static const gdouble blackbody_table[][3] = {
        { 1.00000000, 0.18172716, 0.00000000 }, /* 1000K */
        { 1.00000000, 0.25503671, 0.00000000 }, /* 1100K */
        { 1.00000000, 0.30942099, 0.00000000 }, /* 1200K */
        { 1.00000000, 0.35357379, 0.00000000 }, /* 1300K */
        { 1.00000000, 0.39091524, 0.00000000 }, /* 1400K */
        { 1.00000000, 0.42322816, 0.00000000 }, /* 1500K */
        { 1.00000000, 0.45159884, 0.00000000 }, /* 1600K */
        { 1.00000000, 0.47675916, 0.00000000 }, /* 1700K */
        { 1.00000000, 0.49923747, 0.00000000 }, /* 1800K */
        { 1.00000000, 0.51943421, 0.00000000 }, /* 1900K */
        { 1.00000000, 0.54360078, 0.08679949 }, /* 2000K */
        { 1.00000000, 0.56618736, 0.14065513 }, /* 2100K */
        { 1.00000000, 0.58734976, 0.18362641 }, /* 2200K */
        { 1.00000000, 0.60724493, 0.22137978 }, /* 2300K */
        { 1.00000000, 0.62600248, 0.25591950 }, /* 2400K */
        { 1.00000000, 0.64373109, 0.28819679 }, /* 2500K */
        { 1.00000000, 0.66052319, 0.31873863 }, /* 2600K */
        { 1.00000000, 0.67645822, 0.34786758 }, /* 2700K */
        { 1.00000000, 0.69160518, 0.37579588 }, /* 2800K */
        { 1.00000000, 0.70602449, 0.40267128 }, /* 2900K */
        { 1.00000000, 0.71976951, 0.42860152 }, /* 3000K */
        { 1.00000000, 0.73288760, 0.45366838 }, /* 3100K */
        { 1.00000000, 0.74542112, 0.47793608 }, /* 3200K */
        { 1.00000000, 0.75740814, 0.50145662 }, /* 3300K */
        { 1.00000000, 0.76888303, 0.52427322 }, /* 3400K */
        { 1.00000000, 0.77987699, 0.54642268 }, /* 3500K */
        { 1.00000000, 0.79041843, 0.56793692 }, /* 3600K */
        { 1.00000000, 0.80053332, 0.58884417 }, /* 3700K */
        { 1.00000000, 0.81024551, 0.60916971 }, /* 3800K */
        { 1.00000000, 0.81957693, 0.62893653 }, /* 3900K */
        { 1.00000000, 0.82854786, 0.64816570 }, /* 4000K */
        { 1.00000000, 0.83717703, 0.66687674 }, /* 4100K */
        { 1.00000000, 0.84548188, 0.68508786 }, /* 4200K */
        { 1.00000000, 0.85347859, 0.70281616 }, /* 4300K */
        { 1.00000000, 0.86118227, 0.72007777 }, /* 4400K */
        { 1.00000000, 0.86860704, 0.73688797 }, /* 4500K */
        { 1.00000000, 0.87576611, 0.75326132 }, /* 4600K */
        { 1.00000000, 0.88267187, 0.76921169 }, /* 4700K */
        { 1.00000000, 0.88933596, 0.78475236 }, /* 4800K */
        { 1.00000000, 0.89576933, 0.79989606 }, /* 4900K */
        { 1.00000000, 0.90198230, 0.81465502 }, /* 5000K */
        { 1.00000000, 0.90963069, 0.82838210 }, /* 5100K */
        { 1.00000000, 0.91710889, 0.84190889 }, /* 5200K */
        { 1.00000000, 0.92441842, 0.85523742 }, /* 5300K */
        { 1.00000000, 0.93156127, 0.86836903 }, /* 5400K */
        { 1.00000000, 0.93853986, 0.88130458 }, /* 5500K */
        { 1.00000000, 0.94535695, 0.89404470 }, /* 5600K */
        { 1.00000000, 0.95201559, 0.90658983 }, /* 5700K */
        { 1.00000000, 0.95851906, 0.91894041 }, /* 5800K */
        { 1.00000000, 0.96487079, 0.93109690 }, /* 5900K */
        { 1.00000000, 0.97107439, 0.94305985 }, /* 6000K */
        { 1.00000000, 0.97713351, 0.95482993 }, /* 6100K */
        { 1.00000000, 0.98305189, 0.96640795 }, /* 6200K */
        { 1.00000000, 0.98883326, 0.97779486 }, /* 6300K */
        { 1.00000000, 0.99448139, 0.98899179 }, /* 6400K */
        { 1.00000000, 1.00000000, 1.00000000 }, /* 6500K */
        { 0.98947904, 0.99348723, 1.00000000 }, /* 6600K */
        { 0.97940448, 0.98722715, 1.00000000 }, /* 6700K */
        { 0.96975025, 0.98120637, 1.00000000 }, /* 6800K */
        { 0.96049223, 0.97541240, 1.00000000 }, /* 6900K */
        { 0.95160805, 0.96983355, 1.00000000 }, /* 7000K */
        { 0.94303638, 0.96443333, 1.00000000 }, /* 7100K */
        { 0.93480451, 0.95923080, 1.00000000 }, /* 7200K */
        { 0.92689056, 0.95421394, 1.00000000 }, /* 7300K */
        { 0.91927697, 0.94937330, 1.00000000 }, /* 7400K */
        { 0.91194747, 0.94470005, 1.00000000 }, /* 7500K */
        { 0.90488690, 0.94018594, 1.00000000 }, /* 7600K */
        { 0.89808115, 0.93582323, 1.00000000 }, /* 7700K */
        { 0.89151710, 0.93160469, 1.00000000 }, /* 7800K */
        { 0.88518247, 0.92752354, 1.00000000 }, /* 7900K */
        { 0.87906581, 0.92357340, 1.00000000 }, /* 8000K */
        { 0.87315640, 0.91974827, 1.00000000 }, /* 8100K */
        { 0.86744421, 0.91604254, 1.00000000 }, /* 8200K */
        { 0.86191983, 0.91245088, 1.00000000 }, /* 8300K */
        { 0.85657444, 0.90896831, 1.00000000 }, /* 8400K */
        { 0.85139976, 0.90559011, 1.00000000 }, /* 8500K */
        { 0.84638799, 0.90231183, 1.00000000 }, /* 8600K */
        { 0.84153180, 0.89912926, 1.00000000 }, /* 8700K */
        { 0.83682430, 0.89603843, 1.00000000 }, /* 8800K */
        { 0.83225897, 0.89303558, 1.00000000 }, /* 8900K */
        { 0.82782969, 0.89011714, 1.00000000 }, /* 9000K */
        { 0.82353066, 0.88727974, 1.00000000 }, /* 9100K */
        { 0.81935641, 0.88452017, 1.00000000 }, /* 9200K */
        { 0.81530175, 0.88183541, 1.00000000 }, /* 9300K */
        { 0.81136180, 0.87922257, 1.00000000 }, /* 9400K */
        { 0.80753191, 0.87667891, 1.00000000 }, /* 9500K */
        { 0.80380769, 0.87420182, 1.00000000 }, /* 9600K */
        { 0.80018497, 0.87178882, 1.00000000 }, /* 9700K */
        { 0.79665980, 0.86943756, 1.00000000 }, /* 9800K */
        { 0.79322843, 0.86714579, 1.00000000 }, /* 9900K */
        { 0.78988728, 0.86491137, 1.00000000 }, /* 10000K */
};

void
msd_color_state_get_blackbody (gdouble temperature, gdouble *r, gdouble *g, gdouble *b)
{
        gdouble alpha;
        guint index;

        temperature = CLAMP (temperature, MSD_COLOR_TEMPERATURE_MIN, MSD_COLOR_TEMPERATURE_MAX);
        index = MIN ((guint) ((temperature - MSD_COLOR_TEMPERATURE_MIN) / 100),
                     G_N_ELEMENTS (blackbody_table) - 2);
        alpha = (temperature - MSD_COLOR_TEMPERATURE_MIN - index * 100) / 100.0;
        *r = (1 - alpha) * blackbody_table[index][0] + alpha * blackbody_table[index + 1][0];
        *g = (1 - alpha) * blackbody_table[index][1] + alpha * blackbody_table[index + 1][1];
        *b = (1 - alpha) * blackbody_table[index][2] + alpha * blackbody_table[index + 1][2];
}

static void
verify_timeout_destroy (MsdColorState *state)
{
        if (state->verify_id != 0) {
                g_source_remove (state->verify_id);
                state->verify_id = 0;
        }
}

static gboolean
verify_timeout_cb (gpointer user_data)
{
        MsdColorState *state = MSD_COLOR_STATE (user_data);

        if (state->gamma != NULL && state->tinted && !msd_gamma_verify (state->gamma))
                g_debug ("gamma ramps were changed by another program, restored them");
        return G_SOURCE_CONTINUE;
}

static void
msd_color_state_release (MsdColorState *state)
{
        verify_timeout_destroy (state);
        if (state->gamma != NULL && state->tinted)
                msd_gamma_release (state->gamma);
        state->tinted = FALSE;
}

static void
msd_color_state_apply (MsdColorState *state)
{
        gdouble r, g, b;

        if (state->gamma == NULL)
                return;

        /* at the default temperature, give the outputs back */
        if (state->color_temperature == MSD_COLOR_TEMPERATURE_DEFAULT) {
                msd_color_state_release (state);
                return;
        }

        msd_color_state_get_blackbody (state->color_temperature, &r, &g, &b);
        g_debug ("setting temperature %uK: %.3f, %.3f, %.3f",
                 state->color_temperature, r, g, b);
        msd_gamma_apply (state->gamma, r, g, b);
        state->tinted = TRUE;

        if (state->verify_id == 0)
                state->verify_id = g_timeout_add_seconds (MSD_COLOR_STATE_VERIFY_TIMEOUT,
                                                          verify_timeout_cb, state);
}

void
msd_color_state_set_temperature (MsdColorState *state, guint temperature)
{
        g_return_if_fail (MSD_IS_COLOR_STATE (state));

        temperature = CLAMP (temperature, MSD_COLOR_TEMPERATURE_MIN, MSD_COLOR_TEMPERATURE_MAX);
        if (state->color_temperature == temperature)
                return;
        state->color_temperature = temperature;
        msd_color_state_apply (state);
}

guint
msd_color_state_get_temperature (MsdColorState *state)
{
        g_return_val_if_fail (MSD_IS_COLOR_STATE (state), 0);
        return state->color_temperature;
}

gboolean
msd_color_state_is_available (MsdColorState *state)
{
        g_return_val_if_fail (MSD_IS_COLOR_STATE (state), FALSE);
        return state->gamma != NULL;
}

static void
gamma_free (MsdColorState *state)
{
        verify_timeout_destroy (state);
        if (state->gamma_watch_id != 0) {
                g_source_remove (state->gamma_watch_id);
                state->gamma_watch_id = 0;
        }
        g_clear_pointer (&state->gamma, msd_gamma_free);
        state->tinted = FALSE;
}

/* outputs were added or removed */
static void
gamma_notify_cb (gpointer user_data)
{
        MsdColorState *state = MSD_COLOR_STATE (user_data);
        msd_color_state_apply (state);
}

static gboolean
gamma_fd_cb (gint fd, GIOCondition condition, gpointer user_data)
{
        MsdColorState *state = MSD_COLOR_STATE (user_data);

        if ((condition & (G_IO_HUP | G_IO_ERR)) != 0 || !msd_gamma_dispatch (state->gamma)) {
                g_warning ("lost the connection to the display server");
                state->gamma_watch_id = 0;
                gamma_free (state);
                return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
}

static void
prepare_for_sleep_cb (GDBusConnection *connection,
                      const gchar     *sender_name,
                      const gchar     *object_path,
                      const gchar     *interface_name,
                      const gchar     *signal_name,
                      GVariant        *parameters,
                      gpointer         user_data)
{
        MsdColorState *state = MSD_COLOR_STATE (user_data);
        gboolean going_to_sleep;

        g_variant_get (parameters, "(b)", &going_to_sleep);
        if (going_to_sleep)
                return;

        /* drivers may have reset the ramps while suspended */
        g_debug ("resumed, applying the gamma ramps again");
        if (state->gamma != NULL && state->tinted)
                msd_gamma_force_reapply (state->gamma);
}

static void
on_system_bus_ready (GObject *source, GAsyncResult *res, gpointer user_data)
{
        MsdColorState *state;
        GDBusConnection *bus;
        g_autoptr(GError) error = NULL;

        bus = g_bus_get_finish (res, &error);
        if (bus == NULL) {
                if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                        g_warning ("Cannot connect to the system bus: %s", error->message);
                return;
        }

        state = MSD_COLOR_STATE (user_data);
        state->system_bus = bus;
        state->sleep_signal_id =
                g_dbus_connection_signal_subscribe (bus,
                                                    "org.freedesktop.login1",
                                                    "org.freedesktop.login1.Manager",
                                                    "PrepareForSleep",
                                                    "/org/freedesktop/login1",
                                                    NULL,
                                                    G_DBUS_SIGNAL_FLAGS_NONE,
                                                    prepare_for_sleep_cb,
                                                    state, NULL);
}

static MsdGamma *
gamma_new (GError **error)
{
#ifdef HAVE_WAYLAND
        /* On a Wayland session the X11 backend would only reach Xwayland,
         * whose ramps do nothing. */
        if (GDK_IS_WAYLAND_DISPLAY (gdk_display_get_default ()))
                return msd_gamma_wayland_new (NULL, error);
#endif
        return msd_gamma_x11_new (NULL, error);
}

void
msd_color_state_start (MsdColorState *state)
{
        g_autoptr(GError) error = NULL;

        if (state->gamma != NULL)
                return;

        state->gamma = gamma_new (&error);
        if (state->gamma == NULL) {
                g_warning ("Night Light is unavailable: %s", error->message);
                return;
        }
        g_debug ("using the %s gamma backend with %u output(s)",
                 msd_gamma_get_name (state->gamma),
                 msd_gamma_get_n_outputs (state->gamma));

        msd_gamma_set_notify (state->gamma, gamma_notify_cb, state);
        state->gamma_watch_id = g_unix_fd_add (msd_gamma_get_fd (state->gamma),
                                               G_IO_IN | G_IO_HUP | G_IO_ERR,
                                               gamma_fd_cb, state);

        state->cancellable = g_cancellable_new ();
        g_bus_get (G_BUS_TYPE_SYSTEM, state->cancellable, on_system_bus_ready, state);

        msd_color_state_apply (state);
}

void
msd_color_state_stop (MsdColorState *state)
{
        if (state->cancellable != NULL) {
                g_cancellable_cancel (state->cancellable);
                g_clear_object (&state->cancellable);
        }
        if (state->sleep_signal_id != 0) {
                g_dbus_connection_signal_unsubscribe (state->system_bus, state->sleep_signal_id);
                state->sleep_signal_id = 0;
        }
        g_clear_object (&state->system_bus);

        /* put the original ramps back */
        msd_color_state_release (state);
        gamma_free (state);
}

static void
msd_color_state_finalize (GObject *object)
{
        msd_color_state_stop (MSD_COLOR_STATE (object));
        G_OBJECT_CLASS (msd_color_state_parent_class)->finalize (object);
}

static void
msd_color_state_class_init (MsdColorStateClass *klass)
{
        GObjectClass *object_class = G_OBJECT_CLASS (klass);
        object_class->finalize = msd_color_state_finalize;
}

static void
msd_color_state_init (MsdColorState *state)
{
        /* default color temperature */
        state->color_temperature = MSD_COLOR_TEMPERATURE_DEFAULT;
}

MsdColorState *
msd_color_state_new (void)
{
        return g_object_new (MSD_TYPE_COLOR_STATE, NULL);
}
