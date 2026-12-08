// Shared declarations for the rebuilt texture/material asset code (M059 packet
// decomp/aistudio_chunks/rebuild_packets/M059_explore_world_init.txt).
// Canonical names for the VAs rebuilt in src/game/texture_asset.cpp.
#pragma once

// 0x4cb9c0: fastcall(ECX = name (heap string, owned by the returned object), EDX = flag), RET 0.
// Dispatches to 0x4cae90 (16-bit path, [0x574b44] != 0) or 0x4ca100; returns the texture asset
// object {0:name, 4:count?, 8:entry array ptr, 0xc:next} or 0. Does NOT link it into the list
// at 0x5bdd7c (the callers 0x4a7840/0x4a78a6 do that).
void *__attribute__((fastcall)) Texture_CreateAssetFromFile(char *name, int flag);

// Display-loss fix helpers exported by src/game/texture_restore.cpp, called from the rebuilds:
// 0x4cb9c0 rebuild: record name->flag for the restore path + optional trace log.
void TextureFix_OnCreate(void *obj, const char *name, int flag);
// 0x4c9930 rebuild: keep the AddRef'ed system-memory pair as a backup for later restore.
// Takes ownership of the two references (releases them if the backup table cannot record).
void TextureFix_RecordBackup(void *surfSlot, void *sysSurf, void *sysTex);
