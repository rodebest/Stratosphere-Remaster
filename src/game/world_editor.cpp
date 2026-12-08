// Stratosphere rebuild - src/game/world_editor.cpp
//
// World editor ("pedit.cpp") 6/6 - Milestone I72, replies M105a..M105e:
//   chunk 1 (M105a/b/c): the layer commands 0x00457a80/0x00457c80/0x00457fb0, the tool
//     readout 0x004580a0, the text-input modal 0x00458560/0x00458680/0x00458900/
//     0x00458b40, CFixedPtrArray79_Add 0x00458c50, the .lyr writer 0x00458c70, and the
//     two layer-walk leaves 0x00457930/0x00457980 (defined at the END of the file so every
//     call above them still goes through the VA = A/B-able).
//   chunk 2 (M105d/e): the .lyr loader 0x00459150, 0x004599d0, the spawn-point scan
//     0x00459a30/0x00459b90.
// Every body below was compared with decomp/strat_all.asm THIS session (python
// tools/scripts/asm.py <VA>); the reply was the draft. Fixes against the reply are
// marked "REPLY FIX". Self-tests: src/selftest/st_world_editor.cpp.


// D11: the model-slot block is globals g_aEditorModelDescriptors_58a0d8 (editor
// descriptor view); this file keeps its CWorldModelSlot view of the same address.
#define g_WorldModelLoadSlots ((CWorldModelSlot *)(uintptr_t)g_aEditorModelDescriptors_58a0d8)
// D11: second view of the same layer array (world_editor.h had two local defines).
#define g_aEditorLayers_58ad74 ((CEditorLayerSlot *)g_EditorLayers)
#include "world_editor.h"

#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "../core/re.h"
#include "strat.h"
#include "vfs.h"                 // CVirtualFile (vtable Read +0x20, Seek +0x10, Write +0x2c)
#include "x87.h"                 // 127i-28: WorldEditor_ApplyTranslationToSelected 0x00456100
                                 // (x87_ftol 0x00456138/0x0045616a CALLs, 80-bit FLD/FADD/FSTP
                                 // chain, FCOMP C3 gate); no pragma added (Q56: would perturb
                                 // the other bodies of this TU; every float op below uses
                                 // explicit (ld)/(float) casts)
#include "../data/globals.h"

// ---------------------------------------------------------------------------
// Editor globals (each address read from the asm of the function that uses it).

// .rdata constants (values read from original/strat.exe THIS session)
#define k_ToolModeNames_54a010   ((const char *const *)(uintptr_t)0x0054a010)
#define k_ScaleModeNames_54a020  ((const char *const *)(uintptr_t)0x0054a020)
#define k_NormalModeNames_54a030 ((const char *const *)(uintptr_t)0x0054a030)

// Text renderer slot: CALL [0x005b3fb0] with ECX = font, DL = colour, stack x, y, text,
// clip; no ADD ESP after any call (0x004580f4..) -> the callee pops 16.
typedef void(__attribute__((fastcall)) *EditorDrawTextFn)(int32_t font, uint8_t color, int32_t x,
                                                         int32_t y, const char *text, void *clip);
// The globals.h macros g_DrawLine (0x005b3ec4) and g_DrawSprite (0x005b3a4c) expand to
// RE_GLOBAL(DrawLineFn/DrawSpriteFn, ...), so those typedef NAMES must be declared before
// the first use in this TU (same types as component.cpp:75/77; separate TU, no clash).
// The CALL SITES below wrap the slot in this file's own DrawLine2DFn/BlitSprite2DFn.
typedef void(__fastcall *DrawLineFn)(int x0, int y0, int x1, int y1, uint32_t color,
                                     const void *clip);                               // RET 0x10
typedef void(__fastcall *DrawSpriteFn)(int x, int y, const void *sprite, const void *clip,
                                       int flag);                                     // RET 0xc

// ---------------------------------------------------------------------------
// Callees (conventions from RET n / caller cleanup, THIS session)
// 0x0044f3b0: thiscall(dst ECX, src stack), RET 4 (0x0044f59a). Unlinks dst from its free
// list, links it at *[dst+8], copies the editable fields of src, Euler matrix.
#define CEditorPlacedObject_InitFromTemplate \
    RE_FUNC(void(__attribute__((thiscall)) *)(CEditorPlacedObject *, const CEditorPlacedObject *), 0x0044f3b0)
// 0x0044f5a0: thiscall(obj), plain RET (same macro as world.cpp:36).
#define CEditorPlacedObject_RebuildWorldCollisionAndTerrain \
    RE_FUNC(void(__attribute__((thiscall)) *)(CEditorPlacedObject *), 0x0044f5a0)
// 0x0044fc70: thiscall(obj), plain RET (0x0044fd51); EAX = old obj->next (0x0044fd21).
#define CEditorPlacedObject_DestroyAndReturnToFreeList \
    RE_FUNC(CEditorPlacedObject *(__attribute__((thiscall)) *)(CEditorPlacedObject *), 0x0044fc70)
// 0x00456100 / 0x00456280 / 0x004565b0: fastcall(delta ECX, commit EDX), plain RET
// (0x0045626e / 0x00456599 / 0x00456824); called with ECX=0x58a0a0, EDX=1.
#define WorldEditor_ApplyTranslationToSelected RE_FUNC(void(__attribute__((fastcall)) *)(const float *, int32_t), 0x00456100)
#define WorldEditor_ApplyRotationToSelected    RE_FUNC(void(__attribute__((fastcall)) *)(const float *, int32_t), 0x00456280)
#define WorldEditor_ApplyScaleToSelected       RE_FUNC(void(__attribute__((fastcall)) *)(const float *, int32_t), 0x004565b0)
// 0x0045ac50 (rebuilt in world.cpp): cdecl(void).
#define WorldNav_BuildAllPairsShortestPaths RE_FUNC(void(__cdecl *)(void), 0x0045ac50)
// 0x004d3870 rebuilt in explore_render.cpp (the same extern as world.cpp:28).
extern float *__attribute__((fastcall)) Euler_NonUniformScaleZXY(
    const float *pos, const float *rot, const float *scale, float *out);
// 0x00471e10: fastcall(font ECX, text EDX), plain RET (0x00471e90) -> pixel width.
#define CBitmapFont_MeasureStringWidth RE_FUNC(int32_t(__attribute__((fastcall)) *)(int32_t, const char *), 0x00471e10)
// 0x00472110: fastcall(font, text; stack x), RET 4 (0x0047219e) -> char index or -1.
#define CBitmapFont_HitTestCharIndexAtX RE_FUNC(int32_t(__attribute__((fastcall)) *)(int32_t, const char *, int32_t), 0x00472110)
// 0x00473e60 / 0x004740c0: fastcall(x, y; stack w, h, colour, clip), RET 0x10.
#define Draw2D_OutlineRect RE_FUNC(void(__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t, uint8_t, void *), 0x00473e60)
#define Draw2D_FillRect    RE_FUNC(void(__attribute__((fastcall)) *)(int32_t, int32_t, int32_t, int32_t, uint8_t, void *), 0x004740c0)
// 0x004e4780: fastcall(key CL, remap EDX), plain RET; the callers test AL only.
#define CInputMapper_WasKeyPressed RE_FUNC(uint8_t(__attribute__((fastcall)) *)(uint8_t, int32_t), 0x004e4780)
// 0x0046ecc0: thiscall-style ECX = cursor index, plain RET (explore.cpp:637).
#define Cursor_SetActiveCursor RE_FUNC(void(__attribute__((thiscall)) *)(int32_t), 0x0046ecc0)
// CRT (ADD ESP after every call): sprintf 0x00528320, sscanf 0x00528d70, alloc/free.
#define CRT_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#define CRT_sscanf crt_sscanf  // M124i bridge (was RE_FUNC at 0x00528d70)
#define Mem_Alloc crt_operator_new  // M124i bridge (was RE_FUNC at 0x00523420)
#define Mem_Free crt_free  // M124i bridge (was RE_FUNC at 0x00523220)
// VFS (same macros as world.cpp:1023-1025 / sky.h:404-406; vfs.cpp rebuilt the bodies).
#define VFS_Open RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80)
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void(__attribute__((fastcall)) *)(CVirtualFile *, int32_t), 0x004de290)
// 0x004de2c0: fastcall(file ECX, result EDX) after every Write (0x00458f65..0x00458f69).
#define VFS_NotifyWrite RE_FUNC(void(__attribute__((fastcall)) *)(CVirtualFile *, int32_t), 0x004de2c0)

// Functions of THIS file called before their definition: VA calls (A/B), the macro is
// #undef-ed right before each definition (world.cpp:813 precedent).
#define CEditorTextInputModal_ExecuteConfirmedCommand \
    RE_FUNC(void(__attribute__((thiscall)) *)(CEditorTextInputModal *), 0x00458900)
#define WorldEditor_SaveLayerToFile RE_FUNC(void(__attribute__((fastcall)) *)(const char *, int32_t), 0x00458c70)
// 0x00459150: name assigned 2026-11-20 (FABLE_QUEUE Q66; docs/rebuild_progress.md M105d row).
#define WorldEditor_LoadLayerFromFile RE_FUNC(void(__attribute__((fastcall)) *)(const char *, int32_t), 0x00459150)

// Index of the first layer >= *layer that passes `filter`, and its head (NULL when none):
// the inlined search loop every command repeats (e.g. 0x00457ab7..0x00457ad5,
// 0x00457b86..0x00457bad). The head of a passing layer is never NULL (filter tests it).
static inline CEditorPlacedObject *EditorFirstFrom(int32_t *layer, int32_t filter)
{
    for (; *layer < 6; ++*layer)
        if (WorldEditor_DoesLayerMatchFilter(*layer, filter))
            return g_EditorLayers[*layer].head;
    return NULL;
}

// ===========================================================================
// 0x00457a80: fastcall(target ECX -> EBX, deleteOriginal EDX -> [ESP+0x18]), plain RET.
// Asm 0x00457a80..0x00457c7c: returns at once unless the target layer is visible AND
// editable (0x00457a99/0x00457aa5); pass 1 clears clone15c through the filter-1 walk
// (0x00457ab7..0x00457af2, GetNext with ECX=1, EDX=&[ESP+0x10]); pass 2 walks each
// filter-1 layer by ->next and copies every selected object (TEST byte +0x48,1) whose
// +0x150 != target into the target layer's free head (re-read per object 0x00457b37):
// clone15c = copy, Init(copy, obj) RET 4, Rebuild(copy), copy+0x150 = target, flags &=
// 0xfffe (DWORD AND 0x00457b63 - also clears bits 16..31), pendingDelete = 1 when
// deleteOriginal; pass 3 remaps links of non-copied objects to the copy of their target
// and drops a link whose target sits on another +0x150 (0x00457be9..0x00457c21).
void __attribute__((fastcall)) WorldEditor_MoveOrCopySelectedToLayer(int32_t targetLayer, int32_t deleteOriginal)
{
    CEditorLayer *tl = &g_EditorLayers[targetLayer];
    if (tl->visible == 0 || tl->editable == 0)
        return;

    int32_t layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;
         o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
        o->clone15c = NULL;

    int32_t l2 = 0;
    CEditorPlacedObject *p = EditorFirstFrom(&l2, 1);
    while (p) {
        do {
            if ((p->flags48 & 1) && p->value150 != targetLayer) {
                CEditorPlacedObject *copy = tl->freeHead;
                if (copy) {
                    p->clone15c = copy;
                    CEditorPlacedObject_InitFromTemplate(copy, p);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(copy);
                    copy->value150 = targetLayer;
                    p->flags48 &= 0xfffeu;
                    if (deleteOriginal)
                        p->pendingDelete14c = 1;
                }
            }
            p = p->next;
        } while (p);
        ++l2;
        p = EditorFirstFrom(&l2, 1);
    }

    int32_t l3 = 0;
    CEditorPlacedObject *q = EditorFirstFrom(&l3, 1);
    while (q) {
        do {
            if (q->linkedObject && q->clone15c == NULL) {
                CEditorPlacedObject *lc = q->linkedObject->clone15c;
                if (lc)
                    q->linkedObject = lc;
                if (q->linkedObject->value150 != q->value150)
                    q->linkedObject = NULL;
            }
            q = q->next;
        } while (q);
        ++l3;
        q = EditorFirstFrom(&l3, 1);
    }
}
RE_REPLACE_SIG(0x00457a80, WorldEditor_MoveOrCopySelectedToLayer, "src/game/world_editor.cpp", "83ec0c5355");

// ===========================================================================
// 0x00457c80: cdecl(void), plain RET. Asm 0x00457c80..0x00457f7c: pass 1 clears clone15c
// (GetNext walk); pass 2 copies every selected object into the free head of ITS OWN
// +0x150 layer (0x00457cff..0x00457d0b), marks the original (flags & 0xeffe) | 0x1000
// (0x00457d2a..0x00457d35); while dragging ([0x0058ad58]) the active tool (byte table
// 0x00457f98 -> 0,0,1,1,2,2,2,3,3,3,3,3 over jump table 0x00457f84, read from the image)
// re-applies the drag delta 0x0058a0a0 to the selection: tools 2,3 translate, 4..6 rotate,
// 7..11 scale (EDX=1); pass 3 clears bit 0 of every object (DWORD AND 0xfffe 0x00457e08);
// pass 4 re-selects the marked originals ((f & 0xeffe) | 1) and, when NOT dragging (the
// global is re-read per object 0x00457e63), offsets x/z by 0x0058beb8/0x0058bebc, rebuilds
// the matrix (ECX=+0x14, EDX=+0x20, push +0x50 then +0x2c) and the collision; pass 5 is
// the link remap of 0x00457a80 over the GetNext walk.
void __cdecl WorldEditor_CloneSelectedObjectsWithOffset(void)
{
    int32_t layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;
         o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
        o->clone15c = NULL;

    int32_t l2 = 0;
    CEditorPlacedObject *p = EditorFirstFrom(&l2, 1);
    while (p) {
        do {
            if (p->flags48 & 1) {
                CEditorPlacedObject *copy = g_EditorLayers[p->value150].freeHead;
                if (copy) {
                    p->clone15c = copy;
                    CEditorPlacedObject_InitFromTemplate(copy, p);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(copy);
                    p->flags48 = (p->flags48 & 0xeffeu) | 0x1000u;
                }
            }
            p = p->next;
        } while (p);
        ++l2;
        p = EditorFirstFrom(&l2, 1);
    }

    if (g_bTransformDragActive_58ad58 != 0) {
        switch (g_nActiveEditorTool_589c98) {
        case 2: case 3:
            WorldEditor_ApplyTranslationToSelected(g_vTransformDragDelta_58a0a0, 1);
            break;
        case 4: case 5: case 6:
            WorldEditor_ApplyRotationToSelected(g_vTransformDragDelta_58a0a0, 1);
            break;
        case 7: case 8: case 9: case 10: case 11:
            WorldEditor_ApplyScaleToSelected(g_vTransformDragDelta_58a0a0, 1);
            break;
        default:
            break;
        }
    }

    layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;) {
        o->flags48 &= 0xfffeu;
        o = WorldEditor_GetNextObjectInLayers(1, &layer, o);
    }

    int32_t l4 = 0;
    p = EditorFirstFrom(&l4, 1);
    while (p) {
        do {
            uint32_t f = p->flags48;
            if (f & 0x1000u) {
                p->flags48 = (f & 0xeffeu) | 1u;
                if (g_bTransformDragActive_58ad58 == 0) {
                    p->posWorldX14 = g_fMapOffsetX_58beb8 + p->posWorldX14;   // FLD ofs; FADD [+0x14]
                    p->posWorldZ1c = g_fMapOffsetZ_58bebc + p->posWorldZ1c;
                    Euler_NonUniformScaleZXY(&p->posWorldX14, &p->rot20, p->scale2c, (float *)p->mat50);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(p);
                }
            }
            p = p->next;
        } while (p);
        ++l4;
        p = EditorFirstFrom(&l4, 1);
    }

    layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;) {
        if (o->linkedObject && o->clone15c == NULL) {
            CEditorPlacedObject *lc = o->linkedObject->clone15c;
            if (lc)
                o->linkedObject = lc;
            if (o->linkedObject->value150 != o->value150)
                o->linkedObject = NULL;
        }
        o = WorldEditor_GetNextObjectInLayers(1, &layer, o);
    }
}
RE_REPLACE_SIG(0x00457c80, WorldEditor_CloneSelectedObjectsWithOffset, "src/game/world_editor.cpp", "515333db55");

// ===========================================================================
// 0x00457fb0: cdecl(void), plain RET. Asm 0x00457fb0..0x0045808f: walks the filter-1
// layers (EBX=1); an object with pendingDelete14c is destroyed (0x0044fc70 returns the
// next object, which is examined at once, 0x00457ff9..0x00457ffd), otherwise ->next; at
// a list end the walk continues at the next filter-1 layer. Deleting an object with
// +0x150 == 1 (MOV EBP,EBX) rebuilds the nav paths at the end (0x00458067/0x00458075).
void __cdecl WorldEditor_PurgePendingDeleteObjects(void)
{
    int32_t navDirty = 0;
    int32_t layer = 0;
    CEditorPlacedObject *p = EditorFirstFrom(&layer, 1);
    while (p) {
        if (p->pendingDelete14c) {
            if (p->value150 == 1)
                navDirty = 1;
            p = CEditorPlacedObject_DestroyAndReturnToFreeList(p);
        } else {
            p = p->next;
        }
        if (!p) {
            ++layer;
            p = EditorFirstFrom(&layer, 1);
        }
    }
    if (navDirty)
        WorldNav_BuildAllPairsShortestPaths();
}
RE_REPLACE_SIG(0x00457fb0, WorldEditor_PurgePendingDeleteObjects, "src/game/world_editor.cpp", "53555633ed");

// ===========================================================================
// 0x004580a0: cdecl(void), plain RET. Asm 0x004580a0..0x00458529 (jump table 0x0045852c,
// 12 entries, read from the image): base y = [0x0058af54] - 0x39 (0x004580a6); all text in
// colour [0x0057695d], clip 0x5b3f98, into the scratch 0x005bbd60.
//   tool 0: mode name (font 1, x 0, y+0x13; sub-tool 2 -> 0x0054a020[scaleSub] else
//     0x0054a010[sub]), normal-mode name (y+0xd, 0x0054a030), then font 4 at x 0x46:
//     Pos y+0, Offset y+0xa, Rot (deg = v*180/pi in x87 precision, FSTP qword) y+0x14,
//     Scale y+0x1e.
//   tool 1 (only with a selection [0x00589e38]): name y+0x11 (font 1), Pos y+0xa, Rot
//     y+0x14, Scale y+0x1e.
//   tools 2..11 (only while dragging): one line at y+0x1e from the drag delta 0x0058a0a0
//     (2: x,z  3: y  4/5/6: x/y/z in degrees  7/8/9: x  10: y  11: z).
// The sprintf varargs are the doubles the asm pushes in reverse (Z first).
static inline double EditorRadToDeg(float v)
{
    return (double)((long double)v * g_fConst180_53c104 / g_fConstPi_53c070);   // FLD/FMUL/FDIV/FSTP qword
}
void __cdecl WorldEditor_RenderActiveToolReadout(void)
{
    char *buf = g_MissionFileNameBuf_5bbd60;
    int32_t y = g_nScreenHeight_58af54 - 0x39;
    const char *fmt;
    double v;

    switch (g_nActiveEditorTool_589c98) {
    case 0: {
        const char *mode = (g_nPlacementTransformMode_58a06c == 2) ? k_ScaleModeNames_54a020[g_nPlacementScaleSubMode_58bc7c]
                                                  : k_ToolModeNames_54a010[g_nPlacementTransformMode_58a06c];
        g_pfnDrawText_5b3fb0(1, g_uColor6_57695d, 0, y + 0x13, mode, g_ScreenClipRect_5b3f98);
        g_pfnDrawText_5b3fb0(1, g_uColor6_57695d, 0, y + 0xd, k_NormalModeNames_54a030[g_nPlacementStepSpeed_58af50],
                               g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtPos3, (double)g_fInspectedObjectPosX_58a080, (double)g_fInspectedObjectPosY_58a084, (double)g_fInspectedObjectPosZ_58a088);
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y, buf, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtOffset3, (double)g_fPlacementOffsetX_58afd8, (double)g_fPlacementOffsetY_58afdc, (double)g_fPlacementOffsetZ_58afe0);
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y + 0xa, buf, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtRot3, EditorRadToDeg(g_fPlacementRotX_58a048), EditorRadToDeg(g_fPlacementRotY_58a04c),
                    EditorRadToDeg(g_fPlacementRotZ_58a050));
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y + 0x14, buf, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtScale3, (double)g_fPlacementScaleX_58a038, (double)g_fPlacementScaleY_58a03c,
                    (double)g_fPlacementScaleZ_58a040);
        break;
    }
    case 1:
        if (g_bSingleObjectInspected_589e38 == 0)
            return;
        g_pfnDrawText_5b3fb0(1, g_uColor6_57695d, 0, y + 0x11, g_pszInspectedObjectName_58a044, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtPos3, (double)g_fInspectedObjectPosX_58a080, (double)g_fInspectedObjectPosY_58a084, (double)g_fInspectedObjectPosZ_58a088);
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y + 0xa, buf, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtRot3, EditorRadToDeg(g_fPlacementRotX_58a048), EditorRadToDeg(g_fPlacementRotY_58a04c),
                    EditorRadToDeg(g_fPlacementRotZ_58a050));
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y + 0x14, buf, g_ScreenClipRect_5b3f98);
        CRT_sprintf(buf, k_FmtScale3, (double)g_fPlacementScaleX_58a038, (double)g_fPlacementScaleY_58a03c,
                    (double)g_fPlacementScaleZ_58a040);
        break;
    case 2:
        if (g_bTransformDragActive_58ad58 == 0)
            return;
        CRT_sprintf(buf, k_FmtMoveXZ, (double)g_vTransformDragDelta_58a0a0[0], (double)g_vTransformDragDelta_58a0a0[2]);
        break;
    case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11:
        if (g_bTransformDragActive_58ad58 == 0)
            return;
        switch (g_nActiveEditorTool_589c98) {
        case 3:  fmt = k_FmtMoveY;     v = (double)g_vTransformDragDelta_58a0a0[1]; break;
        case 4:  fmt = k_FmtRotateX;   v = EditorRadToDeg(g_vTransformDragDelta_58a0a0[0]); break;
        case 5:  fmt = k_FmtRotateY;   v = EditorRadToDeg(g_vTransformDragDelta_58a0a0[1]); break;
        case 6:  fmt = k_FmtRotateZ;   v = EditorRadToDeg(g_vTransformDragDelta_58a0a0[2]); break;
        case 7:  fmt = k_FmtScaleXYZ1; v = (double)g_vTransformDragDelta_58a0a0[0]; break;
        case 8:  fmt = k_FmtScaleXZ;   v = (double)g_vTransformDragDelta_58a0a0[0]; break;
        case 9:  fmt = k_FmtScaleX;    v = (double)g_vTransformDragDelta_58a0a0[0]; break;
        case 10: fmt = k_FmtScaleY;    v = (double)g_vTransformDragDelta_58a0a0[1]; break;
        default: fmt = k_FmtScaleZ;    v = (double)g_vTransformDragDelta_58a0a0[2]; break;
        }
        CRT_sprintf(buf, fmt, v);
        break;
    default:
        return;
    }
    // common tail 0x00458507: the last line at y + 0x1e
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, 0x46, y + 0x1e, buf, g_ScreenClipRect_5b3f98);
}
RE_REPLACE_SIG(0x004580a0, WorldEditor_RenderActiveToolReadout, "src/game/world_editor.cpp", "a154af5800");

// ===========================================================================
// 0x00458560: thiscall(self ECX -> ESI), plain RET. Asm 0x00458560..0x00458679: fill
// (x+1, y+1, w-2, h-2, [0x00576958]) then outline (x, y, w, h, [0x00576959]); title
// centred: x + w/2 - width/2 (both signed /2 via CDQ/SUB/SAR, 0x004585b5..0x004585d7) at
// y+2; the text at (x+2, y+0x10); then the text cut at the caret (byte saved in BL,
// 0x0045861b) drawn again, caret bar fill (x + width(prefix), y+0x10, 2, 0xc,
// [0x0057695f]) and the byte restored at the re-read caret index (0x00458671).
void __attribute__((thiscall)) CEditorTextInputModal_Render(CEditorTextInputModal *self)
{
    Draw2D_FillRect(self->x + 1, self->y + 1, self->width - 2, self->height - 2, g_uAlertColorLo_576958,
                    g_ScreenClipRect_5b3f98);
    Draw2D_OutlineRect(self->x, self->y, self->width, self->height, g_uColor4_576959, g_ScreenClipRect_5b3f98);
    int32_t tw = CBitmapFont_MeasureStringWidth(4, self->title);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, self->width / 2 - tw / 2 + self->x, self->y + 2, self->title,
                           g_ScreenClipRect_5b3f98);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, self->x + 2, self->y + 0x10, self->text, g_ScreenClipRect_5b3f98);
    char saved = self->text[self->caret];
    self->text[self->caret] = 0;
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, self->x + 2, self->y + 0x10, self->text, g_ScreenClipRect_5b3f98);
    int32_t pw = CBitmapFont_MeasureStringWidth(4, self->text);
    Draw2D_FillRect(pw + self->x, self->y + 0x10, 2, 0xc, g_uColor5_57695f, g_ScreenClipRect_5b3f98);
    self->text[self->caret] = saved;
}
RE_REPLACE_SIG(0x00458560, CEditorTextInputModal_Render, "src/game/world_editor.cpp", "a058695700");

// ===========================================================================
// 0x00458680: thiscall(self ECX -> ESI), plain RET. Asm 0x00458680..0x004588b3. Typed
// keys from the queue 0x00589cf0 (count re-read every pass, 0x004587be); the switch is on
// key-0x108 (byte table 0x004588d0 / jump table 0x004588b4, read from the image):
// 0x108 backspace, 0x123 end, 0x124 home, 0x125 left, 0x127 right, 0x12e delete, any
// other key -> printable 0x20..0x7f insert. Then count = 0; Enter (0xd) executes the
// command (CALL 0x00458900), Esc (0x1b) and key 2 close; over the text line (x+2 <= mx <
// x+w, y+0x10 < my < y+0x1c) the cursor is set to 1 and a click (key 1) moves the caret
// to the hit character, or to the end on -1; outside the line the cursor is set to 1 too.
void __attribute__((thiscall)) CEditorTextInputModal_UpdateInput(CEditorTextInputModal *self)
{
    char *t = self->text;
    for (int32_t i = 0; i < g_nBufferedKeysCount_589cec; ++i) {
        int32_t key = g_anBufferedKeys_589cf0[i];
        switch (key) {
        case 0x108: {                                        // 0x00458703
            int32_t pos = self->caret;
            if (pos == 0)
                break;
            int32_t len = (int32_t)strlen(t);
            if (pos <= len) {                                // JG skips the copy (signed)
                char *s = t + pos;
                for (int32_t n = len - pos + 1; n != 0; --n, ++s)
                    s[-1] = s[0];
            }
            self->caret = self->caret - 1;
            break;
        }
        case 0x123:                                          // 0x0045873f
            self->caret = (int32_t)strlen(t);
            break;
        case 0x124:
            self->caret = 0;
            break;
        case 0x125:                                          // 0x004586ea DEC + JNS
            self->caret = self->caret - 1;
            if (self->caret < 0)
                self->caret = 0;
            break;
        case 0x127: {                                        // 0x004586bb unsigned JBE
            uint32_t np = (uint32_t)(self->caret + 1);
            self->caret = (int32_t)np;
            if (np > (uint32_t)strlen(t))
                self->caret = (int32_t)strlen(t);
            break;
        }
        case 0x12e: {                                        // 0x00458750
            int32_t len = (int32_t)strlen(t);
            for (int32_t j = self->caret; j < len; ++j)
                t[j] = t[j + 1];
            break;
        }
        default:                                             // 0x00458771
            if (key > 0x1f && key < 0x80) {
                int32_t len = (int32_t)strlen(t);
                if (len < self->maxLen) {
                    if (len >= self->caret) {                // shift right, caret re-read per byte
                        char *s = t + len + 1;
                        do {
                            s[0] = s[-1];
                            --s;
                        } while ((int32_t)(s - 1 - t) >= self->caret);
                    }
                    t[self->caret] = (char)key;
                    self->caret = self->caret + 1;
                }
            }
            break;
        }
    }
    g_nBufferedKeysCount_589cec = 0;

    if (CInputMapper_WasKeyPressed(0xd, 1))
        CEditorTextInputModal_ExecuteConfirmedCommand(self);
    if (CInputMapper_WasKeyPressed(0x1b, 1)) {
        self->active = 0;
        g_bModalDialogActive_589ce8 = 0;
    }
    if (CInputMapper_WasKeyPressed(2, 1)) {
        self->active = 0;
        g_bModalDialogActive_589ce8 = 0;
    }

    int32_t mx = g_CursorX_5b7874;
    if (mx >= self->x + 2 && mx < self->width + self->x) {
        int32_t my = g_CursorY_5b7878;
        if (my > self->y + 0x10 && my < self->y + 0x1c) {
            Cursor_SetActiveCursor(1);
            if (CInputMapper_WasKeyPressed(1, 1)) {
                int32_t hit = CBitmapFont_HitTestCharIndexAtX(4, t, g_CursorX_5b7874 - self->x - 2);
                self->caret = (hit != -1) ? hit : (int32_t)strlen(t);
            }
            return;
        }
    }
    Cursor_SetActiveCursor(1);
}
RE_REPLACE_SIG(0x00458680, CEditorTextInputModal_UpdateInput, "src/game/world_editor.cpp", "a1ec9c5800");

// ===========================================================================
// 0x00458900: thiscall(self ECX -> EBX), plain RET. Asm 0x00458900..0x00458b11 (jump
// table 0x00458b14, 10 cases; every path ends with active = 0 and [0x00589ce8] = 0):
//   0: strcpy(layer[active].name, text)     1: same + WorldEditor_SaveLayerToFile(name,
//   layer) (ECX = &name, EDX = layer kept from 0x0045895a)   2: the .LAY layer-file loader
//   at 0x00459150(text, layer) (its canonical name is the pending Q66 call)
//   3: strcpy(world dir 0x00589c40, text)   4: strcpy(obj->name, text) for every selected
//   object of the filter-1 layers   5/6/8/9: sscanf(text, "%f", &0x0058beb8 / 0x0058bebc /
//   0x0058af68 / 0x0058af6c)   7: sscanf into 0x0058a064, then v * pi * (1/180) in x87
//   precision (FMUL/FMUL/FSTP dword 0x00458aad..0x00458ac4).
#undef CEditorTextInputModal_ExecuteConfirmedCommand
void __attribute__((thiscall)) CEditorTextInputModal_ExecuteConfirmedCommand(CEditorTextInputModal *self)
{
    switch ((uint32_t)self->command) {
    case 0:
        strcpy(g_EditorLayers[g_nActiveLayer_58a02c].name, self->text);
        break;
    case 1: {
        int32_t layer = g_nActiveLayer_58a02c;
        char *name = g_EditorLayers[layer].name;
        strcpy(name, self->text);
        WorldEditor_SaveLayerToFile(name, layer);
        break;
    }
    case 2:
        WorldEditor_LoadLayerFromFile(self->text, g_nActiveLayer_58a02c);
        break;
    case 3:
        strcpy(g_ActiveWorldDirBuf, self->text);
        break;
    case 4: {
        int32_t layer = 0;
        CEditorPlacedObject *p = EditorFirstFrom(&layer, 1);
        while (p) {
            do {
                if (p->flags48 & 1)
                    strcpy(p->szName17c, self->text);
                p = p->next;
            } while (p);
            ++layer;
            p = EditorFirstFrom(&layer, 1);
        }
        break;
    }
    case 5: CRT_sscanf(self->text, k_FmtFloat, &g_fMapOffsetX_58beb8); break;
    case 6: CRT_sscanf(self->text, k_FmtFloat, &g_fMapOffsetZ_58bebc); break;
    case 7:
        CRT_sscanf(self->text, k_FmtFloat, &g_fAngleSnapRadians_58a064);
        g_fAngleSnapRadians_58a064 = (float)((long double)g_fAngleSnapRadians_58a064 * g_fConstPi_53c070 * g_fConst_53c108);
        break;
    case 8: CRT_sscanf(self->text, k_FmtFloat, &g_fGridSnapX_58af68); break;
    case 9: CRT_sscanf(self->text, k_FmtFloat, &g_fGridSnapZ_58af6c); break;
    default: break;
    }
    self->active = 0;
    g_bModalDialogActive_589ce8 = 0;
}
RE_REPLACE_SIG(0x00458900, CEditorTextInputModal_ExecuteConfirmedCommand, "src/game/world_editor.cpp", "51538bd955");

// ===========================================================================
// 0x00458b40: thiscall(self ECX -> EDX; text, title, x, y, chars, command), RET 0x18
// (0x00458c36). Asm 0x00458b40..0x00458c45: active = 1 first, strcpy(text), title/x/y,
// width = chars*8+4, maxLen = chars-1, height = 0x20, caret = strlen(self->text), command;
// clears the key count and three editor flags, sets [0x00589ce8] = 1, then clears bit 1
// (DWORD AND 0xfffd, 0x00458bf3) of every object in the filter-2 layers (all non-empty).
void __attribute__((thiscall)) CEditorTextInputModal_Open(CEditorTextInputModal *self, const char *text,
                                                          const char *title, int32_t x, int32_t y,
                                                          int32_t chars, int32_t command)
{
    self->active = 1;
    strcpy(self->text, text);
    self->x = x;
    self->title = title;
    self->y = y;
    self->width = chars * 8 + 4;
    self->maxLen = chars - 1;
    self->height = 0x20;
    self->command = command;
    self->caret = (int32_t)strlen(self->text);
    g_nBufferedKeysCount_589cec = 0;
    g_bModalDialogActive_589ce8 = 1;
    g_bIsRubberBandSelecting_589c60 = 0;
    g_bSingleObjectInspected_589e38 = 0;
    g_pLastClickedObject_58a078 = 0;

    int32_t layer = 0;
    CEditorPlacedObject *p = EditorFirstFrom(&layer, 2);
    while (p) {
        do {
            p->flags48 &= 0xfffdu;
            p = p->next;
        } while (p);
        ++layer;
        p = EditorFirstFrom(&layer, 2);
    }
}
RE_REPLACE_SIG(0x00458b40, CEditorTextInputModal_Open, "src/game/world_editor.cpp", "53568bd157");

// ===========================================================================
// 0x00458c50: thiscall(self; item, unused), RET 8 (0x00458c67, digest M105c: two stack
// dwords although only [ESP+4] is read). Appends while count < 0x4f (signed JGE).
void __attribute__((thiscall)) CFixedPtrArray79_Add(CFixedPtrArray79 *self, void *item, int32_t unused)
{
    (void)unused;
    if (self->count < 0x4f) {
        self->items[self->count] = item;
        self->count = self->count + 1;
    }
}
RE_REPLACE_SIG(0x00458c50, CFixedPtrArray79_Add, "src/game/world_editor.cpp", "8b410483f8");

// ===========================================================================
// 0x00458c70: fastcall(name ECX, layer EDX), plain RET. Asm 0x00458c70..0x00459146.
// Path = world dir 0x00589c40 + "\\" + name + ".lay" (0x80-byte frame buffer at
// [ESP+0x4c]); VFS open "wb" (tag 0x0054a5ac line 0xf4e) -> NULL returns. Numbers the
// layer's objects into fileIndex160; chunk 1 header {1.0f, 1, n, 0x74}; records =
// alloc(n*0x74), refcount = alloc(models*4), remap = alloc(models*4) (models =
// [0x00589c8c], re-read by every loop); refcount[obj->record154]++; remap[i] = used++ for
// every referenced model; one record per object (pos/rot/scale/flags/model/+0x44 team/link
// index or -1/name/8 custom dwords; model -> remap[] last, 0x00458f2f..0x00458f3c);
// writes header + records, chunk 2 {1.0f, 2, used, 0x10} + one 16-byte name per
// referenced model (strcpy into a 16-byte frame slot [ESP+0x3c]); layer 1 only: nav
// rebuild 0x0045ac50, then if [0x0058be1c] = n != 0 chunk 3 {1.0f, 3, 1, n*n*5} + n*n
// bytes of 0x0058a018 + n*n*4 bytes of 0x0058a0cc; end chunk {1.0f, 0} (count/size keep
// the previous values); frees records, refcount, remap; closes through a slot that
// reuses the layer-argument frame word ([ESP+0x34]).
// Bytes past a name's NUL are frame/heap garbage in the original: here the model-name
// slot is zeroed once (later names inherit the previous tail, as in the original) and is
// 0x20 bytes so a 0x1c-byte model name cannot overrun it (the original spills into the
// path buffer, which is no longer used at that point).
#undef WorldEditor_SaveLayerToFile
void __attribute__((fastcall)) WorldEditor_SaveLayerToFile(const char *name, int32_t layer)
{
    char path[0x80];
    strcpy(path, g_ActiveWorldDirBuf);
    strcat(path, kStrBackslash_54527c);
    strcat(path, name);
    strcat(path, k_ExtLay);
    CVirtualFile *file = (CVirtualFile *)VFS_Open(g_pFileManager_5eaec0, path, g_StrModeWb_5414cc, k_PeditCpp, 0xf4e);
    if (!file)
        return;

    CEditorPlacedObject **headSlot = &g_EditorLayers[layer].head;
    int32_t n = 0;
    for (CEditorPlacedObject *p = *headSlot; p; p = p->next)
        p->fileIndex160 = n++;

    CEditorLayerChunkHeader hdr;
    hdr.version = 1.0f;                                       // 0x3f800000 immediate
    hdr.type = 1;
    hdr.count = n;
    hdr.size = 0x74;
    CEditorLayerFileRecord *recs = (CEditorLayerFileRecord *)Mem_Alloc((size_t)(n * 0x74));
    int32_t *refs = (int32_t *)Mem_Alloc((size_t)(g_nEditorModelCount_589c8c * 4));
    int32_t *remap = (int32_t *)Mem_Alloc((size_t)(g_nEditorModelCount_589c8c * 4));
    for (int32_t i = 0; i < g_nEditorModelCount_589c8c; ++i)
        refs[i] = 0;
    for (CEditorPlacedObject *p = *headSlot; p; p = p->next)
        refs[p->record154]++;
    int32_t used = 0;
    for (int32_t i = 0; i < g_nEditorModelCount_589c8c; ++i)
        if (refs[i] != 0)
            remap[i] = used++;

    CEditorLayerFileRecord *r = recs;
    for (CEditorPlacedObject *p = *headSlot; p; p = p->next, ++r) {
        memcpy(r->pos, &p->posWorldX14, 12);
        memcpy(r->rot, &p->rot20, 12);
        memcpy(r->scale, p->scale2c, 12);
        r->flags = p->flags48;
        r->model = p->record154;
        r->team = p->team44;
        r->link = p->linkedObject ? p->linkedObject->fileIndex160 : -1;
        strcpy(r->name, p->szName17c);
        for (int32_t k = 0; k < 8; ++k)
            r->custom[k] = p->custom1b0[k];
        r->model = remap[r->model];
    }

    VFS_NotifyWrite(file, file->vtable->Write(file, &hdr, 0x10, 1));
    VFS_NotifyWrite(file, file->vtable->Write(file, recs, 0x74, n));
    hdr.version = 1.0f;
    hdr.type = 2;
    hdr.count = used;
    hdr.size = 0x10;
    VFS_NotifyWrite(file, file->vtable->Write(file, &hdr, 0x10, 1));
    char modelName[0x20];
    memset(modelName, 0, sizeof modelName);
    for (int32_t i = 0; i < g_nEditorModelCount_589c8c; ++i) {
        if (refs[i] != 0) {
            strcpy(modelName, g_WorldModelEntries[i].name);
            VFS_NotifyWrite(file, file->vtable->Write(file, modelName, 0x10, 1));
        }
    }

    if (layer == 1) {
        WorldNav_BuildAllPairsShortestPaths();
        int32_t nav = g_NavCount_58be1c;
        if (nav != 0) {
            hdr.version = 1.0f;
            hdr.type = 3;
            hdr.count = 1;
            hdr.size = nav * nav * 5;
            VFS_NotifyWrite(file, file->vtable->Write(file, &hdr, 0x10, 1));
            VFS_NotifyWrite(file, file->vtable->Write(file, g_NavNextHop_58a018,
                                                      g_NavCount_58be1c * g_NavCount_58be1c, 1));
            VFS_NotifyWrite(file, file->vtable->Write(file, g_NavDistMatrix_58a0cc,
                                                      (g_NavCount_58be1c * g_NavCount_58be1c) << 2, 1));
        }
    }

    hdr.version = 1.0f;
    hdr.type = 0;
    VFS_NotifyWrite(file, file->vtable->Write(file, &hdr, 0x10, 1));
    Mem_Free(recs);
    Mem_Free(refs);
    Mem_Free(remap);
    CVirtualFile *slot = file;
    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&slot);
}
RE_REPLACE_SIG(0x00458c70, WorldEditor_SaveLayerToFile, "src/game/world_editor.cpp", "81ecbc0000");

// ===========================================================================
// Chunk 2 (M105d/M105e): the .lyr loader and the spawn-point scan.

// 0x00403850 (component.cpp:73): thiscall(params), plain RET (0x0040387c).
#define SWeaponImpactParams_Clear RE_FUNC(void(__attribute__((thiscall)) *)(void *), 0x00403850)
// 0x004cc540: thiscall(loader; table, arg0..arg3), RET 0x14 (world.cpp:1040; no ADD ESP at
// 0x00459856 / 0x004599fc).
// 0x004cc540 is __fastcall(ECX = model name, EDX = slot index, stack: table, a0..a3),
// RET 0x14: it reads EDX at 0x004cc54c (MOV [ESP+0x30],EDX) and 0x004cc573 (CMP
// [EBP+EDX*4],0); every original caller leaves EDX = slot+0x08 live from its own
// table[index] check (e.g. 0x0041a732, 0x004729a8). Declared thiscall until
// 2026-11-08 -> EDX was garbage -> W11 crash at 0x004cc573 on mission load.
#define LoadUnit_LoadOrCompileUnitModel \
    RE_FUNC(void(__attribute__((fastcall)) *)(void *, int32_t, int32_t *, int32_t, int32_t, int32_t, int32_t), 0x004cc540)
#define Stratosphere_FatalErrorBox RE_FUNC(void(__cdecl *)(const char *, ...), 0x00425cb0)  // ADD ESP,8 0x00459868
#define CRT_stricmp crt_stricmp  // M124i bridge (was RE_FUNC at 0x0052a470)  // // ADD ESP,8 0x00459747
#define k_WorldDirNames ((const char *const *)(uintptr_t)0x00566ee0) // MOV EDI,[EDX*4+0x566ee0]

// Called before their definitions (VA calls, #undef right before each definition).
#define CEditorModelDescriptor_GetOrLoadModelPtr \
    RE_FUNC(int32_t *(__attribute__((thiscall)) *)(CWorldModelSlot *), 0x004599d0)
#define WorldLoader_ScanLayerFileForSpawnPoints \
    RE_FUNC(void(__attribute__((fastcall)) *)(const char *, CSpawnPointEntry *, int32_t, int32_t), 0x00459b90)

// FCOMP [0x0053c0a4] / FNSTSW / TEST AH,0x40 (C3): "equal" is also taken for an unordered
// (NaN) version. REPLY FIX: the replies compared with `==`, which rejects a NaN version.
static inline bool EditorLyrVersionOk(float v)
{
    return !(v < g_fConstOne_53c0a4) && !(v > g_fConstOne_53c0a4);
}

// The model-slot load the 0x004599d0 body does and 0x00459150 inlines (0x0045982e..
// 0x00459878): load once when the slot has a table whose entry is still 0 (loader ECX =
// +0x04, else the fatal box with the index), then the slot's model pointer.
static inline int32_t *EditorModelSlotGetOrLoad(CWorldModelSlot *s)
{
    if (s->table && s->table[s->index] == 0) {
        if (s->loader)
            LoadUnit_LoadOrCompileUnitModel(s->loader, s->index, s->table, s->arg0, s->arg1, s->arg2, s->arg3);
        else
            Stratosphere_FatalErrorBox(g_StrUnableToLoadUnit_54229c, s->index);
    }
    return s->table ? &s->table[s->index] : &s->single;
}

// ===========================================================================
// 0x00459150: fastcall(name ECX -> EBX, layer EDX -> EBP/[ESP+0x10]), plain RET.
// Asm 0x00459150..0x004599bb (0x28c frame). A CEditorPlacedObject template lives on the
// frame (0x48..0x21c): +0x00..+0x0c = 0, 0x00403850 on +0x50, +0xe0/+0x128/+0x12c..+0x134/
// +0x13c..+0x148 = 0, +0x138 = -1; its "destructor" at the end deletes +0x128 (vtable slot 0,
// arg 1) and frees +0x13c/+0x148 (0x00459975..0x004599ae), also on the open-failure path.
// Path = world dir + "\\" + name + ".LAY"; the layer name +0x2c gets `name`; layer 1 first
// frees the nav tables 0x0058a028/0x0058a018/0x0058a0cc (each zeroed). Open "rb" (tag line
// 0xfd6); every object of the layer is destroyed (0x0044fc70 returns the next one). Chunks
// (switch on the type, unsigned JA > 3 -> skip): 0 end; 1 objects (size 0x74 and version 1):
// read n records, for each with a free object in the layer fill the template (layer,
// pos/rot/scale, flags, model, team, name, custom, model pointer via 0x004599d0 on slot
// 0x0058a0d8 + model*0x20, link NULL, file index i) and 0x0044f3b0(free, &template), then
// resolve every link index by fileIndex160 (the owner lookup can yield NULL; the original
// then faults on the store 0x0045956b - kept); 2 model names (size 0x10, version 1): read
// n2 16-byte names; 3 nav (layer 1, version 1, size n*n*5 with n = the chunk-1 count, count
// 1): table of n object pointers indexed by fileIndex160 over layer 1, [0x0058be1c] = n,
// next-hop n*n bytes, distances n*n*4 bytes; anything else is skipped with Seek(count*size,
// 1). After the end chunk, when names were read: each name is looked up in the model list
// 0x0058b180 (CRT_stricmp; count [0x00589c8c] re-read) or appended (copying entry 0's
// code/type and slot 0's 0x20 bytes), then every object gets its model remapped and loaded
// (inline 0x004599d0), +0xe0 = model pointer, +0x1d0 = template block [0x00576948] +
// entry.slot*0x50, +0x168 = colour table [0x0058bec8 if 0x00574b48 else 0x00549f78]
// [entry.type], +0x16c/+0x170 = template f04, +0x174 = template b08 sign-extended,
// +0x19c..+0x1a8 = template dw0c[], then 0x0044f5a0. Frees records/names, closes the file.
// The chunk-1 count ([ESP+0x40]) and chunk-2 count ([ESP+0x1c]) are uninitialised in the
// original until their chunk is read; they start at 0 here.
#undef WorldEditor_LoadLayerFromFile
void __attribute__((fastcall)) WorldEditor_LoadLayerFromFile(const char *name, int32_t layer)
{
    CEditorPlacedObject tmpl;
    tmpl.next = NULL;
    tmpl.prev004 = NULL;
    tmpl.activeHead008 = NULL;
    tmpl.freeHead00c = NULL;
    SWeaponImpactParams_Clear(tmpl.mat50);
    tmpl.dw0e0 = 0;
    tmpl.subObj128 = NULL;
    tmpl.dw12c[0] = tmpl.dw12c[1] = tmpl.dw12c[2] = 0;
    tmpl.heap13c = NULL;
    tmpl.dw140[0] = tmpl.dw140[1] = 0;
    tmpl.heap148 = NULL;
    CEditorLayerFileRecord *recs = NULL;
    char *names = NULL;
    int32_t n1 = 0, n2 = 0;

    char path[0x80];
    strcpy(path, g_ActiveWorldDirBuf);
    tmpl.i138 = -1;
    strcat(path, kStrBackslash_54527c);
    strcat(path, name);
    strcat(path, k_ExtLAY);
    CEditorLayer *L = &g_EditorLayers[layer];
    strcpy(L->name, name);
    if (layer == 1) {
        Mem_Free(g_NavWaypointObjs_58a028);
        g_NavWaypointObjs_58a028 = NULL;
        Mem_Free(g_NavNextHop_58a018);
        g_NavNextHop_58a018 = NULL;
        Mem_Free(g_NavDistMatrix_58a0cc);
        g_NavDistMatrix_58a0cc = NULL;
    }

    CVirtualFile *file = (CVirtualFile *)VFS_Open(g_pFileManager_5eaec0, path, g_StrModeRb_5414a4, k_PeditCpp, 0xfd6);
    if (file) {
        for (CEditorPlacedObject *p = L->head; p;)
            p = CEditorPlacedObject_DestroyAndReturnToFreeList(p);

        int32_t done = 0;
        do {
            CEditorLayerChunkHeader hdr;
            CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, &hdr, 0x10, 1));
            switch ((uint32_t)hdr.type) {
            case 0:
                done = 1;
                break;
            case 1:
                if (hdr.size != 0x74 || !EditorLyrVersionOk(hdr.version)) {
                    file->vtable->Seek(file, hdr.count * hdr.size, 1);
                    break;
                }
                n1 = hdr.count;
                recs = (CEditorLayerFileRecord *)Mem_Alloc((size_t)(n1 * 0x74));
                CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, recs, 0x74, n1));
                for (int32_t i = 0; i < n1; ++i) {
                    CEditorPlacedObject *dst = L->freeHead;
                    if (!dst)
                        continue;
                    const CEditorLayerFileRecord *r = &recs[i];
                    tmpl.value150 = layer;
                    memcpy(&tmpl.posWorldX14, r->pos, 12);
                    memcpy(&tmpl.rot20, r->rot, 12);
                    memcpy(tmpl.scale2c, r->scale, 12);
                    tmpl.flags48 = r->flags;
                    tmpl.record154 = r->model;
                    tmpl.team44 = r->team;
                    strcpy(tmpl.szName17c, r->name);
                    for (int32_t k = 0; k < 8; ++k)
                        tmpl.custom1b0[k] = r->custom[k];
                    tmpl.dw0e0 = (uint32_t)*CEditorModelDescriptor_GetOrLoadModelPtr(&g_WorldModelLoadSlots[r->model]);
                    tmpl.linkedObject = NULL;
                    tmpl.fileIndex160 = i;
                    CEditorPlacedObject_InitFromTemplate(dst, &tmpl);
                }
                for (int32_t i = 0; i < n1; ++i) {
                    int32_t link = recs[i].link;
                    if (link == -1)
                        continue;
                    CEditorPlacedObject *head = L->head;
                    CEditorPlacedObject *owner = head;
                    while (owner && owner->fileIndex160 != i)
                        owner = owner->next;
                    CEditorPlacedObject *target = head;
                    while (target && target->fileIndex160 != link)
                        target = target->next;
                    owner->linkedObject = target;
                }
                break;
            case 2:
                if (hdr.size == 0x10 && EditorLyrVersionOk(hdr.version)) {
                    n2 = hdr.count;
                    names = (char *)Mem_Alloc((size_t)(n2 << 4));
                    CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, names, 0x10, n2));
                } else {
                    file->vtable->Seek(file, hdr.count * hdr.size, 1);
                }
                break;
            case 3:
                if (layer == 1 && EditorLyrVersionOk(hdr.version) && hdr.size == n1 * n1 * 5 && hdr.count == 1) {
                    int32_t sq = n1 * n1;
                    g_NavWaypointObjs_58a028 = (CEditorPlacedObject **)Mem_Alloc((size_t)(n1 * 4));
                    for (CEditorPlacedObject *o = g_EditorLayer1Head; o; o = o->next)
                        g_NavWaypointObjs_58a028[o->fileIndex160] = o;
                    g_NavCount_58be1c = n1;
                    g_NavNextHop_58a018 = (uint8_t *)Mem_Alloc((size_t)sq);
                    g_NavDistMatrix_58a0cc = (float *)Mem_Alloc((size_t)(sq * 4));
                    CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, g_NavNextHop_58a018, sq, 1));
                    CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, g_NavDistMatrix_58a0cc, sq * 4, 1));
                } else {
                    file->vtable->Seek(file, hdr.count * hdr.size, 1);
                }
                break;
            default:
                file->vtable->Seek(file, hdr.count * hdr.size, 1);
                break;
            }
        } while (!done);

        if (names) {
            int32_t *remap = (int32_t *)Mem_Alloc((size_t)(n2 * 4));
            const char *nm = names;
            for (int32_t i = 0; i < n2; ++i, nm += 0x10) {
                int32_t m = 0;
                for (; m < g_nEditorModelCount_589c8c; ++m) {
                    if (CRT_stricmp(nm, g_WorldModelEntries[m].name) == 0) {
                        remap[i] = m;
                        break;
                    }
                }
                if (m == g_nEditorModelCount_589c8c) {               // append (0x0045976b..0x004597de)
                    strcpy(g_WorldModelEntries[m].name, nm);
                    g_WorldModelEntries[m].code = g_WorldModelEntries[0].code;
                    g_WorldModelEntries[m].type = g_WorldModelEntries[0].type;
                    g_WorldModelLoadSlots[m] = g_WorldModelLoadSlots[0];
                    remap[i] = m;
                    g_nEditorModelCount_589c8c = g_nEditorModelCount_589c8c + 1;
                }
            }
            for (CEditorPlacedObject *o = L->head; o; o = o->next) {
                o->record154 = remap[o->record154];
                o->dw0e0 = (uint32_t)*EditorModelSlotGetOrLoad(&g_WorldModelLoadSlots[o->record154]);
                const CWorldModelEntry *e = &g_WorldModelEntries[o->record154];
                o->template1d0 = (CEditorObjectTemplate *)((uint8_t *)g_pUnitStringBlock_576948 + e->slot * 0x50);
                o->value168 = g_574b48 ? g_ModelColorsAlt_58bec8[e->type] : g_ModelColors_549f78[e->type];
                float f = o->template1d0->f04;                   // FLD / FST / FSTP
                o->f170 = f;
                o->f16c = f;
                o->i174 = (int32_t)o->template1d0->b08;
                for (int32_t k = 0; k < 4; ++k)
                    o->dw19c[k] = o->template1d0->dw0c[k];
                CEditorPlacedObject_RebuildWorldCollisionAndTerrain(o);
            }
            Mem_Free(remap);
        }
        Mem_Free(recs);
        Mem_Free(names);
        CVirtualFile *slot = file;
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&slot);
    }

    // template "destructor" (0x00459975..0x004599ae; the failure path joins at 0x0045932e)
    if (tmpl.subObj128) {
        typedef void(__attribute__((thiscall)) * DelFn)(void *, int32_t);
        (*(DelFn *)*(void **)tmpl.subObj128)(tmpl.subObj128, 1);
    }
    tmpl.subObj128 = NULL;
    Mem_Free(tmpl.heap13c);
    Mem_Free(tmpl.heap148);
}
RE_REPLACE_SIG(0x00459150, WorldEditor_LoadLayerFromFile, "src/game/world_editor.cpp", "81ec8c0200");

// ===========================================================================
// 0x004599d0: thiscall(slot ECX -> ESI), plain RET. Asm 0x004599d0..0x00459a25: the
// load-once body above, returning &table[index] or &slot->single (MOV EAX,ESI 0x00459a21).
#undef CEditorModelDescriptor_GetOrLoadModelPtr
int32_t *__attribute__((thiscall)) CEditorModelDescriptor_GetOrLoadModelPtr(CWorldModelSlot *slot)
{
    return EditorModelSlotGetOrLoad(slot);
}
RE_REPLACE_SIG(0x004599d0, CEditorModelDescriptor_GetOrLoadModelPtr, "src/game/world_editor.cpp", "568bf1578b");

// ===========================================================================
// 0x00459a30: fastcall(world ECX, mission EDX; stack out, max, arg3), RET 0xc (0x00459b88).
// Asm 0x00459a30..0x00459b88: clears label[0] of `max` 0x28-byte slots (signed JLE), saves
// the world dir (0x20-byte frame copy at [ESP+0x14]), sets it to 0x00566ee0[world], scans
// "world", then "single%d"/"multi%d"/"mission%d" (flags 0x00574b34 / 0x00574b38) and
// "psingle%d"/"pmulti%d"/"point%d" of `mission` (sprintf into 0x005bbd60), each with
// (ECX = name, EDX = out, stack max, arg3), and restores the dir. The save buffer is 0x100
// bytes here so a long directory cannot overrun this frame (same bytes otherwise).
void __attribute__((fastcall)) WorldLoader_LoadMissionSpawnPoints(int32_t world, int32_t mission,
                                                                   CSpawnPointEntry *out, int32_t max, int32_t arg3)
{
    for (int32_t i = 0; i < max; ++i)
        out[i].label[0] = 0;
    char saved[0x100];
    strcpy(saved, g_ActiveWorldDirBuf);
    strcpy(g_ActiveWorldDirBuf, k_WorldDirNames[world]);
    char *buf = g_MissionFileNameBuf_5bbd60;
    WorldLoader_ScanLayerFileForSpawnPoints(k_BaseLayerName, out, max, arg3);
    CRT_sprintf(buf, g_IsSinglePlayerCustom_574b34 ? kStrFmtSingle : g_IsMultiplayer_574b38 ? kStrFmtMulti : kStrFmtMission,
                mission);
    WorldLoader_ScanLayerFileForSpawnPoints(buf, out, max, arg3);
    CRT_sprintf(buf, g_IsSinglePlayerCustom_574b34 ? k_FmtPSingle : g_IsMultiplayer_574b38 ? k_FmtPMulti : k_FmtPoint,
                mission);
    WorldLoader_ScanLayerFileForSpawnPoints(buf, out, max, arg3);
    strcpy(g_ActiveWorldDirBuf, saved);
}
RE_REPLACE_SIG(0x00459a30, WorldLoader_LoadMissionSpawnPoints, "src/game/world_editor.cpp", "83ec24538b");

// ===========================================================================
// 0x00459b90: fastcall(name ECX, out EDX -> EBX; stack max, unused), RET 8 (0x00459e10).
// Asm 0x00459b90..0x00459e10: path = dir + "\\" + name + ".LAY" (0x80 bytes at [ESP+0x30]),
// open "rb" (line 0x10b9), NULL returns. Chunk loop: 0 ends, 1 with size 0x74 and version 1
// reads n records (the pointer is overwritten by a second chunk 1; only the last is freed,
// as in the original) and for each record whose name holds '^' cuts the name there and,
// with max > 0, copies it into the first slot with label[0] == 0 (x = record pos[0], z =
// pos[2]); every other chunk is skipped (Seek count*size, origin 1). Frees the records,
// closes through a frame slot.
#undef WorldLoader_ScanLayerFileForSpawnPoints
void __attribute__((fastcall)) WorldLoader_ScanLayerFileForSpawnPoints(const char *name, CSpawnPointEntry *out,
                                                                        int32_t max, int32_t unused)
{
    (void)unused;
    char path[0x80];
    strcpy(path, g_ActiveWorldDirBuf);
    CEditorLayerFileRecord *recs = NULL;
    strcat(path, kStrBackslash_54527c);
    strcat(path, name);
    strcat(path, k_ExtLAY);
    CVirtualFile *file = (CVirtualFile *)VFS_Open(g_pFileManager_5eaec0, path, g_StrModeRb_5414a4, k_PeditCpp, 0x10b9);
    if (!file)
        return;
    int32_t done = 0;
    do {
        CEditorLayerChunkHeader hdr;
        CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, &hdr, 0x10, 1));
        if (hdr.type == 0) {
            done = 1;
        } else if (hdr.type == 1 && hdr.size == 0x74 && EditorLyrVersionOk(hdr.version)) {
            int32_t n = hdr.count;
            recs = (CEditorLayerFileRecord *)Mem_Alloc((size_t)(n * 0x74));
            CVirtualFile_NotifyReadCallbacks(file, file->vtable->Read(file, recs, 0x74, n));
            for (int32_t r = 0; r < n; ++r) {
                char *label = recs[r].name;
                int32_t len = (int32_t)strlen(label);
                int32_t i = 0;
                for (; i < len; ++i) {
                    if (label[i] == '^') {
                        label[i] = 0;
                        break;
                    }
                }
                if (i >= len)
                    continue;
                for (int32_t s = 0; s < max; ++s) {
                    if (out[s].label[0] == 0) {
                        strcpy(out[s].label, label);
                        out[s].x = recs[r].pos[0];
                        out[s].z = recs[r].pos[2];
                        break;
                    }
                }
            }
        } else {
            file->vtable->Seek(file, hdr.count * hdr.size, 1);
        }
    } while (!done);
    Mem_Free(recs);
    CVirtualFile *slot = file;
    VFS_CloseFile(g_pFileManager_5eaec0, (void **)&slot);
}
RE_REPLACE_SIG(0x00459b90, WorldLoader_ScanLayerFileForSpawnPoints, "src/game/world_editor.cpp", "81eca00000");

// ===========================================================================
// The two layer-walk leaves. Defined last: every call above goes through the world.h VA
// macros. 0x00457930 itself still calls 0x00457980 through the VA.
#undef WorldEditor_GetNextObjectInLayers
CEditorPlacedObject *__attribute__((fastcall)) WorldEditor_GetNextObjectInLayers(int32_t filter, int32_t *layer,
                                                                                CEditorPlacedObject *cur);

// 0x00457930: fastcall(filter ECX -> EDI, &layer EDX -> ESI; stack cur), RET 4.
// Asm 0x00457930..0x0045797b: cur->next if non-NULL; else *layer is advanced (stored
// before each test) while < 6, the first layer passing the filter returns its head
// (index re-read from *layer, 0x00457964), exhaustion returns 0.
CEditorPlacedObject *__attribute__((fastcall)) WorldEditor_GetNextObjectInLayers(int32_t filter, int32_t *layer,
                                                                                CEditorPlacedObject *cur)
{
    CEditorPlacedObject *n = cur->next;
    if (n)
        return n;
    int32_t l = *layer + 1;
    *layer = l;
    while (l < 6) {
        if (WorldEditor_DoesLayerMatchFilter(l, filter))
            return g_EditorLayers[*layer].head;
        l = *layer + 1;
        *layer = l;
    }
    return NULL;
}
RE_REPLACE_SIG(0x00457930, WorldEditor_GetNextObjectInLayers, "src/game/world_editor.cpp", "8b44240456");

#undef WorldEditor_DoesLayerMatchFilter
int __attribute__((fastcall)) WorldEditor_DoesLayerMatchFilter(int layer, int filter);

// 0x00457980: fastcall(layer ECX, filter EDX), plain RET. Asm 0x00457980..0x00457a50,
// jump table 0x00457a54 (11 cases, unsigned JA 0x00457a4d for filter > 10): 0 when the
// layer head is NULL; 0 visible, 1 visible && editable, 2 any, 3 visible && !editable,
// 4 hidden, 5 layer 0/2, 6 layer 0/2/3, 7..10 layer == 0..3.
int __attribute__((fastcall)) WorldEditor_DoesLayerMatchFilter(int layer, int filter)
{
    const CEditorLayer *r = &g_EditorLayers[layer];
    if (r->head == NULL)
        return 0;
    switch ((uint32_t)filter) {
    case 0: return r->visible != 0;
    case 1: return (r->visible != 0 && r->editable != 0) ? 1 : 0;
    case 2: return 1;
    case 3: return (r->visible != 0 && r->editable == 0) ? 1 : 0;
    case 4: return r->visible == 0;
    case 5: return (layer == 0 || layer == 2) ? 1 : 0;
    case 6: return (layer == 0 || layer == 2 || layer == 3) ? 1 : 0;
    case 7: return layer == 0;
    case 8: return layer == 1;
    case 9: return layer == 2;
    case 10: return layer == 3;
    default: return 0;
    }
}
RE_REPLACE_SIG(0x00457980, WorldEditor_DoesLayerMatchFilter, "src/game/world_editor.cpp", "8d048956c1");

// ===========================================================================
// Milestone I117: M103 / M103a World Editor Functions (13 fns: 0x0044f3b0..0x00450f50)
// ===========================================================================

#undef CEditorPlacedObject_InitFromTemplate
#undef CEditorPlacedObject_RebuildWorldCollisionAndTerrain
#undef CEditorPlacedObject_DestroyAndReturnToFreeList

struct SEditorModelTableEntry {
    char    m_szName[20];    // +0x00 (0x58b180)
    int32_t m_nCategory;     // +0x14 (0x58b194)
    int32_t m_nMetadataIdx;  // +0x18 (0x58b198)
};
static_assert(sizeof(SEditorModelTableEntry) == 28, "SEditorModelTableEntry size 28");

struct SEditorTypeMetadata {
    uint32_t unk_00;                  // +0x00
    float    m_fDefaultRadiusOrStat;  // +0x04
    int8_t   m_nDefaultByte08;        // +0x08
    uint8_t  unk_09[0x03];
    uint32_t m_auParams0C[4];         // +0x0c..+0x1b
    float    m_fBoundingSphereRadius; // +0x1c
    float    m_afBoundingPts[4][3];   // +0x20..+0x4f
};
static_assert(sizeof(SEditorTypeMetadata) == 0x50, "SEditorTypeMetadata size 0x50");

struct SEditorVisibilityNode {
    uint8_t unk_00[0x20];
    uint8_t m_uVisFlags; // +0x20
};

struct CCollisionObject_WE {
    void **vtable;
    uint8_t pad_04[0x2c];
    CEditorPlacedObject *m_pEditorObj; // +0x30
};

#define CModelInstance_CacheModelSpaceVertices RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *), 0x004d5090)
#define CModelInstance_FreeCachedModelSpaceVertices RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x004d51d0)
#define WE_RegisterJumpgate RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *, float, CEditorPlacedObject *), 0x004a0840)
#define WE_RegisterBuilding RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *, void *, CEditorPlacedObject *), 0x0049f840)
#define WE_RegisterLedge RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *, float, void *), 0x004a0140)
#define WE_RegisterMountain RE_FUNC(int32_t (__attribute__((fastcall)) *)(void *, void *, float, void *, CEditorPlacedObject *), 0x0049fcf0)
#ifndef Mat4_Multiply
#define Mat4_Multiply RE_FUNC(void (__fastcall *)(void *pOut, const void *pMatA, const void *pMatB), 0x00427560)
#endif
#ifndef CMatrix4x4_ProjectPointToScreen
#define CMatrix4x4_ProjectPointToScreen RE_FUNC(void (__fastcall *)(const void *pMat, const float *pPt3D, int32_t *pOutScreen3D, const void *pViewport), 0x004a6cd0)
#endif
#define FastMath_Cos RE_FUNC(float (__attribute__((stdcall)) *)(float), 0x004ada30)
#define Modelmgr_Destroy RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004ce270)
#define CHudManager_InvalidateAll RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00477fb0)
// 0x00477d30 is hooked in world.cpp (signature hook at world.cpp:5841); the call at
// world_editor.cpp:1930 goes through this RE_FUNC pointer (the M132b rename removed the
// two-step Ghidra-name alias here; the macro expansion is unchanged).
#define CHudManager_CheckResolutionOrModeChange RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00477d30)
#define Render_ClearViewportZBuffer RE_FUNC(void (__cdecl *)(void), 0x004d0b80)
#define CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *, void *), 0x004d5200)
#define CFogTableManager_SetFogParametersIfChanged RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, float, float), 0x004d4e30)
#define GroundTileMap_TransformAllTilesForOverview RE_FUNC(void (__attribute__((thiscall)) *)(void *, const void *, const void *), 0x004600a0)
#define GroundTileMap_RenderVisibleTiles RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, void *), 0x0045fe90)
#ifndef CModelInstance_RenderHierarchical
#define CModelInstance_RenderHierarchical RE_FUNC(void (__fastcall *)(void *pModelInst, int bUpdate, int nFlags), 0x004d0dd0)
#endif
#ifndef CInputMapper_IsKeyDown
#define CInputMapper_IsKeyDown RE_FUNC(uint8_t (__fastcall *)(uint8_t uKey, int bRaw), 0x004e48e0)
#endif
#define CCameraController_RotateYawLeft RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004aff70)
#define CCameraController_RotateYawRight RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004b0000)
#define Render_SetViewMatrixFromCameraPosAndAngles RE_FUNC(void (__attribute__((fastcall)) *)(const void *, const void *), 0x004d3d70)
#define Render_SetProjectionMatrixFromFrustum RE_FUNC(int32_t (__attribute__((fastcall)) *)(const void *, const void *, float, float, float), 0x004d3ea0)

void __cdecl WorldEditor_Render3DObjectsAndPickHover(void);
void __cdecl WorldEditor_Render2DOverlaysAndHUD(void);

// 0x0044f3b0: __thiscall(CEditorPlacedObject *this_ptr, const CEditorPlacedObject *pSrc), RET 4.
void __attribute__((thiscall)) CEditorPlacedObject_InitFromTemplate(CEditorPlacedObject *this_ptr, const CEditorPlacedObject *pSrc)
{
    if (this_ptr->prev004 != NULL) {
        *(CEditorPlacedObject **)this_ptr->prev004 = this_ptr->next;
    }
    if (this_ptr->next != NULL) {
        this_ptr->next->prev004 = this_ptr->prev004;
    }

    CEditorPlacedObject **ppActiveHead = (CEditorPlacedObject **)this_ptr->activeHead008;
    this_ptr->next = *ppActiveHead;
    *ppActiveHead = this_ptr;
    this_ptr->prev004 = ppActiveHead;
    if (this_ptr->next != NULL) {
        this_ptr->next->prev004 = this_ptr;
    }

    this_ptr->uiNode010 = NULL;

    SEditorModelTableEntry *pModelTable = (SEditorModelTableEntry *)g_WorldModelEntries;
    int32_t metaIdx = pModelTable[pSrc->record154].m_nMetadataIdx;
    SEditorTypeMetadata *pMetaBase = *(SEditorTypeMetadata **)&g_pUnitStringBlock_576948;
    this_ptr->template1d0 = (CEditorObjectTemplate *)&pMetaBase[metaIdx];

    this_ptr->posWorldX14 = pSrc->posWorldX14;
    this_ptr->posWorldY18 = pSrc->posWorldY18;
    this_ptr->posWorldZ1c = pSrc->posWorldZ1c;

    this_ptr->rot20 = pSrc->rot20;
    this_ptr->yaw24 = pSrc->yaw24;
    this_ptr->rot28 = pSrc->rot28;

    this_ptr->scale2c[0] = pSrc->scale2c[0];
    this_ptr->scale2c[1] = pSrc->scale2c[1];
    this_ptr->scale2c[2] = pSrc->scale2c[2];

    this_ptr->team44 = pSrc->team44;
    this_ptr->flags48 = pSrc->flags48;
    this_ptr->value150 = pSrc->value150;
    this_ptr->field090 = 0;
    this_ptr->dw0e0 = pSrc->dw0e0;
    this_ptr->record154 = pSrc->record154;
    this_ptr->fileIndex160 = pSrc->fileIndex160;

    for (int i = 0; i < 32; ++i) {
        this_ptr->szName17c[i] = pSrc->szName17c[i];
    }
    for (int i = 0; i < 8; ++i) {
        this_ptr->custom1b0[i] = pSrc->custom1b0[i];
    }

    this_ptr->linkedObject = pSrc->linkedObject;
    this_ptr->pendingDelete14c = 0;
    this_ptr->clone15c = NULL;
    this_ptr->collision1ac = NULL;

    int32_t catIdx = pModelTable[this_ptr->record154].m_nCategory;
    if (g_574b48 != 0) {
        this_ptr->value168 = (uint32_t)(uintptr_t)(g_ModelColorsAlt_58bec8)[catIdx];
    } else {
        this_ptr->value168 = (uint32_t)(uintptr_t)(g_ModelColors_549f78)[catIdx];
    }

    SEditorTypeMetadata *pMeta = (SEditorTypeMetadata *)this_ptr->template1d0;
    float defStat = pMeta->m_fDefaultRadiusOrStat;
    this_ptr->f170 = defStat;
    this_ptr->f16c = defStat;
    this_ptr->i174 = (int32_t)pMeta->m_nDefaultByte08;

    for (int i = 0; i < 4; ++i) {
        this_ptr->dw19c[i] = pMeta->m_auParams0C[i];
    }

    this_ptr->revealBitIdx178 = 0;
    Euler_NonUniformScaleZXY(&this_ptr->posWorldX14, &this_ptr->rot20, &this_ptr->scale2c[0], (float *)&this_ptr->mat50);
}
RE_REPLACE_SIG(0x0044f3b0, CEditorPlacedObject_InitFromTemplate, "src/game/world_editor.cpp", "5153558bc1");

// 0x0044f5a0: __thiscall(CEditorPlacedObject *this_ptr), RET 0.
void __attribute__((thiscall)) CEditorPlacedObject_RebuildWorldCollisionAndTerrain(CEditorPlacedObject *this_ptr)
{
    if (this_ptr->collision1ac != NULL) {
        typedef void (__attribute__((thiscall)) *DtorFn)(void *, int);
        DtorFn pfnDtor = (DtorFn)(*(void ***)this_ptr->collision1ac)[0];
        pfnDtor(this_ptr->collision1ac, 1);
    }

    int32_t layerIdx = this_ptr->value150;
    this_ptr->collision1ac = NULL;
    if (layerIdx == 1 || layerIdx == 3 || layerIdx == 5) {
        return;
    }

    SEditorModelTableEntry *pModelTable = (SEditorModelTableEntry *)g_WorldModelEntries;
    int32_t category = pModelTable[this_ptr->record154].m_nCategory;
    if (category == 10 || category == 1 || category == 2 || category == 3 ||
        category == 6  || category == 7 || category == 8 || category == 9) {
        CModelInstance_CacheModelSpaceVertices(g_FogTableManager_5be600, &this_ptr->mat50);
    }

    int32_t modelTypeIdx = this_ptr->record154;
    category = pModelTable[modelTypeIdx].m_nCategory;
    void *pCreatedObj = NULL;

    if (category == 10) {
        this_ptr->posWorldY18 = g_DefaultWeatherCamY_589a84;
        this_ptr->scale2c[2] = 1.0f;
        this_ptr->scale2c[1] = 1.0f;
        this_ptr->scale2c[0] = 1.0f;
        this_ptr->rot28 = 0.0f;
        this_ptr->rot20 = 0.0f;
        Euler_NonUniformScaleZXY(&this_ptr->posWorldX14, &this_ptr->rot20, &this_ptr->scale2c[0], (float *)&this_ptr->mat50);
        WE_RegisterJumpgate(&this_ptr->mat50, &pCreatedObj, g_DefaultWeatherCamY_589a84, this_ptr);
        this_ptr->collision1ac = pCreatedObj;
    } else if (category == 6 || category == 7 || category == 8 || category == 9) {
        WE_RegisterBuilding(g_ModelmgrA_58bf04, &this_ptr->mat50, &pCreatedObj, this_ptr);
        this_ptr->collision1ac = pCreatedObj;
    } else if (category == 2) {
        if (this_ptr->value150 != 0) {
            int modeIdx = (g_IsSinglePlayerCustom_574b34 != 0) ? 1 : 0;
            if (g_IsMultiplayer_574b38 != 0) {
                modeIdx = 2;
            }
            char szBuf[256];
            const char *pszMode = (kStr_54a100)[modeIdx];
            const char *pszWorld = (((const char **)(uintptr_t)&kStr_54a0c8))[g_WorldId_544e94];
            sprintf(
                szBuf,
                kStr_54a318,
                pModelTable[modelTypeIdx].m_szName,
                pszWorld,
                pszMode,
                g_MissionNumber_574b30);
            MessageBoxA(NULL, szBuf, kStr_54a310, MB_ICONINFORMATION);
        } else {
            WE_RegisterLedge(g_ModelmgrC_58bf0c, &this_ptr->mat50, g_DefaultWeatherCamY_589a84, &pCreatedObj);
            this_ptr->collision1ac = pCreatedObj;
        }
    } else if (category == 1 || category == 3) {
        if (category == 1 && this_ptr->value150 != 0) {
            int modeIdx = (g_IsSinglePlayerCustom_574b34 != 0) ? 1 : 0;
            if (g_IsMultiplayer_574b38 != 0) {
                modeIdx = 2;
            }
            char szBuf[256];
            const char *pszMode = (kStr_54a100)[modeIdx];
            const char *pszWorld = (((const char **)(uintptr_t)&kStr_54a0c8))[g_WorldId_544e94];
            sprintf(
                szBuf,
                kStr_54a318,
                pModelTable[modelTypeIdx].m_szName,
                pszWorld,
                pszMode,
                g_MissionNumber_574b30);
            MessageBoxA(NULL, szBuf, kStr_54a310, MB_ICONINFORMATION);
        } else {
            CEditorPlacedObject *pDepositOwner = (category == 3) ? this_ptr : NULL;
            WE_RegisterMountain(g_ModelmgrB_58bf08, &this_ptr->mat50, g_DefaultWeatherCamY_589a84, &pCreatedObj, pDepositOwner);
            this_ptr->collision1ac = pCreatedObj;
        }
    }

    if (this_ptr->collision1ac != NULL) {
        ((CCollisionObject_WE *)this_ptr->collision1ac)->m_pEditorObj = this_ptr;
    }
}
RE_REPLACE_SIG(0x0044f5a0, CEditorPlacedObject_RebuildWorldCollisionAndTerrain, "src/game/world_editor.cpp", "81ec040100");

// 0x0044f850: __thiscall(CEditorPlacedObject *this_ptr), RET 0.
void __attribute__((thiscall)) CEditorPlacedObject_UpdateTransformMatrix(CEditorPlacedObject *this_ptr)
{
    Euler_NonUniformScaleZXY(&this_ptr->posWorldX14, &this_ptr->rot20, &this_ptr->scale2c[0], (float *)&this_ptr->mat50);
}
RE_REPLACE_SIG(0x0044f850, CEditorPlacedObject_UpdateTransformMatrix, "src/game/world_editor.cpp", "8d41508d51");

// 0x0044f870: __thiscall(CEditorPlacedObject *this_ptr, int32_t *pOutRect, int32_t *pOutMinSize), RET 0x8.
int __attribute__((thiscall)) CEditorPlacedObject_ComputeScreenBoundingBox(
    CEditorPlacedObject *this_ptr,
    int32_t *pOutRect,
    int32_t *pOutMinSize)
{
    if (this_ptr->uiNode010 == NULL) {
        CFortress *pFort = *(CFortress **)g_pCameraController_5bde80; // 0x0044f887-8c: [[0x005bde80]]
        if (pFort == NULL) {
            return 0;
        }
        // M140i-14 (x87expr.py 0x0044f870): the differences are FSTP'd as f32
        // (slot[E-0x74] 0044f8b2, slot[E-0x88] 0044f8b8) and the compare at 0044f8d0 is
        //   (g_005be624 * g_005be624) vs ((dx re-staged 80-bit * slot) + (dz * slot)),
        // i.e. each term is UNROUNDED difference x its f32 copy, summed in 80-bit; the old
        // C multiplied the f32 copies by themselves. volatile slots force the memory round
        // trip so GCC cannot reuse the 80-bit register.
        const ld dx80 = (ld)pFort->posX - (ld)this_ptr->posWorldX14;
        const ld dz80 = (ld)pFort->posZ - (ld)this_ptr->posWorldZ1c;
        volatile float dx = (float)dx80;   // FSTP [ESP-0x74+0x94] 0044f8b2
        volatile float dz = (float)dz80;   // FSTP [ESP-0x88+0x94] 0044f8b8
        const ld maxDist = (ld)g_HorizonDist_5be624;
        // M144-8 row 1 (AI-Studio x87_compare_nan @ 0x0044f8d0): the compare is
        // 0044f8c8 FLD ST2 + 0044f8ca `d8cb FMUL ST0,ST3` (H*H on ST0) + 0044f8ce FADDP
        // ST2 (sum on ST1) + 0044f8d0 FCOMPP, so C0 = "H*H < sum OR unordered";
        // 0044f8d4 TEST AH,0x1 + 0044f8d9 JZ 0x0044f8ff continues, and the fall-through
        // 0x0044f8db..0x0044f8e7 returns 0. A NaN distance therefore RETURNS 0 in 1998;
        // the old C `sum > H*H` is false on NaN and fell through. Now x87_c0.
        if (x87_c0(maxDist * maxDist, dx80 * (ld)dx + dz80 * (ld)dz)) {
            return 0;
        }
    } else {
        SEditorVisibilityNode *pVisNode = (SEditorVisibilityNode *)this_ptr->uiNode010;
        if ((pVisNode->m_uVisFlags & 0x02u) == 0) {
            return 0;
        }
    }

    float matModelViewProj[16];
    Mat4_Multiply(matModelViewProj, &this_ptr->mat50, g_ViewProjMatrix);

    SEditorVisibilityNode *pVisNode = (SEditorVisibilityNode *)this_ptr->uiNode010;
    if (g_DebugDrawReady != 0 &&
        pVisNode != NULL &&
        (pVisNode->m_uVisFlags & 0x80u) != 0) {
        float pt[3];
        int32_t outOrigin[3];
        int32_t outX[3];
        int32_t outY[3];
        int32_t outZ[3];

        pt[0] = 0.0f;
        pt[1] = 0.0f;
        pt[2] = 0.0f;
        CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, outOrigin, g_ViewportB_5b71d8);

        pt[0] = 25.0f; // 0x41c80000
        CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, outX, g_ViewportB_5b71d8);

        pt[0] = 0.0f;
        pt[1] = 25.0f;
        CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, outY, g_ViewportB_5b71d8);

        pt[1] = 0.0f;
        pt[2] = 25.0f;
        CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, outZ, g_ViewportB_5b71d8);
    }

    int32_t screenPt[3] = { 0, 0, 0 };
    SEditorModelTableEntry *pModelTable = (SEditorModelTableEntry *)g_WorldModelEntries;
    SEditorTypeMetadata *pMetaBase = *(SEditorTypeMetadata **)&g_pUnitStringBlock_576948;

    const float k_fConst_0053c08c = *k_f_53c08c;
    const float k_fConst_0053c084 = *((const float *)(uintptr_t)&g_fConstZero_53c084);

    for (int i = 0; i < 4; ++i) {
        int32_t metaIdx = pModelTable[this_ptr->record154].m_nMetadataIdx;
        SEditorTypeMetadata *pMeta = &pMetaBase[metaIdx];
        float pt[3];
        pt[0] = pMeta->m_afBoundingPts[i][0];
        pt[1] = pMeta->m_afBoundingPts[i][1];
        pt[2] = pMeta->m_afBoundingPts[i][2];

        if (i == 0) {
            CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, screenPt, g_ViewportB_5b71d8);

            metaIdx = pModelTable[this_ptr->record154].m_nMetadataIdx;
            float radius = pMetaBase[metaIdx].m_fBoundingSphereRadius;
            int32_t halfVpWidth = (g_ClipRight_5b6d58 - g_ClipLeft_5b6d50) / 2;
            // M140i-14 (x87expr tail line "left on the x87 stack at the end", the value
            // __ftol at 0044fab2 consumes): numerator = ((radius * FILD(halfVpWidth)) *
            // g_0053c08c) and denominator = (((slot[E-0x94]*slot[E-0x64] +
            // slot[E-0x90]*slot[E-0x54]) + slot[E-0x8c]*slot[E-0x44]) + slot[E-0x34]) are
            // BOTH still 80-bit at the FDIV (0044fa7a-0044fa9x) - no f32 rounding before
            // the divide, so the quotient fed to ftol is the extended one. The old C
            // stored both through `float` (two extra roundings).
            // M144-8 row 2 (AI-Studio x87_precision_float_expr @ 0x0044fa90): the
            // denominator is one uninterrupted x87 chain - 0044fa90 FLD [pt0] /
            // 0044fa94 FMUL [mat+3] / 0044fa98 FLD [pt1] / 0044fa9c FMUL [mat+7] /
            // 0044faa0 FADDP / 0044faa2 FLD [pt2] / 0044faa6 FMUL [mat+11] / 0044faaa
            // FADDP / 0044faac FADD dword [mat+15] - NO FST/FSTP between them, so every
            // product and sum stays 80-bit. The old C wrote the same shape with FLOAT
            // operands, which this build is free to round at each step (a float-typed
            // sub-expression); the operands are cast to ld so the chain is 80-bit by
            // construction. 0044fa84 `db44241c FILD dword [halfVpWidth]` is an INT push
            // (no f32 round), so the old `(ld)(float)halfVpWidth` is replaced by
            // `(ld)halfVpWidth` - equal only while |halfVpWidth| < 2^24.
            const ld projNum = ((ld)radius * (ld)halfVpWidth) * (ld)k_fConst_0053c08c;
            const ld projW = (((ld)pt[0] * (ld)matModelViewProj[3]
                             + (ld)pt[1] * (ld)matModelViewProj[7])
                             + (ld)pt[2] * (ld)matModelViewProj[11])
                             + (ld)matModelViewProj[15];
            // M144-8 row 3 (AI-Studio ftol_overflow_inf_nan @ 0x0044fab2): 0044fab0 FDIVP
            // leaves the 80-bit quotient, 0044fab2 CALL 0x005283d0 (__ftol) truncates
            // toward zero and stores the LOW DWORD of the int64 (0044fabe MOV [EDX],EAX,
            // before the screenPt[2] gate at 0044fac6) - NaN / out-of-range = the x87
            // indefinite low dword. A bare (int32_t) cast is the forbidden form (fix
            // method 5); x87_ftol mirrors it.
            *pOutMinSize = x87_ftol(projNum / projW);

            if (screenPt[2] < 0) {
                return 0;
            }
            pOutRect[3] = screenPt[1];
            pOutRect[1] = screenPt[1];
            pOutRect[2] = screenPt[0];
            pOutRect[0] = screenPt[0];
        } else {
            // M144-8 row 4 (AI-Studio x87_compare_nan @ 0x0044fae8): the three gates are
            // FLD pt[k] + 0044fae8/faf9/fb0a `d81d84c05300 FCOMP dword [0x0053c084]` +
            // TEST AH,0x40 (C3 = equal OR unordered); JZ 0x0044fb17 enters the project for
            // an ORDERED non-zero component, and 0044fb15 JNZ 0x0044fb70 SKIPS it when all
            // three are 0.0f or NaN. Plain `!=` enters on NaN, so each term became
            // !x87_c3(pt, 0.0f).
            if (!x87_c3((ld)pt[0], (ld)k_fConst_0053c084) ||
                !x87_c3((ld)pt[1], (ld)k_fConst_0053c084) ||
                !x87_c3((ld)pt[2], (ld)k_fConst_0053c084)) {
                CMatrix4x4_ProjectPointToScreen(matModelViewProj, pt, screenPt, g_ViewportB_5b71d8);
                if (screenPt[2] < 0) {
                    return 0;
                }
                if (pOutRect[1] >= screenPt[1]) {
                    pOutRect[1] = screenPt[1];
                }
                if (pOutRect[3] <= screenPt[1]) {
                    pOutRect[3] = screenPt[1];
                }
                if (pOutRect[0] >= screenPt[0]) {
                    pOutRect[0] = screenPt[0];
                }
                if (pOutRect[2] <= screenPt[0]) {
                    pOutRect[2] = screenPt[0];
                }
            }
        }

        if (g_DebugDrawReady != 0 &&
            pVisNode != NULL &&
            (pVisNode->m_uVisFlags & 0x80u) != 0) {
            uint8_t *pSpriteBase = g_SpriteBase;
            typedef void (__attribute__((fastcall)) *DrawDebugMarkerFn)(int, int, void *, void *, int);
            DrawDebugMarkerFn pfnDraw = *(DrawDebugMarkerFn *)&g_DrawSprite;
            pfnDraw(screenPt[0], screenPt[1], pSpriteBase + (i + 0x18) * 0x1c, ((void *)(uintptr_t)&g_ClipLeft_5b6d50), 1);
        }
    }

    pOutRect[1] -= *pOutMinSize;
    pOutRect[3] += *pOutMinSize;
    pOutRect[0] -= *pOutMinSize;
    pOutRect[2] += *pOutMinSize;

    int32_t height = pOutRect[3] - pOutRect[1];
    if (height < 6) {
        int32_t padTop = (6 - height) >> 1;
        int32_t padBot = (6 - height) - padTop;
        pOutRect[3] += padBot;
        pOutRect[1] -= padTop;
        height = pOutRect[3] - pOutRect[1];
    }

    int32_t width = pOutRect[2] - pOutRect[0];
    if (width < 6) {
        int32_t padLeft = (6 - width) >> 1;
        int32_t padRight = (6 - width) - padLeft;
        pOutRect[0] -= padLeft;
        pOutRect[2] += padRight;
        width = pOutRect[2] - pOutRect[0];
    }

    *pOutMinSize = (height < width) ? height : width;
    return 1;
}
RE_REPLACE_SIG(0x0044f870, CEditorPlacedObject_ComputeScreenBoundingBox, "src/game/world_editor.cpp", "81ec940000");

// 0x0044fc70: __thiscall(CEditorPlacedObject *this_ptr), RET 0.
CEditorPlacedObject *__attribute__((thiscall)) CEditorPlacedObject_DestroyAndReturnToFreeList(CEditorPlacedObject *this_ptr)
{
    int32_t layerIdx = 0;
    CEditorPlacedObject *pCur = NULL;

    for (; layerIdx < 6; ++layerIdx) {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
            pCur = g_EditorLayers[layerIdx].m_pActiveHead;
            break;
        }
    }

    while (pCur != NULL) {
        do {
            if (pCur->linkedObject == this_ptr) {
                pCur->linkedObject = NULL;
            }
            CModelInstance_FreeCachedModelSpaceVertices(g_FogTableManager_5be600, &this_ptr->mat50);

            if (this_ptr->collision1ac != NULL) {
                typedef void (__attribute__((thiscall)) *DtorFn)(void *, int);
                DtorFn pfnDtor = (DtorFn)(*(void ***)this_ptr->collision1ac)[0];
                pfnDtor(this_ptr->collision1ac, 1);
            }
            this_ptr->collision1ac = NULL;

            if (this_ptr->subObj128 != NULL) {
                typedef void (__attribute__((thiscall)) *DtorFn)(void *, int);
                DtorFn pfnDtor = (DtorFn)(*(void ***)this_ptr->subObj128)[0];
                pfnDtor(this_ptr->subObj128, 1);
            }
            this_ptr->subObj128 = NULL;

            pCur = pCur->next;
        } while (pCur != NULL);

        ++layerIdx;
        pCur = NULL;
        for (; layerIdx < 6; ++layerIdx) {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                pCur = g_EditorLayers[layerIdx].m_pActiveHead;
                break;
            }
        }
    }

    CEditorPlacedObject *pOldNext = this_ptr->next;
    if (this_ptr->prev004 != NULL) {
        *(CEditorPlacedObject **)this_ptr->prev004 = pOldNext;
    }
    if (this_ptr->next != NULL) {
        this_ptr->next->prev004 = this_ptr->prev004;
    }

    CEditorPlacedObject **ppFreeHead = (CEditorPlacedObject **)this_ptr->freeHead00c;
    this_ptr->next = *ppFreeHead;
    *ppFreeHead = this_ptr;
    this_ptr->prev004 = ppFreeHead;
    if (this_ptr->next != NULL) {
        this_ptr->next->prev004 = this_ptr;
    }

    return pOldNext;
}
RE_REPLACE_SIG(0x0044fc70, CEditorPlacedObject_DestroyAndReturnToFreeList, "src/game/world_editor.cpp", "5355565733");

// 0x0044fd70: __thiscall(CEditorPlacedObject *this_ptr), RET 0.
CEditorPlacedObject *__attribute__((thiscall)) CEditorPlacedObject_FindObjectLinkingToThis(CEditorPlacedObject *this_ptr)
{
    int32_t layerIdx = 0;
    CEditorPlacedObject *pCur = NULL;

    for (; layerIdx < 6; ++layerIdx) {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
            pCur = g_EditorLayers[layerIdx].m_pActiveHead;
            break;
        }
    }

    while (pCur != NULL) {
        do {
            if (pCur->linkedObject == this_ptr) {
                return pCur;
            }
            pCur = pCur->next;
        } while (pCur != NULL);

        ++layerIdx;
        pCur = NULL;
        for (; layerIdx < 6; ++layerIdx) {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                pCur = g_EditorLayers[layerIdx].m_pActiveHead;
                break;
            }
        }
    }

    return NULL;
}
RE_REPLACE_SIG(0x0044fd70, CEditorPlacedObject_FindObjectLinkingToThis, "src/game/world_editor.cpp", "56578bf933");

// 0x0044fdf0: __cdecl(void), RET 0.
void __cdecl WorldEditor_EnterEditorMode(void)
{
    k_f_58a074 = g_DefaultWeatherCamY_589a84;
    g_WE_ScreenW_58beb4 = g_ScreenWidth_574a94;
    int32_t screenH = g_ScreenHeight_574a90;

    g_bWorldEditorMode_58a0d4 = 1;
    g_MeshDetailFlag_558e88 = 0;
    g_bHideCursor_58a0b0 = 0;
    g_WE_Flag_589c94 = 0;
    g_WE_Abort_58a014 = 0;
    g_pLastClickedObject_58a078 = 0;
    g_n_589b38 = 0;
    g_n_58a09c = 0;
    g_n_58ad6c = 0;

    g_fFrustumHalfW_5bde40 = 30.0f;    // 0x41f00000
    g_fCamGround_5bde3c = 30.0f;    // 0x41f00000
    g_fFrustumFar_5bde38 = 20000.0f; // 0x469c4000

    g_nScreenHeight_58af54 = screenH;
    g_dwMapView_5b7194 = 1;
    g_MapViewActive_5b7158 = 0;
    g_5b7198 = 0;
    g_5b7214 = 1;
    g_n_58bf10 = 1;
}
RE_REPLACE_SIG(0x0044fdf0, WorldEditor_EnterEditorMode, "src/game/world_editor.cpp", "8b15849a58");

// 0x0044fe90: __cdecl(void), RET 0.
void __cdecl WorldEditor_InitLayersAndPools(void)
{
    const float k_fPi = *((const float *)(uintptr_t)&g_fConstPi_53c070);
    const float k_fAngleSnapMul = *((const float *)(uintptr_t)&g_fConst_53c0a0);
    g_fAngleSnapRadians_58a064 = k_fPi * k_fAngleSnapMul;

    memset(g_p_58af70, 0, 0x19 * sizeof(uint32_t));

    g_bWorldEditorMode_58a0d4 = 0;
    g_nActiveEditorTool_589c98 = 0;
    g_bTransformInPlace_58be18 = 0;
    g_WE_SpaceTool_58b178 = 0;
    g_bSingleObjectInspected_589e38 = 0;
    g_fMapOffsetX_58beb8 = 40.0f;
    g_fMapOffsetZ_58bebc = 40.0f;
    g_bGridSnapEnabled_58a08c = 0;
    g_fGridSnapX_58af68 = 16.0f;
    g_fGridSnapZ_58af6c = 16.0f;
    g_nCameraSpeedMode_589e3c = 1;
    g_nWaypointDisplayMode_58a030 = 0;
    g_nPlacementStepSpeed_58af50 = 0;
    g_bAngleSnapEnabled_58be3c = 0;
    g_bHideEditorLinks_58be34 = 0;
    g_bHideAxisLines_58a0c8 = 0;
    *(uint32_t *)&g_uEditorFrameCounter_589c88 = 0;
    g_WE_SelRecord_58a024 = 0;
    g_WE_PrevTool_58ad68 = 0;
    g_WE_SelTeam_58a0b8 = 0;
    g_WE_SnapGround_58a0b4 = 0;
    g_fPlacementOffsetX_58afd8 = 0.0f;
    g_fPlacementOffsetY_58afdc = 0.0f;
    g_fPlacementOffsetZ_58afe0 = 0.0f;
    g_fPlacementRotY_58a04c = 0.0f;
    g_fPlacementRotX_58a048 = 0.0f;
    g_fPlacementScaleX_58a038 = 1.0f;
    g_fPlacementScaleY_58a03c = 1.0f;
    g_fPlacementScaleZ_58a040 = 1.0f;
    g_fGizmoAxisLength_589ca0 = 100.0f;
    *(uint32_t *)0x0058af70 = 0x64; // DDBLTFX dwSize
    g_n_58a070 = 1;
    g_nPlacementTransformMode_58a06c = 0;
    g_nPlacementScaleSubMode_58bc7c = 0;
    g_bIsRubberBandSelecting_589c60 = 0;
    g_nActiveLayer_58a02c = 0;

    const int32_t *pCapacities = g_p_54a0b0;
    const int32_t *pCfg54a050 = g_p_54a050;
    const int32_t *pCfg54a068 = g_p_54a068;
    const int32_t *pCfg54a080 = g_p_54a080;

    for (int layerIdx = 0; layerIdx < 6; ++layerIdx) {
        CEditorLayer *pLayer = &g_EditorLayers[layerIdx];

        pLayer->m_pActiveHead = NULL;
        *(uint32_t *)((char *)pLayer + 0x04) = 0;
        *(uint32_t *)((char *)pLayer + 0x08) = 0;
        *(uint32_t *)((char *)pLayer + 0x0c) = 0;

        pLayer->freeHead = NULL;
        *(uint32_t *)((char *)pLayer + 0x14) = 0;
        *(uint32_t *)((char *)pLayer + 0x18) = 0;
        *(uint32_t *)((char *)pLayer + 0x1c) = 0;

        int capacity = pCapacities[layerIdx];
        size_t allocSize = (size_t)capacity * sizeof(CEditorPlacedObject) + sizeof(int32_t);
        int32_t *pAlloc = (int32_t *)Mem_Alloc(allocSize);

        CEditorPlacedObject *pObjects = NULL;
        if (pAlloc != NULL) {
            *pAlloc = capacity;
            pObjects = (CEditorPlacedObject *)(pAlloc + 1);

            for (int j = 0; j < capacity; ++j) {
                CEditorPlacedObject *pObj = &pObjects[j];
                pObj->next = NULL;
                pObj->prev004 = NULL;
                pObj->activeHead008 = NULL;
                pObj->freeHead00c = NULL;

                SWeaponImpactParams_Clear(&pObj->mat50);

                pObj->dw0e0 = 0;
                pObj->subObj128 = NULL;
                pObj->dw12c[0] = 0;
                pObj->dw12c[1] = 0;
                pObj->dw12c[2] = 0;
                pObj->i138 = -1;
                pObj->heap13c = NULL;
                pObj->dw140[0] = 0;
                pObj->dw140[1] = 0;
                pObj->heap148 = NULL;
            }
        }

        *(CEditorPlacedObject **)((char *)pLayer - 4) = pObjects;

        if (pObjects != NULL) {
            for (int k = 0; k < capacity; ++k) {
                CEditorPlacedObject *pCur = &pObjects[k];
                pCur->activeHead008 = &pLayer->m_pActiveHead;
                pCur->freeHead00c = &pLayer->freeHead;
                pCur->next = pLayer->freeHead;
                pLayer->freeHead = pCur;
                pCur->prev004 = &pLayer->freeHead;

                pCur->field090 = 0;
                pCur->flag0d4 = 0;
                pCur->flag0d5 = 0;
                pCur->field0d8 = 0;
                pCur->field0dc = 0;
                memset(pCur->clear0e4, 0, 17 * sizeof(uint32_t));
                pCur->dw0e0 = 0;
                pCur->subObj128 = NULL;
                pCur->dw12c[0] = 0;
                pCur->dw12c[1] = 0;
                pCur->dw12c[2] = 0;
                pCur->i138 = -1;
                pCur->heap13c = NULL;
                pCur->dw140[0] = 0;
                pCur->dw140[1] = 0;
                pCur->heap148 = NULL;
                pCur->pendingDelete14c = 1;
                pCur->field090 = 0;
            }
        }

        pLayer->visible = pCfg54a050[layerIdx];
        pLayer->editable = pCfg54a068[layerIdx];
        *(int32_t *)((char *)pLayer + 0x28) = pCfg54a080[layerIdx];
        pLayer->name[0] = '\0';
    }
}
RE_REPLACE_SIG(0x0044fe90, WorldEditor_InitLayersAndPools, "src/game/world_editor.cpp", "83ec0cd905");

// 0x004501b0: __cdecl(void), RET 0.
void __cdecl WorldEditor_ShutdownAndFreePools(void)
{
    int layerIdx = 0;
    while (layerIdx < 6) {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
            break;
        }
        layerIdx++;
    }

    CEditorPlacedObject *pObj = (layerIdx < 6) ? g_EditorLayers[layerIdx].m_pActiveHead : NULL;

    while (pObj != NULL) {
        do {
            pObj = CEditorPlacedObject_DestroyAndReturnToFreeList(pObj);
        } while (pObj != NULL);

        layerIdx++;
        while (layerIdx < 6) {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                pObj = g_EditorLayers[layerIdx].m_pActiveHead;
                break;
            }
            layerIdx++;
        }
    }

    for (int i = 0; i < 6; ++i) {
        CEditorLayer *pLayer = &g_EditorLayers[i];
        CEditorPlacedObject *pObjects = *(CEditorPlacedObject **)((char *)pLayer - 4);
        if (pObjects != NULL) {
            int32_t *pRawAlloc = (int32_t *)pObjects - 1;
            int count = *pRawAlloc;

            for (int j = count - 1; j >= 0; --j) {
                ModelProto_Dtor((CModelProto *)&pObjects[j].mat50);
                pObjects[j].freeHead00c = NULL;
                pObjects[j].activeHead008 = NULL;
                pObjects[j].prev004 = NULL;
                pObjects[j].next = NULL;
            }

            Mem_Free(pRawAlloc);
        }
        *(CEditorPlacedObject **)((char *)pLayer - 4) = NULL;
    }

    void *pGizmo0 = g_ModelmgrA_58bf04;
    if (pGizmo0 != NULL) {
        Modelmgr_Destroy(pGizmo0);
        Mem_Free(pGizmo0);
    }
    g_ModelmgrA_58bf04 = NULL;

    void *pGizmo1 = g_ModelmgrB_58bf08;
    if (pGizmo1 != NULL) {
        Modelmgr_Destroy(pGizmo1);
        Mem_Free(pGizmo1);
    }
    g_ModelmgrB_58bf08 = NULL;

    void *pGizmo2 = g_ModelmgrC_58bf0c;
    if (pGizmo2 != NULL) {
        Modelmgr_Destroy(pGizmo2);
        Mem_Free(pGizmo2);
    }
    g_ModelmgrC_58bf0c = NULL;

    void *pNav0 = g_NavWaypointObjs_58a028;
    Mem_Free(pNav0);
    g_NavWaypointObjs_58a028 = NULL;

    void *pNav1 = g_NavNextHop_58a018;
    Mem_Free(pNav1);
    g_NavNextHop_58a018 = NULL;

    void *pNav2 = g_NavDistMatrix_58a0cc;
    Mem_Free(pNav2);
    g_NavDistMatrix_58a0cc = NULL;
}
RE_REPLACE_SIG(0x004501b0, WorldEditor_ShutdownAndFreePools, "src/game/world_editor.cpp", "53555633ed");

// 0x00450320: __thiscall(CModelProto *this_ptr), RET 0.
void __attribute__((thiscall)) ModelProto_Dtor(CModelProto *this_ptr)
{
    if (this_ptr->m_pRenderInstance != NULL) {
        void **vtable = *(void ***)this_ptr->m_pRenderInstance;
        typedef void (__attribute__((thiscall)) *DtorFn)(void *, int);
        ((DtorFn)vtable[0])(this_ptr->m_pRenderInstance, 1);
    }
    this_ptr->m_pRenderInstance = NULL;

    Mem_Free(this_ptr->m_pMeshBuffer1);
    Mem_Free(this_ptr->m_pMeshBuffer2);
}
RE_REPLACE_SIG(0x00450320, ModelProto_Dtor, "src/game/world_editor.cpp", "568bf18b8e");

// 0x00450360: __cdecl(void), RET 0.
int __cdecl WorldEditor_MainFrameLoop(void)
{
    if (g_n_58bf10 != 0) {
        g_n_589c9c = *(int32_t *)g_FogTableManager_5be600;   // dword at the fog-object base 0x005be600
        CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, 3, -1.0f, -1.0f);
        GroundTileMap_TransformAllTilesForOverview(g_GroundTileMapInstance, ((const void *)(uintptr_t)&g_ViewMat_00558e08), g_ViewProjMatrix);

        g_uAxisColorY_58be12 = g_uColor6_57695d;
        g_auColorPaletteMap_58be10[0] = g_uColor4_576959;    // byte write at the palette-map base
        g_uAxisColorX_58be11 = g_uColor7_57695b;
        g_b_58be15 = g_b_576963;
        g_n_58bf10 = 0;
        g_uAxisColorZ_58be13 = g_uColor5_57695f;
        g_b_58be14 = g_uColor8_576961;
        g_b_58be16 = g_b_576965;
        g_b_58be17 = g_b_576965;
    }

    (*(uint32_t *)&g_uEditorFrameCounter_589c88)++;
    ShowCursor(FALSE);

    CHudManager_InvalidateAll(g_HudState_5b6dfc);
    CHudManager_CheckResolutionOrModeChange(g_HudState_5b6dfc);

    RE_FUNC(void(__cdecl *)(void), 0x00450570)();

    Render_ClearViewportZBuffer();
    Render_ClearViewportZBuffer();

    if (g_bFogStateDirty_5be608 != 0) {
        CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer(g_FogTableManager_5be600, g_pD3DContext_5fd488, g_pD3DDevice_5fd48c, g_pD3DViewport_5b719c);
        g_bFogStateDirty_5be608 = 0;
    }

    RECT rc;
    void *pClearSurf;
    void *pBackSurf = g_BackBufferSurface_5fe234;
    void *pPriSurf = g_pBackBuffer_5fe230;
    if (pBackSurf == pPriSurf) {
        SetRect(&rc, 0, 0, g_ScreenWidth_574a94, g_ScreenHeight_574a90);
        pClearSurf = pPriSurf;
    } else {
        SetRect(&rc, *(int32_t *)g_SoftwareRenderCtx, g_HudCacheY, g_n_5b3a88, g_n_5b3a8c);
        pClearSurf = pBackSurf;
    }

    typedef HRESULT (__stdcall *DDrawBltFn)(void *, RECT *, void *, RECT *, uint32_t, void *);
    void **surfVtbl = *(void ***)pClearSurf;
    ((DDrawBltFn)surfVtbl[5])(pClearSurf, &rc, NULL, NULL, 0x1000400, g_p_58af70);

    void *pDevice = g_pD3DDevice_5fd48c;
    void **d3dVtbl = *(void ***)pDevice;
    typedef HRESULT (__stdcall *BeginSceneFn)(void *);
    HRESULT hr = ((BeginSceneFn)d3dVtbl[19])(pDevice);
    if (hr != 0) {
        return 0;
    }

    if (g_n_58a070 == 1) {
        GroundTileMap_TransformAllTilesForOverview(g_GroundTileMapInstance, ((const void *)(uintptr_t)&g_ViewMat_00558e08), g_ViewProjMatrix);
        GroundTileMap_RenderVisibleTiles(g_GroundTileMapInstance, g_pRenderContext_5fd490, g_pRenderCameraParam_5b7150);
    } else if (g_n_58a070 == 2 && *(void **)&g_GroundInstancePtr_5d49c0 != NULL) {
        CModelInstance_RenderHierarchical(*(void **)&g_GroundInstancePtr_5d49c0, 1, 0);
    }

    WorldEditor_PurgePendingDeleteObjects();
    WorldEditor_Render3DObjectsAndPickHover();
    WorldEditor_Render2DOverlaysAndHUD();

    typedef HRESULT (__stdcall *EndSceneFn)(void *);
    ((EndSceneFn)d3dVtbl[20])(pDevice);

    return 1;
}
RE_REPLACE_SIG(0x00450360, WorldEditor_MainFrameLoop, "src/game/world_editor.cpp", "a110bf5800");

// 0x00450800: __thiscall(CEditorCamera *this_ptr), RET 0.
void __attribute__((thiscall)) CEditorCamera_UpdateInputAndMatrices(CEditorCamera *this_ptr)
{
    if (CInputMapper_WasKeyPressed(0xdc, 1) != 0) {
        int mode = g_nCameraSpeedMode_589e3c + 1;
        if (mode == 3) {
            mode = 0;
        }
        g_nCameraSpeedMode_589e3c = mode;
    }

    float speedMult;
    int curSpeedMode = g_nCameraSpeedMode_589e3c;
    if (curSpeedMode == 0) {
        speedMult = 1.0f;
    } else if (curSpeedMode == 1) {
        speedMult = 10.0f;
    } else if (curSpeedMode == 2) {
        speedMult = 0.1f;
    } else {
        speedMult = 1.0f;
    }

    const float k_fConst_0053c070 = *((const float *)(uintptr_t)&g_fConstPi_53c070); // pi
    const float k_fConst_0053c07c = *k_f_53c07c; // 0.5
    const float halfPi = k_fConst_0053c070 * k_fConst_0053c07c;
    const float k_fConst_0053c0b8 = *k_f_53c0b8; // -10.0f
    const float k_fConst_0053c0b4 = *k_f_53c0b4; // 10.0f

    // Key 0x27 (Right Arrow)
    if (CInputMapper_IsKeyDown(0x27, 1) != 0) {
        if (CInputMapper_IsKeyDown(0x10, 1) != 0) {
            // 004508ad FSTP [ESP]: (yaw-halfPi) is rounded to float before the cos
            // call. world_editor.cpp has NO excess-precision pragma (fast mode), so
            // volatile forces the rounding store+reload (x87.h idiom).
            volatile float vYawHp = this_ptr->m_fYaw - halfPi;
            // M142-fix-3: 00450883/0045088c FMUL mem keep the product 80-bit (FSTP only
            // at 00450899/004508c5) - ld so -ffloat-store cannot round the product chain.
            this_ptr->m_targetX -= (ld)FastMath_Cos(this_ptr->m_fYaw) * speedMult * k_fConst_0053c0b8;
            this_ptr->m_targetZ -= (ld)FastMath_Cos(vYawHp) * speedMult * k_fConst_0053c0b4;
        } else {
            CCameraController_RotateYawLeft(this_ptr);
        }
    }

    // Key 0x25 (Left Arrow)
    if (CInputMapper_IsKeyDown(0x25, 1) != 0) {
        if (CInputMapper_IsKeyDown(0x10, 1) != 0) {
            volatile float vYawHp = this_ptr->m_fYaw - halfPi;   // 00450927 FSTP [ESP]
            // M142-fix-3: raw FMUL chain (004508fd/00450906), one FSTP 00450913/0045093f.
            this_ptr->m_targetX -= (ld)FastMath_Cos(this_ptr->m_fYaw) * speedMult * k_fConst_0053c0b4;
            this_ptr->m_targetZ -= (ld)FastMath_Cos(vYawHp) * speedMult * k_fConst_0053c0b8;
        } else {
            CCameraController_RotateYawRight(this_ptr);
        }
    }

    // Key 0x26 (Up Arrow)
    if (CInputMapper_IsKeyDown(0x26, 1) != 0) {
        volatile float vYawHp = this_ptr->m_fYaw - halfPi;   // 00450972 FSTP [ESP]
        // M142-fix-3: raw FMUL chain (0045097a/00450982 and 00450999/0045099d),
        // one FSTP 0045098e/004509a9.
        this_ptr->m_targetX -= (ld)FastMath_Cos(vYawHp) * speedMult * k_fConst_0053c0b8;
        this_ptr->m_targetZ -= (ld)FastMath_Cos(this_ptr->m_fYaw) * speedMult * k_fConst_0053c0b8;
    }

    // Key 0x28 (Down Arrow)
    if (CInputMapper_IsKeyDown(0x28, 1) != 0) {
        volatile float vYawHp = this_ptr->m_fYaw - halfPi;   // 004509d3 FSTP [ESP]
        // M142-fix-3: raw FMUL chain (004509db/004509e3 and 004509fa/004509fe),
        // one FSTP 004509ef/00450a0a.
        this_ptr->m_targetX -= (ld)FastMath_Cos(vYawHp) * speedMult * k_fConst_0053c0b4;
        this_ptr->m_targetZ -= (ld)FastMath_Cos(this_ptr->m_fYaw) * speedMult * k_fConst_0053c0b4;
    }

    // Key 0x2d (Insert)
    if (CInputMapper_IsKeyDown(0x2d, 1) != 0) {
        k_f_58a074 += speedMult;
    }

    // Key 0x2e (Delete)
    if (CInputMapper_IsKeyDown(0x2e, 1) != 0) {
        k_f_58a074 -= speedMult;
        // 00450a40-5d: FLD; FSUB; FST (rounded); FCOMP [0x0053c084]; TEST AH,0x41;
        // JZ skip -> clamp on (stored <= 0) OR NaN. M144-48: was `<= 0.0f` (NaN skips).
        if (!(k_f_58a074 > 0.0f)) {
            k_f_58a074 = 0.0f;
        }
    }

    // Key 0x0d (Enter)
    if (CInputMapper_WasKeyPressed(0x0d, 1) != 0) {
        k_f_58a074 = g_DefaultWeatherCamY_589a84;
    }

    // Key 0x22 (Page Down)
    if (CInputMapper_IsKeyDown(0x22, 1) != 0) {
        // 00450a93-a5: FLD pitch; FSUB step; FCOM [0x0053c084] BEFORE the FSTP, then
        // TEST AH,0x1; JZ skip -> clamp on (raw < 0) OR NaN (M144-48: was `< 0.0f` on
        // the rounded value). Same raw-ld shape as the 0x24 Home block below.
        ld v = (ld)this_ptr->m_fPitch - (ld)g_fPitchStep_589a48;
        this_ptr->m_fPitch = (float)v;
        if (!(v >= 0.0f)) {
            this_ptr->m_fPitch = 0.0f;
        }
    }

    // Key 0x21 (Page Up)
    if (CInputMapper_IsKeyDown(0x21, 1) != 0) {
        this_ptr->m_fPitch += g_fPitchStep_589a48;
        if (this_ptr->m_fPitch > halfPi) {
            this_ptr->m_fPitch = halfPi;
        }
    }

    // Key 0x23 (End)
    if (CInputMapper_IsKeyDown(0x23, 1) != 0) {
        // M142-fix-3: 00450afe FLD sm; FMUL [589a3c]; FMUL [0x0053c0bc] (-5.0f) all raw;
        // 00450b0e FSUBR dist raw; FCOM [0x0053c0c0] (6500.0f) tests the RAW value, then
        // FSTP rounds the store (00450b17) and the clamp overwrites with dword 6500.0f.
        ld v = (ld)this_ptr->m_fDistance - (ld)speedMult * g_fDistStep_589a3c * -5.0f;
        this_ptr->m_fDistance = (float)v;
        if (v > 6500.0f)
            this_ptr->m_fDistance = 6500.0f;
    }

    // Key 0x24 (Home)
    if (CInputMapper_IsKeyDown(0x24, 1) != 0) {
        // M142-fix-3: same shape, [0x0053c0c4] (+5.0f), FCOM [0x0053c084] raw,
        // clamp (TEST AH,0x1 -> raw < 0 or NaN) stores integer 0 at 00450b57.
        ld v = (ld)this_ptr->m_fDistance - (ld)speedMult * g_fDistStep_589a3c * 5.0f;
        this_ptr->m_fDistance = (float)v;
        if (!(v >= 0.0f))
            this_ptr->m_fDistance = 0.0f;
    }

    // Key 0xbc (Comma '<')
    if (CInputMapper_IsKeyDown(0xbc, 1) != 0) {
        g_fGizmoAxisLength_589ca0 -= speedMult;
        // 00450b6a-87: FLD; FSUB sm; FST (rounded); FCOMP [0x0053c084]; TEST AH,0x1;
        // JZ skip -> clamp on (stored < 0) OR NaN. M144-48: was `< 0.0f` (NaN skips).
        if (!(g_fGizmoAxisLength_589ca0 >= 0.0f)) {
            g_fGizmoAxisLength_589ca0 = 0.0f;
        }
    }

    // Key 0xbe (Period '>')
    if (CInputMapper_IsKeyDown(0xbe, 1) != 0) {
        g_fGizmoAxisLength_589ca0 += speedMult;
    }

    // Mouse wheel delta
    // M142-fix-3: every arm is FLD/FMUL raw -> FSUBR raw -> FCOM RAW -> FSTP round-store
    // -> conditional integer/imm overwrite (00450bca..00450c11, 00450c35..00450c89);
    // the FST-without-pop at 00450c6c keeps the raw sum for its FCOMP. Compute in ld,
    // store rounded, compare the raw v (clamp tests: AH,0x41 JNZ -> v > const ordered;
    // AH,0x1 JZ -> v < 0 or NaN).
    while (g_nWorldState_5749d0 > 0) {
        g_nWorldState_5749d0--;
        if (CInputMapper_IsKeyDown(0x04, 1) != 0) {
            ld v = (ld)this_ptr->m_fDistance - (ld)speedMult * g_fDistStep_589a3c * -20.0f;
            this_ptr->m_fDistance = (float)v;
            if (v > 6500.0f)
                this_ptr->m_fDistance = 6500.0f;
        } else {
            ld v = (ld)this_ptr->m_fPitch - (ld)g_fPitchStep_589a48 * 4.0f;
            this_ptr->m_fPitch = (float)v;
            if (!(v >= 0.0f))
                this_ptr->m_fPitch = 0.0f;
        }
    }

    while (g_nWorldState_5749d0 < 0) {
        g_nWorldState_5749d0++;
        if (CInputMapper_IsKeyDown(0x04, 1) != 0) {
            ld v = (ld)this_ptr->m_fDistance - (ld)speedMult * g_fDistStep_589a3c * 20.0f;
            this_ptr->m_fDistance = (float)v;
            if (!(v >= 0.0f))
                this_ptr->m_fDistance = 0.0f;
        } else {
            ld v = (ld)this_ptr->m_fPitch - (ld)g_fPitchStep_589a48 * -4.0f;
            this_ptr->m_fPitch = (float)v;
            if (v > (ld)halfPi)
                this_ptr->m_fPitch = halfPi;   // 00450c86 FSTP stores the raw halfPi
        }
    }

    this_ptr->m_lastPitch = this_ptr->m_fPitch;
    this_ptr->m_lastDistance = this_ptr->m_fDistance;
    this_ptr->m_targetPos[0] = this_ptr->m_targetX;
    this_ptr->m_targetPos[1] = k_f_58a074;
    this_ptr->m_targetPos[2] = this_ptr->m_targetZ;

    g_fCameraTargetX_58a090 = this_ptr->m_targetPos[0];
    g_fCameraTargetY_58a094 = this_ptr->m_targetPos[1];
    g_fCameraTargetZ_58a098 = this_ptr->m_targetPos[2];

    this_ptr->m_eyeAngles[0] = this_ptr->m_lastPitch;
    this_ptr->m_eyeAngles[1] = this_ptr->m_fYaw;
    this_ptr->m_eyeAngles[2] = 0.0f;

    // x87 (asm order, x87expr-style trace): the chain rounds to float exactly at the
    // FSTP sites below; world_editor.cpp carries NO excess-precision pragma, so each
    // rounded value sits in a `volatile float` (store+reload forces the rounding -
    // x87.h idiom) and values the asm keeps on the FPU stack are `ld`.
    // 00450d13 FSTP [ESP] rounds the cos argument (lastPitch - halfPi).
    volatile float vArg0 = this_ptr->m_lastPitch - halfPi;
    // 00450d1b/00450d28 FMUL the camGround/k constants, 00450d2e FCHS,
    // 00450d30 FSTP [ESP+0x14] rounds num to float; 00450d3f FDIVR [ESP+0x10] then
    // divides that rounded float by the UNROUNDED 80-bit denominator.
    // M142-fix-3: BOTH FMULs are raw (00450d1b/00450d28) with one FSTP at 00450d30:
    // build the product in ld so -ffloat-store does not round the first product.
    volatile float vNum = (float)(-((ld)FastMath_Cos(vArg0) * g_fCamGround_5bde3c * k_f_5bde5c));
    ld denom = (ld)FastMath_Cos(this_ptr->m_lastPitch) * (ld)g_fFrustumHalfW_5bde40;
    // 00450d43 FADD [0x005bde6c] g_camAngleYaw, 00450d49 FST [0x005b8724],
    // 00450d4f FCOMP 3.0 on the 80-bit register, 00450d5c clamps to dword 3.0.
    ld fVal = (ld)vNum / denom + (ld)g_camAngleYaw;
    if (fVal > 3.0f) {
        fVal = 3.0f;
    }
    g_fHorizonOffset_5b8724 = (float)fVal;

    // 00450d83 FSTP [ESP] rounds the cos argument (eyeAngles[0] - halfPi);
    // 00450d92 FSTP [ESI+0x74] rounds dY.
    volatile float vArg1 = this_ptr->m_eyeAngles[0] - halfPi;
    volatile float vDy = FastMath_Cos(vArg1) * this_ptr->m_lastDistance;
    // 00450da6 FSTP [ESI+0x78] rounds dXZ; both later FMULs at 00450dc0/00450dea
    // read the rounded dword, not the 80-bit product.
    volatile float vDxz = FastMath_Cos(this_ptr->m_eyeAngles[0]) * this_ptr->m_lastDistance;
    // 00450db8 FSTP [ESP] rounds the second cos argument.
    volatile float vArg2 = this_ptr->m_eyeAngles[1] - halfPi;
    // 00450dcf FCHS + FSTP [ESI+0x70] rounds -cos(yaw-halfPi)*dXZ to float;
    // 00450ddc FADD [EDI] adds that rounded dword to targetPos[0].
    volatile float vNegP = -(FastMath_Cos(vArg2) * vDxz);
    this_ptr->m_eyePos[0] = this_ptr->m_targetPos[0] + vNegP;
    this_ptr->m_eyePos[1] = this_ptr->m_targetPos[1] + vDy;
    // 00450df1 FSUBR [ESI+0x6c], FSTP [ESI+0x78]. M142-fix-3: the FMUL at 00450dea is
    // raw 80-bit and the FSUBR stays raw until this single FSTP - ld chain.
    this_ptr->m_eyePos[2] = (ld)this_ptr->m_targetPos[2]
                          - (ld)FastMath_Cos(this_ptr->m_eyeAngles[1]) * vDxz;

    Render_SetViewMatrixFromCameraPosAndAngles(this_ptr->m_eyePos, this_ptr->m_eyeAngles);

    const float *pMatView = ((const float *)(uintptr_t)&g_ViewMat_00558e08);
    g_fInvViewMat00_5e15e0 = pMatView[0];
    g_fInvViewMat01_5e15e4 = pMatView[4];
    g_fInvViewMat02_5e15e8 = pMatView[8];
    g_fInvViewMat10_5e15ec = pMatView[1];
    g_fInvViewMat11_5e15f0 = pMatView[5];
    g_fInvViewMat12_5e15f4 = pMatView[9];
    g_fInvViewMat20_5e15f8 = pMatView[2];
    g_fInvViewMat21_5e15fc = pMatView[6];
    g_fInvViewMat22_5e1600 = pMatView[10];
    const float k_fConst_0053c0dc = *k_f_53c0dc; // 160.0f
    // M142-fix-3: FMUL [0x0053c0dc] (160.0f) raw, FSUBR raw, one FSTP each
    // (00450e92-00450ea2, 00450eb3-00450ec1, 00450ed1-00450ed4).
    g_fListenerPosX_5e1604 = (ld)this_ptr->m_eyePos[0] - (ld)pMatView[2] * k_fConst_0053c0dc;
    g_fListenerPosY_5e1608 = (ld)this_ptr->m_eyePos[1] - (ld)pMatView[6] * k_fConst_0053c0dc;
    g_fListenerPosZ_5e160c = (ld)this_ptr->m_eyePos[2] - (ld)pMatView[10] * k_fConst_0053c0dc;

    Render_SetProjectionMatrixFromFrustum(
        ((const void *)(uintptr_t)&g_camAnglePitch),
        ((const void *)(uintptr_t)&g_LensScaleH_5bde58),
        g_fFrustumHalfW_5bde40,
        g_fCamGround_5bde3c,
        g_fFrustumFar_5bde38);

    g_fClipFar_5e15d0 = g_fFrustumFar_5bde38;
    g_fClipHalfH_5e15c8 = 1.0f;
    g_fClipHalfW_5e15cc = 1.0f;

    double halfDbl = *g_p_53c0e0;
    float sqrtVal = (float)(halfDbl > 0.0 ? sqrt(halfDbl) : 0.0);
    const float k_fConst_0053c0a4 = *((const float *)(uintptr_t)&g_fConstOne_53c0a4);
    float projScale = k_fConst_0053c0a4 / sqrtVal;
    g_fClipNormH_5e15d4 = projScale;
    g_fClipNormW_5e15d8 = projScale;
    g_fClipNegNormH_5e15dc = -projScale;

    Mat4_Multiply(g_ViewProjMatrix, ((const void *)(uintptr_t)&g_ViewMat_00558e08), g_pD3DMatrixData_558dc8);
}
RE_REPLACE_SIG(0x00450800, CEditorCamera_UpdateInputAndMatrices, "src/game/world_editor.cpp", "515355568b");

// 0x00450f50: __thiscall(CEditorCamera *this_ptr), RET 0.
void __attribute__((thiscall)) CEditorCamera_ResetToDefaultPose(CEditorCamera *this_ptr)
{
    this_ptr->m_fDistance = 6350.0f;
    this_ptr->m_lastDistance = 6350.0f;
    this_ptr->m_targetX = 0.0f;
    this_ptr->m_targetZ = 0.0f;
    this_ptr->m_fYaw = 0.0f;
    const float k_fConst_0053c070 = *((const float *)(uintptr_t)&g_fConstPi_53c070); // pi
    const float k_fConst_0053c07c = *k_f_53c07c; // 0.5
    float halfPi = k_fConst_0053c070 * k_fConst_0053c07c;
    this_ptr->m_fPitch = halfPi;
    this_ptr->m_lastPitch = halfPi;
}
RE_REPLACE_SIG(0x00450f50, CEditorCamera_ResetToDefaultPose, "src/game/world_editor.cpp", "b80070c645");


// ===========================================================================
// M103b (2026-11-08, Claude): 0x00450f90 WorldEditor_UpdateInputAndTools (Ghidra placeholder name),
// the World Editor's per-frame input handler. Its only caller is 0x004507f2. __cdecl void,
// frame SUB ESP,8 + EBX/EBP/ESI/EDI, two RETs (0x00453fea non-Ctrl tail, 0x0045443d Ctrl
// tail); 13471 B. The whole asm (0x00450f90..0x0045444e, 3674 lines) was read THIS session.
// Ghidra's C is not trustworthy here: it drops every key argument of the input calls
// (CL = key, EDX = 1) and merges cross-case jumps.
// Structure:
//   1. key 0x20 held = temporary tool 1 (select), the previous tool is restored on release
//      (0x00450f9e..0x0045110a);
//   2. per-tool body, switch on g_nActiveEditorTool_589c98, jump table 0x00454454 (12 cases);
//   3. hotkeys (0x00452e2e..): Ctrl (0x11) held -> the Ctrl set 0x00453feb..0x00454436,
//      otherwise the plain set 0x00452e46..0x00453fea.
// Patterns the asm repeats inline, folded into helpers here (each fold re-checked):
//   - layer scan for the first object (`for layer 0..5: DoesLayerMatchFilter(layer,
//     filter) -> layers[layer].head`, e.g. 0x0045121c..0x00451242 + 0x0045443e) ==
//     EditorFirstFrom == the body of 0x004578f0 (which sets *layer = 0 itself, 0x004578f6);
//     where the asm CALLs 0x004578f0, so does the C;
//   - "open text modal" (strcpy to 0x0058be40, title/x/y/width/height/maxLen/caret/active/
//     command, the five editor flags, then AND 0xfffd over filter 2) is field-for-field
//     CEditorTextInputModal_Open (width = chars*8+4: 0x104/0xa4/0xf4 = 0x20/0x14/0x1e
//     chars; maxLen 0x1f/0x13/0x1d). The two Ctrl-key copies clear the flag through
//     CALL 0x00457670(0xfffd, 2) instead of the loop: same object set;
//   - the 8 tool hotkeys 0x70..0x77 (tools 0,1,2,3,5,7,8,10) share one body; their byte
//     tables 0x00454498.. are identical (verified from the exe: 0,4,1,1,2,2,2,3,3,3,3,3;
//     jump-table slots 0 and 4 are both the "no drag cancel" target);
//   - the rotate tools 4/5/6 and the scale tools 7..11 are one code shape each, differing
//     only in cursor id, reset field(s), drag axis/axes and the cnt==0 exit label (all
//     three exits 0x00452908/0x00452b6b/0x00452e16 store DragX0 = cursor X and break).
// x87: every slot the original FSTPs to a dword is a float store here; deltas are formed
// from FILD/FISUB ints and float constants read from .rdata (verified values: c0c4=5.0,
// c0b0=0.1, c070=pi, c0e8=1/45, c0ec=1/360, c0f0=1/90, c0f4=-1.0, c0f8=-0.1, c0fc=-0.001,
// c100=-0.01, c084=0.0, c0a4=1.0, c104=180.0).
// NOT self-testable (input mapper + editor layer state); asm-checked only, not run in game.
#define WE_K(va)              ((long double)RE_GLOBAL(const float, va))
#define WE_I32(va)            RE_GLOBAL(int32_t, va)
#define WE_U32(va)            RE_GLOBAL(uint32_t, va)

#define WE_KeyPressed(k)  (CInputMapper_WasKeyPressed((uint8_t)(k), 1) != 0)
#ifndef CInputMapper_WasKeyReleased
#define CInputMapper_WasKeyReleased RE_FUNC(uint32_t (__attribute__((fastcall)) *)(uint8_t, int), 0x004e4830)
#endif
#define WE_KeyDown(k)     ((uint8_t)CInputMapper_IsKeyDown((uint8_t)(k), 1) != 0)
#define WE_KeyReleased(k) ((uint8_t)CInputMapper_WasKeyReleased((uint8_t)(k), 1) != 0)
#define WorldEditor_GetFirstObjectInLayers   RE_FUNC(CEditorPlacedObject *(__attribute__((fastcall)) *)(int32_t, int32_t *), 0x004578f0)
#define WE_AndFlagsAll    RE_FUNC(void(__attribute__((fastcall)) *)(uint32_t, int32_t), 0x00457670)
#define WE_Fn4576e0       RE_FUNC(void(__attribute__((fastcall)) *)(int32_t), 0x004576e0)
#define WE_Fn455450       RE_FUNC(void(__cdecl *)(void), 0x00455450)
#define WE_Fn455ce0       RE_FUNC(void(__cdecl *)(void), 0x00455ce0)
#define WE_Fn456b60       RE_FUNC(void(__cdecl *)(void), 0x00456b60)
#define WE_Fn456c60       RE_FUNC(void(__cdecl *)(void), 0x00456c60)
#define WE_Fn456930       RE_FUNC(void(__cdecl *)(void), 0x00456930)
#define WE_RebuildSectorMaps  RE_FUNC(void(__cdecl *)(void), 0x004a1170)
#define WE_WindGridRebuild    RE_FUNC(void(__cdecl *)(void), 0x0045c4e0)
void __attribute__((thiscall)) EditorObject_LinkSelectedSameTypeObjects(CEditorPlacedObject *self);
void __attribute__((fastcall)) EditorObject_CopyPropertyToSelectedObjects(CEditorPlacedObject *src, uint32_t mode);

static inline uint32_t &WE_Bits(float *f) { return *(uint32_t *)f; }

// Euler/collision refresh after a reset: ECX=pos(+0x14) EDX=rot(+0x20), pushes
// mat(+0x50) then scale(+0x2c) (e.g. 0x004519b2..0x004519c7), then 0x0044f5a0(obj).
static void WE_RebuildObj(CEditorPlacedObject *o)
{
    Euler_NonUniformScaleZXY(&o->posWorldX14, &o->rot20, o->scale2c, (float *)o->mat50);
    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(o);
}

// Pick up an object as the edit selection (0x00451343..0x004513cc, same at 0x00451488 and
// 0x00451620): all dword copies.
static void WE_PickUp(CEditorPlacedObject *o)
{
    g_WE_SelRecord_58a024 = o->record154;
    g_WE_SelTeam_58a0b8 = o->team44;
    g_nActiveLayer_58a02c = o->value150;
    g_bSingleObjectInspected_589e38 = 1;
    WE_Bits(&g_fInspectedObjectPosX_58a080) = WE_Bits(&o->posWorldX14);
    WE_Bits(&g_fInspectedObjectPosY_58a084) = WE_Bits(&o->posWorldY18);
    WE_Bits(&g_fInspectedObjectPosZ_58a088) = WE_Bits(&o->posWorldZ1c);
    WE_Bits(&g_fPlacementRotX_58a048) = WE_Bits(&o->rot20);
    WE_Bits(&g_fPlacementRotY_58a04c) = WE_Bits(&o->yaw24);
    WE_Bits(&g_fPlacementRotZ_58a050) = WE_Bits(&o->rot28);
    WE_Bits(&g_fPlacementScaleX_58a038) = WE_Bits(&o->scale2c[0]);
    WE_Bits(&g_fPlacementScaleY_58a03c) = WE_Bits(&o->scale2c[1]);
    WE_Bits(&g_fPlacementScaleZ_58a040) = WE_Bits(&o->scale2c[2]);
    g_pszInspectedObjectName_58a044 = o->szName17c;
}

// Ctrl+click: select every filter-1 object with the picked record (0x004513e1..0x0045144d):
// flags &= 0xfffe (DWORD), then |= 1 when record154 matches.
static void WE_SelectSameRecord(void)
{
    int32_t layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;
         o = WorldEditor_GetNextObjectInLayers(1, &layer, o)) {
        uint32_t f = o->flags48 & 0xfffeu;
        o->flags48 = f;
        if (o->record154 == g_WE_SelRecord_58a024)
            o->flags48 = f | 1u;
    }
}

// Centroid of the selected (filter 1) objects (0x00451c27..0x00451d40 and its 6 copies).
// The count is a FLOAT local stepped by `cnt - (-1.0f)` (FSUB [0x0053c0f4]); every sum is
// FSTPed to its float slot each step; cnt == 0 (FCOMP 0.0, C3) skips the divide; the
// divide is 1.0/cnt at 80-bit, applied by FMUL ST3 and FSTP. Every copy then stores
// DragX0 = cursor X (directly or via 0x00452908/0x00452b6b/0x00452e16).
static void WE_PickCentroid(void)
{
    volatile float cnt = 0.0f;
    float *c = g_WE_Centroid_58a058;
    WE_Bits(&c[0]) = 0; WE_Bits(&c[1]) = 0; WE_Bits(&c[2]) = 0;
    int32_t layer = 0;
    for (CEditorPlacedObject *o = EditorFirstFrom(&layer, 1); o;
         o = WorldEditor_GetNextObjectInLayers(1, &layer, o)) {
        if (o->flags48 & 1) {
            c[0] = (float)((long double)o->posWorldX14 + (long double)c[0]);
            cnt = (float)((long double)cnt - WE_K(0x0053c0f4));
            c[1] = (float)((long double)o->posWorldY18 + (long double)c[1]);
            c[2] = (float)((long double)o->posWorldZ1c + (long double)c[2]);
        }
    }
    if ((long double)cnt > WE_K(0x0053c084) || (long double)cnt < WE_K(0x0053c084)) {
        long double inv = WE_K(0x0053c0a4) / (long double)cnt;
        c[0] = (float)((long double)c[0] * inv);
        c[1] = (float)((long double)c[1] * inv);
        c[2] = (float)((long double)c[2] * inv);
    }
    g_WE_DragX0_58a0c0 = g_CursorX_5b7874;
}

// Drag factor shared by the rotate tools (0x00451ba7..0x00451c03): (x - x0) * pi, then
// * 1/45 with Shift, * 1/360 with Ctrl, else * 1/90 (all 80-bit, one FSTP by the caller).
static long double WE_RotateDrag(void)
{
    long double d = (long double)g_CursorX_5b7874 - (long double)g_WE_DragX0_58a0c0;
    if (WE_KeyDown(0x10))
        return d * WE_K(0x0053c070) * WE_K(0x0053c0e8);
    bool ctrl = WE_KeyDown(0x11);
    d = d * WE_K(0x0053c070);
    return d * (ctrl ? WE_K(0x0053c0ec) : WE_K(0x0053c0f0));
}

// Drag factor of the scale tools (0x004522b1..0x004522ff): 1.0 - (x - x0) * k with
// k = -0.1 (Shift), -0.001 (Ctrl), else -0.01 (FSUBR [0x0053c0a4]).
static long double WE_ScaleDrag(void)
{
    long double d = (long double)g_CursorX_5b7874 - (long double)g_WE_DragX0_58a0c0;
    long double k;
    if (WE_KeyDown(0x10))
        k = WE_K(0x0053c0f8);
    else
        k = WE_KeyDown(0x11) ? WE_K(0x0053c0fc) : WE_K(0x0053c100);
    return WE_K(0x0053c0a4) - d * k;
}

// Commit / cancel / preview of a drag (0x00451a4d.., 0x004520b1.., 0x00452c89..): LMB
// (key 1) commits, key 2 resets the delta to the identity and commits, otherwise the
// delta is applied as a preview (EDX = 0).
typedef void(__attribute__((fastcall)) *WE_ApplyFn)(const float *, int32_t);
static void WE_FinishDrag(WE_ApplyFn apply, uint32_t identityBits)
{
    float *dd = g_vTransformDragDelta_58a0a0;
    if (!WE_KeyPressed(1)) {
        if (!WE_KeyPressed(2)) {
            apply(dd, 0);
            return;
        }
        WE_Bits(&dd[0]) = identityBits; WE_Bits(&dd[1]) = identityBits; WE_Bits(&dd[2]) = identityBits;
    }
    apply(dd, 1);
    g_bTransformDragActive_58ad58 = 0;
}

// The tool hotkeys 0x70..0x77 (e.g. 0x00452f44..0x0045304d): cancel a running drag with an
// identity commit through the old tool's apply function, then switch.
static void WE_SwitchTool(uint32_t newTool)
{
    float *dd = g_vTransformDragDelta_58a0a0;
    if (g_bTransformDragActive_58ad58 != 0) {
        switch (g_nActiveEditorTool_589c98) {                              // byte table 0x00454498
        case 2: case 3:
            WE_Bits(&dd[0]) = 0; WE_Bits(&dd[1]) = 0; WE_Bits(&dd[2]) = 0;
            WorldEditor_ApplyTranslationToSelected(dd, 1);
            break;
        case 4: case 5: case 6:
            WE_Bits(&dd[0]) = 0; WE_Bits(&dd[1]) = 0; WE_Bits(&dd[2]) = 0;
            WorldEditor_ApplyRotationToSelected(dd, 1);
            break;
        case 7: case 8: case 9: case 10: case 11:
            WE_Bits(&dd[0]) = 0x3f800000u; WE_Bits(&dd[1]) = 0x3f800000u; WE_Bits(&dd[2]) = 0x3f800000u;
            WorldEditor_ApplyScaleToSelected(dd, 1);
            break;
        default:
            break;
        }
        g_bTransformDragActive_58ad58 = 0;
    }
    g_nActiveEditorTool_589c98 = newTool;
    g_bIsRubberBandSelecting_589c60 = 0;
    WE_AndFlagsAll(0xfffdu, 2);
    g_bSingleObjectInspected_589e38 = 0;
    g_pLastClickedObject_58a078 = 0;
    if (g_nActiveEditorTool_589c98 == 0)
        WE_AndFlagsAll(0xfffeu, 2);
}

// Clears selection bit 1 (and bit 0 when the tool is 0) after a tool change by hand
// (0x00450ff1..0x00451055 and 0x004510a4..0x00451108; the asm walks with 0x004578f0).
static void WE_ResetSelectionAfterToolChange(void)
{
    int32_t layer = 0;
    for (CEditorPlacedObject *o = WorldEditor_GetFirstObjectInLayers(2, &layer); o;
         o = WorldEditor_GetNextObjectInLayers(2, &layer, o))
        o->flags48 &= 0xfffdu;
    g_bSingleObjectInspected_589e38 = 0;
    g_pLastClickedObject_58a078 = 0;
    if (g_nActiveEditorTool_589c98 == 0)
        for (CEditorPlacedObject *o = WorldEditor_GetFirstObjectInLayers(2, &layer); o;
             o = WorldEditor_GetNextObjectInLayers(2, &layer, o))
            o->flags48 &= 0xfffeu;
}

static inline int32_t WE_ModalX(int32_t off) { return g_WE_ScreenW_58beb4 / 2 - off; }
static inline int32_t WE_ModalY(void) { return g_nScreenHeight_58af54 / 2 - 0x10; }

void __cdecl WorldEditor_UpdateInputAndTools(void)
{
    CEditorPlacedObject *o;
    float *dd = g_vTransformDragDelta_58a0a0;

    // ---- 1. space = temporary select tool ----
    if (g_WE_SpaceTool_58b178 != 0) {                                  // 00450f9e
        if (!WE_KeyDown(0x20)) {                                       // 00450fb0
            int32_t prev = g_WE_PrevTool_58ad68;
            if (prev != (int32_t)g_nActiveEditorTool_589c98) {                       // 00450fcf
                WE_Fn456b60();                                         // 00450fd7
                g_nActiveEditorTool_589c98 = (uint32_t)prev;
                g_bIsRubberBandSelecting_589c60 = 0;
                WE_ResetSelectionAfterToolChange();
            }
            g_WE_SpaceTool_58b178 = 0;                                 // 00451057
        }
    } else if (WE_KeyDown(0x20) && g_nActiveEditorTool_589c98 != 1) {                // 00451062..7f
        g_WE_PrevTool_58ad68 = (int32_t)g_nActiveEditorTool_589c98;
        WE_Fn456b60();                                                 // 0045108a
        g_nActiveEditorTool_589c98 = 1;
        g_bIsRubberBandSelecting_589c60 = 0;
        WE_ResetSelectionAfterToolChange();
        g_WE_SpaceTool_58b178 = 1;                                     // 0045110a
    }

    // ---- 2. per-tool body ----
    g_WE_Abort_58a014 = 0;                                             // 00451115
    if (g_bIsRubberBandSelecting_589c60 == 0 && g_WE_Flag_589c94 == 0) {
        WE_Fn456c60();                                                 // 00451127
        WE_Fn456930();                                                 // 0045112c
    }
    // M143k #33 (ledger F2): 0x0045113d `MOV EAX,[0x00589c98]`, 0x00451142 `CMP EAX,0xb`,
    // 0x00451145 `JA 0x00452e2e` - an UNSIGNED bounds test (JA, not JG), and 0x00452e2e is
    // `caseD_c` (the hotkeys block: `MOV ESI,0x1` / `CALL 0x004e48e0`), so a tool index
    // > 11 OR negative goes straight to the hotkeys code, skipping the shared break tail at
    // 0x00452e22 (`g_bTransformDragActive_58ad58 = 1`, seen at world_editor.cpp:2766).
    // g_nActiveEditorTool_589c98 is int32_t (globals.h:2417), so cast for the unsigned rule.
    if (g_WE_Abort_58a014 != 0 || (uint32_t)g_nActiveEditorTool_589c98 > 11u)         // 00451131..45
        goto hotkeys;

    switch (g_nActiveEditorTool_589c98) {
    case 0: {                                                          // 00451152 place
        WE_Fn455450();
        Cursor_SetActiveCursor(8);
        if (g_WE_Flag_589cdc == 0)
            goto hotkeys;
        WE_Bits(&g_fInspectedObjectPosZ_58a088) = WE_Bits(&g_WE_CursorWorld_58be20[2]); // 0045116d..91
        WE_Bits(&g_fInspectedObjectPosY_58a084) = WE_Bits(&g_WE_CursorWorld_58be20[1]);
        WE_Bits(&g_fInspectedObjectPosX_58a080) = WE_Bits(&g_WE_CursorWorld_58be20[0]);
        if (!WE_KeyPressed(1))
            goto hotkeys;
        int32_t a = g_nActiveLayer_58a02c;                               // 004511a3
        CEditorLayer *ly = &g_EditorLayers[a];
        if (ly->editable == 0 || ly->visible == 0)                     // 004511af..c1
            goto hotkeys;
        CEditorPlacedObject *fresh = ly->freeHead;                     // 004511c7
        if (!fresh)
            goto hotkeys;
        g_WE_Template_589e40->value150 = a;                            // 004511d5 [0x589f90]
        g_WE_Template_589e40->flags48 = 0;                             // 004511e2 [0x589e88]
        CEditorPlacedObject_InitFromTemplate(fresh, g_WE_Template_589e40); // 004511e8 RET 4
        CEditorPlacedObject_RebuildWorldCollisionAndTerrain(fresh);    // 004511ef
        if (fresh->value150 == 1)                                      // 004511f4
            WorldNav_BuildAllPairsShortestPaths();
        goto hotkeys;
    }

    case 1: {                                                          // 0045120b select
        WE_Fn455ce0();
        int32_t layer = 0;
        if (g_bIsRubberBandSelecting_589c60 != 0) {                                 // 00451210 rubber band
            for (o = EditorFirstFrom(&layer, 2); o; o = WorldEditor_GetNextObjectInLayers(2, &layer, o))
                o->flags48 &= 0xfffdu;
            Cursor_SetActiveCursor(1);
            if (WE_KeyReleased(1)) {                                   // 0045126b
                WE_Fn4576e0(1);
                g_bIsRubberBandSelecting_589c60 = 0;
            } else {
                WE_Fn4576e0(0);
            }
            if (WE_KeyPressed(2))                                      // 00451294
                g_bIsRubberBandSelecting_589c60 = 0;
            goto hotkeys;
        }
        if (g_WE_HoverObj_58bc78 != 0) {                               // 004512b3
            if (WE_KeyDown(0x10)) {                                    // Shift
                if (g_WE_HoverObj_58bc78->flags48 & 3) {               // 004512dc (byte)
                    Cursor_SetActiveCursor(1);
                    if (!WE_KeyPressed(1))
                        goto c1_drag;
                    g_WE_HoverObj_58bc78->flags48 &= 0xfffeu;          // 004512fb deselect
                    goto c1_nosel;
                }
                Cursor_SetActiveCursor(1);                             // 00451308
                if (!WE_KeyPressed(1))
                    goto c1_drag;
                o = g_WE_HoverObj_58bc78;
                if (g_EditorLayers[o->value150].editable == 0)
                    goto c1_drag;
                o->flags48 |= 1u;                                      // 0045133b add
            } else {
                Cursor_SetActiveCursor(1);                             // 00451452
                if (g_WE_HoverObj_58bc78->flags48 & 3) {
                    if (!WE_KeyPressed(1))                             // 0045146e
                        goto c1_drag;
                    g_WE_HoverObj_58bc78->flags48 |= 1u;               // 0045147b
                } else {
                    if (!WE_KeyPressed(1))                             // 00451597
                        goto c1_drag;
                    for (o = EditorFirstFrom(&layer, 2); o; o = WorldEditor_GetNextObjectInLayers(2, &layer, o))
                        o->flags48 &= 0xfffeu;                         // 004515a4..f9
                    o = g_WE_HoverObj_58bc78;                          // 004515fb
                    if (g_EditorLayers[o->value150].editable == 0)
                        goto c1_drag;
                    o->flags48 |= 1u;                                  // 00451618
                }
            }
            WE_PickUp(g_WE_HoverObj_58bc78);
            if (WE_KeyDown(0x11))                                      // Ctrl: same record
                WE_SelectSameRecord();
            goto c1_drag;
        }
        if (WE_KeyDown(0x10)) {                                        // 0045172f
            Cursor_SetActiveCursor(1);
            (void)WE_KeyPressed(1);                                    // 00451743 result unused
            goto c1_drag;
        }
        Cursor_SetActiveCursor(1);                                     // 0045174a
        if (!WE_KeyPressed(1))
            goto c1_drag;
        for (o = EditorFirstFrom(&layer, 2); o; o = WorldEditor_GetNextObjectInLayers(2, &layer, o))
            o->flags48 &= 0xfffeu;                                     // 0045175c..b1
    c1_nosel:
        g_bSingleObjectInspected_589e38 = 0;                                      // 004517b3
    c1_drag:
        if (WE_KeyPressed(1)) {                                        // 004517b9
            g_WE_DragX0_58a0c0 = g_CursorX_5b7874;
            g_WE_DragY0_58a0c4 = g_CursorY_5b7878;
            *(int32_t *)&g_pLastClickedObject_58a078 = 1;   // flag store 1 (dword view; slot typed as object ptr in globals.h)
        }
        if (!WE_KeyDown(1) || g_pLastClickedObject_58a078 == 0)                 // 004517e2..f9
            goto hotkeys;
        if (abs(g_CursorX_5b7874 - g_WE_DragX0_58a0c0) > 8)            // 004517ff
            g_bIsRubberBandSelecting_589c60 = 1;
        if (abs(g_CursorY_5b7878 - g_WE_DragY0_58a0c4) > 8)            // 0045181f
            g_bIsRubberBandSelecting_589c60 = 1;
        goto hotkeys;
    }

    case 2:                                                            // 00451848 move XZ
        Cursor_SetActiveCursor(9);
        if (g_bTransformDragActive_58ad58 != 0) {
            if (g_WE_Abort_58a014 == 0) {                              // 0045185e
                WE_Bits(&dd[1]) = 0;
                dd[0] = (float)((long double)g_WE_CursorWorld_58be20[0] - (long double)g_WE_MoveAnchorX_58af58);
                dd[2] = (float)((long double)g_WE_CursorWorld_58be20[2] - (long double)g_WE_MoveAnchorZ_58af60);
            } else {
                WE_Bits(&dd[0]) = 0; WE_Bits(&dd[1]) = 0; WE_Bits(&dd[2]) = 0;
            }
            if (WE_KeyPressed(1)) {                                    // 004518b8
                WorldEditor_ApplyTranslationToSelected(dd, 1);
                g_bTransformDragActive_58ad58 = 0;
                WE_Bits(&g_fMapOffsetX_58beb8) = WE_Bits(&dd[0]);         // 004518ec
                WE_Bits(&g_fMapOffsetZ_58bebc) = WE_Bits(&dd[2]);         // 004518f2
                goto hotkeys;
            }
            if (!WE_KeyPressed(2)) {                                   // 00451a62
                WorldEditor_ApplyTranslationToSelected(dd, 0);
                goto hotkeys;
            }
            WE_Bits(&dd[0]) = 0; WE_Bits(&dd[1]) = 0; WE_Bits(&dd[2]) = 0;
            WorldEditor_ApplyTranslationToSelected(dd, 1);
            g_bTransformDragActive_58ad58 = 0;
            goto hotkeys;
        }
        WE_Fn455ce0();                                                 // 004518fc
        if (!WE_KeyPressed(1))
            goto hotkeys;
        WE_Bits(&g_WE_MoveAnchorX_58af58) = WE_Bits(&g_WE_CursorWorld_58be20[0]);
        WE_Bits(&g_WE_MoveAnchorZ_58af60) = WE_Bits(&g_WE_CursorWorld_58be20[2]);
        g_bTransformDragActive_58ad58 = 1;
        goto hotkeys;

    case 3: {                                                          // 0045193c move Y
        Cursor_SetActiveCursor(10);
        if (WE_KeyPressed(0x52)) {                                     // 'R': reset height
            int32_t layer = 0;
            for (o = EditorFirstFrom(&layer, 1); o; o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
                if (o->flags48 & 1) {
                    WE_Bits(&o->posWorldY18) = g_WE_SnapGround_58a0b4 != 0
                        ? WE_Bits(&g_DefaultWeatherCamY_589a84) : 0u;  // 0045199c..af
                    WE_RebuildObj(o);
                }
        }
        if (g_bTransformDragActive_58ad58 != 0) {                                   // 004519e1
            WE_Bits(&dd[0]) = 0;
            WE_Bits(&dd[2]) = 0;
            long double v = (long double)g_CursorY_5b7878 - (long double)g_WE_DragY0_58a0c4;
            if (WE_KeyDown(0x10))
                v *= WE_K(0x0053c0c4);                                 // * 5.0
            else if (WE_KeyDown(0x11))
                v *= WE_K(0x0053c0b0);                                 // * 0.1
            dd[1] = (float)v;                                          // 00451a47
            WE_FinishDrag(WorldEditor_ApplyTranslationToSelected, 0u);
            goto hotkeys;
        }
        WE_Fn455ce0();                                                 // 00451ab6
        if (!WE_KeyPressed(1))
            goto hotkeys;
        int32_t my = g_CursorY_5b7878;
        g_bTransformDragActive_58ad58 = 1;
        g_WE_DragY0_58a0c4 = my;
        goto hotkeys;
    }

    case 4: case 5: case 6: {                                          // 00451aea/1d45/1fa3 rotate
        const int axis = (int)g_nActiveEditorTool_589c98 - 4;                        // rot20 / yaw24 / rot28
        Cursor_SetActiveCursor(0xb + axis);
        if (WE_KeyPressed(0x52)) {                                     // 'R': zero this angle
            int32_t layer = 0;
            for (o = EditorFirstFrom(&layer, 1); o; o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
                if (o->flags48 & 1) {
                    WE_Bits(&o->rot20 + axis) = 0;                     // 00451b54 / 1daf / 200d
                    WE_RebuildObj(o);
                }
        }
        if (g_bTransformDragActive_58ad58 != 0) {
            for (int k = 0; k < 3; k++)
                if (k != axis)
                    WE_Bits(&dd[k]) = 0;
            dd[axis] = (float)WE_RotateDrag();
            WE_FinishDrag(WorldEditor_ApplyRotationToSelected, 0u);    // 004520b1
            goto hotkeys;
        }
        WE_Fn455ce0();
        if (!WE_KeyPressed(1))
            goto hotkeys;
        WE_PickCentroid();
        break;                                                         // -> 0x00452e22
    }

    case 7: case 8: case 9: case 10: case 11: {                        // 00452211.. scale
        // axes (bit 0/1/2 = x/y/z): reset to 1.0 by 'R' and driven by the drag; the other
        // delta slots are set to 1.0 first. 7 xyz, 8 xz, 9 x, 10 y, 11 z.
        static const uint8_t kAxes[5] = {7, 5, 1, 2, 4};
        const uint8_t axes = kAxes[g_nActiveEditorTool_589c98 - 7];
        Cursor_SetActiveCursor((int32_t)g_nActiveEditorTool_589c98 + 7);             // 0xe..0x12
        if (WE_KeyPressed(0x52)) {
            int32_t layer = 0;
            for (o = EditorFirstFrom(&layer, 1); o; o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
                if (o->flags48 & 1) {
                    for (int k = 0; k < 3; k++)
                        if (axes & (1u << k))
                            WE_Bits(&o->scale2c[k]) = 0x3f800000u;
                    WE_RebuildObj(o);
                }
        }
        if (g_bTransformDragActive_58ad58 != 0) {
            for (int k = 0; k < 3; k++)
                if (!(axes & (1u << k)))
                    WE_Bits(&dd[k]) = 0x3f800000u;
            long double v = WE_ScaleDrag();
            for (int k = 0; k < 3; k++)                                // FST/FSTP of one value
                if (axes & (1u << k))
                    dd[k] = (float)v;
            WE_FinishDrag(WorldEditor_ApplyScaleToSelected, 0x3f800000u); // 00452c89
            goto hotkeys;
        }
        WE_Fn455ce0();
        if (!WE_KeyPressed(1))
            goto hotkeys;
        WE_PickCentroid();
        break;
    }
    }
    g_bTransformDragActive_58ad58 = 1;                                              // 00452e22

hotkeys:
    // ---- 3. hotkeys ----
    if (!WE_KeyDown(0x11)) {                                           // 00452e2e (no Ctrl)
        if (WE_KeyPressed(0x50)) {                                     // 00452e46
            uint32_t a = WE_U32(0x00589a78), b = WE_U32(0x00589a7c), c = WE_U32(0x00589a80);
            WE_I32(0x0058a0d4) = 0;
            g_MeshDetailFlag_558e88 = 1;
            WE_U32(0x005bde40) = a;
            WE_U32(0x005bde3c) = b;
            WE_U32(0x005bde38) = c;
            WE_RebuildSectorMaps();                                    // 00452e80
            CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, WE_I32(0x00589c9c), -1.0f, -1.0f); // was WE_SetFogParams (H1)
            g_dwMapView_5b7194 = 1;
            g_MapViewActive_5b7158 = 0;
            g_5b7198 = 0;
            g_5b7214 = 1;
            WE_WindGridRebuild();                                      // 00452eb8
        }
        if (WE_KeyPressed(9)) {                                        // 00452ebd
            if (!WE_KeyDown(0x10)) {
                g_WE_SnapGround_58a0b4 ^= 1u;
            } else {
                int32_t v = WE_I32(0x0058a030) + 1;
                WE_I32(0x0058a030) = v;
                if (v > 2)
                    WE_I32(0x0058a030) = 0;
            }
        }
        if (WE_KeyPressed(0x4b)) {                                     // 00452ef5
            int32_t v = WE_I32(0x0058a070) + 1;
            WE_I32(0x0058a070) = v;
            if (v == 3)
                WE_I32(0x0058a070) = 0;
        }
        if (WE_KeyPressed(0x4a)) {                                     // 00452f18
            int32_t v = WE_I32(0x0058bc74) + 1;
            WE_I32(0x0058bc74) = v;
            if (v == 4)
                WE_I32(0x0058bc74) = 0;
        }
        static const uint32_t kHotkeyTool[8] = {0, 1, 2, 3, 5, 7, 8, 10};  // keys 0x70..0x77
        for (int i = 0; i < 8; i++)
            if (WE_KeyPressed(0x70 + i) && g_nActiveEditorTool_589c98 != kHotkeyTool[i])
                WE_SwitchTool(kHotkeyTool[i]);
        if (WE_KeyPressed(0x4d))                                       // 004537aa
            g_WE_Flag_589c94 ^= 1;
        if (WE_KeyPressed(0x4c))                                       // 004537bd
            WE_U32(0x0058be34) ^= 1u;
        if (WE_KeyPressed(0xc0)) {                                     // 004537d0
            if (WE_KeyDown(0x10))
                WE_U32(0x0058be18) ^= 1u;
            else
                WE_U32(0x0058a0c8) ^= 1u;
        }
        if (WE_KeyPressed(0x51)) {                                     // 004537f8 label modal
            const char *text = g_bSingleObjectInspected_589e38 != 0 ? g_pszInspectedObjectName_58a044 : ADDR_EmptyStr;
            CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, text, kStr_54a3ec,
                                       WE_ModalX(0x82), WE_ModalY(), 0x20, 4);
        }
        if (WE_KeyPressed(0x41))                                       // 00453a20
            WE_U32(0x0058be3c) ^= 1u;
        if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) { // 00453a38
            if (WE_KeyPressed(0xba)) {
                int32_t v = g_544ea0;
                if (WE_KeyDown(0x10)) {
                    if (v > 1)
                        g_544e98 = v / 2;
                } else if (v < 8) {
                    g_544e98 = v * 2;
                }
            }
            if (WE_KeyPressed(0xde)) {                                 // 00453a84
                int32_t v = WE_I32(0x00544ea4);
                if (WE_KeyDown(0x10)) {
                    if (v > 1)
                        WE_I32(0x00544e9c) = v / 2;
                } else if (v < 8) {
                    WE_I32(0x00544e9c) = v * 2;
                }
            }
        }
        if (WE_KeyPressed(0xbd)) {                                     // 00453ac1
            if (g_MapViewActive_5b7158 != 0) {
                g_5b7198 = 0;
                g_dwMapView_5b7194 = 0;
            } else {
                int32_t v = g_5b7214 + 1;
                g_5b7198 = v;
                if (v >= 9)
                    g_5b7198 = 8;
            }
        }
        if (WE_KeyPressed(0xbb) && g_MapViewActive_5b7158 == 0) {     // 00453afe
            int32_t v = g_5b7214 - 1;
            g_5b7198 = v;
            if (v < 0) {
                g_5b7198 = 0;
                g_dwMapView_5b7194 = 1;
            }
        }
        if (WE_KeyPressed(0x53))                                       // 00453b31
            WE_U32(0x0058a08c) ^= 1u;
        static const struct { uint8_t key; uint32_t valueVa, titleVa; int32_t cmd; } kNumModal[4] = {
            {0x5a, 0x0058af6c, 0x0054a3d0, 9},   // "Modify Grid Snap Z" (00453b44)
            {0x58, 0x0058af68, 0x0054a3bc, 8},   // "Modify Grid Snap X" (00453c69)
            {0x55, 0, 0, 0},                     // 00453d84: both offsets = 40.0, no modal
            {0x49, 0x0058beb8, 0x0054a3ac, 5},   // "Modify Offset X" (00453da8)
        };
        for (int i = 0; i < 4; i++) {
            if (!WE_KeyPressed(kNumModal[i].key))
                continue;
            if (kNumModal[i].valueVa == 0) {
                WE_Bits(&g_fMapOffsetX_58beb8) = 0x42200000u;
                WE_Bits(&g_fMapOffsetZ_58bebc) = 0x42200000u;
                continue;
            }
            CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_54a3e4,  // "%.1f"
                        (double)RE_GLOBAL(float, kNumModal[i].valueVa));        // FLD/FSTP qword
            CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_MissionFileNameBuf_5bbd60,
                                       (const char *)(uintptr_t)kNumModal[i].titleVa,
                                       WE_ModalX(0x82), WE_ModalY(), 0x14, kNumModal[i].cmd);
        }
        if (WE_KeyPressed(0x4f)) {                                     // 00453ec3 "Modify Offset Z"
            CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_54a3e4,
                        (double)g_fMapOffsetZ_58bebc);
            CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_MissionFileNameBuf_5bbd60,
                                       kStr_54a39c,
                                       WE_ModalX(0x82), WE_ModalY(), 0x14, 6);
        }
        return;                                                        // 00453fea
    }

    // Ctrl held (0x00453feb)
    if (WE_KeyPressed(0x4d))
        WE_U32(0x0058a0b0) ^= 1u;
    if (WE_KeyPressed(0x2e)) {                                         // 00453ffc: mark delete
        int32_t layer = 0;
        for (o = EditorFirstFrom(&layer, 1); o; o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
            if (o->flags48 & 1)
                o->pendingDelete14c = 1;
    }
    if (WE_KeyPressed(0x43))                                           // 0045405e
        WorldEditor_CloneSelectedObjectsWithOffset();
    if (WE_KeyPressed(0x53))                                           // 00454070 "Save Layer"
        CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_EditorLayers[g_nActiveLayer_58a02c].name,
                                   kStr_54a390, WE_ModalX(0x7a), WE_ModalY(), 0x1e, 1);
    if (WE_KeyPressed(0x4c))                                           // 00454156 "Load Layer"
        CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_EditorLayers[g_nActiveLayer_58a02c].name,
                                   kStr_54a384, WE_ModalX(0x7a), WE_ModalY(), 0x1e, 2);
    if (WE_KeyPressed(0x57))                                           // 00454231 (real CALL)
        CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_ActiveWorldDirBuf,
                                   kStr_54a36c, WE_ModalX(0x7a), WE_ModalY(), 0x1e, 3);
    if (WE_KeyPressed(0x41)) {                                         // 00454275 angle snap
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, kStr_54a364,  // "%.4f"
                    (double)((long double)g_fAngleSnapRadians_58a064 * (long double)g_fConst180_53c104
                             / (long double)g_fConstPi_53c070));
        CEditorTextInputModal_Open(g_EditorTextInputModal_58be40, g_MissionFileNameBuf_5bbd60,
                                   kStr_54a350, WE_ModalX(0x82), WE_ModalY(), 0x14, 7);
    }
    if (WE_KeyPressed(0x51)) {                                         // 004542e5 link to hover
        CEditorPlacedObject *sel = g_WE_HoverObj_58bc78;
        if (sel) {
            int32_t layer = 0;
            for (o = WorldEditor_GetFirstObjectInLayers(1, &layer); o; o = WorldEditor_GetNextObjectInLayers(1, &layer, o))
                if ((o->flags48 & 1) && o != sel && o->value150 == sel->value150)
                    o->linkedObject = sel;
        }
    }
    if (WE_KeyPressed(0x58))                                           // 0045436e
        EditorObject_LinkSelectedSameTypeObjects(0);                   // ECX = 0
    static const struct { uint8_t key; uint32_t mode; } kCopyProp[5] = {
        {0x52, 0}, {0x54, 1}, {0x59, 4}, {0x46, 2}, {0x47, 3}};        // 00454385..00454431
    for (int i = 0; i < 5; i++)
        if (WE_KeyPressed(kCopyProp[i].key) && g_WE_HoverObj_58bc78 != 0)
            EditorObject_CopyPropertyToSelectedObjects(g_WE_HoverObj_58bc78, kCopyProp[i].mode);
}
// first 5 bytes a1 78 b1 58 00 = MOV EAX,[0x0058b178] (asm 0x00450f90)
RE_REPLACE_SIG(0x00450f90, WorldEditor_UpdateInputAndTools, "src/game/world_editor.cpp", "a178b15800");


// ===========================================================================
// Milestone I118: M104 World Editor 5/6 (25 fns: 0x00454590..0x004578f0)
// ===========================================================================

#undef WorldEditor_ApplyTranslationToSelected
#undef WorldEditor_ApplyRotationToSelected
#undef WorldEditor_ApplyScaleToSelected
#undef WE_Fn455450
#undef WE_Fn455ce0
#undef WE_Fn456b60
#undef WE_Fn456c60
#undef WE_Fn456930
#undef WE_Fn4576e0
#undef WE_AndFlagsAll
#undef WorldEditor_GetFirstObjectInLayers


#ifndef DD_ErrorString
#define DD_ErrorString RE_FUNC(const char *(__fastcall *)(HRESULT), 0x00422d60)
#endif
// ---- Function pointer typedefs for globals ----
typedef void (__fastcall *BlitSprite2DFn)(int x, int y, const void *pSprite, const void *pClipRect, int bFlag);
typedef void (__fastcall *BlitSpriteZFn)(int x, int y, int z, const void *pSprite, const void *pClipRect);
typedef void (__fastcall *DrawLine2DFn)(int x1, int y1, int x2, int y2, uint8_t color, const void *pClipRect);
typedef void (__fastcall *DrawText2DFn)(int fontIdx, uint8_t color, int x, int y, const char *pszText, const void *pClipRect);
typedef BOOL (WINAPI *SetRectFn)(LPRECT lprc, int xLeft, int yTop, int xRight, int yBottom);
typedef int (__attribute__((thiscall)) *WorldCollisionRenderFn)(void *thisPtr, void *pD3DDev, void *pViewport, int bSolid);

// ---- Globals ----














#define g_pfnSetRect_600730             SetRect

// ---- Callees outside this batch (SECTION D) ----
#define App_Shutdown                    RE_FUNC(void (__cdecl *)(void), 0x00425b00)
#ifndef Mat4_Multiply
#define Mat4_Multiply                                       RE_FUNC(void (__fastcall *)(void *pOut, const void *pMatA, const void *pMatB), 0x00427560)
#endif
#define WorldEditor_RenderWaypointNavGraph                  RE_FUNC(void (__cdecl *)(void), 0x0045b350)
#define WorldEditor_RenderCursorNearestWaypoints            RE_FUNC(void (__cdecl *)(void), 0x0045b5c0)
#define WorldEditor_RenderCursorPathToSelectedWaypoint      RE_FUNC(void (__cdecl *)(void), 0x0045b960)
#define Cursor_RenderSoftwareCursor                         RE_FUNC(void (__cdecl *)(void), 0x0046ed90)
#ifndef CMatrix4x4_ProjectPointToScreen
#define CMatrix4x4_ProjectPointToScreen                     RE_FUNC(void (__fastcall *)(const void *pMat, const float *pPt3D, int32_t *pOutScreen3D, const void *pViewport), 0x004a6cd0)
#endif
#define FastMath_NormalizeAngleRadians                      RE_FUNC(void (__fastcall *)(float *pAngle), 0x004adac0)
#ifndef CModelInstance_RenderHierarchical
#define CModelInstance_RenderHierarchical                   RE_FUNC(void (__fastcall *)(void *pModelInst, int bUpdate, int nFlags), 0x004d0dd0)
#endif
#define Mat4_MulAffine                                      RE_FUNC(void (__fastcall *)(const void *pMatA, const void *pMatB, void *pOutMat), 0x004d2e10)
#define Euler_TranslatedScaleZXY                            RE_FUNC(void (__fastcall *)(const float *pPos, const float *pRot, const float *pScale, void *pOutMat), 0x004d3a10)
#define RenderDefaultPropMaterialState                      RE_FUNC(void (__cdecl *)(void), 0x004dad00)
#ifndef CInputMapper_IsKeyDown
#define CInputMapper_IsKeyDown                              RE_FUNC(uint8_t (__fastcall *)(uint8_t uKey, int bRaw), 0x004e48e0)
#endif

// 0x004cc540 fastcall(ECX=model name, EDX=slot index, stack: table, a0..a3), RET 0x14 (K16)
#define LoadModel RE_FUNC(void (__attribute__((fastcall)) *)(const char *pszModelFile, int32_t nUnitSlotIndex, void **ppLoadedTable, int32_t arg1, int32_t arg2, int32_t arg3, int32_t arg4), 0x004cc540)

void __cdecl WorldEditor_Render2DOverlaysAndHUD(void) {
    RECT rcSrc;
    RECT rcDst;

    (*(DDSURFACEDESC *)&g_LockDescSize).dwSize = 0x6c;
    HRESULT hr = g_BackBufferSurface_5fe234->Lock(NULL, &(*(DDSURFACEDESC *)&g_LockDescSize), 1, NULL);
    if (hr != 0) {
        const char *errStr = DD_ErrorString(hr);
        Stratosphere_FatalErrorBox(kStrLockBackBufferFailed, errStr);
        App_Shutdown();
        return;
    }

    g_BackBufferBits = g_LockDescSurface;
    hr = (*(IDirectDrawSurface **)&g_ZBuffer)->Lock(NULL, &(*(DDSURFACEDESC *)&g_LockDescSize), 1, NULL);
    if (hr != 0) {
        const char *errStr = DD_ErrorString(hr);
        Stratosphere_FatalErrorBox(kStrLockZBufferFailed, errStr);
        App_Shutdown();
        return;
    }

    g_ZBufferBits = g_LockDescSurface;
    WorldEditor_RenderSelectionGizmos();

    if (g_bHideEditorLinks_58be34 == 0) {
        WorldEditor_RenderObjectLinkLines();
        WorldEditor_RenderWaypointNavGraph();
    }

    if (g_WE_Flag_589c94 == 0) {
        WorldEditor_RenderCameraTargetCrosshair();
    }

    if (g_bIsRubberBandSelecting_589c60 != 0) {
        WorldEditor_RenderRubberBandSelectionBox();
    }

    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        g_BackBufferSurface_5fe234->Unlock(NULL);
        g_pfnSetRect_600730(&rcSrc, 0, 0, g_ViewportW, g_ViewportH);
        g_pfnSetRect_600730(&rcDst, g_ClipLeft_5b6d50, g_ClipTop_5b6d54, g_ClipRight_5b6d58, g_ClipBottom_5b6d5c);
        g_pBackBuffer_5fe230->Blt(&rcDst, g_BackBufferSurface_5fe234, &rcSrc, 0x01000000, NULL);

        (*(DDSURFACEDESC *)&g_LockDescSize).dwSize = 0x6c;
        hr = g_pBackBuffer_5fe230->Lock(NULL, &(*(DDSURFACEDESC *)&g_LockDescSize), 1, NULL);
        if (hr != 0) {
            const char *errStr = DD_ErrorString(hr);
            Stratosphere_FatalErrorBox(kStrLockBackBufferFailed, errStr);
            App_Shutdown();
            return;
        }
        g_BackBufferBits = g_LockDescSurface;
    }

    if (g_WE_Flag_589c94 == 0) {
        WorldEditor_RenderStatusTextAndButtons();
    }

    if (g_bListBoxModalOpen_589cd0 != 0) {
        CEditorListBoxModal_Render(&g_EditorListBoxModal_589ca8);
    }

    if (g_bTextInputModalOpen_58beac != 0) {
        CEditorTextInputModal_Render(g_EditorTextInputModal_58be40);
    }

    if (g_WE_Flag_589c94 == 0) {
        int activeTool = g_nActiveEditorTool_589c98;
        int toolIdx = 0;
        int yPos = 0;
        int spriteOffset = 0;
        do {
            const void *pSprite;
            if (toolIdx == activeTool) {
                pSprite = g_SpriteBase + spriteOffset + 0x5e8;
            } else {
                pSprite = g_SpriteBase + spriteOffset + 0x604;
            }
            (*(BlitSprite2DFn *)&g_DrawSprite)(0, yPos, pSprite, g_ScreenClipRect_5b3f98, 1);
            spriteOffset += 0x38;
            toolIdx++;
            yPos += 0x10;
        } while (spriteOffset < 0x2a0);

        WorldEditor_RenderLayerControlPanel();
    }

    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        g_pBackBuffer_5fe230->Unlock(NULL);
    } else {
        g_BackBufferSurface_5fe234->Unlock(NULL);
    }

    (*(IDirectDrawSurface **)&g_ZBuffer)->Unlock(NULL);

    if (g_bHideCursor_58a0b0 == 0) {
        Cursor_RenderSoftwareCursor();
    }
}
RE_REPLACE_SIG(0x00454590, WorldEditor_Render2DOverlaysAndHUD, "src/game/world_editor.cpp", "a134e25f00");

// 0x00454800: __cdecl(void), RET 0. Draws header title, right-aligned status text lines, active tool readouts, and bottom-left Color and Model selector buttons.
void __cdecl WorldEditor_RenderStatusTextAndButtons(void) {
    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szEditorTitle_54a474);
    int w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, g_WE_ScreenW_58beb4 / 2 - w / 2, 0, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtString_5453a4, g_apszCameraSpeedNames_54a030[g_nCameraSpeedMode_589e3c]);
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    if (g_WE_SnapGround_58a0b4 != 0) {
        strcpy(g_MissionFileNameBuf_5bbd60, g_szSeaLevel_54a46c);
    } else {
        strcpy(g_MissionFileNameBuf_5bbd60, g_szGround_54a464);
    }
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x0a, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_bTransformInPlace_58be18 != 0 ? g_szInPlace_54a458 : g_szTogether_54a44c);
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x14, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtString_5453a4, g_apszWaypointModeNames_54a040[g_nWaypointDisplayMode_58a030]);
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x1e, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    int linkPoints = (g_NavNextHop_58a018 != 0) ? g_NavCount_58be1c : 0;
    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtTotalLinkPoints_54a434, linkPoints);
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x28, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtOffset_54a420, (double)g_fMapOffsetX_58beb8, (double)g_fMapOffsetZ_58bebc);
    w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
    g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x32, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);

    if (g_bAngleSnapEnabled_58be3c != 0) {
        // M143k #56: 0x00454a9a `FLD dword ptr [0x0058a064]`, 0x00454aa0
        // `FMUL dword ptr [0x0053c104]`, 0x00454aa9 `FDIV dword ptr [0x0053c070]`, and only
        // 0x00454aaf `FSTP qword ptr [ESP]` (= the "%1f" double argument) rounds: the
        // multiply and divide stay in 80-bit ST(0). A float-typed expression would round
        // the product to 24 bits first and can shift the printed tenth of a degree.
        double deg = (double)(((ld)g_fAngleSnapRadians_58a064 * (ld)g_fConst180_53c104)
                              / (ld)g_fConstPi_53c070);
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtAngle_54a414, deg);
        w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x3c, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);
    }

    if (g_bGridSnapEnabled_58a08c != 0) {
        CRT_sprintf(g_MissionFileNameBuf_5bbd60, g_szFmtGrid_54a404, (double)g_fGridSnapX_58af68, (double)g_fGridSnapZ_58af6c);
        w = CBitmapFont_MeasureStringWidth(4, g_MissionFileNameBuf_5bbd60);
        g_pfnDrawText_5b3fb0(4, g_uColor6_57695d, g_WE_ScreenW_58beb4 - w, 0x46, g_MissionFileNameBuf_5bbd60, g_ScreenClipRect_5b3f98);
    }

    WorldEditor_RenderActiveToolReadout();

    Draw2D_OutlineRect(0, g_nScreenHeight_58af54 - 0x1d, 0x40, 0x0e, g_uColor4_576959, g_ScreenClipRect_5b3f98);
    Draw2D_FillRect(1, g_nScreenHeight_58af54 - 0x1c, 0x3e, 0x0c, g_uAlertColorLo_576958, g_ScreenClipRect_5b3f98);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, 2, g_nScreenHeight_58af54 - 0x1c, g_apszColorNames_549fe8[g_WE_SelTeam_58a0b8], g_ScreenClipRect_5b3f98);

    Draw2D_OutlineRect(0, g_nScreenHeight_58af54 - 0x0e, 0x7c, 0x0e, g_uColor4_576959, g_ScreenClipRect_5b3f98);
    Draw2D_FillRect(1, g_nScreenHeight_58af54 - 0x0d, 0x7a, 0x0c, g_uAlertColorLo_576958, g_ScreenClipRect_5b3f98);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, 2, g_nScreenHeight_58af54 - 0x0d, g_apszModelNames_58bc80[g_WE_SelRecord_58a024], g_ScreenClipRect_5b3f98);
}
RE_REPLACE_SIG(0x00454800, WorldEditor_RenderStatusTextAndButtons, "src/game/world_editor.cpp", "56576874a4");

// 0x00454c50: __cdecl(void), RET 0. Renders all visible 3D objects, picks the hovered object under the cursor via Z-buffer delta, and renders the placement ghost.
void __cdecl WorldEditor_Render3DObjectsAndPickHover(void) {
    float origin[3] = { 0.0f, 0.0f, 0.0f };
    float matCombined[16];

    g_WE_HoverObj_58bc78 = NULL;
    g_uCursorLastZ_589e30 = WorldEditor_ReadZBufferUnderCursor();

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        int bCollisionRendered = 0;
        Mat4_Multiply(matCombined, pObj->m_modelMatrix, g_ViewProjMatrix);
        CMatrix4x4_ProjectPointToScreen(matCombined, origin, &pObj->m_nScreenX, g_ViewportParams);

        if (pObj->m_nScreenZ > 0) {
            pObj->m_bIsOnScreen = 1;
        } else {
            pObj->m_bIsOnScreen = 0;
        }

        int renderMode = g_nEditorRenderMode_58bc74;
        if (renderMode == 0 || renderMode == 3) {
            CModelInstance_RenderHierarchical(pObj->m_modelMatrix, 1, 0);
            renderMode = g_nEditorRenderMode_58bc74;
        }

        if (renderMode != 0) {
            void *pColObj = pObj->m_pWorldCollisionObj;
            int bNotWireframe = (renderMode != 2) ? 1 : 0;
            if (pColObj != NULL) {
                void **vtbl = *(void ***)pColObj;
                WorldCollisionRenderFn fnRender = (WorldCollisionRenderFn)vtbl[7];
                bCollisionRendered = fnRender(pColObj, g_pD3DDevice_5fd48c, g_pD3DViewport_5b719c, bNotWireframe);
                RenderDefaultPropMaterialState();
                renderMode = g_nEditorRenderMode_58bc74;
            }
            if (bCollisionRendered == 0 && (renderMode == 1 || renderMode == 2)) {
                CModelInstance_RenderHierarchical(pObj->m_modelMatrix, 1, 0);
            }
        }

        uint16_t curZ = WorldEditor_ReadZBufferUnderCursor();
        if (curZ != g_uCursorLastZ_589e30) {
            g_WE_HoverObj_58bc78 = pObj;
            g_uCursorLastZ_589e30 = curZ;
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    if (g_nActiveEditorTool_589c98 == 0 &&
        g_WE_Flag_589cdc != 0 &&
        g_WE_Abort_58a014 == 0 &&
        g_bListBoxModalOpen_589cd0 == 0 &&
        g_bTextInputModalOpen_58beac == 0) {
        CModelInstance_RenderHierarchical(g_PlacementGhostModel_589e90, 1, 0);
    }
}
RE_REPLACE_SIG(0x00454c50, WorldEditor_Render3DObjectsAndPickHover, "src/game/world_editor.cpp", "83ec4c5355");

// 0x00454e00: __cdecl(void), RET 0. Renders 3D axis gizmos on selected/hovered objects, placement preview gizmo, and waypoint LOS/path lines.
void __cdecl WorldEditor_RenderSelectionGizmos(void) {
    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        if ((pObj->m_uEditorFlags & 3) != 0) {
            pObj->m_bIsOnScreen = CEditorPlacedObject_Render3DAxisGizmo(pObj->m_modelMatrix, pObj->m_nColorIndex, g_fGizmoAxisLength_589ca0);
        }
        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    int tool = g_nActiveEditorTool_589c98;
    if (tool == 0) {
        if (g_WE_Flag_589cdc != 0 &&
            g_WE_Abort_58a014 == 0 &&
            g_bListBoxModalOpen_589cd0 == 0 &&
            g_bTextInputModalOpen_58beac == 0) {
            CEditorPlacedObject_Render3DAxisGizmo(g_PlacementGhostModel_589e90, g_WE_SelTeam_58a0b8, g_fGizmoAxisLength_589ca0);
            if (g_nActiveLayer_58a02c == 1 && g_nWaypointDisplayMode_58a030 == 1) {
                WorldEditor_RenderCursorNearestWaypoints();
            }
        }
    } else if (tool == 1) {
        if (g_WE_Flag_589cdc != 0 &&
            g_WE_Abort_58a014 == 0 &&
            g_bListBoxModalOpen_589cd0 == 0 &&
            g_bTextInputModalOpen_58beac == 0 &&
            g_nActiveLayer_58a02c == 1 &&
            g_nWaypointDisplayMode_58a030 == 1) {
            WorldEditor_RenderCursorPathToSelectedWaypoint();
        }
    }
}
RE_REPLACE_SIG(0x00454e00, WorldEditor_RenderSelectionGizmos, "src/game/world_editor.cpp", "53565733f6");

// 0x00454f40: __fastcall(void *pModelMatrix, int nColorIndex, float fAxisLength), RET 0x4. Projects and renders 3D local axes and ground/sea/origin handle sprites.
int __fastcall CEditorPlacedObject_Render3DAxisGizmo(void *pModelMatrix, int nColorIndex, float fAxisLength) {
    float pt3D[3];
    int32_t ptOriginScreen[3];
    int32_t ptAxisYScreen[3];
    int32_t ptAxisXScreen[3];
    int32_t ptAxisZScreen[3];
    int32_t ptSeaScreen[3];
    int32_t ptGroundScreen[3];
    float matCombined[16];

    Mat4_Multiply(matCombined, pModelMatrix, g_ViewProjMatrix);

    pt3D[0] = 0.0f;
    pt3D[1] = 0.0f;
    pt3D[2] = 0.0f;
    CMatrix4x4_ProjectPointToScreen(matCombined, pt3D, ptOriginScreen, g_ViewportParams);

    pt3D[0] = fAxisLength;
    CMatrix4x4_ProjectPointToScreen(matCombined, pt3D, ptAxisXScreen, g_ViewportParams);

    pt3D[0] = 0.0f;
    pt3D[1] = fAxisLength;
    CMatrix4x4_ProjectPointToScreen(matCombined, pt3D, ptAxisYScreen, g_ViewportParams);

    pt3D[1] = 0.0f;
    pt3D[2] = fAxisLength;
    CMatrix4x4_ProjectPointToScreen(matCombined, pt3D, ptAxisZScreen, g_ViewportParams);

    const float *pMatFloats = (const float *)pModelMatrix;
    pt3D[0] = pMatFloats[12];
    pt3D[1] = 0.0f;
    pt3D[2] = pMatFloats[14];
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, pt3D, ptGroundScreen, g_ViewportParams);

    pt3D[1] = g_DefaultWeatherCamY_589a84;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, pt3D, ptSeaScreen, g_ViewportParams);

    if (ptOriginScreen[2] <= 0) {
        return 0;
    }

    if (g_bHideAxisLines_58a0c8 == 0) {
        if (ptAxisXScreen[2] > 0) {
            (*(DrawLine2DFn *)&g_DrawLine)(ptOriginScreen[0], ptOriginScreen[1], ptAxisXScreen[0], ptAxisXScreen[1], g_uAxisColorX_58be11, g_SoftwareRenderCtx);
        }
        if (ptAxisYScreen[2] > 0) {
            (*(DrawLine2DFn *)&g_DrawLine)(ptOriginScreen[0], ptOriginScreen[1], ptAxisYScreen[0], ptAxisYScreen[1], g_uAxisColorY_58be12, g_SoftwareRenderCtx);
        }
        if (ptAxisZScreen[2] > 0) {
            (*(DrawLine2DFn *)&g_DrawLine)(ptOriginScreen[0], ptOriginScreen[1], ptAxisZScreen[0], ptAxisZScreen[1], g_uAxisColorZ_58be13, g_SoftwareRenderCtx);
        }
    }

    (*(BlitSprite2DFn *)&g_DrawSprite)(ptSeaScreen[0], ptSeaScreen[1], g_SpriteBase + 0x578, g_SoftwareRenderCtx, 1);
    (*(BlitSprite2DFn *)&g_DrawSprite)(ptGroundScreen[0], ptGroundScreen[1], g_SpriteBase + 0x594, g_SoftwareRenderCtx, 1);
    (*(BlitSprite2DFn *)&g_DrawSprite)(ptOriginScreen[0], ptOriginScreen[1], g_SpriteBase + (nColorIndex + 0x2e) * 0x1c, g_SoftwareRenderCtx, 1);

    return 1;
}
RE_REPLACE_SIG(0x00454f40, CEditorPlacedObject_Render3DAxisGizmo, "src/game/world_editor.cpp", "81ec940000");

// 0x00455180: __cdecl(void), RET 0. Projects camera look-at target and ground/sea reference points and blits crosshair sprites.
void __cdecl WorldEditor_RenderCameraTargetCrosshair(void) {
    float pt3D[3];
    int32_t ptTargetScreen[3];
    int32_t ptGroundScreen[3];
    int32_t ptSeaScreen[3];

    pt3D[0] = g_fCameraTargetX_58a090;
    pt3D[1] = g_fCameraTargetY_58a094;
    pt3D[2] = g_fCameraTargetZ_58a098;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, pt3D, ptTargetScreen, g_ViewportParams);

    pt3D[1] = 0.0f;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, pt3D, ptGroundScreen, g_ViewportParams);

    pt3D[1] = g_DefaultWeatherCamY_589a84;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, pt3D, ptSeaScreen, g_ViewportParams);

    if (ptTargetScreen[2] > 0) {
        g_pfnBlitSpriteZ_5b3ebc(ptTargetScreen[0], ptTargetScreen[1], ptTargetScreen[2], g_SpriteBase + 0x508, g_SoftwareRenderCtx);
    }
    if (ptGroundScreen[2] > 0) {
        g_pfnBlitSpriteZ_5b3ebc(ptGroundScreen[0], ptGroundScreen[1], ptGroundScreen[2], g_SpriteBase + 0x594, g_SoftwareRenderCtx);
    }
    if (ptSeaScreen[2] > 0) {
        g_pfnBlitSpriteZ_5b3ebc(ptSeaScreen[0], ptSeaScreen[1], ptSeaScreen[2], g_SpriteBase + 0x578, g_SoftwareRenderCtx);
    }
}
RE_REPLACE_SIG(0x00455180, WorldEditor_RenderCameraTargetCrosshair, "src/game/world_editor.cpp", "83ec30a190");

// 0x00455280: __cdecl(void), RET 0. Draws 3/4-length directed link lines between linked objects across all visible layers.
void __cdecl WorldEditor_RenderObjectLinkLines(void) {
    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        CEditorPlacedObject *pLinked = pObj->m_pLinkedObject;
        if (pLinked != NULL && pObj->m_bIsOnScreen != 0 && pLinked->m_bIsOnScreen != 0) {
            int x1 = pObj->m_nScreenX;
            int y1 = pObj->m_nScreenY;
            int x2 = x1 + ((pLinked->m_nScreenX - x1) * 3) / 4;
            int y2 = y1 + ((pLinked->m_nScreenY - y1) * 3) / 4;
            uint8_t color = g_auColorPaletteMap_58be10[pObj->m_nColorIndex];
            (*(DrawLine2DFn *)&g_DrawLine)(x1, y1, x2, y2, color, g_SoftwareRenderCtx);
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 0) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }
}
RE_REPLACE_SIG(0x00455280, WorldEditor_RenderObjectLinkLines, "src/game/world_editor.cpp", "5355565733");

// 0x004553cc-004553e9 / 00455427-0045542f (asm session 444): the call sites load
// g_ZBuffer into EAX, set ECX/EDX = [EAX] (the VTABLE) and push self as the FIRST
// stack argument: the COM-from-C stdcall shape (component.cpp:80/287 SurfLockFn
// idiom). A C++ virtual member call would push only 4 args with ECX = self and
// corrupt the stack - the differential self-test of this hook caught that.
// Unlock (0045541c/0045542c): PUSH 0 (rect) THEN PUSH self -> Unlock(self, NULL),
// 2 stack args, callee pops 8 (component.cpp:435 idiom).
typedef int32_t(__attribute__((stdcall)) *ZBufLockFn)(void *self, const void *rect,
                                                      void *pDesc, uint32_t flags, void *hEvent);
typedef int32_t(__attribute__((stdcall)) *ZBufUnlockFn)(void *self, const void *rect);

// 0x00455360: __cdecl(void), RET 0. Locks the Z-buffer and reads the 16-bit depth value under the mouse cursor.
uint16_t __cdecl WorldEditor_ReadZBufferUnderCursor(void) {
    int mouseX = g_CursorX_5b7874;
    int mouseY = g_CursorY_5b7878;

    if (mouseX < g_ClipLeft_5b6d50 ||
        mouseX >= g_ClipRight_5b6d58 ||
        mouseY < g_ClipTop_5b6d54 ||
        mouseY >= g_ClipBottom_5b6d5c) {
        return 0;
    }

    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        mouseX = (mouseX - g_ClipLeft_5b6d50) / g_544ea0;
        mouseY = (mouseY - g_ClipTop_5b6d54) / g_544ea4;
    }

    void *pSelf = (void *)(uintptr_t)g_ZBuffer;   // MOV EAX,[0x005fe23c] 004553cc
    (*(DDSURFACEDESC *)&g_LockDescSize).dwSize = 0x6c;
    // CALL [ECX+0x64] with ECX = [pSelf]: Lock(pSelf, NULL, 0x005b3f00, 1, NULL),
    // self is the FIRST stack arg (PUSH EAX 004553e8), callee pops 0x14.
    HRESULT hr = ((ZBufLockFn)(*(void ***)pSelf)[0x64 / 4])(pSelf, NULL,
                                                            (void *)&g_LockDescSize, 1, NULL);
    if (hr != 0) {
        const char *errStr = DD_ErrorString(hr);
        Stratosphere_FatalErrorBox(kStrLockZBufferFailed, errStr);
        App_Shutdown();
        return 0;
    }

    uint16_t *pZBits = (uint16_t *)(uintptr_t)g_LockDescSurface;
    uint16_t zVal = pZBits[((int32_t *)g_pBuf_5bc4e8)[mouseY] + mouseX];   // row-offset table via slot contents

    ((ZBufUnlockFn)(*(void ***)(uintptr_t)g_ZBuffer)[0x80 / 4])((void *)(uintptr_t)g_ZBuffer,
                                                                NULL);   // 0045541c PUSH 0
    return zVal;
}
RE_REPLACE_SIG(0x00455360, WorldEditor_ReadZBufferUnderCursor, "src/game/world_editor.cpp", "8b15506d5b");

// 0x00455450: __cdecl(void), RET 0. Processes keyboard hotkeys for adjusting placement offset, rotation, and scale.
void __cdecl WorldEditor_UpdatePlacementTransformKeys(void) {
    float fScaleStep = 0.0f;
    float fRotStep = 0.0f;
    float fPosStep = 0.0f;

    if (CInputMapper_IsKeyDown(0x11, 1) != 0 || CInputMapper_IsKeyDown(0x10, 1) != 0) {
        return;
    }

    if (CInputMapper_WasKeyPressed(0x45, 1) != 0) {
        g_nPlacementTransformMode_58a06c = 0;
    }
    if (CInputMapper_WasKeyPressed(0x44, 1) != 0) {
        g_nPlacementTransformMode_58a06c = 1;
    }
    if (CInputMapper_WasKeyPressed(0x43, 1) != 0) {
        if (g_nPlacementTransformMode_58a06c == 2) {
            int subMode = g_nPlacementScaleSubMode_58bc7c + 1;
            g_nPlacementScaleSubMode_58bc7c = subMode;
            if (subMode > 2) {
                g_nPlacementScaleSubMode_58bc7c = 0;
            }
        } else {
            g_nPlacementTransformMode_58a06c = 2;
        }
    }
    if (CInputMapper_WasKeyPressed(0xbf, 1) != 0) {
        int speed = g_nPlacementStepSpeed_58af50 + 1;
        g_nPlacementStepSpeed_58af50 = speed;
        if (speed == 3) {
            g_nPlacementStepSpeed_58af50 = 0;
        }
    }

    int speedMode = g_nPlacementStepSpeed_58af50;
    if (speedMode == 0) {
        fRotStep = g_fConstPi_53c070 * g_fConst_53c110;
        fPosStep = 1.0f;
        fScaleStep = 0.1f;
    } else if (speedMode == 1) {
        fRotStep = g_fConstPi_53c070 * g_fConst_53c0a0;
        fPosStep = 30.0f;
        fScaleStep = 0.5f;
    } else if (speedMode == 2) {
        fRotStep = g_fConstPi_53c070 * g_fConst_53c108;
        fPosStep = 0.1f;
        fScaleStep = 0.05f;
    }

    int xformMode = g_nPlacementTransformMode_58a06c;
    if (xformMode == 0) {
        if (CInputMapper_IsKeyDown(0x52, 1) != 0) {
            g_fPlacementOffsetX_58afd8 -= fPosStep;
        }
        if (CInputMapper_IsKeyDown(0x59, 1) != 0) {
            g_fPlacementOffsetX_58afd8 = fPosStep + g_fPlacementOffsetX_58afd8;
        }
        if (CInputMapper_IsKeyDown(0x46, 1) != 0) {
            g_fPlacementOffsetY_58afdc -= fPosStep;
        }
        if (CInputMapper_IsKeyDown(0x48, 1) != 0) {
            g_fPlacementOffsetY_58afdc = fPosStep + g_fPlacementOffsetY_58afdc;
        }
        if (CInputMapper_IsKeyDown(0x56, 1) != 0) {
            g_fPlacementOffsetZ_58afe0 -= fPosStep;
        }
        if (CInputMapper_IsKeyDown(0x4e, 1) != 0) {
            g_fPlacementOffsetZ_58afe0 = fPosStep + g_fPlacementOffsetZ_58afe0;
        }
        if (CInputMapper_IsKeyDown(0x54, 1) != 0) {
            g_fPlacementOffsetX_58afd8 = 0.0f;
        }
        if (CInputMapper_IsKeyDown(0x47, 1) != 0) {
            g_fPlacementOffsetY_58afdc = 0.0f;
        }
        if (CInputMapper_IsKeyDown(0x42, 1) != 0) {
            g_fPlacementOffsetZ_58afe0 = 0.0f;
        }
    } else if (xformMode == 1) {
        if (CInputMapper_IsKeyDown(0x52, 1) != 0) {
            g_fPlacementRotX_58a048 -= fRotStep;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotX_58a048);
        }
        if (CInputMapper_IsKeyDown(0x59, 1) != 0) {
            g_fPlacementRotX_58a048 = fRotStep + g_fPlacementRotX_58a048;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotX_58a048);
        }
        if (CInputMapper_IsKeyDown(0x46, 1) != 0) {
            g_fPlacementRotY_58a04c -= fRotStep;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotY_58a04c);
        }
        if (CInputMapper_IsKeyDown(0x48, 1) != 0) {
            g_fPlacementRotY_58a04c = fRotStep + g_fPlacementRotY_58a04c;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotY_58a04c);
        }
        if (CInputMapper_IsKeyDown(0x56, 1) != 0) {
            g_fPlacementRotZ_58a050 -= fRotStep;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotZ_58a050);
        }
        if (CInputMapper_IsKeyDown(0x4e, 1) != 0) {
            g_fPlacementRotZ_58a050 = fRotStep + g_fPlacementRotZ_58a050;
            FastMath_NormalizeAngleRadians(&g_fPlacementRotZ_58a050);
        }
        if (CInputMapper_IsKeyDown(0x54, 1) != 0) {
            g_fPlacementRotX_58a048 = 0.0f;
        }
        if (CInputMapper_IsKeyDown(0x47, 1) != 0) {
            g_fPlacementRotY_58a04c = 0.0f;
        }
        if (CInputMapper_IsKeyDown(0x42, 1) != 0) {
            g_fPlacementRotZ_58a050 = 0.0f;
        }
    } else if (xformMode == 2) {
        int scaleSub = g_nPlacementScaleSubMode_58bc7c;
        if (scaleSub == 0) {
            if (CInputMapper_IsKeyDown(0x52, 1) != 0 ||
                CInputMapper_IsKeyDown(0x46, 1) != 0 ||
                CInputMapper_IsKeyDown(0x56, 1) != 0) {
                g_fPlacementScaleX_58a038 -= fScaleStep;
                if (!(g_fPlacementScaleX_58a038 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleX_58a038 = 0.0f;
                }
                g_fPlacementScaleY_58a03c -= fScaleStep;
                if (!(g_fPlacementScaleY_58a03c >= g_fConstZero_53c084)) {
                    g_fPlacementScaleY_58a03c = 0.0f;
                }
                g_fPlacementScaleZ_58a040 -= fScaleStep;
                if (!(g_fPlacementScaleZ_58a040 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleZ_58a040 = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x59, 1) != 0 ||
                CInputMapper_IsKeyDown(0x48, 1) != 0 ||
                CInputMapper_IsKeyDown(0x4e, 1) != 0) {
                g_fPlacementScaleX_58a038 = fScaleStep + g_fPlacementScaleX_58a038;
                g_fPlacementScaleY_58a03c = fScaleStep + g_fPlacementScaleY_58a03c;
                g_fPlacementScaleZ_58a040 = fScaleStep + g_fPlacementScaleZ_58a040;
            }
            if (CInputMapper_IsKeyDown(0x54, 1) != 0 ||
                CInputMapper_IsKeyDown(0x47, 1) != 0 ||
                CInputMapper_IsKeyDown(0x42, 1) != 0) {
                g_fPlacementScaleX_58a038 = 1.0f;
                g_fPlacementScaleY_58a03c = 1.0f;
                g_fPlacementScaleZ_58a040 = 1.0f;
            }
        } else if (scaleSub == 1) {
            if (CInputMapper_IsKeyDown(0x52, 1) != 0 || CInputMapper_IsKeyDown(0x56, 1) != 0) {
                g_fPlacementScaleX_58a038 -= fScaleStep;
                if (!(g_fPlacementScaleX_58a038 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleX_58a038 = 0.0f;
                }
                g_fPlacementScaleZ_58a040 -= fScaleStep;
                if (!(g_fPlacementScaleZ_58a040 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleZ_58a040 = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x59, 1) != 0 || CInputMapper_IsKeyDown(0x4e, 1) != 0) {
                g_fPlacementScaleX_58a038 = fScaleStep + g_fPlacementScaleX_58a038;
                g_fPlacementScaleZ_58a040 = fScaleStep + g_fPlacementScaleZ_58a040;
            }
            if (CInputMapper_IsKeyDown(0x54, 1) != 0 || CInputMapper_IsKeyDown(0x42, 1) != 0) {
                g_fPlacementScaleX_58a038 = 1.0f;
                g_fPlacementScaleZ_58a040 = 1.0f;
            }
            if (CInputMapper_IsKeyDown(0x46, 1) != 0) {
                g_fPlacementScaleY_58a03c -= fScaleStep;
                if (!(g_fPlacementScaleY_58a03c >= g_fConstZero_53c084)) {
                    g_fPlacementScaleY_58a03c = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x48, 1) != 0) {
                g_fPlacementScaleY_58a03c = fScaleStep + g_fPlacementScaleY_58a03c;
            }
            if (CInputMapper_IsKeyDown(0x47, 1) != 0) {
                g_fPlacementScaleY_58a03c = 1.0f;
            }
        } else if (scaleSub == 2) {
            if (CInputMapper_IsKeyDown(0x52, 1) != 0) {
                g_fPlacementScaleX_58a038 -= fScaleStep;
                if (!(g_fPlacementScaleX_58a038 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleX_58a038 = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x59, 1) != 0) {
                g_fPlacementScaleX_58a038 = fScaleStep + g_fPlacementScaleX_58a038;
            }
            if (CInputMapper_IsKeyDown(0x46, 1) != 0) {
                g_fPlacementScaleY_58a03c -= fScaleStep;
                if (!(g_fPlacementScaleY_58a03c >= g_fConstZero_53c084)) {
                    g_fPlacementScaleY_58a03c = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x48, 1) != 0) {
                g_fPlacementScaleY_58a03c = fScaleStep + g_fPlacementScaleY_58a03c;
            }
            if (CInputMapper_IsKeyDown(0x56, 1) != 0) {
                g_fPlacementScaleZ_58a040 -= fScaleStep;
                if (!(g_fPlacementScaleZ_58a040 >= g_fConstZero_53c084)) {
                    g_fPlacementScaleZ_58a040 = 0.0f;
                }
            }
            if (CInputMapper_IsKeyDown(0x4e, 1) != 0) {
                g_fPlacementScaleZ_58a040 = fScaleStep + g_fPlacementScaleZ_58a040;
            }
            if (CInputMapper_IsKeyDown(0x54, 1) != 0) {
                g_fPlacementScaleX_58a038 = 1.0f;
            }
            if (CInputMapper_IsKeyDown(0x47, 1) != 0) {
                g_fPlacementScaleY_58a03c = 1.0f;
            }
            if (CInputMapper_IsKeyDown(0x42, 1) != 0) {
                g_fPlacementScaleZ_58a040 = 1.0f;
            }
        }
    }
}
RE_REPLACE_SIG(0x00455450, WorldEditor_UpdatePlacementTransformKeys, "src/game/world_editor.cpp", "83ec0cba01");

// 0x00455c40: __cdecl(void), RET 0. Draws the 2D rubber-band selection rectangle.
void __cdecl WorldEditor_RenderRubberBandSelectionBox(void) {
    int minX = g_WE_DragX0_58a0c0;
    int maxX = g_CursorX_5b7874;
    if (minX >= maxX) {
        maxX = minX;
        minX = g_CursorX_5b7874;
    }

    int minY = g_WE_DragY0_58a0c4;
    int maxY = g_CursorY_5b7878;
    if (minY >= maxY) {
        minY = maxY;
        maxY = g_WE_DragY0_58a0c4;
    }

    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        int left = g_ClipLeft_5b6d50;
        minX = (minX - left) / g_544ea0;
        maxX = (maxX - left) / g_544ea0;
        int top = g_ClipTop_5b6d54;
        minY = (minY - top) / g_544ea4;
        maxY = (maxY - top) / g_544ea4;
    }

    Draw2D_OutlineRect(minX, minY, maxX - minX, maxY - minY, g_uColor4_576959, g_SoftwareRenderCtx);
}
RE_REPLACE_SIG(0x00455c40, WorldEditor_RenderRubberBandSelectionBox, "src/game/world_editor.cpp", "8b0dc0a058");

// 0x00455ce0: __cdecl(void), RET 0. Handles bookmark group hotkeys (0..9, Ctrl+0..9), select-all-of-model (Ctrl+H), deselect (Esc), select-all (W), snap-Y (Y), and reset-tilt (Ctrl+I).
void __cdecl WorldEditor_UpdateSelectionHotkeys(void) {
    int layerIdx;

    for (int key = 0x30; key <= 0x39; key++) {
        if (CInputMapper_WasKeyPressed((uint8_t)key, 1) != 0) {
            if (CInputMapper_IsKeyDown(0x11, 1) != 0) {
                layerIdx = 0;
                CEditorPlacedObject *pObj = NULL;
                do {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                } while (layerIdx < 6);

                while (pObj != NULL) {
                    uint32_t groupMask = (uint32_t)(int32_t)g_GroupSelectionMasks_558e80[key];
                    uint32_t flags = pObj->m_uEditorFlags & ~groupMask;
                    pObj->m_uEditorFlags = flags;
                    if ((flags & 1) != 0) {
                        pObj->m_uEditorFlags = flags | groupMask;
                    }
                    pObj = pObj->m_pNext;
                    if (pObj == NULL) {
                        layerIdx++;
                        while (layerIdx < 6) {
                            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                                break;
                            }
                            layerIdx++;
                        }
                    }
                }
            } else {
                layerIdx = 0;
                CEditorPlacedObject *pObj = NULL;
                do {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                } while (layerIdx < 6);

                while (pObj != NULL) {
                    uint32_t flags = pObj->m_uEditorFlags & 0xfffc;
                    pObj->m_uEditorFlags = flags;
                    uint32_t groupMask = (uint32_t)(int32_t)g_GroupSelectionMasks_558e80[key];
                    if ((flags & groupMask) != 0) {
                        pObj->m_uEditorFlags = flags | 1;
                    }
                    pObj = pObj->m_pNext;
                    if (pObj == NULL) {
                        layerIdx++;
                        while (layerIdx < 6) {
                            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                                break;
                            }
                            layerIdx++;
                        }
                    }
                }
            }
        }
    }

    if (CInputMapper_WasKeyPressed(0x48, 1) != 0 && CInputMapper_IsKeyDown(0x11, 1) != 0) {
        int iterLayer;
        for (CEditorPlacedObject *pObj = WorldEditor_GetFirstObjectInLayers(1, &iterLayer);
             pObj != NULL;
             pObj = WorldEditor_GetNextObjectInLayers(1, &iterLayer, pObj)) {
            uint32_t flags = pObj->m_uEditorFlags & 0xfffe;
            pObj->m_uEditorFlags = flags;
            if (pObj->m_nModelTypeIndex == g_WE_SelRecord_58a024) {
                pObj->m_uEditorFlags = flags | 1;
            }
        }
    }

    if (CInputMapper_WasKeyPressed(0x1b, 1) != 0) {
        int iterLayer;
        for (CEditorPlacedObject *pObj = WorldEditor_GetFirstObjectInLayers(1, &iterLayer);
             pObj != NULL;
             pObj = WorldEditor_GetNextObjectInLayers(1, &iterLayer, pObj)) {
            pObj->m_uEditorFlags &= 0xfffe;
        }
    }

    if (CInputMapper_IsKeyDown(0x11, 1) == 0) {
        if (CInputMapper_WasKeyPressed(0x57, 1) != 0) {
            layerIdx = 0;
            CEditorPlacedObject *pObj = NULL;
            do {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            } while (layerIdx < 6);

            while (pObj != NULL) {
                pObj->m_uEditorFlags |= 1;
                pObj = pObj->m_pNext;
                if (pObj == NULL) {
                    layerIdx++;
                    while (layerIdx < 6) {
                        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                            break;
                        }
                        layerIdx++;
                    }
                }
            }
        }

        if (CInputMapper_WasKeyPressed(0x59, 1) != 0) {
            layerIdx = 0;
            CEditorPlacedObject *pObj = NULL;
            do {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            } while (layerIdx < 6);

            while (pObj != NULL) {
                if ((pObj->m_uEditorFlags & 1) != 0) {
                    if (g_WE_SnapGround_58a0b4 != 0) {
                        pObj->m_vPos[1] = g_DefaultWeatherCamY_589a84;
                    } else {
                        pObj->m_vPos[1] = 0.0f;
                    }
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                }
                pObj = pObj->m_pNext;
                if (pObj == NULL) {
                    layerIdx++;
                    while (layerIdx < 6) {
                        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                            break;
                        }
                        layerIdx++;
                    }
                }
            }
        }
    } else {
        if (CInputMapper_WasKeyPressed(0x49, 1) != 0) {
            layerIdx = 0;
            CEditorPlacedObject *pObj = NULL;
            do {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            } while (layerIdx < 6);

            for (; pObj != NULL; pObj = WorldEditor_GetNextObjectInLayers(1, &layerIdx, pObj)) {
                if ((pObj->m_uEditorFlags & 1) != 0) {
                    pObj->m_vRot[2] = 0.0f;
                    pObj->m_vRot[0] = 0.0f;
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                }
            }
        }
    }
}
RE_REPLACE_SIG(0x00455ce0, WorldEditor_UpdateSelectionHotkeys, "src/game/world_editor.cpp", "83ec085355");

// 0x00456100: __fastcall(float *pDeltaPos, int bCommit), RET 0. Applies grid-snapped translation delta to all selected objects.
void __fastcall WorldEditor_ApplyTranslationToSelected(float *pDeltaPos, int bCommit) {
    int bRebuildNav = 0;

    // 127i-28 x87 fixes below (asm THIS session, 0x00456100 body):
    // - the snap gate is FCOMP dword [0x0053c084] / FNSTSW / TEST AH,0x40 + JNZ
    //   (0x00456122..2d and 0x00456154..5f): C3 -> skip when the step EQUALS 0.0
    //   OR IS UNORDERED (a NaN step skips; C's != would enter);
    // - the divide/multiply chain runs on the x87 stack at 80-bit and converts
    //   through __ftol (CALL 0x005283d0 at 0x00456138/0x0045616a: truncating,
    //   FISTP qword + low dword = WRAPS once the quotient leaves int32; the old
    //   (int) cast saturated to 0x80000000) and stores with FSTP dword
    //   (0x0045614b/0x0045617d);
    // - the per-object sums are FLD dword; FADD dword; FSTP dword (0x004561b5..
    //   0x004561d8): one rounding at the store, not two float ops (the repro
    //   00456100 seed-driven case is a cancellation sum where float rounding
    //   flips the stored dword: object+0x14 = 0x10055bec orig 06200000 new
    //   86500000);
    // - the commit path copies the three stack dwords with MOV (0x004561de..f1),
    //   a bit copy (no sNaN quieting).
    if (g_bGridSnapEnabled_58a08c != 0) {
        if (!x87_c3((ld)g_fGridSnapX_58af68, (ld)g_fConstZero_53c084)) {  // 0x0045611c..2d
            int n = x87_ftol((ld)pDeltaPos[0] / (ld)g_fGridSnapX_58af68); // 0x0045612f..3c
            pDeltaPos[0] = (float)((ld)n * (ld)g_fGridSnapX_58af68);      // 0x00456141..4b
        }
        if (!x87_c3((ld)g_fGridSnapZ_58af6c, (ld)g_fConstZero_53c084)) {  // 0x0045614e..5f
            int n = x87_ftol((ld)pDeltaPos[2] / (ld)g_fGridSnapZ_58af6c); // 0x00456161..6f
            pDeltaPos[2] = (float)((ld)n * (ld)g_fGridSnapZ_58af6c);      // 0x00456173..7d
        }
    }

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        if ((pObj->m_uEditorFlags & 1) != 0) {
            float newPos[3];   // the FSTP-dword stack temps at [ESP+0x1c/0x20/0x24]
            // 0x004561b5..d8: each sum = FLD dword, FADD dword (80-bit),
            // FSTP dword (one rounding). Operand order as in the asm.
            newPos[0] = (float)((ld)pDeltaPos[0] + (ld)pObj->m_vPos[0]);  // FLD [EBP]; FADD [ESI+0x14]
            newPos[1] = (float)((ld)pObj->m_vPos[1] + (ld)pDeltaPos[1]);  // FLD [ESI+0x18]; FADD [EBP+4]
            newPos[2] = (float)((ld)pObj->m_vPos[2] + (ld)pDeltaPos[2]);  // FLD [ESI+0x1c]; FADD [EBP+8]

            if (bCommit != 0) {
                // 0x004561de..f1: MOV of the three stack dwords into [ESI+0x14..] -
                // a bit copy (float assignment would quiet an sNaN; the asm does not).
                // memcpy, not a uint32_t pun (strict aliasing stays on in build.ps1).
                memcpy(&pObj->m_vPos[0], &newPos[0], 4);
                memcpy(&pObj->m_vPos[1], &newPos[1], 4);
                memcpy(&pObj->m_vPos[2], &newPos[2], 4);
                Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                if (pObj->m_nLayerIndex == 1) {
                    bRebuildNav = 1;
                }
            } else {
                Euler_NonUniformScaleZXY(newPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
            }
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    if (bRebuildNav != 0) {
        WorldNav_BuildAllPairsShortestPaths();
    }
}
RE_REPLACE_SIG(0x00456100, WorldEditor_ApplyTranslationToSelected, "src/game/world_editor.cpp", "83ec18a18c");

// 0x00456280: __fastcall(float *pDeltaRot, int bCommit), RET 0. Applies angle-snapped rotation delta to all selected objects (in-place or around group centroid).
void __fastcall WorldEditor_ApplyRotationToSelected(float *pDeltaRot, int bCommit) {
    int bRebuildNav = 0;

    // x87 fixes THIS session (asm of 0x00456280): the snap gate is FCOMP dword
    // [0x0053c084] / FNSTSW / TEST AH,0x40 + JNZ (004562ab-004562b6): C3 -> skip
    // when the step EQUALS 0.0 OR IS UNORDERED (a NaN step skips; C's != would
    // enter). Each component runs FDIV; CALL __ftol 0x005283d0 (004562c0/2de/2fd:
    // FISTP qword + low dword = WRAPS once the quotient leaves int32; the old
    // (int) cast produced 0x80000000 there) then FILD, FMUL in 80-bit and FSTP
    // dword back into the delta (004562d6/2f4/310). Same 127i-28 pattern the
    // 0x00456100 body above already carries.
    if (g_bAngleSnapEnabled_58be3c != 0 && !x87_c3((ld)g_fAngleSnapRadians_58a064, (ld)g_fConstZero_53c084)) { // 004562a5-2b6
        int nx = x87_ftol((ld)pDeltaRot[0] / (ld)g_fAngleSnapRadians_58a064); // 004562b8-c0
        pDeltaRot[0] = (float)((ld)nx * (ld)g_fAngleSnapRadians_58a064);      // 004562cc-d6
        int ny = x87_ftol((ld)pDeltaRot[1] / (ld)g_fAngleSnapRadians_58a064); // 004562c5-de
        pDeltaRot[1] = (float)((ld)ny * (ld)g_fAngleSnapRadians_58a064);      // 004562e6-f4
        int nz = x87_ftol((ld)pDeltaRot[2] / (ld)g_fAngleSnapRadians_58a064); // 004562e3-fd
        pDeltaRot[2] = (float)((ld)nz * (ld)g_fAngleSnapRadians_58a064);      // 00456302-10
    }

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        if ((pObj->m_uEditorFlags & 1) != 0) {
            if (g_bTransformInPlace_58be18 != 0) {
                float newRot[3];
                newRot[0] = pDeltaRot[0] + pObj->m_vRot[0];
                newRot[1] = pDeltaRot[1] + pObj->m_vRot[1];
                newRot[2] = pDeltaRot[2] + pObj->m_vRot[2];

                if (bCommit != 0) {
                    pObj->m_vRot[0] = newRot[0];
                    pObj->m_vRot[1] = newRot[1];
                    pObj->m_vRot[2] = newRot[2];
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                } else {
                    Euler_NonUniformScaleZXY(pObj->m_vPos, newRot, pObj->m_vScale, pObj->m_modelMatrix);
                }
            } else {
                float relPos[3];
                float zeroPos[3];
                float unitScale[3];
                float matGroupRot[16];
                float matObjLocal[16];

                unitScale[0] = 1.0f;
                unitScale[1] = g_fConstOne_53c0a4;
                unitScale[2] = g_fConstOne_53c0a4;
                zeroPos[0] = g_fConstZero_53c084;
                zeroPos[1] = g_fConstZero_53c084;
                zeroPos[2] = g_fConstZero_53c084;

                relPos[0] = pObj->m_vPos[0] - g_WE_Centroid_58a058[0];
                relPos[1] = pObj->m_vPos[1] - g_fSelectionCentroidY_58a05c;
                relPos[2] = pObj->m_vPos[2] - g_fSelectionCentroidZ_58a060;

                Euler_NonUniformScaleZXY(zeroPos, pObj->m_vRot, pObj->m_vScale, matObjLocal);
                Euler_TranslatedScaleZXY(relPos, pDeltaRot, unitScale, matGroupRot);
                Mat4_MulAffine(matObjLocal, matGroupRot, pObj->m_modelMatrix);

                pObj->m_matTranslationX = g_WE_Centroid_58a058[0] + pObj->m_matTranslationX;
                pObj->m_matTranslationY = g_fSelectionCentroidY_58a05c + pObj->m_matTranslationY;
                pObj->m_matTranslationZ = g_fSelectionCentroidZ_58a060 + pObj->m_matTranslationZ;

                if (bCommit != 0) {
                    pObj->m_vPos[0] = pObj->m_matTranslationX;
                    pObj->m_vPos[1] = pObj->m_matTranslationY;
                    pObj->m_vPos[2] = pObj->m_matTranslationZ;
                    pObj->m_vRot[0] = pDeltaRot[0] + pObj->m_vRot[0];
                    pObj->m_vRot[1] = pDeltaRot[1] + pObj->m_vRot[1];
                    pObj->m_vRot[2] = pDeltaRot[2] + pObj->m_vRot[2];
                    FastMath_NormalizeAngleRadians(&pObj->m_vRot[0]);
                    FastMath_NormalizeAngleRadians(&pObj->m_vRot[1]);
                    FastMath_NormalizeAngleRadians(&pObj->m_vRot[2]);
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                    if (pObj->m_nLayerIndex == 1) {
                        bRebuildNav = 1;
                    }
                }
            }
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    if (bRebuildNav != 0) {
        WorldNav_BuildAllPairsShortestPaths();
    }
}
RE_REPLACE_SIG(0x00456280, WorldEditor_ApplyRotationToSelected, "src/game/world_editor.cpp", "81ecc00000");

// 0x004565b0: __fastcall(float *pScaleFactor, int bCommit), RET 0. Applies scale multiplier to all selected objects (in-place or relative to group centroid).
void __fastcall WorldEditor_ApplyScaleToSelected(float *pScaleFactor, int bCommit) {
    int bRebuildNav = 0;

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        if ((pObj->m_uEditorFlags & 1) != 0) {
            if (g_bTransformInPlace_58be18 != 0) {
                float newScale[3];
                newScale[0] = pScaleFactor[0] * pObj->m_vScale[0];
                newScale[1] = pObj->m_vScale[1] * pScaleFactor[1];
                newScale[2] = pObj->m_vScale[2] * pScaleFactor[2];

                if (bCommit != 0) {
                    pObj->m_vScale[0] = newScale[0];
                    pObj->m_vScale[1] = newScale[1];
                    pObj->m_vScale[2] = newScale[2];
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                } else {
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, newScale, pObj->m_modelMatrix);
                }
            } else {
                float zeroPos[3];
                float relPos[3];
                float zeroRot[3];
                float matGroupScale[16];
                float matObjLocal[16];

                zeroRot[0] = 0.0f;
                zeroRot[1] = g_fConstZero_53c084;
                zeroRot[2] = g_fConstZero_53c084;
                zeroPos[0] = g_fConstZero_53c084;
                zeroPos[1] = g_fConstZero_53c084;
                zeroPos[2] = g_fConstZero_53c084;

                relPos[0] = pObj->m_vPos[0] - g_WE_Centroid_58a058[0];
                relPos[1] = pObj->m_vPos[1] - g_fSelectionCentroidY_58a05c;
                relPos[2] = pObj->m_vPos[2] - g_fSelectionCentroidZ_58a060;

                Euler_NonUniformScaleZXY(zeroPos, pObj->m_vRot, pObj->m_vScale, matObjLocal);
                Euler_TranslatedScaleZXY(relPos, zeroRot, pScaleFactor, matGroupScale);
                Mat4_MulAffine(matObjLocal, matGroupScale, pObj->m_modelMatrix);

                pObj->m_matTranslationX = g_WE_Centroid_58a058[0] + pObj->m_matTranslationX;
                pObj->m_matTranslationY = g_fSelectionCentroidY_58a05c + pObj->m_matTranslationY;
                pObj->m_matTranslationZ = g_fSelectionCentroidZ_58a060 + pObj->m_matTranslationZ;

                if (bCommit != 0) {
                    pObj->m_vPos[0] = pObj->m_matTranslationX;
                    pObj->m_vPos[1] = pObj->m_matTranslationY;
                    pObj->m_vPos[2] = pObj->m_matTranslationZ;
                    pObj->m_vScale[0] = pScaleFactor[0] * pObj->m_vScale[0];
                    pObj->m_vScale[1] = pScaleFactor[1] * pObj->m_vScale[1];
                    pObj->m_vScale[2] = pScaleFactor[2] * pObj->m_vScale[2];
                    Euler_NonUniformScaleZXY(pObj->m_vPos, pObj->m_vRot, pObj->m_vScale, pObj->m_modelMatrix);
                    CEditorPlacedObject_RebuildWorldCollisionAndTerrain(pObj);
                    if (pObj->m_nLayerIndex == 1) {
                        bRebuildNav = 1;
                    }
                }
            }
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    if (bRebuildNav != 0) {
        WorldNav_BuildAllPairsShortestPaths();
    }
}
RE_REPLACE_SIG(0x004565b0, WorldEditor_ApplyScaleToSelected, "src/game/world_editor.cpp", "81ecbc0000");

// 0x00456840: __cdecl(void), RET 0. Renders the bottom-right 6-layer control panel (active layer, visibility, and lock icons).
void __cdecl WorldEditor_RenderLayerControlPanel(void) {
    int xCol0 = g_WE_ScreenW_58beb4 - 0x31;
    int xCol1 = xCol0 + 0x10;
    int xCol2 = xCol0 + 0x20;
    int yRow = g_nScreenHeight_58af54 - 0x60;

    for (int layerIdx = 0; layerIdx < 6; layerIdx++) {
        int sprIdx0 = g_anLayerIconBaseIndices_54a098[layerIdx] + (g_nActiveLayer_58a02c != layerIdx ? 1 : 0);
        (*(BlitSprite2DFn *)&g_DrawSprite)(xCol0, yRow, g_SpriteBase + sprIdx0 * 0x1c, g_ScreenClipRect_5b3f98, 1);

        int sprIdx1 = 0x54 + (g_aEditorLayers_58ad74[layerIdx].m_bVisible == 0 ? 1 : 0);
        (*(BlitSprite2DFn *)&g_DrawSprite)(xCol1, yRow, g_SpriteBase + sprIdx1 * 0x1c, g_ScreenClipRect_5b3f98, 1);

        int sprIdx2 = 0x56 + (g_aEditorLayers_58ad74[layerIdx].m_bEditable == 0 ? 1 : 0);
        (*(BlitSprite2DFn *)&g_DrawSprite)(xCol2, yRow, g_SpriteBase + sprIdx2 * 0x1c, g_ScreenClipRect_5b3f98, 1);

        yRow += 0x10;
    }
}
RE_REPLACE_SIG(0x00456840, WorldEditor_RenderLayerControlPanel, "src/game/world_editor.cpp", "83ec0c8b0d");

// 0x00456930: __cdecl(void), RET 0. Handles mouse clicks in the bottom-right 6-layer control panel.
void __cdecl WorldEditor_HandleLayerControlPanelClick(void) {
    int panelTop = g_nScreenHeight_58af54 - 0x60;
    int panelLeft = g_WE_ScreenW_58beb4 - 0x31;

    if (g_CursorX_5b7874 < panelLeft || g_CursorY_5b7878 < panelTop || g_CursorY_5b7878 >= panelTop + 0x60) {
        return;
    }

    Cursor_SetActiveCursor(1);
    g_WE_Abort_58a014 = 1;

    if (CInputMapper_WasKeyPressed(1, 1) == 0) {
        return;
    }

    int row = (g_CursorY_5b7878 - panelTop) / 16;
    int col = (g_CursorX_5b7874 - panelLeft) / 16;

    if (col == 0) {
        if (CInputMapper_IsKeyDown(0x11, 1) != 0) {
            WorldEditor_MoveOrCopySelectedToLayer(row, 0);
            g_pLastClickedObject_58a078 = NULL;
            return;
        }
        if (CInputMapper_IsKeyDown(0x10, 1) != 0) {
            WorldEditor_MoveOrCopySelectedToLayer(row, 1);
            g_pLastClickedObject_58a078 = NULL;
            return;
        }
        g_nActiveLayer_58a02c = row;
    } else if (col == 1) {
        g_aEditorLayers_58ad74[row].m_bVisible ^= 1;
        int layerIdx = 0;
        CEditorPlacedObject *pObj = NULL;
        do {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 4) != 0) {
                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                break;
            }
            layerIdx++;
        } while (layerIdx < 6);

        while (pObj != NULL) {
            pObj->m_uEditorFlags &= 0xfffe;
            pObj = pObj->m_pNext;
            if (pObj == NULL) {
                layerIdx++;
                while (layerIdx < 6) {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 4) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                }
            }
        }
    } else if (col == 2) {
        g_aEditorLayers_58ad74[row].m_bEditable ^= 1;
        int layerIdx = 0;
        CEditorPlacedObject *pObj = NULL;
        do {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 3) != 0) {
                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                break;
            }
            layerIdx++;
        } while (layerIdx < 6);

        while (pObj != NULL) {
            pObj->m_uEditorFlags &= 0xfffe;
            pObj = pObj->m_pNext;
            if (pObj == NULL) {
                layerIdx++;
                while (layerIdx < 6) {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 3) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                }
            }
        }
    }

    g_pLastClickedObject_58a078 = NULL;
}
RE_REPLACE_SIG(0x00456930, WorldEditor_HandleLayerControlPanelClick, "src/game/world_editor.cpp", "a154af5800");

// 0x00456b60: __cdecl(void), RET 0. Cancels an active transform drag and restores selected objects to their pre-drag transforms.
void __cdecl WorldEditor_CancelActiveTransformDrag(void) {
    if (g_bTransformDragActive_58ad58 != 0) {
        switch (g_nActiveEditorTool_589c98) {
        case 2:
        case 3:
            g_vTransformDragDelta_58a0a0[0] = 0.0f;
            g_vTransformDragDelta_58a0a0[1] = 0.0f;
            g_vTransformDragDelta_58a0a0[2] = 0.0f;
            WorldEditor_ApplyTranslationToSelected(g_vTransformDragDelta_58a0a0, 1);
            g_bTransformDragActive_58ad58 = 0;
            return;
        case 4:
        case 5:
        case 6:
            g_vTransformDragDelta_58a0a0[0] = 0.0f;
            g_vTransformDragDelta_58a0a0[1] = 0.0f;
            g_vTransformDragDelta_58a0a0[2] = 0.0f;
            WorldEditor_ApplyRotationToSelected(g_vTransformDragDelta_58a0a0, 1);
            g_bTransformDragActive_58ad58 = 0;
            return;
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
            g_vTransformDragDelta_58a0a0[0] = 1.0f;
            g_vTransformDragDelta_58a0a0[1] = 1.0f;
            g_vTransformDragDelta_58a0a0[2] = 1.0f;
            WorldEditor_ApplyScaleToSelected(g_vTransformDragDelta_58a0a0, 1);
            break;
        default:
            break;
        }
        g_bTransformDragActive_58ad58 = 0;
    }
}
RE_REPLACE_SIG(0x00456b60, WorldEditor_CancelActiveTransformDrag, "src/game/world_editor.cpp", "a158ad5800");

// 0x00456c60: __cdecl(void), RET 0. Handles mouse clicks on the top-left 12-tool icon bar and bottom-left Color and Model buttons.
void __cdecl WorldEditor_HandleToolbarAndButtonClicks(void) {
    int mouseX = g_CursorX_5b7874;
    int mouseY = g_CursorY_5b7878;

    if (mouseX < 0x10 && mouseY >= 0 && mouseY < 0xc0) {
        Cursor_SetActiveCursor(1);
        g_WE_Abort_58a014 = 1;
        if (CInputMapper_WasKeyPressed(1, 1) == 0) {
            return;
        }

        int newTool = g_CursorY_5b7878 / 16;
        if (newTool != g_nActiveEditorTool_589c98) {
            if (g_bTransformDragActive_58ad58 != 0) {
                switch (g_nActiveEditorTool_589c98) {
                case 2:
                case 3:
                    g_vTransformDragDelta_58a0a0[0] = 0.0f;
                    g_vTransformDragDelta_58a0a0[1] = 0.0f;
                    g_vTransformDragDelta_58a0a0[2] = 0.0f;
                    WorldEditor_ApplyTranslationToSelected(g_vTransformDragDelta_58a0a0, 1);
                    break;
                case 4:
                case 5:
                case 6:
                    g_vTransformDragDelta_58a0a0[0] = 0.0f;
                    g_vTransformDragDelta_58a0a0[1] = 0.0f;
                    g_vTransformDragDelta_58a0a0[2] = 0.0f;
                    WorldEditor_ApplyRotationToSelected(g_vTransformDragDelta_58a0a0, 1);
                    break;
                case 7:
                case 8:
                case 9:
                case 10:
                case 11:
                    g_vTransformDragDelta_58a0a0[0] = 1.0f;
                    g_vTransformDragDelta_58a0a0[1] = 1.0f;
                    g_vTransformDragDelta_58a0a0[2] = 1.0f;
                    WorldEditor_ApplyScaleToSelected(g_vTransformDragDelta_58a0a0, 1);
                    break;
                default:
                    break;
                }
                g_bTransformDragActive_58ad58 = 0;
            }

            g_nActiveEditorTool_589c98 = newTool;
            g_bIsRubberBandSelecting_589c60 = 0;

            int layerIdx = 0;
            CEditorPlacedObject *pObj = NULL;
            do {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            } while (layerIdx < 6);

            while (pObj != NULL) {
                pObj->m_uEditorFlags &= 0xfffd;
                pObj = pObj->m_pNext;
                if (pObj == NULL) {
                    layerIdx++;
                    while (layerIdx < 6) {
                        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                            break;
                        }
                        layerIdx++;
                    }
                }
            }

            g_bSingleObjectInspected_589e38 = 0;
            g_pLastClickedObject_58a078 = NULL;

            if (g_nActiveEditorTool_589c98 == 0) {
                layerIdx = 0;
                pObj = NULL;
                do {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                } while (layerIdx < 6);

                while (pObj != NULL) {
                    pObj->m_uEditorFlags &= 0xfffe;
                    pObj = pObj->m_pNext;
                    if (pObj == NULL) {
                        layerIdx++;
                        while (layerIdx < 6) {
                            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                                break;
                            }
                            layerIdx++;
                        }
                    }
                }
            }
        }
        g_pLastClickedObject_58a078 = NULL;
        return;
    }

    int screenH = g_nScreenHeight_58af54;
    if (mouseX < 0x40 && mouseY >= screenH - 0x1d && mouseY < screenH - 0x0e) {
        Cursor_SetActiveCursor(1);
        g_WE_Abort_58a014 = 1;
        if (CInputMapper_WasKeyPressed(1, 1) != 0) {
            CEditorListBoxModal_Open(&g_EditorListBoxModal_589ca8, g_apszColorNames_549fe8, g_WE_SelTeam_58a0b8, g_szSelectColor_54a4a4, 0x1e, g_nScreenHeight_58af54 - 0x78, 0x0c, 8, 1);
            g_pLastClickedObject_58a078 = NULL;
        }
        return;
    }

    if (mouseX < 0x7c && mouseY >= screenH - 0x0e && mouseY < screenH + 1) {
        Cursor_SetActiveCursor(1);
        g_WE_Abort_58a014 = 1;
        if (CInputMapper_WasKeyPressed(1, 1) != 0) {
            CEditorListBoxModal_Open(&g_EditorListBoxModal_589ca8, g_apszModelNames_58bc80, g_WE_SelRecord_58a024, g_szSelectModel_54a494, 0x1e, g_nScreenHeight_58af54 - 0xd8, 0x0f, 0x10, 0);
            g_pLastClickedObject_58a078 = NULL;
        }
    }
}
RE_REPLACE_SIG(0x00456c60, WorldEditor_HandleToolbarAndButtonClicks, "src/game/world_editor.cpp", "8b1574785b");

// 0x00456fb0: __fastcall(CEditorListBoxModal *self), RET 0. Renders the modal list-box background, border, centered title, and visible item rows.
void __fastcall CEditorListBoxModal_Render(CEditorListBoxModal *self) {
    Draw2D_FillRect(self->m_nX + 1, self->m_nY + 1, self->m_nWidth - 2, self->m_nHeight - 2, g_uAlertColorLo_576958, g_ScreenClipRect_5b3f98);
    Draw2D_OutlineRect(self->m_nX, self->m_nY, self->m_nWidth, self->m_nHeight, g_uColor4_576959, g_ScreenClipRect_5b3f98);

    int titleW = CBitmapFont_MeasureStringWidth(4, self->m_pszTitle);
    g_pfnDrawText_5b3fb0(4, g_uColor4_576959, self->m_nX + self->m_nWidth / 2 - titleW / 2, self->m_nY + 2, self->m_pszTitle, g_ScreenClipRect_5b3f98);

    int row = 0;
    if (self->m_nVisibleRows > 0) {
        int yOffset = 0;
        do {
            int itemIdx = self->m_nScrollTopIndex + row;
            if (itemIdx >= self->m_nTotalItems) {
                break;
            }
            uint8_t color = (itemIdx == self->m_nSelectedIndex) ? g_uColor5_57695f : g_uColor_57695c;
            g_pfnDrawText_5b3fb0(4, color, self->m_nX + 2, self->m_nY + 0x10 + yOffset, self->m_ppItems[itemIdx], g_ScreenClipRect_5b3f98);
            row++;
            yOffset += 10;
        } while (row < self->m_nVisibleRows);
    }
}
RE_REPLACE_SIG(0x00456fb0, CEditorListBoxModal_Render, "src/game/world_editor.cpp", "a058695700");

// 0x004570a0: __fastcall(CEditorListBoxModal *self), RET 0. Handles keyboard navigation and mouse hover/scroll/click in CEditorListBoxModal.
void __fastcall CEditorListBoxModal_UpdateInput(CEditorListBoxModal *self) {
    Cursor_SetActiveCursor(1);

    if (g_nBufferedKeysCount_589cec > 0) {
        for (int i = 0; i < g_nBufferedKeysCount_589cec; i++) {
            int key = g_anBufferedKeys_589cf0[i];
            switch (key) {
            case 0x121: {
                int visRows = self->m_nVisibleRows;
                int sel = self->m_nSelectedIndex - visRows;
                self->m_nSelectedIndex = sel;
                if (sel < 0) {
                    self->m_nSelectedIndex = 0;
                }
                int top = self->m_nSelectedIndex - visRows / 2;
                self->m_nScrollTopIndex = top;
                if (top + visRows >= self->m_nTotalItems) {
                    self->m_nScrollTopIndex = self->m_nTotalItems - visRows;
                }
                if (self->m_nScrollTopIndex < 0) {
                    self->m_nScrollTopIndex = 0;
                }
                break;
            }
            case 0x122: {
                int visRows = self->m_nVisibleRows;
                int total = self->m_nTotalItems;
                int sel = self->m_nSelectedIndex + visRows;
                self->m_nSelectedIndex = sel;
                if (sel > total - 1) {
                    self->m_nSelectedIndex = total - 1;
                }
                int top = self->m_nSelectedIndex - visRows / 2;
                self->m_nScrollTopIndex = top;
                if (top + visRows >= total) {
                    self->m_nScrollTopIndex = total - visRows;
                }
                if (self->m_nScrollTopIndex < 0) {
                    self->m_nScrollTopIndex = 0;
                }
                break;
            }
            case 0x123: {
                int visRows = self->m_nVisibleRows;
                int total = self->m_nTotalItems;
                int sel = total - 1;
                int top = sel - visRows / 2;
                self->m_nSelectedIndex = sel;
                self->m_nScrollTopIndex = top;
                if (top + visRows >= total) {
                    self->m_nScrollTopIndex = total - visRows;
                }
                if (self->m_nScrollTopIndex < 0) {
                    self->m_nScrollTopIndex = 0;
                }
                break;
            }
            case 0x124: {
                int visRows = self->m_nVisibleRows;
                int total = self->m_nTotalItems;
                self->m_nSelectedIndex = 0;
                int top = -(visRows / 2);
                self->m_nScrollTopIndex = top;
                if (top + visRows >= total) {
                    self->m_nScrollTopIndex = total - visRows;
                }
                if (self->m_nScrollTopIndex < 0) {
                    self->m_nScrollTopIndex = 0;
                }
                break;
            }
            case 0x126: {
                int sel = self->m_nSelectedIndex;
                if (sel != 0) {
                    int visRows = self->m_nVisibleRows;
                    sel--;
                    self->m_nSelectedIndex = sel;
                    int top = sel - visRows / 2;
                    self->m_nScrollTopIndex = top;
                    if (top + visRows >= self->m_nTotalItems) {
                        self->m_nScrollTopIndex = self->m_nTotalItems - visRows;
                    }
                    if (self->m_nScrollTopIndex < 0) {
                        self->m_nScrollTopIndex = 0;
                    }
                }
                break;
            }
            case 0x128: {
                int sel = self->m_nSelectedIndex + 1;
                if (self->m_ppItems[sel] != NULL) {
                    int visRows = self->m_nVisibleRows;
                    self->m_nSelectedIndex = sel;
                    int total = self->m_nTotalItems;
                    int top = sel - visRows / 2;
                    self->m_nScrollTopIndex = top;
                    if (top + visRows >= total) {
                        self->m_nScrollTopIndex = total - visRows;
                    }
                    if (self->m_nScrollTopIndex < 0) {
                        self->m_nScrollTopIndex = 0;
                    }
                }
                break;
            }
            default:
                break;
            }
        }
    }

    g_nBufferedKeysCount_589cec = 0;

    if (CInputMapper_WasKeyPressed(0x0d, 1) != 0) {
        CEditorListBoxModal_ConfirmSelection(self);
    }

    if (CInputMapper_WasKeyPressed(0x1b, 1) != 0) {
        self->m_bIsOpen = 0;
        g_bModalDialogActive_589ce8 = 0;
        g_pLastClickedObject_58a078 = NULL;
    }

    if (CInputMapper_WasKeyPressed(0x02, 1) != 0) {
        self->m_bIsOpen = 0;
        g_bModalDialogActive_589ce8 = 0;
        g_pLastClickedObject_58a078 = NULL;
    }

    int mouseX = g_CursorX_5b7874;
    int mouseY = g_CursorY_5b7878;
    int boxX = self->m_nX;
    int boxY = self->m_nY;
    int visRows = self->m_nVisibleRows;

    if (mouseX >= boxX &&
        mouseY >= boxY + 0x10 &&
        mouseX < boxX + self->m_nWidth &&
        mouseY < boxY + 0x10 + visRows * 10) {
        int relRow = (mouseY - boxY - 0x10) / 10;
        if ((g_uEditorFrameCounter_589c88 & 7) == 0) {
            if (relRow == 0 && self->m_nScrollTopIndex != 0) {
                self->m_nScrollTopIndex--;
            }
            if (relRow == visRows - 1 && self->m_nScrollTopIndex + visRows < self->m_nTotalItems) {
                self->m_nScrollTopIndex++;
            }
        }

        int sel = self->m_nScrollTopIndex + relRow;
        self->m_nSelectedIndex = sel;
        if (sel >= self->m_nTotalItems) {
            self->m_nSelectedIndex = self->m_nTotalItems - 1;
        }

        if (CInputMapper_WasKeyPressed(0x01, 1) != 0) {
            CEditorListBoxModal_ConfirmSelection(self);
        }
    }
}
RE_REPLACE_SIG(0x004570a0, CEditorListBoxModal_UpdateInput, "src/game/world_editor.cpp", "83ec085355");

// 0x00457390: __fastcall(CEditorListBoxModal *self), RET 0. Confirms list-box selection (model or color) and applies it to selected objects.
void __fastcall CEditorListBoxModal_ConfirmSelection(CEditorListBoxModal *self) {
    if (self->m_nDialogType == 0) {
        g_WE_SelRecord_58a024 = self->m_nSelectedIndex;
        int layerIdx = 0;
        CEditorPlacedObject *pObj = NULL;
        do {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                break;
            }
            layerIdx++;
        } while (layerIdx < 6);

        while (pObj != NULL) {
            if ((pObj->m_uEditorFlags & 1) != 0) {
                CEditorModelDescriptor *pDesc = &g_aEditorModelDescriptors_58a0d8[g_WE_SelRecord_58a024];
                void **ppTable = pDesc->m_ppLoadedModelTable;
                if (ppTable != NULL && ppTable[pDesc->m_nUnitSlotIndex] == NULL) {
                    if (pDesc->m_pszModelFile != NULL) {
                        LoadModel(pDesc->m_pszModelFile, pDesc->m_nUnitSlotIndex, ppTable, pDesc->m_nLoadArg1, pDesc->m_nLoadArg2, pDesc->m_nLoadArg3, pDesc->m_nLoadArg4);
                    } else {
                        Stratosphere_FatalErrorBox(g_StrUnableToLoadUnit_54229c, pDesc->m_nUnitSlotIndex);
                    }
                }
                void **ppModelPtr = &pDesc->m_pDefaultModel;
                if (pDesc->m_ppLoadedModelTable != NULL) {
                    ppModelPtr = &pDesc->m_ppLoadedModelTable[pDesc->m_nUnitSlotIndex];
                }
                pObj->m_pModelData = *ppModelPtr;
                pObj->m_nModelTypeIndex = g_WE_SelRecord_58a024;
            }

            pObj = pObj->m_pNext;
            if (pObj == NULL) {
                layerIdx++;
                while (layerIdx < 6) {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                }
            }
        }
    } else if (self->m_nDialogType == 1) {
        g_WE_SelTeam_58a0b8 = self->m_nSelectedIndex;
        int layerIdx = 0;
        CEditorPlacedObject *pObj = NULL;
        do {
            if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                break;
            }
            layerIdx++;
        } while (layerIdx < 6);

        while (pObj != NULL) {
            if ((pObj->m_uEditorFlags & 1) != 0) {
                pObj->m_nColorIndex = g_WE_SelTeam_58a0b8;
            }
            pObj = pObj->m_pNext;
            if (pObj == NULL) {
                layerIdx++;
                while (layerIdx < 6) {
                    if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                        pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                        break;
                    }
                    layerIdx++;
                }
            }
        }
    }

    self->m_bIsOpen = 0;
    g_bModalDialogActive_589ce8 = 0;
    g_pLastClickedObject_58a078 = NULL;
}
RE_REPLACE_SIG(0x00457390, CEditorListBoxModal_ConfirmSelection, "src/game/world_editor.cpp", "5153555657");

// 0x00457540: __thiscall(CEditorListBoxModal *self, const char **ppItems, int nInitialIdx, const char *pszTitle, int nX, int nY, int nCols, int nRows, int nType), RET 0x20. Opens and initializes the list-box modal dialog.
void __attribute__((thiscall)) CEditorListBoxModal_Open(CEditorListBoxModal *self, const char **ppItems, int nInitialIdx, const char *pszTitle, int nX, int nY, int nCols, int nRows, int nType) {
    self->m_pszTitle = pszTitle;
    self->m_nY = nY;
    self->m_nX = nX;
    self->m_nCols = nCols;
    self->m_nWidth = nCols * 8 + 4;
    self->m_nDialogType = nType;
    self->m_nHeight = nRows * 10 + 0x16;
    self->m_bIsOpen = 1;

    int top = nInitialIdx - nRows / 2;
    self->m_nScrollTopIndex = top;
    self->m_ppItems = ppItems;
    self->m_nSelectedIndex = nInitialIdx;
    self->m_nVisibleRows = nRows;

    if (top + nRows >= self->m_nTotalItems) {
        self->m_nScrollTopIndex = self->m_nTotalItems - nRows;
    }
    if (self->m_nScrollTopIndex < 0) {
        self->m_nScrollTopIndex = 0;
    }

    self->m_nTotalItems = 0;
    if (ppItems[0] != NULL) {
        int count;
        do {
            count = self->m_nTotalItems + 1;
            self->m_nTotalItems = count;
        } while (ppItems[count] != NULL);
    }

    g_nBufferedKeysCount_589cec = 0;
    g_bModalDialogActive_589ce8 = 1;
    g_bIsRubberBandSelecting_589c60 = 0;
    g_bSingleObjectInspected_589e38 = 0;
    g_pLastClickedObject_58a078 = NULL;

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        pObj->m_uEditorFlags &= 0xfffd;
        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 2) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }
}
RE_REPLACE_SIG(0x00457540, CEditorListBoxModal_Open, "src/game/world_editor.cpp", "8b44240c8b");

// 0x00457670: __fastcall(uint32_t uAndMask, int nFilterMode), RET 0. Masks m_uEditorFlags with uAndMask on all objects in layers matching nFilterMode.
void __fastcall WorldEditor_MaskFlagsOnAllObjects(uint32_t uAndMask, int nFilterMode) {
    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, nFilterMode) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    while (pObj != NULL) {
        pObj->m_uEditorFlags &= uAndMask;
        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, nFilterMode) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }
}
RE_REPLACE_SIG(0x00457670, WorldEditor_MaskFlagsOnAllObjects, "src/game/world_editor.cpp", "5356578bfa");

// 0x004576e0: __fastcall(int bCommitSelection), RET 0. Selects or hover-marks objects inside the rubber-band screen box and populates inspector globals if 1 object is selected.
void __fastcall WorldEditor_SelectObjectsInScreenBox(int bCommitSelection) {
    uint32_t orMask = (bCommitSelection != 0) ? 1u : 2u;
    int hitCount = 0;

    int minX, maxX;
    if (g_WE_DragX0_58a0c0 < g_CursorX_5b7874) {
        minX = g_WE_DragX0_58a0c0;
        maxX = g_CursorX_5b7874;
    } else {
        maxX = g_WE_DragX0_58a0c0;
        minX = g_CursorX_5b7874;
    }

    int minY, maxY;
    if (g_WE_DragY0_58a0c4 < g_CursorY_5b7878) {
        minY = g_WE_DragY0_58a0c4;
        maxY = g_CursorY_5b7878;
    } else {
        maxY = g_WE_DragY0_58a0c4;
        minY = g_CursorY_5b7878;
    }

    if (g_BackBufferSurface_5fe234 != g_pBackBuffer_5fe230) {
        int left = g_ClipLeft_5b6d50;
        int scaleX = g_544e98;
        minX = (minX - left) / scaleX;
        maxX = (maxX - left) / scaleX;
        int top = g_ClipTop_5b6d54;
        int scaleY = g_544e9c;
        minY = (minY - top) / scaleY;
        maxY = (maxY - top) / scaleY;
    }

    int layerIdx = 0;
    CEditorPlacedObject *pObj = NULL;
    do {
        if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
            pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
            break;
        }
        layerIdx++;
    } while (layerIdx < 6);

    CEditorPlacedObject *pLastHit = NULL;
    while (pObj != NULL) {
        pObj->m_uEditorFlags &= 0xfffd;
        if (pObj->m_bIsOnScreen != 0 &&
            pObj->m_nScreenX >= minX && pObj->m_nScreenX <= maxX &&
            pObj->m_nScreenY >= minY && pObj->m_nScreenY <= maxY) {
            pObj->m_uEditorFlags |= orMask;
            hitCount++;
            pLastHit = pObj;
        }

        pObj = pObj->m_pNext;
        if (pObj == NULL) {
            layerIdx++;
            while (layerIdx < 6) {
                if (WorldEditor_DoesLayerMatchFilter(layerIdx, 1) != 0) {
                    pObj = g_aEditorLayers_58ad74[layerIdx].m_pActiveHead;
                    break;
                }
                layerIdx++;
            }
        }
    }

    if (hitCount == 1 && bCommitSelection != 0) {
        g_WE_SelRecord_58a024 = pLastHit->m_nModelTypeIndex;
        g_WE_SelTeam_58a0b8 = pLastHit->m_nColorIndex;
        g_nActiveLayer_58a02c = pLastHit->m_nLayerIndex;
        g_fInspectedObjectPosX_58a080 = pLastHit->m_vPos[0];
        g_fInspectedObjectPosY_58a084 = pLastHit->m_vPos[1];
        g_fInspectedObjectPosZ_58a088 = pLastHit->m_vPos[2];
        g_fPlacementRotX_58a048 = pLastHit->m_vRot[0];
        g_fPlacementRotY_58a04c = pLastHit->m_vRot[1];
        g_fPlacementRotZ_58a050 = pLastHit->m_vRot[2];
        g_fPlacementScaleX_58a038 = pLastHit->m_vScale[0];
        g_fPlacementScaleY_58a03c = pLastHit->m_vScale[1];
        g_fPlacementScaleZ_58a040 = pLastHit->m_vScale[2];
        g_pszInspectedObjectName_58a044 = pLastHit->m_szName;
        g_bSingleObjectInspected_589e38 = 1;
    }
}
RE_REPLACE_SIG(0x004576e0, WorldEditor_SelectObjectsInScreenBox, "src/game/world_editor.cpp", "83ec14a1c0");

// 0x004578f0: __fastcall(int nFilterMode, int *pOutLayerIdx), RET 0. Initializes *pOutLayerIdx = 0 and returns the first object in the first matching layer.
CEditorPlacedObject *__fastcall WorldEditor_GetFirstObjectInLayers(int nFilterMode, int *pOutLayerIdx) {
    *pOutLayerIdx = 0;
    do {
        if (WorldEditor_DoesLayerMatchFilter(*pOutLayerIdx, nFilterMode) != 0) {
            return g_aEditorLayers_58ad74[*pOutLayerIdx].m_pActiveHead;
        }
        int nextLayer = *pOutLayerIdx + 1;
        *pOutLayerIdx = nextLayer;
    } while (*pOutLayerIdx < 6);

    return NULL;
}
RE_REPLACE_SIG(0x004578f0, WorldEditor_GetFirstObjectInLayers, "src/game/world_editor.cpp", "568bf2578b");

