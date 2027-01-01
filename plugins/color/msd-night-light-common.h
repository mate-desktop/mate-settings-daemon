/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2017 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2026 MATE Developers
 *
 * Taken from gnome-settings-daemon (plugins/color/gsd-night-light-common.h) with the
 * gsd_ prefix renamed to msd_.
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

#ifndef __MSD_NIGHT_LIGHT_COMMON_H
#define __MSD_NIGHT_LIGHT_COMMON_H

#include <glib-object.h>

G_BEGIN_DECLS

gboolean msd_night_light_get_sunrise_sunset     (GDateTime      *dt,
                                                 gdouble         pos_lat,
                                                 gdouble         pos_long,
                                                 gdouble        *sunrise,
                                                 gdouble        *sunset);
gdouble  msd_night_light_frac_day_from_dt       (GDateTime      *dt);
gboolean msd_night_light_frac_day_is_between    (gdouble         value,
                                                 gdouble         start,
                                                 gdouble         end);

G_END_DECLS

#endif /* __MSD_NIGHT_LIGHT_COMMON_H */
