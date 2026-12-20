/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MKFX_FILTER_EFFECT_H
#define MKFX_FILTER_EFFECT_H

#include <obs-module.h>

/* The caller holds the graphics context while loading and validating effects. */
gs_effect_t *mkfx_load_effect(const char *relative_path);
gs_eparam_t *mkfx_effect_param(gs_effect_t *effect, const char *name,
                              enum gs_shader_param_type type);
bool mkfx_effect_has_pass(gs_effect_t *effect, const char *name);

/* For effects sampling and returning the premultiplied filter texture. */
void mkfx_end_premultiplied(obs_source_t *source, gs_effect_t *effect,
                           uint32_t width, uint32_t height, const char *technique);

#endif
