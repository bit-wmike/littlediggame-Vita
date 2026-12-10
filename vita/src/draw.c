// Draw list and shape helpers (see draw.h). All edges get a 1 px alpha fringe, so shapes look
// smooth without multisampling.
#include "draw.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "atlas.h"

#define MAX_VERTS 400000
#define MAX_TVERTS 120000
#define MAX_CMDS 8192

static DVert sV[MAX_VERTS];
static TVert sT[MAX_TVERTS];
static DCmd sC[MAX_CMDS];
static int sNV, sNT, sNC;
static DVert sDummy[6];
static TVert sTDummy[6];

uint32_t col_alpha(uint32_t c, float a) {
  if (a <= 0) return c & 0x00ffffffu;
  if (a >= 1) return c;
  uint32_t al = (uint32_t)((c >> 24) * a + 0.5f);
  return (c & 0x00ffffffu) | (al << 24);
}

uint32_t col_mix(uint32_t a, uint32_t b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  uint32_t r = 0;
  for (int s = 0; s < 32; s += 8) {
    float x = ((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t;
    r |= (uint32_t)(x + 0.5f) << s;
  }
  return r;
}

static int hexv(char c) { return c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0'; }
uint32_t col_hex(const char *h) {
  if (*h == '#') h++;
  return RGBA(hexv(h[0]) * 16 + hexv(h[1]), hexv(h[2]) * 16 + hexv(h[3]), hexv(h[4]) * 16 + hexv(h[5]), 255);
}

void dl_begin(void) { sNV = sNT = sNC = 0; }

DVert *dl_tris(int n) {
  if (sNV + n > MAX_VERTS || sNC >= MAX_CMDS || n > 6 * 0x7fff) return n <= 6 ? sDummy : NULL;
  DCmd *last = sNC ? &sC[sNC - 1] : NULL;
  if (last && last->kind == DC_TRIS && last->first + last->count == sNV) last->count += n;
  else sC[sNC++] = (DCmd){ DC_TRIS, sNV, n, 0, 0 };
  DVert *v = &sV[sNV];
  sNV += n;
  return v;
}

TVert *dl_text_tris(int n, uint32_t c) {
  if (sNT + n > MAX_TVERTS || sNC >= MAX_CMDS) return n <= 6 ? sTDummy : NULL;
  DCmd *last = sNC ? &sC[sNC - 1] : NULL;
  if (last && last->kind == DC_TEXT && last->color == c && last->first + last->count == sNT) last->count += n;
  else sC[sNC++] = (DCmd){ DC_TEXT, sNT, n, c, 0 };
  TVert *v = &sT[sNT];
  sNT += n;
  return v;
}

TVert *dl_sprite_tris(int n, uint32_t c) {
  if (sNT + n > MAX_TVERTS || sNC >= MAX_CMDS) return n <= 6 ? sTDummy : NULL;
  DCmd *last = sNC ? &sC[sNC - 1] : NULL;
  if (last && last->kind == DC_SPRITE && last->color == c && last->first + last->count == sNT) last->count += n;
  else sC[sNC++] = (DCmd){ DC_SPRITE, sNT, n, c, 0 };
  TVert *v = &sT[sNT];
  sNT += n;
  return v;
}

static uint8_t *sSpr;
static int sSprW, sSprH;
int sprites_init(const char *dataDir) {
  char p[512];
  snprintf(p, sizeof p, "%s/atlas.raw", dataDir);
  FILE *f = fopen(p, "rb");
  if (!f) return -1;
  char magic[4];
  uint32_t wh[2];
  int ok = fread(magic, 4, 1, f) == 1 && !memcmp(magic, "PRAW", 4) && fread(wh, sizeof wh, 1, f) == 1 && wh[0] == ATLAS_W &&
           wh[1] == ATLAS_H;
  if (ok) {
    sSpr = malloc((size_t)wh[0] * wh[1] * 4);
    ok = sSpr && fread(sSpr, (size_t)wh[0] * wh[1] * 4, 1, f) == 1;
  }
  fclose(f);
  if (!ok) return -2;
  sSprW = (int)wh[0];
  sSprH = (int)wh[1];
  return 0;
}
const uint8_t *sprite_atlas(int *w, int *h) { *w = sSprW; *h = sSprH; return sSpr; }

void d_sprite(int id, float cx, float cy, float w, float h, float rot, uint32_t tint) {
  if (id < 0 || id >= SPR_COUNT || (tint >> 24) == 0) return;
  const unsigned short *r = SPR_RECT[id];
  float u0 = (float)r[0] / ATLAS_W, v0 = (float)r[1] / ATLAS_H;
  float u1 = (float)(r[0] + r[2]) / ATLAS_W, v1 = (float)(r[1] + r[3]) / ATLAS_H;
  float c = cosf(rot), s = sinf(rot), hw = w / 2, hh = h / 2;
  float px[4] = { -hw, hw, hw, -hw }, py[4] = { -hh, -hh, hh, hh }, pu[4] = { u0, u1, u1, u0 }, pv[4] = { v0, v0, v1, v1 };
  TVert q[4];
  for (int k = 0; k < 4; k++) {
    q[k].x = cx + px[k] * c - py[k] * s;
    q[k].y = cy + px[k] * s + py[k] * c;
    q[k].u = pu[k];
    q[k].v = pv[k];
  }
  TVert *v = dl_sprite_tris(6, tint);
  v[0] = q[0]; v[1] = q[1]; v[2] = q[2]; v[3] = q[0]; v[4] = q[2]; v[5] = q[3];
}

const DCmd *dl_cmds(int *n) { *n = sNC; return sC; }
const DVert *dl_verts(void) { return sV; }
const TVert *dl_tverts(void) { return sT; }

/* ------------------------------------------------------------- shapes */

static inline void V(DVert *v, float x, float y, uint32_t c) { v->x = x; v->y = y; v->c = c; }
static inline void quad(DVert *v, float ax, float ay, uint32_t ac, float bx, float by, uint32_t bc,
                        float cx, float cy, uint32_t cc, float dx, float dy, uint32_t dc) {
  // a-b on one edge, d-c on the other (a..d in strip order a,b,d,c)
  V(v, ax, ay, ac); V(v + 1, bx, by, bc); V(v + 2, cx, cy, cc);
  V(v + 3, ax, ay, ac); V(v + 4, cx, cy, cc); V(v + 5, dx, dy, dc);
}

void d_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) {
  DVert *v = dl_tris(3);
  if (!v) return;
  V(v, x0, y0, c); V(v + 1, x1, y1, c); V(v + 2, x2, y2, c);
}

void d_rect(float x, float y, float w, float h, uint32_t c) { d_grad(x, y, w, h, c, c); }

void d_grad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
  DVert *v = dl_tris(6);
  if (!v) return;
  quad(v, x, y, top, x + w, y, top, x + w, y + h, bottom, x, y + h, bottom);
}

// closed polygon (convex, around its centroid) filled with c, with a soft 1 px edge
static void fill_poly(const float *px, const float *py, int n, float cx, float cy, uint32_t cin, uint32_t cedge) {
  DVert *v = dl_tris(n * 9);
  if (!v) return;
  uint32_t z = cedge & 0x00ffffffu;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    // outward offset of the two rim points (from the center)
    float ax = px[i] - cx, ay = py[i] - cy, bx = px[j] - cx, by = py[j] - cy;
    float la = sqrtf(ax * ax + ay * ay), lb = sqrtf(bx * bx + by * by);
    if (la < 1e-3f) la = 1e-3f;
    if (lb < 1e-3f) lb = 1e-3f;
    float oax = px[i] + ax / la, oay = py[i] + ay / la, obx = px[j] + bx / lb, oby = py[j] + by / lb;
    float iax = px[i] - ax / la * 0.5f, iay = py[i] - ay / la * 0.5f, ibx = px[j] - bx / lb * 0.5f, iby = py[j] - by / lb * 0.5f;
    V(v, cx, cy, cin); V(v + 1, iax, iay, cedge); V(v + 2, ibx, iby, cedge);
    quad(v + 3, iax, iay, cedge, ibx, iby, cedge, obx, oby, z, oax, oay, z);
    v += 9;
  }
}

static int segs_for(float r) {
  if (r < 3) return 8; // stars, particle cores: tiny, 8 sides are plenty
  int s = (int)(r * 0.6f);
  return s < 16 ? 16 : s > 96 ? 96 : s;
}

void d_disc(float cx, float cy, float r, uint32_t inner, uint32_t outer) {
  int n = segs_for(r);
  float px[96], py[96];
  for (int i = 0; i < n; i++) {
    float a = (float)i / n * 6.2831853f;
    px[i] = cx + cosf(a) * r;
    py[i] = cy + sinf(a) * r;
  }
  fill_poly(px, py, n, cx, cy, inner, outer);
}

void d_glow(float cx, float cy, float r, uint32_t c) {
  int n = segs_for(r);
  DVert *v = dl_tris(n * 3);
  if (!v) return;
  uint32_t z = c & 0x00ffffffu;
  for (int i = 0; i < n; i++) {
    float a0 = (float)i / n * 6.2831853f, a1 = (float)(i + 1) / n * 6.2831853f;
    V(v, cx, cy, c);
    V(v + 1, cx + cosf(a0) * r, cy + sinf(a0) * r, z);
    V(v + 2, cx + cosf(a1) * r, cy + sinf(a1) * r, z);
    v += 3;
  }
}

static void rr_points(float x, float y, float w, float h, float r, float *px, float *py, int *n) {
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  const int k = 6;
  float cxs[4] = { x + w - r, x + w - r, x + r, x + r }, cys[4] = { y + r, y + h - r, y + h - r, y + r };
  float a0s[4] = { -1.5707963f, 0, 1.5707963f, 3.1415926f };
  int m = 0;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i <= k; i++) {
      float a = a0s[c] + 1.5707963f * i / k;
      px[m] = cxs[c] + cosf(a) * r;
      py[m] = cys[c] + sinf(a) * r;
      m++;
    }
  *n = m;
}

void d_rrect(float x, float y, float w, float h, float r, uint32_t c) {
  float px[32], py[32];
  int n;
  rr_points(x, y, w, h, r, px, py, &n);
  fill_poly(px, py, n, x + w / 2, y + h / 2, c, c);
}

// stroke along a closed or open point list, with soft edges
static void stroke(const float *px, const float *py, int n, int closed, float w, uint32_t c) {
  int segs = closed ? n : n - 1;
  if (segs <= 0) return;
  float hw = w * 0.5f;
  uint32_t core = c;
  if (w < 1) { core = col_alpha(c, w); hw = 0.5f; }
  uint32_t z = c & 0x00ffffffu;
  DVert *v = dl_tris(segs * 18);
  if (!v) return;
  // per-point normals (averaged)
  for (int s = 0; s < segs; s++) {
    int i = s, j = (s + 1) % n;
    float nx[2], ny[2];
    for (int e = 0; e < 2; e++) {
      int p = e ? j : i;
      int pa = (p - 1 + n) % n, pb = (p + 1) % n;
      if (!closed && p == 0) pa = 0;
      if (!closed && p == n - 1) pb = n - 1;
      float tx = px[pb] - px[pa], ty = py[pb] - py[pa];
      float l = sqrtf(tx * tx + ty * ty);
      if (l < 1e-6f) { tx = 1; ty = 0; l = 1; }
      nx[e] = -ty / l;
      ny[e] = tx / l;
    }
    float ix0 = px[i] - nx[0] * hw, iy0 = py[i] - ny[0] * hw, ox0 = px[i] + nx[0] * hw, oy0 = py[i] + ny[0] * hw;
    float ix1 = px[j] - nx[1] * hw, iy1 = py[j] - ny[1] * hw, ox1 = px[j] + nx[1] * hw, oy1 = py[j] + ny[1] * hw;
    quad(v, ix0, iy0, core, ix1, iy1, core, ox1, oy1, core, ox0, oy0, core);
    quad(v + 6, ox0, oy0, core, ox1, oy1, core, ox1 + nx[1], oy1 + ny[1], z, ox0 + nx[0], oy0 + ny[0], z);
    quad(v + 12, ix0, iy0, core, ix1, iy1, core, ix1 - nx[1], iy1 - ny[1], z, ix0 - nx[0], iy0 - ny[0], z);
    v += 18;
  }
}

void d_rrect_line(float x, float y, float w, float h, float r, float width, uint32_t c) {
  float px[32], py[32];
  int n;
  rr_points(x, y, w, h, r, px, py, &n);
  stroke(px, py, n, 1, width, c);
}

void d_line(float x0, float y0, float x1, float y1, float w, uint32_t c) {
  float px[2] = { x0, x1 }, py[2] = { y0, y1 };
  stroke(px, py, 2, 0, w, c);
}

void d_arc(float cx, float cy, float rx, float ry, float a0, float a1, float w, uint32_t c, int segs) {
  float span = a1 - a0;
  if (fabsf(span) < 1e-4f) return;
  int full = fabsf(span) >= 6.2831f;
  if (segs <= 0) segs = 64;
  int n = (int)(segs * fabsf(span) / 6.2831853f) + 1;
  if (n < 2) n = 2;
  if (n > 256) n = 256;
  float px[257], py[257];
  int m = full ? n : n + 1;
  for (int i = 0; i < m; i++) {
    float a = a0 + span * i / n;
    px[i] = cx + cosf(a) * rx;
    py[i] = cy + sinf(a) * ry;
  }
  stroke(px, py, m, full, w, c);
}

/* ------------------------------------------------------------- buttons */

void d_button(char b, float cx, float cy, float r) {
  uint32_t ring = RGBA(230, 232, 240, 255);
  d_disc(cx, cy, r, RGBA(20, 24, 40, 230), RGBA(20, 24, 40, 230));
  d_arc(cx, cy, r, r, 0, 6.2832f, 1.5f, col_alpha(ring, 0.6f), 32);
  float s = r * 0.48f;
  switch (b) {
  case 'x': {
    uint32_t c = RGBA(124, 178, 255, 255);
    d_line(cx - s, cy - s, cx + s, cy + s, 2.2f, c);
    d_line(cx - s, cy + s, cx + s, cy - s, 2.2f, c);
    break;
  }
  case 'o': d_arc(cx, cy, s, s, 0, 6.2832f, 2.2f, RGBA(255, 110, 120, 255), 24); break;
  case 't': {
    uint32_t c = RGBA(80, 230, 180, 255);
    float h = s * 1.1f;
    d_line(cx, cy - h, cx + h, cy + h * 0.7f, 2.0f, c);
    d_line(cx + h, cy + h * 0.7f, cx - h, cy + h * 0.7f, 2.0f, c);
    d_line(cx - h, cy + h * 0.7f, cx, cy - h, 2.0f, c);
    break;
  }
  case 's': d_rrect_line(cx - s, cy - s, 2 * s, 2 * s, 1, 2.0f, RGBA(240, 140, 230, 255)); break;
  }
}

// area under a polyline (xs ascending) down to `bottom`, vertical gradient, soft 1 px top edge
void d_ridge(const float *xs, const float *ys, int n, float bottom, uint32_t top, uint32_t bot) {
  if (n < 2) return;
  DVert *v = dl_tris((n - 1) * 12);
  if (!v) return;
  float h0 = bottom;
  for (int i = 0; i < n; i++) if (ys[i] < h0) h0 = ys[i];
  float span = bottom - h0 > 1 ? bottom - h0 : 1;
  for (int i = 0; i + 1 < n; i++) {
    uint32_t ca = col_mix(top, bot, (ys[i] - h0) / span), cb = col_mix(top, bot, (ys[i + 1] - h0) / span);
    quad(v, xs[i], ys[i], ca, xs[i + 1], ys[i + 1], cb, xs[i + 1], bottom, bot, xs[i], bottom, bot);
    quad(v + 6, xs[i], ys[i] - 1, ca & 0x00ffffffu, xs[i + 1], ys[i + 1] - 1, cb & 0x00ffffffu, xs[i + 1], ys[i + 1], cb,
         xs[i], ys[i], ca);
    v += 12;
  }
}

void d_poly(const float *px, const float *py, int n, uint32_t c) {
  float cx = 0, cy = 0;
  for (int i = 0; i < n; i++) { cx += px[i]; cy += py[i]; }
  fill_poly(px, py, n, cx / n, cy / n, c, c);
}

void d_quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) {
  DVert *v = dl_tris(6);
  if (!v) return;
  quad(v, x0, y0, c, x1, y1, c, x2, y2, c, x3, y3, c);
}

/* ------------------------------------------------------------- dynamic textures */

static struct { int w, h, dirty; uint8_t *px; } sDT[MAX_DTEX];
static int sNDT;
int dtex_create(int w, int h) {
  if (sNDT >= MAX_DTEX) return -1;
  sDT[sNDT].w = w; sDT[sNDT].h = h; sDT[sNDT].dirty = 1;
  sDT[sNDT].px = calloc((size_t)w * h, 4);
  return sNDT++;
}
uint8_t *dtex_pixels(int id) { return sDT[id].px; }
void dtex_size(int id, int *w, int *h) { *w = sDT[id].w; *h = sDT[id].h; }
void dtex_dirty(int id) { sDT[id].dirty = 1; }
int dtex_take_dirty(int id) { int d = sDT[id].dirty; sDT[id].dirty = 0; return d; }

void d_tex(int id, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint) {
  if (sNT + 6 > MAX_TVERTS || sNC >= MAX_CMDS) return;
  DCmd *last = sNC ? &sC[sNC - 1] : NULL;
  if (last && last->kind == DC_TEX && last->tex == id && last->color == tint && last->first + last->count == sNT) last->count += 6;
  else sC[sNC++] = (DCmd){ DC_TEX, sNT, 6, tint, id };
  TVert *v = &sT[sNT];
  sNT += 6;
  TVert q[6] = { { x, y, u0, v0 }, { x + w, y, u1, v0 }, { x + w, y + h, u1, v1 },
                 { x, y, u0, v0 }, { x + w, y + h, u1, v1 }, { x, y + h, u0, v1 } };
  memcpy(v, q, sizeof q);
}

void d_sprite_rect(int id, float x, float y, float w, float h, uint32_t tint) {
  d_sprite(id, x + w / 2, y + h / 2, w, h, 0, tint);
}

void d_clip(int x, int y, int w, int h) {
  if (sNC >= MAX_CMDS) return;
  sC[sNC++] = (DCmd){ DC_CLIP, x | (y << 16), w | (h << 16), 1, 0 };
}
void d_noclip(void) {
  if (sNC >= MAX_CMDS) return;
  sC[sNC++] = (DCmd){ DC_CLIP, 0, 0, 0, 0 };
}
