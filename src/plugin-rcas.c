/* SPDX-License-Identifier: GPL-2.0-or-later
 * MR. KIMBO FX RCAS, separate pass for AMD FSR 1.0 EASU.
 * Shader math adapted under MIT; see third_party/AMD-FSR1-LICENSE.txt.
 */
#include <obs-module.h>
#include <graphics/vec2.h>
#include <util/bmem.h>
#include <stdint.h>
#include <stdbool.h>
#include "rcas-strength.h"
#include "filter-effect.h"
struct mkfx_rcas {
    obs_source_t *source;
    gs_effect_t *effect;
    gs_eparam_t *input_size, *sharpness, *alpha_guard;
    float stops;
    float percent;
    bool protect_alpha;
};
static const char *rcas_name(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | FSR 1.0 RCAS Sharpen";
}
static void rcas_update(void *data, obs_data_t *settings)
{
    struct mkfx_rcas *f=data;
    /* Migrate existing scene settings without changing previous sharpness. */
    if (!obs_data_has_user_value(settings,"sharpness_percent") &&
        obs_data_has_user_value(settings,"sharpness_stops")) {
        double old_stops=obs_data_get_double(settings,"sharpness_stops");
        obs_data_set_double(settings,"sharpness_percent",
                            mkfx_rcas_stops_to_percent(old_stops));
    }
    f->percent=(float)mkfx_rcas_clamp_percent(
        obs_data_get_double(settings,"sharpness_percent"));
    f->stops=mkfx_rcas_percent_to_stops(f->percent);
    f->protect_alpha=obs_data_get_bool(settings,"protect_alpha");
}
static void rcas_destroy(void *data)
{
    struct mkfx_rcas *f=data;
    if (!f) return;
    if (f->effect) {
        obs_enter_graphics();
        gs_effect_destroy(f->effect);
        obs_leave_graphics();
    }
    bfree(f);
}
static void *rcas_create(obs_data_t *settings, obs_source_t *source)
{
    struct mkfx_rcas *f=bzalloc(sizeof(*f));
    f->source=source;
    obs_enter_graphics();
    f->effect=mkfx_load_effect("effects/mkfx-fsr-rcas.effect");
    if (f->effect) {
        f->input_size=mkfx_effect_param(f->effect,"input_size",GS_SHADER_PARAM_VEC2);
        f->sharpness=mkfx_effect_param(f->effect,"sharpness_stops",GS_SHADER_PARAM_FLOAT);
        f->alpha_guard=mkfx_effect_param(f->effect,"protect_alpha",GS_SHADER_PARAM_FLOAT);
    }
    obs_leave_graphics();
    if (!f->effect || !f->input_size || !f->sharpness || !f->alpha_guard) {
        if (f->effect)
            blog(LOG_ERROR,"[MKFX] RCAS shader missing or invalid uniforms");
        rcas_destroy(f);
        return NULL;
    }
    rcas_update(f,settings);
    return f;
}
static void rcas_render(void *data, gs_effect_t *unused)
{
    (void)unused;
    struct mkfx_rcas *f=data;
    obs_source_t *target=obs_filter_get_target(f->source);
    if (!target || !obs_filter_get_parent(f->source))
        return;
    /* The base dimensions select the upstream source without following its
     * filter chain back to RCAS. */
    const uint32_t width=obs_source_get_base_width(target);
    const uint32_t height=obs_source_get_base_height(target);
    if (!width || !height || f->percent <= 0.0f) {
        obs_source_skip_video_filter(f->source);
        return;
    }
    if (!obs_source_process_filter_begin(f->source,GS_RGBA,OBS_NO_DIRECT_RENDERING))
        return;
    struct vec2 dims;
    vec2_set(&dims,(float)width,(float)height);
    gs_effect_set_vec2(f->input_size,&dims);
    gs_effect_set_float(f->sharpness,f->stops);
    gs_effect_set_float(f->alpha_guard,f->protect_alpha ? 1.0f : 0.0f);
    mkfx_end_premultiplied(f->source,f->effect,width,height,"Draw");
}
static obs_properties_t *rcas_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p=obs_properties_create();
    obs_properties_add_float_slider(p,"sharpness_percent",
        "Intensidad RCAS (0 = sin efecto, 100 = maxima)",0.0,100.0,1.0);
    obs_properties_add_bool(p,"protect_alpha","Proteger bordes transparentes (WebM/PNG)");
    return p;
}
static void rcas_defaults(obs_data_t *settings)
{
    obs_data_set_default_double(settings,"sharpness_percent",50.0);
    obs_data_set_default_bool(settings,"protect_alpha",true);
}
static struct obs_source_info rcas_info={
    .id="mkfx_fsr_rcas",
    .type=OBS_SOURCE_TYPE_FILTER,
    .output_flags=OBS_SOURCE_VIDEO,
    .get_name=rcas_name,
    .create=rcas_create,
    .destroy=rcas_destroy,
    .update=rcas_update,
    .get_properties=rcas_properties,
    .get_defaults=rcas_defaults,
    .video_render=rcas_render
};
void mkfx_register_rcas(void)
{
    obs_register_source(&rcas_info);
}
