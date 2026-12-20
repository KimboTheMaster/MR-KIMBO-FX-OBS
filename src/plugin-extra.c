/* SPDX-License-Identifier: GPL-2.0-or-later
 * MR KIMBO FX 0.4.3 - extra native filters.
 * Shared GPU filter implementation with independent IDs and settings.
 */
#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <stdint.h>
#include "filter-effect.h"
struct ctl { const char *label; double low,high,step,def; };
struct spec { const char *path,*name; int n,colors; struct ctl c[4]; const char *labels[2]; uint32_t defaults[2]; };
static const char *keys[]={"p0","p1","p2","p3"};
static const char *ckeys[]={"color1","color2"};
enum { BLUR_INDEX = 0, COLOR_INDEX = 2 };
static const struct spec specs[]={
 {"effects/mkfx-blur.effect","MR. KIMBO FX | Blur",2,0,
  {{"Radio (px)",0,12,0.25,2},{"Mezcla",0,1,0.05,1}},
  {},
  {}},
 {"effects/mkfx-fisheye.effect","MR. KIMBO FX | Ojo de pez",2,0,
  {{"Distorsion",-1,1,0.05,0.3},{"Zoom",0.5,2,0.05,1}},
  {},
  {}},
 {"effects/mkfx-color.effect","MR. KIMBO FX | Color",4,0,
  {{"Saturacion",0,2,0.05,1},{"Contraste",0,2,0.05,1},{"Brillo",-1,1,0.05,0},{"Gamma",0.5,2,0.05,1}},
  {},
  {}},
 {"effects/mkfx-perspective.effect","MR. KIMBO FX | Perspectiva 2.5D",4,0,
  {{"Inclinacion horizontal",-0.6,0.6,0.02,0},{"Inclinacion vertical",-0.6,0.6,0.02,0},{"Zoom",0.5,1.5,0.05,1},{"Rotacion (grados)",-45,45,1,0}},
  {},
  {}},
 {"effects/mkfx-posterize.effect","MR. KIMBO FX | Posterizacion",2,0,
  {{"Niveles",2,32,1,8},{"Mezcla",0,1,0.05,1}},
  {},
  {}},
 {"effects/mkfx-duotone.effect","MR. KIMBO FX | Duotono",2,2,
  {{"Mezcla",0,1,0.05,1},{"Contraste",0.5,2,0.05,1}},
  {"Color oscuro","Color claro"},
  {0xFF28203D,0xFFFFAA55}},
 {"effects/mkfx-vignette.effect","MR. KIMBO FX | Vineta",3,0,
  {{"Intensidad",0,1,0.05,0.5},{"Radio",0.1,1.5,0.05,0.8},{"Suavidad",0.01,1,0.05,0.45}},
  {},
  {}},
 {"effects/mkfx-pixelate.effect","MR. KIMBO FX | Pixelado",2,0,
  {{"Tamano pixel",1,50,1,8},{"Mezcla",0,1,0.05,1}},
  {},
  {}},
 {"effects/mkfx-vhs.effect","MR. KIMBO FX | VHS",4,0,
  {{"Lineas",0,1,0.05,0.3},{"RGB (px)",0,8,0.25,2},{"Ruido",0,1,0.05,0.15},{"Velocidad",0,5,0.1,1}},
  {},
  {}},
 {"effects/mkfx-corners.effect","MR. KIMBO FX | Esquinas redondeadas",3,0,
  {{"Radio (px)",0,150,1,25},{"Suavidad",0.1,30,0.5,2},{"Margen (px)",0,50,1,0}},
  {},
  {}},
 {"effects/mkfx-crt.effect","MR. KIMBO FX | CRT",4,0,{{"Curvatura",0,0.5,0.025,0.15},{"Lineas",0,1,0.05,0.35},{"Vineta",0,1,0.05,0.25},{"RGB (px)",0,5,0.25,1}},{"",""},{0,0}},
 {"effects/mkfx-scanlines.effect","MR. KIMBO FX | Lineas de escaneo",4,0,{{"Intensidad",0,1,0.05,0.35},{"Separacion (px)",1,8,0.5,3},{"Velocidad",0,10,0.5,0},{"Grosor",0.1,0.9,0.05,0.5}},{"",""},{0,0}},
 {"effects/mkfx-noise.effect","MR. KIMBO FX | Ruido / Grain",4,0,{{"Cantidad",0,1,0.05,0.2},{"Velocidad",0,10,0.5,2},{"Tamano",1,20,1,2},{"Monocromatico",0,1,1,1}},{"",""},{0,0}},
 {"effects/mkfx-wave.effect","MR. KIMBO FX | Distorsion de ondas",4,0,{{"Amplitud (px)",0,30,1,5},{"Frecuencia",0.5,30,0.5,8},{"Velocidad",0,10,0.5,2},{"Eje vertical",0,1,1,0}},{"",""},{0,0}},
 {"effects/mkfx-edges.effect","MR. KIMBO FX | Deteccion de bordes",3,0,{{"Intensidad",0,3,0.1,1},{"Umbral",0,1,0.05,0.1},{"Mezcla",0,1,0.05,1}},{"",""},{0,0}},
 {"effects/mkfx-emboss.effect","MR. KIMBO FX | Relieve / Emboss",3,0,{{"Intensidad",0,2,0.1,0.8},{"Radio (px)",0.5,5,0.5,1},{"Mezcla",0,1,0.05,1}},{"",""},{0,0}},
};
struct filter {
  obs_source_t *src; gs_effect_t *fx; gs_eparam_t *p[4],*cp[2],*texel,*time;
  int index; float v[4],elapsed; struct vec4 colors[2];
};
static void update(void *data,obs_data_t *settings) {
  struct filter *f=data;
  const struct spec *s=&specs[f->index];
  for(int i=0;i<s->n;++i) f->v[i]=(float)obs_data_get_double(settings,keys[i]);
  for(int i=0;i<s->colors;++i) {
    vec4_from_rgba(&f->colors[i],(uint32_t)obs_data_get_int(settings,ckeys[i]));
    f->colors[i].w=1.0f;
  }
}
static void destroy(void *data) {
  struct filter *f=data; if(!f) return;
  if(f->fx) { obs_enter_graphics(); gs_effect_destroy(f->fx); obs_leave_graphics(); }
  bfree(f);
}
static void *create(obs_data_t *settings,obs_source_t *source,int index,bool animated) {
  struct filter *f=bzalloc(sizeof(*f)); f->src=source; f->index=index;
  const struct spec *s=&specs[index];
  obs_enter_graphics();
  f->fx=mkfx_load_effect(s->path);
  bool valid=f->fx!=NULL;
  if(f->fx) {
    f->texel=mkfx_effect_param(f->fx,"texel_size",GS_SHADER_PARAM_VEC2);
    if(animated)
      f->time=mkfx_effect_param(f->fx,"elapsed",GS_SHADER_PARAM_FLOAT);
    valid=f->texel && (!animated || f->time) &&
          (index!=BLUR_INDEX || mkfx_effect_has_pass(f->fx,"DrawWide"));
    for(int i=0;i<s->n;++i) {
      f->p[i]=mkfx_effect_param(f->fx,keys[i],GS_SHADER_PARAM_FLOAT);
      valid=valid && f->p[i];
    }
    for(int i=0;i<s->colors;++i) {
      f->cp[i]=mkfx_effect_param(f->fx,ckeys[i],GS_SHADER_PARAM_VEC4);
      valid=valid && f->cp[i];
    }
  }
  obs_leave_graphics();
  if(!valid) {
    if(f->fx)
      blog(LOG_ERROR,"[MKFX] Missing or invalid uniforms in %s",s->path);
    destroy(f);
    return NULL;
  }
  update(f,settings); return f;
}
static void tick(void *data,float seconds) {
  struct filter *f=data;
  f->elapsed+=seconds;
  if(f->elapsed>10000.0f) f->elapsed=0.0f;
}
static void render(void *data,gs_effect_t *unused) {
  (void)unused;
  struct filter *f=data;
  obs_source_t *target=obs_filter_get_target(f->src);
  if(!target || !obs_filter_get_parent(f->src))
    return;
  const uint32_t width=obs_source_get_base_width(target);
  const uint32_t height=obs_source_get_base_height(target);
  const bool blur_neutral=f->index==BLUR_INDEX && (f->v[0]==0.0f || f->v[1]<=0.0f);
  const bool color_neutral=f->index==COLOR_INDEX && f->v[0]==1.0f && f->v[1]==1.0f &&
                           f->v[2]==0.0f && f->v[3]==1.0f;
  if(!width || !height || blur_neutral || color_neutral) {
    obs_source_skip_video_filter(f->src); return;
  }
  if(!obs_source_process_filter_begin(f->src,GS_RGBA,OBS_NO_DIRECT_RENDERING)) return;
  struct vec2 ts; vec2_set(&ts,1.0f/(float)width,1.0f/(float)height);
  gs_effect_set_vec2(f->texel,&ts);
  if(f->time) gs_effect_set_float(f->time,f->elapsed);
  const struct spec *s=&specs[f->index];
  for(int i=0;i<s->n;++i) gs_effect_set_float(f->p[i],f->v[i]);
  for(int i=0;i<s->colors;++i) gs_effect_set_vec4(f->cp[i],&f->colors[i]);
  if(f->index==BLUR_INDEX) {
    const char *technique=f->v[0]>2.0f ? "DrawWide" : "Draw";
    mkfx_end_premultiplied(f->src,f->fx,width,height,technique);
  } else if(f->index==COLOR_INDEX) {
    mkfx_end_premultiplied(f->src,f->fx,width,height,"Draw");
  } else {
    obs_source_process_filter_end(f->src,f->fx,width,height);
  }
}
static obs_properties_t *props(int idx) {
  const struct spec *s=&specs[idx]; obs_properties_t *p=obs_properties_create();
  for(int i=0;i<s->n;++i) obs_properties_add_float_slider(p,keys[i],s->c[i].label,s->c[i].low,s->c[i].high,s->c[i].step);
  for(int i=0;i<s->colors;++i) obs_properties_add_color(p,ckeys[i],s->labels[i]);
  return p;
}
static void defaults(obs_data_t *data,int idx) {
  const struct spec *s=&specs[idx];
  for(int i=0;i<s->n;++i) obs_data_set_default_double(data,keys[i],s->c[i].def);
  for(int i=0;i<s->colors;++i) obs_data_set_default_int(data,ckeys[i],s->defaults[i]);
}
static const char *name_blur(void *unused) { (void)unused; return specs[0].name; }
static void *create_blur(obs_data_t *s,obs_source_t *src) { return create(s,src,BLUR_INDEX,false); }
static obs_properties_t *props_blur(void *unused) { (void)unused; return props(0); }
static void defaults_blur(obs_data_t *s) { defaults(s,0); }
static struct obs_source_info info_blur={
 .id="mkfx_blur",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_blur,.create=create_blur,.destroy=destroy,
 .update=update,.get_properties=props_blur,.get_defaults=defaults_blur,
 .video_render=render
};
static const char *name_fisheye(void *unused) { (void)unused; return specs[1].name; }
static void *create_fisheye(obs_data_t *s,obs_source_t *src) { return create(s,src,1,false); }
static obs_properties_t *props_fisheye(void *unused) { (void)unused; return props(1); }
static void defaults_fisheye(obs_data_t *s) { defaults(s,1); }
static struct obs_source_info info_fisheye={
 .id="mkfx_fisheye",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_fisheye,.create=create_fisheye,.destroy=destroy,
 .update=update,.get_properties=props_fisheye,.get_defaults=defaults_fisheye,
 .video_render=render
};
static const char *name_color(void *unused) { (void)unused; return specs[2].name; }
static void *create_color(obs_data_t *s,obs_source_t *src) { return create(s,src,COLOR_INDEX,false); }
static obs_properties_t *props_color(void *unused) { (void)unused; return props(2); }
static void defaults_color(obs_data_t *s) { defaults(s,2); }
static struct obs_source_info info_color={
 .id="mkfx_color",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_color,.create=create_color,.destroy=destroy,
 .update=update,.get_properties=props_color,.get_defaults=defaults_color,
 .video_render=render
};
static const char *name_perspective(void *unused) { (void)unused; return specs[3].name; }
static void *create_perspective(obs_data_t *s,obs_source_t *src) { return create(s,src,3,false); }
static obs_properties_t *props_perspective(void *unused) { (void)unused; return props(3); }
static void defaults_perspective(obs_data_t *s) { defaults(s,3); }
static struct obs_source_info info_perspective={
 .id="mkfx_perspective",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_perspective,.create=create_perspective,.destroy=destroy,
 .update=update,.get_properties=props_perspective,.get_defaults=defaults_perspective,
 .video_render=render
};
static const char *name_posterize(void *unused) { (void)unused; return specs[4].name; }
static void *create_posterize(obs_data_t *s,obs_source_t *src) { return create(s,src,4,false); }
static obs_properties_t *props_posterize(void *unused) { (void)unused; return props(4); }
static void defaults_posterize(obs_data_t *s) { defaults(s,4); }
static struct obs_source_info info_posterize={
 .id="mkfx_posterize",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_posterize,.create=create_posterize,.destroy=destroy,
 .update=update,.get_properties=props_posterize,.get_defaults=defaults_posterize,
 .video_render=render
};
static const char *name_duotone(void *unused) { (void)unused; return specs[5].name; }
static void *create_duotone(obs_data_t *s,obs_source_t *src) { return create(s,src,5,false); }
static obs_properties_t *props_duotone(void *unused) { (void)unused; return props(5); }
static void defaults_duotone(obs_data_t *s) { defaults(s,5); }
static struct obs_source_info info_duotone={
 .id="mkfx_duotone",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_duotone,.create=create_duotone,.destroy=destroy,
 .update=update,.get_properties=props_duotone,.get_defaults=defaults_duotone,
 .video_render=render
};
static const char *name_vignette(void *unused) { (void)unused; return specs[6].name; }
static void *create_vignette(obs_data_t *s,obs_source_t *src) { return create(s,src,6,false); }
static obs_properties_t *props_vignette(void *unused) { (void)unused; return props(6); }
static void defaults_vignette(obs_data_t *s) { defaults(s,6); }
static struct obs_source_info info_vignette={
 .id="mkfx_vignette",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_vignette,.create=create_vignette,.destroy=destroy,
 .update=update,.get_properties=props_vignette,.get_defaults=defaults_vignette,
 .video_render=render
};
static const char *name_pixelate(void *unused) { (void)unused; return specs[7].name; }
static void *create_pixelate(obs_data_t *s,obs_source_t *src) { return create(s,src,7,false); }
static obs_properties_t *props_pixelate(void *unused) { (void)unused; return props(7); }
static void defaults_pixelate(obs_data_t *s) { defaults(s,7); }
static struct obs_source_info info_pixelate={
 .id="mkfx_pixelate",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_pixelate,.create=create_pixelate,.destroy=destroy,
 .update=update,.get_properties=props_pixelate,.get_defaults=defaults_pixelate,
 .video_render=render
};
static const char *name_vhs(void *unused) { (void)unused; return specs[8].name; }
static void *create_vhs(obs_data_t *s,obs_source_t *src) { return create(s,src,8,true); }
static obs_properties_t *props_vhs(void *unused) { (void)unused; return props(8); }
static void defaults_vhs(obs_data_t *s) { defaults(s,8); }
static struct obs_source_info info_vhs={
 .id="mkfx_vhs",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_vhs,.create=create_vhs,.destroy=destroy,
 .update=update,.get_properties=props_vhs,.get_defaults=defaults_vhs,
 .video_tick=tick,.video_render=render
};
static const char *name_corners(void *unused) { (void)unused; return specs[9].name; }
static void *create_corners(obs_data_t *s,obs_source_t *src) { return create(s,src,9,false); }
static obs_properties_t *props_corners(void *unused) { (void)unused; return props(9); }
static void defaults_corners(obs_data_t *s) { defaults(s,9); }
static struct obs_source_info info_corners={
 .id="mkfx_corners",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_corners,.create=create_corners,.destroy=destroy,
 .update=update,.get_properties=props_corners,.get_defaults=defaults_corners,
 .video_render=render
};
static const char *name_crt(void *unused) { (void)unused; return specs[10].name; }
static void *create_crt(obs_data_t *s,obs_source_t *src) { return create(s,src,10,false); }
static obs_properties_t *props_crt(void *unused) { (void)unused; return props(10); }
static void defaults_crt(obs_data_t *s) { defaults(s,10); }
static struct obs_source_info info_crt={
 .id="mkfx_crt",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_crt,.create=create_crt,.destroy=destroy,
 .update=update,.get_properties=props_crt,.get_defaults=defaults_crt,
 .video_render=render
};
static const char *name_scanlines(void *unused) { (void)unused; return specs[11].name; }
static void *create_scanlines(obs_data_t *s,obs_source_t *src) { return create(s,src,11,true); }
static obs_properties_t *props_scanlines(void *unused) { (void)unused; return props(11); }
static void defaults_scanlines(obs_data_t *s) { defaults(s,11); }
static struct obs_source_info info_scanlines={
 .id="mkfx_scanlines",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_scanlines,.create=create_scanlines,.destroy=destroy,
 .update=update,.get_properties=props_scanlines,.get_defaults=defaults_scanlines,
 .video_tick=tick,.video_render=render
};
static const char *name_noise(void *unused) { (void)unused; return specs[12].name; }
static void *create_noise(obs_data_t *s,obs_source_t *src) { return create(s,src,12,true); }
static obs_properties_t *props_noise(void *unused) { (void)unused; return props(12); }
static void defaults_noise(obs_data_t *s) { defaults(s,12); }
static struct obs_source_info info_noise={
 .id="mkfx_noise",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_noise,.create=create_noise,.destroy=destroy,
 .update=update,.get_properties=props_noise,.get_defaults=defaults_noise,
 .video_tick=tick,.video_render=render
};
static const char *name_wave(void *unused) { (void)unused; return specs[13].name; }
static void *create_wave(obs_data_t *s,obs_source_t *src) { return create(s,src,13,true); }
static obs_properties_t *props_wave(void *unused) { (void)unused; return props(13); }
static void defaults_wave(obs_data_t *s) { defaults(s,13); }
static struct obs_source_info info_wave={
 .id="mkfx_wave",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_wave,.create=create_wave,.destroy=destroy,
 .update=update,.get_properties=props_wave,.get_defaults=defaults_wave,
 .video_tick=tick,.video_render=render
};
static const char *name_edges(void *unused) { (void)unused; return specs[14].name; }
static void *create_edges(obs_data_t *s,obs_source_t *src) { return create(s,src,14,false); }
static obs_properties_t *props_edges(void *unused) { (void)unused; return props(14); }
static void defaults_edges(obs_data_t *s) { defaults(s,14); }
static struct obs_source_info info_edges={
 .id="mkfx_edges",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_edges,.create=create_edges,.destroy=destroy,
 .update=update,.get_properties=props_edges,.get_defaults=defaults_edges,
 .video_render=render
};
static const char *name_emboss(void *unused) { (void)unused; return specs[15].name; }
static void *create_emboss(obs_data_t *s,obs_source_t *src) { return create(s,src,15,false); }
static obs_properties_t *props_emboss(void *unused) { (void)unused; return props(15); }
static void defaults_emboss(obs_data_t *s) { defaults(s,15); }
static struct obs_source_info info_emboss={
 .id="mkfx_emboss",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name_emboss,.create=create_emboss,.destroy=destroy,
 .update=update,.get_properties=props_emboss,.get_defaults=defaults_emboss,
 .video_render=render
};
void mkfx_register_extra(void) {
 obs_register_source(&info_blur);
 obs_register_source(&info_fisheye);
 obs_register_source(&info_color);
 obs_register_source(&info_perspective);
 obs_register_source(&info_posterize);
 obs_register_source(&info_duotone);
 obs_register_source(&info_vignette);
 obs_register_source(&info_pixelate);
 obs_register_source(&info_vhs);
 obs_register_source(&info_corners);
  obs_register_source(&info_crt);
 obs_register_source(&info_scanlines);
 obs_register_source(&info_noise);
 obs_register_source(&info_wave);
 obs_register_source(&info_edges);
 obs_register_source(&info_emboss);
}
