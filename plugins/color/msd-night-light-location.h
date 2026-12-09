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

#ifndef __MSD_NIGHT_LIGHT_LOCATION_H__
#define __MSD_NIGHT_LIGHT_LOCATION_H__

#include <glib-object.h>

G_BEGIN_DECLS

#define MSD_TYPE_NIGHT_LIGHT_LOCATION (msd_night_light_location_get_type ())
G_DECLARE_FINAL_TYPE (MsdNightLightLocation, msd_night_light_location,
                      MSD, NIGHT_LIGHT_LOCATION, GObject)

MsdNightLightLocation *msd_night_light_location_new             (void);
void                   msd_night_light_location_start           (MsdNightLightLocation *self,
                                                                 gboolean               use_geoclue);
void                   msd_night_light_location_stop            (MsdNightLightLocation *self);
/* The best location known right now: GeoClue's when it has answered,
 * otherwise the clock applet's home city. FALSE when there is none. */
gboolean               msd_night_light_location_get_coordinates (MsdNightLightLocation *self,
                                                                 gdouble               *latitude,
                                                                 gdouble               *longitude);

/* only for the self test program */
gboolean               msd_night_light_location_parse_city      (const gchar           *xml,
                                                                 gchar                **timezone,
                                                                 gdouble               *latitude,
                                                                 gdouble               *longitude,
                                                                 gboolean              *current);

G_END_DECLS

#endif /* __MSD_NIGHT_LIGHT_LOCATION_H__ */
