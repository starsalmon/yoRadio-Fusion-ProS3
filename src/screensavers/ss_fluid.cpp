// FLIP fluid screensaver — fluid2d core (MIT, embedded-fluid2d / Ten Minute Physics).
//
// Pipeline: a low-priority solver task on core 0 steps the sim at <= 30 Hz and publishes an
// 8-bit density grid. The display task (core 0, prio 2) bilinear-upscales that grid to 2x2-pixel
// blocks with a smooth surface edge and pushes only strips that have (or just had) water, in
// 16-row bus-lock-released strips.
// Solver coordinates are y-up; the density grid is flipped to screen rows when published.
#include "screensaver.h"
#include "ss_caps.h"
#include "ss_nowplaying.h"
#include "psram_alloc.h"
#include "fluid2d/fluid_solver.h"
#include "../core/config.h"
#include "../core/display.h"
#include "../core/orient.h"
#include "../displays/dspcore.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <math.h>
#include <string.h>

#if SS_ANIMATED_ENABLED

// Core 0, priority 1: below DspTask (2) and the Wi-Fi (23) / lwIP (18) tasks, which preempt it.
// Not core 1: loopTask (the web-stream reader) is also priority 1 on core 1 and busy-spins while
// playing (PL_QUEUE_TICKS=0), so a lower-priority solver there would never run, and at equal
// priority a ~250 ms step with only a 1-tick yield starved the reader (ingress collapsed).
// Priority 0 (idle) is avoided on core 0 because the idle-task WDT is enabled on CPU0; at
// priority 1 the solver is preempted by everything that matters, and a 1-tick yield after each
// step still lets idle0 pet the WDT.
#ifndef FLUID_SOLVER_CORE
  #define FLUID_SOLVER_CORE 0
#endif
#ifndef FLUID_SOLVER_PRIO
  #define FLUID_SOLVER_PRIO 1
#endif
#ifndef FLUID_STATS_MS
  #define FLUID_STATS_MS 10000u
#endif

namespace {

constexpr uint32_t SIM_PERIOD_MS = 33;   // sim cap ~30 Hz, dt matches -> real time
constexpr float    SIM_DT = 0.033f;
constexpr float    GRAVITY_G = 1.25f;    // * gravity_scale (12) = 15 sim units/s^2
constexpr int      BLOCK = 2;            // render block (px)

fluid2d::FluidSolver g_solver;
void*     g_workspace = nullptr;
uint16_t* g_fb = nullptr;           // PSRAM, full frame
uint16_t* g_lut = nullptr;          // PSRAM, 256 x RGB565
uint8_t*  g_pub = nullptr;          // PSRAM, published density (gw*gh, screen rows top-down)
uint8_t*  g_draw = nullptr;         // PSRAM, render-side copy
uint8_t*  g_tmp = nullptr;          // PSRAM, solver-side scratch
int       g_gw = 0, g_gh = 0;
volatile uint32_t g_seq = 0;        // bumped per published frame
uint32_t  g_drawnSeq = 0;
uint8_t*  g_last = nullptr;         // PSRAM, grid the frame buffer currently shows (dirty detection)
bool      g_haveLast = false;
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t g_task = nullptr;
SemaphoreHandle_t g_done = nullptr;
volatile bool g_run = false;
bool g_ok = false;

// stats (written by owner task only; read for the log)
volatile uint32_t st_steps = 0, st_stepUs = 0;
uint32_t st_draws = 0, st_renderUs = 0, st_pushUs = 0, st_strips = 0, st_lastLog = 0, st_skipped = 0, st_blocks = 0;

// The sim world is 3 units tall on every panel (240 px => 80 px/unit, so gravity feels the same and
// cells stay square). Wide panels (ILI9341 320x240) get a 4:3 world; square panels (ST7789 240x240,
// April) get a 3x3 world. 320x240 keeps the original numbers exactly.
bool g_square = false;

fluid2d::Config makeConfig() {
  fluid2d::Config c;
  if (g_square) {
    // Grid must keep square padded cells: (gw+2):(gh+2) == 1:1 -> 34x34 (~6.7 px cells, same cell
    // size as the 320x240 grid). Initial fill is 1240 particles (April: 360, see FLUID_*).
    c.simulation_width = 3.0f;
    c.simulation_height = 3.0f;
    c.grid_width = 34;
    c.grid_height = 34;
#if defined(FLUID_MAX_PARTICLES)
    c.max_particles = FLUID_MAX_PARTICLES;
#else
    c.max_particles = 1280;
#endif
  } else {
  // Grid must keep square padded cells: (gw+2):(gh+2) == 4:3 -> 46x34 (~7 px cells).
  c.simulation_width = 4.0f;
  c.simulation_height = 3.0f;
  c.grid_width = 46;
  c.grid_height = 34;
  c.max_particles = 1700;            // initial fill is 1674
  }
  c.initial_fill_width = 0.88f;
#if defined(FLUID_INITIAL_FILL_HEIGHT)
  c.initial_fill_height = FLUID_INITIAL_FILL_HEIGHT;
#else
  c.initial_fill_height = 0.62f;
#endif
  c.pressure_iterations = 8;
  c.particle_push_iterations = 1;
  c.flip_ratio = 0.88f;
  c.gravity_scale = 12.0f;
  return c;
}
fluid2d::Config fallbackConfig() {  // smaller, same aspect (4:3: 38x28 / 1100 particles; 1:1: 30x30 / 945)
  fluid2d::Config c = makeConfig();
  if (g_square) {
    c.grid_width = 30; c.grid_height = 30;
#if defined(FLUID_FALLBACK_MAX_PARTICLES)
    c.max_particles = FLUID_FALLBACK_MAX_PARTICLES;
#else
    c.max_particles = 960;
#endif
  }
  else          { c.grid_width = 38; c.grid_height = 28; c.max_particles = 1120; }
  return c;
}

inline uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
// q = density/rest * 128. Smooth surface edge between ~0.12 and ~0.32 of rest (low enough that
// FLIP density noise inside the body doesn't speckle); light blue near the surface, deeper in the body.
void buildLut() {
  for (int q = 0; q < 256; q++) {
    const float t = q / 128.0f;
    float a = (t - 0.12f) / 0.20f; a = a < 0 ? 0 : (a > 1 ? 1 : a); a = a * a * (3 - 2 * a);
    float k = (t - 0.35f) / 0.85f; k = k < 0 ? 0 : (k > 1 ? 1 : k);
    const float r = (70 + (0 - 70) * k), g = (190 + (70 - 190) * k), b = (255 + (205 - 255) * k);
    g_lut[q] = (a <= 0.0f) ? 0 : rgb565((int)(r * a), (int)(g * a), (int)(b * a));
  }
}

void publish(uint8_t* tmp, uint8_t* pub) {
  const fluid2d::GridView gv = g_solver.densityGrid();
  if (!gv.values || gv.width != g_gw || gv.height != g_gh) return;
  const float rest = gv.rest_density > 0.0f ? gv.rest_density : 1.0f;
  const float k = 128.0f / rest;
  // Quantise into the solver's scratch, then swap in under the lock (grid is ~1.5 KB).
  for (int y = 0; y < g_gh; y++) {
    uint8_t* row = tmp + (size_t)(g_gh - 1 - y) * g_gw;   // y-up -> screen rows
    for (int x = 0; x < g_gw; x++) {
      float v = gv.values[(size_t)x * gv.stride + (size_t)y] * k;
      int q = v >= 255.0f ? 255 : (v <= 0.0f ? 0 : (int)v);
      if (q < 16) q = 0;                                   // LUT is black below ~0.12 of rest density
      const int old = pub[(size_t)(g_gh - 1 - y) * g_gw + x];
      if (q && old && (q - old < 6) && (old - q < 6)) q = old;   // FLIP density jitter: keep the shown value
      row[x] = (uint8_t)q;
    }
  }
  portENTER_CRITICAL(&g_mux);
  memcpy(pub, tmp, (size_t)g_gw * g_gh);
  g_seq = g_seq + 1;
  portEXIT_CRITICAL(&g_mux);
}

void solverTask(void*) {
  // Own copies: if ss_fluid_end() ever times out it leaks these rather than freeing them under us.
  uint8_t* const tmp = g_tmp;
  uint8_t* const pub = g_pub;
  TickType_t last = xTaskGetTickCount();
  while (g_run) {
    // Screen off / panel asleep: don't burn CPU.
    if (!config.store.dspon || display.panelAsleep) { vTaskDelay(pdMS_TO_TICKS(100)); last = xTaskGetTickCount(); continue; }
    float gx = 0.f, gy = -1.f;
    orient_gravityScreen(&gx, &gy);          // displayed frame, y-up; untouched (0,-1) if no MPU
    g_solver.setGravity(gx * GRAVITY_G, gy * GRAVITY_G);
    const uint32_t t0 = micros();
    if (g_solver.step(SIM_DT) == fluid2d::Status::Ok) publish(tmp, pub);
    st_stepUs += micros() - t0; st_steps++;
    // Pace to the sim period; always yield at least one tick so idle0 can feed the CPU0 WDT
    // even when a step overruns (typical step is ~250 ms, period 33 ms).
    const TickType_t now = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(SIM_PERIOD_MS);
    if ((TickType_t)(now - last) < period) vTaskDelayUntil(&last, period);
    else { vTaskDelay(1); last = xTaskGetTickCount(); }
  }
  xSemaphoreGive(g_done);
  vTaskDelete(nullptr);
}

// Renders only the block rows whose source grid rows changed (rowChanged[gridRow]) or that lie in a
// forced strip; every rendered strip is marked in mask (it must be pushed, even if now empty, to erase).
void render(uint8_t* mask, int strips, const uint8_t* rowChanged, const uint8_t* force) {
  const int sw = dsp.width(), sh = dsp.height();
  const int bw = sw / BLOCK, bh = sh / BLOCK;
  // Column sample positions (8.8 fixed) in grid space, cell centres.
  uint16_t cx0[400]; uint8_t cfx[400];
  for (int bx = 0; bx < bw && bx < 400; bx++) {
    int fx = (int)(((bx + 0.5f) * g_gw / bw - 0.5f) * 256.0f);
    if (fx < 0) fx = 0;
    const int maxf = (g_gw - 1) * 256 - 1;
    if (fx > maxf) fx = maxf;
    cx0[bx] = (uint16_t)(fx >> 8); cfx[bx] = (uint8_t)(fx & 255);
  }
  memset(mask, 0, strips);
  for (int by = 0; by < bh; by++) {
    int fy = (int)(((by + 0.5f) * g_gh / bh - 0.5f) * 256.0f);
    if (fy < 0) fy = 0;
    const int maxf = (g_gh - 1) * 256 - 1;
    if (fy > maxf) fy = maxf;
    const int gr = fy >> 8;
    const int strip = (by * BLOCK) / SS_BLIT_STRIP;
    if (!(rowChanged[gr] || rowChanged[gr + 1] || force[strip])) continue;
    const uint8_t* r0 = g_draw + (size_t)gr * g_gw;
    const uint8_t* r1 = r0 + g_gw;
    const int wy = fy & 255;
    uint16_t* p0 = g_fb + (size_t)(by * BLOCK) * sw;
    uint16_t* p1 = p0 + sw;
    st_blocks++;
    for (int bx = 0; bx < bw; bx++) {
      const int i = cx0[bx], wx = cfx[bx];
      const int top = r0[i] * (256 - wx) + r0[i + 1] * wx;
      const int bot = r1[i] * (256 - wx) + r1[i + 1] * wx;
      const int q = (top * (256 - wy) + bot * wy) >> 16;
      const uint16_t c = g_lut[q];
      p0[2 * bx] = c; p0[2 * bx + 1] = c; p1[2 * bx] = c; p1[2 * bx + 1] = c;
    }
    mask[strip] = 1;
  }
}

}  // namespace

void ss_fluid_end();

bool ss_fluid_begin() {
  ss_fluid_end();
  g_square = (dsp.width() == dsp.height());   // 240x240 (April) vs 320x240 (ProS3)
  fluid2d::Config cfg = makeConfig();
  size_t bytes = fluid2d::FluidSolver::requiredMemory(cfg);
  if (!bytes) { cfg = fallbackConfig(); bytes = fluid2d::FluidSolver::requiredMemory(cfg); }
  if (!bytes || cfg.grid_width * cfg.grid_height > 64 * 48) return false;
  const size_t cells = (size_t)cfg.grid_width * cfg.grid_height;
  g_workspace = yo_psram_malloc(bytes);
  g_fb   = (uint16_t*)yo_psram_malloc((size_t)dsp.width() * (size_t)dsp.height() * sizeof(uint16_t));
  g_lut  = (uint16_t*)yo_psram_malloc(256 * sizeof(uint16_t));
  g_pub  = (uint8_t*)yo_psram_malloc(cells);
  g_draw = (uint8_t*)yo_psram_malloc(cells);
  g_tmp  = (uint8_t*)yo_psram_malloc(cells);
  g_last = (uint8_t*)yo_psram_malloc(cells);
  if (!g_workspace || !g_fb || !g_lut || !g_pub || !g_draw || !g_tmp || !g_last ||
      g_solver.initialize(cfg, g_workspace, bytes) != fluid2d::Status::Ok) {
    ss_fluid_end();
    return false;
  }
  g_gw = cfg.grid_width; g_gh = cfg.grid_height;
  memset(g_pub, 0, cells); memset(g_draw, 0, cells); memset(g_last, 0, cells);
  memset(g_fb, 0, (size_t)dsp.width() * (size_t)dsp.height() * sizeof(uint16_t));
  g_haveLast = false;                           // first frame: render + push everything
  buildLut();
  g_seq = 0; g_drawnSeq = 0;
  st_steps = st_stepUs = 0; st_draws = st_renderUs = st_pushUs = st_strips = st_skipped = st_blocks = 0; st_lastLog = millis();
  if (!g_done) g_done = xSemaphoreCreateBinary();
  if (!g_done) { ss_fluid_end(); return false; }
  g_run = true;
  if (xTaskCreatePinnedToCore(solverTask, "fluidSim", 4096, nullptr, FLUID_SOLVER_PRIO, &g_task, FLUID_SOLVER_CORE) != pdPASS) {
    g_run = false; g_task = nullptr; ss_fluid_end(); return false;
  }
  g_ok = true;
  Serial.printf("[FLUID] start grid %dx%d particles %u ws %u B (PSRAM)\n", g_gw, g_gh,
                (unsigned)g_solver.particles().count, (unsigned)bytes);
  return true;
}

void ss_fluid_end() {
  g_ok = false;
  if (g_task) {
    g_run = false;
    // Wait for the solver to finish its current step before freeing its workspace.
    if (xSemaphoreTake(g_done, pdMS_TO_TICKS(2000)) != pdTRUE) {
      Serial.println("[FLUID] solver did not stop; leaking workspace");
      g_workspace = nullptr; g_pub = nullptr; g_tmp = nullptr;   // never free memory a live task may touch
    }
    g_task = nullptr;
  }
  yo_psram_free(g_workspace); g_workspace = nullptr;
  yo_psram_free(g_fb);   g_fb = nullptr;
  yo_psram_free(g_lut);  g_lut = nullptr;
  yo_psram_free(g_pub);  g_pub = nullptr;
  yo_psram_free(g_draw); g_draw = nullptr;
  yo_psram_free(g_tmp);  g_tmp = nullptr;
  yo_psram_free(g_last); g_last = nullptr;
}

void ss_fluid_tick() {
  if (!g_ok || !g_fb) return;
  const bool overlay = screensaver_np_needsFrame() || ss_toast_needsFrame();
  const bool fresh = (g_seq != g_drawnSeq);
  static uint32_t s_lastOverlayMs = 0;
  // Overlay-only frames (no new sim data) are repainted at most every 100 ms.
  if (!fresh && !(overlay && (uint32_t)(millis() - s_lastOverlayMs) >= 100u)) return;
  if (!fresh) s_lastOverlayMs = millis();
  if (fresh) {
    portENTER_CRITICAL(&g_mux);
    memcpy(g_draw, g_pub, (size_t)g_gw * g_gh);
    g_drawnSeq = g_seq;
    portEXIT_CRITICAL(&g_mux);
  }

  const int sw = dsp.width(), sh = dsp.height();
  const int strips = (sh + SS_BLIT_STRIP - 1) / SS_BLIT_STRIP;
  const uint32_t t0 = micros();

  // Dirty detection on the 34x34 density grid (what the frame is rendered from), not on pixels.
  uint8_t rowChanged[64];
  bool anyChanged = false;
  for (int y = 0; y < g_gh; y++) {
    const bool ch = !g_haveLast || memcmp(g_draw + (size_t)y * g_gw, g_last + (size_t)y * g_gw, g_gw) != 0;
    rowChanged[y] = ch; anyChanged |= ch;
  }
  rowChanged[g_gh] = 0;
  // Strips under an overlay band (or one that has to be erased) are re-rendered from the water first.
  uint8_t force[32]; memset(force, 0, sizeof(force));
  if (overlay) {
    int bandH = 0;
    if (screensaver_np_needsFrame()) bandH = screensaver_np_bandHeight();
    if (ss_toast_needsFrame() && ss_toast_bandHeight() > bandH) bandH = ss_toast_bandHeight();
    if (bandH < 1) bandH = 1;
    for (int s = (sh - bandH) / SS_BLIT_STRIP; s < strips; s++) force[s] = 1;
  }
  if (!anyChanged && !overlay) { st_skipped++; return; }   // identical frame: nothing to render or push

  uint8_t mask[32];
  render(mask, strips, rowChanged, force);
  memcpy(g_last, g_draw, (size_t)g_gw * g_gh);
  g_haveLast = true;
  screensaver_np_paintFb(g_fb, sw, sh, mask);
  ss_toast_paintFb(g_fb, sw, sh, mask);
  screensaver_np_healStrips(mask, strips);
  ss_toast_healStrips(mask, strips);
  int n = 0;
  for (int s = 0; s < strips; s++) n += mask[s];
  const uint32_t t1 = micros();
  screensaver_blit(g_fb, mask);
  const uint32_t t2 = micros();
  st_renderUs += t1 - t0; st_pushUs += t2 - t1; st_strips += n; st_draws++;

  const uint32_t now = millis();
  if ((uint32_t)(now - st_lastLog) >= FLUID_STATS_MS) {
    const float secs = (now - st_lastLog) / 1000.0f;
    const uint32_t steps = st_steps, stepUs = st_stepUs;
    Serial.printf("[FLUID] sim %.1f fps (step %u us) | draw %.1f fps +%u skipped (render %u us, push %u us, %u/%d strips, %u blk)\n",
                  steps / secs, steps ? (unsigned)(stepUs / steps) : 0u,
                  st_draws / secs, (unsigned)st_skipped,
                  st_draws ? (unsigned)(st_renderUs / st_draws) : 0u,
                  st_draws ? (unsigned)(st_pushUs / st_draws) : 0u,
                  st_draws ? (unsigned)(st_strips / st_draws) : 0u, strips,
                  st_draws ? (unsigned)(st_blocks / st_draws) : 0u);
#if FLUID_PROFILE
    uint32_t ph[8]; fluid2d::profileTake(ph);
    if (steps) Serial.printf("[FLUID]   solver us/step: integrate %u push %u collide %u toGrid %u density %u pressure %u fromGrid %u\n",
                  (unsigned)(ph[0]/steps), (unsigned)(ph[1]/steps), (unsigned)(ph[2]/steps), (unsigned)(ph[3]/steps),
                  (unsigned)(ph[4]/steps), (unsigned)(ph[5]/steps), (unsigned)(ph[6]/steps));
#endif
    st_steps = 0; st_stepUs = 0; st_draws = st_renderUs = st_pushUs = st_strips = st_skipped = st_blocks = 0; st_lastLog = now;
  }
}

#ifndef FLUID_BENCH
  #define FLUID_BENCH 0   // one-shot boot benchmark (solver phases, PSRAM vs internal RAM, render); diag only
#endif
#if FLUID_BENCH
namespace {
void benchPrintProfile(int steps, uint32_t totalUs) {
#if FLUID_PROFILE
  uint32_t ph[8]; fluid2d::profileTake(ph);
  Serial.printf("[FBENCH]   avg/step %u us | integrate %u push %u collide %u toGrid %u density %u pressure %u fromGrid %u\n",
                (unsigned)(totalUs / steps), (unsigned)(ph[0] / steps), (unsigned)(ph[1] / steps), (unsigned)(ph[2] / steps),
                (unsigned)(ph[3] / steps), (unsigned)(ph[4] / steps), (unsigned)(ph[5] / steps), (unsigned)(ph[6] / steps));
#else
  Serial.printf("[FBENCH]   avg/step %u us\n", (unsigned)(totalUs / steps));
#endif
}
void benchOne(const char* tag, const fluid2d::Config& cfg, bool internal) {
  const size_t bytes = fluid2d::FluidSolver::requiredMemory(cfg);
  if (!bytes) { Serial.printf("[FBENCH] %s: config rejected\n", tag); return; }
  const uint32_t caps = (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT;
  if (internal && heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < bytes + 40 * 1024) {
    Serial.printf("[FBENCH] %s: skipped (ws %u B, largest internal block %u)\n", tag, (unsigned)bytes,
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    return;
  }
  void* ws = heap_caps_malloc(bytes, caps);
  if (!ws) { Serial.printf("[FBENCH] %s: alloc failed\n", tag); return; }
  static fluid2d::FluidSolver s;
  if (s.initialize(cfg, ws, bytes) != fluid2d::Status::Ok) { Serial.printf("[FBENCH] %s: init failed\n", tag); free(ws); return; }
  s.setGravity(0.f, -GRAVITY_G);
  for (int i = 0; i < 6; i++) s.step(SIM_DT);      // settle the initial block a bit
#if FLUID_PROFILE
  { uint32_t d[8]; fluid2d::profileTake(d); }
#endif
  const int N = 20;
  const uint32_t t0 = micros();
  for (int i = 0; i < N; i++) { s.step(SIM_DT); vTaskDelay(1); }
  const uint32_t tot = micros() - t0 - N * 10000u;  // minus the 1-tick yields (10 ms tick)
  Serial.printf("[FBENCH] %s: grid %dx%d particles %u ws %u B (%s)\n", tag, cfg.grid_width, cfg.grid_height,
                (unsigned)s.particles().count, (unsigned)bytes, internal ? "INTERNAL" : "PSRAM");
  benchPrintProfile(N, tot);
  free(ws);
}
void benchRender() {
  g_gw = 34; g_gh = 34;
  g_fb = (uint16_t*)yo_psram_malloc((size_t)240 * 240 * 2);
  g_lut = (uint16_t*)yo_psram_malloc(256 * 2);
  g_draw = (uint8_t*)yo_psram_malloc((size_t)g_gw * g_gh);
  if (!g_fb || !g_lut || !g_draw) { Serial.println("[FBENCH] render: alloc failed"); }
  else {
    buildLut();
    for (int y = 0; y < g_gh; y++) for (int x = 0; x < g_gw; x++) g_draw[y * g_gw + x] = (y > 12) ? 128 + (x & 7) : 0;
    uint8_t mask[32], allRows[64], allStrips[32];
    memset(allRows, 1, sizeof(allRows)); memset(allStrips, 1, sizeof(allStrips));
    const uint32_t t0 = micros();
    for (int i = 0; i < 20; i++) render(mask, 15, allRows, allStrips);
    Serial.printf("[FBENCH] render 240x240 (PSRAM fb): %u us/frame\n", (unsigned)((micros() - t0) / 20));
  }
  yo_psram_free(g_fb); g_fb = nullptr; yo_psram_free(g_lut); g_lut = nullptr; yo_psram_free(g_draw); g_draw = nullptr;
  g_gw = g_gh = 0;
}
void benchTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(30000));   // let boot/Wi-Fi/SD settle; run once
  if (g_ok) { vTaskDelete(nullptr); }  // saver already active
  Serial.printf("[FBENCH] heap: internal free %u (largest %u, min ever %u) PSRAM free %u\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  g_square = true;
  fluid2d::Config c = makeConfig();
  benchOne("A 34x34/1240", c, false);
  benchOne("B 34x34/1240", c, true);
  fluid2d::Config f = fallbackConfig();
  benchOne("C 30x30/945 ", f, false);
  benchOne("D 30x30/945 ", f, true);
  fluid2d::Config s = makeConfig(); s.pressure_iterations = 4;
  benchOne("E 34x34/1240 p4", s, true);
  benchRender();
  Serial.printf("[FBENCH] done; internal free now %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  vTaskDelete(nullptr);
}
struct BenchInit { BenchInit() { xTaskCreatePinnedToCore(benchTask, "fluidBench", 8192, nullptr, 1, nullptr, 0); } } s_benchInit;
}  // namespace
#endif

#else

bool ss_fluid_begin() { return false; }
void ss_fluid_end() {}
void ss_fluid_tick() {}

#endif
