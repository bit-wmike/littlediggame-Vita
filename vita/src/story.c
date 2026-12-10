// Little Dig Game – story and dialog queue (German texts, after story.js / dialogs.js of the original).
#include "game.h"
#include <math.h>
#include <string.h>

#define SFX(g, id) do { if ((g)->sfx) (g)->sfx((id), 0); } while (0)

static const char *DISGUISE = "Gil Deschane"; // anagram of "Die Schlange" (original: "Shep Trente" / "The Serpent")
static const char *TRUE_NAME = "Die Schlange";
const char *serpent_disguise_name(void) { return DISGUISE; }
const char *serpent_true_name(void) { return TRUE_NAME; }

// dialog callbacks
enum {
  A_NONE, A_HISS, A_RADIO, A_FP1_AFTER, A_FOREMAN_DEATH_1, A_FOREMAN_DEATH_2, A_MAGIC_DISC, A_MAGIC_ANALYZED,
  A_EGG1_AFTER, A_EGG_REVEAL, A_ON_SERPENT_SHOW, A_ON_SERPENT_AFTER, A_GAMEOVER, A_THANKS_DONE,
};
// story timer actions (TM_STORY), 1000+ come from game.c
enum {
  S_INTRO = 1000, S_SWISS = 1001, S_SPIKY = 1002, S_EGG = 1003, S_SERPENT = 1004,
  S_FP1_FOREMAN = 2000, S_FOREMAN_DEATH_HISS, S_FOREMAN_NEW, S_MAGIC_ANALYZE, S_EGG1_SERPENT, S_LEADER_SERPENT,
};

static const char *speaker_name(const Game *g, int sp) {
  switch (sp) {
  case SP_FOREMAN: return "Vorarbeiter";
  case SP_FOREMAN_BEREAVED: return "Vorarbeiter (leicht trauernd)";
  case SP_RESEARCHER:
    return g->story.researcherLevel == 2 ? "Hierophantischer Apostel" : g->story.researcherLevel == 1 ? "Erleuchteter Sucher" : "Forscher";
  case SP_SERPENT: return TRUE_NAME;
  case SP_SERPENT_DISGUISE: return g->story.serpentPartial ? "Gil Deschane?" : DISGUISE;
  case SP_COMPANY: return "Die Firma (Funk)";
  case SP_LEADER: return "Der Allmächtige Anführer";
  case SP_DEV: return "Alec (Entwickler)";
  }
  return "";
}

static int researcher_av(const Game *g) {
  return g->story.researcherLevel == 2 ? AV_RESEARCHER_RELIGIOUS : g->story.researcherLevel == 1 ? AV_RESEARCHER_SEMI : AV_RESEARCHER;
}
static int foreman_av(const Game *g) { return g->story.foremanAvatar ? AV_FOREMAN_DIAMONDS : AV_FOREMAN; }
static int serpent_av(const Game *g) { return g->story.serpentPartial ? AV_SERPENT_PARTIAL : AV_SERPENT_DISGUISE; }
static int leader_av(const Game *g) { return g->censor ? AV_LEADER_CENSORED : AV_LEADER; }

static double calc_duration(const char *t) {
  int words = 0, breaks = 0, inw = 0;
  for (const char *p = t; *p; p++) {
    if (*p == '\n') breaks++;
    int sp = *p == ' ' || *p == '\n';
    if (!sp && !inw) words++;
    inw = !sp;
  }
  double d = ceil(words / 3.0 + breaks);
  return d < 5 ? 5 : d;
}

void dlg_show(Game *g, int speaker, const char *text, int avatar, double durationS, int onShow, int onDismiss) {
  if (g->ndialogs >= MAX_DIALOGS) return;
  Dialog *d = &g->dialogs[g->ndialogs++];
  memset(d, 0, sizeof *d);
  snprintf(d->title, sizeof d->title, "%s", speaker_name(g, speaker));
  snprintf(d->text, sizeof d->text, "%s", text);
  d->avatar = avatar;
  if (durationS <= 0) durationS = calc_duration(text);
  double mod = g->dialogMod > 0 ? g->dialogMod : 1;
  d->durationTicks = (int)(durationS * mod * TICKS_PER_S + 0.5);
  if (d->durationTicks < 1) d->durationTicks = 1;
  d->onShow = onShow;
  d->onDismiss = onDismiss;
  if (g->log) {
    char shortText[72];
    int k = 0;
    for (const char *p = text; *p && k < 64; p++) shortText[k++] = *p == '\n' ? ' ' : *p;
    shortText[k] = 0;
    g->log("[dialog] %s: %s%s", d->title, shortText, strlen(text) > 64 ? "..." : "");
  }
}

static void run_action(Game *g, int a, Dialog *d) {
  switch (a) {
  case A_HISS: SFX(g, SFX_HISS); break;
  case A_RADIO: SFX(g, SFX_RADIO); break;
  case A_FP1_AFTER: game_timer_add(g, MS(500), TM_STORY, S_FP1_FOREMAN, 0); break;
  case A_FOREMAN_DEATH_1: game_timer_add(g, MS(500), TM_STORY, S_FOREMAN_DEATH_HISS, 0); break;
  case A_FOREMAN_DEATH_2:
    SFX(g, SFX_FOREMAN_DEATH);
    game_timer_add(g, MS(500), TM_STORY, S_FOREMAN_NEW, 0);
    break;
  case A_MAGIC_DISC: game_timer_add(g, MS(5000), TM_STORY, S_MAGIC_ANALYZE, 0); break;
  case A_MAGIC_ANALYZED:
    g->story.magicDiscoveryInProgress = 0;
    g->story.magicDiscoveryInterrupted = 0;
    g->story.magicDiscovered = 1;
    game_purchase_gate(g, U_PG2);
    break;
  case A_EGG1_AFTER: game_timer_add(g, MS(500), TM_STORY, S_EGG1_SERPENT, 0); break;
  case A_EGG_REVEAL: game_egg_sky(g); break;
  case A_ON_SERPENT_SHOW: if (d) d->anagram = 1; break;
  case A_ON_SERPENT_AFTER: game_timer_add(g, MS(500), TM_STORY, S_LEADER_SERPENT, 0); break;
  case A_GAMEOVER: game_show_end_art(g); break;
  case A_THANKS_DONE: g->endedRequest = 1; break;
  }
}

const Dialog *dlg_current(const Game *g) { return g->ndialogs > 0 && g->dialogs[0].shown ? &g->dialogs[0] : NULL; }

// shownTick counts the ticks the dialog has been visible (paused time excluded)
int dlg_dismissable(const Game *g) {
  const Dialog *d = dlg_current(g);
  return d && d->shownTick >= MS(750);
}

void dlg_dismiss(Game *g) {
  if (g->ndialogs <= 0) return;
  Dialog d = g->dialogs[0];
  memmove(&g->dialogs[0], &g->dialogs[1], (size_t)(g->ndialogs - 1) * sizeof(Dialog));
  g->ndialogs--;
  run_action(g, d.onDismiss, NULL);
}

void dlg_tick(Game *g) {
  if (g->ndialogs <= 0 || g->dialogsPaused) return;
  Dialog *d = &g->dialogs[0];
  if (!d->shown) {
    d->shown = 1;
    d->shownTick = 0;
    run_action(g, d->onShow, d);
    return;
  }
  d->shownTick++;
  if (d->shownTick >= MS(750) + d->durationTicks) dlg_dismiss(g);
}

/* ------------------------------------------------------------------ story */

void story_intro(Game *g) {
  if (g->story.introShown) return;
  g->story.introShown = 1;
  dlg_show(g, SP_FOREMAN,
           "Du kennst das Spiel: Rohstoffe abbauen, nichts zurücklassen, dann weiter zum nächsten.\n\n"
           "Pass nur auf das Budget auf. Je mehr Arbeiter aktiv sind, desto teurer wird jeder weitere. "
           "Teil es dir ein.\n\nLegen wir los, Chef.",
           foreman_av(g), -1, A_NONE, A_NONE);
}

void story_son_dead(Game *g) {
  StoryFlags *s = &g->story;
  if (s->foremanDead || s->sonDead) return;
  s->maybeSonDeadCount++;
  if (s->maybeSonDeadCount <= 3) return;
  if (g->ndialogs > 0) return;
  if (frand() > 0.5) return;
  s->sonDead = 1;
  dlg_show(g, SP_FOREMAN_BEREAVED, "Das war mein Sohn.\n\nEr hat der Firma gut gedient.", foreman_av(g), -1, A_NONE, A_NONE);
}

void story_research(Game *g) {
  if (g->story.researchIntroduced) return;
  g->story.researchIntroduced = 1;
  dlg_show(g, SP_RESEARCHER,
           "Das mobile Forschungslabor war sehr produktiv. Bitte besuch uns bald, damit wir dir zeigen "
           "können, woran wir arbeiten. (△ Forschung)",
           researcher_av(g), -1, A_NONE, A_NONE);
}

void story_first_planet(Game *g, double h) {
  StoryFlags *s = &g->story;
  if (!s->firstPlanet1 && h <= 0.68) {
    s->firstPlanet1 = 1;
    dlg_show(g, SP_SERPENT, "Ssssssssssssssssssssssss.", AV_SERPENT, 0.25, A_HISS, A_FP1_AFTER);
  }
  if (!s->firstPlanet2 && h <= 0.5) {
    s->firstPlanet2 = 1;
    dlg_show(g, SP_FOREMAN,
             "Die schlechte Nachricht: 100 % Sterblichkeit am Arbeitsplatz. Die gute: Das Projekt ist zur "
             "Hälfte fertig und die Stimmung ist bestens.",
             foreman_av(g), -1, A_NONE, A_NONE);
  }
}

void story_first_diamond(Game *g) {
  StoryFlags *s = &g->story;
  if (s->foremanDead || s->firstDiamond) return;
  s->firstDiamond = 1;
  s->foremanAvatar = 1;
  dlg_show(g, SP_FOREMAN,
           "Die Eierköpfe im Labor lagen mit den Diamanten goldrichtig. Schon mal einen in der Hand gehabt? "
           "Da fühlt man sich ganz schön mächtig.",
           foreman_av(g), -1, A_NONE, A_NONE);
}

void story_swiss(Game *g) {
  dlg_show(g, SP_FOREMAN,
           "Sieht aus, als wären wir nicht die erste Truppe auf diesem Planeten. Wir haben bestimmt mehr "
           "Glück. Lass einfach die Atemmaske auf.",
           foreman_av(g), -1, A_NONE, A_NONE);
}

void story_swiss1(Game *g, double h) {
  if (g->story.swissPlanet1 || h > 0.75) return;
  g->story.swissPlanet1 = 1;
  dlg_show(g, SP_COMPANY,
           "Die Firma lobt dich für die zügige Wertschöpfung bei deinen ersten Aufträgen.\n\nBetrachte dich als gelobt.",
           AV_COMPANY, -1, A_RADIO, A_NONE);
}

void story_spiky(Game *g) {
  if (g->story.foremanDead) return;
  dlg_show(g, SP_FOREMAN,
           "Mal eine nette Abwechslung. Die Luft ist kalt, aber sauber. Pass nur bei den Gletscherspalten auf.",
           foreman_av(g), -1, A_NONE, A_NONE);
}

void story_foreman_death(Game *g, double h) {
  if (g->story.foremanDead || h > 0.3) return;
  g->story.foremanDead = 1;
  dlg_show(g, SP_FOREMAN,
           "Unter uns und der Firma: Ich finde, wir sind ein tolles Team. Da kommen große Dinge auf uns zu. "
           "Gaaaanz große Dinge.",
           foreman_av(g), -1, A_NONE, A_FOREMAN_DEATH_1);
}

void story_magic_revealed(Game *g) {
  if (g->story.magicRevealed) return;
  g->story.magicRevealed = 1;
  int fd = g->story.foremanDead;
  dlg_show(g, fd ? SP_SERPENT_DISGUISE : SP_FOREMAN,
           "Was ist das für ein Ding? Schick ein paar Arbeiter hin, die es ausgraben. Die Forscher wollen "
           "sich das sicher genauer ansehen.",
           fd ? serpent_av(g) : foreman_av(g), -1, A_NONE, A_NONE);
}

void story_magic_discovered(Game *g) {
  StoryFlags *s = &g->story;
  if (s->magicDiscovered || s->magicDiscoveryInProgress) return;
  s->magicDiscoveryInProgress = 1;
  s->magicDiscoveryInterrupted = 1;
  dlg_show(g, SP_RESEARCHER,
           "Das scheint ein himmlisches Artefakt zu sein, mit womöglich gewaltigen Folgen für unser "
           "Verständnis des Kosmos. Wir brauchen etwas Zeit, um es zu untersuchen.",
           researcher_av(g), -1, A_NONE, A_MAGIC_DISC);
}

void story_magic_analyzed(Game *g) {
  StoryFlags *s = &g->story;
  if (s->magicDiscoveryInProgress) return;
  s->magicDiscoveryInProgress = 1;
  dlg_show(g, SP_RESEARCHER,
           "Unsere Analyse des Artefakts ist abgeschlossen. Ich muss dich dringend bitten, ins Labor zu "
           "kommen, damit wir zeigen können, wie sehr es unsere Möglichkeiten erweitert hat.\n\nAch, und bring Geld mit.",
           researcher_av(g), -1, A_NONE, A_MAGIC_ANALYZED);
}

void story_religion(Game *g) {
  if (g->story.religionUnlocked) return;
  g->story.religionUnlocked = 1;
  g->story.researcherLevel = 1;
  dlg_show(g, SP_RESEARCHER,
           "Wir im Labor schätzen uns glücklich, deine Mittel zu einem so schicksalhaften Zeitpunkt zu erhalten.",
           researcher_av(g), -1, A_NONE, A_NONE);
}

void story_egg_planet(Game *g) {
  dlg_show(g, SP_SERPENT_DISGUISE,
           "Diesen Planeten habe ich persönlich für uns ausfindig gemacht. Welch ein Glück. Ein vollkommen "
           "gastfreundlicher Ort, an dem wir Menschen arbeiten und uns sonnen können.",
           serpent_av(g), -1, A_NONE, A_NONE);
}

void story_egg_planet_health(Game *g, double h) {
  StoryFlags *s = &g->story;
  if (!s->eggPlanet1 && h <= 0.8) {
    s->eggPlanet1 = 1;
    dlg_show(g, SP_COMPANY,
             "Dies ist ein Verbotener Planet. Bitte packt Werkzeug und Wertsachen ein und geht zum nächsten "
             "Auftrag. Keine Panik.\n\nDies ist ein Verbotener Planet. Bitte packt Werkzeug und Wertsachen "
             "ein und geht zum nächsten Auftrag. Keine Panik.",
             AV_COMPANY, -1, A_RADIO, A_EGG1_AFTER);
  }
  if (!s->eggPlanet2 && h <= 0.6) {
    s->eggPlanet2 = 1;
    dlg_show(g, SP_SERPENT_DISGUISE,
             "Achte nicht auf die unglaubliche Macht, die aus dem Inneren dieses Planeten strömt. Lass dich nicht "
             "von der wichtigen Arbeit ablenken: Menschenwährung für deine... unsere... geliebte Firma fördern.",
             serpent_av(g), -1, A_NONE, A_NONE);
  }
  if (!s->eggPlanet3 && h <= 0.45) {
    s->eggPlanet3 = 1;
    dlg_show(g, SP_COMPANY, "Deine Befehlsverweigerung wurde weitergemeldet. Die Grabungen sind einzustellen.", AV_COMPANY, -1,
             A_RADIO, A_NONE);
  }
  if (!s->eggPlanet4 && h <= 0.25) {
    s->serpentPartial = 1;
    s->eggPlanet4 = 1;
    dlg_show(g, SP_SERPENT_DISGUISE, "Die große Umschlingung isssst nah.", serpent_av(g), -1, A_NONE, A_NONE);
    char buf[300];
    snprintf(buf, sizeof buf,
             "Wir haben das Artefakt befragt und sorgen uns zunehmend, dass Vorarbeiter %s gegen den Willen "
             "der Firma handelt.",
             DISGUISE);
    dlg_show(g, SP_RESEARCHER, buf, researcher_av(g), -1, A_NONE, A_NONE);
  }
  if (!s->eggPlanet5 && h <= 0.05) {
    s->eggPlanet5 = 1;
    dlg_show(g, SP_LEADER, "Stellt alle Grabungen sofort ein.", leader_av(g), -1, A_NONE, A_NONE);
    dlg_show(g, SP_LEADER, "Wir alle werden für eure Taten leiden.", leader_av(g), -1, A_NONE, A_NONE);
  }
}

void story_egg_reveal(Game *g, double r) {
  StoryFlags *s = &g->story;
  if (!s->eggReveal1 && r >= 0.3 && s->eggPlanet2) {
    s->eggReveal1 = 1;
    dlg_show(g, SP_SERPENT_DISGUISE, "JA. Die Truppe bebt vor Durssst nach Erde. Grabt! Grabt schneller! Mehr!", AV_SERPENT_PARTIAL,
             -1, A_EGG_REVEAL, A_NONE);
  }
  if (!s->eggReveal2 && s->eggReveal1 && r >= 0.6) {
    s->eggReveal2 = 1;
    dlg_show(g, SP_SERPENT_DISGUISE, "Jetzt sssiehst du es, nicht wahr? Deine Bestimmung. Macht weiter, hemmungslos.",
             AV_SERPENT_PARTIAL, -1, A_NONE, A_NONE);
  }
}

void story_serpent_unlocked(Game *g) {
  if (g->story.serpentUnlocked) return;
  g->story.serpentUnlocked = 1;
  g->story.researcherLevel = 2;
  dlg_show(g, SP_RESEARCHER,
           "Der Pfad, den du beschreitest, ist keiner des Lichts. Als deine treuen Diener im Labor setzen wir "
           "unsere Arbeit fort, wie du es wünschst, aber ich flehe dich an: Verfolge diese Schlangen-Sache nicht weiter.",
           researcher_av(g), -1, A_NONE, A_NONE);
  dlg_show(g, SP_SERPENT_DISGUISE,
           "„Der Pfad, den du beschreitest, ist...“ – erbärmlich. Wissen ist Macht, und die Wahrheit wird uns "
           "alle befreien. Ssss.",
           serpent_av(g), -1, A_NONE, A_NONE);
}

void story_on_serpent(Game *g) {
  dlg_show(g, SP_SERPENT,
           "Mein Körper! Mein Körper gehört wieder mir! Du hast meine Wiederinbesitznahme gesichert.\n\nIch muss verschlingen.",
           AV_SERPENT, -1, A_ON_SERPENT_SHOW, A_ON_SERPENT_AFTER);
}

void story_serpent_health(Game *g, double h) {
  StoryFlags *s = &g->story;
  if (!s->serpent1 && h <= 0.75) {
    s->serpent1 = 1;
    dlg_show(g, SP_SERPENT, "Meine Zunge wird das Fleisch von euren Knochen lösen! Ihr werdet eure Taten bereuen.", AV_SERPENT, -1,
             A_NONE, A_NONE);
    dlg_show(g, SP_RESEARCHER, "Ich wollte dir nur viel Glück wünschen. Wir zählen alle auf dich.", researcher_av(g), -1, A_NONE,
             A_NONE);
  }
  if (!s->serpent2 && h <= 0.4) {
    s->serpent2 = 1;
    dlg_show(g, SP_SERPENT,
             "Wenn du jetzt aufhörst, verschlinge ich dich und deine Truppe zuletzt. Euer Anführer wird meinen "
             "Hunger für Tage stillen, ja Wochen. Diese Zeit könnte dir gehören.",
             AV_SERPENT, -1, A_NONE, A_NONE);
  }
  if (!s->serpent3 && h <= 0.15) {
    s->serpent3 = 1;
    dlg_show(g, SP_LEADER, "Du hast es fast geschafft. Führe die letzten Schläge! Lass jetzt nicht nach!", leader_av(g), -1, A_NONE,
             A_NONE);
  }
}

void story_game_over(Game *g, int won) {
  g->artWon = won;
  if (won) {
    dlg_show(g, SP_SERPENT, "Ssssssssss... es isssst... alles... sss... vorbei...\n\n...sss.", AV_SERPENT_DEATH, -1, A_NONE, A_NONE);
    dlg_show(g, SP_LEADER,
             "Wir haben gesiegt! Ich habe Die Schlange besiegt!\n\nDie Aktionäre werden begeistert sein. Doppelte "
             "Rationen für die Truppe für die NÄCHSTEN! VIER! TAGE!",
             leader_av(g), -1, A_NONE, A_GAMEOVER);
  } else {
    dlg_show(g, SP_SERPENT,
             "Das Ritual ist vollendet! Mein Körper hat seine volle Kraft zurück.\n\nDas ist der Anfang vom Ende "
             "für dich und deine Firma, Anführer.",
             AV_SERPENT, -1, A_NONE, A_NONE);
    dlg_show(g, SP_LEADER, "Aaaaauuuugh!", g->censor ? AV_LEADER_CENSORED_DEATH : AV_LEADER_DEATH, 8, A_NONE, A_GAMEOVER);
  }
}

void story_thanks(Game *g) {
  int t = (int)g->stats.runtimeS, h = t / 3600, m = (t / 60) % 60, s = t % 60;
  long karma = (long)floor(g->u.karma + 0.5);
  char buf[600];
  snprintf(buf, sizeof buf,
           "Du hast %d:%02d:%02d gespielt. In dieser Zeit hast du...\n\n"
           "\x01 %d-mal geklickt oder getippt\n"
           "\x02 den Abbau von %d Blöcken beaufsichtigt\n"
           "\x03 das Leben von %d treuen Arbeitern verbraucht\n"
           "\x04 mit %s%ld Karma abgeschlossen",
           h, m, s, g->stats.clickCount, g->stats.digCount, g->stats.deathCount, karma > 0 ? "+" : "", karma);
  dlg_show(g, SP_DEV, buf, AV_DEV, 30, A_NONE, A_NONE);
  dlg_show(g, SP_DEV, "Danke fürs Spielen!", AV_DEV, 8, A_NONE, A_THANKS_DONE);
}

void story_timer(Game *g, int a) {
  switch (a) {
  case S_INTRO: story_intro(g); break;
  case S_SWISS: story_swiss(g); game_purchase_gate(g, U_PG1); break;
  case S_SPIKY: story_spiky(g); break;
  case S_EGG: story_egg_planet(g); game_purchase_gate(g, U_PG2); break;
  case S_SERPENT: story_on_serpent(g); break;
  case S_FP1_FOREMAN:
    dlg_show(g, SP_FOREMAN, "Hast du das gehört? Ich dachte, hier wäre sonst niemand.", foreman_av(g), -1, A_NONE, A_NONE);
    break;
  case S_FOREMAN_DEATH_HISS: dlg_show(g, SP_SERPENT, "Ssssssssssssssssssssssss.", AV_SERPENT, 0.25, A_HISS, A_FOREMAN_DEATH_2); break;
  case S_FOREMAN_NEW:
    dlg_show(g, SP_SERPENT_DISGUISE,
             "Leider muss ich dir mitteilen, dass dein bisheriger Vorarbeiter in ein Loch gefallen und umgekommen ist.\n\n"
             "Ein gefährlicher Beruf. Ich bin dein neuer Vorarbeiter. Sehr erfreut.",
             serpent_av(g), -1, A_NONE, A_NONE);
    break;
  case S_MAGIC_ANALYZE:
    g->story.magicDiscoveryInProgress = 0;
    story_magic_analyzed(g);
    break;
  case S_EGG1_SERPENT:
    dlg_show(g, SP_SERPENT_DISGUISE,
             "Die Firma muss sich irren. Keine Sorge – ich habe in deinem Namen eine Neubewertung beantragt, "
             "sie wird sicher bald genehmigt.",
             serpent_av(g), -1, A_NONE, A_NONE);
    break;
  case S_LEADER_SERPENT:
    dlg_show(g, SP_LEADER,
             "Wenn Die Schlange ihr Ritual der Wiederinbesitznahme vollendet, kann sie nichts mehr aufhalten.\n\n"
             "Werft ihr die volle Wucht eurer Truppe gegen die Schuppen!",
             leader_av(g), -1, A_NONE, A_NONE);
    break;
  }
}
