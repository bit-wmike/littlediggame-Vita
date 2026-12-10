// Sound: every game sound is synthesized at start-up into a small PCM clip (no recorded samples
// with unclear licenses); three UI clicks are Kenney CC0 Ogg files. 48 kHz stereo mixer.
#pragma once
#include <stdint.h>

#define AUDIO_RATE 48000

enum {
  SND_DMG_DIRT, SND_DMG_GOLD, SND_DMG_TOMB, SND_DMG_DIAMOND, SND_DMG_MAGIC, SND_DMG_EGG, SND_DMG_SERPENT,
  SND_FIN_DIRT, SND_FIN_GOLD, SND_FIN_TOMB, SND_FIN_DIAMOND, SND_FIN_MAGIC, SND_FIN_EGG, SND_FIN_SERPENT,
  SND_DEATH_REGULAR, SND_DEATH_ASCEND, SND_DEATH_DESCEND, SND_DEATH_EXPLODE, SND_DEATH_EGG, SND_DEATH_SERPENT,
  SND_HISS, SND_FOREMAN_DEATH, SND_SKY_CHANGE, SND_SERPENT_REVEAL, SND_RADIO, SND_SERPENT_DEATH,
  SND_WALK_DIRT, SND_WALK_GOOP, SND_WALK_SNOW, SND_WALK_SERPENT, SND_NEXT_PLANET,
  SND_SHIELD_ON, SND_SHIELD_OFF, SND_SHIELD_BLOCK, SND_SERPENT_ATTACK,
  SND_UI_OPEN, SND_UI_CLOSE, SND_UI_MOVE, SND_UI_BUY, SND_UI_ERROR, SND_UI_SELECT, SND_SPAWN,
  SND_COUNT
};

void audio_init(const char *dataDir, void (*lock)(void), void (*unlock)(void));
void audio_mix(int16_t *out, int frames);          // audio thread: interleaved stereo
void audio_play(int snd, float vol, float pan);    // vol 0..1 (multiplied with the sound's own level)
void audio_volume(int sfx);                        // 0..100
