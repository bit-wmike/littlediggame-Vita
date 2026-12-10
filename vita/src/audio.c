// Synthesized sound effects (see audio.h). Each sound is one or more layers: an oscillator or noise
// with a pitch sweep, an attack/decay envelope and a one-pole low-pass with its own sweep.
#include "audio.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_VORBIS_HEADER_ONLY
#include "../third_party/stb/stb_vorbis.c"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void (*sLock)(void), (*sUnlock)(void);
static void lk(void) { if (sLock) sLock(); }
static void ul(void) { if (sUnlock) sUnlock(); }

enum { W_SINE, W_SQUARE, W_SAW, W_TRI, W_NOISE, W_HISS, W_CRACKLE };
typedef struct {
  int wave;
  float t0, dur, f0, f1;   // start, length (s), pitch sweep (exponential)
  float vol, atk;          // level, attack (s)
  float lp0, lp1;          // low-pass coefficient sweep (0..1, 1 = open)
  float vib, vibHz;        // vibrato depth (ratio) and rate
  float decay;             // envelope decay constant (5 = to ~-43 dB at the end, 0 = flat with short release)
} Layer;
typedef struct { const char *ogg; float level; int limit; int nl; Layer l[5]; } SoundDef;

#define L(...) { __VA_ARGS__ }
static const SoundDef DEFS[SND_COUNT] = {
  // dig damage: short taps
  [SND_DMG_DIRT] = { 0, 0.35f, 2, 2, { L(W_NOISE, 0, .07f, 0, 0, .9f, .002f, .25f, .08f, 0, 0, 5), L(W_SINE, 0, .06f, 140, 70, .6f, .001f, 1, 1, 0, 0, 5) } },
  [SND_DMG_GOLD] = { 0, 0.3f, 2, 3, { L(W_SINE, 0, .12f, 2350, 2300, .5f, .001f, 1, 1, 0, 0, 7), L(W_SINE, 0, .1f, 3420, 3400, .3f, .001f, 1, 1, 0, 0, 8), L(W_NOISE, 0, .03f, 0, 0, .5f, .001f, .5f, .3f, 0, 0, 5) } },
  [SND_DMG_TOMB] = { 0, 0.35f, 2, 2, { L(W_NOISE, 0, .06f, 0, 0, .8f, .001f, .4f, .2f, 0, 0, 6), L(W_TRI, 0, .08f, 420, 300, .5f, .001f, 1, 1, 0, 0, 6) } },
  [SND_DMG_DIAMOND] = { 0, 0.25f, 2, 2, { L(W_SINE, 0, .18f, 3700, 3650, .5f, .001f, 1, 1, 0, 0, 7), L(W_SINE, 0, .14f, 5300, 5250, .3f, .001f, 1, 1, 0, 0, 8) } },
  [SND_DMG_MAGIC] = { 0, 0.3f, 2, 2, { L(W_SINE, 0, .25f, 880, 900, .5f, .005f, 1, 1, .02f, 9, 5), L(W_SINE, 0, .25f, 1320, 1350, .3f, .005f, 1, 1, .02f, 7, 5) } },
  [SND_DMG_EGG] = { 0, 0.35f, 2, 2, { L(W_TRI, 0, .09f, 300, 200, .6f, .001f, 1, 1, 0, 0, 6), L(W_NOISE, 0, .05f, 0, 0, .5f, .001f, .2f, .1f, 0, 0, 6) } },
  [SND_DMG_SERPENT] = { 0, 0.35f, 2, 2, { L(W_SAW, 0, .12f, 160, 90, .5f, .002f, .12f, .05f, 0, 0, 5), L(W_NOISE, 0, .06f, 0, 0, .4f, .002f, .15f, .05f, 0, 0, 5) } },
  // dig finished
  [SND_FIN_DIRT] = { 0, 0.5f, 2, 3, { L(W_NOISE, 0, .22f, 0, 0, .9f, .003f, .2f, .04f, 0, 0, 4), L(W_SINE, 0, .12f, 120, 50, .7f, .002f, 1, 1, 0, 0, 4), L(W_NOISE, .05f, .12f, 0, 0, .4f, .002f, .1f, .03f, 0, 0, 5) } },
  [SND_FIN_GOLD] = { 0, 0.45f, 2, 3, { L(W_SINE, 0, .25f, 1568, 1568, .5f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .07f, .35f, 2093, 2093, .5f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .07f, .3f, 4186, 4186, .15f, .002f, 1, 1, 0, 0, 5) } },
  [SND_FIN_TOMB] = { 0, 0.5f, 2, 2, { L(W_NOISE, 0, .3f, 0, 0, .9f, .002f, .35f, .05f, 0, 0, 4), L(W_TRI, 0, .15f, 260, 140, .5f, .002f, 1, 1, 0, 0, 4) } },
  [SND_FIN_DIAMOND] = { 0, 0.4f, 2, 4, { L(W_SINE, 0, .2f, 2637, 2637, .4f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .06f, .2f, 3136, 3136, .4f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .12f, .35f, 3951, 3951, .4f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .12f, .35f, 5274, 5274, .15f, .002f, 1, 1, 0, 0, 5) } },
  [SND_FIN_MAGIC] = { 0, 0.5f, 1, 4, { L(W_SINE, 0, 1.2f, 523, 523, .4f, .05f, 1, 1, .01f, 6, 3), L(W_SINE, .1f, 1.1f, 659, 659, .35f, .05f, 1, 1, .01f, 6, 3), L(W_SINE, .2f, 1.0f, 784, 784, .35f, .05f, 1, 1, .01f, 6, 3), L(W_SINE, .3f, 1.0f, 1047, 1047, .3f, .05f, 1, 1, .01f, 6, 3) } },
  [SND_FIN_EGG] = { 0, 0.5f, 2, 2, { L(W_NOISE, 0, .18f, 0, 0, .8f, .001f, .6f, .1f, 0, 0, 5), L(W_SQUARE, 0, .1f, 180, 90, .3f, .001f, .2f, .1f, 0, 0, 5) } },
  [SND_FIN_SERPENT] = { 0, 0.5f, 2, 2, { L(W_NOISE, 0, .25f, 0, 0, .8f, .003f, .3f, .03f, 0, 0, 4), L(W_SAW, 0, .2f, 120, 60, .5f, .003f, .1f, .03f, 0, 0, 4) } },
  // deaths
  [SND_DEATH_REGULAR] = { 0, 0.4f, 2, 2, { L(W_SINE, 0, .18f, 90, 45, .9f, .002f, 1, 1, 0, 0, 4), L(W_NOISE, 0, .12f, 0, 0, .4f, .002f, .1f, .03f, 0, 0, 5) } },
  [SND_DEATH_ASCEND] = { 0, 0.3f, 2, 2, { L(W_SINE, 0, .7f, 500, 1400, .5f, .08f, 1, 1, .015f, 7, 3), L(W_SINE, 0, .7f, 750, 2100, .2f, .08f, 1, 1, .015f, 7, 3) } },
  [SND_DEATH_DESCEND] = { 0, 0.3f, 2, 1, { L(W_SAW, 0, .7f, 400, 90, .5f, .05f, .15f, .04f, .02f, 5, 3) } },
  [SND_DEATH_EXPLODE] = { 0, 0.6f, 2, 3, { L(W_NOISE, 0, .6f, 0, 0, 1, .002f, .5f, .03f, 0, 0, 4), L(W_SINE, 0, .45f, 90, 30, .9f, .002f, 1, 1, 0, 0, 3), L(W_CRACKLE, .05f, .4f, 0, 0, .4f, .002f, .6f, .2f, 0, 0, 4) } },
  [SND_DEATH_EGG] = { 0, 0.45f, 2, 2, { L(W_CRACKLE, 0, .7f, 0, 0, .9f, .02f, .7f, .3f, 0, 0, 3), L(W_NOISE, 0, .7f, 0, 0, .4f, .05f, .08f, .04f, 0, 0, 3) } },
  [SND_DEATH_SERPENT] = { 0, 0.45f, 3, 2, { L(W_NOISE, 0, .2f, 0, 0, .8f, .002f, .4f, .05f, 0, 0, 4), L(W_SQUARE, 0, .15f, 220, 80, .4f, .002f, .2f, .05f, 0, 0, 4) } },
  // story
  [SND_HISS] = { 0, 0.5f, 1, 2, { L(W_HISS, 0, 1.4f, 0, 0, .8f, .25f, .9f, .6f, 0, 0, 1.5f), L(W_HISS, .1f, 1.2f, 0, 0, .4f, .3f, .7f, .5f, 0, 0, 2) } },
  [SND_FOREMAN_DEATH] = { 0, 0.5f, 1, 3, { L(W_SINE, 0, 1.3f, 1400, 250, .4f, .02f, 1, 1, 0, 0, 0), L(W_SINE, 1.3f, .4f, 70, 35, 1, .002f, 1, 1, 0, 0, 4), L(W_NOISE, 1.3f, .4f, 0, 0, .6f, .002f, .15f, .03f, 0, 0, 4) } },
  [SND_SKY_CHANGE] = { 0, 0.45f, 1, 3, { L(W_SAW, 0, 2.6f, 55, 52, .5f, 1.0f, .03f, .08f, .01f, 3, 1.5f), L(W_SAW, 0, 2.6f, 82.4f, 78, .4f, 1.0f, .03f, .08f, .01f, 3.3f, 1.5f), L(W_SINE, .3f, 2.2f, 440, 415, .15f, .8f, 1, 1, .02f, 5, 2) } },
  [SND_SERPENT_REVEAL] = { 0, 0.55f, 1, 4, { L(W_SAW, 0, 3.0f, 55, 55, .6f, .4f, .04f, .1f, 0, 0, 1.5f), L(W_SAW, 0, 3.0f, 58.3f, 58.3f, .5f, .4f, .04f, .1f, 0, 0, 1.5f), L(W_SINE, 0, 1.5f, 70, 30, .8f, .01f, 1, 1, 0, 0, 3), L(W_HISS, .5f, 2.0f, 0, 0, .4f, .4f, .8f, .5f, 0, 0, 2) } },
  [SND_RADIO] = { 0, 0.35f, 1, 3, { L(W_CRACKLE, 0, .9f, 0, 0, .7f, .01f, .8f, .8f, 0, 0, 0), L(W_NOISE, 0, .9f, 0, 0, .3f, .01f, .6f, .6f, 0, 0, 0), L(W_SINE, .9f, .08f, 1000, 1000, .3f, .002f, 1, 1, 0, 0, 0) } },
  [SND_SERPENT_DEATH] = { 0, 0.6f, 1, 3, { L(W_SAW, 0, 2.5f, 130, 35, .6f, .02f, .08f, .02f, .05f, 6, 2), L(W_HISS, 0, 2.5f, 0, 0, .5f, .05f, .8f, .3f, 0, 0, 2), L(W_SINE, 0, 1.0f, 60, 30, .8f, .01f, 1, 1, 0, 0, 3) } },
  // walking
  [SND_WALK_DIRT] = { 0, 0.15f, 2, 1, { L(W_NOISE, 0, .03f, 0, 0, .8f, .001f, .3f, .2f, 0, 0, 5) } },
  [SND_WALK_GOOP] = { 0, 0.15f, 2, 1, { L(W_SINE, 0, .06f, 320, 140, .7f, .002f, 1, 1, 0, 0, 4) } },
  [SND_WALK_SNOW] = { 0, 0.12f, 2, 1, { L(W_NOISE, 0, .04f, 0, 0, .8f, .002f, .8f, .5f, 0, 0, 4) } },
  [SND_WALK_SERPENT] = { 0, 0.12f, 2, 1, { L(W_TRI, 0, .05f, 180, 120, .6f, .002f, 1, 1, 0, 0, 4) } },
  [SND_NEXT_PLANET] = { 0, 0.45f, 1, 3, { L(W_NOISE, 0, 1.6f, 0, 0, .6f, .6f, .02f, .5f, 0, 0, 2), L(W_SINE, .2f, 1.2f, 220, 880, .3f, .3f, 1, 1, .01f, 5, 2), L(W_SINE, .2f, 1.2f, 330, 1320, .15f, .3f, 1, 1, .01f, 5, 2) } },
  [SND_SHIELD_ON] = { 0, 0.35f, 1, 2, { L(W_SQUARE, 0, .35f, 300, 900, .4f, .01f, .25f, .4f, 0, 0, 2), L(W_SINE, 0, .5f, 600, 1800, .3f, .01f, 1, 1, .02f, 12, 2) } },
  [SND_SHIELD_OFF] = { 0, 0.3f, 1, 1, { L(W_SQUARE, 0, .35f, 900, 300, .4f, .01f, .4f, .2f, 0, 0, 3) } },
  [SND_SHIELD_BLOCK] = { 0, 0.3f, 3, 2, { L(W_SINE, 0, .3f, 1200, 1150, .5f, .001f, 1, 1, 0, 0, 5), L(W_SINE, 0, .25f, 1830, 1800, .35f, .001f, 1, 1, 0, 0, 6) } },
  [SND_SERPENT_ATTACK] = { 0, 0.5f, 1, 2, { L(W_SAW, 0, .9f, 85, 70, .7f, .05f, .06f, .12f, .06f, 9, 2), L(W_HISS, 0, .9f, 0, 0, .4f, .1f, .8f, .5f, 0, 0, 2) } },
  // UI
  [SND_UI_OPEN] = { 0, 0.3f, 1, 2, { L(W_SINE, 0, .07f, 660, 660, .6f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .05f, .1f, 990, 990, .6f, .002f, 1, 1, 0, 0, 4) } },
  [SND_UI_CLOSE] = { 0, 0.3f, 1, 2, { L(W_SINE, 0, .07f, 990, 990, .6f, .002f, 1, 1, 0, 0, 4), L(W_SINE, .05f, .1f, 660, 660, .6f, .002f, 1, 1, 0, 0, 4) } },
  [SND_UI_MOVE] = { 0, 0.2f, 2, 1, { L(W_SINE, 0, .03f, 1400, 1300, .6f, .001f, 1, 1, 0, 0, 5) } },
  [SND_UI_BUY] = { "confirmation_002", 0.7f, 1, 0, { L(0) } },
  [SND_UI_ERROR] = { "error_002", 0.6f, 1, 0, { L(0) } },
  [SND_UI_SELECT] = { "select_001", 0.6f, 1, 0, { L(0) } },
  [SND_SPAWN] = { 0, 0.25f, 3, 2, { L(W_SINE, 0, .08f, 520, 780, .6f, .003f, 1, 1, 0, 0, 4), L(W_NOISE, 0, .04f, 0, 0, .3f, .002f, .4f, .2f, 0, 0, 5) } },
};

typedef struct { int16_t *pcm; int frames; } Clip; // mono
static Clip sClip[SND_COUNT];
static uint32_t sRng = 0x1234567u;
static float nrand(void) {
  sRng ^= sRng << 13; sRng ^= sRng >> 17; sRng ^= sRng << 5;
  return (int32_t)sRng * (1.0f / 2147483648.0f);
}

static void synth(int id) {
  const SoundDef *d = &DEFS[id];
  float len = 0;
  for (int i = 0; i < d->nl; i++) if (d->l[i].t0 + d->l[i].dur > len) len = d->l[i].t0 + d->l[i].dur;
  int n = (int)(len * AUDIO_RATE) + 1;
  float *acc = calloc((size_t)n, sizeof(float));
  if (!acc) return;
  for (int i = 0; i < d->nl; i++) {
    const Layer *l = &d->l[i];
    int s0 = (int)(l->t0 * AUDIO_RATE), m = (int)(l->dur * AUDIO_RATE);
    double ph = 0, z = 0, z2 = 0;
    float crack = 0;
    for (int k = 0; k < m && s0 + k < n; k++) {
      float t = (float)k / m, sec = (float)k / AUDIO_RATE;
      float f = l->f0 > 0 ? l->f0 * powf(l->f1 / l->f0, t) : 0;
      if (l->vib > 0) f *= 1 + l->vib * sinf(2 * (float)M_PI * l->vibHz * sec);
      ph += f / AUDIO_RATE;
      ph -= floor(ph);
      float v;
      switch (l->wave) {
      case W_SINE: v = sinf(2 * (float)M_PI * (float)ph); break;
      case W_SQUARE: v = ph < 0.5 ? 0.7f : -0.7f; break;
      case W_SAW: v = (float)(2 * ph - 1) * 0.8f; break;
      case W_TRI: v = (float)(ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph); break;
      case W_CRACKLE:
        if (nrand() > 0.995f) crack = 1;
        v = nrand() * crack;
        crack *= 0.995f;
        break;
      default: v = nrand(); break;
      }
      float lp = l->lp0 + (l->lp1 - l->lp0) * t;
      z += (v - z) * lp;
      z2 += (z - z2) * lp;
      float o = l->wave == W_HISS ? (float)(v - z) * 0.8f : (lp >= 1 ? v : (float)z2);
      float env = l->decay > 0 ? expf(-l->decay * t) : (t > 0.9f ? (1 - t) * 10 : 1);
      if (sec < l->atk) env *= sec / l->atk;
      if (m - k < 48) env *= (m - k) / 48.0f;
      acc[s0 + k] += o * env * l->vol;
    }
  }
  float peak = 0;
  for (int k = 0; k < n; k++) if (fabsf(acc[k]) > peak) peak = fabsf(acc[k]);
  float g = peak > 1 ? 1 / peak : 1;
  sClip[id].pcm = malloc((size_t)n * sizeof(int16_t));
  if (sClip[id].pcm)
    for (int k = 0; k < n; k++) sClip[id].pcm[k] = (int16_t)(acc[k] * g * 32000);
  sClip[id].frames = sClip[id].pcm ? n : 0;
  free(acc);
}

static void load_ogg(int id, const char *dir) {
  char p[600];
  snprintf(p, sizeof p, "%s/sfx/%s.ogg", dir, DEFS[id].ogg);
  int ch, rate;
  short *d;
  int n = stb_vorbis_decode_filename(p, &ch, &rate, &d);
  if (n <= 0) return;
  int outN = (int)((long long)n * AUDIO_RATE / rate);
  sClip[id].pcm = malloc((size_t)outN * sizeof(int16_t));
  if (sClip[id].pcm) {
    for (int i = 0; i < outN; i++) {
      int s = (int)((long long)i * rate / AUDIO_RATE);
      sClip[id].pcm[i] = ch > 1 ? (int16_t)((d[s * ch] + d[s * ch + 1]) / 2) : d[s];
    }
    sClip[id].frames = outN;
  }
  free(d);
}

typedef struct { int id; double pos, step; float gl, gr; } Voice;
#define MAX_VOICES 24
static Voice sV[MAX_VOICES];
static float sVol = 0.8f;

void audio_init(const char *dataDir, void (*lock)(void), void (*unlock)(void)) {
  sLock = lock; sUnlock = unlock;
  for (int i = 0; i < SND_COUNT; i++) {
    if (DEFS[i].ogg) load_ogg(i, dataDir);
    else synth(i);
  }
  for (int i = 0; i < MAX_VOICES; i++) sV[i].id = -1;
}

void audio_volume(int v) { lk(); sVol = (v < 0 ? 0 : v > 100 ? 100 : v) / 100.0f; ul(); }

void audio_play(int snd, float vol, float pan) {
  if (snd < 0 || snd >= SND_COUNT || !sClip[snd].frames || sVol <= 0) return;
  float pitch = DEFS[snd].ogg ? 1 : 1 + nrand() * 0.07f; // a little variety for repeated sounds
  lk();
  int playing = 0, slot = -1;
  for (int i = 0; i < MAX_VOICES; i++) {
    if (sV[i].id == snd) playing++;
    if (sV[i].id < 0 && slot < 0) slot = i;
  }
  int limit = DEFS[snd].limit > 0 ? DEFS[snd].limit : 2;
  if (playing < limit && slot >= 0) {
    Voice *v = &sV[slot];
    float g = vol * DEFS[snd].level;
    v->id = snd; v->pos = 0; v->step = pitch;
    v->gl = g * (pan > 0 ? 1 - pan : 1);
    v->gr = g * (pan < 0 ? 1 + pan : 1);
  }
  ul();
}

void audio_mix(int16_t *out, int frames) {
  static float buf[4096 * 2];
  if (frames > 4096) frames = 4096;
  memset(buf, 0, sizeof(float) * 2 * (size_t)frames);
  lk();
  float sv = sVol;
  for (int i = 0; i < MAX_VOICES; i++) {
    Voice *v = &sV[i];
    if (v->id < 0) continue;
    const Clip *c = &sClip[v->id];
    for (int k = 0; k < frames; k++) {
      int p = (int)v->pos;
      if (p >= c->frames) { v->id = -1; break; }
      float s = c->pcm[p] / 32768.0f * sv;
      buf[2 * k] += s * v->gl;
      buf[2 * k + 1] += s * v->gr;
      v->pos += v->step;
    }
  }
  ul();
  for (int i = 0; i < 2 * frames; i++) {
    float x = buf[i];
    x = x > 1 ? 1 : x < -1 ? -1 : x;
    out[i] = (int16_t)(x * 32767.0f);
  }
}
