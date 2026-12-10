// PS Vita front end: vita2d (GPU triangles from the app's draw list), input, audio thread, log.
#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <vita2d.h>
#include <math.h>
#include "../../src/app.h"
#include "../../src/audio.h"
#include "../../src/draw.h"

int _newlib_heap_size_user = 96 * 1024 * 1024;

#define SAVE_DIR "ux0:data/LittleDig"
#define DATA_DIR "app0:"
#define AUDIO_RATE 48000
#define POOL_SIZE (16 * 1024 * 1024)
#define LOG_NAME SAVE_DIR "/littledig-log.txt"
#define LOG_PREV SAVE_DIR "/littledig-log_prev.txt"

static SceUID sAudioMutex;
static FILE *sLog;
static volatile int sQuit;
static double sStart;

static double now_s(void) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return tv.tv_sec + tv.tv_usec / 1e6;
}

static void log_line(const char *s) {
  if (!sLog) return;
  fprintf(sLog, "[%8.2f] %s\n", now_s() - sStart, s);
  fflush(sLog);
}
static void logf_(const char *fmt, ...) {
  char b[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  log_line(b);
}

static void au_lock(void) { sceKernelLockMutex(sAudioMutex, 1, NULL); }
static void au_unlock(void) { sceKernelUnlockMutex(sAudioMutex, 1); }

static int audio_thread(SceSize args, void *argp) {
  (void)args; (void)argp;
  const int grain = 1024;
  int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, grain, AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
  if (port < 0) { logf_("audio: open port failed %08x", port); return 0; }
  static int16_t buf[2][1024 * 2];
  int cur = 0;
  while (!sQuit) {
    audio_mix(buf[cur], grain);
    sceAudioOutOutput(port, buf[cur]);
    cur ^= 1;
  }
  sceAudioOutReleasePort(port);
  return 0;
}

static void read_input(Input *in) {
  SceCtrlData pad;
  memset(&pad, 0, sizeof pad);
  sceCtrlPeekBufferPositive(0, &pad, 1);
  uint32_t b = pad.buttons, h = 0;
  if (b & SCE_CTRL_UP) h |= B_UP;
  if (b & SCE_CTRL_DOWN) h |= B_DOWN;
  if (b & SCE_CTRL_LEFT) h |= B_LEFT;
  if (b & SCE_CTRL_RIGHT) h |= B_RIGHT;
  if (b & SCE_CTRL_CROSS) h |= B_CROSS;
  if (b & SCE_CTRL_CIRCLE) h |= B_CIRCLE;
  if (b & SCE_CTRL_SQUARE) h |= B_SQUARE;
  if (b & SCE_CTRL_TRIANGLE) h |= B_TRIANGLE;
  if (b & SCE_CTRL_LTRIGGER) h |= B_L;
  if (b & SCE_CTRL_RTRIGGER) h |= B_R;
  if (b & SCE_CTRL_START) h |= B_START;
  if (b & SCE_CTRL_SELECT) h |= B_SELECT;
  // left stick: analog cursor (dead zone 0.25)
  float lx = ((int)pad.lx - 128) / 127.0f, ly = ((int)pad.ly - 128) / 127.0f;
  float m = sqrtf(lx * lx + ly * ly);
  if (m < 0.25f) lx = ly = 0;
  else { float k = (m - 0.25f) / 0.75f / m; if (k * m > 1) k = 1 / m; lx *= k; ly *= k; }
  in->lx = lx;
  in->ly = ly;
  in->held = h;
  SceTouchData t;
  memset(&t, 0, sizeof t);
  sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1);
  in->touch = t.reportNum > 0;
  if (in->touch) {
    in->tx = t.report[0].x * 960.0f / 1920.0f;
    in->ty = t.report[0].y * 544.0f / 1088.0f;
  }
}

// copies the app's draw list into GPU pool memory and draws it in order
// vita2d draws with a shared linear index buffer of 16-bit indices: one call must stay well below
// 65536 vertices, or the GPU reads past that buffer (GPU crash in 0.1.1). Split big commands.
#define MAX_DRAW 30000 /* multiple of 3 */
static vita2d_texture *sDyn[MAX_DTEX];
static void upload_dyn(void) {
  for (int i = 0; i < MAX_DTEX; i++) {
    uint8_t *px = NULL;
    int w = 0, h = 0;
    if (!dtex_take_dirty(i)) continue;
    px = dtex_pixels(i);
    dtex_size(i, &w, &h);
    if (!px) continue;
    if (!sDyn[i]) {
      sDyn[i] = vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
      if (!sDyn[i]) continue;
      vita2d_texture_set_filters(sDyn[i], SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
    }
    uint8_t *dst = vita2d_texture_get_datap(sDyn[i]);
    unsigned stride = vita2d_texture_get_stride(sDyn[i]);
    for (int y = 0; y < h; y++) memcpy(dst + y * stride, px + (size_t)y * w * 4, (size_t)w * 4);
  }
}

static void present(vita2d_texture *font, vita2d_texture *spr) {
  upload_dyn();
  vita2d_disable_clipping();
  int n;
  const DCmd *cmds = dl_cmds(&n);
  const DVert *dv = dl_verts();
  const TVert *tv = dl_tverts();
  for (int i = 0; i < n; i++) {
    const DCmd *c = &cmds[i];
    if (c->kind == DC_CLIP) {
      if (c->color) {
        int x = c->first & 0xffff, y = c->first >> 16;
        vita2d_enable_clipping();
        vita2d_set_clip_rectangle(x, y, x + (c->count & 0xffff), y + (c->count >> 16));
      } else vita2d_disable_clipping();
      continue;
    }
    if (c->count <= 0) continue;
    for (int off = 0; off < c->count; off += MAX_DRAW) {
      int cnt = c->count - off < MAX_DRAW ? c->count - off : MAX_DRAW;
      if (c->kind == DC_TRIS) {
        vita2d_color_vertex *v = vita2d_pool_memalign(cnt * sizeof *v, sizeof(vita2d_color_vertex));
        if (!v) return;
        for (int k = 0; k < cnt; k++) {
          const DVert *s = &dv[c->first + off + k];
          v[k].x = s->x; v[k].y = s->y; v[k].z = 0.5f; v[k].color = s->c;
        }
        vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, cnt);
      } else {
        vita2d_texture_vertex *v = vita2d_pool_memalign(cnt * sizeof *v, sizeof(vita2d_texture_vertex));
        if (!v) return;
        for (int k = 0; k < cnt; k++) {
          const TVert *s = &tv[c->first + off + k];
          v[k].x = s->x; v[k].y = s->y; v[k].z = 0.5f; v[k].u = s->u; v[k].v = s->v;
        }
        vita2d_texture *tx = c->kind == DC_SPRITE ? spr : c->kind == DC_TEX ? (c->tex >= 0 && c->tex < MAX_DTEX ? sDyn[c->tex] : NULL) : font;
        if (tx) vita2d_draw_array_textured(tx, SCE_GXM_PRIMITIVE_TRIANGLES, v, cnt, c->color);
      }
    }
  }
}

int main(void) {
  sStart = now_s();
  sceIoMkdir(SAVE_DIR, 0777);
  remove(LOG_PREV);
  rename(LOG_NAME, LOG_PREV);
  sLog = fopen(LOG_NAME, "w");
  {
    time_t tt = time(NULL);
    struct tm *lt = localtime(&tt);
    char when[32] = "?";
    if (lt) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", lt);
    logf_("Little Dig Game Vita %s, gestartet %s", VERSION_STR, when);
  }

  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);
  logf_("[system] takt cpu %d MHz, bus %d, gpu %d, xbar %d | akku %d %%%s, %.2f V, %d C | heap %d MiB, pool %d MiB",
        scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
        scePowerGetGpuXbarClockFrequency(), scePowerGetBatteryLifePercent(), scePowerIsBatteryCharging() ? " (laedt)" : "",
        scePowerGetBatteryVolt() / 1000.0, scePowerGetBatteryTemp() / 100, _newlib_heap_size_user >> 20, POOL_SIZE >> 20);

  SceAppUtilInitParam ip;
  SceAppUtilBootParam bp;
  memset(&ip, 0, sizeof ip);
  memset(&bp, 0, sizeof bp);
  sceAppUtilInit(&ip, &bp);
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
  sAudioMutex = sceKernelCreateMutex("audio", 0, 0, NULL);

  vita2d_init_advanced(POOL_SIZE);
  vita2d_set_clear_color(RGBA8(0, 0, 0, 255));
  vita2d_set_vblank_wait(1);

  audio_init(DATA_DIR, au_lock, au_unlock);
  AppConfig cfg = { DATA_DIR, SAVE_DIR, log_line };
  if (app_init(&cfg)) {
    logf_("app_init failed");
    vita2d_pgf *pgf = vita2d_load_default_pgf();
    for (;;) {
      vita2d_start_drawing();
      vita2d_clear_screen();
      vita2d_pgf_draw_text(pgf, 40, 260, RGBA8(255, 120, 120, 255), 1.2f, "Start fehlgeschlagen - siehe ux0:data/LittleDig/littledig-log.txt");
      vita2d_end_drawing();
      vita2d_swap_buffers();
    }
  }

  int aw, ah;
  const uint8_t *atlas = font_atlas(&aw, &ah);
  vita2d_texture *font = vita2d_create_empty_texture_format(aw, ah, SCE_GXM_TEXTURE_FORMAT_U8_R111);
  {
    uint8_t *dst = vita2d_texture_get_datap(font);
    unsigned stride = vita2d_texture_get_stride(font);
    for (int y = 0; y < ah; y++) memcpy(dst + y * stride, atlas + y * aw, aw);
  }
  vita2d_texture_set_filters(font, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
  int sw, sh;
  const uint8_t *sprites = sprite_atlas(&sw, &sh);
  vita2d_texture *spr = vita2d_create_empty_texture_format(sw, sh, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
  if (spr && sprites) {
    uint8_t *dst = vita2d_texture_get_datap(spr);
    unsigned stride = vita2d_texture_get_stride(spr);
    for (int y = 0; y < sh; y++) memcpy(dst + y * stride, sprites + (size_t)y * sw * 4, (size_t)sw * 4);
    vita2d_texture_set_filters(spr, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT); // pixel art
  }
  logf_("start-up %.2f s", now_s() - sStart);

  SceUID at = sceKernelCreateThread("audio", audio_thread, 0x10000100 - 10, 256 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
  sceKernelStartThread(at, 0, NULL);

  Input in;
  memset(&in, 0, sizeof in);
  double last = now_s(), perfT = 0, workSum = 0, workMax = 0, statT = 0, statWork = 0, batT = 99;
  int perfN = 0, statN = 0, hitches = 0, fpsMode = app_target_fps();
  AppStats st = { 60, 0, -1, 0 };
  logf_("[perf] Bildrate %d FPS", fpsMode);
  while (!sQuit) {
    double t0 = now_s(), dt = t0 - last;
    last = t0;
    if (dt > 0.1 && perfN > 0) { // a stall: log the first few of each perf period
      if (hitches++ < 5) logf_("[hitch] Bild dauerte %.0f ms", dt * 1000);
    }
    read_input(&in);
    // corner stats: averaged over half a second, battery every 10 s
    statT += dt;
    statN++;
    if (statT >= 0.5) {
      st.fps = statN / statT;
      st.cpu = statWork / statN * app_target_fps() * 100;
      statT = statWork = 0;
      statN = 0;
    }
    batT += dt;
    if (batT >= 10) { batT = 0; st.battery = scePowerGetBatteryLifePercent(); st.charging = scePowerIsBatteryCharging(); }
    app_stats(&st);
    app_frame(&in, dt);
    vita2d_wait_rendering_done(); // the GPU is done with last frame's vertices
    vita2d_pool_reset();
    vita2d_start_drawing();
    vita2d_clear_screen();
    present(font, spr);
    vita2d_end_drawing();
    double work = now_s() - t0;
    vita2d_swap_buffers();
    statWork += work;
    int want = app_target_fps();
    if (want != fpsMode) { fpsMode = want; logf_("[perf] Bildrate jetzt %d FPS", want); }
    if (want == 30) {
      // 30 FPS: start the next frame two vblanks after the last start (vcount is 16 bit)
      static unsigned lastVc;
      while ((((unsigned)sceDisplayGetVcount() - lastVc) & 0xffffu) < 2) sceDisplayWaitVblankStart();
      lastVc = (unsigned)sceDisplayGetVcount();
    }
    workSum += work;
    if (work > workMax) workMax = work;
    perfN++;
    perfT += dt;
    if (perfT > 30) {
      int n, mx = 0;
      const DCmd *cc = dl_cmds(&n);
      for (int i = 0; i < n; i++) if (cc[i].count > mx) mx = cc[i].count;
      int verts = 0;
      for (int i = 0; i < n; i++) verts += cc[i].count;
      SceKernelFreeMemorySizeInfo fm;
      fm.size = sizeof fm;
      int memOk = sceKernelGetFreeMemorySize(&fm) >= 0;
      logf_("[perf] %.1f fps (Ziel %d), cpu %.1f ms avg / %.1f ms max (%.0f %%), %d cmds, %d verts (max %d), "
            "pool frei %u KiB, user frei %d KiB, akku %d %%%s %d C, %d hitches",
            perfN / perfT, fpsMode, workSum / perfN * 1000, workMax * 1000, workSum / perfN * fpsMode * 100, n, verts, mx,
            vita2d_pool_free_space() / 1024, memOk ? fm.size_user / 1024 : -1, scePowerGetBatteryLifePercent(),
            scePowerIsBatteryCharging() ? " laedt" : "", scePowerGetBatteryTemp() / 100, hitches);
      perfT = workSum = workMax = 0;
      perfN = hitches = 0;
    }
  }
  app_save();
  vita2d_fini();
  sceKernelExitProcess(0);
  return 0;
}
