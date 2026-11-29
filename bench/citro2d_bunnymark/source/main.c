// citro2d bunnymark: the same simulation and measurement as TwoDS examples/bunnymark (sprites mode),
// drawn with C2D_DrawImageAt + a per-bunny tint. CPU ms = simulation + draw submission, minus the
// wait inside C3D_FrameBegin (same definition as TwoDS's Application::frameCpuMs).
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x, y, vx, vy; } Bunny;
#define GRAVITY 0.5f
#define MAXX 400.0f
#define MAXY 240.0f
#define MAXB 16000

static unsigned rng = 12345;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }
static double nowMs(void) { return (double)svcGetSystemTick() / CPU_TICKS_PER_MSEC; }
static void logf_(const char* fmt, ...) {
    char buf[256];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    svcOutputDebugString(buf, strlen(buf));
}

static Bunny bunnies[MAXB];
static C2D_ImageTint tints[5];

int main(void) {
    romfsInit();
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4);
    C2D_Init(MAXB + 64);
    C2D_Prepare();
    C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    C2D_SpriteSheet sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
    if (!sheet) svcBreak(USERBREAK_PANIC);
    C2D_Image img = C2D_SpriteSheetGetImage(sheet, 0);
    const u32 tc[5] = {0xFFFFFF, 0xFFB0B0, 0xB0FFB0, 0xB0B0FF, 0xFFFFA0};
    for (int i = 0; i < 5; i++) {
        u32 c = tc[i];
        C2D_PlainImageTint(&tints[i], C2D_Color32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255), 1.0f);
    }
    const float w = img.subtex->width, h = img.subtex->height;
    const int phases[] = {1000, 2000, 4000, 8000, 16000};
    const int nPhases = 5;
    // mode 0 = tinted (like TwoDS), mode 1 = no tint
    int mode = 0, phase = 0, phaseFrame = 0, n = 0;
    double phaseStart = 0, cpuSum = 0;
    while (n < phases[0]) { Bunny b = {frand() * 50, frand() * 40, frand() * 10, frand() * 10 - 5}; bunnies[n++] = b; }

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        double t0 = nowMs();
        for (int i = 0; i < n; i++) {
            Bunny* b = &bunnies[i];
            b->x += b->vx; b->y += b->vy; b->vy += GRAVITY;
            if (b->x > MAXX) { b->vx *= -1; b->x = MAXX; }
            else if (b->x < 0) { b->vx *= -1; b->x = 0; }
            if (b->y > MAXY) { b->vy *= -0.85f; b->y = MAXY; if (frand() > 0.5f) b->vy -= frand() * 6; }
            else if (b->y < 0) { b->vy = 0; b->y = 0; }
        }
        double w0 = nowMs();
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        double w1 = nowMs();
        C2D_TargetClear(top, C2D_Color32(0x10, 0x99, 0xbb, 0xff));
        C2D_SceneBegin(top);
        if (mode == 0) {
            for (int i = 0; i < n; i++)
                C2D_DrawImageAt(img, bunnies[i].x - w * 0.5f, bunnies[i].y - h, 0, &tints[i % 5], 1, 1);
        } else {
            for (int i = 0; i < n; i++)
                C2D_DrawImageAt(img, bunnies[i].x - w * 0.5f, bunnies[i].y - h, 0, NULL, 1, 1);
        }
        C2D_TargetClear(bot, C2D_Color32(0x20, 0x20, 0x30, 0xff));
        C2D_SceneBegin(bot);
        double t1 = nowMs();
        C3D_FrameEnd(0);

        if (phase < nPhases * 2) {
            phaseFrame++;
            if (phaseFrame == 60) { phaseStart = nowMs(); cpuSum = 0; }
            else if (phaseFrame > 60) cpuSum += (t1 - t0) - (w1 - w0);
            if (phaseFrame == 180) {
                double secs = (nowMs() - phaseStart) / 1000.0;
                logf_("c2dbunnymark: %s %5d bunnies: %.1f FPS, cpu %.2f ms/frame\n", mode ? "plain " : "tinted", n,
                      120 / secs, cpuSum / 120);
                phase++;
                phaseFrame = 0;
                if (phase == nPhases) { mode = 1; }
                if (phase < nPhases * 2) {
                    int target = phases[phase % nPhases];
                    if (target < n) n = target;
                    while (n < target) { Bunny b = {frand() * 50, frand() * 40, frand() * 10, frand() * 10 - 5}; bunnies[n++] = b; }
                } else {
                    logf_("c2dbunnymark: scripted run done\n");
                }
            }
        }
    }
    C2D_SpriteSheetFree(sheet);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    romfsExit();
    return 0;
}
