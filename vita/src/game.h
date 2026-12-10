// Little Dig Game – game logic (C port of the original JS by Alexander Douglas, MIT).
// One logic tick = one frame of the original (60 per second). No rendering in here: the app reads
// the state and draws it; the bot (tools/bot.c) runs the same code headless.
#pragma once
#include <stdint.h>
#include <stdio.h>

#define TICKS_PER_S 60
#define MS(ms) ((int)((ms) * TICKS_PER_S / 1000.0 + 0.5))

enum { PT_DIRT, PT_TOMB, PT_GOLD, PT_DIAMOND, PT_MAGIC, PT_EGG, PT_SERPENT, PT_COUNT };
enum { DV_DIRT, DV_GOOP, DV_ICE };
enum { BK_CIRCLE, BK_SWISS, BK_SPIKY, BK_EGG, BK_SERPENT, BK_COUNT };
enum { GS_RUNNING, GS_ENDING, GS_LOST, GS_WON };

typedef struct { uint8_t r, g, b, a; } Col;

typedef struct {
  int16_t x, y;
  uint8_t type, surface, alive, bloodied, white, pad;
  float health, init, hmod, darkness;
  Col color, scolor, blood;
} Pixel;

#define MAX_PIXELS 30000
#define GRID_W 192
#define GRID_H 112
#define MAX_SEG 24
#define MAX_SEG_PIX 640
#define HIST_MAX 64

typedef struct { int16_t rx, ry; int8_t dx, dy; } SegHist;
typedef struct {
  int size, hasFore;
  double px, py;   // position (centre)
  int rx, ry;      // render position
  int dx, dy;      // direction
  int changes;     // render position changes since last turn
  int killFrames;
  int loose;
  int nhist, histSize;
  SegHist hist[HIST_MAX];
  int npix;
  int pix[MAX_SEG_PIX];
} Segment;

typedef struct {
  int kind, w, h;
  int cx, cy;                 // centre (w/2, h/2), integer for all bodies used
  double radius, oneOverR, oneOverR2;
  int npx, live, initialCount;
  int nsurf;
  int dirt;                   // dirt variant
  float hmod;
  double eggReveal;
  int magic;                  // index of the magic pixel or -1
  int magicIdx, magicNext, magicFrames, magicPrevDirt;
  Col magicCol;
  int darkPending, lastDarkTick;
  int dirty;                  // texture needs a refresh
  // serpent
  int nseg, loose, nextKillAllTick, looseDone;
} Body;

typedef struct {
  int uid;
  int px, py;                 // position in pixel body space
  int ox, oy;                 // orientation (head direction)
  Col head;
  int prev[4][2], nprev, prevDir;
  int standOn, dug;           // pixel indices or -1
  int digging, diggingFrames, framesSinceMove;
  int shielded, alive, active, hasAsc;
  double ax, ay, ascPct;
  int digsRemaining, saintly, explosive, deathByEgg, framesSinceDeath, deathBySerpent, blocking, immaculate;
} Guy;

#define MAX_GUYS 200
#define GUY_ARR 420

typedef struct {
  float x, y, ox, oy;
  Col c;
  float a;
  int fadeDelay, fadeSpeed, renderCount, active;
} Particle;
#define MAX_PARTICLES 3000

enum {
  TM_NONE, TM_DIALOG, TM_PURCHASE, TM_KILL_GUY, TM_SEG_KILL, TM_FIRE, TM_EXPLODE_WAVE, TM_STORY,
};
typedef struct { int at, type, a, b; float x, y; Col c; } Timer;
#define MAX_TIMERS 512

// hourglass (final level)
#define HG_W 27
#define HG_H 70
typedef struct { float x, y, px, py; int rx, ry, prx, pry, slipped, unmoved, active; Col c; } Sand;
typedef struct {
  int init;
  double elapsed, duration, secondsPerSand;
  int topBottom;
  int glassX[HG_H];       // -1 = none
  Col staticSand[HG_H][HG_W];
  uint8_t hasStatic[HG_H][HG_W];
  int staticRows;         // remaining
  Sand phys[512]; int nphys;
  Sand queue[64]; int nqueue;
  int sandMinX;
  int timesUp;
  int dirty;
} Hourglass;

// upgrades
enum {
  U_PG1, U_PG2, U_PG3, U_PG4,
  U_BETTER_DIRT, U_UNLOCK_GOLD, U_MORE_ASPIS_1, U_MORE_ASPIS_2, U_MORE_ASPIS_2PT5, U_MORE_ASPIS_4,
  U_GRAVE_1, U_GRAVE_2, U_UNLOCK_DIAMONDS, U_DIAMOND_DEALS, U_BLOOD_DIAMONDS, U_MORE_ASPIS_DIRT,
  U_MORE_ASPIS_GOLD, U_GRAVE_3, U_GOLD_SEEKER, U_DIG_SPEED_1, U_DIG_SPEED_2, U_DIG_SPEED_3, U_DIG_SPEED_4,
  U_DIG_COUNT_1, U_DIG_COUNT_2, U_DIG_COUNT_3, U_POP_1, U_POP_2, U_POP_3, U_POP_4, U_WORKER_EV,
  U_DEATH_MONEY, U_EXTRA_1, U_EXTRA_2, U_FREE_WORKERS, U_RELIGION, U_AFTERLIFE, U_EXPLOSIVES_1,
  U_EXPLOSIVES_2, U_EXPLOSIVES_3, U_SPAWNING_1, U_SPAWNING_2, U_SPAWNING_3, U_TITHE_1, U_TITHE_2,
  U_TITHE_3, U_DIG_SPEED_5, U_SERPENT, U_EGG_HANDLING, U_DIG_SPEED_6, U_DIG_SPEED_7, U_SHIELDS,
  U_FINAL_PUSH, U_COUNT
};
typedef struct {
  const char *id, *title, *desc;
  const char *bullets[3];
  int cost;                   // <= 0: progress gate (unlocked automatically)
  int prereq[4];              // -1 terminated
  float col, row;             // position in the research tree
} UpgradeDef;
extern const UpgradeDef UPG[U_COUNT];

typedef struct {
  double karma;
  double digSpeed;
  int digCount;
  int aspisPer[PT_COUNT];
  int unlockGold, unlockDiamonds, bloodDiamonds;
  int freeWorkerCount;
  double populationPowerScale;
  int goldSeeker;
  double extraLittleGuyChance;
  int showWorkerEV;
  double aspisOnDeathAsEvRate;
  int religion, afterlife;
  double conceptionIntervalMs;
  double explosionChance;
  int explosionRadius;
  double saintlyPctImmaculate, saintlyPctMaculate;
  int eggHandling, shieldsUnlocked, serpent;
  uint8_t purchased[U_COUNT];
} Upgrades;

// dialogs (story.c)
enum {
  SP_FOREMAN, SP_FOREMAN_BEREAVED, SP_RESEARCHER, SP_SERPENT, SP_SERPENT_DISGUISE, SP_COMPANY, SP_LEADER, SP_DEV,
};
enum {
  AV_FOREMAN, AV_FOREMAN_DIAMONDS, AV_RESEARCHER, AV_RESEARCHER_SEMI, AV_RESEARCHER_RELIGIOUS, AV_SERPENT_DISGUISE,
  AV_SERPENT_PARTIAL, AV_SERPENT, AV_SERPENT_DEATH, AV_COMPANY, AV_LEADER, AV_LEADER_CENSORED, AV_LEADER_DEATH,
  AV_LEADER_CENSORED_DEATH, AV_DEV, AV_COUNT
};
typedef struct {
  char title[64];
  char text[640];
  int avatar;
  int durationTicks;
  int onShow, onDismiss;
  int shown, shownTick, anagram;
} Dialog;
#define MAX_DIALOGS 16

typedef struct {
  int introShown, maybeSonDeadCount, sonDead, researchIntroduced, firstPlanet1, firstPlanet2, firstDiamond,
      foremanDead, magicRevealed, magicDiscoveryInProgress, magicDiscoveryInterrupted, magicDiscovered, eggPlanet1,
      eggPlanet2, eggPlanet3, eggPlanet4, eggPlanet5, serpentUnlocked, eggReveal1, eggReveal2, serpent1, serpent2,
      serpent3, swissPlanet1, religionUnlocked;
  int serpentPartial;     // serpent name/avatar switched to the partial disguise
  int foremanAvatar, researcherLevel; // 0 plain, 1 semi-religious, 2 religious
} StoryFlags;

typedef struct {
  double runtimeS;
  int clickCount, digCount, deathCount;
} Stats;

// sound events the game raises (the app maps them to sounds)
enum {
  SFX_DIG_DMG, SFX_DIG_FINISH, // + pixel type in arg
  SFX_DEATH_REGULAR, SFX_DEATH_ASCEND, SFX_DEATH_DESCEND, SFX_DEATH_EXPLODE, SFX_DEATH_EGG, SFX_DEATH_SERPENT,
  SFX_HISS, SFX_FOREMAN_DEATH, SFX_SKY_CHANGE, SFX_SERPENT_REVEAL, SFX_RADIO, SFX_SERPENT_DEATH, SFX_WALK,
  SFX_NEXT_PLANET, SFX_SHIELD_ON, SFX_SHIELD_OFF, SFX_SHIELD_BLOCK, SFX_SERPENT_ATTACK, SFX_PURCHASE,
  SFX_COUNT
};

#define SAVE_MAGIC 0x4749444cu /* "LDIG" */
#define SAVE_VERSION 1

typedef struct Game {
  // ---- saved (POD) ----
  uint32_t magic, version, coreSize;
  int tick;
  int planet;                 // 0..4 (4 = serpent), 5 = none left
  int state;
  int64_t aspis;
  Upgrades u;
  StoryFlags story;
  Stats stats;
  Body body;
  int nguys, nextUid;
  Guy guys[GUY_ARR];
  int spawningAllowed;
  int knowsDeath, knowsEggDeath, knowsDirt;
  int bloodDiamondEffectShown;
  int64_t spawnCost, shieldCost, workerEv;
  int shieldActive, shieldEndTick;
  int lastConceptionTick;
  int blood;
  // sky
  Col skyTop, skyBot, prevTop, prevBot;
  int skyFrame, skyDur;
  // zoom animation (in game ticks so pause stops it)
  double zoomSrc, zoomDst, zoomT, zoomDur; int zoomActive;
  int zoomFromOne;
  // game over art
  int artInit, artWon; double artOpacity; int finalShown;
  Segment seg[MAX_SEG];
  Hourglass hg;
  int ntimers;
  Timer timers[MAX_TIMERS];
  int ndialogs;
  Dialog dialogs[MAX_DIALOGS];
  int dialogsPaused;
  // ---- not saved ----
  int npart;
  Particle part[MAX_PARTICLES];
  float partX0, partY0, partX1, partY1; // particle bounds (body space), set by the app
  int noParticles;
  double dialogMod;           // dialog duration modifier (settings)
  int censor;
  void (*sfx)(int id, int arg);
  void (*log)(const char *fmt, ...);
  int saveRequest;            // the app saves when set (rate limited)
  int planetChanged;          // the app recomputes the zoom when set
  int gameOverRequest;        // dialogs before the end art finished
  int endedRequest;           // thanks dialogs finished: back to the title
  int fullRedraw;
  // big arrays last
  Pixel px[MAX_PIXELS];
  int32_t grid[GRID_W * GRID_H];
  int surf[MAX_PIXELS];
} Game;

// size of the part written to the save (everything up to npart)
#define GAME_CORE_SIZE ((uint32_t)__builtin_offsetof(Game, npart))

void game_new(Game *g);
void game_tick(Game *g);                     // one logic frame (1/60 s)
int game_try_spawn_at(Game *g, double bx, double by); // player tap in body coords; 1 = spawned, 0 = no money, -1 = other
int game_buy(Game *g, int upgrade);          // 1 ok, 0 not enough aspis, -1 not possible
int upg_unlocked(const Game *g, int i);
int upg_purchasable_count(const Game *g);
void game_research_closed(Game *g);          // blood diamond effect
int game_activate_shield(Game *g);           // 1 ok, 0 money, -1 not possible
double game_calc_ev(const Game *g);
double body_health(const Game *g);
Col pixel_render_color(const Game *g, const Pixel *p, int *alpha);
int pixel_act_like_dirt(const Game *g, const Pixel *p);
Col dirt_color(int variant, int surface);
Col type_color(int type);
int game_save(Game *g, const char *path);
int game_load(Game *g, const char *path);   // 0 ok
void game_set_dialog_pause(Game *g, int paused);
double game_zoom_progress(const Game *g);   // 0..1 eased
int body_closest_surface(const Game *g, double x, double y);
int planet_kind(int planet);
const char *planet_name(int planet);
double frand(void);
void rng_seed(uint64_t s);
Col col_wiggle(Col c, int v);
Col col_lerp(Col a, Col b, double t);
int64_t rnd_i64(double x);

// story / dialogs (story.c)
void dlg_show(Game *g, int speaker, const char *text, int avatar, double durationS, int onShow, int onDismiss);
void dlg_tick(Game *g);
int dlg_dismissable(const Game *g);
void dlg_dismiss(Game *g);
const Dialog *dlg_current(const Game *g);
void story_timer(Game *g, int action);
void story_intro(Game *g);
void story_son_dead(Game *g);
void story_research(Game *g);
void story_first_planet(Game *g, double health);
void story_first_diamond(Game *g);
void story_swiss(Game *g);
void story_swiss1(Game *g, double health);
void story_spiky(Game *g);
void story_foreman_death(Game *g, double health);
void story_magic_revealed(Game *g);
void story_magic_discovered(Game *g);
void story_magic_analyzed(Game *g);
void story_religion(Game *g);
void story_egg_planet(Game *g);
void story_egg_planet_health(Game *g, double health);
void story_egg_reveal(Game *g, double reveal);
void story_serpent_unlocked(Game *g);
void story_on_serpent(Game *g);
void story_serpent_health(Game *g, double health);
void story_game_over(Game *g, int won);
void story_thanks(Game *g);
const char *serpent_disguise_name(void);
const char *serpent_true_name(void);
void game_timer_add(Game *g, int delayTicks, int type, int a, int b);
void game_purchase_gate(Game *g, int id);
void game_show_end_art(Game *g);
void game_egg_sky(Game *g);
