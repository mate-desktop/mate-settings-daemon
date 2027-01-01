/*
 * Copyright (C) 2026 Kerem Soke
 * Copyright (C) 2026 MATE Developers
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
 *
 * Taken from rojo (https://github.com/KeremSoke/rojo).
 */

/* Setting the gamma ramps of every output, on X11 or Wayland.
 *
 * This is the only part of the daemon that depends on the display server.
 * Callers pass per-channel factors; each backend multiplies them into the
 * output's ramp and keeps it applied when outputs come and go.
 */

#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define MSD_GAMMA_ERROR (msd_gamma_error_quark ())

typedef enum {
  MSD_GAMMA_ERROR_NO_DISPLAY,
  MSD_GAMMA_ERROR_UNSUPPORTED,
  MSD_GAMMA_ERROR_NOT_BUILT,
} MsdGammaError;

typedef struct _MsdGamma MsdGamma;

/* Outputs were added or removed, or a gamma control was lost. */
typedef void (*MsdGammaNotify) (gpointer user_data);

GQuark       msd_gamma_error_quark      (void);

MsdGamma     *msd_gamma_x11_new          (const char *display_name, GError **error);
MsdGamma     *msd_gamma_wayland_new      (const char *display_name, GError **error);
void         msd_gamma_free             (MsdGamma *gamma);

const char  *msd_gamma_get_name         (MsdGamma *gamma);
int          msd_gamma_get_fd           (MsdGamma *gamma);
/* Handle events after the fd became readable. FALSE if the connection is gone. */
gboolean     msd_gamma_dispatch         (MsdGamma *gamma);
void         msd_gamma_set_notify       (MsdGamma *gamma, MsdGammaNotify func, gpointer user_data);

/* Keep the ramps outputs had before we touched them (calibration curves
 * loaded by colord, xcalib, dispwin...) and scale those, instead of
 * starting from a linear ramp. X11 only; Wayland compositors don't expose
 * the current ramp. */
void         msd_gamma_set_preserve_calibration (MsdGamma *gamma, gboolean preserve);

/* Scale every output's ramp by these factors (0..1). */
gboolean     msd_gamma_apply            (MsdGamma *gamma, double r, double g, double b);
/* Check that nobody else changed the ramps since msd_gamma_apply(), and put
 * ours back if they did. Returns FALSE if they had been changed. */
gboolean     msd_gamma_verify           (MsdGamma *gamma);
/* Re-send the ramps even where they look unchanged (after resume). */
void         msd_gamma_force_reapply    (MsdGamma *gamma);
/* Restore the original ramps and stop holding the outputs. */
void         msd_gamma_release          (MsdGamma *gamma);

guint        msd_gamma_get_n_outputs    (MsdGamma *gamma);
/* Outputs whose gamma is held by another program (Wayland allows one). */
guint        msd_gamma_get_n_busy       (MsdGamma *gamma);

G_END_DECLS
