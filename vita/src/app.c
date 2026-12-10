// Little Dig Game for the PS Vita – app layer: screens, HUD, research tree, dialogs, input, saving.
// The game logic lives in game.c/story.c; this file only reads it, draws it and feeds it input.
#include "app.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atlas.h"
#include "audio.h"
#include "draw.h"
#include "game.h"

#ifndef VERSION_STR
#define VERSION_STR "dev"
#endif
const char *app_version(void) { return VERSION_STR; }

static Game G;
static AppConfig sCfg;
static char sSavePath[600], sIniPath[600];
static AppStats sStats;

// settings
static int sVolume = 80, sDialogDur = 1, sCensor = 0, sShowFps = 0, sFps30 = 0;
static const double DIALOG_MODS[3] = { 0.5, 1, 1.5 };
static const char *DIALOG_NAMES[3] = { "Kurz", "Normal", "Lang" };

enum { SC_TITLE, SC_GAME, SC_RESEARCH, SC_MENU, SC_HELP, SC_CREDITS, SC_CONFIRM, SC_END, SC_SETTINGS };
static int sScreen = SC_TITLE, sBackScreen = SC_TITLE;
static int sFrame;
static int sHaveSave;
static double sAcc;
static int sTexPlanet = -1, sTexGlass = -1;

// input state
static uint32_t sHeld, sPrev, sPressed, sRepeat;
static int sRepeatT[12];
static int sTouch, sTouchPrev, sTouchDown, sTouchUp, sTouchMoved;
static float sTx, sTy, sTx0, sTy0, sTxPrev, sTyPrev;
static Input sIn;

// view
static double sZoom = 5, sZoomSrc = 1, sZoomDst = 5;
static int sZoomArt;
static float sOx, sOy;
static double sCurX, sCurY; // cursor in body space
static int sCursorShown = 1, sCrossHold;
static int sCostFlash, sShieldFlash, sToastT;
static char sToast[128];
static int sSaveT, sSavePending;

/* ------------------------------------------------------------------ log, settings */

static void app_log(const char *fmt, ...) {
  if (!sCfg.log) return;
  char b[700];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  sCfg.log(b);
}

static void load_settings(void) {
  FILE *f = fopen(sIniPath, "r");
  if (!f) return;
  char line[200];
  while (fgets(line, sizeof line, f)) {
    char k[64];
    int v;
    if (sscanf(line, "%63[^=]=%d", k, &v) != 2) continue;
    if (!strcmp(k, "volume")) sVolume = v < 0 ? 0 : v > 100 ? 100 : v;
    else if (!strcmp(k, "dialog_duration")) sDialogDur = v < 0 ? 0 : v > 2 ? 2 : v;
    else if (!strcmp(k, "censor")) sCensor = v != 0;
    else if (!strcmp(k, "show_fps")) sShowFps = v != 0;
    else if (!strcmp(k, "fps30")) sFps30 = v != 0;
  }
  fclose(f);
}

static void save_settings(void) {
  FILE *f = fopen(sIniPath, "w");
  if (!f) return;
  fprintf(f, "; Little Dig Game (Vita) settings\nvolume=%d\ndialog_duration=%d\ncensor=%d\nshow_fps=%d\nfps30=%d\n", sVolume,
          sDialogDur, sCensor, sShowFps, sFps30);
  fclose(f);
}

static void apply_settings(void) {
  audio_volume(sVolume);
  G.dialogMod = DIALOG_MODS[sDialogDur];
  G.censor = sCensor;
}

/* ------------------------------------------------------------------ sound */

static void game_sfx(int id, int arg) {
  int s = -1;
  float vol = 1;
  switch (id) {
  case SFX_DIG_DMG: case SFX_DIG_FINISH: {
    static const int T[PT_COUNT] = { 0, 2, 1, 3, 4, 5, 6 }; // pixel type -> sound row
    int t = arg >= 0 && arg < PT_COUNT ? T[arg] : 0;
    s = (id == SFX_DIG_DMG ? SND_DMG_DIRT : SND_FIN_DIRT) + t;
    break;
  }
  case SFX_DEATH_REGULAR: s = SND_DEATH_REGULAR; break;
  case SFX_DEATH_ASCEND: s = SND_DEATH_ASCEND; break;
  case SFX_DEATH_DESCEND: s = SND_DEATH_DESCEND; break;
  case SFX_DEATH_EXPLODE: s = SND_DEATH_EXPLODE; break;
  case SFX_DEATH_EGG: s = SND_DEATH_EGG; break;
  case SFX_DEATH_SERPENT: s = SND_DEATH_SERPENT; break;
  case SFX_HISS: s = SND_HISS; break;
  case SFX_FOREMAN_DEATH: s = SND_FOREMAN_DEATH; break;
  case SFX_SKY_CHANGE: s = SND_SKY_CHANGE; break;
  case SFX_SERPENT_REVEAL: s = SND_SERPENT_REVEAL; break;
  case SFX_RADIO: s = SND_RADIO; break;
  case SFX_SERPENT_DEATH: s = SND_SERPENT_DEATH; break;
  case SFX_WALK: s = arg == BK_SWISS ? SND_WALK_GOOP : arg == BK_SPIKY ? SND_WALK_SNOW : arg == BK_SERPENT ? SND_WALK_SERPENT : SND_WALK_DIRT; break;
  case SFX_NEXT_PLANET: s = SND_NEXT_PLANET; break;
  case SFX_SHIELD_ON: s = SND_SHIELD_ON; break;
  case SFX_SHIELD_OFF: s = SND_SHIELD_OFF; break;
  case SFX_SHIELD_BLOCK: s = SND_SHIELD_BLOCK; break;
  case SFX_SERPENT_ATTACK: s = SND_SERPENT_ATTACK; break;
  case SFX_PURCHASE: s = SND_UI_BUY; break;
  }
  if (s >= 0) audio_play(s, vol, 0);
}

static void game_log(const char *fmt, ...) {
  if (!sCfg.log) return;
  char b[700];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  sCfg.log(b);
}

/* ------------------------------------------------------------------ saving */

static void delete_save(void) {
  remove(sSavePath);
  sHaveSave = 0;
}

static void do_save(const char *why) {
  if (sScreen == SC_TITLE) return;
  int r = game_save(&G, sSavePath);
  if (r == 0) {
    sHaveSave = 1;
    app_log("[save] gespeichert (%s), Planet %d, %lld Aspis", why, G.planet + 1, (long long)G.aspis);
  } else if (r < -1) app_log("[save] Fehler %d (%s)", r, why);
  sSaveT = 0;
  sSavePending = 0;
}

void app_save(void) {
  if (sScreen != SC_TITLE && G.state == GS_RUNNING) do_save("ende");
  save_settings();
}

/* ------------------------------------------------------------------ helpers */

static uint32_t C2U(Col c) { return RGBA(c.r, c.g, c.b, c.a); }

static void fmt_int(char *out, size_t n, long long v) {
  char tmp[32];
  int neg = v < 0;
  unsigned long long u = neg ? (unsigned long long)(-v) : (unsigned long long)v;
  int len = snprintf(tmp, sizeof tmp, "%llu", u);
  char res[48];
  int k = 0;
  if (neg) res[k++] = '-';
  for (int i = 0; i < len; i++) {
    res[k++] = tmp[i];
    int rest = len - 1 - i;
    if (rest > 0 && rest % 3 == 0) res[k++] = '.';
  }
  res[k] = 0;
  snprintf(out, n, "%s", res);
}

static float text_sh(int font, float x, float y, int al, uint32_t c, const char *s) {
  d_text(font, x + 1, y + 2, al, RGBA(0, 0, 0, (c >> 24) * 3 / 5), s);
  return d_text(font, x, y, al, c, s);
}

static void icon(int spr, float x, float y, float scale, uint32_t tint) {
  const unsigned short *r = SPR_RECT[spr];
  d_sprite_rect(spr, x, y, r[2] * scale, r[3] * scale, tint);
}

// a button glyph followed by a label; returns the width
static float hint(float x, float y, char b, const char *label, uint32_t c) {
  float r = 11;
  if (b == 'S' || b == 'T' || b == 'L' || b == 'R') {
    const char *name = b == 'S' ? "START" : b == 'T' ? "SELECT" : b == 'L' ? "L" : "R";
    float w = text_width(F_TINY, name) + 12;
    d_rrect(x, y + 1, w, 20, 6, RGBA(20, 24, 40, 220));
    d_rrect_line(x, y + 1, w, 20, 6, 1.2f, RGBA(230, 232, 240, 150));
    d_text(F_TINY, x + w / 2, y + 4, AL_CENTER, RGBA(230, 232, 240, 255), name);
    return w + 6 + d_text(F_SMALL, x + w + 6, y, AL_LEFT, c, label) + 16;
  }
  d_button(b, x + r, y + r + 1, r);
  return 2 * r + 6 + d_text(F_SMALL, x + 2 * r + 6, y, AL_LEFT, c, label) + 16;
}

static float hint_width(char b, const char *label) {
  float w = (b == 'S' || b == 'T' || b == 'L' || b == 'R') ? text_width(F_TINY, b == 'S' ? "START" : b == 'T' ? "SELECT" : "L") + 12 : 22;
  return w + 6 + text_width(F_SMALL, label) + 16;
}

static void panel(float x, float y, float w, float h, float alpha) {
  d_rrect(x + 2, y + 3, w, h, 10, RGBA(0, 0, 0, (int)(60 * alpha)));
  d_rrect(x, y, w, h, 10, RGBA(24, 22, 30, (int)(215 * alpha)));
  d_rrect_line(x, y, w, h, 10, 1.5f, RGBA(255, 255, 255, (int)(40 * alpha)));
}

// word wrap; '\n' breaks lines. Returns the number of lines.
#define MAX_LINES 32
static int wrap(int font, const char *s, float maxw, char lines[][200]) {
  int n = 0;
  char cur[200] = "";
  const char *p = s;
  while (*p && n < MAX_LINES) {
    if (*p == '\n') {
      snprintf(lines[n++], 200, "%s", cur);
      cur[0] = 0;
      p++;
      continue;
    }
    const char *e = p;
    while (*e && *e != ' ' && *e != '\n') e++;
    char word[200];
    int wl = (int)(e - p) < 199 ? (int)(e - p) : 199;
    memcpy(word, p, (size_t)wl);
    word[wl] = 0;
    char test[400];
    snprintf(test, sizeof test, "%s%s%s", cur, cur[0] ? " " : "", word);
    if (cur[0] && text_width(font, test) > maxw) {
      snprintf(lines[n++], 200, "%s", cur);
      snprintf(cur, sizeof cur, "%s", word);
    } else snprintf(cur, sizeof cur, "%s", test);
    p = e;
    while (*p == ' ') p++;
  }
  if (n < MAX_LINES && (cur[0] || n == 0)) snprintf(lines[n++], 200, "%s", cur);
  return n;
}

static int in_rect(float x, float y, float rx, float ry, float rw, float rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
static int tapped(float rx, float ry, float rw, float rh) { return sTouchUp && !sTouchMoved && in_rect(sTx0, sTy0, rx, ry, rw, rh); }

static void toast(const char *s) {
  snprintf(sToast, sizeof sToast, "%s", s);
  sToastT = 150;
}

/* ------------------------------------------------------------------ view */

static double zoom_for_body(void) {
  if (G.planet > 4 || G.body.w == 0) return 1;
  double buf = G.body.kind == BK_SERPENT ? 0 : 0.2;
  double z = floor(fmin((1 - buf) * SCREEN_W / G.body.w, (1 - buf) * SCREEN_H / G.body.h) + 0.5);
  return z < 5 ? 5 : z;
}

static void on_planet_changed(void) {
  G.planetChanged = 0;
  double dst = zoom_for_body();
  if (G.zoomActive) {
    sZoomSrc = G.zoomFromOne ? 1 : sZoom;
    sZoomDst = dst;
  } else sZoom = sZoomSrc = sZoomDst = dst;
  if (G.planet <= 4 && G.body.w > 0) { sCurX = G.body.cx; sCurY = G.body.cy - G.body.h * 0.45; }
  if (G.planet == 4) app_log("[planet] Schlange, Zoom %.0f", dst);
}

static void update_zoom(void) {
  if (sZoomArt) {
    double p = game_zoom_progress(&G);
    sZoom = sZoomSrc + (sZoomDst - sZoomSrc) * p;
    return;
  }
  if (G.zoomActive) sZoom = sZoomSrc + (sZoomDst - sZoomSrc) * game_zoom_progress(&G);
  else sZoom = sZoomDst;
}

static void layout_body(void) {
  sOx = (float)(SCREEN_W / 2.0 - G.body.w * sZoom / 2.0);
  sOy = (float)(SCREEN_H / 2.0 - G.body.h * sZoom / 2.0);
  if (!G.zoomActive) { sOx = (float)floor(sOx); sOy = (float)floor(sOy); }
}

/* ------------------------------------------------------------------ textures */

static void upload_planet(void) {
  if (sTexPlanet < 0 || G.planet > 4) return;
  if (!G.body.dirty && !G.fullRedraw) return;
  G.body.dirty = 0;
  G.fullRedraw = 0;
  uint8_t *px = dtex_pixels(sTexPlanet);
  int tw, th;
  dtex_size(sTexPlanet, &tw, &th);
  memset(px, 0, (size_t)tw * th * 4);
  for (int i = 0; i < G.body.npx; i++) {
    const Pixel *p = &G.px[i];
    if (!p->alive || p->x < 0 || p->y < 0 || p->x >= tw || p->y >= th) continue;
    int a;
    Col c = pixel_render_color(&G, p, &a);
    float d = 1 - p->darkness;
    uint8_t *o = px + ((size_t)p->y * tw + p->x) * 4;
    o[0] = (uint8_t)(c.r * d + 0.5f);
    o[1] = (uint8_t)(c.g * d + 0.5f);
    o[2] = (uint8_t)(c.b * d + 0.5f);
    o[3] = (uint8_t)a;
  }
  dtex_dirty(sTexPlanet);
}

static void upload_glass(void) {
  Hourglass *h = &G.hg;
  if (sTexGlass < 0 || !h->init) return;
  double prog = h->duration > 0 ? h->elapsed / h->duration : 1;
  int alpha = (int)floor(fmin(prog / 0.5, 1) * 90 + 0.5);
  static int lastAlpha = -1;
  if (!h->dirty && alpha == lastAlpha) return;
  h->dirty = 0;
  lastAlpha = alpha;
  uint8_t *px = dtex_pixels(sTexGlass);
  memset(px, 0, HG_W * HG_H * 4);
#define PUT(x, y, c) do { int xx = (x), yy = (y); if (xx >= 0 && yy >= 0 && xx < HG_W && yy < HG_H) { uint8_t *o = px + (yy * HG_W + xx) * 4; o[0] = (c).r; o[1] = (c).g; o[2] = (c).b; o[3] = (uint8_t)alpha; } } while (0)
  Col deco = { 99, 93, 86, 255 }, glass = { 210, 237, 247, 255 };
  for (int x = 0; x < HG_W; x++) {
    PUT(x, 0, deco); PUT(x, HG_H - 1, deco);
    if (x > 0 && x < HG_W - 1) { PUT(x, h->topBottom - 1, deco); PUT(x, HG_H - h->topBottom, deco); }
  }
  for (int y = 0; y < h->topBottom - 1; y++) {
    PUT(0, y, deco); PUT(HG_W - 1, y, deco); PUT(0, HG_H - 1 - y, deco); PUT(HG_W - 1, HG_H - 1 - y, deco);
  }
  for (int y = 0; y < HG_H; y++)
    for (int x = 0; x < HG_W; x++) if (h->hasStatic[y][x]) PUT(x, y, h->staticSand[y][x]);
  for (int i = 0; i < h->nphys; i++) PUT(h->phys[i].rx, h->phys[i].ry, h->phys[i].c);
  for (int y = 0; y < HG_H; y++)
    if (h->glassX[y] >= 0) { PUT(h->glassX[y], y, glass); PUT(HG_W - h->glassX[y] - 1, y, glass); }
#undef PUT
  dtex_dirty(sTexGlass);
}

/* ------------------------------------------------------------------ drawing: world */

static void draw_sky(float alpha) {
  Col top = G.skyTop, bot = G.skyBot;
  if (G.skyDur > 0) {
    double t = (double)G.skyFrame / G.skyDur;
    if (t > 1) t = 1;
    top = col_lerp(G.prevTop, G.skyTop, t);
    bot = col_lerp(G.prevBot, G.skyBot, t);
  }
  const int band = 16;
  int n = (SCREEN_H + band - 1) / band;
  for (int i = 0; i < n; i++) {
    Col c = col_lerp(top, bot, n > 1 ? (double)i / (n - 1) : 0);
    d_rect(0, (float)(i * band), SCREEN_W, band, RGBA(c.r, c.g, c.b, (int)(255 * alpha)));
  }
}

static void body_rect(double x, double y, uint32_t c) {
  float z = (float)sZoom;
  d_rect(sOx + (float)x * z, sOy + (float)y * z, z, z, c);
}

static void draw_guys(void) {
  for (int i = 0; i < G.nguys; i++) {
    const Guy *lg = &G.guys[i];
    if (!lg->active) continue;
    Col head = lg->head, body;
    int drawHead = 1;
    static const Col DEF = { 87, 125, 180, 255 }, EXPL = { 214, 58, 41, 255 }, ASC = { 215, 215, 215, 255 },
                     DESC = { 217, 30, 43, 255 }, EGG = { 26, 19, 10, 255 };
    int dig = lg->digging && (lg->diggingFrames % 60) < 20;
    if (!lg->alive && lg->deathByEgg) {
      body = EGG;
      head = lg->framesSinceDeath < 20 ? EGG : (Col){ 0, 0, 0, 0 };
    } else if (!lg->alive && G.u.afterlife) {
      int a = (int)((100 - lg->ascPct) * 255 / 100);
      if (a < 0) a = 0;
      body = lg->saintly ? ASC : DESC;
      body.a = (uint8_t)a;
      head.a = (uint8_t)a;
    } else if (dig) {
      body = lg->head;
      drawHead = 0;
    } else body = lg->explosive ? EXPL : DEF;
    if (lg->shielded) {
      float z = (float)sZoom;
      d_rect(sOx + (lg->px - 1) * z, sOy + (lg->py - 1) * z, 3 * z, 3 * z, RGBA(93, 140, 194, 190));
    }
    body_rect(lg->px, lg->py, C2U(body));
    if (drawHead && head.a) body_rect(lg->px + lg->ox, lg->py + lg->oy, C2U(head));
  }
}

static void draw_particles(void) {
  for (int i = 0; i < G.npart; i++) {
    const Particle *p = &G.part[i];
    Col c = p->c;
    int a = (int)p->a;
    if (a <= 0) continue;
    body_rect(floor(p->x + 0.5), floor(p->y + 0.5), RGBA(c.r, c.g, c.b, a > 255 ? 255 : a));
  }
}

static void draw_world(int withCursor) {
  draw_sky(1);
  if (G.artInit) {
    int spr = G.artWon ? SPR_VICTORY : SPR_DEFEAT;
    float sz = (float)(256 * sZoom);
    d_sprite(spr, SCREEN_W / 2.0f, SCREEN_H / 2.0f, sz, sz, 0, RGBA(255, 255, 255, (int)(255 * G.artOpacity)));
    return;
  }
  if (G.planet > 4 || G.body.w == 0) return;
  layout_body();
  float z = (float)sZoom;
  if (G.hg.init) {
    upload_glass();
    float gw = HG_W * z, gh = HG_H * z;
    d_tex(sTexGlass, (float)floor((SCREEN_W - gw) / 2), (float)floor((SCREEN_H - gh) / 2), gw, gh, 0, 0, 1, 1, 0xffffffffu);
  }
  upload_planet();
  int tw, th;
  dtex_size(sTexPlanet, &tw, &th);
  d_tex(sTexPlanet, sOx, sOy, tw * z, th * z, 0, 0, 1, 1, 0xffffffffu);
  draw_guys();
  draw_particles();
  if (withCursor && sCursorShown && G.state == GS_RUNNING && G.spawningAllowed && !G.zoomActive) {
    int sp = body_closest_surface(&G, sCurX, sCurY);
    float pulse = 0.6f + 0.4f * sinf(sFrame * 0.15f);
    if (sp >= 0) {
      const Pixel *p = &G.px[sp];
      int ok = G.spawnCost <= G.aspis;
      uint32_t c = ok ? RGBA(255, 255, 255, (int)(230 * pulse)) : RGBA(255, 90, 90, (int)(230 * pulse));
      float x = sOx + p->x * z, y = sOy + p->y * z;
      d_rrect_line(x - 3, y - 3, z + 6, z + 6, 3, 2, c);
      float cx = sOx + (float)sCurX * z, cy = sOy + (float)sCurY * z;
      float dx = x + z / 2 - cx, dy = y + z / 2 - cy;
      if (dx * dx + dy * dy > 30 * 30) d_line(cx, cy, x + z / 2, y + z / 2, 1, RGBA(255, 255, 255, 70));
    }
    float cx = sOx + (float)sCurX * z, cy = sOy + (float)sCurY * z;
    uint32_t cc = RGBA(255, 255, 255, 220);
    d_line(cx - 9, cy, cx - 3, cy, 2, cc);
    d_line(cx + 3, cy, cx + 9, cy, 2, cc);
    d_line(cx, cy - 9, cx, cy - 3, 2, cc);
    d_line(cx, cy + 3, cx, cy + 9, 2, cc);
  }
}

/* ------------------------------------------------------------------ drawing: HUD */

static int known_type(int t) {
  switch (t) {
  case PT_DIRT: return G.knowsDirt;
  case PT_TOMB: return G.knowsDeath;
  case PT_GOLD: return G.u.unlockGold;
  case PT_DIAMOND: return G.u.unlockDiamonds;
  case PT_EGG: return G.knowsEggDeath || G.u.eggHandling;
  case PT_SERPENT: return G.planet == 4;
  }
  return 0;
}

static float sResearchBtn[4], sShieldBtn[4], sMenuBtn[4];

static void draw_hud(void) {
  char b[96], n1[32], n2[32];
  uint32_t white = RGBA(245, 245, 240, 255), dim = RGBA(200, 200, 205, 255);
  int dark = G.planet == 4;
  // info (top left)
  float x = 14, y = 12, w = 250;
  int rows = 5 + (G.u.showWorkerEV ? 1 : 0);
  panel(x, y, w, 14 + rows * 26.0f, dark ? 0.9f : 0.75f);
  float ry = y + 8;
  double h = body_health(&G) * 100;
  snprintf(b, sizeof b, "%.1f %%  %s", G.planet > 4 ? 0.0 : h, planet_name(G.planet > 4 ? 5 : G.planet));
  text_sh(F_BODY, x + 12, ry, AL_LEFT, white, b);
  ry += 26;
  icon(SPR_I_COIN, x + 12, ry + 3, 2, 0xffffffffu);
  fmt_int(n1, sizeof n1, G.aspis);
  text_sh(F_NUM, x + 38, ry - 1, AL_LEFT, RGBA(255, 224, 120, 255), n1);
  d_text(F_TINY, x + 38 + text_width(F_NUM, n1) + 6, ry + 5, AL_LEFT, dim, "Aspis");
  ry += 26;
  icon(SPR_I_GUY, x + 12, ry + 3, 2, 0xffffffffu);
  int alive = 0;
  for (int i = 0; i < G.nguys; i++) alive += G.guys[i].active;
  snprintf(b, sizeof b, "%d Arbeiter", alive);
  text_sh(F_SMALL, x + 38, ry, AL_LEFT, white, b);
  ry += 26;
  fmt_int(n2, sizeof n2, G.spawnCost);
  snprintf(b, sizeof b, "Nächster: %s", G.spawnCost == 0 ? "gratis" : n2);
  uint32_t cc = sCostFlash > 0 && (sCostFlash / 6) % 2 ? RGBA(255, 90, 90, 255) : white;
  icon(SPR_I_COIN, x + 12, ry + 3, 2, 0xffffffffu);
  text_sh(F_SMALL, x + 38, ry, AL_LEFT, cc, b);
  ry += 26;
  if (G.u.showWorkerEV) {
    fmt_int(n2, sizeof n2, G.workerEv);
    snprintf(b, sizeof b, "Ertrag je Arbeiter: ~%s", n2);
    icon(SPR_I_KARMA, x + 12, ry + 3, 2, 0xffffffffu);
    text_sh(F_SMALL, x + 38, ry, AL_LEFT, white, b);
    ry += 26;
  }
  snprintf(b, sizeof b, "%d Blöcke bis zum Tod", G.u.digCount);
  icon(SPR_I_PICK, x + 12, ry + 3, 2, 0xffffffffu);
  text_sh(F_SMALL, x + 38, ry, AL_LEFT, white, b);

  // research button (top right)
  int np = upg_purchasable_count(&G);
  float bw = 196, bh = 46, bx = SCREEN_W - bw - 14, by = 12;
  sResearchBtn[0] = bx; sResearchBtn[1] = by; sResearchBtn[2] = bw; sResearchBtn[3] = bh;
  panel(bx, by, bw, bh, 0.85f);
  icon(SPR_I_FLASK, bx + 10, by + 10, 3, 0xffffffffu);
  d_text(F_BODY, bx + 46, by + 11, AL_LEFT, white, "Forschung");
  d_button('t', bx + bw - 24, by + 23, 12);
  if (np > 0) {
    float pulse = 0.75f + 0.25f * sinf(sFrame * 0.12f);
    snprintf(b, sizeof b, "%d", np);
    float cw = text_width(F_NUM, b) + 14;
    if (cw < 26) cw = 26;
    d_rrect(bx - 8, by - 6, cw, 26, 13, RGBA(230, 60, 60, (int)(255 * pulse)));
    d_text(F_NUM, bx - 8 + cw / 2, by - 5, AL_CENTER, white, b);
  }
  // shield
  sShieldBtn[2] = 0;
  if (G.u.shieldsUnlocked && G.state == GS_RUNNING) {
    float sy = by + bh + 10;
    sShieldBtn[0] = bx; sShieldBtn[1] = sy; sShieldBtn[2] = bw; sShieldBtn[3] = bh;
    int afford = G.shieldCost <= G.aspis;
    panel(bx, sy, bw, bh, 0.85f);
    if (G.shieldActive) {
      float f = (float)(G.shieldEndTick - G.tick) / MS(3000);
      d_rrect(bx + 4, sy + bh - 8, (bw - 8) * (f < 0 ? 0 : f), 4, 2, RGBA(130, 200, 255, 230));
    }
    icon(SPR_I_SHIELD, bx + 10, sy + 10, 3, 0xffffffffu);
    fmt_int(n1, sizeof n1, G.shieldCost);
    uint32_t sc = sShieldFlash > 0 && (sShieldFlash / 6) % 2 ? RGBA(255, 90, 90, 255) : afford ? white : RGBA(255, 150, 150, 255);
    d_text(F_SMALL, bx + 46, sy + 4, AL_LEFT, G.shieldActive ? RGBA(130, 200, 255, 255) : white, G.shieldActive ? "Schild aktiv" : "Schild");
    icon(SPR_I_COIN, bx + 46, sy + 27, 1.5f, 0xffffffffu);
    d_text(F_TINY, bx + 62, sy + 24, AL_LEFT, sc, n1);
    d_text(F_TINY, bx + bw - 10, sy + 16, AL_RIGHT, dim, "SELECT");
  }
  // menu button
  float mw = 92, mx = SCREEN_W - mw - 14, my = SCREEN_H - 40;
  sMenuBtn[0] = mx; sMenuBtn[1] = my; sMenuBtn[2] = mw; sMenuBtn[3] = 30;
  d_rrect(mx, my, mw, 30, 8, RGBA(24, 22, 30, 160));
  d_text(F_TINY, mx + mw / 2, my + 7, AL_CENTER, dim, "START Menü");

  // legend (bottom left), hidden on the final level like the original
  if (G.planet < 4) {
    int types[6] = { PT_DIRT, PT_TOMB, PT_GOLD, PT_DIAMOND, PT_EGG, PT_SERPENT }, k = 0;
    for (int i = 0; i < 6; i++) if (known_type(types[i])) k++;
    if (k > 0) {
      float lh = 22, lw = 210, lx = 14, ly = SCREEN_H - 16 - k * lh - 12;
      panel(lx, ly, lw, k * lh + 12, 0.7f);
      float yy = ly + 6;
      for (int i = 0; i < 6; i++) {
        int t = types[i];
        if (!known_type(t)) continue;
        Col c = type_color(t);
        if (t == PT_DIRT) {
          Col a = dirt_color(G.body.dirt, 0), s = dirt_color(G.body.dirt, 1);
          d_rect(lx + 10, yy + 5, 10, 10, C2U(a));
          d_rect(lx + 22, yy + 5, 10, 10, C2U(s));
        } else d_rect(lx + 10, yy + 5, 10, 10, C2U(c));
        const char *nm = t == PT_DIRT ? "Dreck" : t == PT_TOMB ? "Grabstein" : t == PT_GOLD ? "Gold" : t == PT_DIAMOND ? "Diamant"
                         : t == PT_EGG ? (G.u.eggHandling ? "Ei" : "???") : "???";
        snprintf(b, sizeof b, "%s (+%d)", nm, G.u.aspisPer[t]);
        d_text(F_SMALL, lx + 40, yy + 1, AL_LEFT, white, b);
        yy += lh;
      }
    }
  }
}

/* ------------------------------------------------------------------ dialogs */

// title of the serpent's reveal: the letters of the disguise move to their place in the real name
static void draw_anagram(float x, float y, int ticks, uint32_t c) {
  const char *src = serpent_disguise_name(), *dst = serpent_true_name();
  int n = (int)strlen(src);
  if (n > 31 || (int)strlen(dst) != n) { d_text(F_HEAD, x, y, AL_LEFT, c, dst); return; }
  int map[32], used[32] = { 0 };
  for (int i = 0; i < n; i++) {
    map[i] = -1;
    for (int j = 0; j < n; j++)
      if (!used[j] && (src[i] | 32) == (dst[j] | 32)) { map[i] = j; used[j] = 1; break; }
  }
  float sx[32], dx[32], acc = 0;
  for (int i = 0; i < n; i++) { char ch[2] = { src[i], 0 }; sx[i] = acc; acc += text_width(F_HEAD, ch); }
  acc = 0;
  for (int j = 0; j < n; j++) { char ch[2] = { dst[j], 0 }; dx[j] = acc; acc += text_width(F_HEAD, ch); }
  double t = (ticks - MS(500)) / (double)MS(6000);
  for (int i = 0; i < n; i++) {
    if (src[i] == ' ' && map[i] < 0) continue;
    int j = map[i] < 0 ? i : map[i];
    double k = (t - i * 0.03) / 0.6;
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    k = k * k * (3 - 2 * k);
    float px = (float)(sx[i] + (dx[j] - sx[i]) * k);
    float lift = (float)(sin(k * M_PI) * 14 * (i % 2 ? 1 : -1));
    char ch[2] = { k >= 1 ? dst[j] : src[i], 0 };
    d_text(F_HEAD, x + px, y + lift, AL_LEFT, c, ch);
  }
}

static float sDlgRect[4];

static void draw_text_line(int font, float x, float y, uint32_t c, const char *s) {
  // \x01..\x04 at the start = stat icons of the thank-you dialog
  if ((unsigned char)s[0] >= 1 && (unsigned char)s[0] <= 4) {
    static const int IC[5] = { 0, SPR_I_CURSOR, SPR_I_PICK, SPR_I_SKULL, SPR_I_KARMA };
    icon(IC[(int)s[0]], x, y + 4, 2, 0xffffffffu);
    d_text(font, x + 26, y, AL_LEFT, c, s + 1 + (s[1] == ' '));
    return;
  }
  d_text(font, x, y, AL_LEFT, c, s);
}

static void draw_dialog(void) {
  sDlgRect[2] = 0;
  const Dialog *d = dlg_current(&G);
  if (!d || G.dialogsPaused) return;
  static char lines[MAX_LINES][200];
  float w = 680, tx = 128, tw = w - tx - 22;
  int n = wrap(F_SMALL, d->text, tw, lines);
  float lh = 21, h = 50 + n * lh + 16;
  if (h < 158) h = 158;
  float x = (SCREEN_W - w) / 2, y = SCREEN_H - h - 14;
  float a = d->shownTick < 10 ? d->shownTick / 10.0f : 1;
  y += (1 - a) * 20;
  sDlgRect[0] = x; sDlgRect[1] = y; sDlgRect[2] = w; sDlgRect[3] = h;
  d_rrect(x + 3, y + 4, w, h, 12, RGBA(0, 0, 0, (int)(80 * a)));
  d_rrect(x, y, w, h, 12, RGBA(250, 247, 238, (int)(232 * a)));
  d_rrect_line(x, y, w, h, 12, 2, RGBA(60, 50, 40, (int)(200 * a)));
  // avatar
  int spr = SPR_AV_FOREMAN + d->avatar;
  const unsigned short *r = SPR_RECT[spr];
  float sc = r[2] <= 50 ? 2 : 1;
  d_rect(x + 12, y + 14, 104, 134, RGBA(60, 50, 40, (int)(255 * a)));
  d_sprite_rect(spr, x + 14, y + 16, r[2] * sc, r[3] * sc, RGBA(255, 255, 255, (int)(255 * a)));
  uint32_t tc = RGBA(70, 40, 20, (int)(255 * a)), bc = RGBA(40, 34, 30, (int)(255 * a));
  if (d->anagram) draw_anagram(x + tx, y + 12, d->shownTick, tc);
  else d_text(F_HEAD, x + tx, y + 12, AL_LEFT, tc, d->title);
  for (int i = 0; i < n; i++) draw_text_line(F_SMALL, x + tx, y + 46 + i * lh, bc, lines[i]);
  // timer bar
  float f = 1;
  if (d->shownTick > MS(750)) f = 1 - (float)(d->shownTick - MS(750)) / d->durationTicks;
  if (f < 0) f = 0;
  d_rect(x + 12, y + h - 8, (w - 24) * f, 3, RGBA(120, 100, 80, (int)(160 * a)));
  if (dlg_dismissable(&G)) {
    d_button('o', x + w - 22, y + 22, 10);
    if (G.ndialogs > 1) {
      char b[16];
      snprintf(b, sizeof b, "+%d", G.ndialogs - 1);
      d_text(F_TINY, x + w - 40, y + 14, AL_RIGHT, RGBA(120, 100, 80, 255), b);
    }
  }
}

/* ------------------------------------------------------------------ research screen */

#define NODE_W 172
#define NODE_H 46
#define COL_W 194
#define ROW_H 56
#define TREE_X 16
#define TREE_Y 66
#define TREE_W 600
#define TREE_H 420
static int sSel = U_BETTER_DIRT;
static float sCamX, sCamY, sCamTX, sCamTY;
static int sCamFollow = 1;
static float sBuyBtn[4];
static int sBuyFlash;

static void node_pos(int i, float *x, float *y) {
  *x = UPG[i].col * COL_W;
  *y = UPG[i].row * ROW_H;
}

static void cam_to_sel(int instant) {
  float x, y;
  node_pos(sSel, &x, &y);
  sCamTX = x + NODE_W / 2 - TREE_W / 2;
  sCamTY = y + NODE_H / 2 - TREE_H / 2;
  float maxX = 11 * COL_W + NODE_W - TREE_W + 20, maxY = 10 * ROW_H + NODE_H - TREE_H + 20;
  if (maxY < -20) maxY = -20;
  if (sCamTX < -20) sCamTX = -20;
  if (sCamTY < -20) sCamTY = -20;
  if (sCamTX > maxX) sCamTX = maxX;
  if (sCamTY > maxY) sCamTY = maxY;
  if (instant) { sCamX = sCamTX; sCamY = sCamTY; }
  sCamFollow = 1;
}

static int purchasable(int i) { return !G.u.purchased[i] && UPG[i].cost > 0 && upg_unlocked(&G, i); }

static void research_open(void) {
  sScreen = SC_RESEARCH;
  audio_play(SND_UI_OPEN, 1, 0);
  // start on the cheapest affordable upgrade, else the cheapest available one
  int best = -1;
  for (int pass = 0; pass < 2 && best < 0; pass++)
    for (int i = 0; i < U_COUNT; i++)
      if (purchasable(i) && (pass || UPG[i].cost <= G.aspis) && (best < 0 || UPG[i].cost < UPG[best].cost)) best = i;
  if (best >= 0) sSel = best;
  cam_to_sel(1);
  sBuyFlash = 0;
}

static void research_close(void) {
  sScreen = SC_GAME;
  audio_play(SND_UI_CLOSE, 1, 0);
  game_research_closed(&G);
}

static void research_nav(int dx, int dy) {
  float sx, sy;
  node_pos(sSel, &sx, &sy);
  int best = -1;
  double bd = 1e30;
  for (int i = 0; i < U_COUNT; i++) {
    if (i == sSel) continue;
    float x, y;
    node_pos(i, &x, &y);
    double ddx = (x - sx) / COL_W, ddy = (y - sy) / ROW_H;
    double along = dx ? ddx * dx : ddy * dy, across = dx ? fabs(ddy) : fabs(ddx);
    if (along <= 0.05) continue;
    double score = along + across * 2.2;
    if (score < bd) { bd = score; best = i; }
  }
  if (best >= 0) { sSel = best; cam_to_sel(0); audio_play(SND_UI_MOVE, 1, 0); }
}

static void research_jump(int dir) {
  // L/R: previous/next upgrade that can be researched right now (by cost)
  int order[U_COUNT], n = 0;
  for (int i = 0; i < U_COUNT; i++) if (purchasable(i)) order[n++] = i;
  if (!n) return;
  for (int a = 0; a < n; a++)
    for (int b = a + 1; b < n; b++)
      if (UPG[order[b]].cost < UPG[order[a]].cost) { int t = order[a]; order[a] = order[b]; order[b] = t; }
  int cur = -1;
  for (int i = 0; i < n; i++) if (order[i] == sSel) cur = i;
  int next = cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
  sSel = order[next];
  cam_to_sel(0);
  audio_play(SND_UI_MOVE, 1, 0);
}

static void research_buy(void) {
  int r = game_buy(&G, sSel);
  if (r == 1) {
    audio_play(SND_UI_BUY, 1, 0);
    app_log("[kauf] %s fuer %d, Rest %lld", UPG[sSel].id, UPG[sSel].cost, (long long)G.aspis);
    sBuyFlash = 40;
  } else audio_play(SND_UI_ERROR, 1, 0);
}

static void research_input(void) {
  if (sPressed & (B_CIRCLE | B_TRIANGLE | B_START)) { research_close(); return; }
  if (sRepeat & B_LEFT) research_nav(-1, 0);
  if (sRepeat & B_RIGHT) research_nav(1, 0);
  if (sRepeat & B_UP) research_nav(0, -1);
  if (sRepeat & B_DOWN) research_nav(0, 1);
  if (sPressed & B_L) research_jump(-1);
  if (sPressed & B_R) research_jump(1);
  if (sPressed & B_CROSS) research_buy();
  // touch: drag pans, tap selects / buys
  if (sTouch && sTouchPrev && in_rect(sTx0, sTy0, TREE_X, TREE_Y, TREE_W, TREE_H) && sTouchMoved) {
    sCamX -= sTx - sTxPrev;
    sCamY -= sTy - sTyPrev;
    sCamTX = sCamX; sCamTY = sCamY;
    sCamFollow = 0;
  }
  if (sTouchUp && !sTouchMoved) {
    if (tapped(SCREEN_W - 130, 10, 120, 40)) { research_close(); return; }
    if (sBuyBtn[2] > 0 && tapped(sBuyBtn[0], sBuyBtn[1], sBuyBtn[2], sBuyBtn[3])) { research_buy(); return; }
    if (in_rect(sTx0, sTy0, TREE_X, TREE_Y, TREE_W, TREE_H))
      for (int i = 0; i < U_COUNT; i++) {
        float x, y;
        node_pos(i, &x, &y);
        x += TREE_X - sCamX; y += TREE_Y - sCamY;
        if (in_rect(sTx0, sTy0, x, y, NODE_W, NODE_H)) {
          if (i == sSel) research_buy();
          else { sSel = i; audio_play(SND_UI_MOVE, 1, 0); }
          break;
        }
      }
  }
  if (sCamFollow) { sCamX += (sCamTX - sCamX) * 0.2f; sCamY += (sCamTY - sCamY) * 0.2f; }
}

static void draw_research(void) {
  char b[160], n1[32];
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(18, 17, 24, 245));
  uint32_t white = RGBA(245, 245, 240, 255), dim = RGBA(160, 160, 170, 255);
  // header
  icon(SPR_I_FLASK, 18, 14, 3, 0xffffffffu);
  text_sh(F_BIG, 54, 8, AL_LEFT, white, "Forschungslabor");
  icon(SPR_I_COIN, 380, 20, 2.5f, 0xffffffffu);
  fmt_int(n1, sizeof n1, G.aspis);
  text_sh(F_NUMM, 410, 12, AL_LEFT, RGBA(255, 224, 120, 255), n1);
  d_rrect(SCREEN_W - 130, 10, 120, 40, 10, RGBA(50, 48, 60, 255));
  d_button('o', SCREEN_W - 108, 30, 11);
  d_text(F_BODY, SCREEN_W - 90, 18, AL_LEFT, white, "Zurück");

  // tree (clipped by drawing only nodes inside the area; lines are faded at the border)
  d_rrect(TREE_X - 4, TREE_Y - 4, TREE_W + 8, TREE_H + 8, 10, RGBA(30, 29, 40, 255));
  float ox = TREE_X - sCamX, oy = TREE_Y - sCamY;
  d_clip(TREE_X - 4, TREE_Y - 4, TREE_W + 8, TREE_H + 8);
  for (int i = 0; i < U_COUNT; i++)
    for (int k = 0; k < 4 && UPG[i].prereq[k] >= 0; k++) {
      int p = UPG[i].prereq[k];
      float x0, y0, x1, y1;
      node_pos(p, &x0, &y0);
      node_pos(i, &x1, &y1);
      x0 += ox + NODE_W; y0 += oy + NODE_H / 2;
      x1 += ox; y1 += oy + NODE_H / 2;
      if (UPG[p].col >= UPG[i].col) { // same column or backwards: vertical connection
        node_pos(p, &x0, &y0); node_pos(i, &x1, &y1);
        x0 += ox + NODE_W / 2; x1 += ox + NODE_W / 2;
        if (y0 < y1) { y0 += oy + NODE_H; y1 += oy; } else { y0 += oy; y1 += oy + NODE_H; }
      }
      float minx = fminf(x0, x1), maxx = fmaxf(x0, x1), miny = fminf(y0, y1), maxy = fmaxf(y0, y1);
      if (maxx < TREE_X || minx > TREE_X + TREE_W || maxy < TREE_Y || miny > TREE_Y + TREE_H) continue;
      uint32_t lc = G.u.purchased[p] ? (G.u.purchased[i] ? RGBA(120, 200, 140, 200) : RGBA(230, 210, 140, 220)) : RGBA(90, 90, 105, 200);
      // clip the segment to the tree area (parametric)
      float t0 = 0, t1 = 1, dx = x1 - x0, dy = y1 - y0;
      float pp[4] = { -dx, dx, -dy, dy }, qq[4] = { x0 - TREE_X, TREE_X + TREE_W - x0, y0 - TREE_Y, TREE_Y + TREE_H - y0 };
      int vis = 1;
      for (int e = 0; e < 4 && vis; e++) {
        if (fabsf(pp[e]) < 1e-6f) { if (qq[e] < 0) vis = 0; continue; }
        float r = qq[e] / pp[e];
        if (pp[e] < 0) { if (r > t1) vis = 0; else if (r > t0) t0 = r; }
        else { if (r < t0) vis = 0; else if (r < t1) t1 = r; }
      }
      if (vis) d_line(x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, 2, lc);
    }
  for (int i = 0; i < U_COUNT; i++) {
    float x, y;
    node_pos(i, &x, &y);
    x += ox; y += oy;
    if (x + NODE_W < TREE_X || x > TREE_X + TREE_W || y + NODE_H < TREE_Y || y > TREE_Y + TREE_H) continue;
    int un = upg_unlocked(&G, i), pu = G.u.purchased[i], gate = UPG[i].cost <= 0;
    int afford = un && !pu && !gate && UPG[i].cost <= G.aspis;
    uint32_t bg = pu ? RGBA(46, 92, 62, 255) : afford ? RGBA(92, 78, 34, 255) : un ? RGBA(58, 56, 70, 255) : RGBA(36, 35, 44, 255);
    if (gate) bg = pu ? RGBA(40, 70, 100, 255) : RGBA(34, 40, 52, 255);
    d_rrect(x, y, NODE_W, NODE_H, 8, bg);
    if (afford) {
      float pulse = 0.6f + 0.4f * sinf(sFrame * 0.1f + i);
      d_rrect_line(x, y, NODE_W, NODE_H, 8, 2, RGBA(255, 215, 90, (int)(255 * pulse)));
    }
    if (i == sSel) d_rrect_line(x - 3, y - 3, NODE_W + 6, NODE_H + 6, 10, 3, RGBA(255, 255, 255, 255));
    int f = text_width(F_SMALL, UPG[i].title) > NODE_W - 14 ? F_TINY : F_SMALL;
    d_text(f, x + 8, y + 5, AL_LEFT, un || gate ? white : dim, UPG[i].title);
    if (pu) d_text(F_TINY, x + 8, y + 28, AL_LEFT, RGBA(150, 230, 170, 255), gate ? "erreicht" : "erforscht");
    else if (gate) d_text(F_TINY, x + 8, y + 28, AL_LEFT, dim, "automatisch");
    else if (un) {
      icon(SPR_I_COIN, x + 8, y + 31, 1.5f, 0xffffffffu);
      fmt_int(n1, sizeof n1, UPG[i].cost);
      d_text(F_TINY, x + 25, y + 28, AL_LEFT, afford ? RGBA(255, 224, 120, 255) : RGBA(255, 140, 140, 255), n1);
    } else {
      icon(SPR_I_LOCK, x + 8, y + 31, 1.5f, RGBA(255, 255, 255, 160));
      d_text(F_TINY, x + 25, y + 28, AL_LEFT, dim, "???");
    }
  }

  d_noclip();
  // details
  float px = 636, py = TREE_Y - 4, pw = SCREEN_W - px - 12, ph = TREE_H + 8;
  panel(px, py, pw, ph, 1);
  const UpgradeDef *u = &UPG[sSel];
  int un = upg_unlocked(&G, sSel), pu = G.u.purchased[sSel], gate = u->cost <= 0;
  static char lines[MAX_LINES][200];
  float yy = py + 12;
  int n = wrap(F_HEAD, u->title, pw - 24, lines);
  for (int i = 0; i < n; i++, yy += 28) d_text(F_HEAD, px + 12, yy, AL_LEFT, white, lines[i]);
  yy += 6;
  if (un || pu || gate) {
    n = wrap(F_SMALL, u->desc, pw - 24, lines);
    for (int i = 0; i < n; i++, yy += 21) d_text(F_SMALL, px + 12, yy, AL_LEFT, RGBA(215, 212, 200, 255), lines[i]);
    yy += 8;
    for (int k = 0; k < 3 && u->bullets[k]; k++) {
      n = wrap(F_SMALL, u->bullets[k], pw - 44, lines);
      d_rect(px + 16, yy + 9, 6, 6, RGBA(255, 215, 90, 255));
      for (int i = 0; i < n; i++, yy += 21) d_text(F_SMALL, px + 30, yy, AL_LEFT, RGBA(255, 236, 170, 255), lines[i]);
      yy += 2;
    }
  } else {
    d_text(F_SMALL, px + 12, yy, AL_LEFT, dim, "??? – noch gesperrt.");
    yy += 26;
    d_text(F_SMALL, px + 12, yy, AL_LEFT, dim, "Voraussetzungen:");
    yy += 22;
    for (int k = 0; k < 4 && u->prereq[k] >= 0; k++) {
      int p = u->prereq[k];
      snprintf(b, sizeof b, "%s %s", G.u.purchased[p] ? "✓" : "•", UPG[p].title);
      d_text(F_SMALL, px + 20, yy, AL_LEFT, G.u.purchased[p] ? RGBA(150, 230, 170, 255) : white, b);
      yy += 22;
    }
  }
  // buy button
  sBuyBtn[2] = 0;
  float by = py + ph - 58;
  if (pu) d_text(F_BODY, px + pw / 2, by + 14, AL_CENTER, RGBA(150, 230, 170, 255), gate ? "Erreicht" : "Bereits erforscht");
  else if (gate) {
    n = wrap(F_TINY, "Wird mit dem Fortschritt der Grabungen erreicht.", pw - 24, lines);
    for (int i = 0; i < n; i++) d_text(F_TINY, px + 12, by + 4 + i * 17, AL_LEFT, dim, lines[i]);
  } else if (un) {
    int afford = u->cost <= G.aspis;
    sBuyBtn[0] = px + 12; sBuyBtn[1] = by; sBuyBtn[2] = pw - 24; sBuyBtn[3] = 46;
    d_rrect(px + 12, by, pw - 24, 46, 10, afford ? RGBA(70, 150, 90, 255) : RGBA(70, 66, 80, 255));
    d_button('x', px + 36, by + 23, 12);
    fmt_int(n1, sizeof n1, u->cost);
    snprintf(b, sizeof b, "Erforschen: %s", n1);
    d_text(F_BODY, px + 56, by + 11, AL_LEFT, afford ? white : RGBA(255, 160, 160, 255), b);
    icon(SPR_I_COIN, px + 60 + text_width(F_BODY, b), by + 15, 2, 0xffffffffu);
  }
  if (sBuyFlash > 0) {
    sBuyFlash--;
    d_rrect_line(px, py, pw, ph, 10, 3, RGBA(255, 215, 90, sBuyFlash * 6));
  }
  // footer
  float fx = 18, fy = SCREEN_H - 40;
  fx += hint(fx, fy, 'x', "Erforschen", white);
  fx += hint(fx, fy, 'L', "/ R  nächstes verfügbares", white);
  fx += hint(fx, fy, 'o', "Zurück", white);
  d_text(F_TINY, SCREEN_W - 16, fy + 4, AL_RIGHT, dim, "Steuerkreuz: wählen · Touch: ziehen, tippen");
}

/* ------------------------------------------------------------------ menus */

typedef struct { const char *label; int id; } MenuItem;
enum { MI_CONTINUE, MI_NEW, MI_VOLUME, MI_DIALOG, MI_CENSOR, MI_FPS, MI_RATE, MI_HELP, MI_CREDITS, MI_QUIT_TITLE, MI_SETTINGS, MI_BACK };
static MenuItem sMenu[12];
static int sNMenu, sMenuSel;
static float sMenuRect[12][4];

// mode 0 title, 1 pause, 2 settings
static void build_menu(int mode) {
  sNMenu = 0;
  if (mode == 2) {
    sMenu[sNMenu++] = (MenuItem){ "Lautstärke", MI_VOLUME };
    sMenu[sNMenu++] = (MenuItem){ "Dialogdauer", MI_DIALOG };
    sMenu[sNMenu++] = (MenuItem){ "Zensur", MI_CENSOR };
    sMenu[sNMenu++] = (MenuItem){ "Bildrate", MI_RATE };
    sMenu[sNMenu++] = (MenuItem){ "Eckanzeige FPS/CPU/Akku", MI_FPS };
    sMenu[sNMenu++] = (MenuItem){ "Zurück", MI_BACK };
  } else {
    if (mode == 1 || sHaveSave) sMenu[sNMenu++] = (MenuItem){ "Weiterspielen", MI_CONTINUE };
    if (mode == 0) sMenu[sNMenu++] = (MenuItem){ "Neues Spiel", MI_NEW };
    sMenu[sNMenu++] = (MenuItem){ "Einstellungen", MI_SETTINGS };
    sMenu[sNMenu++] = (MenuItem){ "Steuerung", MI_HELP };
    sMenu[sNMenu++] = (MenuItem){ "Mitwirkende", MI_CREDITS };
    if (mode == 1) sMenu[sNMenu++] = (MenuItem){ "Speichern und zum Titel", MI_QUIT_TITLE };
  }
  if (sMenuSel >= sNMenu) sMenuSel = 0;
}

static void menu_value(int id, char *out, size_t n) {
  out[0] = 0;
  switch (id) {
  case MI_VOLUME: snprintf(out, n, "%d %%", sVolume); break;
  case MI_DIALOG: snprintf(out, n, "%s", DIALOG_NAMES[sDialogDur]); break;
  case MI_CENSOR: snprintf(out, n, "%s", sCensor ? "An" : "Aus"); break;
  case MI_FPS: snprintf(out, n, "%s", sShowFps ? "An" : "Aus"); break;
  case MI_RATE: snprintf(out, n, "%s", sFps30 ? "30 FPS" : "60 FPS"); break;
  }
}

static void start_new_game(void);
static void continue_game(void);

static void menu_change(int id, int dir) {
  switch (id) {
  case MI_VOLUME:
    sVolume += dir * 10;
    sVolume = sVolume < 0 ? 0 : sVolume > 100 ? 100 : sVolume;
    break;
  case MI_DIALOG: sDialogDur = (sDialogDur + dir + 3) % 3; break;
  case MI_CENSOR: sCensor = !sCensor; break;
  case MI_FPS: sShowFps = !sShowFps; break;
  case MI_RATE: sFps30 = !sFps30; break;
  default: return;
  }
  apply_settings();
  save_settings();
  audio_play(SND_UI_MOVE, 1, 0);
}

static void menu_activate(int id) {
  switch (id) {
  case MI_CONTINUE:
    audio_play(SND_UI_SELECT, 1, 0);
    if (sScreen == SC_MENU) sScreen = SC_GAME;
    else continue_game();
    break;
  case MI_NEW:
    audio_play(SND_UI_SELECT, 1, 0);
    if (sHaveSave) sScreen = SC_CONFIRM;
    else start_new_game();
    break;
  case MI_VOLUME: case MI_DIALOG: case MI_CENSOR: case MI_FPS: case MI_RATE: menu_change(id, 1); break;
  case MI_HELP: sBackScreen = sScreen; sScreen = SC_HELP; audio_play(SND_UI_SELECT, 1, 0); break;
  case MI_SETTINGS: sBackScreen = sScreen; sScreen = SC_SETTINGS; sMenuSel = 0; audio_play(SND_UI_SELECT, 1, 0); break;
  case MI_BACK: sScreen = sBackScreen; sMenuSel = 0; audio_play(SND_UI_CLOSE, 1, 0); break;
  case MI_CREDITS: sBackScreen = sScreen; sScreen = SC_CREDITS; audio_play(SND_UI_SELECT, 1, 0); break;
  case MI_QUIT_TITLE:
    do_save("menue");
    audio_play(SND_UI_CLOSE, 1, 0);
    sScreen = SC_TITLE;
    sMenuSel = 0;
    break;
  }
}

static void menu_input(int mode) {
  build_menu(mode);
  if (sRepeat & B_UP) { sMenuSel = (sMenuSel + sNMenu - 1) % sNMenu; audio_play(SND_UI_MOVE, 1, 0); }
  if (sRepeat & B_DOWN) { sMenuSel = (sMenuSel + 1) % sNMenu; audio_play(SND_UI_MOVE, 1, 0); }
  if (sRepeat & B_LEFT) menu_change(sMenu[sMenuSel].id, -1);
  if (sRepeat & B_RIGHT) menu_change(sMenu[sMenuSel].id, 1);
  if (sPressed & B_CROSS) { menu_activate(sMenu[sMenuSel].id); return; }
  if (mode == 1 && (sPressed & (B_CIRCLE | B_START))) { sScreen = SC_GAME; audio_play(SND_UI_CLOSE, 1, 0); return; }
  if (mode == 2 && (sPressed & B_CIRCLE)) { menu_activate(MI_BACK); return; }
  if (sTouchUp && !sTouchMoved)
    for (int i = 0; i < sNMenu; i++)
      if (tapped(sMenuRect[i][0], sMenuRect[i][1], sMenuRect[i][2], sMenuRect[i][3])) {
        sMenuSel = i;
        int id = sMenu[i].id;
        if (id == MI_VOLUME || id == MI_DIALOG) menu_change(id, sTx0 < sMenuRect[i][0] + sMenuRect[i][2] * 0.6f ? -1 : 1);
        else menu_activate(id);
        return;
      }
}

static void draw_menu_list(float x, float y, float w) {
  uint32_t white = RGBA(245, 245, 240, 255);
  for (int i = 0; i < sNMenu; i++) {
    float h = 38, yy = y + i * 44;
    sMenuRect[i][0] = x; sMenuRect[i][1] = yy; sMenuRect[i][2] = w; sMenuRect[i][3] = h;
    int sel = i == sMenuSel;
    d_rrect(x, yy, w, h, 9, sel ? RGBA(255, 215, 90, 235) : RGBA(30, 28, 38, 200));
    uint32_t tc = sel ? RGBA(40, 30, 10, 255) : white;
    d_text(F_BODY, x + 16, yy + 9, AL_LEFT, tc, sMenu[i].label);
    char v[32];
    menu_value(sMenu[i].id, v, sizeof v);
    if (v[0]) {
      d_text(F_BODY, x + w - 34, yy + 9, AL_RIGHT, tc, v);
      d_text(F_SMALL, x + w - 26, yy + 10, AL_LEFT, tc, "◄►");
    }
  }
}

/* ------------------------------------------------------------------ screens */

static void start_new_game(void) {
  rng_seed((uint64_t)(sFrame * 2654435761u) ^ 0x5eedull ^ (uint64_t)sStats.fps);
  game_new(&G);
  apply_settings();
  sZoomArt = 0;
  sAcc = 0;
  on_planet_changed();
  sScreen = SC_GAME;
  sCursorShown = 1;
  delete_save();
  do_save("neu");
  app_log("[spiel] neues Spiel");
}

static void continue_game(void) {
  sScreen = SC_GAME;
  sAcc = 0;
  sZoomArt = G.artInit;
  app_log("[spiel] fortgesetzt: Planet %d, %lld Aspis", G.planet + 1, (long long)G.aspis);
}

static void draw_title(void) {
  draw_sky(1);
  // the planet of the current game in the background
  if (G.planet <= 4 && G.body.w > 0 && !G.artInit) {
    double z = zoom_for_body();
    if (G.body.kind == BK_SERPENT) z *= 0.8;
    sZoom = z;
    layout_body();
    sOx += 170;
    upload_planet();
    int tw, th;
    dtex_size(sTexPlanet, &tw, &th);
    d_tex(sTexPlanet, sOx, sOy, tw * (float)z, th * (float)z, 0, 0, 1, 1, RGBA(255, 255, 255, 255));
  }
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(10, 10, 20, 90));
  // banner (original pixel art) and title
  const unsigned short *r = SPR_RECT[SPR_BANNER];
  float bs = 9;
  d_sprite_rect(SPR_BANNER, 40, 40, r[2] * bs, r[3] * bs, 0xffffffffu);
  text_sh(F_TITLE, 40, 104, AL_LEFT, RGBA(255, 250, 235, 255), "Little Dig Game");
  text_sh(F_BODY, 44, 174, AL_LEFT, RGBA(235, 230, 215, 255), "Grabe. Forsche. Opfere.");
  build_menu(0);
  draw_menu_list(40, 220, 380);
  char b[200];
  snprintf(b, sizeof b, "Vita-Port v%s · Originalspiel von Alexander Douglas (MIT)", VERSION_STR);
  text_sh(F_TINY, 40, SCREEN_H - 26, AL_LEFT, RGBA(235, 235, 235, 230), b);
  float fx = 520, fy = SCREEN_H - 34;
  hint(fx, fy, 'x', "Wählen", RGBA(240, 240, 240, 255));
}

static const char *HELP[] = {
  "Ziel: Baut mit euren Arbeitern Planet für Planet ab.",
  "Jeder Arbeiter gräbt einige Blöcke und stirbt dann.",
  "",
  "\x10 Steuerkreuz / linker Stick: Zeiger bewegen",
  "\x11 Arbeiter an der nächsten Oberfläche absetzen (halten = mehrere)",
  "\x12 Arbeiter an einer zufälligen Stelle absetzen",
  "\x13 Forschungslabor öffnen",
  "\x14 Dialog schließen",
  "\x15 Schild aktivieren (sobald erforscht)",
  "\x16 Menü und Einstellungen",
  "",
  "Touch: auf den Planeten tippen setzt einen Arbeiter ab,",
  "auf Dialoge tippen schließt sie, Knöpfe sind antippbar.",
  "Im Labor: Steuerkreuz wählt, L/R springt zum nächsten",
  "erforschbaren Eintrag, Ziehen verschiebt den Baum.",
};

static void draw_help(void) {
  draw_sky(1);
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(10, 10, 20, 150));
  panel(120, 30, 720, 484, 1);
  uint32_t white = RGBA(245, 245, 240, 255);
  text_sh(F_BIG, 150, 44, AL_LEFT, white, "Steuerung");
  float y = 100;
  for (unsigned i = 0; i < sizeof HELP / sizeof HELP[0]; i++, y += 25) {
    const char *s = HELP[i];
    float x = 150;
    switch ((unsigned char)s[0]) {
    case 0x10: d_text(F_SMALL, x, y, AL_LEFT, RGBA(255, 224, 120, 255), "◄►"); s++; x += 34; break;
    case 0x11: d_button('x', x + 11, y + 11, 10); s++; x += 34; break;
    case 0x12: d_button('s', x + 11, y + 11, 10); s++; x += 34; break;
    case 0x13: d_button('t', x + 11, y + 11, 10); s++; x += 34; break;
    case 0x14: d_button('o', x + 11, y + 11, 10); s++; x += 34; break;
    case 0x15: d_text(F_TINY, x, y + 3, AL_LEFT, RGBA(255, 224, 120, 255), "SELECT"); s++; x += 60; break;
    case 0x16: d_text(F_TINY, x, y + 3, AL_LEFT, RGBA(255, 224, 120, 255), "START"); s++; x += 60; break;
    }
    d_text(F_SMALL, x, y, AL_LEFT, white, s);
  }
  hint(150, 472, 'o', "Zurück", white);
}

static const char *CREDITS[] = {
  "Originalspiel: \"Little Dig Game\" von Alexander Douglas (bicken-bones)",
  "Idee, Spielmechanik, Geschichte und Pixelgrafiken stammen aus dem Original.",
  "Lizenz: MIT – Copyright (c) 2025 Alexander Douglas",
  "",
  "PS-Vita-Port (C, vita2d): bit-wmike – Code, deutsche Texte, Steuerung",
  "Schrift: Murecho (The Murecho Project Authors, SIL Open Font License 1.1)",
  "Menü-Klicks: Kenney Interface Sounds (CC0)",
  "Alle übrigen Geräusche werden im Spiel synthetisiert.",
  "Bibliotheken: stb_truetype, stb_vorbis (Public Domain / MIT), vita2d, VitaSDK",
  "",
  "Das Original enthält keine Musik; Online-Funktionen wurden entfernt.",
};

static void draw_credits(void) {
  draw_sky(1);
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(10, 10, 20, 150));
  panel(60, 30, 840, 484, 1);
  uint32_t white = RGBA(245, 245, 240, 255);
  text_sh(F_BIG, 90, 44, AL_LEFT, white, "Mitwirkende");
  float y = 104;
  for (unsigned i = 0; i < sizeof CREDITS / sizeof CREDITS[0]; i++, y += 28) d_text(F_SMALL, 90, y, AL_LEFT, white, CREDITS[i]);
  char b[64];
  snprintf(b, sizeof b, "Version %s", VERSION_STR);
  d_text(F_SMALL, 870, 472, AL_RIGHT, RGBA(200, 200, 205, 255), b);
  hint(90, 472, 'o', "Zurück", white);
}

static void draw_confirm(void) {
  draw_title();
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, 140));
  panel(230, 180, 500, 180, 1);
  uint32_t white = RGBA(245, 245, 240, 255);
  text_sh(F_HEAD, 480, 200, AL_CENTER, white, "Neues Spiel beginnen?");
  d_text(F_SMALL, 480, 244, AL_CENTER, RGBA(220, 215, 205, 255), "Der bisherige Spielstand wird überschrieben.");
  float w = hint_width('x', "Ja") + hint_width('o', "Nein");
  float x = 480 - w / 2;
  x += hint(x, 300, 'x', "Ja", white);
  hint(x, 300, 'o', "Nein", white);
}

static void draw_end(void) {
  char b[200], n1[32];
  d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, 120));
  panel(270, 120, 420, 300, 1);
  uint32_t white = RGBA(245, 245, 240, 255);
  text_sh(F_BIG, 480, 136, AL_CENTER, white, G.state == GS_WON ? "Gewonnen!" : "Verloren");
  int t = (int)G.stats.runtimeS;
  float y = 196;
  snprintf(b, sizeof b, "Spielzeit %d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
  icon(SPR_I_CLOCK, 310, y + 3, 2, 0xffffffffu); d_text(F_BODY, 340, y, AL_LEFT, white, b); y += 30;
  fmt_int(n1, sizeof n1, G.stats.clickCount);
  snprintf(b, sizeof b, "%s Klicks", n1);
  icon(SPR_I_CURSOR, 310, y + 3, 2, 0xffffffffu); d_text(F_BODY, 340, y, AL_LEFT, white, b); y += 30;
  fmt_int(n1, sizeof n1, G.stats.digCount);
  snprintf(b, sizeof b, "%s Blöcke abgebaut", n1);
  icon(SPR_I_PICK, 310, y + 3, 2, 0xffffffffu); d_text(F_BODY, 340, y, AL_LEFT, white, b); y += 30;
  fmt_int(n1, sizeof n1, G.stats.deathCount);
  snprintf(b, sizeof b, "%s Arbeiter verbraucht", n1);
  icon(SPR_I_SKULL, 310, y + 3, 2, 0xffffffffu); d_text(F_BODY, 340, y, AL_LEFT, white, b); y += 30;
  long karma = (long)floor(G.u.karma + 0.5);
  snprintf(b, sizeof b, "%s%ld Karma", karma > 0 ? "+" : "", karma);
  icon(SPR_I_KARMA, 310, y + 3, 2, 0xffffffffu); d_text(F_BODY, 340, y, AL_LEFT, white, b);
  hint(410, 370, 'x', "Zum Titel", white);
}

/* ------------------------------------------------------------------ game screen input */

static void game_input(void) {
  if (sPressed & B_START) { sScreen = SC_MENU; sMenuSel = 0; audio_play(SND_UI_OPEN, 1, 0); return; }
  int running = G.state == GS_RUNNING;
  if ((sPressed & B_TRIANGLE) && running) { research_open(); return; }
  if ((sPressed & B_CIRCLE) && dlg_dismissable(&G)) dlg_dismiss(&G);
  if ((sPressed & B_SELECT) && running && G.u.shieldsUnlocked) {
    int r = game_activate_shield(&G);
    if (r == 0) { sShieldFlash = 36; audio_play(SND_UI_ERROR, 1, 0); }
  }
  // cursor
  if (G.planet <= 4 && G.body.w > 0) {
    float mx = 0, my = 0;
    if (sHeld & B_LEFT) mx -= 1;
    if (sHeld & B_RIGHT) mx += 1;
    if (sHeld & B_UP) my -= 1;
    if (sHeld & B_DOWN) my += 1;
    mx += sIn.lx; my += sIn.ly;
    if (mx != 0 || my != 0) {
      sCursorShown = 1;
      float sp = (sHeld & B_R) ? 9 : 4.5f;
      sCurX += mx * sp / sZoom;
      sCurY += my * sp / sZoom;
      double m = 6;
      if (sCurX < -m) sCurX = -m;
      if (sCurY < -m) sCurY = -m;
      if (sCurX > G.body.w + m) sCurX = G.body.w + m;
      if (sCurY > G.body.h + m) sCurY = G.body.h + m;
    }
  }
  int spawnTry = 0;
  if (sPressed & B_CROSS) { spawnTry = 1; sCrossHold = 0; }
  else if (sHeld & B_CROSS) { if (++sCrossHold >= 20 && (sCrossHold - 20) % 8 == 0) spawnTry = 1; }
  if (spawnTry && running) {
    int r = game_try_spawn_at(&G, sCurX, sCurY);
    if (r == 1) audio_play(SND_SPAWN, 1, 0);
    else if (r == 0 && (sPressed & B_CROSS)) { sCostFlash = 36; audio_play(SND_UI_ERROR, 1, 0); }
    else if (r == -2 && (sPressed & B_CROSS)) toast("Höchstens 200 Arbeiter gleichzeitig.");
  }
  if ((sPressed & B_SQUARE) && running && G.body.nsurf > 0) {
    int sp = G.surf[(int)(frand() * G.body.nsurf) % G.body.nsurf];
    int r = game_try_spawn_at(&G, G.px[sp].x, G.px[sp].y);
    if (r == 1) audio_play(SND_SPAWN, 1, 0);
    else if (r == 0) { sCostFlash = 36; audio_play(SND_UI_ERROR, 1, 0); }
  }
  // touch
  if (sTouchUp && !sTouchMoved) {
    if (tapped(sMenuBtn[0], sMenuBtn[1], sMenuBtn[2], sMenuBtn[3])) { sScreen = SC_MENU; sMenuSel = 0; audio_play(SND_UI_OPEN, 1, 0); return; }
    if (running && tapped(sResearchBtn[0], sResearchBtn[1], sResearchBtn[2], sResearchBtn[3])) { research_open(); return; }
    if (sShieldBtn[2] > 0 && tapped(sShieldBtn[0], sShieldBtn[1], sShieldBtn[2], sShieldBtn[3])) {
      if (game_activate_shield(&G) == 0) { sShieldFlash = 36; audio_play(SND_UI_ERROR, 1, 0); }
      return;
    }
    if (sDlgRect[2] > 0 && tapped(sDlgRect[0], sDlgRect[1], sDlgRect[2], sDlgRect[3])) {
      if (dlg_dismissable(&G)) dlg_dismiss(&G);
      return;
    }
    if (running && G.planet <= 4 && sZoom > 0) {
      double bx = (sTx0 - sOx) / sZoom, by = (sTy0 - sOy) / sZoom;
      int r = game_try_spawn_at(&G, bx, by);
      sCursorShown = 0;
      if (r == 1) audio_play(SND_SPAWN, 1, 0);
      else if (r == 0) { sCostFlash = 36; audio_play(SND_UI_ERROR, 1, 0); }
    }
  }
}

/* ------------------------------------------------------------------ init / frame */

int app_init(const AppConfig *cfg) {
  sCfg = *cfg;
  snprintf(sSavePath, sizeof sSavePath, "%s/save.bin", cfg->saveDir);
  snprintf(sIniPath, sizeof sIniPath, "%s/settings.ini", cfg->saveDir);
  if (font_init(cfg->dataDir)) { app_log("Schrift nicht gefunden"); return -1; }
  if (sprites_init(cfg->dataDir)) { app_log("atlas.raw nicht gefunden"); return -2; }
  sTexPlanet = dtex_create(GRID_W, GRID_H);
  sTexGlass = dtex_create(HG_W, HG_H);
  load_settings();
  G.sfx = game_sfx;
  G.log = game_log;
  G.dialogMod = 1;
  if (game_load(&G, sSavePath) == 0) {
    sHaveSave = 1;
    app_log("[save] geladen: Planet %d, %lld Aspis, %.0f s Spielzeit", G.planet + 1, (long long)G.aspis, G.stats.runtimeS);
  } else {
    rng_seed(0x1234);
    game_new(&G);
    app_log("[save] kein Spielstand");
  }
  apply_settings();
  on_planet_changed();
  app_log("[einstellungen] lautstaerke %d, dialogdauer %s, zensur %d, eckanzeige %d, bildrate %d", sVolume, DIALOG_NAMES[sDialogDur],
          sCensor, sShowFps, app_target_fps());
  app_log("Little Dig Game Vita %s bereit (Spielzustand %u KiB)", VERSION_STR, (unsigned)(sizeof(Game) / 1024));
  return 0;
}

void app_stats(const AppStats *s) { sStats = *s; }
int app_target_fps(void) { return sFps30 ? 30 : 60; }

static void read_input(const Input *in) {
  sIn = *in;
  sPrev = sHeld;
  sHeld = in->held;
  sPressed = sHeld & ~sPrev;
  sRepeat = sPressed;
  for (int b = 0; b < 12; b++) {
    uint32_t m = 1u << b;
    if (sHeld & m) {
      if (++sRepeatT[b] > 18 && (sRepeatT[b] - 18) % 5 == 0) sRepeat |= m;
    } else sRepeatT[b] = 0;
  }
  // analog stick acts as d-pad for menus
  static int stickT;
  uint32_t sd = 0;
  if (in->lx < -0.6f) sd |= B_LEFT;
  if (in->lx > 0.6f) sd |= B_RIGHT;
  if (in->ly < -0.6f) sd |= B_UP;
  if (in->ly > 0.6f) sd |= B_DOWN;
  static uint32_t sdPrev;
  if (sd && sd != sdPrev) { sRepeat |= sd; stickT = 0; }
  else if (sd && ++stickT > 18 && (stickT - 18) % 6 == 0) sRepeat |= sd;
  sdPrev = sd;
  sTouchPrev = sTouch;
  sTxPrev = sTx; sTyPrev = sTy;
  sTouch = in->touch;
  if (sTouch) { sTx = in->tx; sTy = in->ty; }
  sTouchDown = sTouch && !sTouchPrev;
  sTouchUp = !sTouch && sTouchPrev;
  if (sTouchDown) { sTx0 = sTx; sTy0 = sTy; sTouchMoved = 0; sTxPrev = sTx; sTyPrev = sTy; }
  if (sTouch && (fabsf(sTx - sTx0) > 14 || fabsf(sTy - sTy0) > 14)) sTouchMoved = 1;
}

#ifndef VITA
// host test helper: AUTOPLAY=<ticks per frame> plays with the bot policy (tools/bot.c) inside the app
static int sAuto;
static void autoplay_step(void) {
  if (dlg_dismissable(&G)) dlg_dismiss(&G);
  if (G.state != GS_RUNNING) return;
  int best = -1;
  for (int i = 0; i < U_COUNT; i++)
    if (purchasable(i) && (best < 0 || UPG[i].cost < UPG[best].cost)) best = i;
  if (best >= 0 && UPG[best].cost < G.aspis) { game_buy(&G, best); game_research_closed(&G); }
  if (G.planet == 4 && G.u.shieldsUnlocked && !G.shieldActive) {
    for (int i = 0; i < G.ntimers; i++)
      if (G.timers[i].type == TM_SEG_KILL && G.shieldCost <= G.aspis) { game_activate_shield(&G); break; }
  }
  double ev = game_calc_ev(&G);
  for (int k = 0; k < 50; k++) {
    if (!G.spawningAllowed || G.planet > 4) break;
    if (!(G.spawnCost == 0 || (G.aspis >= G.spawnCost && 0.75 * ev > G.spawnCost))) break;
    if (game_try_spawn_at(&G, frand() * G.body.w, frand() * G.body.h) != 1) break;
  }
}
#endif

static void run_logic(double dt) {
  if (sScreen != SC_GAME && sScreen != SC_RESEARCH && sScreen != SC_END) return;
  game_set_dialog_pause(&G, sScreen == SC_RESEARCH);
  // particles may fly over the whole screen
  if (sZoom > 0) {
    G.partX0 = (float)(-sOx / sZoom) - 2; G.partY0 = (float)(-sOy / sZoom) - 2;
    G.partX1 = (float)((SCREEN_W - sOx) / sZoom) + 2; G.partY1 = (float)((SCREEN_H - sOy) / sZoom) + 2;
  }
  sAcc += dt;
  if (sAcc > 4.0 / TICKS_PER_S) sAcc = 4.0 / TICKS_PER_S;
#ifndef VITA
  static int autoInit;
  if (!autoInit) { autoInit = 1; const char *e = getenv("AUTOPLAY"); sAuto = e ? atoi(e) : 0; }
  if (sAuto > 0) sAcc = sAuto / (double)TICKS_PER_S;
#endif
  int prevState = G.state;
  while (sAcc >= 1.0 / TICKS_PER_S - 1e-6) {
    sAcc -= 1.0 / TICKS_PER_S;
    game_tick(&G);
#ifndef VITA
    if (sAuto > 0 && G.tick % 30 == 0) autoplay_step();
#endif
    if (G.planetChanged) on_planet_changed();
    if (G.gameOverRequest) {
      G.gameOverRequest = 0;
      sZoomArt = 1;
      sZoomSrc = 200;
      sZoomDst = fmin((double)SCREEN_W / 256, (double)SCREEN_H / 256);
    }
  }
  if (prevState == GS_RUNNING && G.state != GS_RUNNING) { delete_save(); app_log("[spiel] Ende der Partie, Spielstand geloescht"); }
  if (G.endedRequest && sScreen == SC_GAME) { G.endedRequest = 0; sScreen = SC_END; }
  update_zoom();
  // saving
  sSaveT++;
  if (G.saveRequest == 2) do_save("planet");
  else if (G.saveRequest == 1) { sSavePending = 1; G.saveRequest = 0; }
  G.saveRequest = 0;
  static int lastStatus;
  if (G.tick - lastStatus >= 60 * TICKS_PER_S || G.tick < lastStatus) {
    lastStatus = G.tick;
    int alive = 0;
    for (int i = 0; i < G.nguys; i++) alive += G.guys[i].active && G.guys[i].alive;
    int ups = 0;
    for (int i = 0; i < U_COUNT; i++) ups += G.u.purchased[i];
    app_log("[status] %.0f s, Planet %d (%s) %.1f %%, %lld Aspis, %d Arbeiter, Kosten %lld, Forschung %d/%d, Karma %.0f, %d Partikel",
            G.stats.runtimeS, G.planet + 1, planet_name(G.planet), body_health(&G) * 100, (long long)G.aspis, alive,
            (long long)G.spawnCost, ups, U_COUNT, G.u.karma, G.npart);
  }
  if (G.state == GS_RUNNING && G.planet < 4 && ((sSavePending && sSaveT > 5 * 60) || sSaveT > 30 * 60)) do_save("auto");
}

void app_frame(const Input *in, double dt) {
  sFrame++;
  read_input(in);
  if (sCostFlash > 0) sCostFlash--;
  if (sShieldFlash > 0) sShieldFlash--;
  if (sToastT > 0) sToastT--;

  // input per screen
  switch (sScreen) {
  case SC_TITLE: menu_input(0); break;
  case SC_GAME: game_input(); break;
  case SC_RESEARCH: research_input(); break;
  case SC_MENU: menu_input(1); break;
  case SC_SETTINGS: menu_input(2); break;
  case SC_HELP: case SC_CREDITS:
    if ((sPressed & (B_CIRCLE | B_CROSS | B_START)) || (sTouchUp && !sTouchMoved)) { sScreen = sBackScreen; audio_play(SND_UI_CLOSE, 1, 0); }
    break;
  case SC_CONFIRM:
    if (sPressed & B_CROSS) start_new_game();
    else if ((sPressed & B_CIRCLE) || (sTouchUp && !sTouchMoved && sTy0 > 320 && sTx0 > 480)) sScreen = SC_TITLE;
    else if (sTouchUp && !sTouchMoved && sTy0 > 280) start_new_game();
    break;
  case SC_END:
    if ((sPressed & B_CROSS) || (sTouchUp && !sTouchMoved)) {
      sScreen = SC_TITLE;
      rng_seed(0x777 + sFrame);
      game_new(&G);
      apply_settings();
      on_planet_changed();
      sZoomArt = 0;
    }
    break;
  }
  run_logic(dt);

  // draw
  dl_begin();
  switch (sScreen) {
  case SC_TITLE: draw_title(); break;
  case SC_CONFIRM: draw_confirm(); break;
  case SC_HELP: draw_help(); break;
  case SC_CREDITS: draw_credits(); break;
  case SC_RESEARCH: draw_research(); break;
  case SC_SETTINGS:
    if (sBackScreen == SC_TITLE) draw_title();
    else { draw_world(0); draw_hud(); }
    d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, 150));
    panel(250, 80, 460, 380, 1);
    text_sh(F_BIG, 480, 94, AL_CENTER, RGBA(245, 245, 240, 255), "Einstellungen");
    build_menu(2);
    draw_menu_list(270, 150, 420);
    hint(270, 420, 'o', "Zurück", RGBA(245, 245, 240, 255));
    break;
  default:
    draw_world(sScreen == SC_GAME);
    if (!G.artInit) draw_hud();
    draw_dialog();
    if (sScreen == SC_MENU) {
      d_rect(0, 0, SCREEN_W, SCREEN_H, RGBA(0, 0, 0, 150));
      panel(270, 90, 420, 350, 1);
      text_sh(F_BIG, 480, 104, AL_CENTER, RGBA(245, 245, 240, 255), "Pause");
      build_menu(1);
      draw_menu_list(290, 160, 380);
    }
    if (sScreen == SC_END) draw_end();
    break;
  }
  if (sToastT > 0) {
    float a = sToastT > 20 ? 1 : sToastT / 20.0f, w = text_width(F_BODY, sToast) + 40;
    d_rrect(480 - w / 2, 70, w, 40, 10, RGBA(20, 20, 28, (int)(220 * a)));
    d_text(F_BODY, 480, 79, AL_CENTER, RGBA(255, 255, 255, (int)(255 * a)), sToast);
  }
  if (sShowFps) {
    char b[64];
    if (sStats.battery >= 0) snprintf(b, sizeof b, "%.0f FPS  CPU %.0f %%  Akku %d %%%s", sStats.fps, sStats.cpu, sStats.battery, sStats.charging ? "+" : "");
    else snprintf(b, sizeof b, "%.0f FPS  CPU %.0f %%", sStats.fps, sStats.cpu);
    float w = text_width(F_TINY, b) + 10;
    d_rrect(SCREEN_W / 2 - w / 2, 1, w, 17, 5, RGBA(0, 0, 0, 90));
    d_text(F_TINY, SCREEN_W / 2, 2, AL_CENTER, RGBA(255, 255, 255, 170), b);
  }
}
