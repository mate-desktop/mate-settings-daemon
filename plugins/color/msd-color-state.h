/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2011-2013 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2026 MATE Developers
 *
 * Based on gsd-color-state.h from gnome-settings-daemon.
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

#ifndef __MSD_COLOR_STATE_H
#define __MSD_COLOR_STATE_H

#include <glib-object.h>

G_BEGIN_DECLS

#define MSD_COLOR_TEMPERATURE_MIN       1000    /* Kelvin */
#define MSD_COLOR_TEMPERATURE_DEFAULT   6500    /* Kelvin, is RGB [1.0,1.0,1.0] */
#define MSD_COLOR_TEMPERATURE_MAX       10000   /* Kelvin */

#define MSD_TYPE_COLOR_STATE (msd_color_state_get_type ())
G_DECLARE_FINAL_TYPE (MsdColorState, msd_color_state, MSD, COLOR_STATE, GObject)

MsdColorState   *msd_color_state_new             (void);
void             msd_color_state_start           (MsdColorState *state);
void             msd_color_state_stop            (MsdColorState *state);
gboolean         msd_color_state_is_available    (MsdColorState *state);
void             msd_color_state_set_temperature (MsdColorState *state,
                                                  guint          temperature);
guint            msd_color_state_get_temperature (MsdColorState *state);

/* Per-channel gamma factors for a color temperature; public for the tests */
void             msd_color_state_get_blackbody   (gdouble        temperature,
                                                  gdouble       *r,
                                                  gdouble       *g,
                                                  gdouble       *b);

G_END_DECLS

#endif /* __MSD_COLOR_STATE_H */
