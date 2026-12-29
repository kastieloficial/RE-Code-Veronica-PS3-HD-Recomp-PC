/* Skip the opening logos and the intro movie (patch flag cv_skip_logos, a
 * launcher switch): the game opens on its title screen.
 *
 * The CAPCOM and MT FRAMEWORK logos are one layout animation played by the
 * uBio_cvLogo unit. Its last step (func_0020140C) waits until the animation's
 * frame (a float at +0x34 of the layout, the unit's +0x3C) passes 0x333, then
 * marks the logo done and the game goes on to the intro movie and the title.
 * With the flag on, the frame is put past that point first, so the logo ends
 * as soon as it has started.
 *
 * The title sequence (func_0002B35C, state at 0x00BBE8FC) sets up the title,
 * then in state 7 plays movie 16 (the intro, movie/mv_016.pam), waits on it in
 * states 8 and 9, and in state -1 closes and hands over to PRESS START. With
 * the flag on, state 7 goes straight to -1, so the movie never starts.
 *
 * Both wrappers are built by tools/cv_native_menu_hooks.py. The addresses
 * named here are the European ones; cv_version.h has each version's.
 */
#include "ppu_recomp.h"
#include "cv_scene_region.h"
#include "cv_version.h"
#include "cv_options.h"
#include <cstdint>
#include <cstring>

void CV_OG_LOGO(ppu_context*);
void CV_OG_TITLE(ppu_context*);
extern "C" volatile unsigned char* ps3_patch_flag(const char* name);

static bool skip_on()
{
    static volatile unsigned char* skip = nullptr;
    if (!skip) skip = ps3_patch_flag("cv_skip_logos");
    return *skip != 0;
}

void CV_FN_TITLE(ppu_context* ctx)
{
    const uint32_t kTitleState = CV_TITLE_STATE;
    if (skip_on() && vm_read32(kTitleState) == 7) vm_write32(kTitleState, 0xFFFFFFFFu);   /* past the intro movie */
    CV_OG_TITLE(ctx);
}

void CV_FN_LOGO(ppu_context* ctx)
{
    if (skip_on()) {
        const uint32_t layout = vm_read32((uint32_t)ctx->gpr[3] + 0x3C);
        if (layout) {
            const float last = 820.0f;   /* one past the 0x333 the check waits for */
            uint32_t bits;
            std::memcpy(&bits, &last, 4);
            vm_write32(layout + 0x34, bits);
        }
    }
    CV_OG_LOGO(ctx);
}

extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static void drain_boot(ppu_context* ctx)
{
    while (g_trampoline_fn) {
        auto fn = g_trampoline_fn;
        g_trampoline_fn = nullptr;
        fn(ctx);
    }
}
void CV_SCENE_OG_NOTICE(ppu_context*);
void CV_SCENE_OG_PSN_DIALOG(ppu_context*);
extern "C" void cv_blue_dialog_mouse(int button_count, int cur_choice);
extern "C" void cv_notice_dialog_track(uint32_t unit, uint32_t pane, uint32_t settings, int button_count);

// EU: skip only the initial autosave notice (message 0x29C). Continue at
// the same load state as its OK button, retaining normal save/error handling.
void CV_SCENE_FN_NOTICE(ppu_context* ctx)
{
    const uint32_t unit = uint32_t(ctx->gpr[3]);
    const uint32_t pane = vm_read32(unit + 0x9C);
    const uint32_t settings = vm_read32(unit + 0x98);
    const uint32_t st = vm_read32(unit + 0x30);
    if (!cv_options::enabled("CV_SKIP_START_NOTICES")) {
        if (pane && (vm_read32(pane + 0x34) & 4)) {
            if (st == 0) cv_notice_dialog_track(unit, pane, settings, 1);
            else if (st == 2 || st == 3 || st == 4) cv_notice_dialog_track(unit, pane, settings, 2);
        }
        CV_SCENE_OG_NOTICE(ctx);
        return;
    }
    if (st != 0 || !(vm_read32(pane + 0x34) & 4)) {
        if (pane && (vm_read32(pane + 0x34) & 4) && (st == 2 || st == 3 || st == 4)) {
            cv_notice_dialog_track(unit, pane, settings, 2);
        }
        CV_SCENE_OG_NOTICE(ctx);
        return;
    }
    ppu_context query = *ctx;
    query.gpr[3] = pane;
    CV_SCENE_FN_PANE_READY(&query); drain_boot(&query);
    if (!query.gpr[3]) return;
    vm_write8(vm_read32(CV_SCENE_STARTUP) + 0x51, 0);
    vm_write32(settings + 0x1C, 0x29D); // Loading save data, not a confirmation.
    vm_write16(settings + 0x14, 0);
    vm_write32(unit + 0x54, 1);
    vm_write32(unit + 0x30, 1);
}

// EU: initial PSN question 0x308 -> No, then 0x309 -> Start game.
// State 6 returns the original offline result (2). Explicit leaderboard
// requests (mode 4), profile errors and all other dialogs remain unchanged.
void CV_SCENE_FN_PSN_DIALOG(ppu_context* ctx)
{
    const uint32_t unit = uint32_t(ctx->gpr[3]);
    const bool skip = cv_options::enabled("CV_SKIP_START_NOTICES");
    if (skip && vm_read32(unit + 0x30) == 2 && vm_read8(CV_SCENE_PSN_MODE) != 4) {
        ppu_context cleanup = *ctx;
        cleanup.gpr[3] = vm_read32(CV_SCENE_PSN);
        CV_SCENE_FN_PSN_CLEANUP(&cleanup); drain_boot(&cleanup);
        vm_write32(unit + 0x30, 6);
    } else if (vm_read32(unit + 0x30) == 0) {
        const uint32_t kind = vm_read32(unit + 0x38); // 1 = OK, 2 = Yes/No
        if (kind == 1 || kind == 2) {
            cv_blue_dialog_mouse(int(kind), int(vm_read32(unit + 0x3C)));
        }
    }
    CV_SCENE_OG_PSN_DIALOG(ctx);
}
