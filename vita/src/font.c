// Fonts: Murecho Medium and ExtraBold (SIL OFL), baked once into one 8-bit atlas.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb/stb_truetype.h"

#define ATLAS_W 2048
#define ATLAS_H 1024

static uint8_t *sAtlas;
static const struct { int file; float px; } SPEC[F_COUNT] = {
  { 0, 17 }, { 0, 20 }, { 1, 24 }, { 1, 34 }, { 1, 20 }, { 1, 28 }, { 1, 46 }, { 1, 62 }, { 0, 13 },
};
static const char *FILES[2] = { "fonts/Murecho-Medium.ttf", "fonts/Murecho-ExtraBold.ttf" };

// code point ranges: ASCII, Latin-1, and a few symbols
static const int RANGES[][2] = { { 32, 95 }, { 160, 96 }, { 0x2013, 2 }, { 0x2018, 7 }, { 0x2022, 1 }, { 0x2026, 1 }, { 0x20ac, 1 }, { 0x2190, 4 }, { 0x2212, 1 }, { 0x221e, 1 }, { 0x25b2, 1 }, { 0x25b6, 1 }, { 0x25ba, 1 }, { 0x25bc, 1 }, { 0x25c0, 1 }, { 0x25c4, 1 }, { 0x2605, 1 }, { 0x2713, 1 } };
#define NRANGES (int)(sizeof RANGES / sizeof RANGES[0])

static stbtt_packedchar sChars[F_COUNT][NRANGES][96];
static int sAscent[F_COUNT], sHeight[F_COUNT];

static unsigned char *read_file(const char *p) {
  FILE *f = fopen(p, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *b = malloc((size_t)n);
  if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
  fclose(f);
  return b;
}

int font_init(const char *dataDir) {
  unsigned char *ttf[2];
  for (int i = 0; i < 2; i++) {
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dataDir, FILES[i]);
    ttf[i] = read_file(p);
    if (!ttf[i]) return -1;
  }
  sAtlas = calloc(ATLAS_W, ATLAS_H);
  stbtt_pack_context pc;
  if (!stbtt_PackBegin(&pc, sAtlas, ATLAS_W, ATLAS_H, 0, 1, NULL)) return -2;
  for (int f = 0; f < F_COUNT; f++) {
    stbtt_pack_range r[NRANGES];
    for (int k = 0; k < NRANGES; k++) {
      memset(&r[k], 0, sizeof r[k]);
      r[k].font_size = SPEC[f].px;
      r[k].first_unicode_codepoint_in_range = RANGES[k][0];
      r[k].num_chars = RANGES[k][1];
      r[k].chardata_for_range = sChars[f][k];
    }
    stbtt_PackSetOversampling(&pc, 1, 1);
    if (!stbtt_PackFontRanges(&pc, ttf[SPEC[f].file], 0, r, NRANGES)) return -3;
    stbtt_fontinfo info;
    stbtt_InitFont(&info, ttf[SPEC[f].file], 0);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    float s = stbtt_ScaleForPixelHeight(&info, SPEC[f].px);
    sAscent[f] = (int)(asc * s + 0.5f);
    sHeight[f] = (int)((asc - desc) * s + 0.5f);
  }
  stbtt_PackEnd(&pc);
  free(ttf[0]);
  free(ttf[1]);
  return 0;
}

const uint8_t *font_atlas(int *w, int *h) { *w = ATLAS_W; *h = ATLAS_H; return sAtlas; }
int font_height(int font) { return sHeight[font]; }

static int next_cp(const char **s) {
  const unsigned char *p = (const unsigned char *)*s;
  int c = *p++;
  if (c >= 0xf0) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
  else if (c >= 0xe0) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
  else if (c >= 0xc0) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
  *s = (const char *)p;
  return c;
}

static const stbtt_packedchar *glyph(int font, int cp) {
  for (int k = 0; k < NRANGES; k++)
    if (cp >= RANGES[k][0] && cp < RANGES[k][0] + RANGES[k][1]) return &sChars[font][k][cp - RANGES[k][0]];
  return &sChars[font][0]['?' - 32];
}

float text_width(int font, const char *s) {
  if (!sAtlas) return 0;
  float w = 0;
  while (*s) w += glyph(font, next_cp(&s))->xadvance;
  return w;
}

float d_text(int font, float x, float y, int align, uint32_t c, const char *s) {
  if (!sAtlas || !*s) return 0;
  float w = text_width(font, s);
  if (align == AL_CENTER) x -= w * 0.5f;
  else if (align == AL_RIGHT) x -= w;
  x = (float)(int)(x + 0.5f);
  float base = (float)(int)(y + 0.5f) + sAscent[font];
  int n = 0;
  for (const char *p = s; *p;) { next_cp(&p); n++; }
  TVert *v = dl_text_tris(n * 6, c);
  if (!v) return w;
  int used = 0;
  while (*s) {
    const stbtt_packedchar *g = glyph(font, next_cp(&s));
    float x0 = x + g->xoff, y0 = base + g->yoff, x1 = x + g->xoff2, y1 = base + g->yoff2;
    float u0 = g->x0 / (float)ATLAS_W, v0 = g->y0 / (float)ATLAS_H, u1 = g->x1 / (float)ATLAS_W, v1 = g->y1 / (float)ATLAS_H;
    TVert q[6] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x1, y1, u1, v1 },
                   { x0, y0, u0, v0 }, { x1, y1, u1, v1 }, { x0, y1, u0, v1 } };
    memcpy(v + used, q, sizeof q);
    used += 6;
    x += g->xadvance;
  }
  return w;
}
