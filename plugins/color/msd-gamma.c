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

#include "config.h"

#include "msd-gamma-private.h"

G_DEFINE_QUARK (msd-gamma-error-quark, msd_gamma_error)

void
msd_gamma_init (MsdGamma *gamma, const MsdGammaClass *klass)
{
  gamma->klass = klass;
  gamma->preserve_calibration = TRUE;
}

void
msd_gamma_emit (MsdGamma *gamma)
{
  if (gamma->notify)
    gamma->notify (gamma->notify_data);
}

void
msd_gamma_fill_ramp (uint16_t *out, const uint16_t *base, guint size, double factor)
{
  for (guint i = 0; i < size; i++)
    {
      double v = base ? base[i] : (size > 1 ? (double) i * 65535.0 / (size - 1) : 65535.0);
      out[i] = (uint16_t) CLAMP (v * factor + 0.5, 0.0, 65535.0);
    }
}

void
msd_gamma_free (MsdGamma *gamma)
{
  if (gamma)
    gamma->klass->free (gamma);
}

const char *
msd_gamma_get_name (MsdGamma *gamma)
{
  return gamma->klass->name;
}

int
msd_gamma_get_fd (MsdGamma *gamma)
{
  return gamma->klass->get_fd (gamma);
}

gboolean
msd_gamma_dispatch (MsdGamma *gamma)
{
  return gamma->klass->dispatch (gamma);
}

void
msd_gamma_set_notify (MsdGamma *gamma, MsdGammaNotify func, gpointer user_data)
{
  gamma->notify = func;
  gamma->notify_data = user_data;
}

void
msd_gamma_set_preserve_calibration (MsdGamma *gamma, gboolean preserve)
{
  gamma->preserve_calibration = preserve;
}

gboolean
msd_gamma_apply (MsdGamma *gamma, double r, double g, double b)
{
  return gamma->klass->apply (gamma, CLAMP (r, 0.0, 1.0), CLAMP (g, 0.0, 1.0), CLAMP (b, 0.0, 1.0));
}

gboolean
msd_gamma_verify (MsdGamma *gamma)
{
  return gamma->klass->verify (gamma);
}

void
msd_gamma_force_reapply (MsdGamma *gamma)
{
  gamma->klass->force_reapply (gamma);
}

void
msd_gamma_release (MsdGamma *gamma)
{
  gamma->klass->release (gamma);
}

guint
msd_gamma_get_n_outputs (MsdGamma *gamma)
{
  return gamma->klass->n_outputs (gamma);
}

guint
msd_gamma_get_n_busy (MsdGamma *gamma)
{
  return gamma->klass->n_busy (gamma);
}

#ifndef HAVE_WAYLAND
MsdGamma *
msd_gamma_wayland_new (const char *display_name, GError **error)
{
  g_set_error_literal (error, MSD_GAMMA_ERROR, MSD_GAMMA_ERROR_NOT_BUILT,
                       "built without Wayland support");
  return NULL;
}
#endif
