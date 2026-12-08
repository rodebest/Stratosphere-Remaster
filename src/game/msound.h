// Stratosphere rebuild - Milestone I6: shared types/globals for the msound
// (DirectSound) subsystem, merged from the local copies in
// decomp/aistudio_chunks/rebuild_replies/M025_reply.txt. Layouts are cross-checked
// against call sites in decomp/strat_all.asm (see msound.cpp for per-function notes).
//
// COM objects use MinGW <dsound.h>: the slots this subsystem actually calls match
// the standard vtables - the call sites show CreateSoundBuffer ds->[+0x0c] (0x0051f008
// area), SetCooperativeLevel ds->[+0x18] (0x0051ef5f), SetFormat buf->[+0x38],
// Play primary buf->[+0x30] (0x0051f1e5), Release buf->[+0x08]; music.cpp already
// used dsound.h (Restore = +0x50) against the same objects.
//
// CVirtualFile and its vtable come from src/game/vfs.h (canonical copy); slot names
// in the reply's local copy (lpVtbl) were renamed to vfs.h's member (vtable).
// The three msound functions rebuilt earlier in msound.cpp (0x5200e0/0x520ab0/
// 0x520bb0) are NOT re-declared here as RE_FUNC macros: the names below are the
// canonical ones, and msound.cpp calls its own definitions directly. Cross-TU
// callers use RE_FUNC with the original VAs (the hooks redirect them).
#pragma once

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <cstdint>
#include <string.h>
#include "../core/re.h"
#include "strat.h"
#include "vfs.h"
#include "../data/globals.h"

struct SoundManager;
struct SoundNode;
struct SoundObject;
struct SoundStreamInfo;
struct SoundChannelEntry;
struct SoundBankRecord;
struct SoundQueueNode;
struct WacHeader;
struct WacDecoderState;
struct SoundNodeHandle;

#pragma pack(push, 1)
// One bank record: name pointer + flags byte (bit1 = preload at create, bit0 =
// "streaming/loop" used by SoundCreateBuffer), preload order, duration factor.
struct SoundBankRecord {
    char *name;
    uint8_t flags;
    int8_t preloadOrder;
    float durationFactor;
};
#pragma pack(pop)
static_assert(sizeof(SoundBankRecord) == 0x0a, "SoundBankRecord size");
static_assert(offsetof(SoundBankRecord, flags) == 0x04, "SoundBankRecord::flags");
static_assert(offsetof(SoundBankRecord, preloadOrder) == 0x05, "SoundBankRecord::preloadOrder");
static_assert(offsetof(SoundBankRecord, durationFactor) == 0x06, "SoundBankRecord::durationFactor");

// .slb bank file header (read by SoundBankLoad 0x521200, not rebuilt yet).
struct SoundBankHeader {
    float version;
    int32_t soundCount;
    int32_t channelCount;
    int32_t recordSize;
    int32_t channelEntrySize;
    int32_t stringTableSize;
};
static_assert(sizeof(SoundBankHeader) == 0x18, "SoundBankHeader size");

// One channel row of the bank: how a sound plays (mode 0..4), priority and gates.
// +0x06..+0x10 are the 3D-attenuation parameters, read by SoundSetChannelPos
// 0x005223c0: baseVolume (int16, MOVSX [ESI+6] at 0x005224e2/0x00522503),
// minDistance ([ESI+8], FCOMP at 0x005224d8), maxDistance ([ESI+0xc], squared and
// FCOMPP'd at 0x005224c5) and the rolloff selector at +0x10 (CMP [ESI+0x10] against
// 0x3f800000 = 1.0f at 0x005224eb and against 0x40000000 = 2.0f at 0x00522532; any
// other bit pattern is the exponent FLD'd at 0x0052255a).
struct SoundChannelEntry {
    int16_t soundIdx;
    uint8_t mode;              // +0x02 low 3 bits = play mode (switch in SoundPlayObject); bit 0x10 = accumulate stereo energy instead of playing (TEST [EAX+2],0x10 at 0x00522014, [ESI+2] at 0x005226b3)
    int8_t priority;           // +0x03 node ordering (SoundCreateNode); queue pick in SoundFlushQueues (0x005228c2)
    int8_t priorityBeforeGate; // +0x04
    int8_t priorityAfterGate;  // +0x05
    int16_t baseVolume;        // +0x06 dB level inside minDistance; also the -2000-delta term base (MOV EAX,0xfffff830; SUB at 0x00522509)
    float minDistance;         // +0x08
    float maxDistance;         // +0x0c (also returned by 0x00522790: FLD [EAX+EDX*4+0xc] at 0x005227a2)
    float rolloff;             // +0x10 attenuation model (see above)
    int32_t queueTimeout;      // +0x14 ms a queued request waits in SoundFlushQueues (0 = never times out, 0x0052287f)
    int32_t retriggerCooldown; // +0x18 ms, checked against SoundObject::lastPlayTime; also the re-queue guard in SoundQueueChannel (0x0052220c)
};
static_assert(sizeof(SoundChannelEntry) == 0x1c, "SoundChannelEntry size");
static_assert(offsetof(SoundChannelEntry, mode) == 0x02, "SoundChannelEntry::mode");
static_assert(offsetof(SoundChannelEntry, priority) == 0x03, "SoundChannelEntry::priority");
static_assert(offsetof(SoundChannelEntry, priorityBeforeGate) == 0x04, "SoundChannelEntry::priorityBeforeGate");
static_assert(offsetof(SoundChannelEntry, priorityAfterGate) == 0x05, "SoundChannelEntry::priorityAfterGate");
static_assert(offsetof(SoundChannelEntry, baseVolume) == 0x06, "SoundChannelEntry::baseVolume");
static_assert(offsetof(SoundChannelEntry, minDistance) == 0x08, "SoundChannelEntry::minDistance");
static_assert(offsetof(SoundChannelEntry, maxDistance) == 0x0c, "SoundChannelEntry::maxDistance");
static_assert(offsetof(SoundChannelEntry, rolloff) == 0x10, "SoundChannelEntry::rolloff");
static_assert(offsetof(SoundChannelEntry, queueTimeout) == 0x14, "SoundChannelEntry::queueTimeout");
static_assert(offsetof(SoundChannelEntry, retriggerCooldown) == 0x18, "SoundChannelEntry::retriggerCooldown");

// WAC (compressed .wac) header, 0x54 bytes, read whole by SoundWavOpen/SoundWaveFormatRead.
#pragma pack(push, 1)
struct WacHeader {
    uint32_t unk_00;
    int32_t numSamples;   // +0x04 PCM byte size reported = numSamples * 2
    uint32_t sampleRate;  // +0x08
    uint8_t unk_0c[0x32];
    uint16_t adpcmType;   // +0x3e
    int16_t blockSamples; // +0x40
    uint16_t unk_42;
    int32_t blockBits;    // +0x44
    uint8_t unk_48[0x0c];
};
#pragma pack(pop)
static_assert(sizeof(WacHeader) == 0x54, "WacHeader size");
static_assert(offsetof(WacHeader, numSamples) == 0x04, "WacHeader::numSamples");
static_assert(offsetof(WacHeader, sampleRate) == 0x08, "WacHeader::sampleRate");
static_assert(offsetof(WacHeader, adpcmType) == 0x3e, "WacHeader::adpcmType");
static_assert(offsetof(WacHeader, blockSamples) == 0x40, "WacHeader::blockSamples");
static_assert(offsetof(WacHeader, blockBits) == 0x44, "WacHeader::blockBits");

// Decoder state passed to SOS_DecompressADPCM (0x004deeb4, rebuilt below as a
// static inline so tests/unit_tests.cpp compiles the same source and A/Bs it
// against the original bytes from original/strat.exe).
struct WacDecoderState {
    void *srcPtr;
    void *dstPtr;
    uint16_t sample;   // +0x08 running sample (MOV CX,[ESI+8]/MOV [ESI+8],AX); zeroed on loop rewind (SoundStreamRefill)
    uint16_t delta;    // +0x0a running delta  (MOV CX,[ESI+0xa]/MOV [ESI+0xa],CX)
    uint16_t bytesPerBlock; // +0x0c blockBits/4 rounded toward zero (dwords per block; I6 note)
    uint16_t adpcmType;     // +0x0e 1/2/4 select those decoders, anything else runs the 3-bit code
};
static_assert(sizeof(WacDecoderState) == 0x10, "WacDecoderState size");
static_assert(offsetof(WacDecoderState, sample) == 0x08, "WacDecoderState::sample");
static_assert(offsetof(WacDecoderState, delta) == 0x0a, "WacDecoderState::delta");
static_assert(offsetof(WacDecoderState, bytesPerBlock) == 0x0c, "WacDecoderState::bytesPerBlock");
static_assert(offsetof(WacDecoderState, adpcmType) == 0x0e, "WacDecoderState::adpcmType");

// The four ADPCM step tables (g_SOS_ADPCMTable1Bit..4Bit) now have
// their canonical lines in src/data/globals.h (moved by the D1 task 2026-10-30; the
// asm-checked bases/strides notes are kept there).

// Table-selection seam. The game build uses the fixed VAs above. tests/
// unit_tests.cpp defines SOS_ADPCM_TABLES_HEAP before including this header
// and provides its own SOS_ADPCM_TABLE(): those VAs cannot be mapped inside
// an arbitrary 32-bit process (WoW64 places some system DLLs in 0x56xxxxxx),
// so the A/B test compiles the shipped tables into a heap block and retargets
// the original code's `ADD ESI,base` immediates to the same block.
#ifndef SOS_ADPCM_TABLES_HEAP
static inline const uint16_t *SOS_ADPCM_TABLE(uint16_t adpcmType)
{
    if (adpcmType == 1) return g_SOS_ADPCMTable1Bit;
    if (adpcmType == 2) return g_SOS_ADPCMTable2Bit;
    if (adpcmType == 4) return g_SOS_ADPCMTable4Bit;
    return g_SOS_ADPCMTable3Bit;    // any other value runs the 3-bit code (0x004deefb fallthrough)
}
#endif

// Rebuilt SOS_DecompressADPCM (0x004deeb4..0x004dfb21, 3186 B of hand-written
// asm: ENTER/CLD/PUSHAD/PUSH ES;MOV ES,DS; ... STOSW ...;POPAD/LEAVE/RET).
// asm-checked 2026-10-28 against decomp/strat_all.asm lines 288912..290112.
// Semantics the C below reproduces:
//  - block_count == 0: CMP word [EBP+0xc],0 / JZ -> LEAVE,RET (0x004deeb8):
//    nothing, including the state, is touched.
//  - Registers: EBP=src, EDI=dst, AX=sample, CX=delta; sample/delta arithmetic
//    is 16-bit visible (ADD CX,mem16; ADD EAX,ECX; only AX/CX are stored back).
//  - Dispatch CMP BX,1/2/4 else the 3-bit code (0x004deee7..0x004deeff); BX is
//    never used as a shift amount, the branch constants are fixed.
//  - One block = bytesPerBlock dwords. The FIRST dword of each block supplies
//    the table row from its low byte (MOV ESI,EDX; AND ESI,0xff; SHL ESI,bits+1;
//    ADD ESI,base), then EDX >>= 7. Extra dwords reuse that row (ESI is not
//    reloaded in the 0x004df071-style loop) and start with ROL 1 (0x004df077).
//  - Per sample: delta += row[(EDX & mask) >> 1] (mask 2/6/0xe/0x1e - EDX&mask
//    is the BYTE offset into the row), sample += delta, *dst++ = (int16)sample,
//    then ROR EDX, bits (1/2/3/4). Unrolled counts first/extra: 24/32, 12/16,
//    8/10, 6/8.
//  - Loop counters are 16-bit (CMP word/DEC word [ESP]/[ESP+8]; DEC BX; JNZ),
//    so bytesPerBlock == 0 runs 0xFFFF extra dwords like the original.
//  - Normal-path-only write-back at the epilogue 0x004defb8:
//    MOV [ESI],EBP; [ESI+4],EDI; [ESI+8],AX; [ESI+0xa],CX (bytesPerBlock and
//    adpcmType are never written).
static inline void SOS_DecompressADPCM(WacDecoderState *state, uint16_t block_count)
{
    if (block_count == 0)
        return;

    const uint8_t *src = (const uint8_t *)state->srcPtr;
    int16_t *dst = (int16_t *)state->dstPtr;
    uint16_t sample = state->sample;
    uint16_t delta = state->delta;
    const uint16_t *table;
    uint32_t bits, mask, n_first, n_extra;

    switch (state->adpcmType) {
        case 1:  bits = 1; mask = 0x2u;  n_first = 24; n_extra = 32; break;
        case 2:  bits = 2; mask = 0x6u;  n_first = 12; n_extra = 16; break;
        case 4:  bits = 4; mask = 0x1eu; n_first = 6;  n_extra = 8;  break;
        default: bits = 3; mask = 0xeu;  n_first = 8;  n_extra = 10; break;
    }
    table = SOS_ADPCM_TABLE(state->adpcmType);

    for (uint16_t b = block_count;;) {
        uint32_t raw, d, i;
        const uint16_t *row;
        memcpy(&raw, src, 4); src += 4;                 // MOV EDX,[EBP]; ADD EBP,4
        row = table + ((raw & 0xffu) << bits);          // AND 0xff; SHL; ADD base
        d = raw >> 7;
        for (i = n_first; i-- != 0;) {
            delta = (uint16_t)(delta + row[(d & mask) >> 1]);
            sample = (uint16_t)(sample + delta);
            *dst++ = (int16_t)sample;                   // STOSW
            d = (d >> bits) | (d << (32 - bits));       // ROR EDX,bits
        }
        for (uint16_t extra = (uint16_t)(state->bytesPerBlock - 1); extra != 0; extra--) {
            memcpy(&raw, src, 4); src += 4;
            d = (raw << 1) | (raw >> 31);               // ROL EDX,1
            for (i = n_extra; i-- != 0;) {
                delta = (uint16_t)(delta + row[(d & mask) >> 1]);
                sample = (uint16_t)(sample + delta);
                *dst++ = (int16_t)sample;
                d = (d >> bits) | (d << (32 - bits));
            }
        }
        if (--b == 0)
            break;                                      // DEC word [ESP]/[ESP+8]; JNZ
    }

    state->srcPtr = (void *)src;                        // epilogue 0x004defbc write-back
    state->dstPtr = dst;
    state->sample = sample;
    state->delta = delta;
}

// The buffer descriptor as the game's SoundObject stores it: only the first five
// DSBUFFERDESC fields (0x14 bytes). MinGW's DSBUFFERDESC adds guid3DAlgorithm and
// would push isCompressed off its +0x28 slot (evidence: 0x005203c8 compares
// obj+0x4 with obj+0x14, and the WAC write path stores through obj+0x14..0x27).
// Cast to (const DSBUFFERDESC *) at the COM calls.
struct SoundDSBufferDesc {
    DWORD dwSize;              // +0x00
    DWORD dwFlags;             // +0x04
    DWORD dwBufferBytes;       // +0x08
    DWORD dwReserved;          // +0x0c
    WAVEFORMATEX *lpwfxFormat; // +0x10
};
static_assert(sizeof(SoundDSBufferDesc) == 0x14, "SoundDSBufferDesc size");
static_assert(offsetof(SoundDSBufferDesc, lpwfxFormat) == 0x10, "SoundDSBufferDesc::lpwfxFormat");

// One loaded sound: either a static IDirectSoundBuffer (WAV) or compressed WAC data
// + header, from which nodes create their own buffers (SoundCreateNode).
struct SoundObject {
    IDirectSoundBuffer *dsBuffer; // +0x00 NULL until SoundCreateBuffer succeeds
    uint32_t dataSize;            // +0x04 PCM bytes
    uint32_t durationMs;          // +0x08
    uint32_t lastPlayTime;        // +0x0c clock tick of last play (cooldown gate)
    SoundBankRecord *info;        // +0x10 copy of the bank record (own name string)
    SoundDSBufferDesc dsbd;       // +0x14 format desc used for WAC node buffers
    int32_t isCompressed;         // +0x28 WAC
    void *compressedData;         // +0x2c WAC ADPCM stream bytes
    WacHeader *wacHeader;         // +0x30
};
static_assert(sizeof(SoundObject) == 0x34, "SoundObject size");
static_assert(offsetof(SoundObject, dsBuffer) == 0x00, "SoundObject::dsBuffer");
static_assert(offsetof(SoundObject, dataSize) == 0x04, "SoundObject::dataSize");
static_assert(offsetof(SoundObject, durationMs) == 0x08, "SoundObject::durationMs");
static_assert(offsetof(SoundObject, lastPlayTime) == 0x0c, "SoundObject::lastPlayTime");
static_assert(offsetof(SoundObject, info) == 0x10, "SoundObject::info");
static_assert(offsetof(SoundObject, dsbd) == 0x14, "SoundObject::dsbd");
static_assert(offsetof(SoundObject, dsbd.lpwfxFormat) == 0x24, "SoundObject::dsbd.lpwfxFormat");
static_assert(offsetof(SoundObject, isCompressed) == 0x28, "SoundObject::isCompressed");
static_assert(offsetof(SoundObject, compressedData) == 0x2c, "SoundObject::compressedData");
static_assert(offsetof(SoundObject, wacHeader) == 0x30, "SoundObject::wacHeader");

// Public handle (Sound_Play/Sound_Stop/etc. API): node + generation stamp.
struct SoundNodeHandle {
    SoundNode *node;
    uint32_t generation;
};
static_assert(sizeof(SoundNodeHandle) == 0x08, "SoundNodeHandle size");

// Per-stream state for a streaming node (music). +0x18/+0x1c are the EOF stop
// cursor machinery; see msound.cpp SoundStreamRefill.
struct SoundStreamInfo {
    void *fileOrMmio;       // +0x00 HMMIO (WAV) or CVirtualFile* (WAC)
    uint32_t dataStartOffset; // +0x04 where the data payload starts (loop rewind)
    uint32_t bytesDelivered;  // +0x08 read so far from the file
    uint8_t state;            // +0x0c 1=eof-stopped 2=streaming 3=paused 4=? 5=crossfade-out
    uint8_t pad_0d[3];
    uint32_t chunkSize;       // +0x10 refill granularity
    uint32_t bufferSize;      // +0x14 circular DS buffer size (usually 0x2b140)
    int32_t stopCursor;       // +0x18 byte offset to stop at, -1 = unset
    uint8_t stopArmed;        // +0x1c
    uint8_t pad_1d[3];
    SoundNodeHandle *crossfadeNext; // +0x20
    WacDecoderState *wacDecoder;    // +0x24 NULL for WAV streams
};
static_assert(sizeof(SoundStreamInfo) == 0x28, "SoundStreamInfo size");
static_assert(offsetof(SoundStreamInfo, fileOrMmio) == 0x00, "SoundStreamInfo::fileOrMmio");
static_assert(offsetof(SoundStreamInfo, dataStartOffset) == 0x04, "SoundStreamInfo::dataStartOffset");
static_assert(offsetof(SoundStreamInfo, bytesDelivered) == 0x08, "SoundStreamInfo::bytesDelivered");
static_assert(offsetof(SoundStreamInfo, state) == 0x0c, "SoundStreamInfo::state");
static_assert(offsetof(SoundStreamInfo, chunkSize) == 0x10, "SoundStreamInfo::chunkSize");
static_assert(offsetof(SoundStreamInfo, bufferSize) == 0x14, "SoundStreamInfo::bufferSize");
static_assert(offsetof(SoundStreamInfo, stopCursor) == 0x18, "SoundStreamInfo::stopCursor");
static_assert(offsetof(SoundStreamInfo, stopArmed) == 0x1c, "SoundStreamInfo::stopArmed");
static_assert(offsetof(SoundStreamInfo, crossfadeNext) == 0x20, "SoundStreamInfo::crossfadeNext");
static_assert(offsetof(SoundStreamInfo, wacDecoder) == 0x24, "SoundStreamInfo::wacDecoder");

// A playing instance (music or one-shot SFX) on the active list.
struct SoundNode {
    SoundObject *soundObj;    // +0x00
    SoundChannelEntry *channelEntry; // +0x04
    uint8_t isPaused;         // +0x08
    int8_t fadeDir;           // +0x09 0=none, -1 (0xff) fade out, 1 fade in
    uint16_t pad_0a;
    int32_t fadeStep;         // +0x0c volume units per pump
    int32_t fadeTargetVol;    // +0x10
    int32_t loopCount;        // +0x14 -1 = infinite (non-stream)
    SoundStreamInfo *streamInfo; // +0x18 NULL for non-stream nodes
    IDirectSoundBuffer *dsBuffer; // +0x1c
    uint8_t isPlaying;        // +0x20
    uint8_t pad_21[3];
    uint32_t writePos;        // +0x24 write cursor into the circular buffer
    uint32_t generation;      // +0x28 (0 = freed slot; handle validity check)
    uint32_t gateDeadline;    // +0x2c
    SoundNode *prev;          // +0x30
    SoundNode *next;          // +0x34
};
static_assert(sizeof(SoundNode) == 0x38, "SoundNode size");
static_assert(offsetof(SoundNode, soundObj) == 0x00, "SoundNode::soundObj");
static_assert(offsetof(SoundNode, channelEntry) == 0x04, "SoundNode::channelEntry");
static_assert(offsetof(SoundNode, isPaused) == 0x08, "SoundNode::isPaused");
static_assert(offsetof(SoundNode, fadeDir) == 0x09, "SoundNode::fadeDir");
static_assert(offsetof(SoundNode, fadeStep) == 0x0c, "SoundNode::fadeStep");
static_assert(offsetof(SoundNode, fadeTargetVol) == 0x10, "SoundNode::fadeTargetVol");
static_assert(offsetof(SoundNode, loopCount) == 0x14, "SoundNode::loopCount");
static_assert(offsetof(SoundNode, streamInfo) == 0x18, "SoundNode::streamInfo");
static_assert(offsetof(SoundNode, dsBuffer) == 0x1c, "SoundNode::dsBuffer");
static_assert(offsetof(SoundNode, isPlaying) == 0x20, "SoundNode::isPlaying");
static_assert(offsetof(SoundNode, writePos) == 0x24, "SoundNode::writePos");
static_assert(offsetof(SoundNode, generation) == 0x28, "SoundNode::generation");
static_assert(offsetof(SoundNode, gateDeadline) == 0x2c, "SoundNode::gateDeadline");
static_assert(offsetof(SoundNode, prev) == 0x30, "SoundNode::prev");
static_assert(offsetof(SoundNode, next) == 0x34, "SoundNode::next");

// Queue request inside SoundManager.queuePool (stride 0x20, two lists of 16).
// Chain shape from the init writes in SoundInitDevice (asm 0x0051f168..0x0051f1d6:
// next at +0x18, prev at +0x1c). Field writes are the enqueue block of
// SoundQueueChannel 0x005221e0 (0x005222b9..0x00522344: channelIdx word at +0x00,
// order at +0x0c, pan at +0x04, volume at +0x08, tick at +0x10, consumed byte at
// +0x14, prev zeroed) and the picks/timeouts in SoundFlushQueues 0x005227b0.
struct SoundQueueNode {
    int16_t channelIdx;     // +0x00 (word compared against the request index)
    int16_t pad_02;         // +0x02 never written
    int32_t pan;            // +0x04
    int32_t volume;         // +0x08
    uint32_t order;         // +0x0c queueCounter value at enqueue time (tie-break, 0x005228e0)
    uint32_t enqueueTime;   // +0x10 clock tick (also refreshed by the cooldown path)
    uint8_t consumed;       // +0x14 1 = played or timed out; reclaimed by SoundFlushQueues
    uint8_t pad_15[3];
    SoundQueueNode *next;   // +0x18
    SoundQueueNode *prev;   // +0x1c
};
static_assert(sizeof(SoundQueueNode) == 0x20, "SoundQueueNode size");
static_assert(offsetof(SoundQueueNode, channelIdx) == 0x00, "SoundQueueNode::channelIdx");
static_assert(offsetof(SoundQueueNode, pan) == 0x04, "SoundQueueNode::pan");
static_assert(offsetof(SoundQueueNode, volume) == 0x08, "SoundQueueNode::volume");
static_assert(offsetof(SoundQueueNode, order) == 0x0c, "SoundQueueNode::order");
static_assert(offsetof(SoundQueueNode, enqueueTime) == 0x10, "SoundQueueNode::enqueueTime");
static_assert(offsetof(SoundQueueNode, consumed) == 0x14, "SoundQueueNode::consumed");
static_assert(offsetof(SoundQueueNode, next) == 0x18, "SoundQueueNode::next");
static_assert(offsetof(SoundQueueNode, prev) == 0x1c, "SoundQueueNode::prev");

// One row of the stereo-energy accumulator (SoundManager.accumTable, 8 rows,
// stride 0x18, count at +0x878): channelIdx word at +0x00, left energy double at
// +0x08, right energy double at +0x10 (FADD targets 0x005229d7/0x005229e5 in
// SoundAccumulate, FLD [EBX-8]/[EBX] in SoundAccumFlush).
struct SoundAccumEntry {
    int16_t channelIdx;   // +0x00
    uint8_t pad_02[6];
    double leftEnergy;    // +0x08
    double rightEnergy;   // +0x10
};
static_assert(sizeof(SoundAccumEntry) == 0x18, "SoundAccumEntry size");
static_assert(offsetof(SoundAccumEntry, leftEnergy) == 0x08, "SoundAccumEntry::leftEnergy");
static_assert(offsetof(SoundAccumEntry, rightEnergy) == 0x10, "SoundAccumEntry::rightEnergy");

// The manager object, 0x8a8 bytes, allocated by Mem_Alloc (0x523420) and stored
// in g_SoundMgr_5b78c8. Slot offsets are those used by the msound.cpp rebuilt functions
// (b0c995b comments: +0x388 list, +0x398 count, +0x88c CS) and by the stop-block
// docs in sound_fixes.cpp (+0x87c..+0x888).
struct SoundManager {
    IDirectSound *ds;             // +0x000
    IDirectSoundBuffer *primaryBuffer; // +0x004
    SoundNode nodePool[16];       // +0x008
    SoundNode *activeHead;        // +0x388
    SoundNode *freeHead;          // +0x38c
    SoundObject **soundTable;     // +0x390
    SoundChannelEntry *channelTable; // +0x394
    int32_t activeNodeCount;      // +0x398
    int32_t soundCount;           // +0x39c
    uint32_t nextGeneration;      // +0x3a0
    SoundQueueNode queuePool[32]; // +0x3a4
    SoundQueueNode *queueHead[2]; // +0x7a4 (mode 3/4 active queues: [self+0x798+mode*4])
    SoundQueueNode *queueFreeHead[2]; // +0x7ac (free lists: [self+0x7a0+mode*4])
    int32_t queueCounter;         // +0x7b4 (order stamp, SoundQueueChannel 0x005222ce)
    SoundAccumEntry accumTable[8]; // +0x7b8 (0xc0 bytes, stride 0x18)
    int32_t accumCount;           // +0x878
    HANDLE stopEvent;             // +0x87c
    int32_t stopRequested;        // +0x880
    int32_t threadExited;         // +0x884
    HANDLE threadHandle;          // +0x888
    CRITICAL_SECTION cs;          // +0x88c
    uint32_t unk_8a4;             // +0x8a4
};
static_assert(sizeof(SoundManager) == 0x8a8, "SoundManager size");
static_assert(offsetof(SoundManager, ds) == 0x000, "SoundManager::ds");
static_assert(offsetof(SoundManager, primaryBuffer) == 0x004, "SoundManager::primaryBuffer");
static_assert(offsetof(SoundManager, nodePool) == 0x008, "SoundManager::nodePool");
static_assert(offsetof(SoundManager, activeHead) == 0x388, "SoundManager::activeHead");
static_assert(offsetof(SoundManager, freeHead) == 0x38c, "SoundManager::freeHead");
static_assert(offsetof(SoundManager, soundTable) == 0x390, "SoundManager::soundTable");
static_assert(offsetof(SoundManager, channelTable) == 0x394, "SoundManager::channelTable");
static_assert(offsetof(SoundManager, activeNodeCount) == 0x398, "SoundManager::activeNodeCount");
static_assert(offsetof(SoundManager, soundCount) == 0x39c, "SoundManager::soundCount");
static_assert(offsetof(SoundManager, nextGeneration) == 0x3a0, "SoundManager::nextGeneration");
static_assert(offsetof(SoundManager, queuePool) == 0x3a4, "SoundManager::queuePool");
static_assert(offsetof(SoundManager, queueHead) == 0x7a4, "SoundManager::queueHead");
static_assert(offsetof(SoundManager, queueFreeHead) == 0x7ac, "SoundManager::queueFreeHead");
static_assert(offsetof(SoundManager, queueCounter) == 0x7b4, "SoundManager::queueCounter");
static_assert(offsetof(SoundManager, accumTable) == 0x7b8, "SoundManager::accumTable");
static_assert(offsetof(SoundManager, accumCount) == 0x878, "SoundManager::accumCount");
static_assert(offsetof(SoundManager, stopEvent) == 0x87c, "SoundManager::stopEvent");
static_assert(offsetof(SoundManager, stopRequested) == 0x880, "SoundManager::stopRequested");
static_assert(offsetof(SoundManager, threadExited) == 0x884, "SoundManager::threadExited");
static_assert(offsetof(SoundManager, threadHandle) == 0x888, "SoundManager::threadHandle");
static_assert(offsetof(SoundManager, cs) == 0x88c, "SoundManager::cs");

// ---- Globals: every address used by this module now has ONE canonical line in
// src/data/globals.h (included above; the asm-operand notes for each address are
// kept there). Renamed where several files named the same slot: g_SoundMgr ->
// g_SoundMgr_5b78c8, g_ClockFrozen/g_ClockCachedTick/g_ClockEpoch ->
// g_ClockPauseCount_5bd960/g_ClockPausedAt_5bd964/g_ClockBaseTick_5bd968,
// g_FileManager -> g_pFileManager_5eaec0, g_MusicVolumeIdx -> g_MusicVolumeIdx_5ef06c,
// g_VolumeTable -> g_MusicVolTable_56e988, g_SoundNetSession -> g_NetSession_574644,
// g_SoundCameraFortress -> g_pCameraController_5bde80, g_StrModeRb/g_StrModeWb ->
// g_StrModeRb_5414a4/g_StrModeWb_5414cc, g_SoundCamRightX/FwdX/FwdY/RightZ/FwdZ ->
// g_ViewMat_00558e08/10/20/28/30 (g_SoundCamRightY keeps its name: only msound
// names that slot). ----

// ---- External callees (RE_FUNC; conventions checked against decomp/strat_all.asm
// RET n / caller ADD ESP at the call sites) ----
#define NullSub_00403f60              RE_FUNC(void (__fastcall *)(const char *), 0x403f60) // bare RET
#define NullSub_DebugLogStub          RE_FUNC(void (__cdecl *)(const char *, ...), 0x00404200)
#define Explore_FatalErrorExit        RE_FUNC(void (__fastcall *)(const char *), 0x4ad770) // ECX = message
#define File_ResolveAssetPath         RE_FUNC(void (__fastcall *)(char *, const char *, const void *, const void *), 0x4d3f90)
#define VFS_Open                    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x4dbcf0) // H1: was CFileManager_OpenFileAuto; RET 0x10
#define CFileManager_OpenFileShared   RE_FUNC(CVirtualFile *(__attribute__((thiscall)) *)(void *, const char *, const char *, int, const char *, int), 0x4dbd30) // RET 0x14
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80) // RET 4
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void (__fastcall *)(CVirtualFile *, int32_t), 0x4de290)
// SOS_DecompressADPCM (0x4deeb4) is rebuilt: static inline above, hooked in msound.cpp.
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)
// M127d-8 (standalone): 0x527e6c is an import THUNK (Ghidra read_memory of its bytes this
// session: ff25c4046000 = JMP [0x006004c4]; scratch/scan.py over original/strat.exe: that
// IAT slot = DSOUND.dll DirectSoundCreate). <dsound.h> (included above) declares
// `DirectSoundCreate(LPCGUID,LPDIRECTSOUND*,LPUNKNOWN)` - LPCGUID takes the NULL, and
// LPDIRECTSOUND is IDirectSound*, so the msound.cpp call (NULL, &self->ds, NULL) compiles
// against it unchanged. The exe link needs -ldsound (HC8): _DirectSoundCreate@12 (nm libdsound.a).
#ifdef STRAT_STANDALONE
#define DirectSoundCreate_Thunk       DirectSoundCreate
#else
#define DirectSoundCreate_Thunk       RE_FUNC(HRESULT (__stdcall *)(const void *, IDirectSound **, void *), 0x527e6c)
#endif
#define Strat_sprintf crt_sprintf  // M124i bridge (was RE_FUNC at 0x00528320)
#define Strat_atexit crt_atexit  // M124i bridge (was RE_FUNC at 0x005284d0)
#define Strat_beginthread crt_beginthread  // M124i bridge (was RE_FUNC at 0x005287c0)  // // caller ADD ESP,0xc at 0x0051f289
#define CRT_strstr crt_strstr  // M124i bridge (was RE_FUNC at 0x00529990)  // // 0x0051f377
