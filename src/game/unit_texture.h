// Shared declarations for the rebuilt .unt embedded-texture stream helpers
// (M059 packet decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt).
// Canonical names for the VAs rebuilt in src/game/unit_texture.cpp.
#pragma once

// 0x4c93a0: thiscall(ECX = VFS stream object {vtable: +0x10 Seek, +0x20 Read}), RET 0.
void __attribute__((thiscall)) UnitFile_SkipTextureFrames(void *stream);

// 0x4c9490: fastcall(ECX = stream, EDX = dim1 out ptr, stack: dim2 out ptr, unused), RET 8.
// Reads one 8-bit palettized frame, uploads it to a new surface, applies the global palette.
// Returns the QI'ed surface interface on success (reference kept - original leak; stored
// into entry[0] by the caller at 0x004c9cf9) and 0 on every failure path.
void *__attribute__((fastcall)) UnitFile_LoadTextureFrame8(void *stream, int *dim1, int *dim2,
                                                           int unused);

// 0x4c96b0: fastcall(ECX = stream, EDX = dim1 out ptr, stack: dim2 out ptr, colorkey0 flag),
// RET 8. Same for the 16-bit path; converts the RGB palette (0x004c9a60) and returns the
// QI'ed texture interface (0 on failure).
void *__attribute__((fastcall)) UnitFile_LoadTextureFrame16(void *stream, int *dim1, int *dim2,
                                                            int colorkey0);
