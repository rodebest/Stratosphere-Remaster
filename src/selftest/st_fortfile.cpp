// Differential self-tests for the .f01 fortress serializer (src/game/fortfile.cpp), M138d.
// See src/core/selftest.h.
//
// TASKS.md M138d names 10 "untested functions" in fortfile.cpp; the pack asm read THIS
// session (and Ghidra get_function_by_address for 0x0042a2b0) shows 8 of them are LAB
// sub-blocks inside already-hooked parents - RE_REPLACE is forbidden at those addresses
// (check_hooks rule (a)), so each gets a SKIP row naming its parent, and the parent
// carries the test or the blocker. Two of the 10 are real functions already covered:
// 0x0042b780 (test at st_d3dapp.cpp:2616) and the 0x0042ba20/0x0042b290/0x0042bb50/
// 0x0042b6e0 tests at st_d3dapp.cpp:2596/2634/2648/2730 (grep THIS session).

#include "../core/selftest.h"
#include "../game/fortfile.h"
#include <string.h>

// ---------------------------------------------------------------------------
// Skip rows for the 10 M138d addresses (every cited call below was seen in the
// asm dumps of THIS session's context pack or the fnctx callee lists quoted
// next to the row).
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x0042a2b0): LAB sub-block inside CFortress_TickAutoRebuildAndTileRepair (Ghidra body 0x00429f70..0x0042a2eb, not a fortfile.cpp function); the block calls CFortress_QueueHexBuildAction (0x0042a2cc CALL 0x00436100), FLD g_fNormalTileBuildTime [0x00589958] and __ftol 0x005283d0, and its EBX/ESI is a live CFortress graph - no mockable entry.
// RE_SELFTEST_SKIP(0x0042a580): LAB inside Fortress_SaveFortFile 0x0042a520; the dump THIS session shows VFS_Open 0x004dbcf0 at 0x0042a595, FortFile_Write call at 0x0042a5a3, VFS_Close 0x004dbd80 at 0x0042a5b9 and Mem_Free 0x00523220 at 0x0042a5ca/0x0042a5d3: the CFileManager open-file registry is not mockable (docs/reviews/FABLE_QUEUE.md Q64) and the heap pair is not reset between self-test sides (Q63).
// RE_SELFTEST_SKIP(0x0042a930): LAB inside FortFile_InitFromFortress 0x0042a910; the dump THIS session dereferences a live CFortress graph ([EBX+0x318] name source 0x0042a97b, [EBX+0x3d8c/0x3d90] component list 0x0042aa0e-0x0042aa9c, component->def string via MOV ECX,[ECX+0x54c]; MOV EDX,[ECX+8] at 0x0042aad8-0x0042aadf) and allocates the record array via Mem_Alloc 0x00523420 at 0x0042aa57 storing it at self+0x0.
// RE_SELFTEST_SKIP(0x0042ac00): loop tail of FortFile_Write 0x0042ab00 (JL 0x0042abc5 backedge at 0x0042ac06 seen THIS session) - COVERED by the RE_SELFTEST(0x0042ab00) below, which walks this loop on both sides.
// RE_SELFTEST_SKIP(0x0042ae70): LAB inside FortFile_Read 0x0042ac30; the dump THIS session shows strncpy 0x00528220 at 0x0042ae74, the (int8)[EBP+0xb0]*0xa0 record-array Mem_Alloc 0x00523420 at 0x0042aedd stored to self+0x0, and per-record CFortFileUnitRecord_Deserialize CALL 0x0042c3c0 at 0x0042af0c (which itself reaches the heap/def tables) - heap pointers stored in compared buffers.
// RE_SELFTEST_SKIP(0x0042b1c0): LAB inside FortFile_Validate 0x0042af40; the dump THIS session calls CFortFileSerializer_ValidateAndPlaceComponents (0x0042b1c4 CALL 0x0042bbf0) and CFortFileSerializer_ResetToMinimalDefaultFort (0x0042b203 CALL 0x0042b540); fnctx THIS session lists 0x0042bbf0 callees incl. Mem_Alloc 0x00523420 and Mem_Free 0x00523220 (heap arrays stored into the compared serializer object).
// RE_SELFTEST_SKIP(0x0042b470): LAB inside CFortFileSerializer_ValidateTileConnectivityAndCost 0x0042b290 (RET block 0x0042b522..0x0042b53c seen THIS session) - COVERED by RE_SELFTEST(0x0042b290) at st_d3dapp.cpp:2596 (grep THIS session).
// RE_SELFTEST_SKIP(0x0042b780): not an open line - RE_SELFTEST(0x0042b780) at st_d3dapp.cpp:2616 already exercises this function (audit row stale).
// RE_SELFTEST_SKIP(0x0042ba50): LAB inside CFortFileSerializer_UpdateNeighborAdjacencyMask 0x0042ba20 - COVERED by RE_SELFTEST(0x0042ba20) at st_d3dapp.cpp:2634 (grep THIS session).
// RE_SELFTEST_SKIP(0x0042be00): LAB inside CFortFileSerializer_ValidateAndPlaceComponents 0x0042bbf0; fnctx THIS session: callees 0x0042bf10, __ftol 0x005283d0, Mem_Alloc 0x00523420, _strncpy 0x00528220, Mem_Free 0x00523220 - compaction re-allocates self+0x0 (heap pointers in a compared buffer; SmartHeap state is not reset between sides, Q63).

// ---------------------------------------------------------------------------
// 0x0042ab00 FortFile_Write: thiscall ECX = FortFileData*, stack = CVirtualFile-like
// stream, RET 4 (asm THIS session, full body 0x0042ab00..0x0042ac20).
// It writes the serializer block-by-block through vtable slot +0x2c Write(buf,size,
// count) - GCC thiscall, callee-cleaned (no ADD ESP after any CALL [reg+0x2c]) - and
// calls CVirtualFile_NotifyWriteCallbacks (0x004de2c0, ECX = stream, EDX = Write
// return) after EVERY write (0x0042ab1f/0xab4b/0xab78/0xaba5/0xabe0). Write sizes
// seen at 0x0042ab0c-0x0042abd7: 4 bytes at self+0x04 (version float), 0x36 at
// self+0xa0 (v1.2 stat block), 0x80 at self+0x10d8 (mask1) and self+0x1158 (mask2),
// then for each unit (byte [self+0xb0] read SIGNED: 0x0042abbd MOV AL,[EBX+0xb0] /
// TEST+JLE skips the loop, MOVSX bound at 0x0042abf8) 0xd bytes at
// sub_buffer[0] + i*0xa0 + 0x90. Any Write returning 0 makes FortFile_Write return 0
// immediately (CMP EDI,0 / JNZ arms at 0x0042ab26..); count<=0 or a full walk of all
// records returns 1 (0x0042ac1d / 0x0042ac08).
// The mock stream is the session-451 MockImageStream: 0xf0 zeroed bytes after the
// vtable pointer keep 0x004de2c0 walking only null observer pointers (proven green
// for the image codecs, which call the same Notify functions).
// ---------------------------------------------------------------------------
namespace {

struct MockFortStream {
    void **vtable;               // +0x00
    uint8_t zeroedFields[0xf0];  // +0x04..0xf3: NotifyWrite walk sees only nulls
    uint8_t *data;               // +0xf4
    uint32_t pos;                // +0xf8
    uint32_t cap;                // +0xfc
};

size_t __attribute__((thiscall)) MockFortStream_Write(
        MockFortStream *self, const void *buf, size_t size, size_t count)
{
    if (size == 0 || count == 0) {
        return 0;
    }
    size_t total = size * count;
    if (self->pos + total <= self->cap) {
        memcpy(self->data + self->pos, buf, total);
        self->pos += (unsigned int)total;
        return count;
    }
    return 0;
}

} // namespace

typedef uint8_t (__attribute__((thiscall)) *FortFile_Write_t)(
        FortFileData *, MockFortStream *);
RE_SELFTEST(0x0042ab00, "FortFile_Write", 300)
{
    FortFileData *self = (FortFileData *)st.buf(0, sizeof(FortFileData));
    st.fill(self, sizeof(FortFileData));          // version/stat floats, name, masks
    // unit_count is read SIGNED (MOVSX); positive -> loop, zero -> return 1 direct.
    self->unit_count = (uint8_t)(st.range(0, 1) ? st.range(1, 7) : 0);
    // sub_buffer is only read when the loop runs; a fixed record array covers both.
    FortUnitRecord *recs = (FortUnitRecord *)st.buf(1, 8 * sizeof(FortUnitRecord));
    st.fill(recs, 8 * sizeof(FortUnitRecord));
    self->sub_buffer = recs;

    void **vtable = (void **)st.buf(2, 0x30);
    memset(vtable, 0, 0x30);
    vtable[0x2c / 4] = (void *)&MockFortStream_Write;   // Write(buf, size, count)

    uint8_t *out = (uint8_t *)st.buf(3, 0x1000);
    memset(out, 0, 0x1000);

    MockFortStream *stream = (MockFortStream *)st.buf(4, sizeof(MockFortStream));
    memset(stream, 0, sizeof(MockFortStream));
    stream->vtable = vtable;
    stream->data = out;
    // cap decides which write first fails (cumulative 4, 0x3a, 0xba, 0x13a bytes for
    // the four fixed blocks, then 0xd per record): random caps hit the early-fail,
    // late-fail and never-fails arms.
    stream->cap = st.range(0, 3) ? 0x1000u : (uint32_t)st.range(0, 0x200);

    st.ret(st.call<FortFile_Write_t>(self, stream));
}

// ---------------------------------------------------------------------------
// M138h (Tier A asmc signedness audit): the MOVSX at 0x0042af76 and 0x0042b0f7
// and the int8_t casts in FortFile_Validate verified asmc-ok against the pack
// asm dump of that session (tech_level/unit_count are uint8_t; the budget table
// and record walk index through the sign-extended value on both sides).
// ---------------------------------------------------------------------------
// RE_SELFTEST_SKIP(0x0042af40): FortFile_Validate calls CFortFileSerializer_ValidateAndPlaceComponents 0x0042bbf0 at 0x0042b1c4 (pack asm dump) and the CFortFileSerializer_ValidateTileConnectivityAndCost 0x0042b290 / CFortFileSerializer_ResetToMinimalDefaultFort 0x0042b540 calls at 0x0042b1af/0x0042b203 (fnctx callee list, same session as the skip rows above): 0x0042bbf0 and its callees Mem_Alloc 0x00523420 / Mem_Free 0x00523220 re-allocate self->sub_buffer, so fresh heap pointers end up in the compared object (Q63, same reason as the 0x0042b1c0 row inside this function). The signed tier gate and the (int8_t) budget-table index were checked against the asm instead (asmc-ok, see the audit note above).
