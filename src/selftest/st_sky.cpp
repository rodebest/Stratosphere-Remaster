// Differential self-tests for the fog/sky/weather code (src/game/sky.cpp). See src/core/selftest.h.
// T3 (session 111): the 10 candidates listed by selftest_candidates.py game/sky.
#include "../core/selftest.h"
#include "../game/sky.h"

typedef int32_t (__stdcall *ResetVtx_t)(void *, int32_t, int32_t);
// 0x004d5810 (asm this session): ECX=[ESP+8]=count; count<=0 -> skip (JLE 0x004d5819).
// Loop LAB_004d5826: [v+0x14]=0 (specular) unconditionally; EDX=[ESP+0xc]=resetDiffuse,
// JZ 0x004d5833 skips the store, so ONLY resetDiffuse==0 writes [v+0x10]=0xffffffff
// (color). Step 0x20 (WeatherVertex). Return value always 1 (MOV EAX,1 @0x004d5839), RET 0xc.
RE_SELFTEST(0x004d5810, "CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse", 300)
{
    WeatherVertex *v = (WeatherVertex *)st.buf(0, 8 * sizeof(WeatherVertex));
    st.fill(v, 8 * sizeof(WeatherVertex));
    int32_t count = (int32_t)st.range(0, 10) - 2;         // -2..8, 8*0x20 = buffer size
    int32_t resetDiffuse = (int32_t)st.range(0, 3) - 1;   // -1,0,1,2: only 0 triggers
    st.ret(st.call<ResetVtx_t>(v, count, resetDiffuse));
}

// Random IEEE-754 bit pattern (st.rand() twice = same value on both sides; x87
// NaN quieting is deterministic, so inf/NaN inputs are legal test material).
static float rndFloat(re_st_ctx &st)
{
    union { uint32_t u; float f; } c;
    c.u = st.rand();
    return c.f;
}

typedef void (__attribute__((thiscall)) *Integrate_t)(void *, float *, float, float, float);
// 0x004d61f0 (asm this session): thiscall ECX=self; stack (pos, dt, vx, vz), RET 0x10.
// Pure x87, no branch: pos[0] += vx*dt (FADD [EAX] 0x004d620b, FSTP [EAX] 0x004d621f),
// pos[2] += vz*dt (0x004d6215 / 0x004d6221), pos[1] -= FLD [ECX+0x68] fallSpeed * dt
// (0x004d61fc / FSUBR [EAX+4] 0x004d621a / FSTP [EAX+4] 0x004d6224). Only self+0x68 read.
RE_SELFTEST(0x004d61f0, "CRainWeatherSystem_IntegrateParticlePosition", 300)
{
    void *self = st.buf(0, 0x6c);
    st.fill(self, 0x6c);
    float *pos = (float *)st.buf(1, 12);
    st.fill(pos, 12);
    float dt = rndFloat(st), vx = rndFloat(st), vz = rndFloat(st);
    st.call<Integrate_t>(self, pos, dt, vx, vz);
}

typedef CWeatherParticleSystem *(__attribute__((thiscall)) *WptCtor_t)(CWeatherParticleSystem *, int32_t, int32_t);
// 0x004d8570 (asm this session): thiscall + stack (arg8, argC), RET 8, EAX=this
// (MOV EAX,ECX @0x004d8574). Writes [EAX]=0x53d440, +4=1, +8=arg8, +0xc=argC,
// +0x20/+0x24/+0x28=0 (0x004d857f-0x004d8595). CMP [0x005e0a48],ECX(0): flag==0 ->
// 360-entry LUT loop (FILD i; FMUL qword [0x0053d430] deg2rad; FSIN/FCOS; FSTP
// pairs at 0x005e0a50, EDX to 0x005e1594, 0x004d85a9-0x004d85d5) then flag=1
// (0x004d85d7). The LUT + flag live in exe .data -> compared automatically; the
// rebuilt side uses x87_fsin/x87_fcos (x87.h), same CPU -> bit-exact either way
// (flag initial .data value decides the branch on BOTH sides identically).
RE_SELFTEST(0x004d8570, "CWeatherParticleSystem_Ctor", 200)
{
    CWeatherParticleSystem *self = (CWeatherParticleSystem *)st.buf(0, 0x2c); // last write +0x28
    st.fill(self, 0x2c);
    int32_t a8 = (int32_t)st.rand(), aC = (int32_t)st.rand();
    // M145-27 (row t3_s0625): vary g_WeatherLutBuilt_005e0a48 so BOTH branches run.
    // 0 -> the 360-entry LUT loop 0x004d85a9-0x004d85d5 (1998 side FILD/FMUL qword
    // [0x0053d430]/FSIN/FCOS; rebuild side x87_fsin/x87_fcos, sky.cpp:1685-86 -
    // bit-exact on the same CPU + control word) plus the flag store 0x004d85d7;
    // nonzero -> the skip branch. The flag and the LUT (0x005e0a50..0x005e1594)
    // are exe .data globals -> compared by the harness automatically.
    *(volatile uint32_t *)(uintptr_t)0x005e0a48u = st.range(0, 1);
    st.ret(st.call<WptCtor_t>(self, a8, aC));
}

typedef int32_t (__attribute__((thiscall)) *InitPhys_t)(void *, float);
// 0x004d85f0 (asm this session): thiscall ECX=self, stack float fallSpeed ->
// MOV [ECX+0x68],EAX (0x004d85f4-0x004d85fb: arg stored RAW, no FPU). Immediate
// dword stores: +0x48=43c80000, +0x64=0, +0x90=0, +0x40=0, +0x3c=0, +0x4c=481c4000,
// +0x50=369d4952, +0x54=43960000, +0x58=42480000, +0x5c=437a0000, +0x60=427a0000,
// +0x6c=38378034, +0x44=42a00000 (0x004d85fe-0x004d8640); returns 1 (0x004d8647), RET 4.
// Highest write +0x90 -> buffer 0x94.
RE_SELFTEST(0x004d85f0, "CWeatherParticleSystem_InitDefaultPhysicsParams", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x94);
    st.fill(self, 0x94);
    st.ret(st.call<InitPhys_t>(self, rndFloat(st)));
}

typedef int32_t (__attribute__((thiscall)) *Ramp_t)(void *, int32_t, uint32_t, uint32_t, uint32_t *);
// 0x004d8770 (asm this session): thiscall; ECX (this) OVERWRITTEN @0x004d8777, never
// read. stack (count,colorA,colorB,out), RET 0x10. step = FDIVR dword [0x0053d42c]
// (=1.0f) after FILD (count-1) (0x004d877e-0x004d8792): count==1 -> +inf (masked).
// colorA halves /255f [0x0053d438]; a0,b0 stored as dwords, deltas * stepF dword
// (0x004d88af-0x004d88c7); loop while count>0 (CMP EDI,0 / JLE 0x004d88e1): 4x
// FMUL [0x0053d43c] (255.0f) + CALL __ftol 0x005283d0 per entry, first->bits 24-31
// (MOV BH,AL before SHL chain 0x004d8906-0x004d8953), & 0xff; out[] at ESI (0x004d8953);
// always returns 1 (0x004d8967). Self is a 4-byte dummy; mix small/negative with 0..20.
RE_SELFTEST(0x004d8770, "CWeatherParticleSystem_BuildPackedColorRamp", 400)
{
    uint32_t *out = (uint32_t *)st.buf(0, 64 * 4);
    st.fill(out, 64 * 4);
    void *self = st.buf(1, 4);              // ECX unused (0x004d8777)
    int32_t count = st.range(0, 1) ? (int32_t)st.range(0, 20)
                                   : (int32_t)st.range(0, 6) - 2;  // -2..4 incl. 1/0
    uint32_t cA = st.rand(), cB = st.rand();
    st.ret(st.call<Ramp_t>(self, count, cA, cB, out));
}

typedef int32_t (__attribute__((thiscall)) *SetDens_t)(void *, float);
// 0x004d8480 (asm this session): thiscall ECX=self, stack float density, RET 4.
// FLD d / FCOMP [0x0053d424] (=0.0f) / TEST AH,0x1 / JNZ fail (0x004d8480-0x004d848f):
// rejects d<0.0 and unordered (NaN). FLD d / FCOMP [0x0053d42c] (=1.0f) / TEST AH,0x41
// / JZ fail (0x004d8491-0x004d84a0): rejects d>1.0 (C3|C0 = equal-or-less must be set).
// Accept: MOV EAX,[ESP+4]; MOV [ECX+0x20],EAX (RAW bits, so -0.0f stored as such) +
// return 1 (0x004d84a2-0x004d84ae); fail returns 0 without storing (0x004d84b1).
// Both constants are exe .rdata -> same on both sides. Mix exact boundary values with
// raw random bit patterns (NaN/inf must take the fail path on both sides).
RE_SELFTEST(0x004d8480, "CWeatherParticleSystem_SetParticleDensity", 400)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x24);
    st.fill(self, 0x24);
    float d = st.range(0, 1) ? rndFloat(st)
                             : (float)((int32_t)st.range(0, 4) - 1) / 2.0f; // -0.5..1.5
    st.ret(st.call<SetDens_t>(self, d));
}

typedef uint8_t (__attribute__((fastcall)) *ClosestPal_t)(uint8_t, uint8_t, uint8_t);
// 0x004d67e0 (asm this session): fastcall CL=r (0x004d67e9), DL=g (0x004d6800),
// stack [E0+4]=b (0x004d67f3 MOV ESI,[ESP+0x28]), all AND 0xff; RET 4, result AL.
// best dist = (r-pal0.r)^2+(g-pal0.g)^2+(b-pal0.b)^2 from dword [0x005fcb80] +
// MOV BL,[0x005fcb82] (0x004d67e3-0x004d6853, best INDEX slot [ESP+0x10]=0); loop
// EDI=0x005fcb85 step 4 while EDI<0x005fcf81 (0x004d685d/0x004d68ca) -> entries
// 1..255, r at [EDI-1]; CMP dist,best / JGE (STRICT less replaces: earliest wins
// ties) 0x004d68b4-0x004d68be. Reads the system palette (.data at 0x005fcb80, reset
// per side): the body re-randomises it identically on both sides, low entropy (0..7
// per byte) forces duplicate entries to pin the tie rule. Function writes no memory.
RE_SELFTEST(0x004d67e0, "FindClosestPaletteIndexRGB", 300)
{
    uint8_t *pal = (uint8_t *)g_SystemPalette_5fcb80;
    for (int i = 0; i < 256 * 4; i++) pal[i] = (uint8_t)st.range(0, 7);
    uint8_t r = (uint8_t)st.range(0, 255);
    uint8_t g = (uint8_t)st.range(0, 255);
    uint8_t b = (uint8_t)st.range(0, 255);
    st.ret(st.call<ClosestPal_t>(r, g, b));
}

typedef int32_t (__attribute__((thiscall)) *Bucket_t)(void *, const float *, const float *);
// 0x004d6290 (asm this session): thiscall; stack (camPos, particlePos), RET 8.
// Same distSq as 0x004d6230 but against particlePos (FSUB [EAX]/[EAX+8] 0x004d629d/0x004d62a1),
// * [ECX+0x6c] (0x004d62b8), __ftol 0x005283d0, CMP 8 JL / clamp to 7 (0x004d62c0-0x004d62c7);
// the clamp result IS the return (negative buckets pass through, no memory read).
// The bucket is ONLY returned (no memory indexed by it here), so fully random float
// bit patterns are safe: overflow dist*|1e38|^2 -> __ftol INT64_MIN -> low EAX 0
// vs intermediate wraps (0xD4A51000-style negative returns) all compare. This pins
// the x87_ftol fix in the rebuilt body (float->int32 C casts saturate instead).
RE_SELFTEST(0x004d6290, "CRainWeatherSystem_GetDepthColorBucketIndex", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x70);
    st.fill(self, 0x70);
    if (st.range(0, 1))  // half bounded (normal game range), half wild
        *(float *)(self + 0x6c) = (float)((int32_t)st.range(0, 4) - 2);
    float *cam = (float *)st.buf(1, 12);
    float *par = (float *)st.buf(2, 12);
    for (int i = 0; i < 3; i++) {
        if (st.range(0, 1)) {
            cam[i] = (float)((int32_t)st.range(0, 6) - 3);
            par[i] = (float)((int32_t)st.range(0, 6) - 3);
        } else {
            cam[i] = rndFloat(st);
            par[i] = rndFloat(st);
        }
    }
    st.ret(st.call<Bucket_t>(self, cam, par));
}

typedef void (__attribute__((thiscall)) *AssignColor_t)(void *, const float *, WeatherVertex *);
// 0x004d6230 (asm this session): thiscall ECX=self; stack (camPos, vertex), RET 8.
// dx = camPos[0]-vertex[0] (0x004d623d FLD [EAX], FSUB [ESI] 0x004d623f),
// dz = camPos[2]-vertex[2] (0x004d623a/0x004d6243); FLD/FMUL/FADDP = dx*dx+dz*dz
// (0x004d624e-0x004d625a), FMUL [EDI+0x6c] depthBucketScale (0x004d625c), CALL
// __ftol 0x005283d0 (exe CRT, same on both sides), CMP EAX,8 / JL (SIGNED: negatives
// index [EAX+EDI+0x94] paletteRamp directly, 0x004d6272) else EAX=7. Zero-extended
// byte -> MOV [ESI+0x10] (vertex.color, 0x004d627a). Inputs: dist either game-small
// (bucket -72..72 inside the self buffer, positives hit the clamp) or overflow
// (__ftol INT64_MIN -> low dword 0 -> paletteRamp[0]).
RE_SELFTEST(0x004d6230, "CRainWeatherSystem_AssignSoftwarePaletteColorByDepth", 300)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0xa0);
    st.fill(self, 0xa0);                       // +0x94..+0x9b paletteRamp random bytes
    *(float *)(self + 0x6c) = (float)((int32_t)st.range(0, 2) - 1); // scale -1..1
    float *cam = (float *)st.buf(1, 12);
    for (int i = 0; i < 3; i++) cam[i] = (float)((int32_t)st.range(0, 6) - 3);
    WeatherVertex *v = (WeatherVertex *)st.buf(2, sizeof(WeatherVertex));
    st.fill(v, sizeof(WeatherVertex));         // +0x10 color written; other bytes kept
    // x/z: either game-small (-3..3, dist <= 72) or +-1e20 (dist >= 1e40 -> __ftol
    // INT64_MIN -> low EAX 0). Never the intermediate band, whose mod-2^32 bucket
    // would wild-index [EAX+EDI+0x94] on BOTH sides (both crash identically, but
    // the test stays cleaner without it; 0x004d6290's return-only path covers it).
    for (int i = 0; i < 2; i++)
        *(float *)((char *)v + i * 8) = st.range(0, 1)
            ? (st.range(0, 1) ? 1e20f : -1e20f)
            : (float)((int32_t)st.range(0, 6) - 3);
    st.call<AssignColor_t>(self, cam, v);
}

typedef void (__attribute__((thiscall)) *WindVel_t)(void *, const float *, float *, float *);
// 0x004d61a0 (asm this session): thiscall ECX=self; stack (pos, outVx, outVz), RET 0xc.
// PUSHes pos[2] (0x004d61aa MOV EDX,[EAX+8]) and pos[0] (0x004d61ad), CALL 0x0045cc30
// with ECX = local float[2] (0x004d61b0 LEA ECX,[ESP+0x8]). 0x0045cc30 (fn.py this
// session): both args __ftol-ed, clamped 0..0x7f, entry index z*0x80+x into the wind
// table at 0x0058c038 (exe .data - reset before each side, no pointer chase).
// After the CALL (RET 8): FLD [ESP+4]/[ESP+8] * FMUL [ESI+0x44] windScale ->
// FSTP [outVx] (0x004d61d7), FSTP [outVz] (0x004d61dd). No normalisation, no write to self.
RE_SELFTEST(0x004d61a0, "CRainWeatherSystem_ComputeWindVelocityVector", 300)
{
    void *self = st.buf(0, 0x48);            // only +0x44 (windScale) is read
    st.fill(self, 0x48);
    float *pos = (float *)st.buf(1, 12);     // +0 x, +8 z read; NaN/inf fine: both sides
    st.fill(pos, 12);                       // run the same exe __ftol, clamped 0..0x7f
    float *outVx = (float *)st.buf(2, 4);
    float *outVz = (float *)st.buf(3, 4);
    st.call<WindVel_t>(self, pos, outVx, outVz);
}

// ============================================================================
// M136y chunk 1 (session 563): fog execute-buffer cluster + rain lifecycle.
// Mock-vtable pattern from st_vfs.cpp:375 (object + vtable are st.bufs whose
// entries hold file-scope mock functions - identical addresses on both sides,
// selftest installs no hooks). Recorder: the body points s_sky_rec at an
// st.buf; every mock appends its arguments there, so the buffer compare sees
// all calls the two sides made.
// ============================================================================

static uint32_t *s_sky_rec;
static uint32_t s_sky_recn;
static void st_sky_put(uint32_t v) { s_sky_rec[s_sky_recn++] = v; }

// D3DRelease-style stdcall stub: 1 stack arg, callee pops (RET 4) - matches the
// PUSH obj / CALL [vtbl+0x8] sites with no ADD ESP (0x004d56ad, 0x004d8243).
static uint32_t __attribute__((stdcall)) st_sky_cb_release(void *self)
{
    st_sky_put(0x4C52454Cu);                        // marker: Release(+0x08) called
    st_sky_put((uint32_t)(uintptr_t)self);          // the st.buf address (same both sides)
    return 0;                                       // EAX unused at both sites
}

// --- 0x004d56a0 CFogAndSkyRenderer_ReleaseSoftwareFogBuffers ---
// ASM (pack): PUSH ESI; MOV ESI,ECX; EAX=[ESI+0x34]; TEST; JZ +0x38 check;
// ECX=[EAX]; PUSH EAX; CALL [ECX+0x8]; MOV [ESI+0x34],0 (0x004d56b0); same for
// +0x38 (null store 0x004d56c4); POP ESI; RET. Both null arms skip the call.
typedef void (__attribute__((thiscall)) *RelFog_t)(CFogTableManager *);
RE_SELFTEST(0x004d56a0, "CFogAndSkyRenderer_ReleaseSoftwareFogBuffers", 32)
{
    CFogTableManager *fog = (CFogTableManager *)st.buf(0, 0x40);  // last write +0x38
    st.fill(fog, 0x40);
    fog->execBufEnable = 0;
    fog->execBufDisable = 0;
    s_sky_rec = (uint32_t *)st.buf(3, 0x20);
    s_sky_recn = 0;
    uint32_t *vt = (uint32_t *)st.buf(4, 0x20);
    st.fill(vt, 0x20);
    vt[2] = (uint32_t)(uintptr_t)&st_sky_cb_release;       // vtable slot +0x08
    for (int i = 0; i < 2; i++) {
        if (st.range(0, 1)) {
            uint32_t *eb = (uint32_t *)st.buf(1 + i, 8);
            st.fill(eb, 8);
            eb[0] = (uint32_t)(uintptr_t)vt;               // object +0x00 = vtable
            if (i == 0) fog->execBufEnable = eb;
            else        fog->execBufDisable = eb;
        }
    }
    st.call<RelFog_t>(fog);
    // the null stores at 0x004d56b0/0x004d56c4 (the buffer compare covers them;
    // these rets make the intent explicit and catch a side that skipped both)
    st.ret(fog->execBufEnable == 0);
    st.ret(fog->execBufDisable == 0);
    st.ret(s_sky_recn);
}

// --- 0x004d5b00 CRainWeatherSystem_ScalarDeletingDtor ---
// ASM (pack): PUSH ESI; MOV ESI,ECX; MOV [ESI],0x53d380 (0x004d5b03);
// CALL 0x004d8230 (CWeatherParticleSystem_Dtor - 1998 code on BOTH sides:
// MOV [ESI],0x53d440 @0x004d8236 OVERWRITES the rain vtable; material +0x24
// non-NULL -> ECX=[mat], PUSH mat, CALL [ECX+0x8] (stdcall RET 4), then MOV
// [ESI+0x24],0 @0x004d8246; MOV [ESI+0x28],0 @0x004d824d; RET);
// TEST byte [ESP+0x8],1 -> flags&1: PUSH ESI; CALL 0x00523220 (Mem_Free);
// MOV EAX,ESI; POP ESI; RET 4.
// Heap recipe (st_vfs.cpp:1200, chunk-2): heap self allows the flags&1 arm
// (Mem_Free of an st.buf address would fault the harness pool); the heap block
// is read back ONLY in the no-free arms. crt_malloc thunk 0x005230f0 is not a
// hook, so both sides run identical 1998 code; rebuilt Mem_Free reaches the same
// SmartHeap engine through crt_compat (live); st.ignore covers its control
// block (Q52 recipe).
#define ST_SKY_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0)
typedef CRainWeatherSystem *(__attribute__((thiscall)) *RainDtor_t)(CRainWeatherSystem *, uint32_t);
RE_SELFTEST(0x004d5b00, "CRainWeatherSystem_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 3) == 0);
    CRainWeatherSystem *self;
    if (heapSelf) {
        self = (CRainWeatherSystem *)ST_SKY_MALLOC(0xc0ac);
        st.ret(self != 0);
    } else {
        self = (CRainWeatherSystem *)st.buf(0, 0xc0ac);
        st.fill(self, 0xc0ac);
    }
    self->vtable = (void *)0xA5A5A5A5u;             // overwritten twice (0x53d380 -> 0x53d440)
    s_sky_rec = (uint32_t *)st.buf(2, 0x20);
    s_sky_recn = 0;
    if (st.range(0, 1)) {
        uint32_t *mat = (uint32_t *)st.buf(1, 8);
        st.fill(mat, 8);
        uint32_t *vt = (uint32_t *)st.buf(3, 0x20);
        st.fill(vt, 0x20);
        vt[2] = (uint32_t)(uintptr_t)&st_sky_cb_release;
        mat[0] = (uint32_t)(uintptr_t)vt;
        self->material = mat;
    } else {
        self->material = 0;
    }
    self->materialHandle = (int32_t)st.rand();      // forced 0 store @0x004d824d
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CRainWeatherSystem *r = st.call<RainDtor_t>(self, flags);
    st.ret(r == self);                              // MOV EAX,ESI @0x004d5b1e
    if (!heapSelf) {                                // freed block never read back
        st.ret(self->vtable == (void *)0x0053d440u); // base dtor store wins (0x004d8236)
        st.ret(self->material == 0);
        st.ret(self->materialHandle == 0);
    }
    st.ret(s_sky_recn);
}

// --- 0x004d62d0 CRainWeatherSystem_DrawSoftwareRainStreak ---
// ASM (pack): ECX=self unused (0x004d62d7 overwrites it); two fastcall CALLs of
// the ORIGINAL CMatrix4x4_ProjectPointToScreen 0x004a6cd0 (selftest runs it as
// 1998 code on both sides; st_explore.cpp:479-510 proves it testable):
// ECX=0x005b7598 g_ViewProjMatrix, EDX=&streak->v0 (0x004d62e9) / &v1
// (0x004d62f8 LEA EDX,[ESI+0x20]), stack out + 0x005b71a8 g_ViewportParams,
// RET 8. Gate (0x004d6305-13): BOTH ScreenPoint3i.z > 0 signed, else no draw.
// Draw: DL = [ESI+0x10] byte (v0.color, zero-extended), then CALL [0x005b3eb8]
// (sky.h: the slot holds the function ADDRESS): fastcall ECX/EDX = pt1.x/pt1.y
// + 6 stack pushes (z1, x2, y2, z2, color, ctx=0x005b3a80 @0x004d6318), no ADD
// ESP -> RET 0x18. The body stores our stub address into that exe .data slot
// (compared, reset per side) with a raw dword store.
static void __attribute__((fastcall)) st_sky_line_fn(int32_t x1, int32_t y1, int32_t z1,
                                                     int32_t x2, int32_t y2, int32_t z2,
                                                     uint32_t color, void *ctx)
{
    st_sky_put(0x4E494C46u);                        // "DrawLine" marker
    st_sky_put((uint32_t)x1); st_sky_put((uint32_t)y1); st_sky_put((uint32_t)z1);
    st_sky_put((uint32_t)x2); st_sky_put((uint32_t)y2); st_sky_put((uint32_t)z2);
    st_sky_put(color); st_sky_put((uint32_t)(uintptr_t)ctx); // ctx = 0x005b3a80 both sides
}

typedef void (__attribute__((thiscall)) *DrawStreak_t)(CRainWeatherSystem *, const RainStreak *);
RE_SELFTEST(0x004d62d0, "CRainWeatherSystem_DrawSoftwareRainStreak", 120)
{
    s_sky_rec = (uint32_t *)st.buf(3, 0x40);
    s_sky_recn = 0;
    RainStreak *s = (RainStreak *)st.buf(0, 0x40);
    st.fill(s, 0x40);                               // v0.color byte (+0x10) random
    float *p0 = &s->v0.x, *p1 = &s->v1.x;           // only x/y/z of the two vertices read
    for (int i = 0; i < 3; i++) {
        p0[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;
        p1[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;
    }
    float *m = (float *)(uintptr_t)g_ViewProjMatrix;
    int32_t *vw = (int32_t *)(uintptr_t)g_ViewportParams;
    if (st.range(0, 1)) {
        // moderate random matrix (st_world_editor.cpp:771 pattern): the gate
        // outcome comes out of the 1998 projection identically on both sides
        for (int i = 0; i < 16; i++)
            m[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.01f;
    } else {
        // draw-guaranteed arm: only m[15]=10 set -> cw = 10*z_pt (>=1 with
        // z_pt >= 0.1, so no clip-fail) and z = ftol(cz/cw*65536) = 65536 > 0
        // for BOTH vertices -> the line fn runs with the recorded args.
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[15] = 10.0f;
        p0[2] = (float)((int32_t)st.range(1, 100)) * 0.1f;
        p1[2] = (float)((int32_t)st.range(1, 100)) * 0.1f;
    }
    vw[0] = 0;
    vw[1] = ((int32_t)st.range(0, 40) - 20);             // x
    vw[2] = ((int32_t)st.range(0, 40) - 20);             // y
    vw[3] = (int32_t)st.range(1, 64);               // width (halfW <= 32)
    vw[4] = (int32_t)st.range(1, 48);               // height
    *(volatile uint32_t *)(uintptr_t)0x005b3eb8u =
        (uint32_t)(uintptr_t)&st_sky_line_fn;
    st.call<DrawStreak_t>((CRainWeatherSystem *)0, s); // ECX never read (0x004d62d7)
    st.ret(s_sky_recn);                             // 0 or 9 dwords: gate + args
}

// --- 0x004d6340 CRainWeatherSystem_InitializeParticles ---
// ASM (pack): thiscall, RET 8; memset 0x3000 dwords at self+0x9c
// (0x004d6349-56); loop 0x300 (counter E-0x8, ESI = +0xa0 stride 0x40):
// 3x CALL 0x005283a0 (CRT rand - its .bss state is reset before EACH side, so
// both sides draw the identical sequence; the rebuilt body's Crt_Rand bridge
// forwards to that same 1998 rand when live, crt_compat.cpp). angle = rand%360
// (IDIV 0x168 @0x004d6375) indexes g_SinCosLUT_5e0a50 (.data, startup zeroes
// unless a ctor built it - identical both sides), rRand & 0x7ff FILD *
// g_Float_00567b1c * self+0x48 (0x004d6392-9c); the FSTP dword @0x004d639f +
// the two later RELOADS of the same slot are why the body keeps `radius`
// volatile (F5/A969a). v0 xyz at ESI-4/ESI/ESI+4; v1.xyz = RELOADed v0 +
// streakOffset +0xc0a0/a4/a8; bucket = __ftol(0x005283d0) of (dz*dz80 +
// dx*round32(dx)) * [EBX+0x6c] (0x004d6420-35), CMP 8 JL / 7 (0x004d643a-41);
// [EBX+8] nonzero -> color = colorRampARGB[bucket] dword (0x004d6446), else
// paletteRamp BYTE zero-extended (0x004d6477); copied to v1.color (0x004d6481-
// 88). Returns 1 (0x004d649c).
// dist = dz^2+dx^2 >= 0 always (dxs is dx's same-sign rounded copy), so ONLY a
// negative depthBucketScale can produce a negative bucket -> [EBX+EAX*4+0x70]
// below the ramp but still inside self (moderate arms), while the big-wild arm
// faults identically through the guard page (paired).
typedef int32_t (__attribute__((thiscall)) *InitPart_t)(CRainWeatherSystem *, void *, const float *);
RE_SELFTEST(0x004d6340, "CRainWeatherSystem_InitializeParticles", 48)
{
    CRainWeatherSystem *self = (CRainWeatherSystem *)st.buf(0, sizeof(CRainWeatherSystem));
    st.fill(self, sizeof(CRainWeatherSystem));
    float *cam = (float *)st.buf(1, 12);
    if (st.range(0, 5) == 0) {
        // wild arm: inf/NaN/overflow -> __ftol INT64_MIN low dword 0, or a
        // huge negative bucket faulting through st.buf(0) guard page PAIRED on
        // both sides (same 1998 __ftol, same x87); minority of cases.
        for (int i = 0; i < 3; i++) cam[i] = rndFloat(st);
        self->spawnRadius = rndFloat(st);
        self->ceilingHeight = rndFloat(st);
        self->floorY = rndFloat(st);
        self->depthBucketScale = rndFloat(st);
        self->streakOffsetX = rndFloat(st);
        self->streakOffsetY = rndFloat(st);
        self->streakOffsetZ = rndFloat(st);
    } else {
        for (int i = 0; i < 3; i++) cam[i] = (float)((int32_t)st.range(0, 20) - 10);
        self->spawnRadius = (float)st.range(0, 20);
        self->ceilingHeight = (float)st.range(0, 20);
        self->floorY = (float)st.range(0, 20);
        // dist <= ~1800: small positive scale -> buckets 0..7 AND the >=8 clamp;
        // -0.004..0 -> buckets -7..0 (colorRamp/palette index BELOW 0x70/0x94,
        // still inside the self buffer: pins the signed JL 8 rule); rare big
        // negative -> paired guard-page fault.
        int32_t sc = (int32_t)st.range(0, 3);
        self->depthBucketScale = sc == 3 ? -(float)st.range(0, 4000) * 0.001f
                                         : (float)st.range(0, 30) * 0.001f;
        self->streakOffsetX = (float)((int32_t)st.range(0, 20) - 10);
        self->streakOffsetY = (float)((int32_t)st.range(0, 20) - 10);
        self->streakOffsetZ = (float)((int32_t)st.range(0, 20) - 10);
    }
    self->isHardwareD3D = (int32_t)st.range(0, 1);   // +0x08: ramp dword vs palette byte
    st.ret(st.call<InitPart_t>(self, (void *)0, cam)); // always 1 (0x004d649c)
}

// ============================================================================
// M136y c2 (session 563): the two fog execute-buffer builders and the terrain
// vertex walker. Mock device + mock execute buffer as STATIC objects in this
// TU (st.buf slots are too few for object + vtable + three locked-data buffers
// + record buffers); their addresses are link-time constants, identical on both
// sides. The D3DExecuteBufferDescRaw layout is confirmed by the pack asm:
// 0x004d52d0 reads desc.lpData as [ESP+0x3c] at the post-call depth E-0x70,
// i.e. E-0x34 = desc base E-0x44 + 0x10 - Lock hands out the data pointer at
// desc+0x10 (shared_structs.h:617: dwSize 0x14, dwFlags +4, dwBufferSize +0xc,
// lpData +0x10; buffer vtable slot +0x10 = Lock, scenevis.h:360/375).
// ============================================================================

static uint32_t s_fogLog[96];
static uint32_t s_fogLogN;
static uint32_t s_fogLockI;                       // which locked-data slot next
static uint32_t *s_fogLp[3];                      // st.bufs the Lock stub hands out
static uint32_t s_fogEd[16];                      // SetExecuteData: copy of the 0x30 struct
static uint32_t s_fogDesc[5];                     // CreateExecuteBuffer: copy of the 0x14 desc
static uint32_t s_cebFail;                        // nonzero: CreateExecuteBuffer fails
static uint32_t s_ebLockFail;                     // nonzero: Lock fails (0x004d52ba/0x004d54f6)
static uint32_t s_beginFail;                      // nonzero: +0x4c nonzero -> no Execute
static void s_fog_put(uint32_t v) { if (s_fogLogN < 96) s_fogLog[s_fogLogN++] = v; }

// Mock execute-buffer vtable (slots per scenevis.h:369-385: +0x08 Release,
// +0x10 Lock, +0x14 Unlock, +0x18 SetExecuteData). All stdcall, this pushed.
static uint32_t __attribute__((stdcall)) s_fog_eb_release(void *self)
{
    s_fog_put(0x4C52454Cu);                       // "LERL" into the fog log (NOT
    s_fog_put((uint32_t)(uintptr_t)self);         // st_sky_put: s_sky_rec belongs
    return 0;                                     // to the other tests and is stale here)
}
static int32_t __attribute__((stdcall)) s_fog_eb_lock(void *self, D3DExecuteBufferDescRaw *d)
{
    s_fog_put(0x4B4F4C46u);                       // "FLOK": Lock(+0x10)
    s_fog_put((uint32_t)(uintptr_t)self);
    s_fog_put(d->dwSize); s_fog_put(d->dwFlags); s_fog_put(d->dwBufferSize);
    if (s_ebLockFail) return (int32_t)s_ebLockFail;          // no lpData write
    uint32_t *lp = s_fogLp[s_fogLockI < 3 ? s_fogLockI++ : 2];
    *(uint32_t *)((char *)d + 0x10) = (uint32_t)(uintptr_t)lp; // desc.lpData @+0x10
    return 0;
}
static int32_t __attribute__((stdcall)) s_fog_eb_unlock(void *self)
{
    s_fog_put(0x554E4C46u);                       // "FNLU": Unlock(+0x14)
    s_fog_put((uint32_t)(uintptr_t)self);
    return 0;
}
static int32_t __attribute__((stdcall)) s_fog_eb_setdata(void *self, void *pData)
{
    s_fog_put(0x53455446u);                       // "FTES": SetExecuteData(+0x18)
    s_fog_put((uint32_t)(uintptr_t)self);
    s_fog_put(((uint32_t *)pData)[0]);            // dwSize (0x30 @0x004d53ee)
    s_fog_put(((uint32_t *)pData)[3]);            // +0x0c instructionOffset (0)
    s_fog_put(((uint32_t *)pData)[4]);            // +0x10 instructionLength
    memcpy(s_fogEd, pData, 0x30);
    return 0;
}
static uint32_t s_ebVt[8] = {
    0, 0, (uint32_t)(uintptr_t)&s_fog_eb_release, 0,
    (uint32_t)(uintptr_t)&s_fog_eb_lock, (uint32_t)(uintptr_t)&s_fog_eb_unlock,
    (uint32_t)(uintptr_t)&s_fog_eb_setdata, 0,
};
static uint32_t s_ebObj[1] = { (uint32_t)(uintptr_t)&s_ebVt[0] };

// Mock device vtable (slots per scenevis.h:393-403: +0x18 CreateExecuteBuffer,
// +0x20 Execute; +0x4c/+0x50 = the unnamed Begin/End-scene-ish pair bracketing
// Execute in 0x004d5200 - names unverified, the fixtures only pin the call
// order and the EAX==0 gate at 0x004d5413).
static int32_t __attribute__((stdcall)) s_fog_ceb(void *self, D3DExecuteBufferDescRaw *d,
                                                  void **ppOut, void *pUnk)
{
    s_fog_put(0x42454346u);                       // "FCEB": CreateExecuteBuffer(+0x18)
    s_fog_put((uint32_t)(uintptr_t)self);
    memcpy(s_fogDesc, d, 0x14);                   // st.buf(6) shows the desc on both sides
    s_fog_put((uint32_t)(uintptr_t)pUnk);
    *ppOut = s_ebObj;                             // ppOut is written on success AND on
                                                  // failure (standard D3D behaviour)
    return (int32_t)s_cebFail;
}
static int32_t __attribute__((stdcall)) s_fog_execute(void *self, void *buf, void *vp, uint32_t flags)
{
    s_fog_put(0x58454346u);                       // "FCEX"
    s_fog_put((uint32_t)(uintptr_t)self); s_fog_put((uint32_t)(uintptr_t)buf);
    s_fog_put((uint32_t)(uintptr_t)vp); s_fog_put(flags);   // flags = 2 (RUNONCE)
    return 0;
}
static int32_t __attribute__((stdcall)) s_fog_sc4c(void *self)
{
    s_fog_put(0x34433046u);                       // "F0C4" (unverified BeginScene-ish)
    s_fog_put((uint32_t)(uintptr_t)self);
    return (int32_t)s_beginFail;
}
static int32_t __attribute__((stdcall)) s_fog_sc50(void *self)
{
    s_fog_put(0x35433046u);                       // "F0C5" (unverified EndScene-ish)
    s_fog_put((uint32_t)(uintptr_t)self);
    return 0;
}
static uint32_t s_devVt[21] = {
    0, 0, 0, 0, 0, 0,
    (uint32_t)(uintptr_t)&s_fog_ceb,              // +0x18 CreateExecuteBuffer
    0,
    (uint32_t)(uintptr_t)&s_fog_execute,          // +0x20 Execute
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                 // indices 9..18 (0x24..0x48)
    (uint32_t)(uintptr_t)&s_fog_sc4c,             // index 19 = +0x4c (0x004d5410)
    (uint32_t)(uintptr_t)&s_fog_sc50,             // +0x50 (0x004d5428)
};
static uint32_t s_devObj[1] = { (uint32_t)(uintptr_t)&s_devVt[0] };

// shared per-case setup: reset the recorders/failure gates and hand out the
// three locked-data st.buf slots (content compared; addresses slot-constant).
static void st_sky_fog_begin(re_st_ctx &st)
{
    s_fogLogN = 0;
    s_fogLockI = 0;
    s_cebFail = 0;
    s_ebLockFail = 0;
    s_beginFail = 0;
    s_fogEd[0] = 0;
    for (int i = 0; i < 3; i++)
        s_fogLp[i] = (uint32_t *)st.buf(2 + i, 0x40);     // locked data (compared)
}

// copy the recorder + the two captured structs into the record st.buf slots
static void st_sky_fog_end(re_st_ctx &st)
{
    uint32_t *log = (uint32_t *)st.buf(1, 96 * 4);
    for (uint32_t i = 0; i < s_fogLogN; i++) log[i] = s_fogLog[i];
    uint32_t *ed = (uint32_t *)st.buf(5, 0x30);
    for (int i = 0; i < 12; i++) ed[i] = s_fogEd[i];
    uint32_t *de = (uint32_t *)st.buf(6, 0x14);
    for (int i = 0; i < 5; i++) de[i] = s_fogDesc[i];
    st.ret(s_fogLogN);
}

// --- 0x004d5200 CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer ---
// ASM (pack): fogEnable = (mode==1 || mode==2) (0x004d5211-0x004d5226);
// EBX (fogTableMode) = fogEnable ? 3 : 0 (NEG/SBB/AND 3); fogColor: mode==2 ->
// isHardwareFog ? 0xffc0c0c1-0xff000000 ... (0x004d5247 AND 0xffc0c0c1 / ADD
// 0xffffff: hw -> 0x00c0c0c0, sw -> 0x00ffffff), else 0. bufSize =
// (isHardwareFog ? 0x28 : 0) + 0x10 (0x004d5271 AND ESI,0x28 / ADD 0x10).
// CreateExecuteBuffer fail -> RET (0x004d52a3); Lock fail -> Release + RET
// (0x004d52ba); buffer memset(bufSize) + REP STOSD from desc.lpData = desc+0x10
// (0x004d52d0, see block comment); hw: 6 state pairs (0x1c fogEnable, 0x23
// tableMode, 0x26 density 1.0f bits, 0x24 start = FSTP of fogEnd *
// double[0x0053d350] (0x004d52f9-0x004d5314), 0x25 end, 0x22 color) then
// execute=1; sw: header 8,8,word 1 + pair 0x22 only, execute = (mode==2)
// (SETZ BL 0x004d53af). STOP op 0x0b (0x004d53b5). Unlock(+0x14); execData
// (dwSize 0x30, instrLen = (end-start)+4, 0x004d53dd-ef); SetExecuteData(+0x18).
// If execute: CALL [dev+0x4c] -> TEST EAX / JNZ skip -> Execute(+0x20, flags 2)
// -> CALL [dev+0x50]. Release. isHardwareFog==0 -> tail CALL 0x004d5460 with
// the SAME args (0x004d5435-45). RET 0xc.
typedef void (__attribute__((thiscall)) *BuildFog_t)(CFogTableManager *, void *, void *, void *);
RE_SELFTEST(0x004d5200, "CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer", 48)
{
    st_sky_fog_begin(st);
    CFogTableManager *fog = (CFogTableManager *)st.buf(0, 0x40);
    st.fill(fog, 0x40);
    fog->fogMode = (int32_t)st.range(0, 3);       // 0..3: fogEnable 1/2, fogColor 2
    fog->isHardwareFog = (int32_t)st.range(0, 1) ? 0x33 : 0;   // +0x14
    fog->fogEnd = st.range(0, 5) ? (float)((int32_t)st.range(0, 20) - 10)
                                 : (float)((int32_t)st.rand()) * 1e-6f; // large; x87
    // fogEnd * double[0x0053d350] -> FSTP dword (inf/NaN fine: pure x87, no ftol)
    fog->execBufEnable = st.range(0, 1) ? (void *)&s_ebObj[0] : 0;   // tail Release arms
    fog->execBufDisable = st.range(0, 1) ? (void *)&s_ebObj[0] : 0;
    if (st.range(0, 5) == 0) s_cebFail = 0x8876u;         // return @0x004d52a3
    else if (st.range(0, 4) == 0) s_ebLockFail = 0x8877u; // Release + return @0x004d52ba
    if (st.range(0, 2) == 0) s_beginFail = 1u;    // +0x4c nonzero -> skip Execute
    st.call<BuildFog_t>(fog, (void *)0, (void *)&s_devObj[0], (void *)0x005b71a8u);
    // fog->+0x34/+0x38 stores (tail: zeroed after Release, or s_ebObj after the
    // mode==2 rebuild CEB write) live in the compared self buffer
    st_sky_fog_end(st);
}

// --- 0x004d5460 CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers ---
// ASM (pack): Release + NULL self+0x34 (0x004d5473-79) and self+0x38
// (0x004d5489-8f) when set; CMP [EDI],2 JNZ 0x004d568a (0x004d5496) -> fogMode
// != 2 stops after the Releases. desc {0x14, 1, -, 0x10, -} (0x004d54a3-d4);
// CEB #1 (out = self+0x34 via LEA EBX): fail -> RET, NO cleanup (0x004d54e1) -
// note ppOut already holds s_ebObj (stub store). Lock fail -> Release #1 +
// [EBX]=0 + RET (0x004d54f6-0x004d5506). Buffer: 4 dword zero stores
// (0x004d5510-1e: lpData[0..3]), header 8/8/word 1 at +0, pair 0x1c +
// enableVal at +4 (enableVal = (fogMode==1 || ==2) ? 1 : 0 @0x004d5521-3e -
// fogMode==2 here, so always 1: the C++ writes the same), STOP at +0xc;
// Unlock; execData {0x30, 0, 0, 0, len} (0x004d557c-99) SetExecuteData. CEB #2
// (out = self+0x38): fail -> RET with NO Release/NULL arm (0x004d55e5 JNZ -
// matches sky.cpp's plain return); Lock fail #2 -> Release + [EBP]=0 + RET
// (0x004d55fb-0x004d5606). Second buffer pair value = 0 (0x004d5640 MOV
// [ESI+4],EDI, EDI=0). RET 0xc.
typedef void (__attribute__((thiscall)) *CswFog_t)(CFogTableManager *, void *, void *, void *);
RE_SELFTEST(0x004d5460, "CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers", 48)
{
    st_sky_fog_begin(st);
    CFogTableManager *fog = (CFogTableManager *)st.buf(0, 0x40);
    st.fill(fog, 0x40);
    fog->fogMode = (int32_t)st.range(0, 3);       // only ==2 builds the pair
    fog->execBufEnable = st.range(0, 1) ? (void *)&s_ebObj[0] : 0;
    fog->execBufDisable = st.range(0, 1) ? (void *)&s_ebObj[0] : 0;
    if (st.range(0, 5) == 0) s_cebFail = 0x8876u;         // first (or only) CEB fails
    else if (st.range(0, 3) == 0) s_ebLockFail = 0x8877u; // Lock fails (first buffer)
    st.call<CswFog_t>(fog, (void *)0, (void *)&s_devObj[0], (void *)0x005b71a8u);
    // self+0x34/+0x38 end 0 or s_ebObj (constant TU address): compared in the
    // self buffer; lp buffers 1/2 hold the enable/disable state machine bytes
    st_sky_fog_end(st);
    st.ret(fog->execBufEnable == (void *)&s_ebObj[0]);
    st.ret(fog->execBufDisable == (void *)&s_ebObj[0]);
}

// --- 0x004d56d0 CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices ---
// ASM (pack): __stdcall(terrain), RET 4; grid = [terrain+0x90] (0x004d56d8),
// NULL -> return 1; tiles = MOVSX(grid+6) * MOVSX(grid+8), JLE -> 1; tile loop
// (ESI = tile*4, count array [EBP+0x4e], JLE skip @0x004d5712; sub array ptrs
// [EBP+0x52], 0x004d571f): per sub (EBX stride 0x20): magic [sub+4] ==
// 0x12345678 -> execBuf = [sub+0] (0x004d5730); else [sub+0] NULL -> skip
// (0x004d5734-46); else PUSH 0x005588bc / CALL 0x00425cb0
// Stratosphere_FatalErrorBox - a MODAL MessageBox that would kill the selftest
// process, so this arm is deliberately never entered (magic-bad always has
// execBuf = 0 here). execBuf NULL -> no Lock (0x004d5748 JZ). Lock(+0x10,
// PUSH desc; PUSH buf RET 8): desc only +0x00 = 0x14, +0x04 = 0 are written
// (0x004d5751-59), Lock hands out lpData @desc+0x10 (0x004d578f reads
// [ESP+0x30] at depth E-0x34 = desc+0x10 - same shape as 0x004d52d0,
// scenevis.h:360). resetDiffuse = (sub[0x1c] == 0) SETZ (0x004d576e-79);
// vtxCount = sub[0x14] (JLE skip @0x004d578d); base = lpData + sub[0x18] +
// 0x10 (0x004d5793); loop: [+4] = 0 always, [+0] = 0xffffffff only when
// resetDiffuse != 0 (0x004d5797-a2), stride 0x20. Lock nonzero -> loop AND
// Unlock both skipped (JNZ 0x004d57b4). Always returns 1 (0x004d57ff).
static uint32_t *s_termVbuf;                       // st.buf(5): the terrain vertex data
static int32_t __attribute__((stdcall)) s_term_lock(void *self, D3DExecuteBufferDescRaw *d)
{
    st_sky_put(0x544C4B46u);                       // "FKLT": Lock(+0x10)
    st_sky_put((uint32_t)(uintptr_t)self);
    st_sky_put(d->dwSize); st_sky_put(d->dwFlags);
    if (s_ebLockFail) return (int32_t)s_ebLockFail;
    *(uint32_t *)((char *)d + 0x10) = (uint32_t)(uintptr_t)s_termVbuf; // lpData @+0x10
    return 0;
}
static int32_t __attribute__((stdcall)) s_term_unlock(void *self)
{
    st_sky_put(0x4E554C46u);                       // "FLUN": Unlock(+0x14)
    st_sky_put((uint32_t)(uintptr_t)self);
    return 0;
}
static uint32_t s_termVt[8] = {
    0, 0, (uint32_t)(uintptr_t)&st_sky_cb_release, 0,
    (uint32_t)(uintptr_t)&s_term_lock, (uint32_t)(uintptr_t)&s_term_unlock, 0, 0,
};
static uint32_t s_termObj[1] = { (uint32_t)(uintptr_t)&s_termVt[0] };

typedef int32_t (__stdcall *TermUpd_t)(TerrainContainer *);
RE_SELFTEST(0x004d56d0, "CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices", 64)
{
    s_ebLockFail = (st.range(0, 6) == 0) ? 0x8877u : 0;
    s_sky_rec = (uint32_t *)st.buf(7, 0x400);      // Lock/Unlock call log
    s_sky_recn = 0;
    TerrainContainer *tc = (TerrainContainer *)st.buf(0, 0x94);
    st.fill(tc, 0x94);
    if (st.range(0, 5) == 0) {
        tc->grid = 0;                              // skip-everything arm
    } else {
        TerrainGrid *g = (TerrainGrid *)st.buf(1, 0x58);
        st.fill(g, 0x58);
        tc->grid = g;
        g->width = (st.range(0, 7) == 0) ? (int16_t)(-(int32_t)st.range(1, 4))
                                         : (int16_t)st.range(0, 2);
        g->height = (st.range(0, 7) == 0) ? (int16_t)(-(int32_t)st.range(1, 4))
                                          : (int16_t)1;
        // counts / mesh-ptr / sub arrays sized for the max |w*h| = 16 tiles and
        // FILLED unconditionally, so every walked pointer is a real st.buf even
        // in the tiles <= 0 arms (their writes are simply never read)
        int32_t *counts = (int32_t *)st.buf(2, 0x40);
        TerrainTileSubMesh **mptr = (TerrainTileSubMesh **)st.buf(3, 0x40);
        TerrainTileSubMesh *subs = (TerrainTileSubMesh *)st.buf(4, 4 * sizeof(TerrainTileSubMesh));
        st.fill(subs, 4 * sizeof(TerrainTileSubMesh));
        g->tileSubCounts = counts;                          // grid +0x4e (0x004d5706)
        g->tileSubMeshes = mptr;                            // grid +0x52 (0x004d571c)
        for (int t = 0; t < 16; t++) {
            counts[t] = (int32_t)st.range(0, 4) - 1;          // -1..3
            mptr[t] = subs;                                   // all tiles share one array
        }
        for (int j = 0; j < 4; j++) {
            bool okMagic = (j & 1) != 0;
            subs[j].magic = okMagic ? 0x12345678u : 0x99999999u;
            // magic-bad always has execBuf = 0 (the FatalErrorBox arm cannot
            // be entered in the harness, see the comment above)
            subs[j].execBuf = okMagic ? (void *)&s_termObj[0] : 0;
            int32_t k = (int32_t)st.range(0, 6);
            subs[j].vertexCount = k == 0 ? -3 : k == 1 ? 0 : (int32_t)k;  // 0..5
            subs[j].vertexByteOffset = (st.range(0, 1)) ? 0x20 : 0;
            subs[j].isLit = (int32_t)st.range(0, 1);
        }
    }
    s_termVbuf = (uint32_t *)st.buf(5, 0x120);     // lpData: 4 + 4 dwords per vertex
    st.ret(st.call<TermUpd_t>(tc));                // always 1 (0x004d57ff)
    st.ret(s_sky_recn);                            // Lock/Unlock call sequence
}

// --- 0x004d59f0 CRainWeatherSystem_Ctor (the 8th and last function of the c1-c2
// set; side 1 runs the WHOLE rebuilt cluster: the ctor's in-TU callees
// 0x004d8570/0x004d8480/0x004d85f0/0x004d8650/0x004d8770/0x004d8980/0x004d6340
// are compiled C functions, side 0 runs the 1998 chain, so the comparison spans
// every rebuilt callee) ---
// ASM (pack): WptCtor(self, isSoftware, isPalettized) 0x004d5a04; MOV [self],
// 0x53d380 (0x004d5a10); SetParticleDensity(self, density E+0x1c): success
// (0<=d<=1) -> activeVertexCount = __ftol(self->+0x20 * dword[0x0053d370]) << 1
// with store-then-CMP-0x600-clamp (0x004d5a1f-3c); WindGrid_SampleAtWorldXZ
// 0x0045cc30 (1998 code both sides; wind table .data); streakOffsetY = -1.0f
// (0x004d5a74), streakOffsetX/Z = wind * self->+0x44 (PRE-physics value, from
// the st.fill) * dword[0x0053d368] one-FSTP each; InitDefaultPhysicsParams(self,
// 80.0) pins +0x3c..+0x6c (spawnRadius 400 etc); CreateD3DMaterial(self, d3d
// E+4, d3dDevice E+8, 0x10); BuildPackedColorRamp(self, 8, 0xc0acacac,
// 0x205a5a5a, self+0x70); BuildPaletteIndexRamp(self, 8, self+0x70, self+0x94);
// InitializeParticles(self, viewMat E+0x14, camPos E+0x18); EAX=self; RET 0x1c.
// CreateD3DMaterial 0x004d8650 (asm this session): Releases an existing
// self->+0x24 (impossible via the ctor: WptCtor zeroes it), +0x28 = 0 always;
// self->+0x08 == 0 -> return 1 WITHOUT any D3D call (software arm, 0x004d867c);
// else memset a 0x50-byte material desc (dwSize 0x50 @0x004d86a7, 1.0f floats
// +0x14..+0x44, rampSize @+0x4c 0x004d8717), CALL [d3d.vtbl+0x14](this,
// &self->+0x24, NULL) RET 0xc (the desc is NOT a CreateMaterial argument -
// 0x004d86a1 pushes 0; the rebuilt body at sky.cpp:1450 agrees), fail ->
// return 0; SetMaterial(mat, desc) [mat.vtbl+0x0c] RET 8 (0x004d8737:
// PUSH desc; PUSH mat), fail -> 0; GetHandle(mat, d3dDevice, &self->+0x28)
// [mat.vtbl+0x14] RET 0xc (0x004d8753) -> return (result == 0). Mocks below;
// *ppMat written only on success (D3D does not on failure), handle gets a
// fixed constant so self->+0x28 compares.
static uint32_t s_cmFail, s_matSetFail, s_matHdlFail;
static uint32_t s_matHandleVal;
static int32_t __attribute__((stdcall)) s_mat_set(void *self, uint32_t *pDesc)
{
    st_sky_put(0x63544D53u);                       // "SMTc" SetMaterial(+0x0c)
    st_sky_put((uint32_t)(uintptr_t)self);
    st_sky_put(pDesc[0]);                          // desc dwSize = 0x50
    st_sky_put(pDesc[0x4c / 4]);                   // rampSize 0x10 @desc+0x4c
    return (int32_t)s_matSetFail;
}
static int32_t __attribute__((stdcall)) s_mat_gethandle(void *self, void *dev, uint32_t *ph)
{
    st_sky_put(0x63484753u);                       // "SGHc" GetHandle(+0x14)
    st_sky_put((uint32_t)(uintptr_t)self);
    st_sky_put((uint32_t)(uintptr_t)dev);
    st_sky_put(*ph);                               // pre-call handle slot (0)
    if (!s_matHdlFail) *ph = s_matHandleVal;
    return (int32_t)s_matHdlFail;
}
static uint32_t s_matVt[8] = {
    0, 0, (uint32_t)(uintptr_t)&st_sky_cb_release,     // +0x08 (ctor path unused)
    (uint32_t)(uintptr_t)&s_mat_set, 0,
    (uint32_t)(uintptr_t)&s_mat_gethandle, 0, 0,
};
static uint32_t s_matObj[1] = { (uint32_t)(uintptr_t)&s_matVt[0] };
static int32_t __attribute__((stdcall)) s_d3d_createmat(void *self, void **ppMat, void *pUnk)
{
    st_sky_put(0x63434D53u);                       // "SMCc" CreateMaterial(+0x14)
    st_sky_put((uint32_t)(uintptr_t)self);
    st_sky_put((uint32_t)(uintptr_t)pUnk);         // asm pushes 0 here (0x004d86a1)
    if (!s_cmFail) *ppMat = &s_matObj[0];
    return (int32_t)s_cmFail;
}
static uint32_t s_d3dVt[6] = {
    0, 0, 0, 0, 0, (uint32_t)(uintptr_t)&s_d3d_createmat,   // +0x14 idx 5
};
static uint32_t s_d3dObj[1] = { (uint32_t)(uintptr_t)&s_d3dVt[0] };
static uint32_t s_devArg;                          // opaque d3dDevice token

typedef CRainWeatherSystem *(__attribute__((thiscall)) *RainCtor_t)(
    CRainWeatherSystem *, void *, void *, int32_t, int32_t, void *, const float *, float);
RE_SELFTEST(0x004d59f0, "CRainWeatherSystem_Ctor", 48)
{
    s_sky_rec = (uint32_t *)st.buf(3, 0x200);      // D3D mock call log (<= 4 stubs x 5)
    s_sky_recn = 0;
    s_cmFail = s_matSetFail = s_matHdlFail = 0;
    s_matHandleVal = st.range(0, 3) == 0 ? 0x5A5A1234u : st.rand();  // fixed both sides
    CRainWeatherSystem *self = (CRainWeatherSystem *)st.buf(0, sizeof(CRainWeatherSystem));
    st.fill(self, sizeof(CRainWeatherSystem));     // +0x44 windScale read BEFORE
                                                   // physics-init overwrites it
    // Palette_FindClosestColorIndex 0x00475a60 (via BuildPaletteIndexRamp
    // 0x004d8980) reads [0x005b3930]+0xc = a 256-entry 3-byte-per-colour table
    // (0x00475a7c / loop 0x00475ab5-0x00475af4). Startup .data has the slot NULL
    // -> every ctor case faulted there (BAD). Fake sheet + colour table:
    uint32_t *sheet = (uint32_t *)st.buf(4, 0x14);
    uint32_t *pal = (uint32_t *)st.buf(5, 0x300);  // 256 * 3, stride 3
    st.fill(pal, 0x300);
    sheet[3] = (uint32_t)(uintptr_t)pal;           // sheet+0xc
    g_pFontAtlasHdr_5b3930 = (uint8_t *)sheet;     // .data slot, compared + per-side reset
    float *cam = (float *)st.buf(1, 12);
    for (int i = 0; i < 3; i++) cam[i] = (float)((int32_t)st.range(0, 200) - 100);
    // ctor arg3 (isSoftware at the call site) -> WptCtor -> self+0x08: nonzero
    // gates the D3D material build (0x004d8676) AND the packed-ramp colour in
    // InitializeParticles; sky.h calls it isHardwareD3D (reply name, see note)
    int32_t wptFlag8 = (int32_t)st.range(0, 1);
    int32_t isPalettized = (int32_t)st.range(0, 1);
    int32_t dArm = (int32_t)st.range(0, 4);        // density arm
    float density = dArm == 0 ? rndFloat(st)       // NaN/inf -> SetDensity fail
                    : dArm == 1 ? -(float)st.range(0, 3000) * 0.001f  // d < 0 -> fail
                    : (float)st.range(0, 1000) * 0.001f;              // [0,1] -> ok
    if (wptFlag8) {                                // only the D3D arm calls the mocks
        if (st.range(0, 4) == 0) s_cmFail = 0x8876u;         // CreateMaterial fails
        else if (st.range(0, 3) == 0) s_matSetFail = 0x8877u; // SetMaterial fails
        else if (st.range(0, 3) == 0) s_matHdlFail = 0x8878u; // GetHandle fails
    }
    CRainWeatherSystem *r = st.call<RainCtor_t>(self, &s_d3dObj[0], &s_devArg,
                                                wptFlag8, isPalettized, (void *)0,
                                                cam, density);
    st.ret(r == self);                              // MOV EAX,ESI @0x004d5aea
    st.ret(self->vtable == (void *)0x0053d380u);    // rain vtable (0x004d5a10)
    st.ret(s_sky_recn);                             // D3D mock call sequence
}

// ============================================================================
// M136y c4 (session 564): CSkyPalette_LoadWorldSkyPalette, the clear/fog colour
// initialiser, RenderSkyAndHorizonFill, and the CSnowWeatherSystem cluster.
// All raw global addresses below come from the pack's asm dumps THIS session;
// the .data globals they touch are snapshot-compared and reset per side (the
// 0x004d8570 WptCtor test established that behaviour for this region).
// ============================================================================

#include "../game/vfs.h"   // CFileManager/CFileManagerVtbl for the 0x004d68f0 fixture

static void st_sky_w32(uint32_t addr, uint32_t v) { *(volatile uint32_t *)(uintptr_t)addr = v; }
static uint32_t st_sky_f2b(float f) { union { float f; uint32_t u; } c; c.f = f; return c.u; }
static void st_sky_wf(uint32_t addr, float f) { st_sky_w32(addr, st_sky_f2b(f)); }

// --- 0x004d68f0 CSkyPalette_LoadWorldSkyPalette ---
// ASM (pack): thiscall ECX=self=PaletteEntryRGBA[256]; worldId clamp (CMP 0xd JA /
// CMP EBX JGE, store 0 @0x004d690a); 256-entry r=i,g=3i,b=6i,flags=0 loop
// (IMUL 3/IMUL 6 @0x004d6919-27, BL=0 flags); File_ResolveAssetPath 0x004d3f90
// (1998 code, .data tables 0x00566d60 dirs x3/world and 0x00567128 names
// variant+worldId*2, ext list 0x005d49b8); VFS_Open 0x004dbcf0 (1998: manager
// vtable +0x14 openFile4 -> openFile5 file I/O, ST_VFS skip note 0x004dba70);
// on NULL (JZ 0x004d69ea) the read/overwrite loop (0x004d69b9, flags 0x41) and
// VFS_Close 0x004dbd80 are skipped. Fixture: manager = st.buf CFileManager with
// the REAL vftable 0x0053d4d8 (vfs.h:393) and a valid-but-empty entry table
// (entries ptr live, numEntries=0) so the 1998 search returns 0 without fault;
// the open SUCCESS arm: M145-27 (row t3_s0624) added the mock-manager arm below,
// so the if(file != 0) path 0x004d6990-0x004d69e5 now runs. Minority arm:
// manager NULL -> the 1998 VFS_Open faults on the vtable load, paired on both sides.
//
// M145-27 mock facts (asm of 0x004dbcf0 / 0x004dbd80 / 0x004de290 read THIS
// session): VFS_Open 0x004dbcf0 pushes 4 args (pathbuf E-0x400, 0x5414a4,
// 0x567ae0, 0x6c) and CALL [mgr->vtable+0x14] at 0x004dbd0b with ECX=mgr and no
// ADD ESP -> the slot is thiscall RET 0x10; a non-NULL return is stored into the
// ARG-4 slot (0x004dbd10), then CALL [[mgr+0x04]+0xc] at 0x004dbd21 (1 push,
// RET 4) gets &that slot - the registration stub must NOT clear it (0x004dbd24
// reloads it; VFS_Open RET 0x10, 0x004dbd29, returns it). The file read is
// CALL [file->vt+0x20] at 0x004d69a0, args (local_700, 0x300, 1), no ADD ESP ->
// thiscall RET 0xC; its EAX feeds the notify 0x004de290 (ECX=file, EDX=count;
// walks the .bss listener array 0x005e94d8..0x005e94e8 - pinned 0 = no-op).
// VFS_CloseFile 0x004dbd80 (ECX=mgr, 1 push RET 4): mgr+0x08 == 0 fails the flag
// test at 0x004dbdb6 -> no Mem_Alloc iterator node (0x004dbdd0) and no heap
// pointer lands in compared memory; the file release is the dtor CALL [EAX] at
// 0x004dbe59 (PUSH 1 -> thiscall RET 4); the tail splice walk 0x004dbe6b is
// skipped by the same zero flag.
static int32_t __attribute__((thiscall)) s_pal_dtor(void *self, int32_t flag)
{ (void)self; (void)flag; return 0; }                     // RET 4
static int32_t __attribute__((thiscall)) s_pal_read(void *self, void *buf,
                                                    uint32_t size, uint32_t cnt)
{
    (void)self; (void)cnt;
    uint8_t *p = (uint8_t *)buf;
    for (uint32_t k = 0; k < size; k++) p[k] = (uint8_t)(k * 3 + 0x55);
    return (int32_t)size;                                  // RET 0xC
}
static void *s_palFileVt[9];      // +0x00 dtor, +0x20 read (index 8)
static void *s_palFile[2];        // +0x04 is read only by a notify listener call
// FileExists 0x004d3f90 (the resolver, FIRST call of 0x004d68f0 at 0x004d6966)
// tests the plain name and every candidate through CALL [mgr->vtable+0xc]
// (0x004d3fba / 0x004d407c / 0x004d40e1 / 0x004d4129, 1 push, no ADD ESP ->
// thiscall RET 4); returning 0 for all makes it fall through to the in-image
// CRT path-combine (0x00528f70/0x005290f0, proven safe in the old arms) and
// write the candidate into local_400, then VFS_Open takes our +0x14 stub.
static int32_t __attribute__((thiscall)) s_pal_exists(void *self, const char *name)
{ (void)self; (void)name; return 0; }                     // RET 4
static void *s_palMgrVt[6];       // index 3 = +0xc exists, index 5 = +0x14 (open)
static void *s_palOpenVt[4];      // index 3 = slot +0xc (registration)
static void *__attribute__((thiscall)) s_pal_open(void *self, void *pathbuf,
    const char *mode, const char *src, uint32_t cap)
{ (void)self; (void)pathbuf; (void)mode; (void)src; (void)cap; return s_palFile; }
static int32_t __attribute__((thiscall)) s_pal_reg(void *self, void **slot)
{ (void)self; (void)slot; return 0; }                     // RET 4
typedef void (__attribute__((thiscall)) *LoadPal_t)(PaletteEntryRGBA *);
RE_SELFTEST(0x004d68f0, "CSkyPalette_LoadWorldSkyPalette", 96)
{
    st.ignore(0x0056f920, 0x400);   // CRT/SmartHeap bookkeeping churn: the 1998
                                    // openFile5 path allocates (NONDET at
                                    // 0x0056f975 without this; Q52 recipe)
    PaletteEntryRGBA *pal = (PaletteEntryRGBA *)st.buf(0, 256 * 4);
    st.fill(pal, 256 * 4);
    int32_t worldId = (int32_t)st.range(0, 2) == 0
        ? (int32_t)st.range(0, 13)                       // valid table rows
        : (st.range(0, 1) ? -(int32_t)st.range(1, 5)
                          : (int32_t)st.range(14, 30));  // both clamp arms
    st_sky_w32(0x00544e94u, (uint32_t)worldId);          // g_WorldId_544e94
    st_sky_w32(0x00574b2cu, st.range(0, 1));             // g_SkyPaletteVariant 0/1
    for (uint32_t la = 0x005e94d8u; la < 0x005e94e8u; la += 4)
        st_sky_w32(la, 0);                               // notify: no listeners
    s_palFileVt[0] = (void *)&s_pal_dtor;
    s_palFileVt[8] = (void *)&s_pal_read;
    s_palFile[0] = (void *)(uintptr_t)s_palFileVt;
    s_palFile[1] = 0;
    s_palMgrVt[3] = (void *)&s_pal_exists;
    s_palMgrVt[5] = (void *)&s_pal_open;
    s_palOpenVt[3] = (void *)&s_pal_reg;
    int arm = (int)st.range(0, 2);
    if (arm == 0) {
        st_sky_w32(0x005eaec0u, 0);                      // VFS_Open faults (paired)
    } else {
        CFileManager *mgr = (CFileManager *)st.buf(1, 0x2c);
        st.fill(mgr, 0x2c);
        if (arm == 1) {
            mgr->vtable = (CFileManagerVtbl *)(uintptr_t)0x0053d4d8u;  // real vftable
            *(uint32_t *)((char *)mgr + 0x04) = 0x0053d4f0u;           // openFiles vftable
            *(void **)((char *)mgr + 0x24) = st.buf(2, 0x28);          // entries: live, empty
            *(int32_t *)((char *)mgr + 0x28) = 0;                      // numEntries = 0
        } else {
            mgr->vtable = (CFileManagerVtbl *)(uintptr_t)s_palMgrVt;
            *(uint32_t *)((char *)mgr + 0x04) = (uint32_t)(uintptr_t)s_palOpenVt;
            *(uint32_t *)((char *)mgr + 0x08) = 0;       // close: no iterator node
            *(uint32_t *)((char *)mgr + 0x0c) = 0;
            *(uint32_t *)((char *)mgr + 0x10) = 0;
            // iterator ctor 0x004dea60 (asm THIS session) reads the openFiles
            // container at mgr+4: [container+0x10] = mgr+0x14 is the end
            // pointer -> this+0x0c; zero takes the empty leg (0x004deaa6),
            // garbage took the node leg and the walk at 0x004dbe25 then
            // dereferenced it and faulted BOTH sides (the WEAK run).
            // mpsetup's all-zero static manager closes cleanly - same reason.
            *(uint32_t *)((char *)mgr + 0x14) = 0;
            *(uint32_t *)((char *)mgr + 0x18) = 0;
        }
        st_sky_w32(0x005eaec0u, (uint32_t)(uintptr_t)mgr);
    }
    st.call<LoadPal_t>(pal);
    // Observables: the identity-ramp fill loop + the g_WorldId_544e94 clamp write
    // (compared .data) on every arm, and on arm 2 the 0x004d69b9 overwrite loop:
    // r/g/b from the read stub's pattern bytes plus the flags byte 0x41 at +0x03.
}

// --- 0x004d6a00 CSkyAndHorizonRenderer_InitializeClearAndFogColors ---
// ASM (pack): __cdecl, RET (no args). Zeroes the nine sky-colour globals + the
// two blt-fx globals (STOSD 0x19 @0x004d6a1b/27), dwSize=0x64 stores + the
// fog->clear bltfx copy (REP MOVSD 0x19 @0x004d6a79); fogGray byte [E-0x1b0]
// starts 0xff (0x004d6a7b); fogMode==2 -> GetCaps: CALL [dev+0x10] with dev
// pushed FIRST as stack arg (0x004d6aa6 PUSH EAX) and two 0xcc-sized desc slots
// (dwSize stores 0x004d6a8e/95), success (TEST EAX / JNZ @0x004d6aac) AND
// desc+0x40... exact: TEST byte [E-0x194],0x40 = hwCaps(dwSize slot E-0x198)+4,
// TEST AH,1 of [E-0x12c]=hwCaps+0x6c -> fogGray=0xc0 (0x004d6ac1). Then the
// ground RGB bytes into [E-0x1b4]/[E-0x1a0] (SHR 16/8, byte stores 0x004d6ae0/4).
// isPalettized (CMP [0x005fd268] / JZ 0x004d6dcd): skyIdx = raw&0xff stored back
// (0x004d6b04), nine FILD-dword/FST of palette idx bytes (byte loads
// 0x005fcb80/81/82 @0x004d6b09-3b), THREE byte-walk searches over
// [0x005fcb85..0x005fcf81) stride 4 (same strict-less rule as 0x004d67e0's
// test): ground -> MOVSX byte -> [0x005be058]; fogGray byte -> [0x005ca868];
// (0,0,0) -> [0x005d4990]. Else (hi-colour): raw&0xffff stored back, greenMask
// 0x7e0 vs other at 0x004d6ddf (5-6-5 vs 5-5-5 fill packings; fog byte via
// MOVSX at 0x004d6e21 -> sign-extends 0xff -> -1 in the packing!), sky x/y/z
// ints to FILD slots then * float[0x0053d3b4] -> the nine globals, and
// [0x005d4990]=0 (MOV via ESI=0? no: 0x004d6dc6 XOR ESI + 0x004d6f38 MOV
// [0x005d4990],ESI = clear fill 0). Tail: isSoftware==0 -> CALL [dev2+0x5c]
// (dev, 0x2b, [0x005be058]) RET 0xc.
// Mocks: ONE static device object whose vtable has idx4 (+0x10 GetCaps) and
// idx23 (+0x5c) stubs; used for BOTH g_pD3DDevice_5fd48c and
// g_pRenderContext_5fd490. The desc POINTERS are side-local stack addresses -
// the stub records only their VALUES (dwSize) and writes the preseeded caps.
static uint32_t s_clrFlags, s_clrRaster, s_clrRc;
static int32_t __attribute__((stdcall)) s_clr_getcaps(void *dev, uint32_t *hw, uint32_t *hel)
{
    st_sky_put(0x43415047u);                       // "GPAC" GetCaps(+0x10)
    st_sky_put((uint32_t)(uintptr_t)dev);          // TU-static address (both sides)
    st_sky_put(hw[0]); st_sky_put(hel[0]);          // dwSize slots: both 0xcc (0x004d6a8e/95)
    if (!s_clrRc) { hw[1] = s_clrFlags; hw[0x6c / 4] = s_clrRaster; }
    return (int32_t)s_clrRc;
}
static int32_t __attribute__((stdcall)) s_clr_dev5c(void *dev, uint32_t state, uint32_t val)
{
    st_sky_put(0x5C354344u);                       // "DC5\" state-set(+0x5c)
    st_sky_put((uint32_t)(uintptr_t)dev);
    st_sky_put(state);                             // 0x2b (PUSH 0x2b @0x004d6f69)
    st_sky_put(val);                               // [0x005be058] read @0x004d6f62 (.data)
    return 0;
}
static uint32_t s_clrVt[24] = {
    0, 0, 0, 0,
    (uint32_t)(uintptr_t)&s_clr_getcaps,          // +0x10 (idx 4)
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    (uint32_t)(uintptr_t)&s_clr_dev5c,            // +0x5c (idx 23)
};
static uint32_t s_clrDev[1] = { (uint32_t)(uintptr_t)&s_clrVt[0] };

RE_SELFTEST(0x004d6a00, "CSkyAndHorizonRenderer_InitializeClearAndFogColors", 96)
{
    s_sky_rec = (uint32_t *)st.buf(0, 0x40);
    s_sky_recn = 0;
    s_clrFlags = s_clrRaster = s_clrRc = 0;
    st_sky_w32(0x005fdba0u, st.range(0, 3));      // fogMode 0..2 (0x004d6a70 CMP 2)
    if (st.range(0, 3) == 0) s_clrRc = 0x8876u;   // GetCaps fails -> JNZ 0x004d6ac6
    st_sky_w32(0x005fd48cu, st.range(0, 3) ? (uint32_t)(uintptr_t)&s_clrDev[0] : 0u);
    if (st.range(0, 1)) s_clrFlags = 0x40u;       // byte TEST [hw+4],0x40 (0x004d6aae)
    if (st.range(0, 1)) s_clrRaster = 0x100u;     // TEST AH,1 of [hw+0x6c] (0x004d6abc)
    // low-entropy palette (0x004d67e0 recipe): ties pin the strict-less/earliest
    uint8_t *syspal = (uint8_t *)(uintptr_t)0x005fcb80u;
    for (int i = 0; i < 256 * 4; i++) syspal[i] = (uint8_t)st.range(0, 7);
    st_sky_w32(0x005fd268u, st.range(0, 1));      // g_IsPalettizedMode (0x004d6ae8 JZ)
    st_sky_w32(0x005ca888u, st.rand());           // g_SkyClearColorRaw (&0xff / &0xffff)
    st_sky_w32(0x005e23c8u, st.rand() & 0xffffffu); // g_GroundClearColorRGB
    st_sky_w32(0x00574ae4u, st.range(0, 1) ? 0x7e0u : 0xf800u); // greenMask (0x004d6ddf)
    st_sky_w32(0x005fdc74u, st.range(0, 1));      // g_IsSoftwareRenderer (0x004d6f55)
    st_sky_w32(0x005fd490u, (uint32_t)(uintptr_t)&s_clrDev[0]); // dev2 (never NULL when called)
    st.call<void (*)()>();
    st.ret(s_sky_recn);                           // GetCaps + dev5c call sequence
}

// --- 0x004d70c0 CSkyAndHorizonRenderer_RenderSkyAndHorizonFill ---
// ASM (pack): __cdecl no args. ESI = (g_HorizonFillMode==2) SETZ (0x004d70d3);
// camera NULL -> splitHeight = g_ViewportH (0x004d70dd) and jump to the blt.
// Else the full x87 chain (rebuild body pairs every FLD/FMUL/FSTP with named
// volatile slots - F5/A969b): invLen from FSQRT of the m10/m20/m30 square sum
// (0x004d7124), FDIVR float[0x0053d3b8]; dir slots rounded at 0x004d7174/
// 0x004d7190; hzX branch gate FCOMPP of FABS(dirX)/FABS(dirZ) (0x004d7212,
// TEST AH,1 / JZ 0x004d7235 = branch when fabs(dirX) < fabs(dirZ) OR
// unordered); ftol 0x005283d0 of viewportH * normY with the +4 on the
// isMode2==0 arm (ADD EAX,4 @0x004d73a4). Visibility: FCOMPP projY vs
// FCHS(clip) JNZ hidden (0x004d7319-20: projY < -clip OR unordered), then
// FCOMP clip TEST AH,0x41 JZ hidden (0x004d7330: strictly projY > clip;
// unordered keeps it). g_IsHorizonVisible (0x005e1624) / g_HorizonProjectedY
// (0x005e1628) are .data -> compared. Blt: CALL [surf+0x14] with 6 pushes,
// no ADD ESP -> RET 0x18; fx = fogBlt (0x5ca818) when g_FogMode_00566d18==2
// else clearBlt (0x5d4940) (0x004d73de-eb), flags 0x01000400; ground blt with
// fx = 0x5be008 when ESI!=0 (second call 0x004d746f).
// Stub records rect CONTENTS (frame-local pointers) and the fx GLOBAL address.
static int32_t __attribute__((stdcall)) s_blt_stub(void *surf, int32_t *r, void *src,
                                                   void *sr, uint32_t flags, uint32_t *fx)
{
    st_sky_put(0x544C4253u);                       // "SBLT" Blt(+0x14)
    st_sky_put((uint32_t)(uintptr_t)surf);         // TU-static surface (both sides)
    st_sky_put((uint32_t)(uintptr_t)fx);           // one of three .data globals
    st_sky_put(r[0]); st_sky_put(r[1]); st_sky_put(r[2]); st_sky_put(r[3]);
    st_sky_put(flags);                             // 0x01000400
    st_sky_put(fx[0x50 / 4]);                      // dwFillColor of the chosen fx
    return 0;                                     // EAX unused at both sites
}
static uint32_t s_bltVt[6] = {
    0, 0, 0, 0, 0, (uint32_t)(uintptr_t)&s_blt_stub,   // +0x14 (idx 5)
};
static uint32_t s_surfObj[1] = { (uint32_t)(uintptr_t)&s_bltVt[0] };

// the ten view-matrix columns / sixteen projective floats named by the pack asm
static const uint32_t s_viewMats[10] = { 0x00558e08u, 0x00558e0cu, 0x00558e10u,
                                         0x00558e20u, 0x00558e28u, 0x00558e2cu,
                                         0x00558e30u, 0x00558e38u, 0x00558e3cu,
                                         0x00558e40u };
static const uint32_t s_projMats[8]  = { 0x00558dccu, 0x00558dd4u, 0x00558ddcu,
                                         0x00558de4u, 0x00558decu, 0x00558df4u,
                                         0x00558dfcu, 0x00558e04u };

RE_SELFTEST(0x004d70c0, "CSkyAndHorizonRenderer_RenderSkyAndHorizonFill", 96)
{
    s_sky_rec = (uint32_t *)st.buf(0, 0x100);
    s_sky_recn = 0;
    st_sky_w32(0x005e23ccu, st.range(0, 3));      // g_HorizonFillMode 0..2
    st_sky_w32(0x00566d18u, st.range(0, 1) ? 2u : 0u);  // fx select (0x004d73ca)
    // viewport ints small + bounded so the second blt rect stays sane
    st_sky_w32(0x005b71acu, (uint32_t)(int32_t)((int32_t)st.range(0, 20) - 10)); // X
    st_sky_w32(0x005b71b0u, (uint32_t)(int32_t)((int32_t)st.range(0, 20) - 10)); // Y
    st_sky_w32(0x005b71b4u, st.range(1, 64));     // W
    st_sky_w32(0x005b71b8u, st.range(1, 48));     // H (also the camera-NULL split)
    st_sky_w32(0x005fe234u, (uint32_t)(uintptr_t)&s_surfObj[0]); // surface (never NULL)
    // camera: bounded position floats at +0x70 (0x004d7119 ADD EAX,0x70)
    if (st.range(0, 3) == 0) {
        st_sky_w32(0x005bde80u, 0);
    } else {
        uint8_t *cobj = (uint8_t *)st.buf(1, 0x7c);   // reads +0x70..+0x78 (0x004d7119)
        st.fill(cobj, 0x7c);
        for (int i = 0; i < 3; i++)
            *(float *)(cobj + 0x70 + i * 4) = (float)((int32_t)st.range(0, 40) - 20);
        st_sky_w32(0x005bde80u, (uint32_t)(uintptr_t)cobj);
    }
    st_sky_wf(0x005be624u, st.range(0, 1) ? (float)((int32_t)st.range(0, 60) - 30)
                                          : rndFloat(st));   // g_HorizonDist_5be624
    for (int i = 0; i < 10; i++)
        st_sky_wf(s_viewMats[i], (float)((int32_t)st.range(0, 200) - 100) * 0.01f);
    for (int i = 0; i < 8; i++)
        st_sky_wf(s_projMats[i], (float)((int32_t)st.range(0, 200) - 100) * 0.01f);
    // clip bound (g_ClipBound_005587dc): bounded, or 0 -> inf projY (FCOMPP
    // unordered arms), or rare raw pattern (both sides same x87 + same ftol)
    int32_t cbArm = (int32_t)st.range(0, 4);
    st_sky_wf(0x005587dcu, cbArm == 0 ? 0.0f : cbArm == 1 ? (float)((int32_t)st.range(1, 40))
                              : cbArm == 2 ? -(float)((int32_t)st.range(1, 40))
                                           : rndFloat(st));
    st.call<void (*)()>();
    st.ret(s_sky_recn);                            // 1 or 2 blts (mode2 second fill)
}

// --- 0x004d7620 CSnowWeatherSystem_Ctor ---
// ASM (pack): thiscall ECX=self; stack (d3d, d3dDevice, isSoftware, isPalettized,
// viewMat UNUSED, camPos, density), RET 0x1c. WptCtor(self, isSoftware,
// isPalettized) @0x004d7632; MOV [ESI],0x53d3f0 @0x004d763e; SetParticleDensity
// fail skips the activeVertexCount block; success: ftol(self+0x20 density *
// float[0x0053d3e0]) with STORE-FIRST then CMP 0x600 JBE clamp (0x004d7662-6a,
// [ESI+0xc09c]). InitDefaultPhysicsParams(self, 65.0f) pins +0x3c..+0x6c;
// CreateD3DMaterial(self, d3d E+4, dev E+8, 0x10); BuildPackedColorRamp(self, 8,
// 0xffffffff, 0x208c8c8c, self+0x70); BuildPaletteIndexRamp(self, 8, self+0x70,
// self+0x94) (needs the g_pFontAtlasHdr_5b3930 sheet, rain-ctor note); memset
// 0x3000 dwords at +0x9c; the vertex loop counter is FORCED to 0x600
// (MOV [E+0xc],EBP @0x004d76cd) regardless of activeVertexCount. Per vertex:
// angle=rand%360 (LUT g_SinCosLUT_5e0a50 built by WptCtor, .data per-side),
// radius = (rand&0x7ff) * float[0x00567b1c] * self+0x48 with ONE FSTP rounding
// (0x004d7706) and reloads; x = LUT+4(cos)*radius + cam[0] (0x004d770e), y =
// (rand&0x7ff)*const*+0x5c + [self+0x58], z = LUT+0(sin)*radius + cam[+8];
// dx/dz from the STORED floats (volatile reloads, M140i-11), FST rounds dx
// (0x004d7759/0x004d7788 - NOT dz), bucket = ftol((dx*dxs+dz*dz)*[ESI+0x6c]),
// CMP 8 JL keeps negatives (in-buffer), >=8 -> 7; +0x08 nonzero -> colorRamp
// dword [ESI+EAX*4+0x70], else paletteRamp BYTE zero-extended. Returns self.
// All physics constants are positive after InitDefaultPhysicsParams, so only a
// FAR camPos reaches the clamp arm; overflow -> ftol INT64_MIN -> low dword 0
// -> bucket 0 (both sides the same 1998/CRT ftol pairing).
typedef CSnowWeatherSystem *(__attribute__((thiscall)) *SnowCtor_t)(
    CSnowWeatherSystem *, void *, void *, int32_t, int32_t, void *, const float *, float);
RE_SELFTEST(0x004d7620, "CSnowWeatherSystem_Ctor", 48)
{
    s_sky_rec = (uint32_t *)st.buf(3, 0x200);      // D3D mock call log
    s_sky_recn = 0;
    s_cmFail = s_matSetFail = s_matHdlFail = 0;
    s_matHandleVal = st.range(0, 3) == 0 ? 0x5A5A1234u : st.rand();
    CSnowWeatherSystem *self = (CSnowWeatherSystem *)st.buf(0, sizeof(CSnowWeatherSystem));
    st.fill(self, sizeof(CSnowWeatherSystem));
    uint32_t *sheet = (uint32_t *)st.buf(4, 0x14);
    uint32_t *pal = (uint32_t *)st.buf(5, 0x300);  // 256 * 3-byte colour table
    st.fill(pal, 0x300);
    sheet[3] = (uint32_t)(uintptr_t)pal;           // sheet+0xc
    g_pFontAtlasHdr_5b3930 = (uint8_t *)sheet;
    float *cam = (float *)st.buf(1, 12);
    int32_t camArm = (int32_t)st.range(0, 3);      // 0 far (clamp arm), 1 near, 2 wild
    for (int i = 0; i < 3; i++)
        cam[i] = camArm == 0 ? (float)((int32_t)st.range(0, 2000000) - 1000000)
               : camArm == 1 ? (float)((int32_t)st.range(0, 40) - 20)
                             : rndFloat(st);
    int32_t wptFlag8 = (int32_t)st.range(0, 1);    // +0x08: hw ramp vs pal bytes
    int32_t isPalettized = (int32_t)st.range(0, 1);
    int32_t dArm = (int32_t)st.range(0, 4);        // density arm (SetDensity gate)
    float density = dArm == 0 ? rndFloat(st)
                    : dArm == 1 ? -(float)st.range(0, 3000) * 0.001f
                                : (float)st.range(0, 1000) * 0.001f;
    if (wptFlag8) {
        if (st.range(0, 4) == 0) s_cmFail = 0x8876u;
        else if (st.range(0, 3) == 0) s_matSetFail = 0x8877u;
        else if (st.range(0, 3) == 0) s_matHdlFail = 0x8878u;
    }
    CSnowWeatherSystem *r = st.call<SnowCtor_t>(self, &s_d3dObj[0], &s_devArg,
                                                wptFlag8, isPalettized, (void *)0,
                                                cam, density);
    st.ret(r == self);                              // MOV EAX,ESI @0x004d77cc
    st.ret(self->vtable == (void *)0x0053d3f0u);    // snow vtable (0x004d763e)
    st.ret(s_sky_recn);                             // D3D mock call sequence
}

// --- 0x004d77f0 CSnowWeatherSystem_ScalarDeletingDtor ---
// ASM (pack): PUSH ESI; MOV ESI,ECX; MOV [ESI],0x53d3f0 @0x004d77f3;
// CALL 0x004d8230 (base dtor: MOV [ESI],0x53d440, material +0x24 Release
// [vt+8] RET 4, +0x24/+0x28=0); TEST byte [E+4],1 -> Mem_Free 0x00523220;
// MOV EAX,ESI; RET 4. Same heap recipe as the 0x004d5b00 rain dtor above.
typedef CSnowWeatherSystem *(__attribute__((thiscall)) *SnowDtor_t)(CSnowWeatherSystem *, uint32_t);
RE_SELFTEST(0x004d77f0, "CSnowWeatherSystem_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);
    bool heapSelf = (st.range(0, 3) == 0);
    CSnowWeatherSystem *self;
    if (heapSelf) {
        self = (CSnowWeatherSystem *)ST_SKY_MALLOC(0xc0a0);
        st.ret(self != 0);
    } else {
        self = (CSnowWeatherSystem *)st.buf(0, 0xc0a0);
        st.fill(self, 0xc0a0);
    }
    self->vtable = (void *)0xA5A5A5A5u;             // 0x53d3f0 then base 0x53d440
    s_sky_rec = (uint32_t *)st.buf(2, 0x20);
    s_sky_recn = 0;
    if (st.range(0, 1)) {
        uint32_t *mat = (uint32_t *)st.buf(1, 8);
        st.fill(mat, 8);
        uint32_t *vt = (uint32_t *)st.buf(3, 0x20);
        st.fill(vt, 0x20);
        vt[2] = (uint32_t)(uintptr_t)&st_sky_cb_release;   // +0x08 Release
        mat[0] = (uint32_t)(uintptr_t)vt;
        self->material = mat;
    } else {
        self->material = 0;
    }
    self->materialHandle = (int32_t)st.rand();      // forced 0 store (0x004d824d)
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CSnowWeatherSystem *r = st.call<SnowDtor_t>(self, flags);
    st.ret(r == self);                              // MOV EAX,ESI @0x004d780e
    if (!heapSelf) {
        st.ret(self->vtable == (void *)0x0053d440u); // base dtor store wins
        st.ret(self->material == 0);
        st.ret(self->materialHandle == 0);
    }
    st.ret(s_sky_recn);
}

// --- 0x004d7de0 CSnowWeatherSystem_RespawnSnowParticle ---
// ASM (pack): thiscall ECX=self; stack (unused [E+4] never read, camPos E+8,
// particlePos E+c -> ESI), RET 0xc. angle=rand%360; rRand=rand&0x7ff; radius
// stays 80-bit (FILD @0x004d7e07 * float[0x00567b1c] * [EDI+0x48], NO 32-bit
// spill - unlike the ctor loop); px = LUT+0x54? entry +4 (cos, 0x004d7e0b) *
// radius -> FSTP [ESI] (0x004d7e21), the rounded copy is RELOADED for px*px
// (0x004d7e3a) while pz = radius * LUT entry +0 (sin, FMUL mem @0x004d7e25 on
// the unrounded radius) is squared 80-bit (FMUL ST2 @0x004d7e36) BEFORE its
// own FSTP [ESI+8] (0x004d7e40, the Q0017 store); (pz80^2+px32^2) *
// [EDI+0x50] rounded ONCE @0x004d7e4a; yRand rand&0x7ff, yNorm 80-bit;
// y = [EDI+0x60]*yNorm + ceilingHeight? exact pairing in the rebuilt body
// (fields +0x48/+0x50/+0x54/+0x5c/+0x60); FADD [EDI+0x54], one FSTP [ESI+4];
// x += [EAX] camPos[0] (FLD [ESI] reload @0x004d7e72 kept through the ySum,
// FADD [EAX] @0x004d7e8d); z += [EAX+8] on the STORED pz reload (0x004d7e96).
// No ftol anywhere: pure x87 with the same inputs both sides.
typedef void (__attribute__((thiscall)) *Respawn_t)(void *, void *, const float *, float *);
RE_SELFTEST(0x004d7de0, "CSnowWeatherSystem_RespawnSnowParticle", 120)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x64);     // max read +0x60 (dword)
    st.fill(self, 0x64);
    const int offs[5] = { 0x48, 0x50, 0x54, 0x5c, 0x60 };
    bool bounded = (st.range(0, 2) != 0);
    for (int i = 0; i < 5; i++)
        *(float *)(self + offs[i]) = bounded ? (float)((int32_t)st.range(0, 800) - 400) * 0.5f
                                             : rndFloat(st);
    float *cam = (float *)st.buf(1, 12);
    float *pp = (float *)st.buf(2, 12);
    st.fill(pp, 12);                                // written, never read at entry
    for (int i = 0; i < 3; i++)
        cam[i] = bounded ? (float)((int32_t)st.range(0, 400) - 200) * 0.5f : rndFloat(st);
    // LUT entries pinned per case (rand()%360 picks them; .data, compared).
    float *lut = (float *)(uintptr_t)0x005e0a50u;
    for (int i = 0; i < 720; i++)
        lut[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.005f;
    st.call<Respawn_t>(self, (void *)0, cam, pp);
}

// --- 0x004d7eb0 CSnowWeatherSystem_DrawSoftwareSnowPoint ---
// ASM (pack): thiscall ECX=self OVERWRITTEN @0x004d7eb7 (MOV ECX,0x5b7598 for
// the projection this); stack (vertex ESI @0x004d7ebd), RET 4. Real
// CMatrix4x4_ProjectPointToScreen 0x004a6cd0 (1998 code both sides, ECX=
// g_ViewProjMatrix, EDX=vertex, stack &pt + 0x005b71a8, RET 8 - the
// 0x004d62d0 streak test proves the recipe). Gate pt.z > 0 signed
// (0x004d7ed2-74). Draw: MOV CL,[ESI+0x10] REPLACES ONLY the low byte of ECX
// (still 0x005b75xx) -> the pushed dword is 0x005b7500|color (stale upper
// bits); CALL [0x005b3890] with fastcall-style ECX=pt.x (reloaded), EDX=pt.y
// and stack pushes (z, colorDword, ctx=0x005b3a80), no ADD ESP -> callee
// RET 0xc. The rebuild passes the clean (uint8_t) byte; the recorder masks
// colorDword&0xff so the byte comparison holds - the stale-upper-bits
// difference is the recorded runtime A/B watch (sky.cpp:1190 comment).
static void __attribute__((fastcall)) st_sky_dot_fn(int32_t x, int32_t y, int32_t z,
                                                    uint32_t colorDword, void *ctx)
{
    st_sky_put(0x44545063u);                       // "cPTd" point-draw marker
    st_sky_put((uint32_t)x); st_sky_put((uint32_t)y); st_sky_put((uint32_t)z);
    st_sky_put(colorDword & 0xffu);                // see the stale-ECX note above
    st_sky_put((uint32_t)(uintptr_t)ctx);          // 0x005b3a80 both sides
}
typedef void (__attribute__((thiscall)) *DrawPt_t)(void *, const WeatherVertex *);
RE_SELFTEST(0x004d7eb0, "CSnowWeatherSystem_DrawSoftwareSnowPoint", 120)
{
    s_sky_rec = (uint32_t *)st.buf(3, 0x40);
    s_sky_recn = 0;
    WeatherVertex *v = (WeatherVertex *)st.buf(0, 0x20);   // x,y,z read + color @0x10
    st.fill(v, 0x20);
    float *p0 = &v->x;
    for (int i = 0; i < 3; i++)
        p0[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.1f;
    float *m = (float *)(uintptr_t)g_ViewProjMatrix;
    int32_t *vw = (int32_t *)(uintptr_t)g_ViewportParams;
    if (st.range(0, 1)) {
        for (int i = 0; i < 16; i++)
            m[i] = (float)((int32_t)st.range(0, 200) - 100) * 0.01f;
    } else {                                        // draw-guaranteed arm (streak)
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[15] = 10.0f;
        p0[2] = (float)((int32_t)st.range(1, 100)) * 0.1f;
    }
    vw[0] = 0;
    vw[1] = ((int32_t)st.range(0, 40) - 20);
    vw[2] = ((int32_t)st.range(0, 40) - 20);
    vw[3] = (int32_t)st.range(1, 64);
    vw[4] = (int32_t)st.range(1, 48);
    *(volatile uint32_t *)(uintptr_t)0x005b3890u =
        (uint32_t)(uintptr_t)&st_sky_dot_fn;
    st.call<DrawPt_t>((void *)0, v);                // ECX never read (0x004d7eb7)
    st.ret(s_sky_recn);                             // 0 or 6 dwords (gate + args)
}

// ============================================================================
// M136y c5 (session 565): the LAST six blind sky.cpp functions: the base-class
// dtor pair, SetActiveWeatherSystem, UpdateViewport, CreateD3DMaterial and
// BuildPaletteIndexRamp. ASM quotes below are the pack dumps of THIS session.
// ============================================================================

static uint32_t st_sky_r32(uint32_t addr) { return *(volatile uint32_t *)(uintptr_t)addr; }

// --- 0x004d84c0 CWeatherParticleSystem_UpdateViewport ---
// ASM (pack): thiscall ECX=self, vp on stack, RET 4 (0x004d8528). SUB ESP,8
// qword pair E-0x8/E-0x4: XOR EDX,EDX @0x004d84cf keeps the high half 0 for
// ALL FOUR FILDs (stores at 0x004d84c9/89/ea/01 + the 0x004d84f1/850a/... high
// re-writes) -> every dword zero-extends. +0x10 = FILD [vp+0xc] * (dword)
// g_Float_0053d41c, FSTP @0x004d84e3; +0x14 = [vp+0x10] * g_Float_0053d428
// FSTP @0x004d84fb; +0x18 = FILD [vp+4] FADD [ECX+0x10] (the STORED rounded
// halfWidth, 0x004d850e) FSTP @0x004d8511; +0x1c = FILD [vp+8] FSUB [ECX+0x14]
// (0x004d851f) FSTP @0x004d8522. Inputs capped < 2^20 so a -ControlWord 007f
// PC=24 FILD cannot round differently from the C long-double path.
typedef void (__attribute__((thiscall)) *UpdVp_t)(CWeatherParticleSystem *, const D3DVIEWPORT2_Re *);
RE_SELFTEST(0x004d84c0, "CWeatherParticleSystem_UpdateViewport", 240)
{
    CWeatherParticleSystem *ws = (CWeatherParticleSystem *)st.buf(0, 0x20);
    st.fill(ws, 0x20);                            // +0x10..+0x1c written, not read first
    D3DVIEWPORT2_Re *vp = (D3DVIEWPORT2_Re *)st.buf(1, sizeof(D3DVIEWPORT2_Re));
    st.fill(vp, sizeof(D3DVIEWPORT2_Re));         // only +0x04/+0x08/+0x0c/+0x10 read
    vp->dwX      = (uint32_t)st.range(0, 0xfffff);
    vp->dwY      = (uint32_t)st.range(0, 0xfffff);
    vp->dwWidth  = (uint32_t)st.range(0, 0xfffff);
    vp->dwHeight = (uint32_t)st.range(0, 0xfffff);
    st.call<UpdVp_t>(ws, vp);
}

// --- 0x004d8230 CWeatherParticleSystem_Dtor ---
// ASM (pack): PUSH ESI; MOV ESI,ECX; EAX=[ESI+0x24]; MOV [ESI],0x53d440
// (0x004d8236); TEST/JZ; non-null: ECX=[EAX], PUSH EAX, CALL [ECX+0x8]
// (stdcall RET 4, the st_sky_cb_release twin), MOV [ESI+0x24],0 INSIDE the
// branch (0x004d8246); +0x28=0 always (0x004d824d); POP ESI; plain RET. No
// Mem_Free anywhere -> a plain st.buf self needs no heap recipe.
typedef void (__attribute__((thiscall)) *WptDtor_t)(CWeatherParticleSystem *);
RE_SELFTEST(0x004d8230, "CWeatherParticleSystem_Dtor", 24)
{
    CWeatherParticleSystem *ws = (CWeatherParticleSystem *)st.buf(0, 0x30);
    st.fill(ws, 0x30);
    ws->vtable = (void *)0xA5A5A5A5u;             // forced 0x53d440 @0x004d8236
    s_sky_rec = (uint32_t *)st.buf(2, 0x20);
    s_sky_recn = 0;
    if (st.range(0, 1)) {                         // material mock: Release at vtable+0x08
        uint32_t *mat = (uint32_t *)st.buf(1, 8);
        st.fill(mat, 8);
        uint32_t *vt = (uint32_t *)st.buf(3, 0x20);
        st.fill(vt, 0x20);
        vt[2] = (uint32_t)(uintptr_t)&st_sky_cb_release;
        mat[0] = (uint32_t)(uintptr_t)vt;
        ws->material = mat;
    } else {
        ws->material = 0;
    }
    ws->materialHandle = st.rand();               // forced 0 store @0x004d824d
    st.call<WptDtor_t>(ws);
    st.ret(ws->vtable == (void *)0x0053d440u);
    st.ret(ws->material == 0);
    st.ret(ws->materialHandle == 0);
    st.ret(s_sky_recn);                           // 0 or 2 (marker + self ptr)
}

// --- 0x004d8280 CWeatherParticleSystem_ScalarDeletingDtor ---
// ASM (pack): identical base-dtor body (single vtable store 0x004d8286,
// Release +0x24 inside the branch, +0x28=0 @0x004d82a1) then MOV AL,byte
// [E+4]; TEST AL,1; JZ: PUSH ESI; CALL 0x00523220 (Mem_Free); ADD ESP,4
// (0x004d82ac-ad); MOV EAX,ESI; RET 4. Same heap recipe as the 0x004d5b00
// rain / 0x004d77f0 snow dtor tests (ST_SKY_MALLOC self for the flags&1 arms,
// block never read back after the free).
typedef CWeatherParticleSystem *(__attribute__((thiscall)) *WptDelDtor_t)(CWeatherParticleSystem *, uint32_t);
RE_SELFTEST(0x004d8280, "CWeatherParticleSystem_ScalarDeletingDtor", 24)
{
    st.ignore(0x0056f920, 0x400);                 // heap control block (Q52 recipe)
    bool heapSelf = (st.range(0, 3) == 0);
    CWeatherParticleSystem *ws;
    if (heapSelf) {
        ws = (CWeatherParticleSystem *)ST_SKY_MALLOC(0xc0a0);
        st.ret(ws != 0);
    } else {
        ws = (CWeatherParticleSystem *)st.buf(0, 0x30);
        st.fill(ws, 0x30);
    }
    ws->vtable = (void *)0xA5A5A5A5u;
    s_sky_rec = (uint32_t *)st.buf(2, 0x20);
    s_sky_recn = 0;
    if (st.range(0, 1)) {
        uint32_t *mat = (uint32_t *)st.buf(1, 8);
        st.fill(mat, 8);
        uint32_t *vt = (uint32_t *)st.buf(3, 0x20);
        st.fill(vt, 0x20);
        vt[2] = (uint32_t)(uintptr_t)&st_sky_cb_release;
        mat[0] = (uint32_t)(uintptr_t)vt;
        ws->material = mat;
    } else {
        ws->material = 0;
    }
    ws->materialHandle = st.rand();
    uint32_t flags = heapSelf ? (1u + 2u * st.range(0, 1)) : (2u * st.range(0, 1));
    CWeatherParticleSystem *r = st.call<WptDelDtor_t>(ws, flags);
    st.ret(r == ws);                              // MOV EAX,ESI @0x004d82b5
    if (!heapSelf) {                              // freed block never read back
        st.ret(ws->vtable == (void *)0x0053d440u);
        st.ret(ws->material == 0);
        st.ret(ws->materialHandle == 0);
    }
    st.ret(s_sky_recn);
}

// --- 0x004d8650 CWeatherParticleSystem_CreateD3DMaterial ---
// ASM (pack): SUB ESP,0x50; ESI=&[EDI+0x24]; existing material +0x24 -> CALL
// [vt+8] RET 4, MOV [ESI],0 INSIDE the branch (0x004d8668); +0x28=0 always
// (0x004d8676, before the JNZ); [EDI+8]==0 -> EAX=1 early RET 0xc. Hardware
// arm: 0x14-dword 0x50-byte struct zeroed (STOSD @0x004d869b), dwSize 0x50,
// 0x3f800000 at +0x1c..+0x38, +0x3c..+0x48, +0x5c and rampSize arg3 -> +0x4c
// (0x004d8717 = struct slot E-0x4); CALL [d3d.vt+0x14] (s_d3d_createmat, 3
// pushes RET 0xc), nonzero -> 0; CALL [mat.vt+0xc] SetMaterial (2 pushes),
// nonzero -> 0; CALL [mat.vt+0x14] GetHandle (3 pushes RET 0xc), result
// NEG/SBB/INC (0x004d8757-5d) -> 1 iff zero. Mocks and fail switches from the
// 0x004d59f0 ctor fixture above.
typedef int32_t (__attribute__((thiscall)) *CreateMat_t)(CWeatherParticleSystem *, void *, void *, int32_t);
RE_SELFTEST(0x004d8650, "CWeatherParticleSystem_CreateD3DMaterial", 64)
{
    s_sky_rec = (uint32_t *)st.buf(3, 0x40);      // Release 2 + Create 3 + Set 4 + GetHdl 4
    s_sky_recn = 0;
    s_cmFail = s_matSetFail = s_matHdlFail = 0;
    s_matHandleVal = st.range(0, 3) == 0 ? 0x5A5A1234u : st.rand();
    CWeatherParticleSystem *ws = (CWeatherParticleSystem *)st.buf(0, 0x30);
    st.fill(ws, 0x30);
    ws->material = (st.range(0, 2) == 0) ? (void *)&s_matObj[0] : 0;  // +0x24; s_matVt[2] = Release
    ws->materialHandle = st.rand();               // forced 0 (0x004d8676), GetHandle refills
    int32_t hw = (int32_t)st.range(0, 1);         // [EDI+8] gate
    if (hw && st.range(0, 3) == 0) s_cmFail = 0x8876u;
    else if (hw && st.range(0, 3) == 0) s_matSetFail = 0x8877u;
    else if (hw && st.range(0, 3) == 0) s_matHdlFail = 0x8878u;
    int32_t r = st.call<CreateMat_t>(ws, &s_d3dObj[0], &s_devArg, (int32_t)st.rand());
    st.ret(r);                                    // 0/1 from the NEG/SBB/INC tail
    st.ret(s_sky_recn);
}

// --- 0x004d8980 CWeatherParticleSystem_BuildPaletteIndexRamp ---
// ASM (pack): thiscall ECX=self unused; count [E+4] signed, JLE 0x004d89b5
// -> EAX=1; loop 0x004d8996: EDX=[EDI] (color), MOV AL,[EDI] (low byte, upper
// EAX stale but the callee reads the byte), ECX=EDX>>16, EDX>>=8, CALL
// 0x00475a60 (no ADD ESP -> callee RET 4; sheet+0xc 256*3 colour table, the
// ctor-test pin), MOV [ESI+EBX],AL, ADD EDI,4, step/jl; EAX=1; RET 0xc.
typedef int32_t (__attribute__((thiscall)) *PalRamp_t)(void *, int32_t, const uint32_t *, uint8_t *);
RE_SELFTEST(0x004d8980, "CWeatherParticleSystem_BuildPaletteIndexRamp", 48)
{
    uint32_t *sheet = (uint32_t *)st.buf(4, 0x14);      // 0x00475a60 reads [sheet+0xc]
    uint32_t *pal = (uint32_t *)st.buf(5, 0x300);       // 256 * 3-byte entries
    st.fill(pal, 0x300);
    sheet[3] = (uint32_t)(uintptr_t)pal;
    g_pFontAtlasHdr_5b3930 = (uint8_t *)sheet;
    int32_t count = (int32_t)st.range(0, 18) - 2;       // -2..15, out buffer 0x20 bytes
    uint32_t *colors = (uint32_t *)st.buf(0, 16 * 4);
    for (int i = 0; i < 16; i++)
        colors[i] = st.rand();
    uint8_t *out = (uint8_t *)st.buf(1, 0x20);
    st.ret(st.call<PalRamp_t>((void *)0, count, colors, out));   // always 1 (0x004d89b6)
}

// --- 0x004d82c0 SetActiveWeatherSystem ---
// ASM (pack): fastcall ECX=weatherType (MOV EDI,ECX @0x004d82d8), SUB ESP,0x40,
// plain RET. camPos = stack E-0x38/-0x34/-0x30 (only [E-0x38] and [E-0x34]
// zeroed unconditionally @0x004d82da/0x004d82cc; [E-0x30]=camPos[2] is 1998
// uninitialised when the camera arm is skipped -> pin the camera for every
// arm that feeds it to a ctor, i.e. type 1/2; the 0/3 arms never use camPos).
// old g_ActiveWeatherSystem [0x005e0a44] non-null: CALL [vtbl+0x0] PUSH 1
// (thiscall RET 4, 0x004d82ea), global = 0 (0x004d82ec/ee). Camera:
// [[0x005bde80]] non-null -> camPos[0]=[[ctr]+0x1fc], camPos[1]=[0x00589a84],
// camPos[2]=[[ctr]+0x200]. type 1 -> Mem_Alloc(0xc0ac) + rain ctor 0x004d59f0,
// type 2 -> Mem_Alloc(0xc0a0) + snow ctor 0x004d7620, both site-loaded from
// 0x005fd484/0x005fd490 (d3d/device), 0x005fdc74 (arg3 -> +0x08), 0x005fd268
// (isPalettized), 0x00558e08 (viewMat), camPos, 1.0f; alloc fail -> EAX=0
// (0x004d83bf). Result -> [0x005e0a44]. Then [0x005b7150] non-null: GetViewport
// CALL [vtbl+0x40] (0x004d83e8, vp struct at E-0x2c, dwSize 0x2c), four
// FILD qword (E-0x40/E-0x3c, high half 0) -> ws+0x10..0x1c with the STORED
// float re-used by FADD/FSUB (0x004d8436/48). Last: [0x005e0a44] again != 0 ->
// [ws+4] = ([0x005ef178]==2) ? 1 : 0.
// The weather system lives in the heap ARENA (per-side .bss reset does not
// cover it) -> ignore 0x005e0a44 + the control block, and compare only the
// non-NULLness; the ctor half is covered by its own selftests.
static uint32_t s_vpFill[4];                      // mock GetViewport output
static int32_t __attribute__((stdcall)) s_wpt_getvp(void *self, D3DVIEWPORT2_Re *vp)
{
    st_sky_put(0x70564753u);                      // "SGVp" GetViewport(+0x40)
    st_sky_put((uint32_t)(uintptr_t)self);        // the st.buf mock (same both sides)
    vp->dwX      = s_vpFill[0];
    vp->dwY      = s_vpFill[1];
    vp->dwWidth  = s_vpFill[2];
    vp->dwHeight = s_vpFill[3];
    return 0;
}
static uint32_t __attribute__((thiscall)) s_wpt_slot0(void *self, uint32_t flags)
{
    st_sky_put(0x30746F53u);                      // "Slot0" slot-0 dtor(+0x00)
    st_sky_put((uint32_t)(uintptr_t)self);
    st_sky_put(flags);                            // PUSH 0x1 @0x004d82e6
    return (uint32_t)(uintptr_t)self;             // EAX unused (XOR EAX @0x004d82ec)
}
typedef void (__attribute__((fastcall)) *SetActive_t)(int32_t);
RE_SELFTEST(0x004d82c0, "SetActiveWeatherSystem", 60)
{
    st.ignore(0x0056f920, 0x400);                 // heap control block (Q52 recipe)
    st.ignore(0x005e0a44, 4);                     // result = arena pointer
    s_sky_rec = (uint32_t *)st.buf(2, 0x100);     // slot0 3 + ctor mocks <=11 + getvp 2
    s_sky_recn = 0;
    s_cmFail = s_matSetFail = s_matHdlFail = 0;
    s_matHandleVal = st.range(0, 3) == 0 ? 0x5A5A1234u : st.rand();
    uint32_t *sheet = (uint32_t *)st.buf(4, 0x14);      // 0x00475a60 pin (ctor ramp)
    uint32_t *pal = (uint32_t *)st.buf(5, 0x300);
    st.fill(pal, 0x300);
    sheet[3] = (uint32_t)(uintptr_t)pal;
    g_pFontAtlasHdr_5b3930 = (uint8_t *)sheet;
    // ctor-site globals (0x004d8346..0x004d8370 / 0x004d838b..0x004d83b5)
    st_sky_w32(0x005fd484, (uint32_t)(uintptr_t)&s_d3dObj[0]);
    st_sky_w32(0x005fd490, (uint32_t)(uintptr_t)&s_devArg);
    int32_t wptFlag8 = (int32_t)st.range(0, 1);
    st_sky_w32(0x005fdc74, (uint32_t)wptFlag8);
    st_sky_w32(0x005fd268, st.range(0, 1));
    if (wptFlag8) {                               // ctor-fixture failure arms
        if (st.range(0, 4) == 0) s_cmFail = 0x8876u;
        else if (st.range(0, 3) == 0) s_matSetFail = 0x8877u;
        else if (st.range(0, 3) == 0) s_matHdlFail = 0x8878u;
    }
    // old active system (buf0 obj + buf1 vtl, slot-0 mock: no real Mem_Free)
    if (st.range(0, 1)) {
        uint32_t *obj = (uint32_t *)st.buf(0, 8);
        uint32_t *vt = (uint32_t *)st.buf(1, 0x20);
        st.fill(obj, 8);
        st.fill(vt, 0x20);
        vt[0] = (uint32_t)(uintptr_t)&s_wpt_slot0;
        obj[0] = (uint32_t)(uintptr_t)vt;
        st_sky_w32(0x005e0a44, (uint32_t)(uintptr_t)obj);
    }
    int32_t type = (int32_t)st.range(0, 3);
    bool ctorRun = (type == 1 || type == 2);
    // camera: ctrl(buf3+0x00) -> inner(buf3+0x20, reads +0x1fc/+0x200: the
    // c4 lesson, the buffer must cover 0x204). Always pinned for ctor arms.
    if (ctorRun || st.range(0, 1)) {
        uint8_t *cmb = (uint8_t *)st.buf(3, 0x20 + 0x204);
        st.fill(cmb, 0x20 + 0x204);
        *(uint32_t *)(cmb + 0x00) = (uint32_t)(uintptr_t)(cmb + 0x20);
        float *ip = (float *)(cmb + 0x20);
        ip[0x1fc / 4] = (float)((int32_t)st.range(0, 400) - 200);
        ip[0x200 / 4] = (float)((int32_t)st.range(0, 400) - 200);
        st_sky_w32(0x005bde80, (uint32_t)(uintptr_t)cmb);
    }
    st_sky_wf(0x00589a84, (float)((int32_t)st.range(0, 400) - 200));  // camPos[1]
    // GetViewport mock: obj at buf6+0, vtl at buf6+0x10, slot +0x40 = idx 16
    if (st.range(0, 1)) {
        uint8_t *vm = (uint8_t *)st.buf(6, 0x10 + 0x60);
        st.fill(vm, 0x10 + 0x60);
        *(uint32_t *)(vm + 0x10 + 0x40) = (uint32_t)(uintptr_t)&s_wpt_getvp;
        *(uint32_t *)(vm + 0x00) = (uint32_t)(uintptr_t)(vm + 0x10);
        st_sky_w32(0x005b7150, (uint32_t)(uintptr_t)vm);
        for (int i = 0; i < 4; i++)
            s_vpFill[i] = st.range(0, 0xfffff);
    }
    st_sky_w32(0x005ef178, st.range(0, 3));       // g_WeatherDetailLevel (==2 gate)
    st.call<SetActive_t>(type);
    st.ret(st_sky_r32(0x005e0a44) != 0);          // 0 for type 0/3, ptr else (value ignored)
    st.ret(s_sky_recn);
}
