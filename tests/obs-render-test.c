/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <obs.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE = 64, INPUT = 32, SCALED = 40, RESIZED = 48, BYTES = SIDE * SIDE * 4 };
static gs_texture_t *pattern;
static uint8_t original[BYTES], actual[BYTES], reference[BYTES];
static unsigned failures;

static void check(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

static const char *pattern_name(void *unused)
{
    (void)unused;
    return "MKFX render test input";
}

static void *pattern_create(obs_data_t *settings, obs_source_t *source)
{
    (void)settings;
    return source;
}

static void pattern_destroy(void *unused)
{
    (void)unused;
}

static uint32_t pattern_side(void *data)
{
    obs_data_t *settings = obs_source_get_settings(data);
    uint32_t side = (uint32_t)obs_data_get_int(settings, "side");
    obs_data_release(settings);
    return side;
}

static void pattern_render(void *data, gs_effect_t *unused)
{
    (void)unused;
    gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), pattern);
    const uint32_t side = pattern_side(data);
    if (side) {
        while (gs_effect_loop(effect, "Draw"))
            gs_draw_sprite(pattern, 0, side, side);
    }
}

static bool set_pattern(const uint8_t *pixels)
{
    obs_enter_graphics();
    gs_texture_t *texture = gs_texture_create(INPUT, INPUT, GS_RGBA, 1, &pixels, 0);
    if (texture) {
        gs_texture_destroy(pattern);
        pattern = texture;
    }
    obs_leave_graphics();
    return texture != NULL;
}

static bool make_pattern(void)
{
    uint8_t texels[INPUT * INPUT * 4];
    for (unsigned y = 0; y < INPUT; ++y) {
        for (unsigned x = 0; x < INPUT; ++x) {
            uint8_t *pixel = texels + (y * INPUT + x) * 4;
            pixel[0] = x < INPUT / 4 ? 255 : 40 + (x * 23 + y * 17) % 170;
            pixel[1] = x < INPUT / 4 ? 0 : 60 + (x * 19 + y * 11) % 150;
            pixel[2] = x < INPUT / 4 ? 0 : 200;
            pixel[3] = x < INPUT / 4 ? 0 : (x == INPUT / 2 - 1 ? 128 : 255);
            if (x == 24 && y == 0)
                pixel[0] = pixel[1] = pixel[2] = 0;
        }
    }
    return set_pattern(texels);
}

static bool make_quality_pattern(void)
{
    uint8_t texels[INPUT * INPUT * 4] = {0};
    for (unsigned y = 0; y < INPUT; ++y) {
        for (unsigned x = 0; x < INPUT; ++x) {
            uint8_t *pixel = texels + (y * INPUT + x) * 4;
            if (y < 8) {
                pixel[0] = pixel[1] = pixel[2] = 164 + 2 * x;
                pixel[3] = 255;
            } else if (y < 20) {
                pixel[0] = x < 16 ? 255 : 0;
                pixel[2] = x < 16 ? 0 : 255;
                pixel[3] = x < 16 ? 0 : 128;
            } else if (x == 16 && y == 28) {
                pixel[2] = pixel[3] = 255;
            }
        }
    }
    return set_pattern(texels);
}

static bool render_pixels(obs_source_t *source, uint8_t *pixels)
{
    bool success = false;
    obs_enter_graphics();
    gs_texrender_t *surface = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    gs_stagesurf_t *staging = gs_stagesurface_create(SIDE, SIDE, GS_RGBA);
    if (surface && staging && gs_texrender_begin(surface, SIDE, SIDE)) {
        struct vec4 clear;
        vec4_zero(&clear);
        gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
        gs_ortho(0.0f, SIDE, 0.0f, SIDE, -100.0f, 100.0f);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
        obs_source_video_render(source);
        gs_blend_state_pop();
        gs_texrender_end(surface);

        gs_stage_texture(staging, gs_texrender_get_texture(surface));
        uint8_t *mapped;
        uint32_t stride;
        if (gs_stagesurface_map(staging, &mapped, &stride)) {
            for (unsigned y = 0; y < SIDE; ++y)
                memcpy(pixels + y * SIDE * 4, mapped + y * stride, SIDE * 4);
            gs_stagesurface_unmap(staging);
            success = true;
        }
    }
    gs_stagesurface_destroy(staging);
    gs_texrender_destroy(surface);
    obs_leave_graphics();
    return success;
}

static bool near_pixels(const uint8_t *a, const uint8_t *b, int tolerance)
{
    for (size_t i = 0; i < BYTES; ++i) {
        if (abs((int)a[i] - b[i]) > tolerance)
            return false;
    }
    return true;
}

static bool wait_size(obs_source_t *source, uint32_t size)
{
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        if (obs_source_get_width(source) == size && obs_source_get_height(source) == size)
            return true;
        os_sleep_ms(10);
    }
    return false;
}

static obs_source_t *add_filter(obs_source_t *source, const char *id, obs_data_t *settings)
{
    obs_source_t *filter = obs_source_create_private(id, id, settings);
    if (filter)
        obs_source_filter_add(source, filter);
    return filter;
}

static void remove_filter(obs_source_t *source, obs_source_t *filter)
{
    if (filter) {
        obs_source_filter_remove(source, filter);
        obs_source_release(filter);
    }
}

static void test_filter_registry(obs_source_t *source)
{
    static const char *ids[] = {
        "mkfx_native_diagnostic", "mkfx_glow", "mkfx_rgb_split", "mkfx_sharpen",
        "mkfx_blur", "mkfx_fisheye", "mkfx_color", "mkfx_perspective",
        "mkfx_posterize", "mkfx_duotone", "mkfx_vignette", "mkfx_pixelate",
        "mkfx_vhs", "mkfx_corners", "mkfx_crt", "mkfx_scanlines", "mkfx_noise",
        "mkfx_wave", "mkfx_edges", "mkfx_emboss", "mkfx_upscale", "mkfx_fsr_rcas",
        "mkfx_lut"
    };
    for (size_t i = 0; i < sizeof(ids) / sizeof(*ids); ++i) {
        obs_source_t *filter = add_filter(source, ids[i], NULL);
        check(filter && obs_obj_get_data(filter), ids[i]);
        check(wait_size(source, INPUT), ids[i]);
        check(render_pixels(source, actual), ids[i]);
        check(actual[(16 * SIDE + 16) * 4 + 3] > 200, ids[i]);
        bool visible = false;
        for (size_t pixel = 0; pixel < BYTES; pixel += 4) {
            if (actual[pixel + 3] > 200 && (actual[pixel] || actual[pixel + 1] || actual[pixel + 2])) {
                visible = true;
                break;
            }
        }
        check(visible, ids[i]);
        remove_filter(source, filter);
    }
}

static void test_passthrough(obs_source_t *source, const char *id, const char *key)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, key, 0.0);
    obs_source_t *filter = add_filter(source, id, settings);
    check(filter && obs_obj_get_data(filter), id);
    check(wait_size(source, INPUT), id);
    check(render_pixels(source, actual) && near_pixels(original, actual, 0), id);
    remove_filter(source, filter);
    obs_data_release(settings);
}

static void test_invalid_shader(obs_source_t *source, const char *id)
{
    obs_source_t *filter = add_filter(source, id, NULL);
    check(filter && !obs_obj_get_data(filter), "reject missing or incomplete shader");
    check(wait_size(source, INPUT), "failed shader preserves input dimensions");
    check(render_pixels(source, actual) && near_pixels(original, actual, 0),
          "failed shader preserves input pixels");
    remove_filter(source, filter);
}

static void test_color_black_level(obs_source_t *source)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "p3", 2.0);
    obs_source_t *filter = add_filter(source, "mkfx_color", settings);
    check(filter && obs_obj_get_data(filter), "create Color with gamma");
    check(render_pixels(source, actual), "render Color with gamma");
    const uint8_t *black = actual + 24 * 4;
    check(black[0] == 0 && black[1] == 0 && black[2] == 0 && black[3] == 255,
          "gamma preserves opaque black");
    remove_filter(source, filter);
    obs_data_release(settings);
}

static void test_lut(obs_source_t *source, const char *path, double amount, const char *replacement)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_string(settings, "lut_path", path);
    obs_data_set_double(settings, "amount", amount);
    obs_source_t *filter = add_filter(source, "mkfx_lut", settings);
    check(filter && obs_obj_get_data(filter), "create 3D LUT");
    check(render_pixels(source, actual), "render 3D LUT");
    if (amount == 0.0) {
        check(near_pixels(original, actual, 0), "zero-intensity LUT preserves input pixels");
    } else {
        const size_t index[2] = {(16 * SIDE + 16) * 4, (16 * SIDE + 15) * 4};
        for (size_t i = 0; i < 2; ++i) {
            const uint8_t *input = original + index[i];
            const uint8_t *output = actual + index[i];
            const int blue = input[0] < 128 ? 2 * input[0] : 255;
            const int graded[3] = {input[2], input[1], blue};
            const double mix = amount / 100.0;
            for (size_t c = 0; c < 3; ++c) {
                int expected = (int)((input[c] * (1.0 - mix) + graded[c] * mix) * input[3] / 255.0 + 0.5);
                check(abs(expected - output[c]) <= 2, "3D LUT channel order, domain or intensity");
            }
            check(input[3] == output[3], "3D LUT preserves opaque and partial alpha");
        }
        check(actual[(16 * SIDE + 4) * 4 + 3] == 0, "3D LUT preserves transparent alpha");

        if (replacement) {
            obs_data_set_string(settings, "lut_path", replacement);
            obs_source_update(filter, settings);
            bool passthrough = false;
            for (unsigned attempt = 0; attempt < 20 && !passthrough; ++attempt) {
                os_sleep_ms(20);
                passthrough = render_pixels(source, actual) && near_pixels(original, actual, 0);
            }
            check(passthrough, "an invalid LUT bypasses after replacing a valid LUT");
        }
    }
    remove_filter(source, filter);
    obs_data_release(settings);
}

/* Invoke the old nine-sample path at radius zero, then compare with the
 * filter API selecting DrawCenter on the exact same synthetic input. */
static void test_glow_center(obs_source_t *source, const char *data_path)
{
    char shader[4096];
    snprintf(shader, sizeof(shader), "%s/effects/mkfx-glow.effect", data_path);
    obs_enter_graphics();
    char *error = NULL;
    gs_effect_t *effect = gs_effect_create_from_file(shader, &error);
    check(effect != NULL, "load Glow reference shader");
    if (effect) {
        gs_texrender_t *surface = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
        gs_stagesurf_t *staging = gs_stagesurface_create(SIDE, SIDE, GS_RGBA);
        if (surface && staging && gs_texrender_begin(surface, SIDE, SIDE)) {
            struct vec4 color, clear;
            vec4_set(&color, 1, 1, 1, 1);
            vec4_zero(&clear);
            gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
            gs_ortho(0, SIDE, 0, SIDE, -100, 100);
            gs_blend_state_push();
            gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
            gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), pattern);
            gs_effect_set_float(gs_effect_get_param_by_name(effect, "radius"), 0);
            gs_effect_set_float(gs_effect_get_param_by_name(effect, "amount"), 0.7f);
            gs_effect_set_float(gs_effect_get_param_by_name(effect, "threshold"), 0.25f);
            gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "glow_color"), &color);
            while (gs_effect_loop(effect, "Draw"))
                gs_draw_sprite(pattern, 0, INPUT, INPUT);
            gs_blend_state_pop();
            gs_texrender_end(surface);
            gs_stage_texture(staging, gs_texrender_get_texture(surface));
            uint8_t *mapped;
            uint32_t stride;
            bool mapped_ok = gs_stagesurface_map(staging, &mapped, &stride);
            check(mapped_ok, "read nine-sample Glow");
            if (mapped_ok) {
                for (unsigned y = 0; y < SIDE; ++y)
                    memcpy(reference + y * SIDE * 4, mapped + y * stride, SIDE * 4);
                gs_stagesurface_unmap(staging);
            }
        } else {
            check(false, "allocate nine-sample Glow target");
        }
        gs_stagesurface_destroy(staging);
        gs_texrender_destroy(surface);
    }
    gs_effect_destroy(effect);
    bfree(error);
    obs_leave_graphics();

    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "radius", 0);
    obs_source_t *filter = add_filter(source, "mkfx_glow", settings);
    check(filter && obs_obj_get_data(filter), "create zero-radius Glow");
    check(render_pixels(source, actual), "render zero-radius Glow");
    /* At opaque pixels the original and buffered inputs are identical. */
    bool matches = true;
    for (unsigned y = 0; y < INPUT; ++y) {
        for (unsigned x = INPUT / 4; x < INPUT; ++x) {
            size_t i = (y * SIDE + x) * 4;
            if (original[i + 3] < 255)
                continue;
            matches = matches && abs((int)reference[i] - actual[i]) <= 1 &&
                      abs((int)reference[i + 1] - actual[i + 1]) <= 1 &&
                      abs((int)reference[i + 2] - actual[i + 2]) <= 1 &&
                      reference[i + 3] == actual[i + 3];
        }
    }
    check(matches, "zero-radius Glow matches nine-sample output on opaque pixels");
    remove_filter(source, filter);
    obs_data_release(settings);
}

static void test_glow_blur_quality(obs_source_t *source, bool compare_only)
{
    obs_data_t *glow = obs_data_create();
    obs_data_t *blur = obs_data_create();
    obs_data_set_double(glow, "intensity", 2.0);
    obs_data_set_double(glow, "radius", 0.0);
    obs_source_t *filter = add_filter(source, "mkfx_glow", glow);
    check(filter && obs_obj_get_data(filter), "create high-intensity Glow");
    check(render_pixels(source, actual), "render high-intensity Glow");
    int shade = actual[(3 * SIDE + 8) * 4];
    int highlight = actual[(3 * SIDE + 24) * 4];
    printf("Glow 2.0, gray 180 / 212: %d / %d\n", shade, highlight);
    if (!compare_only)
        check(shade > 180 && highlight > shade && highlight < 255, "Glow keeps distinct boosted highlights");
    remove_filter(source, filter);

    obs_data_set_double(blur, "p0", 8.0);
    filter = add_filter(source, "mkfx_blur", blur);
    check(filter && obs_obj_get_data(filter), "create wide Blur");
    check(render_pixels(source, actual), "render wide Blur");
    int inner_alpha = actual[(28 * SIDE + 11) * 4 + 3];
    int outer_alpha = actual[(28 * SIDE + 8) * 4 + 3];
    printf("Blur radius 8, inner / outer alpha: %d / %d\n", inner_alpha, outer_alpha);
    if (!compare_only)
        check(outer_alpha > 0 && inner_alpha > outer_alpha, "wide Blur fills its middle and has a fading tail");
    remove_filter(source, filter);

    obs_data_set_double(blur, "p0", 2.0);
    obs_data_set_double(glow, "radius", 3.0);
    const char *orders[][2] = {{"mkfx_glow", "mkfx_blur"}, {"mkfx_blur", "mkfx_glow"}};
    for (size_t order = 0; order < 2; ++order) {
        obs_source_t *first = add_filter(source, orders[order][0], order == 0 ? glow : blur);
        obs_source_t *second = add_filter(source, orders[order][1], order == 0 ? blur : glow);
        check(first && second, "create Glow/Blur chain");
        check(render_pixels(source, actual), "render Glow/Blur chain");
        const uint8_t *edge = actual + (14 * SIDE + 15) * 4;
        printf("%s + %s, edge RGBA: %u %u %u %u\n", orders[order][0], orders[order][1],
               (unsigned)edge[0], (unsigned)edge[1], (unsigned)edge[2], (unsigned)edge[3]);
        if (!compare_only) {
            check(edge[0] == 0 && edge[1] == 0, "Glow/Blur does not spread hidden red");
            check(abs((int)edge[3] - 32) <= 1 && abs((int)edge[2] - edge[3]) <= 1,
                  "Glow/Blur keeps blue proportional to coverage in either order");
        }
        remove_filter(source, second);
        remove_filter(source, first);
    }
    obs_data_release(blur);
    obs_data_release(glow);
}

static void test_fsr_alpha_quality(obs_source_t *source, bool compare_only)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "scale", 1.25);
    obs_data_set_int(settings, "algorithm", 4);
    obs_source_t *upscale = add_filter(source, "mkfx_upscale", settings);
    check(upscale && obs_obj_get_data(upscale), "create protected EASU");
    check(wait_size(source, SCALED), "EASU reports scaled dimensions");
    check(render_pixels(source, actual), "render protected EASU");
    const size_t edge = (17 * SIDE + 19) * 4;
    const size_t partial = (17 * SIDE + 24) * 4;
    printf("EASU edge and interior, blue/alpha: %u/%u %u/%u\n",
           (unsigned)actual[edge + 2], (unsigned)actual[edge + 3],
           (unsigned)actual[partial + 2], (unsigned)actual[partial + 3]);
    if (!compare_only) {
        check(abs((int)actual[edge + 3] - 13) <= 1 && actual[edge] == 0 && actual[edge + 1] == 0 &&
                  abs((int)actual[edge + 2] - actual[edge + 3]) <= 1,
              "EASU interpolates coverage and premultiplied blue at the transparent edge");
    }

    obs_source_t *rcas = add_filter(source, "mkfx_fsr_rcas", NULL);
    check(rcas && obs_obj_get_data(rcas), "create protected RCAS after EASU");
    check(wait_size(source, SCALED), "EASU/RCAS retains scaled dimensions");
    os_sleep_ms(35);
    check(render_pixels(source, actual), "render protected EASU/RCAS");
    printf("EASU + RCAS edge and interior, blue/alpha: %u/%u %u/%u\n",
           (unsigned)actual[edge + 2], (unsigned)actual[edge + 3],
           (unsigned)actual[partial + 2], (unsigned)actual[partial + 3]);
    if (!compare_only) {
        check(actual[edge] == 0 && actual[edge + 1] == 0 &&
                  abs((int)actual[edge + 3] - 13) <= 1 &&
                  abs((int)actual[edge + 2] - actual[edge + 3]) <= 1,
              "RCAS does not darken the protected edge after EASU");
        check(actual[partial + 2] == 128 && actual[partial + 3] == 128,
              "EASU/RCAS does not apply alpha twice to semitransparent blue");
    }
    remove_filter(source, rcas);
    remove_filter(source, upscale);
    obs_data_release(settings);
}

static bool bounded_by_alpha(const uint8_t *pixels)
{
    for (size_t i = 0; i < BYTES; i += 4) {
        if (pixels[i] > pixels[i + 3] || pixels[i + 1] > pixels[i + 3] || pixels[i + 2] > pixels[i + 3])
            return false;
    }
    return true;
}

static void test_opt_out_and_resamplers(obs_source_t *source)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "scale", 1.25);
    obs_data_set_bool(settings, "protect_alpha", false);
    for (int algorithm = 0; algorithm <= 4; ++algorithm) {
        obs_data_set_int(settings, "algorithm", algorithm);
        obs_source_t *upscale = add_filter(source, "mkfx_upscale", settings);
        check(upscale && obs_obj_get_data(upscale), "create an Upscaling mode");
        check(wait_size(source, SCALED), "Upscaling mode keeps the scale");
        check(render_pixels(source, actual), "render an Upscaling mode");
        check(actual[(17 * SIDE + 24) * 4 + 3] == 128 && bounded_by_alpha(actual),
              "Upscaling keeps coverage and never emits RGB above alpha");
        if (algorithm == 4) {
            obs_data_t *sharpness = obs_data_create();
            obs_data_set_double(sharpness, "sharpness_percent", 100.0);
            obs_data_set_bool(sharpness, "protect_alpha", false);
            obs_source_t *rcas = add_filter(source, "mkfx_fsr_rcas", sharpness);
            check(rcas && obs_obj_get_data(rcas), "create RCAS with alpha guard disabled");
            check(render_pixels(source, reference), "render both FSR stages with alpha guard disabled");
            bool alpha_matches = true;
            for (size_t i = 3; i < BYTES; i += 4)
                alpha_matches = alpha_matches && reference[i] == actual[i];
            check(alpha_matches && bounded_by_alpha(reference),
                  "unprotected RCAS sharpens within the original alpha coverage");
            remove_filter(source, rcas);
            obs_data_release(sharpness);
        }
        remove_filter(source, upscale);
    }
    obs_data_release(settings);
}

static void test_color_partial_alpha(obs_source_t *source)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "p2", 0.25);
    obs_source_t *color = add_filter(source, "mkfx_color", settings);
    check(color && obs_obj_get_data(color), "create Color with added brightness");
    check(render_pixels(source, actual), "render brightness with partial alpha");
    const uint8_t *blue = actual + (14 * SIDE + 24) * 4;
    const uint8_t *transparent = actual + (14 * SIDE + 4) * 4;
    check(abs((int)blue[0] - 32) <= 1 && abs((int)blue[1] - 32) <= 1 &&
              blue[2] == 128 && blue[3] == 128,
          "Color applies brightness before premultiplying semitransparent pixels");
    check(!transparent[0] && !transparent[1] && !transparent[2] && !transparent[3],
          "Color brightness leaves fully transparent pixels clear");
    remove_filter(source, color);
    obs_data_release(settings);
}

static void test_filter_quality(obs_source_t *source, bool compare_only)
{
    check(make_quality_pattern(), "create the filter quality fixture");
    test_glow_blur_quality(source, compare_only);
    test_fsr_alpha_quality(source, compare_only);
    if (!compare_only) {
        test_opt_out_and_resamplers(source);
        test_color_partial_alpha(source);
    }
    check(make_pattern(), "restore the original fixture");
}

static void test_upscale_and_rcas(obs_source_t *source, obs_data_t *input)
{
    obs_data_t *scale = obs_data_create();
    obs_data_set_double(scale, "scale", 1.25);
    obs_data_set_int(scale, "algorithm", 4);
    obs_source_t *upscale = add_filter(source, "mkfx_upscale", scale);
    obs_data_t *settings = obs_data_create();
    obs_data_set_double(settings, "sharpness_stops", 1.0);
    obs_source_t *rcas = add_filter(source, "mkfx_fsr_rcas", settings);
    check(upscale && obs_obj_get_data(upscale), "create EASU");
    check(rcas && obs_obj_get_data(rcas), "create RCAS with legacy settings");
    if (rcas) {
        obs_data_t *saved = obs_save_source(rcas);
        obs_data_t *migrated = obs_data_get_obj(saved, "settings");
        check(obs_data_has_user_value(migrated, "sharpness_percent") &&
              obs_data_get_double(migrated, "sharpness_percent") == 50.0,
              "persist migrated RCAS settings");
        obs_data_release(migrated);
        obs_data_release(saved);
    }
    check(wait_size(source, SCALED), "EASU + RCAS dimensions");
    check(render_pixels(source, actual), "render EASU + RCAS");
    check(actual[(20 * SIDE + 4) * 4 + 3] == 0, "transparent border after EASU + RCAS");
    check(actual[(20 * SIDE + 24) * 4 + 3] == 255, "opaque interior after EASU + RCAS");
    check(actual[(20 * SIDE + 36) * 4 + 3] == 255, "EASU reaches scaled extent");
    check(actual[(20 * SIDE + 42) * 4 + 3] == 0, "EASU stays within scaled extent");

    obs_data_set_int(input, "side", 0);
    obs_source_update(source, input);
    check(wait_size(source, 0), "zero-size input propagated through the filter chain");
    check(render_pixels(source, actual), "render zero-size input");
    check(actual[(20 * SIDE + 24) * 4 + 3] == 0, "zero-size frame stays clear");

    obs_data_set_int(input, "side", RESIZED);
    obs_source_update(source, input);
    check(wait_size(source, 60), "resized source dimensions reach RCAS");
    check(render_pixels(source, actual), "render resized EASU + RCAS");
    check(actual[(32 * SIDE + 56) * 4 + 3] == 255, "resized frame is visible");

    remove_filter(source, rcas);
    remove_filter(source, upscale);
    obs_data_release(settings);
    obs_data_release(scale);
    check(wait_size(source, RESIZED), "remove and restore input dimensions");
}

int main(int argc, char **argv)
{
    const bool invalid_shaders = argc == 5 && !strcmp(argv[4], "invalid-shaders");
    const bool quality_reference = argc == 5 && !strcmp(argv[4], "quality-reference");
    if (argc != 6 && !invalid_shaders && !quality_reference)
        return 1;
    char graphics[4096];
    snprintf(graphics, sizeof(graphics), "%s/bin/64bit/libobs-d3d11.dll", argv[3]);
    if (!obs_startup("en-US", NULL, NULL))
        return 1;
    struct obs_video_info video = {
        .graphics_module = graphics, .fps_num = 60, .fps_den = 1,
        .base_width = SIDE, .base_height = SIDE, .output_width = SIDE, .output_height = SIDE,
        .output_format = VIDEO_FORMAT_RGBA, .colorspace = VIDEO_CS_SRGB,
        .range = VIDEO_RANGE_FULL, .scale_type = OBS_SCALE_DISABLE
    };
    int status = obs_reset_video(&video);
    if (status != OBS_VIDEO_SUCCESS) {
        fprintf(stderr, "OBS D3D11 video initialization returned %d\n", status);
        obs_shutdown();
        return status == OBS_VIDEO_NOT_SUPPORTED ? 77 : 1;
    }
    obs_module_t *module = NULL;
    if (obs_open_module(&module, argv[1], argv[2]) != MODULE_SUCCESS ||
        !obs_init_module(module) || !make_pattern()) {
        obs_shutdown();
        return 1;
    }
    struct obs_source_info input_type = {
        .id = "mkfx_test_input", .type = OBS_SOURCE_TYPE_INPUT,
        .output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW,
        .get_name = pattern_name, .create = pattern_create, .destroy = pattern_destroy,
        .get_width = pattern_side, .get_height = pattern_side, .video_render = pattern_render
    };
    obs_register_source(&input_type);
    obs_data_t *input = obs_data_create();
    obs_data_set_int(input, "side", INPUT);
    obs_source_t *source = obs_source_create_private(input_type.id, "input", input);
    if (source) {
        check(render_pixels(source, original), "render unfiltered fixture");
        check(original[(16 * SIDE + 16) * 4 + 3] == 255, "fixture is visible");
        if (quality_reference) {
            test_filter_quality(source, true);
        } else if (invalid_shaders) {
            test_invalid_shader(source, "mkfx_glow");
            test_invalid_shader(source, "mkfx_fsr_rcas");
            test_invalid_shader(source, "mkfx_upscale");
        } else {
            test_filter_registry(source);
            test_passthrough(source, "mkfx_glow", "intensity");
            test_passthrough(source, "mkfx_blur", "p0");
            test_passthrough(source, "mkfx_blur", "p1");
            test_passthrough(source, "mkfx_sharpen", "strength");
            test_passthrough(source, "mkfx_rgb_split", "mix");
            test_passthrough(source, "mkfx_fsr_rcas", "sharpness_percent");
            test_passthrough(source, "mkfx_upscale", "scale");
            test_passthrough(source, "mkfx_color", "p2");
            test_glow_center(source, argv[2]);
            test_filter_quality(source, false);
            test_color_black_level(source);
            char missing[4096];
            snprintf(missing, sizeof(missing), "%s.missing", argv[4]);
            test_lut(source, argv[4], 100.0, argv[5]);
            test_lut(source, argv[4], 50.0, missing);
            test_lut(source, argv[4], 0.0, NULL);
            test_upscale_and_rcas(source, input);
        }
        obs_source_release(source);
    } else {
        check(false, "create input");
    }
    obs_data_release(input);
    obs_wait_for_destroy_queue();
    obs_enter_graphics();
    gs_texture_destroy(pattern);
    obs_leave_graphics();
    obs_shutdown();
    if (!failures && !quality_reference) {
        puts(invalid_shaders ? "OBS D3D11 preserved the input with missing and incomplete shaders"
                            : "OBS D3D11 rendered 23 filters, 3D LUT, passthroughs and the EASU/RCAS chain");
    }
    return failures ? 1 : 0;
}
