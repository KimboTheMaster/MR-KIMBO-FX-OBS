/* SPDX-License-Identifier: GPL-2.0-or-later
 * MR. KIMBO FX 0.7.0: source-dimension scaling filter.
 * OBS renders source into an input-sized texture, effect draws at output size.
 * Includes AMD FSR1 EASU as algorithm #5; RCAS is a separate filter.
 * Optional alpha protection; preserve existing filter IDs and saved settings.
 */
#include <obs-module.h>
#include <graphics/vec2.h>
#include <util/bmem.h>
#include <stdint.h>
#include <stdbool.h>
#include "upscale-limits.h"
#include "filter-effect.h"

struct mkfx_upscale {
    obs_source_t *source;
    gs_effect_t *effect;
    gs_eparam_t *input_size_param, *mode_param, *alpha_guard_param;
    uint32_t input_w, input_h;
    struct mkfx_upscale_dimensions output;
    double scale;
    int mode;
    bool warned_limit;
    bool protect_alpha;
};
static const char *upscale_name(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | Upscaling";
}
static void upscale_update(void *data, obs_data_t *settings)
{
    struct mkfx_upscale *f = data;
    f->scale = obs_data_get_double(settings, "scale");
    int64_t mode = obs_data_get_int(settings, "algorithm");
    f->mode = mode >= 0 && mode <= 4 ? (int)mode : 1;
    f->protect_alpha = obs_data_get_bool(settings, "protect_alpha");
    f->output = mkfx_upscale_calculate(f->input_w, f->input_h, f->scale);
    f->warned_limit = false;
}
static void upscale_destroy(void *data)
{
    struct mkfx_upscale *f = data;
    if (!f) return;
    if (f->effect) {
        obs_enter_graphics();
        gs_effect_destroy(f->effect);
        obs_leave_graphics();
    }
    bfree(f);
}
static void *upscale_create(obs_data_t *settings, obs_source_t *source)
{
    struct mkfx_upscale *f = bzalloc(sizeof(*f));
    f->source = source;
    obs_enter_graphics();
    f->effect = mkfx_load_effect("effects/mkfx-upscale.effect");
    if (f->effect) {
        f->input_size_param = mkfx_effect_param(f->effect, "input_size", GS_SHADER_PARAM_VEC2);
        f->mode_param = mkfx_effect_param(f->effect, "algorithm", GS_SHADER_PARAM_FLOAT);
        f->alpha_guard_param = mkfx_effect_param(f->effect, "protect_alpha", GS_SHADER_PARAM_FLOAT);
    }
    obs_leave_graphics();
    if (!f->effect || !f->input_size_param || !f->mode_param ||
        !f->alpha_guard_param) {
        if (f->effect)
            blog(LOG_ERROR, "[MKFX] Upscale shader missing or invalid uniforms");
        upscale_destroy(f);
        return NULL;
    }
    upscale_update(f, settings);
    return f;
}
static void upscale_sync_size(struct mkfx_upscale *f, uint32_t width, uint32_t height)
{
    if (width != f->input_w || height != f->input_h) {
        f->output = mkfx_upscale_calculate(width, height, f->scale);
        f->input_w = width;
        f->input_h = height;
    }
    if (f->output.limited && !f->warned_limit)
        blog(LOG_WARNING, "[MKFX] Upscale capped to %ux%u (source %ux%u, requested %.2fx)",
             f->output.width, f->output.height, width, height, f->scale);
    f->warned_limit = f->output.limited;
}

static void upscale_tick(void *data, float seconds)
{
    (void)seconds;
    struct mkfx_upscale *f = data;
    obs_source_t *target = obs_filter_get_target(f->source);
    upscale_sync_size(f, target ? obs_source_get_base_width(target) : 0,
                      target ? obs_source_get_base_height(target) : 0);
}

static uint32_t upscale_width(void *data)
{
    return ((struct mkfx_upscale *)data)->output.width;
}

static uint32_t upscale_height(void *data)
{
    return ((struct mkfx_upscale *)data)->output.height;
}
static void upscale_render(void *data, gs_effect_t *unused)
{
    (void)unused;
    struct mkfx_upscale *f = data;
    obs_source_t *target = obs_filter_get_target(f->source);
    if (!target || !obs_filter_get_parent(f->source))
        return;

    const uint32_t width = obs_source_get_base_width(target);
    const uint32_t height = obs_source_get_base_height(target);
    upscale_sync_size(f, width, height);

    /* Identity scaling (or an input over the safety cap) must not spend
     * 12 EASU taps per output pixel. Also preserves original source quality. */
    if (!mkfx_upscale_needs_render(width, height, f->output.width, f->output.height)) {
        obs_source_skip_video_filter(f->source);
        return;
    }
    if (!obs_source_process_filter_begin(f->source, GS_RGBA, OBS_NO_DIRECT_RENDERING))
        return;
    struct vec2 dims;
    vec2_set(&dims, (float)width, (float)height);
    gs_effect_set_vec2(f->input_size_param, &dims);
    gs_effect_set_float(f->mode_param, (float)f->mode);
    gs_effect_set_float(f->alpha_guard_param, f->protect_alpha ? 1.0f : 0.0f);
    mkfx_end_premultiplied(f->source, f->effect, f->output.width, f->output.height, "Draw");
}
static obs_properties_t *upscale_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p = obs_properties_create();
    obs_properties_add_float_slider(p, "scale", "Escala (1.00x a 2.00x)", 1.0, 2.0, 0.05);
    obs_property_t *list = obs_properties_add_list(
        p, "algorithm", "Algoritmo",
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(list, "Nearest (pixel art)", 0);
    obs_property_list_add_int(list, "Bilinear (rapido)", 1);
    obs_property_list_add_int(list, "Bicubic / Catmull-Rom", 2);
    obs_property_list_add_int(list, "Lanczos2 (mas nitido)", 3);
    obs_property_list_add_int(list, "AMD FSR 1.0 EASU", 4);
    obs_properties_add_bool(p, "protect_alpha", "Proteger bordes transparentes (EASU/WebM/PNG)");
    return p;
}
static void upscale_defaults(obs_data_t *settings)
{
    obs_data_set_default_double(settings, "scale", 1.0);
    obs_data_set_default_int(settings, "algorithm", 1);
    obs_data_set_default_bool(settings, "protect_alpha", true);
}
static struct obs_source_info upscale_info = {
    .id = "mkfx_upscale",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = upscale_name,
    .create = upscale_create,
    .destroy = upscale_destroy,
    .update = upscale_update,
    .get_properties = upscale_properties,
    .get_defaults = upscale_defaults,
    .video_tick = upscale_tick,
    .video_render = upscale_render,
    .get_width = upscale_width,
    .get_height = upscale_height
};
void mkfx_register_upscale(void)
{
    obs_register_source(&upscale_info);
}
