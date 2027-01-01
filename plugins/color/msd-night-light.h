/*
 * Copyright (C) 2017 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2026 MATE Developers
 *
 * Taken from gnome-settings-daemon (plugins/color/gsd-night-light.h) with the
 * gsd_ prefix renamed to msd_.
 *
 * Licensed under the GNU General Public License Version 2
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
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifndef __MSD_NIGHT_LIGHT_H__
#define __MSD_NIGHT_LIGHT_H__

#include <gio/gio.h>

G_BEGIN_DECLS

#define MSD_TYPE_NIGHT_LIGHT (msd_night_light_get_type ())
G_DECLARE_FINAL_TYPE (MsdNightLight, msd_night_light, MSD, NIGHT_LIGHT, GObject)

MsdNightLight   *msd_night_light_new                    (void);
gboolean         msd_night_light_start                  (MsdNightLight *self,
                                                         GError       **error);

gboolean         msd_night_light_get_active             (MsdNightLight *self);
gdouble          msd_night_light_get_sunrise            (MsdNightLight *self);
gdouble          msd_night_light_get_sunset             (MsdNightLight *self);
gdouble          msd_night_light_get_temperature        (MsdNightLight *self);

gboolean         msd_night_light_get_disabled_until_tmw (MsdNightLight *self);
void             msd_night_light_set_disabled_until_tmw (MsdNightLight *self,
                                                         gboolean       value);

gboolean         msd_night_light_get_forced             (MsdNightLight *self);
void             msd_night_light_set_forced             (MsdNightLight *self,
                                                         gboolean       value);

/* only for the self test program */
void             msd_night_light_set_geoclue_enabled    (MsdNightLight *self,
                                                         gboolean       enabled);
void             msd_night_light_set_date_time_now      (MsdNightLight *self,
                                                         GDateTime     *datetime);
void             msd_night_light_set_smooth_enabled     (MsdNightLight *self,
                                                         gboolean       smooth_enabled);

G_END_DECLS

#endif
