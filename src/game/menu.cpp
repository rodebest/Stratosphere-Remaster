// Rebuilt from strat.exe v1.00: main menu button update (0x509f10).
//
// Original behaviour (0x509f10, __cdecl void(void), called once per frame from 0x509350):
//   - Loops over the 4 main menu buttons (byte offsets 0x0, 0x4, 0x8, 0xc into array at [0x5b7fec]).
//   - Reads menu object [0x5bc4ac] fresh each iteration; if byte [obj + 0x10] == 0, skips to next button.
//   - If dword [0x5b9a18] != 0, byte [0x5efd7c] != 0 (menu tour), or button byte [btn + 0x18] != 0,
//     skips hit-testing and jumps to anim.
//   - Otherwise calls 0x5096a0 (__thiscall, ECX = btn) to test hover and mouse clicks.
//   - Anim: re-reads button from [0x5b7fec]. If byte [btn + 0x2] != 0, calls 0x503d90 (__thiscall,
//     ECX = btn + 0x30, arg = (int)(int16_t)[btn + 0x4]). If animation completes (AL != 0), clears
//     [btn + 0x4] = 0 and writes button id [btn + 0x0] into byte [0x5bc4d0].
//
// [0x5efd7c] is the "Show Tutorial Menu" registry flag (read at 0x425090..0x4250b3 from value name
// 0x545268; also cleared at 0x50bec2 / 0x50c0d3).
// While it is set the main menu plays a narrated tour of its buttons and button hit-testing (0x5096a0)
// is off by design: a click is seen only by the tour-skip check at 0x5099d5..0x509a15, which ends the
// tour but drops the click. While the flag stays on, the first click in the main menu "does nothing" -
// the lost-first-click players report (reproduced in-game on 2026-10-23).
//
// CHANGE (UX, not a 1998 bug): drop only the [0x5efd7c] condition so hit-testing runs during the tour. The first
// click both triggers the button press animation (setting [0x5bc4d0] = 0xff pending) and triggers the
// original frame skip at 0x5099d5 (calling 0x509300 to end the tour narration).
//
// RISK INVESTIGATION (0x509300 vs button pending state):
// In the click frame, 0x5096a0 sets [0x5bc4d0] = 0xff and triggers button animation. Later in the same
// frame, 0x509850 checks [0x5bc4d0]; since 0xff is not a completed choice (1..4), it branches to 0x5099d5,
// which detects the mouse click and calls 0x509300 (narration skip).
// 0x509300 releases audio buffers (0x5038f0) and sets menu_obj->step ([0x5bc4ac] + 0xc) = 4.
// It does NOT touch [0x5bc4d0] or the button array [0x5b7fec]. Setting step = 4 only causes 0x509120 to
// transition to step 5 on the next frame; it does not reset buttons (0x509a50 runs only at menu creation;
// 0x509f80 only on menu exit). When the button animation completes, 0x509f10 stores the choice id into
// [0x5bc4d0], which 0x509850 then executes (cases 1..4, which each call 0x509300 anyway). No conflict exists.
#include "../core/re.h"
#include "../data/globals.h"   // D9: canonical original-global names
#include "strat.h"
#include "sprite.h" // Milestone I4: CAnimatedSprite / CMenuWidget layouts (this file animates the +0x30 sprite of a button record)
// M035 part 1 (I20, session 48): fortress/component/camera/editor-object layouts, key-state
// tables, projectile list globals and the mission-script globals shared with savegame.cpp.
#include "component.h"
#include "projectile.h"
#include "input.h"
#include "savegame.h"
// M035 part 2 (I20, session 49): CSoftwareCursorManager layout, COM vtable helpers and the
// ClipCursorRects/SaveBackgroundUnderCursor prototypes (also pulled in through input.h).
#include "cursor.h"
#include "x87.h"    // x87_ftol: 0x005283d0 __ftol emulation (136i: 0x004ea8f0 iris chops)
#include <math.h>   // sqrtl for the 0x004e6950 80-bit FSQRT distance
#include <stdlib.h> // getenv/atoi: MenuFirstClickFix (139-fix-1)
#include "../core/config.h" // Config_Bool: [misc] menufirstclick (139-fix-1)
// I24 part 1 (session 67): FortListEntry/FortFindData/MenuWidgetFortSel/MenuWidgetFileListBox
// layouts + the font-manager/VFS/CRT-callee macros shared with menu_widgets.cpp. Two header
// macros collide with this TU's rebuilt functions (menu.cpp defines them itself), so they are
// undef-ed right after the include; the header's popup structs are not used here (this TU
// keeps its own copies, renamed MenuEngine* below to avoid the struct redefinition).
#include "menu_widgets.h"
#undef MenuEngine_CreateDropdownListPopup
#undef OptionsMenu_BindWidgetCallbacks

namespace {

// Button hover & click test: 0x5096a0, __thiscall, ECX = button pointer, no stack args.
typedef void(__thiscall *ButtonTestFn)(void *);
#define CMainMenuButton_ProcessHoverAndClick RE_FUNC(ButtonTestFn, 0x5096a0)

// Button animation update: 0x503d90, __thiscall, ECX = button + 0x30, 1 stack arg (int).
// Returns non-zero (char in AL) when animation has finished.
typedef char(__thiscall *AnimUpdateFn)(void *, int);
#define CAnimatedSprite_AdvanceFrameFixedPoint RE_FUNC(AnimUpdateFn, 0x503d90)

// Switch for the one deliberate difference in Menu_UpdateButtons (docs/deviations.md "Main menu
// first click"): 1 (default) = buttons are hit-tested while the tutorial tour narrates
// (g_bSpeaking_5efd7c != 0), so the first click is not lost; 0 = the 1998 gate at 0x509f29/2f.
// Env STRAT_RE_MENU_FIRST_CLICK wins over [misc] menufirstclick; tools/test/headless_sim.ps1
// sets it to 0 so the rebuild-vs-1998 trace diff compares like with like (139-fix-1: the
// change pressed a button the 1998 run ignores, and the press path calls rand() at 0x509770).
int MenuFirstClickFix(void)
{
    static int s_val = -1;
    if (s_val < 0) {
        const char *e = getenv("STRAT_RE_MENU_FIRST_CLICK");
        // 140-ini: strict-1998 reverts to the 1998 gate at 0x509f29/2f even when the ini
        // asks for the change; the env override beats strict.
        s_val = e ? (atoi(e) != 0)
                  : (Config_Strict1998() ? 0 : Config_Bool("misc", "menufirstclick", 1));
    }
    return s_val;
}

} // namespace

// 0x509f10: main menu button update, __cdecl void(void), called once per menu frame from 0x509350.
void __cdecl Menu_UpdateButtons(void)
{
    for (int i = 0; i < 4; ++i) {
        uint8_t *menu_obj = g_pMenuBg_5bc4ac;
        if (!menu_obj || menu_obj[0x10] == 0)
            continue;

        // Hit-test and click check.
        // Original condition: if (0x5b9a18 == 0 && 0x5efd7c == 0 && btn[0x18] == 0)
        // (the 0x5efd7c gate re-verified in asm this session: 0x509f29 CMP byte
        // [0x005efd7c],BL / 0x509f2f JNZ 0x509f44). 0x5efd7c != 0 ("Show Tutorial
        // Menu" tour running) blocked button hit-testing.
        // CHANGE: drop the 0x5efd7c check so clicks register during the tour.
        // Audit A920p flagged it; kept INTENTIONAL (rule 4). Since 139-fix-1 it is
        // switch-gated: MenuFirstClickFix() == 0 restores the 1998 check.
        if (g_pModalDialog_5b9a18 == 0 && (MenuFirstClickFix() || g_bSpeaking_5efd7c == 0)) {
            uint8_t **buttons = (uint8_t **)g_pMainMenuButtons_5b7fec;
            uint8_t *btn = buttons ? buttons[i] : nullptr;
            if (btn && btn[0x18] == 0) {
                CMainMenuButton_ProcessHoverAndClick(btn);
            }
        }

        // Animation update
        uint8_t **buttons = (uint8_t **)g_pMainMenuButtons_5b7fec;
        uint8_t *btn = buttons ? buttons[i] : nullptr;
        if (btn && btn[2] != 0) {
            int16_t arg = *(int16_t *)(btn + 4);
            char finished = CAnimatedSprite_AdvanceFrameFixedPoint(btn + 0x30, (int)arg);
            if (finished != 0) {
                uint8_t id = btn[0];
                *(int16_t *)(btn + 4) = 0;
                g_bMainMenuChoice_5bc4d0 = id;
            }
        }
    }
}

RE_REPLACE(0x509f10, Menu_UpdateButtons, "menu");

// ================================================================================================
// M035 part 1 (milestone I20, session 48): 0x004e4920, 0x004e4940, 0x004e4c80.
//
// Bodies re-verified line-by-line against decomp/strat_all.asm + Ghidra C this session; every
// external callee's convention checked at its call site (this pointer / PUSH order / RET n):
//   0x42d870 thiscall RET 0 returns next; 0x42cf50 thiscall(params,-1.0f,0) RET 0xc;
//   0x4578f0/0x457930 fastcall(ECX=filter,EDX=&layer)(+cur on stack, RET 4);
//   0x466590 thiscall(node,0) RET 4 returns next; 0x48ca40 fastcall(ECX=[0x5b7214],EDX=[0x5b7158]);
//   0x4ae010 thiscall(fort,0) RET 8; 0x4b0b70 thiscall(0) RET 4 returns this; 0x4b1080 RET 4;
//   0x504ed0 thiscall(0,str,flag,0xe) RET 0x10; 0x5220f0/0x5221c0 thiscall(cue) RET 4;
//   0x4e6350/0x4e6390/0x4e63c0 thiscall(byte/table) RET 4 (this = 0x5eefc8 / [0x574be0]);
//   0x4e19e0 fastcall one reg arg (this = 0x5b9cdc); the fire handlers in the table at 0x546a88
//   are thiscall(comp,(int8)[def+0x227],&def[0x214],0) RET 0xc (nothing adjusts ESP after).
// Callees are reached by address (RE_FUNC) so the STRAT_RE_DISABLE half keeps original code even
// for callees that are themselves hooked.
//
// Quirks reproduced deliberately (all seen in the asm):
//   - Mission_Restart: the free-fortress-list head [0x574cc0] is read BEFORE the 0x42d870 that
//     returns the viewed fortress to that list; 0x42cf50 gets the old head. The old VM pointer at
//     0x5bdeac is freed but not cleared until overwritten. SpawnParams +0x19..0x1b stay garbage.
//   - Hotkeys: nibble-wrap bugs (the JL after AND 0xF0 / AND 0xF can never be taken): numpad 8
//     maps high nibble 0x00 -> 0xF0, and numpad 4 with low nibble 0 ORs 0xFF into the byte. The
//     detail keys 0xBC/0xBE READ 0x544ea0/0x544ea4 but WRITE 0x544e98/0x544e9c. There is no NULL
//     check on the script-VM raw-key writes (*0x5bdeac + 0x1135..1138) nor on the *0x5bc1f8 /
//     *0x5bbe64 guards. The mode-3 net-input scan for 0x10 (0x4e5d9c..0x4e5daf) computes and
//     discards, so it is omitted.
// ================================================================================================

// ================================================================================================
// M035 part 2 (milestone I20, session 49): hooks 0x004e6350, 0x004e6390, 0x004e63c0,
// 0x004e6410, 0x004e6950, 0x004e6ba0, 0x004e6c70, 0x004e6e40, 0x004e6e60, 0x004e6ef0,
// 0x004e6fa0; 0x004e6940 is hooked since session 54: the function is 3 bytes
// (MOV EAX,[ECX]; RET, asm lines 298707-8) followed by 13 0x90 pad bytes before 0x004e6950
// (Ghidra read_memory 32 bytes), so the 5-byte JMP only overwrites the function plus 2 pad
// bytes and the 5-byte sig "8b01c39090" pins every patched byte (check_hooks padding rule).
// Deref_GetFirstDword is the real thiscall C function below; it is no longer an RE_FUNC macro.
//
// Bodies re-verified instruction-by-instruction against decomp/strat_all.asm this session
// (asm lines 298199..299285) + Ghidra C for 0x004e6410 (x87 dataflow). Conventions at the
// call sites:
//   0x442e30 CFortressComponent_ApplyDamage thiscall(comp,100.0f,attacker) RET 8, ST0 result
//     (0x004e66d0); 0x4ada30 FastMath_Cos stdcall RET 4 (0x004e6711/0x004e6721/0x004e675f/
//     0x004e676f); 0x5223c0 SoundSetChannelPos thiscall(channel,x,y,z,flag) RET 0x14
//     (0x004e67a6; msound.cpp rebuilds it, menu.cpp calls by address); 0x435de0 at 0x004e68b4 (Alt+9 down) /
//     0x435d00 at 0x004e68d6 (Alt+0 up), thiscall(fort) RET 0; 0x425510 thiscall with ECX = the ADDRESS
//     0x005fd494 RET 0 (0x004e6909); 0x425360 fastcall ECX=[0x005fe378], EDX=[0x005fe37c],
//     PUSH 0x005fd494, RET 4 (0x004e691f); 0x48c9e0 thiscall ECX=[0x005fd494] RET 0 (0x004e692a);
//   0x4e2b60 ClipCursorRects RET 0x10 (0x004e6b5e); 0x4e2a90 SaveBackgroundUnderCursor RET 0xc
//     (0x004e6b74); 0x428070 thiscall(sprite,surf,&rcScreen,&rcSave) RET 0xc (0x004e6b87);
//   0x428220 FixedToPixel thiscall RET 4 x4 (0x004e6a83/0x004e6a90/0x004e6b21/0x004e6b36);
//   0x4284d0 GetPixelPosition thiscall RET 4 (0x004e6aaa); vtable: IDDraw2+0x58
//   WaitForVerticalBlank(pDD,1,0) (0x004e6b03), ISurf+0x14 Blt flag 0x01000000, +0x60 IsLost
//   (0x004e6bef), +0x6c Restore (0x004e6bff); IAT [0x0060058c] EnterCriticalSection,
//   [0x006005a4] InterlockedExchange, [0x00600618] LeaveCriticalSection, [0x00600734]
//   ShowCursor; 0x5283d0 __ftol via Comp_Ftol; 0x5035f0/0x00503610/0x005038f0 thiscall RET 0;
//   0x503620 LoadFramesFromArchive thiscall(spr,a1,a2,a4,2,pageArg,0) RET 0x18 (0x004e6feb).
//   0x4e6950's tail CALL 0x004e6ba0 is the rebuilt CursorMgr_RestoreSavedBackground - same TU,
//   called by name (cursor.cpp precedent).
//
// Quirks reproduced deliberately (all seen in the asm):
//   - 0x004e6350 is exactly RawKeyNewPress() on k & 0xff; 0x004e6390 returns EAX = k & 0xff at
//     RET (callers ignore it) and clears five tables in order 4b8/5c0/0a0/1a0/3b8; 0x004e63c0
//     NEG/SBB/AND 0x80: buttons [mgr+0x158/159/15a] map to key-table bytes [1]/[2]/[4] = 0x80/0.
//   - Input_ProcessGroupAndCheatHotkeys: the group mask is the WORD at 0x00558e80 + key*2 read
//     through the key VK (0x30..0x39) - that region is float data in the image, the masks are
//     whatever it gives; Ctrl-held pass clears ~mask then, when bit 0 of the cleared value
//     survives, ORs mask BACK (0x004e6511..0x004e651d); the component load is guarded only by
//     a re-read count and still dereferences address 0x15c when it yields 0; Alt held with
//     [0x574b48] == 0 returns before everything, so it also skips the Ctrl+VK56 viewport
//     rebuild; the Alt+5 press result is computed and DISCARDED; ApplyDamage's attacker dword
//     is the stale ECX = (componentCount & 0xffffff00) | ownerPlayer byte; the kill test is
//     FCOMP 0.0 + FNSTSW AX + TEST AH,0x40 + JNZ (0x004e66d5..0x004e66e0, re-read this session)
//     -> TEST AH,0x40 = C3 only: kill ONLY when dmg == 0.0 or NaN (dmg < 0 sets C0, not C3, and
//     the loop continues at 0x004e66e2 INC EDI), then stores +0x3ec=0,
//     +0x3dc/+0x3e4/+0x3e0/+0x444=1 and BREAKS into the Alt+8 test; the two "position" args of
//     SoundSetChannelPos recompute cos(yaw-PI/2) and cos(yaw) a second time (x87 chain at
//     0x004e66e5..0x004e67a6, per Ghidra dataflow: x = comp.z*cos(y-q) + cos(y)*comp.x + posX,
//     y = fort.posY, z = cos(y)*comp.z + posZ - comp.x*cos(y-q)); Alt+8 gates on the POINTER
//     value [0x005b78d0] == 0 and subtracts the stored -5000.0 ([0x0053d76c]) from +0x1d68,
//     +0x1d70, +0x1d6c re-reading [0x005bde80] per field with no NULL checks.
//   - CursorMgr_UpdateDemoPlaybackCursor: runs only while g_bUseAltInputBuffer != 0; the
//     distance is sqrtl(ldx*ldx + (float)dy squared) in 80-bit, compared STRICTLY greater than
//     6.0f ([0x0053d770] = bytes 00 00 c0 40 per Ghidra read_memory) - NaN snaps to the target; the X step divides the
//     LENGTH by lenf, not dx (0x004e69cd FDIV - x drifts), ftol results wrap through MOVSX AX;
//     [0x005b7878] is stored even when the manager is NULL; the mouse-callback event buffer and
//     the rcScreen RECT share one stack region (0x004e6b41 LEA [ESP+0x28]), both uninitialized
//     when pfnMouseCallback == NULL; event.hWnd = mgr->[0x000] (hWndMain, NOT a vtable).
//   - CursorMgr_RestoreSavedBackground: a lost save-under surface is Restored and +0x94 cleared
//     WITHOUT a Blt this call; Blt(dst,&rcDst,save,&rcSrc,0x01000000,0) retried at most 16 times.
//   - CursorGallery: the slot count is read as a WORD (MOVSX for the maths, raw word store at
//     +0x00, -1 at +0x02); the sprite array allocation carries an int32 count header at
//     (pSprites - 4) and pSprites = base+4 is stored even when count < 1 (Init loop skipped);
//     Destruct runs the slot dtors last-to-first; AllocateCursorSlots/Construct return EAX =
//     ShowCursor(FALSE) / this; LoadAnimatedCursorSlot returns a value whose bits above AL are
//     the manager pointer (early exit, [0x00574be0] != 0), the pRates pointer (success), or the
//     loader's EAX unchanged (loader AL == 0xff failure); the page argument pushes the stale
//     high bytes of the slot-pointer ECX with the [0x005b7bd4] byte (0x004e6fcc).
//   - CursorGallery_SetCursorStyle: [0x005bb404] = 1 is stored BEFORE the [0x00574be0] test
//     (0x004e7047, both paths); the manager path's XOR AL,AL leaves the high bytes of the
//     0x004e2530 return; gallery style 3 remaps to slot 0 (0x004e70cd), out-of-range clears
//     +0x02/-1 and +0x1c only (0x004e7117), and an unloaded slot returns EAX = self | 0xff
//     (0x004e710f OR AL,0xff); NULL self returns a clean 0 (0x004e7124).
//   - CursorGallery_RenderSoftwareCursorAt: the frame right edge subtracts *pCurHotY, not
//     *pCurHotX (0x004e71ba reads [ESI+0x10]) - original bug kept; screen W/H are WORDs
//     (clamp 0x004e7162/0x004e7172, MOVSX in the clips); the page arg at 0x004e72d2 pushes
//     EDX with stale high bytes (top+h after the negative-top y clip, else MOVSX(screen height)).
//   - CursorGallery_RestoreCursorBackground: additional gate byte [0x005b7fe4] == 0; restores
//     pPrev2 when [0x005b7bd4] == 2 else pPrev; page byte pushed via EAX whose high bits are
//     provably 0 there (EAX = the NULL [0x00574be0], 0x004e7332).
// ================================================================================================

#pragma pack(push, 1)
// Raw-key bytes at the end of the 0x1284-byte script VM (0x005bdeac); the hotkey handler sets
// them on fresh presses of VK 0x20/0x01/0x1B/0x08 (0x004e5575..0x004e559f region).
struct SScriptVMRawKeys {
    uint8_t pad_0000[0x1135];
    uint8_t rawSpace_1135;      // 0x1135: VK 0x20
    uint8_t rawLButton_1136;    // 0x1136: VK 0x01
    uint8_t rawEscape_1137;     // 0x1137: VK 0x1B
    uint8_t rawBackspace_1138;  // 0x1138: VK 0x08
};

// Fortress spawn parameter block of Mission_Restart (0x004e4c1c..0x004e4c63) -> CFortress_InitFromSpawn
// (0x0042cf50): mission_spawn.h, inside this pack(1) block as before (work log 11.72; f14 = spawnType,
// zero1c = aiScript1c).
#include "mission_spawn.h"

// Minimal views of the pointer globals the hotkey handler dereferences (object interiors stay
// unnamed until their own milestones name them from asm).
struct ScreenView5bbe64 {       // *(void **)0x005bbe64: screen/menu state
    uint8_t b00, b01, b02;      // b01 = screen active (guards + Esc open)
    uint8_t pad_03[0x7d];
    uint32_t field080;          // +0x80: cleared when the Esc menu opens
};
struct FlagsView5bda78 {        // *(void **)0x005bda78: small flag block
    uint8_t b00, b01, b02, b03, b04, b05;
};
struct ObjView5b78dc {          // *(void **)0x005b78dc: two counters cleared by the Esc menu
    uint8_t pad_00[0x20];
    uint32_t f20, f24;
};
struct GameModeStateView5b78d0 {// *(void **)0x005b78d0 (scenevis.cpp: ((GameModeStateView5b78d0 *)g_pGameModeState_5b78d0),
                                // byte +0x16 read at 0x004daad5)
    uint8_t pad_00[0x16];
    uint8_t b16;                // +0x16: MP mode gate for F5 / Esc
    uint8_t b17;                // +0x17: set by Esc in MP mode
};
struct TacMapView5bc1f8 {       // *(void **)0x005bc1f8 (savegame.h: g_pWorldTerrain)
    uint8_t b00, b01;           // b01 != 0 blocks the hotkey handler outside MP mode
};
struct ModalGate573bbc {        // *(void **)0x00573bbc: modal dialog gate
    uint8_t pad_00[0xa0];
    int32_t active0a0;          // +0xa0 != 0: only Esc is handled this frame
    int32_t flag0a4;            // +0xa4: state 0 of 0x004e9550 stores 1 here (0x004e9ce3, session 55)
};
static_assert(offsetof(ModalGate573bbc, flag0a4) == 0xa4, "573bbc a4");

// Mouse-cursor gallery (0x004e6e40/0x004e6e60/0x004e6ef0/0x004e6fa0 field accesses, session 49
// asm). The sprite array at +0x18 is one Mem_Alloc block of nCount*0x60+4 bytes: int32 count
// header at +0x00, slots from +0x04; the stored pointer is (block + 4).
struct CMouseCursorGallery {
    int16_t nCount;                   // +0x00: slot count (WORD store, 0x004e6efe)
    int16_t nActive;                  // +0x02: active slot, -1 = none (0x004e6f0a)
    int16_t *pHotX;                   // +0x04: nCount words (0x004e6f58)
    int16_t *pHotY;                   // +0x08: nCount words (0x004e6f6b)
    int16_t *pCurHotX;                // +0x0c: -> pHotX[nActive] (stored 0x004e70fc, deref 0x004e719c)
    int16_t *pCurHotY;                // +0x10: -> pHotY[nActive] (stored 0x004e7104, deref 0x004e718f/0x004e71ba)
    int32_t *pRates;                  // +0x14: nCount dwords (0x004e6f77); 0x100 written per slot
    CAnimatedSprite *pSprites;        // +0x18: nCount 0x60-byte slots
    CAnimatedSprite *pCur;            // +0x1c: active sprite (stored 0x004e70f7; gates 0x004e717b/0x004e7345)
    CAnimatedSprite *pPrev;           // +0x20: drawn one call ago (0x004e72fd; restore 0x004e7345)
    CAnimatedSprite *pPrev2;          // +0x24: drawn two calls ago (0x004e72f9; restore 0x004e732b)
};
#pragma pack(pop)

static_assert(offsetof(SScriptVMRawKeys, rawSpace_1135)     == 0x1135, "vm raw 1135");
static_assert(offsetof(SScriptVMRawKeys, rawBackspace_1138) == 0x1138, "vm raw 1138");
static_assert(offsetof(ScreenView5bbe64, b01)      == 0x01, "64 b01");
static_assert(offsetof(ScreenView5bbe64, field080) == 0x80, "64 80");
static_assert(offsetof(FlagsView5bda78, b03)       == 0x03, "78 b03");
static_assert(offsetof(ObjView5b78dc, f20)         == 0x20, "dc f20");
static_assert(offsetof(GameModeStateView5b78d0, b16) == 0x16, "d0 b16");
static_assert(offsetof(GameModeStateView5b78d0, b17) == 0x17, "d0 b17");
static_assert(offsetof(TacMapView5bc1f8, b01)      == 0x01, "f8 b01");
static_assert(offsetof(ModalGate573bbc, active0a0) == 0xa0, "bc a0");
static_assert(offsetof(CMouseCursorGallery, nCount)   == 0x00, "gal 00");
static_assert(offsetof(CMouseCursorGallery, nActive)  == 0x02, "gal 02");
static_assert(offsetof(CMouseCursorGallery, pHotX)    == 0x04, "gal 04");
static_assert(offsetof(CMouseCursorGallery, pHotY)    == 0x08, "gal 08");
static_assert(offsetof(CMouseCursorGallery, pCurHotX) == 0x0c, "gal 0c");
static_assert(offsetof(CMouseCursorGallery, pCurHotY) == 0x10, "gal 10");
static_assert(offsetof(CMouseCursorGallery, pRates)   == 0x14, "gal 14");
static_assert(offsetof(CMouseCursorGallery, pSprites) == 0x18, "gal 18");
static_assert(offsetof(CMouseCursorGallery, pCur)     == 0x1c, "gal 1c");
static_assert(offsetof(CMouseCursorGallery, pPrev)    == 0x20, "gal 20");
static_assert(offsetof(CMouseCursorGallery, pPrev2)   == 0x24, "gal 24");
static_assert(sizeof(CMouseCursorGallery) == 0x28, "gal size");

// ---- globals (addresses seen in the asm of 0x004e4940 / 0x004e4c80 this session; names without
// a shared-header entry get the house g_<meaning>_<addr> form) ----

// ---- M035 part 2 globals (seen in the asm of 0x004e6410/0x004e6950/0x004e6c70/0x004e6fa0
// this session) ----
                                      // code [EBX*2+0x558e80] (0x004e64f4); the region holds
                                      // float data in the image - masks are whatever it gives


// .rdata float constants (values read from the image via Ghidra this session)

typedef int16_t (__stdcall *GetAsyncKeyStateFn)(int nVirtKey);
#define g_fnGetAsyncKeyState    GetAsyncKeyState // IAT slot (CALL ESI)

// ---- original callees, by address (conventions verified this session; see header block) ----
#define CFortress_Shutdown      RE_FUNC(CFortress *(__thiscall *)(CFortress *), 0x0042d870)
#define CFortress_InitFromSpawn RE_FUNC(void (__thiscall *)(CFortress *, MissionSpawnParams *, float, int), 0x0042cf50)
#define CFortress_TogglePower   RE_FUNC(void (__thiscall *)(CFortress *), 0x0043c690)
#define Footprint_DumpTxt       RE_FUNC(void (__cdecl *)(void), 0x0043cff0)
#define WorldEditor_Enter       RE_FUNC(void (__cdecl *)(void), 0x0044fdf0)
// H1 (2026-11-13): renamed from WorldEditor_FirstObj / WorldEditor_NextObj to the
// canonical layer-walk names (0x004578f0/0x00457930, rebuilt in world_editor.cpp).
#define WorldEditor_GetFirstObjectInLayers RE_FUNC(CEditorPlacedObject *(__fastcall *)(int filter, int *layer), 0x004578f0)
#define WorldEditor_GetNextObjectInLayers  RE_FUNC(CEditorPlacedObject *(__fastcall *)(int filter, int *layer, CEditorPlacedObject *cur), 0x00457930)
#define Proj_DeactivateAndReturnToPool RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int32_t), 0x00466590)
#define UiTree_DeselectTree     RE_FUNC(void (__thiscall *)(void *, int), 0x00481220)
#define UiTree_UpdateChildren   RE_FUNC(void (__thiscall *)(void *), 0x00481db0)
#define UiTree_ResetSelGlobals  RE_FUNC(void (__cdecl *)(void), 0x00488aa0)
#define UiTree_InitAll          RE_FUNC(void (__cdecl *)(void), 0x00488d90)
#define UiTree_ShutdownAll      RE_FUNC(void (__cdecl *)(void), 0x00489ad0)
// 0x0048ca40 REBUILT in world.cpp (I89 chunk 6): alias -> prototype, the call at :468 binds to the body.
void __attribute__((fastcall)) Viewport_UpdateMain3D(int32_t layoutIdx, int32_t forceFull);
// canonical name per reply M050; REBUILT in explore.cpp (I36 chunk 10) - the patched VA
// runs the C version (cdecl RET 0).
#define Explore_SelectAllPlayerComponents  RE_FUNC(void (__cdecl *)(void), 0x004a6b30)
#define Explore_LoadUnitData    RE_FUNC(void (__cdecl *)(void), 0x004a7040)
#define CCameraController_OnFortressDestroyed RE_FUNC(void (__thiscall *)(CCameraController *, CFortress *, int), 0x004ae010)
#define CameraController_CycleNextFortress   RE_FUNC(void (__thiscall *)(CCameraController *), 0x004ae180)
#define CameraController_ReturnHome          RE_FUNC(void (__thiscall *)(CCameraController *), 0x004ae1c0)
#define CameraController_TogglePreset        RE_FUNC(void (__thiscall *)(CCameraController *), 0x004ae1f0)
#define CameraController_ToggleFlag98        RE_FUNC(void (__thiscall *)(CCameraController *), 0x004b0170)
#define CScriptVM_ctor          RE_FUNC(SScriptVMRawKeys *(__thiscall *)(void *, int), 0x004b0b70)
#define CScriptVM_dtor          RE_FUNC(void (__thiscall *)(void *), 0x004b1020)
#define CScriptVM_SetEntryPoint RE_FUNC(void (__thiscall *)(void *, int), 0x004b1080)
#define CScriptVM_ExecuteSlice  RE_FUNC(void (__thiscall *)(void *), 0x004b10a0)
#define Mission_LoadMissionScriptFile RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba480)
#define Mission_LoadAIScriptFile      RE_FUNC(int32_t (__attribute__((thiscall)) *)(const char *), 0x004ba830)
#define Mouse_FlushEvents       RE_FUNC(int (__cdecl *)(void), 0x004e19e0)   // 0x004e19e0 is __cdecl(void) returning int
#define CJoystickInput_PollJoystickState RE_FUNC(void (__thiscall *)(CJoystickInput *), 0x004e3ce0)
#define CInputMapper_WasKeyPressed  RE_FUNC(uint32_t (__fastcall *)(uint8_t, int), 0x004e4780)
#define CInputMapper_IsKeyDown      RE_FUNC(uint32_t (__fastcall *)(uint8_t, int), 0x004e48e0)
// The four part-2 callees declared in the part-1 header are now rebuilt below in this TU; the
// call sites (HotkeyPressed, Input_ProcessGameHotkeys) call the C++ functions directly
// (cursor.cpp precedent for same-TU hooks).
int __attribute__((thiscall)) Input_IsRawKeyPressed(void *self, unsigned int k);
int __attribute__((thiscall)) Input_ClearRawKeyState(void *self, unsigned int k);
int __attribute__((thiscall)) CursorMgr_SyncMouseButtonsToKeyTable(CSoftwareCursorManager *self, uint8_t *pKeyTable);
void __cdecl Input_ProcessGroupAndCheatHotkeys(void);
#define CFileDialogScreen_Construct         RE_FUNC(void *(__thiscall *)(void *, int, const char *, int, int), 0x00504ed0)
#define TacMap_ResetFog         RE_FUNC(void (__thiscall *)(void *), 0x0050ca80)
#define Stats_ResetCounters     RE_FUNC(void (__thiscall *)(void *), 0x0051bc20)
#define SoundPlayChannel         RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005220f0)   // RET 4
#define SoundAccumChannel      RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x005221c0)   // RET 4
#define Strat_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)

// ---- M035 part 2 callees, by address (conventions verified this session; see header block) ----
#define CFortressComponent_ApplyDamage RE_FUNC(long double (__thiscall *)(CFortressComponent *, float, uint32_t), 0x00442e30) // RET 8; ST0 stays 80-bit (FCOMP at 0x004e66d5 compares it as-is)
#define SoundSetChannelPos      RE_FUNC(void (__thiscall *)(void *, int32_t, float, float, float, int32_t), 0x005223c0) // RET 0x14
#define CFortress_UpgradeFloatstone   RE_FUNC(void (__thiscall *)(CFortress *), 0x00435d00) // RET 0
#define CFortress_DowngradeFloatstone RE_FUNC(void (__thiscall *)(CFortress *), 0x00435de0) // RET 0
// 0x004e6940 Deref_GetFirstDword is rebuilt below (RE_REPLACE_SIG row), not a RE_FUNC macro.
#define Stratosphere_ReleaseD3DViewport RE_FUNC(void (__thiscall *)(void *), 0x00425510) // RET 0
#define Stratosphere_CreateD3DViewport  RE_FUNC(void (__fastcall *)(int32_t, int32_t, void *), 0x00425360) // RET 4
// REBUILT at I89 chunk 5 (world.cpp, 0x0048c9e0): the RE_FUNC alias becomes a
// prototype; calls link to the rebuilt body directly.
void __attribute__((thiscall)) Viewport_SetRenderTargetSurface(void *surface); // RET 0 (bare RET)
#define CAnimatedSprite_Init    RE_FUNC(void (__thiscall *)(CAnimatedSprite *), 0x005035f0) // RET 0
// M127d-4: 0x00503610 is NOT a function: its 5 bytes are E9 DB 02 00 00 = JMP 0x005038f0
// (asm.py dump 2026-11-15) - the second-entry thunk of CAnimatedSprite_ReleaseAllFrames
// (0x005038f0, rebuilt + RE_REPLACE_SIG'd in sprite.cpp:579). The old CAnimatedSprite_dtor
// RE_FUNC(0x00503610) macro is gone; the call sites use CAnimatedSprite_ReleaseAllFrames.
#define CAnimatedSprite_ReleaseAllFrames RE_FUNC(void (__thiscall *)(CAnimatedSprite *), 0x005038f0) // RET 0
#define CAnimatedSprite_LoadFramesFromArchive RE_FUNC(int (__thiscall *)(CAnimatedSprite *, uint32_t, uint32_t, uint32_t, int, int, int), 0x00503620) // RET 0x18
#define CAnimatedSprite_BlitWithBackground RE_FUNC(void (__thiscall *)(CAnimatedSprite *, void *, uint32_t), 0x005039c0) // RET 8 (sprite.h:45; call site 0x004e72d2/3 PUSH page,surf; ECX=cur)
#define CAnimatedSprite_RestoreBackground RE_FUNC(void (__thiscall *)(CAnimatedSprite *, void *, uint32_t), 0x00503cb0) // RET 8 (fnctx 0x00503cb0; call site 0x004e733c/53 PUSH page,surf)
#define CSoftwareCursorManager_SetActiveCursorSprite RE_FUNC(int (__thiscall *)(CSoftwareCursorManager *, void *), 0x004e2530) // RET 4; rebuilt in cursor.cpp (RE_REPLACE_SIG row), called via RE_FUNC so the A/B half stays faithful

// 0x004e4920: ECX = chain head (no list global is read), RET 0. Walks one projectile/effect
// chain, deactivating every node: p = 0x00466590(p, 0) (returns the next node) until NULL.
// savegame.cpp (0x004c6800 hot reload) calls it for the three lists 0x005acc40/0x005acc08/
// 0x005acbd8 after zeroing 0x005b1220/24/28 - the same order Mission_Restart uses below.
void __fastcall Projectile_DestroyChain(void *first)
{
    CProjectileOrEffect *p = (CProjectileOrEffect *)first;
    while (p != 0)
        p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0);
}

// 0x004e4940: __cdecl(void), RET 0, 828 bytes. Restarts the current mission: return all
// fortresses to the free list, reset every world-editor placed object (filter 2) from its
// template, clear the view/UI/net globals, rebuild the HUD trees and tactical fog, empty the
// three projectile lists, free + rebuild the 0x1284-byte script VM (entries 0 and 1 executed,
// entry 2 armed), and in multiplayer respawn the viewed fortress from the free list head.
// RE_SELFTEST_SKIP(0x004e4940): (136i s386, form fixed s423) the body runs sprintf 0x00528320 into the
// mission-name buffer 0x005bbd60 and then 0x004ba480/0x004ba830 LOAD SCRIPT FILES FROM
// DISK (mission/single/multi .scr + fortai) and executes them (CScriptVM_ExecuteSlice x2);
// it also rewrites the whole game state (fortress list walk, world-editor object reset
// over tables 0x0058b194/0x0058bec8, new 0x1284 VM, camera-controller respawn). Nothing
// of that runs in the no-CRT-startup self-test child: needs an in-game A/B on a real map.
void __cdecl Mission_Restart(void)
{
    // return every active fortress (0x0042d870 returns the next one); +0x1f8 zeroed first
    CFortress *f = g_pEntityListHead_574c80;
    while (f != 0) {
        f->field1f8 = 0;
        f = CFortress_Shutdown(f);
    }

    // reset every world-editor placed object (filter 2) from its template
    int layer;
    CEditorPlacedObject *o = WorldEditor_GetFirstObjectInLayers(2, &layer);
    while (o != 0) {
        float v = o->template1d0->f04;              // FLD / FST / FSTP
        o->f170 = v;
        o->f16c = v;
        o->i174 = (int32_t)o->template1d0->b08;     // MOVSX byte
        for (int i = 0; i < 4; i++)                 // template +0x0c..+0x18 -> obj +0x19c..
            o->dw19c[i] = o->template1d0->dw0c[i];
        int32_t idx = *(const int32_t *)((uintptr_t)0x0058b194 + (uint32_t)o->record154 * 28u);
        if (g_574b48 != 0)
            o->value168 = *(const uint32_t *)((uintptr_t)0x0058bec8 + (uint32_t)idx * 4u);
        else
            o->value168 = *(const uint32_t *)((uintptr_t)0x00549f78 + (uint32_t)idx * 4u);
        o->field090 = 0;
        o->flag0d4 = 0;
        o->flag0d5 = 0;
        o->field0d8 = 0;
        o->field0dc = 0;
        for (int i = 0; i < 0x11; i++)              // REP STOSD, 17 dwords at +0xe4
            o->clear0e4[i] = 0;
        o = WorldEditor_GetNextObjectInLayers(2, &layer, o);
    }

    g_5b89bc = 0;
    g_5b7e40 = 1000;
    g_5b9e5c = 1;
    if (g_GameStats_5bc4a8 != 0)
        Stats_ResetCounters(g_GameStats_5bc4a8);

    // ECX/EDX are loaded with these two globals right before CALL 0x0048ca40 (0x004e4a75/81)
    int32_t vpEcx = g_5b7214;
    int32_t vpEdx = g_MapViewActive_5b7158;
    g_544e98 = g_544ea0;
    g_574b40 = 0;
    g_bUseAltInputBuffer = 0;                        // net/replayed input off (0x004e4a8d)
    g_5b7198 = 0;
    g_dwMapView_5b7194 = 0;
    g_544e9c = g_544ea4;
    Viewport_UpdateMain3D(vpEcx, vpEdx);
    UiTree_ShutdownAll();
    UiTree_InitAll();
    TacMap_ResetFog(g_pWorldTerrain_5bc1f8);         // 0x0050ca80, this = [0x005bc1f8]
    g_5b1220 = 0;
    g_5b1224 = 0;
    g_5b1228 = 0;

    // the three projectile lists, one chain at a time (as Projectile_DestroyChain, inline)
    CProjectileOrEffect *p = g_pObjListA_5acc40;
    while (p != 0)
        p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0);
    p = g_pObjListB_5acc08;
    while (p != 0)
        p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0);
    p = g_pObjListC_5acbd8;
    while (p != 0)
        p = (CProjectileOrEffect *)Proj_DeactivateAndReturnToPool(p, 0);

    // destroy the old script VM (global not cleared here; overwritten below)
    SScriptVMRawKeys *oldVm = g_MissionScriptVM_5bdeac ? (SScriptVMRawKeys *)g_MissionScriptVM_5bdeac : 0;
    if (oldVm != 0) {
        CScriptVM_dtor(oldVm);
        Mem_Free(oldVm);
    }

    const char *fmt = g_IsSinglePlayerCustom_574b34 ? kStrFmtSingle   // "single%d"
                          : g_IsMultiplayer_574b38 ? kStrFmtMulti     // "multi%d"
                                             : kStrFmtMission; // "mission%d"
    Strat_sprintf(g_MissionFileNameBuf_5bbd60, fmt, g_MissionNumber_574b30);
    Mission_LoadMissionScriptFile(g_MissionFileNameBuf_5bbd60);
    Mission_LoadAIScriptFile(kStrFortai);

    void *mem = Mem_Alloc(0x1284);
    SScriptVMRawKeys *vm = 0;
    if (mem != 0)
        vm = CScriptVM_ctor(mem, 0);                 // ctor returns this (EAX -> 0x005bdeac)
    g_MissionScriptVM_5bdeac = vm;
    CScriptVM_SetEntryPoint(vm, 0);
    CScriptVM_ExecuteSlice(vm);
    CScriptVM_SetEntryPoint(vm, 1);
    CScriptVM_ExecuteSlice(vm);
    CScriptVM_SetEntryPoint(vm, 2);

    if (g_bMultiplayerMode_5b8868 != 0) {
        MissionSpawnParams sp;
        CCameraController *cam = ((CCameraController *)g_pCameraController_5bde80); // EAX cached for the reads below (asm)
        sp.name = kStrWinss_56c66c;            // "winss"
        sp.aiScript1c = 0;
        sp.spawnType = 0x3fd7ef01u;
        CFortress *freeHead = g_FortressFreeList;      // read BEFORE 0x0042d870 runs (ESI)
        sp.posX = cam->targetFortress->posX;
        sp.posZ = cam->targetFortress->posZ;
        sp.heading = cam->targetFortress->heading;
        sp.team = cam->targetFortress->team;
        sp.ownerId = cam->targetFortress->ownerId;
        cam->targetFortress->field1f8 = 0;
        CFortress_Shutdown(((CCameraController *)g_pCameraController_5bde80)->targetFortress);
        CFortress_InitFromSpawn(freeHead, &sp, -1.0f, 0); // PUSH 0 / 0xbf800000 / &sp
    }
}

// ---- helpers for 0x004e4c80 (each one is an inlined pattern of the original) ----


// "action k newly pressed": net/replay mode compares the current and previous 4-slot buffers,
// otherwise the original calls 0x004e6350 (Input_IsRawKeyPressed) with the MAPPED key.
static bool HotkeyPressed(uint8_t k)
{
    if (g_bUseAltInputBuffer != 0) {
        for (int i = 0; i < 4; i++) {
            if (g_AltInputFrameCurr[i] == k && g_AltInputFramePrev[i] != k)
                return true;
        }
        return false;
    }
    return Input_IsRawKeyPressed(g_pKeyHookMgr_5eefc8, g_ActiveKeymap[k]) != 0;
}

// "action k held": net/replay mode scans the live 4-slot buffer, otherwise the mapped table.
static bool HotkeyHeld(uint8_t k)
{
    if (g_bUseAltInputBuffer != 0) {
        for (int i = 0; i < 4; i++) {
            if (g_AltInputLive[i] == k)
                return true;
        }
        return false;
    }
    return g_MappedKeyStateTable[k] != 0;
}

// joystick button newly pressed (cur +0x0c vs prev +0x08 of the CJoystickInput at 0x005eee30)
static bool JoyButtonPressed(uint32_t mask)
{
    return ((*(CJoystickInput *)&g_JoystickInputObj).dwCurrentState & mask) != 0 &&
           ((*(CJoystickInput *)&g_JoystickInputObj).dwPrevState & mask) == 0;
}

// inlined copy of 0x004e6350's test on a RAW key code (script-VM raw-key block)
static bool RawKeyNewPress(uint8_t k)
{
    return (g_KeyPrev_5ee5c0[k] == 0 || g_KeyAccPrev_5ee4b8[k] != 0) &&
           g_KeyCur_5ee1a0[k] != 0;
}

static void PlayUiClick(void)
{
    SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);
}

// new file dialog (0x530 bytes) into 0x005b7a80 (0x004e50ee..0x004e5114)
static void OpenNewFileDialog(const char *arg, int flag)
{
    void *mem = Mem_Alloc(0x530);
    if (mem != 0)
        g_pFileDialog = CFileDialogScreen_Construct(mem, 0, arg, flag, 0xe);
    else
        g_pFileDialog = 0;
}

// shared tail of the two Esc handlers (0x004e5973.. and 0x004e62d5..)
static void OpenEscMenuShared(void)
{
    PlayUiClick();
    ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b01 = 1;
    ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b03 = 0x0a;
    ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b05 = 1;
    g_pScreen5bbe64->field080 = 0;
    ObjView5b78dc *m = ((ObjView5b78dc *)g_pCursorGallery_5b78dc);
    m->f20 = 0;
    m->f24 = 0;
    Mouse_FlushEvents();
    g_pScreen5bbe64->b01 = 1;
    g_pScreen5bbe64->b02 = 0;
}

// fire handler entry of the table at 0x00546a88: thiscall(comp, int, void *, int), RET 0xc
typedef void (__thiscall *FireFn_t)(CFortressComponent *, int, void *, int);

// 0x004e5733..0x004e58b4: fire one component of the Space (fire-selected) loop
static void FireSelectedComponent(CFortressComponent *c)
{
    if (((uint8_t)c->selectionFlags & 3) == 0)   // low byte of +0x15c: any bit 0/1 set
        return;
    if (((uint8_t)c->stateFlags & 1) == 0)       // +0x438 behaviour-active bit
        return;
    CComponentDef *d = c->def;
    if ((d->flags0e4 & 0xc00000u) != 0xc00000u)
        return;
    // FCOMP + TEST AH,0x41: take the shotEnergy threshold only when strictly greater
    // (unordered/NaN takes the +0x554 path, as in the asm)
    float thr = (d->energyGate1b4 > g_fZero_53d764) ? c->shotEnergy : c->unk554;
    if (!(c->energy >= thr))                     // TEST AH,1: below or unordered -> skip
        return;
    if (!(c->unk590 >= c->unk58c))
        return;
    if (d->fireFnIndex != 0) {
        CComponentDef *d2 = c->def;              // def re-loaded here (asm)
        c->curSlot = 7;                          // slot 7 is what +0x1d4 gets pointed at
        c->slotData = (BehaviorWord *)&c->slotBlock[7][0];
        FireFn_t fn = ((const FireFn_t *)g_ComponentFireFnTable_546a88)[(int32_t)d2->fireFnIndex]; // MOVSX
        fn(c, (int32_t)d2->fireFnArg, (void *)d2->fireData214, 0);
    }
    // x87: x = 590 - 58c; t = __ftol(x) (low dword of the int64); 590 = (float)(x - t)
    long double x = (long double)c->unk590 - (long double)c->unk58c;
    int32_t t = Comp_Ftol(x);
    c->unk590 = (float)(x - (long double)t);
}

// 0x004e6195..0x004e62a7: camera mode 1, raise/lower the value of the viewed fortress' hex
static void HexValueHotkeys(void)
{
    if (g_574b48 == 0)
        return;
    int32_t x = g_hexCursorX_5b9a30;
    if (x < 0 || x >= 0x20)
        return;
    int32_t y = g_hexCursorY_5b9a34;
    if (y < 0 || y >= 0x20)
        return;
    CFortress *f = ((CCameraController *)g_pCameraController_5bde80)->targetFortress;
    uint32_t cell = f->hexFlags[x][y];
    if ((cell & 0x10000u) == 0)
        return;
    int32_t v = (int32_t)(cell & 0xffffu);
    int32_t step = HotkeyHeld(0x10) ? 0x64 : 0x0a;
    if (HotkeyHeld(0x31)) {
        v -= step;
        if (v <= 0)
            v = 0;
    }
    if (HotkeyHeld(0x32)) {
        v += step;
        if (v >= 0x10000)
            v = 0xffff;
    }
    f->hexFlags[x][y] = (f->hexFlags[x][y] & 0xffff0000u) + (uint32_t)v;
}

static inline uint8_t *FootprintFlagsAt(int32_t i)   // 0x00548679 + 2*i
{
    return (uint8_t *)(uintptr_t)(0x00548678u + 1u + (uint32_t)i * 2u);
}
static inline uint8_t *FootprintNibblesAt(int32_t i) // 0x00548678 + 2*i
{
    return (uint8_t *)(uintptr_t)(0x00548678u + (uint32_t)i * 2u);
}

// 0x004e5d90..0x004e6194: camera mode 3, footprint editor keys (debug mode only)
static void FootprintEditorHotkeys(void)
{
    if (g_574b48 == 0)
        return;
    // the original also scans the net buffer for 0x10 here (0x004e5d9c..0x004e5daf) and
    // discards the result - omitted, it has no side effect.
    if (HotkeyPressed(0x31))
        CameraController_ToggleFlag98(((CCameraController *)g_pCameraController_5bde80));
    if (((CCameraController *)g_pCameraController_5bde80)->field98 == 0)
        return;

    // unit id of the active build slot; the camera global is re-read at each step (asm)
    int32_t unit = ((const int32_t *)&((CCameraController *)g_pCameraController_5bde80)->buildSlotIds[0])[
                       ((CCameraController *)g_pCameraController_5bde80)->activeBuildSlot];
    uint32_t off = (uint32_t)unit * 0x268u;
    int8_t b = *(const int8_t *)(uintptr_t)(0x00576bb1u + off);
    int32_t first;
    if (b != 0 && ((CCameraController *)g_pCameraController_5bde80)->fielde0 != 0) {
        int32_t k = *(const int16_t *)(uintptr_t)(0x00549218u + (uint32_t)(int32_t)b * 4u);
        first = *(const int16_t *)(uintptr_t)(0x00576740u + (uint32_t)k * 2u);
    } else {
        int32_t k = *(const int16_t *)(uintptr_t)(0x005769bcu + off);
        first = *(const int16_t *)(uintptr_t)(0x00576740u + (uint32_t)k * 2u);
    }
    int32_t end = first;
    const uint8_t *fp = FootprintFlagsAt(first);
    if (*fp != 0) {
        do {
            fp += 2;
            end++;
        } while (*fp != 0);
    }

    if (((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 < first)
        ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 = first;
    if (((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 >= end)
        ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 = end - 1;

    if (HotkeyPressed(0x32)) {
        int32_t v = ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 - 1;
        if (v < first)
            v = end - 1;
        ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 = v;
    }
    if (HotkeyPressed(0x33)) {
        int32_t v = ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 + 1;
        if (v >= end)
            v = first;
        ((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0 = v;
    }
    if (HotkeyPressed(0x34))
        *FootprintFlagsAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0) ^= 0x40;
    if (HotkeyPressed(0x35))
        ((CCameraController *)g_pCameraController_5bde80)->fielde0 ^= 1;

    int32_t step = CInputMapper_IsKeyDown(0x10, 1) ? 8 : 1;   // NEG AL / SBB / AND 7 / INC

    if (CInputMapper_WasKeyPressed(0x36, 1)) {
        uint8_t *q = FootprintFlagsAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        uint32_t v = *q;
        uint32_t fl = v & 0x40;
        int32_t n = (int32_t)(v & 0x3f);
        if (n > step)
            n -= step;
        else
            n = 0x3f;
        *q = (uint8_t)((uint8_t)n | (uint8_t)fl);
    }
    if (CInputMapper_WasKeyPressed(0x37, 1)) {
        uint8_t *q = FootprintFlagsAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        uint32_t v = *q;
        uint32_t fl = v & 0x40;
        int32_t n = (int32_t)(v & 0x3f) + step;
        if (n > 0x3f)
            n = 1;
        *q = (uint8_t)((uint8_t)n | (uint8_t)fl);
    }
    if (CInputMapper_WasKeyPressed(0x68, 1)) {
        // original: AND EAX,0xF0 / JL (never taken) / SUB EAX,0x10 -> high nibble 0x00 -> 0xF0
        uint8_t *q = FootprintNibblesAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        int32_t hi = (int32_t)(*q & 0xf0) - 0x10;
        *q = (uint8_t)((*q & 0x0f) | (uint8_t)hi);
    }
    if (CInputMapper_WasKeyPressed(0x62, 1)) {
        uint8_t *q = FootprintNibblesAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        int32_t hi = (int32_t)(*q & 0xf0);
        if (hi < 0xf0)
            hi += 0x10;
        *q = (uint8_t)((*q & 0x0f) | (uint8_t)hi);
    }
    if (CInputMapper_WasKeyPressed(0x64, 1)) {
        // original: AND EAX,0xF / JL (never taken) / DEC EAX -> low nibble 0 gives 0xFF in the
        // truncated value, which is then OR-ed into the byte.
        uint8_t *q = FootprintNibblesAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        int32_t lo = (int32_t)(*q & 0x0f) - 1;
        *q = (uint8_t)((*q & 0xf0) | (uint8_t)lo);
    }
    if (CInputMapper_WasKeyPressed(0x66, 1)) {
        uint8_t *q = FootprintNibblesAt(((CCameraController *)g_pCameraController_5bde80)->footprintIndex_a0);
        int32_t lo = (int32_t)(*q & 0x0f);
        if (lo < 0x0f)
            lo++;
        *q = (uint8_t)((*q & 0xf0) | (uint8_t)lo);
    }
}

// 0x004e4c80: __cdecl(void), RET 0, 5831 bytes. Per-frame in-game hotkey handler: rebuilds the
// action->down table (mapped[k] = raw[remap[k]]), syncs the mouse-button bytes into it, rolls the
// net input history, polls the joystick, then: modal gate, tactical-map/screen gate (single
// player), Alt = debug keys / Ctrl = skip / else normal F1-F8 + script raw keys, no-fortress Esc
// gate, R power, Alt+T/Alt+J debug toggles, Space fire-all, Esc menu, Ctrl+A select all, H camera
// preset, detail (+,- with Ctrl halving), zoom (0xBD/0xBB), then the camera-mode switch
// (0 = group/cheat hotkeys, 1 = hex value editor, 3 = footprint editor). Action codes are VKs
// through the remap table: 0x70-0x77 = F1-F8, 0x1B Esc, 0x20 Space, 0x12 Alt, 0x11 Ctrl.
void __cdecl Input_ProcessGameHotkeys(void)
{
    for (int i = 0; i < 256; i++)
        g_MappedKeyStateTable[i] = g_KeyCur_5ee1a0[g_ActiveKeymap[i]];
    if (g_pSoftwareCursorManager != 0)
        CursorMgr_SyncMouseButtonsToKeyTable(g_pSoftwareCursorManager, g_MappedKeyStateTable);

    if (g_bUseAltInputBuffer != 0) {
        for (int i = 0; i < 4; i++) {
            uint8_t cur = g_AltInputFrameCurr[i];
            uint8_t held = g_AltInputLive[i];
            g_AltInputFramePrev[i] = cur;
            g_AltInputFrameCurr[i] = held;
        }
    }
    CJoystickInput_PollJoystickState((CJoystickInput *)&g_JoystickInputObj); // &slot (uint8_t lvalue) -> object view

    // modal object at 0x00573bbc: only Esc is handled, then return
    ModalGate573bbc *modal = g_pModal573bbc;
    if (modal != 0 && modal->active0a0 != 0) {
        bool esc = HotkeyPressed(0x1b);
        modal = g_pModal573bbc;
        if (esc)
            modal->active0a0 = 0;
        return;
    }

    if (g_bMultiplayerMode_5b8868 == 0) {
        if (((const TacMapView5bc1f8 *)g_pWorldTerrain_5bc1f8)->b01 != 0)
            return;
        if (g_pScreen5bbe64->b01 != 0)
            return;
    }

    if (HotkeyHeld(0x12)) {
        // 0x004e52ee: debug keys (need g_574b48; none of them run in a net session)
        if (g_574b48 != 0) {
            if (HotkeyPressed(0x73) && g_NetSession_574644 == 0)
                Explore_LoadUnitData();
            if (HotkeyPressed(0x74) && g_NetSession_574644 == 0)
                Footprint_DumpTxt();
            if (HotkeyPressed(0x71) && g_NetSession_574644 == 0)
                CameraController_CycleNextFortress(((CCameraController *)g_pCameraController_5bde80));
            if (HotkeyPressed(0x72) && g_NetSession_574644 == 0)
                CameraController_ReturnHome(((CCameraController *)g_pCameraController_5bde80));
            if (HotkeyPressed(0x75) && g_NetSession_574644 == 0) {
                CCameraController *cam = ((CCameraController *)g_pCameraController_5bde80);
                CFortress *fort = cam->targetFortress;
                if (fort != 0)
                    CCameraController_OnFortressDestroyed(cam, fort, 0);
            }
            if (HotkeyPressed(0x76) && g_NetSession_574644 == 0)
                WorldEditor_Enter();
            if (HotkeyPressed(0x77) && g_NetSession_574644 == 0)
                g_58a020 ^= 1;
            if (HotkeyPressed(0x70) && g_NetSession_574644 == 0) {
                ((CCameraController *)g_pCameraController_5bde80)->avoidPlayer_e8 ^= 1;
                int cue = (((CCameraController *)g_pCameraController_5bde80)->avoidPlayer_e8 != 0) ? 0xa8 : 0xa7;
                SoundAccumChannel(g_SoundMgr_5b78c8, cue);
            }
        }
    } else if (!HotkeyHeld(0x11)) {
        // 0x004e4de8: normal view / menu keys
        if (HotkeyPressed(0x70) || JoyButtonPressed(0x1000)) {
            PlayUiClick();
            ((CCameraController *)g_pCameraController_5bde80)->yawOffset = 0.0f;               // MOV dword, 0
            ((CCameraController *)g_pCameraController_5bde80)->fielde4 = 0;
        }
        if (HotkeyPressed(0x71) || JoyButtonPressed(0x2000)) {
            PlayUiClick();
            ((CCameraController *)g_pCameraController_5bde80)->yawOffset = -g_fPi_53d750;      // FLD / FCHS / FSTP
            ((CCameraController *)g_pCameraController_5bde80)->fielde4 = 2;
        }
        if (HotkeyPressed(0x72) || JoyButtonPressed(0x4000)) {
            PlayUiClick();
            ((CCameraController *)g_pCameraController_5bde80)->yawOffset = g_fPi_53d750 * g_fOne_53d75c;
            ((CCameraController *)g_pCameraController_5bde80)->fielde4 = 2;
        }
        if (HotkeyPressed(0x73) || JoyButtonPressed(0x8000)) {
            PlayUiClick();
            ((CCameraController *)g_pCameraController_5bde80)->yawOffset = g_fPi_53d750 * g_fNegHalf_53d768;
            ((CCameraController *)g_pCameraController_5bde80)->fielde4 = 2;
        }
        if (HotkeyPressed(0x74) && g_NetSession_574644 == 0 &&
            (g_bMultiplayerMode_5b8868 == 0 || ((GameModeStateView5b78d0 *)g_pGameModeState_5b78d0)->b16 != 0)) {
            PlayUiClick();
            g_574b40 = 1;
        }
        if (HotkeyPressed(0x75) && g_NetSession_574644 == 0 && g_bMultiplayerMode_5b8868 == 0 &&
            ((CCameraController *)g_pCameraController_5bde80)->targetFortress != 0) {
            PlayUiClick();
            OpenNewFileDialog(kStrForExt_56c678, 1);
        }
        if (HotkeyPressed(0x76) && g_NetSession_574644 == 0 && g_bMultiplayerMode_5b8868 == 0) {
            PlayUiClick();
            OpenNewFileDialog(kStrExtSav_56c674, 0);
        }
        if (HotkeyPressed(0x77) && g_NetSession_574644 == 0 && g_bMultiplayerMode_5b8868 == 0 &&
            ((CCameraController *)g_pCameraController_5bde80)->targetFortress != 0) {
            PlayUiClick();
            OpenNewFileDialog(kStrExtSav_56c674, 1);
        }
        // raw keys forwarded to the script VM (no NULL check on the VM, as in the original)
        if (RawKeyNewPress(0x20))
            ((SScriptVMRawKeys *)g_MissionScriptVM_5bdeac)->rawSpace_1135 = 1;
        if (RawKeyNewPress(0x01))
            ((SScriptVMRawKeys *)g_MissionScriptVM_5bdeac)->rawLButton_1136 = 1;
        if (RawKeyNewPress(0x1b))
            ((SScriptVMRawKeys *)g_MissionScriptVM_5bdeac)->rawEscape_1137 = 1;
        if (RawKeyNewPress(0x08))
            ((SScriptVMRawKeys *)g_MissionScriptVM_5bdeac)->rawBackspace_1138 = 1;
    }

    // 0x004e55a1: no viewed fortress -> only Esc
    if (((CCameraController *)g_pCameraController_5bde80)->targetFortress == 0) {
        if (CInputMapper_WasKeyPressed(0x1b, 1)) {
            ScreenView5bbe64 *s = g_pScreen5bbe64;
            if (s != 0 && s->b01 == 0) {
                OpenEscMenuShared();
                Input_ClearRawKeyState(g_pKeyHookMgr_5eefc8, 0x1b);
            }
        }
        return;
    }

    if (HotkeyPressed(0x52)) {                       // R: toggle the fortress power
        PlayUiClick();
        CFortress_TogglePower(((CCameraController *)g_pCameraController_5bde80)->targetFortress);
    }

    GetAsyncKeyStateFn getAsync = g_fnGetAsyncKeyState;  // ESI, loaded once (CALL ESI)
    if (g_574b48 != 0 && HotkeyPressed(0x54) && getAsync(0x11) < 0)   // Alt+T
        g_bNoPropBinning_5e244c = (g_bNoPropBinning_5e244c == 0) ? 1 : 0;
    if (g_574b48 != 0 && HotkeyPressed(0x4a) && getAsync(0x11) < 0)   // Alt+J
        g_bDisableSceneLights_5bc1fc = (g_bDisableSceneLights_5bc1fc - 1) & 1;

    // 0x004e56d2: fire all selected, ready components of the viewed fortress
    if (HotkeyPressed(0x20)) {
        int32_t i = 0;
        for (;;) {
            CFortress *f = ((CCameraController *)g_pCameraController_5bde80)->targetFortress;   // re-read each iteration (asm)
            int32_t n = f->componentCount;
            if (i >= n)
                break;
            FireSelectedComponent(f->components3d90[i]);
            i++;
        }
    }

    // 0x004e58ba: Esc
    if (HotkeyPressed(0x1b)) {
        bool done = false;
        if (((CCameraController *)g_pCameraController_5bde80)->mode38 == 0) {
            UiTree_ResetSelGlobals();
            UiTree_UpdateChildren(g_pUIWindowRoot1);
            if (g_5b70a0 != 0) {
                UiTree_DeselectTree(g_pUIWindowRoot1, 1);
                done = true;
            }
        }
        if (!done) {
            GameModeStateView5b78d0 *o = ((GameModeStateView5b78d0 *)g_pGameModeState_5b78d0);
            if (g_bMultiplayerMode_5b8868 != 0 && o->b16 != 0) {
                o->b17 = 1;
            } else {
                ScreenView5bbe64 *s = g_pScreen5bbe64;
                if (s != 0 && s->b01 == 0) {
                    OpenEscMenuShared();
                    // five key tables cleared at index 0x1B (0x005ee4d3/5ee5db/5ee0bb/5ee1bb/5ee3d3)
                    g_KeyAccPrev_5ee4b8[0x1b] = 0;
                    g_KeyPrev_5ee5c0[0x1b] = 0;
                    g_KeyLive_5ee0a0[0x1b] = 0;
                    g_KeyCur_5ee1a0[0x1b] = 0;
                    g_KeyAcc_5ee3b8[0x1b] = 0;
                }
            }
        }
    }

    // 0x004e59f7
    if (HotkeyPressed(0x41) && HotkeyHeld(0x11)) {   // Ctrl+A
        UiTree_DeselectTree(g_pUIWindowRoot1, 1);
        Explore_SelectAllPlayerComponents();
    }
    if (HotkeyPressed(0x48) || JoyButtonPressed(0x10)) {   // H / joystick button
        CameraController_TogglePreset(((CCameraController *)g_pCameraController_5bde80));
        int cue = (((CCameraController *)g_pCameraController_5bde80)->buildSubMode30 == 0) ? 0xb8 : 0xbf;
        SoundAccumChannel(g_SoundMgr_5b78c8, cue);
    }

    // 0x004e5b10: detail levels (reads 0x544ea0/ea4, writes 0x544e98/e9c - quirk kept)
    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        if (HotkeyPressed(0xbc)) {                  // '-'
            bool shift = HotkeyHeld(0x10);
            int32_t v = g_544ea0;
            if (shift) {
                if (v > 1)
                    g_544e98 = v / 2;
            } else if (v < 8) {
                g_544e98 = v * 2;
            }
        }
        if (HotkeyPressed(0xbe)) {                  // '='
            bool shift = HotkeyHeld(0x10);
            int32_t v = g_544ea4;
            if (shift) {
                if (v > 1)
                    g_544e9c = v / 2;
            } else if (v < 8) {
                g_544e9c = v * 2;
            }
        }
    }

    // 0x004e5c38: zoom-like keys 0xBD / 0xBB on 0x5b7158 / 0x5b7198 / 0x5b7194
    if (g_bMultiplayerMode_5b8868 == 0 || ((GameModeStateView5b78d0 *)g_pGameModeState_5b78d0)->b16 != 0) {
        bool p = HotkeyPressed(0xbd);               // '-'
        int32_t m = g_MapViewActive_5b7158;
        if (p) {
            if (m == 2) {
                g_5b7198 = 0;
                g_dwMapView_5b7194 = 1;
            } else if (m == 1) {
                g_5b7198 = 0;
                g_dwMapView_5b7194 = 0;
            } else {
                int32_t v = g_5b7214 + 1;
                g_5b7198 = v;
                if (v >= 9)
                    g_5b7198 = 8;
            }
        }
        p = HotkeyPressed(0xbb);                    // '='
        m = g_MapViewActive_5b7158;
        if (p) {
            if (m == 1) {
                g_dwMapView_5b7194 = 2;
                g_5b7198 = 0;
            } else if (m == 0) {
                int32_t v = g_5b7214 - 1;
                g_5b7198 = v;
                if (v < 0) {
                    uint8_t b = g_bSkipTerrainRender_5b7888;
                    g_5b7198 = 0;
                    g_dwMapView_5b7194 = 0;
                    if (b == 0)
                        g_dwMapView_5b7194 = 1;
                }
            }
        }
    }

    // 0x004e5d6f: camera mode switch
    int32_t mode = ((CCameraController *)g_pCameraController_5bde80)->mode38;
    if (mode == 0) {
        Input_ProcessGroupAndCheatHotkeys();        // 0x004e6410 (this batch, part 2)
        return;
    }
    if (mode == 1) {
        HexValueHotkeys();
        return;
    }
    if (mode == 3)
        FootprintEditorHotkeys();
}

RE_REPLACE_SIG(0x004e4920, Projectile_DestroyChain, "menu", "85c9740d6a");
RE_REPLACE_SIG(0x004e4940, Mission_Restart, "menu", "a1804c5700");
RE_REPLACE_SIG(0x004e4c80, Input_ProcessGameHotkeys, "menu", "5153555657");

// ================================================================================================
// M035 part 2 bodies (conventions and quirks: header block at the top of this file; every body
// re-verified against decomp/strat_all.asm lines 298199..299285 this session).
// ================================================================================================

// forward for the same-TU calls below
void __attribute__((thiscall)) CursorMgr_RestoreSavedBackground(CSoftwareCursorManager *self);
int __attribute__((thiscall)) CursorGallery_AllocateCursorSlots(CMouseCursorGallery *self, uint32_t count);

// 0x004e6350: thiscall(self = 0x005eefc8 at every call site, never read; key), RET 4.
// Exactly RawKeyNewPress() on the raw code: 1 iff (latch mask clear or pressed latch set) and
// the raw state byte is set. Full EAX = 0/1.
int __attribute__((thiscall)) Input_IsRawKeyPressed(void *self, unsigned int key)
{
    (void)self;
    return RawKeyNewPress((uint8_t)(key & 0xff)) ? 1 : 0;
}
RE_REPLACE_SIG(0x004e6350, Input_IsRawKeyPressed, "menu", "8b44240425");

// 0x004e6390: thiscall-style (self never read; key on stack), RET 4. Clears the five raw-state
// bytes of one key in the order 4b8/5c0/0a0/1a0/3b8; EAX on return = key & 0xff (leftover).
int __attribute__((thiscall)) Input_ClearRawKeyState(void *self, unsigned int key)
{
    (void)self;
    uint8_t k = (uint8_t)(key & 0xff);
    g_KeyAccPrev_5ee4b8[k] = 0;
    g_KeyPrev_5ee5c0[k] = 0;
    g_KeyLive_5ee0a0[k] = 0;
    g_KeyCur_5ee1a0[k] = 0;
    g_KeyAcc_5ee3b8[k] = 0;
    return (int)k;
}
RE_REPLACE_SIG(0x004e6390, Input_ClearRawKeyState, "menu", "8b44240432");

// 0x004e63c0: thiscall(mgr, keyTable), RET 4. NEG/SBB/AND 0x80 on the three button bytes:
// keys[1]/[2]/[4] (VK_LBUTTON/RBUTTON/MBUTTON) = 0x80 while the button is down; returns 1.
int __attribute__((thiscall)) CursorMgr_SyncMouseButtonsToKeyTable(CSoftwareCursorManager *self, uint8_t *pKeyTable)
{
    pKeyTable[1] = self->bButtonStates[0] ? 0x80 : 0;
    pKeyTable[2] = self->bButtonStates[1] ? 0x80 : 0;
    pKeyTable[4] = self->bButtonStates[2] ? 0x80 : 0;
    return 1;
}
RE_REPLACE_SIG(0x004e63c0, CursorMgr_SyncMouseButtonsToKeyTable, "menu", "8a91580100");

// 0x004e6940: __thiscall(void *self), RET (no stack args). Returns *(uint32_t *)self.
// The function is 3 bytes MOV EAX,[ECX] (8b01) at 0x004e6940 + RET (c3) at 0x004e6942
// (asm lines 298707-8), followed by 13 0x90 pad bytes before 0x004e6950 (Ghidra
// read_memory(0x004e6940,32) this session). The 5-byte patch covers the function and 2
// pad bytes only; nothing xrefs into the pad (decomp/xrefs.tsv 004e694[3-9a-f] = 0 hits).
// Stack effect identical to the original (plain RET), so the caller at 0x004eebec whose
// PUSH EDX at 0x004eebeb is consumed by the NEXT call (0x0042a520) stays correct.
uint32_t __attribute__((thiscall)) Deref_GetFirstDword(void *self)
{
    return *(uint32_t *)self;
}
RE_REPLACE_SIG(0x004e6940, Deref_GetFirstDword, "menu", "8b01c39090");

// [comp+0x144] companion object as far as the hotkey handler touches it: byte +0x20 is
// AND-ed with 0x3f on deselect and OR-ed with 0x80 on select (0x004e6571..0x004e65b0).
struct CompObjByte20 {
    uint8_t pad_00[0x20];
    uint8_t b20;
};

// 0x004e6410: __cdecl(void), RET (frame ADD ESP,0x10), 1319 bytes. Without Alt held, '0'..'9'
// select/clear the group bits of every component and Ctrl+'0'..'9' re-assign it; with Alt held
// (cheats gated on [0x00574b48], an early return also skips the Ctrl+VK56 viewport rebuild at
// the tail) Alt+5 is computed and discarded, Alt+6 toggles the debug-draw flag, Alt+7 held
// instakills the first selected component of the viewed fortress, Alt+8 adds 5000.0 to the
// fortress height fields, Alt+9 / Alt+0 run the floatstone down/up on [camera]+0.
void __cdecl Input_ProcessGroupAndCheatHotkeys(void)
{
    if (!HotkeyHeld(0x12)) {
        for (uint32_t key = 0x30; key <= 0x39; key++) {
            if (!HotkeyPressed((uint8_t)key))
                continue;
            int16_t wmask = g_GroupSelectionMasks_558e80[key];
            uint32_t mask = (uint32_t)(int32_t)wmask;
            if (HotkeyHeld(0x11)) {
                // Ctrl: clear the group's bits; if bit 0 of the CLEARED value survives, OR the
                // mask straight back (0x004e6511..0x004e651d quirk, TEST CL,0x1 after MOV ECX,EDX)
                for (CFortress *f = g_pEntityListHead_574c80; f != 0; f = f->next) {
                    int32_t n = f->componentCount;
                    for (int32_t i = 0; i < n; i++) {
                        // guard re-reads the count and still derefs address 0x15c when 0
                        CFortressComponent *c = (i < f->componentCount) ? f->components3d90[i] : 0;
                        uint32_t v = c->selectionFlags & ~mask;
                        c->selectionFlags = v;
                        if (v & 1)
                            c->selectionFlags = v | mask;
                    }
                }
            } else {
                // select: drop bits 0-1 and 16-31 (AND 0x0000fffc), set bit 0 + object bit 7
                // for components in this group
                for (CFortress *f = g_pEntityListHead_574c80; f != 0; f = f->next) {
                    int32_t n = f->componentCount;
                    for (int32_t i = 0; i < n; i++) {
                        CFortressComponent *c = (i < f->componentCount) ? f->components3d90[i] : 0;
                        c->selectionFlags &= 0xfffcu;
                        CompObjByte20 *o = (CompObjByte20 *)c->obj_144;
                        if (o != 0)
                            o->b20 &= 0x3f;
                        if (c->selectionFlags & mask) {
                            c->selectionFlags |= 1;
                            if (o != 0)
                                o->b20 |= 0x80;
                        }
                    }
                }
            }
        }
    } else {
        if (g_574b48 == 0)
            return;

        (void)HotkeyPressed(0x35);   // Alt+5: press result computed and DISCARDED (0x004e65e7..0x004e660b)

        if (HotkeyPressed(0x36))     // Alt+6 debug-draw toggle (0x004e664f)
            g_DebugDrawReady = (g_DebugDrawReady - 1) & 1;

        if (HotkeyHeld(0x37)) {      // Alt+7 HELD: instakill first selected component
            for (int32_t i = 0; ; i++) {
                CFortress *f = ((CCameraController *)g_pCameraController_5bde80)->targetFortress;
                int32_t cnt = f->componentCount;
                if (i >= cnt)
                    break;
                CFortressComponent *c = (i < cnt) ? f->components3d90[i] : 0;
                if ((c->selectionFlags & 3u) == 0)   // TEST byte [ESI+0x15c],BL=3; JZ -> next
                    continue;
                // attacker dword = stale ECX: (componentCount & ~0xff) | byte [comp+0x3f9]
                long double dmg = CFortressComponent_ApplyDamage(c, 100.0f,
                                        ((uint32_t)cnt & 0xffffff00u) | (uint32_t)c->ownerPlayer);
                // FCOMP [0x53d764] + FNSTSW + TEST AH,0x40 + JNZ (0x004e66d5..0x004e66e0):
                // C3 alone -> kill ONLY when dmg == 0.0 or NaN; dmg < 0 sets C0 not C3, so the
                // original continues the loop (INC EDI at 0x004e66e2).
                if (dmg != (long double)g_fZero_53d764 && dmg == dmg)
                    continue;
                // 3D "death" sound at the fortress offset rotated into world space; both cos
                // pairs are recomputed (4 calls, x87 chain 0x004e66e5..0x004e67a6 via Ghidra)
                CFortress *cf = ((CCameraController *)g_pCameraController_5bde80)->targetFortress;
                long double q = (long double)g_fPi_53d750 * (long double)g_fOne_53d75c;
                // volatile float = the FSTP dword rounds of the asm: a1 @0x004e670e,
                // c1 @0x004e671c (reloaded FMUL [ESP+0x10] @0x004e6735), sx [ESP+0x18] (slot E-0xc) @0x004e6758
                // (pushed via MOV [ESP+0x18] @0x004e6787), a2 [ESP] (slot E-0x24) @0x004e675c,
                // c3 @0x004e676a (reloaded @0x004e6779), sz @0x004e6799 (pushed @0x004e679d).
                volatile float a1 = (float)((long double)cf->heading - q);
                volatile float c1 = FastMath_Cos(a1);
                long double c2 = (long double)FastMath_Cos(cf->heading);
                volatile float sx = (float)((c2 * (long double)c->localPos.x
                                           + (long double)c->localPos.z * (long double)c1)
                                           + (long double)cf->posX);
                volatile float a2 = (float)((long double)cf->heading - q);
                volatile float c3 = FastMath_Cos(a2);
                long double c4 = (long double)FastMath_Cos(cf->heading);
                volatile float sz = (float)((c4 * (long double)c->localPos.z + (long double)cf->posZ)
                                           - (long double)c->localPos.x * (long double)c3);
                SoundSetChannelPos(g_SoundMgr_5b78c8, 0, sx, cf->posY, sz, 0);
                c->unk3ec = 0;
                c->unk3dc = 1;
                c->unk3e4 = 1;
                c->unk3e0 = 1;
                c->unk444 = 1;
                break;               // into the Alt+8 test
            }
        }

        if (HotkeyPressed(0x38) && ((GameModeStateView5b78d0 *)g_pGameModeState_5b78d0) == 0) {
            // Alt+8: +5000 (subtract the stored -5000.0), [0x005bde80] re-read per field, no NULL checks
            ((CCameraController *)g_pCameraController_5bde80)->targetFortress->f1d68 -= g_fNeg5000_53d76c;
            ((CCameraController *)g_pCameraController_5bde80)->targetFortress->floatstone -= g_fNeg5000_53d76c;
            ((CCameraController *)g_pCameraController_5bde80)->targetFortress->f1d6c -= g_fNeg5000_53d76c;
        }

        if (HotkeyPressed(0x39))     // Alt+9 floatstone DOWN (0x00435de0 at 0x004e68b4)
            CFortress_DowngradeFloatstone((CFortress *)(uintptr_t)Deref_GetFirstDword(((CCameraController *)g_pCameraController_5bde80)));

        if (CInputMapper_WasKeyPressed(0x30, 1))   // Alt+0 floatstone UP (0x00435d00 at 0x004e68d6)
            CFortress_UpgradeFloatstone((CFortress *)(uintptr_t)Deref_GetFirstDword(((CCameraController *)g_pCameraController_5bde80)));
    }

    // tail (0x004e68db): Ctrl+VK56 rebuilds the D3D viewport - skipped by the Alt-path early return
    if (g_574b48 != 0 && CInputMapper_WasKeyPressed(0x56, 1) && CInputMapper_IsKeyDown(0x11, 1)) {
        Stratosphere_ReleaseD3DViewport((void *)&g_pD3DRenderer_5fd494);          // ECX = the ADDRESS constant
        Stratosphere_CreateD3DViewport(g_5fe378, g_5fe37c, (void *)&g_pD3DRenderer_5fd494);
        Viewport_SetRenderTargetSurface(g_pD3DRenderer_5fd494);       // ECX = the pointer VALUE
    }
}
RE_REPLACE_SIG(0x004e6410, Input_ProcessGroupAndCheatHotkeys, "menu", "a1fcef5e00");

// 0x004e6950: __cdecl(void), RET. Net/replay mode only (gate 0x005eeffc): walk the recorded
// demo cursor (0x005b7874/78) toward the input target (0x005eefb4/b0, MOVSX words) and redraw
// the software cursor at the new position. The 80-bit distance is STRICTLY greater than
// 6.0f ([0x0053d770] = 0x40c00000, bytes 00 00 c0 40) to step; a NaN distance snaps to the
// target. (FCOMP/FNSTSW/TEST AH,0x41 JZ at 0x004e69bd also takes the equal case into the step
// branch; len == 6.0 exactly only happens for (dx,dy) = (±6,0)/(0,±6), where both branches
// produce identical values, so '>' is unobservable.) The X step divides the 80-bit FILD of dx
// (FILD [ESP+0x14] 0x004e6990; still on the stack after FCOMP pops len at 0x004e69b2) by the
// float-rounded len (FST [ESP+0x14] 0x004e69ae overwrote the int dx slot, so FDIV [ESP+0x14]
// divides by lenf at 0x004e69cd (FDIV [ESP+0x14], slot E-0x28); the Y step re-FLDs the FLOAT dy (FST [ESP+0x10] 0x004e699c
// overwrote the int slot) and divides it by lenf too. Both normalize then scale by 6.0f;
// both ftol results wrap through MOVSX AX. [0x005b7878] is stored even when the manager is NULL,
// and the mouse-callback event doubles as the rcScreen RECT of the save-under (0x004e6b41 LEA
// [ESP+0x28]): both are uninitialized when pfnMouseCallback == NULL.
void __cdecl CursorMgr_UpdateDemoPlaybackCursor(void)
{
    if (g_bUseAltInputBuffer == 0)
        return;
    int32_t tx = (int32_t)g_DemoCursorTargetX_5eefb4;
    int32_t ty = (int32_t)g_DemoCursorTargetY_5eefb0;
    int32_t cx = g_CursorX_5b7874;
    int32_t cy = g_CursorY_5b7878;
    int32_t dx = tx - cx;
    int32_t dy = ty - cy;
    // 127i-19 (diff_emulate 0x004e6950): menu.cpp has NO excess-precision pragma, and under the
    // default -O2 "fast" mode GCC folded the float round-trips: the compiled code re-FILDed dy
    // twice and multiplied dy*dy (objdump 0x0067ac9f/0x0067aca3: fildl twice, no float store
    // anywhere before the sqrt), and fed the UNROUNDED dy into the Y step. The asm rounds:
    // FST dword [ESP+0x10] 0x004e699c stores float(dy), and FDIV/FLD use that float (the Y step
    // re-FLDs it at 0x004e69dc). With dy = -269134266 (repro seed 1889720607) float(dy) =
    // -269134272 and lenf = 269134272: the original Y step is 6*(-269134272)/269134272 = -6
    // EXACT (ftol -6); the folded form gives 6*(-269134266)/269134272 = -5.99999987 -> ftol -5.
    // volatile forces the real FSTP float + FLD float the asm performs.
    volatile float dyf = (float)dy;                          // FST dword [ESP+0x10] 0x004e699c
    long double ldx = (long double)dx;                       // FILD [ESP+0x14] 0x004e6990 (exact 80-bit)
    long double len = x87_fsqrt(ldx * ldx + (long double)dy * (long double)dyf);
    volatile float lenf = (float)len;                        // FST dword [ESP+0x14] 0x004e69ae
    int32_t nx, ny;
    if (len > (long double)g_fStep6_53d770) {                // strictly greater; NaN -> snap
        nx = cx + (int32_t)(int16_t)Comp_Ftol((ldx / (long double)lenf) * (long double)g_fStep6_53d770);
        g_CursorX_5b7874 = nx;
        ny = cy + (int32_t)(int16_t)Comp_Ftol(((long double)dyf / (long double)lenf) * (long double)g_fStep6_53d770);
    } else {
        nx = tx;
        ny = ty;
        g_CursorX_5b7874 = nx;
    }
    CSoftwareCursorManager *m = g_pSoftwareCursorManager;
    g_CursorY_5b7878 = ny;                               // stored even if m == NULL
    if (m == 0)
        return;

    RECT rcSave;                                             // [ESP+0x18], uninitialized in input
    int32_t buf28[5];                                        // [ESP+0x28]: event AND rcScreen RECT
    CRITICAL_SECTION *cs = &m->csLock;
    EnterCriticalSection(cs);

    int32_t sh = m->nCoordShift;
    int32_t fx = nx, fy = ny;
    if (sh < 0)
        fx >>= ((uint32_t)(-sh) & 31);
    else if (sh > 0)
        fx = (int32_t)((uint32_t)fx << ((uint32_t)sh & 31));
    m->nFixedX = fx;
    if (sh < 0)
        fy >>= ((uint32_t)(-sh) & 31);
    else if (sh > 0)
        fy = (int32_t)((uint32_t)fy << ((uint32_t)sh & 31));
    m->nFixedY = fy;
    if (fx < 0)
        m->nFixedX = 0;
    else if (fx > m->rcScaledBounds.right)
        m->nFixedX = m->rcScaledBounds.right;
    if (fy < 0)
        m->nFixedY = 0;
    else if (fy > m->rcScaledBounds.bottom)
        m->nFixedY = m->rcScaledBounds.bottom;

    int32_t px = CSoftwareCursorManager_FixedToPixel(m, m->nFixedX);
    int32_t py = CSoftwareCursorManager_FixedToPixel(m, m->nFixedY);

    if (m->pfnMouseCallback != 0) {
        CSoftwareCursorManager_GetPixelPosition(m, (POINT *)buf28); // event x/y
        buf28[2] = (int32_t)(uintptr_t)m->hWndMain;                 // event.hWnd = mgr->[0x000]
        buf28[3] = 0;
        buf28[4] = 0;
        m->pfnMouseCallback(0x200, (MouseCallbackEvent *)buf28);
    }
    if (m->pExportPixelX != 0)
        InterlockedExchange(m->pExportPixelX, px);
    if (m->pExportPixelY != 0)
        InterlockedExchange(m->pExportPixelY, py);

    IDirectDrawSurface2 *surf = m->pPrimarySurface;
    if (surf != 0) {
        DDraw2_WaitForVerticalBlank(m->pDD, 1, 0);
        CursorMgr_RestoreSavedBackground(m);
        if (m->pActiveCursor != 0 && m->bCursorHidden == 0) {
            int32_t x = CSoftwareCursorManager_FixedToPixel(m, m->nFixedX) + m->ptClientScreenOrigin.x;
            int32_t y = CSoftwareCursorManager_FixedToPixel(m, m->nFixedY) + m->ptClientScreenOrigin.y;
            y -= m->pActiveCursor->nHotspotY;
            x -= m->pActiveCursor->nHotspotX;
            if (CSoftwareCursorManager_ClipCursorRects(m, x, y, &rcSave, (RECT *)buf28) != 0) {
                CSoftwareCursorManager_SaveBackgroundUnderCursor(m, surf, &rcSave, (RECT *)buf28);
                CSoftwareCursorFrame_BltToSurface(m->pActiveCursor, surf, (RECT *)buf28, &rcSave);
            }
        }
    }
    LeaveCriticalSection(cs);
}
RE_REPLACE_SIG(0x004e6950, CursorMgr_UpdateDemoPlaybackCursor, "menu", "a1fcef5e00");

// 0x004e6ba0: thiscall(mgr), RET. If a save-under is pending (+0x94): when the page matches
// (+0xf8 == +0xcc) or double-buffered (+0x54), blit +0x98 back onto the matching buffer
// (dst = eq ? [+0x08] : [+0x0c]) from rect +0xbc/+0xac with flag 0x01000000, retried at most
// 16 times; a LOST save surface is Restored and +0x94 cleared WITHOUT a blit this call.
// +0x94 is cleared on every path past the first check.
void __attribute__((thiscall)) CursorMgr_RestoreSavedBackground(CSoftwareCursorManager *self)
{
    if (self->bSaveUnder1Valid == 0)
        return;
    int eq = (self->nCurrentPage == self->nSaveUnder1Page);
    if (eq || self->bSaveUnderBothBuffers != 0) {
        IDirectDrawSurface2 *save = self->pSaveUnderSurface1;
        if (save != 0) {
            IDirectDrawSurface2 *dst = eq ? self->pPrimarySurface : self->pBackBuffer;
            if (DDSurf_IsLost(save) != 0) {
                DDSurf_Restore(save);
                self->bSaveUnder1Valid = 0;
                return;
            }
            if (dst != 0) {
                int32_t tries = 0x10;
                for (;;) {
                    if (DDSurf_Blt(dst, &self->rcSaveUnder1Dst, save, &self->rcSaveUnder1Src,
                                  0x01000000, 0) == 0)
                        break;
                    if (--tries <= 0)
                        break;
                }
            }
        }
    }
    self->bSaveUnder1Valid = 0;
}
RE_REPLACE_SIG(0x004e6ba0, CursorMgr_RestoreSavedBackground, "menu", "83ec085355");

// 0x004e6c70: __cdecl(void), RET. 1 when the walked demo cursor equals the net target
// (0x005eefb4/b0 read as MOVSX words).
uint32_t __cdecl HasDemoCursorReachedTarget(void)
{
    if (g_CursorX_5b7874 == (int32_t)g_DemoCursorTargetX_5eefb4 &&
        g_CursorY_5b7878 == (int32_t)g_DemoCursorTargetY_5eefb0)
        return 1;
    return 0;
}
RE_REPLACE_SIG(0x004e6c70, HasDemoCursorReachedTarget, "menu", "0fbf05b4ef");

// 0x004e6e40: thiscall(self, count), RET 4. Ctor = AllocateCursorSlots(count); returns self.
CMouseCursorGallery *__attribute__((thiscall)) CursorGallery_Construct(CMouseCursorGallery *self, uint32_t count)
{
    CursorGallery_AllocateCursorSlots(self, count);
    return self;
}
RE_REPLACE_SIG(0x004e6e40, CursorGallery_Construct, "menu", "8b44240456");

// 0x004e6e60: thiscall(self), RET. Destroys the sprite slots LAST-TO-FIRST with 0x00503610,
// frees the block by its header (pSprites - 4), then hotX/hotY/rates; leftover EAX ignored.
void __attribute__((thiscall)) CursorGallery_Destruct(CMouseCursorGallery *self)
{
    CAnimatedSprite *arr = self->pSprites;
    if (arr != 0) {
        int32_t *hdr = (int32_t *)((uintptr_t)arr - 4);
        int32_t n = *hdr;
        uintptr_t p = (uintptr_t)arr + (uint32_t)n * 0x60u;
        if ((int32_t)((uint32_t)n - 1u) >= 0) {         // DEC EAX / JS
            uint32_t k = (uint32_t)n;
            do {
                p -= 0x60;
                CAnimatedSprite_ReleaseAllFrames((CAnimatedSprite *)p); // 0x00503610 thunk -> 0x005038f0
            } while (--k != 0);
        }
        Mem_Free(hdr);
        self->pSprites = 0;
    }
    if (self->pHotX != 0) {
        Mem_Free(self->pHotX);
        self->pHotX = 0;
    }
    if (self->pHotY != 0) {
        Mem_Free(self->pHotY);
        self->pHotY = 0;
    }
    if (self->pRates != 0) {
        Mem_Free(self->pRates);
        self->pRates = 0;
    }
    self->pCurHotX = 0;
    self->pCurHotY = 0;
    self->pCur = 0;
    self->pPrev = 0;
    self->pPrev2 = 0;
}
RE_REPLACE_SIG(0x004e6e60, CursorGallery_Destruct, "menu", "535556578b");

// 0x004e6ef0: thiscall(self, short count), RET 4. One Mem_Alloc block n*0x60+4 for the
// CAnimatedSprite array with an int32 count header at (base+0) and slots at base+4; the
// pointer base+4 is stored EVEN when n < 1 (Init loop skipped). Then the hotspot (word) and
// rate (dword) tables, five zero stores in the asm order, and the return value is
// ShowCursor(FALSE)'s EAX (hides the Windows cursor).
int __attribute__((thiscall)) CursorGallery_AllocateCursorSlots(CMouseCursorGallery *self, uint32_t count)
{
    int16_t c16 = (int16_t)count;
    int32_t n = (int32_t)c16;
    self->nCount = c16;                                  // raw WORD store (0x004e6efe)
    self->nActive = -1;
    int32_t *p = (int32_t *)Mem_Alloc((size_t)((uint32_t)n * 0x60u + 4u));
    CAnimatedSprite *arr;
    if (p != 0) {
        *p = n;
        arr = (CAnimatedSprite *)(p + 1);
        if (n - 1 >= 0) {
            uintptr_t q = (uintptr_t)arr;
            int32_t k = n;
            do {
                CAnimatedSprite_Init((CAnimatedSprite *)q);
                q += 0x60;
            } while (--k != 0);
        }
    } else {
        arr = 0;
    }
    self->pSprites = arr;
    self->pHotX = (int16_t *)Mem_Alloc((size_t)((uint32_t)n * 2u));
    self->pHotY = (int16_t *)Mem_Alloc((size_t)((uint32_t)n * 2u));
    self->pRates = (int32_t *)Mem_Alloc((size_t)((uint32_t)n * 4u));
    self->pCur = 0;
    self->pPrev = 0;
    self->pPrev2 = 0;
    self->pCurHotX = 0;
    self->pCurHotY = 0;
    return ShowCursor(FALSE);
}
RE_REPLACE_SIG(0x004e6ef0, CursorGallery_AllocateCursorSlots, "menu", "668b442404");

// 0x004e6fa0: thiscall(self, a1, a2, short slot, a4, short hotX, short hotY), RET 0x18.
// Only in software-cursor mode ([0x00574be0] == 0). Reloads the slot's frames from the archive
// (0x00503620(spr, a1, a2, a4, 2, pageArg, 0)), stores the hotspot words and rate 0x100.
// Return value keeps the original's high EAX garbage: manager pointer (early exit), the loader's
// EAX unchanged (AL == 0xff failure) or the pRates pointer (success). The page argument pushes
// the stale high bytes of the slot-pointer ECX with the [0x005b7bd4] byte (0x004e6fcc quirk).
uint32_t __attribute__((thiscall)) CursorGallery_LoadAnimatedCursorSlot(CMouseCursorGallery *self,
        uint32_t a1, uint32_t a2, uint32_t slot, uint32_t a4, uint32_t hotX, uint32_t hotY)
{
    CSoftwareCursorManager *m = g_pSoftwareCursorManager;
    if (m != 0)
        return (uint32_t)(uintptr_t)m & 0xffffff00u;
    int32_t idx = (int32_t)(int16_t)slot;
    CAnimatedSprite *s = (CAnimatedSprite *)((uintptr_t)self->pSprites + (uint32_t)idx * 0x60u);
    if (s->currentFrame != 0)
        CAnimatedSprite_ReleaseAllFrames(s);
    uint32_t page = ((uint32_t)(uintptr_t)s & 0xffffff00u) | (uint32_t)g_nDrawPage_5b7bd4;
    int r = CAnimatedSprite_LoadFramesFromArchive(s, a1, a2, a4, 2, (int)page, 0);
    if ((uint8_t)r == 0xff)
        return (uint32_t)r;
    self->pHotX[idx] = (int16_t)hotX;
    self->pHotY[idx] = (int16_t)hotY;
    self->pRates[idx] = 0x100;
    return (uint32_t)(uintptr_t)self->pRates & 0xffffff00u;
}
RE_REPLACE_SIG(0x004e6fa0, CursorGallery_LoadAnimatedCursorSlot, "menu", "a1e04b5700");

// 0x004e7030: thiscall(self, short style), RET 4 (asm 0x004e7030..0x004e7129 re-read this
// session). [0x005bb404] = 1 is stored on both paths BEFORE the manager test (0x004e7043/47).
// With the manager (0x004e704d): MOVSX the style word, DEC chain picks the sprite global
// (1 -> [0x005bbe60], 2 -> [0x005b89c4], 3 -> [0x005b7cf4], else [0x005b78d4]), CALL 0x004e2530
// with ECX = the loaded manager, then [0x005b1230] = 1 (0x004e7068); XOR AL,AL keeps the high
// bytes of the callee EAX. Gallery mode: style word 3 remaps to 0 (0x004e70c7), signed word
// range check against nCount (0x004e70d2/0x004e70d7); unloaded slot (frame +0x4 == 0) returns
// self | 0xff (0x004e710f); out-of-range clears nActive = -1 and pCur only (0x004e7117).
uint32_t __attribute__((thiscall)) CursorGallery_SetCursorStyle(CMouseCursorGallery *self,
        uint32_t style)
{
    if (self == 0)                                  // 0x004e7037 JZ -> XOR AL,AL, EAX = 0
        return 0;
    CSoftwareCursorManager *m = g_pSoftwareCursorManager;   // 0x004e703d
    g_bCursorStyleTouched_5bb404 = 1;               // 0x004e7047 (BL = 1 set at 0x004e7043)
    if (m != 0) {
        int32_t s = (int32_t)(int16_t)style;        // 0x004e704f MOVSX word [ESP+0x10]
        int r;
        if (s == 1)                                 // DEC/JZ chain 0x004e7054..0x004e705b
            r = CSoftwareCursorManager_SetActiveCursorSprite(m, g_pCursorSpriteStyle1_5bbe60);
        else if (s == 2)
            r = CSoftwareCursorManager_SetActiveCursorSprite(m, g_pCursorSpriteStyle2_5b89c4);
        else if (s == 3)
            r = CSoftwareCursorManager_SetActiveCursorSprite(m, g_pCursorSpriteStyle3_5b7cf4);
        else
            r = CSoftwareCursorManager_SetActiveCursorSprite(m, g_pCursorSpriteDefault_5b78d4);
        g_bManagerSpriteSet_5b1230 = 1;             // 0x004e7068 byte store (BL = 1)
        return (uint32_t)r & 0xffffff00u;           // 0x004e706e XOR AL,AL over callee EAX
    }
    uint32_t edx = style;                           // 0x004e70c3 raw dword; only DX is tested
    if ((uint16_t)edx == 3)
        edx = 0;                                    // 0x004e70cd XOR EDX,EDX
    int16_t dx = (int16_t)edx;
    if (dx < 0 || dx >= self->nCount) {             // 0x004e70d2 JL / 0x004e70d7 JGE (signed word)
        self->nActive = -1;                         // 0x004e7117
        self->pCur = 0;                             // 0x004e711d (prev/prev2/hot pointers kept)
        return (uint32_t)(uintptr_t)self & 0xffffff00u;   // tail 0x004e7124, EAX = self
    }
    int32_t idx = (int32_t)dx;
    CAnimatedSprite *spr = (CAnimatedSprite *)((uintptr_t)self->pSprites + (uint32_t)idx * 0x60u);
                                                    // LEA/SHL 0x004e70df..0x004e70e5
    if (spr->currentFrame == 0)                     // 0x004e70e7/0x004e70ec
        return (uint32_t)(uintptr_t)self | 0xff;    // 0x004e710f OR AL,0xff (high bytes = self)
    self->nActive = dx;                             // 0x004e70ee
    self->pCur = spr;                               // 0x004e70f7
    self->pCurHotX = self->pHotX + idx;             // 0x004e70fc (+idx*2 bytes)
    self->pCurHotY = self->pHotY + idx;             // 0x004e7104
    return (uint32_t)(uintptr_t)self & 0xffffff00u; // 0x004e7107 XOR AL,AL
}
RE_REPLACE_SIG(0x004e7030, CursorGallery_SetCursorStyle, "menu", "8bc1535657");

// 0x004e7130: thiscall(self, surface, short x, short y), RET 0xc (asm 0x004e7130..0x004e7303
// re-read this session). Only when the software cursor manager is NULL (0x004e713d). Clamps
// (x,y) to the screen WORDs 0x005b75e0/0x005b7834, then positions the active slot's current
// frame: rcDest from (x - *pCurHotX, y - *pCurHotY) with the right/bottom extents, rcSrc
// {0,0,w,h}, and the horizontal/vertical window clips. ORIGINAL BUG kept: rcDest.right
// subtracts *pCurHotY (0x004e71ba reads [ESI+0x10] = pCurHotY). Then
// CAnimatedSprite_BlitWithBackground(cur, surf, page) with the stale EDX high bytes, and
// AdvanceFrameFixedPoint with pRates[nActive] when frameCount (word +0x5c) > 1. The
// prev2 = prev; prev = cur shift at 0x004e72f3 runs on every non-manager call, cur or not.
void __attribute__((thiscall)) CursorGallery_RenderSoftwareCursorAt(CMouseCursorGallery *self,
        void *surf, uint32_t xa, uint32_t ya)
{
    if (g_pSoftwareCursorManager != 0)              // 0x004e7139/0x004e713d JNZ -> RET 0xc
        return;
    int16_t x = (int16_t)xa;                        // 0x004e7143 word [ESP+0x10]
    int16_t y = (int16_t)ya;                        // 0x004e7150 word [ESP+0x1c]
    if (x < 0)                                      // 0x004e7148/0x004e714c
        x = 0;
    if (y < 0)                                      // 0x004e7154/0x004e7159
        y = 0;
    int16_t sw = g_nScreenWidth_5b75e0;             // 0x004e715b MOV CX,word
    if (x >= sw)                                    // 0x004e7162 CMP DX,CX / JL
        x = (int16_t)(sw - 1);                      // 0x004e7167 DEC CX
    int16_t shh = g_nScreenHeight_5b7834;           // 0x004e716b
    if (y >= shh)                                   // 0x004e7172
        y = (int16_t)(shh - 1);                     // 0x004e7177

    if (self->pCur != 0) {                          // 0x004e717b/0x004e7180
        int32_t X = (int32_t)x;                     // MOVSX 0x004e7199
        int32_t Y = (int32_t)y;                     // MOVSX 0x004e718c
        CSpriteSurface *f = self->pCur->currentFrame;   // [ECX+4] 0x004e7189
        f->rcDest.top    = Y - (int32_t)*self->pCurHotY;   // [+8]  0x004e7196
        f->rcDest.left   = X - (int32_t)*self->pCurHotX;   // [+4]  0x004e71ac
        f->rcDest.right  = f->width + X - (int32_t)*self->pCurHotY; // [+0xc] 0x004e71c2: *pCurHotY, bug
        f->rcDest.bottom = f->height - (int32_t)*self->pCurHotY + Y; // [+0x10] 0x004e71d8
        f->rcSrc.top    = 0;                        // [+0x18] 0x004e71e1
        f->rcSrc.left   = 0;                        // [+0x14] 0x004e71ea
        f->rcSrc.right  = f->width;                 // [+0x1c] 0x004e71f6
        f->rcSrc.bottom = f->height;                // [+0x20] 0x004e7202

        uint32_t edx;                               // EDX reaching the PUSH at 0x004e72d2
        int32_t a = f->rcDest.left;                 // 0x004e720b
        if (a < 0) {                                // 0x004e7210 JGE
            f->rcSrc.left = -a;                     // [+0x14] 0x004e7214
            f->rcDest.right = f->rcDest.left + f->width;    // 0x004e721d..0x004e7225
            f->rcDest.left = 0;                     // 0x004e722e
        } else {
            int32_t W = (int32_t)g_nScreenWidth_5b75e0;     // MOVSX 0x004e7233
            if (f->rcDest.right > W) {              // 0x004e723a JLE
                f->rcSrc.right = W - a;             // [+0x1c] 0x004e723f
                f->rcDest.left = f->rcDest.right - f->width; // 0x004e724a..0x004e7252
                f->rcDest.right = W;                // MOVSX reload 0x004e7258
            }
        }
        a = f->rcDest.top;                          // 0x004e726b
        if (a < 0) {                                // 0x004e7270 JGE
            f->rcSrc.top = -a;                      // [+0x18] 0x004e7274
            edx = (uint32_t)(f->rcDest.top + f->height);  // EDX = [f+8]+[f+0x28] 0x004e7283
            f->rcDest.bottom = (int32_t)edx;        // [+0x10] 0x004e7285
            f->rcDest.top = 0;                      // 0x004e728e
        } else {
            int32_t H = (int32_t)shh;               // MOVSX word 0x004e7293
            edx = (uint32_t)H;                      // stale EDX when the JLE at 0x004e729d is taken
            if (f->rcDest.bottom > H) {
                f->rcSrc.bottom = H - a;            // [+0x20] 0x004e729f
                f->rcDest.top = f->rcDest.bottom - f->height;    // 0x004e72a7..0x004e72b2
                f->rcDest.bottom = (int32_t)g_nScreenHeight_5b7834; // reload 0x004e72b8
            }
        }
        CAnimatedSprite_BlitWithBackground(self->pCur, surf,
                (edx & 0xffffff00u) | (uint32_t)g_nBlitPage_5bc4d4);   // 0x004e72c5..0x004e72d4
        if (self->pCur->frameCount > 1)             // 0x004e72dc CMP word +0x5c,1 JLE
            CAnimatedSprite_AdvanceFrameFixedPoint(self->pCur,
                    self->pRates[(int32_t)self->nActive]);    // MOVSX +2, rates*4 0x004e72e3..0x004e72ee
    }
    self->pPrev2 = self->pPrev;                     // 0x004e72f3/0x004e72f9
    self->pPrev = self->pCur;                       // 0x004e72fd
}
RE_REPLACE_SIG(0x004e7130, CursorGallery_RenderSoftwareCursorAt, "menu", "a1e04b5700");

// 0x004e7310: thiscall(self, surface), RET 4 (asm 0x004e7310..0x004e735c re-read this session).
// Runs only with no software cursor manager ([0x00574be0] == 0) AND byte [0x005b7fe4] == 0;
// restores the background of pPrev2 when [0x005b7bd4] == 2 else pPrev, via
// CAnimatedSprite_RestoreBackground(s, surf, page). The page byte is pushed via EAX whose high
// bits are provably 0 (EAX held the NULL [0x00574be0] before MOV AL at 0x004e7332/0x004e734c).
void __attribute__((thiscall)) CursorGallery_RestoreCursorBackground(CMouseCursorGallery *self,
        void *surf)
{
    if (g_pSoftwareCursorManager != 0)              // 0x004e7317 JNZ
        return;
    if (g_bSoftwareBlit_5b7fe4 != 0)          // 0x004e7319/0x004e7320 JNZ (byte)
        return;
    if (g_nDrawPage_5b7bd4 == 2) {                  // 0x004e7322 CMP byte,2
        CAnimatedSprite *s = self->pPrev2;          // [+0x24] 0x004e732b
        if (s != 0)
            CAnimatedSprite_RestoreBackground(s, surf, (uint32_t)g_nBlitPage_5bc4d4);
        return;
    }
    CAnimatedSprite *s = self->pPrev;               // [+0x20] 0x004e7345
    if (s != 0)
        CAnimatedSprite_RestoreBackground(s, surf, (uint32_t)g_nBlitPage_5bc4d4);
}
RE_REPLACE_SIG(0x004e7310, CursorGallery_RestoreCursorBackground, "menu", "a1e04b5700");

// ================================================================================================
// M035 part 3 (milestone I20, session 55): the last 7 of the 25 functions in
// M035_reply_part1..3.txt: 0x004e7520 (options-page callback binding), 0x004e7ac0 (music volume
// apply), 0x004e8eb0 / 0x004e9090 / 0x004e90a0 / 0x004e90d0 (keybind capture + hover tooltip),
// 0x004e9550 (CMenuEngine sliding-door state machine + outside-click close).
//
// Re-verified THIS session against decomp/strat_all.asm slices 301120..303130 (0x004e9550 in
// full: prologue, jump table, all 8 cases, the 0x004e9ce9..0x004e9da6 tail with its RET-less
// ADD ESP,8 + RET epilogue) and Ghidra decompiles of 0x004e7ac0 / 0x004e90d0 / 0x004e9550;
// read_memory THIS session confirmed the volume table 0x56e988, the keymap-index list 0x56bc28
// (27 entries, zero-terminated), and 0x53d7b0 = 6f 12 83 3a = 0.001f.
//
// Conventions verified at the call sites in decomp/strat_all.asm THIS session (PUSH order + RET n,
// no caller ADD ESP where RET n covers it):
//   - 0x4f3e50 / 0x4f3e90: thiscall(page, id|label, callback), RET 8 (PUSH cb; PUSH id|label).
//   - 0x4f3ee0: thiscall(page), RET 0 (0x004e9074).
//   - 0x520930 / 0x520cb0 / 0x5208a0 / 0x5220f0: thiscall on *0x5b78c8 (g_SoundMgr_5b78c8), RET 4 / 8 /
//     8 / 4. The first three are already rebuilt in msound.cpp as Sound_Pause (2501),
//     Sound_SetVolume (2506) and Sound_Play (2500) - same names used here, called by VA.
//   - 0x4e0a80 FK_PopKey (thiscall on 0x5eefc8, RET 8) and 0x4e1760 FM_GetLeftPress (thiscall on
//     0x5b9cdc, 3 stack args, RET 0xc) - already rebuilt in fastkey.cpp / fastmouse.cpp; here
//     called by VA. 0x4e19e0 flush uses the existing Mouse_FlushEvents macro (fastcall).
//   - 0x504710 fastcall(text (ECX), &w (EDX), &h stack) RET 4; 0x5047d0 thiscall(x, y, text, 8,
//     0x140) RET 0x14 returning this; 0x504b20 dtor RET 0; 0x504b40 render(surf) RET 4.
//   - 0x502220 Surface_SoftwareBlit fastcall(src (ECX), srcRect (EDX), dst, dstRect, flags) RET 0xc
//     (Ghidra shows (dst, dstRect, flags) only - the RE_NOTES/M036 correction is the fastcall
//     form, confirmed again at 0x004e9a4b..0x004e9a5e and 0x004e9b21..0x004e9b30 this session).
//   - 0x502580 SoftwareFillSurfaceRect fastcall(surf (ECX), rect (EDX), colour, flags) RET 8
//     (0x004e9901..0x004e990d, 0x004e99bc..0x004e99c7).
//   - 0x500d80 ConvertColor1555ToNative16Bit fastcall(ECX=colour1555) -> AX; no stack cleanup at
//     0x004e998f / 0x004e9994 AND 0xffff.
//   - 0x503cb0 / 0x5039c0 / 0x503b30: thiscall(sprite, surface, page), RET 8 (PUSH page; PUSH
//     surf) - the two existing CAnimatedSprite_ macros plus a new one for 0x503b30.
//   - DDraw path: vtable +0x14 Blt / +0x1c BltFast through the raw surface pointer, callee pops
//     (cursor.h COM helpers pattern); the DDBLTFX for the case-6 colour fill is the minimal
//     layout written by the original (dwSize 0x64 at +0x0a8 (0x004e98eb), dwFillColor at +0x0f8
//     (0x004e98f1)). Only the front-buffer BltFast result is stored, to 0x5b3a50.
//   - 0x4a43c0 GameClock_GetElapsedTimeMs: thiscall on 0x5bd928; returns [0x5bd964] when the
//     pause count [0x5bd960] != 0 else timeGetTime()-[0x5bd968] (AI name kept; call sites
#include <mmsystem.h>   // M126a: declaration for the direct timeGetTime call
//     0x004e9c2a/0x004e9c3c set ECX = 0x5bd928).
//   - 0x509f80 ResetAllMainMenuButtons: cdecl(void) - no ECX/stack set up at 0x004e9bb3/0x004e9c95.
// Deviations from the reply (both are reply bugs, fixed here, not faithful-asm differences):
//   - case 0/7 dirty-rect call: the reply macro P3g_BackPage expanded unparenthesised into
//     `(uint8_t)0x5bc4d4, 0` - the third argument disappeared. Passed via a local instead.
//   - 0x004e9d5f condition: the reply wrote `B || C || D && E` (== B || C || (D && E)); the asm
//     is `B || (C && D || (C && !D && E))` == B || (C && (D || E)) (0x004e9d74..0x004e9d83).
// Corrections to the reply's naming:
//   - *0x00574be0 is NOT a "player object": it is the software cursor manager (g_pSoftwareCursor-
//     Manager, cursor.h); state 0 writes bSaveUnder1Valid (+0x94) = 0 and bSaveUnderBothBuffers
//     (+0x54) = 1 (0x004e9cba / 0x004e9cc0, re-read this session).
//   - 0x004e9090 starts with the SAME 5 bytes as 0x004e8eb0 (a1 1c f3 5e 00, MOV EAX,[0x5ef31c],
//     asm lines 301714/301877). check_hooks requires each signature to be exactly as long as the
//     5-byte patch, so both rows carry that same 5-byte signature (each verified at its own VA);
//     0x004e90a0 starts MOV ECX,[0x5ef324] (8b 0d 24 f3 5e, asm line 301883).
// The popup trace for 0x004e9550 moves from src/debug/popup_trace.cpp into this rebuild, gated by
// the same STRAT_RE_TRACE_POPUP environment variable; the RE_WRAP in popup_trace.cpp is deleted.

#include <stdlib.h> // getenv (popup trace switch)
#include <string.h> // memcpy (the 0x55-dword options copy at 0x004e7a0f)

#ifdef STRAT_STANDALONE
// GLOBAL scope on purpose: the 0x00426e60 body below (and its note) live inside the anonymous
// namespace opened right after this; declaring it in there would make menu.o reference a TU-local
// (anonymous namespace) symbol that d3dapp.o's global definition cannot satisfy (link error seen
// in build.ps1 -Standalone, session 316).
void MenuFrameStep_Init(void);                 // 0x0050a170 body, src/game/d3dapp.cpp
// The three frame-step bodies of M127g-3 (defined at GLOBAL scope further below, next to
// MissionFrameHandler_ReturnToMenu). extern "C": src/game/net_opcodes.cpp re-declares the
// first two and compares/stores their addresses (0x0040e41a/437/463).
extern "C" void Menu_FrameStep_00426580(void);
extern "C" void Menu_FrameStep_004266c0(void);
extern "C" void Menu_FrameStep_00426970(void);
#endif

namespace {

// ---- part 3 data layouts (offsets from the asm slices named above) ----

// CGameOptions (0x154 bytes, the 0x55-dword REP MOVSD copy 0x5ef048 -> 0x5ef1b0 at the end of
// 0x004e7520, 0x004e7a0f..0x004e7a1e). Only the fields this part reads/writes.
struct GameOptions {
    uint8_t  unk_00[0x24];
    int32_t  musicVolume;            // +0x24 index into the volume table at 0x56e988
    uint8_t  keymap[0x154 - 0x28];   // +0x28 scancodes per keymap slot
};
static_assert(sizeof(GameOptions)           == 0x154, "GameOptions size");
static_assert(offsetof(GameOptions, musicVolume) == 0x24, "GameOptions.musicVolume");
static_assert(offsetof(GameOptions, keymap)      == 0x28, "GameOptions.keymap");

// Stream sound handle chain: handle -> stream object (+0x00) -> state block (+0x18); state
// byte +0x0c == 3 means paused (checked at 0x004e7b0d..0x004e7b15 / 0x004e7b90..0x004e7b98).
struct SoundStreamState {
    uint8_t unk_00[0x0c];
    uint8_t status;                  // +0x0c 3 = paused
};
static_assert(offsetof(SoundStreamState, status) == 0x0c, "SoundStreamState.status");
struct SoundStreamObj {
    uint8_t          unk_00[0x18];
    SoundStreamState *state;         // +0x18 (0x004e7b0d MOV EAX,[eax+0x18]; TEST; JZ)
};
static_assert(offsetof(SoundStreamObj, state) == 0x18, "SoundStreamObj.state");

// Key-binding capture widget (0x5ef31c): the byte +0x60 indexes the slot->map-index table.
struct KeyBindWidget {
    uint8_t unk_00[0x60];
    uint8_t keySlot;                 // +0x60 index into byte table 0x56bbce
};
static_assert(offsetof(KeyBindWidget, keySlot) == 0x60, "KeyBindWidget.keySlot");

// Key-name table entry at 0x56bc4c + key*8 (0x004e8fc2 CMP byte [key*8+0x56bc4c],0).
struct KeyNameEntry {
    uint8_t bindable;                // +0x00 != 0: the key may be bound
    uint8_t unk_01[7];
};
static_assert(sizeof(KeyNameEntry) == 8, "KeyNameEntry size");

// Minimal DDBLTFX: dwSize (+0x00, written 0x64), dwDDFX (+0x04, the DDBLT_*_DD* mirror flags 2/4/6
// used by the border/ornament blts at 0x004eac00/0x004eadb0) and dwFillColor (+0x50) are touched;
// the full struct is 0x64 bytes (dwSize value). <ddraw.h> is not pulled into this TU.
struct MenuBltFx {
    uint32_t dwSize;                 // +0x000 = 0x64
    uint32_t dwDDFX;                 // +0x004 DDBLTFX dwDDFX (0, 2, 4 or 6 at these call sites)
    uint8_t  pad_08[0x50 - 0x08];
    uint32_t dwFillColor;            // +0x050
    uint8_t  pad_54[0x64 - 0x54];
};
static_assert(sizeof(MenuBltFx)              == 0x64, "MenuBltFx size");
static_assert(offsetof(MenuBltFx, dwDDFX)    == 0x04, "MenuBltFx.dwDDFX");
static_assert(offsetof(MenuBltFx, dwFillColor) == 0x50, "MenuBltFx.dwFillColor");

// CMenuPage page header as used by the sliding-door menu engine: the page linked list head is
// 0x005b7bd8 (0x004ea0b3 MOV EAX,[0x005b7bd8]) and OpenMenuPage writes the page position at
// +0x04/+0x08 (0x004ea18b MOV [EBX+0x4],EAX / 0x004ea196 MOV [EBX+0x8],EAX) and reads its size at
// +0x0c/+0x10 (page->w at 0x004ea113, page->h in the menuH sum). Widgets chain (+0x20) belongs to
// the later chunks; declared as a pointer here.
struct CMenuPage {
    int32_t      unk_00;               // +0x00
    int32_t      x;                    // +0x04
    int32_t      y;                    // +0x08
    int32_t      w;                    // +0x0c
    int32_t      h;                    // +0x10
    int32_t      unk_14;               // +0x14
    CMenuPage   *next;                 // +0x18 (0x004ea0c4 MOV EAX,[EAX+0x18] page walk)
    int32_t      unk_1c;               // +0x1c gap: the widgets read uses +0x20 (0x004ebd87 MOV EAX,[EDX+0x20])
    CMenuWidget *widgets;              // +0x20 widget sibling chain (read at 0x004ebd87 in 0x004ebc10)
};
static_assert(offsetof(CMenuPage, widgets) == 0x20, "CMenuPage.widgets");
static_assert(offsetof(CMenuPage, unk_1c) == 0x1c, "CMenuPage.unk_1c");
static_assert(offsetof(CMenuPage, x)     == 0x04, "CMenuPage.x");
static_assert(offsetof(CMenuPage, y)     == 0x08, "CMenuPage.y");
static_assert(offsetof(CMenuPage, w)     == 0x0c, "CMenuPage.w");
static_assert(offsetof(CMenuPage, h)     == 0x10, "CMenuPage.h");
static_assert(offsetof(CMenuPage, next)  == 0x18, "CMenuPage.next");

// Doubly-linked RECT node of the engine's box list (head +0x120 / tail +0x124). Freed one node at
// a time by 0x004ea411..0x004ea42e (next read before Mem_Free; node size 0x18).
struct MenuBoxNode {
    RECT        rect;                 // +0x00
    MenuBoxNode *next;                // +0x10
    MenuBoxNode *prev;                // +0x14
};
static_assert(sizeof(MenuBoxNode) == 0x18, "MenuBoxNode size");

// ---- M036 part 2 popup types (offsets from the 0x004ec470..0x004ec9f8 asm read this session) ----
// Popup event node, 0x0c bytes; allocated with CRT_malloc (0x005230f0) at 0x004eb910-ish inside
// 0x004eb700 with NO null check, queued type 0xfffc ("redraw").
struct MenuEvent {
    int16_t    type;      // +0x00 (0xfffc queued by 0x004eb700)
    int16_t    a;         // +0x02
    int16_t    b;         // +0x04
    int16_t    unk_06;    // +0x06
    MenuEvent *next;      // +0x08
};
static_assert(offsetof(MenuEvent, next) == 0x08, "MenuEvent.next");
static_assert(sizeof(MenuEvent) == 0x0c, "MenuEvent size");

// CMenuPopupBase header (0x38). vtbl [0]=scalar deleting dtor(flags) RET 4, [2]=poll() -> AX
// RET 0 (result stored WORD to 0x005bc34c at 0x004ebc35), [3]=draw(dstSurface) RET 4.
struct MenuPopupBase {
    void         **vtbl;     // +0x00
    uint16_t       unk_04;   // +0x04 (poll result echo slot on some popups; zeroed by the creators)
    uint8_t        unk_06[0x0a]; // +0x06
    int32_t        w;        // +0x10 (used by 0x004ec630)
    int32_t        h;        // +0x14
    uint8_t        unk_18[0x10]; // +0x18
    MenuEvent     *events;   // +0x28 event list (ring-walk unlink + free in 0x004ec5a0)
    void          *surf;     // +0x2c IDirectDrawSurface2* frame surface (Blt target of 0x004ec630)
    int32_t        unk_30;   // +0x30
    MenuPopupBase *next;     // +0x34 popup stack link (top in MenuEngine +0x808)
};
static_assert(offsetof(MenuPopupBase, unk_04) == 0x04, "pop.04");
static_assert(offsetof(MenuPopupBase, w)      == 0x10, "pop.w");
static_assert(offsetof(MenuPopupBase, h)      == 0x14, "pop.h");
static_assert(offsetof(MenuPopupBase, events) == 0x28, "pop.events");
static_assert(offsetof(MenuPopupBase, surf)   == 0x2c, "pop.surf");
static_assert(offsetof(MenuPopupBase, unk_30) == 0x30, "pop.30");
static_assert(offsetof(MenuPopupBase, next)   == 0x34, "pop.next");
static_assert(sizeof(MenuPopupBase) == 0x38, "MenuPopupBase size");

// The three concrete popups: allocation size / vtable VA from the MOV [EAX],... stores in
// 0x004ec470/0x004ec4e0/0x004ec540 (their vtables stay in the original image).
struct MenuEngineDropdownPopup {  // renamed session 67 (menu_widgets.h declares a struct named
                                  // MenuDropdownPopup for the I22 popups; this TU keeps its own)
                                  // new 0x54, vtbl 0x0053d7c0 (0x004ec483)
    MenuPopupBase base;           // +0x00
    uint32_t      unk_38;         // +0x38
    uint32_t      unk_3c;         // +0x3c
    uint8_t       unk_40;         // +0x40
    uint8_t       unk_41;         // +0x41
    uint8_t       unk_42[4];      // +0x42
    uint16_t      unk_46;         // +0x46
    uint16_t      unk_48;         // +0x48
    uint16_t      unk_4a;         // +0x4a
    uint32_t      unk_4c;         // +0x4c
    uint32_t      unk_50;         // +0x50
};
static_assert(sizeof(MenuEngineDropdownPopup) == 0x54, "MenuEngineDropdownPopup size");
struct MenuSliderPopup {          // new 0x5c, vtbl 0x0053d7d8 (0x004ec4f3)
    MenuPopupBase base;           // +0x00
    uint32_t      unk_38;         // +0x38
    uint32_t      unk_3c;         // +0x3c
    uint32_t      unk_40;         // +0x40
    uint8_t       unk_44;         // +0x44
    uint8_t       unk_45;         // +0x45
    uint16_t      unk_46;         // +0x46
    uint8_t       unk_48[0x14];   // +0x48
};
static_assert(sizeof(MenuSliderPopup) == 0x5c, "MenuSliderPopup size");
struct MenuEngineConfirmPopup {   // renamed session 67: menu_widgets.h defines MenuConfirmPopup
                                  // new 0x6c, vtbl 0x0053d7f0 (0x004ec553); +0x38 NOT initialised
    MenuPopupBase base;           // +0x00
    uint32_t      unk_38;         // +0x38
    uint32_t      unk_3c;         // +0x3c
    uint32_t      unk_40;         // +0x40
    uint8_t       unk_44;         // +0x44
    uint8_t       unk_45;         // +0x45
    uint8_t       unk_46[0x26];   // +0x46
};
static_assert(sizeof(MenuEngineConfirmPopup) == 0x6c, "MenuEngineConfirmPopup size");

// CMenuEngine (the sliding-door menu object, ECX of 0x004e9550, *0x005bda78). Offsets re-read
// from the 0x004e9550 asm this session; M036_reply names the same layout - a later merge shares
// one definition. (bordersLoaded/+0x01 state ... per case bodies below.)
// M036 part 1 filled the +0x08..+0x54 animation fields, +0x98 drawRect, +0x10c page pointer,
// +0x120 box list and the ten CSpriteSurfaces at +0x130 (stride 0x3c, up to the doors at +0x388);
// every offset below comes from the 0x004e9dd0..0x004eb250 asm read this session.
// +0x808..+0x814 (activePopup, unk_80c, dirtyTracker) come from the ctor/Destruct/OpenMenuPage asm.
struct MenuEngine {
    uint8_t  bordersLoaded;          // +0x000 0 -> 0x004ea5b0 loads the border sprites
    int8_t   state;                  // +0x001 state machine 0..7 (MOVSX + JA to the tail)
    uint8_t  unk_002;                // +0x002 zeroed by the ctor (0x004e9e8c-ish byte clears)
    uint8_t  reopenFlag;             // +0x003 6 -> 3 reopen path (== FlagsView5bda78.b03);
                                     // OpenMenuPage also uses it as the page-list INDEX: it walks
                                     // [0x005b7bd8]->next (byte+0x18) that many steps (0x004ea0be)
    uint8_t  closeReason;            // +0x004 set to 4 on an outside click (== b04)
    uint8_t  unk_005;                // +0x005
    uint8_t  playOpenSound;          // +0x006 UI cue latch, cleared after playing
    uint8_t  unk_007;                // +0x007
    int16_t  menuW;                  // +0x008 menu size WORD (WORD-sized math, 0x004ea108)
    int16_t  menuH;                  // +0x00a (0x004ea127)
    int16_t  doorStep;               // +0x00c door open/close step counter, 0..10
    uint16_t fillColor;              // +0x00e close-fill colour (zero-extended, 0x004e98e7)
    int32_t  frontBlitCount;         // +0x010 frames blitted to the front buffer
    int32_t  irisCounter;            // +0x014 iris frames counted (>= 10 -> full frame rect)
    float    doorSpeedX;             // +0x018 (menuW/2 - sprites[2].width) * 0.1f
    float    doorSpeedY;             // +0x01c same from menuH/2 and sprites[2].height
    float    doorOffX;               // +0x020 current door offset (float, (int16)(int) when used)
    float    doorOffY;               // +0x024
    float    irisStepL;              // +0x028 (cursorX - frameRect.left) / 10 (integer /10)
    float    irisL;                  // +0x02c current left edge
    float    irisStepR;              // +0x030
    float    irisR;                  // +0x034
    float    irisStepT;              // +0x038
    float    irisT;                  // +0x03c
    float    irisStepB;              // +0x040
    float    irisB;                  // +0x044
    RECT     irisRect;               // +0x048 current iris rect (clamped to the screen); ends at
                                     // +0x58 where frameRect begins
    RECT     frameRect;              // +0x058 screen pos / inclusive click hit-test rect
    RECT     frameSrcRect;           // +0x068 src rect on the work surface
    RECT     innerRect;              // +0x078 inner (text area) rect
    RECT     textSrcRect;            // +0x088 src rect on the text layer surface
    RECT     drawRect;               // +0x098 scratch rect for the border blts (0x004eaa60..)
    MenuBltFx fx;                    // +0x0a8 colour-fill blt fx block
    CMenuPage *menuPage;             // +0x10c selected page of the 0x005b7bd8 list (0x004ea0b8)
    CMenuWidget *hover;              // +0x110 widget under the mouse (set by 0x004ebc10 hit test)
    CMenuWidget *hover0;             // +0x114 hover history (shifted each frame 0x004ebd63..)
    CMenuWidget *hover1;             // +0x118
    CMenuWidget *hover2;             // +0x11c (hover text drawn from this chain at 0x004ebf96..)
    MenuBoxNode *boxHead;            // +0x120 box list head (0x004ea411 walk)
    MenuBoxNode *boxTail;            // +0x124 zeroed with it
    void    *workSurface;            // +0x128 menu frame work surface (surfBack in M036_reply)
    void    *textSurface;            // +0x12c text layer surface (surfText)
    CSpriteSurface sprites[10];      // +0x130 .. +0x387 border/ornament sprites (stride 0x3c)
    CAnimatedSprite doors[8];        // +0x388 .. +0x628 sliding doors (step 0x60; anims[0..7])
    CAnimatedSprite bars[4];         // +0x688, +0x6e8, +0x748, +0x7a8 inner bars (anims[8..11])
    MenuPopupBase *activePopup;      // +0x808 popup stack top (pushed by 0x004ec470/4e0/540)
    MenuPopupBase *popupIter;        // +0x80c walk pointer of the 0x004eb700 popup loop
    void     *dirtyTracker;          // +0x810 CDirtyRectTracker* from the ctor (0x004feb80)
};
static_assert(offsetof(MenuEngine, bordersLoaded) == 0x000, "MenuEngine.bordersLoaded");
static_assert(offsetof(MenuEngine, state)         == 0x001, "MenuEngine.state");
static_assert(offsetof(MenuEngine, reopenFlag)    == 0x003, "MenuEngine.reopenFlag");
static_assert(offsetof(MenuEngine, closeReason)   == 0x004, "MenuEngine.closeReason");
static_assert(offsetof(MenuEngine, playOpenSound) == 0x006, "MenuEngine.playOpenSound");
static_assert(offsetof(MenuEngine, menuW)         == 0x008, "MenuEngine.menuW");
static_assert(offsetof(MenuEngine, menuH)         == 0x00a, "MenuEngine.menuH");
static_assert(offsetof(MenuEngine, doorStep)      == 0x00c, "MenuEngine.doorStep");
static_assert(offsetof(MenuEngine, fillColor)     == 0x00e, "MenuEngine.fillColor");
static_assert(offsetof(MenuEngine, frontBlitCount)== 0x010, "MenuEngine.frontBlitCount");
static_assert(offsetof(MenuEngine, irisCounter)   == 0x014, "MenuEngine.irisCounter");
static_assert(offsetof(MenuEngine, doorSpeedX)    == 0x018, "MenuEngine.doorSpeedX");
static_assert(offsetof(MenuEngine, doorSpeedY)    == 0x01c, "MenuEngine.doorSpeedY");
static_assert(offsetof(MenuEngine, doorOffX)      == 0x020, "MenuEngine.doorOffX");
static_assert(offsetof(MenuEngine, doorOffY)      == 0x024, "MenuEngine.doorOffY");
static_assert(offsetof(MenuEngine, irisStepL)     == 0x028, "MenuEngine.irisStepL");
static_assert(offsetof(MenuEngine, irisL)         == 0x02c, "MenuEngine.irisL");
static_assert(offsetof(MenuEngine, irisStepR)     == 0x030, "MenuEngine.irisStepR");
static_assert(offsetof(MenuEngine, irisR)         == 0x034, "MenuEngine.irisR");
static_assert(offsetof(MenuEngine, irisStepT)     == 0x038, "MenuEngine.irisStepT");
static_assert(offsetof(MenuEngine, irisT)         == 0x03c, "MenuEngine.irisT");
static_assert(offsetof(MenuEngine, irisStepB)     == 0x040, "MenuEngine.irisStepB");
static_assert(offsetof(MenuEngine, irisB)         == 0x044, "MenuEngine.irisB");
static_assert(offsetof(MenuEngine, irisRect)      == 0x048, "MenuEngine.irisRect");
static_assert(offsetof(MenuEngine, frameRect)     == 0x058, "MenuEngine.frameRect");
static_assert(offsetof(MenuEngine, frameSrcRect)  == 0x068, "MenuEngine.frameSrcRect");
static_assert(offsetof(MenuEngine, innerRect)     == 0x078, "MenuEngine.innerRect");
static_assert(offsetof(MenuEngine, textSrcRect)   == 0x088, "MenuEngine.textSrcRect");
static_assert(offsetof(MenuEngine, drawRect)      == 0x098, "MenuEngine.drawRect");
static_assert(offsetof(MenuEngine, fx)            == 0x0a8, "MenuEngine.fx");
static_assert(offsetof(MenuEngine, menuPage)      == 0x10c, "MenuEngine.menuPage");
static_assert(offsetof(MenuEngine, hover)         == 0x110, "MenuEngine.hover");
static_assert(offsetof(MenuEngine, hover0)        == 0x114, "MenuEngine.hover0");
static_assert(offsetof(MenuEngine, hover1)        == 0x118, "MenuEngine.hover1");
static_assert(offsetof(MenuEngine, hover2)        == 0x11c, "MenuEngine.hover2");
static_assert(offsetof(MenuEngine, popupIter)     == 0x80c, "MenuEngine.popupIter");
static_assert(offsetof(MenuEngine, boxHead)       == 0x120, "MenuEngine.boxHead");
static_assert(offsetof(MenuEngine, boxTail)       == 0x124, "MenuEngine.boxTail");
static_assert(offsetof(MenuEngine, workSurface)   == 0x128, "MenuEngine.workSurface");
static_assert(offsetof(MenuEngine, textSurface)   == 0x12c, "MenuEngine.textSurface");
static_assert(offsetof(MenuEngine, sprites)       == 0x130, "MenuEngine.sprites");
static_assert(offsetof(MenuEngine, doors)         == 0x388, "MenuEngine.doors");
static_assert(offsetof(MenuEngine, bars)          == 0x688, "MenuEngine.bars");
static_assert(offsetof(MenuEngine, activePopup)   == 0x808, "MenuEngine.activePopup");
static_assert(offsetof(MenuEngine, dirtyTracker)  == 0x810, "MenuEngine.dirtyTracker");
static_assert(sizeof(MenuEngine) == 0x814, "MenuEngine size must be 0x814");

// ---- part 3 globals (all VAs seen in the asm this session) ----
#define g_EditKeymap_5ef1d8         (((GameOptions *)g_OptionsEdit_5ef1b0)->keymap)    // == 0x5ef1b0 + 0x28
                                      // *0x005b85d4 = g_hMusicStream (savegame.h): currently playing stream
// game clock object 0x5bd928 (fields; 0x5bd938/0x5bd94c are g_GameMs/g_TickCounter in projectile.h)
                                      // 6f 12 83 3a in original/strat.exe, session 58)

// IAT slots: 0x006007b0 is imp_timeGetTime (cursor.h). 0x00600504 needs its own typedef.
#define imp_GetTickCount            GetTickCount
// 0x00600570 = Sleep IAT slot: 0x004ea028 PUSH 0x8 / CALL [0x00600570] with no ADD ESP afterwards
// -> __stdcall RET 4.
typedef void (__stdcall *SleepFn)(uint32_t);
#define imp_Sleep                   Sleep

// ---- M036 part 1 globals (all VAs seen in the 0x004e9dd0..0x004eb250 asm this session) ----
#define g_pMenuArchive_5b8870       ((uint32_t)0x005b8870)            // frame/sprite archive object: its
                                      // ADDRESS is pushed (PUSH 0x5b8870 at 0x004ea5ea/0x004ea65b) and the
                                      // loaders declare the parameter as uint32_t (see 0x00503620 above),
                                      // xref.py finds no CALL sites because it is not a pointer read
                                      // cd cc cc 3d in original/strat.exe, session 58; W8: the
                                      // earlier "0x3DCCCCCC (Ghidra read_memory)" was a bit wrong)
                                      // cd cc cc 3a, session 58)
                                      // 89 88 08 3b in original/strat.exe, session 58). W8: the
                                      // session-56 comment read this as 0x3B888889 = 1/240 via a
                                      // Ghidra read_memory misread; the digest's 1/480 was right.

// ---- COM vtable helper (cursor.h pattern; only +0x1c BltFast is new here, +0x14 Blt is DDSurf_Blt) ----
static inline HRESULT DDSurf_BltFast(IDirectDrawSurface2 *p, DWORD x, DWORD y,
        IDirectDrawSurface2 *pSrcSurf, RECT *pSrcRect, DWORD dwFlags) {
    return ((HRESULT (__stdcall *)(IDirectDrawSurface2 *, DWORD, DWORD, IDirectDrawSurface2 *, RECT *, DWORD))
            (*(void ***)p)[0x1c / 4])(p, x, y, pSrcSurf, pSrcRect, dwFlags);
}

// ---- part 3 callees at 0x4f3e50/0x4f3e90/0x4f3ee0 ----
// I24 part 1 (session 67) REBUILT these three as functions defined at the end of this TU and
// hooked them at their VAs, so the earlier call sites now run our C directly. Conventions
// re-read from the asm this session (see the bodies): thiscall(page, id|label, cb) RET 8 /
// thiscall(page) RET 0. The `void *page` keeps every existing call site compiling unchanged;
// the bodies cast to CMenuPage *.
int32_t __attribute__((thiscall)) MenuPage_BindCallbackByControlId(void *page, int32_t controlId, void *cb);
int32_t __attribute__((thiscall)) MenuPage_BindCallbackByLabel(void *page, const char *label, void *cb);
void __attribute__((thiscall)) MenuPage_InvokeAllCallbacksRecursive(void *page);
// 0x520930/0x5208a0: thiscall on sound system (handle[, loops]), RET 4 / RET 8 (msound.cpp names).
#define Sound_Pause                  RE_FUNC(void (__thiscall *)(void *, void *), 0x00520930)
#define Sound_Play                   RE_FUNC(void (__thiscall *)(void *, void *, int), 0x005208a0)
// 0x520cb0 RET 8: msound.cpp rebuilds the body (396) as __stdcall(handle, volume); the body does
// not read ECX, so passing the sound system in ECX reproduces the 0x004e7ac0 call sites either way.
#define Sound_SetVolume              RE_FUNC(int (__thiscall *)(void *, void *, int), 0x00520cb0)
// 0x4e0a80 (fastkey.cpp body): thiscall(queue, out key byte, out valid byte), RET 8.
#define FK_PopKey                    RE_FUNC(void (__thiscall *)(void *, uint8_t *, uint8_t *), 0x004e0a80)
// 0x4e1760 (fastmouse.cpp body): thiscall(mgr, out pressed, out x, out y), RET 0xc; non-zero in
// EAX when a left click is pending. 0x004e9cf1..0x004e9cf5 passes three NULLs.
#define FM_GetLeftPress              RE_FUNC(int (__thiscall *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1760)
// tooltip box helpers (sprite.h documents the 0x28-byte CTooltipBox and the ctor here).
#define MeasureTooltipDimensions     RE_FUNC(void (__fastcall *)(const char *, int16_t *, int16_t *), 0x00504710) // RET 4
#define CTooltipBox_Ctor             RE_FUNC(CTooltipBox *(__thiscall *)(CTooltipBox *, int16_t, int16_t, const char *, int, int), 0x005047d0) // RET 0x14, returns this
#define CTooltipBox_Destruct         RE_FUNC(void (__thiscall *)(CTooltipBox *), 0x00504b20)
#define CTooltipBox_Render           RE_FUNC(void (__thiscall *)(CTooltipBox *, void *), 0x00504b40) // RET 4
// ---- M036 part 2 globals / callees (all VAs and conventions from the 0x004eb3f0..0x004ec9f8
// asm read this session) ----
// 0x004e1730 / 0x004e1740: fastmouse.cpp rebuilds these as cdecl(void) (comment at its 263);
// the original also gets ECX=0x005b9cdc at the call sites but the state read does not use it.
#define FM_IsLeftDown              RE_FUNC(int (__cdecl *)(void), 0x004e1730)
#define FM_IsRightDown             RE_FUNC(int (__cdecl *)(void), 0x004e1740)
#define FM_GetRightPress           RE_FUNC(int (__thiscall *)(void *, uint32_t *, int32_t *, int32_t *), 0x004e1800) // RET 0xc
// Font manager calls (0x004ff140 is RE_REPLACE'd in font.cpp as
// CFontManager_SelectAndLoadFont since I28 chunk 1d):
#define CFontManager_SelectAndLoadFont RE_FUNC(uint8_t (__thiscall *)(void *, uint8_t), 0x004ff140) // RET 4, AL==0 on success
#define CFontManager_DrawTextLine   RE_FUNC(CFontManager_DrawTextLineFn, 0x4ffc10) // H1: was Font_DrawTextLine; token-identical to menu_widgets.h:481 (typedef = void *fm, const char *s, void *surfOrColor, int x, y, flags, maxw)
// Popup vtables stay in the original image (MOV [EAX],<imm> stores seen at 0x004ec483/4f3/553
// and the base-vtable store 0x004ec5a6):
// Fill-failure messages in the image (Ghidra read_memory 0x56c71c.. this session):
// Key state bytes for the Esc-shortcut test at 0x004ec039..0x004ec04f.
// msound.h declares these at its 558/560/567 with the same token text (msound.h is not
// reachable from this TU); copied verbatim so a future double inclusion stays harmless.
// Conventions: 0x403f60 bare RET stub (ECX = message, called twice on the fill failure in
// the 0x004ebc81 block), 0x4ad770 fatal exit (ECX = message, TEST-after-call sites in
// 0x004eb9a0), CRT_malloc at 0x004eb910-ish (cdecl, no NULL check).
#define NullSub_00403f60              RE_FUNC(void (__fastcall *)(const char *), 0x403f60) // bare RET
#define Explore_FatalErrorExit        RE_FUNC(void (__fastcall *)(const char *), 0x4ad770) // ECX = message
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)

// Popup / widget vtable function types (vtable offsets from the CALL [+0x08]/[+0x0c] sites above):
// (pointer typedefs: C++ cannot cast void* to a function TYPE; msound.h:562 form)
typedef void (__attribute__((thiscall)) *WidgetDrawFn)(CMenuWidget *, void *);           // [0], RET 4
typedef uint8_t (__attribute__((thiscall)) *WidgetClickFn)(CMenuWidget *, int8_t *);     // [2], RET 4, AL = result
typedef void (__attribute__((thiscall)) *WidgetHoverFn)(CMenuWidget *);                  // [3], RET 0 (0x004ebdfa)
typedef uint16_t (__attribute__((thiscall)) *PopupPollFn)(MenuPopupBase *);              // [2], RET 0 (0x004ebc32)
typedef void (__attribute__((thiscall)) *PopupDrawFn)(MenuPopupBase *, void *);          // [3], RET 4 (0x004ebc53)
typedef MenuPopupBase *(__attribute__((thiscall)) *PopupDtorFn)(MenuPopupBase *, uint32_t); // [0], RET 4 (0x004ebc7f)

// The 12 functions of M036 part 1 are rebuilt in this TU (RE_REPLACE_SIG rows at the bottom); the
// Part A call sites above call them by name (cursor.cpp precedent for same-TU hooks).
MenuEngine *__attribute__((thiscall)) MenuEngine_Construct(MenuEngine *self);          // 0x004e9dd0
void       __attribute__((thiscall)) MenuEngine_Destruct(MenuEngine *self);            // 0x004e9f10
void       __attribute__((thiscall)) MenuEngine_OpenMenuPage(MenuEngine *self);        // 0x004e9fd0
void       __attribute__((thiscall)) MenuEngine_ReleaseAllSurfacesAndSprites(MenuEngine *self); // 0x004ea400
void       __attribute__((thiscall)) MenuEngine_LoadBorderSpritesAndCreateSurfaces(MenuEngine *self); // 0x004ea5b0
uint8_t    __attribute__((thiscall)) MenuEngine_AnimateMenuIrisOpen(MenuEngine *self); // 0x004ea8f0
void       __attribute__((thiscall)) MenuEngine_DrawOuterFrameBorders(MenuEngine *self, void *dst);            // 0x004eaa60 RET 4
void       __attribute__((thiscall)) MenuEngine_DrawCenterEdgeOrnaments(MenuEngine *self, void *dst);           // 0x004eac00 RET 4
void       __attribute__((thiscall)) MenuEngine_DrawOuterCornerOrnaments(MenuEngine *self, void *dst);          // 0x004eadb0 RET 4
void       __attribute__((thiscall)) MenuEngine_ResetSlidingDoorPositions(MenuEngine *self);        // 0x004eaf40
uint8_t    __attribute__((thiscall)) MenuEngine_StepSlidingDoorsOpen(MenuEngine *self);             // 0x004eb070
uint8_t    __attribute__((thiscall)) MenuEngine_StepSlidingDoorsClose(MenuEngine *self);            // 0x004eb250
// The 12 functions of M036 part 2 (0x004eb3f0..0x004ec630) are rebuilt further down this TU;
// the Part A / part-1 call sites above call them by name (RE_REPLACE_SIG rows at the bottom).
void       __attribute__((thiscall)) MenuEngine_InitInnerDoorFrameRects(MenuEngine *self);          // 0x004eb3f0
void       __attribute__((thiscall)) MenuEngine_UpdateInnerDoorFrameRects(MenuEngine *self);        // 0x004eb5c0
void       __attribute__((thiscall)) MenuEngine_RenderCurrentMenuPageWidgets(MenuEngine *self, void *dst); // 0x004eb700 RET 4
void       __attribute__((thiscall)) MenuEngine_ClearMenuBackgroundAndDrawBorder(MenuEngine *self); // 0x004eb9a0
void       __attribute__((thiscall)) MenuEngine_ProcessInputAndActivePopups(MenuEngine *self);      // 0x004ebc10
void       __attribute__((thiscall)) MenuEngine_PlayMenuSoundEffect(MenuEngine *self, int sound, int unused); // 0x004ec220 RET 8
void       __attribute__((thiscall)) MenuEngine_ForceRedrawCurrentMenuPage(MenuEngine *self);       // 0x004ec280
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateDropdownListPopup(MenuEngine *self);      // 0x004ec470
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateSliderPopup(MenuEngine *self);            // 0x004ec4e0
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateConfirmPopup(MenuEngine *self);           // 0x004ec540
MenuPopupBase *__attribute__((thiscall)) MenuPopupBase_ScalarDeletingDestructor(MenuPopupBase *self, uint32_t flags); // 0x004ec5a0 RET 4
void       __attribute__((thiscall)) MenuPopupBase_DrawPopupFrameBorders(MenuPopupBase *self);      // 0x004ec630
MenuEngineDropdownPopup *__attribute__((thiscall)) MenuDropdownPopup_ScalarDeletingDestructor(MenuEngineDropdownPopup *self, uint32_t flags); // 0x004eca10 RET 4
// Static helper: the 4x-inlined block 0x004ebc81..0x004ebd3b (render page widgets into the text
// layer, colour-fill innerRect on the work surface, copy text layer into it, clear +0x10).
static void __attribute__((thiscall)) MenuEngine_RedrawInnerArea(MenuEngine *self);
// 0x5059a0: file dialog state machine (M046_reply names it CFileDialogScreen_UpdateAndRender;
// wrapped by src/debug/popup_trace.cpp for the dialog trace).
#define CFileDialogScreen_UpdateAndRender RE_FUNC(void (__thiscall *)(void *), 0x005059a0)
// blitters/pixel helpers (RE_NOTES/M036 names).
#define Surface_SoftwareBlit            RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, const RECT *, void *, const RECT *, int32_t), 0x00502220) // H1 body normalized (identical to menu_widgets.h:486); RET 0xc, EAX 1/0; rebuilt at image_util.cpp 0x00502220
#define SoftwareFillSurfaceRect      RE_FUNC(int (__fastcall *)(void *, RECT *, uint32_t, int), 0x00502580)      // RET 8, 0 = failed (checked at 0x004eb9ec)
#define ConvertColor1555ToNative16Bit RE_FUNC(uint32_t (__fastcall *)(uint32_t), 0x00500d80)
#define CAnimatedSprite_RestoreSaveNewAndBlit RE_FUNC(void (__thiscall *)(CAnimatedSprite *, void *, uint32_t), 0x00503b30) // RET 8
// 0x004eca30: CMenuDropdownPopup NON-deleting destructor (M037_reply names + hooks it there;
// name is canonical). thiscall(this), no stack args: called at 0x004eca13 with ECX=ESI=this and
// no ADD ESP at the caller, plain RET at 0x004ecb17 (asm, session 58). Sets vtbl 0x0053d7c0,
// frees the item-string arrays at +0x38/+0x3C entries (arrays themselves leaked, 0x004eca6e/
// 0x004ecaa0 only store 0), +0x50, then inlines the base teardown (vtbl 0x0053d808, +0x2c
// Release slot 2, +0x30/+0x34 = 0).
#define CMenuDropdownPopup_Dtor RE_FUNC(void (__thiscall *)(MenuEngineDropdownPopup *), 0x004eca30)
// ---- M036 part 1 original callees (conventions checked against decomp/strat_all.asm this session) ----
#define CSpriteSurface_Ctor         RE_FUNC(CSpriteSurface *(__thiscall *)(CSpriteSurface *), 0x00502ef0) // RET 0 (0x004e9de5 loop)
#define CSpriteSurface_Dtor         RE_FUNC(void (__thiscall *)(CSpriteSurface *), 0x00502f30)            // RET 0 (0x004e9f80 loop)
#define CSpriteSurface_ReleaseSurface RE_FUNC(void (__thiscall *)(CSpriteSurface *), 0x00503500)          // RET 0 (0x004ea46a..)
// 0x00502f80 / 0x00503280 load one sheet into a CSpriteSurface (ECX = the destination object at the
// 0x004ea5f1/0x004ea662 call sites; Load4's last two args = width/height scale floats, Load3's last
// arg = scale flag). Both are rebuilt in sprite.cpp (RE_REPLACE) and call Sprites_TrackSurface().
#define SpriteSheet_Load3           RE_FUNC(int (__thiscall *)(CSpriteSurface *, int, uint32_t, int), 0x00502f80) // RET 0xc
#define SpriteSheet_Load4           RE_FUNC(int (__thiscall *)(CSpriteSurface *, int, uint32_t, float, float), 0x00503280) // RET 0x10
// 0x00503780: CAnimatedSprite_LoadFramesFromArchive (0x00503620, RET 0x18) plus the two scale floats.
#define CAnimatedSprite_LoadScaledFramesFromArchive RE_FUNC(int (__thiscall *)(CAnimatedSprite *, uint32_t, uint32_t, int, int, int, float, float), 0x00503780) // RET 0x1c
#define QuickSurfaceCreate          RE_FUNC(void *(__fastcall *)(int, int), 0x00500bc0) // ECX=w EDX=h, RET 0
#define CDirtyRectTracker_Construct RE_FUNC(void *(__attribute__((thiscall)) *)(void *, int), 0x004feb80) // RET 4, returns this (0x004fec43 MOV EAX,ESI; RET 4)
#define CDirtyRectTracker_Destruct  RE_FUNC(void (__thiscall *)(void *), 0x004fec50) // RET 0 (0x004ea57e)
// 0x00425530 flip/present (ECX = flags, returns non-zero on success; rebuilt in d3dapp.cpp as
// D3D_Present since I102/M089d - calls through 0x00425530 land in the rebuild). Call site
// 0x004ea07e: MOV ECX,1; CALL 0x00425530, result not tested.
#define PresentBackBuffer           RE_FUNC(int (__fastcall *)(int), 0x00425530) // RET 0
// CMainMenuBackground (0x5bc4ac object). I32 chunk 1 (session 100) rebuilt these three in this
// TU (RE_REPLACE_SIG rows at the bottom, bodies near it): forward declarations with the same
// `void *` this-parameter so the existing call sites (2653/2684/2741/3889) compile unchanged.
// Canonical names kept: 0x00508ff0 is SetCloudY (M047_reply called it SetCloudVerticalPosition).
void __attribute__((thiscall)) CMainMenuBackground_SetCloudY(void *self, int16_t pos);          // 0x00508ff0 RET 4
void __attribute__((thiscall)) CMainMenuBackground_SnapCloudToBottom(void *self);               // 0x00508fd0
void __attribute__((thiscall)) CMainMenuBackground_ResetState(void *self);                      // 0x00508fb0
// 0x4fed10: thiscall(tracker, RECT*, page, 0), RET 0xc. 0x509f80: cdecl(void) (71 bytes, digest).
#define CDirtyRectTracker_AddDirtyRect RE_FUNC(void (__thiscall *)(void *, RECT *, uint8_t, int), 0x004fed10)
#define ResetAllMainMenuButtons      RE_FUNC(void (__cdecl *)(void), 0x00509f80)
// 0x4a43c0: thiscall on 0x5bd928 -> elapsed ms (respects the pause fields).
#define GameClock_GetElapsedTimeMs   RE_FUNC(uint32_t (__thiscall *)(void *), 0x004a43c0)

// ---- helpers for 0x004e9550 (blocks the original repeats inline) ----

// Restore the background under the 4 inner bars, +0x7a8, +0x748, +0x6e8, +0x688, page 0
// (0x004e9612..0x004e963c and 0x004e98a3..0x004e98e4, RET 8 callees).
static void Menu_RestoreBarsUnderEngine(MenuEngine *s)
{
    void *surf = s->workSurface;
    CAnimatedSprite_RestoreBackground(&s->bars[3], surf, 0);
    CAnimatedSprite_RestoreBackground(&s->bars[2], surf, 0);
    CAnimatedSprite_RestoreBackground(&s->bars[1], surf, 0);
    CAnimatedSprite_RestoreBackground(&s->bars[0], surf, 0);
}

// Move the inner bars (0x004eb5c0), then save+blit them: +0x688, +0x6e8, +0x748, +0x7a8
// (0x004e9646..0x004e9698 and 0x004e99fc..0x004e9a39).
static void Menu_MoveAndDrawEngineBars(MenuEngine *s)
{
    MenuEngine_UpdateInnerDoorFrameRects(s);
    void *surf = s->workSurface;
    CAnimatedSprite_BlitWithBackground(&s->bars[0], surf, 0);
    CAnimatedSprite_BlitWithBackground(&s->bars[1], surf, 0);
    CAnimatedSprite_BlitWithBackground(&s->bars[2], surf, 0);
    CAnimatedSprite_BlitWithBackground(&s->bars[3], surf, 0);
}

// Text layer (+0x12c, src +0x088) onto the work surface at innerRect (+0x078): software
// Surface_SoftwareBlit(..., 1) (0x004e969c..0x004e96c3 / 0x004e9a3b..0x004e9a63) or
// BltFast flag 0x11 (0x004e96c9..0x004e96d9 / 0x004e9a65..0x004e9a80).
static void Menu_BlitMenuTextLayer(MenuEngine *s)
{
    void *work = s->workSurface;
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        Surface_SoftwareBlit(s->textSurface, &s->textSrcRect, work, &s->innerRect, 1);
    } else {
        DDSurf_BltFast((IDirectDrawSurface2 *)work, (DWORD)s->innerRect.left,
                (DWORD)s->innerRect.top, (IDirectDrawSurface2 *)s->textSurface,
                &s->textSrcRect, 0x11);
    }
}

// RestoreSaveNewAndBlit of the 8 doors (+0x388.., step 0x60, page 0) then the edge ornaments
// (0x004e96da..0x004e9780 / 0x004e9a83..0x004e9afa).
static void Menu_DrawDoorsAndCenterOrnaments(MenuEngine *s)
{
    void *surf = s->workSurface;
    for (int i = 0; i < 8; i++)
        CAnimatedSprite_RestoreSaveNewAndBlit(&s->doors[i], surf, 0);
    MenuEngine_DrawCenterEdgeOrnaments(s, surf);
}

// Work surface (src +0x068) to the front buffer at frameRect (+0x058); only the hardware
// BltFast result is stored (0x004e9b57 -> 0x005b3a50). Flag 0x10 on the DDraw path.
static void Menu_BlitEngineWorkToFront(MenuEngine *s)
{
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        Surface_SoftwareBlit(s->workSurface, &s->frameSrcRect, g_pBackBuffer_5fe230,
                &s->frameRect, 0);
    } else {
        g_lastBlitResult_5b3a50 = (int32_t)DDSurf_BltFast(
                (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, (DWORD)s->frameRect.left,
                (DWORD)s->frameRect.top, (IDirectDrawSurface2 *)s->workSurface,
                &s->frameSrcRect, 0x10);
    }
}

// Play the open/close UI cue once when +0x06 is set: cue 2 on the front end, 0xa0 in game
// (0x004e97cf..0x004e97ef / 0x004e9b63..0x004e9b7b; SoundPlayChannel = 0x005220f0, RET 4).
static void Menu_PlayEngineOpenCue(MenuEngine *s)
{
    if (s->playOpenSound != 0)
        SoundPlayChannel(g_SoundMgr_5b78c8, (g_GameMode_5ba2dc == 5) ? 2 : 0xa0);
}

// Colour-fill rect on surf: SoftwareFillSurfaceRect(surf, rect, colour, 0) (0x004e98f7..0x004e9912)
// or IDirectDrawSurface::Blt flags DDBLT_KEYDEST|DDBLT_COLORFILL = 0x1000400 with the engine's
// fx block at +0x0a8 (0x004e9914..0x004e992b / 0x004e99ce..0x004e99e4).
static void Menu_FillEngineRectWithFx(MenuEngine *s, void *surf, RECT *rect, uint32_t colour)
{
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        SoftwareFillSurfaceRect(surf, rect, colour, 0);
    } else {
        DDSurf_Blt((IDirectDrawSurface2 *)surf, rect, 0, 0, 0x1000400, &s->fx);
    }
}

// ---------------------------------------------------------------------------
// M128-fix-4b (session 311): two options-page widget callbacks, rebuilt for
// the standalone exe (LAB_ sub-blocks: no functions.tsv entry, so
// check_hooks.py rule (a) forbids a hook; 128-fix-4 had turned the two binder
// sites below into RE_FUNC name lookups). Asm read THIS session from the pack
// dump, each body complete to its RET. Convention: the click dispatcher calls
// them with ECX = the bound record and EDX = the event code and nothing on the
// stack (both bodies only read ECX/EDX and end in a plain RET), i.e. GCC
// __attribute__((fastcall)). No earlier session named these VAs (grep of src/
// and the AI index: the address only), so the address suffix stays canonical.
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE
// 0x004e7a30 (0x004e7a30..0x004e7a6a), bound to control id 0x1d by
// OptionsMenu_BindWidgetCallbacks below:
//   EDX==1: v = MOVSX word [ECX+8] (0x004e7a4c); cur = [0x005ef2f4]-4
//     (0x004e7a50-59; 0x005ef2f4 = g_OptionsEdit_5ef1b0 + 0x144 =
//     Options::unknown_144, src/game/options.h:26); cur==v -> RET with EAX=v;
//     else [0x005ef2f4] = v+4 (0x004e7a65) and TAIL-JUMP 0x004f4710
//     Options::SetCurrentSettingsName with ECX = 0x005ef1b0 (0x004e7a60).
//   EDX<=4 (!=1) or EDX>6: RET (0x004e7a35-3d); the original leaves EAX at the
//     caller's value on those two paths -> we return 0 (never mimic
//     uninitialised memory).
//   EDX==5/6: word [ECX+8] = low 16 bits of ([0x005ef2f4]-4) (0x004e7a3f-47),
//     RET with EAX = that value.
static int32_t __attribute__((fastcall)) OptionsWidget_Callback_004e7a30(void *self, int32_t ev)
{
    if (ev == 1) {                                              // 0x004e7a30 CMP EDX,1 / JZ 0x004e7a4c
        int32_t v = *(const int16_t *)((uint8_t *)self + 0x8);  // 0x004e7a4c MOVSX EAX,[ECX+8]
        int32_t cur = RE_GLOBAL(int32_t, 0x005ef2f4) - 4;       // 0x004e7a50-59 MOV ECX,[0x5ef2f4]/ADD -4
        if (cur == v) return v;                                 // 0x004e7a5b JZ 0x004e7a4b
        RE_GLOBAL(int32_t, 0x005ef2f4) = v + 4;                 // 0x004e7a5d-65 ADD EAX,4 / MOV [0x5ef2f4],EAX
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e7a60-6a JMP (tail call)
        return 0;                                               // the original returns the void callee's EAX
    }
    if (ev <= 4 || ev > 6) return 0;                            // 0x004e7a35-3d JLE / JG 0x004e7a4b
    int32_t cur = RE_GLOBAL(int32_t, 0x005ef2f4) - 4;           // 0x004e7a3f-44 MOV EAX,[0x5ef2f4]/ADD -4
    *(int16_t *)((uint8_t *)self + 0x8) = (int16_t)cur;         // 0x004e7a47 MOV word [ECX+8],AX
    return cur;                                                 // RET at 0x004e7a4b, EAX = cur
}

// 0x004e9390 (0x004e9390..0x004e93ae), bound to control id 0x41 below:
//   EAX = EDX-1; if 0 RET (EDX==1); EAX -= 2; if != 0 RET (EDX!=3);
//   CMP word [0x005b75e0] (g_nScreenWidth_5b75e0), 0x280 signed, JGE ->
//   byte [ECX+0x65] = 5 (0x004e93aa) else 6 (0x004e93a5); RET. EAX = EDX-3 at
//   every RET (0 for EDX==1 and for EDX==3).
static int32_t __attribute__((fastcall)) OptionsWidget_Callback_004e9390(void *self, int32_t ev)
{
    int32_t a = ev - 1;                                         // 0x004e9390-92 MOV EAX,EDX / DEC EAX
    if (a == 0) return a;                                       // 0x004e9393 JZ 0x004e93ae
    a -= 2;                                                     // 0x004e9395 SUB EAX,0x2
    if (a != 0) return a;                                       // 0x004e9398 JNZ 0x004e93ae
    *(int8_t *)((uint8_t *)self + 0x65) =                       // 0x004e93a5 / 0x004e93aa MOV byte [ECX+0x65]
        (g_nScreenWidth_5b75e0 >= 0x280) ? 5 : 6;               // 0x004e939a-9a3 CMP word / JGE (signed)
    return a;                                                   // a == 0 here
}

// ---- 128-fix-11a batch (session 323): more options-page dispatch callbacks.
// Same convention as OptionsWidget_Callback_004e7a30 above (ECX = the bound
// record, EDX = event code, nothing on the stack; plain RET at the ends).
// Asm read THIS session (pack dump and/or asm.py); each body complete to its RET.

// 0x004e7a70 (0x004e7a70..0x004e7abb), bound to control id 0x10 ("Apply"):
//   EDX==1: JZ 0x004e7a71 lands on the RET at 0x004e7abb (no-op); EDX!=3: RET
//   (0x004e7a73-76). EDX==3: REP MOVSD 0x55 dwords edit(0x5ef1b0)->live(0x5ef048)
//   (0x004e7a7a-89); GameOptions_ApplyToEngineGlobals(live) 0x004f43a0
//   (thiscall RET 0, d3dapp.cpp:10769); Options_Save(live, "Current.str")
//   0x004f4740 (thiscall RET 4, dialogs.cpp:804 - EAX ignored here; string seen
//   at 0x0056c6d0 by Ghidra read_memory THIS session); ApplyMusicVolume 0x004e7ac0
//   on live; MenuPage_InvokeAllCallbacksRecursive 0x004f3ee0 on [0x005ef318].
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7a70(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7a71 JZ / 0x004e7a76 JNZ -> RET 0x004e7abb
    memcpy(g_OptionsLive_5ef048, g_OptionsEdit_5ef1b0, 0x55 * 4); // 0x004e7a7a-89
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f43a0)(g_OptionsLive_5ef048); // 0x004e7a8b-90
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004f4740)(
        g_OptionsLive_5ef048, (const char *)0x0056c6d0);         // 0x004e7a95-9f PUSH 0x56c6d0
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsLive_5ef048); // 0x004e7aa4-a9
    MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x004e7aae-b4 (0x004f3ee0, decl menu.cpp:2044)
}

// 0x004e7bb0 (0x004e7bb0..0x004e7be2), bound to control id 0x11 ("Cancel"):
//   EDX==1: RET (JZ 0x004e7be2 = the RET); EDX!=3: RET (0x004e7bb3-76). EDX==3:
//   REP MOVSD 0x55 dwords live(0x5ef048)->edit(0x5ef1b0) (0x004e7bb8-c9, the
//   REVERSE of 0x004e7a70); ApplyMusicVolume 0x004e7ac0 on live (0x004e7bcb-d0);
//   MenuPage_InvokeAllCallbacksRecursive on [0x005ef318] (0x004e7bd5-db).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7bb0(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7bb1 JZ / 0x004e7bb6 JNZ
    memcpy(g_OptionsEdit_5ef1b0, g_OptionsLive_5ef048, 0x55 * 4); // 0x004e7bba-c9
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsLive_5ef048); // 0x004e7bcb-d0
    MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x004e7bd5-db
}

// 0x004e7bf0 (0x004e7bf0..0x004e7c3e), bound to control id 0x0f ("Quit to menu"):
//   EDX==1 or EDX!=3: RET (0x004e7bf1-7bf6). EDX==3: g_GameActive_5bb2b0 = 0
//   (0x004e7c02); CNetWorldSyncManager_ShutdownAndDestroyGlobal(&g_NetSession_574644, 1)
//   (0x004e7bfd-c6: MOV EDX,1 / MOV ECX,0x574644 = SLOT ADDRESS; fastcall, RET as
//   d3dapp.cpp:3697). If byte g_GameMode_5ba2dc == 5 (menu) skip the UI reset
//   (JZ 0x004e7c34); else [g_pScreen5bbe64 + 1] byte = 0 (0x004e7c1a-1f) and, when
//   g_pCursorGallery_5b78dc != 0, CursorGallery_SetCursorStyle(gallery, 1)
//   (thiscall RET 4; defined in this file at 1515). Always store the menu frame
//   handler VA 0x00426970 into g_frameHandler_5b89b0 (0x004e7c34; the body is rebuilt
//   standalone-only as Menu_FrameStep_00426970 below, M127g-3; proxy keeps the raw VA).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7bf0(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7bf1 JZ / 0x004e7bf6 JNZ -> RET 0x004e7c3e
    g_GameActive_5bb2b0 = 0;                                    // 0x004e7c02
    RE_FUNC(void (__attribute__((fastcall)) *)(void **, int32_t), 0x0041ce00)(
        (void **)&g_NetSession_574644, 1);                      // 0x004e7bfd-c6 (EDX = 1 here, not 0)
    if (g_GameMode_5ba2dc != 5) {                               // 0x004e7c11-18 CMP byte,5 / JZ 0x004e7c34
        *(uint8_t *)((char *)g_pScreen5bbe64 + 1) = 0;          // 0x004e7c1a-1f (no NULL check, as original)
        if (g_pCursorGallery_5b78dc != NULL)                    // 0x004e7c23-2b
            CursorGallery_SetCursorStyle((CMouseCursorGallery *)(uintptr_t)g_pCursorGallery_5b78dc, 1); // 0x004e7c2d-2f
    }
    // M142k: the #ifdef/#else pair that stood here was dead nesting (this body is already
    // inside the standalone-only block of 0x004e7a30 opened at menu.cpp:2309): the #else
    // side could never compile in either build. Kept the standalone side verbatim.
    g_frameHandler_5b89b0 = (void *)&Menu_FrameStep_00426970;   // 0x004e7c34 (menu frame step, body rebuilt M127g-3)
}

// 0x004e7da0 (0x004e7da0..0x004e7db6), bound to control id 0x3f:
//   NO event dispatch: if g_NetSession_574644 != 0 AND EDX != 5, clear the
//   record byte +0x11 and set record byte +6 = 4 (0x004e7dae-b2); RET always
//   (0x004e7db6). (Byte +6 = the widget's state field the dispatcher re-reads;
//   +0x11 = "needs refresh" style flag - only offsets seen, no struct claim.)
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7da0(void *self, int32_t ev)
{
    if (g_NetSession_574644 != NULL && ev != 5) {               // 0x004e7da0-a7 / 0x004e7da9-ac
        *(uint8_t *)((char *)self + 0x11) = 0;                  // 0x004e7dae
        *(uint8_t *)((char *)self + 6)  = 4;                    // 0x004e7db2
    }
}

// 0x004e7dc0 (0x004e7dc0..0x004e7dec), bound to control id 0x40:
//   EDX==1 or EDX!=3: RET (0x004e7dc1-7dc6). EDX==3: [g_pScreen5bbe64 + 1] byte
//   = 0 (0x004e7dc8-cd), CursorGallery_SetCursorStyle(gallery, 1) when the
//   gallery exists (0x004e7dd1-dd), and g_574b40 = 1 (0x004e7de2, the F5 flag).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7dc0(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7dc1 JZ / 0x004e7dc6 JNZ
    *(uint8_t *)((char *)g_pScreen5bbe64 + 1) = 0;              // 0x004e7dc8-cd
    if (g_pCursorGallery_5b78dc != NULL)                        // 0x004e7dd1-d9
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)(uintptr_t)g_pCursorGallery_5b78dc, 1); // 0x004e7ddb-dd
    g_574b40 = 1;                                               // 0x004e7de2
}

// 0x004e7c40 (0x004e7c40..0x004e7d88, incl. 0x004e7d89 tail), bound to control
// id 0x43 (options page, MP branch; asm.py dump THIS session, SUB ESP,8 / RET):
//   EDX==1 or EDX!=3: RET 0x004e7d82 (0x004e7c47 JZ / 0x004e7c50 JNZ).
//   EDX==3: g_Byte_574a64 = 1 (0x004e7c5b); [g_pScreen5bbe64+1] = 0 (0x004e7c56-62);
//   CursorGallery_SetCursorStyle(gallery,1) if present (0x004e7c66-72);
//   g_DWord_544ea8 != 0 -> g_frameHandler = 0x004266c0 (body rebuilt standalone-only as
//   Menu_FrameStep_004266c0, M127g-3; proxy keeps the raw RE_FUNC value;
//   0x004e7c77-80), else DestroyWindow(g_D3DAppHwnd) (IAT [0x006006cc] =
//   DestroyWindow, d3dapp.cpp:635; 0x004e7c8c-93).
//   Then if g_NetSession_574644 == 0 -> RET (0x004e7ca0 JZ). B = the object at
//   *g_NetSession_574644 (0x004e7ca6 MOV EDI,[EAX]; all offsets below are on B,
//   the +4 shift at 0x004e7cab applied as noted):
//     sel = int [B+0x30]. If sel < 0 (JGE 0x004e7cb0): id = ptr [B+0x2c]
//     (0x004e7cb2); if id != 0: EnterCriticalSection(B+0x34) (IAT [0x0060058c],
//     0x004e7cb9-cd; entities.cpp:1223 confirms the two IAT slots), count =
//     [B+0x14], array POINTER at B+0xc (0x004e7ccf MOV EAX,[EDI+8] derefs it),
//     entries stride 0x20, first dword compared with id
//     (0x004e7cc3-7cd2-7de0): index i found -> leave CS at 0x004e7d89 keeping i,
//     run-out (count<=0 or no match) -> leave CS at 0x004e7ce2 then i = -1.
//     [B+0x30] = i (0x004e7cee); if i >= 0: AND g_5745b4/b8/bc with
//     g_PeerSlotClearMask_5423b8[i] (0x004e7cf3-7d1e).
//   Reload sel = [B+0x30] (0x004e7d24); sel != 0 -> ShutdownAndDestroyGlobal
//   (&g_NetSession_574644, 1) and RET (0x004e7d29 JNZ, 0x004e7d73-7d).
//   sel == 0: net send (0x004e7d2b-7d6e): if g_bNetOpcodeTableInit_573d38 == 0
//   CALL 0x00407520 NetOpcodeTable_Initialize (0x004e7d31-44); mask slot F0 =
//   [0x5745b8], zero payload F1 = 0 (0x004e7d3a/d5c), opcode byte
//   g_abyWireOpcodeTable_573d3c[0x46] (0x004e7d4e-60, upper bytes of the original
//   PUSH EAX are the old mask - only the byte is consumed, net_opcodes.cpp:1387);
//   0x00414650 thiscall(B, &mask, op, &zero, 4, 1, 0) RET 0x18 (net_opcodes.cpp:45);
//   then the same ShutdownAndDestroyGlobal(...,1) at 0x004e7d73 (EDX=1, ECX =
//   slot ADDRESS 0x00574644).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7c40(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7c47 JZ / 0x004e7c50 JNZ -> RET 0x004e7d82
    g_Byte_574a64 = 1;                                          // 0x004e7c5b
    *(uint8_t *)((char *)g_pScreen5bbe64 + 1) = 0;              // 0x004e7c56-62
    if (g_pCursorGallery_5b78dc != NULL)                        // 0x004e7c66-6e
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)(uintptr_t)g_pCursorGallery_5b78dc, 1); // 0x004e7c70-72
    if (g_DWord_544ea8 != 0) {
        // M142k: dead #ifdef/#else nesting removed (see the note at the 0x004e7c34 store);
        // this body is inside the standalone-only block opened at menu.cpp:2309.
        g_frameHandler_5b89b0 = (void *)&Menu_FrameStep_004266c0; // 0x004e7c77-80 (body rebuilt M127g-3)
    } else
        DestroyWindow(g_D3DAppHwnd);                            // 0x004e7c8c-93 CALL [0x006006cc] (DestroyWindow)
    if (g_NetSession_574644 == NULL) return;                    // 0x004e7c99-a0 JZ 0x004e7d82
    uint8_t *B = (uint8_t *)(uintptr_t)*(void **)(uintptr_t)g_NetSession_574644; // 0x004e7ca6 MOV EDI,[EAX] (EDI = session->[0])
    int32_t sel = *(int32_t *)(B + 0x30);                       // 0x004e7ca8 [EDI+0x30] (EDI still = B)
    if (sel < 0) {                                              // 0x004e7cb0 JGE 0x004e7d29
        void *id = *(void **)(B + 0x2c);                        // 0x004e7cb2 [EDI+0x28], EDI = B+4
        if (id != NULL) {
            EnterCriticalSection((CRITICAL_SECTION *)(B + 0x34)); // 0x004e7cb9-7cbd (EBP = EDI+0x30)
            int32_t count = *(int32_t *)(B + 0x14);             // 0x004e7cc3 [EDI+0x10]
            int32_t i = 0;                                      // XOR ESI,ESI 0x004e7cc6
            if (count > 0) {                                    // 0x004e7cca JLE 0x004e7ce2
                for (const uint32_t *e = *(const uint32_t * const *)(B + 0xc);; // 0x004e7ccf MOV EAX,[EDI+8] (EDI=B+4) DEREFERENCES B+0xc: the array pointer is stored at B+0xc
                     e = (const uint32_t *)((const uint8_t *)e + 0x20)) { // ADD EAX,0x20 0x004e7cdb
                    if (e[0] == (uint32_t)(uintptr_t)id) break; // 0x004e7cd2-7d4 JZ 0x004e7d89 (keep i)
                    i++;                                        // 0x004e7cd6
                    if (i >= count) { i = -1; break; }          // 0x004e7cde-7de0 -> 0x004e7ce2: i = -1
                }
            } else i = -1;                                      // JLE 0x004e7ce2 -> OR ESI,-1
            LeaveCriticalSection((CRITICAL_SECTION *)(B + 0x34)); // 0x004e7ce3 / 0x004e7d8a (IAT [0x00600618])
            *(int32_t *)(B + 0x30) = i;                         // 0x004e7cee MOV [EDI+0x2c],ESI
            if (i >= 0) {                                       // 0x004e7cf1 JL 0x004e7d24
                uint32_t m = g_PeerSlotClearMask_5423b8[i];     // 0x004e7cf3 [ESI*4+0x5423b8]
                g_5745b4 &= (int32_t)m;                         // 0x004e7d0c-7d12
                g_5745b8 &= (int32_t)m;                         // 0x004e7d0e-7d18
                g_5745bc &= (int32_t)m;                         // 0x004e7d10-7d1e
            }
        }
    }
    sel = *(int32_t *)(B + 0x30);                               // 0x004e7d24-27 reload, TEST
    if (sel == 0) {                                             // 0x004e7d29 JNZ 0x004e7d73
        if (g_bNetOpcodeTableInit_573d38 == 0)                  // 0x004e7d31-3a
            RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00407520)(); // CALL 0x00407520 (d3dapp.cpp:4741)
        uint32_t mask = g_5745b8;                               // F0: 0x004e7d49-4e / 0x004e7d5c
        uint32_t zeroPayload = 0;                               // F1 zeroed at 0x004e7d3a
        RE_FUNC(int (__attribute__((thiscall)) *)(void *, const void *, uint8_t,
                  const void *, uint32_t, int, int), 0x00414650)(
            B,                                                  // ECX = ESI (0x004e7d38 / 0x004e7d6c)
            &mask, g_abyWireOpcodeTable_573d3c[0x46],           // 0x004e7d60 MOV AL,[map+0x46]
            &zeroPayload, 4, 1, 0);                             // 0x004e7d54-6b (RET 0x18, no ADD ESP)
    }
    RE_FUNC(void (__attribute__((fastcall)) *)(void **, int32_t), 0x0041ce00)(
        (void **)&g_NetSession_574644, 1);                      // 0x004e7d73-7d (EDX=1, ECX = slot address)
}

// 0x004e7df0 (0x004e7df0..0x004e7ec5), bound by LABEL "CONFIGNAME" (0x56c6c4):
//   the config-name edit widget. EDX==1 or 5<=EDX<=6 run the body (0x004e7dff
//   JZ / 0x004e7e01-e0d CMP,4 JLE / CMP,6 JG to the epilogue); EDX 2..4 or >6:
//   RET. Body: SUB ESP,0x80 frame; crt_sprintf(buf, "Configuration:  %s"
//   (0x0056c6dc, Ghidra byte read THIS session), edit name field g_OptionsEdit+8
//   = 0x005ef1b8) at 0x004e7e13-2a (0x00528320 via crt bridge);
//   text = char*[record+0xc] (0x004e7e27); inline strcmp(buf,text) (0x004e7e33-
//   7e62, SBB result): equal -> RET. Not equal: when text != 0 AND byte
//   [record+4] == 0 free(text) (0x004e7e64-75, crt_free 0x00523220); n =
//   strlen(buf)+1+0x13 (SCASB + ADD ECX,0x13 at 0x004e7e78-88), p = crt_malloc(n)
//   (0x005230f0, 0x004e7e89), [record+0xc] = p (0x004e7e9c), copy strlen(buf)+1
//   bytes (second SCASB + REP MOVSD/MOVSB 0x004e7e90-7eb5), byte [record+4] = 0
//   (0x004e7eb7); RET with epilogue pops + ADD ESP,0x80 (0x004e7ebb-ec5).
//   The strcmp loop runs even when text == 0 (the original faults on NULL there -
//   quirk kept, no guard added).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7df0(void *self, int32_t ev)
{
    if (ev != 1 && (ev <= 4 || ev > 6)) return;                 // 0x004e7dff-7e0d -> epilogue 0x004e7ebb
    char *rec = (char *)self;                                   // MOV EBP,ECX 0x004e7dfd
    char buf[0x80];                                             // SUB ESP,0x80 0x004e7df0
    crt_sprintf(buf, (const char *)0x0056c6dc,                  // 0x004e7e1c "Configuration:  %s"
                (const char *)0x005ef1b8);                      // 0x004e7e13 (g_OptionsEdit + 8, name)
    char *text = *(char **)(rec + 0xc);                         // 0x004e7e27 [EBP+0xc]
    if (strcmp(buf, text) == 0) return;                         // 0x004e7e33-62 (inline loop, faults if text == 0)
    if (text != NULL && *(const uint8_t *)(rec + 4) == 0)       // 0x004e7e64-6d
        crt_free(text);                                         // 0x004e7e6f-75 (0x00523220)
    size_t n = strlen(buf) + 1 + 0x13;                          // 0x004e7e81-88 (NOT ECX; ADD ECX,0x13)
    char *p = (char *)crt_malloc(n);                            // 0x004e7e89 (0x005230f0)
    *(char **)(rec + 0xc) = p;                                  // 0x004e7e9c [EBP+0xc] = EDX
    memcpy(p, buf, strlen(buf) + 1);                            // 0x004e7e9f-7eb5 (second SCASB, REP MOVSD/MOVSB)
    *(uint8_t *)(rec + 4) = 0;                                  // 0x004e7eb7 c6450400 MOV byte [EBP+4],0x0 (A999l: src wrote 1)
}

// 0x004e7ed0 (0x004e7ed0..0x004e7f1d), bound to control id 0x53 (open-file
// button; pack + tail dump THIS session). EDX==1 or EDX!=3: RET (0x004e7f1d).
// EDX==3: mem = Mem_Alloc(0x530) (0x004e7ed8-e2, crt_operator_new bridge);
// success: CFileDialogScreen_Construct(mem, 0, "str" (0x0056c6f0, Ghidra byte
// read THIS session), 1, 2) (pushes 2,1,"str",0 at 0x004e7ee9-f6; macro
// menu.cpp:365); g_pFileDialog = return (0x004e7efb). Allocation failed:
// g_pFileDialog = 0 (0x004e7f0f). Both paths end with the menu-engine page
// byte: byte [g_pMenuEngine_5bda78 + 1] = 5 (0x004e7f00-05 / 0x004e7f19).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7ed0(void *, int32_t ev)
{
    if (ev != 3) return;                                        // 0x004e7ed1 JZ / 0x004e7ed6 JNZ
    void *mem = Mem_Alloc(0x530);                               // 0x004e7ed8-e2
    if (mem != NULL) {                                          // 0x004e7ee5-e7
        g_pFileDialog = CFileDialogScreen_Construct(
            mem, 0, (const char *)0x0056c6f0, 1, 2);            // 0x004e7ee9-fb "str", RET 0x10
    } else {
        g_pFileDialog = NULL;                                   // 0x004e7f0f (no fault, original handles it)
    }
    *(uint8_t *)((char *)(uintptr_t)g_pMenuEngine_5bda78 + 1) = 5; // 0x004e7f00-05 / 0x004e7f19
}

// 0x004e7f20 (0x004e7f20..0x004e7f8e), bound to control id 0x54 (save-file
// button; pack + 0x004e7f5a tail dump THIS session):
//   NOT the DEC/SUB shape: EAX = EDX. If g_GameMode_5ba2dc != 5 AND EDX != 5:
//   record byte +0x11 = 0, byte +6 = 4, RET (0x004e7f22-38).
//   Otherwise (0x004e7f39): byte +0x11 = 1, byte +6 = 0 (0x004e7f3a-3e, stored
//   BEFORE the event tests); only EDX == 3 continues (0x004e7f42 JZ / 0x004e7f44-
//   47 JNZ -> RET 0x004e7f8e): mem = Mem_Alloc(0x530); success ->
//   CFileDialogScreen_Construct(mem, 0, "str", 0, 2) (pushes 2,0,"str",0 at
//   0x004e7f5a-67 - flag 0, the 0x004e7ed0 site uses 1) and g_pFileDialog = it;
//   failure -> g_pFileDialog = 0 (0x004e7f80). Both: byte [g_pMenuEngine_5bda78
//   + 1] = 5 (0x004e7f71-76 / 0x004e7f85-8a); RET.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7f20(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (g_GameMode_5ba2dc != 5 && ev != 5) {                    // 0x004e7f22-2e
        *(uint8_t *)(rec + 0x11) = 0;                           // 0x004e7f30
        *(uint8_t *)(rec + 6)  = 4;                             // 0x004e7f34
        return;                                                 // RET 0x004e7f38
    }
    *(uint8_t *)(rec + 0x11) = 1;                               // 0x004e7f3a
    *(uint8_t *)(rec + 6)  = 0;                                 // 0x004e7f3e
    if (ev != 3) return;                                        // 0x004e7f42 JZ / 0x004e7f44-47 -> 0x004e7f8e
    void *mem = Mem_Alloc(0x530);                               // 0x004e7f49-53
    if (mem != NULL) {                                          // 0x004e7f56-58
        g_pFileDialog = CFileDialogScreen_Construct(
            mem, 0, (const char *)0x0056c6f0, 0, 2);            // 0x004e7f5a-6c "str", flag 0
    } else {
        g_pFileDialog = NULL;                                   // 0x004e7f80
    }
    *(uint8_t *)((char *)(uintptr_t)g_pMenuEngine_5bda78 + 1) = 5; // 0x004e7f71-76 / 0x004e7f85-8a
}

// 0x004e7f90 (0x004e7f90..0x004e8014), bound to control id 0x12 (pack start +
// 0x004e7fbf tail dump THIS session; PUSH ESI/EDI frame):
//   EAX = ev. If byte g_GameMode_5ba2dc != 5 AND ev != 5: record +0x11 = 0,
//   +6 = 4, RET (0x004e7f93-7fae). Else +0x11 = 1, +6 = 0 (0x004e7fb0-7fb4);
//   only ev == 3 runs the body (0x004e7fb8 JZ / 0x004e7fba-c2 JNZ -> 0x004e8008):
//   Hook_Options_LoadDefault(live) 0x004f4d60 (0x004e7fbf-c4, options.cpp:287);
//   live->edit REP MOVSD 0x55 (0x004e7fc9-d8); GameOptions_ApplyToEngineGlobals
//   (0x004e7fda-fd); Options_Save(live,"Current.str") (0x004e7fe4-fee, EAX
//   ignored); ApplyMusicVolume 0x004e7ac0 (0x004e7ff3-ff8);
//   MenuPage_InvokeAllCallbacksRecursive (0x004e7ffd-8003); then - ev == 3
//   FALLS THROUGH (0x004e8003 -> 0x004e8008) - ApplyMusicVolume(live) AGAIN
//   (0x004e8008-0d; also the single tail call for ev == 1 and the other skips).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e7f90(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (g_GameMode_5ba2dc != 5 && ev != 5) {                    // 0x004e7f9a-9f
        *(uint8_t *)(rec + 0x11) = 0;                           // 0x004e7fa4
        *(uint8_t *)(rec + 6)  = 4;                             // 0x004e7fa8
        return;                                                 // RET 0x004e7fae
    }
    *(uint8_t *)(rec + 0x11) = 1;                               // 0x004e7fb0
    *(uint8_t *)(rec + 6)  = 0;                                 // 0x004e7fb4
    if (ev == 3) {                                              // 0x004e7fb8 JZ / 0x004e7fba-c2 -> 0x004e8008
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4d60)(g_OptionsLive_5ef048); // Hook_Options_LoadDefault
        memcpy(g_OptionsEdit_5ef1b0, g_OptionsLive_5ef048, 0x55 * 4); // 0x004e7fc9-d8
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f43a0)(g_OptionsLive_5ef048); // 0x004e7fda-fd
        RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004f4740)(
            g_OptionsLive_5ef048, (const char *)0x0056c6d0);     // 0x004e7fe4-fee "Current.str"
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsLive_5ef048); // 0x004e7ff3-ff8
        MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x004e7ffd-8003
    }
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsLive_5ef048); // 0x004e8008-0d (2nd call when ev == 3)
}

// 0x004e8020 (0x004e8020..0x004e80d4, switch table read from 0x004e80d8 by
// Ghidra THIS session) and 0x004e80f0 (0x004e80f0..0x004e81a4, table 0x004e81a8):
// the two row groups (bind ids 0x1e..0x28 and 0x29..0x33) - identical shape,
// different selected-option dword ([0x005ef1cc] / [0x005ef1d4]) and index base
// (0x1e / 0x29). EAX = ev-1; EAX > 5 or ev < 1 -> case 2 code (music only);
// table: [0]=case1, [1]=case2, [2]=case3, [3]=case2, [4]=case5, [5]=case1.
//   case 1 (0x004e808a / 0x004e815a): if g_nScreenWidth_5b75e0 == 0x140, take
//   text = [rec+0xc] and cut a trailing SPACE at index strlen-1 (0x004e8095-
//   7ac: NOT ECX = strlen+1, ADD ECX,-2; empty string -> index -1, original
//   quirk, faults if text == 0); then byte [rec+6] = (sel == idx) (0x004e80b0-
//   7bc5); FALLS THROUGH into case 2.
//   case 3 (0x004e805c / 0x004e812c): if sel != idx: sel = idx; Hook_Options_
//   SetCurrentSettingsName(0x004f4710) with ECX = edit (0x004e806e-78); equal
//   -> straight to case 2 (JZ).
//   case 5 (0x004e8037 / 0x004e8107): byte [rec+6] = (sel == idx) (SETZ).
//   idx = byte [rec+0x60] - base (MOV AL zero-extends).
//   Every path ends with ApplyMusicVolume 0x004e7ac0, ECX = EDIT copy 0x5ef1b0
//   (0x004e80c8 / 0x004e8198), then pops + RET.
static void OptionsVolumeRow_Common(char *rec, int32_t ev, int32_t *selP, int32_t base)
{
    int32_t idx = (int32_t)(uint8_t)rec[0x60] - base;          // 0x004e803f-44 (MOV AL / SUB)
    switch (ev) {
    case 1: case 6:                                            // table [0] and [5] -> caseD_1 block
        if (g_nScreenWidth_5b75e0 == 0x140) {                  // 0x004e808a-93 CMP word,0x140
            char *text = *(char **)(rec + 0xc);                // 0x004e8095
            int li = (int)strlen(text) - 1;                    // 0x004e809d-7a3 (strlen-1)
            if (text[li] == 0x20) text[li] = 0;                // 0x004e80a6-7ac (cut trailing space)
        }
        *(uint8_t *)(rec + 6) = (*selP == idx) ? 1 : 0;         // 0x004e80b0-7bc5 (SETZ)
        break;                                                 // falls into caseD_2 tail
    case 3:                                                    // 0x004e805c
        if (*selP != idx) {                                    // 0x004e806a JZ 0x004e80c8
            *selP = idx;                                       // 0x004e8073 MOV [0x5ef1cc],EAX
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e8078
        }
        break;
    case 5:                                                    // 0x004e8037
        *(uint8_t *)(rec + 6) = (*selP == idx) ? 1 : 0;         // 0x004e8042-4c (SETZ)
        break;
    default: break;                                            // 0x004e80c8 (music only)
    }
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsEdit_5ef1b0); // 0x004e80c8-cd / 0x004e8198-9d
}

static void __attribute__((fastcall)) OptionsWidget_Callback_004e8020(void *self, int32_t ev)
{
    OptionsVolumeRow_Common((char *)self, ev, (int32_t *)0x005ef1cc, 0x1e); // field +0x1c, base 0x1e
}

static void __attribute__((fastcall)) OptionsWidget_Callback_004e80f0(void *self, int32_t ev)
{
    OptionsVolumeRow_Common((char *)self, ev, (int32_t *)0x005ef1d4, 0x29); // field +0x24, base 0x29
}

// 0x004e81c0 (0x004e81c0..0x004e82b8, switch table at 0x004e82bc read by Ghidra
// THIS session) - row group 3 (bind ids 0x34..0x3e), selected-option dword
// [0x005ef1d0] (edit+0x20), index base 0x34. Table: [0]/[5] -> 0x004e826e,
// [1]/[3] -> 0x004e82ac (default), [2] -> 0x004e81d7, [4] -> 0x004e8294.
//   case 3 (0x004e81d7): if sel != idx -> sel = idx; SetCurrentSettingsName
//   (0x004f4710, ECX = edit) (0x004e81e9-7f3); BOTH paths continue at
//   0x004e81f8: FM_GetLeftPress (0x004e1760, thiscall ECX = the object AT
//   0x005b9cdc, three NULL out ptrs, RET 0xc; dialogs.cpp:108) - zero -> music
//   tail 0x004e82ac; non-zero -> sound test: g_GameMode_5ba2dc == 5 ->
//   SoundSetChannelVol(g_SoundMgr_5b78c8, 0x0a, g_MusicVolTable_56e988[sel], 0)
//   (0x004e821b-31), else same with channel 0xa1 (0x004e8243-5c; 0x00521fe0
//   thiscall RET 0xc, msound.cpp:2607; the PUSH 0 at 0x004e8215 is the third
//   arg for both) - then music tail (ApplyMusicVolume 0x004e7ac0, ECX = edit).
//   case 1 (0x004e826e): the trailing-space trim block (identical to the
//   0x004e8020 case-1, 0x004e8279-790) then FALLS THROUGH into case 5:
//   byte [rec+6] = (sel == idx) (0x004e8294-7a9) -> music tail.
//   case 5 alone / default: as above / music only.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e81c0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    int32_t *selP = (int32_t *)0x005ef1d0;
    int32_t idx = (int32_t)(uint8_t)rec[0x60] - 0x34;           // 0x004e81df-7e2 (row 0x34..0x3e)
    switch (ev) {
    case 1: case 6:                                            // table [0]/[5] -> 0x004e826e
        if (g_nScreenWidth_5b75e0 == 0x140) {                  // 0x004e826e-77
            char *text = *(char **)(rec + 0xc);                // 0x004e8279
            int li = (int)strlen(text) - 1;                    // 0x004e8281-87
            if (text[li] == 0x20) text[li] = 0;                // 0x004e828a-90
        }
        *(uint8_t *)(rec + 6) = (*selP == idx) ? 1 : 0;         // caseD_5 0x004e8294-7a9 (fall-in)
        break;
    case 3:                                                    // 0x004e81d7
        if (*selP != idx) {                                    // 0x004e81e5 JZ 0x004e81f8
            *selP = idx;                                       // 0x004e81ee
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e81f3
        }
        if (RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *, int32_t *),
                     0x004e1760)((void *)(uintptr_t)0x005b9cdc, NULL, NULL, NULL)) { // 0x004e81f8-20a (PUSH 0x0 x3)
            int32_t vol = g_MusicVolTable_56e988[*selP];       // 0x004e8227 / 0x004e8249 [EDX*4+0x56e988]
            RE_FUNC(void (__attribute__((thiscall)) *)(void *, int, int, int), 0x00521fe0)(
                g_SoundMgr_5b78c8,
                (g_GameMode_5ba2dc == 5) ? 0x0a : 0xa1,        // 0x004e8217 JNZ 0x004e8243
                vol, 0);                                       // 0x004e822e-2f / 0x004e8256-57 (+PUSH 0 at 0x004e8215)
        }
        break;
    case 5:                                                    // 0x004e8294
        *(uint8_t *)(rec + 6) = (*selP == idx) ? 1 : 0;         // 0x004e829f-7a9
        break;
    default: break;                                            // 0x004e82ac
    }
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsEdit_5ef1b0); // 0x004e82ac-b1 / 0x004e8236 / 0x004e8261
}

// 0x004e82e0 (0x004e82e0..0x004e8375 incl. table 0x004e8374 read THIS session),
// bound to control id 0x46 (mission select): only EDX == 1 runs (0x004e82e2-
// 7e3 JNZ -> RET 0x004e8370). sel = MOVSX word [record+8] (0x004e82e9);
// sel > 5 (unsigned JA at 0x004e82f0) or sel < 0 -> RET; table [sel] selects
// caseD_0..caseD_5 (0x004e82f9, 0x004e830d, 0x004e8321, 0x004e8335, 0x004e8349,
// 0x004e835d): store g_wCurrentBiomeId (word [0x005bb400]) = 0x0d + sel and
// g_nGameType_5b9a1c (dword [0x005b9a1c]) = 2 (cases 0-2 store the biome first,
// cases 3-5 the game type first - same net effect, case 5 falls into the RET at
// 0x004e8370).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e82e0(void *self, int32_t ev)
{
    if (ev != 1) return;                                       // 0x004e82e0-e3
    int32_t sel = *(const int16_t *)((const char *)self + 8);  // 0x004e82e9 MOVSX EAX,[ECX+8]
    if ((uint32_t)sel > 5u) return;                            // 0x004e82ed-7f0 JA 0x004e8370 (covers sel < 0)
    g_wCurrentBiomeId = (int16_t)(0x0d + sel);                 // 0x004e82f9/0d/21/3f/53/67 (0x005bb400)
    g_nGameType_5b9a1c = 2;                                   // 0x004e8302/16/2a/35/49/5d (0x005b9a1c)
}

// 0x004e8390 (0x004e8390..0x004e8416), bound to control id 0x16 (pack lists
// the site; asm dump THIS session): FIRST it walks the widget `next` chain
// (+0x3c) 14 times from the record (0x004e8390-83ba: MOV EAX,[ECX+0x3c] then
// 13 x MOV EAX,[EAX+0x3c]) - unconditional, faults if a link is NULL (quirk
// kept, no guard). CMP EDX,5 at 0x004e8393 feeds the JZ at 0x004e83bd.
//   EDX != 5: w14 = chain end; AX = word [w14+8]; if AX == 1 or 2 (0x004e83bf-
//   7cd): record +0x11 = 0, +6 = 4; RET (0x004e83cf-7d7).
//   EDX == 5 skips that test (JZ 0x004e83d8). At 0x004e83d8 (ALL events that
//   got here): +0x11 = 1, +6 = 0 (0x004e83db-7df);
//     EDX == 1 -> 0x004e83fb: v = MOVSX word [record+8]; if ([0x005ef2d8] == v)
//       RET (0x004e8405); [0x005ef2d8] = v (0x004e8407); TAIL-JUMP
//       SetCurrentSettingsName 0x004f4710 with ECX = edit (0x004e840c-11).
//     EDX <= 4 or EDX > 6 -> RET (0x004e83e5-7ed).
//     EDX == 5/6: word [record+8] = word [0x005ef2d8] (0x004e83ef-7f6); RET.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8390(void *self, int32_t ev)
{
    uint8_t *w = (uint8_t *)self;
    for (int i = 0; i < 14; i++)                               // 0x004e8390-83ba (14 derefs; 140e: was 13)
        w = *(uint8_t **)(w + 0x3c);
    if (ev != 5) {                                             // 0x004e8393 / 0x004e83bd JZ 0x004e83d8
        uint16_t ax = *(const uint16_t *)(w + 8);              // 0x004e83bf MOV AX,[EAX+8]
        if (ax == 1 || ax == 2) {                              // 0x004e83c3-7cd
            *(uint8_t *)((char *)self + 0x11) = 0;             // 0x004e83cf
            *(uint8_t *)((char *)self + 6)  = 4;               // 0x004e83d3
            return;                                           // RET 0x004e83d7
        }
    }
    char *rec = (char *)self;
    *(uint8_t *)(rec + 0x11) = 1;                              // 0x004e83db
    *(uint8_t *)(rec + 6)  = 0;                                // 0x004e83df
    if (ev == 1) {                                             // 0x004e83e3 JZ 0x004e83fb
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e83fb MOVSX word[ECX+8]
        if (RE_GLOBAL(int32_t, 0x005ef2d8) == v) return;       // 0x004e83ff-805 JZ RET
        RE_GLOBAL(int32_t, 0x005ef2d8) = v;                    // 0x004e8407
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e840c-11 (tail JMP)
        return;
    }
    if (ev <= 4 || ev > 6) return;                             // 0x004e83e5-7ed JLE / JG
    *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(int32_t, 0x005ef2d8); // 0x004e83ef-7f6 (MOV DX / MOV word[ECX+8])
}

// 0x004e8420 (0x004e8420..0x004e84a3), bound to control id 0x17: the twin of
// 0x004e8390 with two differences: the AX in {1,2} test only applies when
// g_GameMode_5ba2dc == 5 (mode != 5 -> always the +0x11=0/+6=4 store path,
// 0x004e8443-7a5a), and the global is [0x005ef2dc] with a CALL (not a tail
// jump) before RET (0x004e8494-9e). A 10x (not 13x) next-chain walk (0x004e8420-843e),
// same ev==5 skip of the test, same +0x11/+6 tail stores, same ev<=4 / ev>6
// RETs and the word [record+8] = [0x005ef2dc] store for ev 5/6 (0x004e847c-83).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8420(void *self, int32_t ev)
{
    uint8_t *w = (uint8_t *)self;
    for (int i = 0; i < 10; i++)                               // 0x004e8420-843e (10 derefs; 140k: was 13, copied from 0x004e8390)
        w = *(uint8_t **)(w + 0x3c);
    if (ev != 5) {                                             // 0x004e8423 / 0x004e8441 JZ 0x004e8465
        if (g_GameMode_5ba2dc != 5) {                          // 0x004e8443-4a JNZ 0x004e845c
            *(uint8_t *)((char *)self + 0x11) = 0;             // 0x004e845c
            *(uint8_t *)((char *)self + 6)  = 4;               // 0x004e8460
            return;                                           // RET 0x004e8464
        }
        uint16_t ax = *(const uint16_t *)(w + 8);              // 0x004e844c
        if (ax != 1 && ax != 2) goto tail;                     // 0x004e8450-5a -> 0x004e8465
        *(uint8_t *)((char *)self + 0x11) = 0;                 // 0x004e845c
        *(uint8_t *)((char *)self + 6)  = 4;                   // 0x004e8460
        return;                                               // RET 0x004e8464
    }
tail:
    char *rec = (char *)self;
    *(uint8_t *)(rec + 0x11) = 1;                              // 0x004e8468
    *(uint8_t *)(rec + 6)  = 0;                                // 0x004e846c
    if (ev == 1) {                                             // 0x004e8470 JZ 0x004e8488
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e8488
        if (RE_GLOBAL(int32_t, 0x005ef2dc) == v) return;       // 0x004e848c-92
        RE_GLOBAL(int32_t, 0x005ef2dc) = v;                    // 0x004e8499 (after ECX = edit at 0x004e8494)
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e849e (CALL, not JMP)
        return;                                               // RET 0x004e84a3
    }
    if (ev <= 4 || ev > 6) return;                             // 0x004e8472-7a JLE / JG
    *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(int32_t, 0x005ef2dc); // 0x004e847c-83
}

// 0x004e84b0..0x004e84eb (bound to control id 0x18): fastcall(record ECX, event EDX),
// RET 0. The two stores [ECX+0x11]=1 / [ECX+6]=0 run UNCONDITIONALLY at entry before the
// first branch (0x004e84b3-6b7; MOVs between CMP and JZ keep the flags).
// ev==1 (JZ 0x004e84d2): v = (int32)(int16)[ECX+8]; if dword [0x005ef2e0] == v RET; else
// [0x005ef2e0]=v and tail-JMP 0x004f4710 (SetCurrentSettingsName) with ECX=0x005ef1b0.
// ev==2..4 (CMP 4 JLE 0x004e84d1) and ev>6 (CMP 6 JG): RET after the entry stores.
// ev 5/6: word [ECX+8] = word [0x005ef2e0] (0x004e84c7-6cd).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e84b0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    *(uint8_t *)(rec + 0x11) = 1;                              // 0x004e84b3
    *(uint8_t *)(rec + 6)  = 0;                                // 0x004e84b7
    if (ev == 1) {                                             // 0x004e84bb JZ 0x004e84d2
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e84d2 MOVSX
        if (RE_GLOBAL(int32_t, 0x005ef2e0) == v) return;       // 0x004e84d6-4dc JZ RET
        RE_GLOBAL(int32_t, 0x005ef2e0) = v;                    // 0x004e84de
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e84e3-6e8 (tail JMP)
        return;
    }
    if (ev <= 4 || ev > 6) return;                             // 0x004e84bd-6c5 JLE / JG
    *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef2e0); // 0x004e84c7-6cd
}

// 0x004e84f0..0x004e859f (bound to control id 0x19): fastcall, RET 0. Shape of
// 0x004e8390 with three differences: a 6x +0x3c walk (0x004e84f0-48502: [ECX+0x3c]
// then 5x [EAX+0x3c], no NULL guard - fault quirk kept), a dirty-flag GUARD before the
// +0x11/+6 stores (instead of unconditional stores), and global dword [0x005ef2e4]
// with a CALL (0x004e8596), not a tail jump.
// Path select (0x004e8505 JZ ev==5; mode/value test 0x004e8507-481e):
//   ev==5, or (g_GameMode == 5 and word[walked+8] not in {1,2}) -> set-dirty branch.
//   otherwise (mode != 5, or mode==5 and value 1/2)            -> clear branch, RET.
// Set branch (LAB_004e8543): store +0x11=1,+6=0,engine+2=1 only when [ECX+0x11]==0 or
// [ECX+6]==4 (0x004e8546-44e), then fall into the event tail (LAB_004e8565).
// Clear branch (LAB_004e8520): store +0x11=0,+6=4,engine+2=1 unless already
// ([+0x11]==0 && [+6]==4) (0x004e8523-452b); always RETs (0x004e8542 / 0x004e859b).
// Tail (0x004e8565): ev==1 -> commit word[ECX+8] to [0x005ef2e4] (skip if equal) and
// CALL 0x004f4710 with ECX=0x005ef1b0 set BEFORE the store (0x004e858c-4896);
// ev<=4 or ev>6 -> RET; ev 5/6 -> word [ECX+8] = word [0x005ef2e4].
static void __attribute__((fastcall)) OptionsWidget_Callback_004e84f0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    uint8_t *w = (uint8_t *)self;
    for (int i = 0; i < 6; i++)                                // 0x004e84f0-48502 (6 derefs)
        w = *(uint8_t **)(w + 0x3c);
    bool setPath = (ev == 5)                                   // 0x004e84f3 / 0x004e8505 JZ
        || (g_GameMode_5ba2dc == 5                             // 0x004e8507-450e JNZ
            && *(const uint16_t *)(w + 8) != 1                 // 0x004e8510-4518
            && *(const uint16_t *)(w + 8) != 2);               // 0x004e851a-451e JNZ
    if (setPath) {                                             // LAB_004e8543
        if (*(const uint8_t *)(rec + 0x11) == 0 ||             // 0x004e8548 JZ 0x004e8550
            *(const uint8_t *)(rec + 6) == 4)                  // 0x004e854a-44e JNZ 0x004e8565
        {
            *(uint8_t *)(rec + 0x11) = 1;                      // 0x004e8550
            *(uint8_t *)(rec + 6)  = 0;                        // 0x004e8554
            if (g_pMenuEngine_5bda78 != NULL)                  // 0x004e8558-455f
                *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e8561
        }
        if (ev == 1) {                                         // 0x004e8565-4568 JZ 0x004e8580
            int32_t v = *(const int16_t *)(rec + 8);           // 0x004e8580 MOVSX
            if (RE_GLOBAL(int32_t, 0x005ef2e4) == v) return;   // 0x004e8584-458a JZ RET
            RE_GLOBAL(int32_t, 0x005ef2e4) = v;                // 0x004e8591 (ECX=edit at 0x004e858c)
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e8596 CALL
            return;                                            // RET 0x004e859b
        }
        if (ev <= 4 || ev > 6) return;                         // 0x004e856a-4572 JLE / JG
        *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef2e4); // 0x004e8574-47b
        return;                                                // RET 0x004e857f
    }
    if (*(const uint8_t *)(rec + 0x11) != 0 ||                 // 0x004e8525 JNZ 0x004e852d
        *(const uint8_t *)(rec + 6) != 4)                      // 0x004e8527-452b JZ RET
    {
        *(uint8_t *)(rec + 0x11) = 0;                          // 0x004e852d
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e8531
        if (g_pMenuEngine_5bda78 != NULL)                      // 0x004e8535-453c
            *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e853e
    }
}
// 0x004e85a0..0x004e864f (bound to control id 0x1a): exact twin of 0x004e84f0 with a
// 4x +0x3c walk (0x004e85a0-485ac: [ECX+0x3c] then 3x [EAX+0x3c]) and global dword
// [0x005ef2e8] (commit CALL at 0x004e8640, ECX=0x005ef1b0 set at 0x004e8636 before the
// store at 0x004e863b). Same mode/value path select (0x004e85af-485c8), same dirty
// guards (set 0x004e85ed-485f8, clear 0x004e85ca-485d5), same ev tail
// (0x004e860f-461c: ev==1 commit, ev<=4/ev>6 RET, ev 5/6 word copy from [0x005ef2e8]).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e85a0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    uint8_t *w = (uint8_t *)self;
    for (int i = 0; i < 4; i++)                                // 0x004e85a0-485ac (4 derefs)
        w = *(uint8_t **)(w + 0x3c);
    bool setPath = (ev == 5)                                   // 0x004e85a3 / 0x004e85af JZ
        || (g_GameMode_5ba2dc == 5                             // 0x004e85b1-485b8 JNZ
            && *(const uint16_t *)(w + 8) != 1                 // 0x004e85ba-485c2
            && *(const uint16_t *)(w + 8) != 2);               // 0x004e85c4-485c8 JNZ
    if (setPath) {                                             // LAB_004e85ed
        if (*(const uint8_t *)(rec + 0x11) == 0 ||             // 0x004e85f2 JZ 0x004e85fa
            *(const uint8_t *)(rec + 6) == 4)                  // 0x004e85f4-45f8 JNZ 0x004e860f
        {
            *(uint8_t *)(rec + 0x11) = 1;                      // 0x004e85fa
            *(uint8_t *)(rec + 6)  = 0;                        // 0x004e85fe
            if (g_pMenuEngine_5bda78 != NULL)                  // 0x004e8602-4609
                *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e860b
        }
        if (ev == 1) {                                         // 0x004e860f-4612 JZ 0x004e862a
            int32_t v = *(const int16_t *)(rec + 8);           // 0x004e862a MOVSX
            if (RE_GLOBAL(int32_t, 0x005ef2e8) == v) return;   // 0x004e862e-4634 JZ RET
            RE_GLOBAL(int32_t, 0x005ef2e8) = v;                // 0x004e863b (ECX=edit at 0x004e8636)
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e8640 CALL
            return;                                            // RET 0x004e8645
        }
        if (ev <= 4 || ev > 6) return;                         // 0x004e8614-461c JLE / JG
        *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef2e8); // 0x004e861e-4625
        return;                                                // RET 0x004e8629
    }
    if (*(const uint8_t *)(rec + 0x11) != 0 ||                 // 0x004e85cf JNZ 0x004e85d7
        *(const uint8_t *)(rec + 6) != 4)                      // 0x004e85d1-45d5 JZ RET
    {
        *(uint8_t *)(rec + 0x11) = 0;                          // 0x004e85d7
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e85db
        if (g_pMenuEngine_5bda78 != NULL)                      // 0x004e85df-45e6
            *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e85e8
    }
}
// 0x004e8650..0x004e871f (bound to control id 0x1b): fastcall, RET 0; pushes ESI
// (0x004e8653), POP ESI before every RET. Walks TWO chains at entry: EAX = 4x +0x40
// (0x004e8650-4663) and ESI = 2x +0x3c (0x004e8654-465d), no NULL guards (fault quirk).
// ev==5 (JZ 0x004e8689) goes straight to the set guard; ev!=5: mode!=5 OR
// word[ESI+8] in {1,2} -> clear branch (LAB_0x004e86e4, always RET); mode==5 with another
// value stores [EAX+0x11]=1 / [EAX+6]=0 through the +0x40 chain END (0x004e8681-6885,
// different record than the guard below) and then falls into the set guard.
// Set guard (LAB_0x004e8689, record itself): store +0x11=1,+6=0,engine+2=1 when
// [+0x11]==0 or [+6]==4 (0x004e868c-4694), then switch tail (0x004e86ab LEA EAX,[EDX-1],
// CMP 5, JA RET; table at 0x004e8708, entry = ev-1):
//   0x004e86c7 = ev 1 and 3: commit (see below); 0x004e86e2 = ev 2 and 4: POP/RET;
//   0x004e86ba = ev 5 and 6: word [ECX+8] = word [0x005ef2ec], RET.
// Commit (0x004e86c7): v=(int32)(int16)[ECX+8]; if dword[0x005ef2ec]==v RET;
// ECX=0x005ef1b0 (0x004e86d3) BEFORE store 0x004e86d8, CALL 0x004f4710 (0x004e86dd).
// Clear branch (0x004e86e4): store +0x11=0, +6=4 (AL=4 at 0x004e86e7), engine+2=1 unless
// already [+0x11]==0 && [+6]==4 (0x004e86eb-46f0).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8650(void *self, int32_t ev)
{
    char *rec = (char *)self;
    uint8_t *w40 = (uint8_t *)self;
    for (int i = 0; i < 4; i++)                                // 0x004e8650-4663 (+0x40 chain)
        w40 = *(uint8_t **)(w40 + 0x40);
    uint8_t *w3c = (uint8_t *)self;
    for (int i = 0; i < 2; i++)                                // 0x004e8654-465d (+0x3c chain)
        w3c = *(uint8_t **)(w3c + 0x3c);
    if (ev != 5) {                                             // 0x004e8657 / 0x004e8666 JZ
        if (g_GameMode_5ba2dc != 5) goto clear;                // 0x004e8668-466f JNZ
        uint16_t si = *(const uint16_t *)(w3c + 8);            // 0x004e8671
        if (si == 1 || si == 2) goto clear;                    // 0x004e8675-467f
        *(uint8_t *)(w40 + 0x11) = 1;                          // 0x004e8681 (chain end)
        *(uint8_t *)(w40 + 6)  = 0;                            // 0x004e8685
    }
    if (*(const uint8_t *)(rec + 0x11) == 0 ||                 // 0x004e868e JZ 0x004e8696
        *(const uint8_t *)(rec + 6) == 4)                      // 0x004e8690-4694 JNZ 0x004e86ab
    {
        *(uint8_t *)(rec + 0x11) = 1;                          // 0x004e8696
        *(uint8_t *)(rec + 6)  = 0;                            // 0x004e869a
        if (g_pMenuEngine_5bda78 != NULL)                      // 0x004e869e-46a5
            *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e86a7
    }
    switch (ev - 1) {                                          // 0x004e86ab-46b3 (table 0x004e8708)
    case 0: case 2: {                                          // 0x004e86c7 (ev 1 and 3)
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e86c7 MOVSX
        if (RE_GLOBAL(int32_t, 0x005ef2ec) == v) return;       // 0x004e86cb-46d1 JZ RET
        RE_GLOBAL(int32_t, 0x005ef2ec) = v;                    // 0x004e86d8 (ECX=edit at 0x004e86d3)
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e86dd CALL
        return;
    }
    case 4: case 5:                                            // 0x004e86ba (ev 5 and 6)
        *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef2ec); // 0x004e86ba-46c1
        return;
    default:
        return;                                                // 0x004e86e2 (ev 2 and 4; JA 0x86e2)
    }
clear:                                                         // LAB_0x004e86e4
    if (*(const uint8_t *)(rec + 0x11) != 0 ||                 // 0x004e86eb JNZ 0x004e86f2
        *(const uint8_t *)(rec + 6) != 4)                      // 0x004e86ed-46f0 JZ RET
    {
        *(uint8_t *)(rec + 0x11) = 0;                          // 0x004e86f2
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e86f6 (AL=4 at 0x004e86e7)
        if (g_pMenuEngine_5bda78 != NULL)                      // 0x004e86f9-4700
            *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e8702
    }
}
// 0x004e8720..0x004e88ef (bound to control id 0x1c): fastcall, RET 0. SUB ESP,0xc +
// PUSH EBX/EBP/ESI/EDI (0x004e8720-472c); ev (EDX) is spilled to E-4 (0x004e872d) and
// two chain nodes to E-8/E-0xc (0x004e8737/0x004e8759 - decoded with the pushes in
// flight; asm.py shows "?" because of the SUB). Walks the +0x40 chain 14 nodes deep at
// entry (0x004e8723-4760; the original re-walks from EAX several times, visiting no new
// nodes - one walk c1..c14 here, same faults). EBX=0 at 0x004e8763; CMP EDX,5 at
// 0x004e8765, JZ 0x004e8831.
// ev!=5: mode!=5 (0x004e8775 JZ) -> [ECX+0x11]=0,[ECX+6]=4 (unconditional, NO dirty
//   guard) and RET (0x004e877e-4785).
// mode==5: DX = word[ECX+8] (the RECORD's own value, 0x004e8786):
//  DX==1/2 -> LAB_0x004e87be: reset the five radios: word[c6+8]=1,[0x005ef2e4]=1;
//    word[c4+8]=0,[0x005ef2e8]=0; word[c2+8]=2,[0x005ef2ec]=2; word[c10+8]=0,
//    [0x005ef2dc]=0; word[c12+8]=2,[0x005ef2e0]=2; word[c14+8]=2,[0x005ef2d8]=2;
//    +0x11=0/+6=4 on c6,c4,c2,c10,c14 (NOT c12 - no store at 0x004e8814-482f there,
//    the original only sets word+8 and the global).
//  else   -> LAB_0x004e8796: +0x11=1/+6=0 on c2,c10,c12,c14.
//  (EDX=1 and EDI=2 are set on every path: 0x004e8796-47b7, 0x004e87be-47e9,
//   0x004e8831-4836, so the tail stores below are always 1/0.)
// Tail LAB_0x004e883b: [ECX+0x11]=1, [ECX+6]=0; switch on ev-1 (0x004e8842-484b,
// table 0x004e88d0: [0]=0x004e8889 ev1, [1]/[3]=0x004e88c8 RET, [2]=0x004e8852 ev3,
// [4]/[5]=0x004e8876 ev5/6; JA RET for ev<1/ev>6):
//  ev1 (0x004e8889): if [0x00574b98]==0 and word[ECX+8]==1 -> 0; if [0x00574b9c]==0 and
//    word[ECX+8]==2 -> 0 (DX=1/DI=2 constants, see above); then commit word[ECX+8] to
//    dword [0x005ef2f0] (skip if equal; ECX=0x005ef1b0 at 0x004e88b9 BEFORE store
//    0x004e88be, CALL 0x004f4710 0x004e88c3).
//  ev3 (0x004e8852): if [0x00574b98]==0: [ [ECX+0x64] +0x1 ]=0 (no NULL guard - fault
//    quirk); if [0x00574b9c]==0: [ [ECX+0x64] +0x2 ]=0. RET.
//  ev5/6 (0x004e8876): word[ECX+8] = word [0x005ef2f0]. RET.
// Every RET pops EDI/ESI/EBP/EBX and ADD ESP,0xc (0x004e886e-4875 etc.).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8720(void *self, int32_t ev)
{
    char *rec = (char *)self;
    uint8_t *c[15];                                            // c[1..14], +0x40 chain
    c[1] = *(uint8_t **)(rec + 0x40);                          // 0x004e8723
    for (int i = 2; i <= 14; i++)                              // 0x004e8729-4760
        c[i] = *(uint8_t **)(c[i - 1] + 0x40);
    if (ev == 5) goto tail;                                    // 0x004e8765 / 0x004e8768 JZ
    if (g_GameMode_5ba2dc != 5) {                              // 0x004e876e-4775 JZ
        *(uint8_t *)(rec + 0x11) = 0;                          // 0x004e8777 (MOV [ECX+11],BL)
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e877a
        return;                                                // 0x004e877e-4785
    }
    if (*(const uint16_t *)(rec + 8) == 1 ||                   // 0x004e8786-478e
        *(const uint16_t *)(rec + 8) == 2)                     // 0x004e8790-4794
    {                                                          // LAB_0x004e87be
        *(uint16_t *)(c[6] + 8)  = 1;                          // 0x004e87c3
        RE_GLOBAL(uint32_t, 0x005ef2e4) = 1;                   // 0x004e87c7
        *(uint8_t *)(c[6] + 0x11) = 0;                         // 0x004e87cd
        *(uint8_t *)(c[6] + 6)  = 4;                           // 0x004e87d0
        *(uint16_t *)(c[4] + 8)  = 0;                          // 0x004e87d8
        RE_GLOBAL(uint32_t, 0x005ef2e8) = 0;                   // 0x004e87dc
        *(uint8_t *)(c[4] + 0x11) = 0;                         // 0x004e87e2
        *(uint8_t *)(c[4] + 6)  = 4;                           // 0x004e87e5
        *(uint16_t *)(c[2] + 8)  = 2;                          // 0x004e87ee
        RE_GLOBAL(uint32_t, 0x005ef2ec) = 2;                   // 0x004e87f2
        *(uint8_t *)(c[2] + 0x11) = 0;                         // 0x004e87f8
        *(uint8_t *)(c[2] + 6)  = 4;                           // 0x004e87fb
        *(uint16_t *)(c[10] + 8)  = 0;                         // 0x004e8803 (ESI = EDI->+0x40 x4 = c[10]; 140e: was c[5])
        RE_GLOBAL(uint32_t, 0x005ef2dc) = 0;                   // 0x004e8807
        *(uint8_t *)(c[10] + 0x11) = 0;                        // 0x004e880d
        *(uint8_t *)(c[10] + 6)  = 4;                          // 0x004e8810
        *(uint16_t *)(c[12] + 8) = 2;                          // 0x004e8814 (no dirty store)
        RE_GLOBAL(uint32_t, 0x005ef2e0) = 2;                   // 0x004e8818
        *(uint16_t *)(c[14] + 8) = 2;                          // 0x004e881e
        RE_GLOBAL(uint32_t, 0x005ef2d8) = 2;                   // 0x004e8822
        *(uint8_t *)(c[14] + 0x11) = 0;                        // 0x004e8828
        *(uint8_t *)(c[14] + 6)  = 4;                          // 0x004e882b
    } else {                                                   // LAB_0x004e8796
        *(uint8_t *)(c[2] + 6)  = 0;                           // 0x004e879b
        *(uint8_t *)(c[2] + 0x11) = 1;                         // 0x004e879e
        *(uint8_t *)(c[10] + 0x11) = 1;                        // 0x004e87a5 (ESI = c[10]; 140e: was c[5])
        *(uint8_t *)(c[10] + 6)  = 0;                          // 0x004e87a8
        *(uint8_t *)(c[12] + 0x11) = 1;                        // 0x004e87ab (local E-0xc)
        *(uint8_t *)(c[12] + 6)  = 0;                          // 0x004e87ae
        *(uint8_t *)(c[14] + 0x11) = 1;                        // 0x004e87b1 (EBP)
        *(uint8_t *)(c[14] + 6)  = 0;                          // 0x004e87b4
    }
tail:                                                          // LAB_0x004e883b
    *(uint8_t *)(rec + 0x11) = 1;                              // 0x004e883f (DL=1 all paths)
    *(uint8_t *)(rec + 6)  = 0;                                // 0x004e8843 (BL=0)
    switch (ev - 1) {                                          // 0x004e8846-484b, table 0x004e88d0
    case 0: {                                                  // 0x004e8889 (ev 1)
        if (RE_GLOBAL(uint32_t, 0x00574b98) == 0 &&            // 0x004e8889-488f
            *(const uint16_t *)(rec + 8) == 1)                 // 0x004e8891 (DX=1)
            *(uint16_t *)(rec + 8) = 0;                        // 0x004e8897
        if (RE_GLOBAL(uint32_t, 0x00574b9c) == 0 &&            // 0x004e889b-48a1
            *(const uint16_t *)(rec + 8) == 2)                 // 0x004e88a3 (DI=2)
            *(uint16_t *)(rec + 8) = 0;                        // 0x004e88a9
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e88ad MOVSX
        if (RE_GLOBAL(int32_t, 0x005ef2f0) != v) {             // 0x004e88b1-48b7 JZ RET
            RE_GLOBAL(int32_t, 0x005ef2f0) = v;                // 0x004e88be (ECX=edit 0x004e88b9)
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e88c3
        }
        return;
    }
    case 2: {                                                  // 0x004e8852 (ev 3)
        if (RE_GLOBAL(uint32_t, 0x00574b98) == 0) {            // 0x004e8852-4858
            uint8_t *p = *(uint8_t **)(rec + 0x64);            // 0x004e885a (no NULL guard)
            p[1] = 0;                                          // 0x004e885d
        }
        if (RE_GLOBAL(uint32_t, 0x00574b9c) == 0) {            // 0x004e8860-4866
            uint8_t *p = *(uint8_t **)(rec + 0x64);            // 0x004e8868
            p[2] = 0;                                          // 0x004e886b
        }
        return;
    }
    case 4: case 5:                                            // 0x004e8876 (ev 5 and 6)
        *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef2f0); // 0x004e8876-487d
        return;
    default:
        return;                                                // 0x004e88c8 (ev 2, 4, <1, >6)
    }
}
// 0x004e88f0..0x004e899f (bound to control id 0x55): fastcall, RET 0. ev!=5 AND
// dword [0x005eee34]==0 (0x004e88f0-4801: CMP EDX,5 JZ 0x004e8936; MOV EAX,[0x005eee34];
// TEST; SETNZ AL; TEST; JNZ 0x004e8936): if [ECX+0x11] dirty, clear it, zero
// [0x005ef300] dword and word[ECX+8], CALL 0x004f4710 with ECX=0x005ef1b0 (0x004e891e-4923),
// set engine +2=1; RET either way (0x004e8935). No +6 stores in this callback.
// Otherwise (ev==5 or [0x005eee34]!=0, LAB_0x004e8936): if [ECX+0x11]==0 set it and
// engine+2=1 (guard 0x004e8939-493b). Tail switch (0x004e894e-4956, table 0x004e8984:
// [0]/[2]=0x004e8968 ev 1/3, [1]/[3]=0x004e8935 RET, [4]/[5]=0x004e895d ev 5/6, JA RET):
//  ev1/3: v=(int32)(int16)[ECX+8]; if dword[0x005ef300]==v RET; [0x005ef300]=v
//    (0x004e8974) then ECX=0x005ef1b0 and TAIL-JMP 0x004f4710 (0x004e8979-497e).
//  ev5/6: word[ECX+8] = word[0x005ef300] (0x004e895d-4963).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e88f0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (ev != 5 && RE_GLOBAL(uint32_t, 0x005eee34) == 0) {     // 0x004e88f0-4901
        if (*(const uint8_t *)(rec + 0x11) != 0)               // 0x004e8906-4908 JZ RET
        {
            *(uint8_t *)(rec + 0x11) = 0;                      // 0x004e890a
            RE_GLOBAL(uint32_t, 0x005ef300) = 0;               // 0x004e890e
            *(uint16_t *)(rec + 8) = 0;                        // 0x004e8918
            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e891e-4923
            if (g_pMenuEngine_5bda78 != NULL)                  // 0x004e8928-492f
                *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e8931
        }
        return;                                                // RET 0x004e8935
    }
    if (*(const uint8_t *)(rec + 0x11) == 0)                   // 0x004e8939-493b JNZ 0x004e894e
    {
        *(uint8_t *)(rec + 0x11) = 1;                          // 0x004e893d
        if (g_pMenuEngine_5bda78 != NULL)                      // 0x004e8941-4948
            *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 2) = 1; // 0x004e894a
    }
    switch (ev - 1) {                                          // 0x004e894e-4956, table 0x004e8984
    case 0: case 2: {                                          // 0x004e8968 (ev 1 and 3)
        int32_t v = *(const int16_t *)(rec + 8);               // 0x004e8968 MOVSX
        if (RE_GLOBAL(int32_t, 0x005ef300) == v) return;       // 0x004e896c-4972 JZ RET
        RE_GLOBAL(int32_t, 0x005ef300) = v;                    // 0x004e8974 (store BEFORE ECX=)
        RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f4710)(g_OptionsEdit_5ef1b0); // 0x004e8979-497e tail JMP
        return;
    }
    case 4: case 5:                                            // 0x004e895d (ev 5 and 6)
        *(uint16_t *)(rec + 8) = (uint16_t)RE_GLOBAL(uint16_t, 0x005ef300); // 0x004e895d-4963
        return;
    default:
        return;                                                // 0x004e8935 (ev 2, 4, <1, >6)
    }
}
// 0x004e89a0..0x004e8a1f (bound to control id 0x50): fastcall, RET 0. EAX = EDX (the
// event, kept for the DEC/SUB dispatch). ev!=5 (0x004e89a2-48a5): camera/net test -
// EDX=[0x005bde80]; if cam!=0: CMP [cam],0, JZ clear; (cam==0 or [cam]!=0) then
// EDX=[0x00574644]: net==0 -> dispatch, net!=0 -> clear.
// clear (LAB_0x004e89c0): [ECX+0x11]=0, [ECX+6]=4, RET.
// dispatch (LAB_0x004e89c9, ev==5 also enters here directly): DEC EAX JZ RET (ev==1);
// SUB EAX,2 JNZ RET (only ev==3 has a body).
// ev3 body (0x004e89d1-48a02): Mem_Alloc(0x530) (PUSH 0x523... 0x004e89d1 CALL 0x00523420
// ADD ESP,4); non-NULL -> g_pFileDialog = CFileDialogScreen_Construct(mem, 0, "for"
// (0x0056c678), 1, 2) (thiscall ECX, RET 0x10, 0x004e89e2-48ef) and [0x005b7a80]=ret;
// NULL path 0x004e8a03: EAX=[0x005bda78] FIRST, then [0x005b7a80]=0 (fault order kept).
// Both paths store byte [g_pMenuEngine_5bda78 + 1] = 5 with NO NULL guard on the engine
// (0x004e89f9-49fe / 0x004e8a08-4812 - fault quirk).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e89a0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (ev != 5) {                                             // 0x004e89a2-48a5
        const void *cam = g_pCameraController_5bde80;          // 0x004e89a7
        if ((cam == NULL || *(const uint32_t *)cam != 0) &&    // 0x004e89ad-48b4
            g_NetSession_574644 == NULL) {                     // 0x004e89b6-48be
            goto dispatch;                                     // *cam==0: JZ 0x004e89c0, NO net test
        }
        *(uint8_t *)(rec + 0x11) = 0;                          // LAB_0x004e89c0
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e89c4
        return;                                                // 0x004e89c8
    }
dispatch:                                                      // LAB_0x004e89c9
    if (ev == 1) return;                                       // 0x004e89c9-48ca DEC/JZ
    if (ev != 3) return;                                       // 0x004e89cc-48cf SUB 2/JNZ
    void *mem = Mem_Alloc(0x530);                              // 0x004e89d1-48db
    if (mem != NULL) {                                         // 0x004e89de-48e0
        g_pFileDialog = CFileDialogScreen_Construct(mem, 0, kStrForExt_56c678, 1, 2); // 0x004e89e2-48f4
    } else {
        (void)g_pMenuEngine_5bda78;                            // 0x004e8a03 load-before-store
        g_pFileDialog = NULL;                                  // 0x004e8a08
    }
    *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 1) = 5;        // 0x004e89fe / 0x004e8a12 (unguarded)
}

// 0x004e8a20..0x004e8a9f (bound to control id 0x51): exact twin of 0x004e89a0
// (same camera/net gate at 0x004e8a27-483e, same ev1-no-op / ev3-body dispatch at
// 0x004e8a49) with the file-dialog string 0x0056c674 "sav" (PUSH at 0x004e8a66) and
// Construct args (0, "sav", 1, 2); alloc-failure path 0x004e8a83-4892 identical.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8a20(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (ev != 5) {                                             // 0x004e8a22-4825
        const void *cam = g_pCameraController_5bde80;          // 0x004e8a27
        if ((cam == NULL || *(const uint32_t *)cam != 0) &&    // 0x004e8a2d-4834
            g_NetSession_574644 == NULL) {                     // 0x004e8a36-483e
            goto dispatch;                                     // *cam==0: JZ 0x004e8a40, NO net test
        }
        *(uint8_t *)(rec + 0x11) = 0;                          // LAB_0x004e8a40
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e8a44
        return;                                                // 0x004e8a48
    }
dispatch:                                                      // LAB_0x004e8a49
    if (ev == 1) return;                                       // 0x004e8a49-484a DEC/JZ
    if (ev != 3) return;                                       // 0x004e8a4c-484f SUB 2/JNZ
    void *mem = Mem_Alloc(0x530);                              // 0x004e8a51-485b
    if (mem != NULL) {                                         // 0x004e8a5e-4860
        g_pFileDialog = CFileDialogScreen_Construct(mem, 0, kStrExtSav_56c674, 1, 2); // 0x004e8a62-486f
    } else {
        (void)g_pMenuEngine_5bda78;                            // 0x004e8a83 load-before-store
        g_pFileDialog = NULL;                                  // 0x004e8a88
    }
    *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 1) = 5;        // 0x004e8a7e / 0x004e8a92 (unguarded)
}

// 0x004e8aa0..0x004e8b4f (bound to control id 0x52): fastcall, RET 0. Gate differs from
// the two twins: only the net session is tested (0x004e8aa2-48ab: EDX=[0x00574644];
// net==0 OR ev==5 -> dispatch; else [ECX+0x11]=0, [ECX+6]=4 and RET 0x004e8ab9).
// dispatch (LAB_0x004e8aba): DEC JZ RET (ev==1); SUB 2 JNZ RET (only ev==3).
// ev3 body (0x004e8ac6-48d2): AL=[0x005ee0e6], PUSH 0x530; if AL!=0 the FIRST alloc+
// construct (0x004e8ad4, "for" at 0x004e8ae4, args (0,"for",0,2)); if AL==0 jump
// 0x004e8b01 -> same alloc, "sav" (0x004e8b11), args (0,"sav",0,2). NULL result both
// ways -> 0x004e8b2e ([0x005bda78] load FIRST, [0x005b7a80]=0, engine+1=5, RET).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8aa0(void *self, int32_t ev)
{
    char *rec = (char *)self;
    if (g_NetSession_574644 != NULL && ev != 5) {              // 0x004e8aa8-48af
        *(uint8_t *)(rec + 0x11) = 0;                          // 0x004e8ab1
        *(uint8_t *)(rec + 6)  = 4;                            // 0x004e8ab5
        return;                                                // 0x004e8ab9
    }
    if (ev == 1) return;                                       // 0x004e8aba-48bb DEC/JZ
    if (ev != 3) return;                                       // 0x004e8ac1-48c4 SUB 2/JNZ
    const char *ext = (RE_GLOBAL(uint8_t, 0x005ee0e6) != 0)
        ? kStrForExt_56c678 : kStrExtSav_56c674;               // 0x004e8ac6-48d2 / 0x004e8b11
    void *mem = Mem_Alloc(0x530);                              // PUSH 0x530 at 0x004e8acb;
    if (mem == NULL) {                                         // CALL at 0x004e8ad4 / 0x004e8b01
        (void)g_pMenuEngine_5bda78;                            // 0x004e8b2e load-before-store
        g_pFileDialog = NULL;                                  // 0x004e8b33
    } else {
        g_pFileDialog = CFileDialogScreen_Construct(mem, 0, ext, 0, 2); // 0x004e8ae0-48ed / 0x004e8b0d-481a
    }
    *(uint8_t *)((char *)g_pMenuEngine_5bda78 + 1) = 5;        // 0x004e8afc / 0x004e8b29 / 0x004e8b3d
}
#define kStrNone_56c6f4 ((const char *)0x0056c6f4)   // "NONE" (Ghidra byte read 0x0056c6f4 this session)

// 0x004e8b50..0x004e8d7b (bound to control ids 0x5a..0x74, the 27 keybind rows):
// fastcall(KeyBindWidget * ECX = the row record, event EDX), RET 0. Entry PUSH ECX /
// PUSH EBX,EBP,ESI,EDI (0x004e8b50-485a), EBP = self, RET pops all five (0x004e8d76..).
// Switch on ev-1 (0x004e8b57-4863, table 0x004e8d7c): [0]/[4]/[5] = 0x004e8b6a (ev 1,
// 5, 6: label sync, below); [2] = 0x004e8d2f (ev 3: key drain); [1]/[3] and JA (ev<1,
// ev>6) = 0x004e8d76 RET.
// ev3 (0x004e8d2f): if [0x005ef31c] != 0 RET. Else LEA EAX,[ESP+0x12] / ECX,[ESP+0x13]
// - the two output bytes sit in the E-2/E-1 scratch slots BELOW the five pushes, which
// the original NEVER writes (CRT-thunk residue; modelled as fixed named 0 locals per
// project rule); [0x005ef31c] = EBP (0x004e8d47); FK_PopKey(thiscall 0x005eefc8, RET 8)
// at 0x004e8d4d, then while the popped FLAGS byte (arg2 output, [ESP+0x12]) != 0 pop again
// (0x004e8d52-4874 - the TESTs read [ESP+0x12], not the key at [ESP+0x13]). RET.
// Label sync (0x004e8b6a): slot = g_KeySlotToMapIdx_56bbce[self+0x60]; keyb =
// g_EditKeymap_5ef1d8[slot] (0x004e8b7e); EBX = name dword [keyb*8+0x0056bc48]
// (0x004e8b84; the KeyNameEntry "bindable" byte at 0x004e8fc2 sits at entry+4).
// EDI = self+0xc (current label). If EDI != 0: inline 2-byte-at-a-time strcmp loop
// (0x004e8b91-48af, SBB result); EQUAL -> [0x005ef31c] = 0 and RET (JZ 0x004e8d1f -
// NOTE the global is zeroed on this path too). If different (or EDI == 0): free the old
// label (TEST EDI; PUSH; CALL 0x00523220 = crt_free, 0x004e8bc2-4bcc), SCASB strlen the
// name, PUSH strlen+2 (!! malloc one byte more than needed - original quirk kept),
// CALL 0x005230f0 (crt_malloc), store self+0xc = new buffer BEFORE the copy (0x004e8bed),
// REP MOVSD/MOVSB copy of strlen+1 bytes. Then [self+4] = 0 (0x004e8c0b) and a second
// strcmp (same inline loop) against "NONE" (0x0056c6f4).
// Mode switch: m = byte [self+6]; m > 0x12 -> [0x005ef31c] = 0, RET. Else v =
// byte table [m+0x004e8db0] (19 bytes; IDENTICAL to the table at 0x004e8de0);
// jump table 0x004e8d94 (label != "NONE"): v0 +6=0, v1 +6=5, v2 +6=8, v3 +6=0xa,
// v4 +6=0xd, v5 +6=0x10, v6 no store (0x004e8d1f); all fall to [0x005ef31c] = 0 RET.
// Jump table 0x004e8dc4 (label == "NONE"): v0 +6=4, v1 +6=6, v2 +6=7, v3 +6=0xa,
// v4 +6=0xd, v5 +6=0x10 (falls into 0x004e8d1f), v6 no store.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8b50(void *self, int32_t ev)
{
    uint8_t *rec = (uint8_t *)self;
    switch (ev - 1) {                                          // 0x004e8b57-4863, table 0x004e8d7c
    case 0: case 4: case 5:
        break;                                                 // ev 1, 5, 6: label sync below
    case 2: {                                                  // 0x004e8d2f (ev 3): drain the queue
        if (g_pKeyCaptureWidget_5ef31c != NULL) return;        // 0x004e8d2f-4836
        uint8_t kOut = 0, sOut = 0;                            // E-2/E-1, never written by the
                                                               // original (see comment above)
        g_pKeyCaptureWidget_5ef31c = (KeyBindWidget *)self;    // 0x004e8d47 (MOV [5ef31c],EBP)
        FK_PopKey(g_pKeyHookMgr_5eefc8, &kOut, &sOut);         // 0x004e8d38-484d: arg1 = key
                                                               // (&[ESP+0x13], pushed LAST at
                                                               // 0x004e8d41), arg2 = flags
                                                               // (&[ESP+0x12], pushed FIRST)
        while (sOut != 0)                                      // 0x004e8d52-4874: both loop TESTs
                                                               // read byte [ESP+0x12] = the FLAGS
                                                               // output slot, NOT the key byte
                                                               // (original quirk, keep)
            FK_PopKey(g_pKeyHookMgr_5eefc8, &kOut, &sOut);     // 0x004e8d5a-4869
        return;
    }
    default:
        return;                                                // 0x004e8d76 (ev 2, 4, <1, >6)
    }
    // LAB_0x004e8b6a: resolve the row's key name from the edit copy.
    uint32_t slot  = g_KeySlotToMapIdx_56bbce[rec[0x60]];      // 0x004e8b6f-4876
    uint32_t keyb  = g_EditKeymap_5ef1d8[slot];                // 0x004e8b7e
    const char *name = *(const char *const *)(0x0056bc48 + keyb * 8); // 0x004e8b84
    char *cur = *(char **)(rec + 0xc);                         // 0x004e8b6c
    if (cur != NULL) {                                         // 0x004e8b7c-488b JZ 0x004e8bcf
        const char *a = cur, *b = name;                        // 0x004e8b91-48bb (two bytes per
        while (*a != 0 && *a == *b) { a++; b++; }              // iteration in the original)
        if (*a == *b) { g_pKeyCaptureWidget_5ef31c = NULL; return; } // SBB==0 -> JZ 0x004e8d1f
        crt_free(cur);                                         // 0x004e8bc6-48cc (CALL 0x00523220)
    }
    size_t len = 0;                                            // SCASB: strlen+1 at 0x004e8bd8,
    while (name[len] != 0) len++;                              // INC -> len+2 malloc at 0x004e8bda
    char *dup = (char *)crt_malloc(len + 2);                   // 0x004e8bdb-48dc (quirk: +2)
    *(char **)(rec + 0xc) = dup;                               // 0x004e8bed (store before copy)
    for (size_t i = 0; i <= len; i++) dup[i] = name[i];        // REP MOVSD/MOVSB, strlen+1 bytes
    rec[4] = 0;                                                // 0x004e8c0b
    bool noneEq;                                               // second strcmp vs "NONE"
    { const char *a = dup, *b = kStrNone_56c6f4;
      while (*a != 0 && *a == *b) { a++; b++; }
      noneEq = (*a == *b); }
    static const uint8_t kModeMap[19] = {                      // 0x004e8db0 == 0x004e8de0
        0, 0, 0, 0, 0, 1, 1, 2, 2, 6, 3, 3, 3, 4, 4, 4, 5, 5, 5 };
    static const uint8_t kNewDiff[6] = { 0, 5, 8, 0x0a, 0x0d, 0x10 };  // table 0x004e8d94
    static const uint8_t kNewSame[6] = { 4, 6, 7, 0x0a, 0x0d, 0x10 };  // table 0x004e8dc4
    if (rec[6] <= 0x12) {                                      // 0x004e8c4a-484d / 0x004e8ca3-4ca6
        uint8_t v = kModeMap[rec[6]];
        if (v < 6) rec[6] = noneEq ? kNewSame[v] : kNewDiff[v];
    }
    g_pKeyCaptureWidget_5ef31c = NULL;                         // 0x004e8d1f
}
// 0x004e8e00..0x004e8e1f ("Restore Default Keys" label): fastcall, RET 0. DEC/SUB
// dispatch: ev==1 -> JZ 0x004e8e12 RET (no-op); ev==3 -> tail-JMP 0x004f42a0
// (Hook_Keymap_InitDefault, options.cpp:238) with ECX = 0x005ef1d8 (the keymap field
// of the edit copy, g_EditKeymap_5ef1d8); all other events RET (0x004e8e06 JNZ).
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8e00(void *, int32_t ev)
{
    if (ev == 1) return;                                       // 0x004e8e00-4801 DEC/JZ
    if (ev != 3) return;                                       // 0x004e8e03-4806 SUB 2/JNZ
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f42a0)(g_EditKeymap_5ef1d8); // 0x004e8e08-480d tail JMP
}

// 0x004e8e20..0x004e8eaf ("Accept Keys" label): fastcall, RET 0; PUSH EBX/ESI/EDI
// (0x004e8e22-4825), popped on every RET. DEC/SUB dispatch: ev==1 -> JZ 0x004e8e95
// POP/RET (no-op), ev==3 -> body, all other events same POP/RET.
// Body: walk the zero-terminated key-code byte list g_KeyMapIdxList_56bc28 (data.c
// 0x0056bc28; 0x004e8e2d-4850). If ANY listed key is unbound in the edit keymap
// (byte g_EditKeymap_5ef1d8[key] == 0, 0x004e8e40-4848) -> reject: [self+0x65]=4 and
// RET (0x004e8e99). List end -> [self+0x65]=1 (0x004e8e52), copy edit->live
// (REP MOVSD 0x55 dwords, 0x004e8e56-4865), GameOptions_ApplyToEngineGlobals(live)
// 0x004f43a0, Options_Save(live, "Current.str" 0x0056c6d0) 0x004f4740 (RET 4, EAX
// ignored), ApplyMusicVolume(live) 0x004e7ac0, MenuPage_InvokeAllCallbacksRecursive
// on [0x005ef318] - the identical apply tail of OptionsWidget_Callback_004e7a70.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e8e20(void *self, int32_t ev)
{
    uint8_t *rec = (uint8_t *)self;
    if (ev != 3) return;                                       // 0x004e8e24-482b DEC/SUB/JNZ
    const uint8_t *p = (const uint8_t *)g_KeyMapIdxList_56bc28; // 0x004e8e2d/0x004e8e36
    uint8_t k = *p;
    while (k != 0) {
        if (g_EditKeymap_5ef1d8[k] == 0) {                     // 0x004e8e40-4848 JZ 0x004e8e99
            rec[0x65] = 4;                                     // 0x004e8e9b
            return;
        }
        k = *++p;                                              // 0x004e8e4a-4850
    }
    rec[0x65] = 1;                                             // 0x004e8e52
    memcpy(g_OptionsLive_5ef048, g_OptionsEdit_5ef1b0, 0x55 * 4); // 0x004e8e56-4865
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f43a0)(g_OptionsLive_5ef048); // 0x004e8e67-486c
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *), 0x004f4740)(
        g_OptionsLive_5ef048, (const char *)0x0056c6d0);        // 0x004e8e71-487b
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004e7ac0)(g_OptionsLive_5ef048); // 0x004e8e80-4885
    MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x004e8e8a-4890
}

// 0x004e9320..0x004e934f (bound to control id 0x44): fastcall, RET 0. ev==1 (JZ
// 0x004e932f) or ev 5/6 (CMP 4 JLE RET / CMP 6 JG RET) -> byte [ECX+7] = (g_GameMode
// == 8 ? 0 : 3) (0x004e932f-493d); ev 2..4 and ev>6 -> RET.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e9320(void *self, int32_t ev)
{
    uint8_t *rec = (uint8_t *)self;
    if (ev != 1 && (ev <= 4 || ev > 6)) return;                // 0x004e9323-492d
    rec[7] = (g_GameMode_5ba2dc == 8) ? 0 : 3;                 // 0x004e932f-493d
}

// 0x004e9350..0x004e936f (bound to control id 0x45): fastcall, RET 0. Only ev==1 has
// a body (0x004e9352 DEC; JNZ RET): byte [ECX+7] = (g_GameMode == 5 ? 0 : 3)
// (0x004e9355-4963); all other events RET.
// 0x004e9350..0x004e936f (bound to control id 0x45): fastcall, RET 0. Only ev==1 has
// a body (0x004e9352 DEC; JNZ 0x004e9367 RET): byte [ECX+7] = (g_GameMode == 5 ? 0 : 3)
// (0x004e9355-4963); all other events RET.
static void __attribute__((fastcall)) OptionsWidget_Callback_004e9350(void *self, int32_t ev)
{
    uint8_t *rec = (uint8_t *)self;
    if (ev != 1) return;                                       // 0x004e9352-4953
    rec[7] = (g_GameMode_5ba2dc == 5) ? 0 : 3;                 // 0x004e9355-4963
}

// 0x004e9370..0x004e938f (bound to control id 0x42): fastcall, RET 0. DEC/SUB dispatch:
// ev==1 -> JZ 0x004e938e RET (no-op); ev==3 -> body; others RET. Body: signed CMP word
// [0x005b75e0] (g_nScreenWidth_5b75e0), 0x280: JGE -> [ECX+0x65]=2 (0x004e938a), below
// -> [ECX+0x65]=3 (0x004e9385). (Twin of OptionsWidget_Callback_004e9390, which uses
// 6/5 - session 311.)
static void __attribute__((fastcall)) OptionsWidget_Callback_004e9370(void *self, int32_t ev)
{
    uint8_t *rec = (uint8_t *)self;
    if (ev == 1) return;                                       // 0x004e9372-4973 DEC/JZ
    if (ev != 3) return;                                       // 0x004e9375-4978 SUB 2/JNZ
    rec[0x65] = (g_nScreenWidth_5b75e0 >= 0x280) ? 2 : 3;      // 0x004e937a-498a
}
#define kOptionsMenuCallback_004e84b0 ((void *)&OptionsWidget_Callback_004e84b0)
#define kOptionsMenuCallback_004e84f0 ((void *)&OptionsWidget_Callback_004e84f0)
#define kOptionsMenuCallback_004e8e00 ((void *)&OptionsWidget_Callback_004e8e00)
#define kOptionsMenuCallback_004e8e20 ((void *)&OptionsWidget_Callback_004e8e20)
#define kOptionsMenuCallback_004e9320 ((void *)&OptionsWidget_Callback_004e9320)
#define kOptionsMenuCallback_004e9350 ((void *)&OptionsWidget_Callback_004e9350)
#define kOptionsMenuCallback_004e9370 ((void *)&OptionsWidget_Callback_004e9370)
#define kOptionsMenuCallback_004e85a0 ((void *)&OptionsWidget_Callback_004e85a0)
#define kOptionsMenuCallback_004e8650 ((void *)&OptionsWidget_Callback_004e8650)
#define kOptionsMenuCallback_004e8720 ((void *)&OptionsWidget_Callback_004e8720)
#define kOptionsMenuCallback_004e88f0 ((void *)&OptionsWidget_Callback_004e88f0)
#define kOptionsMenuCallback_004e89a0 ((void *)&OptionsWidget_Callback_004e89a0)
#define kOptionsMenuCallback_004e8a20 ((void *)&OptionsWidget_Callback_004e8a20)
#define kOptionsMenuCallback_004e8aa0 ((void *)&OptionsWidget_Callback_004e8aa0)
#define kOptionsMenuCallback_004e8b50 ((void *)&OptionsWidget_Callback_004e8b50)
#define kOptionsMenuCallback_004e7a30 ((void *)&OptionsWidget_Callback_004e7a30)
#define kOptionsMenuCallback_004e9390 ((void *)&OptionsWidget_Callback_004e9390)
#define kOptionsMenuCallback_004e7a70 ((void *)&OptionsWidget_Callback_004e7a70)
#define kOptionsMenuCallback_004e7bb0 ((void *)&OptionsWidget_Callback_004e7bb0)
#define kOptionsMenuCallback_004e7bf0 ((void *)&OptionsWidget_Callback_004e7bf0)
#define kOptionsMenuCallback_004e7da0 ((void *)&OptionsWidget_Callback_004e7da0)
#define kOptionsMenuCallback_004e7dc0 ((void *)&OptionsWidget_Callback_004e7dc0)
#define kOptionsMenuCallback_004e7c40 ((void *)&OptionsWidget_Callback_004e7c40)
#define kOptionsMenuCallback_004e7df0 ((void *)&OptionsWidget_Callback_004e7df0)
#define kOptionsMenuCallback_004e7ed0 ((void *)&OptionsWidget_Callback_004e7ed0)
#define kOptionsMenuCallback_004e7f20 ((void *)&OptionsWidget_Callback_004e7f20)
#define kOptionsMenuCallback_004e7f90 ((void *)&OptionsWidget_Callback_004e7f90)
#define kOptionsMenuCallback_004e8020 ((void *)&OptionsWidget_Callback_004e8020)
#define kOptionsMenuCallback_004e80f0 ((void *)&OptionsWidget_Callback_004e80f0)
#define kOptionsMenuCallback_004e81c0 ((void *)&OptionsWidget_Callback_004e81c0)
#define kOptionsMenuCallback_004e82e0 ((void *)&OptionsWidget_Callback_004e82e0)
#define kOptionsMenuCallback_004e8390 ((void *)&OptionsWidget_Callback_004e8390)
#define kOptionsMenuCallback_004e8420 ((void *)&OptionsWidget_Callback_004e8420)
#else
#define kOptionsMenuCallback_004e7a30 RE_FUNC(void *, 0x004e7a30)
#define kOptionsMenuCallback_004e9390 RE_FUNC(void *, 0x004e9390)
#define kOptionsMenuCallback_004e7a70 RE_FUNC(void *, 0x004e7a70)
#define kOptionsMenuCallback_004e7bb0 RE_FUNC(void *, 0x004e7bb0)
#define kOptionsMenuCallback_004e7bf0 RE_FUNC(void *, 0x004e7bf0)
#define kOptionsMenuCallback_004e7da0 RE_FUNC(void *, 0x004e7da0)
#define kOptionsMenuCallback_004e7dc0 RE_FUNC(void *, 0x004e7dc0)
#define kOptionsMenuCallback_004e7c40 RE_FUNC(void *, 0x004e7c40)
#define kOptionsMenuCallback_004e7df0 RE_FUNC(void *, 0x004e7df0)
#define kOptionsMenuCallback_004e7ed0 RE_FUNC(void *, 0x004e7ed0)
#define kOptionsMenuCallback_004e7f20 RE_FUNC(void *, 0x004e7f20)
#define kOptionsMenuCallback_004e7f90 RE_FUNC(void *, 0x004e7f90)
#define kOptionsMenuCallback_004e8020 RE_FUNC(void *, 0x004e8020)
#define kOptionsMenuCallback_004e80f0 RE_FUNC(void *, 0x004e80f0)
#define kOptionsMenuCallback_004e81c0 RE_FUNC(void *, 0x004e81c0)
#define kOptionsMenuCallback_004e82e0 RE_FUNC(void *, 0x004e82e0)
#define kOptionsMenuCallback_004e8390 RE_FUNC(void *, 0x004e8390)
#define kOptionsMenuCallback_004e8420 RE_FUNC(void *, 0x004e8420)
#define kOptionsMenuCallback_004e84b0 RE_FUNC(void *, 0x004e84b0)
#define kOptionsMenuCallback_004e84f0 RE_FUNC(void *, 0x004e84f0)
#define kOptionsMenuCallback_004e85a0 RE_FUNC(void *, 0x004e85a0)
#define kOptionsMenuCallback_004e8650 RE_FUNC(void *, 0x004e8650)
#define kOptionsMenuCallback_004e8720 RE_FUNC(void *, 0x004e8720)
#define kOptionsMenuCallback_004e88f0 RE_FUNC(void *, 0x004e88f0)
#define kOptionsMenuCallback_004e89a0 RE_FUNC(void *, 0x004e89a0)
#define kOptionsMenuCallback_004e8a20 RE_FUNC(void *, 0x004e8a20)
#define kOptionsMenuCallback_004e8aa0 RE_FUNC(void *, 0x004e8aa0)
#define kOptionsMenuCallback_004e8b50 RE_FUNC(void *, 0x004e8b50)
#define kOptionsMenuCallback_004e8e00 RE_FUNC(void *, 0x004e8e00)
#define kOptionsMenuCallback_004e8e20 RE_FUNC(void *, 0x004e8e20)
#define kOptionsMenuCallback_004e9320 RE_FUNC(void *, 0x004e9320)
#define kOptionsMenuCallback_004e9350 RE_FUNC(void *, 0x004e9350)
#define kOptionsMenuCallback_004e9370 RE_FUNC(void *, 0x004e9370)
#endif

// 0x004e7520: thiscall(CMenuPage *page), RET 0 (asm 0x004e7520..0x004e7a22 re-read this
// session, size 1283). Stores the page in 0x5ef318, binds every options-menu widget by control
// id (0x4f3e50, PUSH cb; PUSH id, RET 8) or by label (0x4f3e90; label strings and the 32
// widget callbacks all stay original code at their VAs), then copies the live CGameOptions
// 0x5ef048 into the edit copy 0x5ef1b0 (REP MOVSD ECX=0x55, 0x004e7a0f..0x004e7a1e). The
// callback ids/values below were checked against the PUSH pairs in the asm this session.
void __attribute__((thiscall)) OptionsMenu_BindWidgetCallbacks(void *page)
{
    g_pOptionsPage_5ef318 = page;                          // 0x004e752b
    MenuPage_BindCallbackByControlId(page, 0x10, kOptionsMenuCallback_004e7a70);
    MenuPage_BindCallbackByControlId(page, 0x11, kOptionsMenuCallback_004e7bb0);
    MenuPage_BindCallbackByControlId(page, 0x12, kOptionsMenuCallback_004e7f90);
    MenuPage_BindCallbackByLabel(page, kStrConfigName_56c6c4, kOptionsMenuCallback_004e7df0); // "CONFIGNAME"
    MenuPage_BindCallbackByControlId(page, 0x0f, kOptionsMenuCallback_004e7bf0);
    MenuPage_BindCallbackByControlId(page, 0x16, kOptionsMenuCallback_004e8390);
    MenuPage_BindCallbackByControlId(page, 0x17, kOptionsMenuCallback_004e8420);
    MenuPage_BindCallbackByControlId(page, 0x18, kOptionsMenuCallback_004e84b0);
    MenuPage_BindCallbackByControlId(page, 0x19, kOptionsMenuCallback_004e84f0);
    MenuPage_BindCallbackByControlId(page, 0x1a, kOptionsMenuCallback_004e85a0);
    MenuPage_BindCallbackByControlId(page, 0x1b, kOptionsMenuCallback_004e8650);
    MenuPage_BindCallbackByControlId(page, 0x1c, kOptionsMenuCallback_004e8720);
    MenuPage_BindCallbackByControlId(page, 0x1d, kOptionsMenuCallback_004e7a30);
    MenuPage_BindCallbackByControlId(page, 0x55, kOptionsMenuCallback_004e88f0);
    for (int id = 0x1e; id <= 0x28; id++)                  // 11 volume rows
        MenuPage_BindCallbackByControlId(page, id, kOptionsMenuCallback_004e8020);
    for (int id = 0x29; id <= 0x33; id++)
        MenuPage_BindCallbackByControlId(page, id, kOptionsMenuCallback_004e80f0);
    for (int id = 0x34; id <= 0x3e; id++)
        MenuPage_BindCallbackByControlId(page, id, kOptionsMenuCallback_004e81c0);
    MenuPage_BindCallbackByControlId(page, 0x46, kOptionsMenuCallback_004e82e0);
    MenuPage_BindCallbackByControlId(page, 0x53, kOptionsMenuCallback_004e7ed0);
    MenuPage_BindCallbackByControlId(page, 0x54, kOptionsMenuCallback_004e7f20);
    MenuPage_BindCallbackByControlId(page, 0x3f, kOptionsMenuCallback_004e7da0);
    MenuPage_BindCallbackByControlId(page, 0x40, kOptionsMenuCallback_004e7dc0);
    MenuPage_BindCallbackByControlId(page, 0x43, kOptionsMenuCallback_004e7c40);
    MenuPage_BindCallbackByControlId(page, 0x50, kOptionsMenuCallback_004e89a0);
    MenuPage_BindCallbackByControlId(page, 0x51, kOptionsMenuCallback_004e8a20);
    MenuPage_BindCallbackByControlId(page, 0x52, kOptionsMenuCallback_004e8aa0);
    for (int id = 0x5a; id <= 0x74; id++)                  // 27 keybind rows
        MenuPage_BindCallbackByControlId(page, id, kOptionsMenuCallback_004e8b50);
    MenuPage_BindCallbackByLabel(page, kStrRestoreDefaultKeys_56c6ac, kOptionsMenuCallback_004e8e00); // "Restore Default Keys"
    MenuPage_BindCallbackByLabel(page, kStrAcceptKeys_56c6a0, kOptionsMenuCallback_004e8e20); // "Accept Keys"
    MenuPage_BindCallbackByControlId(page, 0x44, kOptionsMenuCallback_004e9320);
    MenuPage_BindCallbackByControlId(page, 0x45, kOptionsMenuCallback_004e9350);
    MenuPage_BindCallbackByControlId(page, 0x42, kOptionsMenuCallback_004e9370);
    MenuPage_BindCallbackByControlId(page, 0x41, kOptionsMenuCallback_004e9390);
    memcpy(g_OptionsEdit_5ef1b0, g_OptionsLive_5ef048, 0x55 * 4); // REP MOVSD 0x004e7a1e
}
RE_REPLACE_SIG(0x004e7520, OptionsMenu_BindWidgetCallbacks, "menu", "56578bf168");

// 0x004e7ac0: thiscall(CGameOptions *opts), RET 0 (asm 0x004e7ac0..0x004e7bae + Ghidra
// re-read this session; first bytes a0 dc a2 5b 00 56 = MOV AL,[0x5ba2dc]; PUSH ESI).
// Front end (mode 5) drives the menu music handle 0x5bc1f0 (passed BY ADDRESS); in game,
// volume goes to the two stream handles 0x5bb408/0x5b7a60 (also by address); Pause gets
// the raw VALUE at 0x5b85d4 (0x004e7b3a PUSH ECX, may be NULL) and Play derefs that value
// once more (0x004e7b8b) but still pushes the handle (0x004e7ba0 PUSH ECX) - A920e fixed. Volume index 0 pauses; otherwise the volume is
// g_MusicVolTable_56e988[idx] and a stream whose state byte is 3 (paused) restarts with
// loops = -1. All three sound callees are __thiscall on g_SoundMgr_5b78c8, RET 4/8/8 (verified
// against the PUSH/RET pairs at 0x004e7ade, 0x004e7b1d, 0x004e7b47, 0x004e7b60, 0x004e7ba4).
void __attribute__((thiscall)) OptionsMenu_ApplyMusicVolume(GameOptions *opts)
{
    if (g_GameMode_5ba2dc == 5) {                          // 0x004e7ac7 CMP AL,5
        int32_t vol = opts->musicVolume;
        if (vol == 0) {                                    // 0x004e7ade
            Sound_Pause(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0);
            return;
        }
        Sound_SetVolume(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0, g_MusicVolTable_56e988[vol]);
        SoundStreamObj *obj = *g_hMenuMusic_5bc1f0;         // 0x004e7b01 MOV EAX,[eax]; TEST; JZ
        if (obj != 0 && obj->state != 0 && obj->state->status == 3)   // 0x004e7b0d..0x004e7b15
            Sound_Play(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0, -1);  // PUSH -1 at 0x004e7b21
        return;
    }
    if (opts->musicVolume == 0) {                          // 0x004e7b47 (re-reads +0x24)
        Sound_Pause(g_SoundMgr_5b78c8, g_hMusicStream);            // pointer value, may be NULL
        return;
    }
    Sound_SetVolume(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408, g_MusicVolTable_56e988[opts->musicVolume]);
    Sound_SetVolume(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60, g_MusicVolTable_56e988[opts->musicVolume]);
    // 0x004e7b81 MOV ECX,[0x5b85d4]: the VALUE at 0x5b85d4 is the ADDRESS of the active
    // stream handle (0x5bb408 or 0x5b7a60), not the object: 0x004e7b8b/91/98 deref once
    // more for the object, then state +0x18 and status byte state+0xc.
    SoundStreamObj **pCur = (SoundStreamObj **)g_hMusicStream;
    if (pCur != 0 && *pCur != 0 && (*pCur)->state != 0 && (*pCur)->state->status == 3)
        Sound_Play(g_SoundMgr_5b78c8, (void *)g_hMusicStream, -1); // PUSH ECX (handle) 0x004e7ba0
}
RE_REPLACE_SIG(0x004e7ac0, OptionsMenu_ApplyMusicVolume, "menu", "a0dca25b00");

// 0x004e8eb0: cdecl(void), RET 0, EAX = 1 when a queued key was consumed, else 0 (asm
// 0x004e8eb0..0x004e908d re-read this session; 0x004e907d XOR/1 and 0x004e9089 MOV EAX,1).
// Keybind capture modal: shows the 0x28-byte "Press desired key" CTooltipBox (0x5ef320 =
// g_TooltipBox, lazily Mem_Alloc + Ctor(0x5047d0) with the mouse WORDs at 0x004e8ed4..0x004e8f02;
// Render 0x504b40 runs even when the allocation failed, as original), pops exactly one key from
// the queue (0x4e0a80, ECX=0x5eefc8, RET 8), skipping a leading 0x10/0x12/0x11 modifier chain
// and folding 0x0d+x to 0x0d unless x == 0x5f (0x004e8f1c..0x004e8f68: three sequential TEST/JZ
// pops, then the 0x0d pop; only the key BYTES are stored, so plain uint8_t locals match), then
// on any key != ESC (0x1b, cancel path at 0x004e8fb9): bindable test against the 8-byte table
// at 0x56bc4c (0x004e8fc2), store the key at 0x5ef1d8+g_KeySlotToMapIdx[widget+0x60] (BEFORE
// the list-head test, 0x004e8fdc..0x004e8ff3), clear the same key from every other slot in the
// zero-terminated index list 0x56bc28 (loop 0x004e8ff9..0x004e9018), then the accept/reject
// cue (mode 5: 0 / 1; in game: 0x9c / 0x9d via 0x5220f0), MenuPage_InvokeAllCallbacksRecursive
// on 0x5ef318 (0x004e906b), 0x5ef31c cleared BEFORE dtor 0x504b20 + Mem_Free 0x523220, and
// 0x5ef320 cleared at the end (0x004e907b..0x004e9088).
int32_t __cdecl OptionsMenu_UpdateKeybindCapture(void)
{
    if (g_pKeyCaptureWidget_5ef31c == 0)                   // 0x004e8eb5
        return 0;
    if (g_TooltipBox == 0) {                               // 0x004e8ecc
        void *mem = Mem_Alloc(0x28);
        g_TooltipBox = (CTooltipBox *)((mem != 0)
            ? CTooltipBox_Ctor((CTooltipBox *)mem, (int16_t)g_CursorX_5b7874,
                               (int16_t)g_CursorY_5b7878, g_szPressDesiredKey_56c6fc, 8, 0x140)
            : 0);
    }
    CTooltipBox_Render(g_TooltipBox, g_pBackBuffer_5fe230); // 0x004e8f0b (NULL this allowed, as original)

    uint8_t key = 0, valid = 0;                            // [ESP+0xc]/[ESP+0xb], uninit in orig
    FK_PopKey(g_pKeyHookMgr_5eefc8, &key, &valid);         // 0x004e8f10
    if (valid == 0)
        return 0;                                          // 0x004e8f1a
    if (key == 0x10) { FK_PopKey(g_pKeyHookMgr_5eefc8, &key, &valid); }   // 0x004e8f1c
    if (key == 0x12) { FK_PopKey(g_pKeyHookMgr_5eefc8, &key, &valid); }   // 0x004e8f31
    if (key == 0x11) { FK_PopKey(g_pKeyHookMgr_5eefc8, &key, &valid); }   // 0x004e8f46
    if (key == 0x0d) {                                     // 0x004e8f5b
        FK_PopKey(g_pKeyHookMgr_5eefc8, &key, &valid);
        if (key != 0x5f)
            key = 0x0d;                                    // 0x004e8f68 byte store
    }

    if (key != 0x1b) {                                     // 0x004e8fb9 (ESC: skip bind + cue)
        int cue;
        if (g_KeyNames_56bc4c[key].bindable != 0) {        // 0x004e8fc2
            uint32_t slot = g_KeySlotToMapIdx_56bbce[g_pKeyCaptureWidget_5ef31c->keySlot];
            g_EditKeymap_5ef1d8[slot] = key;               // 0x004e8ff3 (store precedes the list test)
            for (const uint8_t *p = g_KeyMapIdxList_56bc28; *p != 0; p++)  // 27 entries, read_memory this session
                if ((uint32_t)*p != slot && g_EditKeymap_5ef1d8[*p] == key)
                    g_EditKeymap_5ef1d8[*p] = 0;
            cue = (g_GameMode_5ba2dc == 5) ? 0 : 0x9c;     // 0x004e901d..0x004e902a
        } else {
            cue = (g_GameMode_5ba2dc == 5) ? 1 : 0x9d;     // 0x004e902f..0x004e903e
        }
        SoundPlayChannel(g_SoundMgr_5b78c8, cue);                  // 0x004e9041 (0x5220f0, RET 4)
    }

    MenuPage_InvokeAllCallbacksRecursive(g_pOptionsPage_5ef318); // 0x004e906b/0x004e9074
    CTooltipBox *tip = g_TooltipBox;
    g_pKeyCaptureWidget_5ef31c = 0;                        // 0x004e9061 BEFORE dtor (as asm)
    if (tip != 0) {
        CTooltipBox_Destruct(tip);                         // 0x004e9068
        Mem_Free(tip);                                   // 0x004e906e (0x523220)
    }
    g_TooltipBox = 0;                                      // 0x004e907b
    return 1;                                              // 0x004e9089
}
RE_REPLACE_SIG(0x004e8eb0, OptionsMenu_UpdateKeybindCapture, "menu", "a11cf35e00");

// 0x004e9090: cdecl(void), RET 0 (11 bytes: a1 1c f3 5e 00 | 85 c0 | 0f 95 c0 | c3, re-read
// from the asm this session). Returns (0x5ef31c != 0) in AL; the upper 3 bytes of EAX keep the
// pointer's upper bytes exactly like MOV EAX / TEST / SETNZ AL.
uint32_t __cdecl OptionsMenu_IsCapturingKeybind(void)
{
    uint32_t v = (uint32_t)(uintptr_t)g_pKeyCaptureWidget_5ef31c;
    return (v & 0xffffff00u) | (v != 0 ? 1u : 0u);
}
RE_REPLACE_SIG(0x004e9090, OptionsMenu_IsCapturingKeybind, "menu", "a11cf35e00");

// 0x004e90a0: cdecl(void), RET 0. Destroys and frees the hover CTooltipBox at 0x5ef324, then
// clears it (0x004e90a0..0x004e90c6, asm line 301883 this session: MOV ECX,[0x5ef324]; PUSH ESI;
// TEST ECX; JZ; CALL 0x504b20 (dtor, this=ECX); PUSH ESI; CALL 0x523220; ADD ESP,4;
// MOV dword [0x5ef324],0 unconditionally; POP ESI; RET).
void __cdecl Tooltip_DestroyHover(void)
{
    CTooltipBox *tip = g_pHoverTooltip_5ef324;
    if (tip != 0) {
        CTooltipBox_Destruct(tip);
        Mem_Free(tip);
    }
    g_pHoverTooltip_5ef324 = 0;
}
RE_REPLACE_SIG(0x004e90a0, Tooltip_DestroyHover, "menu", "8b0d24f35e");

// 0x004e90d0: fastcall(int itemId (ECX), int forceHide (EDX), const char *text, const int
// *bounds), RET 8 (asm 0x004e90d0..0x004e9311 + Ghidra decompile cross-checked this session;
// 0x004e90d6/0x004e90da store EDX/ECX to the frame, 0x004e9311 RET 8). While the same item
// stays hovered (itemId == 0x56c69c), forceHide == 0 and text is non-empty: start a hover tick
// (GetTickCount IAT 0x00600504), and one tick later load borders if needed (0x004ea5b0 on
// *0x5bda78, NO NULL check as original) and create the tooltip beside the mouse on the side
// away from the centre of bounds (or of the screen when bounds == NULL, 0x004e915e..0x004e9180),
// clamped into bounds. The centre comparisons truncate to (int16_t) (MOVSX of the stored WORDs,
// 0x004e91d5/0x004e91f5), like the 0x504710 halves (SAR BX/AX,1 at 0x004e9128/0x004e912f).
// Otherwise it sets start-tick to 0, renders then destroys an existing tooltip and returns 1.
// Always stores itemId in 0x56c69c and renders the live tooltip (0x004e92cd..0x004e9311).
int32_t __fastcall Tooltip_UpdateHover(int32_t itemId, int32_t forceHide, const char *text,
        const int32_t *bounds)
{
    int32_t result = 0;
    int16_t w = 0, h = 0;                                  // uninit in the original
    MeasureTooltipDimensions(text, &w, &h);                // 0x004e90e1 fastcall(text, &w, &h) RET 4
    int16_t halfW = (int16_t)(w >> 1);                     // SAR BX,1 0x004e912f
    int16_t halfH = (int16_t)(h >> 1);                     // SAR AX,1 0x004e9128

    int32_t left, top, right, bottom;
    if (bounds != 0) {
        left = bounds[0]; top = bounds[1]; right = bounds[2]; bottom = bounds[3];
    } else {                                               // 0x004e915e..0x004e9180
        bottom = (int32_t)g_nScreenHeight_5b7834 - 1;      // MOVSX word - 1
        right = (int32_t)g_nScreenWidth_5b75e0 - 1;
        left = 0;
        top = 0;
    }
    int32_t centerY = ((bottom - top) >> 1) + top;         // SAR, signed
    int32_t centerX = ((right - left) >> 1) + left;

    if (g_HoverLastId_56c69c == itemId && forceHide == 0 && text != 0 && text[0] != 0) {
        if (g_HoverStartTick_5ef328 == 0)
            g_HoverStartTick_5ef328 = imp_GetTickCount();  // 0x004e91c0 CALL [0x600504]
        if (g_pHoverTooltip_5ef324 == 0 && imp_GetTickCount() - g_HoverStartTick_5ef328 != 0) {
            MenuEngine *menu = ((MenuEngine *)g_pMenuEngine_5bda78);       // 0x004e9218 (no NULL check, as original)
            if (menu->bordersLoaded == 0)
                MenuEngine_LoadBorderSpritesAndCreateSurfaces(menu); // 0x004e9224

            int32_t x, y;
            int32_t mx = g_CursorX_5b7874;             // 0x004e9229
            if (mx > (int32_t)(int16_t)centerX)            // MOVSX-truncated compare
                x = mx - halfW - 8;
            else
                x = mx + halfW + 8;
            int32_t my = g_CursorY_5b7878;
            if (my > (int32_t)(int16_t)centerY)
                y = my - halfH - 8;
            else
                y = my + halfH + 8;

            if (x + w - halfW > right)                     // 4 clamps 0x004e923e..0x004e9263
                x = right + halfW - w;
            if (x - halfW < left)
                x = left + halfW;
            if (y - halfH < top)
                y = top + halfH;
            if (y + h - halfH > bottom)
                y = bottom + halfH - h;

            void *mem = Mem_Alloc(0x28);                 // 0x004e9265 PUSH 0x28
            g_pHoverTooltip_5ef324 = (CTooltipBox *)((mem != 0)
                ? CTooltipBox_Ctor((CTooltipBox *)mem, (int16_t)x, (int16_t)y, text, 8, 0x140)
                : 0);
        }
    } else {                                               // 0x004e92cf..0x004e92f7 teardown
        CTooltipBox *tip = g_pHoverTooltip_5ef324;
        g_HoverStartTick_5ef328 = 0;
        if (tip != 0) {
            CTooltipBox_Render(tip, g_pBackBuffer_5fe230);
            tip = g_pHoverTooltip_5ef324;                  // re-read, as original
            if (tip != 0) {
                CTooltipBox_Destruct(tip);
                Mem_Free(tip);
            }
            result = 1;
            g_pHoverTooltip_5ef324 = 0;
        }
    }

    g_HoverLastId_56c69c = itemId;                         // 0x004e92cd
    if (g_pHoverTooltip_5ef324 != 0)
        CTooltipBox_Render(g_pHoverTooltip_5ef324, g_pBackBuffer_5fe230); // 0x004e92fa
    return result;                                         // 0x004e9311 RET 8
}
RE_REPLACE_SIG(0x004e90d0, Tooltip_UpdateHover, "menu", "83ec245355");

// Body of 0x004e9550: the 8-entry jump table at 0x004e9da8 (MOVSX of s->state, JA for <0 or >7
// jumps to the tail) and the tail 0x004e9ce9..0x004e9da6. Every case falls through to the tail
// (case 6 via the "jmp 0x4e9ce9" at 0x004e9b89). Re-read in full from the asm this session
// (slices starting at asm line 302222). The reply body matched except the two deviations and the
// *0x574be0 naming recorded in the header comment above.
static void MenuEngine_Body(MenuEngine *s)
{
    switch (s->state) {
    case 0:                                              // 0x004e9bbd entry
        s->state = 1;
        if (g_GameMode_5ba2dc == 8 && g_NetSession_574644 == 0) {        // 0x004e9bc6 / 0x004e9bd1
            g_ClockPauseCount_5bd960--;                   // 0x004e9bd4 DEC dword
            if (g_ClockPauseCount_5bd960 == 0) {          // 0x004e9bd7 JNZ -> 0x004e9c5d
                uint32_t pausedAt = g_ClockPausedAt_5bd964;
                uint32_t delta = imp_timeGetTime() - g_ClockBaseTick_5bd968;
                delta -= (uint32_t)g_ClockAdjust_5bd958 * 6u;      // *3 then SHL 1 (0x004e9bf4)
                delta -= pausedAt;
                g_ClockBaseTick_5bd968 += delta;          // 0x004e9c24 MOV [0x5bd968], base+delta
                g_TickCounter = (int32_t)(GameClock_GetElapsedTimeMs(g_GameClockObj_5bd928) >> 5);
                                                       // 0x004e9c2a CALL 0x4a43c0; SHR 5 -> [0x5bd94c]
                uint32_t elapsed2 = GameClock_GetElapsedTimeMs(g_GameClockObj_5bd928)
                        - (uint32_t)g_ClockAdjust_5bd958 * 6u;     // 0x004e9c3c second call
                g_GameMs = (int32_t)elapsed2;             // 0x005bd938
                // 0x004e9c7d..0x004e9c90: FILD qword {elapsed2,0}; FMUL dword 0.001f [0x53d7b0];
                // FSTP dword [0x5bd944].
                g_ClockSeconds_5bd944 =
                        (float)((double)(int64_t)(uint32_t)elapsed2 * (double)g_fMsToSec_53d7b0);
            }
        }
        Mouse_FlushEvents();        // 0x004e19e0 (fastcall, this in ECX)
        if (g_GameMode_5ba2dc == 5) {                     // 0x004e9c4a CMP AL,5
            uint8_t backPage = g_nBlitPage_5bc4d4;        // reply macro bug fix (unparenthesised cast)
            CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c, g_pScreenRect_5b9e60,
                    backPage, 0);                         // 0x004e9c66
            ResetAllMainMenuButtons();                    // 0x004e9c95 (cdecl, no args set up)
            g_mainMenuSel_5bd504 = 0;
            if (g_pMenuBg_5bc4ac != 0)
                CMainMenuBackground_ResetState(g_pMenuBg_5bc4ac);
        } else {                                          // 0x004e9cba..0x004e9cf1
            if (g_pSoftwareCursorManager != 0) {          // *0x00574be0 = software cursor manager
                g_pSoftwareCursorManager->bSaveUnder1Valid = 0;      // +0x94 (0x004e9cba)
                g_pSoftwareCursorManager->bSaveUnderBothBuffers = 1; // +0x54 (EBP = 1, 0x004e9cc6)
            }
            g_pScreen5bbe64->b01 = 0;                     // 0x004e9cd0, NO NULL check (as original)
            CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1); // 0x004e7030 EBP=1
            g_pModal573bbc->flag0a4 = 1;                  // 0x00573bbc +0xa4, NO NULL check
        }
        break;
    case 1:                                              // open page, pause the game clock
        MenuEngine_OpenMenuPage(s);
        if (g_GameMode_5ba2dc == 8 && g_NetSession_574644 == 0) {
            if (g_ClockPauseCount_5bd960 == 0)
                g_ClockPausedAt_5bd964 = imp_timeGetTime() - g_ClockBaseTick_5bd968;
            g_ClockPauseCount_5bd960++;
        }
        if (g_pMenuBg_5bc4ac != 0)
            g_pMenuBg_5bc4ac[0x10] = 0;                   // CMainMenuBackground +0x10 visible byte
        s->state = 2;
        break;
    case 2:                                              // iris opening
        if (MenuEngine_AnimateMenuIrisOpen(s)) {
            s->state = 3;
            s->playOpenSound = 1;
            s->hover0 = 0;
            s->hover1 = 0;
            s->hover2 = 0;
        }
        if (g_pMenuBg_5bc4ac != 0)                        // reads the WORD at frameRect.top (0x5c)
            CMainMenuBackground_SetCloudY(g_pMenuBg_5bc4ac, (int16_t)s->frameRect.top);
        s->frontBlitCount = 0;
        break;
    case 3:                                              // 0x004e95e0 sliding doors opening
        Menu_RestoreBarsUnderEngine(s);                   // 0x004e9612..0x004e963c
        if (MenuEngine_StepSlidingDoorsOpen(s))
            s->state = 4;
        else
            Menu_MoveAndDrawEngineBars(s);                // 0x004e9646..0x004e9698
        Menu_BlitMenuTextLayer(s);                        // 0x004e969c..0x004e96d9
        Menu_DrawDoorsAndCenterOrnaments(s);              // 0x004e96da..0x004e9780
        if (s->frontBlitCount < (int32_t)g_nDrawPage_5b7bd4) {   // reply's "P3g_FrontBlitFrames"
            s->frontBlitCount++;
            Menu_BlitEngineWorkToFront(s);
        }
        s->frontBlitCount = 0;
        Menu_PlayEngineOpenCue(s);                        // 0x004e97cf..0x004e97ef
        s->playOpenSound = 0;
        Mouse_FlushEvents();
        break;
    case 4:                                              // open, handle input
        if (g_pSoftwareCursorManager == 0 && g_GameMode_5ba2dc != 5)
            s->frontBlitCount = 0;
        if (s->frontBlitCount < (int32_t)g_nDrawPage_5b7bd4) {
            s->frontBlitCount++;
            Menu_BlitEngineWorkToFront(s);
        }
        if (g_pModalDialog_5b9a18 == 0)                    // reply P3g_ModalBlock = [0x5b9a18]
            MenuEngine_ProcessInputAndActivePopups(s);
        break;
    case 5:                                              // file/confirm dialog screen
        CFileDialogScreen_UpdateAndRender(g_pFileDialog); // *0x005b7a80 (0x005059a0)
        break;
    case 6: {                                            // 0x004e9885 doors closing
        Menu_RestoreBarsUnderEngine(s);                   // 0x004e98a3..0x004e98e4
        s->fx.dwSize = 0x64;                              // 0x004e98eb MOV [ESI+0xa8]
        uint32_t colour = s->fillColor;                   // 0x004e98e7 MOV AX,[ESI+0x0e]
        s->fx.dwFillColor = colour;                       // 0x004e98f1 MOV [ESI+0xf8]
        Menu_FillEngineRectWithFx(s, s->workSurface, &s->innerRect, colour);
        if (MenuEngine_StepSlidingDoorsClose(s)) {        // 0x004e9930 CALL 0x4eb250
            if (s->closeReason == 0 && s->reopenFlag != 0) {   // 0x004e9938
                MenuEngine_RenderCurrentMenuPageWidgets(s, s->textSurface); // 0x004e9956 [ESI+0x12c]
                s->state = 3;
                s->playOpenSound = 1;
                s->hover0 = 0;
                s->hover1 = 0;
                s->hover2 = 0;
            } else {                                      // close finished -> state 7
                s->fx.dwSize = 0x64;                      // 0x004e9973
                if (g_wPixelBpp_5bb3fc == 0x10)
                    s->fx.dwFillColor = ConvertColor1555ToNative16Bit(0x3e0) & 0xffffu;
                else
                    s->fx.dwFillColor = 0;
                Menu_FillEngineRectWithFx(s, s->textSurface, g_pScreenRect_5b9e60,
                        s->fx.dwFillColor);
                s->state = 7;
                if (g_pMenuBg_5bc4ac != 0)
                    CMainMenuBackground_SnapCloudToBottom(g_pMenuBg_5bc4ac);
            }
        } else {
            Menu_MoveAndDrawEngineBars(s);                // 0x004e99fc..0x004e9a39
        }
        Menu_BlitMenuTextLayer(s);                        // common 0x004e9a3b
        Menu_DrawDoorsAndCenterOrnaments(s);
        s->frontBlitCount = 0;                            // 0x004e9b01 MOV [ESI+0x10],0
        if (g_nDrawPage_5b7bd4 != 0) {
            s->frontBlitCount = 1;
            Menu_BlitEngineWorkToFront(s);
        }
        Menu_PlayEngineOpenCue(s);                        // 0x004e9b63..0x004e9b7b
        s->playOpenSound = 0;
        break;                                            // jmp 0x004e9ce9 at 0x004e9b89
    }
    case 7:                                              // 0x004e9b8b closed
        s->state = 0;
        if (g_GameMode_5ba2dc == 5) {
            uint8_t backPage = g_nBlitPage_5bc4d4;        // reply macro bug fix (as case 0)
            CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c, g_pScreenRect_5b9e60,
                    backPage, 0);                         // 0x004e9ba9
            ResetAllMainMenuButtons();                    // 0x004e9bb3
        }
        break;
    default:                                             // <0 or >7: straight to the tail
        break;
    }

    // 0x004e9ce9 tail: a pending left click OUTSIDE frameRect (+0x58..+0x64, inclusive) closes
    // the menu (reason 4). No press: JZ 0x004e9d5a (the block below still runs).
    if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0) {  // three NULLs, 0x004e9cf1..cf5
        int32_t mx = g_CursorX_5b7874;
        bool outside = true;
        if (mx >= s->frameRect.left && mx <= s->frameRect.right) {
            int32_t my = g_CursorY_5b7878;
            if (my >= s->frameRect.top && my <= s->frameRect.bottom)
                outside = false;
        }
        if (outside) {
            if (g_bInMenuUiInput_5b75dc != 0) {           // 0x004e9d25
                s->closeReason = 4;                       // +0x04
                s->state = 6;                             // +0x01
                s->playOpenSound = 1;                     // +0x06
            } else {
                if (g_pScreen5bbe64 != 0)
                    g_pScreen5bbe64->b01 = 0;
                if (((MenuEngine *)g_pMenuEngine_5bda78) != 0)
                    CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1);
            }
        }
    }

    // 0x004e9d5f: auto-clear the 0x5bbe64 popup byte when no menu has taken input.
    // Reply bug fixed: the condition is B && E && F && (G || camera->fortress == 0) (0x004e9d74..).
    ScreenView5bbe64 *pf = g_pScreen5bbe64;
    if (g_bInMenuUiInput_5b75dc == 0 && pf != 0 && pf->b01 != 0
            && (pf->b02 != 0 || ((CCameraController *)g_pCameraController_5bde80)->targetFortress == 0)) {
        pf->b01 = 0;
        if (((MenuEngine *)g_pMenuEngine_5bda78) != 0)
            CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1);
    }
}

// Popup trace for 0x004e9550, carried over from src/debug/popup_trace.cpp (the RE_WRAP there is
// deleted). Enabled only with STRAT_RE_TRACE_POPUP=1 (getenv at static init, as the old wrap);
// when unset the rebuild runs the body only. Same log line as the old Trace_Mengine.
static const bool s_tracePopupMenu = getenv("STRAT_RE_TRACE_POPUP") != 0;

// 0x004e9550: thiscall(MenuEngine *this), RET 0 (full body 0x004e9550..0x004e9da6 re-read this
// session: SUB ESP,8; PUSH EBX/EBP/ESI/EDI; MOV ESI,ECX; XOR EBX,EBX; MOV EBP,1; MOVSX state
// byte +0x01; 8-entry jump table at 0x004e9da8; a negative or >7 state jumps straight to the
// common tail 0x004e9ce9; epilogue POP EDI/ESI/EBP/EBX; ADD ESP,8; RET - the 8 is the frame,
// there are NO stack args, caller 0x0050ad9b). States: 0 idle (resume game clock, front-end or
// cursor-manager bookkeeping), 1 open page + pause clock, 2 iris open, 3 doors opening,
// 4 open/input, 5 file dialog, 6 doors closing (or reopen at 3), 7 closed.
// RE_SELFTEST_SKIP(0x004e9550): (136i s386, form fixed s423) the hook is a trace wrapper around
// MenuEngine_Body (the STRAT_RE_TRACE_POPUP log path calls it between snapshots);
// the original body is the ~1900-byte 8-case render state machine calling the live
// clock 0x004a43c0, the cursor manager [0x00574be0], sound cue 0x005220f0, the
// door/bar CAnimatedSprite blt chain 0x00503cb0/0x005039c0/0x00503b30 and page
// input 0x004ebc10 - the full engine object graph. Its pieces (0x004e9fd0,
// 0x004ea8f0, 0x004eaa60, 0x004eaf40, 0x004eb3f0, 0x004eb5c0...) are audited as
// separate 136i lines; the dispatch itself needs an in-game A/B (boot -> menu).
void __attribute__((thiscall)) MenuEngine_UpdateAndRender(MenuEngine *self)
{
    if (!s_tracePopupMenu) {
        MenuEngine_Body(self);
        return;
    }
    unsigned char *o = (unsigned char *)self;
    int before = (signed char)o[1];
    unsigned char pressB = g_SnapPressMods_5ee710;
    int px = (short)g_SnapPressX_5ee712;
    int py = (short)g_SnapPressY_5ee714;
    int r[4];
    for (int i = 0; i < 4; i++)
        r[i] = *(int *)(o + 0x58 + 4 * i);
    MenuEngine_Body(self);
    int after = (signed char)o[1];
    bool press = (pressB & 1) != 0;
    if (before != after || press) {
        re_log("popup[mengine] this=%p state %d->%d press=%d x=%d y=%d rect=[%d,%d,%d,%d] inRect=%d",
               (void *)self, before, after, press ? 1 : 0, px, py, r[0], r[1], r[2], r[3],
               (px >= r[0] && px <= r[2] && py >= r[1] && py <= r[3]) ? 1 : 0);
    }
}
RE_REPLACE_SIG(0x004e9550, MenuEngine_UpdateAndRender, "menu", "83ec085355");

// ============================================================================
// M036 part 1 - the CMenuEngine object itself: 0x004e9dd0..0x004eb250.
// Every field offset, constant and call convention below is from the asm text
// read in decomp/strat_all.asm this session (functx dumps of the twelve heads).
// ============================================================================

// The blit pair used by every border/ornament site: software Surface_SoftwareBlit
// (0x00502220: ECX = source surface, EDX = &spr->rcSrc, then dst/dstRect/flags on the
// stack) or IDirectDrawSurface2::Blt (vtable +0x14) with DDBLT_KEYSRC|DDBLT_WAIT
// (0x1008000), or |DDBLT_DDFX (0x1008800) plus the engine fx block for the mirrored
// copies (0x004eab0d/0x004eab1a, 0x004eacb3/0x004eacba, ...).
static void Menu_BltSpriteRect(CSpriteSurface *spr, void *dst, RECT *dstRect,
        int softFlags, uint32_t bltFlags, MenuBltFx *fx)
{
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(spr->surface, &spr->rcSrc, dst, dstRect, softFlags);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)dst, dstRect, (IDirectDrawSurface2 *)spr->surface,
                &spr->rcSrc, bltFlags, fx);
}

// Unlink-and-free the RECT box list at +0x120 (0x004ea404..0x004ea446). The loop unlinks
// the head node, fixes the two links and only then frees the node - and when the node has
// no +0x10 successor it frees NOTHING (0x004ea419 JZ 0x004ea43e jumps past the Mem_Free),
// which ends the walk because +0x120 was just set to 0. Kept exactly as the asm has it.
// NOT the shape of the loop inside 0x004eb700 (0x004eb715..0x004eb74d), which frees every
// node - see MenuEngine_RenderCurrentMenuPageWidgets (A920j).
static void MenuEngine_FreeBoxList(MenuEngine *self)
{
    MenuBoxNode *n = self->boxHead;
    while (n != 0) {
        MenuBoxNode *next = n->next;                  // 0x004ea40e (+0x10)
        self->boxHead = next;                         // 0x004ea413
        if (n != 0) {                                 // 0x004ea411 TEST EAX,EAX / 0x004ea419 JZ
            if (next != 0)                            // 0x004ea41e TEST ECX,ECX / 0x004ea420 JZ
                next->prev = n->prev;                 // 0x004ea422/25 (+0x14)
            MenuBoxNode *prev = n->prev;              // 0x004ea428
            if (prev != 0)
                prev->next = next;                    // 0x004ea42f/32
            Mem_Free(n);                            // 0x004ea435, cdecl 0x00523220
        }
        n = self->boxHead;                            // 0x004ea43e
    }
}

// Reposition the 8 door panels to the current slide offset (the block inlined at
// 0x004eb136.. in StepSlidingDoorsOpen and at 0x004eb290.. in StepSlidingDoorsClose;
// both copies are identical, so it is one helper here). hw/hh are the 16-bit SAR+MOVSX
// halves of menuW/menuH; dx/dy are the __ftol'd (0x005283d0, chop) door offsets.
static void MenuEngine_PlaceDoorPanels(MenuEngine *self, int16_t dx, int16_t dy)
{
    int hw = (int)((int16_t)self->menuW >> 1);        // 0x004eb136 MOV CX / SAR CX,1 / MOVSX
    int hh = (int)((int16_t)self->menuH >> 1);        // 0x004eb146 MOV DX / SAR DX,1 / MOVSX
    CSpriteSurface *cf;
    cf = self->doors[0].currentFrame;                 // +0x38c
    cf->rcDest.left = hw - cf->width - (int)dx;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf = self->doors[1].currentFrame;                 // +0x3ec
    cf->rcDest.left = (int)dx + hw;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf = self->doors[2].currentFrame;                 // +0x44c
    cf->rcDest.top = hh - cf->height - (int)dy;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;
    cf = self->doors[3].currentFrame;                 // +0x4ac
    cf->rcDest.top = (int)dy + hh;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;
    cf = self->doors[4].currentFrame;                 // +0x50c
    cf->rcDest.left = (int)dx + hw;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf = self->doors[5].currentFrame;                 // +0x56c
    cf->rcDest.left = hw - cf->width - (int)dx;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf = self->doors[6].currentFrame;                 // +0x5cc
    cf->rcDest.top = (int)dy + hh;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;
    cf = self->doors[7].currentFrame;                 // +0x62c
    cf->rcDest.top = hh - cf->height - (int)dy;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;
}

// 0x004e9dd0: thiscall(MenuEngine *this), RET 0, returns this (0x004e9eed MOV EAX,ESI).
// Constructs the 10 CSpriteSurfaces at +0x130, the 8 doors and 4 bars, clears the state,
// builds the +0x810 CDirtyRectTracker over a Mem_Alloc(0x10) block (5 = max rect count,
// 0x004feb80 RET 4 returning this) and loads the border sprites (0x004ea5b0).
MenuEngine *__attribute__((thiscall)) MenuEngine_Construct(MenuEngine *self)
{
    for (int i = 0; i < 10; i++)
        CSpriteSurface_Ctor(&self->sprites[i]);        // 0x00502ef0, RET 0
    for (int i = 0; i < 8; i++)
        CAnimatedSprite_Init(&self->doors[i]);         // 0x005035f0 loop (0x004e9e4e)
    for (int i = 0; i < 4; i++)
        CAnimatedSprite_Init(&self->bars[i]);
    self->menuPage = 0;
    self->hover = 0;
    uint8_t mode = g_GameMode_5ba2dc;                  // 0x004e9e95.. CMP AL,4/5/6
    if (mode == 4 || mode == 5 || mode == 6)
        self->workSurface = 0;                         // 0x004e9ea6 (guarded store)
    self->textSurface = 0;                             // 0x004e9eae (unconditional)
    self->frontBlitCount = 0;
    self->bordersLoaded = 0;
    self->playOpenSound = 0;
    self->boxHead = 0;
    self->boxTail = 0;
    self->unk_002 = 0;
    void *mem = Mem_Alloc(0x10);                     // 0x00523420 cdecl
    if (mem != 0)
        self->dirtyTracker = CDirtyRectTracker_Construct(mem, 5);
    else
        self->dirtyTracker = 0;                        // 0x004e9ef3 path
    MenuEngine_LoadBorderSpritesAndCreateSurfaces(self);
    return self;
}
RE_REPLACE_SIG(0x004e9dd0, MenuEngine_Construct, "menu", "53568bf157");

// 0x004e9f10: thiscall, RET 0. Releases everything (0x004ea400), then destroys the
// anims back-to-front (bars[3..0] at 0x00503610, then the door loop from +0x688 down)
// and the 10 sprite surfaces in reverse (0x00502f30).
void __attribute__((thiscall)) MenuEngine_Destruct(MenuEngine *self)
{
    MenuEngine_ReleaseAllSurfacesAndSprites(self);
    for (int i = 3; i >= 0; i--)
        CAnimatedSprite_ReleaseAllFrames(&self->bars[i]); // 0x00503610 thunk -> 0x005038f0
    for (int i = 7; i >= 0; i--)
        CAnimatedSprite_ReleaseAllFrames(&self->doors[i]); // 0x00503610 thunk -> 0x005038f0
    for (int i = 9; i >= 0; i--)
        CSpriteSurface_Dtor(&self->sprites[i]);
}
RE_REPLACE_SIG(0x004e9f10, MenuEngine_Destruct, "menu", "5356578bf9");

// 0x004e9fd0: thiscall, RET 0. Opens a page: loads the borders if needed, clears the
// screen on draw page 2, selects the page from the 0x005b7bd8 list, computes the WORD
// menu size and the centring rects, (re)creates the work surface, draws the frame,
// corners and doors, then primes the iris-open animation from the cursor position.
// 136i audit s421: SELF-TESTED in st_menu.cpp - the s386 NONDET objection is met by
// driving a heap-free arm: bordersLoaded != 0 skips the 0x004ea5b0 loader, nDrawPage
// != 2 skips the DDSurf_Blt retry/Present/fill block (Sleep via [0x00600570]),
// g_GameMode = 7 takes workSurface from g_pSurface_5fe238 (no QuickSurfaceCreate
// 0x00500bc0 / COM Release), the page chain is armed no-widget with [self+0x120]/
// [self+0x808] cleared and every door bgSaveMode (+0x50) = 0, so neither 0x004eb700's
// MenuEvent malloc (0x004eb910) nor 0x00503b30's per-door save buffers run and no
// heap pointer enters the compared engine object. Fixture fact: 0x004eb3f0 writes
// through the bar RECT POINTER fields [self+0x68c]/0x6ec/0x74c/0x7ac - they must
// point at planted objects, not the inline bar area. PASS default, -ControlWord 007f
// and -Together. Still un-driven (in-game A/B: open the options menu): the loader
// arm, the nDrawPage==2 loop, QuickSurfaceCreate/Release, box/event allocs.
// NOTE (136i s386 audit fix): the two
// doorSpeed lines were re-checked against FILD/FISUB int + FMUL float + ONE FSTP
// (0x004ea228-0x004ea25e) and switched to long double - (double) double-rounds the
// int x 24-bit float product before the float store.
void __attribute__((thiscall)) MenuEngine_OpenMenuPage(MenuEngine *self)
{
    if (self->bordersLoaded == 0)
        MenuEngine_LoadBorderSpritesAndCreateSurfaces(self);   // 0x004e9fdd

    if (g_nDrawPage_5b7bd4 == 2) {                             // 0x004e9fe2
        int32_t bltRes = 0;                                    // EDI on the hardware path
        if (g_bSoftwareBlit_5b7fe4 == 0) {
            for (int tries = 16; ; tries--) {                  // 0x004e9ffb MOV EBP,0x10
                bltRes = (int32_t)DDSurf_Blt(
                        (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, g_pScreenRect_5b9e60,
                        (IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60,
                        0x1000000, 0);
                if (bltRes == 0)
                    break;
                imp_Sleep(8);                                  // 0x004ea028/2a
                if (bltRes == 0)                               // 0x004ea030: re-test of the
                    break;                                     // same value (dead, kept)
                if (tries <= 1)                                // 0x004ea034 DEC/CMP/JG
                    break;
            }
        }
        // 0x004ea039..0x004ea04c: fill only when the software flag is set OR the Blt failed.
        if (!(g_bSoftwareBlit_5b7fe4 == 0 && bltRes == 0)) {
            for (int i = 0; i < 2; i++) {                      // the same block twice
                uint32_t col;                                  // (0x004ea04e and 0x004ea088)
                if (g_wPixelBpp_5bb3fc == 0x10)
                    col = ConvertColor1555ToNative16Bit(0) & 0xffff;
                else
                    col = 1;
                SoftwareFillSurfaceRect(g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60, col, 0);
                if (i == 0)
                    PresentBackBuffer(1);                      // 0x004ea07e MOV ECX,1
            }
        }
    }

    // page list (0x004ea0b3): head +0x10c, then (signed byte) reopenFlag walks of ->next.
    self->menuPage = ((CMenuPage *)g_MenuPageRoot);
    int nPages = (int)(signed char)self->reopenFlag;
    for (int i = 0; i < nPages; i++)
        self->menuPage = self->menuPage->next;                 // +0x18, 0x004ea0ce
    CMenuPage *page = self->menuPage;

    // menu size in WORD arithmetic (0x004ea0e1..): doors[2].currentFrame->width plus
    // double sprites[2].width plus page->w; menuH uses doors[0].currentFrame->WIDTH too.
    uint16_t mw = (uint16_t)((uint16_t)(self->sprites[2].width << 1)
            + (uint16_t)self->doors[2].currentFrame->width + (uint16_t)page->w);
    uint16_t mh = (uint16_t)((uint16_t)(self->sprites[2].height << 1)
            + (uint16_t)self->doors[0].currentFrame->width + (uint16_t)page->h);
    if ((int16_t)mw > g_nScreenWidth_5b75e0)                   // signed WORD clamp (0x004ea131)
        mw = (uint16_t)g_nScreenWidth_5b75e0;
    if ((int16_t)mh > g_nScreenHeight_5b7834)                  // 0x004ea141
        mh = (uint16_t)g_nScreenHeight_5b7834;
    self->menuW = (int16_t)mw;
    self->menuH = (int16_t)mh;
    page->x = ((int)self->menuW - page->w) >> 1;               // 0x004ea14b
    page->y = ((int)self->menuH - page->h) >> 1;               // 0x004ea15d

    self->frameRect.top = ((int)g_nScreenHeight_5b7834 - (int)self->menuH) >> 1;  // 0x004ea17e
    self->frameSrcRect.bottom = (int)self->menuH;  // 0x004ea18e MOV [ESI+0x74],ECX (menuH;
                                                   // +0x74 = frameSrcRect.bottom, A920h fixed)
    self->frameRect.left = ((int)g_nScreenWidth_5b75e0 - (int)self->menuW) >> 1;  // 0x004ea191
    self->frameRect.right = self->frameRect.left + (int)self->menuW;
    self->frameRect.bottom = self->frameRect.top + (int)self->menuH;
    self->frameSrcRect.top = 0;
    self->frameSrcRect.left = 0;
    self->frameSrcRect.right = (int)self->menuW;               // 0x004ea1b2

    self->hover0 = 0;                                          // 0x004ea1b5..0x004ea1c7
    self->hover1 = 0;
    self->hover2 = 0;
    self->activePopup = 0;
    MenuEngine_RenderCurrentMenuPageWidgets(self, self->textSurface);   // 0x004eb700 RET 4

    if (g_GameMode_5ba2dc == 7 || g_GameMode_5ba2dc == 8) {    // 0x004ea1d7/0x004ea1db
        self->workSurface = g_pSurface_5fe238;
    } else {
        if (self->workSurface != 0) {
            COM_Release(self->workSurface);                 // vtable +0x08
        }
        self->workSurface = QuickSurfaceCreate((int)self->menuW, (int)self->menuH);
    }
    MenuEngine_ClearMenuBackgroundAndDrawBorder(self);         // 0x004eb9a0

    // door slide speeds (0x004ea210): (menuH/2 - sprites[2].height) * 0.1f and the same
    // from menuW/2 and sprites[2].width, as integer->x87 FILD/FISUB/FMUL.
    self->doorOffX = 0.0f;                                       // 0x004ea205 / 0x004ea20a
    self->doorOffY = 0.0f;
    int hh2 = (int)((int16_t)self->menuH >> 1);                   // 0x004ea210 SAR CX,1 + MOVSX
    int hw2 = (int)((int16_t)self->menuW >> 1);                   // 0x004ea244 SAR DX,1 + MOVSX
    // long double (x87 80-bit) on purpose: the asm is FILD int / FISUB int dword /
    // FMUL float dword / ONE FSTP - the exact int32*24-bit product needs <= 55
    // significand bits (fits 80-bit, NOT 53-bit double: (double) here would
    // double-round on the (float) cast).
    self->doorSpeedY = (float)(((long double)hh2 - (long double)self->sprites[2].height)
            * (long double)g_fDoorSpeed_53d7b4);                  // FISUB/FMUL dword ptr [+0x1c]
    self->doorSpeedX = (float)(((long double)hw2 - (long double)self->sprites[2].width)
            * (long double)g_fDoorSpeed_53d7b4);

    MenuEngine_DrawOuterFrameBorders(self, self->workSurface); // 0x004eaa60, arg pushed 0x004ea23c
    MenuEngine_DrawOuterCornerOrnaments(self, self->workSurface);   // 0x004eadb0
    MenuEngine_ResetSlidingDoorPositions(self);                // 0x004eaf40
    MenuEngine_InitInnerDoorFrameRects(self);                  // 0x004eb3f0 (part 2 rebuilds it)
    self->doorStep = 0;
    for (int i = 0; i < 8; i++)
        CAnimatedSprite_RestoreSaveNewAndBlit(&self->doors[i], self->workSurface, 0);
    MenuEngine_DrawCenterEdgeOrnaments(self, self->workSurface);    // 0x004eac00

    // iris start rect from the cursor: the four steps are C signed /10 divisions
    // (IMUL 0x66666667 + SAR 2 + sign fixup at 0x004ea302..0x004ea397).
    int32_t cx = g_CursorX_5b7874;
    int32_t cy = g_CursorY_5b7878;
    self->irisStepL = (float)((cx - self->frameRect.left) / 10);
    self->irisStepR = (float)((self->frameRect.right - cx) / 10);
    self->irisStepT = (float)((cy - self->frameRect.top) / 10);
    self->irisStepB = (float)((self->frameRect.bottom - cy) / 10);
    self->irisL = (float)((double)cx - (double)self->irisStepL);
    self->irisR = (float)((double)cx + (double)self->irisStepR);
    self->irisT = (float)((double)cy - (double)self->irisStepT);
    self->irisB = (float)((double)cy + (double)self->irisStepB);
    self->irisCounter = 0;
    self->playOpenSound = 0;

    // 0x004ea3d0: front-end pages ask the cursor manager to save under both buffers.
    if ((g_GameMode_5ba2dc == 2 || g_GameMode_5ba2dc == 8) && g_pSoftwareCursorManager != 0) {
        g_pSoftwareCursorManager->bSaveUnder1Valid = 0;        // +0x94
        g_pSoftwareCursorManager->bSaveUnderBothBuffers = 1;   // +0x54
    }
}
RE_REPLACE_SIG(0x004e9fd0, MenuEngine_OpenMenuPage, "menu", "515355568b");

// 0x004ea400: thiscall, RET 0 (0x004ea5a3 POP EDI/ESI then RET). Frees the box list,
// releases the 10 sprite surfaces (0x00503500) in the order 0,1,2,3,4,8,9,5,7,6
// (0x004ea448..0x004ea4b1), releases all frames (0x005038f0) for bars[0..3] then
// doors[0..7], and releases the work surface only in game modes 4/5/6 (0x004ea53a).
// The text surface is released unconditionally (0x004ea565), then the +0x810 tracker
// (0x004fec50, then Mem_Free with ADD ESP,4 at 0x004ea596).
void __attribute__((thiscall)) MenuEngine_ReleaseAllSurfacesAndSprites(MenuEngine *self)
{
    MenuEngine_FreeBoxList(self);

    static const int kSurfOrder[10] = {0, 1, 2, 3, 4, 8, 9, 5, 7, 6};
    for (int i = 0; i < 10; i++)
        CSpriteSurface_ReleaseSurface(&self->sprites[kSurfOrder[i]]);   // 0x00503500
    for (int i = 0; i < 4; i++)
        CAnimatedSprite_ReleaseAllFrames(&self->bars[i]);               // 0x005038f0
    for (int i = 0; i < 8; i++)
        CAnimatedSprite_ReleaseAllFrames(&self->doors[i]);

    uint8_t mode = g_GameMode_5ba2dc;                                   // 0x004ea53a
    if ((mode == 4 || mode == 5 || mode == 6) && self->workSurface != 0) {
        COM_Release(self->workSurface);                              // 0x004ea558
        self->workSurface = 0;                                          // 0x004ea55b
    }
    if (self->textSurface != 0) {                                       // 0x004ea565
        COM_Release(self->textSurface);                              // 0x004ea572
        self->textSurface = 0;                                          // 0x004ea575
    }
    if (self->dirtyTracker != 0) {                                      // 0x004ea57f
        CDirtyRectTracker_Destruct(self->dirtyTracker);                 // 0x004fec50, ECX
        Mem_Free(self->dirtyTracker);                                 // 0x00523220 cdecl
        self->dirtyTracker = 0;                                         // 0x004ea599
    }
}
RE_REPLACE_SIG(0x004ea400, MenuEngine_ReleaseAllSurfacesAndSprites, "menu", "568bf1578b");

// 0x004ea5b0: thiscall, RET 0 (PUSH ECX ... RET). Loads the frame decorations. Above
// 0x280 pixels wide (SIGNED word compare at 0x004ea5b8: CMP AX,0x280 / JLE) the wide
// pieces go through the scaling loaders with a screen-size scale factor.
// The push order at 0x004ea5cc..0x004ea5f1 confirms the reply: the FILD/FSTP pair reuses
// the screen-width stack slot, and the PUSH 0x3f800000 sits below it, so sprites[0] gets
// (sx, 1.0f) and - symmetrically at 0x004ea655 - sprites[1] gets (1.0f, sy).
void __attribute__((thiscall)) MenuEngine_LoadBorderSpritesAndCreateSurfaces(MenuEngine *self)
{
    if ((int16_t)g_nScreenWidth_5b75e0 > 0x280) {
        int sw = (int)(int16_t)g_nScreenWidth_5b75e0;    // 0x004ea5b1 MOV AX / 0x004ea5c5 MOVSX
        int sh = (int)(int16_t)g_nScreenHeight_5b7834;
        float sx = (float)((double)sw * (double)g_fInvScreenW_53d7b8);   // 0x004ea5db FMUL
        float sy = (float)((double)sh * (double)g_fInvScreenH_53d7bc);
        SpriteSheet_Load4(&self->sprites[0], 1, g_pMenuArchive_5b8870, sx, 1.0f);
        CAnimatedSprite_LoadScaledFramesFromArchive(&self->bars[2], 0x15,   // 0x00503780 RET 0x1c
                g_pMenuArchive_5b8870, 1, 0, 1, sx, 1.0f);
        CAnimatedSprite_LoadScaledFramesFromArchive(&self->bars[3], 0x15,
                g_pMenuArchive_5b8870, 1, 0, 1, sx, 1.0f);
        SpriteSheet_Load4(&self->sprites[1], 3, g_pMenuArchive_5b8870, 1.0f, sy);
        CAnimatedSprite_LoadScaledFramesFromArchive(&self->bars[0], 0x13,
                g_pMenuArchive_5b8870, 1, 0, 1, 1.0f, sy);
        CAnimatedSprite_LoadScaledFramesFromArchive(&self->bars[1], 0x13,
                g_pMenuArchive_5b8870, 1, 0, 1, 1.0f, sy);
    } else {
        SpriteSheet_Load3(&self->sprites[0], 1, g_pMenuArchive_5b8870, 0);   // 0x00502f80 RET 0xc
        SpriteSheet_Load3(&self->sprites[1], 3, g_pMenuArchive_5b8870, 0);
        CAnimatedSprite_LoadFramesFromArchive(&self->bars[0], 0x13, g_pMenuArchive_5b8870, 1, 0, 1, 0);
        CAnimatedSprite_LoadFramesFromArchive(&self->bars[1], 0x13, g_pMenuArchive_5b8870, 1, 0, 1, 0);
        CAnimatedSprite_LoadFramesFromArchive(&self->bars[2], 0x15, g_pMenuArchive_5b8870, 1, 0, 1, 0);
        CAnimatedSprite_LoadFramesFromArchive(&self->bars[3], 0x15, g_pMenuArchive_5b8870, 1, 0, 1, 0);
    }

    // the ornament sheets, in the order the asm loads them (5->[2], ..., 0x1b->[7], 0x19->[6])
    SpriteSheet_Load3(&self->sprites[2], 0x5, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[3], 0xf, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[4], 0x11, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[5], 0x17, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[7], 0x1b, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[6], 0x19, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[8], 0x1d, g_pMenuArchive_5b8870, 0);
    SpriteSheet_Load3(&self->sprites[9], 0x1f, g_pMenuArchive_5b8870, 0);

    // the eight door anims: ids 7,7,9,9,0xb,0xb,0xd,0xd at +0x388..+0x628 (0x004ea7cb..)
    for (int i = 0; i < 8; i++)
        CAnimatedSprite_LoadFramesFromArchive(&self->doors[i], 7 + (i & ~1),
                g_pMenuArchive_5b8870, 1, 0, 1, 0);

    self->textSurface = QuickSurfaceCreate((int)(int16_t)g_nScreenWidth_5b75e0,   // ECX/EDX
            (int)(int16_t)g_nScreenHeight_5b7834);
    if (g_wPixelBpp_5bb3fc == 0x10)                                    // 0x004ea7e8
        self->fillColor = (uint16_t)(ConvertColor1555ToNative16Bit(0x405) & 0xffff);
    else
        self->fillColor = 1;
    self->bordersLoaded = 1;
}
RE_REPLACE_SIG(0x004ea5b0, MenuEngine_LoadBorderSpritesAndCreateSurfaces, "menu", "5166a1e075");

// 0x004ea8f0: thiscall, RET 0, returns AL. Grows the iris rectangle out from the cursor
// over 10 steps, blitting the work surface into the front buffer through it; the tenth
// step uses the whole frame rectangle and returns 1. Modes 2 and 8 skip the animation.
uint8_t __attribute__((thiscall)) MenuEngine_AnimateMenuIrisOpen(MenuEngine *self)
{
    if (g_GameMode_5ba2dc == 8 || g_GameMode_5ba2dc == 2)
        return 1;

    // x87.h x87_ftol = the EXACT 0x005283d0 contract (chop, FISTP qword, return low
    // dword): NaN/inf/huge -> low dword of 0x8000000000000000 = 0, where a bare C
    // (int) cast would give 0x80000000 (session 386 self-test case 1 saw both).
    int l = x87_ftol(self->irisL);
    if (l < 0)
        l = 0;
    self->irisRect.left = l;
    int r = x87_ftol(self->irisR);
    if (r > g_nScreenWidth_5b75e0)
        r = g_nScreenWidth_5b75e0;
    self->irisRect.right = r;
    int t = x87_ftol(self->irisT);
    if (t < 0)
        t = 0;
    self->irisRect.top = t;
    int b = x87_ftol(self->irisB);
    if (b > g_nScreenHeight_5b7834)
        b = g_nScreenHeight_5b7834;
    self->irisRect.bottom = b;

    if (++self->irisCounter >= 10) {
        self->irisRect = self->frameRect;                       // final step: full frame
        if (g_bSoftwareBlit_5b7fe4 != 0)
            Surface_SoftwareBlit(self->workSurface, &self->frameSrcRect,
                    g_pBackBuffer_5fe230, &self->irisRect, 1);
        else
            DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->irisRect,
                    (IDirectDrawSurface2 *)self->workSurface, &self->frameSrcRect,
                    0x1008000, 0);
        return 1;
    }
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(self->workSurface, &self->frameSrcRect,
                g_pBackBuffer_5fe230, &self->irisRect, 1);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, &self->irisRect,
                (IDirectDrawSurface2 *)self->workSurface, &self->frameSrcRect, 0x1008000, 0);
    self->irisL -= self->irisStepL;
    self->irisR += self->irisStepR;
    self->irisT -= self->irisStepT;
    self->irisB += self->irisStepB;
    return 0;
}
RE_REPLACE_SIG(0x004ea8f0, MenuEngine_AnimateMenuIrisOpen, "menu", "a0dca25b00");

// 0x004eaa60: thiscall(MenuEngine *, void *dst), RET 4. The two horizontal bars from
// sprites[0] (top, then bottom) and the two vertical ones from sprites[1] (left, then
// right). Each pair shortens its source rect by 2 pixels (s0->rcSrc.right at 0x004eaad2,
// s1->rcSrc.bottom at 0x004eab64) so the corner ornaments can overlap the ends.
void __attribute__((thiscall)) MenuEngine_DrawOuterFrameBorders(MenuEngine *self, void *dst)
{
    int mw = (int)(int16_t)self->menuW;                         // 0x004eaa78 MOVSX
    int mh = (int)(int16_t)self->menuH;
    CSpriteSurface *s0 = &self->sprites[0];

    self->drawRect.top = 2;
    self->drawRect.left = 2;
    self->drawRect.right = mw - 2;
    self->drawRect.bottom = s0->height + 2;
    s0->rcSrc.right = mw - 4;
    Menu_BltSpriteRect(s0, dst, &self->drawRect, 1, 0x1008000, 0);

    self->drawRect.top = mh - s0->height - 2;                   // 0x004eab05
    self->drawRect.bottom = self->drawRect.top + s0->height;
    Menu_BltSpriteRect(s0, dst, &self->drawRect, 1, 0x1008000, 0);

    CSpriteSurface *s1 = &self->sprites[1];
    self->drawRect.top = 2;
    self->drawRect.left = 2;
    self->drawRect.right = s1->width + 2;
    self->drawRect.bottom = mh - 2;
    s1->rcSrc.bottom = mh - 4;
    Menu_BltSpriteRect(s1, dst, &self->drawRect, 1, 0x1008000, 0);

    int left = mw - s1->width - 2;                              // 0x004eab9d
    self->drawRect.left = left;
    self->drawRect.right = left + s1->width;                    // top/bottom unchanged
    Menu_BltSpriteRect(s1, dst, &self->drawRect, 1, 0x1008000, 0);
}
RE_REPLACE_SIG(0x004eaa60, MenuEngine_DrawOuterFrameBorders, "menu", "5355568bf1");

// 0x004eac00: thiscall(self, dst), RET 4. sprites[4] centred on the left edge and its
// mirror on the right (DDBLT_DDFX with fx.dwDDFX = 2 at 0x004eaca8, software flags 3),
// sprites[3] centred on the top edge and its mirror at the bottom (dwDDFX = 4 at
// 0x004ead6c, software flags 5).
void __attribute__((thiscall)) MenuEngine_DrawCenterEdgeOrnaments(MenuEngine *self, void *dst)
{
    int mw = (int)(int16_t)self->menuW;
    int mh = (int)(int16_t)self->menuH;
    CSpriteSurface *s4 = &self->sprites[4];

    self->drawRect.left = 0;
    self->drawRect.top = (mh >> 1) - (s4->height >> 1);         // 0x004eac1d SAR,1 x2
    self->drawRect.right = s4->width;
    self->drawRect.bottom = self->drawRect.top + s4->height;
    Menu_BltSpriteRect(s4, dst, &self->drawRect, 1, 0x1008000, 0);

    self->drawRect.right = mw;                                  // mirrored right edge
    self->drawRect.left = mw - s4->width;
    self->fx.dwDDFX = 2;
    Menu_BltSpriteRect(s4, dst, &self->drawRect, 3, 0x1008800, &self->fx);

    CSpriteSurface *s3 = &self->sprites[3];
    self->drawRect.top = 0;
    self->drawRect.left = (mw >> 1) - (s3->width >> 1);         // 0x004eacf0
    self->drawRect.right = self->drawRect.left + s3->width;
    self->drawRect.bottom = s3->height;
    Menu_BltSpriteRect(s3, dst, &self->drawRect, 1, 0x1008000, 0);

    self->drawRect.bottom = mh;                                 // mirrored bottom edge
    self->drawRect.top = mh - s3->height;
    self->fx.dwDDFX = 4;
    Menu_BltSpriteRect(s3, dst, &self->drawRect, 5, 0x1008800, &self->fx);
}
RE_REPLACE_SIG(0x004eac00, MenuEngine_DrawCenterEdgeOrnaments, "menu", "5355568bf1");

// 0x004eadb0: thiscall(self, dst), RET 4. sprites[2] in the four corners: plain at the
// top-left, dwDDFX 2 top-right (flags 3), 6 bottom-right (flags 7), 4 bottom-left
// (flags 5).
void __attribute__((thiscall)) MenuEngine_DrawOuterCornerOrnaments(MenuEngine *self, void *dst)
{
    int mw = (int)(int16_t)self->menuW;
    int mh = (int)(int16_t)self->menuH;
    CSpriteSurface *s2 = &self->sprites[2];

    self->drawRect.left = 0;                                    // 0x004eadc8
    self->drawRect.top = 0;
    self->drawRect.right = s2->width;
    self->drawRect.bottom = s2->height;
    Menu_BltSpriteRect(s2, dst, &self->drawRect, 1, 0x1008000, 0);

    self->drawRect.right = mw;                                  // top-right
    self->drawRect.left = mw - s2->width;
    self->fx.dwDDFX = 2;
    Menu_BltSpriteRect(s2, dst, &self->drawRect, 3, 0x1008800, &self->fx);

    self->drawRect.bottom = mh;                                 // bottom-right
    self->drawRect.top = mh - s2->height;
    self->fx.dwDDFX = 6;
    Menu_BltSpriteRect(s2, dst, &self->drawRect, 7, 0x1008800, &self->fx);

    self->drawRect.left = 0;                                    // bottom-left
    self->drawRect.right = s2->width;
    self->fx.dwDDFX = 4;
    Menu_BltSpriteRect(s2, dst, &self->drawRect, 5, 0x1008800, &self->fx);
}
RE_REPLACE_SIG(0x004eadb0, MenuEngine_DrawOuterCornerOrnaments, "menu", "5355568bf1");

// 0x004eaf40: thiscall, RET 0. Puts the eight door panels at the closed position, one
// pixel inside the frame. D0/D1 hang from the top edge at the hw split, D2/D3 stand
// against the right edge (they use the FULL menuW, MOVSX of [+0x8]), D4/D5 lie against
// the bottom edge (FULL menuH) at the hw split, D6/D7 stand against the left edge.
void __attribute__((thiscall)) MenuEngine_ResetSlidingDoorPositions(MenuEngine *self)
{
    int hw = (int)((int16_t)self->menuW >> 1);       // 0x004eaf4a SAR DX,1 + 0x004eaf51 MOVSX
    int hh = (int)((int16_t)self->menuH >> 1);       // 0x004eaf72 SAR SI,1 + 0x004eaf7f MOVSX
    int mw = (int)(int16_t)self->menuW;              // MOVSX word [+0x8] (0x004eaf9d)
    int mh = (int)(int16_t)self->menuH;              // MOVSX word [+0xa] (0x004eaff9)
    CSpriteSurface *cf;

    cf = self->doors[0].currentFrame;                        // +0x38c
    cf->rcDest.top = 1;
    cf->rcDest.left = hw - cf->width;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf->rcDest.bottom = cf->height + 1;

    cf = self->doors[1].currentFrame;                        // +0x3ec
    cf->rcDest.top = 1;
    cf->rcDest.left = hw;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf->rcDest.bottom = cf->height + 1;

    cf = self->doors[2].currentFrame;                        // +0x44c
    cf->rcDest.left = mw - cf->width - 1;
    cf->rcDest.right = mw - 1;
    cf->rcDest.top = hh - cf->height;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;

    cf = self->doors[3].currentFrame;                        // +0x4ac
    cf->rcDest.left = mw - cf->width - 1;
    cf->rcDest.right = mw - 1;
    cf->rcDest.top = hh;
    cf->rcDest.bottom = cf->height + hh;

    cf = self->doors[4].currentFrame;                        // +0x50c
    cf->rcDest.left = hw;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf->rcDest.top = mh - cf->height - 1;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;

    cf = self->doors[5].currentFrame;                        // +0x56c
    cf->rcDest.left = hw - cf->width;
    cf->rcDest.right = cf->rcDest.left + cf->width;
    cf->rcDest.top = mh - cf->height - 1;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;

    cf = self->doors[6].currentFrame;                        // +0x5cc
    cf->rcDest.left = 1;
    cf->rcDest.right = cf->width + 1;
    cf->rcDest.top = hh;
    cf->rcDest.bottom = cf->height + hh;

    cf = self->doors[7].currentFrame;                        // +0x62c
    cf->rcDest.left = 1;
    cf->rcDest.right = cf->width + 1;
    cf->rcDest.top = hh - cf->height;
    cf->rcDest.bottom = cf->rcDest.top + cf->height;
}
RE_REPLACE_SIG(0x004eaf40, MenuEngine_ResetSlidingDoorPositions, "menu", "668b51088b");

// 0x004eb070: thiscall, RET 0, returns AL. Slides the doors open: while doorStep != 10
// the offsets accumulate the speeds; on step 10 the offsets are snapped to the open
// position, the bars are restored (0x00503cb0, ECX = &bars[i], args workSurface and 0,
// RET 8, in the order bars[3], bars[2], bars[1], bars[0]) and step becomes 0. The panel
// rects are then repositioned in both cases (the inlined block at 0x004eb136..).
// Snap detail confirmed at 0x004eb0ad: ONE FILD of sprites[2].WIDTH (+0x1cc) feeds both
// subtractions, so doorOffY also uses the width, not sprites[2].height.
uint8_t __attribute__((thiscall)) MenuEngine_StepSlidingDoorsOpen(MenuEngine *self)
{
    uint8_t done;
    if ((uint16_t)self->doorStep != 10) {                 // 0x004eb079 MOV AX / CMP AX,0xa
        self->doorOffX += self->doorSpeedX;               // 0x004eb089 FADD [+0x20], FSTP
        self->doorOffY += self->doorSpeedY;               // 0x004eb08e FADD [+0x24], FSTP
        self->doorStep = (int16_t)(self->doorStep + 1);   // INC EAX / MOV word [+0xc],AX
        done = 0;                                         // 0x004eb094
    } else {
        int hh = (int)((int16_t)self->menuH >> 1);        // 0x004eb0a5 SAR CX,1 + MOVSX
        int hw = (int)((int16_t)self->menuW >> 1);        // 0x004eb0a9 SAR DX,1 + MOVSX
        self->doorOffY = (float)((double)hh - (double)self->sprites[2].width);
        self->doorOffX = (float)((double)hw - (double)self->sprites[2].width);
        for (int i = 3; i >= 0; i--)
            CAnimatedSprite_RestoreBackground(&self->bars[i], self->workSurface, 0);
        self->doorStep = 0;                               // 0x004eb119
        done = 1;                                         // 0x004eb11f
    }
    // x87_ftol, not a bare (int) cast: the site does FLD dword [+0x20] then CALL
    // 0x005283d0 (chop = FISTP qword, return LOW dword). A bare (int)float compiles
    // to CVTTSS2SI, which saturates |f| >= 2^31/NaN to 0x80000000; the original
    // returns the (garbage/0) low dword of the int64 chop (136i session 387, same
    // fix as 0x004ea8f0 in session 386).
    MenuEngine_PlaceDoorPanels(self, (int16_t)x87_ftol(self->doorOffX),   // 0x004eb127 __ftol
            (int16_t)x87_ftol(self->doorOffY));                           // 0x004eb131
    return done;                                          // 0x004eb237 MOV AL,[ESP+0x13]
}
RE_REPLACE_SIG(0x004eb070, MenuEngine_StepSlidingDoorsOpen, "menu", "83ec085355");

// 0x004eb250: thiscall, RET 0, returns AL. Closing: while doorStep != 10 the offsets
// subtract the speeds and the panels are repositioned; at step 10 the doors are reset
// (direct CALL 0x004eaf40, the rebuild above), the bars are restored the same way and the
// function returns 1 (0x004eb3ea); the sliding path returns 0 (0x004eb398 XOR AL,AL).
// Faithful x87 detail: the differences stay in the register (FST at 0x004eb270/0x004eb279,
// FSTP at 0x004eb27d). doorOffX is converted from the UNROUNDED register value (CALL
// 0x005283d0 at 0x004eb280), while doorOffY is converted from the float copy spilled to
// [ESP+0x10] and reloaded at 0x004eb285 - long double models that register here.
uint8_t __attribute__((thiscall)) MenuEngine_StepSlidingDoorsClose(MenuEngine *self)
{
    if ((uint16_t)self->doorStep == 10) {                 // 0x004eb259 JZ 0x004eb39e
        MenuEngine_ResetSlidingDoorPositions(self);       // 0x004eb3a0
        for (int i = 3; i >= 0; i--)
            CAnimatedSprite_RestoreBackground(&self->bars[i], self->workSurface, 0);
        self->doorStep = 0;                               // 0x004eb3e3
        return 1;
    }
    long double xd = (long double)self->doorOffX - (long double)self->doorSpeedX;
    self->doorStep = (int16_t)(self->doorStep + 1);       // 0x004eb269 INC EAX / MOV AX
    self->doorOffX = (float)xd;                           // FST [+0x20], register kept
    long double yd = (long double)self->doorOffY - (long double)self->doorSpeedY;
    float ydSpill = (float)yd;                            // FST [ESP+0x10]
    self->doorOffY = (float)yd;                           // FSTP [+0x24]
    // x87_ftol (0x005283d0 contract) at both chops, not bare (int) casts (136i
    // session 387; the first also needs TRUNCATE mode, which x87_ftol sets).
    MenuEngine_PlaceDoorPanels(self, (int16_t)x87_ftol(xd),    // __ftol of the real80 value
            (int16_t)x87_ftol(ydSpill));                       // __ftol of the spilled float
    return 0;
}
RE_REPLACE_SIG(0x004eb250, MenuEngine_StepSlidingDoorsClose, "menu", "51568bf157");

// 0x004eb3f0: thiscall, RET 0. Places the four inner bars between the door panels: the two
// vertical bars centre on doors[0]/doors[1] (src.top zeroed, src.bottom = dst height) and the
// two horizontal bars span doors[7]/doors[6] -> doors[2]/doors[3] (src.left zeroed).
// Every expression checked against 0x004eb3f0..0x004eb5b4 asm this session.
void __attribute__((thiscall)) MenuEngine_InitInnerDoorFrameRects(MenuEngine *self)
{
    CSpriteSurface *f0 = self->doors[0].currentFrame;   // 0x004eb3f6 MOV ESI,[ECX+0x38c]
    CSpriteSurface *b;

    b = self->bars[0].currentFrame;                     // 0x004eb400 [ECX+0x68c]
    b->rcDest.left = (f0->width >> 1) + f0->rcDest.left - (b->width >> 1);
    b->rcDest.right = b->width + b->rcDest.left;
    b->rcDest.top = self->doors[0].currentFrame->rcDest.bottom;
    b->rcDest.bottom = self->doors[5].currentFrame->rcDest.top;
    b->rcSrc.top = 0;
    b->rcSrc.bottom = b->rcDest.bottom - b->rcDest.top;

    CSpriteSurface *f1 = self->doors[1].currentFrame;   // 0x004eb456
    b = self->bars[1].currentFrame;                     // 0x004eb460
    b->rcDest.left = (f1->width >> 1) + f1->rcDest.left - (b->width >> 1);
    b->rcDest.right = b->rcDest.left + b->width;
    b->rcDest.top = self->doors[1].currentFrame->rcDest.bottom;
    b->rcDest.bottom = self->doors[4].currentFrame->rcDest.top;
    b->rcSrc.top = 0;
    b->rcSrc.bottom = b->rcDest.bottom - b->rcDest.top;

    b = self->bars[2].currentFrame;                     // 0x004eb4b6
    b->rcDest.left = self->doors[7].currentFrame->rcDest.right;
    b->rcDest.right = self->doors[2].currentFrame->rcDest.left;
    {
        CSpriteSurface *f7 = self->doors[7].currentFrame;
        b->rcDest.top = ((f7->height >> 1) - (b->height >> 1)) + f7->rcDest.top;
    }
    b->rcDest.bottom = b->rcDest.top + b->height;
    b->rcSrc.left = 0;
    b->rcSrc.right = b->rcDest.right - b->rcDest.left;

    b = self->bars[3].currentFrame;                     // 0x004eb531
    b->rcDest.left = self->doors[6].currentFrame->rcDest.right;
    b->rcDest.right = self->doors[3].currentFrame->rcDest.left;
    {
        CSpriteSurface *f6 = self->doors[6].currentFrame;
        b->rcDest.top = (f6->rcDest.top - (b->height >> 1)) + (f6->height >> 1);
    }
    b->rcDest.bottom = b->height + b->rcDest.top;
    b->rcSrc.left = 0;
    b->rcSrc.right = b->rcDest.right - b->rcDest.left;
}
RE_REPLACE_SIG(0x004eb3f0, MenuEngine_InitInnerDoorFrameRects, "menu", "8b918c0300");

// 0x004eb5c0: thiscall, RET 0. Re-centres the four bars on the (moved) doors and recomputes
// innerRect / textSrcRect from the four inner edges (checked against 0x004eb5c0..0x004eb6f4
// asm this session; the original reloads each currentFrame before the second edge write).
void __attribute__((thiscall)) MenuEngine_UpdateInnerDoorFrameRects(MenuEngine *self)
{
    CSpriteSurface *b, *f;

    b = self->bars[0].currentFrame;
    f = self->doors[0].currentFrame;
    b->rcDest.left = ((f->width >> 1) - (b->width >> 1)) + f->rcDest.left;
    b = self->bars[0].currentFrame;
    b->rcDest.right = b->width + b->rcDest.left;

    b = self->bars[1].currentFrame;
    f = self->doors[1].currentFrame;
    b->rcDest.left = ((f->width >> 1) - (b->width >> 1)) + f->rcDest.left;
    b = self->bars[1].currentFrame;
    b->rcDest.right = b->width + b->rcDest.left;

    f = self->doors[7].currentFrame;
    b = self->bars[2].currentFrame;
    b->rcDest.top = ((f->height >> 1) - (b->height >> 1)) + f->rcDest.top;
    b = self->bars[2].currentFrame;
    b->rcDest.bottom = b->rcDest.top + b->height;

    f = self->doors[6].currentFrame;
    b = self->bars[3].currentFrame;
    b->rcDest.top = ((f->height >> 1) + f->rcDest.top) - (b->height >> 1);
    b = self->bars[3].currentFrame;
    b->rcDest.bottom = b->height + b->rcDest.top;

    CSpriteSurface *b10 = self->bars[2].currentFrame;
    CSpriteSurface *b8 = self->bars[0].currentFrame;
    int top0 = self->frameRect.top;                 // 0x004eb677 [+0x5c]
    self->textSrcRect.top = top0 + b10->rcDest.bottom;
    int left0 = self->frameRect.left;               // 0x004eb684 [+0x58]
    self->textSrcRect.left = left0 + b8->rcDest.right;
    CSpriteSurface *b9 = self->bars[1].currentFrame;
    self->textSrcRect.right = left0 + b9->rcDest.left;
    CSpriteSurface *b11 = self->bars[3].currentFrame;
    self->textSrcRect.bottom = top0 + b11->rcDest.top;
    self->innerRect.top = b10->rcDest.bottom;
    self->innerRect.left = b8->rcDest.right;
    self->innerRect.right = b9->rcDest.left;
    self->innerRect.bottom = b11->rcDest.top;
}
RE_REPLACE_SIG(0x004eb5c0, MenuEngine_UpdateInnerDoorFrameRects, "menu", "8b818c0600");

// 0x004eb700: thiscall(self, dst), RET 4. Clears dst with a colour fill, draws every widget of
// the selected page (vtable slot 0), rebuilds the +0x120 box list (types 3..10, nodes 0x18 via
// operator new 0x00523420) and queues a 0xfffc "redraw" event into each popup (CRT_malloc 0x0c)
// before drawing the popups onto the text layer. Verified 0x004eb700..0x004eb997 this session.
// Quirks kept: no NULL check on either allocation result, boxTail->next written through the tail
// without linking prev, and the popup loop compares against the PREVIOUSLY drawn popup (with two
// or more popups the second pass runs off ->NULL).
void __attribute__((thiscall)) MenuEngine_RenderCurrentMenuPageWidgets(MenuEngine *self, void *dst)
{
    // Inline unlink-and-free of the +0x120 box list per 0x004eb715..0x004eb74d. EBP = 0
    // (0x004eb708 XOR); the CMP EAX,EBP / JZ at 0x004eb718/20 is DEAD (EAX is non-NULL
    // from the guards at 0x004eb711 and 0x004eb74b-4d), so PUSH EAX / CALL 0x00523220 at
    // 0x004eb73c-3d frees EVERY node - unlike the 0x004ea404..446 loop that
    // MenuEngine_FreeBoxList mirrors, which skips the last node (A920j fixed).
    while (self->boxHead != 0) {
        MenuBoxNode *n = self->boxHead;
        MenuBoxNode *next = n->next;                  // 0x004eb715 (+0x10)
        self->boxHead = next;                         // 0x004eb71a
        if (next != 0)
            next->prev = n->prev;                     // 0x004eb72c (+0x14)
        MenuBoxNode *prev = n->prev;                  // 0x004eb72f
        if (prev != 0)
            prev->next = next;                        // 0x004eb739
        Mem_Free(n);                                // 0x004eb73d, cdecl 0x00523220
    }

    self->fx.dwSize = 0x64;
    if (g_wPixelBpp_5bb3fc == 0x10)                     // 0x004eb763
        self->fx.dwFillColor = ConvertColor1555ToNative16Bit(0x3e0) & 0xffffu;
    else
        self->fx.dwFillColor = 0;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        SoftwareFillSurfaceRect(dst, g_pScreenRect_5b9e60, self->fx.dwFillColor, 0);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)dst, g_pScreenRect_5b9e60, 0, 0, 0x1000400, &self->fx);

    self->menuPage = ((CMenuPage *)g_MenuPageRoot);
    g_nMenuPageCounter_5b783c = 0;
    if ((int)(signed char)self->reopenFlag > 0) {       // MOVSX byte [+0x03]
        do {
            self->menuPage = self->menuPage->next;
            g_nMenuPageCounter_5b783c = g_nMenuPageCounter_5b783c + 1;
        } while (g_nMenuPageCounter_5b783c < (int)(signed char)self->reopenFlag);
    }

    for (CMenuWidget *w = self->menuPage->widgets; w != 0; w = w->next) {
        ((WidgetDrawFn)w->vtbl[0])(w, dst);
        uint8_t t = w->type;
        if (t == 3 || t == 4 || t == 5 || t == 6 || t == 7 || t == 8 || t == 9 || t == 10) {
            int left   = w->rectX - 2;
            int right  = w->renderedWidth + w->rectX + 2;
            int top    = w->rectY - 2;
            int bottom = w->renderedHeight + w->rectY + 2;
            if (self->boxHead == 0) {
                MenuBoxNode *n = (MenuBoxNode *)Mem_Alloc(0x18);   // 0x00523420
                if (n != 0) {
                    n->next = 0;
                    n->prev = 0;
                } else {
                    n = 0;
                }
                self->boxHead = n;
                n->rect.left = left;          // no NULL check in the original (0x004eb88c)
                n->rect.top = top;
                n->rect.right = right;
                n->rect.bottom = bottom;
                self->boxTail = self->boxHead;
            } else {
                MenuBoxNode *n = (MenuBoxNode *)Mem_Alloc(0x18);
                if (n != 0) {
                    n->next = 0;
                    n->prev = 0;
                } else {
                    n = 0;
                }
                self->boxTail->next = n;      // prev is never linked (as in the asm)
                MenuBoxNode *tl = self->boxTail->next;
                self->boxTail = tl;
                tl->rect.left = left;
                tl->rect.top = top;
                tl->rect.right = right;
                tl->rect.bottom = bottom;
            }
        }
    }

    // popup chain: queue a 0xfffc event and redraw each popup onto the text layer.
    // ECX at 0x004eb8fb starts at 0 and becomes the previously drawn popup (kept exactly).
    MenuPopupBase *cmp = 0;
    self->popupIter = self->activePopup;
    if (self->activePopup != 0) {
        do {
            if (self->popupIter->next != cmp) {
                do {
                    self->popupIter = self->popupIter->next;
                } while (self->popupIter->next != cmp);
            }
            MenuPopupBase *p = self->popupIter;
            MenuEvent *ev = (MenuEvent *)CRT_malloc(0xc);   // no NULL check in the original
            ev->type = (int16_t)0xfffc;
            ev->a = 0;
            ev->b = 1;
            ev->next = 0;
            MenuEvent *e = p->events;
            if (e == 0) {
                p->events = ev;
            } else {
                while (e->next != 0)
                    e = e->next;
                e->next = ev;
            }
            ((PopupDrawFn)self->popupIter->vtbl[3])(self->popupIter, self->textSurface);
            cmp = self->popupIter;
        } while (cmp != self->activePopup);
    }
}
RE_REPLACE_SIG(0x004eb700, MenuEngine_RenderCurrentMenuPageWidgets, "menu", "83ec105355");

// 0x004eb9a0: thiscall, RET 0. Fills workSurface over frameSrcRect with fillColor and draws a
// 2-pixel border on all four sides. Checked against 0x004eb9a0..0x004ebbfb asm this session.
// Soft path: each fill failure is fatal (strings below, msound.h Explore_FatalErrorExit =
// 0x004ad770); border colour = ConvertColor(0) on 16 bpp else 1. HW path: border colour =
// (bpp != 16) via SETNZ with NO ConvertColor call, and no Blt result is ever checked. Before
// fill #1 the original pre-fills its stack RECT r (slots E-0x10/-0xc/-0x8) at 0x004eb9b5..
// 0x004eb9e3 even though that fill passes &self->frameSrcRect (LEA EBX,[ESI+0x68] 0x004eb9c5);
// the stores are dead but kept so the object matches (M138b, this session's asm read).
void __attribute__((thiscall)) MenuEngine_ClearMenuBackgroundAndDrawBorder(MenuEngine *self)
{
    RECT r;
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        // M138b: pre-fill of r before fill #1, in the asm's store order. MOVSX of the two WORD
        // screen-size globals = sign-extend into the dword slots, exactly as int16_t -> LONG.
        r.top = g_nScreenHeight_5b7834;   // 004eb9ce MOV [E-0xc],ECX (MOVSX [0x005b7834] 004eb9b5)
        r.left = 0;                       // 004eb9db MOV [E-0x10],0
        r.right = g_nScreenWidth_5b75e0;  // 004eb9e3 MOV [E-0x8],EAX (MOVSX [0x005b75e0] 004eb9bc)
        r.bottom = 0;                     // slot E-0x4: the original stores NOTHING there (its
                                          // stack content carries); pinned because a local must
                                          // never be left uninitialised. Unobservable: r's first
                                          // use is fill #2, whose call site writes all four slots
                                          // before the CALL (bottom at 0x004eba2e).
        if (SoftwareFillSurfaceRect(self->workSurface, &self->frameSrcRect,
                (uint32_t)self->fillColor, 0) == 0)      // 0x004eb9ec
            Explore_FatalErrorExit(g_StrClearFull56c808);
        uint32_t c;
        if (g_wPixelBpp_5bb3fc == 0x10)                  // 0x004eb9fa
            c = ConvertColor1555ToNative16Bit(0) & 0xffffu;
        else
            c = 1;

        r.top = self->frameSrcRect.top;
        r.left = self->frameSrcRect.left;
        r.bottom = self->frameSrcRect.bottom;
        r.right = r.left + 2;                            // left edge
        if (SoftwareFillSurfaceRect(self->workSurface, &r, c, 0) == 0)
            Explore_FatalErrorExit(g_StrClearLeft56c7d8);

        r.right = self->frameSrcRect.right;
        r.left = r.right - 2;                            // right edge
        if (SoftwareFillSurfaceRect(self->workSurface, &r, c, 0) == 0)
            Explore_FatalErrorExit(g_StrClearRight56c7a8);

        r.top = self->frameSrcRect.top;
        r.left = self->frameSrcRect.left;
        r.right = self->frameSrcRect.right;
        r.bottom = r.top + 2;                            // top edge
        if (SoftwareFillSurfaceRect(self->workSurface, &r, c, 0) == 0)
            Explore_FatalErrorExit(g_StrClearTop56c77c);

        r.bottom = self->frameSrcRect.bottom;
        r.top = r.bottom - 2;                            // bottom edge
        if (SoftwareFillSurfaceRect(self->workSurface, &r, c, 0) == 0)
            Explore_FatalErrorExit(g_StrClearBottom56c74c);
        return;
    }

    self->fx.dwSize = 0x64;                              // 0x004ebb15
    self->fx.dwFillColor = self->fillColor;              // 0x004ebb1b [+0xf8]
    DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &self->frameSrcRect, 0, 0, 0x1000400, &self->fx);

    r.top = self->frameSrcRect.top;
    r.left = self->frameSrcRect.left;
    r.right = r.left + 2;
    r.bottom = self->frameSrcRect.bottom;
    self->fx.dwFillColor = (g_wPixelBpp_5bb3fc != 0x10) ? 1u : 0u;   // SETNZ 0x004ebb40
    DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &r, 0, 0, 0x1000400, &self->fx);

    r.right = self->frameSrcRect.right;
    r.left = r.right - 2;
    DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &r, 0, 0, 0x1000400, &self->fx);

    r.top = self->frameSrcRect.top;
    r.left = self->frameSrcRect.left;
    r.right = self->frameSrcRect.right;
    r.bottom = r.top + 2;
    DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &r, 0, 0, 0x1000400, &self->fx);

    r.bottom = self->frameSrcRect.bottom;
    r.top = r.bottom - 2;
    DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &r, 0, 0, 0x1000400, &self->fx);
}
RE_REPLACE_SIG(0x004eb9a0, MenuEngine_ClearMenuBackgroundAndDrawBorder, "menu", "a0e47f5b00");

// 0x004ebc81..0x004ebd3b (repeated verbatim at 0x004ebebe, 0x004ec08c and 0x004ec14b):
// re-render the current page into the text layer, colour-fill innerRect on the work surface
// (fill failure only calls the two bare-RET stubs 0x00403f60), then blit the text layer into
// it and clear frontBlitCount.
static void __attribute__((thiscall)) MenuEngine_RedrawInnerArea(MenuEngine *self)
{
    MenuEngine_RenderCurrentMenuPageWidgets(self, self->textSurface);   // 0x004ebc8d

    uint32_t colour = (uint32_t)self->fillColor;          // 0x004ebc9a MOV AX,[ESI+0xe]
    self->fx.dwFillColor = colour;                        // 0x004ebca4
    self->fx.dwSize = 0x64;                               // 0x004ebcad
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        if (SoftwareFillSurfaceRect(self->workSurface, &self->innerRect, colour, 0) == 0) {
            NullSub_00403f60(g_StrFillText56c71c);
            NullSub_00403f60((const char *)(uintptr_t)g_lastBlitResult_5b3a50);
        }
    } else {
        DDSurf_Blt((IDirectDrawSurface2 *)self->workSurface, &self->innerRect, 0, 0, 0x1000400, &self->fx);
    }
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(self->textSurface, &self->textSrcRect, self->workSurface, &self->innerRect, 1);
    else
        DDSurf_BltFast((IDirectDrawSurface2 *)self->workSurface, (DWORD)self->innerRect.left,
                (DWORD)self->innerRect.top, (IDirectDrawSurface2 *)self->textSurface,
                &self->textSrcRect, 0x11);
    self->frontBlitCount = 0;                             // 0x004ebd13 / 0x004ebd38
}

// 0x004ebc10: thiscall, RET 0. Per-frame menu input (verified 0x004ebc10..0x004ec20b this
// session): if a popup is on the stack, poll it (result WORD -> 0x005bc34c), draw it twice and
// either keep it (0xffff) or pop + scalar-delete it and redraw the inner area. Without a popup,
// hit-test the page widgets against the mouse, run the hover vtable call and cursor style, then
// handle the four mouse-button queries, the click (widget vtable slot 2, AL -> closeReason), the
// hover text via the font manager, and finally the Esc shortcut / keybind-capture / needRedraw
// blocks. The g_GameActive (0x005bb2b0) early-outs jump to the RET tail.
void __attribute__((thiscall)) MenuEngine_ProcessInputAndActivePopups(MenuEngine *self)
{
    uint8_t popupWasActive = 0;                          // byte [ESP+0x13] at 0x004ebc1f
    CMenuWidget *hit, *w, *hv;     // plain decls: the popup branch's "goto tail" must not cross
                                   // initializations (C++); assignments stay where the asm does them
    MenuPopupBase *p = self->activePopup;
    if (p != 0) {
        popupWasActive = 1;
        uint16_t r = ((PopupPollFn)p->vtbl[2])(p);       // RET 0
        g_PopupResult_5bc34c = r;                        // 0x004ebc35 66 A3
        p = self->activePopup;
        if (r == 0xffff) {
            ((PopupDrawFn)p->vtbl[3])(p, g_pBackBuffer_5fe230);
            p = self->activePopup;
            ((PopupDrawFn)p->vtbl[3])(p, self->textSurface);
        } else {
            ((PopupDrawFn)p->vtbl[3])(p, g_pBackBuffer_5fe230);
            p = self->activePopup;
            ((PopupDrawFn)p->vtbl[3])(p, self->textSurface);
            p = self->activePopup;
            self->activePopup = p->next;                 // read before any test, as in the asm (0x004ebc70)
            if (p != 0)
                ((PopupDtorFn)p->vtbl[0])(p, 1);         // scalar deleting dtor, RET 4
            self->closeReason = 0;                       // 0x004ebc87
            MenuEngine_RedrawInnerArea(self);
        }
        // the 0xffff branch and the closed branch both jump to the LAB_004ec02d tail:
        goto tail;
    }

    self->hover2 = self->hover1;                         // 0x004ebd63.. (shift chain)
    self->hover1 = self->hover0;
    self->hover0 = 0;

    hit = 0;
    w = self->menuPage->widgets;
    if (w != 0) {
        int my = g_CursorY_5b7878;                   // [0x005b7878] 0x004ebd8e
        int mx = g_CursorX_5b7874;                   // [0x005b7874] 0x004ebd94
        for (; w != 0; w = w->next) {
            int x = w->rectX;                            // [+0x28]
            if (mx < x)
                continue;
            int y = w->rectY;                            // [+0x2c]
            if (my < y)
                continue;
            if (mx > w->renderedWidth + x)               // [+0x30]
                continue;
            if (my <= w->renderedHeight + y) {           // [+0x34] JLE -> hit (0x004ec20c)
                hit = w;
                break;
            }
        }
    }
    self->hover = hit;                                   // 0x004ebdcb
    if (hit != 0 && hit->type > 2 && hit->type < 0x14 && hit->enabled != 0) {
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1); // 0x004ebdeb
        CMenuWidget *hv = self->hover;
        ((WidgetHoverFn)hv->vtbl[3])(hv);                // RET 0, 0x004ebdfa
    } else {
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 0); // 0x004ebe06
    }

    if (FM_IsLeftDown() != 0 || FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0 ||
        FM_GetRightPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0 || FM_IsRightDown() != 0) {
        CMenuWidget *h = self->hover;
        if (h != 0 && h->enabled != 0 && h->type > 2 && h->type < 0x14) {
            self->closeReason = (uint8_t)((WidgetClickFn)h->vtbl[2])(h,
                    (int8_t *)&self->reopenFlag);        // LEA EAX,[ESI+3] 0x004ebe79, AL -> [+0x4]
            if (g_GameActive_5bb2b0 == 0)
                return;                                  // 0x004ebe8a JZ 0x004ec206
            if (FM_GetLeftPress(g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0)
                SoundPlayChannel(g_SoundMgr_5b78c8, (g_GameMode_5ba2dc == 5) ? 0 : 0x9c); // 0x004ebe98..
            uint8_t res = self->closeReason;
            if (res == 0xfe) {
                MenuEngine_RedrawInnerArea(self);
            } else if (res != 0xff) {
                self->state = 6;                         // 0x004ebf82
                self->playOpenSound = 1;                 // 0x004ebf86
            }
        }
    }

    if (g_GameActive_5bb2b0 == 0)
        return;                                          // 0x004ebf90 JZ 0x004ec206
    hv = self->hover1;                                   // hover-text chain 0x004ebf96..
    if (hv != 0 && hv != self->hover0) {
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, hv->fontId);   // 0x004ff140 RET 4
        hv = self->hover1;
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, hv->text, g_pBackBuffer_5fe230,
                hv->rectX, hv->rectY, 0, 0);             // 0x004ffc10 RET 0x18
    }
    if (g_nDrawPage_5b7bd4 == 2) {                       // CMP byte [0x5b7bd4],2 0x004ebfdd
        hv = self->hover2;
        if (hv != 0 && hv != self->hover0) {
            CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, hv->fontId);
            hv = self->hover2;
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, hv->text, g_pBackBuffer_5fe230,
                    hv->rectX, hv->rectY, 0, 0);
        }
    }

tail:
    // LAB_004ec02d (reached from every popup branch and by falling through):
    if (g_GameActive_5bb2b0 == 0)
        return;                                          // 0x004ec033
    uint8_t keyHit;                                      // 0x004ec039..0x004ec05a
    if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0)
        keyHit = 1;
    else
        keyHit = 0;
    if (keyHit != 0 && OptionsMenu_IsCapturingKeybind() == 0 && popupWasActive == 0) {
        self->state = 7;                                 // 0x004ec06d
        self->closeReason = 4;                           // 0x004ec071
        if (g_pMenuBg_5bc4ac != 0)
            CMainMenuBackground_SnapCloudToBottom(g_pMenuBg_5bc4ac); // 0x00508fd0
    }
    if (OptionsMenu_UpdateKeybindCapture() != 0)         // 0x004e8eb0
        MenuEngine_RedrawInnerArea(self);
    if (self->unk_002 != 0) {                            // needRedraw, 0x004ec142
        self->unk_002 = 0;
        MenuEngine_RedrawInnerArea(self);
    }
}
RE_REPLACE_SIG(0x004ebc10, MenuEngine_ProcessInputAndActivePopups, "menu", "515355568b");

// 0x004ec220: thiscall(ECX unused, sound, unused), RET 8. Menu UI cue: raw id in screen mode 5,
// else 0 -> 0x9c, 1 -> 0x9d, 2 -> 0xa0 (verified 0x004ec220..0x004ec27x asm this session).
void __attribute__((thiscall)) MenuEngine_PlayMenuSoundEffect(MenuEngine *self, int sound, int unused)
{
    (void)self;      // ECX is never read
    (void)unused;    // second stack dword is popped (RET 8) but never read
    if (g_GameMode_5ba2dc == 5) {                        // 0x004ec225 CMP AL,5
        SoundPlayChannel(g_SoundMgr_5b78c8, sound);              // RET 4, ECX = [0x005b78c8]
        return;
    }
    switch (sound) {
    case 0:
        SoundPlayChannel(g_SoundMgr_5b78c8, 0x9c);
        break;
    case 1:
        SoundPlayChannel(g_SoundMgr_5b78c8, 0x9d);
        break;
    case 2:
        SoundPlayChannel(g_SoundMgr_5b78c8, 0xa0);
        break;
    default:
        break;
    }
}
RE_REPLACE_SIG(0x004ec220, MenuEngine_PlayMenuSoundEffect, "menu", "a0dca25b00");

// 0x004ec280: thiscall, RET 0. Full frame redraw into workSurface (verified 0x004ec280..
// 0x004ec46a this session): clear+border, outer borders/corners, restore-blit the eight doors
// (page 0) around the widgets, centre ornaments, then copy the text layer into innerRect; the
// doors are restored a SECOND time (0x004ec385..), ornaments again, frontBlitCount clears, and
// when g_nDrawPage != 0 the frame is copied to the front buffer (result -> 0x005b3a50).
void __attribute__((thiscall)) MenuEngine_ForceRedrawCurrentMenuPage(MenuEngine *self)
{
    MenuEngine_ClearMenuBackgroundAndDrawBorder(self);   // 0x004ec284
    MenuEngine_DrawOuterFrameBorders(self, self->workSurface);
    MenuEngine_DrawOuterCornerOrnaments(self, self->workSurface);
    void *s = self->workSurface;
    for (int i = 0; i < 8; ++i)                          // 0x004ec2d6.. LEA +0x388..+0x628
        CAnimatedSprite_RestoreSaveNewAndBlit(&self->doors[i], s, 0);
    MenuEngine_DrawCenterEdgeOrnaments(self, self->workSurface); // 0x004ec32a
    MenuEngine_RenderCurrentMenuPageWidgets(self, self->textSurface); // 0x004ec338 dst=[ESI+0x12c]
    s = self->workSurface;                               // 0x004ec343 (NOT the front buffer)
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(self->textSurface, &self->textSrcRect, s, &self->innerRect, 1);
    else
        DDSurf_BltFast((IDirectDrawSurface2 *)s, (DWORD)self->innerRect.left,
                (DWORD)self->innerRect.top, (IDirectDrawSurface2 *)self->textSurface,
                &self->textSrcRect, 0x11);
    s = self->workSurface;
    for (int i = 0; i < 8; ++i)                          // 0x004ec385.. second door pass
        CAnimatedSprite_RestoreSaveNewAndBlit(&self->doors[i], s, 0);
    MenuEngine_DrawCenterEdgeOrnaments(self, self->workSurface); // 0x004ec3fc
    self->frontBlitCount = 0;                            // 0x004ec401
    if (g_nDrawPage_5b7bd4 != 0) {                       // 0x004ec408 MOV AL,[0x5b7bd4]
        self->frontBlitCount = 1;
        if (g_bSoftwareBlit_5b7fe4 != 0) {
            Surface_SoftwareBlit(self->workSurface, &self->frameSrcRect,
                    g_pBackBuffer_5fe230, &self->frameRect, 0);   // flags 0 (0x004ec437)
            return;
        }
        g_lastBlitResult_5b3a50 = (int32_t)DDSurf_BltFast(
                (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, (DWORD)self->frameRect.left,
                (DWORD)self->frameRect.top, (IDirectDrawSurface2 *)self->workSurface,
                &self->frameSrcRect, 0x10);              // DDBLTFAST_WAIT, result stored 0x004ec461
    }
}
RE_REPLACE_SIG(0x004ec280, MenuEngine_ForceRedrawCurrentMenuPage, "menu", "535556578b");

// 0x004ec470: thiscall, RET 0, EAX = new popup. operator new 0x00523420(0x54), vtbl
// kVtbl_DropdownPopup, fields zeroed, pushed onto the popup stack (+0x808). Verified this
// session. Original bug kept: the alloc-fail path stores through NULL+0x34 (address 0x34 -> AV).
// 136i audit s421: self-tested in st_menu.cpp - the single non-fault arm IS drivable:
// the fresh heap block's stored fields are hashed (exactly the stores of 0x004ec483-
// 0x004ec4ad, padding never read) and the heap pointer landing in the compared
// [self+0x808] is restored by the test body, so the Q52 wobble of the s388 note is
// gone (SmartHeap control block 0x0056f920 ignored). The alloc-fail arm faults on
// purpose (MOV [EAX+0x34] with EAX=0 at 0x004ec4c9 -> Strat_Fault) and is not driven.
// In-game A/B: open a dropdown list in the options menu (popup push, vtable
// 0x0053d7c0, +0x34 next into the old [self+0x808]).
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateDropdownListPopup(MenuEngine *self)
{
    MenuEngineDropdownPopup *o = (MenuEngineDropdownPopup *)Mem_Alloc(0x54);  // 0x004ec473 PUSH 0x54
    if (o != 0) {
        o->base.vtbl = kVtbl_DropdownPopup;              // 0x004ec483 MOV [EAX],0x53d7c0
        o->base.events = 0;                              // [+0x28]
        o->base.surf = 0;                                // [+0x2c]
        o->base.unk_30 = 0;                              // [+0x30]
        o->base.next = 0;                                // [+0x34]
        o->base.unk_04 = 0;                              // 0x004ec495 word [+0x04]
        o->unk_38 = 0;
        o->unk_3c = 0;
        o->unk_40 = 0;
        o->unk_41 = 0;
        o->unk_46 = 0;
        o->unk_4a = 0;
        o->unk_50 = 0;
        o->base.next = self->activePopup;                // 0x004ec4b0/0x004ec4b6
        self->activePopup = &o->base;                    // 0x004ec4b9
        return &o->base;
    }
    // NULL->next = activePopup: XOR EAX,EAX 0x004ec4c7 then MOV [EAX+0x34],ECX faults.
    Strat_Fault(0x004ec4c9);
}
RE_REPLACE_SIG(0x004ec470, MenuEngine_CreateDropdownListPopup, "menu", "568bf16a54");

// 0x004ec4e0: same pattern, 0x5c bytes, vtbl kVtbl_SliderPopup (0x0053d7d8). Verified this session.
// 136i audit s421: self-tested in st_menu.cpp (same hash-and-restore recipe as
// 0x004ec470). The NULL arm faults on purpose (MOV [EAX+0x34] with EAX=0 at
// 0x004ec535 -> Strat_Fault). Init fields (re-verified against 0x004ec4f3-0x004ec525):
// +0x00 vtbl 0x0053d7d8, +0x28/+0x2c/+0x30 dword, +0x04 word, +0x38/+0x3c/+0x40
// dword, +0x46 word, +0x44/+0x45 byte, +0x34 = old [self+0x808] (0x004ec51c/22),
// [self+0x808] = new (0x004ec525).
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateSliderPopup(MenuEngine *self)
{
    MenuSliderPopup *o = (MenuSliderPopup *)Mem_Alloc(0x5c);
    if (o != 0) {
        o->base.vtbl = kVtbl_SliderPopup;                // 0x004ec4f3
        o->base.events = 0;
        o->base.surf = 0;
        o->base.unk_30 = 0;
        o->base.unk_04 = 0;
        o->unk_38 = 0;
        o->unk_3c = 0;
        o->unk_40 = 0;
        o->unk_46 = 0;
        o->unk_44 = 0;
        o->unk_45 = 0;
        o->base.next = 0;
        o->base.next = self->activePopup;
        self->activePopup = &o->base;
        return &o->base;
    }
    // NULL->next: XOR EAX,EAX 0x004ec533 then MOV [EAX+0x34],ECX faults.
    Strat_Fault(0x004ec535);
}
RE_REPLACE_SIG(0x004ec4e0, MenuEngine_CreateSliderPopup, "menu", "568bf16a5c");

// 0x004ec540: same pattern, 0x6c bytes, vtbl kVtbl_ConfirmPopup (0x0053d7f0); +0x38 is NOT
// initialised (checked against 0x004ec540..0x004ec598 this session).
// 136i audit s421: self-tested in st_menu.cpp (same recipe; +0x38 is NOT written
// between 0x004ec553 and 0x004ec572 - uninitialised-heap quirk kept, never hashed).
// The NULL arm faults on purpose (MOV [EAX+0x34], EAX=0 at 0x004ec58e -> Strat_Fault).
MenuPopupBase *__attribute__((thiscall)) MenuEngine_CreateConfirmPopup(MenuEngine *self)
{
    MenuEngineConfirmPopup *o = (MenuEngineConfirmPopup *)Mem_Alloc(0x6c);
    if (o != 0) {
        o->base.vtbl = kVtbl_ConfirmPopup;               // 0x004ec553
        o->base.events = 0;
        o->base.surf = 0;
        o->base.unk_30 = 0;
        o->base.unk_04 = 0;
        o->unk_3c = 0;
        o->unk_40 = 0;
        o->unk_44 = 0;
        o->unk_45 = 0;
        o->base.next = 0;
        o->base.next = self->activePopup;
        self->activePopup = &o->base;
        return &o->base;
    }
    // NULL->next: XOR EAX,EAX 0x004ec58c then MOV [EAX+0x34],ECX faults.
    Strat_Fault(0x004ec58e);
}
RE_REPLACE_SIG(0x004ec540, MenuEngine_CreateConfirmPopup, "menu", "568bf16a6c");

// 0x004ec5a0: thiscall(self, flags), RET 4, returns this. Scalar deleting destructor of the
// popup base: installs kVtbl_PopupBase, unlinks + frees the +0x28 event list, releases +0x2c
// (vtable slot 2), zeroes +0x30/+0x34 and frees the object when flags & 1. Quirk kept: a node is
// only Mem_Free'd when it is self-linked or some node points back to it (0x004ec5c4 JZ skips
// the free on a NULL-terminated list, so those nodes are unlinked but leaked). Verified this
// session 0x004ec5a0..0x004ec621.
MenuPopupBase *__attribute__((thiscall)) MenuPopupBase_ScalarDeletingDestructor(MenuPopupBase *self, uint32_t flags)
{
    MenuEvent *cur = self->events;
    self->vtbl = kVtbl_PopupBase;                        // 0x004ec5a6 MOV [ESI],0x53d808
    while (cur != 0) {
        MenuEvent *nx = cur->next;                       // [+0x08]
        self->events = nx;
        if (nx == cur) {
            self->events = cur->next;
            Mem_Free(cur);                             // 0x00523220
        } else {
            // the original frees cur only if some node points back to it (circular list);
            // with a NULL-terminated list cur is leaked (0x004ec5c4 / 0x004ec5d3)
            MenuEvent *e = nx;
            while (e != 0) {
                MenuEvent *en = e->next;
                if (en == cur) {
                    e->next = cur->next;                 // 0x004ec5d5/0x004ec5d8 splice
                    Mem_Free(cur);
                    break;
                }
                e = en;
            }
        }
        cur = self->events;
    }
    if (self->surf != 0) {
        COM_Release(self->surf);                         // vtable slot 2, 0x004ec5f5 CALL [+0x8]
        self->surf = 0;
    }
    self->unk_30 = 0;                                    // 0x004ec603
    self->next = 0;                                      // 0x004ec60c
    if ((uint8_t)flags & 1)                              // MOV AL,[ESP+8]; TEST AL,1
        Mem_Free(self);
    return self;                                         // 0x004ec61e MOV EAX,ESI; RET 4
}
RE_REPLACE_SIG(0x004ec5a0, MenuPopupBase_ScalarDeletingDestructor, "menu", "568bf18b4e");

// 0x004ec630: thiscall, RET 0. Draws the popup's own frame onto popup->surf: the skin corner
// sprite mirrored into the four corners (dwDDFX 0/2/6/4), the side-edge sprite twice and the
// top-edge sprite for top/bottom. "Skin" = ((MenuEngine *)g_pMenuEngine_5bda78)->sprites[5]/[6]/[7]
// (+0x25c/+0x298/+0x2d4 = 0x130 + 5..7*0x3c, arithmetic confirmed against this session's asm;
// no separate skin object exists). HW flags 0x1000000 (no DDFX for blocks 1/5/7) else
// 0x1000800 with the local DDBLTFX (only dwSize=0x64 and dwDDFX written, like the original);
// soft path passes the mirror flag to Surface_SoftwareBlit. Soft flags in order 0,2,6,4,0,2,0,4.
void __attribute__((thiscall)) MenuPopupBase_DrawPopupFrameBorders(MenuPopupBase *self)
{
    RECT dst, src;
    MenuBltFx fx;                                        // only dwSize/dwDDFX are written
    MenuEngine *sk = ((MenuEngine *)g_pMenuEngine_5bda78);               // 0x004ec636 (reloaded per block, as in asm)

    fx.dwSize = 0x64;
    dst.top = 0;
    dst.left = 0;
    dst.right = sk->sprites[5].width;                    // [+0x280]
    dst.bottom = sk->sprites[5].height;                  // [+0x284]

    // 1: top-left corner, no mirror
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[5].surface, &sk->sprites[5].rcSrc, self->surf, &dst, 0);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[5].surface, &sk->sprites[5].rcSrc, 0x1000000, 0);

    // 2: top-right corner, mirror L/R
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.right = self->w;                                 // [+0x10]
    dst.left = self->w - sk->sprites[5].width;
    fx.dwDDFX = 2;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[5].surface, &sk->sprites[5].rcSrc, self->surf, &dst, 2);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[5].surface, &sk->sprites[5].rcSrc, 0x1000800, &fx);

    // 3: bottom-right corner, mirror L/R + U/D
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.bottom = self->h;                                // [+0x14]
    dst.top = self->h - sk->sprites[5].height;
    fx.dwDDFX = 6;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[5].surface, &sk->sprites[5].rcSrc, self->surf, &dst, 6);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[5].surface, &sk->sprites[5].rcSrc, 0x1000800, &fx);

    // 4: bottom-left corner, mirror U/D
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.left = 0;
    dst.right = sk->sprites[5].width;
    fx.dwDDFX = 4;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[5].surface, &sk->sprites[5].rcSrc, self->surf, &dst, 4);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[5].surface, &sk->sprites[5].rcSrc, 0x1000800, &fx);

    // 5: left edge (sprites[6]); the src RECT built here is reused by blocks 6..8
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.left = 0;
    dst.top = sk->sprites[5].height;
    dst.right = sk->sprites[6].width;                    // [+0x2bc]
    src.top = 0;
    dst.bottom = self->h - sk->sprites[5].height;
    src.left = 0;
    src.right = sk->sprites[6].width;
    src.bottom = self->h - (sk->sprites[5].height << 1);
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[6].surface, &src, self->surf, &dst, 0);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[6].surface, &src, 0x1000000, 0);

    // 6: right edge, mirror L/R
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.right = self->w;
    dst.left = self->w - sk->sprites[6].width;
    fx.dwDDFX = 2;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[6].surface, &src, self->surf, &dst, 2);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[6].surface, &src, 0x1000800, &fx);

    // 7: top edge (sprites[7])
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.top = 0;
    dst.left = sk->sprites[5].width;
    dst.right = self->w - sk->sprites[5].width;
    dst.bottom = sk->sprites[7].height;                  // [+0x2fc]
    src.top = 0;
    src.left = 0;
    src.right = self->w - (sk->sprites[5].width << 1);
    src.bottom = sk->sprites[7].height;
    if (g_bSoftwareBlit_5b7fe4 != 0)
        Surface_SoftwareBlit(sk->sprites[7].surface, &src, self->surf, &dst, 0);
    else
        DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
                (IDirectDrawSurface2 *)sk->sprites[7].surface, &src, 0x1000000, 0);

    // 8: bottom edge, mirror U/D
    sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    dst.bottom = self->h;
    dst.top = self->h - sk->sprites[7].height;
    fx.dwDDFX = 4;
    if (g_bSoftwareBlit_5b7fe4 != 0) {
        Surface_SoftwareBlit(sk->sprites[7].surface, &src, self->surf, &dst, 4);
        return;
    }
    DDSurf_Blt((IDirectDrawSurface2 *)self->surf, &dst,
            (IDirectDrawSurface2 *)sk->sprites[7].surface, &src, 0x1000800, &fx);
}
RE_REPLACE_SIG(0x004ec630, MenuPopupBase_DrawPopupFrameBorders, "menu", "81ec840000");

// 0x004eca10: thiscall(this, flags), RET 4, returns this (asm this session: PUSH ESI/MOV ESI,ECX;
// CALL 0x004eca30; TEST byte [ESP+8],0x1 -> JZ; PUSH ESI/CALL 0x00523220 (Mem_Free)/ADD ESP,4;
// MOV EAX,ESI/POP ESI/RET 4). CMenuDropdownPopup scalar deleting dtor. Reached only through
// vtbl[0] of kVtbl_DropdownPopup: the dword at 0x0053d7c0+0x00 is 0x004eca10 (PE bytes read in
// session 58); fnctx callers = 0. MenuEngine_ProcessInputAndActivePopups pops the stack top and
// calls vtbl[0](1), which lands here for a dropdown.
MenuEngineDropdownPopup *__attribute__((thiscall)) MenuDropdownPopup_ScalarDeletingDestructor(MenuEngineDropdownPopup *self, uint32_t flags)
{
    CMenuDropdownPopup_Dtor(self);            // 0x004eca13 CALL 0x004eca30
    if ((uint8_t)flags & 1)                   // 0x004eca18 TEST byte ptr [ESP+0x8],0x1
        Mem_Free(self);                     // 0x004eca20 CALL 0x00523220
    return self;                              // 0x004eca28 MOV EAX,ESI
}
RE_REPLACE_SIG(0x004eca10, MenuDropdownPopup_ScalarDeletingDestructor, "menu", "568bf1e818");

// ============================================================================
// I24 part 1 (M039_reply.txt, 12 of 18; session 67).
// Fort-selector list scan + file-list-box render/select + menu-page callback binders.
// Conventions/sig bytes re-verified against decomp/strat_all.asm this session.
// Reply name translations: CMenuFileListBoxWidget -> MenuWidgetFileListBox,
// CFortListEntry -> FortListEntry, g_MenuEngineInstance -> ((MenuEngine *)g_pMenuEngine_5bda78),
// g_FontManagerInstance -> g_pFontManager_5b7e50, g_ResolutionModeByte ->
// g_GameMode_5ba2dc, g_SelectedFileEntry -> g_unk_5bc200, g_SelectedFileNameBuf ->
// g_MenuStringBuffer, g_ColorDepth16 -> g_wPixelBpp_5bb3fc; the reply's
// MenuPage_BindCallbackByControlIDRecursive/...ByLabelRecursive names fold into this
// TU's existing names MenuPage_BindCallbackByControlId/...ByLabel (one name per VA).
// Strings used below (Ghidra read_memory / asm literals, session 67):

// 0x5283d0 = MSVC __ftol (FSTCW; OR AH,0x0c -> round toward ZERO; FISTP qword;
// FLDCW; asm 0x005283d0..0x005283f6 this session) - component.h:576 Comp_Ftol models
// it exactly. The Y scale adds +0.5 via FSUB [0x53d838] before it (round-to-nearest
// for positive inputs), the X scale does not.
// Screen text scaling, the FILD/FMUL/FMULP/(FSUB)/CALL 0x5283d0 sequences at
// 0x4f37ce-0x4f387a (same shape as menu_widgets.cpp mwScaleX/Y at 0x4f0360):
// gate g_GameMode_5ba2dc == 8; size from g_CurrentMode_5fe354 when g_unk_5fe364 != 0, else
// 0x005749a8 (w) / 0x005749ac (h); < base -> float scale, == base -> unchanged,
// > base -> v + ((size - base) >> 1) (0x4f381a-0x4f3824 / 0x4f3870-0x4f387a).
static inline int32_t Fbl_ScaleTextX(int32_t v) {
    if (g_GameMode_5ba2dc != 8) return v;
    int32_t w = g_unk_5fe364 ? (int32_t)g_CurrentMode_5fe354.width
                             : g_ViewportWidth_5749a8;
    if (w < 640)
        return Comp_Ftol((long double)v * ((long double)w * (long double)FLT_INV640_53d830));
    if (w > 640) return v + ((w - 640) >> 1);
    return v;
}
static inline int32_t Fbl_ScaleTextY(int32_t v) {
    if (g_GameMode_5ba2dc != 8) return v;
    int32_t h = g_unk_5fe364 ? (int32_t)g_CurrentMode_5fe354.height
                             : g_ViewportHeight;
    if (h < 480)
        return Comp_Ftol((long double)v * ((long double)h * (long double)FLT_INV480_53d834)
                         - (long double)FLT_MHALF_53d838);
    if (h > 480) return v + ((h - 480) >> 1);
    return v;
}
// Font line advance: MOVSX byte at [[font mgr]+0x08]+0x21d (0x4f3785/0x4f39a8).
static inline int32_t Fbl_LineHeight(void) {
    CFontManager *fm = (CFontManager *)g_pFontManager_5b7e50;
    return (int32_t)(int8_t)((const uint8_t *)fm->currentFont)[0x21d];
}

// 0x004f2540: thiscall(MenuWidgetFortSel *), RET 0 (sig 81ec3c0100 = SUB ESP,0x13c).
// Rescans "forts\*." + filterExt (+0x6c) (0x4f2570-0x4f25a?): the old FortListEntry
// chain is freed first (next read before Mem_Free), then every entry whose
// classId != -1 (0x4f260b) is inserted into a list sorted by classId ASCENDING and,
// for equal classId, sortKey DESCENDING (signed JLE at 0x4f2749, seen pre-compaction);
// _findclose runs at the very END (CALL 0x00529e40 at 0x004f2b27, M144-55) even when
// _findfirst failed. Finally six
// special rows (classId 0..5, "MYSTERY SHIP", "Random Ionus/Atmus/Cumulus/Nimbus/
// Hurricane", names 0x56c9a4/0x56c994/0x56c984/0x56c974/0x56c964/0x56c950 - saved
// Ghidra dump b24s827wu.txt grepped this session) are appended into a chain and
// spliced BEFORE the file entries, and fortCount (+0x64) gets += 6
// (ADD [EBP+0x64],EDX). Entries are built by the I23 function
// CFortListEntry_CreateFromFortFile (CALL at 0x4f2606). The special rows leave
// sortKey (+0x304) uninitialised - original quirk, kept. Deviations (commented):
// NULL guards where the original would crash on a broken chain.
// RE_SELFTEST_SKIP(0x004f2540): (136i s421, form fixed s423) the scan loop enters the in-image MSVC6
// _findfirst 0x00529bf0 (0x004f25d2), which the no-CRT-startup self-test child cannot
// run: a fully armed test (old-list free walk on REAL heap nodes, never-matching ext
// "forts\*.qqz" so the file arms stay cold, six-special walk hashed into st.ret, heap
// links cleared before compare) made the self-test child die inside it - "the process
// died before the end (exit code -1); the test running then: 004f2540". Body
// re-checked against this session's pack asm (free walk 0x004f254e-6e, list/count
// clear 0x004f2554/7a, unconditional _findclose 0x00529e40 incl. handle -1, six
// specials 0x004f27cb-0x004f2af3 with classId 0..5 and names from 0x56c950..56c9a4,
// splice + fortCount += 6 at 0x004f2af3-0x004f2b24). In-game A/B: the fort selector
// must list Mystery Ship + 5 Random rows BEFORE the sorted file forts; sortKey is the
// secondary DESCENDING key for equal classId (signed JLE 0x004f2749).
void __attribute__((thiscall)) FortSelector_ScanFortsDirectoryAndBuildList(MenuWidgetFortSel *self)
{
    self->fortCount = 0;
    FortListEntry *walk = self->fortList;
    while (walk != NULL) {                       // old-list free walk
        FortListEntry *nx = walk->next;
        Mem_Free(walk);                        // 0x00523220
        walk = nx;
    }
    self->fortList = NULL;                       // MOV [EBP+0x174],EBX 0x004f257a

    char spec[384];                              // the original's stack scan buffer
    strcpy(spec, kStrFortsGlobPrefix_56c9b4);          // "forts\\*." 0x004f2570 MOV EDI,0x56c9b4
    strcat(spec, self->filterExt);               // +0x6c

    FortFindData fd;
    int32_t h = CRT_FindFirst(spec, &fd);
    if (h != -1) {
        do {
            FortListEntry *e = CFortListEntry_CreateFromFortFile(fd);  // CALL 0x4f2606
            if (e->classId == -1) continue;      // 0x4f260b skip (node leaked, as in
                                                 // the original; +0x304 sortKey)
            self->fortCount++;
            FortListEntry *head = self->fortList;
            if (head == NULL) {
                self->fortList = e;
            } else if (e->classId < head->classId) {
                e->next = head; e->prev = NULL; head->prev = e;
                self->fortList = e;
            } else {
                FortListEntry *n = head;
                for (;;) {
                    if (n->classId > e->classId) {     // insert before n (n != head here)
                        e->prev = n->prev; e->next = n;
                        n->prev->next = e; n->prev = e;
                        break;
                    }
                    if (n->classId == e->classId && e->sortKey > n->sortKey) {
                        for (;;) {                     // same classId: sortKey descending
                            if (n->classId == e->classId && e->sortKey > n->sortKey) {
                                e->prev = n->prev; e->next = n;
                                if (n == head) self->fortList = e;
                                else n->prev->next = e;
                                n->prev = e;
                                break;
                            }
                            if (n->next == NULL) { n->next = e; e->prev = n; break; }
                            n = n->next;
                        }
                        break;
                    }
                    if (n->next == NULL) { n->next = e; e->prev = n; break; }
                    n = n->next;
                }
            }
        } while (CRT_FindNext(h, &fd) != -1);
    }
    // (no FindClose here: 1998 closes at 0x004f2b27, after the six specials below)

    static const char *const kSpecialNames[6] = {
        kStrMysteryShip_56c9a4,               // "MYSTERY SHIP"    classId 0 (0x4f280b)
        kStrRandomIonus_56c994,               // "Random Ionus"    classId 1 (0x4f2886)
        kStrRandomAtmus_56c984,               // "Random Atmus"    classId 2 (0x4f290f)
        kStrRandomCumulus_56c974,               // "Random Cumulus"  classId 3 (0x4f2998)
        kStrRandomNimbus_56c964,               // "Random Nimbus"   classId 4 (0x4f2a21)
        kStrRandomHurricane_56c950,               // "Random Hurricane" classId 5 (0x4f2aaa)
    };
    FortListEntry *spHead = NULL, *spTail = NULL;
    for (int i = 0; i < 6; i++) {
        FortListEntry *sp = (FortListEntry *)Mem_Alloc(0x314);  // PUSH 0x314; CALL 0x523420
        // no allocation NULL guard: the original links unconditionally (MOV [EDX+0x308],EBX)
        sp->prev = NULL; sp->next = NULL; sp->unk_310 = 0;   // 0x4f28?? zero trio
        sp->path[0] = '\0';                                  // +0x04
        strcpy(sp->fileName, kSpecialNames[i]);              // +0x104 SCASB/MOVSD idiom
        sp->className[0] = '\0';                             // +0x204
        sp->classId = i;
        // +0x304 sortKey deliberately uninitialised (original quirk)
        if (spHead == NULL) { spHead = sp; spTail = sp; }
        else { spTail->next = sp; sp->prev = spTail; spTail = sp; }
    }
    spTail->next = self->fortList;                          // splice before file entries
    if (self->fortList != NULL) self->fortList->prev = spTail;
    self->fortList = spHead;
    self->fortCount += 6;                                   // ADD [EBP+0x64],EDX 0x004f2b1d-24
    CRT_FindClose(h);                            // 0x004f2b27 CALL 0x00529e40: unconditional,
                                                 // even with h == -1, and LAST (M144-55: was
                                                 // moved before the specials; 1998 runs it
                                                 // after splice + count, right before RET)
}
RE_REPLACE_SIG(0x004f2540, FortSelector_ScanFortsDirectoryAndBuildList, "menu", "81ec3c0100");

// 0x004f2b40: fastcall(ECX = const RECT *pRect, EDX = dst surface), RET 0
// (sig 81ec840000). Draws the list-box frame: four corners from sprites[5] (TL
// plain, TR DDBLTFX dwDDFX=2, BR dwDDFX=6, BL dwDDFX=4 - 0x4f2bce/0x4f2bff/0x4f2c43)
// and four edges: vertical strips from sprites[6] (left plain, right dwDDFX=2),
// horizontal strips from sprites[7] (top plain, bottom dwDDFX=4). Every blit passes
// sprites[5].rcSrc as the corner srcRect (LEA [EAX+0x270]); the edge blits use stack
// rects: vertical src {0,0,sprites[6].width, pRect->bottom - 2*sprites[5].height}
// (0x4f2cb8-0x4f2cca - the bottom rect top is pRect->top+height, so the src height
// omits the rect's own top: original quirk kept) and horizontal src
// {0,0, pRect->right - 2*sprites[5].width, sprites[7].height} (0x4f2d5a-0x4f2d70).
// flags: plain = 0x1000000 (fx NULL), fx blits = 0x1000800 DDBLT_WAIT|DDBLT_DDFX
// (fx: dwSize 0x64, dwDDFX written; dwFillColor and the rest are stack garbage in
// the original - zero-init is the visible deviation, kept as noted). A920l: the two
// edge blits said 0x1008800, which adds DDBLT_KEYSRC - fixed to 0x1000800.
void __attribute__((fastcall)) FileListBox_DrawListBoxBorders(const RECT *pRect,
                                                              IDirectDrawSurface2 *pDst)
{
    MenuEngine *sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    int32_t w5 = sk->sprites[5].width,  h5 = sk->sprites[5].height;   // skin+0x280/+0x284
    int32_t w6 = sk->sprites[6].width,  h7 = sk->sprites[7].height;   // skin+0x2bc/+0x2fc
    MenuBltFx fx;
    fx.dwSize = 0x64; fx.dwDDFX = 0; fx.dwFillColor = 0;              // deviation: zeroed
    RECT dst, src;

    dst.left = pRect->left;  dst.top = pRect->top;                    // TL corner 0x4f2b60-
    dst.right = pRect->left + w5; dst.bottom = pRect->top + h5;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[5].surface,
               &sk->sprites[5].rcSrc, 0x1000000, NULL);

    dst.left = pRect->right - w5; dst.right = pRect->right;           // TR, DDFX 2
    fx.dwDDFX = 2;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[5].surface,
               &sk->sprites[5].rcSrc, 0x1000800, &fx);

    dst.top = pRect->bottom - h5; dst.bottom = pRect->bottom;         // BR, DDFX 6
    fx.dwDDFX = 6;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[5].surface,
               &sk->sprites[5].rcSrc, 0x1000800, &fx);

    dst.left = pRect->left; dst.right = pRect->left + w5;             // BL, DDFX 4
    fx.dwDDFX = 4;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[5].surface,
               &sk->sprites[5].rcSrc, 0x1000800, &fx);

    dst.left = pRect->left;        dst.right = pRect->left + w6;      // left edge
    dst.top = pRect->top + h5;     dst.bottom = pRect->bottom - h5;
    src.left = 0; src.top = 0;
    src.right = w6; src.bottom = pRect->bottom - 2 * h5;              // quirk kept
    fx.dwDDFX = 0;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[6].surface,
               &src, 0x1000000, NULL);

    dst.left = pRect->right - w6;  dst.right = pRect->right;          // right edge, DDFX 2
    fx.dwDDFX = 2;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[6].surface,
               &src, 0x1000800, &fx);                               // 0x004f2d0f (A920l)

    dst.left = pRect->left + w5;   dst.right = pRect->right - w5;     // top edge
    dst.top = pRect->top;          dst.bottom = pRect->top + h7;
    src.left = 0; src.top = 0;
    src.right = pRect->right - 2 * w5; src.bottom = h7;               // quirk kept
    fx.dwDDFX = 0;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[7].surface,
               &src, 0x1000000, NULL);

    dst.top = pRect->bottom - h7;  dst.bottom = pRect->bottom;        // bottom edge, DDFX 4
    fx.dwDDFX = 4;
    DDSurf_Blt(pDst, &dst, (IDirectDrawSurface2 *)sk->sprites[7].surface,
               &src, 0x1000800, &fx);                               // 0x004f2dc2 (A920l)
}
RE_REPLACE_SIG(0x004f2b40, FileListBox_DrawListBoxBorders, "menu", "81ec840000");

// Slot [file+0x20] virtual Read is called with THREE pushes for the magic read
// (PUSH 1/PUSH 4/PUSH buf at 0x4f2fab-0x4f2fb3) but only TWO for the record reads
// (0x4f2fdc-0x4f2fde, 0x4f2ff3-0x4f2ffb); no call site ADDs ESP afterwards. The
// downstream ESP-constant offsets (FLD [ESP+0x14] at 0x4f2fc2 must hit the 4-byte
// magic block, and the classId byte of the 0x36 record is read via the same
// in-buffer slot) are only self-consistent if the magic read leaks its count push
// (the callee pops two args); the leak sits harmlessly inside the SUB ESP,0xD8
// frame. Buffer-relative offsets are identical either way, so only the push
// shapes are reproduced below.
typedef int (__attribute__((thiscall)) *VFile_ReadSizeOnly_t)(void *self, void *buf, int size);

// 0x004f2de0: __fastcall(ECX = dirPath, EDX = extName, FortFindData by value on
// the stack), RET 0x118 (sig 81ecd80000; RET c21801 at 0x4f2f28/0x4f307f;
// caller 0x4f3172-0x4f318e: MOV EDX,[slot], SUB ESP,0x118, MOVSD copy,
// MOV ECX,dirPath, CALL, no ADD ESP). Allocates the 0x314 entry via
// Mem_Alloc 0x523420 at 0x4f2df5; the zeroing of +0x30c/+0x308/+0x310 and
// path[0]/fileName[0]/className[0] is guarded (CMP EAX,EBX / JZ 0x4f2e26) but
// every write below is NOT - a failed allocation dereferences NULL in the
// original; kept. path = dirPath + fd.name (0x4f2e26-0x4f2e76, fd.name at
// ESP0+0x18 = body [ESP+0x100]), fileName = fd.name (0x4f2e78-0x4f2e9f),
// sortKey = fd.timeWrite (fd.attrib = [ESP+0xec], +0x0C = [ESP+0xf8] at
// body ESP = ESP0-0xE8; 0x4f2e95/0x4f2ea1).
// Directory (fd.attrib & 0x10 SET -> fallthrough at 0x4f2eaa; TEST/JZ means
// NOT-directory jumps to 0x4f2f2b): inlined strcat(e->fileName,"\\") then
// strcat(e->path,"\\"): the literal at 0x54527c is scanned (len+1 = 2,
// 0x4f2eb2-0x4f2ec4), the dst EDI backed to its NUL (SCASB, DEC EDI 0x4f2ed7/
// 0x4f2f03) and 2 bytes copied (REP MOVSD/MOVSB at 0x4f2ec4-0x4f2f0e): '\\'
// over the old NUL plus a fresh NUL - both strings stay TERMINATED (A920l
// fixed the old "unterminated quirk" claim);
// className[0] = 0 (AL from the XOR at 0x4f2ee1), classId = -2 (0x4f2f16), return.
// File: NUL at fileName[n-4] where n = strlen(fd.name), whenever n >= 5 (NOT ECX
// = n+1, ADD ECX,-5 -> n-4, TEST/JLE 0x4f2f3b-0x4f2f40 skip when n-4 <= 0;
// "a.for" -> "a"; A920l fix, the old n>5/n-5 dropped one extra char);
// then inline case-sensitive
// compare of extName against ".for" (0x4f2f6e-0x4f2fa2, against the saved EDX
// slot): equal -> open entry->path (VFS_Open, ECX loaded from
// [0x5eaec0] at 0x4f2f49, line 0x8a4), read 4-byte magic into the dst slot
// (PUSH 1 at 0x4f2fab comes FIRST, so LEA ECX,[ESP+0x18] at 0x4f2fad = body
// S+0x14), then 0x4f2fc2 FLD dword [ESP+0x14] = S+0x14 after the RET 0xC Read:
// the SAME slot, i.e. the value just read (A920l/A620l were right; the earlier
// "stale stack" reading missed the PUSH 1 - fixed 2026-11-09, review 2.1).
// FCOMP [0x0053d83c] (= 1.2f, read_memory 9a 99 99 3f) + FNSTSW/TEST AH,0x40
// (C3 = equal OR NaN; a NaN magic falls through into this arm too - M144-5
// fixed the C++ compare, which had taken the 0x98 arm for NaN) + JZ
// (0x4f2fc6-0x4f2fd6): C3 set -> 0x36-byte record at
// S+0x18, classId = (int8)rec36[0x11] (MOVSX [ESP+0x29] at 0x4f300f); else
// 0x98-byte record at S+0x50, classId = (int8)rec98[0x18] (MOV CL,[ESP+0x68]
// at 0x4f3007 copied into the same [ESP+0x29] slot). Same layout as
// mpsetup.cpp (fVersion == 1.2f, headerV12[0x11], headerOld[0x18]) and
// fortfile.h (tech_level at file 0xb1). All three Read calls pass 3 stack args (buf,size,1) -
// the count PUSH 1 is hoisted at 0x4f2fcf before the branch; VFile_Read_t
// (thiscall RET 0xC, per LBM sessions' verified CALL [vt+0x20] pattern).
// The classId range check + className lookup are INSIDE the ".for"-equal arm
// only (0x4f3014-0x4f304c; A920l fix): classId outside [0,5] -> className[0]=0,
// else className = copy of ((char***)g_ScrubStringTable0->)[6][classId]
// (MOV EDX,[0x5b7cf0]; MOV ECX,[EDX+0x18] - NO extra deref).
// extName != ".for" -> JNZ 0x4f3059 sets classId = 1 and SKIPS the lookup.
// Open failed (JZ 0x4f3073): classId/className keep the
// fresh-allocation bytes (+0x00 is never pre-initialised - quirk kept). The file
// handle is closed via VFS_CloseFile whenever the open
// succeeded (0x4f305f-0x4f306e, RET 4).
FortListEntry *__attribute__((fastcall)) FileListEntry_CreateFromFindData(
    const char *dirPath, const char *extName, FortFindData fd)
{
    FortListEntry *e = (FortListEntry *)Mem_Alloc(0x314);
    if (e != NULL) {                                  // guard only on the zeroing
        e->next = NULL; e->prev = NULL; e->unk_310 = 0;
        e->className[0] = 0; e->fileName[0] = 0; e->path[0] = 0;
    }
    strcpy(e->path, dirPath);
    strcat(e->path, fd.name);
    strcpy(e->fileName, fd.name);
    e->sortKey = (int32_t)fd.timeWrite;
    if ((fd.attrib & 0x10) != 0) {                    // directory
        strcat(e->fileName, "\\");                    // inlined strcat: '\\' + NUL
        strcat(e->path, "\\");                        // (2-byte copy, 0x4f2ec4-0x4f2f0e)
        e->className[0] = 0;
        e->classId = -2;
        return e;
    }
    uint32_t n = (uint32_t)strlen(fd.name);
    if (n >= 5) e->fileName[n - 4] = 0;               // 0x4f2f3b/0x4f2f40 JLE (n-4)
    void *file = VFS_Open(g_pFileManager_5eaec0, e->path,
                       (const char *)ADDR_FileModeStr, (const char *)ADDR_MengineCppStr,
                       0x8a4);
    if (file != NULL) {
        if (strcmp(extName, kStrExtFor_5678c0) == 0) {      // 0x4f2f6e-0x4f2fa2 inlined
            // Read dst = body slot S+0x14 (LEA [ESP+0x18] after PUSH 1 at 0x4f2fab);
            // FLD [ESP+0x14] at 0x4f2fc2 (after the RET 0xC call) is the SAME slot.
            // 0.0f only stands in for the slot if the Read leaves it untouched.
            float magic = 0.0f;
            void **vt = *(void ***)file;
            int got = ((VFile_Read_t)vt[8])(file, &magic, 4, 1);   // 0x4f2fb6
            CVirtualFile_NotifyReadCallbacks(file, (uint32_t)got); // 0x4f2fbd
            if (x87_c3(magic, FLT_FORTFILE_VER_53d83c)) {
                                                      // FCOMP 004f2fc6 + FNSTSW + TEST AH,0x40
                                                      // + JZ 0x4f2fef (asm re-read M144-5):
                                                      // C3 = equal OR NaN -> v1.2 0x36 record;
                                                      // NaN magic (x87.h mask rule) takes the
                                                      // 0x36 arm, NOT the old 0x98 else arm
                uint8_t rec36[0x36];                  // body S+0x18
                got = ((VFile_Read_t)vt[8])(file, rec36, 0x36, 1); // 0x4f2fe1 (3 args,
                CVirtualFile_NotifyReadCallbacks(file, (uint32_t)got);  // 0x4f2fe8 PUSH1
                e->classId = (int32_t)(int8_t)rec36[0x11];          // 0x4f2fcf hoisted)
                                                      // MOVSX [ESP+0x29] = S+0x18+0x11
            } else {
                uint8_t rec98[0x98];                  // body S+0x50
                got = ((VFile_Read_t)vt[8])(file, rec98, 0x98, 1);  // 0x4f2ffb
                CVirtualFile_NotifyReadCallbacks(file, (uint32_t)got);  // 0x4f3002
                e->classId = (int32_t)(int8_t)rec98[0x18];  // MOV CL,[ESP+0x68] = S+0x50+0x18
            }
            if (e->classId < 0 || e->classId > 5) {   // JL/JG 0x4f3018/0x4f301d - only
                e->className[0] = 0;                  // on the ".for" arm (A920l fix)
            } else {
                char **row = ((char ***)g_ScrubStringTable0)[6]; // [0x5b7cf0]->+0x18
                strcpy(e->className, row[e->classId]); // 0x4f302e-0x4f304c
            }
        } else {
            e->classId = 1;                           // 0x4f3059: NO className lookup
        }
        void *holder = file;
        VFS_CloseFile(g_pFileManager_5eaec0, &holder);     // 0x4f306e
    }
    return e;
}
// 136i batch 6 (session 422): self-tested for the DIRECTORY arm only
// (RE_SELFTEST(0x004f2de0) in st_menu.cpp: fresh 0x314 entry, the two strcat of
// "\\", className[0]=0, classId=-2, sortKey, all hashed because the heap block
// address differs per side). The FILE arms stay cold: they need VFS_Open
// 0x004dbcf0 on g_pFileManager_5eaec0, which start-up leaves NULL in the
// no-CRT-startup self-test child (VFS_Open dereferences self->vtable at once ->
// a real CArchiveFile through the CRT = the Q51 wall; both sides faulting =
// BAD), so the extension strip, the FLT_FORTFILE_VER_53d83c magic compare, the
// 0x36/0x98 record classId arms and the g_ScrubStringTable0 lookup need an
// in-game A/B on a directory with .for/.str files.
RE_REPLACE_SIG(0x004f2de0, FileListEntry_CreateFromFindData, "menu", "81ecd80000");

// list insertion helpers for 0x4f3090 (shapes at 0x4f32bd-0x4f3322 and
// 0x4f346f-0x4f3505; node == head handled by the *headp == node test, matching
// the CMP-JNZ slots in both loops).
static void Fbl_ListInsertBefore(FortListEntry **headp, FortListEntry *node,
                                 FortListEntry *e)
{
    e->prev = node->prev; e->next = node;
    if (node->prev != NULL) node->prev->next = e;
    else *headp = e;
    node->prev = e;
}
static void Fbl_ListAppend(FortListEntry *tail, FortListEntry *e)
{
    tail->next = e; e->next = NULL; e->prev = tail;   // 0x4f330b-0x4f331d
}

// 0x004f3090: __fastcall(ECX = dirPath, EDX = extName, int32_t *outCount on the
// stack), RET 4 (sig 81ecbc0200 = SUB ESP,0x2bc; RET c20400 at 0x4f3569).
// Scan 1: pattern = dirPath + "*" + extName (0x4f30dc/0x4f3117 appends into the
// 400-byte local; the entries themselves get dirPath, NOT the pattern, as their
// path base: 0x4f318c MOV ECX,EBP = dirPath arg). The findfirst handle is stored
// ONCE at [ESP+0x18] (0x4f315f) and reused for findnext (PUSH [ESP+0x18]
// 0x4f332e-37) and findclose (0x4f3356) - the findnext RETURN never replaces it;
// the loop continues while findnext(h,&fd) != -1 (CMP -1 0x4f3346, SETNZ,
// JNZ 0x4f3350; A920m fix: the old h = CRT_FindNext(h) passed handle 0 from
// iteration 2 on and closed -1).
// Item -> FileListEntry_CreateFromFindData(dirPath, extName, fd); classId == -1
// sets EAX=EBP=1 (0x4f3195-0x4f319f) which skips count++ AND the entire insert
// block (CMP EAX,EBX / JNZ 0x4f326e, then JNZ 0x4f332e; A920m fix); otherwise
// *outCount++ (0x4f31a3-0x4f31aa; 0x4f2de0 never stores -1, so effectively
// every entry, unless a garbage value from a failed open happens to be -1);
// inserted into a list sorted classId ASC, then CRT_stricmp(path) ASC (nested
// walk 0x4f31a3-0x4f3326; the tie branch compares [entry+0x04] via 0x52a470 at
// 0x4f32b1). _findclose runs unconditionally at 0x4f3356 even when findfirst
// failed. Scan 2: pattern = dirPath + "*.*" (0x4f3392), directories only
// (0x4f33ed), created with EDX = "" (MOV EDX,0x574bf8 at 0x4f3415 -> classId
// lands in the directory branch); entries whose fileName equals ".\\" (inline
// strcmp 0x4f342c-0x4f3455) are skipped entirely ("." dir; ".." IS kept -
// quirk), all others count++ and insert sorted by CRT_stricmp(path) ASC.
// _findclose(EBX) unconditional at 0x4f3552. Result: the directory list spliced
// in front of the file list (0x4f352e-0x4f354e) and returned; when the "*.*"
// scan produced no directories at all the file list is DROPPED and 0 returned
// (MOV EAX,[dirHead slot] at 0x4f3558) - in practice "."+".." always match.
FortListEntry *__attribute__((fastcall)) ScanDirectoryAndBuildSortedFileList(
    const char *dirPath, const char *extName, int32_t *outCount)
{
    char pattern[0x190];                              // local_190
    FortFindData fd;
    *outCount = 0;                                    // MOV [EBX],0 0x4f30aa

    strcpy(pattern, dirPath);
    strcat(pattern, kStrStar_56c9c8);                       // "*" 0x56c9c8
    strcat(pattern, extName);
    FortListEntry *files = NULL;
    int32_t h = CRT_FindFirst(pattern, &fd);          // 0x4f314b; == -1 jumps straight
    if (h != -1) do {                                 // to findclose (JZ 0x4f335a)
        FortListEntry *e = FileListEntry_CreateFromFindData(dirPath, extName, fd);
        if (e->classId != -1) {                       // -1 skips count AND insert
            (*outCount)++;                            // (EAX=EBP=1, 0x4f3195-0x4f31a1)
            if (files == NULL) {
                e->prev = NULL; e->next = NULL; files = e;
            } else {                                  // sorted insert (see the
                FortListEntry *node = files;          // block comment above)
                for (;;) {
                    if (e->classId < node->classId ||
                        (e->classId == node->classId &&
                         CRT_stricmp(e->path, node->path) < 0)) {
                        Fbl_ListInsertBefore(&files, node, e);
                        break;
                    }
                    if (node->next == NULL) { Fbl_ListAppend(node, e); break; }
                    node = node->next;
                }
            }
        }
    } while (CRT_FindNext(h, &fd) != -1);             // 0x4f3338; h itself unchanged
    CRT_FindClose(h);                                 // unconditional 0x4f335b (-1 ok)

    strcpy(pattern, dirPath);
    strcat(pattern, kStrDotStarDotStar_56c9c4);             // "*.*" 0x56c9c4
    FortListEntry *dirs = NULL, *dirTail = NULL;
    h = CRT_FindFirst(pattern, &fd);                  // 0x4f33c7; handle kept in
    if (h != -1) do {                                 // [ESP+0x18]/EBX (0x4f33cc/df)
        if ((fd.attrib & 0x10) != 0) {
            FortListEntry *e = FileListEntry_CreateFromFindData(dirPath,
                                                                 ADDR_EmptyStr, fd);
            if (strcmp(e->fileName, kStrDotBackslash_56c9c0) != 0) {  // skip the "." dir
                (*outCount)++;                        // 0x4f345d-0x4f346b
                if (dirs == NULL) {                   // 0x4f346f-0x4f3483
                    e->prev = NULL; e->next = NULL;
                    dirs = e; dirTail = e;
                } else {
                    FortListEntry *node = dirs;
                    for (;;) {
                        if (CRT_stricmp(e->path, node->path) < 0) {
                            Fbl_ListInsertBefore(&dirs, node, e);  // tail unchanged
                            break;
                        }
                        if (node->next == NULL) { Fbl_ListAppend(node, e); dirTail = e; break; }
                        node = node->next;
                    }
                }
            }
        }
    } while (CRT_FindNext(h, &fd) != -1);             // 0x4f3514 / CMP -1 0x4f351e
    CRT_FindClose(h);                                 // unconditional 0x4f3553 (PUSH EBX
                                                      // = saved handle, -1 ok)

    if (dirs != NULL) {                               // splice dirs before files
        dirTail->next = files;                        // 0x4f3536 EAX = dirTail slot E-0x2ac,
                                                      // 0x4f353a ECX = files slot E-0x2bc,
                                                      // 0x4f3540 MOV [EAX+0x30c],ECX
        if (files != NULL) files->prev = dirTail;     // 0x4f3546 JZ / 0x4f3548 [ECX+0x308]=EAX
        files = dirs;                                 // 1126 #29: 0x4f354e MOV [ESP+0x10],EDX
                                                      // stores dirs into the files slot E-0x2bc
                                                      // ONLY on this dirs != NULL path (the JZ at
                                                      // 0x4f3534 skips it). The PUSH EBX at
                                                      // 0x4f3552 (findclose; ADD ESP,0x4 at
                                                      // 0x4f355c) shifts the return load
                                                      // 0x4f3558 MOV EAX,[ESP+0x14] to that same
                                                      // slot E-0x2bc, so the value returned is
                                                      // dirs when a directory was found, else the
                                                      // file list (the old code returned dirs
                                                      // unconditionally and lost the files list).
    }
    return files;
}
// RE_SELFTEST_SKIP(0x004f3090): (136i s422, form fixed s423) not liftable in the differential
// harness. The whole body is built on the in-image MSVC6 CRT directory scan -
// 0x00529bf0 _findfirst / 0x00529d20 _findnext / 0x00529e40 _findclose (the two
// pattern strings 0x56c9c8 "*" and 0x56c9c4 "*.*" at 0x004f314b / 0x004f33c7) -
// and the in-image _findfirst kills the no-CRT-startup self-test child (seen
// directly in s421: "the process died ... the test running then: 004f2540" for
// the FortSelector scan). Every entry also goes through 0x004f2de0, whose file
// arms need the live CFileManager (NULL here). So neither scan loop, the
// classId/path sorted-insert walks (0x004f31ba-0x004f3326, Fbl_ListInsertBefore
// on the +0x308/+0x30c links), the 0x0052a470 stricmp ordering nor the
// dirs-tail splice at 0x004f3532-0x004f354e can be driven. In-game A/B: point the
// load/save dialog at a folder with .for files and compare the sorted list, the
// "\"-suffixed directory entries and the count against the original.
RE_REPLACE_SIG(0x004f3090, ScanDirectoryAndBuildSortedFileList, "menu", "81ecbc0200");

// 0x004f3570: FileListBox_RenderFileItems (sig 81ec900000).
// thiscall(ECX = MenuWidgetFileListBox *) + 1 stack arg = destination surface
// (loaded ESI at 0x4f35b9 [ESP+0xa4]), RET 4 (c20400 at 0x4f39e2).
// Paints the list interior: flat fill 0x1000400 with fx{dwSize 0x64, dwFillColor =
// engine word +0x0e} over the box inset by sprites[6].width/sprites[7].height
// (0x4f3581-0x4f35f0), then up/down arrows and the visible rows.
// Up arrow (scrollOffset != 0, gate TEST/JZ 0x4f35ff): sets +0x48, thumb rect from
// sprites[8] centered via SAR 1 (0x4f361c-0x4f3648) and CSpriteSurface_BlitTransparentTo
// (0x503550, 0x4f3673). Down arrow (offset+maxVisible < total, 0x4f3690): +0x49,
// thumb anchored box.bottom-h8-6 (0x4f369d), direct dst->vtbl[0x14] Blt with
// sprites[8].surface/rcSrc/rcDest, flags 0x1008800, fx{0x64, dwDDFX 4} (0x4f370d-0x4f3734).
// rows = maxVisibleRows - drawn arrows; entries walk skips scrollOffset entries but
// tolerates a short chain (walk stops on NULL, row loop then returns early - original
// behaviour). Font 5 loaded once before the rows (0x4f3769); per row Font 6 if
// rowIdx == +0x64 else 5 (0x4f37c9). Text coords go through the same scale model as
// Fbl_ScaleTextX/Y (0x4f37d6-0x4f3824 and 0x4f3826-0x4f387a: FILD/FILD, FMUL INV480/
// INV640, FSUB -0.5 + ftol for Y; no bias for X; >base: +((size-base)>>1)).
// Filename at box.left+0xc; className right-aligned at box.right - StringWidth - 0xc
// (0x4f38b4-0x4f38dc) when non-empty; y advances by raw MOVSX(currentFont+0x21d)
// (0x4f39a8-0x4f39b5), rowIdx++ (+0x60-relative slot), entry = +0x30c next.
void __attribute__((thiscall)) FileListBox_RenderFileItems(
        MenuWidgetFileListBox *self, IDirectDrawSurface2 *pDst)
{
    MenuEngine *sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    RECT fill;
    fill.left   = self->boxRect.left   + sk->sprites[6].width;    // 0x4f3581/0x4f359c
    fill.top    = self->boxRect.top    + sk->sprites[7].height;   // 0x4f3593/0x4f358d
    fill.right  = self->boxRect.right  - sk->sprites[6].width;    // 0x4f35ab/0x4f3599
    fill.bottom = self->boxRect.bottom - sk->sprites[7].height;   // 0x4f35b1/0x4f35b7
    MenuBltFx fx;
    fx.dwSize     = 0x64;                     // 0x4f35cb
    fx.dwDDFX     = 0;                        // never written before the fill in the
    fx.dwFillColor = sk->fillColor;           // 0x4f35d6 (MOV AX,[engine+0x0e])
    DDSurf_Blt(pDst, &fill, NULL, NULL, 0x1000400, &fx);          // 0x4f35e0-0x4f35f0

    int32_t rows = self->maxVisibleRows;
    if (self->scrollOffset != 0) {                                // TEST/JZ 0x4f35ff
        self->upArrowFlag = 1;                                    // MOV byte [EDI+0x48]
        sk->sprites[8].rcDest.top    = self->boxRect.top + 6;
        sk->sprites[8].rcDest.left   = ((self->base.renderedWidth >> 1)
                                        - (sk->sprites[8].width >> 1))
                                       + self->boxRect.left;      // 0x4f361c-0x4f3630
        sk->sprites[8].rcDest.right  = sk->sprites[8].rcDest.left + sk->sprites[8].width;
        sk->sprites[8].rcDest.bottom = sk->sprites[8].rcDest.top + sk->sprites[8].height;
        CSpriteSurface_BlitTransparentTo(&sk->sprites[8], pDst);  // 0x4f366d-0x4f3673
        rows--;
    } else {
        self->upArrowFlag = 0;
    }
    if (self->scrollOffset + self->maxVisibleRows < self->totalItems) {   // 0x4f368c JGE
        self->downArrowFlag = 1;
        sk->sprites[8].rcDest.top    = self->boxRect.bottom - sk->sprites[8].height - 6;
        sk->sprites[8].rcDest.left   = ((self->base.renderedWidth >> 1)
                                        - (sk->sprites[8].width >> 1))
                                       + self->boxRect.left;
        sk->sprites[8].rcDest.right  = sk->sprites[8].rcDest.left + sk->sprites[8].width;
        sk->sprites[8].rcDest.bottom = sk->sprites[8].rcDest.top + sk->sprites[8].height;
        fx.dwSize = 0x64; fx.dwDDFX = 4;      // 0x4f3719/0x4f371d (dwFillColor stale)
        DDSurf_Blt(pDst, &sk->sprites[8].rcDest,
                   (IDirectDrawSurface2 *)sk->sprites[8].surface,
                   &sk->sprites[8].rcSrc, 0x1008800, &fx);        // 0x4f3725-0x4f3734
        rows--;
    } else {
        self->downArrowFlag = 0;
    }

    FortListEntry *e = self->entries;                             // 0x4f3742
    // 0x4f3749-0x4f375f: the skip loop tests ONLY the counter (MOV EAX,[EDI+0x60];
    // TEST/JLE to skip; DEC EAX + JNZ back - the MOVs inside keep the flags).  e
    // ([ESP+0x18]) is NOT checked for NULL here: with scrollOffset past the list
    // end the original walks to NULL and reads NULL+0x30c (crash).  The NULL check
    // exists only in the row loop below (JZ 0x4f39d8 at 0x4f37b2).  Reproduced.
    for (int32_t s = self->scrollOffset; s > 0; s--)              // 0x4f3749-0x4f375f
        e = e->next;
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);                 // 0x4f3761-0x4f3769
    int32_t yBase = self->boxRect.top + 6;                        // 0x4f376e-0x4f3776
    if (self->upArrowFlag != 0)
        yBase += Fbl_LineHeight();                                // 0x4f3779-0x4f3791
    int32_t rowIdx = self->scrollOffset;                          // slot [0x24]
    for (int32_t i = 0; i < rows; i++) {                          // TEST EBX / 0x4f39cc JL
        if (e == NULL) break;                                     // 0x4f37b2 JZ 0x4f39d8
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50,
                           (rowIdx == self->selIndex) ? 6 : 5);   // 0x4f37c0-0x4f37d4
        int32_t y = Fbl_ScaleTextY(yBase);                        // 0x4f37f9-0x4f3824
        int32_t x = Fbl_ScaleTextX(self->boxRect.left + 0xc);     // 0x4f3826-0x4f387a
        CFontManager_DrawTextLine(g_pFontManager_5b7e50, e->fileName,
                          pDst, x, y, 0, 0);                      // 0x4f387c-0x4f389b
        if (e->className[0] != 0) {                               // 0x4f38a9-0x4f38b0
            int32_t cx = self->boxRect.right
                       - CFontManager_GetStringWidth(g_pFontManager_5b7e50,
                                                     e->className)
                       - 0xc;                                     // 0x4f38b4-0x4f38dc
            cx = Fbl_ScaleTextX(cx);
            int32_t cy = Fbl_ScaleTextY(yBase);
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, e->className,
                              pDst, cx, cy, 0, 0);                // 0x4f3978-0x4f398d
        }
        rowIdx++;                                                 // 0x4f3996-0x4f39a1
        yBase += Fbl_LineHeight();                                // 0x4f39a8-0x4f39b5
        e = e->next;                                              // 0x4f39b9-0x4f39c3
    }
}
// RE_SELFTEST_SKIP(0x004f3570): (136i s422, form fixed s423) a differential test WAS built and run
// this session (fake font manager + fake text surface + a 4-entry FortListEntry
// chain; the fixture recipe is in logs/maya_progress.md) and it HUNG the
// self-test child: the selection 0x004f3570,0x004f39f0 produced no report line for
// over 300 s and was killed by the 600 s child timeout (Q58). 0x004f39f0 alone does
// not hang, so the spin is on this body's own extra path - the scrollOffset entry
// walk (0x004f3749-5f), GetStringWidth 0x00500550 on a className, or
// SelectAndLoadFont 0x004ff140 with id 6 for the selected row (its non-fast path
// reaches the CRT/Dave archive = the Q51 wall). Not driven: needs an in-game A/B
// (open the load/save file list, compare the drawn rows, arrows and the selected
// row's font against the original).
RE_REPLACE_SIG(0x004f3570, FileListBox_RenderFileItems, "menu", "81ec900000");

// 0x004f39f0: FileListBox_RenderHeaderTitle (sig 83ec7c5355).
// thiscall(ECX = MenuWidgetFileListBox *) + 1 stack arg = destination surface
// (0x4f3a0f MOV EBP,[ESP+0x90]), RET 4 (c20400 at 0x4f3b4d). Font 5 selected first
// (0x4f39f8-0x4f3a01), header band fill: rect {left +0x6c, top +0x70 - lineHeight,
// right +0x74, bottom +0x70} flags 0x1000400, fx{0x64, dwFillColor = engine +0x0e}
// (0x4f3a36-0x4f3a69); title = +0x50 drawn at (left+0xc, top-lineHeight) scaled by
// the same Fbl_ScaleTextX/Y model (0x4f3a87-0x4f3b2e), DrawTextLine 0x4f3b30-0x4f3b41.
void __attribute__((thiscall)) FileListBox_RenderHeaderTitle(
        MenuWidgetFileListBox *self, IDirectDrawSurface2 *pDst)
{
    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 5);                 // 0x4f3a01
    int32_t lh = Fbl_LineHeight();                                // 0x4f3a16-0x4f3a19
    RECT band;
    band.left   = self->boxRect.left;                             // 0x4f3a2f/0x4f3a32
    band.top    = self->boxRect.top - lh;                         // 0x4f3a26/0x4f3a2b
    band.right  = self->boxRect.right;                            // 0x4f3a3c
    band.bottom = self->boxRect.top;                              // 0x4f3a22
    MenuBltFx fx;
    fx.dwSize     = 0x64;                                         // 0x4f3a42
    fx.dwDDFX     = 0;                                            // not written
    fx.dwFillColor = ((MenuEngine *)g_pMenuEngine_5bda78)->fillColor;             // 0x4f3a4a
    DDSurf_Blt(pDst, &band, NULL, NULL, 0x1000400, &fx);          // 0x4f3a55-0x4f3a69
    int32_t y = Fbl_ScaleTextY(self->boxRect.top - lh);           // 0x4f3a7b-0x4f3ad8
    int32_t x = Fbl_ScaleTextX(self->boxRect.left + 0xc);         // 0x4f3ada-0x4f3b2e
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->title,
                      pDst, x, y, 0, 0);                          // 0x4f3b30-0x4f3b41
}
// RE_SELFTEST_SKIP(0x004f39f0): (136i s422, form fixed s423) a differential test was built and run
// this session (same fake font manager / fake text-surface fixture; recipe in
// logs/maya_progress.md). Cases 0..21 of 150 matched through the band fill, the
// mode-8 scale arms and DrawTextLine 0x004ffc10, but case 22 faulted on BOTH sides
// (access violation) with a different pre-fault state: [0x005b7e50 mgr]+0x3310/
// +0x3314 (DrawTextLine's final x/y, 0x004ffe8x) still held the st.fill bytes on the
// original side while the rebuilt side had written values there - the two sides
// reached different points. The fixture's fault trigger was not found inside the
// session budget; the state difference may be a real Fbl_ScaleTextX/Y or
// DrawTextLine-argument divergence (the helpers' FILD/FMUL/FXCH/FMULP/FSUB chain at
// menu.cpp:5485-5503 was NOT re-checked against x87expr here). docs/reviews/
// FABLE_QUEUE.md Q59 carries the observation for a second attempt; until then this
// body stays un-driven here (in-game A/B: a menu page with a file list header).
RE_REPLACE_SIG(0x004f39f0, FileListBox_RenderHeaderTitle, "menu", "83ec7c5355");

// 0x004f3b50: FileListBox_UpdateSelectedFileLabelWidget (sig 83ec74538b).
// thiscall(ECX = MenuWidgetFileListBox *) + 1 stack arg = the new filename string
// (0x4f3c47 MOV EDI,[ESP+0x84]), RET 4 (c20400 at 0x4f3ce3).
// Fills the filename label's band on the engine text surface (+0x12c, rect from
// label rectX/rectY/renderedWidth/renderedHeight+6 at 0x4f3b63-0x4f3b90) and on
// the work surface (+0x128, same rect shifted by -frameRect.left/-frameRect.top,
// 0x4f3bd3-0x4f3c0a), both flags 0x1000400 (DDBLT_WAIT|DDBLT_COLORFILL) with fx
// at [ESP+0x1c] (LEA 0x4f3bb5/0x4f3c2e): dwSize 0x64 written up front (0x4f3b84),
// other fx fields untouched stack bytes when bpp != 16 (quirk kept). When
// g_wPixelBpp_5bb3fc == 0x10, ConvertColor1555ToNative16Bit(0x3e0) (thiscall-
// style ECX arg, before blit 1, 0x4f3b96-0x4f3b9b) / (0x405) (0x4f3c10-0x4f3c15),
// AND EAX,0xffff and stored at [ESP+0x6c] = fx+0x50 = dwFillColor (static_assert
// menu.cpp:1776) - A920m fix: the old "(void)" discarded the fill colour.
// Then the string incl. terminator is copied into the label's text buffer
// (0x4f3c47-0x4f3c70, inline strlen/MOVSD/MOVSB), the label object and its
// +0x40 (prev slot, used as an attached sub-object here) each have vtbl slot 0
// called with textSurface then workSurface (0x4f3c72-0x4f3cce), and engine
// frontBlitCount (+0x10) is zeroed (0x4f3cd9).
void __attribute__((thiscall)) FileListBox_UpdateSelectedFileLabelWidget(
        MenuWidgetFileListBox *self, const char *text)
{
    MenuEngine *sk = ((MenuEngine *)g_pMenuEngine_5bda78);
    CMenuWidget *lbl = self->filenameWidget;                        // +0x84, 0x4f3b5c
    RECT r;
    r.left   = lbl->rectX;                                          // 0x4f3b63/0x4f3b66
    r.right  = lbl->renderedWidth + r.left;                         // 0x4f3b6a-0x4f3b76
    r.top    = lbl->rectY;                                          // 0x4f3b7a/0x4f3b7d
    r.bottom = lbl->renderedHeight + r.top + 6;                     // 0x4f3b81-0x4f3b90
    MenuBltFx fx;
    fx.dwSize = 0x64;                                               // 0x4f3b84
    if (g_wPixelBpp_5bb3fc == 0x10)                                 // 0x4f3b6f/0x4f3b94
        fx.dwFillColor = ConvertColor1555ToNative16Bit(0x3e0) & 0xffffu; // 0x4f3b9b-0x4f3ba5
    DDSurf_Blt((IDirectDrawSurface2 *)sk->textSurface, &r, NULL, NULL,
               0x1000400, &fx);                                     // 0x4f3bb5-0x4f3bcb
    r.left   = lbl->rectX - sk->frameRect.left;                     // 0x4f3bd3-0x4f3be2
    r.right  = lbl->renderedWidth + r.left;                         // 0x4f3be6/0x4f3be9
    r.top    = lbl->rectY - sk->frameRect.top;                      // 0x4f3bef-0x4f3bf6
    r.bottom = lbl->renderedHeight + r.top + 6;                     // 0x4f3c03-0x4f3c0a
    if (g_wPixelBpp_5bb3fc == 0x10)                                 // 0x4f3bf8
        fx.dwFillColor = ConvertColor1555ToNative16Bit(0x405) & 0xffffu; // 0x4f3c15-0x4f3c1f
    DDSurf_Blt((IDirectDrawSurface2 *)sk->workSurface, &r, NULL, NULL,
               0x1000400, &fx);                                     // 0x4f3c2e-0x4f3c44
    size_t n = strlen(text) + 1;                                    // 0x4f3c47-0x4f3c5f SCASB
    memcpy(lbl->text, text, n);                                     // 0x4f3c63-0x4f3c70
    // TWO BUGS FOUND BY THE 136i BATCH 6 SELF-TEST of this function (the original
    // side ran the same fixture clean, the rebuilt side faulted c000001d at the
    // address of a vtable):
    //  (1) the +0x40 object's slot 0 is a DOUBLE deref, as in the asm:
    //      0x4f3c7d MOV ECX,[ECX+0x40]; 0x4f3c87 MOV EDX,[ECX] (EDX = the object's
    //      vtable); 0x4f3c89 CALL [EDX] (slot 0 OF that vtable). The previous code
    //      wrote *(void **)sub, i.e. it called the vtable pointer itself.
    //  (2) the asm re-loads [EBX+0x84], its +0x40 field, the vtable dword and the
    //      surface dword before EVERY one of the four calls (0x4f3c72-0x4f3cce) and
    //      never keeps a function pointer across them; hoisting them let GCC spill a
    //      slot-0 pointer into an outgoing area and call it after the stdcall Blts
    //      (RET 0x18) and an attach call (RET 4) had moved ESP under it (objdump
    //      6d332c7b of the 2026-11-19 build). Mirror the asm: no hoisting.
    typedef void (__attribute__((thiscall)) *SurfaceAttachFn)(void *self, void *surf);
    ((SurfaceAttachFn)lbl->prev->vtbl[0])(lbl->prev, sk->textSurface);       // 0x4f3c72-89
                                                        // MOV EDX,[ECX] 0x4f3c87
    ((SurfaceAttachFn)lbl->vtbl[0])(lbl, sk->textSurface);                   // 0x4f3c8b-9f
                                                        // CALL [EDX] 0x4f3c9f
    ((SurfaceAttachFn)lbl->prev->vtbl[0])(lbl->prev, sk->workSurface);       // 0x4f3ca1-b8
    ((SurfaceAttachFn)lbl->vtbl[0])(lbl, sk->workSurface);                   // 0x4f3cba-cc
    sk->frontBlitCount = 0;                                         // 0x4f3cd9 MOV [EAX+0x10]
}
RE_REPLACE_SIG(0x004f3b50, FileListBox_UpdateSelectedFileLabelWidget, "menu", "83ec74538b");

// 0x004f3cf0: MenuWidget_SelectMatchingItemInFileListBox (sig 83ec085355).
// fastcall(ECX = caller widget whose text buffer is +0xc, EDX = CMenuPage* whose
// widgets list is +0x20; nodes chained +0x3c, script type byte +0x05), no stack
// args, RET (ADD ESP,8; RET at 0x4f3e16/0x4f3e42).
// Finds the first widget with type 12 (file list box; walk at 0x4f3d0d - the
// sprite.h:194 comment already cites this site), strips a dot in the LAST FOUR
// bytes of the caller's text (0x4f3d37-0x4f3d47 - for an empty string the loop
// runs with negative indices, original quirk kept), then walks the entries chain
// comparing that text with entry->fileName (inline strcmp 0x4f3d62-0x4f3d86).
// Hit: selectedEntry +0x80 = entry, selIndex +0x64 = index, scrollOffset +0x60
// clamped into range (below -> index; at/above offset+maxVisible -> index -
// maxVisible; 0x4f3e23-0x4f3e35), g_unk_5bc200 = entry (0x4f3e38).
// Miss: scrollOffset = 0, selIndex = -3, selectedEntry = 0, g_unk_5bc200 = 0
// (0x4f3db0-0x4f3dc0) and g_MenuStringBuffer = text + fbl->extName (inline
// strcpy+strcat 0x4f3dc6-0x4f3e10). No widget found (or empty list): return
// without touching anything (0x4f3d00/0x4f3d16).
void __attribute__((fastcall)) MenuWidget_SelectMatchingItemInFileListBox(
        CMenuWidget *self, CMenuPage *page)
{
    CMenuWidget *node = page->widgets;                    // 0x4f3cf5 (no page NULL check)
    if (node == NULL) return;                             // 0x4f3cf9/0x4f3d00
    while (node->type != 12) {                            // 0x4f3d06 CMP byte [EBP+5],0xc
        node = node->next;                                // 0x4f3d0d (+0x3c)
        if (node == NULL) return;                         // 0x4f3d14
    }
    MenuWidgetFileListBox *fbl = (MenuWidgetFileListBox *)node;
    char *name = self->text;                              // 0x4f3d1c [ECX+0xc]
    int len = (int)strlen(name);                          // 0x4f3d1f-0x4f3d2f
    for (int i = len - 1; i > len - 5; i--)               // last 4 bytes incl. quirk
        if (name[i] == '.') name[i] = '\0';               // 0x4f3d3c-0x4f3d41
    FortListEntry *e = fbl->entries;                      // 0x4f3d49 [+0x7c]
    int32_t idx = 0;                                      // XOR EBX 0x4f3d4f
    int32_t found = -1;                                   // OR EAX,-1 0x4f3d4c
    for (; e != NULL; e = e->next) {                      // 0x4f3d55 / 0x4f3d9a TEST/JNZ
        if (strcmp(name, e->fileName) == 0) { found = idx; break; }  // 0x4f3d8b JZ
        idx++;                                            // INC EBX 0x4f3d99
    }
    if (found < 0) {                                      // CMP/JGE 0x4f3dac
        fbl->scrollOffset  = 0;                           // 0x4f3db0
        fbl->selIndex      = -3;                          // 0x4f3db3
        fbl->selectedEntry = NULL;                        // 0x4f3dba
        g_unk_5bc200       = NULL;                        // 0x4f3dc0
        strcpy(g_MenuStringBuffer, name);                 // 0x4f3dc6-0x4f3de7
        strcat(g_MenuStringBuffer, fbl->extName);         // 0x4f3de9-0x4f3e10
        return;                                           // 0x4f3e19 RET
    }
    fbl->selectedEntry = e;                               // 0x4f3e1d [+0x80] = EDI
    fbl->selIndex = found;                                // 0x4f3e25 [+0x64]
    if (found < fbl->scrollOffset)                        // 0x4f3e23 CMP EBX,EAX / JL
        fbl->scrollOffset = found;                        // 0x4f3e35
    else if (found > fbl->scrollOffset + fbl->maxVisibleRows)    // 0x4f3e2a-0x4f3e31 (JLE skips)
        fbl->scrollOffset = found - fbl->maxVisibleRows;  // 0x4f3e33 SUB
    g_unk_5bc200 = e;                                     // 0x4f3e38
}
RE_REPLACE_SIG(0x004f3cf0, MenuWidget_SelectMatchingItemInFileListBox, "menu", "83ec085355");

// 0x004f3e50: MenuPage_BindCallbackByControlId - the existing TU declaration at
// menu.cpp:2121 is the canonical name for this VA (reply name
// "...Recursive" dropped; the forward decl has always referred to this body).
// thiscall(void *page = CMenuPage*, stack: int32_t controlId, void *cb), RET 8
// (c20800 at 0x4f3e8a). page->widgets vtable slot +0x10 (widget-side
// BindCallbackByControlID, sprite.h:173) does one bind; its count is summed with
// the recursion through page->next, which runs only when cb != NULL (TEST EBX
// gate 0x4f3e77). sig 53558b5c24.
typedef int (__attribute__((thiscall)) *Widget_CtlBind_t)(CMenuWidget *, int32_t, void *);
typedef int (__attribute__((thiscall)) *Widget_LblBind_t)(CMenuWidget *, const char *, void *);

int32_t __attribute__((thiscall)) MenuPage_BindCallbackByControlId(
        void *page_, int32_t controlId, void *cb)
{
    CMenuPage *page = (CMenuPage *)page_;
    int32_t result = 0;                                   // XOR EDI 0x4f3e5e
    if (page->widgets != NULL)                            // 0x4f3e60
        result = ((Widget_CtlBind_t)page->widgets->vtbl[4])(
                     page->widgets, controlId, cb);       // CALL [EAX+0x10] 0x4f3e6b
    if (page->next != NULL && cb != NULL)                 // 0x4f3e70-0x4f3e79
        result += MenuPage_BindCallbackByControlId(page->next, controlId, cb); // 0x4f3e7d
    return result;                                        // MOV EAX,EDI 0x4f3e84
}
RE_REPLACE_SIG(0x004f3e50, MenuPage_BindCallbackByControlId, "menu", "53558b5c24");

// 0x004f3e90: MenuPage_BindCallbackByLabel (sig 53558b5c24 - same shape as
// 0x004f3e50; the two differ only in the vtable slot and arg type).
// thiscall(void *page, const char *label, void *cb), RET 8. Drives widget vtable
// slot +0x14 = CMenuWidget_BindCallbackByLabelString (rebuilt at 0x004efa80,
// menu_widgets.cpp:610). Same cb-gated recursion (gates 0x4f3ea7/0x4f3ebb).
int32_t __attribute__((thiscall)) MenuPage_BindCallbackByLabel(
        void *page_, const char *label, void *cb)
{
    CMenuPage *page = (CMenuPage *)page_;
    int32_t result = 0;                                   // XOR EDI 0x4f3e9e
    if (page->widgets != NULL && cb != NULL)              // 0x4f3ea0-0x4f3ea9
        result = ((Widget_LblBind_t)page->widgets->vtbl[5])(
                     page->widgets, label, cb);           // CALL [EAX+0x14] 0x4f3eaf
    if (page->next != NULL && cb != NULL)                 // 0x4f3eb4-0x4f3ebd
        result += MenuPage_BindCallbackByLabel(page->next, label, cb); // 0x4f3ec1
    return result;                                        // 0x4f3ec8
}
RE_REPLACE_SIG(0x004f3e90, MenuPage_BindCallbackByLabel, "menu", "53558b5c24");

// 0x004f3ee0: MenuPage_InvokeAllCallbacksRecursive (sig 568bf18b4e; existing
// TU declaration menu.cpp:2123 = canonical name; the original is iterative, not
// recursive: PUSH ESI/MOV ESI,ECX then a tail loop over page->next).
// thiscall(void *page), RET 0 (0x4f3efb). Per page: if widgets != NULL call
// widget vtable slot +0x18 (CMenuWidget_InvokeAllBoundCallbacks, rebuilt at
// 0x004efb10) - 0x4f3ee3-0x4f3eec.
void __attribute__((thiscall)) MenuPage_InvokeAllCallbacksRecursive(void *page_)
{
    CMenuPage *p = (CMenuPage *)page_;
    for (;;) {                                    // M144-5: do-while, NO entry guard -
        if (p->widgets != NULL)                   // 0x4f3ee3 reads [ESI+0x20] before any
            ((Widget_InvokeAll_t)p->widgets->vtbl[6])(p->widgets);     // 0x4f3eec [EAX+0x18]
                                                  // NULL; page_ == NULL faults at 0x20
        CMenuPage *n = p->next;                   // 0x4f3eef-0x4f3ef4 (TEST/JZ)
        if (n == NULL) break;
        p = n;                                    // 0x4f3ef6-0x4f3ef8
    }
}
RE_REPLACE_SIG(0x004f3ee0, MenuPage_InvokeAllCallbacksRecursive, "menu", "568bf18b4e");

// ---- I24 part 5 (session 68, M039_reply.txt 18/18): the two menu-loop sides.
// Digest names reused (docs/rebuild_replies_digest.md): UpdateMenuEngineWrapper
// (0x4f40e0), FortYardScreen_UpdateAndRender (0x4f5220) and its callee RE_FUNCs.
// Sigs = first 5 bytes, verified against decomp/strat_all.asm THIS session.


// 0x004f40e0: UpdateMenuEngineWrapper (sig 8b0d78da5b = MOV ECX,[0x5bda78]).
// cdecl(void), RET 0 via the tail JMP 0x004e9550 = MenuEngine_UpdateAndRender
// (rebuilt above at menu.cpp:2816) - calling it is equivalent (0x4f40f0).
void UpdateMenuEngineWrapper(void)
{
    MenuEngine *eng = ((MenuEngine *)g_pMenuEngine_5bda78);       // 0x4f40e0
    g_MenuEngineFlag_5b7be0 = 0;                  // 0x4f40e6
    MenuEngine_UpdateAndRender(eng);              // tail JMP 0x4f40f0
}
// RE_SELFTEST_SKIP(0x004f40e0): (136i s423) not liftable in the differential
// child. The whole body is the pack asm 0x004f40e0-0x004f40f4 read THIS
// session: MOV ECX,[0x005bda78] / MOV dword [0x005b7be0],0 / tail
// JMP 0x004e9550. Its only own effect is that g_MenuEngineFlag_5b7be0 store;
// everything observable happens inside MenuEngine_UpdateAndRender, which is
// itself skip-marked above (menu.cpp:3983: the case-1 clock init calls IAT
// [0x006007b0] = timeGetTime = NONDET, and each case renders the live skin and
// DDraw surfaces). A test here could only read back the global written before
// entering that skipped body. Needs an in-game A/B of the menu loop.
RE_REPLACE_SIG(0x004f40e0, UpdateMenuEngineWrapper, "menu", "8b0d78da5b");

// CFortYardScreen (0xa68 bytes): ONE definition in src/game/sprite.h (HC3).

// Callee RE_FUNCs (conventions vs decomp/strat_all.asm call sites THIS session):
// 0x4f5d40: sites PUSH y(0x4f5275) then x(0x4f5276), no ADD ESP -> thiscall(x,y) RET 8.
#define CFortYardScreen_HitTestMaskAtCursor RE_FUNC(void (__attribute__((thiscall)) *)(CFortYardScreen *, int32_t, int32_t), 0x004f5d40)
#define CFortYardScreen_ProcessInputAndActions     RE_FUNC(void (__attribute__((thiscall)) *)(CFortYardScreen *), 0x004f5e60) // 0x4f5292
#define CFortYardScreen_RenderHUDAndResourceMeters RE_FUNC(void (__attribute__((thiscall)) *)(CFortYardScreen *), 0x004f75e0) // 0x4f525e
#define CFortYardScreen_InitDefaultProtoFortress   RE_FUNC(void (__attribute__((thiscall)) *)(CFortYardScreen *), 0x004f7c80) // 0x4f5243
#define CFortYardScreen_RecalculateResourceAllocations RE_FUNC(void (__attribute__((thiscall)) *)(CFortYardScreen *), 0x004f84e0) // 0x4f5265
#define Stratosphere_ClearScreenBuffers RE_FUNC(void (__cdecl *)(void), 0x004267f0) // 0x4f52d8; head PUSH/MOV EAX,[0x5fe230], RET 0
#define CRT_unlink crt_remove  // M124i bridge (was RE_FUNC at 0x005287b0)  // // PUSH 0x56c66c + ADD ESP,4 at 0x4f52e7

#ifdef STRAT_STANDALONE
// ---- M128-fix-7 (session 315): 0x00426e60, the one-shot "leave mission" frame handler ----
// check_hooks.py rule (a) rejects a hook at 0x00426e60 (LAB_ sub-block, no functions.tsv
// entry) and extra_entries.tsv is owner-only, so the PROXY build keeps storing the ORIGINAL
// VA at the site below (the 1998 code runs = A/B) while the STANDALONE exe gets this body.
// Asm read this session: `asm.py 0x00426e60` dump, 0x00426e60..0x00427078 RET. Convention:
// cdecl(void) - SUB ESP,0x64; PUSH EBX/ESI ... POP ESI / POP EBX / ADD ESP,0x64 / RET @00427062-78.
// Installed by FortYardScreen_UpdateAndRender case 0 (0x4f52f1); its own tail (0042706a)
// installs 0x0050a170, rebuilt as MenuFrameStep_Init in d3dapp.cpp (same milestone). The
// forward declaration sits at GLOBAL scope above (before `namespace {`): declaring it here
// would make the &-reference at the site below bind to a TU-local anonymous-namespace symbol.

#ifndef Sound_StopFade
#define Sound_StopFade                   RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00520d00) // msound.cpp:427 thiscall(this, pStreamSlot) RET 4
#endif
#ifndef Explore_ShutdownGameWorld
#define Explore_ShutdownGameWorld        RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x004acac0) // explore.cpp:4996, cdecl RET 0
#endif
#ifndef CFontManager_Destruct
#define CFontManager_Destruct            RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ff100) // font.cpp:1092, RET 0
#endif
#ifndef CFortYardScreen_Dtor
#define CFortYardScreen_Dtor             RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004f5830) // screens.cpp:479, RET 0
#endif
#ifndef CDaveArchive_FreeAllLoadedChunks
#define CDaveArchive_FreeAllLoadedChunks RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004fe570) // font.cpp:619, RET 0
#endif
#ifndef CFogTableManager_SetFogParametersIfChanged
#define CFogTableManager_SetFogParametersIfChanged RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, float, float), 0x004d4e30) // explore_render.cpp:2269, RET 0xc
#endif

// menu.cpp deliberately does NOT include ddraw.h (it keeps its own forward decls of the
// surface interfaces in an anonymous namespace; the real header collides - seen this
// session). Local 100-byte POD for the DDBLTFX frame slot: the original writes ONLY +0x00
// (dwSize = 0x64) and +0x50 (= 0). The flag values are DDBLT_WAIT (0x01000000,
// ddraw.h:228) | DDBLT_COLORFILL (0x00000400, ddraw.h:214) - hex 0x1000400 as pushed.
typedef struct { uint32_t dwSize; uint8_t rest[0x60]; } MissionDDBLTFX100;
static_assert(sizeof(MissionDDBLTFX100) == 0x64, "DDBLTFX size 0x64");

// CALL [ECX+0x14] = vtable slot 5 of the object at [0x005fe230] (IDirectDrawSurface3:
// AddAttachedSurface 0, AddOverlayDirtyRect 1, then Blt at index 5 = +0x14; same slot and
// spelling as d3dapp.cpp's Surf_Blt_t calls @0x00426877/0x004270ae).
typedef int (__attribute__((stdcall)) *MissionBltSlot5_t)(void *, RECT *, void *, RECT *, uint32_t, MissionDDBLTFX100 *);

void MissionFrameHandler_ReturnToMenu(void)
{
    g_GameMode_5ba2dc = 3;                                         // 00426e69 C6 05 DCA25B00,3
    if (g_pSoftwareCursorManager != NULL)                          // 00426e60/73/76 (ECX read at entry)
        CSoftwareCursorManager_SetActiveCursorSprite(
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4); // 00426e78-7e

    // The SUB ESP,0x64 local (LEA EDX,[ESP+0x8] @00426e88) is the DDBLTFX for both Blts:
    // the original writes ONLY +0x00 = 0x64 (dwSize, 00426e93) and +0x50 = 0 (00426e9b);
    // the rest is stack residue. It is zero-filled here (project rule: never mimic an
    // uninitialised local); with DDBLT_COLORFILL only dwFillColor (+0x50) is read.
    MissionDDBLTFX100 fx;
    memset(&fx, 0, sizeof fx);                     // covers the +0x50 = 0 store (00426e9b)
    fx.dwSize = 0x64;                              // 00426e93

    // First fill (00426e83-0a8): back buffer read WITHOUT NULL test (00426e9f MOV ECX,[EAX]
    // faults if the surface is gone - kept). flags 0x1000400 = DDBLT_WAIT|DDBLT_COLORFILL
    // (ddraw.h:214/228, values seen this session); result ignored (no retry loop here,
    // unlike Stratosphere_ClearScreenBuffers 0x004267f0).
    void *surf = (void *)g_pBackBuffer_5fe230;
    ((MissionBltSlot5_t *)(*(void ***)surf))[5](
        surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u /* DDBLT_WAIT | DDBLT_COLORFILL */, &fx);

    PresentBackBuffer(1);                                          // 00426eab-eb0 MOV ECX,1 / CALL 0x00425530 (D3D_Present, macro menu.cpp:2150)

    // Second fill (00426eb5-0ece): surface global RE-READ, same fx / same slot.
    surf = (void *)g_pBackBuffer_5fe230;                           // 00426eb5
    ((MissionBltSlot5_t *)(*(void ***)surf))[5](
        surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u /* DDBLT_WAIT | DDBLT_COLORFILL */, &fx);

    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408); // 00426ed1-ef (ECX re-read @00426ee1)
    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60); // 00426ee1-f6
    Explore_ShutdownGameWorld();                                   // 00426ef1 CALL 0x004acac0

    // 00426ef6-f15: MenuEngine. The double CMP (00426efb / 00426f01) is the original's own
    // redundant re-test (EBX=0); the store 0 happens only when the OUTER test passed
    // (00426efd JZ 00426f1b skips call AND store).
    if (g_pMenuEngine_5bda78 != NULL) {
        MenuEngine *eng = (MenuEngine *)g_pMenuEngine_5bda78;      // 00426eff MOV ESI,EAX
        if (eng != NULL) {                                         // 00426f01 (always true here)
            MenuEngine_Destruct(eng);                              // 00426f07 CALL 0x004e9f10
            Mem_Free(eng);                                         // 00426f0d CALL 0x00523220 / ADD ESP,4
        }
        g_pMenuEngine_5bda78 = NULL;                               // 00426f15
    }

    if (g_pFontManager_5b7e50 != NULL) {                           // 00426f1b-f35 (same shape)
        void *fm = g_pFontManager_5b7e50;                          // 00426f25 (CMP@00426f21 kept)
        if (fm != NULL) {
            CFontManager_Destruct(fm);                             // 00426f27 CALL 0x004ff100
            Mem_Free(fm);                                          // 00426f2d
        }
        g_pFontManager_5b7e50 = NULL;                              // 00426f35
    }
    if (g_pCursorGallery_5b78dc != NULL) {                         // 00426f3b-f55
        CMouseCursorGallery *cg = (CMouseCursorGallery *)g_pCursorGallery_5b78dc; // CMP 00426f41 kept
        if (cg != NULL) {
            CursorGallery_Destruct(cg);                            // 00426f47 CALL 0x004e6e60
            Mem_Free(cg);                                          // 00426f4d
        }
        g_pCursorGallery_5b78dc = NULL;                            // 00426f55
    }
    if (g_pGameModeState_5b78d0 != NULL) {                         // 00426f5b-f75
        void *ms = g_pGameModeState_5b78d0;                        // CMP 00426f61 kept
        if (ms != NULL) {
            CFortYardScreen_Dtor(ms);                              // 00426f67 CALL 0x004f5830
            Mem_Free(ms);                                          // 00426f6d
        }
        g_pGameModeState_5b78d0 = NULL;                            // 00426f75
    }
    if (g_pModalDialog_5b9a18 != NULL) {                           // 00426f7b-8b: vtable slot 0
        void *dlg = g_pModalDialog_5b9a18;                         // = the class' scalar deleting
        ((void (__attribute__((thiscall)) *)(void *, int32_t))     // dtor: PUSH 1, CALL [EAX]
            (*(void **)dlg))(dlg, 1);                              // (this in ECX, RET 4, no ADD)
        g_pModalDialog_5b9a18 = NULL;
    }

    // 00426f91-00427036: 17 CDaveArchive_FreeAllLoadedChunks (0x004fe570), ECX = the static
    // archive OBJECTS at the immediates (order kept from the asm:
    // 5b9b80, 5b9a40, 5b7a90, 5b8870, 5b8728, 5bc208, 5b8040, 5b8180, 5ba198, 5bb2b8,
    // 5b7cf8, 5bbf70, 5bc0b0, 5bb410, 5b76f0, 5b85e0, 5bc350).
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9b80);
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive_5b9a40);
    CDaveArchive_FreeAllLoadedChunks(g_p_5b7a90);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuArchive_5b8870);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuBgArchive_5b8728);
    CDaveArchive_FreeAllLoadedChunks(g_chronicleArchive);
    CDaveArchive_FreeAllLoadedChunks(g_yardArchive);
    CDaveArchive_FreeAllLoadedChunks(g_yardMetersArchive);
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)ARCHIVE_5ba198);
    CDaveArchive_FreeAllLoadedChunks(g_daveArchive);               // 0x005bb2b8
    CDaveArchive_FreeAllLoadedChunks(kSetupScreenArchive);         // 0x005b7cf8
    CDaveArchive_FreeAllLoadedChunks(g_unitArt1Archive);           // 0x005bbf70
    CDaveArchive_FreeAllLoadedChunks(g_unitArt2Archive);           // 0x005bc0b0
    CDaveArchive_FreeAllLoadedChunks(g_libraryArchive);            // 0x005bb410
    CDaveArchive_FreeAllLoadedChunks(kStatsScreenArchive);         // 0x005b76f0
    CDaveArchive_FreeAllLoadedChunks((void *)(uintptr_t)g_pMenuButtonArchive_5b85e0);
    CDaveArchive_FreeAllLoadedChunks(g_chronicleImageArchive);     // 0x005bc350

    // 0042703b-51: ground fog reset: this = static CFogTableManager at 0x005be600, args
    // (mode = [0x00574a6c], -2.0f, -2.0f) - the 0xbf800000 pushes are float -2.0 bit patterns.
    CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600,
                                               g_fogModeDefault, -2.0f, -2.0f);

    g_bMultiplayerMode_5b8868 = 0;                                 // 00427056
    g_mainMenuSel_5bd504 = 0;                                      // 0042705c
    g_GameMode_5ba2dc = 4;                                         // 00427063
    g_frameHandler_5b89b0 = (void *)&MenuFrameStep_Init;           // 0042706a: original stored 0x0050a170
}

// ---- M127g-3 (session 343): the three LAB_ frame-step entries of the merged 0x004260a0.. ----
// Same rule as MissionFrameHandler_ReturnToMenu above: Ghidra has no function entry at these
// VAs (fnctx: "not a function entry") and check_hooks rule (a) rejects a hook there, so the
// PROXY build keeps storing the original VAs (the 1998 code runs = A/B) while the STANDALONE
// exe calls these bodies. Asm read IN FULL this session: decomp/strat_all.asm lines
// 51070-51165 (0x00426580..0x00426686 RET), 51166-51269 (0x004266c0..0x004267eb RET) and
// 51385-51478 (0x00426970..0x00426aa0 RET). Conventions:
//   0x00426580: cdecl(void); SUB ESP,0x1e0 / PUSH ESI / POP ESI / ADD ESP,0x1e0 / RET. The
//     IAT slot [0x006006cc] (= DestroyWindow, net_opcodes.cpp:1783) is pre-loaded to ESI at
//     00426592 and called with PUSH [0x005fd480] (g_D3DAppHwnd), no caller cleanup.
//   0x004266c0 / 0x00426970: cdecl(void); SUB ESP,0x64 (DDBLTFX; the original writes ONLY
//     +0x00 = 0x64 and +0x50 = 0, rest stack residue - zero-filled here per project rule)
//     / PUSH ESI / POP ESI / ADD ESP,0x64 / RET. Their three retry loops (Blt vtable slot
//     [ECX+0x14] x8, D3D_Present x8, Blt x8; ESI=MOV 8 then DEC/TEST/JG) are byte-identical
//     in both bodies and to Stratosphere_ClearScreenBuffers 0x004267f0 (d3dapp.cpp).
// Callee ABIs (all are RE_REPLACE hooks; the standalone calls go through the generated
// pointer names): 0x004d0350 Render_MasterFrameUpdate = stdcall(uint32_t), RET 4 at
// 0x004d0980 - renderqueue.cpp:2893 states its single caller 0x0042660f IS inside
// Menu_FrameStep_00426580; the ECX/EDX loads at 00426604/60c follow the PUSH and are
// register residue for that callee. 0x004c6800 = fastcall(const char *filename)
// (savegame.h:539; ECX = 0x005749d8 = g_szCurrentSaveFilename at 004265d4).
// 0x004e4940 = Mission_Restart, cdecl(void) (menu.cpp:410: the MOV ECX,[0x00574b40] at
// 004265e6 is only the TEST operand of the gate). 0x00422a50 D3DApp_AddDirtyRects =
// fastcall(n ECX, rects EDX, flags stack) RET 4 (d3dapp.cpp:9126). 0x00422c90
// D3DApp_GetLastErrorString = cdecl(void) -> const char * (0x005fd160). 0x00425cb0 =
// cdecl(fmt, ...) (ADD ESP sites). 0x00425b00 App_Shutdown cdecl(void). 0x004e2530 /
// 0x0041c990 / 0x0041ce00 / 0x00520d00 / 0x004acac0 / 0x00403f60: same spellings as the
// MissionFrameHandler_ReturnToMenu body above. Strings read from .rdata this session:
// 0x00545534 "RenderScene failed.\n", 0x005454f8 "Rendering has failed too many times.
//  Aborting execution.\n", 0x005453a4 "%s".

#ifndef Stratosphere_FatalErrorBox
#define Stratosphere_FatalErrorBox   RE_FUNC(void (__attribute__((cdecl)) *)(const char *, ...), 0x00425cb0) // d3dapp.cpp:13548 hook
#endif
#ifndef App_Shutdown
#define App_Shutdown                 RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00425b00)              // d3dapp.cpp:13649 hook
#endif
#ifndef D3DApp_GetLastErrorString
#define D3DApp_GetLastErrorString    RE_FUNC(const char *(__attribute__((cdecl)) *)(void), 0x00422c90)       // d3dapp.cpp:9166 hook (RET 0)
#endif
#ifndef D3DApp_AddDirtyRects
#define D3DApp_AddDirtyRects         RE_FUNC(int32_t (__attribute__((fastcall)) *)(uint32_t, void *, int32_t), 0x00422a50) // ECX/EDX/stack, RET 4 (d3dapp.cpp:9156)
#endif
#ifndef Render_MasterFrameUpdate
#define Render_MasterFrameUpdate     RE_FUNC(int32_t (__attribute__((stdcall)) *)(uint32_t), 0x004d0350)      // RET 4 (renderqueue.cpp:3263); EAX tested at 00426614
#endif
#ifndef SaveGame_LoadGameAndSwitchLevelIfNeeded
#define SaveGame_LoadGameAndSwitchLevelIfNeeded RE_FUNC(uint8_t (__attribute__((fastcall)) *)(const char *), 0x004c6800) // ECX = filename (savegame.cpp:1375 hook)
#endif
#ifndef CNetWorldSyncManager_SetCallbacks
#define CNetWorldSyncManager_SetCallbacks RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *, void *, void *), 0x0041c990) // d3dapp.cpp:4624 hook (original RET 0x10)
#endif
#ifndef Stratosphere_TeardownGameSubsystems
#define Stratosphere_TeardownGameSubsystems RE_FUNC(void (__attribute__((cdecl)) *)(void), 0x00427080)       // d3dapp.cpp:12890 hook
#endif

#define kStrFmtError_5453a4          ((const char *)(uintptr_t)0x005453a4u) // "%s"
#define kStrRenderTooMany_5454f8     ((const char *)(uintptr_t)0x005454f8u) // "Rendering has failed too many times.  Aborting execution.\n"
#define kStrRenderSceneFailed_545534 ((const char *)(uintptr_t)0x00545534u) // "RenderScene failed.\n"

// 0x00426580: the mission-in-play frame step (entry into the 0x004260a0 merged body;
// installed by code at 0x00426557, not rebuilt - that store still writes the raw VA, see
// the note in logs/maya_progress.md). Guard object = *g_p_5749b8 (+0xf20 render-active,
// +0xf1c, +0xf08 - field meanings NOT checked this session, offsets only as read).
extern "C" void Menu_FrameStep_00426580(void)
{
    uint8_t dirtyBuf[0x1e0];                                   // 00426585 SUB ESP,0x1e0
    uint8_t *app = (uint8_t *)(uintptr_t)*g_p_5749b8;          // 00426580 MOV EAX,[0x005749b8]
    if (*(int32_t *)(app + 0xf20) == 0) goto lab_0042666e;     // 0042658b-9a
    if (*(int32_t *)(app + 0xf1c) != 0) goto lab_0042666e;     // 004265a0-a8
    if (*(int32_t *)(app + 0xf08) != 0) goto lab_0042666e;     // 004265ae-b6
    if (g_AppShouldExit != 0) goto lab_0042666e;               // 004265bc-c4 (0x00574998)
    if (g_SkipInitialScriptSlice_574b3c != 0) {                // 004265ca-d2
        // 004265d4 MOV ECX,0x005749d8 / CALL 0x004c6800 / RET (result not tested)
        (void)SaveGame_LoadGameAndSwitchLevelIfNeeded(g_szCurrentSaveFilename);
        return;
    }
    if (g_574b40 != 0) {                                       // 004265e6-ee (F5 restart flag)
        Mission_Restart();                                     // 004265f0 CALL 0x004e4940 (cdecl void)
        app = (uint8_t *)(uintptr_t)*g_p_5749b8;               // 004265f5 re-read
    }
    if (*(int32_t *)(app + 0xf20) != 0) {                      // 004265fa-602 JZ 0x00426647
        // 00426604-0f: PUSH &dirtyBuf is the ONE stack arg (stdcall RET 4); the EDX/ECX
        // loads are residue. Return value tested at 00426614.
        int32_t r = Render_MasterFrameUpdate((uint32_t)(uintptr_t)dirtyBuf);
        if (r != 0) {                                          // 00426616 JNZ 0x00426687
            // 00426687-92: PUSH 1 / LEA EDX,[ESP+8] (= dirtyBuf) / MOV ECX,1 / CALL.
            if (D3DApp_AddDirtyRects(1, dirtyBuf, 1) != 0) {   // 00426697-99 JNZ 0x004266b3
                PresentBackBuffer(0);                          // 004266b3-5 XOR ECX,ECX / CALL 0x00425530
                goto lab_00426647;                             // 004266ba
            }
            // 0042669b-ae: GetLastErrorString -> PUSH EAX / PUSH "%s" / FatalErrorBox / ADD ESP,8
            Stratosphere_FatalErrorBox(kStrFmtError_5453a4, D3DApp_GetLastErrorString());
            goto lab_00426625;
        }
        Stratosphere_FatalErrorBox(kStrRenderSceneFailed_545534); // 00426618-22 PUSH/CALL/ADD ESP,4
    lab_00426625:
        // 00426625-33: MOV/INC/CMP/MOV/JNZ - store BEFORE the branch, then == 3 test.
        int32_t n = g_StartupZero_574a58 + 1;
        g_StartupZero_574a58 = n;
        if (n == 3) {                                          // 00426633 JNZ 0x00426647
            Stratosphere_FatalErrorBox(kStrRenderTooMany_5454f8); // 00426635-3f
            App_Shutdown();                                    // 00426642 CALL 0x00425b00
        }
    }
lab_00426647:
    if (g_bInstantEndTrigger_574b80 != 0) {                    // 00426647-4e (0x00574b80)
        if (g_DWord_544ea8 != 0) {                             // 00426650-57
            g_frameHandler_5b89b0 = (void *)&Menu_FrameStep_004266c0; // 00426659: original stored raw 0x004266c0
        } else {
            DestroyWindow(g_D3DAppHwnd);                       // 00426665-6c CALL ESI (IAT 0x006006cc)
        }
    }
lab_0042666e:
    if (RE_GLOBAL(int32_t, 0x00574b8c) != 0)                   // 0042666e-75 (unnamed global, bss.c:1155)
        DestroyWindow(g_D3DAppHwnd);                           // 00426677-7d CALL ESI
}                                                              // 0042667f-86 POP ESI / ADD ESP,0x1e0 / RET
// M142l-6 (session 573): hook added - extra_entries.tsv now carries this gap LAB, so
// check_hooks rule (a) accepts it; the M127g-3 "proxy keeps 1998 code" rule is retired.
RE_REPLACE_SIG(0x00426580, Menu_FrameStep_00426580, "menu", "a1b8495700");

// 0x004266c0: quit-to-menu one-shot (installed by OptionsWidget_Callback_004e7c40 above and
// by net_opcodes.cpp 0x0040e437). Teardown tail: MenuFrameStep_Init, g_GameMode 4.
extern "C" void Menu_FrameStep_004266c0(void)
{
    MissionDDBLTFX100 fx;                                      // 004266c5 SUB ESP,0x64
    memset(&fx, 0, sizeof fx);                                 // +0x50 = 0 (004266e0); rest residue
    fx.dwSize = 0x64;                                          // 004266d8
    void *surf = (void *)g_pBackBuffer_5fe230;                 // 004266c0 (entry read)
    g_GameMode_5ba2dc = 9;                                     // 004266cb (before the NULL test)
    if (surf != NULL) {                                        // 004266c8-d2 JZ 0x0042675a
        int tries = 8;                                         // 004266e8
        for (;;) {                                             // first attempt uses the entry surface
            if (((MissionBltSlot5_t *)(*(void ***)surf))[5](   // 004266f4-0a CALL [ECX+0x14]
                    surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u, &fx) == 0)
                break;                                         // 0042670d-0f
            if (--tries <= 0) break;                           // 00426711-14 DEC/TEST/JG
            surf = (void *)g_pBackBuffer_5fe230;               // 004266ef re-read on retry only
        }
        tries = 8;                                             // 00426716
        for (;;) {
            if (PresentBackBuffer(1) != 0) break;              // 0042671b-27 (success = NONZERO)
            if (--tries <= 0) break;                           // 00426729-2c
        }
        tries = 8;                                             // 0042672e
        for (;;) {
            surf = (void *)g_pBackBuffer_5fe230;               // 00426733 re-read EVERY attempt
            if (((MissionBltSlot5_t *)(*(void ***)surf))[5](   // 0042673c-4e CALL [ECX+0x14]
                    surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u, &fx) == 0)
                break;                                         // 00426751-53
            if (--tries <= 0) break;                           // 00426755-58
        }
    }
    if (g_pSoftwareCursorManager != NULL) {                    // 0042675a-61
        *(int32_t *)((char *)g_pSoftwareCursorManager + 0x54) = 1; // 00426763 (field meaning NOT checked - offset only)
        CSoftwareCursorManager_SetActiveCursorSprite(          // 0042676a-76 (cursor.cpp:897 hook)
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4);
    }
    if (g_NetSession_574644 != NULL) {                         // 0042677b-83
        CNetWorldSyncManager_SetCallbacks(g_NetSession_574644, // 00426785-8d PUSH 0 x4
            NULL, NULL, NULL, NULL);
        if (g_missionStateFlag1_574b1c != 0) {                 // 00426792-99
            RE_FUNC(void (__attribute__((fastcall)) *)(void **, int32_t), 0x0041ce00)(
                (void **)&g_NetSession_574644, 0);             // 0042679b-a2 XOR EDX / ECX = slot ADDRESS
        }
    }
    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408); // 004267a7-ad PUSH 0x5bb408 (slot addr)
    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60); // 004267b7-bd (ECX re-read)
    Explore_ShutdownGameWorld();                               // 004267c7 CALL 0x004acac0
    g_mainMenuSel_5bd504 = 7;                                  // 004267cc
    g_frameHandler_5b89b0 = (void *)&MenuFrameStep_Init;       // 004267d6: original stored 0x0050a170
    g_GameMode_5ba2dc = 4;                                     // 004267e0
}                                                              // 004267e7-eb POP ESI / ADD ESP,0x64 / RET
RE_REPLACE_SIG(0x004266c0, Menu_FrameStep_004266c0, "menu", "a130e25f00"); // M142l-6 (session 573), see the note at 0x00426580

// 0x00426970: the "quit to desktop/menu" frame step (installed by
// OptionsWidget_Callback_0x004e7bf0 above). Identical clear/teardown middle to
// Menu_FrameStep_004266c0; the tail differs (asm 00426a7c-0a2): mode 9, handler
// 0x00403f60 (NullSub_00403f60, hooked), then Stratosphere_TeardownGameSubsystems.
extern "C" void Menu_FrameStep_00426970(void)
{
    MissionDDBLTFX100 fx;                                      // 00426975 SUB ESP,0x64
    memset(&fx, 0, sizeof fx);                                 // +0x50 = 0 (00426990); rest residue
    fx.dwSize = 0x64;                                          // 00426988
    void *surf = (void *)g_pBackBuffer_5fe230;                 // 00426970 (entry read)
    g_GameMode_5ba2dc = 9;                                     // 0042697b (before the NULL test)
    if (surf != NULL) {                                        // 00426978-82 JZ 0x00426a0a
        int tries = 8;                                         // 00426998
        for (;;) {                                             // first attempt uses the entry surface
            if (((MissionBltSlot5_t *)(*(void ***)surf))[5](   // 004269a4-0a CALL [ECX+0x14]
                    surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u, &fx) == 0)
                break;                                         // 004269bd-bf
            if (--tries <= 0) break;                           // 004269c1-c4 DEC/TEST/JG
            surf = (void *)g_pBackBuffer_5fe230;               // 0042699f re-read on retry only
        }
        tries = 8;                                             // 004269c6
        for (;;) {
            if (PresentBackBuffer(1) != 0) break;              // 004269cb-d7 (success = NONZERO)
            if (--tries <= 0) break;                           // 004269d9-dc
        }
        tries = 8;                                             // 004269de
        for (;;) {
            surf = (void *)g_pBackBuffer_5fe230;               // 004269e3 re-read EVERY attempt
            if (((MissionBltSlot5_t *)(*(void ***)surf))[5](   // 004269ec-0fe CALL [ECX+0x14]
                    surf, g_pScreenRect_5b9e60, NULL, NULL, 0x1000400u, &fx) == 0)
                break;                                         // 00426a01-03
            if (--tries <= 0) break;                           // 00426a05-08
        }
    }
    if (g_pSoftwareCursorManager != NULL) {                    // 00426a0f-11
        *(int32_t *)((char *)g_pSoftwareCursorManager + 0x54) = 1; // 00426a13 (offset only, meaning NOT checked)
        CSoftwareCursorManager_SetActiveCursorSprite(          // 00426a1a-26
            g_pSoftwareCursorManager, g_pCursorSpriteStyle3_5b7cf4);
    }
    if (g_NetSession_574644 != NULL) {                         // 00426a2b-33
        CNetWorldSyncManager_SetCallbacks(g_NetSession_574644, // 00426a35-3d PUSH 0 x4
            NULL, NULL, NULL, NULL);
        if (g_missionStateFlag1_574b1c != 0) {                 // 00426a42-49
            RE_FUNC(void (__attribute__((fastcall)) *)(void **, int32_t), 0x0041ce00)(
                (void **)&g_NetSession_574644, 0);             // 00426a4b-52 XOR EDX / ECX = slot ADDRESS
        }
    }
    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408); // 00426a57-5d PUSH 0x5bb408 (slot addr)
    Sound_StopFade(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60); // 00426a67-6d (ECX re-read)
    Explore_ShutdownGameWorld();                               // 00426a77 CALL 0x004acac0
    g_mainMenuSel_5bd504 = 7;                                  // 00426a7c
    g_GameMode_5ba2dc = 9;                                     // 00426a86 (again)
    g_frameHandler_5b89b0 = RE_FUNC(void *, 0x00403f60);       // 00426a8d: NullSub_00403f60 (hooked; generated name)
    Stratosphere_TeardownGameSubsystems();                     // 00426a97 CALL 0x00427080
}                                                              // 00426a9c-0aa0 POP ESI / ADD ESP,0x64 / RET
#endif // STRAT_STANDALONE

// 0x004f5220: FortYardScreen_UpdateAndRender (sig 568bf10fbe = PUSH ESI /
// MOV ESI,ECX / MOVSX). thiscall(ECX = CFortYardScreen*), RET 0. Jump table
// [EAX*4+0x4f530c] after CMP EAX,3 / JA: negative and >3 states are no-ops
// (0x4f530a). case 3 only zeroes state (0x4f52cd RETs - it does NOT fall into
// case 0's body; the table entry for 0 points at 0x4f52d3).
void __attribute__((thiscall)) FortYardScreen_UpdateAndRender(CFortYardScreen *self)
{
    switch ((int)self->m_activeState) {
    case 0:                                       // 0x4f52d3..0x4f5305 (leave-to-menu teardown)
        Tooltip_DestroyHover();                   // 0x4f52d3 (0x004e90a0, rebuilt menu.cpp:2516)
        Stratosphere_ClearScreenBuffers();        // 0x4f52d8
        CRT_unlink(kStrWinss_56c66c);     // "winss" save temp (bytes read from Ghidra this session)
        g_MeshDetailFlag_558e88 = 1;              // 0x4f52ea
#ifdef STRAT_STANDALONE
        g_frameHandler_5b89b0 = (void *)&MissionFrameHandler_ReturnToMenu; // 0x4f52f1: 0x00426e60 has no hook (LAB_), body rebuilt above (M128-fix-7)
#else
        g_frameHandler_5b89b0 = RE_FUNC(void *, 0x00426e60); // 0x4f52f1 (mission frame handler, RE_NOTES g_frameHandler)
#endif
        g_mainMenuSel_5bd504 = 0;                 // 0x4f52fb
        ResetAllMainMenuButtons();                // 0x4f5305 (0x00509f80, menu.cpp:2259)
        return;
    case 1:                                       // 0x4f5237..0x4f52b5 (in-game fort page)
        if (self->m_stateStep == 0)
            CFortYardScreen_InitDefaultProtoFortress(self);  // 0x4f5243
        self->m_stateStep++;                      // 0x4f5248-0x4f5254 (INC + store)
        if (self->m_isTestDriving == 0) {         // 0x4f525a
            CFortYardScreen_RenderHUDAndResourceMeters(self);      // 0x4f525e
            CFortYardScreen_RecalculateResourceAllocations(self);  // 0x4f5265
            CFortYardScreen_HitTestMaskAtCursor(self,
                g_CursorX_5b7874, g_CursorY_5b7878);       // 0x4f5279 (x,y per push order)
        }
        // modal gate on the POST-increment count (0x4f5287 re-reads the slot)
        // 1128 r2_s0231 #2 FIXED: 0x004f5287 CMP [ESI+0x170],6 / 0x004f528e JBE is
        // UNSIGNED (a negative count is > 6 there); cast like the siblings in
        // screens.cpp:791/1409.
        if (g_pModalDialog_5b9a18 == 0 && (uint32_t)self->m_stateStep > 6u)
            CFortYardScreen_ProcessInputAndActions(self);          // 0x4f5292
        if (self->m_fortPointsCurrent != self->m_fortPointsTarget) // 0x4f5297-0x4f52a7
            self->m_isModified = 1;
        self->m_fortPointsTarget = self->m_fortPointsCurrent;      // 0x4f52ae
        return;                                                   // 0x4f52b4
    case 2:                                       // 0x4f52b6 (file dialog over the page)
        CFileDialogScreen_UpdateAndRender(g_pFileDialog);          // MOV ECX,[0x5b7a80]; CALL 0x5059a0
        g_MenuEngineFlag_5b7be0 = 1;              // 0x4f52c1
        return;
    case 3:                                       // 0x4f52cd
        self->m_activeState = 0;
        return;
    default:                                      // JA tail 0x4f530a
        return;
    }
}
RE_REPLACE_SIG(0x004f5220, FortYardScreen_UpdateAndRender, "menu", "568bf10fbe");

// ============================================================================
// I32 chunk 1 (session 100): M047_reply.txt 0x005086b0..0x00509120 -> this TU.
// The file-dialog overwrite-confirm mode (Init/StepTransition/Render/ProcessInput
// + FreePointerIfNonNull) and the main-menu background CMainMenuBackground
// (Construct/Destruct/ResetState/SnapCloudToBottom/SetCloudY/
// RenderScrollingClouds/UpdateAndRenderTitleLogoAnim). All twelve bodies written
// from the asm 0x005086b0..0x005092df in decomp/strat_all.asm read in full THIS
// session (sed slices 342330-342460, 342457-342575, 342576-342695,
// 342695-342830, 342926-343160, 343161-343290). Deviations from the reply that
// the asm forced:
//  - Init's FPU chain (re-traced op by op THIS session): the eight iris floats
//    are NOT the symmetric +/-half pairs the reply claims. Actual: 5c=halfW-left,
//    60=halfH-(halfW-left), 64=halfH-top, 68=halfH+(halfH-top), 6c=bottom-halfH,
//    70=(right-halfW)-(bottom-halfH), 74=halfW, 78=right (stores 0x508772-0x508788).
//    The animate branch (only reachable with a negative openTransitionStep, which
//    this Init never produces) does 60-=5c, 68+=64, 70-=6c, 78+=74
//    (0x508924-0x508948) - reproduced verbatim.
//  - FreePointerIfNonNull: NO guard on pp itself (only *pp is tested, 0x508ce6),
//    but it DOES store NULL (0x508cf2) - the audit fix in the reply was right,
//    and dialogs.cpp:791's "leaves it dangling" comment is stale.
//  - Mouse-manager calls take ECX = the immediate 0x005b9cdc (MOV ECX,0x5b9cdc
//    at 0x508b23/0x508b6d/0x508fc0), not *0x5b9cdc.
//  - The pActiveHoverSprite stores in ProcessInput cases 7/8 are UNCONDITIONAL
//    (0x508b59/0x508baa sit on both the click and the no-click paths).
//  - The cloud-scroll wrap fires only on an EXACT float equality test
//    (0x5090f7 FILD w; 0x5090fd FLD ST1; 0x5090ff FCOMPP; 0x509106 TEST AH,0x41
//    / JNZ skips the zero store), not the "scroll > w" Ghidra had decompiled.
//  - ProcessInput does NOT free the +0x54 string itself (it is freed in Init) and
//    calls the already-hooked CFileDialogScreen_ExecuteFileSave (0x00508370)
//    rather than inlining its semantics (Ghidra STEP-4 correction #5).
// ============================================================================

// ---- new globals for this chunk (all VAs seen in the asm slices above) ----
#define g_pMenuBgArchive_5b8728     ((uint32_t)0x005b8728)           // menu background archive path
                                      // string; its ADDRESS is pushed (0x508ecd/0x508eda/0x508eee)

// ---- new original callees (conventions from the asm above, THIS session) ----
// CSpriteSurface_BlitTransparentTo (0x00503550, thiscall, RET 4 - sites
// 0x5089fd/0x508bf4/0x508c47) already comes from menu_widgets.h:514; do not redefine it.
#define CDirtyRectTracker_RestoreDirtyRectsFromSurface RE_FUNC(void (__thiscall *)(void *, void *, uint8_t), 0x004fee80) // RET 8 (0x5089da PUSH page, 0x5089db PUSH surf; ECX = [self+0x114])
#define CAnimatedSprite_SetFrameIndex    RE_FUNC(void (__thiscall *)(CAnimatedSprite *, int), 0x00503e30)   // RET 4 (0x509141)
#define CAnimatedSprite_BlitCurrentFrame RE_FUNC(void (__thiscall *)(CAnimatedSprite *, void *), 0x00503ae0) // RET 4 (0x50914d)
#define CFileDialogScreen_ExecuteFileSave RE_FUNC(void (__thiscall *)(void *), 0x00508370) // RET 0 (0x508ba1); rebuilt in dialogs.cpp (canonical name)
#define CSubMenuPopup_Construct          RE_FUNC(void *(__thiscall *)(void *, int), 0x0050b520) // RET 4, returns this (0x5092c2/0x5092c7)
#define CRT_clock crt_clock  // M124i bridge (was RE_FUNC at 0x0052a020)  // // time(); 0x509170/0x5091b2/0x5091c5/0x509209/0x509231/0x50926e

// ---- the object CFileDialogOverwriteConfirm_* acts on ----
// Everything this chunk touches maps 1:1 onto the CFileDialogScreen layout
// (dialogs.cpp:575): state +0x40, mode +0x41, the two prompt strings +0x50/+0x54,
// the iris float block +0x5c..+0x78, currentHitCode +0x7c, rect_84, pTextEdit
// +0x104 (its +0x18 text), pDirtyRectTracker +0x114, the embedded sprite_154 /
// sprite_190, pActiveHoverSprite +0x4d8 and the OK-button sprites +0x4e4/+0x4e8;
// and 0x00508ac0 CALLs 0x00508370 (CFileDialogScreen_ExecuteFileSave, already
// hooked in dialogs.cpp) with ECX = self. Same class, overwrite-confirm use.
// This TU keeps its own view named after the reply (MenuEngine* precedent here,
// CFileDialogScreen* precedent in dialogs.cpp); no allocation uses this view.
#pragma pack(push, 1)
struct CTextEditStringView {            // *0x5087aa: the pTextEdit object, +0x18 text
    uint8_t pad_00[0x18];
    char   *pString;                    // +0x18
};
static_assert(offsetof(CTextEditStringView, pString) == 0x18, "textedit 18");

struct CFileDialogOverwriteConfirm {    // view over the CFileDialogScreen in confirm mode
    int32_t  openTransitionStep;        // +0x00 (INC + CMP 1/JL at 0x5088ac)
    int32_t  redrawCount;               // +0x04
    int8_t   pad_08[0x38 - 0x08];
    int32_t  screenOffsetX;             // +0x38 (draw at +320, 0x508a63/0x508a91)
    int32_t  screenOffsetY;             // +0x3c (draw at +220/+250, 0x508a5d/0x508a89)
    uint8_t  state_40;                  // +0x40 (set 6/8/3; dialogs.cpp "state")
    uint8_t  mode_41;                   // +0x41 (== 1 at 0x508b7b before the save; dialogs.cpp "mode")
    uint8_t  pad_42[0x50 - 0x42];
    char    *promptTitle_50;            // +0x50 (dialogs.cpp callback_50; drawn 0x508a23/0x508a6a)
    char    *promptText_54;             // +0x54 (heap; freed+NULLed 0x50878b, rebuilt 0x5087c5)
    uint8_t  pad_58[4];
    float    iris5c, iris60, iris64, iris68, iris6c, iris70, iris74, iris78; // +0x5c..+0x78
    uint8_t  currentHitCode;            // +0x7c (0/7/8 switch at 0x508b03; dialogs.cpp currentHitCode)
    uint8_t  pad_7d[0x84 - 0x7d];
    RECT     rect_84;                   // +0x84 (iris rect; dialogs.cpp rect_84)
    uint8_t  pad_94[0x104 - 0x94];
    CTextEditStringView *pTextEdit;     // +0x104
    uint8_t  pad_108[0x114 - 0x108];
    void    *pDirtyRectTracker;         // +0x114 (CDirtyRectTracker*)
    uint8_t  pad_118[0x154 - 0x118];    // (CSpriteSurface is 0x3C here: sprite_190-sprite_154)
    CSpriteSurface sprite_154;          // +0x154 embedded (the dialog panel; dialogs.cpp sprite_154)
    CSpriteSurface sprite_190;          // +0x190 embedded (the Cancel sprite; LEA at 0x508b59)
    uint8_t  pad_1cc[0x4d8 - 0x1cc];
    CSpriteSurface *pActiveHoverSprite; // +0x4d8
    CSpriteSurface *pScrollUpSprite;    // +0x4dc (dialogs.cpp names; unused here)
    CSpriteSurface *pScrollDownSprite;  // +0x4e0
    CSpriteSurface *pOkNormal;          // +0x4e4 (dialogs.cpp unk_4e4)
    CSpriteSurface *pOkHover;           // +0x4e8 (dialogs.cpp unk_4e8)
};
static_assert(offsetof(CFileDialogOverwriteConfirm, openTransitionStep) == 0x00, "oc 00");
static_assert(offsetof(CFileDialogOverwriteConfirm, redrawCount)        == 0x04, "oc 04");
static_assert(offsetof(CFileDialogOverwriteConfirm, screenOffsetX)      == 0x38, "oc 38");
static_assert(offsetof(CFileDialogOverwriteConfirm, screenOffsetY)      == 0x3c, "oc 3c");
static_assert(offsetof(CFileDialogOverwriteConfirm, state_40)           == 0x40, "oc 40");
static_assert(offsetof(CFileDialogOverwriteConfirm, mode_41)            == 0x41, "oc 41");
static_assert(offsetof(CFileDialogOverwriteConfirm, promptTitle_50)     == 0x50, "oc 50");
static_assert(offsetof(CFileDialogOverwriteConfirm, promptText_54)      == 0x54, "oc 54");
static_assert(offsetof(CFileDialogOverwriteConfirm, iris5c)             == 0x5c, "oc 5c");
static_assert(offsetof(CFileDialogOverwriteConfirm, iris78)             == 0x78, "oc 78");
static_assert(offsetof(CFileDialogOverwriteConfirm, currentHitCode)     == 0x7c, "oc 7c");
static_assert(offsetof(CFileDialogOverwriteConfirm, rect_84)            == 0x84, "oc 84");
static_assert(offsetof(CFileDialogOverwriteConfirm, pTextEdit)          == 0x104, "oc 104");
static_assert(offsetof(CFileDialogOverwriteConfirm, pDirtyRectTracker)  == 0x114, "oc 114");
static_assert(offsetof(CFileDialogOverwriteConfirm, sprite_154)         == 0x154, "oc 154");
static_assert(offsetof(CFileDialogOverwriteConfirm, sprite_190)         == 0x190, "oc 190");
static_assert(offsetof(CFileDialogOverwriteConfirm, pActiveHoverSprite) == 0x4d8, "oc 4d8");
static_assert(offsetof(CFileDialogOverwriteConfirm, pOkNormal)          == 0x4e4, "oc 4e4");
static_assert(offsetof(CFileDialogOverwriteConfirm, pOkHover)           == 0x4e8, "oc 4e8");

// ---- the shared main-menu background object at [0x005bc4ac], 0x120 bytes ----
// (menu.cpp:2067 already types the pointer global as uint8_t*; the call sites stay.)
struct CMainMenuBackground {
    int32_t  unk_00;               // +0x00 (never written by these bodies)
    int32_t  redrawCount_04;       // +0x04 (background redraw count)
    int32_t  time_08;              // +0x08 CRT_clock() reference for the logo state machine
    int32_t  step_0c;              // +0x0c logo state 0..5; also gates the cloud scroll advance
    uint8_t  visible_10;           // +0x10 "visible" byte (menu.cpp:2067 comment)
    uint8_t  pad_11[3];
    float    cloudScrollX_14;      // +0x14 cloud strip horizontal scroll (float px)
    RECT     rect_18;              // +0x18 cloud strip "leftover part" src RECT
    RECT     rect_28;              // +0x28 cloud strip main src RECT
    RECT     rect_38;              // +0x38 dirty RECT {228, 42, 410, h+42}
    CSpriteSurface surf_48;        // +0x48 background still (archive chunk 6)
    CSpriteSurface surf_84;        // +0x84 cloud strip (chunk 7; width +0xa8, height +0xac)
    CAnimatedSprite anim_c0;       // +0xc0 title logo animation (chunks 8..17)
};
static_assert(offsetof(CMainMenuBackground, unk_00)        == 0x00, "mbg 00");
static_assert(offsetof(CMainMenuBackground, redrawCount_04) == 0x04, "mbg 04");
static_assert(offsetof(CMainMenuBackground, time_08)       == 0x08, "mbg 08");
static_assert(offsetof(CMainMenuBackground, step_0c)       == 0x0c, "mbg 0c");
static_assert(offsetof(CMainMenuBackground, visible_10)    == 0x10, "mbg 10");
static_assert(offsetof(CMainMenuBackground, cloudScrollX_14) == 0x14, "mbg 14");
static_assert(offsetof(CMainMenuBackground, rect_18)       == 0x18, "mbg 18");
static_assert(offsetof(CMainMenuBackground, rect_28)       == 0x28, "mbg 28");
static_assert(offsetof(CMainMenuBackground, rect_38)       == 0x38, "mbg 38");
static_assert(offsetof(CMainMenuBackground, surf_48)       == 0x48, "mbg 48");
static_assert(offsetof(CMainMenuBackground, surf_84)       == 0x84, "mbg 84");
static_assert(offsetof(CMainMenuBackground, anim_c0)       == 0xc0, "mbg c0");
static_assert(sizeof(CMainMenuBackground) == 0x120, "mbg size 0x120");
#pragma pack(pop)

// RE_SELFTEST_SKIP(0x005086b0): (136i s424) the body ends in the prompt-text rebuild:
// 0x005087b4 CALL 0x00523420 stores a FRESH heap pointer at compared self+0x54
// (Q52 pointer-drift class - the same constraint that keeps the 0x004eb700 and
// 0x004ec310 arms out of their tests), it also Mem_Frees the old +0x54 (0x00508793),
// and it reads self+0x104 -> pString at +0x18 with NO NULL guard (0x005087a2-aa) plus
// g_ScrubStringTable0[7][2] (0x005087ed). The 0x5086e6-0x508790 iris math was
// re-read and corrected in 127i-18 (session 407); its CONSUMERS are tested at
// 0x00508830. In-game A/B for the text copy.
// 0x005086b0: init the overwrite-confirm dialog (thiscall, RET 0 0x508824).
void __attribute__((thiscall)) CFileDialogOverwriteConfirm_Init(CFileDialogOverwriteConfirm *self)
{
    // Iris setup (127i-18 fix). Session 407 re-read asm 0x005086b0..0x00508788 IN FULL;
    // x87expr 0x005086b0 --from 0x5086e6 --to 0x508790 gives the store targets. The 1998
    // body pushes SIX exact int-to-80bit values with FILD in order (hw-l) 0x5086e8,
    // (r-hw) 0x5086fb, (hh-t) 0x5086ff, (b-hh) 0x508711, hw 0x508715, hh 0x508719, then
    // an FXCH dance shuffles them. Scratch dword stores [ESP+0x1c]/[ESP+0x10] at
    // 0x50871f/0x50872c/0x508736/0x508746/0x508750/0x508764 ROUND values to float before
    // they are reused (0x508730/0x50874a FLD them back). The old body had the slot
    // mapping wrong: +0x64 gets r-hw (not hh-t: 0x50873a MOV EDX,[ESP+0x10] / 0x508772
    // MOV [EBX+0x64],EDX), +0x6c gets hh-t (0x508760/0x508775), +0x74 gets b-hh
    // (0x508778 FSTP), +0x60 gets hw - round(A) (0x50875a FSUB [ESP+0x1c] / 0x50877d),
    // +0x68 gets hw + round(r-hw) (0x508740 FADD [ESP+0x10] / 0x508782), +0x70 gets
    // hh - round(hh-t) (0x508754 / 0x508785) and +0x78 gets hh + round(b-hh)
    // (0x508768 FXCH over the 0x508764 pop leaves the hh scratch copy on top, 0x50876a
    // FADD [ESP+0x10] adds the rounded b-hh, 0x508788 FSTP). hw/hh never float alone.
    int hw = (int)g_nScreenWidth_5b75e0 >> 1;         // 0x5086b3 MOVSX + 0x5086c4 SAR (EAX)
    int hh = (int)g_nScreenHeight_5b7834 >> 1;        // 0x5086ba + 0x5086d8 (EDX)
    int l = self->sprite_154.rcDest.left;             // 0x5086c7 MOV EBP,[EBX+0x158]
    int r = self->sprite_154.rcDest.right;            // 0x5086d0 MOV ESI,[EBX+0x160]
    int t = self->sprite_154.rcDest.top;              // 0x5086e0 SUB EBP,[EBX+0x15c] -> hh-t
    int b = self->sprite_154.rcDest.bottom;           // 0x5086ed MOV EDI,[EBX+0x164]; 0x508703 SUB EDI,EDX
    // The four scratch dwords below are the [ESP+0x1c]/[ESP+0x10] slots: volatile so
    // the FST/FSTP rounding to float dwords really happens (the build is -m32 x87 with
    // excess precision; plain float locals would keep the 80-bit value in a register).
    volatile float vA = (float)(hw - l);              // FILD [ESP+0xc] 0x5086e8 (slot E-0x10); FST [ESP+0x1c] 0x50871f
    volatile float vR = (float)(r - hw);              // FILD 0x5086fb; round to [ESP+0x10] 0x508736
    volatile float vC = (float)(hh - t);              // FILD [ESP+0x14] 0x5086ff (slot E-0xc); round to [ESP+0x10] 0x508750
    volatile float vD = (float)(b - hh);              // FILD [ESP+0x14] 0x508711 (slot E-0xc); round to [ESP+0x10] 0x508764
    self->iris5c = vA;                                // FSTP [EBX+0x5c] 0x508723 (same rounding)
    self->openTransitionStep = 0;                     // 0x508726 MOV dword [EBX],0
    self->iris64 = vR;                                // 0x50873a MOV EDX,[ESP+0x10]; 0x508772 MOV [EBX+0x64],EDX
    self->iris6c = vC;                                // 0x508760 MOV EAX,[ESP+0x10]; 0x508775 MOV [EBX+0x6c],EAX
    self->iris74 = vD;                                // FLD [ESP+0x10] 0x50876e; FSTP [EBX+0x74] 0x508778
    self->iris68 = (float)hw + vR;                    // 0x508740 FADD [ESP+0x10]; hw exact (0x50872c/0x508730 round-idempotent); FSTP 0x508782
    self->iris60 = (float)hw - vA;                    // 0x50875a FSUB [ESP+0x1c]; FSTP [EBX+0x60] 0x50877d
    self->iris70 = (float)hh - vC;                    // 0x508754 FSUB [ESP+0x10]; FSTP [EBX+0x70] 0x508785
    // 0x508768 FXCH brings the hh scratch copy (pushed by FLD [ESP+0x10] 0x50874a after
    // the 0x508746 FST rounded it) and 0x50876a FADD [ESP+0x10] adds the rounded vD ->
    // +0x78 = hh + round(b-hh) (the earlier note "exact(hh-t)+vD" was a wrong hand
    // re-count of the FSTP pop at 0x508764; the corrected stack replay and Ghidra agree).
    self->iris78 = (float)hh + vD;                      // FSTP [EBX+0x78] 0x508788
    char *old = self->promptText_54;
    if (old != NULL) {                                // 0x50878b-0x50879b
        Mem_Free(old);                              // CALL 0x00523220
        self->promptText_54 = NULL;                   // 0x50879b
    }
    char *t1 = self->pTextEdit->pString;              // 0x5087a2-0x5087aa, NO NULL check (as original)
    size_t n1 = strlen(t1);                           // 0x5087b0 SCASB
    char *buf = (char *)Mem_Alloc(n1 + 5);          // 0x5087b4 ADD ECX,4; CALL 0x00523420
    self->promptText_54 = buf;                        // 0x5087c5
    memcpy(buf, t1, n1 + 1);                          // 0x5087cb-0x5087eb MOVSD/MOVSB
    char *t2 = g_ScrubStringTable0[7][2];             // 0x5087ed MOV ECX,[0x5b7cf0]; +0x1c; +8
    size_t n2 = strlen(t2);                           // 0x5087fc SCASB
    memcpy(buf + n1, t2, n2 + 1);                     // 0x508810 DEC EDI: overwrites t1's NUL
    // (allocation is strlen(t1)+5 while the copy needs strlen(t1)+strlen(t2)+2: an
    // original heap-overflow bug when strlen(t2) > 3; reproduced verbatim.)
}
RE_REPLACE_SIG(0x005086b0, CFileDialogOverwriteConfirm_Init, "menu", "83ec100fbf");

// 0x00508830: one iris-transition frame (thiscall, RET 0; AL = "done" 1/0).
char __attribute__((thiscall)) CFileDialogOverwriteConfirm_StepTransition(CFileDialogOverwriteConfirm *self)
{
    RECT *r84 = &self->rect_84;                       // 0x508844 LEA EDI,[ESI+0x84]
    CSpriteSurface *sp = &self->sprite_154;           // rcDest +0x158.., rcSrc +0x168
    int l = (int)self->iris60;                        // __ftol at 0x5283d0 == plain (int)
    if (l < sp->rcDest.left) l = sp->rcDest.left;     // 0x50884a-0x508850
    int r = (int)self->iris68;                        // 0x508852
    if (r > sp->rcDest.right) r = sp->rcDest.right;   // 0x508866-0x50886e
    int t = (int)self->iris70;                        // 0x508870
    if (t < sp->rcDest.top) t = sp->rcDest.top;       // 0x508884-0x50888a
    int b = (int)self->iris78;                        // 0x50888e
    if (b > sp->rcDest.bottom) b = sp->rcDest.bottom; // 0x5088a2-0x5088a8
    if (++self->openTransitionStep >= 1) {            // 0x5088ac-0x5088b4 (INC, store, CMP 1, JL)
        r84->left = sp->rcDest.left;                  // 0x5088c9
        r84->right = sp->rcDest.right;                // 0x5088cb
        r84->top = sp->rcDest.top;                    // 0x5088d1
        r84->bottom = sp->rcDest.bottom;              // 0x5088d7
        DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, r84,
                   (IDirectDrawSurface2 *)sp->surface, &sp->rcSrc, 0x01000000, NULL); // 0x5088dd-0x5088ee
        self->state_40 = 6;                           // 0x5088f1
        self->redrawCount = 0;                        // 0x5088f5
        return 1;                                     // 0x5088fc
    }
    r84->left = l; r84->right = r; r84->top = t; r84->bottom = b; // 0x50884c/0x508860/0x50887e/0x50889c
    DDSurf_Blt((IDirectDrawSurface2 *)g_pBackBuffer_5fe230, r84,
               (IDirectDrawSurface2 *)sp->surface, &sp->rcSrc, 0x01000000, NULL); // 0x508903-0x508921
    self->iris60 -= self->iris5c;                     // 0x508924-0x50892d
    self->iris68 += self->iris64;                     // 0x508930-0x508936
    self->iris70 -= self->iris6c;                     // 0x508939-0x50893f
    self->iris78 += self->iris74;                     // 0x508942-0x508948
    return 0;
}
RE_REPLACE_SIG(0x00508830, CFileDialogOverwriteConfirm_StepTransition, "menu", "5355568bf1");

// RE_SELFTEST_SKIP(0x00508950): (136i s424) every path calls
// CDirtyRectTracker_RestoreDirtyRectsFromSurface 0x004fee80 (live tracker + its
// save surfaces), and when redrawCount < drawPage it blts the dialog sprite and draws
// both prompt strings through CFontManager_SelectAndLoadFont 0x004ff140 /
// DrawTextLine 0x004ffc10 - the font fixture of Q59 (s422) faults on the non-fast
// path; the software-blit arm additionally needs the gallery page surfaces
// (g_pCursorGallery_5b78dc +0x20/+0x24) and SoftwareFillSurfaceRect 0x00502580.
// In-game A/B.
// 0x00508950: draw the confirm dialog (thiscall, RET 0 0x508ab1).
void __attribute__((thiscall)) CFileDialogOverwriteConfirm_Render(CFileDialogOverwriteConfirm *self)
{
    if (g_bSoftwareBlit_5b7fe4) {                     // 0x508950 MOV AL,[0x5b7fe4]
        void *pPageSurf;
        if (g_nDrawPage_5b7bd4 == 2)                  // 0x50895d CMP byte,2
            pPageSurf = (void *)((ObjView5b78dc *)g_pCursorGallery_5b78dc)->f24;    // 0x508966-0x50896b
        else
            pPageSurf = (void *)((ObjView5b78dc *)g_pCursorGallery_5b78dc)->f20;    // 0x508974-0x50897a
        if (pPageSurf != NULL) {                      // 0x50896e/0x50897d TEST/JZ skips the fill
            RECT *pDst = (RECT *)((uint8_t *)pPageSurf
                                  + ((g_nBlitPage_5bc4d4 + 1) * 0x10)); // 0x508985-0x508991
            uint32_t colour;
            if (g_wPixelBpp_5bb3fc == 0x10)           // 0x508993 CMP word,0x10
                colour = ConvertColor1555ToNative16Bit(0) & 0xffff; // 0x50899f-0x5089a4
            else
                colour = 1;                           // 0x5089ac
            SoftwareFillSurfaceRect(g_pBackBuffer_5fe230, pDst, colour, 0); // 0x5089ae-0x5089b6
            self->redrawCount = 0;                    // 0x5089bb
        }
    }
    CDirtyRectTracker_RestoreDirtyRectsFromSurface(self->pDirtyRectTracker,
            self->sprite_154.surface, g_nBlitPage_5bc4d4);            // 0x5089c2-0x5089dc
    if (self->redrawCount < (int32_t)g_nDrawPage_5b7bd4) {            // 0x5089e1-0x5089ee JGE skip
        CSpriteSurface_BlitTransparentTo(&self->sprite_154, g_pBackBuffer_5fe230); // 0x5089f4-0x5089fd
        CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 1);                 // 0x508a02-0x508a0a
        if (g_nScreenWidth_5b75e0 < 0x280) {                          // 0x508a0f CMP word,0x280 / JGE
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->promptTitle_50,
                              g_pBackBuffer_5fe230, 160, 110, 1, 0); // 0x508a1e-0x508a35
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->promptText_54,
                              g_pBackBuffer_5fe230, 160, 124, 1, 0); // 0x508a3a-0x508a50
        } else {
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->promptTitle_50,
                              g_pBackBuffer_5fe230,
                              self->screenOffsetX + 320, self->screenOffsetY + 220, 1, 0); // 0x508a52-0x508a76
            CFontManager_DrawTextLine(g_pFontManager_5b7e50, self->promptText_54,
                              g_pBackBuffer_5fe230,
                              self->screenOffsetX + 320, self->screenOffsetY + 250, 1, 0); // 0x508a7b-0x508a9d
        }
    }
    self->redrawCount++;                              // 0x508aa8-0x508aad
}
RE_REPLACE_SIG(0x00508950, CFileDialogOverwriteConfirm_Render, "menu", "a0e47f5b00");

// 0x00508ac0: the dialog's per-frame input (thiscall, RET 0; ends 0x00508c66 - the
// blocks at 0x00508c70/0x00508c90 are separate unnamed code, NOT part of it,
// Ghidra STEP-4 correction #1 confirmed against the asm this session).
void __attribute__((thiscall)) CFileDialogOverwriteConfirm_ProcessInput(CFileDialogOverwriteConfirm *self)
{
    g_bCursorStyleTouched_5bb404 = 0;                 // 0x508ac3
    self->pActiveHoverSprite = NULL;                  // 0x508acd
    if ((g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0) // 0x508ad7-0x508afb
        self->state_40 = 8;                           // 0x508aff
    switch (self->currentHitCode) {                   // 0x508b03-0x508b17 (0 and default skip)
    case 8:                                           // 0x508b1d: Cancel button
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0)) {   // 0x508b23-0x508b2d (ECX immediate)
            SoundPlayChannel(g_SoundMgr_5b78c8, (g_GameMode_5ba2dc == 5) ? 0 : 0x9c); // 0x508b31-0x508b49
            self->redrawCount = 0;                    // 0x508b4e
            self->state_40 = 3;                       // 0x508b55
        }
        self->pActiveHoverSprite = &self->sprite_190; // 0x508b59 LEA (unconditional)
        break;
    case 7:                                           // 0x508b67: OK button
        if (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) && self->mode_41 == 1) { // 0x508b77-0x508b80
            SoundPlayChannel(g_SoundMgr_5b78c8, (g_GameMode_5ba2dc == 5) ? 0 : 0x9c); // 0x508b82-0x508b9a
            CFileDialogScreen_ExecuteFileSave(self);  // 0x508b9f-0x508ba1 ECX = self
            self->state_40 = 8;                       // 0x508ba6
        }
        self->pActiveHoverSprite = self->pOkHover;    // 0x508baa (unconditional)
        break;
    default:
        break;
    }
    CSpriteSurface *hover = self->pActiveHoverSprite; // 0x508bb6
    if (hover != NULL) {
        RECT rc;                                      // local RECT, [ESP+4..0x10]
        rc.left = hover->rcDest.left - self->sprite_154.offsetX;   // 0x508bc0-0x508bcb
        rc.right = rc.left + hover->width;            // 0x508bcf-0x508bd4
        rc.top = hover->rcDest.top - self->sprite_154.offsetY;     // 0x508bd8-0x508be1
        rc.bottom = rc.top + hover->height;           // 0x508be5-0x508bea
        CSpriteSurface_BlitTransparentTo(hover, g_pBackBuffer_5fe230); // 0x508bef-0x508bf4
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1); // 0x508bf9-0x508c01
        if (g_bSoftwareBlit_5b7fe4 == 0) {            // 0x508c06-0x508c0d
            CDirtyRectTracker_AddDirtyRect(self->pDirtyRectTracker, &hover->rcDest,
                                           g_nBlitPage_5bc4d4, (int)(uintptr_t)&rc); // 0x508c0f-0x508c2b
        }
    }
    if (self->currentHitCode != 7 && self->pOkNormal != NULL)      // 0x508c30-0x508c3e
        CSpriteSurface_BlitTransparentTo(self->pOkNormal, g_pBackBuffer_5fe230); // 0x508c40-0x508c47
    if (g_bCursorStyleTouched_5bb404 == 0)            // 0x508c4c
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 0); // 0x508c55-0x508c5d
}
RE_REPLACE_SIG(0x00508ac0, CFileDialogOverwriteConfirm_ProcessInput, "menu", "83ec10c605");

// 0x00508ce0: deleting free of a pointer field (thiscall on void**, RET 0 0x508cf9).
// The body ONLY tests *pp (0x508ce6): pp == NULL crashes (as original); it does
// store NULL back (0x508cf2).
void __attribute__((thiscall)) FreePointerIfNonNull(void **pp)
{
    if (*pp != NULL) {
        Mem_Free(*pp);                              // 0x508ced CALL 0x00523220
        *pp = NULL;                                   // 0x508cf2
    }
}
RE_REPLACE_SIG(0x00508ce0, FreePointerIfNonNull, "menu", "568bf18b06");

// 0x00508ea0: CMainMenuBackground constructor (thiscall, RET 0 0x508f52, returns self).
CMainMenuBackground __attribute__((thiscall)) *CMainMenuBackground_Construct(CMainMenuBackground *self)
{
    CSpriteSurface_Ctor(&self->surf_48);              // 0x508eab
    CSpriteSurface_Ctor(&self->surf_84);              // 0x508eb8
    CAnimatedSprite_Init(&self->anim_c0);             // 0x508ec3
    SpriteSheet_Load3(&self->surf_48, 6, g_pMenuBgArchive_5b8728, 0);   // 0x508ed4
    SpriteSheet_Load3(&self->surf_84, 7, g_pMenuBgArchive_5b8728, 0);   // 0x508ee3
    CAnimatedSprite_LoadFramesFromArchive(&self->anim_c0, 8, g_pMenuBgArchive_5b8728,
                                          10, 1, 0, 0);                 // 0x508efb (RET 0x18)
    int h = self->surf_84.height;                     // 0x508f00 [+0xac]
    int w = self->surf_84.width;                      // 0x508f06 [+0xa8]
    self->rect_18.bottom = h;                         // 0x508f0c
    self->rect_28.bottom = h;                         // 0x508f0f
    self->redrawCount_04 = 0;                         // 0x508f15
    self->step_0c = 0;                                // 0x508f18
    self->cloudScrollX_14 = 0.0f;                     // 0x508f1b (MOV 0: the float zero)
    self->rect_18.top = 0;                            // 0x508f1e
    self->rect_18.left = 0;                           // 0x508f21
    self->rect_18.right = 0;                          // 0x508f24
    self->rect_28.top = 0;                            // 0x508f27
    self->rect_28.left = 0;                           // 0x508f2a
    self->rect_38.bottom = h + 42;                    // 0x508f2d (EAX = h+0x2a)
    self->visible_10 = 1;                             // 0x508f30
    self->rect_28.right = w;                          // 0x508f34
    self->rect_38.top = 42;                           // 0x508f37
    self->rect_38.left = 228;                         // 0x508f3e
    self->rect_38.right = 410;                        // 0x508f45
    return self;                                      // 0x508f4c
}
RE_REPLACE_SIG(0x00508ea0, CMainMenuBackground_Construct, "menu", "5355568bf1");

// 0x00508f60: destructor (thiscall, RET 0 0x508fa1; exact teardown order from the asm).
void __attribute__((thiscall)) CMainMenuBackground_Destruct(CMainMenuBackground *self)
{
    CSpriteSurface_ReleaseSurface(&self->surf_48);    // 0x508f6a
    CSpriteSurface_ReleaseSurface(&self->surf_84);    // 0x508f77
    CAnimatedSprite_ReleaseAllFrames(&self->anim_c0); // 0x508f84
    CAnimatedSprite_ReleaseAllFrames(&self->anim_c0); // 0x508f8b (thunk 0x00503610 -> 0x005038f0)
    CSpriteSurface_Dtor(&self->surf_84);              // 0x508f92
    CSpriteSurface_Dtor(&self->surf_48);              // 0x508f99
}
RE_REPLACE_SIG(0x00508f60, CMainMenuBackground_Destruct, "menu", "53568bf157");

// 0x00508fb0 (declared at menu.cpp:2258): frameless thiscall, tail JMP 0x004e19e0.
void __attribute__((thiscall)) CMainMenuBackground_ResetState(void *self_)
{
    CMainMenuBackground *self = (CMainMenuBackground *)self_;
    self->visible_10 = 1;                             // 0x508fb0
    self->redrawCount_04 = 0;                         // 0x508fb4
    ResetAllMainMenuButtons();                        // 0x508fbb (0x00509f80, still original code)
    Mouse_FlushEvents();            // 0x508fc0-0x508fc5 (ECX=0x5b9cdc unused, tail)
}
RE_REPLACE_SIG(0x00508fb0, CMainMenuBackground_ResetState, "menu", "c6411001c7");

// 0x00508fd0 (declared at menu.cpp:2257): thiscall, RET 0.
void __attribute__((thiscall)) CMainMenuBackground_SnapCloudToBottom(void *self_)
{
    CMainMenuBackground *self = (CMainMenuBackground *)self_;
    int h = self->surf_84.height;                     // 0x508fd0 [+0xac]
    self->rect_18.bottom = h;                         // 0x508fd6
    self->rect_28.bottom = h;                         // 0x508fd9
    self->rect_38.bottom = h + 42;                    // 0x508fdc
}
RE_REPLACE_SIG(0x00508fd0, CMainMenuBackground_SnapCloudToBottom, "menu", "8b81ac0000");

// 0x00508ff0 (declared at menu.cpp:2256; canonical name SetCloudY): thiscall, RET 4.
// The arg is read as a WORD (0x508ff0 MOV AX,[ESP+4]); the first compare is 16-bit
// (JGE 0x2a), then MOVSX: negative positions take the middle path, matching a
// signed int16_t C parameter.
void __attribute__((thiscall)) CMainMenuBackground_SetCloudY(void *self_, int16_t pos)
{
    CMainMenuBackground *self = (CMainMenuBackground *)self_;
    if (pos < 42) {                                   // 0x508ff5-0x508ff9
        self->rect_38.bottom = 42;                    // 0x508ffd
        self->rect_18.bottom = 0;                     // 0x509004
        self->rect_28.bottom = 0;                     // 0x509007
    } else {
        int h = self->surf_84.height;                 // 0x50900d
        if ((int32_t)pos > h) {                       // 0x509016 JLE -> middle
            self->rect_18.bottom = h;                 // 0x50901a
            self->rect_28.bottom = h;                 // 0x50901d
            self->rect_38.bottom = h + 42;            // 0x509023
        } else {
            self->rect_38.bottom = pos;               // 0x50902c
            self->rect_18.bottom = pos - 42;          // 0x509029 LEA EDX,[EAX-0x2a]
            self->rect_28.bottom = pos - 42;          // 0x509032
        }
    }
}
RE_REPLACE_SIG(0x00508ff0, CMainMenuBackground_SetCloudY, "menu", "668b442404");

// MSVC __ftol at 0x005283d0 (disasm THIS session, 15 instrs): the caller does
// `FLD dword [x]; CALL 0x5283d0`, the value arrives in ST(0); __ftol saves the x87
// control word, ORs AH,0x0C (CW |= 0x0C00: IC=1 and RC=01 = round toward -INFINITY,
// i.e. FLOOR - not chop), FISTPs a QWORD, restores CW and returns the LOW dword
// (RET 0, no stack args). There is NO overflow check: for |v| >= 2^63 / NaN / Inf
// x87 stores the integer indefinite 0x8000000000000000 -> the returned low dword is
// 0, NOT 0x80000000. GCC (int)/(long long) casts chop and saturate, so reproduce
// the exact instruction stream here (found by RE_SELFTEST 0x00509040 case 0, 2026-11-02).
static inline int32_t Crt___ftol(float v)
{
    uint16_t cw_old, cw_new;
    int64_t q;
    __asm__ __volatile__(
        "fnstcw %1\n\t"
        "movzwl %1, %%eax\n\t"
        "orl $0x0c00, %%eax\n\t"
        "movw %%ax, %2\n\t"
        "fldcw %2\n\t"
        "fistpll %0\n\t"          // 0x5283e9 df7df4 FISTP qword (pops ST0)
        "fldcw %1\n\t"
        : "=m"(q)
        : "m"(cw_old), "m"(cw_new), "t"(v)   // "t": v in ST(0) = the caller's FLD
        : "ax", "cc", "st"
    );
    return (int32_t)q;            // 0x5283ef MOV EAX,[EBP-0xc]
}

// 0x00509040: blit the scrolling cloud strip (thiscall, RET 4; arg = destination
// surface). NOTE: the gate byte 0x005b8720 skips BOTH BltFasts and the dirty rect,
// only the scroll advance below still runs.
void __attribute__((thiscall)) CMainMenuBackground_RenderScrollingClouds(void *self_, void *dst)
{
    CMainMenuBackground *self = (CMainMenuBackground *)self_;
    int sx = Crt___ftol(self->cloudScrollX_14);       // 0x509045 FLD + CALL __ftol 0x5283d0
    self->rect_18.right = sx;                         // 0x509050
    self->rect_28.left = sx;                          // 0x509053
    if (g_bCloudsOn_5b8720 != 0) {                    // 0x509055-0x50905d JZ -> tail
        int w = self->surf_84.width;                  // 0x509063
        int next = sx + 182;                          // 0x50906d ADD EAX,0xb6 (= 410-228)
        self->rect_28.right = next;                   // 0x509074
        if (next > w) {                               // 0x509077 JLE -> main blit only
            int overflow = next - w;                  // 0x509079
            g_nCloudOverflow_5efd10 = overflow;       // 0x50907d
            self->rect_28.right = w;                  // 0x50908b
            self->rect_18.right = self->rect_18.left + overflow; // 0x50909e-0x5090a1
            DDSurf_BltFast((IDirectDrawSurface2 *)dst, 410 - overflow, 42,
                           (IDirectDrawSurface2 *)self->surf_84.surface,
                           &self->rect_18, 0x10);     // 0x5090a4-0x5090b6 (vtable +0x1c, DDBLTFAST_WAIT)
        }
        DDSurf_BltFast((IDirectDrawSurface2 *)dst, 228, 42,
                       (IDirectDrawSurface2 *)self->surf_84.surface,
                       &self->rect_28, 0x10);         // 0x5090b9-0x5090cd
        CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c, &self->rect_38,
                                       g_nBlitPage_5bc4d4, 0);       // 0x5090d0-0x5090e3
    }
    if (self->step_0c == 5) {                         // 0x5090e8
        // x87 keeps EXTENDED precision (long double) until the FSTP: only the stored
        // dword is rounded to float; the FCOMPP compares the extended ns.
        long double ns = (long double)self->cloudScrollX_14
                       - (long double)g_fCloudScrollSpeed_53db38; // 0x5090ee FLD; 0x5090f1 FSUB
        self->cloudScrollX_14 = (float)ns;            // 0x509101 FSTP dword (always stored)
        // FILD w (0x5090f7); FLD ST1; FCOMPP compares ST0=ns vs ST1=w; TEST AH,0x41
        // (C0|C3)/JNZ skips the clear when ns<w, ns==w or unordered -> the clear at
        // 0x50910b runs ONLY when ns > w. (An exact float equality would rarely fire.)
        if (ns > (long double)self->surf_84.width)    // 0x5090f7-0x509109
            self->cloudScrollX_14 = 0.0f;             // 0x50910b
    }
}
RE_REPLACE_SIG(0x00509040, CMainMenuBackground_RenderScrollingClouds, "menu", "53568bf157");

// 0x00509120: title-logo state machine (thiscall, RET 4; arg = destination surface).
// Jump table [EAX*4+0x005092e0] after CMP EAX,5 / JA (0x509124-0x509130); cases 0..5,
// anything else (incl. negative) is a no-op. The Blit+dirty block is repeated
// verbatim per case in the original (0x509146-0x50916b etc.); cases 1/2/3 share
// the clock() delta test.
void __attribute__((thiscall)) CMainMenuBackground_UpdateAndRenderTitleLogoAnim(void *self_, void *dst)
{
    CMainMenuBackground *self = (CMainMenuBackground *)self_;
    switch (self->step_0c) {
    case 0:
        CAnimatedSprite_SetFrameIndex(&self->anim_c0, 0);                     // 0x509141
        CAnimatedSprite_BlitCurrentFrame(&self->anim_c0, dst);                // 0x50914d
        CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c,
                &self->anim_c0.currentFrame->rcDest, g_nBlitPage_5bc4d4, 0);  // 0x509152-0x50916b
        self->time_08 = CRT_clock();                                          // 0x509170
        self->step_0c = 1;                                                    // 0x509178
        break;
    case 1:
        CAnimatedSprite_BlitCurrentFrame(&self->anim_c0, dst);                // 0x50918f
        CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c,
                &self->anim_c0.currentFrame->rcDest, g_nBlitPage_5bc4d4, 0);  // 0x509194-0x5091ad
        if (CRT_clock() - self->time_08 > 4000) {                             // 0x5091b2-0x5091bf
            self->time_08 = CRT_clock();                                      // 0x5091c5
            self->step_0c = 2;                                                // 0x5091cd
        }
        break;
    case 2:
        CAnimatedSprite_BlitCurrentFrame(&self->anim_c0, dst);                // 0x5091e6
        CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c,
                &self->anim_c0.currentFrame->rcDest, g_nBlitPage_5bc4d4, 0);  // 0x5091eb-0x509204
        if (CRT_clock() - self->time_08 > 40) {                               // 0x509209-0x509214
            if (CAnimatedSprite_AdvanceFrameFixedPoint(&self->anim_c0, 0x100))// 0x509221 (0x00503d90)
                self->step_0c = 3;                                            // 0x509228 JZ skips only this
            self->time_08 = CRT_clock();                                      // 0x509231 UNCONDITIONAL
        }
        break;
    case 3:
        CAnimatedSprite_BlitCurrentFrame(&self->anim_c0, dst);                // 0x50924b
        CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c,
                &self->anim_c0.currentFrame->rcDest, g_nBlitPage_5bc4d4, 0);  // 0x509250-0x509269
        if (CRT_clock() - self->time_08 > 40) {                               // 0x50926e-0x509279
            CAnimatedSprite_ReleaseAllFrames(&self->anim_c0);                 // 0x50927d
            self->step_0c = 4;                                                // 0x509282
        }
        break;
    case 4:
        self->step_0c = 5;                                                    // 0x50928e (no blit)
        break;
    case 5:
        if (g_bSpeaking_5efd7c != 0) {                                        // 0x50929a
            g_mainMenuSel_5bd504 = 0xd;                                       // 0x5092a8
            void *m = Mem_Alloc(0xa8);                                      // 0x5092a3/0x5092b2
            if (m != NULL)
                g_pSubMenuPopup_5b7590 = CSubMenuPopup_Construct(m, 0x14);    // 0x5092be-0x5092c7
            else
                g_pSubMenuPopup_5b7590 = NULL;                                // 0x5092d1
        }
        break;
    default:                                                                  // JA -> 0x5092db
        break;
    }
}
RE_REPLACE_SIG(0x00509120, CMainMenuBackground_UpdateAndRenderTitleLogoAnim, "menu", "568bf1578b");

// ===========================================================================
// I32 chunk 2 (session 101, LAST chunk of M047_reply): the main-menu button
// array and the main-menu frame driver. 12 functions; every body was checked
// against decomp/strat_all.asm THIS session (0x00509300..0x0050b030 region),
// with the choice jump table at 0x00509a34 and the FMV table at 0x0056e9b8
// read via Ghidra read_memory this session. The reply code/briefs were treated
// as hypotheses only.
// ===========================================================================

// ---- new globals (VAs from the asm slices this session) ----
#define g_pMenuButtonArchive_5b85e0   ((uint32_t)0x005b85e0)         // archive path string, address pushed

// ---- new original callees (conventions from the asm above, this session) ----
// Sound_IsPlaying: msound.cpp rebuilds 0x00521fa0 as __stdcall(void *h) (:421, RE_REPLACE :2510);
// the body (00521fa0..00521fd1) never reads the incoming ECX, but all four
// UpdateMainMenuLoop sites load it: 00509889 / 005098e5 / 0050992b / 005099af each run
// `MOV ECX,dword ptr [0x005b78c8]` + `PUSH 0x5bc4a0` + CALL 0x00521fa0, and the callee
// ends `RET 0x4` (00521fd1) - review 1126 #37 mirrors the shape as thiscall(mgr, handle).
#define Sound_IsPlaying               RE_FUNC(int (__attribute__((thiscall)) *)(void *self, void *h), 0x00521fa0) // RET 4
// SoundQueueChannel: msound.cpp:2272 thiscall(self, channelIdx, volume, pan), RET 0xc.
#define SoundQueueChannel             RE_FUNC(void (__attribute__((thiscall)) *)(void *self, int32_t channelIdx, int32_t volume, int32_t pan), 0x005221e0) // RET 0xc
#define Crt_Rand crt_rand  // M124i bridge (was RE_FUNC at 0x005283a0)  // // component.cpp:69 canonical
#define CGameStatsScreen_Constructor  RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x005194d0) // RET 0, returns this (dialogs.cpp:835)
#define CGameStatsScreen_Destructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00519560) // RET 0 (dialogs.cpp:836)
#define Sound_Stop                    RE_FUNC(int (__attribute__((thiscall)) *)(void *sndMgr, void *pStream), 0x00520a60) // RET 4 (screens.cpp:560)
#define Sound_DestroyStream           RE_FUNC(int (__attribute__((thiscall)) *)(void *sndMgr, void *pStream), 0x00520bb0) // RET 4 (screens.cpp:561)
#define CDRom_ReverifySetupFiles      RE_FUNC(void (__cdecl *)(void), 0x00522e80) // screens.cpp:505
#define CNetWorldSyncManager_ShutdownAndDestroyGlobal RE_FUNC(void (__attribute__((fastcall)) *)(void *, int), 0x0041ce00) // ECX = 0x00574644 ADDRESS, EDX = 0 (0x509853-0x50985a); H1 rename from the Ghidra placeholder (rebuilt in d3dapp.cpp)
#define OpenEncyclopediaScreen        RE_FUNC(void (__attribute__((fastcall)) *)(int category), 0x004f8b70) // screens.cpp:2031/2047 (ECX = category; 0x5099c4 XORs it)
#define D3DApp_SetCooperativeLevel    RE_FUNC(int (__attribute__((fastcall)) *)(void *, int), 0x00421720) // Ghidra name; ECX = app object, EDX = 1; result not tested
// 0x00503d50 sprite.cpp:802 (RE_REPLACE_SIG row :810): thiscall, RET 0xc.
#define CAnimatedSprite_BlitIfFrameChanged RE_FUNC(RECT *(__attribute__((thiscall)) *)(CAnimatedSprite *, void *, int8_t, int32_t), 0x00503d50)
// 0x00503550 needs NO new macro: the void CSpriteSurface_BlitTransparentTo (menu_widgets.h:514)
// is right. 0x509e9a pushes EAX after that CALL, but 0x509e8e MOV AL,[0x005bc4d4] has replaced its
// low byte, and AddDirtyRect's "page" parameter is uint8_t, so the upper 24 (stale blit-result)
// bits are discarded (live asm 0x509e8e-0x509e9c, this session).
// Smacker player (0x0051d2f0..0x0051dcd0, class rebuilt in smack_player.cpp):
#define CSmackMoviePlayer_Constructor   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0051d2f0) // H1: was SmackPlayer_Ctor; body = d3dapp.cpp:11300; no stack args (LEA ECX 0x50b1d7, CALL 0x50b1de)
#define CSmackMoviePlayer_Destructor    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x0051d310) // H1: was SmackPlayer_Dtor; body = d3dapp.cpp:11303; RET 0
#define CSmackMoviePlayer_InitDisplayAndSurfaces RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *, void *, int, int), 0x0051d320) // H1: was SmackPlayer_Init; body = d3dapp.cpp:11306; RET 0x10; result IGNORED by the original (smack_player.cpp:7-11 bug note)
#define CSmackMoviePlayer_PlayMovieFile RE_FUNC(int (__attribute__((thiscall)) *)(void *, const char *, int), 0x0051d880) // H1: was SmackPlayer_Play; body = d3dapp.cpp:11309; RET 8; RE_REPLACE full body, its Init-failure guard runs first
#define CSmackMoviePlayer_Cleanup           RE_FUNC(void (__attribute__((thiscall)) *)(void *, int), 0x0051dcd0) // RET 4

// forward declarations for cross-references inside this block
void __attribute__((cdecl)) RenderMainMenuButtons(void);                      // 0x00509e40
void __attribute__((thiscall)) CMainMenuBackground_SkipTitleLogoAnim(CMainMenuBackground *self); // 0x00509300
void __attribute__((thiscall)) CMainMenuBackground_AdvanceLogoStateOnClick(CMainMenuBackground *self); // 0x00509320
void __attribute__((thiscall)) RenderMainMenuScreen(void *dst);               // 0x00509350

#pragma pack(push, 1)
// ---- the main-menu button record at *(void **)0x005b7fec[0..3], 0xd4 bytes ----
// (Layout proven by the fixed offsets used across 0x00509610..0x00509f80 asm this
// session: CAnimatedSprite at +0x30 (LEA ECX,[ESI+0x30] before CALL 0x005035f0 at
// 0x509613-0x50961a), CSpriteSurface at +0x90 (0x509622 LEA ECX,[ESI+0x90] before
// CALL 0x00502ef0), hover test compares cursor against [+0x20,+0x28) x [+0x24,+0x2c).)
struct CMainMenuButton {
    int8_t     id_00;              // +0x00 1..4 (tooltip index = id-1)
    int8_t     sound_count_01;     // +0x01 voice-cue count (Crt_Rand % this; 0 = no sound)
    uint8_t    clicked_02;         // +0x02 set on click, cleared on hover-loss/tooltip create
    uint8_t    done_03;            // +0x03 set with clicked_02
    int16_t    anim_state_04;      // +0x04 0x80 = "choice latched" (set by ProcessHoverAndClick)
    int16_t    tip_x_06;           // +0x06 tooltip x (ctor arg1)
    int16_t    tip_y_unused_08;    // +0x08 loaded into CX at 0x5097e8 but NEVER used (dead load)
    uint8_t    pad_0a[2];          // +0x0a/+0x0b never written: CMainMenuButton_Construct (Ghidra decompile
                                   // this session) stores +4(w),+1,+2,+3,+0x14,+0x1c,+0x18,+0xcc,+0xd0 only
    int32_t    sound_cue_0c;       // +0x0c low WORD = base cue id (+ rand remainder)
    int32_t    sound_pan_10;       // +0x10 pan argument of SoundQueueChannel (reply called it channel)
    int32_t    frames_drawn_14;    // +0x14 redraw counter (RenderMainMenuButtons else-branch)
    uint8_t    no_cd_variant_18;   // +0x18 set = 1 for the CD-less frame variants (0x509b6d/0x509c47)
    uint8_t    pad_19[3];
    CTooltipBox *p_tooltip_1c;     // +0x1c
    int32_t    rect_x0_20;         // +0x20..+0x2c hover rect (exclusive upper bounds)
    int32_t    rect_y0_24;
    int32_t    rect_x1_28;
    int32_t    rect_y1_2c;
    CAnimatedSprite anim_30;       // +0x30
    CSpriteSurface  surf_90;       // +0x90
    int32_t    field_cc, field_d0; // +0xcc/+0xd0 zeroed by Construct
};
static_assert(offsetof(CMainMenuButton, id_00)          == 0x00, "btn 00");
static_assert(offsetof(CMainMenuButton, sound_count_01) == 0x01, "btn 01");
static_assert(offsetof(CMainMenuButton, anim_state_04)  == 0x04, "btn 04");
static_assert(offsetof(CMainMenuButton, tip_x_06)       == 0x06, "btn 06");
static_assert(offsetof(CMainMenuButton, pad_0a)         == 0x0a, "btn 0a gap");
static_assert(offsetof(CMainMenuButton, sound_cue_0c)   == 0x0c, "btn 0c");
static_assert(offsetof(CMainMenuButton, sound_pan_10)   == 0x10, "btn 10");
static_assert(offsetof(CMainMenuButton, frames_drawn_14)== 0x14, "btn 14");
static_assert(offsetof(CMainMenuButton, no_cd_variant_18)== 0x18, "btn 18");
static_assert(offsetof(CMainMenuButton, p_tooltip_1c)   == 0x1c, "btn 1c");
static_assert(offsetof(CMainMenuButton, rect_x0_20)     == 0x20, "btn 20");
static_assert(offsetof(CMainMenuButton, rect_y1_2c)     == 0x2c, "btn 2c");
static_assert(offsetof(CMainMenuButton, anim_30)        == 0x30, "btn 30");
static_assert(offsetof(CMainMenuButton, surf_90)        == 0x90, "btn 90");
static_assert(offsetof(CMainMenuButton, field_cc)       == 0xcc, "btn cc");
static_assert(offsetof(CMainMenuButton, field_d0)       == 0xd0, "btn d0");
static_assert(sizeof(CMainMenuButton) == 0xd4, "btn size");

// ---- FMV selection table: 12-byte entries, count in g_dwFMVTableCount_56ea00 ----
// Ghidra read_memory 0x0056e9b8 (72 bytes) THIS session: {3,"56ea48",0}, {7,"56ea3c",0},
// {0xf,"56ea30",0}, {0x13,"56ea24",0}, {0x17,"56ea18",0}, {0x18,"56ea10","56ea04"} -
// the first field matches g_wCurrentBiomeId; the last entry has a second movie.
struct FMVTableEntry {
    int32_t     biomeId;    // +0x00
    const char *movie1;     // +0x04
    const char *movie2;     // +0x08 (0 for all but biome 0x18)
};
static_assert(sizeof(FMVTableEntry) == 0x0c, "fmv entry");

// ---- the stack Smacker player object of PlayCampaignMissionFMV ----
// Original frame 0x3748 (MOV EAX,0x3748 / CALL 0x528d40 chkstk, sig "b848370000");
// ESP arithmetic this session (F = frame bottom, after 4 register pushes ESP=F-0x10):
// buf2[0x100] at F+0x000 (ESP+0x10), OFSTRUCT (sizeof 20; cBytes=0x88 is the
// capacity VALUE, store 0x50b133 [ESP+0x118]) at F+0x104, path1[0x100] at F+0x188
// (ESP+0x198), player F+0x288..F+0x3748 = 0x34C0 bytes (ESP+0x298 = S-0x34C0).
// The rebuild's own frame size is irrelevant (RE_REPLACE_SIG jumps to the C body),
// the size only documents the original. Fields are not needed here (smack_player.cpp
// has the partial view).
struct SmackPlayerFrame {
    uint8_t raw[0x34C0];
};
static_assert(sizeof(SmackPlayerFrame) == 0x34C0, "smack frame view");
#pragma pack(pop)

// 0x00509300: thiscall, RET 0 (0x50931c). Release the logo animation frames and
// mark the state machine "finished" (step 4); the 0x00509120 step-4 branch then
// just sets step 5 on the next frame (chunk 1).
void __attribute__((thiscall)) CMainMenuBackground_SkipTitleLogoAnim(CMainMenuBackground *self)
{
    CAnimatedSprite_ReleaseAllFrames(&self->anim_c0);   // 0x509303-0x50930b LEA ECX,[ESI+0xc0]; CALL 0x005038f0
    self->step_0c = 4;                                  // 0x509310-0x509316 MOV EAX,[0x5bc4ac] reload + store
}
RE_REPLACE_SIG(0x00509300, CMainMenuBackground_SkipTitleLogoAnim, "menu", "568bf18d8e");

// 0x00509320: thiscall, RET 0. The title-logo state advance on a background click;
// the jump table at 0x00509340 (bytes read this session: 2f935000 x2 then
// 37935000 x2) maps steps 0..3 to 0x50932f, 0x50932f, 0x509337, 0x509337:
// steps 0/1 restart at 0, steps 2/3 jump to 4 (finished). step > 3 UNSIGNED
// (0x00509326 JA -> 0x0050933e RET): negative steps take this exit too and
// change nothing (selftest 0x00509320 case 0, fixed session 125).
void __attribute__((thiscall)) CMainMenuBackground_AdvanceLogoStateOnClick(CMainMenuBackground *self)
{
    int32_t step = self->step_0c;                       // 0x509320-0x509325 CMP,0x3
    if ((uint32_t)step > 3u)                            // 0x00509326 JA (unsigned above)
        return;                                         // 0x0050933e RET, no store
    if (step <= 1)                                      // 0x50932f-0x509334 (table targets 1,2)
        self->step_0c = 0;
    else                                                // table targets 3,4 -> 0x509337
        self->step_0c = 4;                              // 0x509340 table {+0,+0,+8,+8} + 0x50932f base
}
RE_REPLACE_SIG(0x00509320, CMainMenuBackground_AdvanceLogoStateOnClick, "menu", "8b410c83f8");

// 0x00509350: thiscall ECX = *0x005fe230 (front buffer surface, set by the caller at
// 0x004e9e61-ish), no stack args, RET 0 (0x50949b), 0x80-byte local buffer
// (SUB ESP,0x80 - sig "81ec800000"). One complete main-menu frame:
// clouds -> dirty-rect restore -> background blit (until g_nDrawPage_5b7bd4 reached)
// -> buttons -> logo animation -> button input -> version line -> Esc-to-skip.
void __attribute__((thiscall)) RenderMainMenuScreen(void *dst)
{
    char buf[0x80];                                     // SUB ESP,0x80 (0x509350-0x509356)
    CMainMenuBackground *bg = (CMainMenuBackground *)g_pMenuBg_5bc4ac;   // 0x509357 MOV EAX,[0x5bc4ac]

    CMainMenuBackground_RenderScrollingClouds(bg, dst);                  // 0x50935c-0x509362 PUSH dst; CALL 0x00509040 (RET 4, chunk 1)
    CDirtyRectTracker_RestoreDirtyRectsFromSurface(g_pDirtyTracker_5bbd5c,
            bg->surf_48.surface, g_nBlitPage_5bc4d4);                    // 0x509365-0x50938a (surf = [[0x5bc4ac]+0x48])
    if ((int32_t)bg->redrawCount_04 < (int32_t)(uint8_t)g_nDrawPage_5b7bd4) {  // 0x50938d-0x50939a (signed CMP)
        CSpriteSurface_BlitTransparentTo(&bg->surf_48, dst);             // 0x50939d-0x5093a5 LEA ECX,[EAX+0x48]; CALL 0x00503550
        bg = (CMainMenuBackground *)g_pMenuBg_5bc4ac;                    // 0x5093aa reload
        ++bg->redrawCount_04;                                            // 0x5093b0 INC [EAX+4]
    }
    RenderMainMenuButtons();                                             // 0x5093b3 CALL 0x00509e40 (ECX = residue as original)
    CMainMenuBackground_UpdateAndRenderTitleLogoAnim(bg, dst);           // 0x5093b8-0x5093c0 PUSH dst; CALL 0x00509120 (chunk 1)
    Menu_UpdateButtons();                                                // 0x5093c3 CALL 0x00509f10 (global-scope rebuild, :69)

    CFontManager_SelectAndLoadFont(g_pFontManager_5b7e50, 0xa);                      // 0x50943f-0x509447 (font 0xa, RET 4)
    Strat_sprintf(buf, g_szVersionCopyright_56e93c);                     // 0x50944a-0x509456 PUSH 0x56e93c; PUSH buf; CALL 0x00528320
    CFontManager_DrawTextLine(g_pFontManager_5b7e50, buf, g_pBackBuffer_5fe230,
            0x140, 0x1d5, 1, 0);                                         // 0x509459-0x50947a (6 pushes + RET 0x18 macro :2154)

    // Esc-with-no-mouse-button opens the "really quit" path: skip the logo,
    // selection 2 (Quit), request-options flag (0x005bda78 +1), restart flag (+3).
    // NO NULL guard on *0x005bda78 in the original (MOV EDX,[5bda78]; byte[EDX+1]=1) - kept as original.
    bool escCombo = (g_KeyFlag_5ee5db == 0 || g_KeyFlag_5ee4d3 != 0) && g_KeyFlag_5ee1bb != 0; // 0x50947d-0x5094a2
    if (escCombo && g_bSpeaking_5efd7c == 0) {                           // 0x5094a4 TEST byte[0x5efd7c]
        CAnimatedSprite_ReleaseAllFrames(&bg->anim_c0);                  // 0x5094a8-0x5094b0 (inlined 0x00509300 body)
        bg->step_0c = 4;                                                 // 0x5094b5
        g_mainMenuSel_5bd504 = 2;                                        // 0x5094bb
        ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b01 = 1;                                         // 0x5094c1-0x5094c8
        ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b03 = 1;                                         // 0x5094ce-0x5094d5 (second reload, no guard)
    }
}
RE_REPLACE_SIG(0x00509350, RenderMainMenuScreen, "menu", "81ec800000");

// 0x00509610: thiscall, RET 0 (0x509647), returns this in EAX. Inits the embedded
// CAnimatedSprite (+0x30) and CSpriteSurface (+0x90), zeroes the header fields.
CMainMenuButton * __attribute__((thiscall)) CMainMenuButton_Construct(CMainMenuButton *self)
{
    CAnimatedSprite_Init(&self->anim_30);       // 0x509613-0x50961a LEA ECX,[ESI+0x30]; CALL 0x005035f0
    CSpriteSurface_Ctor(&self->surf_90);        // 0x50961f-0x509627 LEA ECX,[ESI+0x90]; CALL 0x00502ef0
    self->field_cc = 0;                         // 0x50962c-0x509637
    self->field_d0 = 0;
    self->anim_state_04 = 0;
    self->sound_count_01 = 0;
    self->clicked_02 = 0;
    self->done_03 = 0;
    self->frames_drawn_14 = 0;                  // 0x509638-0x509641 MOV [ESI+0x14],EAX (dword)
    self->p_tooltip_1c = 0;
    self->no_cd_variant_18 = 0;
    return self;                                // 0x509644 MOV EAX,ESI
}
RE_REPLACE_SIG(0x00509610, CMainMenuButton_Construct, "menu", "568bf18d4e");

// 0x00509650: thiscall, RET 0 (0x5096ab). Destroys/frees the tooltip if present,
// then tears down the embedded objects (order per asm: ReleaseAllFrames, surface
// dtor, sprite dtor).
void __attribute__((thiscall)) CMainMenuButton_Destruct(CMainMenuButton *self)
{
    CTooltipBox *tip = self->p_tooltip_1c;      // 0x509657-0x50965d MOV EDI,[ESI+0x1c] BEFORE the stores
    self->anim_state_04 = 0;                    // 0x50965f MOV WORD [ESI+4],0 (AX=0)
    self->sound_count_01 = 0;                   // 0x509664-0x509669 bytes +1/+2/+3 = 0
    self->clicked_02 = 0;
    self->done_03 = 0;
    self->frames_drawn_14 = 0;
    if (tip != 0) {                             // 0x50966b JZ (EDI vs EAX=0)
        CTooltipBox_Destruct(tip);              // 0x50966e-0x509673 LEA ECX,[EDI+0]; CALL 0x00504b20
        Mem_Free(tip);                        // 0x509676-0x50967b PUSH EDI; CALL 0x00523220
    }
    CAnimatedSprite_ReleaseAllFrames(&self->anim_30);   // 0x50967d-0x509687 LEA ECX,[ESI+0x30]; CALL 0x005038f0
    CSpriteSurface_Dtor(&self->surf_90);        // LEA ECX,[ESI+0x90]; CALL 0x00502f30
    CAnimatedSprite_ReleaseAllFrames(&self->anim_30); // LEA ECX,[ESI+0x30]; CALL 0x00503610 (thunk -> 0x005038f0)
}
RE_REPLACE_SIG(0x00509650, CMainMenuButton_Destruct, "menu", "568bf15733");

// The old RE_FUNC macro (menu.cpp:59, used by Menu_UpdateButtons at :84 which
// predates this definition) must not macro-expand the definition itself; it is
// no longer referenced after this point in this TU, so it stays undefined.
#undef CMainMenuButton_ProcessHoverAndClick
// 0x005096a0: thiscall, RET 0 (0x509849). Hover test against the button rect with
// the demo-cursor globals; while hovered the hand cursor is forced. On a left
// press with no latched choice (g_bMainMenuChoice_5bc4d0 == 0) the click is
// processed: logo state advance, tooltip teardown, animation restart, one random
// voice cue, then the 0xFF latch. Without a click the tooltip is created lazily
// (0x28-byte CTooltipBox). Off-hover clears the tooltip and resets the hover
// state (but NOT anim_state_04 semantics differ - see the branches).
void __attribute__((thiscall)) CMainMenuButton_ProcessHoverAndClick(CMainMenuButton *self)
{
    bool hover = g_CursorX_5b7874 > self->rect_x0_20          &&   // 0x5096a0-0x5096c5 (all strict)
                 g_CursorX_5b7874 < self->rect_x1_28          &&
                 g_CursorY_5b7878 > self->rect_y0_24          &&
                 g_CursorY_5b7878 < self->rect_y1_2c;
    if (!hover) {                                                 // 0x5096c7 JMP 0x50980a
        if (self->p_tooltip_1c != 0) {
            self->anim_30.frameChangedCount = 0;                  // 0x50980f-0x509817
            CAnimatedSprite_SetFrameIndex(&self->anim_30, 0);
            self->clicked_02 = 0;
            self->done_03 = 0;
            self->anim_state_04 = 0;
            CTooltipBox *tip = self->p_tooltip_1c;                // reload 0x50981f
            CTooltipBox_Destruct(tip);                            // 0x509822-0x509827
            Mem_Free(tip);                                      // 0x50982a-0x50982f
            self->p_tooltip_1c = 0;                               // 0x509834
        }
        return;
    }
    CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 1); // 0x5096d0-0x5096d8 CALL 0x004e7030
    int press = FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0);     // 0x5096e4-0x5096f0 (0x005b9cdc ADDRESS immediate, 3 NULLs)
    if (press == 0 || g_bMainMenuChoice_5bc4d0 != 0) {            // 0x5096f5-0x5096ff both jump to tail7b2
        if (self->p_tooltip_1c == 0 && self->clicked_02 == 0) {   // 0x5097b2-0x5097c0
            void *mem = Mem_Alloc(0x28);                        // 0x5097c3 CALL 0x00523420
            if (mem == 0) {
                self->p_tooltip_1c = 0;                           // 0x5097a7 (alloc-failure store)
            } else {
                char **base = *g_pMenuTooltipStrings_5ba2e8;      // 0x5097ca-0x5097d5
                const char *text = base[(int32_t)(int8_t)self->id_00 - 1]; // 0x5097dc-0x5097e4 [base + id*4 - 4]
                // 0x5097ed MOV DX,[ESI+6] + PUSH EDX (0x5097f2) = arg2 tip_x; 0x5097e8
                // MOV CX,[ESI+8] + PUSH ECX (0x5097f1) = arg3 tip_y_unused_08. The pushed
                // registers' UPPER halves stay the stale text/base pointers; the ctor takes
                // int16 args (RET 0x14, sprite.cpp rebuild), so pass the low words.
                self->p_tooltip_1c = CTooltipBox_Ctor((CTooltipBox *)mem,
                        (int16_t)self->tip_x_06, (int16_t)self->tip_y_unused_08, text, 8, 0x140); // 0x5097e4-0x5097ff
            }
        }
        return;
    }
    // click path:
    CMainMenuBackground_AdvanceLogoStateOnClick((CMainMenuBackground *)g_pMenuBg_5bc4ac); // 0x5096ff-0x509704 (reload then CALL 0x00509320)
    if (self->p_tooltip_1c != 0) {                                // 0x509709-0x509714
        self->anim_30.frameChangedCount = 0;                      // (reset BEFORE SetFrameIndex here)
        CAnimatedSprite_SetFrameIndex(&self->anim_30, 0);
        self->clicked_02 = 0;
        self->done_03 = 0;
        self->anim_state_04 = 0;
        CTooltipBox *tip = self->p_tooltip_1c;                    // 0x509728 reload
        if (tip != 0) {
            CTooltipBox_Destruct(tip);                            // 0x50972b-0x509730
            Mem_Free(tip);                                      // 0x509733-0x509738
            self->p_tooltip_1c = 0;                               // 0x50973d
        }
    }
    CAnimatedSprite_SetFrameIndex(&self->anim_30, 0);             // 0x509748-0x509750 (click frame)
    int8_t cueCount = self->sound_count_01;                       // 0x509755 MOV AL,[ESI+1] (between the flag stores)
    self->clicked_02 = 1;                                         // 0x509757
    self->done_03 = 1;                                            // 0x50975e
    if (cueCount != 0 && g_SoundVoiceVolIdx != 0 && g_SoundEnabled != 0) { // 0x509763-0x509773
        int r = Crt_Rand();                                       // 0x509776 CALL 0x005283a0
        int32_t rem = r % (int32_t)cueCount;                      // 0x50977b-0x509783 CDQ/IDIV (signed, matches C)
        // 0x509784-0x509788 builds ECX: low WORD = (WORD)[btn+0xc] + rem, UPPER half stays
        // the stale g_SoundVoiceVolIdx dword (MOV AX,[ESI+0xc] keeps it); the push
        // passes all 32 bits. channelIdx is consumed as a value; pass the low 16 bits only.
        int32_t cue = (int32_t)(uint16_t)(self->sound_cue_0c + rem);
        SoundQueueChannel(g_SoundMgr_5b78c8, cue,                        // 0x509789 ECX = g_SoundMgr_5b78c8 (*0x5b78c8)
                g_MusicVolTable_56e988[g_SoundVoiceVolIdx], // 0x50978e-0x509795 (PUSH voltable[idx])
                self->sound_pan_10);                              // 0x509798-0x50979c PUSH [ESI+0x10] = pan
    }
    self->anim_state_04 = 0x80;                                   // 0x50979f-0x5097a7 (tail7a1)
    g_bMainMenuChoice_5bc4d0 = 0xff;                              // latch the pending choice
}
RE_REPLACE_SIG(0x005096a0, CMainMenuButton_ProcessHoverAndClick, "menu", "a174785b00");

// 0x00509850: cdecl(void), RET 0 (0x509a45). One main-menu frame: tick CNetWorldSyncManager_ShutdownAndDestroyGlobal (0x0041ce00)
// on the object at 0x00574644 (address immediate), clear the cursor-style flag,
// render, then act out the latched choice. Jump table 0x00509a34 (Gh idra
// read_memory THIS session) - targets in table order:
//   choice 1 -> 0x509889 (New/Load submenu popup, id 0x12)
//   choice 2 -> 0x50992b (game-stats screen)
//   choice 3 -> 0x5099af (encyclopedia)
//   choice 4 -> 0x5098e5 (Quit: selection 2 + options flags)
// (corrects an earlier session note that had the table order 1,4,2,3 - it is 1,2,3,4.)
// All four cases first refuse while the menu movie sound handle at 0x005bc4a0
// (address, not value) is still playing; then each calls SkipTitleLogoAnim.
void __cdecl UpdateMainMenuLoop(void)
{
    CNetWorldSyncManager_ShutdownAndDestroyGlobal((void *)&g_NetSession_574644, 0);             // 0x509853-0x50985a PUSH 0; MOV ECX,imm; CALL 0x0041ce00
    g_bCursorStyleTouched_5bb404 = 0;                // 0x50985f
    RenderMainMenuScreen(g_pBackBuffer_5fe230);     // 0x509865-0x50986d MOV ECX,[0x5fe230]; CALL 0x00509350
    CMainMenuBackground *bg = (CMainMenuBackground *)g_pMenuBg_5bc4ac;   // 0x509870

    switch ((int32_t)(int8_t)g_bMainMenuChoice_5bc4d0) {   // 0x509876-0x509881 MOVSX + table dispatch
    case 1:                                             // submenu (New / Load)
        if (Sound_IsPlaying(g_SoundMgr_5b78c8, g_hMenuMovieSound_5bc4a0) != 0)   // 0x509889-0x509894 (handle ADDRESS pushed; ECX = *0x5b78c8)
            break;
        CMainMenuBackground_SkipTitleLogoAnim(bg);      // 0x509891 CALL 0x00509300
        g_mainMenuSel_5bd504 = 0xd;                     // 0x509896
        {
            void *m = Mem_Alloc(0xa8);                // 0x50989c-0x5098a7
            g_pSubMenuPopup_5b7590 = m ? CSubMenuPopup_Construct(m, 0x12) : 0; // 0x5098a9-0x5098c0 RET 4 ctor
        }
        break;
    case 2:                                             // game-stats screen
        if (Sound_IsPlaying(g_SoundMgr_5b78c8, g_hMenuMovieSound_5bc4a0) != 0) break;
        CMainMenuBackground_SkipTitleLogoAnim(bg);
        {
            void *gs = g_GameStats_5bc4a8;              // 0x50994e MOV ESI,[0x5bc4a8]
            g_bMultiplayerMode_5b8868 = 1;              // 0x509952 (canonical: camera.cpp "is_mp", menu.cpp:356)
            if (gs != 0) {                              // 0x509958-0x509968
                CGameStatsScreen_Destructor(gs);
                Mem_Free(gs);
                g_GameStats_5bc4a8 = 0;
            }
            void *m = Mem_Alloc(0x74);                // 0x50996d-0x509978
            g_GameStats_5bc4a8 = m ? CGameStatsScreen_Constructor(m) : 0;
        }
        g_IsSinglePlayerCustom_574b34 = 0;                             // 0x509986-0x509991
        g_IsMultiplayer_574b38 = 0;
        g_mainMenuSel_5bd504 = 5;                       // 0x509997
        break;
    case 3:                                             // encyclopedia
        if (Sound_IsPlaying(g_SoundMgr_5b78c8, g_hMenuMovieSound_5bc4a0) != 0) break;
        CMainMenuBackground_SkipTitleLogoAnim(bg);
        OpenEncyclopediaScreen(0);                      // 0x5099c4-0x5099c9 XOR ECX; CALL 0x004f8b70 (screens.cpp:2031)
        break;
    case 4:                                             // Quit
        if (Sound_IsPlaying(g_SoundMgr_5b78c8, g_hMenuMovieSound_5bc4a0) != 0) break;
        CMainMenuBackground_SkipTitleLogoAnim(bg);
        g_mainMenuSel_5bd504 = 2;                       // 0x5098f4
        ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b01 = 1;                        // 0x5098fa-0x509901 (no NULL guard, as original)
        ((FlagsView5bda78 *)g_pMenuEngine_5bda78)->b03 = 1;                        // 0x509907-0x50990e (second reload)
        break;
    default:                                            // 0x50987f JA -> tail 0x5099d5
        break;
    }

    // tail 0x5099d5: any mouse press while a voice is speaking skips the logo.
    if (g_bSpeaking_5efd7c != 0 &&
        (FM_GetLeftPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0 ||
         FM_GetRightPress((void *)&g_pMouseHookMgr_5b9cdc, 0, 0, 0) != 0 ||
         g_pMouseState_5b9cd4[5] != 0)) {               // 0x5099d5-0x5099f9 (MOV EAX,[0x5b9cd4]; CMP byte[EAX+5],0)
        bg = (CMainMenuBackground *)g_pMenuBg_5bc4ac;   // 0x5099fb reload
        if (bg->step_0c < 4)                            // 0x509a04 CMP [EAX+0xc],3; JG
            CMainMenuBackground_SkipTitleLogoAnim(bg);  // 0x509a0a
    }
    if (g_bCursorStyleTouched_5bb404 == 0)              // 0x509a12-0x509a17
        CursorGallery_SetCursorStyle((CMouseCursorGallery *)((ObjView5b78dc *)g_pCursorGallery_5b78dc), 0); // 0x509a1a-0x509a22
    // 0x509a45 RET: the choice byte is NOT cleared here - 0x00509f10 turns a
    // completed button animation into [0x5bc4d0] = button id (menu.cpp:11), and
    // ResetAllMainMenuButtons (0x00509f80, below) clears it when the menu exits.
}
RE_REPLACE_SIG(0x00509850, UpdateMainMenuLoop, "menu", "535633d2b9");

// 0x00509a50: cdecl(void), RET 0 (0x509e3c). Loads the four main-menu button
// frame sets + surfaces from the button archive at 0x005b85e0 and lays out their
// hover rects from the first frame's rcDest. EBX=1 is set once at 0x509a58 and
// is still 1 everywhere below (all byte stores of "1" are BL, and EBX doubles as
// the LoadFrames count-flag arg 4 = 1). Geometry sources: [[btn+0x34]] = the
// animation's cached +0x04 frame (CAnimatedSprite.currentFrame, sprite.h:139);
// its rect is rcDest (CSpriteSurface +0x04.., same access as chunk 1 at :5552).
// CD-less variant (g_cdRomDriveReady_5f00bc==0 && g_hasCdCheck!=0, gate evaluated twice:
// 0x509b1f before button 1, 0x509c3f before button 2; button 3 has none): fewer frames
// instead of the animation, plus +0x18 = 1.
void __cdecl InitMainMenuButtons(void)
{
    CMainMenuButton **buttons = g_pMainMenuButtons_5b7fec;   // 0x509a50 MOV EAX,[0x5b7fec]
    CAnimatedSprite *an;
    CSpriteSurface *cur;
    int screenH;

    // ---- button 0 (New game): chunks 29..33, surface chunk 35 (0x23) ----
    CAnimatedSprite_LoadFramesFromArchive(&buttons[0]->anim_30,
            29, g_pMenuButtonArchive_5b85e0, 5, 1, 0, 0);    // 0x509a62-0x509a84 (PUSH 0,0,1,5,arch,29; CALL 0x00503620)
    an = &buttons[0]->anim_30; cur = an->currentFrame;       // 0x509a89 MOV EAX,[0x5b7fec]; MOV EAX,[EAX]; MOV ECX,[EAX+0x34]
    buttons[0]->rect_y0_24 = cur->rcDest.top;                // 0x509a97 [[btn+0x34]+8]
    buttons[0]->rect_x0_20 = cur->rcDest.right - 0x46;       // 0x509aa3 [[btn+0x34]+0xc] - 0x46
    buttons[0]->rect_x1_28 = cur->rcDest.right;              // 0x509aae
    screenH = g_nScreenHeight_5b7834;                        // 0x509ab4 MOVSX WORD
    buttons[0]->rect_y1_2c = screenH;
    buttons[0]->tip_x_06 = 0x64;                             // 0x509abc-0x509ac7 WORDs +6/+8
    buttons[0]->tip_y_unused_08 = 0x15e;
    buttons[0]->id_00 = 1;                                   // 0x509ae6 MOV byte[EDX],BL (BL=1)
    buttons[0]->sound_cue_0c = 9;                            // 0x509aec
    buttons[0]->sound_pan_10 = 0xfffffe70;                   // 0x509af2
    buttons[0]->sound_count_01 = 1;                          // 0x509af6 MOV byte[EDX+1],BL
    // MSVC interleaves this call: the three pushes at 0x509a79/7b/82 (PUSH 0,
    // PUSH 0x005b85e0, PUSH 0x23 = chunk 35) sit between the LoadFrames pushes and
    // are consumed only by MOV ECX,[ECX]; ADD ECX,0x90 (0x509b06-08) +
    // CALL 0x00502f80 (0x509b0e). Siblings prove the same shape with chunks 45/37
    // (0x509b57, 0x509ba0) - button 0's chunk index is 0x23, not 1.
    SpriteSheet_Load3(&buttons[0]->surf_90, 0x23, g_pMenuButtonArchive_5b85e0, 0);

    // 0x509b11-0x509b1c: CALL 0x00522e80 (screens.cpp CDRom_ReverifySetupFiles) - result-free
    CDRom_ReverifySetupFiles();

    // ---- button 1 (Load): CD variant chunks 17..28 (anim) vs 43 (flat) ----
    if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {       // 0x509b1f-0x509b2c (two gates)
        CAnimatedSprite_LoadFramesFromArchive(&buttons[1]->anim_30,
                43, g_pMenuButtonArchive_5b85e0, 1, 1, 0, 0);// 0x509b2e-0x509b47
        SpriteSheet_Load3(&buttons[1]->surf_90, 45, g_pMenuButtonArchive_5b85e0, 0); // 0x509b48-0x509b6c
        buttons[1]->no_cd_variant_18 = 1;                    // 0x509b6d MOV byte[EDX+0x18],BL
    } else {
        CAnimatedSprite_LoadFramesFromArchive(&buttons[1]->anim_30,
                17, g_pMenuButtonArchive_5b85e0, 12, 1, 0, 0);// 0x509b72-0x509b8f
        SpriteSheet_Load3(&buttons[1]->surf_90, 37, g_pMenuButtonArchive_5b85e0, 0); // 0x509b90-0x509ba2
    }
    an = &buttons[1]->anim_30; cur = an->currentFrame;       // 0x509ba3-0x509bb0
    buttons[1]->rect_y0_24 = cur->rcDest.top;                // 0x509bb1
    buttons[1]->rect_x0_20 = cur->rcDest.left + 0xa;         // 0x509bbd
    buttons[1]->rect_x1_28 = cur->rcDest.right - 0xa;        // 0x509bc8
    screenH = g_nScreenHeight_5b7834;                        // 0x509bce
    buttons[1]->rect_y1_2c = screenH - 0x1e;
    buttons[1]->tip_x_06 = 0xee;                             // 0x509bd6-0x509be1
    buttons[1]->tip_y_unused_08 = 0x164;
    buttons[1]->id_00 = 2;                                   // 0x509c00 MOV byte[EDX],2
    buttons[1]->sound_cue_0c = 4;                            // 0x509c07
    buttons[1]->sound_pan_10 = 0xffffff9c;                   // 0x509c0d
    buttons[1]->sound_count_01 = 1;                          // 0x509c13 (BL)

    // ---- button 2 (Chronicles/Stats): CD variant 0..6 vs 42 ----
    if (g_cdRomDriveReady_5f00bc == 0 && g_hasCdCheck != 0) {       // 0x509c3f-0x509c4c (re-evaluated)
        CAnimatedSprite_LoadFramesFromArchive(&buttons[2]->anim_30,
                42, g_pMenuButtonArchive_5b85e0, 1, 1, 0, 0);// 0x509c4e-0x509c67
        SpriteSheet_Load3(&buttons[2]->surf_90, 47, g_pMenuButtonArchive_5b85e0, 0); // 0x509c68-0x509c7e (0x2f)
        buttons[2]->no_cd_variant_18 = 1;                    // 0x509c7f
    } else {
        CAnimatedSprite_LoadFramesFromArchive(&buttons[2]->anim_30,
                0, g_pMenuButtonArchive_5b85e0, 7, 1, 0, 0); // 0x509c84-0x509c9f
        SpriteSheet_Load3(&buttons[2]->surf_90, 39, g_pMenuButtonArchive_5b85e0, 0); // 0x509ca0-0x509cb2 (0x27)
    }
    an = &buttons[2]->anim_30; cur = an->currentFrame;
    buttons[2]->rect_y0_24 = cur->rcDest.top;                // 0x509cc3
    buttons[2]->rect_x0_20 = cur->rcDest.left + 0x1e;        // 0x509cd0 (ff+4)
    buttons[2]->rect_x1_28 = cur->rcDest.left + 0x78;        // 0x509d14 (ALSO from ff+4 - verified)
    screenH = g_nScreenHeight_5b7834;                        // 0x509d1a
    buttons[2]->rect_y1_2c = screenH - 0x1e;
    buttons[2]->tip_x_06 = 0x199;                            // 0x509d22-0x509d2d
    buttons[2]->tip_y_unused_08 = 0x16b;
    buttons[2]->id_00 = 3;                                   // 0x509d59
    buttons[2]->sound_cue_0c = 5;                            // 0x509d60
    buttons[2]->sound_pan_10 = 0x64;                         // 0x509d66
    buttons[2]->sound_count_01 = 1;                          // 0x509d6c (BL)

    // ---- button 3 (Quit/Options): chunks 7..16, surface chunk 41 ----
    // MSVC interleaves this call: the six pushes at 0x509cda-0x509ce9 (start 7,
    // arch, count 10, 1,0,0) are consumed only by the CALL 0x00503620 at 0x509d81;
    // the geometry/tip stores below sit between them. Stack balanced; order of
    // the stores here is irrelevant (disjoint fields).
    CAnimatedSprite_LoadFramesFromArchive(&buttons[3]->anim_30,
            7, g_pMenuButtonArchive_5b85e0, 10, 1, 0, 0);
    an = &buttons[3]->anim_30; cur = an->currentFrame;
    buttons[3]->rect_y0_24 = cur->rcDest.top + 0x14;         // 0x509d92-0x509d98 (ff+8 + 0x14)
    buttons[3]->rect_x0_20 = cur->rcDest.left + 0xa;         // 0x509da3
    buttons[3]->rect_x1_28 = cur->rcDest.right - 0x3c;       // 0x509dae (ff+0xc)
    screenH = g_nScreenHeight_5b7834;                        // 0x509db4
    buttons[3]->rect_y1_2c = screenH;                        // (no SUB here, unlike buttons 1/2)
    buttons[3]->tip_x_06 = 0x229;                            // 0x509dbc-0x509dc7
    buttons[3]->tip_y_unused_08 = 0x17d;
    buttons[3]->id_00 = 4;                                   // 0x509dfc
    buttons[3]->sound_cue_0c = 8;                            // 0x509e03
    buttons[3]->sound_pan_10 = 0x190;                        // 0x509e09
    buttons[3]->sound_count_01 = 1;                          // 0x509e0f (BL)
    SpriteSheet_Load3(&buttons[3]->surf_90, 41, g_pMenuButtonArchive_5b85e0, 0); // 0x509e1b-0x509e2d (0x29)
    // 0x509e32-0x509e37: POP EBX; POP ESI; RET - no CDRom gate for buttons 2/3 here
    // beyond the re-evaluation above; the variant choice is ALL that differs.
}
RE_REPLACE_SIG(0x00509a50, InitMainMenuButtons, "menu", "a1ec7f5b00");

// 0x00509e40: cdecl(void), RET 0 (loop tail 0x509ef9-0x509eff, RET 0x509f08).
// Draws the four buttons: ESI is the BYTE OFFSET into the pointer array
// (ADD ESI,4 0x509ef9; CMP ESI,0x10 0x509efc) -> exactly 4 iterations,
// no NULL test on the entries (as original).
void __cdecl RenderMainMenuButtons(void)
{
    for (int esi = 0; esi < 0x10; esi += 4) {             // 0x509ef9-0x509eff
        CMainMenuButton *btn = g_pMainMenuButtons_5b7fec[esi >> 2];  // [0x5b7fec] reloaded each call (0x509e5b/0x509e73/0x509ea1)
        RECT *rc = CAnimatedSprite_BlitIfFrameChanged(&btn->anim_30,
                g_pBackBuffer_5fe230, (int8_t)g_nBlitPage_5bc4d4,
                (int32_t)g_nDrawPage_5b7bd4);             // 0x509e47-0x509e68 (CALL 0x00503d50); EDI = EAX 0x509e7a = RECT* return
        CSpriteSurface_BlitTransparentTo(&btn->surf_90,
                g_pBackBuffer_5fe230);                   // 0x509e6d-0x509e85 (CALL 0x00503550); its EAX survives but only the
                // low byte matters below and 0x509e8e MOV AL,[0x5bc4d4] replaces it: the upper 24 bits are
                // pushed as AddDirtyRect's "page" arg, whose uint8_t half is therefore g_nBlitPage (NOT the blit result).
        if (rc != 0) {                                    // CMP EDI,EBP 0x509e8a; JZ else 0x509e8c
            // 0x509e8e-0x509e9c: MOV AL,[0x5bc4d4]; ECX=tracker; PUSH EBP(0); PUSH EAX; PUSH EDI(rc);
            // CALL 0x004fed10 (RET 0xc).
            CDirtyRectTracker_AddDirtyRect(g_pDirtyTracker_5bbd5c, rc,
                    (uint8_t)g_nBlitPage_5bc4d4, 0);
            btn->frames_drawn_14 = 0;                     // 0x509ea1-0x509eaa: btn reloaded into EDX, MOV [EDX+0x14],EBP(0)
        } else if ((uint32_t)btn->frames_drawn_14 <
                   (uint32_t)(uint8_t)g_nDrawPage_5b7bd4) {  // 0x509eaf-0x509ec2 (XOR ECX; MOV CL,[0x5b7bd4]; CMP; JNC 0x509ef9)
            CAnimatedSprite_BlitCurrentFrame(&btn->anim_30, g_pBackBuffer_5fe230); // 0x509eca-0x509ece (CALL 0x00503ae0)
            CSpriteSurface_BlitTransparentTo(&btn->surf_90, g_pBackBuffer_5fe230); // 0x509ed3-0x509ee8 (result unused here)
            ++btn->frames_drawn_14;                       // 0x509ef3-0x509ef6 INC [EAX+0x14]
        }
    }
}
RE_REPLACE_SIG(0x00509e40, RenderMainMenuButtons, "menu", "555633ed57");

#undef ResetAllMainMenuButtons                            // macro at :2263 (call sites 2653/2766/5031/5444
                                                          // are all earlier in this TU and hit the patched VA)
// 0x00509f80: cdecl(void), RET 0 (0x509ff5). ALWAYS clears the latched choice
// first (store before the array NULL test, 0x509f80-0x509f8d), then per-button
// restarts the animation and clears the hover state (no tooltip teardown here).
void __cdecl ResetAllMainMenuButtons(void)
{
    g_bMainMenuChoice_5bc4d0 = 0;                         // 0x509f80-0x509f8d (first, unconditionally)
    CMainMenuButton **buttons = g_pMainMenuButtons_5b7fec; // 0x509f8e MOV EAX,[0x5b7fec]
    if (buttons != 0) {
        for (int esi = 0; esi < 0x10; esi += 4) {         // EDI byte offset, CMP 0x10 (0x509fef)
            CMainMenuButton *btn = buttons[esi >> 2];
            if (btn != 0) {                               // 0x509f95 test
                btn->anim_30.frameChangedCount = 0;       // 0x509f9a-0x509fa2
                CAnimatedSprite_SetFrameIndex(&btn->anim_30, 0); // 0x509fa5-0x509fad CALL 0x00503e30
                btn->clicked_02 = 0;
                btn->done_03 = 0;
                btn->anim_state_04 = 0;
            }
        }
    }
}
RE_REPLACE_SIG(0x00509f80, ResetAllMainMenuButtons, "menu", "a1ec7f5b00");

// 0x0050af80: cdecl(void), RET 0 (0x50b029). Presents the front buffer.
// Fullscreen (g_unk_5fe364 != 0): flip - software-cursor-aware when the manager
// exists (0x004e2d50, cursor.cpp), else a raw vtable+0x2c Flip on the primary
// surface with the front buffer as pTargetOverride and flags 1. When g_unk_5fe240
// != 0 BOTH page-parity globals toggle (double-buffered restore scheme), else
// g_nBlitPage_5bc4d4 goes to 0. Windowed: with the manager, one dirty-rect blit
// through 0x004e3080; else vtable+0x14 Blt (primary <- front, screen RECT both
// sides, DDBLT_WAIT 0x01000000) - then the blit page resets to 0.
void __cdecl FlipOrBlitPrimarySurface(void)
{
    CSoftwareCursorManager *mgr = g_pSoftwareCursorManager;   // *0x00574be0 (input.h:112)
    if (g_unk_5fe364 != 0) {                                  // 0x50af80-0x50af86 (menu_widgets.h:427)
        if (mgr != 0) {                                       // 0x50af89-0x50af95
            CSoftwareCursorManager_FlipWithSoftwareCursor(mgr, 0, 1); // cursor.h:273 / cursor.cpp:990 (0x004e2d50)
        } else {
            DDSurf_Flip((IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c,
                    (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, 1);  // CALL [ECX+0x2c] (cursor.h:234)
        }
        if (g_unk_5fe240 != 0) {                              // 0x50afab-0x50afb1
            g_unk_5fe248 = (g_unk_5fe248 == 0) ? 1 : 0;       // 0x50afb3-0x50afc6
            g_nBlitPage_5bc4d4 = (g_nBlitPage_5bc4d4 == 0) ? 1 : 0; // 0x50afc9-0x50afda
            return;                                           // 0x50afdb JMP 0x50b029
        }
        g_nBlitPage_5bc4d4 = 0;                               // 0x50afdd-0x50afe3
        return;
    }
    if (mgr != 0) {                                           // 0x50afe8-0x50aff4
        CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor(mgr,
                g_pScreenRect_5b9e60,
                (IDirectDrawSurface2 *)g_pBackBuffer_5fe230,
                g_pScreenRect_5b9e60, 1);                     // cursor.h:274 / cursor.cpp:1122 (0x004e3080)
        g_nBlitPage_5bc4d4 = 0;                               // 0x50b000-0x50b006
        return;
    }
    DDSurf_Blt((IDirectDrawSurface2 *)g_pPrimarySurface_5fe22c, g_pScreenRect_5b9e60,
            (IDirectDrawSurface2 *)g_pBackBuffer_5fe230, g_pScreenRect_5b9e60,
            0x1000000, 0);                                    // CALL [ECX+0x14] (cursor.h:225)
    g_nBlitPage_5bc4d4 = 0;                                   // 0x50b021-0x50b027
}
RE_REPLACE_SIG(0x0050af80, FlipOrBlitPrimarySurface, "menu", "a164e35f00");

// 0x0050b030: cdecl(void), RET 0 (tail 0x50b30c-0x50b316: POP EDI/ESI/EBP/EBX,
// ADD ESP,0x3748, RET). Original frame SUB ESP,0x3748
// (sig "b848370000"): buf2[0x100] at F+0x000, OFSTRUCT (20 bytes, cBytes=0x88
// capacity value) at F+0x104, path1[0x100] at F+0x188, the stack SmackPlayer at
// F+0x288..F+0x3748 (0x34C0; see the SmackPlayerFrame comment above).
// Plays the campaign intro/interstitial movie for the CURRENT BIOME (g_wCurrentBiomeId
// keys the table at 0x0056e9b8 - 6 entries read via Ghidra this session), only
// when the game type is 1, cutscenes are on, and the current player's
// "watched" flag (stats table record +0x40) is set.
// RE_SELFTEST_SKIP(0x0050b030): (136i s424) every guard before the file probe
// (0x0050b03a-0x0050b0bf: game type, cutscenes, 0x00544e90, g_GameStats record +0x40,
// the biome scan of the FMV table) returns with NOTHING written, so driving them only
// yields the WEAK all-no-op signal; past it the body calls the kernel32 OpenFile IAT
// probe 0x0060054c (0x0050b13c) on a CD-prefixed path, then the live sound-manager
// stream slots (0x00520a60/0x00520bb0 pairs), D3DApp_SetCooperativeLevel 0x00421720
// and the whole Smack player (0x0051d2f0/0x0051d320/0x0051d880/0x0051dcd0). The entry
// also runs the __alloca helper 0x00528d40 with a 0x3748 frame probe. In-game A/B.
void __cdecl PlayCampaignMissionFMV(void)
{
    if (g_nGameType_5b9a1c != 1) return;                  // 0x50b03a load; CMP EAX,1 0x50b042; JNZ tail 0x50b046
    if (g_bCutscenesEnabled_5b78cc == 0) return;          // 0x50b04c-0x50b053 (JZ tail)
    if (g_dwCutscenesConfig_544e90 == 0) return;          // 0x50b059-0x50b060 (JZ tail)
    if (g_GameStats_5bc4a8 == 0) return;                  // 0x50b066-0x50b06e (JZ tail)
    // stats+0x28 -> record table; record size 0xb4: LEA [EAX+EAX*4] then [EAX+EAX*8]
    // = *0x2d, then [ECX+EAX*4+0x40] -> *0xb4 + 0x40. Active index = (int8)[stats+2].
    // (0x50b074 MOVSX byte[ECX+2]; 0x50b078 MOV ECX,[ECX+0x28]; 0x50b07b-0x50b07e;
    //  0x50b081 MOV EDX,[ECX+EAX*4+0x40]; TEST/JZ 0x50b085-0x50b087.)
    uint8_t *stats = (uint8_t *)g_GameStats_5bc4a8;
    int32_t playerIdx = (int32_t)(int8_t)stats[2];        // 0x50b074 MOVSX
    uint8_t *table = *(uint8_t **)(stats + 0x28);         // 0x50b078
    if (*(int32_t *)(table + playerIdx * 0xb4 + 0x40) == 0) return;  // 0x50b081 load; JZ tail 0x50b087

    int32_t count = g_dwFMVTableCount_56ea00;             // 0x50b08d load; TEST 0x50b095
    if (count <= 0) return;                               // 0x50b097 JLE tail
    int16_t biome = g_wCurrentBiomeId;                    // 0x50b09d MOVSX WORD [0x5bb400]
    int32_t idx = 0;
    while (idx < count && g_FMVTable_56e9b8[idx].biomeId != (int32_t)biome)
        ++idx;                                            // 0x50b0a9-0x50b0b3 (found JZ 0x50b0c0; INC EDX 0x50b0ad; ADD EAX,0xc)
    if (idx == count) return;                             // not-found: inline POP/ADD ESP/RET 0x50b0b5-0x50b0bf
    const FMVTableEntry *ent = &g_FMVTable_56e9b8[idx];

    char path1[0x100];                                    // buffer at [ESP+0x198] (LEA 0x50b0ca); inline strcpy/strcat from 0x50b0c0
    strcpy(path1, g_szCdPrefix_5f0000);
    strcat(path1, ent->movie1);                           // movie1 = [idx*0xc + 0x56e9bc] = entry+4
    OFSTRUCT ofs;                                         // at [ESP+0x114] (LEA 0x50b11f, PUSHED 0x50b129); rest NOT zeroed (as original)
    ofs.cBytes = 0x88;                                    // 0x50b133 MOV byte [ESP+0x118],0x88 (OFSTRUCT size)
    if (OpenFile(path1, &ofs, 0x4000) == HFILE_ERROR)     // OF_READ; PUSH 0x4000 0x50b0d7, path PUSHED 0x50b13b, CALL [0x0060054c] 0x50b13c (stdcall)
        return;                                           // CMP EAX,-1 0x50b142; JZ tail 0x50b145; no close (OF_READ-style probe leaves no handle)
    // 0x50b14b-0x50b171: the original re-runs the identical search and the idx != count test.
    // Reproduce exactly: JLE 0x50b16f skips the loop with EDX=0 when count <= 0, then
    // CMP EDX,ECX: count == 0 exits here, a NEGATIVE count proceeds with idx = 0
    // (`while (idx < count)` reproduces both; nothing modifies 0x56ea00 in between,
    // so in practice the second test just rediscovers the same idx).
    count = g_dwFMVTableCount_56ea00;
    idx = 0;
    while (idx < count && g_FMVTable_56e9b8[idx].biomeId != (int32_t)biome)
        ++idx;
    if (idx == count) return;
    ent = &g_FMVTable_56e9b8[idx];

    // stop and destroy the music streams (handle SLOTS; their addresses are the
    // values passed - precedent menu.cpp:2417 with Sound_Pause)
    // (0x50b177-0x50b1d2: three PUSH-slot / CALL 0x00520a60 / CALL 0x00520bb0 pairs, ECX=[0x005b78c8])
    Sound_Stop(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0);
    Sound_DestroyStream(g_SoundMgr_5b78c8, (void *)g_hMenuMusic_5bc1f0);
    Sound_Stop(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408);
    Sound_DestroyStream(g_SoundMgr_5b78c8, (void *)g_hGameMusicA_5bb408);
    Sound_Stop(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60);
    Sound_DestroyStream(g_SoundMgr_5b78c8, (void *)g_hGameMusicB_5b7a60);

    SmackPlayerFrame player;                             // F+0x288 in the original frame (LEA ECX,[ESP+0x298] 0x50b1d7)
    CSmackMoviePlayer_Constructor(&player);                           // 0x50b1de CALL 0x0051d2f0 (thiscall, no stack args, RET 0)
    D3DApp_SetCooperativeLevel(g_pD3DApp_5b89c0, 1);     // 0x50b1e3-0x50b1f0 (MOV ECX,[0x5b89c0] 0x50b1e3; MOV EDX,1 0x50b1e9; CALL 0x00421720; result not tested)
    CSmackMoviePlayer_InitDisplayAndSurfaces(&player, g_pD3DApp_5b89c0, g_pUnk5fe220,
            0x280, 0x1e0);                               // 0x50b1f3-0x50b211 PUSH 0x1e0/0x280/[0x5fe220]/[0x5b89c0], CALL 0x0051d320 (RET 0x10);
                                         // result IGNORED here exactly like the original - the
                                         // RE_WRAP guard at 0x0051d880 (smack_player.cpp:43) then
                                         // refuses to play when the setup failed (documented fix).
    char buf2[0x100];                                    // buffer at [ESP+0x10] = F+0x000; rebuild block 0x50b216-0x50b275
    strcpy(buf2, g_szCdPrefix_5f0000);
    strcat(buf2, ent->movie1);                           // PUSH 0x1 at 0x50b243 happens BEFORE the strcat finishes (MSVC interleaved pushes, like 0x509cda)
    CSmackMoviePlayer_PlayMovieFile(&player, buf2, 1);                  // LEA EAX,[ESP+0x14]/PUSH EAX 0x50b26e-0x50b275; LEA ECX,[ESP+0x2a0] (slot E-0x34c0) 0x50b278; CALL 0x0051d880 0x50b27f (RET 8, skippable = 1)
    if (ent->movie2 != 0) {                              // 0x50b284 MOV EBX,[EBX+0x56e9c0] (entry+8); TEST 0x50b28a; JZ 0x50b2f2 0x50b28c (table read_memory: only biome 0x18 has one)
        strcpy(buf2, g_szCdPrefix_5f0000);
        strcat(buf2, ent->movie2);                       // 0x50b28e-0x50b2dd (PUSH 0x1 0x50b2a2, interleaved again)
        CSmackMoviePlayer_PlayMovieFile(&player, buf2, 1);              // LEA EAX/PUSH 0x50b2dc-0x50b2e3; LEA ECX 0x50b2e6; CALL 0x0051d880 0x50b2ed
    }
    CSmackMoviePlayer_Cleanup(&player, 1);                     // 0x50b2f2-0x50b2fb PUSH 1, LEA ECX,[ESP+0x29c], CALL 0x0051dcd0 (RET 4)
    CSmackMoviePlayer_Destructor(&player);                           // 0x50b300-0x50b307 LEA ECX,[ESP+0x298], CALL 0x0051d310 (thiscall, RET 0)
    // 0x50b30c-0x50b316 tail (the cooperative level is NOT restored here)
}
RE_REPLACE_SIG(0x0050b030, PlayCampaignMissionFMV, "menu", "b848370000");

// ============================================================================
// I122 / M046 leftover: 0x005059a0 CFileDialogScreen_UpdateAndRender (783 B,
// 0x5059a0..0x505cae read IN FULL this session). thiscall(ECX = self), plain
// RET. The popup_trace RE_WRAP_ENV for this address is removed; the
// STRAT_RE_TRACE_POPUP before/after log is embedded below instead (same
// format as popup_trace.cpp:31-47).
// Two jump tables verified with Ghidra read_memory:
//  - state switch 0x505cb0: 9 dwords (states 0..8); signed byte, JA-guard at
//    0x505a21 sends state<0 or >8 straight to the tail.
//  - kind switch (state 0 only) [self+0x42]: 0x505ba9 guards kind<0 || >0xe,
//    CL = byte map at 0x505cec, 15 bytes for kinds 0..0xe (PT5, read from
//    strat.exe: 00 05 01 05 02 05 05 05 05 05 05 03 05 05 04, then the 0x90
//    pad), sub-table 0x505cd4 = {0x505c3c,0x505c08,0x505bd9,0x505bc1,
//    0x505c70,0x505c88}. So the keys are 0, 2, 4, 0xb, 0xe -> blocks and
//    1,3,5..0xa,0xc,0xd -> tail (Ghidra labels caseD_b / caseD_e agree).
//    PT5: an older read dropped one 05 and wired the blocks to 0xa/0xd, so the
//    Single Mission "custom fort" dialog (kind 0xb, mpsetup.cpp:2473) never set
//    [0x5bd504] = 0xb and the pick was lost; kind 0xe is menu.cpp:572.
// Slot math (base E-0x14: SUB ESP,8 + PUSH EBP/ESI/EDI): locals E-0x8/E-0x4
// = the two 0x506420 outputs (asm.py "?": 2 pushes were in flight for the
// CALL at 0x505a8a, none at the 0x505af8/505afc reloads).
// ============================================================================
// (inside the file-scope anonymous namespace that ends this file)

#define CfdInitTransition   RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00505d00) // CFileDialogScreen_InitTransitionAndFileList (dialogs.cpp)
#define CfdStepOpen         RE_FUNC(char (__attribute__((thiscall)) *)(void *), 0x00506130)  // ..._StepOpenTransition
#define CfdRenderBgList     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00506250)  // ..._RenderBackgroundAndList
#define CfdHitTestMask      RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005063c0)  // ..._HitTestMaskAtCursor
#define CfdProcessInput     RE_FUNC(void (__attribute__((thiscall)) *)(void *, uint32_t *, int32_t *), 0x00506420) // ..._ProcessMainDialogInput (RET 8)
#define CfdRenderPath       RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00507320)  // ..._RenderCurrentDirectoryPath
#define CfdRenderArrows     RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00507660) // ..._RenderScrollArrows (PUSH [0x5fe230])
#define CfdRenderEditBox    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00507b60)  // ..._RenderFileNameEditBox
#define CfdDestruct         RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00505770)  // ..._Destruct (dialogs.cpp)
#define CfdConfirmInit      RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x005086b0)
#define CfdConfirmStep      RE_FUNC(char (__attribute__((thiscall)) *)(void *), 0x00508830)
#define CfdConfirmRender    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508950)
#define CfdConfirmInput     RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00508ac0)
#define DialogTickNetLobby  RE_FUNC(void (__attribute__((thiscall)) *)(void *self, int), 0x00517a80) // 1126 #5: RET 0x4 at 0x00517c3a/0x00518143 + ECX = the setup screen (0x005059e9 MOV ECX,[0x5b7cec]; PUSH EDI; CALL 0x00517a80) -> thiscall(self,int), NOT cdecl

#undef CFileDialogScreen_UpdateAndRender   // the RE_FUNC macro (line 2114) steps aside for
                                           // the body below; call sites 2611/4985 keep the
                                           // macro and reach the hook by address

// RE_SELFTEST_SKIP(0x005059a0): (136i s424) dispatcher over the dialog state byte
// +0x40 and kind byte +0x42; every arm needs live game state: the file-dialog list
// and DDraw surfaces (0x00505d00/0x00506130/0x005063c0/0x00506250/0x00507660/
// 0x00506420/0x00507320/0x00507b60), the live CNetWorldSyncManager (0x0041cef0 with
// 0x00574644/0x005b7cec+0x1bc, 0x00517a80), writes through g_pObj_5b7cec /
// g_pGameModeState_5b78d0 / g_pMenuEngine_5bda78 / g_pMenuBg_5bc4ac and
// RenderMainMenuScreen 0x00509350, and the destroy tail frees g_pFileDialog through
// 0x00523220 (Q52 heap-pointer drift). In-game A/B instead.
void __attribute__((thiscall)) CFileDialogScreen_UpdateAndRender(void *self)
{
    uint8_t *o = (uint8_t *)self;
    uint32_t loc8 = 0;                     // local [ESP+0xc] = E-0x8
    int32_t loc4 = 0;                      // local [ESP+0x10] = E-0x4; the 1998 frame leaves it
                                           // UNWRITTEN when 0x505a76 skips CfdProcessInput and
                                           // 0x00505af8 reads it anyway (M144-39 row) - pinned 0
                                           // per the never-mimic-uninitialised rule.
    // 127i-18: the NULL test branches to 0x00505ca8, which is BEHIND the destroy tail
    // at 0x00505c88: a NULL this skips the g_pFileDialog destroy as well (the rebuild
    // fell out of the big if and ran it every frame -> diff_emulate call#0 new 0x505770
    // with ecx = the [0x5b7a80] value, and [0x5b7a80] cleared only on the new side).
    if (self == NULL)
        return;                            // 0x5059b0 JZ 0x00505ca8
        // trace (popup_trace.cpp replacement, same env var + same log):
        static int traceOn = -1;
        if (traceOn < 0)
            traceOn = GetEnvironmentVariableA("STRAT_RE_TRACE_POPUP", 0, 0) != 0;
        int before = (int)(signed char)o[0x40];                           // popup_trace.cpp:38
        if (g_GameMode_5ba2dc == 2 || g_GameMode_5ba2dc == 8) {           // 0x5059b6..c1
            CursorGallery_RestoreCursorBackground(
                (CMouseCursorGallery *)(void *)g_pCursorGallery_5b78dc,   // 0x5059c3..cf
                                                  (void *)g_pBackBuffer_5fe230); // RET 4
        }
        if (o[0x42] == 0xb && g_NetSession_574644 != NULL                 // 0x5059d4..ff
            && (RE_FUNC(void (__attribute__((thiscall)) *)(void *),
                         0x0041cef0)(g_NetSession_574644),
                g_pObj_5b7cec != NULL && g_pObj_5b7cec[0x1bc] == 3)) {
            DialogTickNetLobby(g_pObj_5b7cec, 1);                         // 0x5059e9 MOV ECX,[0x5b7cec]; 0x505a01 PUSH 1; 0x505a02 CALL
        }
        if (g_pModalDialog_5b9a18 == NULL) {                              // 0x505a14 JNZ tail
            int st = (int)(signed char)o[0x40];                           // 0x505a1a MOVSX
            if ((unsigned)st <= 8u) {
                switch (st) {
                case 1:                                                  // 0x505a2e
                    CfdInitTransition(self); o[0x40] = 2; goto trace_ret;
                case 2:                                                  // 0x505a40
                    if (CfdStepOpen(self) != 0) { o[0x40] = 3; goto trace_ret; }
                    goto out;                                             // JZ 0x505ca8
                case 3: {                                                // 0x505a5a
                    CfdHitTestMask(self);
                    CfdRenderBgList(self);
                    CfdRenderArrows(self, (void *)g_pBackBuffer_5fe230);
                    if (g_pModalDialog_5b9a18 == NULL)                    // 0x505a76
                        CfdProcessInput(self, &loc8, &loc4);              // 0x505a7e..8a
                    CfdRenderPath(self);                                  // 0x505a91
                    CfdRenderEditBox(self);                               // 0x505a98
                    if (*(int32_t *)(o + 0x528) != 0) {                   // 0x505a9d
                        if (g_bSoftwareBlit_5b7fe4 == 0) {                // 0x505aa7
                            void *dev = (void *)g_pBackBuffer_5fe230;
                            void **vt = *(void ***)dev;                   // 0x505ad9
                            ((int32_t(__attribute__((stdcall)) *)(void *, uint32_t,
                              uint32_t, int32_t, void *, uint32_t))vt[0x1c / 4])( // +0x1c
                              dev, *(uint32_t *)(o + 0xb4),               // 0x505ae3
                              *(uint32_t *)(o + 0xb8),                    // 0x505ae2
                              *(int32_t *)(o + 0x528),                    // 0x505adb
                              o + 0xa4, 0x10);                            // 0x505ad6/ad6
                        } else {                                          // 0x505ab0..c4
                            // A999a: EDX (2nd fastcall arg, srcRect) is reloaded from
                            // ESI+0xa4 at 00505abe just before the CALL; the 00505ab5
                            // LEA EDX,[ESI+0xb4] only feeds the PUSH EDX dstRect arg
                            // at 00505abc. ECX = [ESI+0x528] from 00505a9d.
                            Surface_SoftwareBlit((void *)(uintptr_t)
                                *(uint32_t *)(o + 0x528), (RECT *)(o + 0xa4), // ECX/EDX
                                (void *)g_pBackBuffer_5fe230, (RECT *)(o + 0xb4), 0);
                        }
                    }
                    int leftDown = FM_IsLeftDown();                       // 0x505aee..f3 (EAX)
                    uint32_t text = (loc4 != 0) ? loc8 : 0u;              // 0x505b07..0d NEG/SBB/AND
                    // Tooltip_UpdateHover 0x004e90d0 fastcall(itemId, forceHide, text,
                    // bounds): ECX = loc4, EDX = EAX (0x505b10, the FM_IsLeftDown
                    // result), then PUSH &self+0x11c (bounds, pushed first) and PUSH
                    // text. PT2: the rebuild passed (loc4, text, self+0x11c, text).
                    if (RE_FUNC(int (__attribute__((fastcall)) *)(int, int,
                          const char *, const void *), 0x004e90d0)
                          ((int)(uintptr_t)loc4, leftDown,
                           (const char *)(uintptr_t)text, o + 0x11c) == 0)
                        goto out;                                         // JZ 0x505ca8
                    *(uint32_t *)(o + 0x04) = 0;                          // 0x505b1f
                    goto trace_ret;
                }
                case 4:                                                  // 0x505b29
                    CfdConfirmInit(self); o[0x40] = 5; goto trace_ret;
                case 5:                                                  // 0x505b3b
                    if (CfdConfirmStep(self) != 0) { o[0x40] = 6; goto trace_ret; }
                    goto out;                                             // JZ 0x505ca8
                case 6:                                                  // 0x505b55
                    CfdHitTestMask(self);
                    CfdConfirmRender(self);
                    if (g_pModalDialog_5b9a18 != NULL) goto out;          // 0x505b69 JNZ 0x505ca8
                    CfdConfirmInput(self);                                // 0x505b71
                    goto trace_ret;
                case 7:                                                  // 0x505b7d
                    *(uint32_t *)(o + 0x04) = 0; o[0x40] = 3; goto trace_ret;
                case 8:                                                  // 0x505b8b
                    o[0x40] = 0; goto trace_ret;
                case 0: default: break;                                  // 0x505b96
                }
                // ---- state 0 ----
                Mouse_FlushEvents();                // 0x505b96
                Tooltip_DestroyHover();                                   // 0x505ba0
                int kind = (int)(signed char)o[0x42];                     // 0x505ba5
                if ((unsigned)kind <= 0xeu) {                             // 0x505ba9 JA tail
                    switch (kind) {
                    case 0xb:                                            // 0x505bc1 (map[11]=3,
                        g_mainMenuSel_5bd504 = 0xb;                       // Ghidra caseD_b)
                        *(uint32_t *)(g_pObj_5b7cec + 0x04) = 0;          // 0x505bd1 [EDX+4]=EBP(0)
                        break;
                    case 4:                                              // 0x505bd9
                        if (g_pSoftwareCursorManager != NULL) {
                            *(uint32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x94) = 0;
                            *(uint32_t *)((uint8_t *)g_pSoftwareCursorManager + 0x54) = 1;
                        }
                        Mouse_FlushEvents();
                        g_pGameModeState_5b78d0[0x14] = 1;
                        break;
                    case 2:                                              // 0x505c08
                        g_mainMenuSel_5bd504 = 2;
                        if (o[0x41] == 0) {
                            *(uint8_t *)((uint8_t *)g_pMenuEngine_5bda78 + 0x01) = 7;
                        } else {
                            *(uint8_t *)((uint8_t *)g_pMenuEngine_5bda78 + 0x01) = 4;
                            MenuEngine_ForceRedrawCurrentMenuPage(
                                (MenuEngine *)(void *)g_pMenuEngine_5bda78);
                        }
                        break;
                    case 0:                                              // 0x505c3c
                        if (g_SkipInitialScriptSlice_574b3c != 0) {
                            g_mainMenuSel_5bd504 = 5;
                        } else {
                            g_mainMenuSel_5bd504 = 0;
                            *(uint32_t *)(g_pMenuBg_5bc4ac + 0x04) = 0;
                            ResetAllMainMenuButtons();
                            RenderMainMenuScreen((void *)g_pBackBuffer_5fe230);
                        }
                        break;
                    case 0xe:                                            // 0x505c70 (map[14]=4,
                        *(uint16_t *)((uint8_t *)g_HudState_5b6dfc + 0x13e4) = 1; // caseD_e; falls
                        *(uint32_t *)((uint8_t *)g_pModal573bbc + 0xa4) = 1;      // through to tail)
                        break;
                    default: break;                                      // map -> 0x505c88
                    }
                    goto tail;                                           // 0x505c88 destroy
                }
                // 0x505ba9: kind<0 or kind>0xe does NOT skip the tail: JA goes straight
                // INTO the destroy block 0x505c88.
                goto tail;
            }
        }
        goto out;      // modal open (0x505a14) or state > 8 (0x505a21): JNZ/JA 0x505ca8
out:           // PT2: the plain-return exit 0x505ca8 - the rebuild sent these to the
               // destroy tail 0x505c88 and freed the dialog every frame
trace_ret:
        if (traceOn) {                                                   // popup_trace.cpp:41-46
            int after = (int)(signed char)o[0x40];
            bool press = (g_SnapPressMods_5ee710 & 1) != 0;
            if (after != before || press)
                re_log("popup[dialog] this=%p state %d->%d kind=%u press=%d x=%d y=%d",
                       self, before, after, (unsigned)o[0x42], press ? 1 : 0,
                       (int)(short)g_SnapPressX_5ee712, (int)(short)g_SnapPressY_5ee714);
        }
        return;
tail:
        if (traceOn) {
            int after = (int)(signed char)o[0x40];
            bool press = (g_SnapPressMods_5ee710 & 1) != 0;
            if (after != before || press)
                re_log("popup[dialog] this=%p state %d->%d kind=%u press=%d x=%d y=%d",
                       self, before, after, (unsigned)o[0x42], press ? 1 : 0,
                       (int)(short)g_SnapPressX_5ee712, (int)(short)g_SnapPressY_5ee714);
        }
    // (127i-18) everything above runs only when self != NULL (early return at the top);
    // the old "if (self != NULL) { ... }" wrapper let this tail run for a NULL this.
    // common tail 0x505c88..: destroy the dialog the GLOBAL points at (self is
    // re-read from g_pFileDialog - ESI is reloaded there, so a re-entrance or a
    // self-delete during the state bodies is honoured; literal).
    void *dlg = g_pFileDialog;
    if (dlg != NULL) {
        CfdDestruct(dlg);                                                 // 0x505c94
        Mem_Free(dlg);                                                  // 0x505c9a (0x00523220)
        g_pFileDialog = NULL;                                             // 0x505ca2
    }
}
RE_REPLACE_SIG(0x005059a0, CFileDialogScreen_UpdateAndRender, "menu", "83ec085556");
// RE_SELFTEST_SKIP: full dialog/screen-stack state machine (gated by g_pFileDialog,
// the 0x505d00..0x508ac0 family, cursor restore and net lobby) - the M046b
// dialogs.cpp precedent; body read IN FULL against the asm.

} // namespace
