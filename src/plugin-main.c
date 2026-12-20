/* SPDX-License-Identifier: GPL-2.0-or-later
 * MR. KIMBO FX 0.4.2 - Native OBS GPU filters.
 * Keep the diagnostic filter ID for backward compatibility.
 */
#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <stdint.h>
#include "filter-effect.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("mr-kimbo-fx", "en-US")

gs_eparam_t *mkfx_effect_param(gs_effect_t *effect, const char *name,
                              enum gs_shader_param_type type)
{
    gs_eparam_t *param = gs_effect_get_param_by_name(effect, name);
    struct gs_effect_param_info info = {0};
    if (param)
        gs_effect_get_param_info(param, &info);
    return param && info.type == type ? param : NULL;
}

bool mkfx_effect_has_pass(gs_effect_t *effect, const char *name)
{
    gs_technique_t *technique = gs_effect_get_technique(effect, name);
    return technique && gs_technique_get_pass_by_idx(technique, 0);
}

void mkfx_end_premultiplied(obs_source_t *source, gs_effect_t *effect,
                           uint32_t width, uint32_t height, const char *technique)
{
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
    obs_source_process_filter_tech_end(source, effect, width, height, technique);
    gs_blend_state_pop();
}

gs_effect_t *mkfx_load_effect(const char *relative_path)
{
    char *path = obs_module_file(relative_path);
    if (!path) {
        blog(LOG_ERROR, "[MKFX] Missing shader %s", relative_path);
        return NULL;
    }

    char *error = NULL;
    gs_effect_t *effect = gs_effect_create_from_file(path, &error);
    if (error)
        blog(effect ? LOG_WARNING : LOG_ERROR, "[MKFX] Shader %s: %s", path, error);
    bfree(error);
    bfree(path);

    if (effect && mkfx_effect_has_pass(effect, "Draw") &&
        mkfx_effect_param(effect, "image", GS_SHADER_PARAM_TEXTURE) &&
        mkfx_effect_param(effect, "ViewProj", GS_SHADER_PARAM_MATRIX4X4))
        return effect;

    blog(LOG_ERROR, "[MKFX] Invalid shader %s, filter will pass through", relative_path);
    gs_effect_destroy(effect);
    return NULL;
}

enum mkfx_kind {
    MKFX_DIAGNOSTIC,
    MKFX_GLOW,
    MKFX_RGB_SPLIT,
    MKFX_SHARPEN
};

struct mkfx_filter {
    obs_source_t *source;
    gs_effect_t *effect;
    gs_eparam_t *param_texel;
    gs_eparam_t *param_amount;
    gs_eparam_t *param_radius;
    gs_eparam_t *param_threshold;
    gs_eparam_t *param_color;
    gs_eparam_t *param_glitch;
    gs_eparam_t *param_speed;
    gs_eparam_t *param_time;
    gs_eparam_t *param_mix;
    enum mkfx_kind kind;
    float amount;
    float radius;
    float threshold;
    float glitch;
    float speed;
    float mix;
    float elapsed;
    struct vec4 color;
};

static const char *mkfx_name_diagnostic(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | Prueba nativa GPU (legacy)";
}
static const char *mkfx_name_glow(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | Glow / Bloom";
}
static const char *mkfx_name_rgb(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | RGB Split / Glitch";
}
static const char *mkfx_name_sharpen(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | Sharpen";
}

static void mkfx_update(void *data, obs_data_t *settings)
{
    struct mkfx_filter *f = data;
    if (!f || !settings)
        return;

    switch (f->kind) {
    case MKFX_GLOW:
        f->amount = (float)obs_data_get_double(settings, "intensity");
        f->radius = (float)obs_data_get_double(settings, "radius");
        f->threshold = (float)obs_data_get_double(settings, "threshold");
        vec4_from_rgba(&f->color, (uint32_t)obs_data_get_int(settings, "glow_color"));
        f->color.w = 1.0f;
        break;
    case MKFX_RGB_SPLIT:
        f->amount = (float)obs_data_get_double(settings, "split_pixels");
        f->glitch = (float)obs_data_get_double(settings, "glitch");
        f->speed = (float)obs_data_get_double(settings, "speed");
        f->mix = (float)obs_data_get_double(settings, "mix");
        break;
    case MKFX_SHARPEN:
        f->amount = (float)obs_data_get_double(settings, "strength");
        f->radius = (float)obs_data_get_double(settings, "radius");
        break;
    default:
        break;
    }
}

static void mkfx_destroy(void *data)
{
    struct mkfx_filter *f = data;
    if (!f)
        return;

    if (f->effect) {
        obs_enter_graphics();
        gs_effect_destroy(f->effect);
        obs_leave_graphics();
    }
    bfree(f);
}

static void *mkfx_create(obs_data_t *settings, obs_source_t *source, enum mkfx_kind kind)
{
    const char *paths[] = {
        "effects/mkfx-diagnostic.effect",
        "effects/mkfx-glow.effect",
        "effects/mkfx-rgb-split.effect",
        "effects/mkfx-sharpen.effect"
    };
    struct mkfx_filter *f = bzalloc(sizeof(*f));
    f->source = source;
    f->kind = kind;

    obs_enter_graphics();
    f->effect = mkfx_load_effect(paths[kind]);
    bool valid = f->effect != NULL;
    if (valid && kind != MKFX_DIAGNOSTIC) {
        f->param_texel = mkfx_effect_param(f->effect, "texel_size", GS_SHADER_PARAM_VEC2);
        f->param_amount = mkfx_effect_param(f->effect, "amount", GS_SHADER_PARAM_FLOAT);
        valid = f->param_texel && f->param_amount;
    }
    if (valid && (kind == MKFX_GLOW || kind == MKFX_SHARPEN)) {
        f->param_radius = mkfx_effect_param(f->effect, "radius", GS_SHADER_PARAM_FLOAT);
        valid = f->param_radius != NULL;
    }
    if (valid && kind == MKFX_GLOW) {
        f->param_threshold = mkfx_effect_param(f->effect, "threshold", GS_SHADER_PARAM_FLOAT);
        f->param_color = mkfx_effect_param(f->effect, "glow_color", GS_SHADER_PARAM_VEC4);
        valid = f->param_threshold && f->param_color &&
                mkfx_effect_has_pass(f->effect, "DrawCenter");
    }
    if (valid && kind == MKFX_RGB_SPLIT) {
        f->param_glitch = mkfx_effect_param(f->effect, "glitch", GS_SHADER_PARAM_FLOAT);
        f->param_speed = mkfx_effect_param(f->effect, "speed", GS_SHADER_PARAM_FLOAT);
        f->param_time = mkfx_effect_param(f->effect, "elapsed", GS_SHADER_PARAM_FLOAT);
        f->param_mix = mkfx_effect_param(f->effect, "mix_amount", GS_SHADER_PARAM_FLOAT);
        valid = f->param_glitch && f->param_speed && f->param_time && f->param_mix;
    }
    obs_leave_graphics();

    if (!valid) {
        if (f->effect)
            blog(LOG_ERROR, "[MKFX] Missing or invalid uniforms in %s", paths[kind]);
        mkfx_destroy(f);
        return NULL;
    }
    mkfx_update(f, settings);
    return f;
}

static void *mkfx_create_diagnostic(obs_data_t *settings, obs_source_t *source)
{
    return mkfx_create(settings, source, MKFX_DIAGNOSTIC);
}
static void *mkfx_create_glow(obs_data_t *settings, obs_source_t *source)
{
    return mkfx_create(settings, source, MKFX_GLOW);
}
static void *mkfx_create_rgb(obs_data_t *settings, obs_source_t *source)
{
    return mkfx_create(settings, source, MKFX_RGB_SPLIT);
}
static void *mkfx_create_sharpen(obs_data_t *settings, obs_source_t *source)
{
    return mkfx_create(settings, source, MKFX_SHARPEN);
}

static void mkfx_tick(void *data, float seconds)
{
    struct mkfx_filter *f = data;
    f->elapsed += seconds;
    if (f->elapsed > 10000.0f)
        f->elapsed = 0.0f;
}

static void mkfx_render(void *data, gs_effect_t *unused)
{
    (void)unused;
    struct mkfx_filter *f = data;

    obs_source_t *target = obs_filter_get_target(f->source);
    if (!target || !obs_filter_get_parent(f->source))
        return;

    /* Skip before libobs allocates or fills its intermediate texture. */
    const bool passthrough =
        (f->kind == MKFX_GLOW && (f->amount <= 0.0f || f->threshold >= 1.0f)) ||
        (f->kind == MKFX_SHARPEN && (f->amount == 0.0f || f->radius == 0.0f)) ||
        (f->kind == MKFX_RGB_SPLIT && f->mix == 0.0f);
    const uint32_t width = obs_source_get_base_width(target);
    const uint32_t height = obs_source_get_base_height(target);
    if (passthrough || !width || !height) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    if (!obs_source_process_filter_begin(f->source, GS_RGBA, OBS_NO_DIRECT_RENDERING))
        return;

    if (f->param_texel) {
        struct vec2 texel;
        vec2_set(&texel, 1.0f / (float)width, 1.0f / (float)height);
        gs_effect_set_vec2(f->param_texel, &texel);
    }
    if (f->param_amount)
        gs_effect_set_float(f->param_amount, f->amount);
    if (f->param_radius)
        gs_effect_set_float(f->param_radius, f->radius);
    if (f->param_threshold)
        gs_effect_set_float(f->param_threshold, f->threshold);
    if (f->param_color)
        gs_effect_set_vec4(f->param_color, &f->color);
    if (f->param_glitch)
        gs_effect_set_float(f->param_glitch, f->glitch);
    if (f->param_speed)
        gs_effect_set_float(f->param_speed, f->speed);
    if (f->param_time)
        gs_effect_set_float(f->param_time, f->elapsed);
    if (f->param_mix)
        gs_effect_set_float(f->param_mix, f->mix);

    if (f->kind == MKFX_GLOW) {
        const char *technique = f->radius == 0.0f ? "DrawCenter" : "Draw";
        mkfx_end_premultiplied(f->source, f->effect, width, height, technique);
    } else {
        obs_source_process_filter_end(f->source, f->effect, width, height);
    }
}

static obs_properties_t *mkfx_glow_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p = obs_properties_create();
    obs_properties_add_float_slider(p, "intensity", "Intensidad", 0.0, 2.0, 0.05);
    obs_properties_add_float_slider(p, "radius", "Radio (pixeles)", 0.0, 12.0, 0.5);
    obs_properties_add_float_slider(p, "threshold", "Umbral de brillo", 0.0, 1.0, 0.05);
    obs_properties_add_color(p, "glow_color", "Color del resplandor");
    return p;
}
static obs_properties_t *mkfx_rgb_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p = obs_properties_create();
    obs_properties_add_float_slider(p, "split_pixels", "Separacion RGB (pixeles)", 0.0, 20.0, 0.5);
    obs_properties_add_float_slider(p, "glitch", "Glitch", 0.0, 1.0, 0.05);
    obs_properties_add_float_slider(p, "speed", "Velocidad", 0.1, 10.0, 0.1);
    obs_properties_add_float_slider(p, "mix", "Mezcla", 0.0, 1.0, 0.05);
    return p;
}
static obs_properties_t *mkfx_sharpen_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p = obs_properties_create();
    obs_properties_add_float_slider(p, "strength", "Nitidez", 0.0, 2.0, 0.05);
    obs_properties_add_float_slider(p, "radius", "Radio (pixeles)", 0.5, 3.0, 0.25);
    return p;
}

static void mkfx_glow_defaults(obs_data_t *s)
{
    obs_data_set_default_double(s, "intensity", 0.7);
    obs_data_set_default_double(s, "radius", 3.0);
    obs_data_set_default_double(s, "threshold", 0.25);
    obs_data_set_default_int(s, "glow_color", 0xFFFFFFFF);
}
static void mkfx_rgb_defaults(obs_data_t *s)
{
    obs_data_set_default_double(s, "split_pixels", 3.0);
    obs_data_set_default_double(s, "glitch", 0.15);
    obs_data_set_default_double(s, "speed", 2.0);
    obs_data_set_default_double(s, "mix", 1.0);
}
static void mkfx_sharpen_defaults(obs_data_t *s)
{
    obs_data_set_default_double(s, "strength", 0.35);
    obs_data_set_default_double(s, "radius", 1.0);
}

static struct obs_source_info mkfx_diagnostic = {
    .id = "mkfx_native_diagnostic",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = mkfx_name_diagnostic,
    .create = mkfx_create_diagnostic,
    .destroy = mkfx_destroy,
    .video_render = mkfx_render
};
static struct obs_source_info mkfx_glow = {
    .id = "mkfx_glow",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = mkfx_name_glow,
    .create = mkfx_create_glow,
    .destroy = mkfx_destroy,
    .update = mkfx_update,
    .get_properties = mkfx_glow_properties,
    .get_defaults = mkfx_glow_defaults,
    .video_render = mkfx_render
};
static struct obs_source_info mkfx_rgb = {
    .id = "mkfx_rgb_split",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = mkfx_name_rgb,
    .create = mkfx_create_rgb,
    .destroy = mkfx_destroy,
    .update = mkfx_update,
    .get_properties = mkfx_rgb_properties,
    .get_defaults = mkfx_rgb_defaults,
    .video_tick = mkfx_tick,
    .video_render = mkfx_render
};
static struct obs_source_info mkfx_sharpen = {
    .id = "mkfx_sharpen",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = mkfx_name_sharpen,
    .create = mkfx_create_sharpen,
    .destroy = mkfx_destroy,
    .update = mkfx_update,
    .get_properties = mkfx_sharpen_properties,
    .get_defaults = mkfx_sharpen_defaults,
    .video_render = mkfx_render
};

void mkfx_register_extra(void);
void mkfx_register_upscale(void);
void mkfx_register_rcas(void);
void mkfx_register_lut(void);
bool obs_module_load(void)
{
    obs_register_source(&mkfx_diagnostic);
    obs_register_source(&mkfx_glow);
    obs_register_source(&mkfx_rgb);
    obs_register_source(&mkfx_sharpen);
    mkfx_register_extra();
    mkfx_register_upscale();
    mkfx_register_rcas();
    mkfx_register_lut();
    blog(LOG_INFO, "[MKFX] MR. KIMBO FX " MKFX_VERSION ": 22 visual filters + diagnostic registered");
    return true;
}
