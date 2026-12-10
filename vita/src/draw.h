// Draw list: the game builds triangles (colored or text) each frame, and the platform draws them:
// vita2d on the Vita (GPU), a small software rasterizer on the host (tests, screenshots).
// Coordinates are screen pixels (960x544). Colors are 0xAABBGGRR (vita2d's RGBA8 layout).
#pragma once
#include <stdint.h>

#define SCREEN_W 960
#define SCREEN_H 544

static inline uint32_t RGBA(int r, int g, int b, int a) {
  return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}
uint32_t col_alpha(uint32_t c, float a);           // multiply alpha
uint32_t col_mix(uint32_t a, uint32_t b, float t);  // linear blend
uint32_t col_hex(const char *hex);                  // "#rrggbb"

typedef struct { float x, y; uint32_t c; } DVert;
typedef struct { float x, y, u, v; } TVert;
enum { DC_TRIS, DC_TEXT, DC_SPRITE, DC_TEX, DC_CLIP };
typedef struct { int kind, first, count; uint32_t color; int tex; } DCmd;

void dl_begin(void);
DVert *dl_tris(int nverts);                 // triangle list, fill nverts vertices
TVert *dl_text_tris(int nverts, uint32_t c); // textured (font atlas) triangles
TVert *dl_sprite_tris(int nverts, uint32_t c); // RGBA sprite atlas triangles, tinted by c
const DCmd *dl_cmds(int *n);
const DVert *dl_verts(void);
const TVert *dl_tverts(void);

// shapes
void d_rect(float x, float y, float w, float h, uint32_t c);
void d_grad(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
void d_rrect(float x, float y, float w, float h, float r, uint32_t c);
void d_rrect_line(float x, float y, float w, float h, float r, float width, uint32_t c);
void d_disc(float cx, float cy, float r, uint32_t inner, uint32_t outer); // radial gradient, soft edge
void d_glow(float cx, float cy, float r, uint32_t c);                    // soft blob, fades to 0
void d_line(float x0, float y0, float x1, float y1, float w, uint32_t c);
// elliptic arc from angle a0 to a1 (radians, 0 = right, pi/2 = down), stroke width w
void d_arc(float cx, float cy, float rx, float ry, float a0, float a1, float w, uint32_t c, int segs);
void d_ridge(const float *xs, const float *ys, int n, float bottom, uint32_t top, uint32_t bot);
void d_poly(const float *px, const float *py, int n, uint32_t c); // convex-ish (star-shaped from the centroid), soft edge
void d_quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c); // hard edges
void d_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c);

// text: fonts and sizes baked at start-up
enum { F_SMALL, F_BODY, F_HEAD, F_BIG, F_NUM, F_NUMM, F_NUML, F_TITLE, F_TINY, F_COUNT };
enum { AL_LEFT, AL_CENTER, AL_RIGHT };
int font_init(const char *dataDir);
const uint8_t *font_atlas(int *w, int *h);
float d_text(int font, float x, float y, int align, uint32_t c, const char *utf8); // y = top; returns width
float text_width(int font, const char *utf8);
int font_height(int font);
// PlayStation button glyphs drawn as shapes: 'x' cross, 'o' circle, 't' triangle, 's' square
void d_button(char b, float cx, float cy, float r);

// sprites: an RGBA atlas (assets/atlas.raw, ids in atlas.h), drawn centred, scaled and rotated, tinted
int sprites_init(const char *dataDir);
const uint8_t *sprite_atlas(int *w, int *h);
void d_sprite(int id, float cx, float cy, float w, float h, float rot, uint32_t tint);

// dynamic RGBA textures (planet, hourglass): the app writes pixels and marks them dirty, the platform
// uploads dirty textures before drawing. Sampled with nearest filtering (pixel art).
#define MAX_DTEX 4
int dtex_create(int w, int h);              // id or -1
uint8_t *dtex_pixels(int id);               // w*h*4 bytes, RGBA
void dtex_size(int id, int *w, int *h);
void dtex_dirty(int id);
int dtex_take_dirty(int id);                // platform: 1 once after each change
void d_tex(int id, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint);
// sprite from the atlas into a rectangle (top-left), part of the sprite given in 0..1 sprite coords
void d_sprite_rect(int id, float x, float y, float w, float h, uint32_t tint);
// scissor: everything drawn afterwards is clipped to the rectangle, until d_noclip()
void d_clip(int x, int y, int w, int h);
void d_noclip(void);
