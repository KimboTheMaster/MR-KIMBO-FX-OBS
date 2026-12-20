/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <ctype.h>
#include <float.h>
#include <graphics/vec3.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <util/bmem.h>
#include <util/platform.h>
#include "filter-effect.h"

enum { MAX_CUBE_SIDE = 65, MAX_CUBE_BYTES = 32 * 1024 * 1024 };

struct cube {
    unsigned side;
    float lower[3];
    float upper[3];
    float *rgba;
};

struct lut_filter {
    obs_source_t *source;
    gs_effect_t *effect;
    gs_eparam_t *table_param, *lower_param, *inv_range_param, *texel_param, *amount_param;
    gs_texture_t *table;
    char *path;
    struct vec3 lower, inv_range;
    float texel, amount;
};

static bool whitespace(char c)
{
    return isspace((unsigned char)c) != 0;
}

static const char *skip_space(const char *p)
{
    while (whitespace(*p))
        ++p;
    return p;
}

static const char *keyword(const char *line, const char *name)
{
    size_t length = strlen(name);
    return strncmp(line, name, length) == 0 && whitespace(line[length])
               ? skip_space(line + length)
               : NULL;
}

static bool read_rgb(const char *p, float rgb[3])
{
    for (unsigned c = 0; c < 3; ++c) {
        const char *start = p;
        if (*p == '+' || *p == '-')
            ++p;
        size_t digits = strspn(p, "0123456789");
        p += digits;
        if (*p == '.') {
            size_t decimals = strspn(++p, "0123456789");
            digits += decimals;
            p += decimals;
        }
        if (!digits)
            return false;
        if (*p == 'e' || *p == 'E') {
            ++p;
            if (*p == '+' || *p == '-')
                ++p;
            size_t exponent = strspn(p, "0123456789");
            if (!exponent)
                return false;
            p += exponent;
        }
        size_t length = (size_t)(p - start);
        char number[64];
        if (length >= sizeof(number) || (*p && *p != '#' && !whitespace(*p)))
            return false;
        memcpy(number, start, length);
        number[length] = '\0';
        double value = os_strtod(number);
        if (!isfinite(value) || fabs(value) > FLT_MAX)
            return false;
        rgb[c] = (float)value;
        p = skip_space(p);
    }
    return !*p || *p == '#';
}

static bool read_cube(FILE *file, struct cube *cube)
{
    const int64_t bytes = os_fgetsize(file);
    if (bytes <= 0 || bytes > MAX_CUBE_BYTES)
        return false;
    char buf[4096];
    size_t rows = 0, required_rows = 0;
    bool first_line = true;
    while (fgets(buf, sizeof(buf), file)) {
        if (!strchr(buf, '\n') && !feof(file))
            return false;
        const char *line = buf;
        if (first_line && strncmp(buf, "\xef\xbb\xbf", 3) == 0)
            line += 3;
        first_line = false;
        line = skip_space(line);
        if (!*line || *line == '#')
            continue;

        const char *value;
        if (!rows && (value = keyword(line, "LUT_3D_SIZE"))) {
            char *end;
            long side = strtol(value, &end, 10);
            const char *tail = skip_space(end);
            if (cube->side || side < 2 || side > MAX_CUBE_SIDE || (*tail && *tail != '#'))
                return false;
            cube->side = (unsigned)side;
            required_rows = (size_t)side * (size_t)side * (size_t)side;
            cube->rgba = bmalloc(required_rows * 4 * sizeof(float));
        } else if (!rows && (value = keyword(line, "DOMAIN_MIN"))) {
            if (!read_rgb(value, cube->lower))
                return false;
        } else if (!rows && (value = keyword(line, "DOMAIN_MAX"))) {
            if (!read_rgb(value, cube->upper))
                return false;
        } else if (!rows && keyword(line, "TITLE")) {
            continue;
        } else {
            if (rows >= required_rows || !read_rgb(line, cube->rgba + 4 * rows))
                return false;
            cube->rgba[4 * rows++ + 3] = 1.0f;
        }
    }
    return !ferror(file) && required_rows != 0 && rows == required_rows;
}

static void load_table(struct lut_filter *filter, const char *path)
{
    struct cube cube = {.upper = {1.0f, 1.0f, 1.0f}};
    bool valid = false;
    float inv_range[3] = {0};
    if (*path) {
        FILE *file = os_fopen(path, "rb");
        if (file) {
            valid = read_cube(file, &cube);
            fclose(file);
        }
    }
    if (valid) {
        for (unsigned c = 0; c < 3; ++c) {
            double range = (double)cube.upper[c] - cube.lower[c];
            if (!(range >= 1.0 / FLT_MAX) || range > FLT_MAX) {
                valid = false;
                break;
            }
            inv_range[c] = (float)(1.0 / range);
        }
    }

    obs_enter_graphics();
    gs_voltexture_destroy(filter->table);
    filter->table = NULL;
    if (valid) {
        const uint8_t *pixels = (const uint8_t *)cube.rgba;
        filter->table = gs_voltexture_create(cube.side, cube.side, cube.side, GS_RGBA32F, 1, &pixels, 0);
        vec3_set(&filter->lower, cube.lower[0], cube.lower[1], cube.lower[2]);
        vec3_set(&filter->inv_range, inv_range[0], inv_range[1], inv_range[2]);
        filter->texel = 1.0f / (float)cube.side;
    }
    obs_leave_graphics();

    if (*path && !filter->table)
        blog(LOG_WARNING, "[MKFX] Could not load a 3D .cube LUT: %s", path);
    bfree(cube.rgba);
}

static void lut_update(void *data, obs_data_t *settings)
{
    struct lut_filter *filter = data;
    const double amount = obs_data_get_double(settings, "amount");
    filter->amount = amount > 0.0 ? (float)fmin(amount / 100.0, 1.0) : 0.0f;
    const char *path = obs_data_get_string(settings, "lut_path");
    if (filter->path && strcmp(path, filter->path) == 0)
        return;
    load_table(filter, path);
    bfree(filter->path);
    filter->path = bstrdup(path);
}

static void lut_destroy(void *data)
{
    struct lut_filter *filter = data;
    obs_enter_graphics();
    gs_voltexture_destroy(filter->table);
    gs_effect_destroy(filter->effect);
    obs_leave_graphics();
    bfree(filter->path);
    bfree(filter);
}

static void *lut_create(obs_data_t *settings, obs_source_t *source)
{
    struct lut_filter *filter = bzalloc(sizeof(*filter));
    filter->source = source;
    obs_enter_graphics();
    filter->effect = mkfx_load_effect("effects/mkfx-lut.effect");
    if (filter->effect) {
        filter->table_param = mkfx_effect_param(filter->effect, "lut_texture", GS_SHADER_PARAM_TEXTURE);
        filter->lower_param = mkfx_effect_param(filter->effect, "lut_domain_min", GS_SHADER_PARAM_VEC3);
        filter->inv_range_param = mkfx_effect_param(filter->effect, "lut_domain_range_inv", GS_SHADER_PARAM_VEC3);
        filter->texel_param = mkfx_effect_param(filter->effect, "lut_texel", GS_SHADER_PARAM_FLOAT);
        filter->amount_param = mkfx_effect_param(filter->effect, "lut_amount", GS_SHADER_PARAM_FLOAT);
    }
    obs_leave_graphics();
    if (!filter->table_param || !filter->lower_param || !filter->inv_range_param ||
        !filter->texel_param || !filter->amount_param) {
        lut_destroy(filter);
        return NULL;
    }
    lut_update(filter, settings);
    return filter;
}

static enum gs_color_space lut_color_space(void *data, size_t count,
                                           const enum gs_color_space *preferred)
{
    struct lut_filter *filter = data;
    obs_source_t *target = obs_filter_get_target(filter->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

static void lut_render(void *data, gs_effect_t *unused)
{
    (void)unused;
    struct lut_filter *filter = data;
    if (!obs_filter_get_target(filter->source) || !obs_filter_get_parent(filter->source))
        return;
    const enum gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED, GS_CS_709_SCRGB};
    if (!filter->table || filter->amount == 0.0f ||
        lut_color_space(filter, OBS_COUNTOF(spaces), spaces) != GS_CS_SRGB) {
        obs_source_skip_video_filter(filter->source);
        return;
    }
    if (!obs_source_process_filter_begin(filter->source, GS_RGBA, OBS_NO_DIRECT_RENDERING))
        return;

    gs_effect_set_texture(filter->table_param, filter->table);
    gs_effect_set_vec3(filter->lower_param, &filter->lower);
    gs_effect_set_vec3(filter->inv_range_param, &filter->inv_range);
    gs_effect_set_float(filter->texel_param, filter->texel);
    gs_effect_set_float(filter->amount_param, filter->amount);
    mkfx_end_premultiplied(filter->source, filter->effect, 0, 0, "Draw");
}

static const char *lut_name(void *unused)
{
    (void)unused;
    return "MR. KIMBO FX | LUT 3D";
}

static obs_properties_t *lut_properties(void *unused)
{
    (void)unused;
    obs_properties_t *p = obs_properties_create();
    obs_properties_add_path(p, "lut_path", "Archivo LUT 3D", OBS_PATH_FILE, "LUT 3D (*.cube)", NULL);
    obs_properties_add_float_slider(p, "amount", "Intensidad (%)", 0.0, 100.0, 1.0);
    return p;
}

static void lut_defaults(obs_data_t *settings)
{
    obs_data_set_default_double(settings, "amount", 100.0);
}

static struct obs_source_info lut_info = {
    .id = "mkfx_lut",
    .type = OBS_SOURCE_TYPE_FILTER,
    .output_flags = OBS_SOURCE_VIDEO,
    .get_name = lut_name,
    .create = lut_create,
    .destroy = lut_destroy,
    .update = lut_update,
    .get_properties = lut_properties,
    .get_defaults = lut_defaults,
    .video_render = lut_render,
    .video_get_color_space = lut_color_space
};

void mkfx_register_lut(void)
{
    obs_register_source(&lut_info);
}
