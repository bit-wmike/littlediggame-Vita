// App layer shared by the Vita and host front ends: input, game flow, menus, drawing, sound cues.
#pragma once
#include <stdint.h>

enum {
  B_UP = 1 << 0, B_DOWN = 1 << 1, B_LEFT = 1 << 2, B_RIGHT = 1 << 3,
  B_CROSS = 1 << 4, B_CIRCLE = 1 << 5, B_TRIANGLE = 1 << 6, B_SQUARE = 1 << 7,
  B_L = 1 << 8, B_R = 1 << 9, B_START = 1 << 10, B_SELECT = 1 << 11,
};

typedef struct {
  uint32_t held;    // buttons down (d-pad; the left stick is passed separately)
  float lx, ly;     // left stick -1..1 (dead zone applied)
  int touch;        // finger on the front screen
  float tx, ty;     // touch position in screen pixels (960x544)
} Input;

typedef struct {
  const char *dataDir;   // fonts/, sfx/, atlas.raw
  const char *saveDir;   // save.bin, settings.ini
  void (*log)(const char *line);
} AppConfig;

typedef struct { float fps, cpu; int battery, charging; } AppStats;

int app_init(const AppConfig *cfg);
void app_stats(const AppStats *s);
int app_target_fps(void);                     // 30 or 60 (menu setting)
void app_frame(const Input *in, double dt); // logic and draw list for one frame
void app_save(void);                         // write the save now (also done regularly)
const char *app_version(void);
