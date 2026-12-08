// Canonical names for the external 8-bit texture-asset loader rebuilt in
// src/game/unit_texture3.cpp (M059 packet
// decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt).
#pragma once

// 0x4ca100: fastcall(ECX = name (heap string, becomes asset[0] and is freed on any
// teardown), EDX = colorKey flag), RET 0. Loads an external image file (.gif/.lbm under
// \textures), scales every frame to power-of-two, creates 8-bit palettized surface+texture
// pairs, optionally mirrors them into video memory, and returns the 0x10-byte asset
// {0:name, 4:frame count, 8:entry array (block+4, header cnt at arr-4, 12-byte entries
// {surf-iface, tex-iface, handle}), 0xC:unused 0} or 0. Called by tail-JMP from the
// dispatcher 0x4cb9c0 (rebuilt in texture_asset.cpp). Sibling 0x4cae90 is the 16-bit variant.
void *__attribute__((fastcall)) Texture_Create8BitAssetFromFile(char *name, int colorKey);
