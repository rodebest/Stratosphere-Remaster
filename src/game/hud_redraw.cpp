// Full HUD repaint request (used after display-surface restore). See docs/hud_redraw_research.md.
#include "../core/re.h"
#include "../data/globals.h"
#include "hud_redraw.h"

// g_HudState_5b6dfc (globals.h): in-mission HUD object (allocated in Explore_InitGameWorld
// 0x004aa6c0, freed in Explore_ShutdownGameWorld 0x004acac0, NULL outside missions;
// scriptvm.cpp views the same slot as its local g_pUnk5b6dfc).
// CHudManager_InvalidateAll 0x00477fb0: thiscall(ECX=hud). Sets word[+0x13e4]=word[+0x13e6]=1
// ("redraw all"), clears dwords +0x11c4/+0x11c8. The same call the options/pause frame
// (WorldEditor_MainFrameLoop 0x00450360) makes.
typedef void(__fastcall *HudRedrawAllFn)(void *hud, void *edx);
#define Hud_RedrawAllOrig (RE_FUNC(HudRedrawAllFn, 0x00477fb0))

static volatile LONG g_hudRedrawPending = 0;

void Hud_RequestFullRedraw() {
    if (!g_HudState_5b6dfc) return; // not in a mission
    InterlockedExchange(&g_hudRedrawPending, 1);
}

// The RE_WRAP wrapper named Hook_MissionFrame at 0x004d0350 (7-byte prologue) that
// lived here is retired: 0x004d0350 is now fully rebuilt as Render_MasterFrameUpdate
// in renderqueue.cpp section 5 (M060b chunk 14/14, I78), which calls this at its
// entry - the identical check + CHudManager_InvalidateAll 0x00477fb0 call the wrapper used to
// make before trampolining into the original body.
void Hud_ApplyPendingFullRedraw(void) {
    if (InterlockedExchange(&g_hudRedrawPending, 0)) {
        void *hud = g_HudState_5b6dfc;
        if (hud) Hud_RedrawAllOrig(hud, nullptr);
    }
}
