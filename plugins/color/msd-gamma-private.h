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
 * Taken from rojo (https://github.com/KeremSoke/rojo), the night light
 * daemon by the same author, with the "nl_gamma" prefix renamed to
 * "msd_gamma".
 */

#pragma once

#include <stdint.h>
#include "msd-gamma.h"

typedef struct {
  const char *name;
  void      (*free)          (MsdGamma *gamma);
  int       (*get_fd)        (MsdGamma *gamma);
  gboolean  (*dispatch)      (MsdGamma *gamma);
  gboolean  (*apply)         (MsdGamma *gamma, double r, double g, double b);
  gboolean  (*verify)        (MsdGamma *gamma);
  void      (*force_reapply) (MsdGamma *gamma);
  void      (*release)       (MsdGamma *gamma);
  guint     (*n_outputs)     (MsdGamma *gamma);
  guint     (*n_busy)        (MsdGamma *gamma);
} MsdGammaClass;

struct _MsdGamma {
  const MsdGammaClass *klass;
  MsdGammaNotify       notify;
  gpointer            notify_data;
  gboolean            preserve_calibration;
};

void msd_gamma_init       (MsdGamma *gamma, const MsdGammaClass *klass);
void msd_gamma_emit       (MsdGamma *gamma);

/* Fill one channel: base (or a linear ramp when base is NULL) times factor. */
void msd_gamma_fill_ramp  (uint16_t *out, const uint16_t *base, guint size, double factor);
