// Stratosphere rebuild - Milestone I3: the shared math types.
//
// One canonical definition per type, merged from the local copies in the rebuild
// replies: Vec3 (M030, M039, M051), Vec3f (M050, M065) and the 4x4 float matrix
// used by the CMatrix4x4_* family (M050, M058, M060) and the Mat4_* /
// Matrix4x4_* helpers (M061, M078, M082, M083). All copies agreed on the
// LAYOUTS; only the type names differed (M058/M060 "CMatrix4x4", M078/M082
// "Matrix4x4", Mat4_* helpers take it as plain `float *`), so the names below
// are canonical - replies whose code used other names get their references
// renamed during the merge step (tools/scripts/apply_merge.py), not by aliases.
//
// Vec3 and Vec3f stay TWO structs with an identical layout: the reply families
// spell the same three-float record two ways (M030/M051 "Vec3" in
// geometry/terrain code, M050/M065 "Vec3f" - M065 names the original class
// CVector3f and gives it member functions). If a merge proves they are one
// original class, Vec3f collapses to a typedef of Vec3 without touching fields.
//
// Bit-faithful arithmetic on these types uses the helpers in src/game/x87.h
// (long double intermediates, rounding only at the original FSTP points -
// docs/rebuild_replies_digest.md section 1.4).
//
// Everything below is asm-checked (decomp/strat_all.asm, session 19, 2026-10-28):
//  Vec3:  Vec3_Scale 0x004daa60 (stdcall RET 0xc): FLD [EAX]/[EAX+0x4]/[EAX+0x8],
//         FMUL [ESP+8], FSTP [ECX]/[ECX+0x4]/[ECX+0x8].
//  Vec3f: Vec3f_IsDistanceXZSquaredLessThan 0x00462eb0 (fastcall RET 4): reads
//         [ECX+0x00]/[ECX+0x08] and [EDX+0x00]/[EDX+0x08] (x at +0x00, z at
//         +0x08); CMatrix4x4_TransformPoint3D 0x004a6e30 reads the point at
//         [EDX+0x00]/[EDX+0x04]/[EDX+0x08] and writes [EAX+0x00/+0x04/+0x08].
//  matrix: 16 floats (0x40), stored ROW-major as m[row][col]; points transform
//         as row vectors p' = p * M, so the translation is the BOTTOM row
//         m[3][0..2] = +0x30..+0x38 and m[3][3] = +0x3c holds 1.0f:
//   - Mat4_RotateYCosSin 0x004d2940: `SUB ESP,0x40` then `MOV ECX,0x10` +
//     REP MOVSD copies the whole matrix (16 dwords = 0x40 bytes) to a stack
//     local; writes back at EAX+0x00..0x38; thiscall RET 8 (cos, sin on stack).
//   - CMatrix4x4_TransformPoint3D 0x004a6e30: out.x = in.x*m[+0x00] +
//     in.y*m[+0x10] + in.z*m[+0x20] + m[+0x30] (out.y/out.z use +0x04/+0x14/
//     +0x24/+0x34 and +0x08/+0x18/+0x28/+0x38) - columns at stride 4, rows at
//     stride 0x10, translation added last.
//   - Mat4_MulAffineSafe 0x004d2c00: reads a (ECX) and b (EDX) at
//     +0x00..+0x38, stores the 16-float product to the scratch block
//     0x005be528..0x005be564 (+0x00..+0x3c), then copies 16 dwords to the
//     `out` stack arg (RET 4). Product terms are out[r][c] = sum_k
//     a[r][k]*b[k][c] (e.g. temp+0x00 = a[0x00]*b[0x00] + a[0x04]*b[0x10] +
//     a[0x08]*b[0x20] + [0x0053d2d4]); the affine shortcuts replace the
//     a[r][3]/b[3][3] terms with the constants at 0x0053d2d4 = +0.0f and
//     0x0053d2d8 = +1.0f (Ghidra read_memory), and the translation row is
//     out[+0x30] = a[+0x30]*b[+0x00] + a[+0x34]*b[+0x10] + a[+0x38]*b[+0x20]
//     + b[+0x30] (same for +0x34/+0x38) - valid only for matrices with last
//     column 0,0,0,1 (the Mat4_* helpers keep that invariant, e.g.
//     Mat4_MulAffine 0x004d2e10 writes out[15] = 1.0f).
//   - identity global at 0x00558e48: Ghidra read_memory shows 0x3f800000 at
//     +0x00, +0x10, +0x20, +0x30 and 0 elsewhere (m[0][0]..m[3][3]).
// The same row-vector convention is already used by src/game/obb.h (field at
// +0x30, "p' = p * m (row 3 = translation)") and its transform at obb.cpp:98-100.
#pragma once
#include <stddef.h>
#include "../core/re.h"
#include "../data/globals.h"

#pragma pack(push, 1)

// ----------------------------------------------------------------------------
// Vec3 - the plain 3-float vector of the geometry/terrain code (M030 sky/
// terrain-mesh normals, M039 sun position, M051 explore/camera locals).
// asm-checked: Vec3_Scale 0x004daa60 above.
struct Vec3 {
    float x; // +0x00
    float y; // +0x04
    float z; // +0x08
};
static_assert(sizeof(Vec3) == 0x0c, "Vec3 size must be 0x0c");
static_assert(offsetof(Vec3, x) == 0x00, "Vec3::x offset");
static_assert(offsetof(Vec3, y) == 0x04, "Vec3::y offset");
static_assert(offsetof(Vec3, z) == 0x08, "Vec3::z offset");

// ----------------------------------------------------------------------------
// Vec3f - the same triple in the world/mesh code (M050 explore, M065 mesh
// collider; M065 comment: original class name CVector3f, has member functions
// like Vec3f_Equals 0x00462e20).
// asm-checked: Vec3f_IsDistanceXZSquaredLessThan 0x00462eb0 (+0x00 x, +0x08 z),
// CMatrix4x4_TransformPoint3D 0x004a6e30 (+0x00/+0x04/+0x08) above.
struct Vec3f {
    float x; // +0x00
    float y; // +0x04
    float z; // +0x08
};
static_assert(sizeof(Vec3f) == 0x0c, "Vec3f size must be 0x0c");
static_assert(offsetof(Vec3f, x) == 0x00, "Vec3f::x offset");
static_assert(offsetof(Vec3f, y) == 0x04, "Vec3f::y offset");
static_assert(offsetof(Vec3f, z) == 0x08, "Vec3f::z offset");

// ----------------------------------------------------------------------------
// CMatrix4x4 - the 4x4 float transform, row-major, row-vector convention
// (p' = p * M; translation in the bottom row m[3][0..2], last column m[0][3],
// m[1][3], m[2][3] = 0 and m[3][3] = 1 for the affine matrices the Mat4_*
// helpers produce). Reply naming variants: Matrix4x4 (M078, M082), `float *`
// of 16 (M061 Mat4_*). Canonical name CMatrix4x4 matches the CMatrix4x4_*
// function names (M050: ProjectPointToScreen 0x004a6cd0, TransformPoint3D
// 0x004a6e30; M058/M060 struct copies).
struct CMatrix4x4 {
    float m[4][4]; // +0x00 m[row][col]; +0x30..+0x38 = m[3][0..2] translation
};
static_assert(sizeof(CMatrix4x4) == 0x40, "CMatrix4x4 size must be 0x40");

#pragma pack(pop)

// g_matIdentity_558e48 (1,0,0,0 / 0,1,0,0 / 0,0,1,0 / 0,0,0,1, read_memory) and
// g_Mat4AffineTmp (0x40-byte scratch of Mat4_MulAffineSafe 0x004d2c00) are in
// src/data/globals.h (D6).
