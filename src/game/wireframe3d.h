// src/game/wireframe3d.h - the Wireframe3D world-space line queue shared types.
//
// I82 chunk 3 (reply M070, session 406). Functions 0x00472ab0/0x00472bb0/0x00472cb0/
// 0x00472d20/0x00472d90 are defined in src/game/wireframe3d.cpp; this header carries the
// record struct + queue globals so other TUs (and the self-tests) can share them.
#pragma once

#include <stdint.h>
#include <stddef.h>

#include "../core/re.h"
#include "../data/globals.h"

// One queued line segment. Record layout/stride from the addressing in
// 0x00472bb0..0x00472d83: idx*(7*4) from base 0x005b1ab0 (SHL 3 / SUB / SHL 2),
// fields +0x00..+0x14 (six floats), color byte +0x18 (00472c99 / 00472d05 /
// 00472d7c), record size 0x1c (ADD ESI,0x1c at 00472e25).
struct QueuedLine3D {
    float   x1;         // +0x00
    float   y1;         // +0x04
    float   z1;         // +0x08
    float   x2;         // +0x0c
    float   y2;         // +0x10
    float   z2;         // +0x14
    uint8_t color;      // +0x18
    uint8_t pad19[3];   // +0x19..+0x1b
};
static_assert(offsetof(QueuedLine3D, x1) == 0x00, "QueuedLine3D::x1");
static_assert(offsetof(QueuedLine3D, color) == 0x18, "QueuedLine3D::color");
static_assert(sizeof(QueuedLine3D) == 0x1c, "QueuedLine3D size");

// The queue itself: 0x100 records at 0x005b1ab0 (MOV ESI,0x5b1abc @00472dba +
// [EAX*4+0x5b1ab0] addressing), count at 0x005b3f74, gate CMP ESI,0x100 JGE
// (0x00472bb7 / 0x00472cb7 / 0x00472d27), cleared to 0 by the flush.
#define g_QueuedLines       ((QueuedLine3D *)(uintptr_t)0x005b1ab0u)

// Canonical C-callable forms (definitions in wireframe3d.cpp; the hooks install
// these at the original VAs). ABIs pinned against decomp/strat_all.asm this session:
//   polar pair:  fastcall ECX = center float[2] (x,z), DL = color, RET 0x10
//   adders:      fastcall ECX = pt1, EDX = pt2, one pushed byte arg (color), RET 4
//   flush:       cdecl, RET 0
void __attribute__((fastcall)) Wireframe3D_AddPolarArcSector(
    const float *center, uint8_t color, float angle1, float angle2, float radius1, float radius2);
void __attribute__((fastcall)) Wireframe3D_AddPolarLineSegment(
    const float *center, uint8_t color, float angle1, float radius1, float angle2, float radius2);
void __attribute__((fastcall)) Wireframe3D_AddHorizontalLineSegment(
    const float *pt1, const float *pt2, uint8_t color);
void __attribute__((fastcall)) Wireframe3D_Add3DLineSegment(
    const float *pt1, const float *pt2, uint8_t color);
void __cdecl Wireframe3D_FlushQueuedLines(void);
