/* -*- Mode: C; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 8 -*-
 *
 * Copyright (C) 2007 William Jon McCann <mccann@jhu.edu>
 * Copyright (C) 2011 Richard Hughes <richard@hughsie.com>
 * Copyright (C) 2026 MATE Developers
 *
 * Based on gsd-color-manager.h from gnome-settings-daemon.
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

#ifndef __MSD_COLOR_MANAGER_H
#define __MSD_COLOR_MANAGER_H

#include <glib-object.h>

G_BEGIN_DECLS

#define MSD_TYPE_COLOR_MANAGER (msd_color_manager_get_type ())
G_DECLARE_FINAL_TYPE (MsdColorManager, msd_color_manager, MSD, COLOR_MANAGER, GObject)

MsdColorManager *msd_color_manager_new   (void);
gboolean         msd_color_manager_start (MsdColorManager  *manager,
                                          GError          **error);
void             msd_color_manager_stop  (MsdColorManager  *manager);

G_END_DECLS

#endif /* __MSD_COLOR_MANAGER_H */
