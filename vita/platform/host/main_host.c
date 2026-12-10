// Headless host build: runs the app for N frames with scripted input and writes screenshots
// through a small software rasterizer (same draw list the Vita draws with vita2d).
//   littledig_host <frames> <outdir> [script]
// script lines: "<frame> <buttons-hex> [tx ty]" (touch while tx/ty given), buttons stay held.
// env: SHOT=f1,f2,..  SHOT_EVERY=n  DT=seconds per frame (default 1/60)  SAVE=<file> copied to <outdir>/save.bin
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/app.h"
#include "../../src/audio.h"
#include "../../src/draw.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"

static float sFb[SCREEN_H][SCREEN_W][3];
static const uint8_t *sAtlas, *sSprites;
static int sSW, sSH;
static int sAW, sAH;
static void log_line(const char *s) { printf("[app] %s\n", s); }

static inline void unpack(uint32_t c, float *r, float *g, float *b, float *a) {
  *r = (c & 255) / 255.0f; *g = (c >> 8 & 255) / 255.0f; *b = (c >> 16 & 255) / 255.0f; *a = (c >> 24) / 255.0f;
}

static inline void blend(int x, int y, float r, float g, float b, float a) {
  float *p = sFb[y][x];
  p[0] += (r - p[0]) * a; p[1] += (g - p[1]) * a; p[2] += (b - p[2]) * a;
}

static float atlas_at(float u, float v) {
  float x = u * sAW - 0.5f, y = v * sAH - 0.5f;
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = x - x0, fy = y - y0, s = 0;
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 2; i++) {
      int xx = x0 + i, yy = y0 + j;
      if (xx < 0 || yy < 0 || xx >= sAW || yy >= sAH) continue;
      s += sAtlas[yy * sAW + xx] / 255.0f * (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
    }
  return s;
}

static void sprite_at(float u, float v, float out[4]) {
  int x = (int)floorf(u * sSW), y = (int)floorf(v * sSH);
  x = x < 0 ? 0 : x >= sSW ? sSW - 1 : x;
  y = y < 0 ? 0 : y >= sSH ? sSH - 1 : y;
  const uint8_t *p = sSprites + ((size_t)y * sSW + x) * 4;
  for (int k = 0; k < 4; k++) out[k] = p[k] / 255.0f;
}

static int sCurTex, sClipOn, sCx0, sCy0, sCx1, sCy1;
static void dtex_at(float u, float v, float out[4]) {
  int w, h;
  dtex_size(sCurTex, &w, &h);
  const uint8_t *px = dtex_pixels(sCurTex);
  int x = (int)floorf(u * w), y = (int)floorf(v * h);
  x = x < 0 ? 0 : x >= w ? w - 1 : x;
  y = y < 0 ? 0 : y >= h ? h - 1 : y;
  const uint8_t *p = px + ((size_t)y * w + x) * 4;
  for (int k = 0; k < 4; k++) out[k] = p[k] / 255.0f;
}

// one triangle; attributes interpolated barycentrically (sample at pixel centres)
static void raster(const float *xs, const float *ys, const float attr[3][4], int nattr, int text, uint32_t tc) {
  float minx = fminf(xs[0], fminf(xs[1], xs[2])), maxx = fmaxf(xs[0], fmaxf(xs[1], xs[2]));
  float miny = fminf(ys[0], fminf(ys[1], ys[2])), maxy = fmaxf(ys[0], fmaxf(ys[1], ys[2]));
  int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > SCREEN_W) x1 = SCREEN_W;
  if (y1 > SCREEN_H) y1 = SCREEN_H;
  if (sClipOn) {
    if (x0 < sCx0) x0 = sCx0;
    if (y0 < sCy0) y0 = sCy0;
    if (x1 > sCx1) x1 = sCx1;
    if (y1 > sCy1) y1 = sCy1;
  }
  float area = (xs[1] - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (ys[1] - ys[0]);
  if (fabsf(area) < 1e-6f) return;
  float tr, tg, tb, ta;
  unpack(tc, &tr, &tg, &tb, &ta);
  for (int y = y0; y < y1; y++) {
    float py = y + 0.5f;
    for (int x = x0; x < x1; x++) {
      float px = x + 0.5f;
      float w0 = ((xs[1] - px) * (ys[2] - py) - (xs[2] - px) * (ys[1] - py)) / area;
      float w1 = ((xs[2] - px) * (ys[0] - py) - (xs[0] - px) * (ys[2] - py)) / area;
      float w2 = 1 - w0 - w1;
      // top-left-ish fill rule via a tiny bias, keeps shared edges from double blending
      if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
      if ((w0 <= 1e-5f && w0 >= -1e-5f) || (w1 <= 1e-5f && w1 >= -1e-5f) || (w2 <= 1e-5f && w2 >= -1e-5f)) {
        // on an edge: accept only for one side (bias by position)
        if (((x + y) & 1)) continue;
      }
      float a[4];
      for (int k = 0; k < nattr; k++) a[k] = attr[0][k] * w0 + attr[1][k] * w1 + attr[2][k] * w2;
      if (text == 2 || text == 3) {
        float sp[4];
        if (text == 2) sprite_at(a[0], a[1], sp); else dtex_at(a[0], a[1], sp);
        float al = sp[3] * ta;
        if (al > 0) blend(x, y, sp[0] * tr, sp[1] * tg, sp[2] * tb, al);
      } else if (text) {
        float al = atlas_at(a[0], a[1]) * ta;
        if (al > 0) blend(x, y, tr, tg, tb, al);
      } else if (a[3] > 0) blend(x, y, a[0], a[1], a[2], a[3]);
    }
  }
}

static void render(void) {
  sClipOn = 0;
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 0; x < SCREEN_W; x++) sFb[y][x][0] = sFb[y][x][1] = sFb[y][x][2] = 0;
  int n;
  const DCmd *cmds = dl_cmds(&n);
  const DVert *dv = dl_verts();
  const TVert *tv = dl_tverts();
  for (int i = 0; i < n; i++) {
    const DCmd *c = &cmds[i];
    if (c->kind == DC_CLIP) {
      sClipOn = c->color;
      sCx0 = c->first & 0xffff; sCy0 = c->first >> 16;
      sCx1 = sCx0 + (c->count & 0xffff); sCy1 = sCy0 + (c->count >> 16);
      continue;
    }
    for (int t = 0; t < c->count; t += 3) {
      float xs[3], ys[3], at[3][4];
      for (int k = 0; k < 3; k++) {
        if (c->kind == DC_TRIS) {
          const DVert *v = &dv[c->first + t + k];
          xs[k] = v->x; ys[k] = v->y;
          unpack(v->c, &at[k][0], &at[k][1], &at[k][2], &at[k][3]);
        } else {
          const TVert *v = &tv[c->first + t + k];
          xs[k] = v->x; ys[k] = v->y; at[k][0] = v->u; at[k][1] = v->v;
        }
      }
      sCurTex = c->tex;
      raster(xs, ys, at, c->kind == DC_TRIS ? 4 : 2, c->kind == DC_TEXT ? 1 : c->kind == DC_SPRITE ? 2 : c->kind == DC_TEX ? 3 : 0, c->color);
    }
  }
}

static void shot(const char *dir, int frame) {
  static uint8_t img[SCREEN_H * SCREEN_W * 3];
  render();
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 0; x < SCREEN_W; x++)
      for (int k = 0; k < 3; k++) {
        float v = sFb[y][x][k];
        img[(y * SCREEN_W + x) * 3 + k] = (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5f);
      }
  char p[600];
  snprintf(p, sizeof p, "%s/shot_%06d.png", dir, frame);
  stbi_write_png(p, SCREEN_W, SCREEN_H, 3, img, SCREEN_W * 3);
  printf("shot %s\n", p);
}

typedef struct { int frame; unsigned keys; int touch; float tx, ty; } Line;
static Line sScript[8192];
static int sNScript;

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: %s <frames> <outdir> [script]\n", argv[0]); return 1; }
  int frames = atoi(argv[1]);
  const char *out = argv[2];
  if (argc > 3) {
    FILE *f = fopen(argv[3], "r");
    char line[256];
    while (f && fgets(line, sizeof line, f) && sNScript < 8192) {
      Line l = { 0 };
      int n = sscanf(line, "%d %x %f %f", &l.frame, &l.keys, &l.tx, &l.ty);
      if (line[0] == '#') continue;
      if (n < 2) continue;
      l.touch = n >= 4;
      sScript[sNScript++] = l;
    }
    if (f) fclose(f);
  }
  const char *e;
  double dt = (e = getenv("DT")) ? atof(e) : 1.0 / 60;
  if ((e = getenv("SAVE"))) {
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "cp '%s' '%s/save.bin'", e, out);
    if (system(cmd) != 0) fprintf(stderr, "SAVE copy failed\n");
  }
  int every = (e = getenv("SHOT_EVERY")) ? atoi(e) : 0;
  const char *shots = getenv("SHOT");

  audio_init("assets", NULL, NULL);
  AppConfig cfg = { "assets", out, log_line };
  if (app_init(&cfg)) { fprintf(stderr, "app_init failed\n"); return 1; }
  sAtlas = font_atlas(&sAW, &sAH);
  sSprites = sprite_atlas(&sSW, &sSH);

  static int16_t abuf[2048 * 2];
  double acc = 0;
  Input in = { 0 };
  int si = 0;
  for (int f = 0; f < frames; f++) {
    while (si < sNScript && sScript[si].frame <= f) {
      in.held = sScript[si].keys;
      in.touch = sScript[si].touch;
      in.tx = sScript[si].tx;
      in.ty = sScript[si].ty;
      si++;
    }
    AppStats st = { (float)(1.0 / dt), 37.0f, 84, 0 }; // fixed values: host shots stay reproducible
    app_stats(&st);
    app_frame(&in, dt);
    acc += dt * 48000;
    int n = (int)acc;
    acc -= n;
    while (n > 0) { int k = n > 2048 ? 2048 : n; audio_mix(abuf, k); n -= k; }
    int want = every && (f % every) == 0;
    if (shots) {
      char b[16];
      snprintf(b, sizeof b, "%d", f);
      const char *p = shots;
      while ((p = strstr(p, b))) {
        int startOk = p == shots || p[-1] == ',';
        int endOk = p[strlen(b)] == 0 || p[strlen(b)] == ',';
        if (startOk && endOk) { want = 1; break; }
        p++;
      }
    }
    if (getenv("CMDSTAT")) { int n, mx = 0, tot = 0; const DCmd *c = dl_cmds(&n); for (int i = 0; i < n; i++) { if (c[i].count > mx) mx = c[i].count; tot += c[i].count; } if (f % 60 == 0) printf("frame %d cmds %d max %d total %d\n", f, n, mx, tot); }
    if (want) shot(out, f);
  }
  app_save();
  return 0;
}
