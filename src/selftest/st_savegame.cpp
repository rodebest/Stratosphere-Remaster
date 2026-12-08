// I43 chunk 4 (session 183): differential self-test for the M057 savegame chunk
// src/game/savegame.cpp:SaveGame_GetUnitTypeDefById (0x004c1eb0, __fastcall,
// id in CX -> EAX, plain RET; asm 0x004c1eb0-0x004c1ecc).
//
// Pure address arithmetic: id==-1 -> 0, else 0x00576988 + sign-ext(id)*0x268
// (MOVSX + LEA 9x/19x/77x/*8 chain 0x004c1eb9-0x004c1ec5). The table itself is
// never dereferenced, so both sides agree without game initialisation.
#include "../core/selftest.h"
#include "../data/globals.h"   // D7: g_SavePointerFixupTable_5bdef0, g_BehaviorTickCbTable_566448,
                               // g_unitRecordBlock_576988

RE_SELFTEST(0x004c1eb0, "SaveGame_GetUnitTypeDefById", 400)
{
    signed short id = (signed short)st.range(0, 0xFFFF);   // sweeps both signs
    if (st.range(0, 7) == 0)
        id = -1;                                           // hit the NULL branch often
    st.ret(st.call<void *(__attribute__((fastcall)) *)(signed short)>(id));
}

// I43 chunk 5 (session 184): differential self-test for
// src/game/savegame.cpp:CFortressComponent_SerializeToSaveRecord (0x004c23c0,
// __thiscall(CFortressComponent*, uint8_t *rec), RET 4; asm 0x004c23c0-0x004c2875).
//
// The component (0x680 buffer, covers every read up to +0x550+0xd0=0x620) and
// ALL objects it dereferences (one 0x400 fake object, max read +0x1c8) are
// synthetic. The def field is used only in (p-0x00576988)/0x268 address
// arithmetic, so it may point anywhere in/around the def table without being
// dereferenced (both signs exercised). The behaviour-callback table at
// 0x00566448 is startup .data (same on both sides); found/none/NULL-fn arms
// are all hit. The 0x47a record is fully written by both sides and compared;
// the function writes no globals.
RE_SELFTEST(0x004c23c0, "CFortressComponent_SerializeToSaveRecord", 150)
{
    uint8_t *comp = (uint8_t *)st.buf(0, 0x680);
    uint8_t *obj  = (uint8_t *)st.buf(1, 0x400);
    uint8_t *rec  = (uint8_t *)st.buf(2, 0x480);
    st.fill(comp, 0x680);
    st.fill(obj, 0x400);

    // every pointer the body may dereference: fake object or NULL
    const int ptrOffs[4] = {0x144, 0x188, 0x18c, 0x3f4};
    for (int k = 0; k < 4; ++k)
        *(void **)(comp + ptrOffs[k]) = (st.range(0, 3) != 0) ? obj : NULL;
    for (int i = 0; i < 8; ++i)                            // targetQueue
        *(void **)(comp + 0x160 + i * 4) = (st.range(0, 3) != 0) ? obj : NULL;
    for (int i = 0; i < 4; ++i)                            // +0x400 ptr array
        *(void **)(comp + 0x400 + i * 4) = (st.range(0, 3) != 0) ? obj : NULL;

    // two CAttackTarget blocks: types -1..7 (0/3/>4 -> 0xffff default; CMP 4/JA)
    const int tgtOffs[2] = {0x410, 0x424};
    for (int k = 0; k < 2; ++k) {
        int base = tgtOffs[k];
        int32_t ty = (int32_t)st.range(0, 7);
        if (st.range(0, 5) == 0) ty = -1;
        *(int32_t *)(comp + base) = ty;
        *(void **)(comp + base + 4) = (st.range(0, 3) != 0) ? obj : NULL;
    }

    // def: table arithmetic only, including entries BELOW the base (negative id)
    if (st.range(0, 3) == 0)
        *(void **)(comp + 0x54c) = NULL;
    else
        *(void **)(comp + 0x54c) =
            g_unitRecordBlock_576988 + ((int32_t)st.range(0, 305) - 5) * 0x268;

    // behaviour-tick callbacks: 0 (idle), found-in-table, or random (not found)
    void **cb = g_BehaviorTickCbTable_566448;
    for (int i = 0; i < 8; ++i) {
        switch (st.range(0, 3)) {
        case 0: *(uint32_t *)(comp + 0x1b4 + i * 4) = 0; break;
        case 1: if (cb[0]) *(uint32_t *)(comp + 0x1b4 + i * 4) =
                    (uint32_t)(uintptr_t)cb[0];
                break;
        case 2: if (cb[0] && cb[1]) *(uint32_t *)(comp + 0x1b4 + i * 4) =
                    (uint32_t)(uintptr_t)cb[1];
                break;
        default: break;                                     // keep fill value
        }
    }

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(comp, rec);
}

// I43 chunk 6 (session 185): differential self-test for
// src/game/savegame.cpp:CFortressComponent_DeserializeFromSaveRecord (0x004c28a0,
// __thiscall(CFortressComponent*, const uint8_t *rec), RET 4; asm 0x004c28a0-
// 0x004c3030 - tail slice strat_all.asm 250964-250972).
//
// The save-fixup table global [0x005bdef0] is pointed at synthetic st buffers:
// struct (pQueue0..4 at +0x00..0x20, pLookupTable0..4 at +0x28..0x38, layout
// verified in chunk 4's asm), five 0x18-byte CDynArray headers, and five
// 32-entry void* lookup tables seeded FULLY non-NULL. Every fixup site then
// takes either the id==-1 store-NULL arm or the resolved arm, so the queue
// path (Mem_Alloc 0x00523420 + CDynArray_InsertAt 0x00409c40, heap needed)
// is never taken - same design note as chunk 4 (that path stays untested).
// Every WORD/BYTE id field the code indexes a table with (NO bounds check) is
// patched to -1 or a valid slot before the call; the head id is never -1 so
// the registration store pLookupTable2[saveId14c] = comp (0x004c28ce, no
// guard) lands inside the fixture table. Callback indices rec+0xec.. are
// patched to -1 or a real entry of the startup callback table at 0x00566448
// (direct index 0x004c2efb, no search unlike chunk 5). The only global the
// body writes is 0x005bdef0 itself (same value on both sides); comp, rec and
// all fixtures are st buffers, compared.
RE_SELFTEST(0x004c28a0, "CFortressComponent_DeserializeFromSaveRecord", 150)
{
    uint8_t *comp = (uint8_t *)st.buf(0, 0x680);
    uint8_t *rec  = (uint8_t *)st.buf(1, 0x480);
    uint8_t *fx   = (uint8_t *)st.buf(2, 0x1000);
    uint8_t *obj  = (uint8_t *)st.buf(3, 0x400);
    st.fill(rec, 0x480);
    st.fill(comp, 0x680);
    st.fill(obj, 0x400);

    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};   // pQueueN
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};   // pLookupTableN
    uint8_t *queues = fx + 0x3c;                          // 5 x 0x18 CDynArray
    uint8_t *tables = queues + 5 * 0x18;                  // 5 x 32 dwords
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + qOff[k]) = queues + k * 0x18;
        *(void **)(fx + tOff[k]) = tables + k * 128;
        uint8_t *q = queues + k * 0x18;                   // count 0, elem 8,
        *(int32_t *)(q + 0x08) = 8;                       // cap 8, grow 8,
        *(int32_t *)(q + 0x0c) = 8;                       // zero-init 1
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = 1;
        for (int j = 0; j < 32; ++j)
            *(void **)(tables + k * 128 + j * 4) = obj + 0x40 + j * 0x20;
    }
    g_SavePointerFixupTable_5bdef0 = (CSavePointerFixupTable *)fx;

    *(int16_t *)(rec + 0x00) = (int16_t)st.range(1, 31);  // head id: never -1
    for (int i = 0; i < 8; ++i)
        *(int16_t *)(rec + 0x02 + i * 2) =
            (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    const int wOff[3] = {0x12, 0x14, 0x16};               // comp/obj/window ids
    for (int k = 0; k < 3; ++k)
        *(int16_t *)(rec + wOff[k]) =
            (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    const int bOff[5] = {0x18, 0x1f, 0x20, 0x21, 0x22};   // BYTE fixup ids
    for (int k = 0; k < 5; ++k)
        rec[bOff[k]] = (st.range(0, 3) == 0) ? 0xff
                                             : (uint8_t)st.range(0, 31);
    *(int16_t *)(rec + 0x25) =                            // attack-target ids
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    *(int16_t *)(rec + 0x27) =
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);

    void **cb = g_BehaviorTickCbTable_566448;            // startup .data
    int cbn = 0;
    while (cbn < 64 && cb[cbn] != NULL) ++cbn;
    for (int i = 0; i < 8; ++i)
        *(int16_t *)(rec + 0xec + i * 2) =
            (cbn > 0 && st.range(0, 3) != 0) ? (int16_t)st.range(0, cbn - 1)
                                             : (int16_t)-1;

    st.call<void (__attribute__((thiscall)) *)(void *, const uint8_t *)>(comp, rec);
}

// I43 chunk 7 (session 186): differential self-test for
// src/game/savegame.cpp:CProjectileOrEffect_SerializeToSaveRecord (0x004c3160,
// __thiscall(CProjectileOrEffect*, uint8_t *rec), RET 4; asm 0x004c3160-0x004c34f6).
//
// The projectile (0x230 buffer; max read +0x210+4) and ONE 0x400 fake object used
// for EVERY dereference ([p+0x28], [p+0x14c], [p+0x1c8]) are synthetic. Target/
// source CAttackTarget types sweep -1..7 and their obj slots NULL/fake: the two
// switch jump tables (0x004c34fc / 0x004c3510, read_memory THIS session:
// [0]=[3]=OR -1, [1]=+0x14c, [2]=+0x28, [4]=+0x1c8; CMP 4 / JA for >4) therefore
// take every arm on both sides. arch (+0x144) is NEVER dereferenced - NULL,
// above the 0x005acc70 archetype table (ids past 210 wrap the 16-bit SUB AX,CX
// to a negative MOVSX), below it (negative diff), or a wild fill value - so the
// 16-bit low-half + UNSIGNED magic-divide-by-0x9c quirk (0x004c32bf-0x004c32d2)
// is compared over all four shapes. The body writes NO global; the 0x12a record
// is compared (rec+0x6c,0x70,0x74 are never written by either side).
// NOT covered here: CSaveGameManager_WriteProjectileListChunk 0x004c3060 - it
// needs a real VFS stream (the original NotifyWriteCallbacks 0x004de2c0 reads
// the stream object's own callback lists) and it leaks its 0x12a record buffer
// by design; A/B in game (Save Game with projectiles in flight).
RE_SELFTEST(0x004c3160, "CProjectileOrEffect_SerializeToSaveRecord", 150)
{
    uint8_t *proj = (uint8_t *)st.buf(0, 0x230);
    uint8_t *obj  = (uint8_t *)st.buf(1, 0x400);
    uint8_t *rec  = (uint8_t *)st.buf(2, 0x130);
    st.fill(proj, 0x230);
    st.fill(obj, 0x400);

    const int ptrOff[5] = {0x110, 0x114, 0x118, 0x120, 0x134};  // every deref'd ptr
    for (int k = 0; k < 5; ++k)
        *(void **)(proj + ptrOff[k]) = (st.range(0, 3) != 0) ? obj : NULL;

    const int tyOff[2] = {0x11c, 0x130};                        // CAttackTarget.type
    for (int k = 0; k < 2; ++k) {
        int32_t ty = (int32_t)st.range(0, 7);
        if (st.range(0, 5) == 0) ty = -1;                        // CMP 4 / JA -> default
        *(int32_t *)(proj + tyOff[k]) = ty;
    }

    switch (st.range(0, 3)) {                                    // arch: arithmetic only
    case 0: *(void **)(proj + 0x144) = NULL; break;
    case 1: *(void **)(proj + 0x144) =
                (uint8_t *)0x005acc70u + (int32_t)st.range(0, 300) * 0x9c; break;
    case 2: *(void **)(proj + 0x144) =
                (uint8_t *)0x005acc70u - (int32_t)st.range(1, 400) * 0x9c; break;
    default: break;                                              // keep random fill
    }

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(proj, rec);
}

// I43 chunk 8 (session 187): differential self-test for
// src/game/savegame.cpp:CProjectileOrEffect_DeserializeFromSaveRecord (0x004c3530,
// __thiscall(CProjectileOrEffect*, const uint8_t *rec), RET 4; asm 0x004c3530-
// 0x004c3a13).
//
// Same fixup-table fixture as chunk 6: [0x005bdef0] points at synthetic st buffers
// (pQueue0..4 / pLookupTable0..4, lookup tables seeded FULLY non-NULL) so every
// fixup site (the three inline fortress blocks 0x004c356f-0x3663, the inline
// component block 0x004c369e-0x36e7 and the three 0x004c1ed0/1fd0/20d0 CALL arms)
// takes the store-NULL or resolved arm and the heap path is never taken. Head id
// rec+0 is 1..31 (it indexes pLookupTable1 with NO guard, 0x004c3553-5b). Target/
// source types are 0..7 and 0xff (MOVSX -1: unsigned CMP 4/JA -> obj untouched),
// switch tables read via read_memory THIS session (0x004c3a18: [0]=[3]=NULL-store,
// [1]=inline component, [2]=fortress, [4]=projectile; 0x004c3a2c: same arms, [1]
// via the free 0x004c20d0). arch id (rec+0x6b) is NEVER -1: the original MOVSX-
// derefs [arch+1] (arch->modelId) with NO NULL test (0x004c37d1) so id -1 CRASHES
// both sides - noted in RE_NOTES as a faithful original bug; ids stay inside the
// .data segment (0x0053f000..0x005ff56b per Ghidra list_segments THIS session) in
// both directions. PROJ_ARCHETYPES 0x005acc70 and PROJ_MODEL_DESCS 0x005bb558 are
// ZERO in the image (read_memory THIS session), so ModelDesc_GetOrLoad 0x004599d0
// always takes its desc+0xc==0 path (no LoadUnit_LoadOrCompileUnitModel model load, no print) and
// returns the descriptor itself; +0xa0 gets *desc = 0 identically on both sides.
// The 0x005bdef0 global and the fixture buffers are the only globals touched.
RE_SELFTEST(0x004c3530, "CProjectileOrEffect_DeserializeFromSaveRecord", 150)
{
    uint8_t *proj = (uint8_t *)st.buf(0, 0x230);
    uint8_t *rec  = (uint8_t *)st.buf(1, 0x130);
    uint8_t *fx   = (uint8_t *)st.buf(2, 0x1000);
    uint8_t *obj  = (uint8_t *)st.buf(3, 0x400);
    st.fill(proj, 0x230);
    st.fill(rec, 0x130);
    st.fill(obj, 0x400);

    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};   // pQueueN
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};   // pLookupTableN
    uint8_t *queues = fx + 0x3c;                          // 5 x 0x18 CDynArray
    uint8_t *tables = queues + 5 * 0x18;                  // 5 x 32 dwords
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + qOff[k]) = queues + k * 0x18;
        *(void **)(fx + tOff[k]) = tables + k * 128;
        uint8_t *q = queues + k * 0x18;
        *(int32_t *)(q + 0x08) = 8;
        *(int32_t *)(q + 0x0c) = 8;
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = 1;
        for (int j = 0; j < 32; ++j)
            *(void **)(tables + k * 128 + j * 4) = obj + 0x40 + j * 0x20;
    }
    g_SavePointerFixupTable_5bdef0 = (CSavePointerFixupTable *)fx;

    *(int16_t *)(rec + 0x00) = (int16_t)st.range(1, 31);  // head id, never -1
    const int fOff[3] = {0x47, 0x49, 0x4b};               // 3 fortress id WORDs
    for (int k = 0; k < 3; ++k)
        *(int16_t *)(rec + fOff[k]) =
            (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    const int tyOff[2] = {0x4d, 0x4e};                    // BYTE target/source types
    for (int k = 0; k < 2; ++k) {
        int v = st.range(0, 7);
        if (st.range(0, 5) == 0) v = 0xff;                // MOVSX -1 -> JA default
        rec[tyOff[k]] = (uint8_t)v;
    }
    *(int16_t *)(rec + 0x4f) =                            // target obj id WORD
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    *(int16_t *)(rec + 0x51) =                            // source obj id WORD
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);

    int a = st.range(0, 300);                             // arch id, never -1
    if (st.range(0, 5) == 0) a = -st.range(1, 300);
    *(int16_t *)(rec + 0x6b) = (int16_t)a;

    st.call<void (__attribute__((thiscall)) *)(void *, const uint8_t *)>(proj, rec);
}

// I43 chunk 8 (session 187): differential self-test for
// src/game/savegame.cpp:CSaveGameManager_WriteWorldObjectsChunk's record packer
// CWorldObject_SerializeToSaveRecord (0x004c3b20, __thiscall(CEditorPlacedObject*,
// uint8_t *rec), RET 4; asm 0x004c3b20-0x004c3bdf).
//
// Pure memory-to-memory packing: no CALLs, no globals (fnctx callees = 0). The
// object is a synthetic 0x200 buffer (max read +0x19c+0x10 = 0x1b0) and ONE 0x400
// fake object serves BOTH dereferences: the unnamed pointer at +0x10 (deref
// [p+0x14], a FLOAT - only its low WORD goes into the record, 0x004c3b32-41) and
// linkedObject +0x158 (deref [p+0x164], 0x004c3b79-8e); each is NULL in ~1/4 of
// the cases -> the OR ECX,-1 arms store 0xffff. Both save the full 0x80-byte
// record area (the body writes exactly 0x72; the tail stays at its fill value).
// NOT covered here: the chunk writer 0x004c3a40 itself - it needs a real VFS
// stream (NotifyWriteCallbacks 0x004de2c0 reads the stream's own callback lists);
// A/B in game with Save Game (digest 1930).
RE_SELFTEST(0x004c3b20, "CWorldObject_SerializeToSaveRecord", 150)
{
    uint8_t *obj  = (uint8_t *)st.buf(0, 0x200);
    uint8_t *fake = (uint8_t *)st.buf(1, 0x400);
    uint8_t *rec  = (uint8_t *)st.buf(2, 0x80);
    st.fill(obj, 0x200);
    st.fill(fake, 0x400);

    *(void **)(obj + 0x10)  = (st.range(0, 3) != 0) ? fake : NULL;  // [p+0x14]
    *(void **)(obj + 0x158) = (st.range(0, 3) != 0) ? fake : NULL;  // linkedObject

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(obj, rec);
}

// I43 chunk (session 213): differential self-test for
// src/game/savegame.cpp:CWorldObject_DeserializeFromSaveRecord (0x004c3bf0,
// __thiscall(CEditorPlacedObject*, const uint8_t *rec), RET 4; asm 0x004c3bf0-
// 0x004c3e96).
//
// Same fixup-table fixture as chunk 6 (session 185): [0x005bdef0] points at
// synthetic st buffers, five CDynArray queues and five 32-entry lookup tables
// seeded FULLY non-NULL, so both inline fixup blocks (field obj+0x10 through
// pLookupTable4/pQueue4, 0x004c3c0c-0x004c3d0f, and linkedObject +0x158
// through pLookupTable3/pQueue3, 0x004c3d44-0x004c3e3f) take only the
// store-NULL (id -1, 0x004c3c19/0x004c3d54) or resolved arm (0x004c3c39/
// 0x004c3d74) - the Mem_Alloc + inline-append heap path is never taken,
// same design note as chunks 4/6/8. Head id rec+0 is 1..31: it indexes
// pLookupTable3 (0x004c3c0f, NO bounds test) and is stored to obj+0x164
// (0x004c3c00), so it must stay inside the fixture table. The two fixup WORD
// ids (rec+0x02, rec+0x52) are -1 or 0..31. obj is a 0x200 synthetic buffer
// (max write +0x19c+0x10 = 0x1ac); the 0x72 record is read-only input.
// Globals touched: only [0x005bdef0] itself (same value on both sides).
RE_SELFTEST(0x004c3bf0, "CWorldObject_DeserializeFromSaveRecord", 150)
{
    uint8_t *obj  = (uint8_t *)st.buf(0, 0x200);
    uint8_t *rec  = (uint8_t *)st.buf(1, 0x80);
    uint8_t *fx   = (uint8_t *)st.buf(2, 0x1000);
    uint8_t *fake = (uint8_t *)st.buf(3, 0x400);
    st.fill(obj, 0x200);
    st.fill(rec, 0x80);
    st.fill(fake, 0x400);

    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};   // pQueueN
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};   // pLookupTableN
    // 135e: only pQueue4 (+0x20, the rec+0x02 window-pair fixup) and pQueue3
    // (+0x18, the rec+0x52 world-object fixup) are reached, with tables +0x38
    // and +0x34. Queue shapes (see the 0x004c4080 note below for the four
    // shapes and the two arms) and 1/3-NULL lookup entries drive the malloc +
    // inline-append blocks (0x004c3c44.., 0x004c3d7f..). The QUEUE STRUCTS and
    // the no-grow element arrays live at 0x005E3100/0x005E3200 (unused image
    // .bss between the last g_Lzh* block at 0x005e2cb0 and g_LzhBlockSize at
    // 0x005e34b4): st.buf() blocks are compared byte for byte and CANNOT be
    // st.ignore()'d (135e lesson - the NONDET report fires inside a buffer
    // even with st.ignore() covering it), but raw CRT-heap values (the
    // malloc'd node pointer, the realloc'd block pointer) land exactly there,
    // and .bss IS ignore-able. Everything queue-shaped but deterministic
    // (used/capacity/chunk/flag) stays compared.
    uint8_t *queues = (uint8_t *)0x005E3100u;             // 5 x 0x18 CDynArray (.bss)
    uint8_t *tables = fx + 0x3c;                          // 5 x 32 dwords (in fx)
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + qOff[k]) = queues + k * 0x18;
        *(void **)(fx + tOff[k]) = tables + k * 128;
        uint8_t *q = queues + k * 0x18;
        int usedQ = (k == 3 || k == 4);
        int mode = usedQ ? (int)st.range(0, 3) : 0;
        *(int32_t *)(q + 0x08) = 8;                       // element size
        if (mode == 3) {
            *(void **)(fx + qOff[k]) = NULL;              // queue NULL -> tail
        } else if (mode == 2) {
            *(void **)(q + 0x00) = (uint8_t *)0x005E3200u + k * 0x40; // used < capacity: no realloc
            *(int32_t *)(q + 0x04) = 1;
            *(int32_t *)(q + 0x0c) = 8;
            *(int32_t *)(q + 0x10) = 4;
            *(int32_t *)(q + 0x14) = 1;
        } else {
            *(void **)(q + 0x00) = NULL;                  // grow: realloc(0, n)
            *(int32_t *)(q + 0x04) = 4;                   // used == capacity
            *(int32_t *)(q + 0x0c) = 4;
            *(int32_t *)(q + 0x10) = 4;
            *(int32_t *)(q + 0x14) = (mode == 1) ? 0 : 1; // zero-fill the new tail?
        }
        for (int j = 0; j < 32; ++j)
            *(void **)(tables + k * 128 + j * 4) =
                (usedQ && st.range(0, 2) == 0) ? (void *)NULL : fake + 0x40 + j * 0x20;
    }
    // Ignore exactly the .bss slots that hold RAW HEAP values: the append
    // stores the MALLOC'd node pointer (CALL 0x00523420) into the queue
    // element array, and the grow path re-points [q+0x00] at the REALLOC'd
    // block (CALL 0x005231c0). Those addresses differ between the harness's
    // identical re-runs of a case (NONDET); every other queue field and every
    // write into obj still compares byte for byte.
    st.ignore(0x005E3148u, 4);      // pQueue3 [q+0x00] (realloc ptr after a grow)
    st.ignore(0x005E3160u, 4);      // pQueue4 [q+0x00]
    st.ignore(0x005E32C0u, 0x40);   // pQueue3 element array (node ptrs)
    st.ignore(0x005E3300u, 0x40);   // pQueue4 element array
    // The heap ALLOCATOR'S OWN cursor/bookkeeping (.data block at
    // 0x0056f93x, adjacent to the kStr_56f8e8..0x0056f924 string constants -
    // SmartHeap-style static arena control words) advances with every
    // 0x00523420/0x005231c0 call and is not fully restored by the harness's
    // .data reset: observed 3 (0x004c3bf0) / 5 (0x004c4080) bytes differing
    // between the two identical runs. Ignored window: allocator state only,
    // no application global lives at 0x0056f930..0x0056f94f.
    st.ignore(0x0056F900u, 0x800);
    g_SavePointerFixupTable_5bdef0 = (CSavePointerFixupTable *)fx;

    *(int16_t *)(rec + 0x00) = (int16_t)st.range(1, 31);  // head id, never -1
    *(int16_t *)(rec + 0x02) =                            // window-pair fixup id
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);
    *(int16_t *)(rec + 0x52) =                            // world-object fixup id
        (st.range(0, 3) == 0) ? (int16_t)-1 : (int16_t)st.range(0, 31);

    st.call<void (__attribute__((thiscall)) *)(void *, const uint8_t *)>(obj, rec);
}

// I43 chunk (session 213): differential self-test for
// src/game/savegame.cpp:CCameraController_SerializeToSaveRecord (0x004c3ea0,
// __thiscall(CCameraController*, uint8_t *rec), RET 4; asm 0x004c3ea0-
// 0x004c406e).
//
// Pure packing: the asm dump shows NO CALL and NO global touch (all movs). The
// camera is a synthetic 0x200 buffer (max read +0xe8+1 = 0xe9, and the 7-
// iteration halfword loop reads words at +0xa4+i*4, 0x004c3fe7-f4, taking the
// LOW HALF of each dword faithfully). ONE 0x400 fake buffer serves BOTH
// pointer dereferences: [ECX+0x00] (0x004c3eae, deref +0x28 -> LOW BYTE into
// rec[1], OR EDX,-1 -> 0xff on NULL, 0x004c3eb0-ebd) and [ECX+0x04] (0x004c3ec0
// -> rec[2]); each is NULL in ~1/4 of the cases to cover both arms. The dword
// at +0x48 is stored TWICE (rec+0x71 and rec+0x75, double load 0x004c3fb7/
// 0x004c3fbd) - both come out of the same buffer fill, so a mismatch in either
// slot shows. The full 0xa0 record area is compared (body writes exactly 0x9a).
// NOT covered: the twin 0x004c4080 deserialize (later chunk).
RE_SELFTEST(0x004c3ea0, "CCameraController_SerializeToSaveRecord", 150)
{
    uint8_t *cam  = (uint8_t *)st.buf(0, 0x200);
    uint8_t *rec  = (uint8_t *)st.buf(1, 0xa0);
    uint8_t *fake = (uint8_t *)st.buf(2, 0x400);
    st.fill(cam, 0x200);
    st.fill(fake, 0x400);

    *(void **)(cam + 0x00) = (st.range(0, 3) != 0) ? fake : NULL;  // -> rec[1]
    *(void **)(cam + 0x04) = (st.range(0, 3) != 0) ? fake : NULL;  // -> rec[2]

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(cam, rec);
}

// I43 chunk (session 214): differential self-test for
// src/game/savegame.cpp:CCameraController_DeserializeFromSaveRecord (0x004c4080,
// __thiscall(CCameraController*, const uint8_t *rec), RET 4; asm 0x004c4080-
// 0x004c4456).
//
// Same fixup-table fixture as chunks 6/8: [0x005bdef0] points at synthetic st
// buffers, five CDynArray queues and five 32-entry lookup tables. BOTH inline
// fixups (cam+0x00 and cam+0x04) use pQueue0 (queue ptr at struct +0x00) and
// pLookupTable0 (table ptr at +0x28): rec byte -1 stores NULL (0x004c40a2/
// 0x004c41a5), a non-NULL lookup entry resolves (0x004c40c0/0x004c41c3), a
// NULL entry (1/3 of the table, 135e) takes the Mem_Alloc 0x00523420 + inline
// CDynArray-append path (0x004c40c7.. / 0x004c41ca..). Like the 135e
// 0x004c3bf0 rewrite, the five CDynArray queue structs live at 0x005E3100
// (pQueue0 = struct +0x00 -> queue at 0x005E3100) and the no-grow element
// arrays at 0x005E3200+q*0x40, so the malloc'd node pointers and realloc'd
// block pointer are the ONLY bytes in compared .bss that vary run to run, and
// exactly those ranges are st.ignore()'d (st.buf() blocks themselves are NOT
// ignore-able - the NONDET report fires inside a buffer even when st.ignore()
// covers the offset). pQueue0 shape is drawn
// per case: mode 0 grow from a NULL element array (used == capacity -> CALL
// 0x005231c0 realloc(0, n) = malloc, then the new-tail zero-fill REP STOSD
// 0x004c4137.. because +0x14 != 0), mode 1 grow with +0x14 = 0 (zero-fill
// skipped), mode 2 used < capacity (no realloc at all; the node MOVSD lands
// in the 0x005E3200 element array; the second fixup then appends one slot
// further, and after a mode-0 first fixup the queue buffer is a REAL heap
// block so the second append runs memmove/INC over valid memory), mode 3
// NULL queue pointer (0x004c40e3/0x004c41e5 JZ -> tail). Unreachable arms with
// this fixture: realloc returning NULL (0x004c4121/0x004c4223 JZ) and the
// positive memmove CALL 0x00527ee0 (0x004c416a/0x004c426e) - [ESI+0x4] always
// equals the [ESI+0x4] saved at 0x004c40f7/0x004c41f9, so SUB EAX,EDX = 0 and
// the JLE skips. The ids are BYTES (int8_t) rec[1]/rec[2]
// (MOVSX SI,byte 0x004c4097/0x004c4197), -1 or 0..31. Head byte rec[0] only
// feeds cam+0xd8, no table touch. cam is a 0x200 synthetic buffer (max write
// +0xec+4 = 0xf0); rec is a 0xa0 read-only input (reads to 0x99). cam+0xec
// comes out 0 on both sides (unconditional store 0x004c4447); the double read
// of rec+0x71 into cam+0x48 AND cam+0x4c (0x004c4382/0x004c4388) shows in both
// dwords of the compared cam buffer. Globals touched: only [0x005bdef0]
// itself (same fixture value on both sides).
RE_SELFTEST(0x004c4080, "CCameraController_DeserializeFromSaveRecord", 150)
{
    uint8_t *cam  = (uint8_t *)st.buf(0, 0x200);
    uint8_t *rec  = (uint8_t *)st.buf(1, 0xa0);
    uint8_t *fx   = (uint8_t *)st.buf(2, 0x1000);
    uint8_t *fake = (uint8_t *)st.buf(3, 0x400);
    st.fill(cam, 0x200);
    st.fill(rec, 0xa0);
    st.fill(fake, 0x400);

    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};   // pQueueN
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};   // pLookupTableN
    uint8_t *queues = (uint8_t *)0x005E3100u;             // 5 x 0x18 CDynArray (.bss)
    uint8_t *tables = fx + 0x3c;                          // 5 x 32 dwords (in fx)
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + qOff[k]) = queues + k * 0x18;
        *(void **)(fx + tOff[k]) = tables + k * 128;
        uint8_t *q = queues + k * 0x18;
        int mode = (k == 0) ? (int)st.range(0, 3) : 0;     // see header comment
        *(int32_t *)(q + 0x08) = 8;                       // element size
        if (mode == 3) {
            *(void **)(fx + qOff[k]) = NULL;              // queue NULL -> tail
        } else if (mode == 2) {
            *(void **)(q + 0x00) = (uint8_t *)0x005E3200u; // used < capacity: no realloc
            *(int32_t *)(q + 0x04) = 1;
            *(int32_t *)(q + 0x0c) = 8;
            *(int32_t *)(q + 0x10) = 4;
            *(int32_t *)(q + 0x14) = 1;
        } else {
            *(void **)(q + 0x00) = NULL;                  // grow: realloc(0, n)
            *(int32_t *)(q + 0x04) = 4;                   // used == capacity
            *(int32_t *)(q + 0x0c) = 4;
            *(int32_t *)(q + 0x10) = 4;
            *(int32_t *)(q + 0x14) = (mode == 1) ? 0 : 1; // zero-fill the new tail?
        }
        for (int j = 0; j < 32; ++j)
            *(void **)(tables + k * 128 + j * 4) =
                (k != 0 || st.range(0, 2) != 0) ? fake + 0x40 + j * 0x20 : (void *)NULL;
    }
    // See the 0x004c3bf0 note: the malloc'd node pointer (CALL 0x00523420 at
    // 0x004c40c9/0x004c41cc) lands in the pQueue0 element array, and the grow
    // path re-points pQueue0 [q+0x00] at the realloc'd block - raw heap
    // values, ignored; the queue's used/capacity/chunk/flag and all cam
    // writes still compare.
    st.ignore(0x005E3100u, 4);      // pQueue0 [q+0x00] (realloc ptr after a grow)
    st.ignore(0x005E3200u, 0x40);   // pQueue0 element array (node ptrs)
    st.ignore(0x0056F900u, 0x800);   // heap allocator bookkeeping (see 0x004c3bf0)
    // Review 1126 CHECK 0x004c4080 regression arms (1/5 of cases): the fixup-table
    // POINTER is NULL. The id == -1 targets store to cam+0x00/+0x04 WITHOUT touching
    // the table (0x004c409c-40a2, 0x004c419c-41a5) - the fixed code passes these
    // (the fixup args are read only inside the != -1 arm, table load 0x004c40ad/
    // 0x004c41b0, lookup [ptr+0x28] 0x004c40b6, queue [ptr+0x00] 0x004c40e1); the
    // old call-site shape faulted on pFix->pLookupTable0 (NULL+0x28) where the
    // original stored 0. id != -1 with a NULL table faults at the lookup load
    // ([NULL+0x28] = read of 0x28) on BOTH sides -> paired, like the harness's
    // other fault cases.
    int nullTable = (st.range(0, 4) == 0);
    g_SavePointerFixupTable_5bdef0 = nullTable ? NULL : (CSavePointerFixupTable *)fx;

    rec[0x01] = (nullTable ? (st.range(0, 1) == 0) : (st.range(0, 3) == 0))
                    ? 0xff : (uint8_t)st.range(0, 31);  // -> cam+0x00
    rec[0x02] = (nullTable ? (st.range(0, 1) == 0) : (st.range(0, 3) == 0))
                    ? 0xff : (uint8_t)st.range(0, 31);  // -> cam+0x04

    st.call<void (__attribute__((thiscall)) *)(void *, const uint8_t *)>(cam, rec);
}

// T17 (session 237): differential self-test for
// src/game/savegame.cpp:CScriptVM_SerializeAIScriptToRecord (0x004c0d40,
// __thiscall(CScriptVM *self, uint8_t *rec), RET 4 (0x004c0fd0); asm
// 0x004c0d40-0x004c0fd0 read fully THIS session; record = the 0x1195-byte
// aiScript blob, sole caller CFortress_SerializeToSaveRecord 0x004c0bf6fd).
//
// Straight packing of the FORTRESS VM (ECX = CFortress.regBlock1b34 in the game):
// rec[0..9] scalars of self+0x00..0x14; rec[0xa] = WORD(self+0x18 pIp) -
// WORD(self+0xb0 pCodeBase) (0x004c0d72, no deref); 0x20 dwords rec+0xc =
// self+0x1c abStack; rec[0x8c] = byte(self+0x9c pStackPtr) - byte(self[0]) -
// 0x1c (SUB DL,AL at 0x004c0d90: AL = the VM's first byte, both dwords filled);
// rec+0x8d..0xcc = 0x10 dwords RAW from [self+0xb4] pRegsA (fortress count 0x10
// FIXED as the loop bound CMP ECX,0x40 at 0x004c0daf, nRegsA NOT consulted);
// four 16-iteration WORD loops over
// [self+0xcc]/+0xd4/+0xdc/+0xe4 arrays: entry NULL -> 0xffff else DEREF
// entry+0x28 / +0x164 / +0x14c / +0x1c8 low WORD -> rec+0xcd/0xd5/0xdd/0xe5;
// then the same for the 9 singleton fields self+0xf4..0x114 (three +0x28,
// two +0x164, two +0x14c, two +0x1c8, each NULL -> 0xffff) ->
// rec+0xed..0xfe; rec[0xff] = byte self+0x11c; 0x1000 bytes (MOV ECX,0x400
// dwords, 0x004c0f6f-0x004c0f80) rec+0x100..0x10ff = ALL 16 consoleLines from
// self+0x120 (the E loop's words rec+0x100..0x104 are thus overwritten - same
// final bytes on both sides); 16 bytes rec+0x1100 = self+0x1120 colors;
// 4 bytes rec+0x1110 = self+0x1131; 0x20 dwords rec+0x1115 = self+0x11f9.
// NO global touched, no CALLs (leaf).
// Fixture: VM 0x1284 buffer; pRegsA -> 0x100-byte array (entries RAW, may keep
// fill junk); pRegsB/C/D/E -> four 0x40 arrays, every entry NULL'd in 1/4 cases
// else -> ONE 0x400 fake object (max deref +0x1c8); the 9 singletons NULL'd in
// 1/4; rec 0x1198 buffer fully written and compared.
RE_SELFTEST(0x004c0d40, "CScriptVM_SerializeAIScriptToRecord", 150)
{
    uint8_t *vm   = (uint8_t *)st.buf(0, 0x1284);
    uint8_t *obj  = (uint8_t *)st.buf(1, 0x400);
    uint8_t *regA = (uint8_t *)st.buf(2, 0x100);
    uint8_t *regB = (uint8_t *)st.buf(3, 0x40);
    uint8_t *rec  = (uint8_t *)st.buf(4, 0x1198);
    st.fill(vm, 0x1284);
    st.fill(obj, 0x400);
    st.fill(regA, 0x100);            // RAW copy: entries never dereferenced
    st.fill(regB, 0x40);
    uint8_t *regC = (uint8_t *)st.buf(5, 0x40);
    uint8_t *regD = (uint8_t *)st.buf(6, 0x40);
    uint8_t *regE = (uint8_t *)st.buf(7, 0x40);
    st.fill(regC, 0x40);
    st.fill(regD, 0x40);
    st.fill(regE, 0x40);

    *(void **)(vm + 0xb4) = regA;
    const int arrOff[4] = {0xcc, 0xd4, 0xdc, 0xe4};
    uint8_t *arrs[4] = { regB, regC, regD, regE };
    for (int k = 0; k < 4; ++k) {
        *(void **)(vm + arrOff[k]) = arrs[k];
        for (int i = 0; i < 16; ++i)
            *(void **)(arrs[k] + i * 4) = (st.range(0, 3) != 0) ? obj : NULL;
    }
    const int sgOff[9] = {0xf4, 0xf8, 0xfc, 0x100, 0x104, 0x108, 0x10c, 0x110, 0x114};
    for (int k = 0; k < 9; ++k)
        *(void **)(vm + sgOff[k]) = (st.range(0, 3) != 0) ? obj : NULL;

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(vm, rec);
}

// T17 (session 237): differential self-test for
// src/game/savegame.cpp:CScriptVM_SerializeMissionScriptToRecord (0x004c0fe0,
// __thiscall(CScriptVM *self, uint8_t *rec), RET 4 (0x004c12a6); asm
// 0x004c0fe0-0x004c12a6 read fully THIS session; record = the 0x12E1-byte
// mission-script blob, sole caller 0x004be1f5 with ECX = g_MissionScriptVM
// 0x005bdeac). Leaf, no globals.
//
// Same head as 0x004c0d40 (scalars, WORD pIp-pCodeBase diff at 0x004c1011,
// 0x20 dwords abStack, pStackPtr byte math at 0x004c102f-1036, 0xffff NULL
// arms) with MISSION counts: pRegsA 0x40 dwords (CMP ECX,0x100 0x004c104e ->
// rec+0x8d..0x18c); B/C/D loops 0x40 entries (rec+0x18d/0x1ad/0x1cd, 64 WORDs
// each), E loop 0x10 entries (rec+0x1ed) - the D words and E words OVERLAP
// (D ends 0x24c > E start 0x1ed: E runs last and rewrites rec+0x1ed..0x20c;
// identical on both sides); singletons rec+0x1f5..0x206; rec[0x207] = byte
// self+0x11c; console 0x1000 bytes rec+0x208 (overwrites through 0x607);
// colors 16 bytes rec+0x1208; rec[0x1218] = byte self+0x1135 (bFlag1135, NOT
// the AI twin's 0x1131 loop); 3 x 0x40-byte objective blobs self+0x1139/
// 0x1179/0x11b9 -> rec+0x1219/0x1259/0x1299 (0x10 dwords each);
// rec+0x12d9/0x12dd = self+0x127c/0x1280.
// Fixture: pRegsA -> 0x100 RAW; pRegsB/C/D -> three 0x100 arrays (64 dwords),
// pRegsE -> 0x40; every B/C/D/E entry NULL in 1/4 else ONE 0x400 fake object;
// the 9 singletons NULL'd in 1/4; rec 0x12e4 buffer, fully written + compared.
RE_SELFTEST(0x004c0fe0, "CScriptVM_SerializeMissionScriptToRecord", 150)
{
    uint8_t *vm   = (uint8_t *)st.buf(0, 0x1284);
    uint8_t *obj  = (uint8_t *)st.buf(1, 0x400);
    uint8_t *regA = (uint8_t *)st.buf(2, 0x100);
    uint8_t *regB = (uint8_t *)st.buf(3, 0x100);
    uint8_t *regC = (uint8_t *)st.buf(4, 0x100);
    uint8_t *regD = (uint8_t *)st.buf(5, 0x100);
    uint8_t *regE = (uint8_t *)st.buf(6, 0x40);
    uint8_t *rec  = (uint8_t *)st.buf(7, 0x12e4);
    st.fill(vm, 0x1284);
    st.fill(obj, 0x400);
    st.fill(regA, 0x100);            // RAW copy, entries never dereferenced
    st.fill(regB, 0x100);
    st.fill(regC, 0x100);
    st.fill(regD, 0x100);
    st.fill(regE, 0x40);

    *(void **)(vm + 0xb4) = regA;
    const int arrOff[4] = {0xcc, 0xd4, 0xdc, 0xe4};
    const int arrN[4] = { 64, 64, 64, 16 };
    uint8_t *arrs[4] = { regB, regC, regD, regE };
    for (int k = 0; k < 4; ++k) {
        *(void **)(vm + arrOff[k]) = arrs[k];
        for (int i = 0; i < arrN[k]; ++i)
            *(void **)(arrs[k] + i * 4) = (st.range(0, 3) != 0) ? obj : NULL;
    }
    const int sgOff[9] = {0xf4, 0xf8, 0xfc, 0x100, 0x104, 0x108, 0x10c, 0x110, 0x114};
    for (int k = 0; k < 9; ++k)
        *(void **)(vm + sgOff[k]) = (st.range(0, 3) != 0) ? obj : NULL;

    st.call<void (__attribute__((thiscall)) *)(void *, uint8_t *)>(vm, rec);
}

// T17 (session 237): differential self-test for
// src/game/savegame.cpp:SavePointerFixupTable_ResolveAllPendingFixups
// (0x004c55e0, NO arguments, plain RET 0x004c581e; asm 0x004c55e0-0x004c582a
// read fully THIS session; sole caller 0x004c4460 at 0x004c551d; callee
// 0x004352b0 = CDynArray GetAt: EAX = &data[elemSize*idx]).
//
// Five fixup-queue passes over the struct at [0x005bdef0] (chunk-6 layout
// confirmed AGAIN by the field reads: queues at +0x00/+0x08/+0x10/+0x18/+0x20,
// lookup tables at +0x28 pLT0, +0x2c pLT1, +0x30 pLT2, +0x34 pLT3, +0x38 pLT4):
// for queue k, EBX = count = [q+0x4] (0 if q NULL, JLE skips); for i in
// 0..EBX-1: element = [GetAt(q,i)] (slot holds a POINTER to a fixup record);
// id = MOVSX WORD [element+0x00] (NO bounds test - fixture keeps id in
// -39..31 with the tables placed so negative reads stay inside fx); the pass
// writes *(DWORD*)[element+0x04] = pLTk[id] (element+0x4 is a DEST POINTER,
// dereferenced UNGUARDED for the store - every record points it at a private
// dword in fx). The queue2 pass computes the element address inline with the
// i<count guard at 0x004c581f (same result as GetAt).
// Fixture: fx buffer holds struct+queues(5x0x18, elemSize 4)+
// tables(5x32 dwords of arbitrary values - only COPIED, never deref'd here)
// +slot arrays(5x32 dwords)+records(5x8x8 B: WORD id, pad, dest dword ptr)
// +dest dwords. Counts 0..8 per queue, queue ptr NULL in 1/6.
// [0x005bdef0]=fx on both sides; every global touch is fx itself; all written
// dest dwords live in fx (compared).
// M135g (session 507): 56/77 -> expect 62/77. The 21 blocks the old fixture
// missed are the inlined Container_GetAt guard arms of the four inline passes.
// 15 of them are statically DEAD for this function (the loop counters count up
// from 0 so the negative-index DEC arms at 0x004c567a/0x004c56c3/0x004c56ed/
// 0x004c5741/0x004c576b/0x004c57c7/0x004c57f1 never run, and the pass +0x10
// guard blocks at 0x004c566e/0x004c5828 are shadowed by the guarded CALL
// 0x004352b0 which faults/returns 0 earlier). The other 6 -
// 0x004c56bb/0x004c56ce (queue +0x08), 0x004c5739/0x004c574c (+0x18),
// 0x004c57bf/0x004c57d2 (+0x20) - run when an earlier iteration's
// *ppFieldToPatch store zeroed the queue-POINTER slot of the struct
// (fx+0x08/0x18/0x20) or the queue's nCount (q+4): the guard then yields a
// NULL element-slot pointer and the next MOV dereferences address 0, aborting
// the whole function (later passes do not run). The faulting record's table
// value is forced to 0. ~1/8 of the cases fault (each covers exactly one
// guard block across the 200/150 cases); the rebuilt C was rewritten this
// session to mirror those reload/guard/fault semantics (old cached-queue form
// completed all passes without faulting = divergence).
RE_SELFTEST(0x004c55e0, "SavePointerFixupTable_ResolveAllPendingFixups", 150)
{
    uint8_t *fx = (uint8_t *)st.buf(0, 0x2000);
    st.fill(fx, 0x2000);

    const int qOff[5] = {0x00, 0x08, 0x10, 0x18, 0x20};
    const int tOff[5] = {0x28, 0x2c, 0x30, 0x34, 0x38};
    uint8_t *queues = fx + 0x100;                 // 5 x 0x18 headers
    uint8_t *tables = fx + 0x200;                 // 5 x 32 dwords
    uint8_t *slots  = fx + 0x600;                 // 5 x 32 element ptrs
    uint8_t *recs   = fx + 0x900;                 // 5 x 8 records, 8 B each
    uint8_t *dests  = fx + 0xC00;                 // 40 dest dwords
    int faultK = -1;                              // k of 1(+0x08), 3(+0x18), 4(+0x20)
    if (st.range(0, 7) == 0) {
        int fk = (int)st.range(0, 2);
        faultK = (fk < 2) ? 1 + 2 * fk : 4;
    }
    int faultMode = (int)st.range(0, 1);          // 0: null queue slot, 1: null nCount
    for (int k = 0; k < 5; ++k) {
        *(void **)(fx + tOff[k]) = tables + k * 0x80;
        for (int i = 0; i < 32; ++i)              // arbitrary values
            *(uint32_t *)(tables + k * 0x80 + i * 4) = 0xAA00u + (uint32_t)(k * 32 + i);
        if (k == faultK)
            *(uint32_t *)(tables + k * 0x80 + 3 * 4) = 0;   // record 0 stores 0
        if (st.range(0, 5) == 0 && k != faultK) { // 1/6: queue absent
            *(void **)(fx + qOff[k]) = NULL;
            continue;
        }
        uint8_t *q = queues + k * 0x18;
        *(void **)(fx + qOff[k]) = q;
        *(void **)(q + 0x00) = slots + k * 0x80;
        int cnt = (int)st.range(0, 8);
        if (k == faultK)
            cnt = 2 + (int)st.range(0, 6);        // iter 0 stores, iter 1 faults
        *(int32_t *)(q + 0x04) = cnt;
        *(int32_t *)(q + 0x08) = 4;               // elemSize
        for (int i = 0; i < 8; ++i) {
            uint8_t *r = recs + (k * 8 + i) * 8;
            *(void **)(slots + k * 0x80 + i * 4) = r;
            int id = (st.range(0, 7) == 0) ? -(int)st.range(0, 39)
                                           : (int)st.range(0, 31);
            *(int16_t *)(r + 0x00) = (int16_t)id;
            void *dp = (void *)(dests + (k * 8 + i) * 4);    // dest, written unguarded
            if (k == faultK && i == 0) {
                *(int16_t *)(r + 0x00) = 3;       // the zeroed entry above
                dp = (faultMode == 0) ? (void *)(fx + qOff[k]) : (void *)(q + 4);
            }
            *(void **)(r + 0x04) = dp;
        }
    }
    g_SavePointerFixupTable_5bdef0 = (CSavePointerFixupTable *)fx;

    st.call<void (*)()>();
}

// T17 (session 237): differential self-test for
// src/game/savegame.cpp:CFortress_SerializeToSaveRecord (0x004bed60,
// __thiscall(CFortress *self, SSaveFortressRecord *pRec), RET 4 (0x004bf707);
// body map = src/game/savegame.cpp:1695-1918 rebuilt in session 179 with the
// COMPLETE asm dump (every deref below carries its site there); the only CALL
// is the tail 0x004c0d40 with ECX = [fort+0x1b34] regBlock1b34 and arg
// rec+0x273a (0x004bf6f0-0x004bf6fd) - self-tested separately above).
//
// Dereference sites (everything else is RAW scalar/memcpy copy):
//  hud18(+0x18)/hud1c(+0x1c) -> [p+0x14] DWORD low WORD; proj1ac/proj1b0 ->
//  saveId1c8; guided[8]@+0x1b4 guided by int32 guidedCount(+0x1d4, RE-READ per
//  iteration NO cap - fixture keeps it -4..7 so g[i] stays inside guided[8]);
//  field41c(+0x41c) is a POINTER memcpy'd 0x18 bytes UNCONDITIONALLY (0x004befbf);
//  queue530@+0x530 (64 x 0x58 entries INSIDE the fort buffer, ends +0x1b30)
//  guided by MOVSX byte queueCount528(+0x528): per entry compDef def-ptr
//  address-math ONLY (/0x268 magic vs 0x00576988, like chunk 5 - NULL -> -1,
//  table entry, below table, or raw fill junk: never deref'd), apComps[8]@+0x24
//  -> saveId14c (NULL -> -1), node54@+0x54 -> [p+0x14] DWORD (NULL -> -1);
//  field1c00 -> saveId164 DWORD (NULL -> -1); four target lists: +0x1c38 and
//  +0x1c78 are CFortress* x8 -> BYTE [p+0x28] entityId28, +0x1cb8/+0x1cf8
//  CEditorPlacedObject* x8 -> WORD saveId164, each with a parallel 8-dword
//  RAW data block (+0x1c58/1c98/1cd8/1d18) and MOVSX byte counts +0x1d38..
//  (fixture -8..7, negatives skip the loop); [fort+0x1b34] -> the fortress
//  CScriptVM (0x1284, same AI-serializer fixture rules); hexFlags@+0x5784
//  copied 1024 dwords RAW.
// NO globals touched; one fake 0x400 object serves every deref (max +0x1c8).
// rec = 0x38d0 buffer (record 0x38cf: dwords at +0x01d.. gated by
// buildActive14c, +0x156b byte + 0x32-dword block from fort+0x1b38, AI blob
// +0x273a written by the tail call - all compared after both sides).
RE_SELFTEST(0x004bed60, "CFortress_SerializeToSaveRecord", 100)
{
    uint8_t *fort = (uint8_t *)st.buf(0, 0x6800);  // hexFlags to +0x6784, queue to +0x1b30
    uint8_t *obj  = (uint8_t *)st.buf(1, 0x400);   // one fake for every small deref
    uint8_t *vm   = (uint8_t *)st.buf(2, 0x1284);  // fortress CScriptVM
    uint8_t *regA = (uint8_t *)st.buf(3, 0x100);
    uint8_t *regs = (uint8_t *)st.buf(4, 0x100);   // B,C,D,E 16 dwords each
    uint8_t *rec  = (uint8_t *)st.buf(5, 0x38d0);
    st.fill(fort, 0x6800);
    st.fill(obj, 0x400);
    st.fill(vm, 0x1284);
    st.fill(regA, 0x100);
    st.fill(regs, 0x100);

    #define PTR(fld) *(void **)(fort + (fld)) = (st.range(0, 3) != 0) ? obj : NULL
    PTR(0x18); PTR(0x1c); PTR(0x1ac); PTR(0x1b0);            // hud18/1c, proj1ac/1b0
    for (int i = 0; i < 8; ++i) PTR(0x1b4 + i * 4);          // guided[]
    *(int32_t *)(fort + 0x1d4) = (int32_t)st.range(0, 11) - 4;  // guidedCount -4..7
    *(void **)(fort + 0x41c) = obj;                          // memcpy src, NO guard
    *(uint8_t *)(fort + 0x528) = (uint8_t)st.range(0, 64);   // repair-queue count
    for (int e = 0; e < 64; ++e) {
        uint8_t *qi = fort + 0x530 + e * 0x58;
        switch (st.range(0, 3)) {                            // compDef: math only
        case 0: *(void **)(qi + 0x00) = NULL; break;
        case 1: *(void **)(qi + 0x00) =
                    g_unitRecordBlock_576988 + (int32_t)st.range(0, 305) * 0x268; break;
        case 2: *(void **)(qi + 0x00) =
                    g_unitRecordBlock_576988 - (int32_t)st.range(1, 400) * 0x268; break;
        default: break;                                     // raw fill pointer
        }
        for (int j = 0; j < 8; ++j)                          // apComps -> +0x14c
            *(void **)(qi + 0x24 + j * 4) = (st.range(0, 3) != 0) ? obj : NULL;
        *(void **)(qi + 0x54) = (st.range(0, 3) != 0) ? obj : NULL;  // node54 -> +0x14
    }
    PTR(0x1c00);                                             // field1c00 -> +0x164 DWORD
    // 4 lists x 8 ptrs at +0x1c38/+0x1c78/+0x1cb8/+0x1cf8, each followed by its
    // 8-dword RAW block. HC4 (2026-11-12): the old loop set 32 CONSECUTIVE dwords
    // from +0x1c38, i.e. lists 1 and 2 and their raw blocks; the pointers of
    // lists 3 and 4 stayed random fill and 69 of 100 cases faulted on
    // `MOV ESI,[ESI+0x164]` (0x004bf5ae / 0x004bf5f8). The raw blocks keep
    // their fill now (they are only copied).
    for (int l = 0; l < 4; ++l)
        for (int k = 0; k < 8; ++k)
            *(void **)(fort + 0x1c38 + l * 0x40 + k * 4) = (st.range(0, 3) != 0) ? obj : NULL;
    for (int k = 0; k < 4; ++k)                              // MOVSX byte counts
        *(int8_t *)(fort + 0x1d38 + k * 4) = (int8_t)((int32_t)st.range(0, 15) - 8);
    #undef PTR

    // fortress VM block + its AI-serializer fixture (st 004c0d40 rules)
    *(void **)(fort + 0x1b34) = vm;
    *(void **)(vm + 0xb4) = regA;
    for (int k = 0; k < 4; ++k) *(void **)(vm + 0xcc + k * 8) = regs + k * 0x40;
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 16; ++i)
            *(void **)(regs + k * 0x40 + i * 4) = (st.range(0, 3) != 0) ? obj : NULL;
    const int sgOff[9] = {0xf4, 0xf8, 0xfc, 0x100, 0x104, 0x108, 0x10c, 0x110, 0x114};
    for (int k = 0; k < 9; ++k)
        *(void **)(vm + sgOff[k]) = (st.range(0, 3) != 0) ? obj : NULL;

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(fort, rec);
}

// ============================================================================
// M136m chunk (session 439): blind-function audit of 8 savegame.cpp functions.
// Pack asm + Ghidra bodies (0x004de2c0 VFS_NotifyWrite, 0x004578f0/0x00457930
// layer walks, 0x0047fa50 UI-tree walk) read THIS session; every address below
// comes from those. Tests use st.buf slots 0..7 ONLY and carve arenas inside
// slots (RE_NOTES lesson from session 438).
// ============================================================================
#include "../game/savegame.h"       // CSaveGameManager (0x74), CSavePointerFixupTable,
                                    // SpecialPlacedObjArray8
#include "../game/world_editor.h"   // CEditorLayer (g_EditorLayers chain heads)

// --- 0x004be8b0 CSaveGameManager_WriteHeaderChunk (TEST) -------------------
// asm (pack, this session): the 0x10-byte chunk header goes out through the
// stream vtable CALL [EAX+0x2c] at 0x004be8e8; its result only reaches
// VFS_NotifyWrite 0x004de2c0 (0x004be8ef). Ghidra 0x004de2c0 THIS session: it
// walks the listener table 0x005e5d18..0x005e5d24 (4 dwords) and calls
// (**slot)(0, [pFile+4], count) - the body zeroes those 4 slots, so both
// notify calls (0x004be8ef, 0x004bea21) are no-ops. mgr = the 0x74-byte
// CSaveGameManager (savegame.h), fully randomized; the function writes
// +0x00..+0x43 only: eight byte globals -> +0x00..0x05/0x07 (0x004be8f4-943),
// mgr's own +0x44..+0x66 WORD copies -> +0x07..+0x1b (0x004be924-982),
// wObjId64 + MOVSX(g_abSlotStates_5b6ea8[i]) -> +0x1c..+0x37 (one loop
// 0x004be98b-a5), WORD [0x005b6f58] -> +0x3c (0x004be9a7-a9), the elapsed
// clock: the body pins g_ClockPauseCount_5bd960 = 1 so the 0x004be9ba arm
// (MOV EAX,[0x005bd964]) ALWAYS runs and the non-deterministic timeGetTime arm
// CALL [0x006007b0] at 0x004be9c1 is never taken (only the paused arm is
// covered by design). Camera index = (cam-base) divided by 0xFC twice with the
// unsigned second division (0x004be9d0-08, double bug): both globals random.
// Fog byte 0x004bea0b. The second stream write's (self,0x44) result is the
// return (TEST/SETNZ 0x004bea26-2a); the mock vtable +0x2c returns
// s_sgMockWriteRet ? count : 0, so both returns occur. No float ops (only the
// constant 0x3f851eb8); mgr buffer + return value are compared.
static uint32_t s_sgMockWriteRet = 1;
static uint32_t __attribute__((thiscall)) sg_MockStreamWrite(
    void * /*pFile*/, const void * /*buf*/, uint32_t /*size*/, uint32_t count)
{
    return s_sgMockWriteRet ? count : 0;
}

RE_SELFTEST(0x004be8b0, "CSaveGameManager_WriteHeaderChunk", 200)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x74);
    st.fill(mgr, 0x74);

    uint8_t *pFile = (uint8_t *)st.buf(1, 64);          // zeroed + vtable slot +0
    uint32_t *vt   = (uint32_t *)st.buf(2, 16 * 4);     // zeroed mock vtable
    vt[0x2c / 4] = (uint32_t)(uintptr_t)&sg_MockStreamWrite;
    *(uint32_t **)pFile = (uint32_t *)(uintptr_t)vt;

    // VFS_NotifyWrite listener table (Ghidra 0x004de2c0 loop): NULL on both sides
    for (int k = 0; k < 4; ++k)
        *(uint32_t *)(uintptr_t)(0x005e5d18 + k * 4) = 0;

    s_sgMockWriteRet = (uint32_t)st.range(0, 1);

    g_WorldId_544e94             = (int32_t)st.rand();
    g_MissionNumber_574b30       = (int32_t)st.rand();
    g_wCurrentBiomeId            = (int16_t)st.rand();
    g_nGameMode3                 = (int32_t)st.rand();
    g_nGameType_5b9a1c           = (int32_t)st.rand();
    g_IsMultiplayer_574b38       = (int32_t)st.rand();
    g_IsSinglePlayerCustom_574b34 = (int32_t)st.rand();
    g_nHudScriptIndex_5b6f58     = (int32_t)st.rand();
    st.fill(g_abSlotStates_5b6ea8, 8);
    g_ClockPauseCount_5bd960     = 1;                   // pin the paused-clock arm
    g_ClockPausedAt_5bd964       = (uint32_t)st.rand();
    // raw dword stores (the macros type these as CCameraController *; the asm
    // loads them as plain dwords at 0x004be9d0/0x004be9d6)
    *(uint32_t *)(uintptr_t)&g_pCameraBase_5bde7c       = (uint32_t)st.rand();
    *(uint32_t *)(uintptr_t)&g_pCameraController_5bde80 = (uint32_t)st.rand();
    g_FogMode_00566d18           = (int32_t)st.rand();

    st.ret(st.call<uint8_t (__attribute__((thiscall)) *)(void *, void *)>(mgr, pFile));
}

// --- 0x004bea40 CSaveGameManager_AssignSequentialSaveIds (TEST) -----------
// asm (pack, this session): fortress chain [0x00574c80] walked via +0x00
// (entityId +0x28 = nFort++ 0x004bea6f-79; cached componentCount +0x3d8c,
// inner loop guard RE-READS +0x3d8c (0x004bea83, dead XOR arm), components
// +0x3d90[i] -> saveId +0x14c = nComp++ 0x004bea98-9e; proj list +0xd4 chain
// -> +0x1c8 = nProj++ 0x004beaae); the three global lists [0x005acc40]/
// [0x005acc08]/[0x005acbd8] (+0x1c8 stores 0x004beaca/004beae0/0x004beaf6);
// the editor-layer walk CALL 0x004578f0 (0x004beb0c) / 0x00457930 (0x004beb2e)
// with mode 6 - Ghidra THIS session: gate = layer head (+0) non-NULL and
// mode-6 layer in {0,2,3} (WorldEditor_DoesLayerMatchFilter 0x00457980), GetFirst returns g_EditorLayers[lay].
// head, GetNext chains through the object's own +0x00 and re-starts at the
// next layer index when the chain ends; saveId lands at +0x164 (0x004beb1a).
// Six UNGUARDED thiscall 0x0047fa50 walks on roots [0x005b6f5c], [0x005b70dc],
// [0x005b6ec4], [0x005b7088], [0x005b70d4], [0x005b6e8c] (0x004beb42-92):
// Ghidra THIS session shows NO NULL guard (writes this+0x14 first), so every
// root gets a mock node; child list +0xc, sibling +0x8, id +0x14. Root +0x14
// (after assignment) -> wUiRootId58[0..5] (0x004beba0-004bec11, -1 arm only
// for NULL roots = not reachable); g_apSpecialPlacedObjs_5b6f28[0..7] ->
// wObjId64 (0x004bec1d-2e, NULL -> -1 arm both); five counters -> +0x44..+0x54
// (0x004bec4a-57). No heap, no file I/O anywhere in the body.
RE_SELFTEST(0x004bea40, "CSaveGameManager_AssignSequentialSaveIds", 150)
{
    uint8_t *mgr = (uint8_t *)st.buf(0, 0x74);
    st.fill(mgr, 0x74);
    uint8_t *forts  = (uint8_t *)st.buf(1, 0x7b80);   // 2 x CFortress (+0x3d90 view)
    uint8_t *objs   = (uint8_t *)st.buf(2, 0x1000);   // comps (0x160) + projs (0x1d0)
    uint8_t *placed = (uint8_t *)st.buf(3, 0x500);    // 3 editor objects (to +0x164)
    uint8_t *nodes  = (uint8_t *)st.buf(4, 0x100);    // 8 UI tree nodes (to +0x14)
    st.fill(forts, 0x7b80);
    st.fill(objs, 0x1000);
    st.fill(placed, 0x500);
    st.fill(nodes, 0x100);

    uint8_t *f1 = forts, *f2 = forts + 0x3dc0;
    *(void **)(f1 + 0x00) = f2;                       // +0x00 next walk
    *(void **)(f2 + 0x00) = NULL;
    *(int32_t *)(f1 + 0x3d8c) = st.range(0, 3);       // componentCount arms 0..3
    *(int32_t *)(f2 + 0x3d8c) = st.range(0, 2);
    *(void **)(f1 + 0x3d90) = objs;                   // comp pointer array (3)
    *(void **)(f2 + 0x3d90) = objs;
    for (int k = 0; k < 3; ++k)
        *(void **)(objs + k * 4) = objs + 0x20 + k * 0x160;
    uint8_t *pj1 = objs + 0x440, *pj2 = objs + 0x610;
    uint8_t *pjA = objs + 0x7e0, *pjC1 = objs + 0x9b0, *pjC2 = objs + 0xb80;
    *(void **)(f1 + 0xd4) = pj1;                      // fort1 projectile chain
    *(void **)pj1 = pj2;
    *(void **)pj2 = NULL;
    *(void **)(f2 + 0xd4) = NULL;
    g_pEntityListHead_574c80 = (CFortress *)f1;
    g_pObjListA_5acc40 = (CProjectileOrEffect *)pjA;  // A: 1 node, B: NULL, C: 2
    *(void **)pjA = NULL;
    g_pObjListB_5acc08 = NULL;
    g_pObjListC_5acbd8 = (CProjectileOrEffect *)pjC1;
    *(void **)pjC1 = pjC2;
    *(void **)pjC2 = NULL;

    // editor layer chain (mode 6 accepts layers {0,2,3}; others gated OFF by
    // the head==0 check in WorldEditor_DoesLayerMatchFilter (0x00457980) - Ghidra this session)
    uint8_t *pl1 = placed, *pl2 = placed + 0x180, *pl3 = placed + 0x300;
    *(void **)pl1 = pl2;                              // chain via obj +0x00
    *(void **)pl2 = pl3;
    *(void **)pl3 = NULL;
    for (int k = 0; k < 6; ++k)
        g_EditorLayers[k].head = (k == 0) ? (CEditorPlacedObject *)pl1 : NULL;

    // 6 non-NULL UI roots (0x0047fa50 has NO NULL guard) + a child/sibling pair
    for (int k = 0; k < 8; ++k) {
        *(void **)(nodes + k * 0x20 + 0x08) = (k == 6) ? (void *)(nodes + 7 * 0x20) : NULL;
        *(void **)(nodes + k * 0x20 + 0x0c) = (k == 0) ? (void *)(nodes + 6 * 0x20) : NULL;
    }
    g_uiBuildTree2    = (void *)nodes;                 // root 0, n0 -> child n6 -> sib n7
    g_pUIWindowRoot1  = (CUIWindow *)(nodes + 0x20);
    g_pUIWindowRoot2  = (CUIWindow *)(nodes + 0x40);
    g_pUIWindowRoot3  = (CUIWindow *)(nodes + 0x60);
    g_pUIWindowRoot4  = (CUIWindow *)(nodes + 0x80);
    g_pUIWindowRoot5  = (CUIWindow *)(nodes + 0xa0);

    for (int k = 0; k < 8; ++k)                       // special placed objects
        g_apSpecialPlacedObjs_5b6f28[k] =
            (k == 0) ? (CEditorPlacedObject *)pl1
                     : (k == 1) ? (CEditorPlacedObject *)pl3 : NULL;

    st.call<void (__attribute__((thiscall)) *)(void *)>(mgr);
}

// --- 0x004c12b0 CScriptVM_DeserializeAIScriptFromRecord (TEST) ------------
// asm (pack, this session): plain record->vm copies (bytes MOVSX'd, words
// MOVSX/ZX'd per site - see the field comments) then the inline fixup shape:
// id WORD == -1 -> NULL; else lookup [mgr+0x28/0x2c/0x30/0x34][MOVSX(id)] ->
// store, ELSE Mem_Alloc 8-byte entry + CDynArray_InsertAt (0x00523420 at
// 0x004c1370/0x004c13ef/0x004c1470/0x004c14f1, 0x00409c40 at 0x004c138f...).
// The body fills ALL FIVE lookup tables (mgr +0x28..+0x38) with 32 non-NULL
// entries and pins every id WORD to -1 or 0..31, so the queue/heap path
// (0x00523420, 0x00409c40) is never taken - same rule as the helper
// 0x004c1fd0 calls at 0x004c17bf/0x004c17d5 (CX = rec+0xfb/0xfd).
// Registers per asm, NOT per the Q0091 note (which lists A..D only - the loop
// at 0x004c14b9 reads vm+0xe4 = FIFTH array, pRegsE; missing it faults every
// case): codeBase vm+0xb0 (pIp = codeBase + ZX word rec+0xa, no deref),
// regA vm+0xb4 (16 dwords from rec+0x8d, loop bound CMP EAX,0x40 re-reads
// vm+0xb4 every iteration 0x004c131b), then vm+0xcc/0xd4/0xdc/0xe4 = arrays
// B..E, 4 entries each from rec+0xcd/0xd5/0xdd/0xe5; singletons vm+0xf4..
// +0x10c from rec+0xed..0xf9; vm+0x110/0x114 via helper 0x004c1fd0.
// rec[0x8c] -> pStackPtr = self+0x1c+(int8)byte (store vm+0x9c only);
// abStack memcpy vm+0x1c <- rec+0xc 0x80B; consoleWriteIdx = MOVSX byte rec
// +0xff -> vm+0x11c; consoleLines 0x1000 bytes vm+0x120 <- rec+0x100 (REP
// MOVSD 0x400); colors 4 dwords vm+0x1120 <- rec+0x1100; vm+0x1130 = BYTE
// rec+0x1114 (the faithful never-written byte); vm+0x1131..34 = rec+0x1110..
// (loop i<4); vm+0x1135 = 0 (constant 0x004c184f); label 0x80B vm+0x11f9 <-
// rec+0x1115. Buffers (vm, rec, fix) are compared; the vm untouched spans keep
// their identical fill.
RE_SELFTEST(0x004c12b0, "CScriptVM_DeserializeAIScriptFromRecord", 200)
{
    uint8_t *vm  = (uint8_t *)st.buf(0, 0x1400);       // 0x1284 CScriptVM + sub-arrays
    uint8_t *rec = (uint8_t *)st.buf(1, 0x1200);       // 0x1195 record
    uint8_t *fix = (uint8_t *)st.buf(2, 0x300);        // fixup table + 5 lookup tables
    st.fill(vm, 0x1400);
    st.fill(rec, 0x1200);

    // sub-arrays carved at the tail of slot 0 (st.buf slots 0..7 only)
    uint8_t *codeBase = vm + 0x1284, *regA = vm + 0x1310;
    uint8_t *arrE = vm + 0x1350, *arrD = vm + 0x1360, *arrC = vm + 0x1370, *arrB = vm + 0x1380;
    *(void **)(vm + 0xb0) = codeBase;
    *(void **)(vm + 0xb4) = regA;
    *(void **)(vm + 0xcc) = arrB;
    *(void **)(vm + 0xd4) = arrC;
    *(void **)(vm + 0xdc) = arrD;
    *(void **)(vm + 0xe4) = arrE;

    CSavePointerFixupTable *mgrFix = (CSavePointerFixupTable *)fix;
    __builtin_memset(fix, 0, sizeof(CSavePointerFixupTable));   // queues stay NULL
    for (int t = 0; t < 5; ++t) {
        void **tbl = (void **)(fix + 0x40 + t * 0x80);
        for (int i = 0; i < 32; ++i)
            tbl[i] = (void *)(uintptr_t)(0x10000 + t * 0x1000 + i * 4);
        *(&mgrFix->pLookupTable0 + t) = tbl;
    }
    g_SavePointerFixupTable_5bdef0 = mgrFix;

    // pin every id WORD (rec+0xcd..0x10f, the B/C/D/E arrays, the 6 inline
    // singletons and both 0x004c1fd0 words) to -1 or 0..31: table hits or
    // NULL only, Mem_Alloc 0x00523420 never reached
    for (uint32_t off = 0xcd; off + 1 < 0x110; off += 2)
        *(int16_t *)(rec + off) =
            (int16_t)((st.range(0, 3) == 0) ? -1 : st.range(0, 31));

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(vm, rec);
}

// --- SKIPS for this chunk (reasons verified against the pack asm / Ghidra
// bodies this session) ------------------------------------------------------
// RE_SELFTEST_SKIP(0x004be140): real file I/O through the CFileManager
// singleton: entry open CALL 0x004dbcf0 at 0x004be168 with ECX=[0x005eaec0]
// (0x004be158), stream vtable writes CALL [EDX+0x2c] (0x004be1cb, 0x004be2f2,
// 0x004be391, 0x004be516), heap 0x00523420 at 0x004be1e4/0x004be30b freed at
// 0x004be214/0x004be34d, close CALL 0x004dbd80 at 0x004be539; the success
// path additionally runs the whole chunk chain (0x004bea40, 0x004be8b0,
// 0x004c0fe0, 0x004bec70, 0x004c3060, 0x004c3a40, 0x004c5cb0, 0x004c3ea0,
// 0x004c6e30, 0x004c6f30 per its asm).
// RE_SELFTEST_SKIP(0x004be560): the only call is Savegame_Load CALL 0x004be5e0
// at 0x004be568, and that function opens the file before anything else (see
// 0x004be5e0 skip); no arm of 0x004be560 runs without real VFS I/O.
// RE_SELFTEST_SKIP(0x004be5e0): opens the file on entry (CALL 0x004dbcf0 at
// 0x004be600, ECX=[0x005eaec0] at 0x004be5ef), then drives the returned VFS
// stream through its vtable: read CALL [EDX+0x20] (0x004be630, 0x004be68f),
// seek CALL [EDX+0x10] (0x004be77d, 0x004be7df/0x004be7e1), notify-read
// 0x004de290 (0x004be639), close 0x004dbd80 (0x004be800/0x004be81c/0x004be840)
// - a fixture would have to re-implement the CFileManager open + stream
// object, which is the harness this audit defers.
// RE_SELFTEST_SKIP(0x004bec70): heap record - CALL 0x00523420 (0x004bec84)
// allocates the 0x38cf buffer, its address is handed to the serializer
// 0x004bed60 (0x004beca9), the stream vtable writes and the free
// 0x00523220 (0x004bed47); the rest of the success path is
// CFortress_WriteComponentsChunk 0x004c22d0 (0x004bed20) and
// CSaveGameManager_WriteProjectileListChunk 0x004c3060 (0x004bed3f, ECX=
// [0x005bdf1c] at 0x004bed39), both heap users on every non-empty list.
// RE_SELFTEST_SKIP(0x004bf710): the pack asm dump ends mid-body at 0x004bfc2c
// but the function runs to ~0x004c0d2e (its 0x004c12b0 call, per its callee
// list): the remaining ~0x700 bytes were NOT read this session, and no
// address may go into a fixture unseen. On the verified part alone the
// fixture is 0x38cf record x ~0x2700 fortress with five fully populated
// lookup tables: every unresolved id WORD hits Mem_Alloc 8-byte fixup
// entries 0x00523420 (0x004bf76d, 0x004bf871, 0x004bf999, 0x004bfa9f,
// 0x004bfbc8 ...) grown through 0x005231c0/0x00527ee0, and the faithful
// unbounded loops (guided list gated on MOVSX rec byte at 0x004bfb6c,
// repair queue, four target lists) walk past their arrays, so the arena
// sizes cannot be pinned from the verified asm. Deferred to a dedicated
// session with a full body read.

// --- 0x004c1870 CScriptVM_DeserializeMissionScriptFromRecord (TEST) -------
// Mission twin of 0x004c12b0, same inline fixup shape (id WORD == -1 -> NULL,
// else [mgr+0x28 table0 / +0x34 table3 / +0x30 table2 / +0x2c table1]
// [MOVSX(id)] hit, else Mem_Alloc 0x00523420 + CDynArray_InsertAt 0x00409c40
// - queue loads seen at 0x004c1920/0x004c199f/0x004c1a20/0x004c1aa1, insert
// CALLs at 0x004c194f/0x004c19d0/0x004c1a51/0x004c1ad2). Differences from the
// AI twin (all read in the pack asm this session): pRegsA copy loop is
// UNCONDITIONAL 0x100 bytes (LAB_004c18d9, CMP EAX,0x100 0x004c18ea), arrays
// B/C/D run 16 dwords each (CMP EBP,0x40 0x004c195e/0x004c19df/0x004c1a60),
// array E (vm+0xe4, re-read 0x004c1a7d) 4 dwords (CMP EBP,0x10 0x004c1ae1);
// id words rec+0x18d/0x1ad/0x1cd/0x1ed; singletons vm+0xf4/0xf8/0xfc (table0,
// 0x004c1af4/0x004c1b50/0x004c1bac), vm+0x100/0x104 (table3, 0x004c1c07/
// 0x004c1c64), vm+0x108/0x10c (table2, 0x004c1cc0/0x004c1d1c), vm+0x110
// (table1, 0x004c1d78) and vm+0x114 by CALL helper 0x004c1fd0 (CX = WORD
// rec+0x205, EDX = &vm+0x114, 0x004c1dce-0x004c1ddb). consoleWriteIdx =
// MOVSX BYTE rec+0x207 -> vm+0x11c (0x004c1def/0x004c1dfc); consoleLines
// 0x1000 bytes vm+0x120 <- rec+0x208 (REP MOVSD 0x400 0x004c1e02); colors 4
// dwords vm+0x1120 <- rec+0x1208 (0x004c1e16-0x004c1e2f); then (per the
// integrated body, Ghidra re-read last session) vm+0x1131 dword 0, vm+0x1130
// byte 0, vm+0x1135 <- rec[0x1218], three 0x40-byte labels <- rec+0x1219/
// 0x1259/0x1299, dwords rec+0x12d9/0x12dd -> vm+0x127c/0x1280, vm+0xc8 = 1.
// Same pinning rule: every id WORD in rec+0x18d..0x206 is -1 or 0..31 (one
// continuous sweep covers the four arrays AND all nine singleton words,
// helper word 0x205 included). M145-46 (review row "unresolved-ID queue
// branch never exercised"): a quarter of the non-nullTbl cases is a
// queueArm - table slot 5 goes NULL in all four lookup tables and the four
// fixup queues pQueue0..3 (mgr +0x00/+0x08/+0x10/+0x18) get st.buf headers
// with free capacity. Table/queue pairing proven in the asm THIS session:
// loop 1 = MOV EAX,[0x005bdef0]; table [EAX+0x28] (004c1920), unresolved leg
// PUSH 8 / CALL 0x00523420 (004c1930), node {WORD id, ppOut} (004c1935-38),
// queue ECX = [EAX+0x00] (004c194b), PUSH -0x1, CALL 0x00409c40 (004c194f);
// loops 2-4 load tables +0x34/+0x30/+0x2c (004c199f/a20/aa1) - the
// 0x004c1fd0 twin pairs table1(+0x2c) with pQueue1, so N pairs N. Every 33rd
// sweep word gets id 5 (max 2 per case, both sides identical alloc sequence
// - fresh SmartHeap per side, cf. the 0x004c1ed0 twin arms 2/3), random ids
// are remapped 5->6 so capacity 8 is never exceeded and 0x005231c0 never
// reallocs an st.buf pointer.
RE_SELFTEST(0x004c1870, "CScriptVM_DeserializeMissionScriptFromRecord", 200)
{
    uint8_t *vm  = (uint8_t *)st.buf(0, 0x1500);       // 0x1284 CScriptVM + sub-arrays
    uint8_t *rec = (uint8_t *)st.buf(1, 0x1300);       // 0x12e1 record
    uint8_t *fix = (uint8_t *)st.buf(2, 0x300);        // fixup table + 4 lookup tables
    st.fill(vm, 0x1500);
    st.fill(rec, 0x1300);

    // sub-arrays carved at the tail of slot 0 (st.buf slots 0..7 only);
    // regA needs 0x100 bytes (unconditional copy), B/C/D 0x40 each, E 0x10
    uint8_t *codeBase = vm + 0x1284, *regA = vm + 0x12a0;
    uint8_t *arrE = vm + 0x1460, *arrD = vm + 0x1420, *arrC = vm + 0x13e0, *arrB = vm + 0x13a0;
    *(void **)(vm + 0xb0) = codeBase;
    *(void **)(vm + 0xb4) = regA;
    *(void **)(vm + 0xcc) = arrB;
    *(void **)(vm + 0xd4) = arrC;
    *(void **)(vm + 0xdc) = arrD;
    *(void **)(vm + 0xe4) = arrE;

    // M144-50 arm: g_SavePointerFixupTable_5bdef0 == NULL with EVERY id WORD -1.
    // The 1998 body loads MOV EAX,[0x005bdef0] only inside the id != -1 legs
    // (004c190a CMP / 004c190e JNZ / 004c1918 MOV, and the eight singleton twins
    // to 0x004c1db4), so with all ids -1 it stores 0 into every field and never
    // touches the table; the old C++ hoisted the global and evaluated
    // fixups->pLookupTableN at every call site -> NULL deref on this arm (twin
    // of the 0x004c1ed0 arm 5 further below).
    bool nullTbl = (st.range(0, 3) == 0);
    bool queueArm = !nullTbl && (st.range(0, 3) == 0);   // M145-46 queue branch
    CSavePointerFixupTable *mgrFix = (CSavePointerFixupTable *)fix;
    __builtin_memset(fix, 0, sizeof(CSavePointerFixupTable));   // queues NULL unless armed
    for (int t = 0; t < 4; ++t) {
        void **tbl = (void **)(fix + 0x40 + t * 0x80);
        for (int i = 0; i < 32; ++i)
            tbl[i] = (void *)(uintptr_t)(0x20000 + t * 0x1000 + i * 4);
        if (queueArm)
            tbl[5] = NULL;                    // unresolved arm: 004c1926/28 JZ
        *(&mgrFix->pLookupTable0 + t) = tbl;
    }
    if (queueArm) {
        // pQueue0..3 sit at mgr +0x00/+0x08/+0x10/+0x18 (bOwnsElements ints in
        // between - set the fields by offset, NOT &pQueue0 + t which strides 4).
        uint8_t *qh = fix + 0x210, *qd = fix + 0x270;
        for (int t = 0; t < 4; ++t) {
            uint8_t *h = qh + t * 0x18;
            *(void **)(h + 0x00) = qd + t * 0x20;
            *(int32_t *)(h + 0x04) = 0;       // nCount
            *(int32_t *)(h + 0x08) = 4;       // nElemSize (entry POINTERS)
            *(int32_t *)(h + 0x0c) = 8;       // nCapacity (<=2 inserts -> no grow)
            *(int32_t *)(h + 0x10) = 8;       // nGrowBy
            *(int32_t *)(h + 0x14) = 0;       // bZeroInit
            *(CDynArray **)(fix + 8 * t) = (CDynArray *)h;
        }
        st.ignore(0x0056f974, 8);   // SmartHeap pool event .data (0x004c1ed0 twin)
    }
    g_SavePointerFixupTable_5bdef0 = nullTbl ? NULL : mgrFix;

    uint32_t sw = 0;
    for (uint32_t off = 0x18d; off + 1 < 0x208; off += 2, ++sw) {
        int16_t v;
        if (nullTbl || st.range(0, 3) == 0)
            v = (int16_t)-1;
        else if (queueArm && (sw % 33) == 4)
            v = 5;                            // -> 0x00523420(8) + 0x00409c40(-1)
        else {
            v = (int16_t)st.range(0, 31);
            if (queueArm && v == 5) v = 6;    // bounded insert count
        }
        *(int16_t *)(rec + off) = v;
    }

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(vm, rec);
}

// --- the four CSavePointerFixupTable_ResolveOrQueue*Ptr helpers (TEST) ----
// 0x004c1ed0/0x004c1fd0/0x004c20d0/0x004c21d0 are the same 83-byte shape
// (pack asm this session): SI=CX id, EDI=EDX ppOut; id==-1 -> *ppOut=0
// (0x004c1ee0/0x004c1fe0/0x004c20e0/0x004c21e0); else EAX =
// [mgr +0x28/0x2c/0x30/0x34][MOVSX(id)] - non-NULL -> *ppOut = EAX
// (0x004c1efb..0x004c1eff / 0x004c1ffb..0x004c1fff / 0x004c20fb..0x004c20ff /
// 0x004c21fb..0x004c21ff); NULL -> queue path: Mem_Alloc 8 at
// 0x004c1f09/0x004c2009/0x004c2109/0x004c2209, then the CDynArray grow/insert
// machinery 0x005231c0/0x00527ee0 on [mgr +0x00/0x08/0x10/0x18]. Pin: the ONE
// table each helper reads has all 32 entries non-NULL and id in {-1, 0..31} ->
// only the two store arms run, no heap, plain RET (0x004c1f06/0x004c2006/
// 0x004c2106/0x004c2206 - no RET n, no ADD ESP by the caller). ppOut (slot 1)
// is the compared buffer.
// M135g (session 507): the four ResolveOrQueue twins went from 4/13 to 12/13
// blocks (pack asm listing 0x004c1ed0; twins byte-identical except the table/
// queue pair - pair offsets verified at 0x004c1ef5/0x004c1f20, 0x004c1ff5/
// 0x004c2020, 0x004c20f5/0x004c2120, 0x004c21f5/0x004c2220 by session 183).
// The old fixture only reached id==-1 (0x004c1ee0) and the resolved RET
// (0x004c1eff). Five arms now:
//   0 id==-1, 1 resolved (as before),
//   2 unresolved + queue with free capacity: entry Mem_Alloc(8) 0x004c1f07,
//     inline append at nCount 0x004c1f2a / 0x004c1f80 / 0x004c1fa6 / INC 0x004c1fbb;
//   3 unresolved + GROW: nCount == nCapacity == 0 and pData is a real SmartHeap
//     block from crt_operator_new (a st.buf pointer would abort inside
//     Strat_Realloc 0x005231c0 - same class as the 0x004c5ad0 skip note),
//     covering 0x004c1f34/0x004c1f56 and the bZeroInit memset tail 0x004c1f6a;
//   4 unresolved + pQueueN == NULL: the entry leaks and the JZ at 0x004c1f24
//     jumps to the epilogue 0x004c1fbe (faithful, session 183),
//   5 (M144-19) g_SavePointerFixupTable_5bdef0 == NULL with id == -1: 1998 tests
//     CMP SI,-0x1 (0x004c1ed8) and stores MOV [EDI],0 (0x004c1ee0) BEFORE it ever
//     reads [0x005bdef0] (0x004c1eec), so it returns clean with a NULL table; a C++
//     wrapper that evaluates pFix->pLookupTableN / pFix->pQueueN as call arguments
//     dereferences NULL on that arm.
// Heap pointers do land in the compared queue header/data (arm 3 pData, the
// entry pointer arm 2/3 copy into the data slot), but the harness tears
// SmartHeap down and restores its .data/.bss before EVERY side (selftest.cpp
// comment before reset_region: "identical fresh-heap layout on both sides"),
// and both sides run identical allocation sequences per case.
// 12/13 is the ceiling: the inline memmove block 0x004c1f95 is statically DEAD
// here (the append index IS nCount, so [EBX+4]-EBP == 0 and the JLE at
// 0x004c1f93 is always taken) - same finding the session-183 body comment
// recorded, now proven by the block run.
RE_SELFTEST(0x004c1ed0, "CSavePointerFixupTable_ResolveOrQueueFortressPtr", 200)
{
    uint8_t *fix = (uint8_t *)st.buf(0, 0x100);
    __builtin_memset(fix, 0, 0x100);
    void **tbl = (void **)(fix + 0x40);
    for (int i = 0; i < 32; ++i)
        tbl[i] = (void *)(uintptr_t)(0x310000 + i * 4);
    CSavePointerFixupTable *fx = (CSavePointerFixupTable *)fix;
    fx->pLookupTable0 = tbl;

    uint8_t *q = (uint8_t *)st.buf(2, 0x18);   // CDynArray header (pQueue0)
    int arm = (int)st.range(0, 5);   // arm 5 (M144-19): the table global is NULL
    if (arm == 4)
        fx->pQueue0 = NULL;
    else {
        fx->pQueue0 = (CDynArray *)q;
        *(void **)(q + 0x00) = (arm == 3) ? crt_operator_new(0x20) : st.buf(3, 0x20);
        *(int32_t *)(q + 0x04) = 0;                         // nCount
        *(int32_t *)(q + 0x08) = 4;                         // nElemSize: entry POINTERS
        *(int32_t *)(q + 0x0c) = (arm == 3) ? 0 : 8;        // nCapacity (== count -> grow)
        *(int32_t *)(q + 0x10) = 8;                         // nGrowBy
        *(int32_t *)(q + 0x14) = (int32_t)st.range(0, 1);   // bZeroInit memset tail
    }
    g_SavePointerFixupTable_5bdef0 = (arm == 5) ? NULL : fx;
    st.ignore(0x0056f974, 8);   // SmartHeap pool event handle drifts between
                                // the UNINIT pattern re-runs (see 0x004c5fb0)
    void **ppOut = (void **)st.buf(1, 4);
    *ppOut = (void *)(uintptr_t)0x5a5a0000;
    int16_t nId = -1;
    if (arm != 0 && arm != 5) {
        nId = (int16_t)st.range(0, 31);
        if (arm >= 2)
            tbl[nId] = NULL;                                // force the unresolved arm
    }
    st.call<void (__attribute__((fastcall)) *)(int16_t, void **)>(nId, ppOut);
}

RE_SELFTEST(0x004c1fd0, "CSavePointerFixupTable_ResolveOrQueueProjectilePtr", 200)
{
    uint8_t *fix = (uint8_t *)st.buf(0, 0x100);
    __builtin_memset(fix, 0, 0x100);
    void **tbl = (void **)(fix + 0x40);
    for (int i = 0; i < 32; ++i)
        tbl[i] = (void *)(uintptr_t)(0x320000 + i * 4);
    CSavePointerFixupTable *fx = (CSavePointerFixupTable *)fix;
    fx->pLookupTable1 = tbl;

    uint8_t *q = (uint8_t *)st.buf(2, 0x18);
    int arm = (int)st.range(0, 5);   // arm 5 (M144-19): the table global is NULL
    if (arm == 4)
        fx->pQueue1 = NULL;
    else {
        fx->pQueue1 = (CDynArray *)q;
        *(void **)(q + 0x00) = (arm == 3) ? crt_operator_new(0x20) : st.buf(3, 0x20);
        *(int32_t *)(q + 0x04) = 0;
        *(int32_t *)(q + 0x08) = 4;
        *(int32_t *)(q + 0x0c) = (arm == 3) ? 0 : 8;
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = (int32_t)st.range(0, 1);
    }
    g_SavePointerFixupTable_5bdef0 = (arm == 5) ? NULL : fx;
    st.ignore(0x0056f974, 8);   // SmartHeap pool event handle drifts between
                                // the UNINIT pattern re-runs (see 0x004c5fb0)
    void **ppOut = (void **)st.buf(1, 4);
    *ppOut = (void *)(uintptr_t)0x5a5a0000;
    int16_t nId = -1;
    if (arm != 0 && arm != 5) {
        nId = (int16_t)st.range(0, 31);
        if (arm >= 2)
            tbl[nId] = NULL;
    }
    st.call<void (__attribute__((fastcall)) *)(int16_t, void **)>(nId, ppOut);
}

RE_SELFTEST(0x004c20d0, "CSavePointerFixupTable_ResolveOrQueueComponentPtr", 200)
{
    uint8_t *fix = (uint8_t *)st.buf(0, 0x100);
    __builtin_memset(fix, 0, 0x100);
    void **tbl = (void **)(fix + 0x40);
    for (int i = 0; i < 32; ++i)
        tbl[i] = (void *)(uintptr_t)(0x330000 + i * 4);
    CSavePointerFixupTable *fx = (CSavePointerFixupTable *)fix;
    fx->pLookupTable2 = tbl;

    uint8_t *q = (uint8_t *)st.buf(2, 0x18);
    int arm = (int)st.range(0, 5);   // arm 5 (M144-19): the table global is NULL
    if (arm == 4)
        fx->pQueue2 = NULL;
    else {
        fx->pQueue2 = (CDynArray *)q;
        *(void **)(q + 0x00) = (arm == 3) ? crt_operator_new(0x20) : st.buf(3, 0x20);
        *(int32_t *)(q + 0x04) = 0;
        *(int32_t *)(q + 0x08) = 4;
        *(int32_t *)(q + 0x0c) = (arm == 3) ? 0 : 8;
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = (int32_t)st.range(0, 1);
    }
    g_SavePointerFixupTable_5bdef0 = (arm == 5) ? NULL : fx;
    st.ignore(0x0056f974, 8);   // SmartHeap pool event handle drifts between
                                // the UNINIT pattern re-runs (see 0x004c5fb0)
    void **ppOut = (void **)st.buf(1, 4);
    *ppOut = (void *)(uintptr_t)0x5a5a0000;
    int16_t nId = -1;
    if (arm != 0 && arm != 5) {
        nId = (int16_t)st.range(0, 31);
        if (arm >= 2)
            tbl[nId] = NULL;
    }
    st.call<void (__attribute__((fastcall)) *)(int16_t, void **)>(nId, ppOut);
}

RE_SELFTEST(0x004c21d0, "CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr", 200)
{
    uint8_t *fix = (uint8_t *)st.buf(0, 0x100);
    __builtin_memset(fix, 0, 0x100);
    void **tbl = (void **)(fix + 0x40);
    for (int i = 0; i < 32; ++i)
        tbl[i] = (void *)(uintptr_t)(0x340000 + i * 4);
    CSavePointerFixupTable *fx = (CSavePointerFixupTable *)fix;
    fx->pLookupTable3 = tbl;

    uint8_t *q = (uint8_t *)st.buf(2, 0x18);
    int arm = (int)st.range(0, 5);   // arm 5 (M144-19): the table global is NULL
    if (arm == 4)
        fx->pQueue3 = NULL;
    else {
        fx->pQueue3 = (CDynArray *)q;
        *(void **)(q + 0x00) = (arm == 3) ? crt_operator_new(0x20) : st.buf(3, 0x20);
        *(int32_t *)(q + 0x04) = 0;
        *(int32_t *)(q + 0x08) = 4;
        *(int32_t *)(q + 0x0c) = (arm == 3) ? 0 : 8;
        *(int32_t *)(q + 0x10) = 8;
        *(int32_t *)(q + 0x14) = (int32_t)st.range(0, 1);
    }
    g_SavePointerFixupTable_5bdef0 = (arm == 5) ? NULL : fx;
    st.ignore(0x0056f974, 8);   // SmartHeap pool event handle drifts between
                                // the UNINIT pattern re-runs (see 0x004c5fb0)
    void **ppOut = (void **)st.buf(1, 4);
    *ppOut = (void *)(uintptr_t)0x5a5a0000;
    int16_t nId = -1;
    if (arm != 0 && arm != 5) {
        nId = (int16_t)st.range(0, 31);
        if (arm >= 2)
            tbl[nId] = NULL;
    }
    st.call<void (__attribute__((fastcall)) *)(int16_t, void **)>(nId, ppOut);
}

// --- SKIPS for this chunk (reasons verified against the pack asm) ---------
// RE_SELFTEST_SKIP(0x004c22d0): heap on the only meaningful path -
// componentCount [ECX+0x3d8c] != 0 (TEST/JZ 0x004c22da/e9) allocates the 0x47a
// record with CALL 0x00523420 (0x004c22f7, freed 0x00523220 0x004c23a3), the
// 0x10 chunk header goes through the stream vtable CALL [EAX+0x2c] (0x004c232e)
// + notify 0x004de2c0 (0x004c2337), and every list slot is serialised by
// CALL 0x004c23c0 (0x004c2369) needing a live components array [ECX+0x3d90].
// count==0 is the only arm that runs no heap at all (returns 1 at 0x004c23ae).
// RE_SELFTEST_SKIP(0x004c3060): pHead != NULL (CMP/JZ 0x004c306b-72) writes the
// header via vtable CALL [EDX+0x2c] (0x004c30b2) + notify 0x004de2c0
// (0x004c30bb), then Mem_Alloc 0x12a at 0x004c30ce (NEVER freed - faithful
// leak; its 9 zeroed fields 0x004c30da-0x004c310a) and per-node serialise
// CALL 0x004c3160 (0x004c3115) over the whole linked list. pHead==NULL returns
// 1 at 0x004c314d; RET 0xc (0x004c3156).
// RE_SELFTEST_SKIP(0x004c3a40): worldObjCount [ESI+0x50] != 0 allocates the
// 0x72 record via CALL 0x00523420 (0x004c3a5b, freed 0x00523220 0x004c3b06)
// and walks the REAL editor globals: GetFirst CALL 0x004578f0 with ECX=6 and
// EDX = &stack slot E-0x14 (LEA 0x004c3aac; the integrated body flags this
// slot as never initialised by the original), next object via CALL 0x00457930
// (0x004c3afa), each object serialised by CALL 0x004c3b20 (0x004c3ac3);
// RET 0x4 (0x004c3b19).

// ============================================================================
// M136m chunk (session 441): blind-function audit of the 8 Q0092-order
// functions 0x004c4460, 0x004c5830, 0x004c5ad0, 0x004c5cb0, 0x004c5f50,
// 0x004c5fb0, 0x004c6310, 0x004c6640. All asm below is the pack asm read THIS
// session. Tests use st.buf slots 0..3/0..7 with arenas carved inside slots.
// ============================================================================

// --- 0x004c5f50 CUIWindow_WriteWindowTreeRecursive (TEST) ------------------
// asm (pack, this session): 44 insns, thiscall ECX = node; arg1 = 0xed record
// buffer (MOV EBP,[ESP+0xc] = E+0x4 at 0x004c5f52), arg2 = stream (MOV
// EDI,[ESP+0x18] = E+0x8 at 0x004c5f62); RET 0x8 (0x004c5fad). The record is
// filled through the WINDOW vtable CALL [EAX+0x4] (0x004c5f5f) - Q0092's
// "winVtable[1] = +0x04" claim CONFIRMED in the asm. The 0xed record goes out
// through the FILE vtable CALL [EDX+0x2c] (0x004c5f72) then notify
// 0x004de2c0 (0x004c5f7b; listeners 0x005e5d18.. zeroed -> no-op). ok flag:
// MOV BL,1 at 0x004c5f5b, cleared only when the write returned 0 (TEST EBP /
// JNZ / XOR BL,BL 0x004c5f80-84). Child walk ESI=[ESI+0xc] (0x004c5f86),
// sibling walk ESI=[ESI+0x8] (0x004c5fa0); while ok==0 the subtree is skipped
// (TEST BL / JZ 0x004c5f8d-f0) but the sibling chain keeps walking. Recursion
// re-enters 0x004c5f50 (CALL 0x004c5f99, child in ECX, (rec, file) pushed
// 0x004c5f95-96) and MOV BL,AL (0x004c5f9e) folds the child return into ok;
// the node's own +0x08 is never followed (walk starts at +0x0c). Return AL=BL
// (0x004c5fa9). Mock fill copies node bytes +0x14/+0x15 into rec so the visit
// ORDER lands in the compared buffer; stream mock = existing sg_MockStreamWrite
// with s_sgMockWriteRet random -> both ok arms. No heap, no float ops.
static void __attribute__((thiscall)) sgu_MockWindowFill(void *self, void *buf)
{
    uint8_t *s = (uint8_t *)self;
    uint8_t *b = (uint8_t *)buf;
    b[0] = s[0x14];
    b[1] = s[0x15];
}

RE_SELFTEST(0x004c5f50, "CUIWindow_WriteWindowTreeRecursive", 200)
{
    uint8_t *nodes = (uint8_t *)st.buf(0, 3 * 0x100 + 0x40);
    st.fill(nodes, 3 * 0x100);
    uint32_t *wvt = (uint32_t *)(nodes + 3 * 0x100);      // zeroed st.buf arena
    wvt[0x04 / 4] = (uint32_t)(uintptr_t)&sgu_MockWindowFill;

    uint8_t *n0 = nodes, *n1 = nodes + 0x100, *n2 = nodes + 0x200;
    *(uint32_t *)(n0 + 0x00) = (uint32_t)(uintptr_t)wvt;
    *(uint32_t *)(n1 + 0x00) = (uint32_t)(uintptr_t)wvt;
    *(uint32_t *)(n2 + 0x00) = (uint32_t)(uintptr_t)wvt;
    *(uint32_t *)(n0 + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)n1 : 0;
    *(uint32_t *)(n1 + 0x0c) = 0;
    *(uint32_t *)(n1 + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)n2 : 0;
    *(uint32_t *)(n2 + 0x08) = 0;
    *(uint32_t *)(n2 + 0x0c) = 0;

    uint8_t *rec = (uint8_t *)st.buf(1, 0xed);

    uint8_t *file = (uint8_t *)st.buf(2, 64);             // zeroed + vtable +0
    uint32_t *fvt = (uint32_t *)st.buf(3, 16 * 4);        // zeroed mock vtable
    fvt[0x2c / 4] = (uint32_t)(uintptr_t)&sg_MockStreamWrite;
    *(uint32_t **)file = (uint32_t *)(uintptr_t)fvt;

    for (int k = 0; k < 4; ++k)
        *(uint32_t *)(uintptr_t)(0x005e5d18 + k * 4) = 0;  // notify listeners
    s_sgMockWriteRet = (uint32_t)st.range(0, 1);

    st.ret(st.call<uint8_t (__attribute__((thiscall)) *)(void *, void *, void *)>(
        n0, rec, file));
}

// --- 0x004c5fb0 CUIWindow_DeserializeBaseFromSaveRecord (TEST) -------------
// asm (pack, this session): thiscall ECX = window, arg1 = 0xed record (MOV
// EDI,[ESP+0x20] = E+0x4 at 0x004c5fb7), RET 4 (0x004c6307). Q0092 marked this
// SKIP ("reaches CRT heap new/realloc"), but the heap sits ONLY on the
// fixup-MISS arms: CALL 0x00523420 at 0x004c6006/0x004c605b/0x004c60b6/
// 0x004c61b7 and the inline CDynArray grow (0x004c60d9-0x004c6184, realloc
// 0x005231c0 at 0x004c6100, move 0x00527ee0 at 0x004c615f). Pinning rec+0x01
// (MOVSX word -> MOV [tbl4+EAX*4],EBX at 0x004c5fc6-d6, so 0..31 only; -1
// would write 4 bytes BELOW the table) to 0..31 and the four ref ids rec+
// 0x03/0x05/0x07/0x09 to {-1, 0..31}, with pLookupTable4 (fix+0x38, asm
// MOV [ECX+0x38] 0x004c5fd3) all 32 entries non-NULL, takes only the
// "-1 -> store 0" and "hit -> store tbl4[id]" arms (0x004c5fe3/0x004c5fff,
// 0x004c6038/0x004c6054, 0x004c608e/0x004c60ac, 0x004c6194/0x004c61b0):
// no CALL 0x00523420, no CALL 0x00409c40, no grow. Covered: vtable store
// 0x0053c610 (0x004c5fbd), the whole field map 0x004c61dc-0x004c62fb - dword
// copies rec+0x0b/0x0f -> win+0x20/0x28, byte rows rec+0x13..0x17 ->
// win+0x18..0x1c and rec+0x18..0x21 -> win+0x2c..0x35 (in the asm's
// INTERLEAVED order), rec+0xb6 -> win+0xcc, REP MOVSD 5 dwords rec+0x22 ->
// win+0x36 (name) and 0x20 dwords rec+0x36 -> win+0x4a (text), four words
// rec+0xba..0xc0 -> win+0xd0..0xd6, MOVSX byte rec+0xc2 -> win+0xdc AND used
// as g_apUIFonts index (MOV ECX,[ECX*4+0x005b6e98] 0x004c62b2 -> win+0xd8;
// pinned 0..3 stays inside the 0x005b6e98 bss block, savegame.h
// UIFontPtrArray[3] + the 4th bss.c dword), MOVSX byte rec+0xc3 -> win+0xe0,
// four dwords rec+0xc4 -> win+0xe4, MOVSX word rec+0xd4 -> win+0xf4. The
// M135g (session 507): the miss arms are now EXERCISED (17/29 -> 28/29):
// refs pParent/nNextSibling/pLink10 take the unresolved arm (entry alloc +
// CALL 0x00409c40, blocks 0x004c6004/0x004c6059/0x004c61b5) and pFirstChild
// (rec+0x07) runs its INLINED append: alloc/queue-test 0x004c60b4, NULL-queue
// JZ skip 0x004c60ce, no-grow append 0x004c60d9/0x004c6140/0x004c6167, grow
// chain 0x004c60e7/0x004c610e/0x004c613c and the bZeroInit memset tail
// 0x004c6123. Queue data for the grow arm is a real SmartHeap block
// (crt_operator_new - realloc on an st.buf pointer would abort in SmartHeap);
// the no-grow arm may use a fixture buffer. Heap values land in the compared
// queue header, but the harness resets SmartHeap before EVERY side, so the
// fresh-heap layout is identical on both sides (see the 0x004c1ed0 note
// above). InsertAt 0x00409c40 is itself NULL-guarded (Ghidra decompile THIS
// session: NULL array -> return 0; -1 index -> append at nCount) and runs as
// the ORIGINAL on both sides (no hooks in a selftest run), so the rebuilt
// side's CALL matches the inline for every arm here (nElemSize 4). Dead
// block: the inline memmove 0x004c6156 (append index == nCount -> JLE
// 0x004c6154 always taken) - the same shape as 0x004c1f95 in the twins.
RE_SELFTEST(0x004c5fb0, "CUIWindow_DeserializeBaseFromSaveRecord", 300)
{
    uint8_t *win = (uint8_t *)st.buf(0, 0x100);
    st.fill(win, 0x100);
    uint8_t *rec = (uint8_t *)st.buf(1, 0xed);
    st.fill(rec, 0xed);

    uint8_t *fix = (uint8_t *)st.buf(2, 0x100);
    __builtin_memset(fix, 0, 0x100);
    void **tbl4 = (void **)(fix + 0x40);                  // arena inside slot 2
    for (int i = 0; i < 32; ++i)
        tbl4[i] = (void *)(uintptr_t)(0x410000 + i * 4);
    CSavePointerFixupTable *fx = (CSavePointerFixupTable *)fix;
    fx->pLookupTable4 = tbl4;

    // pQueue4 CDynArray header at fix+0xC0 (tbl4 spans 0x40..0xC0).
    int qm = (int)st.range(0, 2);       // 0: NULL queue, 1: free capacity, 2: grow
    if (qm == 0) {
        fx->pQueue4 = NULL;
    } else {
        uint8_t *qh = fix + 0xC0;
        fx->pQueue4 = (CDynArray *)qh;
        *(void **)(qh + 0x00) = (qm == 2) ? crt_operator_new(0x20) : st.buf(3, 0x20);
        *(int32_t *)(qh + 0x04) = (qm == 2) ? 8 : 0;       // nCount (== cap -> grow)
        *(int32_t *)(qh + 0x08) = 4;                       // nElemSize: entry POINTERS
        *(int32_t *)(qh + 0x0c) = 8;                       // nCapacity
        *(int32_t *)(qh + 0x10) = 8;                       // nGrowBy
        *(int32_t *)(qh + 0x14) = (int32_t)st.range(0, 1); // bZeroInit memset tail
    }
    g_SavePointerFixupTable_5bdef0 = fx;

    // The SmartHeap default-pool event HANDLE at 0x0056f974 (selftest.cpp's
    // own smartheap_teardown reads and zeroes exactly this field, and
    // crt_compat.cpp documents the pool globals 0x0056f92c/34/5c/68/74): the
    // UNINIT pass re-runs the ORIGINAL side with the heap NOT freshly reset,
    // so SmartHeap re-creates its pool event and the kernel handle value
    // drifts (session 507 run: 0x1f4 vs 0x200) -> NONDET on everything else
    // that matches. Allocator bookkeeping, not game state: ignore 8 bytes.
    st.ignore(0x0056f974, 8);

    *(int16_t *)(rec + 0x01) = (int16_t)st.range(0, 31);  // write index
    const int idOffs[4] = {0x03, 0x05, 0x07, 0x09};
    for (int k = 0; k < 4; ++k) {
        int m = (int)st.range(0, 3);    // 0: id -1, 1: resolves, 2/3: unresolved
        if (m == 0) {
            *(int16_t *)(rec + idOffs[k]) = -1;
        } else if (m == 1) {
            *(int16_t *)(rec + idOffs[k]) = (int16_t)st.range(0, 31);
        } else {
            int id = (int)st.range(0, 31);
            tbl4[id] = NULL;                              // force the miss arm
            *(int16_t *)(rec + idOffs[k]) = (int16_t)id;
        }
    }
    rec[0xc2] = (uint8_t)st.range(0, 3);                  // font index 0..3

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// --- 0x004c6310 CUIWindow_SerializeBaseToSaveRecord (TEST) -----------------
// asm (pack, this session): arg1 = rec at E+0x4 (MOV EDX,[ESP+0x4] 0x004c6310),
// ECX = window (MOV EAX,ECX 0x004c6314), RET 4 (0x004c6481). Pure copy, no
// heap, no globals: rec[0]=0 (0x004c6318); win+0x14 -> rec+0x01 as LOW WORD
// (MOV CX,word [EAX+0x14] 0x004c631b); links +0x04/+0x08/+0x0c/+0x10 -> rec
// +0x03/0x05/0x07/0x09 words: NULL -> OR ECX,0xffffffff (0x004c632f etc.),
// else [link+0x14] dword truncated to a word (0x004c632a); dwords win+0x20/
// 0x28 -> rec+0x0b/0x0f; byte rows (win+0x2c -> rec+0x18 ... interleaved,
// 0x004c637b-0x004c63de); win+0xcc -> rec+0xb6; REP MOVSD 5 dwords win+0x36
// -> rec+0x22 and 0x20 dwords win+0x4a -> rec+0x36 (0x004c63e1-0x004c63f9);
// words win+0xd0..0xd6 -> rec+0xba..0xc0 (0x004c63fb-0x004c6432); win+0xdc/
// 0xe0 LOW BYTES -> rec+0xc2/0xc3; four dwords win+0xe4 -> rec+0xc4
// (0x004c6451-0x004c646f); word win+0xf4 -> rec+0xd4 (0x004c6472). rec+0xd6..
// 0xec stay untouched. Links pinned NULL-or-arena: only [link+0x14] is read.
RE_SELFTEST(0x004c6310, "CUIWindow_SerializeBaseToSaveRecord", 300)
{
    uint8_t *win = (uint8_t *)st.buf(0, 0x100);
    st.fill(win, 0x100);
    uint8_t *links = (uint8_t *)st.buf(1, 4 * 0x18);
    st.fill(links, 4 * 0x18);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;

    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// --- 0x004c6640 CUIWindowType6_SerializeToSaveRecord (TEST) ----------------
// asm (pack, this session): 7 insns - PUSH ESI; MOV ESI,[ESP+0x8] (arg1 = rec
// at E+0x4); PUSH ESI; CALL 0x004c6310 (0x004c6646); MOV BYTE [ESI],6
// (0x004c664b); POP ESI; RET 4 (0x004c664f). The nested base serializer is
// itself differential-tested at 0x004c6310; this test pins the entry shape and
// the subtype byte 6 observable at rec+0x00 after the base writes its record
// (rec[0]=0 at 0x004c6318, overwritten by MOV [ESI],6). Same fixture as above.
RE_SELFTEST(0x004c6640, "CUIWindowType6_SerializeToSaveRecord", 300)
{
    uint8_t *win = (uint8_t *)st.buf(0, 0x100);
    st.fill(win, 0x100);
    uint8_t *links = (uint8_t *)st.buf(1, 4 * 0x18);
    st.fill(links, 4 * 0x18);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;

    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);

    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// --- M142l-7 (session 575): the 11 subtype overrides 1-5/7-0xc -------------
// asm = objdump original/strat.exe read THIS session (no strat_all.asm lines at
// these VAs). All share the type-6 entry shape (PUSH ESI/EDI; EDI=[ESP+0xc] =
// rec; ESI=ECX; PUSH EDI; CALL 0x004c6310; MOV BYTE [EDI],<subtype>; tail
// stores; RET 4), so the same fixture works: win 0x180 (derived fields reach
// +0x115), links 0x180 (type 5 derefs link+0x164, type 3 l100+0x14c, the base
// reads [link+0x14]), rec 0xed. Base links pinned at range(0) keep the base
// serializer pointer-safe; the derived pointer cells use range(1)/range(2).
// The raw pointer/dword stores (type 1 +0xda/de, type 3 +0xda..+0xe6, type 4
// and 7-0xc low words) store st.buf addresses/values that are identical for
// both sides (same buffer, one process).

RE_SELFTEST(0x004c6490, "CUIWindowType1_SerializeToSaveRecord", 150)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    *(uint32_t *)(win + 0xfc) = st.range(1, 1) ? (uint32_t)(uintptr_t)links : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// 140z-V5b (session 543): the win+0xfc pin was forced non-NULL (st.range(1,1)), so the
// `TEST ESI,ESI / JZ 0x004c650a` NULL leg - the 3rd block of the LAB at 004c64e0 - was never
// entered. Both legs are safe: rec+0xd6 (the only cell the deref writes, 004c64fb-6504) keeps
// its st.fill value when the leg is skipped, so the record stays side-stable. 3 of 3 blocks.
RE_SELFTEST(0x004c64e0, "CUIWindowType2_SerializeToSaveRecord", 150)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    // st.range(0,1): the NULL case enters `JZ 0x004c650a`, the 3rd block of 004c64e0
    // (140z-V5b session 543); the skipped store is only rec+0xd6 (004c64fb-6504).
    *(uint32_t *)(win + 0xfc) = st.range(0, 1) ? (uint32_t)(uintptr_t)links : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// M140m-1 (session 536): re-armed after fixing savegame.cpp. The session-575
// anomaly that forced the skip (FABLE_QUEUE Q107: "the original side shows the
// st.fill value at rec+0xda while the pin shows at rec+0xd6") was NOT a
// harness problem: the rebuild copied self+0x100 into rec+0xda, but the 1998
// code copies win+0x104 there (objdump original/strat.exe 004c6566 MOV
// EAX,[ESI+0x104] -> [EDI+0xda], read this session). win+0x100 is only
// DEREFERENCED (word [x+0x14c] -> rec+0xd6), never copied raw; the raw dword
// block is win+0x104..+0x110, which st.fill makes side-stable.
RE_SELFTEST(0x004c6520, "CUIWindowType3_SerializeToSaveRecord", 150)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    // range(lo,hi) is INCLUSIVE (selftest.h:69). win+0xfc and win+0x100 are
    // ONLY dereferenced here (rec+0xd8 <- [link+0x28], rec+0xd6 <- [x+0x14c]);
    // pinning them to the static links buffer arms the non-NULL deref legs at
    // an address identical for both sides. The record's raw cells +0xda..+0xe6
    // (DWORD) and +0xeb (WORD) copy win+0x104..+0x110 and win+0x114: plain
    // st.fill values, side-stable (M140m-1).
    *(uint32_t *)(win + 0xfc) = st.range(1, 2) == 1 ? (uint32_t)(uintptr_t)links : 0;
    *(uint32_t *)(win + 0x100) = st.range(3, 4) == 3 ? (uint32_t)(uintptr_t)links : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c65b0, "CUIWindowType4_SerializeToSaveRecord", 150)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    // st.range(0,1) so `TEST ESI,ESI / JZ 0x004c65e8` (the 3rd block of 004c65b0,
    // 140z-V5b session 543) is entered as well; only the rec+0xd6 store at
    // 004c65d9-dc is skipped in that case. 3 of 3 blocks.
    *(uint32_t *)(win + 0x100) = st.range(0, 1) ? (uint32_t)(uintptr_t)links : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c6600, "CUIWindowType5_SerializeToSaveRecord", 150)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    // st.range(0,1): enters `JZ 0x004c662d`, the 3rd block of 004c6600 (140z-V5b session
    // 543). The non-NULL leg only stores rec+0xd6 <- [[win+0xfc]+0x164] (004c661b-6624).
    *(uint32_t *)(win + 0xfc) = st.range(0, 1) ? (uint32_t)(uintptr_t)links : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// 7-0xb: the tail is the raw (WORD) of win+0xfc - no deref, so no pin beyond
// the base links; 96 cases each.
RE_SELFTEST(0x004c6660, "CUIWindowType7_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c6690, "CUIWindowType8_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c66c0, "CUIWindowType9_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c66f0, "CUIWindowType10_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

RE_SELFTEST(0x004c6720, "CUIWindowType11_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// 0xc: tail reads are raw (win+0xfc WORD, win+0x100 BYTE) - no pin needed.
RE_SELFTEST(0x004c6750, "CUIWindowType12_SerializeToSaveRecord", 96)
{
    // STATIC too: the serializers read the window up to +0x115, and an st.buf
    // slot is only reliably backed/copied for its first 0x100 bytes (session
    // 575: a pinned cell at win+0x100 was visible on one side only, and the
    // original side read deterministic arena words there). win is read-only
    // for these functions, so an un-compared static buffer is exactly right.
    static uint8_t win[0x180];
    st.fill(win, 0x180);
    // STATIC, not st.buf: the original side and the rebuilt side each run the
    // body, and st.buf slot addresses differ between the two runs. Types 1 and
    // 3 store the raw link dword into the compared record, so the link buffer
    // needs an address identical for both sides. 0x180 covers the widest deref
    // of the family: link+0x164 -> +0x168 (type 5), link+0x14c -> +0x150
    // (type 3), and the base's [link+0x14] on pins up to links+0x48.
    static uint8_t links[0x180];
    st.fill(links, 0x180);
    *(uint32_t *)(win + 0x04) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x00) : 0;
    *(uint32_t *)(win + 0x08) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x18) : 0;
    *(uint32_t *)(win + 0x0c) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x30) : 0;
    *(uint32_t *)(win + 0x10) = st.range(0, 1) ? (uint32_t)(uintptr_t)(links + 0x48) : 0;
    uint8_t *rec = (uint8_t *)st.buf(2, 0xed);
    st.fill(rec, 0xed);
    st.call<void (__attribute__((thiscall)) *)(void *, void *)>(win, rec);
}

// --- SKIPS for this chunk (reasons verified against the pack asm) ---------
// RE_SELFTEST_SKIP(0x004c4460): needs the real VFS + heap: VFS_Open
// 0x004dbcf0 on [0x005eaec0] at 0x004c448f; every chunk header/body reads via
// the stream vtable CALL [EDX+0x20] + notify 0x004de290, record buffers and
// the 0x3c fixup table go through CALL 0x00523420 (0x004c4528/0x004c483a/
// 0x004c48cd/0x004c4902/0x004c495c...) freed by 0x00523220, fixup misses
// allocate 8-byte nodes (0x004c45a1 etc.) and CALL 0x00409c40 (0x004c45c5...);
// the 17-way switch table 0x004c555c then deserialises fortress/projectile/UI
// objects over the game global lists (0x00574cc0, 0x005acc50, 0x005bdeac...).
// RE_SELFTEST_SKIP(0x004c5830): the heap IS the function - five queue pairs
// malloc(0x18)+malloc(0x20) (0x005230f0 at 0x004c5838/0x004c5853/0x004c588c/
// 0x004c58a0/..., free 0x00523220 at 0x004c5862 on buffer failure) stored at
// this+0x00..+0x24 (0x004c5883-0x004c59b8) plus five lookup tables via CALL
// 0x00523420 (0x004c59d2/0x004c5a04/0x004c5a36/0x004c5a68/0x004c5a9a) stored
// at this+0x28..+0x38: fresh malloc addresses every run, so the two sides can
// never agree. RET 0x14 (0x004c5abd/0x004c5ac9).
// RE_SELFTEST_SKIP(0x004c5ad0): free-only body - CALL 0x00523220 on this+0x28
// ..+0x38 (0x004c5ad9/0x004c5ae5/0x004c5af1/0x004c5afd/0x004c5b09), then per
// queue the element records (loop CALLs 0x004c5b35..0x004c5c78) and the
// array/buffer objects (0x004c5b51-0x004c5c9c). A st.buf fixture pointer is
// not a heap block: the self-test child would abort inside the CRT free. RET
// (0x004c5ca7).
// RE_SELFTEST_SKIP(0x004c5cb0): Mem_Alloc 0xed at 0x004c5ccb (freed
// 0x00523220 at 0x004c5f2d) on the only non-trivial arm - TEST [ESI+0x54] /
// JZ 0x004c5cb9-be returns 1 at 0x004c5f37 writing nothing; the active arm
// walks the six global roots 0x005b6f5c/0x005b70dc/0x005b6ec4/0x005b7088/
// 0x005b70d4/0x005b6e8c with NO NULL guard (window fill CALL [EDX+0x4]
// 0x004c5d2f etc., stream CALL [EAX+0x2c] + notify 0x004de2c0 0x004c5d3e/45),
// root5 written through FileStream_WriteBlocks 0x0049f6e0 (0x004c5f04, no
// notify); RET 0x4 (0x004c5f3e).
// chunk 4 (session 442, LAST of M136m) - reasons verified against the pack asm
// RE_SELFTEST_SKIP(0x004c6780): heap + real file: CALL 0x00523420 (PUSH 0x74
// at 0x004c6791, call at 0x004c67a8) allocates the scratch manager, stored to
// g_pSaveGameManager 0x005bdf1c, then CALL 0x004be5e0 (Savegame_Load, itself
// skip-marked: opens the file through the VFS) at 0x004c67bc, and the manager
// is freed via CALL 0x00523220 at 0x004c67dd (PUSH EAX of the same CALL
// 0x00523420 result). A fixture pointer would abort in SmartHeap free; the
// load path needs a real save file. RET 0 (0x004c67f5).
// RE_SELFTEST_SKIP(0x004c6800): same scratch-manager new (0x00523420 at
// 0x004c6826) + Savegame_Load CALL 0x004be5e0 at 0x004c683a as 0x004c6780;
// both arms then run the live game world: the hot-reload arm CALLs
// 0x004c4460 (LoadGameFromFile, skip-marked) at 0x004c69c7, frees the VM
// (0x00523220 at 0x004c6936) and the manager (0x004c69eb), allocates a new
// 0x1284 VM (0x00523420 at 0x004c699b) and loads script files
// (0x004ba480/0x004ba830 at 0x004c6987/0x004c6991); the switch arm frees the
// manager (0x004c6a83), shuts down/re-inits the world (0x004acac0/0x004aa6c0
// at 0x004c6ab3/0x004c6ab8), restarts music (0x005208a0 at 0x004c6ad5) and
// frees the progress bar (0x00523220 at 0x004c6b36). RET 0 (0x004c6a33/
// 0x004c6b48/0x004c6b4d).
// RE_SELFTEST_SKIP(0x004c6b50): opens a REAL file through the VFS: CALL
// 0x004dbcf0 (VFS_Open on [0x005eaec0], "rb" 0x005414a4, tag 0x00566654, line
// 0xb51) at 0x004c6b72; stream vtable CALL [EAX+0xc] tell 0x004c6b8d/
// 0x004c6ba1, [EDX+0x10] seek 0x004c6b9a/0x004c6baf, [EDX+0x20] read
// 0x004c6bdf + notify 0x004de290; payload buffer via CALL 0x00523420 at
// 0x004c6bc7, freed 0x00523220 at 0x004c6cc0; four writes via [EDX+0x2c]
// 0x004c6c31/0x004c6c56/0x004c6c7f/0x004c6ca7 + notify 0x004de2c0; VFS_Close
// CALL 0x004dbd80 at 0x004c6cd7. RET 0x8 (0x004c6b85/0x004c6ce5).
// RE_SELFTEST_SKIP(0x004c6cf0): reads the meta/name/payload from the caller's
// stream ([EAX+0x20] at 0x004c6d0b/0x004c6d4a/0x004c6db5), name buffer via
// CALL 0x00523420 at 0x004c6d2f and payload buffer at 0x004c6d9f, then opens
// the destination through the VFS: CALL 0x004dbcf0 ("wb" 0x005414cc, tag
// 0x00566654, line 0xb7a) at 0x004c6d83, writes [EDX+0x2c] at 0x004c6de0 +
// notify 0x004de2c0, frees payload/mgr via CALL 0x00523220 at 0x004c6df8/
// 0x004c6e19, VFS_Close CALL 0x004dbd80 at 0x004c6e0f. RET 0x4 (0x004c6d24/
// 0x004c6e2c).
// RE_SELFTEST_SKIP(0x004c6e30): both live arms call Savegame_WriteEmbeddedFile
// 0x004c6b50 (skip-marked above): game type (g_nGameType_5b9a1c) == 2 four
// times (0x004c6e5a/0x004c6e6f/0x004c6e84/0x004c6e99, string constants
// 0x005666a4/0x00566698/0x0056668c/0x00566680), type == 1 once (0x004c6f0c)
// after an inlined strcmp (0x004c6ecd-0x004c6ef3) of the .rdata slot [EBX]
// (loop 0x0056d664..0x0056d66c) against the selected fort name read UNGUARDED
// from g_GameStats_5bc4a8 ([EBP+0x2] index 0x004c6eb8, [EBP+0x28] names base
// 0x004c6ec6, entry +0x71 + idx*0xb4). Other types: MOV AL,1 at 0x004c6e39
// with no output - a test would pin the type away from both real arms.
// RET 0x4 (0x004c6ea5/0x004c6f2d).
// RE_SELFTEST_SKIP(0x004c6f30): CALL 0x00504270 at 0x004c6f44 on ECX =
// [[0x005bc1f8]+0x19c] (0x004c6f3b); 0x00504270's only external callee is
// heap alloc 0x00523420 (fnctx this session), so the returned 0x10 span-map
// block is a fresh heap pointer every run, and this function frees BOTH
// [EDI]+0x00 and EDI via CALL 0x00523220 (0x004c7001/0x004c700a) - a fixture
// pointer aborts in SmartHeap (same class as 0x004c5ad0). Then three stream
// writes [EDX+0x2c] (0x004c6f94/0x004c6fb9/0x004c6fe6) + notify 0x004de2c0
// build chunk 12 (0x0c) over the pinned-out 0x005bc1f8 terrain global.
// RET 0x4 (0x004c701b).
