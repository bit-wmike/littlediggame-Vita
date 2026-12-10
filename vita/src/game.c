// Little Dig Game – game logic, ported from the original JavaScript (Alexander Douglas, MIT).
// Structure follows the original classes: pixel bodies (planets, the serpent), little guys (workers),
// upgrades, particles, hourglass. setTimeout()s became game-tick timers, so pausing stops them.
#include "game.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ helpers */

static uint64_t sRng = 0x9e3779b97f4a7c15ull;
void rng_seed(uint64_t s) { sRng = s ? s : 0x9e3779b97f4a7c15ull; }
double frand(void) {
  sRng ^= sRng << 13; sRng ^= sRng >> 7; sRng ^= sRng << 17;
  return (sRng >> 11) * (1.0 / 9007199254740992.0);
}
static double rnd_between(double a, double b) { return frand() * (b - a) + a; }
static double jround(double x) { return floor(x + 0.5); } // Math.round
int64_t rnd_i64(double x) { return (int64_t)jround(x); }
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double scale_between(double v, double f0, double f1, double t0, double t1) {
  v = clampd(v, f0, f1);
  return (v - f0) / (f1 - f0) * (t1 - t0) + t0;
}
static Col C(int r, int g, int b) { Col c = { (uint8_t)r, (uint8_t)g, (uint8_t)b, 255 }; return c; }
static Col CA(int r, int g, int b, int a) { Col c = { (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a }; return c; }
static int cl255(double v) { int i = (int)jround(v); return i < 0 ? 0 : i > 255 ? 255 : i; }
Col col_wiggle(Col c, int v) {
  Col o = c;
  o.r = (uint8_t)cl255(c.r + jround((frand() * 2 - 1) * v));
  o.g = (uint8_t)cl255(c.g + jround((frand() * 2 - 1) * v));
  o.b = (uint8_t)cl255(c.b + jround((frand() * 2 - 1) * v));
  return o;
}
Col col_lerp(Col a, Col b, double t) {
  Col o;
  o.r = (uint8_t)cl255(a.r + t * (b.r - a.r));
  o.g = (uint8_t)cl255(a.g + t * (b.g - a.g));
  o.b = (uint8_t)cl255(a.b + t * (b.b - a.b));
  o.a = (uint8_t)cl255(a.a + t * (b.a - a.a));
  return o;
}

#define SFX(g, id, arg) do { if ((g)->sfx) (g)->sfx((id), (arg)); } while (0)
#define LOG(g, ...) do { if ((g)->log) (g)->log(__VA_ARGS__); } while (0)

/* ------------------------------------------------------------------ colors */

Col dirt_color(int v, int surface) {
  switch (v) {
  case DV_GOOP: return surface ? C(222, 16, 81) : C(203, 140, 230);
  case DV_ICE: return surface ? C(83, 145, 245) : C(160, 194, 250);
  default: return surface ? C(60, 180, 90) : C(133, 84, 5);
  }
}
Col type_color(int t) {
  switch (t) {
  case PT_TOMB: return C(170, 170, 170);
  case PT_GOLD: return C(222, 176, 24);
  case PT_DIAMOND: return C(130, 192, 207);
  case PT_EGG: return C(247, 246, 230);
  case PT_SERPENT: return C(160, 90, 184);
  case PT_MAGIC: return C(247, 70, 57);
  default: return C(133, 84, 5);
  }
}
static const Col MAGIC_COLS[7] = { { 247, 70, 57, 255 }, { 235, 245, 56, 255 }, { 50, 230, 59, 255 }, { 39, 97, 245, 255 },
                                   { 210, 60, 240, 255 }, { 235, 245, 56, 255 }, { 252, 50, 205, 255 } };
static const Col HEAD_COLORS[12] = { { 252, 220, 210, 255 }, { 245, 192, 157, 255 }, { 241, 170, 144, 255 }, { 249, 220, 177, 255 },
                                     { 254, 209, 165, 255 }, { 250, 173, 115, 255 }, { 219, 177, 137, 255 }, { 204, 142, 74, 255 },
                                     { 205, 125, 54, 255 }, { 178, 92, 32, 255 }, { 134, 76, 43, 255 }, { 86, 49, 23, 255 } };
#define BLOOD C(168, 37, 37)

/* ------------------------------------------------------------------ pixels */

int pixel_act_like_dirt(const Game *g, const Pixel *p) {
  switch (p->type) {
  case PT_GOLD: return !g->u.unlockGold || p->darkness >= 0.15f;
  case PT_DIAMOND: return !g->u.unlockDiamonds || p->darkness >= 0.15f;
  case PT_EGG: return p->darkness >= 0.3f;
  case PT_MAGIC: return p->darkness >= 0.25f;
  default: return 0;
  }
}

static double pixel_get_health(const Game *g, const Pixel *p) {
  if (!pixel_act_like_dirt(g, p)) return p->health;
  double diff = p->init - 100.0 * p->hmod;
  double h = p->health - diff;
  return h < 0 ? 0 : h;
}

static double pixel_alpha(const Game *g, const Pixel *p) {
  double diff = pixel_act_like_dirt(g, p) ? p->init - 100.0 * p->hmod : 0;
  double pct = 100.0 * (p->health - diff) / (p->init - diff);
  pct = ceil(pct);
  return 255.0 * pct / 100.0;
}

Col pixel_render_color(const Game *g, const Pixel *p, int *alpha) {
  Col c;
  if (p->white) c = C(255, 255, 255);
  else if (p->bloodied) c = p->blood;
  else if (pixel_act_like_dirt(g, p)) c = dirt_color(g->body.dirt, p->surface);
  else if (p->type == PT_MAGIC) c = g->body.magicCol;
  else c = p->surface ? p->scolor : p->color;
  if (alpha) {
    double a = pixel_alpha(g, p);
    *alpha = a < 0 ? 0 : a > 255 ? 255 : (int)jround(a);
  }
  return c;
}

static void pixel_damage(Game *g, Pixel *p, double dmg) {
  double a0 = pixel_alpha(g, p);
  p->health = (float)(p->health - dmg < 0 ? 0 : p->health - dmg);
  if (pixel_alpha(g, p) != a0) g->body.dirty = 1;
}

/* ------------------------------------------------------------------ pixel body */

static Pixel *PX(Game *g, int i) { return &g->px[i]; }

static int get_pixel(const Game *g, int x, int y) {
  const Body *b = &g->body;
  if (x < 0 || y < 0 || x >= b->w || y >= b->h || x >= GRID_W || y >= GRID_H) return -1;
  return g->grid[y * GRID_W + x];
}

static void grid_rebuild(Game *g) {
  Body *b = &g->body;
  for (int y = 0; y < b->h && y < GRID_H; y++)
    for (int x = 0; x < b->w && x < GRID_W; x++) g->grid[y * GRID_W + x] = -1;
  for (int i = 0; i < b->npx; i++) {
    Pixel *p = &g->px[i];
    if (!p->alive || p->x < 0 || p->y < 0 || p->x >= b->w || p->y >= b->h) continue;
    int *cell = &g->grid[p->y * GRID_W + p->x];
    if (*cell < 0) *cell = i;
  }
}

static int make_pixel(Game *g, int x, int y, int type) {
  Body *b = &g->body;
  if (b->npx >= MAX_PIXELS) return -1;
  int i = b->npx++;
  Pixel *p = &g->px[i];
  memset(p, 0, sizeof *p);
  p->x = (int16_t)x; p->y = (int16_t)y;
  p->type = (uint8_t)type;
  p->alive = 1;
  float hmod = b->hmod;
  double health = 100;
  switch (type) {
  case PT_DIRT:
    p->color = col_wiggle(dirt_color(b->dirt, 0), 10);
    p->scolor = col_wiggle(dirt_color(b->dirt, 1), 10);
    break;
  case PT_TOMB:
    health = 125;
    p->color = col_wiggle(type_color(PT_TOMB), 5);
    p->scolor = p->color;
    break;
  case PT_GOLD:
    health = 150;
    p->color = col_wiggle(type_color(PT_GOLD), 3);
    p->scolor = col_wiggle(C(242, 203, 27), 3);
    break;
  case PT_DIAMOND:
    health = 250;
    p->color = type_color(PT_DIAMOND);
    p->scolor = C(155, 232, 250);
    break;
  case PT_MAGIC:
    health = 12345; hmod = 1;
    p->color = p->scolor = MAGIC_COLS[0];
    break;
  case PT_EGG:
    health = 10000; hmod = 1;
    p->color = col_wiggle(100 * frand() < 14 ? C(196, 188, 159) : type_color(PT_EGG), 10);
    p->scolor = col_wiggle(C(130, 126, 109), 10);
    break;
  case PT_SERPENT:
    health = 350; hmod = 1;
    p->color = col_wiggle(type_color(PT_SERPENT), 5);
    p->scolor = col_wiggle(C(85, 51, 97), 5);
    break;
  }
  p->hmod = hmod;
  p->init = p->health = (float)(health * hmod);
  b->live++;
  return i;
}

// addPixel: no overlap (except the serpent), inside the layer
static int add_pixel(Game *g, int x, int y, int type) {
  Body *b = &g->body;
  if (b->kind == BK_SERPENT && type == PT_TOMB) return -1;
  if (b->kind != BK_SERPENT && get_pixel(g, x, y) >= 0) return -1;
  if (x < 0 || y < 0 || x >= b->w || y >= b->h) return -1;
  int i = make_pixel(g, x, y, type);
  if (i < 0) return -1;
  if (x < GRID_W && y < GRID_H && g->grid[y * GRID_W + x] < 0) g->grid[y * GRID_W + x] = i;
  b->dirty = 1;
  return i;
}

static void update_surface(Game *g);

static void seg_remove_pixel(Game *g, int pi) {
  Body *b = &g->body;
  for (int s = 0; s < b->nseg; s++) {
    Segment *sg = &g->seg[s];
    for (int k = 0; k < sg->npix; k++)
      if (sg->pix[k] == pi) {
        memmove(&sg->pix[k], &sg->pix[k + 1], (size_t)(sg->npix - k - 1) * sizeof(int));
        sg->npix--;
        if (sg->npix == 0) {
          // remove the segment, its neighbours lose their link
          if (s + 1 < b->nseg && g->seg[s + 1].hasFore) g->seg[s + 1].hasFore = 0;
          memmove(&g->seg[s], &g->seg[s + 1], (size_t)(b->nseg - s - 1) * sizeof(Segment));
          b->nseg--;
        }
        return;
      }
  }
}

static void remove_pixel_nosurf(Game *g, int i) {
  Pixel *p = PX(g, i);
  if (!p->alive) return;
  p->alive = 0;
  g->body.live--;
  if (p->x >= 0 && p->y >= 0 && p->x < g->body.w && p->y < g->body.h && p->x < GRID_W && p->y < GRID_H) {
    int *cell = &g->grid[p->y * GRID_W + p->x];
    if (*cell == i) {
      *cell = -1;
      if (g->body.kind == BK_SERPENT) // another pixel at the same spot?
        for (int k = 0; k < g->body.npx; k++)
          if (g->px[k].alive && g->px[k].x == p->x && g->px[k].y == p->y) { *cell = k; break; }
    }
  }
  if (g->body.kind == BK_SERPENT) seg_remove_pixel(g, i);
  g->body.dirty = 1;
}

static void remove_pixel(Game *g, int i) {
  remove_pixel_nosurf(g, i);
  update_surface(g);
}

// squared distance transform (Felzenszwalb) along one line
static void edt1(const float *f, int n, float *d, int *v, float *z) {
  int k = 0;
  v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
  for (int q = 1; q < n; q++) {
    float s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0f * q - 2.0f * v[k]);
    while (s <= z[k]) {
      k--;
      s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0f * q - 2.0f * v[k]);
    }
    k++;
    v[k] = q; z[k] = s; z[k + 1] = 1e20f;
  }
  k = 0;
  for (int q = 0; q < n; q++) {
    while (z[k + 1] < q) k++;
    d[q] = (q - v[k]) * (q - v[k]) + f[v[k]];
  }
}

// Planet.updateDarkness: darkness from the distance to the nearest surface pixel
static void update_darkness(Game *g) {
  Body *b = &g->body;
  if (b->kind == BK_SERPENT) return;
  b->darkPending = 0;
  b->lastDarkTick = g->tick;
  static float F[GRID_W * GRID_H];
  static float f[GRID_W > GRID_H ? GRID_W : GRID_H], d[GRID_W > GRID_H ? GRID_W : GRID_H], z[GRID_W + GRID_H + 2];
  static int v[GRID_W + GRID_H];
  int w = b->w, h = b->h;
  if (b->nsurf == 0) {
    for (int i = 0; i < b->npx; i++) g->px[i].darkness = 0;
    return;
  }
  for (int i = 0; i < w * h; i++) F[i] = 1e10f;
  for (int k = 0; k < b->nsurf; k++) {
    Pixel *p = &g->px[g->surf[k]];
    if (p->x >= 0 && p->y >= 0 && p->x < w && p->y < h) F[p->y * w + p->x] = 0;
  }
  for (int x = 0; x < w; x++) {
    for (int y = 0; y < h; y++) f[y] = F[y * w + x];
    edt1(f, h, d, v, z);
    for (int y = 0; y < h; y++) F[y * w + x] = d[y];
  }
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) f[x] = F[y * w + x];
    edt1(f, w, d, v, z);
    for (int x = 0; x < w; x++) F[y * w + x] = d[x];
  }
  for (int i = 0; i < b->npx; i++) {
    Pixel *p = &g->px[i];
    if (!p->alive) continue;
    if (p->x < 0 || p->y < 0 || p->x >= w || p->y >= h) { p->darkness = 0; continue; }
    double dist = sqrt(F[p->y * w + p->x]);
    double dk = 2 * dist * b->oneOverR - dist * dist * b->oneOverR2;
    p->darkness = (float)clampd(dk, 0, 1);
  }
  b->dirty = 1;
  // the artifact announces itself once it is no longer hidden
  if (b->magic >= 0 && g->px[b->magic].alive) {
    int ad = pixel_act_like_dirt(g, &g->px[b->magic]);
    if (ad != b->magicPrevDirt) story_magic_revealed(g);
    b->magicPrevDirt = ad;
  }
}

static void update_egg_reveal(Game *g) {
  Body *b = &g->body;
  int n = 0, rev = 0;
  for (int i = 0; i < b->npx; i++) {
    Pixel *p = &g->px[i];
    if (!p->alive || p->type != PT_EGG) continue;
    n++;
    if (!pixel_act_like_dirt(g, p)) rev++;
  }
  b->eggReveal = n ? (double)rev / n : 0;
}

static int is_island(const Game *g, int x, int y) {
  const Body *b = &g->body;
  if (x < 0 || y < 0 || x >= b->w || y >= b->h) return 0;
  return get_pixel(g, x, y) >= 0;
}

static void update_surface(Game *g) {
  Body *b = &g->body;
  if (b->live == 0) { b->nsurf = 0; return; }
  b->nsurf = 0;
  if (b->kind == BK_SERPENT) {
    // each segment on its own (stamp grid per segment)
    static int stamp[GRID_W * GRID_H];
    static int gen = 1;
    for (int s = 0; s < b->nseg; s++) {
      Segment *sg = &g->seg[s];
      gen++;
      for (int k = 0; k < sg->npix; k++) {
        Pixel *p = &g->px[sg->pix[k]];
        if (p->x >= 0 && p->y >= 0 && p->x < b->w && p->y < b->h) stamp[p->y * GRID_W + p->x] = gen;
      }
#define ST(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < b->w && (yy) < b->h && stamp[(yy) * GRID_W + (xx)] == gen)
      for (int k = 0; k < sg->npix; k++) {
        Pixel *p = &g->px[sg->pix[k]];
        if (p->x < 0 || p->y < 0 || p->x >= b->w || p->y >= b->h) continue;
        int x = p->x, y = p->y;
        int surf = !ST(x - 1, y) || !ST(x + 1, y) || !ST(x, y - 1) || !ST(x, y + 1);
        p->surface = (uint8_t)surf;
        if (surf) g->surf[b->nsurf++] = sg->pix[k];
      }
#undef ST
    }
    b->dirty = 1;
    return;
  }
  for (int i = 0; i < b->npx; i++) {
    Pixel *p = &g->px[i];
    if (!p->alive) continue;
    if (p->x < 0 || p->y < 0 || p->x >= b->w || p->y >= b->h) continue;
    int x = p->x, y = p->y;
    int surf = !is_island(g, x - 1, y) || !is_island(g, x + 1, y) || !is_island(g, x, y - 1) || !is_island(g, x, y + 1);
    p->surface = (uint8_t)surf;
    if (surf) g->surf[b->nsurf++] = i;
  }
  b->dirty = 1;
  // Planet: darkness at most every 500 ms (pending updates are applied later)
  if (g->tick - b->lastDarkTick > MS(500) || b->lastDarkTick == 0) update_darkness(g);
  else b->darkPending = 1;
  if (b->kind == BK_EGG) update_egg_reveal(g);
}

int body_closest_surface(const Game *g, double x, double y) {
  const Body *b = &g->body;
  int best = -1;
  double bd = 1e300;
  for (int k = 0; k < b->nsurf; k++) {
    const Pixel *p = &g->px[g->surf[k]];
    double dx = p->x - x, dy = p->y - y, d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = g->surf[k]; }
  }
  return best;
}

static int body_random_surface(const Game *g) {
  const Body *b = &g->body;
  if (b->nsurf == 0) return -1;
  int i = (int)jround(rnd_between(0, b->nsurf - 1));
  return g->surf[i];
}

double body_health(const Game *g) {
  if (g->planet > 4) return 0;
  if (g->body.initialCount == 0) return 1;
  return (double)g->body.live / g->body.initialCount;
}

/* ------------------------------------------------------------------ planet generation */

static const int PLANET_RADIUS[4] = { 7, 13, 22, 35 };
int planet_kind(int planet) { return planet < 4 ? planet : BK_SERPENT; }
const char *planet_name(int planet) {
  static const char *N[6] = { "Erdkugel", "Schleimwelt", "Eiswelt", "Eiwelt", "Die Schlange", "-" };
  return N[planet < 0 || planet > 5 ? 5 : planet];
}

static void draw_ray(Game *g, double radius, double theta, uint8_t *prevTypes, uint8_t *types) {
  Body *b = &g->body;
  int k = 0;
  for (double r = 0; r < radius; r += 0.7, k++) {
    int x = (int)jround(r * cos(theta) + b->cx), y = (int)jround(r * sin(theta) + b->cy);
    int ex = get_pixel(g, x, y);
    if (ex >= 0) { if (k < 256) types[k] = g->px[ex].type; continue; }
    int prevGold = k < 256 && prevTypes[k] == PT_GOLD;
    double goldT = scale_between(radius - r, 0, radius, 6, 8) + (prevGold ? 65 : 0);
    int isGold = frand() * 100 < goldT;
    double diaT = scale_between(radius - r, 0, radius, 3, 40);
    int isDia = isGold ? 0 : frand() * 100 < diaT;
    int t = isGold ? PT_GOLD : isDia ? PT_DIAMOND : PT_DIRT;
    if (k < 256) types[k] = (uint8_t)t;
    add_pixel(g, x, y, t);
  }
}

static void gen_circular(Game *g, int radius, double diffFactor, double deltaFactor, double circBefore) {
  Body *b = &g->body;
  int maxDiff = (int)jround(radius * diffFactor);
  int size = (int)jround(2.0 * (radius + maxDiff + 1));
  b->w = b->h = size;
  b->cx = size / 2; b->cy = size / 2;
  b->radius = size / 2.0;
  b->oneOverR = 1 / b->radius;
  b->oneOverR2 = b->oneOverR * b->oneOverR;
  for (int i = 0; i < GRID_W * GRID_H; i++) g->grid[i] = -1;
  double maxR = radius + maxDiff, minR = radius - maxDiff;
  double maxDelta = b->radius * deltaFactor;
  double thetaInc = 0.7 / maxR;
  double prevRadius = b->radius;
  static uint8_t ta[256], tb[256];
  memset(ta, 0xff, sizeof ta);
  uint8_t *prev = ta, *cur = tb;
  double theta = 0;
  for (; theta < circBefore; theta += thetaInc) {
    double r = prevRadius * (1 + frand() * maxDelta * 2 - maxDelta);
    r = clampd(r, minR, maxR);
    prevRadius = r;
    memset(cur, 0xff, 256);
    draw_ray(g, r, theta, prev, cur);
    uint8_t *t = prev; prev = cur; cur = t;
  }
  double steps = (2 * M_PI - theta) / thetaInc;
  double diffPerStep = (prevRadius - b->radius) / steps;
  for (; theta < 2 * M_PI; theta += thetaInc) {
    double r = prevRadius - diffPerStep;
    prevRadius = r;
    memset(cur, 0xff, 256);
    draw_ray(g, r, theta, prev, cur);
    uint8_t *t = prev; prev = cur; cur = t;
  }
}

static void swissify(Game *g) {
  Body *b = &g->body;
  double minH = b->radius / 12, maxH = b->radius / 6;
  int holes = (int)floor(rnd_between(12, 16));
  double xmin = b->cx - b->radius, xmax = b->cx + b->radius, ymin = b->cy - b->radius, ymax = b->cy + b->radius;
  for (int i = 0; i < holes; i++) {
    double hr = rnd_between(minH, maxH);
    double hx = rnd_between(xmin + hr, xmax - hr), hy = rnd_between(ymin + hr, ymax - hr);
    for (double dx = -hr; dx < hr; dx++)
      for (double dy = -hr; dy < hr; dy++) {
        if (sqrt(dx * dx + dy * dy) > hr) continue;
        int p = get_pixel(g, (int)jround(hx + dx), (int)jround(hy + dy));
        if (p >= 0) remove_pixel_nosurf(g, p);
      }
  }
}

static void emplace_magic(Game *g) {
  Body *b = &g->body;
  double mr = jround(b->radius * 0.35), th = frand() * 2 * M_PI;
  int x = (int)jround(mr * cos(th) + b->cx), y = (int)jround(mr * sin(th) + b->cy);
  int e = get_pixel(g, x, y);
  if (e >= 0) remove_pixel_nosurf(g, e);
  b->magic = add_pixel(g, x, y, PT_MAGIC);
  b->magicIdx = 0; b->magicNext = 1; b->magicFrames = 0; b->magicPrevDirt = 1;
  b->magicCol = MAGIC_COLS[0];
}

static void emplace_egg(Game *g) {
  Body *b = &g->body;
  const double EW = 7, EH = 7, PT = 1.2;
  int ext = 9;
  for (int x = -ext; x <= ext; x++)
    for (int y = -ext; y <= ext; y++) {
      double v = y * y / (EH * EH) + (x * x * (1 + pow(PT, -y))) / (EW * EW);
      if (v < 1) {
        int e = get_pixel(g, x + b->cx, y + b->cy);
        if (e >= 0) remove_pixel_nosurf(g, e);
        add_pixel(g, x + b->cx, y + b->cy, PT_EGG);
      }
    }
}

/* ------------------------------------------------------------------ serpent */

#define SERP_W 160
#define SERP_H 90
#define SERP_MAX 16
#define SERP_MIN 2
#define BORDER 2

static void seg_speckle(Pixel *p) {
  p->color = col_wiggle(C(9, 90, 4), 5);
  p->scolor = col_wiggle(C(9, 159, 0), 5);
}

static void seg_add(Game *g, Segment *s, int x, int y, int speckle) {
  int i = add_pixel(g, x, y, PT_SERPENT);
  if (i < 0) return;
  if (speckle) seg_speckle(&g->px[i]);
  if (s->npix < MAX_SEG_PIX) s->pix[s->npix++] = i;
}

static void seg_generate(Game *g, Segment *s) {
  if (!s->hasFore) {
    int ext = s->size / 2, third = s->size / 6;
    double hh = floor(s->size * 0.5), hw = floor(s->size * 0.5), pt = 1.225;
    for (int x = -ext; x <= ext; x++)
      for (int y = -ext; y <= ext; y++) {
        double v = y * y / (hh * hh) + (x * x * (1 + pow(pt, -y))) / (hw * hw);
        if (v < 1) {
          int sdx = y > 0 ? 1 : 0;
          seg_add(g, s, s->rx + x, s->ry + y, abs(x) == third + sdx && abs(y) % 2 == 0);
        }
      }
  } else {
    int xe = (int)floor(s->size * scale_between(s->size, SERP_MIN, SERP_MAX, 0.45, 0.35));
    int ye = (int)floor(s->size * 0.5);
    int sw = (int)floor(scale_between(s->size, SERP_MIN + 3, SERP_MAX, 0, 4));
    for (int x = -xe; x <= xe; x++) {
      int sx = sw, sdw = 1;
      for (int y = -ye; y <= ye; y++) {
        if (sx == 0 || sx == sw) sdw = -sdw;
        sx += sdw;
        int excl = (x == -xe && y == -ye) || (x == xe && y == ye) || (x == -xe && y == ye) || (x == xe && y == -ye);
        if (s->size > 3 && excl) continue;
        int sp = (sw > 0 && abs(x) == sx) || (sw == 0 && x == 0 && abs(y) % 2 == 0);
        seg_add(g, s, s->rx + x, s->ry + y, sp);
      }
    }
  }
}

static void gen_serpent(Game *g, int count) {
  Body *b = &g->body;
  b->w = SERP_W; b->h = SERP_H;
  b->cx = SERP_W / 2; b->cy = SERP_H / 2;
  b->radius = SERP_W / 2.0;
  b->oneOverR = 1 / b->radius;
  b->oneOverR2 = b->oneOverR * b->oneOverR;
  for (int i = 0; i < GRID_W * GRID_H; i++) g->grid[i] = -1;
  b->nseg = count;
  for (int i = 0; i < count; i++) {
    Segment *s = &g->seg[i];
    memset(s, 0, sizeof *s);
    int size = (int)jround(scale_between(count - i, 1, count, SERP_MIN, SERP_MAX - 1));
    if (size % 2 == 0) size++;
    if (i == 0) size += 6;
    s->size = size;
    s->hasFore = i > 0;
    s->px = b->cx; s->py = b->cy;
    s->rx = b->cx; s->ry = b->cy;
    s->dx = 0; s->dy = -1;
    s->histSize = size * 2 > HIST_MAX ? HIST_MAX : size * 2;
    s->nhist = s->histSize;
    for (int k = 0; k < s->nhist; k++) s->hist[k] = (SegHist){ (int16_t)s->rx, (int16_t)s->ry, 0, -1 };
  }
  for (int i = count - 1; i >= 0; i--) seg_generate(g, &g->seg[i]);
}

static SegHist *seg_recent(Segment *s) { return &s->hist[s->nhist - 1]; }

static int seg_within(const Game *g, const Segment *s, int x, int y) {
  int hs = s->size / 2;
  return x - hs >= BORDER && x + hs < g->body.w - BORDER && y - hs >= BORDER && y + hs < g->body.h - BORDER;
}
static int seg_can_move(const Game *g, const Segment *s) {
  if (s->loose) return 1;
  int nx = (int)jround(s->px + s->dx * 0.5), ny = (int)jround(s->py + s->dy * 0.5);
  return seg_within(g, s, nx, ny);
}
static int seg_outside(const Game *g, const Segment *s) {
  int hs = s->size / 2;
  double mx = s->loose ? 0 : g->body.w * 0.25, my = s->loose ? 0 : g->body.h * 0.25;
  return s->px + hs < -mx || s->px - hs >= g->body.w + mx || s->py + hs < -my || s->py - hs >= g->body.h + my;
}

// 0 none, 1 cw, 2 ccw, 3 180
static int seg_rotation(Segment *s) {
  SegHist *r = seg_recent(s);
  int pdx = r->dx, pdy = r->dy, cdx = s->dx, cdy = s->dy;
  if (pdx == cdx && pdy == cdy) return 0;
  if (pdx == cdx || pdy == cdy) return 3;
  static const int cw[4][4] = { { 0, 1, 1, 0 }, { 0, -1, -1, 0 }, { 1, 0, 0, -1 }, { -1, 0, 0, 1 } };
  for (int i = 0; i < 4; i++)
    if (pdx == cw[i][0] && pdy == cw[i][1] && cdx == cw[i][2] && cdy == cw[i][3]) return 1;
  return 2;
}
static void seg_rotate(Game *g, Segment *s, int rot) {
  if (!rot) return;
  for (int k = 0; k < s->npix; k++) {
    Pixel *p = &g->px[s->pix[k]];
    int lx = s->rx - p->x, ly = s->ry - p->y, nx, ny;
    if (rot == 1) { nx = -ly; ny = lx; }
    else if (rot == 2) { nx = ly; ny = -lx; }
    else { nx = -lx; ny = -ly; }
    p->x = (int16_t)(s->rx + nx); p->y = (int16_t)(s->ry + ny);
  }
}

static int seg_update_for_move(Game *g, Segment *s) {
  SegHist *r = seg_recent(s);
  if (s->rx == r->rx && s->ry == r->ry) return 0;
  s->changes++;
  int dx = s->rx - r->rx, dy = s->ry - r->ry;
  for (int k = 0; k < s->npix; k++) { g->px[s->pix[k]].x += dx; g->px[s->pix[k]].y += dy; }
  if (s->nhist >= s->histSize) { memmove(&s->hist[0], &s->hist[1], (size_t)(s->nhist - 1) * sizeof(SegHist)); s->nhist--; }
  s->hist[s->nhist++] = (SegHist){ (int16_t)s->rx, (int16_t)s->ry, (int8_t)s->dx, (int8_t)s->dy };
  return 1;
}

static int seg_update(Game *g, int si) {
  Segment *s = &g->seg[si];
  if (s->npix == 0) return 0;
  if (s->killFrames > 0) {
    s->killFrames--;
    for (int k = 0; k < s->npix; k++) g->px[s->pix[k]].white = s->killFrames != 0;
    g->body.dirty = 1;
  }
  if (!s->hasFore || si == 0) {
    int forced = !seg_can_move(g, s);
    double chance = s->loose ? 0 : scale_between(s->changes, 0, g->body.w < g->body.h ? g->body.w : g->body.h, 0, 5);
    if (forced || 100 * frand() < chance) {
      SegHist *r = seg_recent(s);
      int t = s->dx; s->dx = s->dy; s->dy = t;
      if (!seg_can_move(g, s) || frand() > 0.5) { s->dx = -s->dx; s->dy = -s->dy; }
      if (!seg_can_move(g, s)) { s->dx = -s->dx; s->dy = -s->dy; }
      if (!seg_can_move(g, s)) { s->dx = -r->dx; s->dy = -r->dy; }
      if (!seg_can_move(g, s)) { s->dx = r->dx; s->dy = r->dy; }
      if (!seg_can_move(g, s)) return 0;
      s->changes = 0;
      seg_rotate(g, s, seg_rotation(s));
    }
    s->px += s->dx * 0.5; s->py += s->dy * 0.5;
    s->rx = (int)jround(s->px); s->ry = (int)jround(s->py);
  } else {
    Segment *f = &g->seg[si - 1];
    int idx = f->nhist - ((f->size + 1) / 2 + (s->size + 1) / 2 - 1);
    if (idx < 0) idx = 0;
    SegHist fs = f->hist[idx];
    s->dx = fs.dx; s->dy = fs.dy;
    seg_rotate(g, s, seg_rotation(s));
    s->px = fs.rx; s->py = fs.ry;
    s->rx = fs.rx; s->ry = fs.ry;
  }
  return seg_update_for_move(g, s);
}

static void serpent_lost(Game *g);

static void serpent_update(Game *g) {
  Body *b = &g->body;
  int moved = 0, allOut = 1;
  for (int i = 0; i < b->nseg; i++) {
    moved |= seg_update(g, i);
    if (!seg_outside(g, &g->seg[i])) allOut = 0;
  }
  if (moved) { grid_rebuild(g); update_surface(g); b->dirty = 1; }
  if (b->loose && allOut && !b->looseDone) { b->looseDone = 1; serpent_lost(g); return; }
  if (g->tick > b->nextKillAllTick && !b->loose) {
    b->nextKillAllTick = g->tick + (int)jround(rnd_between(MS(10000), MS(15000)));
    SFX(g, SFX_SERPENT_ATTACK, 0);
    for (int i = 0; i < b->nseg; i++) game_timer_add(g, MS(500 + i * 100), TM_SEG_KILL, i, 0);
  }
}

/* ------------------------------------------------------------------ particles */

static Particle *part_new(Game *g, float x, float y, Col c, float vx, float vy) {
  if (g->noParticles || g->npart >= MAX_PARTICLES) return NULL;
  Particle *p = &g->part[g->npart++];
  memset(p, 0, sizeof *p);
  p->x = x; p->y = y; p->ox = x - vx; p->oy = y - vy;
  p->c = c; p->a = c.a;
  p->active = 1;
  return p;
}
static void part_dig(Game *g, float x, float y, Col c) {
  int n = (int)floor(scale_between(g->u.digSpeed, 0.5, 18, 1, 3));
  for (int i = 0; i < n; i++) part_new(g, x, y, c, (float)rnd_between(-0.25, 0.25), (float)rnd_between(-0.5, -0.1));
}
static void part_blood(Game *g, float x, float y) {
  int n = (int)jround(rnd_between(12, 18));
  for (int i = 0; i < n; i++) part_new(g, x, y, col_wiggle(BLOOD, 10), (float)rnd_between(-0.4, 0.4), (float)rnd_between(-0.6, -0.2));
}
static void part_fire(Game *g, float x, float y) {
  int n = (int)jround(rnd_between(15, 20));
  for (int i = 0; i < n; i++) {
    Timer *t = NULL;
    game_timer_add(g, MS(i * 20), TM_FIRE, i, n);
    if (g->ntimers > 0) t = &g->timers[g->ntimers - 1];
    if (t && t->type == TM_FIRE) { t->x = x; t->y = y; }
  }
}
static void fire_step(Game *g, Timer *t) {
  int i = t->a, n = t->b, smoke = (int)jround(n * 0.4), fire = n - smoke;
  Col c;
  int fade;
  if (i < smoke) {
    double k = (double)i / smoke;
    c = col_lerp(CA(190, 190, 190, 150), CA(40, 40, 40, 200), k);
    fade = 6;
  } else {
    double k = (double)(i - smoke) / fire;
    c = col_lerp(C(237, 65, 7), C(252, 244, 91), k);
    fade = 10;
  }
  int xs = (int)floor(rnd_between(0, 3)) - 1;
  for (int j = 0; j < 2; j++) {
    float px = t->x + j - 1 + xs, py = t->y + (j == 1 ? -1 : 2);
    Particle *p = part_new(g, px, py, c, 0.1f * (j - 1), -0.8f);
    if (p) p->fadeSpeed = fade;
  }
}
static void part_explosion(Game *g, float x, float y) {
  for (int i = 0; i < 3; i++) {
    game_timer_add(g, MS(i * 80), TM_EXPLODE_WAVE, i, 0);
    Timer *t = &g->timers[g->ntimers - 1];
    if (t->type == TM_EXPLODE_WAVE) { t->x = x; t->y = y; }
  }
}
static void explode_wave(Game *g, Timer *t) {
  static const Col W[3][2] = { { { 0, 0, 0, 255 }, { 214, 98, 26, 255 } }, { { 214, 98, 26, 255 }, { 235, 148, 35, 255 } },
                               { { 235, 148, 35, 255 }, { 235, 245, 56, 255 } } };
  Col c = W[t->a][(int)jround(frand())];
  int n = (int)jround(rnd_between(12, 18));
  for (int i = 0; i < n; i++) {
    Particle *p = part_new(g, t->x, t->y, col_wiggle(c, 3), (float)rnd_between(-0.7, 0.7), (float)rnd_between(-1, 1));
    if (p) { p->fadeDelay = 8; p->fadeSpeed = 30; }
  }
}
static void particles_update(Game *g) {
  const float dt = (1000.0f / 60.0f) / 100.0f, gdt = dt * dt;
  int w = 0;
  for (int i = 0; i < g->npart; i++) {
    Particle *p = &g->part[i];
    float tx = p->x, ty = p->y;
    p->x = 2 * p->x - p->ox;
    p->y = 2 * p->y - p->oy + gdt;
    p->ox = tx; p->oy = ty;
    if (p->x < g->partX0 || p->x >= g->partX1 || p->y < g->partY0 || p->y >= g->partY1) p->active = 0;
    if (p->renderCount >= p->fadeDelay) { p->a -= p->fadeSpeed; if (p->a < 0) p->a = 0; }
    if (p->a <= 0) p->active = 0;
    p->renderCount++;
    if (p->active) g->part[w++] = *p;
  }
  g->npart = w;
}

/* ------------------------------------------------------------------ timers */

void game_timer_add(Game *g, int delay, int type, int a, int b) {
  if (g->ntimers >= MAX_TIMERS) return;
  Timer *t = &g->timers[g->ntimers++];
  memset(t, 0, sizeof *t);
  t->at = g->tick + delay;
  t->type = type; t->a = a; t->b = b;
}

static void guy_die(Game *g, Guy *lg);
static Guy *guy_by_uid(Game *g, int uid) {
  for (int i = 0; i < g->nguys; i++) if (g->guys[i].uid == uid) return &g->guys[i];
  return NULL;
}

static void timers_run(Game *g) {
  for (int i = 0; i < g->ntimers;) {
    Timer t = g->timers[i];
    if (t.at > g->tick) { i++; continue; }
    memmove(&g->timers[i], &g->timers[i + 1], (size_t)(g->ntimers - i - 1) * sizeof(Timer));
    g->ntimers--;
    switch (t.type) {
    case TM_PURCHASE: game_purchase_gate(g, t.a); break;
    case TM_KILL_GUY: { Guy *lg = guy_by_uid(g, t.a); if (lg && lg->active && lg->alive) guy_die(g, lg); break; }
    case TM_SEG_KILL: if (t.a < g->body.nseg && g->planet == 4) g->seg[t.a].killFrames = 20; break;
    case TM_FIRE: fire_step(g, &t); break;
    case TM_EXPLODE_WAVE: explode_wave(g, &t); break;
    case TM_STORY: story_timer(g, t.a); break;
    }
  }
}

/* ------------------------------------------------------------------ upgrades */

int upg_unlocked(const Game *g, int i) {
  for (int k = 0; k < 4 && UPG[i].prereq[k] >= 0; k++)
    if (!g->u.purchased[UPG[i].prereq[k]]) return 0;
  return 1;
}

static void apply_upgrade(Game *g, int id) {
  Upgrades *u = &g->u;
  int *ap = u->aspisPer;
#define R(x) ((int)jround(x))
  switch (id) {
  case U_BETTER_DIRT: ap[PT_DIRT] = R(ap[PT_DIRT] * 2); break;
  case U_UNLOCK_GOLD: u->unlockGold = 1; break;
  case U_MORE_ASPIS_1: ap[PT_DIRT] = R(ap[PT_DIRT] * 2); ap[PT_GOLD] = R(ap[PT_GOLD] * 1.25); break;
  case U_MORE_ASPIS_2: ap[PT_DIRT] = R(ap[PT_DIRT] * 1.75); break;
  case U_MORE_ASPIS_2PT5: ap[PT_GOLD] = R(ap[PT_GOLD] * 1.6); break;
  case U_MORE_ASPIS_4: ap[PT_DIRT] = R(ap[PT_DIRT] * 1.6); ap[PT_GOLD] = R(ap[PT_GOLD] * 1.75); break;
  case U_GRAVE_1: ap[PT_TOMB] = 2; u->karma -= 5; break;
  case U_GRAVE_2: ap[PT_TOMB] = 8; u->karma -= 10; break;
  case U_UNLOCK_DIAMONDS: u->unlockDiamonds = 1; break;
  case U_DIAMOND_DEALS: ap[PT_DIAMOND] = R(ap[PT_DIAMOND] * 1.75); break;
  case U_BLOOD_DIAMONDS: ap[PT_DIAMOND] = R(ap[PT_DIAMOND] * 1.03); u->karma -= 20; u->bloodDiamonds = 1; break;
  case U_MORE_ASPIS_DIRT: ap[PT_DIRT] = R(ap[PT_DIRT] * 1.5); break;
  case U_MORE_ASPIS_GOLD: ap[PT_GOLD] = R(ap[PT_GOLD] * 1.8); break;
  case U_GRAVE_3: ap[PT_TOMB] = R(ap[PT_DIAMOND] * 0.25); u->karma -= 15; break;
  case U_GOLD_SEEKER: u->goldSeeker = 1; u->karma -= 10; break;
  case U_DIG_SPEED_1: u->digSpeed *= 2; break;
  case U_DIG_SPEED_2: u->digSpeed *= 1.5; break;
  case U_DIG_SPEED_3: u->digSpeed *= 1.25; break;
  case U_DIG_SPEED_4: u->digSpeed *= 2; break;
  case U_DIG_COUNT_1: case U_DIG_COUNT_2: u->digCount++; break;
  case U_DIG_COUNT_3: u->digCount += 2; break;
  case U_POP_1: u->freeWorkerCount = 2; u->populationPowerScale = 1.9; break;
  case U_POP_2: u->freeWorkerCount = 3; u->populationPowerScale = 1.8; break;
  case U_POP_3: u->freeWorkerCount = 5; u->populationPowerScale = 1.7; break;
  case U_POP_4: u->populationPowerScale = 1.6; break;
  case U_WORKER_EV: u->showWorkerEV = 1; break;
  case U_DEATH_MONEY: u->aspisOnDeathAsEvRate = 0.1; u->karma -= 20; break;
  case U_EXTRA_1: u->extraLittleGuyChance = 0.2; break;
  case U_EXTRA_2: u->extraLittleGuyChance = 0.4; break;
  case U_FREE_WORKERS: u->freeWorkerCount = 10; break;
  case U_RELIGION: u->religion = 1; story_religion(g); break;
  case U_AFTERLIFE: u->afterlife = 1; break;
  case U_EXPLOSIVES_1: u->explosionChance = 0.1; break;
  case U_EXPLOSIVES_2: u->explosionChance = 0.25; break;
  case U_EXPLOSIVES_3: u->explosionRadius *= 2; break;
  case U_SPAWNING_1: u->conceptionIntervalMs = 8000; break;
  case U_SPAWNING_2: u->conceptionIntervalMs *= 0.5; break;
  case U_SPAWNING_3: u->conceptionIntervalMs = jround(u->conceptionIntervalMs * 0.3); break;
  case U_TITHE_1: u->saintlyPctImmaculate = 0.75; u->saintlyPctMaculate = 0.5; break;
  case U_TITHE_2: u->saintlyPctImmaculate = 0.875; u->saintlyPctMaculate = 0.6; break;
  case U_TITHE_3: u->saintlyPctImmaculate = 1; u->saintlyPctMaculate = 0.7; break;
  case U_DIG_SPEED_5: u->digSpeed *= 1.75; break;
  case U_SERPENT: u->serpent = 1; story_serpent_unlocked(g); break;
  case U_EGG_HANDLING: u->eggHandling = 1; break;
  case U_DIG_SPEED_6: u->digSpeed *= 2.5; break;
  case U_DIG_SPEED_7: u->digSpeed *= 1.1; break;
  case U_SHIELDS: u->shieldsUnlocked = 1; break;
  case U_FINAL_PUSH: u->digSpeed *= 1.5; u->conceptionIntervalMs *= 0.74; u->explosionChance = 0.4; break;
  }
#undef R
}

static void update_spawn_cost(Game *g);

static void purchase(Game *g, int id) {
  if (g->u.purchased[id]) return;
  g->u.purchased[id] = 1;
  apply_upgrade(g, id);
  LOG(g, "[forschung] %s (%s)", UPG[id].title, UPG[id].id);
}

void game_purchase_gate(Game *g, int id) {
  purchase(g, id);
  g->body.dirty = 1;
  update_spawn_cost(g);
}

int upg_purchasable_count(const Game *g) {
  int n = 0;
  for (int i = 0; i < U_COUNT; i++)
    if (!g->u.purchased[i] && UPG[i].cost > 0 && upg_unlocked(g, i) && UPG[i].cost <= g->aspis) n++;
  return n;
}

int game_buy(Game *g, int id) {
  if (g->u.purchased[id] || UPG[id].cost <= 0 || !upg_unlocked(g, id)) return -1;
  if (UPG[id].cost > g->aspis) return 0;
  purchase(g, id);
  g->aspis -= UPG[id].cost;
  update_spawn_cost(g);
  g->body.dirty = 1;
  g->saveRequest = 1;
  return 1;
}

/* ------------------------------------------------------------------ little guys */

static void guy_add_prev(Guy *lg, int x, int y) {
  if (lg->nprev >= 4) { memmove(lg->prev[0], lg->prev[1], 3 * sizeof lg->prev[0]); lg->nprev = 3; }
  lg->prev[lg->nprev][0] = x; lg->prev[lg->nprev][1] = y;
  lg->nprev++;
}

static void angle_to_orient(double angle, int *ox, int *oy) {
  double slice = M_PI / 2, off = slice / 2;
  double n = fmod(angle - off, 2 * M_PI);
  if (n < 0) n += 2 * M_PI;
  int idx = (int)floor(n / slice);
  switch (idx) {
  case 0: *ox = 0; *oy = 1; break;
  case 1: *ox = -1; *oy = 0; break;
  case 2: *ox = 0; *oy = -1; break;
  case 3: *ox = 1; *oy = 0; break;
  default: *ox = 0; *oy = -1; break;
  }
}

static void guy_update_orientation(Game *g, Guy *lg) {
  if (lg->standOn < 0) return;
  Pixel *p = PX(g, lg->standOn);
  if (get_pixel(g, p->x + lg->ox, p->y + lg->oy) < 0) return;
  static const int O[4][2] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };
  for (int k = 0; k < 4; k++)
    if (get_pixel(g, p->x + O[k][0], p->y + O[k][1]) < 0) { lg->ox = O[k][0]; lg->oy = O[k][1]; return; }
}

static int surface_at(Game *g, int x, int y) {
  int i = get_pixel(g, x, y);
  return i >= 0 && g->px[i].surface ? i : -1;
}

static int guy_find_stand(Game *g, Guy *lg) {
  int i = surface_at(g, lg->px, lg->py);
  if (i >= 0) return i;
  i = surface_at(g, lg->px - lg->ox, lg->py - lg->oy);
  if (i >= 0) return i;
  return body_closest_surface(g, lg->px, lg->py);
}

static void guy_go_nearest(Game *g, Guy *lg) {
  int sp = guy_find_stand(g, lg);
  if (sp < 0) { guy_die(g, lg); return; }
  lg->standOn = sp;
  Pixel *p = PX(g, sp);
  angle_to_orient(atan2(p->y - g->body.cy, p->x - g->body.cx), &lg->ox, &lg->oy);
  guy_update_orientation(g, lg);
  lg->px = p->x + lg->ox; lg->py = p->y + lg->oy;
  lg->framesSinceMove = 0;
  lg->nprev = 0;
}

static void handle_digs_complete(Game *g, const int *pix, int n);
static void handle_death(Game *g, Guy *lg);

static void guy_die(Game *g, Guy *lg) {
  if (!lg->alive) return;
  lg->alive = 0;
  if (lg->deathByEgg || lg->deathBySerpent) lg->explosive = 0;
  if (lg->explosive) {
    int r = g->u.explosionRadius, rem[256], nr = 0;
    for (int x = lg->px - r; x < lg->px + r; x++)
      for (int y = lg->py - r; y < lg->py + r; y++) {
        double dx = lg->px - x, dy = lg->py - y;
        if (sqrt(dx * dx + dy * dy) > r) continue;
        int i = get_pixel(g, x, y);
        if (i < 0) continue;
        if (g->px[i].type == PT_EGG && !g->u.eggHandling) continue;
        if (g->px[i].type == PT_MAGIC) continue;
        int dup = 0;
        for (int k = 0; k < nr; k++) dup |= rem[k] == i;
        if (!dup && nr < 256) rem[nr++] = i;
      }
    SFX(g, SFX_DEATH_EXPLODE, 0);
    for (int k = 0; k < nr; k++) remove_pixel_nosurf(g, rem[k]);
    if (nr) update_surface(g);
    handle_digs_complete(g, rem, nr);
  }
  if (lg->deathByEgg) SFX(g, SFX_DEATH_EGG, 0);
  else if (lg->deathBySerpent) SFX(g, SFX_DEATH_SERPENT, 0);
  else if (g->u.afterlife) SFX(g, lg->saintly ? SFX_DEATH_ASCEND : SFX_DEATH_DESCEND, 0);
  handle_death(g, lg);
}

static void guy_set_inactive(Game *g, Guy *lg) {
  if (!lg->active) return;
  lg->active = 0;
  g->stats.deathCount++;
}

static void guy_bury(Game *g, Guy *lg) {
  int x, y;
  if (lg->dug >= 0) { x = g->px[lg->dug].x; y = g->px[lg->dug].y; }
  else { x = lg->px + lg->ox; y = lg->py + lg->oy; }
  if (add_pixel(g, x, y, PT_TOMB) >= 0) {
    update_surface(g);
    SFX(g, SFX_DEATH_REGULAR, 0);
  }
  guy_set_inactive(g, lg);
}

static void guy_ascend(Game *g, Guy *lg) {
  if (!lg->hasAsc) { lg->hasAsc = 1; lg->ax = lg->px - g->body.cx; lg->ay = lg->py - g->body.cy; }
  double ang = atan2(lg->ay, lg->ax), dist = sqrt(lg->ax * lg->ax + lg->ay * lg->ay);
  dist += lg->saintly ? 0.1 : -0.1;
  lg->ax = dist * cos(ang); lg->ay = dist * sin(ang);
  lg->px = (int)jround(lg->ax) + g->body.cx;
  lg->py = (int)jround(lg->ay) + g->body.cy;
  lg->ascPct += 1;
  if (lg->ascPct >= 100) guy_set_inactive(g, lg);
}

static void guy_finish_digging(Game *g, Guy *lg) {
  if (!lg->digging) return;
  lg->digging = 0;
  if (lg->dug >= 0) {
    int d = lg->dug;
    remove_pixel(g, d);
    handle_digs_complete(g, &d, 1);
    Pixel *p = PX(g, d);
    SFX(g, SFX_DIG_FINISH, p->type == PT_DIRT || pixel_act_like_dirt(g, p) ? PT_DIRT : p->type);
  }
  guy_go_nearest(g, lg);
  lg->digsRemaining--;
  if (lg->digsRemaining <= 0) guy_die(g, lg);
}

static void guy_dig(Game *g, Guy *lg) {
  if (!lg->digging) return;
  if (lg->dug < 0 || !g->px[lg->dug].alive) {
    guy_go_nearest(g, lg);
    lg->dug = lg->standOn;
    if (lg->dug < 0 || !lg->alive) { lg->digging = 0; return; }
  }
  int did = 0;
  Pixel *p = PX(g, lg->dug);
  if (lg->diggingFrames % 60 == 0) { pixel_damage(g, p, g->u.digSpeed * 60); did = 1; }
  lg->diggingFrames++;
  if (pixel_get_health(g, p) <= 0) guy_finish_digging(g, lg);
  else if (did) SFX(g, SFX_DIG_DMG, p->type == PT_DIRT || pixel_act_like_dirt(g, p) ? PT_DIRT : p->type);
}

static double vdist(double ax, double ay, double bx, double by) { return sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

// LittleGuy.move(): step to a neighbouring standing spot, keeping the walking direction
static void guy_move(Game *g, Guy *lg, int dir) {
  if (lg->prevDir != dir) { lg->nprev = 0; lg->prevDir = dir; }
  int cx = lg->px, cy = lg->py;
  int sur[9], ns = 0, any = 0;
  for (int dx = -1; dx <= 1; dx++)
    for (int dy = -1; dy <= 1; dy++) {
      int i = get_pixel(g, cx + dx, cy + dy);
      if (i < 0) continue;
      any = 1;
      if (g->px[i].surface) sur[ns++] = i;
    }
  if (!any) { guy_go_nearest(g, lg); return; }
  typedef struct { int x, y, ox, oy, rx; } Cand;
  Cand cand[36];
  int nc = 0;
  static const int E[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
  int W = g->body.w, H = g->body.h;
  for (int s = 0; s < ns; s++) {
    Pixel *p = PX(g, sur[s]);
    for (int e = 0; e < 4; e++) {
      int ex = p->x + E[e][0], ey = p->y + E[e][1];
      if (get_pixel(g, ex, ey) >= 0) continue;
      if (ex == cx && ey == cy) continue;
      int was = 0;
      for (int k = 0; k < lg->nprev; k++) if (lg->prev[k][0] == ex && lg->prev[k][1] == ey) { was = 1; break; }
      if (was) continue;
      Cand c = { ex, ey, E[e][0], E[e][1], ex };
      // rotate into "up" orientation; only x is compared afterwards
      if (lg->ox == 0 && lg->oy == 1) c.rx = W - 1 - ex;
      else if (lg->ox == -1 && lg->oy == 0) c.rx = W - 1 - ey;
      else if (lg->ox == 1 && lg->oy == 0) c.rx = ey;
      cand[nc++] = c;
    }
  }
  (void)H;
  if (nc == 0) { guy_go_nearest(g, lg); return; }
  int sel = 0;
  double cur = W > H ? W : H;
  for (int i = 0; i < nc; i++) {
    double d = vdist(cand[i].x, cand[i].y, cx, cy);
    if (d < cur || (d == cur && (dir < 0 ? cand[i].rx < cand[sel].rx : cand[i].rx > cand[sel].rx))) { sel = i; cur = d; }
  }
  lg->ox = cand[sel].ox; lg->oy = cand[sel].oy;
  lg->px = cand[sel].x; lg->py = cand[sel].y;
  guy_add_prev(lg, lg->px, lg->py);
  lg->standOn = guy_find_stand(g, lg);
  guy_update_orientation(g, lg);
  lg->framesSinceMove = 0;
  SFX(g, SFX_WALK, g->body.kind);
}

static void guy_wander(Game *g, Guy *lg) {
  if (lg->digging || lg->framesSinceMove < 10) return;
  if (!(frand() * 100 <= 2)) return;
  double th = lg->prevDir < 0 ? 0.9 : 0.1;
  guy_move(g, lg, frand() > th ? 1 : -1);
}

static void guy_start_digging(Game *g, Guy *lg) {
  if (lg->digging) return;
  lg->digging = 1;
  lg->diggingFrames = 0;
  lg->dug = guy_find_stand(g, lg);
  if (lg->dug < 0) lg->digging = 0;
}

static void guy_update(Game *g, Guy *lg) {
  if (!lg->active) return;
  if (!lg->alive) {
    lg->framesSinceDeath++;
    if (lg->deathByEgg) { if (lg->framesSinceDeath >= 40) guy_set_inactive(g, lg); }
    else if (g->u.afterlife) guy_ascend(g, lg);
    else guy_bury(g, lg);
    return;
  }
  lg->framesSinceMove++;
  if (lg->standOn < 0 || !g->px[lg->standOn].alive || g->px[lg->standOn].health <= 0) {
    lg->standOn = guy_find_stand(g, lg);
    if (lg->digging) lg->dug = lg->standOn;
  }
  if (lg->standOn < 0) { guy_die(g, lg); return; }
  Pixel *sp = PX(g, lg->standOn);
  if (sp->type == PT_EGG && !g->u.eggHandling) { lg->deathByEgg = 1; guy_die(g, lg); return; }
  if (sp->type == PT_SERPENT && sp->white) {
    if (!lg->shielded) { lg->deathBySerpent = 1; guy_die(g, lg); return; }
    if (!lg->blocking) { lg->blocking = 1; SFX(g, SFX_SHIELD_BLOCK, 0); }
  } else lg->blocking = 0;
  guy_update_orientation(g, lg);
  lg->px = sp->x + lg->ox; lg->py = sp->y + lg->oy;
  int forced = 0;
  if (g->u.goldSeeker)
    forced = (g->u.unlockGold && sp->type == PT_GOLD) || (g->u.unlockDiamonds && sp->type == PT_DIAMOND) || sp->type == PT_MAGIC;
  if (forced || frand() < 0.005) guy_start_digging(g, lg);
  if (lg->digging) guy_dig(g, lg);
  else guy_wander(g, lg);
}

static Guy *guy_spawn(Game *g, int x, int y, int immaculate) {
  if (g->nguys >= GUY_ARR) return NULL;
  Guy *lg = &g->guys[g->nguys++];
  memset(lg, 0, sizeof *lg);
  lg->uid = ++g->nextUid;
  lg->px = x; lg->py = y;
  angle_to_orient(atan2(y - g->body.cy, x - g->body.cx), &lg->ox, &lg->oy);
  lg->head = col_wiggle(HEAD_COLORS[(int)floor(frand() * 12)], 5);
  lg->standOn = lg->dug = -1;
  lg->alive = lg->active = 1;
  lg->immaculate = immaculate;
  lg->digsRemaining = g->u.digCount;
  lg->saintly = frand() < (immaculate ? g->u.saintlyPctImmaculate : g->u.saintlyPctMaculate);
  lg->explosive = frand() < g->u.explosionChance;
  guy_add_prev(lg, x, y);
  guy_go_nearest(g, lg);
  return lg;
}

static int guys_count(const Game *g, int which) { // 0 all active, 1 maculate, 2 alive
  int n = 0;
  for (int i = 0; i < g->nguys; i++) {
    const Guy *lg = &g->guys[i];
    if (!lg->active) continue;
    if (which == 1 && lg->immaculate) continue;
    if (which == 2 && !lg->alive) continue;
    n++;
  }
  return n;
}

static void guys_compact(Game *g) {
  int w = 0, removed = 0;
  for (int i = 0; i < g->nguys; i++) {
    if (g->guys[i].active) g->guys[w++] = g->guys[i];
    else removed++;
  }
  g->nguys = w;
  if (removed) {
    update_spawn_cost(g);
    if (g->body.kind != BK_SERPENT) update_darkness(g);
  }
}

/* ------------------------------------------------------------------ game flow */

static void update_spawn_cost(Game *g) {
  int paid = guys_count(g, 1) + 1 - g->u.freeWorkerCount;
  if (paid < 0) paid = 0;
  g->spawnCost = (int64_t)floor(pow(paid, g->u.populationPowerScale));
  if (g->u.shieldsUnlocked) g->shieldCost = (int64_t)guys_count(g, 2) * 302;
}

double game_calc_ev(const Game *g) {
  const Body *b = &g->body;
  if (g->planet > 4 || b->nsurf == 0) return 0;
  double tot = 0;
  for (int k = 0; k < b->nsurf; k++) {
    int t = g->px[g->surf[k]].type;
    if (t == PT_GOLD && !g->u.unlockGold) t = PT_DIRT;
    else if (t == PT_DIAMOND && !g->u.unlockDiamonds) t = PT_DIRT;
    else if (t == PT_EGG && !g->u.eggHandling) continue;
    tot += g->u.aspisPer[t];
  }
  return tot / b->nsurf * g->u.digCount;
}

static void sky_set(Game *g, Col top, Col bot, int frames) {
  if (g->skyTop.r == top.r && g->skyTop.g == top.g && g->skyTop.b == top.b && g->skyBot.r == bot.r && g->skyBot.g == bot.g &&
      g->skyBot.b == bot.b && g->skyDur >= 0)
    return;
  g->prevTop = g->skyTop; g->prevBot = g->skyBot;
  g->skyTop = top; g->skyBot = bot;
  g->skyFrame = 0; g->skyDur = frames;
}

static void sky_for_planet(Game *g, int frames) {
  switch (planet_kind(g->planet)) {
  case BK_SWISS: sky_set(g, C(238, 219, 255), C(206, 255, 204), frames); break;
  case BK_SPIKY: sky_set(g, C(250, 250, 250), C(212, 212, 212), frames); break;
  case BK_SERPENT: sky_set(g, C(0, 0, 0), C(0, 0, 0), frames); break;
  default: sky_set(g, C(237, 253, 255), C(185, 230, 250), frames); break;
  }
}

void game_egg_sky(Game *g) {
  sky_set(g, C(230, 39, 61), C(96, 18, 117), 240);
  SFX(g, SFX_SKY_CHANGE, 0);
}

static void hourglass_init(Game *g);

static void body_init(Game *g) {
  Body *b = &g->body;
  memset(b, 0, sizeof *b);
  b->magic = -1;
  int kind = planet_kind(g->planet);
  b->kind = kind;
  b->dirt = kind == BK_SWISS ? DV_GOOP : kind == BK_SPIKY ? DV_ICE : DV_DIRT;
  b->hmod = kind == BK_SWISS ? 1.5f : kind == BK_SPIKY ? 2.0f : kind == BK_EGG ? 2.5f : 1.0f;
  if (kind == BK_SERPENT) {
    gen_serpent(g, 20);
    b->nextKillAllTick = g->tick + MS(15000);
  } else {
    int r = PLANET_RADIUS[kind];
    if (kind == BK_SPIKY) gen_circular(g, r, 3.0 / 35 * 3, 0.015 / 35 * 20, 2 * M_PI);
    else gen_circular(g, r, 3.0 / 35, 0.015 / 35, 1.8 * M_PI);
    if (kind == BK_SWISS) swissify(g);
    if (kind == BK_SPIKY) emplace_magic(g);
    if (kind == BK_EGG) emplace_egg(g);
  }
  grid_rebuild(g);
  b->initialCount = b->live;
  b->lastDarkTick = 0;
  update_surface(g);
  update_darkness(g);
  b->dirty = 1;
  g->fullRedraw = 1;
}

static void go_next_body(Game *g) {
  // previous body done: workers leave (they count as "deaths" like in the original)
  for (int i = 0; i < g->nguys; i++) guy_set_inactive(g, &g->guys[i]);
  g->nguys = 0;
  g->npart = 0;
  g->planet++;
  // drop timers that belonged to the old body
  for (int i = 0; i < g->ntimers;) {
    int t = g->timers[i].type;
    if (t == TM_KILL_GUY || t == TM_SEG_KILL || t == TM_FIRE || t == TM_EXPLODE_WAVE) {
      memmove(&g->timers[i], &g->timers[i + 1], (size_t)(g->ntimers - i - 1) * sizeof(Timer));
      g->ntimers--;
    } else i++;
  }
  g->planetChanged = 1;
  if (g->planet > 4) { memset(&g->body, 0, sizeof g->body); g->body.magic = -1; g->body.nsurf = 0; return; }
  body_init(g);
  g->zoomActive = 1; g->zoomT = 0; g->zoomDur = MS(2000);
  g->zoomFromOne = g->planet != 4;
  LOG(g, "[planet] %d: %s, %d Pixel", g->planet + 1, planet_name(g->planet), g->body.initialCount);
  if (g->planet == 4) {
    purchase(g, U_PG4);
    hourglass_init(g);
    SFX(g, SFX_SERPENT_REVEAL, 0);
    game_timer_add(g, MS(250), TM_STORY, 1004, 0);
  } else {
    SFX(g, SFX_NEXT_PLANET, g->planet);
    if (g->planet == 1) game_timer_add(g, MS(500), TM_STORY, 1001, 0);
    else if (g->planet == 2) game_timer_add(g, MS(500), TM_STORY, 1002, 0);
    else if (g->planet == 3) game_timer_add(g, MS(500), TM_STORY, 1003, 0);
  }
  sky_for_planet(g, 120);
  update_spawn_cost(g);
  g->saveRequest = 2; // planet start: save now
}

static void end_game(Game *g, int won) {
  if (g->state != GS_RUNNING) return;
  g->state = GS_ENDING;
  g->spawningAllowed = 0;
  LOG(g, "[ende] %s nach %.0f s, %d Klicks, %d Bloecke, %d Arbeiter, Karma %.0f", won ? "gewonnen" : "verloren",
      g->stats.runtimeS, g->stats.clickCount, g->stats.digCount, g->stats.deathCount, g->u.karma);
  story_game_over(g, won);
}

void game_show_end_art(Game *g) {
  g->hg.init = 0;
  g->artInit = 1;
  g->artOpacity = 0;
  g->zoomActive = 1; g->zoomT = 0; g->zoomDur = MS(20000); g->zoomFromOne = 0;
  g->gameOverRequest = 1;
}

static void update_health(Game *g) {
  if (g->state == GS_LOST || g->state == GS_WON) return;
  if (g->planet <= 4 && g->body.live <= 0) {
    go_next_body(g);
    if (g->planet > 4) {
      SFX(g, SFX_SERPENT_DEATH, 0);
      end_game(g, 1);
    }
  }
}

static void bloody_around(Game *g, int cx, int cy) {
  part_blood(g, (float)cx, (float)cy);
  int r = (int)jround(rnd_between(2, 4));
  for (int x = cx - r; x < cx + r; x++)
    for (int y = cy - r; y < cy + r; y++) {
      if (sqrt((double)(cx - x) * (cx - x) + (double)(cy - y) * (cy - y)) > r) continue;
      int i = get_pixel(g, x, y);
      if (i < 0 || !g->px[i].surface || g->px[i].bloodied) continue;
      g->px[i].bloodied = 1;
      g->px[i].blood = col_wiggle(BLOOD, 10);
      g->body.dirty = 1;
    }
}

static void handle_digs_complete(Game *g, const int *pix, int n) {
  if (n == 0) return;
  g->stats.digCount += n;
  g->knowsDirt = 1;
  int64_t total = 0;
  int dia = 0, magic = 0;
  double sx = 0, sy = 0;
  for (int k = 0; k < n; k++) {
    Pixel *p = PX(g, pix[k]);
    int v = g->u.aspisPer[p->type];
    if ((p->type == PT_GOLD && !g->u.unlockGold) || (p->type == PT_DIAMOND && !g->u.unlockDiamonds)) v = g->u.aspisPer[PT_DIRT];
    total += v;
    if (g->u.unlockDiamonds && p->type == PT_DIAMOND) dia = 1;
    if (p->type == PT_MAGIC) magic = 1;
    sx += p->x; sy += p->y;
  }
  g->aspis += total;
  int ax = (int)jround(sx / n), ay = (int)jround(sy / n);
  Col c = pixel_render_color(g, PX(g, pix[0]), NULL);
  c.a = 255;
  part_dig(g, (float)ax, (float)ay, c);
  if (dia) story_first_diamond(g);
  if (magic) story_magic_discovered(g);
  if (!g->story.magicDiscoveryInProgress && g->story.magicDiscoveryInterrupted) story_magic_analyzed(g);

  double h = body_health(g);
  int kind = g->body.kind;
  if (g->planet <= 4) {
    if (kind == BK_CIRCLE) story_first_planet(g, h);
    else if (kind == BK_SWISS) story_swiss1(g, h);
    else if (kind == BK_SPIKY) story_foreman_death(g, h);
    else if (kind == BK_EGG) {
      story_egg_planet_health(g, h);
      story_egg_reveal(g, g->body.eggReveal);
      if (g->body.eggReveal > 0) {
        int only = 1;
        for (int i = 0; i < g->body.npx && only; i++) if (g->px[i].alive && g->px[i].type != PT_EGG) only = 0;
        if (only) purchase(g, U_PG3);
      }
    } else if (kind == BK_SERPENT) story_serpent_health(g, h);
  }
  update_health(g);
  if (g->u.showWorkerEV) g->workerEv = rnd_i64(game_calc_ev(g));
}

static void handle_death(Game *g, Guy *lg) {
  g->knowsDeath = 1;
  story_son_dead(g);
  if (g->u.afterlife) {
    g->u.karma += lg->saintly ? 1.0 / 3 : -1;
    g->aspis += g->u.aspisPer[PT_TOMB];
  }
  if (g->u.aspisOnDeathAsEvRate > 0) g->aspis += rnd_i64(g->workerEv * g->u.aspisOnDeathAsEvRate);
  if (lg->deathByEgg) { g->knowsEggDeath = 1; part_fire(g, (float)lg->px, (float)lg->py); }
  else if (lg->explosive) part_explosion(g, (float)lg->px, (float)lg->py);
  else if (lg->deathBySerpent) part_blood(g, (float)lg->px, (float)lg->py);
  if (g->blood) bloody_around(g, lg->px, lg->py);
}

static void spawn(Game *g, int x, int y, int immaculate) {
  if (!g->spawningAllowed || g->planet > 4) return;
  if (!immaculate && g->spawnCost > g->aspis) return;
  if (guys_count(g, 0) >= MAX_GUYS && !immaculate) return;
  Guy *lg = guy_spawn(g, x, y, immaculate);
  if (!lg) return;
  if (g->shieldActive) lg->shielded = 1;
  if (!immaculate) {
    g->aspis -= g->spawnCost;
    if (frand() < g->u.extraLittleGuyChance) {
      int r = body_random_surface(g);
      if (r >= 0) spawn(g, g->px[r].x, g->px[r].y, 1);
    }
  }
  update_spawn_cost(g);
}

int game_try_spawn_at(Game *g, double bx, double by) {
  if (g->state != GS_RUNNING || g->planet > 4) return -1;
  g->stats.clickCount++;
  int sp = body_closest_surface(g, bx, by);
  if (sp < 0) return -1;
  if (!g->spawningAllowed) return -1;
  if (g->spawnCost > g->aspis) return 0;
  if (guys_count(g, 0) >= MAX_GUYS) return -2;
  spawn(g, g->px[sp].x, g->px[sp].y, 0);
  return 1;
}

static void auto_spawn(Game *g) {
  if (g->planet > 4 || g->u.conceptionIntervalMs <= 0) return;
  if (g->tick - g->lastConceptionTick > MS(g->u.conceptionIntervalMs)) {
    double x = frand() * g->body.w, y = frand() * g->body.h;
    int sp = body_closest_surface(g, x, y);
    if (sp >= 0) spawn(g, g->px[sp].x, g->px[sp].y, 1);
    g->lastConceptionTick = g->tick;
  }
}

int game_activate_shield(Game *g) {
  if (g->shieldActive || !g->u.shieldsUnlocked || g->state != GS_RUNNING) return -1;
  if (g->shieldCost > g->aspis) return 0;
  if (guys_count(g, 0) == 0) return -1;
  g->aspis -= g->shieldCost;
  g->shieldActive = 1;
  g->shieldEndTick = g->tick + MS(3000);
  SFX(g, SFX_SHIELD_ON, 0);
  for (int i = 0; i < g->nguys; i++) if (g->guys[i].active && g->guys[i].alive) g->guys[i].shielded = 1;
  return 1;
}

static void deactivate_shield(Game *g) {
  if (!g->shieldActive) return;
  g->shieldActive = 0;
  SFX(g, SFX_SHIELD_OFF, 0);
  for (int i = 0; i < g->nguys; i++) if (g->guys[i].active && g->guys[i].alive) g->guys[i].shielded = 0;
}

void game_research_closed(Game *g) {
  if (g->u.bloodDiamonds && !g->bloodDiamondEffectShown) {
    g->bloodDiamondEffectShown = 1;
    if (g->nguys > 0) {
      Guy *v = &g->guys[0];
      guy_die(g, v);
      bloody_around(g, v->px, v->py);
    } else if (g->planet <= 4) {
      int r = body_random_surface(g);
      if (r >= 0) bloody_around(g, g->px[r].x, g->px[r].y);
    }
  }
}

/* ------------------------------------------------------------------ final level */

static void serpent_lost(Game *g) {
  // the serpent escaped the screen: nothing left
  g->planet = 5;
  for (int i = 0; i < g->nguys; i++) guy_set_inactive(g, &g->guys[i]);
  g->nguys = 0;
  memset(&g->body, 0, sizeof g->body);
  g->body.magic = -1;
  end_game(g, 0);
}

static void final_level_lost(Game *g) {
  if (g->planet != 4) { end_game(g, 0); return; }
  LOG(g, "[schlange] Zeit abgelaufen");
  g->body.loose = 1;
  for (int i = 0; i < g->body.nseg; i++) g->seg[i].loose = 1;
  g->spawningAllowed = 0;
  g->blood = 1;
  for (int i = 0; i < g->nguys; i++) game_timer_add(g, (int)rnd_between(0, MS(2000)), TM_KILL_GUY, g->guys[i].uid, 0);
}

static void hourglass_init(Game *g) {
  Hourglass *h = &g->hg;
  memset(h, 0, sizeof *h);
  h->duration = 3 * 60;
  h->topBottom = (int)ceil(HG_H * 5 / 100.0);
  for (int y = 0; y < HG_H; y++) h->glassX[y] = -1;
  int gw = (int)floor(HG_W * 90 / 100.0), gm = (int)ceil((HG_W - gw) / 2.0);
  int gh = HG_H - 2 * h->topBottom, gv = (int)ceil(gh * 30 / 100.0), waist = gh - 2 * gv;
#define OUT(xx, yy) do { int ky = (int)jround(yy); if (ky >= 0 && ky < HG_H && h->glassX[ky] < 0) h->glassX[ky] = (int)jround(xx); } while (0)
  for (int j = 0; j < 2; j++) {
    int yo = h->topBottom + j * (gv + waist);
    for (int y = yo; y < yo + gv; y++) OUT(gm, y);
  }
  double ax = gm, ay = h->topBottom + gv, bx = HG_W - gm - 1;
  double a = (-4 * (waist / 2.0)) / ((ax - bx) * (ax - bx));
  int cxh = HG_W / 2, cyh = HG_H / 2;
  for (double x = ax; x < cxh - 1; x += 0.25) {
    double y = ay + a * (x - ax) * (x - bx);
    int px = (int)jround(x), py = (int)jround(y);
    OUT(px, py);
    OUT(px, HG_H - py - 1);
  }
#undef OUT
  int ymin = (int)jround(cyh * 30 / 100.0), ymax = cyh, xmin = 1 << 30, count = 0;
  for (int y = ymin; y < ymax; y++) {
    int lb = h->glassX[y] + 3, rb = HG_W - lb;
    if (lb < xmin) xmin = lb;
    for (int x = lb; x < rb; x++) { h->hasStatic[y][x] = 1; h->staticSand[y][x] = col_wiggle(C(194, 167, 95), 10); count++; }
  }
  h->sandMinX = xmin;
  h->secondsPerSand = h->duration / (count ? count : 1);
  h->init = 1;
  h->dirty = 1;
}

static int sand_occupied(Hourglass *h, int x, int y, Sand *self) {
  for (int i = 0; i < h->nphys; i++) if (&h->phys[i] != self && h->phys[i].rx == x && h->phys[i].ry == y) return 1;
  return 0;
}

static void hourglass_drop(Game *g) {
  Hourglass *h = &g->hg;
  int top = -1;
  for (int y = 0; y < HG_H && top < 0; y++)
    for (int x = 0; x < HG_W; x++) if (h->hasStatic[y][x]) { top = y; break; }
  if (top < 0) {
    if (!h->timesUp) { h->timesUp = 1; final_level_lost(g); }
    h->nqueue = 0;
    return;
  }
  int xs[HG_W], n = 0;
  for (int x = 0; x < HG_W; x++) if (h->hasStatic[top][x]) xs[n++] = x;
  double r = 0;
  for (int i = 0; i < 5; i++) r += frand();
  r /= 5;
  h->hasStatic[top][xs[(int)floor(r * n)]] = 0;
  for (int y = 0; y < HG_H; y++)
    for (int x = 0; x < HG_W; x++)
      if (h->hasStatic[y][x] && frand() <= 0.05) h->staticSand[y][x] = col_wiggle(C(194, 167, 95), 5);
  if (h->nqueue < 64) {
    Sand *s = &h->queue[h->nqueue++];
    memset(s, 0, sizeof *s);
    s->x = s->px = HG_W / 2; s->y = s->py = HG_H / 2;
    s->rx = s->prx = HG_W / 2; s->ry = s->pry = HG_H / 2;
    s->active = 1;
    s->c = col_wiggle(C(194, 167, 95), 10);
  }
}

static void hourglass_update(Game *g) {
  Hourglass *h = &g->hg;
  if (!h->init) return;
  double before = floor(h->elapsed / h->secondsPerSand), after;
  h->elapsed += 1.0 / TICKS_PER_S;
  after = floor(h->elapsed / h->secondsPerSand);
  if (after > before) { hourglass_drop(g); h->dirty = 1; }
  if (h->nqueue > 0 && !sand_occupied(h, HG_W / 2, HG_H / 2, NULL) && h->nphys < 512) {
    h->phys[h->nphys++] = h->queue[0];
    memmove(&h->queue[0], &h->queue[1], (size_t)(h->nqueue - 1) * sizeof(Sand));
    h->nqueue--;
  }
  int xmin = h->sandMinX, xmax = HG_W - h->sandMinX, ymax = HG_H - h->topBottom - 1;
  for (int i = 0; i < h->nphys; i++) {
    Sand *s = &h->phys[i];
    if (!s->active) continue;
    double vx = s->x - s->px, vy = s->y - s->py;
    if (s->slipped) { s->slipped = 0; vx = 0; vy *= 0.25; }
    s->px = s->x; s->py = s->y; s->prx = s->rx; s->pry = s->ry;
    double nx = s->x + vx, ny = s->y + vy + 0.1 * 0.5;
    nx = clampd(nx, xmin, xmax - 1); ny = clampd(ny, 0, ymax);
    int rx = (int)jround(nx), ry = (int)jround(ny), atop = 0;
    while (sand_occupied(h, rx, ry, s)) { atop = 1; ry--; if (ry <= 0) break; }
    if (atop) {
      int c[2][2] = { { rx - 1, ry + 1 }, { rx + 1, ry + 1 } };
      if (frand() < 0.5) { int t0 = c[0][0], t1 = c[0][1]; c[0][0] = c[1][0]; c[0][1] = c[1][1]; c[1][0] = t0; c[1][1] = t1; }
      for (int k = 0; k < 2; k++) {
        int cx = (int)clampd(c[k][0], xmin, xmax - 1), cy = (int)clampd(c[k][1], 0, ymax);
        if (!sand_occupied(h, cx, cy, s)) { rx = cx; ry = cy; nx = cx; ny = cy; s->slipped = 1; break; }
      }
    }
    if (s->rx == rx && s->ry == ry) { if (++s->unmoved >= 10) s->active = 0; }
    else { s->unmoved = 0; h->dirty = 1; }
    s->rx = rx; s->ry = ry; s->x = (float)nx; s->y = (float)ny;
  }
}

/* ------------------------------------------------------------------ main tick */

double game_zoom_progress(const Game *g) {
  if (!g->zoomActive) return 1;
  double t = g->zoomT / g->zoomDur;
  if (t > 1) t = 1;
  t -= 1;
  return t * t * t + 1;
}

void game_set_dialog_pause(Game *g, int paused) { g->dialogsPaused = paused; }

void game_tick(Game *g) {
  g->tick++;
  if (g->state == GS_RUNNING || g->state == GS_ENDING) g->stats.runtimeS += 1.0 / TICKS_PER_S;
  timers_run(g);
  auto_spawn(g);
  if (g->skyDur >= 0) {
    if (g->skyFrame > g->skyDur) g->skyDur = -1;
    else g->skyFrame++;
  }
  if (g->zoomActive) {
    g->zoomT++;
    if (g->zoomT >= g->zoomDur) g->zoomActive = 0;
  }
  if (g->hg.init) hourglass_update(g);
  if (g->planet <= 4) {
    Body *b = &g->body;
    if (b->kind == BK_SERPENT) serpent_update(g);
    else if (b->darkPending && g->tick - b->lastDarkTick > MS(500)) update_darkness(g);
    if (b->magic >= 0 && g->px[b->magic].alive) {
      if (b->magicFrames >= 15) {
        b->magicIdx = b->magicNext;
        b->magicNext = (int)jround(rnd_between(0, 6));
        if (b->magicNext == b->magicIdx) b->magicNext = (b->magicNext + 1) % 7;
        b->magicFrames = 0;
      } else b->magicFrames++;
      b->magicCol = col_lerp(MAGIC_COLS[b->magicIdx], MAGIC_COLS[b->magicNext], b->magicFrames / 15.0);
      if (!pixel_act_like_dirt(g, &g->px[b->magic])) b->dirty = 1;
    }
  }
  for (int i = 0; i < g->nguys; i++) guy_update(g, &g->guys[i]);
  guys_compact(g);
  if (g->shieldActive && g->tick >= g->shieldEndTick) deactivate_shield(g);
  if (g->artInit) {
    if (g->artOpacity < 1) { g->artOpacity += 1.0 / (10 * 60); if (g->artOpacity > 1) g->artOpacity = 1; }
    if (!g->zoomActive && !g->finalShown) {
      g->finalShown = 1;
      g->state = g->artWon ? GS_WON : GS_LOST;
      story_thanks(g);
    }
  }
  if (!g->noParticles) particles_update(g);
  if (g->tick % 15 == 0 && g->state == GS_RUNNING && upg_purchasable_count(g) > 0) story_research(g);
  dlg_tick(g);
  if (g->u.showWorkerEV && (g->tick % 30) == 0) g->workerEv = rnd_i64(game_calc_ev(g));
}

/* ------------------------------------------------------------------ new / save / load */

static void upgrades_init(Upgrades *u) {
  memset(u, 0, sizeof *u);
  u->karma = 100;
  u->digSpeed = 0.5;
  u->digCount = 2;
  u->aspisPer[PT_DIRT] = 1;
  u->aspisPer[PT_GOLD] = 8;
  u->aspisPer[PT_TOMB] = 0;
  u->aspisPer[PT_DIAMOND] = 50;
  u->aspisPer[PT_MAGIC] = 5000;
  u->aspisPer[PT_EGG] = 333;
  u->aspisPer[PT_SERPENT] = 100;
  u->freeWorkerCount = 1;
  u->populationPowerScale = 2;
  u->conceptionIntervalMs = -1;
  u->explosionRadius = 2;
  u->saintlyPctImmaculate = 0.625;
  u->saintlyPctMaculate = 0.4;
}

void game_new(Game *g) {
  void (*sfx)(int, int) = g->sfx;
  void (*log)(const char *, ...) = g->log;
  double mod = g->dialogMod;
  int censor = g->censor, nop = g->noParticles;
  memset(g, 0, GAME_CORE_SIZE);
  g->npart = 0;
  g->sfx = sfx; g->log = log; g->dialogMod = mod > 0 ? mod : 1; g->censor = censor; g->noParticles = nop;
  g->magic = SAVE_MAGIC; g->version = SAVE_VERSION; g->coreSize = GAME_CORE_SIZE;
  g->tick = 1;
  upgrades_init(&g->u);
  g->spawningAllowed = 1;
  g->planet = 0;
  g->state = GS_RUNNING;
  g->skyDur = -1;
  g->skyTop = g->prevTop = C(237, 253, 255);
  g->skyBot = g->prevBot = C(185, 230, 250);
  body_init(g);
  update_spawn_cost(g);
  g->zoomActive = 1; g->zoomT = 0; g->zoomDur = MS(2000); g->zoomFromOne = 1;
  g->planetChanged = 1;
  game_timer_add(g, MS(1000), TM_STORY, 1000, 0);
}

// drop dead pixels and fix up all indices (planets only)
static void compact_pixels(Game *g) {
  Body *b = &g->body;
  if (b->kind == BK_SERPENT) return;
  static int map[MAX_PIXELS];
  int w = 0;
  for (int i = 0; i < b->npx; i++) {
    if (g->px[i].alive) { map[i] = w; g->px[w++] = g->px[i]; }
    else map[i] = -1;
  }
  b->npx = w;
#define FIX(v) do { if ((v) >= 0) (v) = map[(v)]; } while (0)
  for (int i = 0; i < g->nguys; i++) { FIX(g->guys[i].standOn); FIX(g->guys[i].dug); }
  FIX(b->magic);
#undef FIX
  grid_rebuild(g);
  int saveDark = b->lastDarkTick;
  b->lastDarkTick = g->tick; // keep the darkness throttle as it was
  update_surface(g);
  b->lastDarkTick = saveDark;
}

int game_save(Game *g, const char *path) {
  if (g->planet > 4 || g->state != GS_RUNNING) return -1;
  // the final level is only saved at its start; loading restarts the serpent fight
  if (g->planet == 4 && g->hg.elapsed > 1) return 1;
  compact_pixels(g);
  char tmp[600];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return -2;
  g->magic = SAVE_MAGIC; g->version = SAVE_VERSION; g->coreSize = GAME_CORE_SIZE;
  int ok = fwrite(g, GAME_CORE_SIZE, 1, f) == 1;
  ok = ok && fwrite(g->px, sizeof(Pixel), (size_t)g->body.npx, f) == (size_t)g->body.npx;
  ok = fclose(f) == 0 && ok;
  if (!ok) { remove(tmp); return -3; }
  remove(path);
  rename(tmp, path);
  return 0;
}

// saved just before the final level: start the serpent fight afresh
static void restart_final_level(Game *g) {
  g->planet = 3;
  g->nguys = 0;
  g->ntimers = 0;
  g->ndialogs = 0;
  go_next_body(g);
}

int game_load(Game *g, const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  static Game tmp; // big; keep off the stack
  uint32_t hdr[3];
  int ok = fread(hdr, sizeof hdr, 1, f) == 1 && hdr[0] == SAVE_MAGIC && hdr[1] == SAVE_VERSION && hdr[2] == GAME_CORE_SIZE;
  if (ok) {
    fseek(f, 0, SEEK_SET);
    ok = fread(&tmp, GAME_CORE_SIZE, 1, f) == 1 && tmp.body.npx >= 0 && tmp.body.npx <= MAX_PIXELS;
    ok = ok && fread(tmp.px, sizeof(Pixel), (size_t)tmp.body.npx, f) == (size_t)tmp.body.npx;
  }
  fclose(f);
  if (!ok) return -2;
  void (*sfx)(int, int) = g->sfx;
  void (*log)(const char *, ...) = g->log;
  double mod = g->dialogMod;
  int censor = g->censor, nop = g->noParticles;
  memcpy(g, &tmp, GAME_CORE_SIZE);
  memcpy(g->px, tmp.px, sizeof(Pixel) * (size_t)tmp.body.npx);
  g->sfx = sfx; g->log = log; g->dialogMod = mod; g->censor = censor; g->noParticles = nop;
  g->npart = 0;
  g->story.magicDiscoveryInProgress = 0;
  // dialogs and pending timers are not restored (as in the original)
  g->ndialogs = 0;
  for (int i = 0; i < g->ntimers;) {
    if (g->timers[i].type == TM_DIALOG) { memmove(&g->timers[i], &g->timers[i + 1], (size_t)(g->ntimers - i - 1) * sizeof(Timer)); g->ntimers--; }
    else i++;
  }
  if (g->planet == 4) { restart_final_level(g); return 0; }
  if (g->planet > 4) return -3;
  grid_rebuild(g);
  g->body.lastDarkTick = 0;
  update_surface(g);
  update_darkness(g);
  update_spawn_cost(g);
  g->body.dirty = 1;
  g->fullRedraw = 1;
  g->planetChanged = 1;
  g->zoomActive = 0;
  return 0;
}
