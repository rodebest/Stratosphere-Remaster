#pragma once
#include <stdint.h>

// 0x004c8c20: fastcall (ECX = stream, EDX = caller out slot [only TESTed later]),
// stack (argA, colorKey, argC), RET 0xc. Reads an 'MT' material chunk and registers the
// node in the material list 0x005bdd78. Returns raw EAX leftovers (never a clean status).
void __attribute__((fastcall)) UnitFile_LoadMaterial(void *stream, void *outMatSlot,
                                                     void *argA, void *colorKey, void *argC);

// 0x004c9b10: fastcall (ECX = stream, EDX = texture name), stack (colorKey, mode8),
// RET 8. Reads a multi-frame embedded texture; returns the texture asset object
// {0:name,4:count,8:entry base,0xc:next} or 0 (never inserted into 0x005bdd7c - the
// caller at 0x004c9121 does that).
int *__attribute__((fastcall)) UnitFile_LoadTextureAsset(void *stream, const char *name,
                                                         int colorKey, int mode8);
