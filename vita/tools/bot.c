// Headless bot: plays Little Dig Game from start to end with the game logic only and reports times.
// Policy after the original testing/bot.js: spawn while 0.75*EV > cost (or free), buy the cheapest
// upgrade, dismiss dialogs when possible, use the shield on the final level when it attacks.
// usage: bot [seed] [actions_per_s] [save_dir]
#include "../src/game.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Game G;
static int verbose;
static void lg(const char *fmt, ...) {
  if (!verbose) return;
  va_list ap;
  va_start(ap, fmt);
  printf("  %7.1fs ", G.stats.runtimeS);
  vprintf(fmt, ap);
  printf("\n");
  va_end(ap);
}

int main(int argc, char **argv) {
  uint64_t seed = argc > 1 ? strtoull(argv[1], 0, 10) : 1;
  double aps = argc > 2 ? atof(argv[2]) : 2;
  const char *saveDir = argc > 3 ? argv[3] : NULL;
  verbose = getenv("BOT_VERBOSE") != NULL;
  rng_seed(seed);
  G.log = lg;
  G.dialogMod = 1;
  G.noParticles = 1;
  game_new(&G);
  int every = (int)(TICKS_PER_S / aps);
  if (every < 1) every = 1;
  int lastPlanet = -1;
  double planetStart = 0;
  long maxTicks = 60L * 60 * 60 * 3;
  for (long t = 0; t < maxTicks; t++) {
    game_tick(&G);
    if (G.planet != lastPlanet) {
      if (lastPlanet >= 0) printf("planet %d (%s) done after %.1f min (total %.1f min), aspis %lld\n", lastPlanet + 1,
                                  planet_name(lastPlanet), (G.stats.runtimeS - planetStart) / 60, G.stats.runtimeS / 60,
                                  (long long)G.aspis);
      lastPlanet = G.planet;
      planetStart = G.stats.runtimeS;
      if (saveDir && G.planet < 4) {
        char p[512];
        snprintf(p, sizeof p, "%s/planet%d.sav", saveDir, G.planet + 1);
        game_tick(&G);
        game_save(&G, p);
      }
    }
    static int halfSaved = -1;
    if (saveDir && G.planet < 4 && halfSaved != G.planet && body_health(&G) < 0.5) {
      char p[512];
      snprintf(p, sizeof p, "%s/planet%d_half.sav", saveDir, G.planet + 1);
      game_save(&G, p);
      halfSaved = G.planet;
    }
    if (G.endedRequest) break;
    if (t % every) continue;
    if (dlg_dismissable(&G)) dlg_dismiss(&G);
    if (G.state != GS_RUNNING) continue;
    // buy cheapest
    int best = -1;
    for (int i = 0; i < U_COUNT; i++)
      if (!G.u.purchased[i] && UPG[i].cost > 0 && upg_unlocked(&G, i) && (best < 0 || UPG[i].cost < UPG[best].cost)) best = i;
    if (best >= 0 && UPG[best].cost < G.aspis) {
      game_buy(&G, best);
      game_research_closed(&G);
    }
    // shield on the final level
    if (G.planet == 4 && G.u.shieldsUnlocked && !G.shieldActive) {
      int attack = 0;
      for (int i = 0; i < G.ntimers; i++) if (G.timers[i].type == TM_SEG_KILL) attack = 1;
      if (attack && G.shieldCost <= G.aspis) game_activate_shield(&G);
    }
    // spawn (BOT_IDLE_FINAL: do nothing on the final level, to test losing)
    if (G.planet == 4 && getenv("BOT_IDLE_FINAL")) continue;
    double ev = game_calc_ev(&G);
    for (int k = 0; k < 50; k++) {
      if (!G.spawningAllowed || G.planet > 4) break;
      if (!(G.spawnCost == 0 || (G.aspis >= G.spawnCost && 0.75 * ev > G.spawnCost))) break;
      int r = game_try_spawn_at(&G, frand() * G.body.w, frand() * G.body.h);
      if (r != 1) break;
    }
  }
  int bought = 0;
  for (int i = 0; i < U_COUNT; i++) bought += G.u.purchased[i];
  printf("result: %s, state %d, planet %d, %.1f min, upgrades %d/%d, clicks %d, digs %d, deaths %d, karma %.0f\n",
         G.state == GS_WON ? "WON" : G.state == GS_LOST ? "LOST" : "UNFINISHED", G.state, G.planet, G.stats.runtimeS / 60, bought,
         U_COUNT, G.stats.clickCount, G.stats.digCount, G.stats.deathCount, G.u.karma);
  return G.state == GS_WON ? 0 : 1;
}
