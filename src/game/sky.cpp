// Stratosphere rebuild - Milestone I14, M028_reply.txt (chunk 1 = 12/25, session
// 36: fog-buffer trio + terrain fog-colour walk + vertex reset + rain helpers;
// chunk 2 = 24/25, session 37 2026-10-28: rain particle init, palette/sky-palette/
// clear-colour/world-load/horizon-fill, CSnowWeatherSystem + base dtors; chunk 3 =
// 25/25, session 38 2026-10-28: SetActiveWeatherSystem 0x004d82c0 closes M028).
//
// Status: asm-checked (every body re-read against decomp/strat_all.asm / fnctx.py
// output in the session that added it); builds, not run in game.
//
// The execute-buffer opcodes written below are the D3D5 command-stream encoding:
//   D3DOP_PROCESSVERTICES header: [opcode byte 8][? byte 8][count WORD];
//   state change = {DWORD state, DWORD value} pairs; terminator [0x0b,0,0].
// Render states: 0x1c = D3DRENDERSTATE_FOGENABLE, 0x23 = FOGTABLEMODE,
// 0x26 = FOGDENSITY, 0x24 = FOGSTART, 0x25 = FOGEND, 0x22 = FOGCOLOR.
// The device vtable slots at +0x4c/+0x50 bracket Execute (BeginScene/EndScene in
// the D3D5 device; NOT re-verified by name here - only the raw offsets and the
// `== 0` test before Execute are in the asm at 0x004d5344..0x004d5390).
#include <string.h>
#include <stdint.h>
#include <math.h>   // sqrtf/fabsf in CSkyAndHorizonRenderer_RenderSkyAndHorizonFill
#include "sky.h"
#include "strat.h"
#include "x87.h"   // ld + x87_ftol for the 0x004d6230/0x004d6290 depth buckets (T3 fix);
                   // static inline only - no codegen effect on the earlier I14 bodies.

// scenevis.h types the +0x08 vtable slot as `void *Release` (never called in
// session 27's code), so call it through an explicit cast: IUnknown Release,
// stdcall self, matching bufVtbl[2] in this chunk's asm (e.g. 0x004d52c0).
typedef uint32_t(__stdcall *ExecBufReleaseFn)(IDirect3DExecuteBufferRaw *self);

// ----------------------------------------------------------------------------
// 0x004d5200 __thiscall(CFogTableManager *self, void *arg0, void *d3dDevice,
// void *d3dViewport), RET 0xc. Build + (if fog mode 1/2 hw path or mode 2)
// execute a fog render-state buffer; software path then delegates to 0x004d5460.
void __attribute__((thiscall)) CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer(CFogTableManager *self, void *arg0, void *d3dDevice, void *d3dViewport) {
    int32_t mode = self->fogMode;
    uint32_t fogEnable = 1;
    if (mode != 1) {
        fogEnable = 0;
        if (mode == 2) {
            fogEnable = 1;
        }
    }
    uint32_t fogTableMode = fogEnable ? 3u : 0u;
    uint32_t fogColor;
    if (mode == 2) {
        fogColor = (self->isHardwareFog != 0) ? 0x00c0c0c0u : 0x00ffffffu;
    } else {
        fogColor = 0;
    }

    uint32_t bufSize = ((self->isHardwareFog != 0) ? 0x28u : 0u) + 0x10u;
    IDirect3DExecuteBufferRaw *execBuf = NULL;
    D3DExecuteBufferDescRaw desc;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = 1;
    desc.dwBufferSize = bufSize;

    int32_t hr = ((IDirect3DDeviceRaw *)d3dDevice)->vtable->CreateExecuteBuffer(
        (IDirect3DDeviceRaw *)d3dDevice, &desc, (IDirect3DExecuteBufferRaw **)&execBuf, NULL);
    if (hr != 0) {
        return;
    }

    hr = execBuf->vtable->Lock(execBuf, &desc);
    if (hr != 0) {
        ((ExecBufReleaseFn)execBuf->vtable->Release)(execBuf);
        return;
    }

    memset(desc.lpData, 0, bufSize);
    uint8_t *ptr = (uint8_t *)desc.lpData;
    uint8_t *startPtr = ptr;
    int32_t shouldExecute;

    if (self->isHardwareFog != 0) {
        float fogStart = (float)((double)self->fogEnd * g_Double_0053d350); // FMUL qword ptr [0x53d350] @0x004d52fc
        float fogDensity = 1.0f;
        float fogEnd = self->fogEnd;
        uint32_t fogDensityBits;
        uint32_t fogStartBits;
        uint32_t fogEndBits;
        memcpy(&fogDensityBits, &fogDensity, sizeof(uint32_t));
        memcpy(&fogStartBits, &fogStart, sizeof(uint32_t));
        memcpy(&fogEndBits, &fogEnd, sizeof(uint32_t));

        ptr[0] = 8;
        ptr[1] = 8;
        *(uint16_t *)(ptr + 2) = 6;                       // 6 state changes
        ptr += 4;

        *(uint32_t *)(ptr + 0) = 0x1c;
        *(uint32_t *)(ptr + 4) = fogEnable;
        ptr += 8;

        *(uint32_t *)(ptr + 0) = 0x23;
        *(uint32_t *)(ptr + 4) = fogTableMode;
        ptr += 8;

        *(uint32_t *)(ptr + 0) = 0x26;
        *(uint32_t *)(ptr + 4) = fogDensityBits;
        ptr += 8;

        *(uint32_t *)(ptr + 0) = 0x24;
        *(uint32_t *)(ptr + 4) = fogStartBits;
        ptr += 8;

        *(uint32_t *)(ptr + 0) = 0x25;
        *(uint32_t *)(ptr + 4) = fogEndBits;
        ptr += 8;

        *(uint32_t *)(ptr + 0) = 0x22;
        *(uint32_t *)(ptr + 4) = fogColor;
        ptr += 8;

        shouldExecute = 1;
    } else {
        ptr[0] = 8;
        ptr[1] = 8;
        *(uint16_t *)(ptr + 2) = 1;                       // 1 state change
        ptr += 4;

        *(uint32_t *)(ptr + 0) = 0x22;
        *(uint32_t *)(ptr + 4) = fogColor;
        ptr += 8;

        shouldExecute = (self->fogMode == 2) ? 1 : 0;
    }

    ptr[0] = 0x0b;                                        // D3DOP_STOP
    ptr[1] = 0;
    *(uint16_t *)(ptr + 2) = 0;

    execBuf->vtable->Unlock(execBuf);

    D3DExecuteDataRaw execData;
    memset(&execData, 0, sizeof(execData));
    execData.dwSize = sizeof(execData);
    execData.dwInstructionOffset = 0;
    execData.dwInstructionLength = (uint32_t)(ptr - startPtr) + 4;

    execBuf->vtable->SetExecuteData(execBuf, &execData);

    if (shouldExecute) {
        // asm: CALL [EDX+0x4c], TEST EAX,EAX, JNE skip -> Execute -> [EDX+0x50]
        IDirect3DDeviceRaw *dev = (IDirect3DDeviceRaw *)d3dDevice;
        void **vt = (void **)dev->vtable;
        if (((int32_t (__stdcall *)(void *))vt[19])(dev) == 0) { // +0x4c (BeginScene?) unverified name
            dev->vtable->Execute(dev, execBuf, d3dViewport, 2);  // +0x20, dwFlags=2 (D3DEXECUTEFLAG_RUNONCE)
            ((int32_t (__stdcall *)(void *))vt[20])(dev);        // +0x50 (EndScene?) unverified name
        }
    }

    ((ExecBufReleaseFn)execBuf->vtable->Release)(execBuf);

    if (self->isHardwareFog == 0) {
        CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers(self, arg0, d3dDevice, d3dViewport);
    }
}
RE_REPLACE_SIG(0x004d5200, CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer, "sky", "83ec605355");

// ----------------------------------------------------------------------------
// 0x004d5460 __thiscall(same args), RET 0xc. Release + (mode == 2) rebuild the
// paired software-fog FOGENABLE=1 / FOGENABLE=0 buffers into +0x34/+0x38.
void __attribute__((thiscall)) CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers(CFogTableManager *self, void *arg0, void *d3dDevice, void *d3dViewport) {
    (void)arg0;
    (void)d3dViewport;

    if (self->execBufEnable != NULL) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufEnable);
        self->execBufEnable = NULL;
    }
    if (self->execBufDisable != NULL) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufDisable);
        self->execBufDisable = NULL;
    }

    if (self->fogMode != 2) {
        return;
    }

    D3DExecuteBufferDescRaw desc;
    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = 1;
    desc.dwBufferSize = 0x10;

    if (((IDirect3DDeviceRaw *)d3dDevice)->vtable->CreateExecuteBuffer(
            (IDirect3DDeviceRaw *)d3dDevice, &desc,
            (IDirect3DExecuteBufferRaw **)&self->execBufEnable, NULL) != 0) {
        return;
    }

    if (((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->Lock(
            (IDirect3DExecuteBufferRaw *)self->execBufEnable, &desc) != 0) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufEnable);
        self->execBufEnable = NULL;
        return;
    }

    uint32_t *words = (uint32_t *)desc.lpData;
    words[0] = 0;
    words[1] = 0;
    words[2] = 0;
    words[3] = 0;

    uint32_t enableVal = (self->fogMode == 1 || self->fogMode == 2) ? 1u : 0u;
    uint8_t *ptr = (uint8_t *)desc.lpData;
    uint8_t *startPtr = ptr;
    ptr[0] = 8;
    ptr[1] = 8;
    *(uint16_t *)(ptr + 2) = 1;
    ptr += 4;
    *(uint32_t *)(ptr + 0) = 0x1c;                        // D3DRENDERSTATE_FOGENABLE
    *(uint32_t *)(ptr + 4) = enableVal;
    ptr += 8;
    ptr[0] = 0x0b;
    ptr[1] = 0;
    *(uint16_t *)(ptr + 2) = 0;

    ((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->Unlock((IDirect3DExecuteBufferRaw *)self->execBufEnable);

    D3DExecuteDataRaw execData;
    memset(&execData, 0, sizeof(execData));
    execData.dwSize = sizeof(execData);
    execData.dwInstructionOffset = 0;
    execData.dwInstructionLength = (uint32_t)(ptr - startPtr) + 4;
    ((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->SetExecuteData((IDirect3DExecuteBufferRaw *)self->execBufEnable, &execData);

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = 1;
    desc.dwBufferSize = 0x10;

    if (((IDirect3DDeviceRaw *)d3dDevice)->vtable->CreateExecuteBuffer(
            (IDirect3DDeviceRaw *)d3dDevice, &desc,
            (IDirect3DExecuteBufferRaw **)&self->execBufDisable, NULL) != 0) {
        return;
    }

    if (((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->Lock(
            (IDirect3DExecuteBufferRaw *)self->execBufDisable, &desc) != 0) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufDisable);
        self->execBufDisable = NULL;
        return;
    }

    words = (uint32_t *)desc.lpData;
    words[0] = 0;
    words[1] = 0;
    words[2] = 0;
    words[3] = 0;

    ptr = (uint8_t *)desc.lpData;
    startPtr = ptr;
    ptr[0] = 8;
    ptr[1] = 8;
    *(uint16_t *)(ptr + 2) = 1;
    ptr += 4;
    *(uint32_t *)(ptr + 0) = 0x1c;
    *(uint32_t *)(ptr + 4) = 0;                           // disable buffer: FOGENABLE off
    ptr += 8;
    ptr[0] = 0x0b;
    ptr[1] = 0;
    *(uint16_t *)(ptr + 2) = 0;

    ((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->Unlock((IDirect3DExecuteBufferRaw *)self->execBufDisable);

    memset(&execData, 0, sizeof(execData));
    execData.dwSize = sizeof(execData);
    execData.dwInstructionOffset = 0;
    execData.dwInstructionLength = (uint32_t)(ptr - startPtr) + 4;
    ((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->SetExecuteData((IDirect3DExecuteBufferRaw *)self->execBufDisable, &execData);
}
RE_REPLACE_SIG(0x004d5460, CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers, "sky", "83ec485355");

// ----------------------------------------------------------------------------
// 0x004d56a0 __thiscall(CFogTableManager *self), RET 0. Release both fog buffers.
void __attribute__((thiscall)) CFogAndSkyRenderer_ReleaseSoftwareFogBuffers(CFogTableManager *self) {
    if (self->execBufEnable != NULL) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufEnable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufEnable);
        self->execBufEnable = NULL;
    }
    if (self->execBufDisable != NULL) {
        ((ExecBufReleaseFn)((IDirect3DExecuteBufferRaw *)self->execBufDisable)->vtable->Release)((IDirect3DExecuteBufferRaw *)self->execBufDisable);
        self->execBufDisable = NULL;
    }
}
RE_REPLACE_SIG(0x004d56a0, CFogAndSkyRenderer_ReleaseSoftwareFogBuffers, "sky", "568bf18b46");

// ----------------------------------------------------------------------------
// 0x004d56d0 __stdcall(TerrainContainer *terrain), RET 0x4. For every tile
// submesh, Lock its execute buffer and clear specular (and diffuse when the
// submesh is unlit) through CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse's
// loop inlined here (0x004d577e..0x004d57f0; the CALL of 0x004d5810 is from
// elsewhere - this function open-codes the same walk on locked data).
int32_t __stdcall CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices(TerrainContainer *terrain) {
    TerrainGrid *grid = terrain->grid;
    if (grid != NULL && (int32_t)grid->width * (int32_t)grid->height > 0) {
        int32_t tileIdx = 0;
        do {
            int32_t subIdx = 0;
            if (grid->tileSubCounts[tileIdx] > 0) {
                do {
                    TerrainTileSubMesh *subMesh = &grid->tileSubMeshes[tileIdx][subIdx];
                    void *execBuf;
                    if (subMesh->magic == 0x12345678u) {
                        execBuf = subMesh->execBuf;
                    } else {
                        if (subMesh->execBuf != NULL) {
                            // "Attempted to access an invalid execute buffer pointer" @0x005588bc
                            Stratosphere_FatalErrorBox(kStrInvalidExecBufPtr);
                        }
                        execBuf = NULL;
                    }

                    if (execBuf != NULL) {
                        D3DExecuteBufferDescRaw desc;
                        desc.dwSize = sizeof(desc);       // asm: no memset here; only
                        desc.dwFlags = 0;                 // +0x00 and +0x04 are written
                        TerrainTileSubMesh *curSub = &grid->tileSubMeshes[tileIdx][subIdx];
                        int32_t resetDiffuse = (curSub->isLit == 0) ? 1 : 0;
                        int32_t vtxCount = curSub->vertexCount;
                        int32_t vtxOffset = curSub->vertexByteOffset;

                        if (((IDirect3DExecuteBufferRaw *)execBuf)->vtable->Lock(
                                (IDirect3DExecuteBufferRaw *)execBuf, &desc) == 0) {
                            if (vtxCount > 0) {
                                uint32_t *colorPtr = (uint32_t *)((uint8_t *)desc.lpData + vtxOffset + 0x10);
                                int32_t rem = vtxCount;
                                do {
                                    colorPtr[1] = 0;
                                    if (resetDiffuse != 0) {
                                        colorPtr[0] = 0xffffffffu;
                                    }
                                    colorPtr += 8;       // vertex stride 0x20
                                    --rem;
                                } while (rem != 0);
                            }
                            ((IDirect3DExecuteBufferRaw *)execBuf)->vtable->Unlock((IDirect3DExecuteBufferRaw *)execBuf);
                        }
                    }
                    ++subIdx;
                } while (subIdx < grid->tileSubCounts[tileIdx]);
            }
            ++tileIdx;
        } while (tileIdx < (int32_t)grid->width * (int32_t)grid->height);
    }
    return 1;
}
RE_REPLACE_SIG(0x004d56d0, CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices, "sky", "8b44240483");

// ----------------------------------------------------------------------------
// 0x004d5810 __stdcall(void *vertices, int32_t count, int32_t resetDiffuse), RET 0xc.
int32_t __stdcall CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse(void *vertices, int32_t count, int32_t resetDiffuse) {
    if (count > 0) {
        uint32_t *colorPtr = (uint32_t *)((uint8_t *)vertices + 0x10);
        do {
            colorPtr[1] = 0;
            if (resetDiffuse != 0) {
                colorPtr[0] = 0xffffffffu;
            }
            colorPtr += 8;
            --count;
        } while (count != 0);
    }
    return 1;
}
RE_REPLACE_SIG(0x004d5810, CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse, "sky", "8b4c240856");

// ----------------------------------------------------------------------------
// 0x004d59f0 __thiscall(CRainWeatherSystem *self, ... 7 stack args), RET 0x1c.
// Base ctor, rain vtable 0x53d380, density -> streak vertex count (density *
// g_Float_0053d370, *2, clamped to 0x600 after being STORED - the clamp keeps
// the stored value, 1998 order preserved), wind-scaled streak offset, physics,
// material, ramps, then particle init at 0x004d6340 (not rebuilt in this chunk).
CRainWeatherSystem *__attribute__((thiscall)) CRainWeatherSystem_Ctor(CRainWeatherSystem *self, void *d3d, void *d3dDevice, int32_t isSoftware, int32_t isPalettized, void *viewMat, const float *camPos, float density) {
    CWeatherParticleSystem_Ctor(self, isSoftware, isPalettized);
    self->vtable = g_Vtable_RainWeather;
    if (CWeatherParticleSystem_SetParticleDensity(self, density) != 0) {
        // FLD [ESI+0x20] 004d5a1f + FMUL dword [0x0053d370] 004d5a22 -> CALL ftol
        // 004d5a28: the product is truncated from the 80-bit register, no FSTP in
        // between (same form as the snow ctor's g_Float_0053d3e0 site).
        int32_t count = x87_ftol((ld)self->density * (ld)g_Float_0053d370) << 1;
        self->activeVertexCount = count;                 // store first, then clamp
        if ((uint32_t)count > 0x600u) {                  // JBE/CMP 0x600 unsigned
            self->activeVertexCount = 0x600;
        }
    }

    float windVec[2];
    windVec[1] = camPos[2];
    windVec[0] = camPos[0];
    WindGrid_SampleAtWorldXZ(windVec, windVec[0], windVec[1]); // thiscall ECX=out, RET 8

    self->streakOffsetY = -1.0f;                         // MOV [ESI+0xc0a4],0xbf800000 first
    // 004d5a66..004d5a84 / 004d5a8a..004d5a97: FLD windComp, FMUL dword [ESI+0x44],
    // FMUL dword [0x0053d368], one FSTP dword - the chain stays 80-bit and rounds
    // once on the store, so make both multipliers explicit (ld) with one float cast.
    self->streakOffsetX = (float)((ld)windVec[0] * (ld)self->windScale * (ld)g_Float_0053d368);
    self->streakOffsetZ = (float)((ld)windVec[1] * (ld)self->windScale * (ld)g_Float_0053d368);

    CWeatherParticleSystem_InitDefaultPhysicsParams(self, 80.0f); // rain 80.0 (snow 65.0, chunk 2)
    CWeatherParticleSystem_CreateD3DMaterial(self, d3d, d3dDevice, 0x10);
    CWeatherParticleSystem_BuildPackedColorRamp(self, 8, 0xc0acacacu, 0x205a5a5au, self->colorRampARGB);
    CWeatherParticleSystem_BuildPaletteIndexRamp(self, 8, self->colorRampARGB, self->paletteRamp);
    CRainWeatherSystem_InitializeParticles(self, viewMat, camPos); // 0x004d6340, rebuilt in chunk 2 (session 37)
    return self;
}
RE_REPLACE_SIG(0x004d59f0, CRainWeatherSystem_Ctor, "sky", "8b44241083");

// ----------------------------------------------------------------------------
// 0x004d5b00 __thiscall(CRainWeatherSystem *self, uint32_t flags), RET 4.
// Scalar deleting dtor (the vtable slot-0 entry; no caller does `CALL [X]` on it
// that was found this session - sky_map.md §2 puts it at vtable 0x53d380 slot 0).
CRainWeatherSystem *__attribute__((thiscall)) CRainWeatherSystem_ScalarDeletingDtor(CRainWeatherSystem *self, uint32_t flags) {
    self->vtable = g_Vtable_RainWeather;                 // MOV [ESI],0x53d380 before base dtor
    CWeatherParticleSystem_Dtor(self);
    if ((flags & 1u) != 0) {
        Mem_Free(self);
    }
    return self;
}
RE_REPLACE_SIG(0x004d5b00, CRainWeatherSystem_ScalarDeletingDtor, "sky", "568bf1c706");

// 0x004d5b30 rain vtable 0x0053d380 slot 1 (+0x04): SetParticleDensity override
// (142l-6 gap LAB; asm read IN FULL this session, decomp/strat_all.asm 276271-276292).
// PUSH density / CALL 0x004d8480 (004d5b37-38, base rebuilt -> direct call); 0 -> RET 0x4
// with EAX=0 (004d5b3d-42). Else FLD dword [ESI+0x20] 004d5b45 + FMUL dword [0x0053d370]
// 004d5b48 -> CALL 0x005283d0 ftol 004d5b4e, SHL EAX,1 004d5b53, STORE +0xc09c at
// 004d5b5a (before the JBE) then CMP 0x600 / JBE 004d5b60 with the clamp store at
// 004d5b62 - the same "store first, clamp after, unsigned" shape as the rain ctor's
// 0x004d5a1f site rebuilt above. Always returns 1 after the count path. RET 4.
int32_t __attribute__((thiscall)) CRainWeatherSystem_SetParticleDensity(CRainWeatherSystem *self, float density) {
    if (CWeatherParticleSystem_SetParticleDensity(self, density) == 0)
        return 0;                                                     // 004d5b3d TEST EAX / 7504
    int32_t count = x87_ftol((ld)self->density * (ld)g_Float_0053d370) << 1; // 004d5b45..53
    self->activeVertexCount = count;                                  // MOV [ESI+0xc09c] @004d5b5a
    if ((uint32_t)count > 0x600u)                                     // CMP EAX,0x600 / JBE @004d5b55/60
        self->activeVertexCount = 0x600;                              // 004d5b62
    return 1;                                                         // 004d5b6c
}
RE_REPLACE_SIG(0x004d5b30, CRainWeatherSystem_SetParticleDensity, "sky", "8b44240456");

// 0x004d5b80 rain vtable slot 2 (+0x08): enabled-gated forward to the rebuilt
// CRainWeatherSystem_InitializeParticles 0x004d6340 (asm 276294-276308, read IN
// FULL this session). [ECX+4] == 0 -> RET 0x8 with EAX = the loaded 0 (004d5b80-85,
// JZ at 004d5b85); else PUSH [ESP+0x8]/PUSH [ESP+0x4] (004d5b87-90, order kept)
// CALL 0x004d6340 (004d5b91) and RET 0x8 propagating its EAX.
int32_t __attribute__((thiscall)) CRainWeatherSystem_InitializeParticlesThunk(CRainWeatherSystem *self, void *viewMat, const float *camPos) {
    if (self->enabled == 0)
        return 0;                                                     // EAX = [ECX+4] read @004d5b80
    return CRainWeatherSystem_InitializeParticles(self, viewMat, camPos); // 004d5b91
}
RE_REPLACE_SIG(0x004d5b80, CRainWeatherSystem_InitializeParticlesThunk, "sky", "8b410485c0");

// ----------------------------------------------------------------------------
// 0x004d61a0 __thiscall(self, const float *pos, float *outVx, float *outVz), RET 0xc.
void __attribute__((thiscall)) CRainWeatherSystem_ComputeWindVelocityVector(CRainWeatherSystem *self, const float *pos, float *outVx, float *outVz) {
    float windVec[2];
    windVec[1] = pos[2];
    windVec[0] = pos[0];
    WindGrid_SampleAtWorldXZ(windVec, windVec[0], windVec[1]); // fills windVec[0..1] in place
    *outVx = windVec[0] * self->windScale;
    *outVz = windVec[1] * self->windScale;
}
RE_REPLACE_SIG(0x004d61a0, CRainWeatherSystem_ComputeWindVelocityVector, "sky", "83ec088b44");

// ----------------------------------------------------------------------------
// 0x004d61f0 __thiscall(self, float *pos, float dt, float vx, float vz), RET 0x10.
// 142-fix-4: asm 004d61f0-27 read this session - FLD vz/vx, FMUL dword dt, FADD dword
// [EAX]/[EAX+8] and FSUBR [EAX+4]: all three products (vx*dt 004d61f8, vz*dt 004d6201,
// fall*dt 004d620f) sit 80-bit in ST(n) through FXCH chains, ONE rounding per component
// at the tail FSTP dwords (004d621f/21/24). Keep the products long double: under
// -ffloat-store a float expression would round each product before the add (selftest
// 4d61f0 case 7 failed the fstore lane at buffer 1 +0x0). Read order matches the asm:
// fallSpeed at 004d61fc, pos[0]/[2]/[1] at 004d620b/215/21a, all writes after all reads.
void __attribute__((thiscall)) CRainWeatherSystem_IntegrateParticlePosition(CWeatherParticleSystem *self, float *pos, float dt, float vx, float vz) {
    ld fallSpeed = self->fallSpeed;                      // FLD [ECX+0x68] 0x004d61fc
    ld tX = (ld)vx * (ld)dt;                             // 004d61f4-f8: ST2 through 004d621d
    ld tZ = (ld)vz * (ld)dt;                             // 004d6201
    pos[0] = (float)(tX + (ld)pos[0]);                   // FADD [EAX] 004d620b, FSTP 004d621f
    pos[2] = (float)(tZ + (ld)pos[2]);                   // FADD [EAX+8] 004d6215, FSTP 004d6221
    pos[1] = (float)((ld)pos[1] - fallSpeed * (ld)dt);   // FSUBR [EAX+4] 004d621a, FSTP 004d6224
}
RE_REPLACE_SIG(0x004d61f0, CRainWeatherSystem_IntegrateParticlePosition, "sky", "d9442410d9");

// ----------------------------------------------------------------------------
// 0x004d6230 __thiscall(self, const float *camPos, WeatherVertex *vertex), RET 8.
// Depth bucket -> 8-bit palette index (0x004d6230-0x004d627e, re-read THIS session):
// x87 chain, so T3's self-test caught the old float version: __ftol (0x005283d0) is
// FISTP QWORD + return low EAX = (int32_t)(int64_t)v (x87_ftol), NOT a float->int32
// C cast (which saturates). Overflow -> INT64_MIN -> bucket 0 (readable), where the
// old code produced INT_MIN -> wild [EAX+EDI+0x94]. FST [ESP+0xc] @0x004d6248 rounds
// ONLY dx before its multiply (FMUL [ESP+0xc] 0x004d6252); dz*dz uses FMUL ST2 on the
// unrounded stack value (0x004d6258) - reproduce both.
void __attribute__((thiscall)) CRainWeatherSystem_AssignSoftwarePaletteColorByDepth(CWeatherParticleSystem *self, const float *camPos, WeatherVertex *vertex) {
    ld dx = (ld)camPos[0] - (ld)vertex->x;   // FLD [EAX] 0x004d623d, FSUB [ESI] 0x004d623f
    ld dz = (ld)camPos[2] - (ld)vertex->z;   // FLD [EAX+8] 0x004d623a, FSUB [ESI+8] 0x004d6243
    volatile float dxs = (float)dx;          // FST [ESP+0xc] 0x004d6248 (volatile: plain float
                                             // local lets GCC fold the (ld)(float) round trip -
                                             // x87_spill_check counted 0 m32 spills here, M140i-11)
    ld dist = dz * dz + dx * (ld)dxs;        // FMUL [ESP+0xc]/FMUL ST2/FADDP 0x004d6252-0x004d625a
    int32_t bucket = x87_ftol(dist * (ld)self->depthBucketScale); // FMUL [EDI+0x6c] 0x004d625c + CALL 0x005283d0
    if (bucket >= 8)                         // CMP EAX,8 / JL 0x004d6264-0x004d626b: SIGNED, negative buckets pass
        bucket = 7;
    vertex->color = (uint32_t)self->paletteRamp[bucket]; // MOV CL zero-ext (XOR ECX,ECX 0x004d6270) -> MOV [ESI+0x10] 0x004d627a
}
RE_REPLACE_SIG(0x004d6230, CRainWeatherSystem_AssignSoftwarePaletteColorByDepth, "sky", "8b44240456");

// ----------------------------------------------------------------------------
// 0x004d6290 __thiscall(self, const float *camPos, const float *particlePos), RET 8.
// Same x87 depth model as 0x004d6230 (asm 0x004d6290-0x004d62cc, re-read THIS
// session): dx*dx via the FST-rounded copy (FST [ESP+4] 0x004d62a6, FMUL [ESP+4]
// 0x004d62ae), dz*dz unrounded (FMUL ST2 0x004d62b4), * [ECX+0x6c] (0x004d62b8),
// x87_ftol (CALL 0x005283d0), signed CMP 8 clamp (0x004d62c0-0x004d62c7); the
// clamp result IS the return value.
int32_t __attribute__((thiscall)) CRainWeatherSystem_GetDepthColorBucketIndex(CWeatherParticleSystem *self, const float *camPos, const float *particlePos) {
    ld dx = (ld)camPos[0] - (ld)particlePos[0]; // FLD [EAX] 0x004d6297, FSUB [EAX] 0x004d629d
    ld dz = (ld)camPos[2] - (ld)particlePos[2]; // FLD [EAX+8] 0x004d6294, FSUB [EAX+8] 0x004d62a1
    volatile float dxs = (float)dx;             // FST [ESP+4] 0x004d62a6 (volatile: see 0x004d6230, M140i-11)
    ld dist = dz * dz + dx * (ld)dxs;           // 0x004d62ae-0x004d62b6
    int32_t bucket = x87_ftol(dist * (ld)self->depthBucketScale);
    if (bucket >= 8)                            // negative values pass through (JL signed)
        bucket = 7;
    return bucket;
}
RE_REPLACE_SIG(0x004d6290, CRainWeatherSystem_GetDepthColorBucketIndex, "sky", "8b442404d9");

// ----------------------------------------------------------------------------
// 0x004d62d0 __thiscall(CRainWeatherSystem *self, const RainStreak *streak), RET 4.
// Project both endpoints by the global view-proj matrix and draw one software
// line when both z > 0. NOTE the 1998 quirk not reproduced: the original left the
// stale upper bytes of EDX (a previous LEA of streak+0x20) in the pushed colour
// dword (0x004d6315 only sets DL = v0.color); here the colour dword push is the
// clean zero-extended byte. M144-12 callee check (asm read THIS session; slot
// targets stored by GraphicsEngine_Init at 0x0047144b/0x0047152e): the written
// pixel never uses the upper bits - 0x00475710 writes bytes via
// `MOV DL,byte ptr [ESP+0x24]` (0x004757ce) / `MOV AL,byte` (0x0047581e), and
// 0x00475850 indexes palette[word] from the slot AND 0xff (0x004758ef-f3:
// `MOV EBP,[ESP+0x24]`, `AND EBP,0xff`); with the 4 register PUSHes done,
// current [ESP+0x24] = entry [ESP+0x14] = the colour slot. The other wide
// stack read in each (`CMP DX,word ptr [ESP+0x14]`, 0x00475780 / 0x004758c0)
// addresses entry [ESP+4] = the first argument pushed (a projection value),
// not the colour. Stale bits 8..31 of the pushed colour are provably unused
// by both variants - the colour part of the M136y "runtime A/B watch" is
// closed by this check.
void __attribute__((thiscall)) CRainWeatherSystem_DrawSoftwareRainStreak(CRainWeatherSystem *self, const RainStreak *streak) {
    (void)self;                                          // ECX unused in the body
    ScreenPoint3i pt1;
    ScreenPoint3i pt2;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, &streak->v0, &pt1, g_ViewportParams); // fastcall ECX=matrix EDX=point
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, &streak->v1, &pt2, g_ViewportParams);
    if (pt1.z > 0 && pt2.z > 0) {
        (*g_pDrawSoftwareLineFn)(pt1.x, pt1.y, pt1.z, pt2.x, pt2.y, pt2.z, (uint8_t)streak->v0.color, g_SoftwareRenderCtx);
    }
}
RE_REPLACE_SIG(0x004d62d0, CRainWeatherSystem_DrawSoftwareRainStreak, "sky", "83ec188d44");

// ============================================================================
// Chunk 2 (session 37, 2026-10-28): 0x004d6340..0x004d8280 (12 fns). Every body
// re-read against decomp/strat_all.asm via fnctx.py THIS session; the STEP 3
// table claims in decomp/aistudio_chunks/rebuild_replies/M028_reply.txt are
// hypotheses that were checked. Two accepted-reply risks, flagged for the
// runtime A/B (docs/handoff): the x87 combination ORDER inside
// RenderSkyAndHorizonFill (0x004d70c0, num/den float sums; only the FCHS at
// 0x004d7301 re-matched this session) and the stale-ECX-upper colour push in
// DrawSoftwareSnowPoint (same known 1998 quirk class as 0x004d62d0 above).
// ----------------------------------------------------------------------------
// 0x004d6340 __thiscall(self, void *viewMat, const float *camPos), RET 8.
// Zeroes the 0x3000-dword vertex array (STOS @0x004d6350 region), then 0x300
// 0x40-byte streaks: random angle (IDIV 0x168 -> %360), LUT radius, y between
// floorY..+ceilingHeight, v1 = v0 + streak offset, then a depth bucket
// (ftol((dx^2+dz^2)*+0x6c), CMP 8 JL keep else 7) picks colorRampARGB (when
// +0x08 != 0, @0x004d641c) or paletteRamp; v1.color copied twice
// (0x004d63e4 before, 0x004d6488 after) - redundant copy kept. viewMat unused.
int32_t __attribute__((thiscall)) CRainWeatherSystem_InitializeParticles(CRainWeatherSystem *self, void *viewMat, const float *camPos) {
    (void)viewMat;
    memset(self->vertices, 0, sizeof(self->vertices));
    RainStreak *streaks = (RainStreak *)self->vertices;
    for (int32_t i = 0; i < 0x300; ++i) {
        RainStreak *s = &streaks[i];
        int32_t angleIdx = Crt_Rand() % 360;
        int32_t rRand = Crt_Rand() & 0x7ff;
        // FILD rRand, FMUL float [0x00567b1c], FMUL float [EBX+0x48], FSTP dword
        // [ESP+0x20] @0x004d639f: ONE float rounding here, and this slot is RELOADED twice
        // (FMUL [ESP+0x20] @0x004d63a3, FLD [ESP+0x20] @0x004d63b1) - volatile forces that
        // store+reload under -fexcess-precision=fast (F5/A969a).
        // 142-fix-4: the two products sit 80-bit in ST(0) until that FSTP (FXCH pairs at
        // 004d6398/9a do not spill), so the chain is long double: under -ffloat-store a
        // float-typed chain would round rRand*g before the *spawnRadius.
        volatile float radius = (float)((ld)(ld)rRand * (ld)g_Float_00567b1c * (ld)self->spawnRadius);
        // FLD LUT dword 004d637e (x) / FMUL dword radius-slot 004d63a3 / FADD dword [EDI]
        // 004d63a7 / one FSTP: product and sum stay 80-bit.
        s->v0.x = (float)((ld)g_SinCosLUT_5e0a50[angleIdx].cosVal * (ld)radius + (ld)camPos[0]);

        int32_t yRand = Crt_Rand() & 0x7ff;
        // FILD/FMUL/FMUL dword [EBX+0x5c]/FADD dword [EBX+0x58] 004d63be-004d63cf, NO
        // FSTP in between (the slot at [ESP+0x20] holds `radius`, untouched here): all
        // 80-bit until the single FSTP [ESI] @0x004d63d2.
        s->v0.y = (float)((ld)(ld)yRand * (ld)g_Float_00567b1c * (ld)self->ceilingHeight + (ld)self->floorY);
        // FLD radius-slot 004d63b1 (the rounded float), FMUL dword LUT 004d63d4, FADD
        // dword [EDI+8] 004d63db, FSTP @0x004d63de: 80-bit chain.
        s->v0.z = (float)((ld)radius * (ld)g_SinCosLUT_5e0a50[angleIdx].sinVal + (ld)camPos[2]);

        s->v1.color = s->v0.color;                       // MOV @0x004d63e4 (value still 0 from the memset)
        // The asm RELOADS the stored 32-bit v0 (FLD [ESI-4] @0x004d63e7, FLD [ESI] @0x004d63f3,
        // FLD [ESI+4] @0x004d63fe); without the volatile reads GCC reused the unrounded 80-bit
        // register and v1 differed in the last bit (plan step 4 render hash, campaign:1 frame 1:
        // 5 rain streaks of 768, v1.y one ulp off).
        s->v1.x = *(volatile float *)&s->v0.x + self->streakOffsetX;
        s->v1.y = *(volatile float *)&s->v0.y + self->streakOffsetY;
        s->v1.z = *(volatile float *)&s->v0.z + self->streakOffsetZ;

        // Depth term, 0x004d640a..0x004d6435 (identical in both colour branches):
        // dx and dz stay 80-bit on the FPU stack (FSUB pairs, FXCH at 0x004d6417 leaves
        // ST0 = dx, ST1 = dz). dz is multiplied as 80-bit dz*dz (FLD ST1 @0x004d6424,
        // FMUL ST2 @0x004d642e), while dx is multiplied by its 32-bit rounded copy
        // (FST dword [ESP+0x20] @0x004d6420, FMUL [ESP+0x20] @0x004d6428), summed 80-bit
        // (FADDP @0x004d6430), scaled by float [EBX+0x6c] and converted by the CRT __ftol
        // CALL 0x005283d0 @0x004d6435 (x87_ftol: out-of-range gives the low dword of
        // INT64_MIN = 0, so bucket stays in range; a plain (int32_t) cast gives
        // INT32_MIN, which passes the signed `JL 8` and indexes out of bounds) (F5/A969a).
        ld dx = (ld)camPos[0] - (ld)*(volatile float *)&s->v0.x;   // FSUB dword [ESI-4] @0x004d640f (stored float)
        ld dz = (ld)camPos[2] - (ld)*(volatile float *)&s->v0.z;   // FSUB dword [ESI+4] @0x004d6414
        volatile float dxs = (float)dx;
        ld dist = dz * dz + dx * (ld)dxs;
        int32_t bucket = x87_ftol(dist * (ld)self->depthBucketScale);
        if (bucket >= 8) {                               // CMP 8 / JL keep else 7
            bucket = 7;
        }
        if (self->isHardwareD3D != 0) {                  // TEST [EBX+8] @0x004d641c
            s->v0.color = self->colorRampARGB[bucket];
        } else {
            s->v0.color = (uint32_t)self->paletteRamp[bucket];
        }
        s->v1.color = s->v0.color;                       // MOV @0x004d6488
    }
    return 1;
}
RE_REPLACE_SIG(0x004d6340, CRainWeatherSystem_InitializeParticles, "sky", "83ec085355");

// Local .rdata constants (not in src/data/globals.h; addresses read from the asm
// operands below, values confirmed 1.0f by the Ghidra read_memory 0x0053d370 dump).
#define g_One_0053d37c  RE_GLOBAL(const float, 0x0053d37c)  // FDIVR divisor @004d653e
#define g_One_0053d3ec  RE_GLOBAL(const float, 0x0053d3ec)  // FDIVR divisor @004d7f8e

// 0x004d64b0 rain vtable slot 6 (+0x18) - the hardware particle draw, reached through
// the 0x004d8530 dispatcher when self->+0x08 != 0 (142l-6 gap LAB). asm 277075-277166,
// 277200-277238 read IN FULL this session; the float lines below quote
// `python tools/scripts/x87expr.py 0x004d64b0`. arg1 = the D3D device (per the
// sky_map dispatch chain "slot 4 render dispatch (g_D3DDevice2 0x005fd490, &0x558e08,
// &0x5b7598)" in RE_NOTES ~1472 and its "Hardware render D3D shape" note: device
// vtable +0x64 = SetMaterial(materialHandle +0x28) once, +0x5c = SetRenderState
// (state,value) 5x before and 4x restoring after, +0x74 = draw LINELIST (2) of
// activeVertexCount records from the static LVERTEX array 0x005be818). arg2 unused;
// arg3 = float[16] projection matrix. The loop runs INC EBX / ADD ECX,0x20 /
// ADD EDX,0x20 @004d6532-36 BETWEEN the denominator loads and the projection
// loads, so vertex i projects into record 0x005be818+0x20i (running EDX =
// 0x005be844+0x20i, slots -0x2c..-0x1c) - exactly the array the LINELIST call
// draws. There is NO previous-vertex read (M140g-7, this session: the 142l-6
// body's pv = cur-1 was a misread of that hoisted increment; see the body note).
int32_t __attribute__((thiscall)) CRainWeatherSystem_DrawHardware(CRainWeatherSystem *self, void *device, void *arg2, const float *m) {
    (void)arg2;                                          // 0x00558e08 param never read
    void **dev = *(void ***)device;
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x19])(device, 1, self->materialHandle); // CALL [EAX+0x64] @004d64c2 (SetMaterial)
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 1, 0x0);  // +0x5c @004d64cc
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0xe, 0x0);// @004d64d6
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x13, 5); // @004d64e0
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x14, 6); // @004d64ea
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x15, 7); // @004d64f4
    if (self->activeVertexCount > 0) {                   // MOV EAX,[EDI+0xc09c] @004d64f7 / JLE tail @004d6501
        // M140g-7 (asm lines 277108-277178 THIS session): the 1998 loop hoists
        // INC EBX / ADD ECX,0x20 / ADD EDX,0x20 @004d6532-36 between the FLDs of the
        // denominator and the projections, so at every projection/store site ECX/EDX
        // already address the NEXT slot and [ECX-0x28/-0x24/-0x20] == cur->x/y/z of the
        // same vertex the denominator used (the 142l-6 body projected pv = cur-1 and
        // stored at 0x005be7f8+0x20i, one record BELOW the drawn array - the deep
        // replay of 0x004d0350 snap 1333 proved the 1998 code never writes 0x005be7f8).
        // The x87expr operand lines below quote that post-ADD ECX/EDX.
        for (int32_t i = 0; i < self->activeVertexCount; ++i) {   // reload [EDI+0xc09c], CMP EBX / JL @004d65d8-e0
            WeatherVertex *cur = &self->vertices[i];     // pre-ADD ECX = self+0xa4+0x20i; x=[-8] y=[-4] z=[0]
            uint8_t *d = (uint8_t *)(uintptr_t)0x005be844u + 0x20u * (uint32_t)i;  // MOV EDX,0x5be824 @004d650c + ADD EDX,0x20 @004d6536
            // x87expr 004d6544: [EDX-0x20] = g_0053d37c / (((([ECX-8]*[0xc] + ([ECX-4]*[0x1c])) + ([ECX]*[0x2c])) + [0x3c])
            ld denom = ((ld)cur->x * (ld)m[3] + (ld)cur->y * (ld)m[7]) + (ld)cur->z * (ld)m[11];
            denom = denom + (ld)m[15];
            ld w80 = (ld)g_One_0053d37c / denom;
            *(float *)(d - 0x20) = (float)w80;           // FST (no pop) @004d6544
            // x87expr 004d6569: ([EAX]*[ECX-0x28] + ([ECX-0x24]*[0x10]) + ([ECX-0x20]*[0x20]) + [0x30]) * w80 (FMUL ST1)
            ld px = ((ld)m[0] * (ld)cur->x + (ld)cur->y * (ld)m[4]) + (ld)cur->z * (ld)m[8];
            *(float *)(d - 0x2c) = (float)((px + (ld)m[12]) * w80);   // FSTP @004d6569; w80 discarded by FSTP ST0 @004d656c
            // x87expr 004d6593: ((([ECX-0x20]*[0x24] + ([ECX-0x24]*[0x14])) + ([ECX-0x28]*[0x4])) + [0x34]) * [EDX-0x20]
            ld py = (((ld)cur->z * (ld)m[9] + (ld)cur->y * (ld)m[5]) + (ld)cur->x * (ld)m[1]) + (ld)m[13];
            *(float *)(d - 0x28) = (float)(py * (ld)*(const float *)(d - 0x20)); // FMUL [EDX-0x20] = stored rounded w
            // x87expr 004d65bb: ((([ECX-0x20]*[0x28] + ([ECX-0x28]*[0x8])) + ([ECX-0x24]*[0x18])) + [0x38]) * [EDX-0x20]
            ld pz = (((ld)cur->z * (ld)m[10] + (ld)cur->x * (ld)m[2]) + (ld)cur->y * (ld)m[6]) + (ld)m[14];
            *(float *)(d - 0x24) = (float)(pz * (ld)*(const float *)(d - 0x20));
            // x87expr 004d65c6: [EDX-0x2c] = [EDX-0x2c]*[EDI+0x10] + [EDI+0x18]; 004d65cf likewise on -0x28
            *(float *)(d - 0x2c) = (float)((ld)*(const float *)(d - 0x2c) * (ld)self->halfWidth + (ld)self->centerX);
            *(float *)(d - 0x28) = (float)((ld)*(const float *)(d - 0x28) * (ld)self->negHalfHeight + (ld)self->centerY);
            *(uint32_t *)(d - 0x1c) = (uint32_t)cur->color; // MOV EBP,[ECX-0x18] (post-ADD = cur+8) / MOV [EDX-0x1c],EBP @004d65d2-5
        }
    }
    // tail @004d65e7: +0x74(device, 2, 3, 0x005be818, activeVertexCount, 8) LINELIST
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t, void *, uint32_t, uint32_t))dev[0x1d])(
        device, 2, 3, (void *)(uintptr_t)0x005be818u, (uint32_t)self->activeVertexCount, 8);
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x15, 1);  // @004d6606
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x13, 2);  // @004d6610
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x14, 1);  // @004d661a
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0xe, 1);   // @004d6624
    return 1;                                            // 004d6629 B8 01000000 / RET 0xc
}
RE_REPLACE_SIG(0x004d64b0, CRainWeatherSystem_DrawHardware, "sky", "53568b7424");

// ----------------------------------------------------------------------------
// 0x004d67e0 __fastcall(uint8_t r in CL, uint8_t g in DL, uint8_t b on stack),
// RET 4. Nearest system-palette entry by squared RGB distance; entry 0 primes
// bestDist and the scan 0x005fcb85..0x005fcf81 uses a strict < (JGE skips), so
// ties keep the LOWEST index. Result in AL.
uint8_t __fastcall FindClosestPaletteIndexRGB(uint8_t r, uint8_t g, uint8_t b) {
    int32_t targetR = (int32_t)r;
    int32_t targetG = (int32_t)g;
    int32_t targetB = (int32_t)b;

    int32_t dr0 = targetR - (int32_t)g_SystemPalette_5fcb80[0].r;
    int32_t dg0 = targetG - (int32_t)g_SystemPalette_5fcb80[0].g;
    int32_t db0 = targetB - (int32_t)g_SystemPalette_5fcb80[0].b;
    int32_t bestDist = dr0 * dr0 + dg0 * dg0 + db0 * db0;
    int32_t bestIdx = 0;

    for (int32_t i = 1; i < 256; ++i) {
        int32_t dr = targetR - (int32_t)g_SystemPalette_5fcb80[i].r;
        int32_t dg = targetG - (int32_t)g_SystemPalette_5fcb80[i].g;
        int32_t db = targetB - (int32_t)g_SystemPalette_5fcb80[i].b;
        int32_t dist = dr * dr + dg * dg + db * db;
        if (dist < bestDist) {
            bestDist = dist;
            bestIdx = i;
        }
    }
    return (uint8_t)bestIdx;
}
RE_REPLACE_SIG(0x004d67e0, FindClosestPaletteIndexRGB, "sky", "83ec18a180");

// ----------------------------------------------------------------------------
// 0x004d68f0 __thiscall(PaletteEntryRGBA *self = 0x005fcb80), plain RET.
// WorldId clamp (CMP 0xd / JB, plus a negative check -> 0), an identity ramp
// (r=i, g=3i, b=6i, flags=0), then resolve "<palette name>" from
// g_WorldModelDirs + wid*3 dir strings (names from g_WorldPaletteNames +
// g_SkyPaletteVariant + wid*2, ext list (const void *)0x005d49b8) via
// File_ResolveAssetPath (fastcall RET 8), VFS_Open-style
// VFS_Open(manager, path, 0x005414a4, 0x00567ae0, 0x6c),
// read through the file vtable +0x20 (thiscall, RET 0xc: push 1, 0x300, buf),
// CVirtualFile_NotifyReadCallbacks(file, nRead), copy 256 RGB with flags 0x41,
// VFS_CloseFile.
void __attribute__((thiscall)) CSkyPalette_LoadWorldSkyPalette(PaletteEntryRGBA *self) {
    if ((uint32_t)g_WorldId_544e94 > 0xdu || g_WorldId_544e94 < 0) {
        g_WorldId_544e94 = 0;
    }

    for (int32_t i = 0; i <= 0xff; ++i) {
        self[i].r = (uint8_t)i;
        self[i].g = (uint8_t)(i * 3);
        self[i].b = (uint8_t)(i * 6);
        self[i].flags = 0;
    }

    int32_t worldId = g_WorldId_544e94;
    const char *const *dirList = &g_WorldModelDirs[worldId * 3];
    const char *palName = g_WorldPaletteNames[g_SkyPaletteVariant + worldId * 2];

    uint8_t rawRgb[768];
    char resolvedPath[1024];
    File_ResolveAssetPath(resolvedPath, palName, dirList, g_ExtListBuf_5d49b8);

    void *file = VFS_Open(g_pFileManager_5eaec0, resolvedPath, g_StrModeRb_5414a4, g_SkySrcPath, 0x6c);
    if (file != NULL) {
        void **vtbl = *(void ***)file;
        int32_t bytesRead = ((int32_t (__attribute__((thiscall)) *)(void *, void *, int32_t, int32_t))vtbl[8])(file, rawRgb, 0x300, 1); // +0x20, RET 0xc
        CVirtualFile_NotifyReadCallbacks(file, bytesRead);

        for (int32_t i = 0; i < 256; ++i) {
            self[i].r = rawRgb[i * 3 + 0];
            self[i].g = rawRgb[i * 3 + 1];
            self[i].b = rawRgb[i * 3 + 2];
            self[i].flags = 0x41;
        }

        VFS_CloseFile(g_pFileManager_5eaec0, &file);
    }
}
RE_REPLACE_SIG(0x004d68f0, CSkyPalette_LoadWorldSkyPalette, "sky", "a1944e5400");

// ----------------------------------------------------------------------------
// 0x004d6a00 __cdecl, plain RET. SUB ESP,0x1c4 (the two 0xcc GetCaps descriptors
// + scratch). Zeroes + dwSize-0x64 the three DDBLTFX globals (0x005be008 ground,
// 0x005ca818 fog, 0x005d4940 = copy of fog), zeroes the nine sky-colour floats,
// fogGray = 0xff (0xc0 only if g_FogMode_005fdba0 == 2 and device1 GetCaps
// (vtable +0x10, stdcall RET 0xc) succeeds with (dwFlags&0x40) && (+0x6c&0x100)).
// Palettized path (g_IsPalettizedMode != 0): three FindClosestPaletteIndexRGB-
// style inline scans (ground, fogGray, black) with the fill index stored after
// MOVSX of the byte (sign-extended); 16-bit path: 5-5-5/5-6-5 packs depending on
// g_GreenBitMask_574ae4 == 0x7e0, signed fogGray (MOVSX), sky components * g_Float_0053d3b4
// into the nine colour globals, g_SkyClearBltFx.dwFillColor = 0. Tail: software
// renderer off -> device2 vtable +0x5c (self, 0x2b, ground fill color).
void __cdecl CSkyAndHorizonRenderer_InitializeClearAndFogColors(void) {
    g_SkyColorR_2 = 0.0f;
    memset(&g_SkyGroundBltFx, 0, sizeof(DDBLTFX_Re));
    memset(&g_SkyFogBltFx, 0, sizeof(DDBLTFX_Re));
    g_SkyColorG_2 = 0.0f;
    g_SkyColorB_2 = 0.0f;
    g_SkyColorR_1 = 0.0f;
    g_SkyColorG_1 = 0.0f;
    g_SkyColorB_1 = 0.0f;
    g_SkyColorR_3 = 0.0f;
    g_SkyColorG_3 = 0.0f;
    g_SkyColorB_3 = 0.0f;

    int32_t fogMode = g_FogMode_005fdba0;
    g_SkyFogBltFx.dwSize = sizeof(DDBLTFX_Re);
    g_SkyGroundBltFx.dwSize = sizeof(DDBLTFX_Re);
    g_SkyClearBltFx = g_SkyFogBltFx;

    uint8_t fogGray = 0xff;
    if (fogMode == 2) {
        D3DDEVICEDESC_Re hwCaps;
        D3DDEVICEDESC_Re helCaps;
        hwCaps.dwSize = sizeof(D3DDEVICEDESC_Re);
        helCaps.dwSize = sizeof(D3DDEVICEDESC_Re);
        void **dev1Vtbl = *(void ***)g_pD3DDevice_5fd48c;
        if (((int32_t (__stdcall *)(void *, D3DDEVICEDESC_Re *, D3DDEVICEDESC_Re *))dev1Vtbl[4])(g_pD3DDevice_5fd48c, &hwCaps, &helCaps) == 0) { // GetCaps +0x10
            if ((hwCaps.dwFlags & 0x40u) != 0 && (hwCaps.dpcTriCaps_dwRasterCaps & 0x100u) != 0) {
                fogGray = 0xc0;
            }
        }
    }

    uint32_t groundColorRGB = g_GroundClearColorRGB;
    uint32_t groundR = (groundColorRGB >> 16) & 0xffu;
    uint32_t groundG = (groundColorRGB >> 8) & 0xffu;
    uint32_t groundB = groundColorRGB & 0xffu;

    if (g_IsPalettizedMode != 0) {
        uint32_t skyIdx = g_SkyClearColorRaw & 0xffu;
        g_SkyClearColorRaw = skyIdx;

        // FILD of the palette r/g/b dwords (as ints) into the nine globals.
        float r = (float)g_SystemPalette_5fcb80[skyIdx].r;
        float g = (float)g_SystemPalette_5fcb80[skyIdx].g;
        float b = (float)g_SystemPalette_5fcb80[skyIdx].b;

        g_SkyColorR_2 = r;
        g_SkyColorG_2 = g;
        g_SkyColorG_3 = g;
        g_SkyColorB_1 = b;
        g_SkyColorB_3 = b;
        g_SkyColorB_2 = b;
        g_SkyColorR_1 = r;
        g_SkyColorG_1 = g;
        g_SkyColorR_3 = r;

        int32_t p0R = (int32_t)g_SystemPalette_5fcb80[0].r;
        int32_t p0G = (int32_t)g_SystemPalette_5fcb80[0].g;
        int32_t p0B = (int32_t)g_SystemPalette_5fcb80[0].b;

        int32_t bestDist = ((int32_t)groundR - p0R) * ((int32_t)groundR - p0R) +
                           ((int32_t)groundG - p0G) * ((int32_t)groundG - p0G) +
                           ((int32_t)groundB - p0B) * ((int32_t)groundB - p0B);
        int32_t bestIdx = 0;
        for (int32_t i = 1; i < 256; ++i) {
            int32_t dr = (int32_t)groundR - (int32_t)g_SystemPalette_5fcb80[i].r;
            int32_t dg = (int32_t)groundG - (int32_t)g_SystemPalette_5fcb80[i].g;
            int32_t db = (int32_t)groundB - (int32_t)g_SystemPalette_5fcb80[i].b;
            int32_t dist = dr * dr + dg * dg + db * db;
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
            }
        }
        g_SkyGroundBltFx.dwFillColor = (uint32_t)(int32_t)(int8_t)bestIdx; // MOVSX of the byte slot

        int32_t fg = (int32_t)(uint32_t)fogGray;
        bestDist = (fg - p0R) * (fg - p0R) + (fg - p0G) * (fg - p0G) + (fg - p0B) * (fg - p0B);
        bestIdx = 0;
        for (int32_t i = 1; i < 256; ++i) {
            int32_t dr = fg - (int32_t)g_SystemPalette_5fcb80[i].r;
            int32_t dg = fg - (int32_t)g_SystemPalette_5fcb80[i].g;
            int32_t db = fg - (int32_t)g_SystemPalette_5fcb80[i].b;
            int32_t dist = dr * dr + dg * dg + db * db;
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
            }
        }
        g_SkyFogBltFx.dwFillColor = (uint32_t)(int32_t)(int8_t)bestIdx;

        bestDist = p0R * p0R + p0G * p0G + p0B * p0B;
        bestIdx = 0;
        for (int32_t i = 1; i < 256; ++i) {
            int32_t pr = (int32_t)g_SystemPalette_5fcb80[i].r;
            int32_t pg = (int32_t)g_SystemPalette_5fcb80[i].g;
            int32_t pb = (int32_t)g_SystemPalette_5fcb80[i].b;
            int32_t dist = pr * pr + pg * pg + pb * pb;
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
            }
        }
        g_SkyClearBltFx.dwFillColor = (uint32_t)(int32_t)(int8_t)bestIdx;
    } else {
        uint32_t skyColor16 = g_SkyClearColorRaw & 0xffffu;
        g_SkyClearColorRaw = skyColor16;

        int32_t skyR;
        int32_t skyG;
        int32_t skyB = (int32_t)((skyColor16 & 0x1fu) << 3);
        int32_t fgSigned = (int32_t)(int8_t)fogGray;   // byte is on the stack MOVSX-ed (0xff -> -1)

        if (g_GreenBitMask_574ae4 == 0x7e0u) {                 // 5-6-5 green field
            skyR = ((int32_t)skyColor16 >> 8) & 0xf8;
            g_SkyGroundBltFx.dwFillColor = ((((groundR & 0xf8u) << 5) | (groundG & 0xfcu)) << 3) | (((int32_t)groundColorRGB >> 3) & 0x1f);
            skyG = ((int32_t)skyColor16 >> 3) & 0xfc;
            g_SkyFogBltFx.dwFillColor = (uint32_t)(((((fgSigned & 0xf8) << 5) | (fgSigned & 0xfc)) << 3) | ((fgSigned >> 3) & 0x1f));
        } else {                                        // 5-5-5 variant
            skyR = ((int32_t)skyColor16 >> 7) & 0xf8;
            g_SkyGroundBltFx.dwFillColor = ((((groundR & 0xf8u) << 5) | (groundG & 0xf8u)) << 2) | (((int32_t)groundColorRGB >> 3) & 0x1f);
            skyG = ((int32_t)skyColor16 >> 2) & 0xf8;
            int32_t fgMasked = fgSigned & 0xf8;
            g_SkyFogBltFx.dwFillColor = (uint32_t)((((fgMasked << 5) | fgMasked) << 2) | ((fgSigned >> 3) & 0x1f));
        }

        float r = (float)skyR * g_Float_0053d3b4;
        float g = (float)skyG * g_Float_0053d3b4;
        float b = (float)skyB * g_Float_0053d3b4;

        g_SkyColorR_2 = r;
        g_SkyColorG_2 = g;
        g_SkyColorR_1 = r;
        g_SkyColorG_1 = g;
        g_SkyColorR_3 = r;
        g_SkyClearBltFx.dwFillColor = 0;
        g_SkyColorB_2 = b;
        g_SkyColorG_3 = g;
        g_SkyColorB_1 = b;
        g_SkyColorB_3 = b;
    }

    if (g_IsSoftwareRenderer_5fdc74 == 0) {
        void **dev2Vtbl = *(void ***)g_pRenderContext_5fd490;
        ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev2Vtbl[23])(g_pRenderContext_5fd490, 0x2b, g_SkyGroundBltFx.dwFillColor); // vtable +0x5c
    }
}
RE_REPLACE_SIG(0x004d6a00, CSkyAndHorizonRenderer_InitializeClearAndFogColors, "sky", "81ecc40100");

// ----------------------------------------------------------------------------
// 0x004d6f80 __cdecl, plain RET. Clamp world id; fog defaults through
// CFogTableManager_SetFogParametersIfChanged (ECX = g_FogTableManager_5be600, RET 0xc:
// (g_FogMode_00566d18, -1.0f, -1.0f)); strcpy the two active dir names;
// LoadWorldModels (thiscall ECX = g_WorldModelDirs + wid*3); mission file name
// via CRT_sprintf (ADD ESP,0xc) into g_MissionFileNameBuf_5bbd60 with one of
// "single%d" @0x0054a60c (g_IsSinglePlayerCustom_574b34), "multi%d" @0x0054a604
// (g_IsMultiplayer_574b38), "mission%d" @0x0054a5f8 (strings read via Ghidra this
// session); the two Mission loaders; Mem_Alloc(0x1284) + CScriptVM_ctor ->
// g_MissionScriptVM_5bdeac (NULL on alloc failure); if !g_SkipInitialScriptSlice_574b3c the
// entry-point set + slice execute; finish with the clear/fog colour init.
// RE_SELFTEST_SKIP(0x004d6f80): the body runs the whole world-load chain as 1998
// code on both sides - LoadWorldModels 0x0045a090 and Mission_Load{Mission,AI}ScriptFile
// 0x004ba480/0x004ba830 through the file manager, then Mem_Alloc(0x1284) +
// CScriptVM_ctor and (skipFlag==0) CScriptVM_ExecuteSlice on script bytes that a
// harness without mounted .ZPR archives cannot feed deterministically; the heap VM
// pointer also lands in compared .data (g_MissionScriptVM_5bdeac). Not armable here.
void __cdecl LoadWorldEnvironmentAndInitializeAI(void) {
    if ((uint32_t)g_WorldId_544e94 > 0xdu || g_WorldId_544e94 < 0) {
        g_WorldId_544e94 = 0;
    }

    CFogTableManager_SetFogParametersIfChanged(g_FogTableManager_5be600, g_FogMode_00566d18, -1.0f, -1.0f);

    int32_t worldId = g_WorldId_544e94;
    strcpy(g_ActiveWorldDirBuf, g_WorldDirNames[worldId]);
    strcpy(g_ActiveAIScriptDirBuf, g_WorldAIScriptDirNames[worldId]);

    LoadWorldModels(&g_WorldModelDirs[worldId * 3]);

    const char *fmt;
    if (g_IsSinglePlayerCustom_574b34 != 0) {
        fmt = kStrFmtSingle;                          // "single%d"
    } else if (g_IsMultiplayer_574b38 != 0) {
        fmt = kStrFmtMulti;                           // "multi%d"
    } else {
        fmt = kStrFmtMission;                         // "mission%d"
    }
    CRT_sprintf(g_MissionFileNameBuf_5bbd60, fmt, g_MissionNumber_574b30);

    Mission_LoadMissionScriptFile(g_MissionFileNameBuf_5bbd60);
    Mission_LoadAIScriptFile(kStrFortai);

    void *vmMem = Mem_Alloc(0x1284);
    if (vmMem != NULL) {
        g_MissionScriptVM_5bdeac = CScriptVM_ctor(vmMem, 0);
    } else {
        g_MissionScriptVM_5bdeac = NULL;                     // XOR EAX,EAX branch
    }

    if (g_SkipInitialScriptSlice_574b3c == 0) {
        CScriptVM_SetEntryPoint(g_MissionScriptVM_5bdeac, 0);
        CScriptVM_ExecuteSlice(g_MissionScriptVM_5bdeac);
    }

    CSkyAndHorizonRenderer_InitializeClearAndFogColors();
}
RE_REPLACE_SIG(0x004d6f80, LoadWorldEnvironmentAndInitializeAI, "sky", "a1944e5400");

// ----------------------------------------------------------------------------
// 0x004d70c0 __cdecl, plain RET. Projects the horizon line (view direction from
// g_ViewMat_00558e10/20/30 normalised by 1.0f/sqrt(lenSq), point at
// g_HorizonDist_5be624 along it from the camera at focus+0x70; intersection of the
// y=0 plane, fabsf(|dirX| vs |dirZ| branch for the solve) and maps it through
// the g_ProjMat_* rows. |projY| > g_ClipBound_005587dc: horizon hidden, non-mode2
// returns, mode2 full-viewport ground Blt. Else split = ftol(vpH *
// (1.0f - projY/clipH) * g_Float_0053d3a8) (+4 when not mode2) and a surface
// Blt (vtable +0x14, flags 0x01000400) fills top..split with the fog/clear
// BltFx; mode2 adds a second Blt split..bottom with the ground BltFx.
// NOTE: the x87 chain below (sum order, FST dword spills + reloads, the 80-bit
// values kept on the FPU stack, FABS/FCOMPP branch) was re-derived from a
// symbolic FPU-stack replay of 0x004d70e7..0x004d7385 (session 134, F5/A969b):
// every ld/volatile-float pairing names the FST/FLD/FMUL site it mirrors.
void __cdecl CSkyAndHorizonRenderer_RenderSkyAndHorizonFill(void) {
    int32_t isMode2 = (g_HorizonFillMode == 2) ? 1 : 0;
    int32_t splitHeight;

    void *focusObj = g_pCameraController_5bde80;
    if (focusObj == NULL) {
        splitHeight = g_ViewportH;
    } else {
        const float *camPos = (const float *)((const uint8_t *)focusObj + 0x70);
        float posX = camPos[0];
        float posY = camPos[1];
        float posZ = camPos[2];

        // FLD/FMUL/FADDP order @0x004d70e7..0x004d711c: ((m10^2+m20^2)+m30^2),
        // FSQRT @0x004d7124 on the 80-bit sum, FDIVR g_Float_0053d3b8 (=1.0f) @0x004d7134.
        ld lenSq80 = ((ld)g_ViewMat_00558e10 * (ld)g_ViewMat_00558e10 +
                      (ld)g_ViewMat_00558e20 * (ld)g_ViewMat_00558e20) +
                     (ld)g_ViewMat_00558e30 * (ld)g_ViewMat_00558e30;
        ld invLen80 = (ld)g_Float_0053d3b8 / x87_fsqrt(lenSq80);
        volatile float invLenF = (float)invLen80;    // FST dword [ESP+0x8] @0x004d713a

        // dirX multiplies the UNROUNDED invLen (FXCH @0x004d7142, FMUL m10 @0x004d7144);
        // dirY/dirZ reload the rounded copy (FLD [ESP+8] @0x004d714a/0x004d715c) and
        // their only rounding is the FSTP dword [ESP+0x20] @0x004d7174 /
        // FSTP dword [ESP+0x24] @0x004d7190.
        ld dirX80 = invLen80 * (ld)g_ViewMat_00558e10;
        volatile float dirYF = (float)((ld)invLenF * (ld)g_ViewMat_00558e20);
        volatile float dirZF = (float)((ld)invLenF * (ld)g_ViewMat_00558e30);

        // X term uses dirX80 twice (FMUL ST3 @0x004d7170 dist*dirX80, FMUL ST4
        // @0x004d71aa *dirX80); Y/Z terms use the rounded slots:
        // FMUL [ESP+0x20] (slot E-0x18) @0x004d717a/0x004d71ae, [ESP+0x24] (slot E-0x14) @0x004d7196/0x004d71b4. dot grouping
        // (X+Y) @0x004d71ba FADDP ST3 then +Z @0x004d71ca.
        float dist = g_HorizonDist_5be624;
        ld dot80 = ((((ld)dist * dirX80 + (ld)posX) * dirX80 +
                     ((ld)dist * (ld)dirYF + (ld)posY) * (ld)dirYF) +
                    ((ld)dist * (ld)dirZF + (ld)posZ) * (ld)dirZF);
        volatile float dotF = (float)dot80;          // FST dword [ESP+0xc] @0x004d71d8
        volatile float negZF = -dirZF;               // FCHS @0x004d71ce, FST [ESP+8] @0x004d71de
        // cross = posY*dirX80 (FMUL ST3 @0x004d71bc) - posX*dirZF (FMUL [ESP+0x24] @0x004d71c4);
        // FSUBP @0x004d71d2 stays 80-bit, FST dword [ESP+0x10] @0x004d71e4 spills it.
        ld cross80 = (ld)posY * dirX80 - (ld)posX * (ld)dirZF;
        volatile float crossF = (float)cross80;

        // hzX80: numerator cross80*dirZF - dot80*dirX80 (FMUL [ESP+0x24] @0x004d71e8,
        // FMUL ST4 @0x004d71f2, FSUBP ST2 @0x004d71f8); denominator negZF*dirZF
        // (FMUL [ESP+0x24] @0x004d71fc) - dirX80*dirX80 (FMUL ST4 @0x004d7206),
        // FSUBP ST3 @0x004d7214, FDIVP ST2 @0x004d7218; FSTP [ESP+0x28] @0x004d721c.
        ld hzX80 = (cross80 * (ld)dirZF - dot80 * dirX80) /
                   ((ld)negZF * (ld)dirZF - dirX80 * dirX80);
        volatile float hzXF = (float)hzX80;

        // FCOMPP @0x004d7212 compares FABS(dirX80) (FABS @0x004d720a) against
        // FABS(dirZF) (FABS @0x004d7202); TEST AH,0x1 + JZ @0x004d7225: the first
        // branch (0x004d7227) runs when fabs(dirX80) < fabs(dirZF) OR unordered.
        // Branch 1 (0x004d7227..0x004d722f): (dotF - dirX80*hzXF)/dirZF; branch 2
        // (0x004d7235..0x004d7241 FDIVRP): (crossF - negZF*hzXF)/dirX80. Both stay
        // 80-bit and feed vx/vy/vz directly (no 32-bit store of hzZ).
        ld hzZ80;
        if (!(fabsl(dirX80) >= fabsl((ld)dirZF))) {
            hzZ80 = ((ld)dotF - dirX80 * (ld)hzXF) / (ld)dirZF;
        } else {
            hzZ80 = ((ld)crossF - (ld)negZF * (ld)hzXF) / dirX80;
        }

        // vx/vy/vz @0x004d7251..0x004d72bf: hzX from the rounded slot, hzZ from the
        // 80-bit register; vy/vz spill FST dword copies @0x004d729d/0x004d72bf.
        ld vx80 = ((ld)hzXF * (ld)g_ViewMat_00558e08 + hzZ80 * (ld)g_ViewMat_00558e28) +
                  (ld)g_ViewMat_00558e38;
        ld vy80 = ((ld)hzXF * (ld)g_ViewMat_00558e0c + hzZ80 * (ld)g_ViewMat_00558e2c) +
                  (ld)g_ViewMat_00558e3c;
        volatile float vyF = (float)vy80;
        ld vz80 = ((ld)hzXF * (ld)g_ViewMat_00558e10 + hzZ80 * (ld)g_ViewMat_00558e30) +
                  (ld)g_ViewMat_00558e40;
        volatile float vzF = (float)vz80;

        // num ((vx80*pcc + vy80*pdc) + vz80*pec) + pfc @0x004d72ad..0x004d72f3:
        // the vz*pec term uses the 80-bit vz80 again (FXCH ST2 @0x004d72d9).
        // den ((vx80*pd4 + vyF*pe4) + vzF*pf4) + p04 @0x004d72cf..0x004d730d:
        // vy/vz terms use the rounded reloads (FLD [ESP+0x2c]/[ESP+0x30]).
        float clipH = g_ClipBound_005587dc;          // FLD @0x004d726d, FSTP [ESP+0xc] @0x004d72ed
        ld num80 = ((vx80 * (ld)g_ProjMat_00558dcc + vy80 * (ld)g_ProjMat_00558ddc) +
                    vz80 * (ld)g_ProjMat_00558dec) + (ld)g_ProjMat_00558dfc;
        ld den80 = ((vx80 * (ld)g_ProjMat_00558dd4 + (ld)vyF * (ld)g_ProjMat_00558de4) +
                    (ld)vzF * (ld)g_ProjMat_00558df4) + (ld)g_ProjMat_00558e04;
        ld projY80 = num80 / den80;                  // FDIVP @0x004d7313
        volatile float projYF = (float)projY80;      // FST dword [ESP+0x8] @0x004d7315

        // 0x004d7319 FCOMPP projY80 vs FCHS(clipH) + TEST AH,1 JNZ: hidden when
        // projY80 < -clipH or unordered. 0x004d7326..0x004d7333 reloads the ROUNDED
        // projY and FCOMP clipF, TEST AH,0x41 JZ: hidden only when projY > clipH
        // strictly (unordered keeps the horizon).
        if (!(projY80 >= -(ld)clipH) || projYF > clipH) {
            g_IsHorizonVisible = 0;
            if (isMode2 == 0) {
                return;
            }
            RECT_Re rect;
            rect.left = g_ViewportX;
            rect.top = g_ViewportY;
            rect.right = g_ViewportX + g_ViewportW;
            rect.bottom = g_ViewportY + g_ViewportH;
            void **surfVtbl = *(void ***)g_BackBufferSurface_5fe234;
            ((int32_t (__stdcall *)(void *, RECT_Re *, void *, void *, uint32_t, DDBLTFX_Re *))surfVtbl[5])( // Blt vtable +0x14
                g_BackBufferSurface_5fe234, &rect, NULL, NULL, 0x01000400u, &g_SkyGroundBltFx);
            return;
        }

        g_IsHorizonVisible = 1;                      // MOV [0x005e1624],1 @0x004d7345
        g_HorizonProjectedY = projYF;                // MOV EAX,[ESP+8] + MOV [0x005e1628],EAX @0x004d7341/0x004d7351
        // 0x004d7339..0x004d735c: reload the ROUNDED projY (FLD [ESP+8]), FDIV clipF,
        // FSUBR g_Float_0053d3b8, FMUL g_Float_0053d3a8: the chain stays 80-bit.
        ld normY80 = ((ld)g_Float_0053d3b8 - (ld)projYF / (ld)clipH) * (ld)g_Float_0053d3a8;
        // 0x004d7364..0x004d737c: zero-extend g_ViewportH (0x005b71b8) into a qword
        // slot pair (MOV [ESP+0x14],0 + MOV [ESP+0x10]), FILD qword @0x004d7376,
        // FMUL ST1 @0x004d737a (80-bit), CALL 0x005283d0 = __ftol. The +4 (ADD EAX,4
        // @0x004d73a4) is on the branch taken when isMode2 == 0 (TEST ESI / JZ @0x004d7362).
        uint64_t vpH64 = (uint32_t)g_ViewportH;
        if (isMode2 != 0) {
            splitHeight = x87_ftol((ld)vpH64 * normY80);
        } else {
            splitHeight = x87_ftol((ld)vpH64 * normY80) + 4;
        }
    }

    RECT_Re rect;
    rect.left = g_ViewportX;
    rect.top = g_ViewportY;
    rect.right = g_ViewportX + g_ViewportW;
    rect.bottom = g_ViewportY + splitHeight;

    DDBLTFX_Re *skyFx = (g_FogMode_00566d18 == 2) ? &g_SkyFogBltFx : &g_SkyClearBltFx;
    void **surfVtbl = *(void ***)g_BackBufferSurface_5fe234;
    ((int32_t (__stdcall *)(void *, RECT_Re *, void *, void *, uint32_t, DDBLTFX_Re *))surfVtbl[5])(
        g_BackBufferSurface_5fe234, &rect, NULL, NULL, 0x01000400u, skyFx);

    if (isMode2 != 0) {
        rect.top = rect.bottom;
        rect.bottom = g_ViewportY + g_ViewportH;
        surfVtbl = *(void ***)g_BackBufferSurface_5fe234;
        ((int32_t (__stdcall *)(void *, RECT_Re *, void *, void *, uint32_t, DDBLTFX_Re *))surfVtbl[5])(
            g_BackBufferSurface_5fe234, &rect, NULL, NULL, 0x01000400u, &g_SkyGroundBltFx);
    }
}
RE_REPLACE_SIG(0x004d70c0, CSkyAndHorizonRenderer_RenderSkyAndHorizonFill, "sky", "a1cc235e00");

// ----------------------------------------------------------------------------
// 0x004d7620 __thiscall(self, d3d, d3dDevice, isSoftware, isPalettized, viewMat,
// camPos, density float), RET 0x1c. Base ctor call reads the SAME two stack
// slots as the rain one: MOV EAX,[ESP+0x10] at 0x004d7620 (isPalettized) and
// MOV ECX,[ESP+0x1c] @0x004d762a after four pushes (ESP = ESP0-0x10 -> entry
// +0x0c = isSoftware); PUSH EAX; PUSH ECX -> Ctor(self, isSoftware,
// isPalettized), RET 8. Vtable 0x0053d3f0 installed AFTER SetParticleDensity
// (PUSH EDX=density [ESP+0x2c] -> entry +0x1c) at 0x004d763e; count =
// ftol(density * g_Float_0053d3e0) stored then clamped (CMP 0x600 JBE unsigned);
// physics 65.0f; material 0x10; ramps 0xffffffff -> 0x208c8c8c (white-ish, vs
// the rain 0xc0acacac/0x205a5a5a); 0x600 single vertices (stride 0x20) with the
// same LUT spawn maths as rain; returns self.
CSnowWeatherSystem *__attribute__((thiscall)) CSnowWeatherSystem_Ctor(CSnowWeatherSystem *self, void *d3d, void *d3dDevice, int32_t isSoftware, int32_t isPalettized, void *viewMat, const float *camPos, float density) {
    (void)viewMat;
    CWeatherParticleSystem_Ctor(self, isSoftware, isPalettized);
    self->vtable = g_Vtable_SnowWeather;              // MOV [ESI],0x53d3f0 @0x004d763e
    if (CWeatherParticleSystem_SetParticleDensity(self, density) != 0) {
        // FLD dword [ESI+0x20] @0x004d7652, FMUL dword [0x0053d3e0] @0x004d7655:
        // 80-bit product, no float store, CALL 0x005283d0 = __ftol @0x004d765b.
        int32_t count = x87_ftol((ld)self->density * (ld)g_Float_0053d3e0);
        self->activeVertexCount = count;              // store first, then clamp
        if ((uint32_t)count > 0x600u) {               // CMP EAX,EBP(0x600) JBE @0x004d7660
            self->activeVertexCount = 0x600;
        }
    }

    CWeatherParticleSystem_InitDefaultPhysicsParams(self, 65.0f); // PUSH 0x42820000
    CWeatherParticleSystem_CreateD3DMaterial(self, d3d, d3dDevice, 0x10);
    CWeatherParticleSystem_BuildPackedColorRamp(self, 8, 0xffffffffu, 0x208c8c8cu, self->colorRampARGB);
    CWeatherParticleSystem_BuildPaletteIndexRamp(self, 8, self->colorRampARGB, self->paletteRamp);

    memset(self->vertices, 0, sizeof(self->vertices));
    for (int32_t i = 0; i < 0x600; ++i) {
        WeatherVertex *v = &self->vertices[i];
        int32_t angleIdx = Crt_Rand() % 360;          // CALL rand + IDIV 0x168 @0x004d76d1..
        int32_t rRand = Crt_Rand() & 0x7ff;
        // FILD dword [ESP+0x20] @0x004d76f5 (int slot @0x004d76f1), FMUL [0x00567b1c],
        // FMUL [ESI+0x48] (spawnRadius) staying 80-bit, ONE FSTP dword [ESP+0x20]
        // @0x004d7706; every later use reloads that rounded copy (FMUL [ESP+0x20]
        // @0x004d770a/0x004d773b). The FXCH pair @0x004d76ff/0x004d7701 is a no-op.
        volatile float radius = (float)((ld)rRand * (ld)g_Float_00567b1c * (ld)self->spawnRadius);
        // LUT entry +0x04 = cosVal (FLD [EBP*8+0x005e0a54] @0x004d76e5, still on the
        // stack below rRand): product 80-bit, + camX (FADD [EBX] @0x004d770e), one
        // FSTP dword [EDI-8] @0x004d7710.
        v->x = (float)((ld)g_SinCosLUT_5e0a50[angleIdx].cosVal * (ld)radius + (ld)camPos[0]);

        int32_t yRand = Crt_Rand() & 0x7ff;
        v->y = (float)((ld)yRand * (ld)g_Float_00567b1c * (ld)self->ceilingHeight + (ld)self->floorY);
        // entry +0x00 = sinVal (FLD [EBP*8+0x005e0a50] @0x004d7734), FADD [EBX+8] @0x004d773f.
        v->z = (float)((ld)g_SinCosLUT_5e0a50[angleIdx].sinVal * (ld)radius + (ld)camPos[2]);

        // dx = camX - v->x (FSUB [EDI-8] @0x004d7749, reloads the STORED float),
        // dz = camZ - v->z (FSUB [EDI] @0x004d774e) - both stay 80-bit. The reloads
        // are mirrored with volatile reads below (same rule as the rain loop
        // 0x004d6340: without them GCC reuses the unrounded 80-bit register; M140i-11
        // counted the pair missing in the rebuilt object). After the
        // FXCH @0x004d7750 ST0 = dx, so FST dword [ESP+0x20] @0x004d7759 (hw) /
        // @0x004d7788 (sw) spills ROUNDED dx (NOT dz): the chain is dx*dxs
        // (FMUL [ESP+0x20] @0x004d7761) + dz*dz (FLD ST1 @0x004d775d, FMUL ST2
        // @0x004d7767 - both factors unrounded 80-bit), FADDP @0x004d7769,
        // FMUL [ESI+0x6c] @0x004d776b, CALL 0x005283d0 @0x004d776e. The extra
        // dz copy from FLD ST1 is popped by FSTP ST0 @0x004d7776/0x004d77a5.
        // Both colour branches hold the same sequence.
        ld dx = (ld)camPos[0] - (ld)*(volatile float *)&v->x;
        ld dz = (ld)camPos[2] - (ld)*(volatile float *)&v->z;
        volatile float dxs = (float)dx;
        int32_t bucket = x87_ftol((dx * (ld)dxs + dz * dz) * (ld)self->depthBucketScale);
        // CMP 8 JL keeps negative buckets -> the original indexes the ramp out of
        // bounds (kept; same watch as 0x004d6340, session 133).
        if (bucket >= 8) {
            bucket = 7;
        }
        if (self->isHardwareD3D != 0) {
            v->color = self->colorRampARGB[bucket];
        } else {
            v->color = (uint32_t)self->paletteRamp[bucket];
        }
    }
    return self;
}
RE_REPLACE_SIG(0x004d7620, CSnowWeatherSystem_Ctor, "sky", "8b44241053");

// 0x004d77e0 (142l-6 gap LAB, asm 278489-278490 read IN FULL this session): vtable
// slot +0x14 of BOTH rain (0x0053d394) and snow (0x0053d404) - the Ghidra xrefs seen
// this session. The slot-4 dispatcher 0x004d8530 (rebuilt below) reaches it through
// CALL [EAX+0x14] when self->+0x08 == 0, i.e. the no-particle draw path: two bytes of
// code, MOV EAX,1 / RET 0xc (the dispatcher pushes 3 stack args).
int32_t __attribute__((thiscall)) CWeatherParticleSystem_DrawSoftwareStub(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3) {
    (void)self; (void)arg1; (void)arg2; (void)arg3;
    return 1;                                      // 004d77e0 b8 01000000 / 004d77e5 c20c00
}
RE_REPLACE_SIG(0x004d77e0, CWeatherParticleSystem_DrawSoftwareStub, "sky", "b801000000");

// ----------------------------------------------------------------------------
// 0x004d77f0 __thiscall(self, uint32_t flags - TEST BYTE [ESP+0x8],0x1), RET 4.
// Sets the most-derived vtable 0x0053d3f0 (0x004d77f3), base dtor, then
// Mem_Free(self) when flags&1; returns self.
CSnowWeatherSystem *__attribute__((thiscall)) CSnowWeatherSystem_ScalarDeletingDtor(CSnowWeatherSystem *self, uint32_t flags) {
    self->vtable = g_Vtable_SnowWeather;
    CWeatherParticleSystem_Dtor(self);
    if ((flags & 1u) != 0) {
        Mem_Free(self);
    }
    return self;
}
RE_REPLACE_SIG(0x004d77f0, CSnowWeatherSystem_ScalarDeletingDtor, "sky", "568bf1c706");

// 0x004d7820 snow vtable 0x0053d3f0 slot 1 (+0x04): the SetParticleDensity sibling of
// the rain 0x004d5b30 above (asm 278507-278527 read IN FULL this session). Same base
// call 004d7828 and same store-then-clamp shape; the two differences: FMUL dword
// [0x0053d3e0] (004d7838, not 0x53d370) and NO SHL between the ftol (004d783e) and
// CMP EAX,0x600 (004d7843) - snow spawns single vertices, rain doubled streaks.
int32_t __attribute__((thiscall)) CSnowWeatherSystem_SetParticleDensity(CSnowWeatherSystem *self, float density) {
    if (CWeatherParticleSystem_SetParticleDensity(self, density) == 0)
        return 0;                                                     // 004d782d TEST EAX / 7504
    int32_t count = x87_ftol((ld)self->density * (ld)g_Float_0053d3e0); // 004d7835..3e, no SHL
    self->activeVertexCount = count;                                  // MOV [ESI+0xc09c] @004d7848
    if ((uint32_t)count > 0x600u)                                     // JBE 004d784e (unsigned)
        self->activeVertexCount = 0x600;                              // 004d7850
    return 1;                                                         // 004d785a
}
RE_REPLACE_SIG(0x004d7820, CSnowWeatherSystem_SetParticleDensity, "sky", "8b44240456");

// 0x004d7870 snow vtable slot 2 (+0x08): the single-vertex sibling of rain
// 0x004d6340 (asm 278529-278611 read IN FULL this session; x87expr.py 0x004d7870
// run - its x/z lines confirm cos at LUT+0x54 and sin at LUT+0x50, and its two
// FST lines for the two IDENTICAL branch blocks 004d792d/004d795c print different
// operands, a branch-resume artifact: both blocks are byte-identical chains with
// entry state ST0=dx, ST1=dz, exactly the shape rain's 0x004d640a..0x004d6435 note
// documents). enabled == 0 (004d7876-7b JZ 0x004d79a3) -> RET with EAX = the loaded
// 0; else REP STOSD zeroes the whole 0x3000-dword vertex array (004d7882-8f), then
// a FIXED 0x600-iteration loop (counter cell 004d789d, DEC/JNZ @004d7995/9a - NOT
// activeVertexCount) laying out single vertices: random angle, LUT*radius for x/z,
// second/third rand for y. Both colour branches run the same dx*dxs + dz*dz chain,
// hw picks colorRampARGB (004d7953) sw picks the zero-extended paletteRamp byte
// (004d7982-8b). EAX ends 0 on both paths (loop counter / enabled load) -> return 0.
int32_t __attribute__((thiscall)) CSnowWeatherSystem_InitializeParticles(CSnowWeatherSystem *self, void *viewMat, const float *camPos) {
    (void)viewMat;                                       // arg1 never read (EDI = arg2 only @004d7891)
    if (self->enabled == 0)
        return 0;                                        // 004d7876 EAX = [EBX+4] -> JZ tail
    memset(self->vertices, 0, sizeof(self->vertices));   // MOV ECX,0x3000 / XOR EAX / STOSD @004d7882-8f
    WeatherVertex *verts = self->vertices;
    for (int32_t i = 0; i < 0x600; ++i) {                // loop counter 0x600 (004d789d)
        WeatherVertex *v = &verts[i];
        int32_t angleIdx = Crt_Rand() % 360;             // 004d78a5 CDQ/IDIV 0x168
        int32_t rRand = Crt_Rand() & 0x7ff;              // 004d78b4/004d78c0
        // FILD, FMUL [0x00567b1c], FMUL [EBX+0x48], FSTP dword slot @004d78da: one float
        // rounding; the slot is RELOADED twice (FMUL [ESP+0x20] @004d78de and @004d790f) -
        // volatile forces it (same as rain's radius slot, F5/A969a).
        volatile float radius = (float)rRand * g_Float_00567b1c * self->spawnRadius;
        v->x = g_SinCosLUT_5e0a50[angleIdx].cosVal * radius + camPos[0]; // 004d78b9 FLD +0x54; 004d78e2 FADD [EDI]; FSTP [ESI-8]
        int32_t yRand = Crt_Rand() & 0x7ff;              // 004d78e7/004d78ec
        v->y = (float)yRand * g_Float_00567b1c * self->ceilingHeight + self->floorY; // 004d78f5..004d7905
        v->z = g_SinCosLUT_5e0a50[angleIdx].sinVal * radius + camPos[2]; // 004d7908 FLD +0x50; FSTP [ESI] @004d7916
        // Depth term, identical in both branches (004d7918..): ST0 = dx, ST1 = dz after
        // the FSUB/FXCH pairs; dx multiplied by its rounded copy (FST/FMUL [ESP+0x20]),
        // dz multiplied 80-bit (FLD ST1 / FMUL ST2), FADDP, FMUL float [EBX+0x6c], ftol.
        ld dx = (ld)camPos[0] - (ld)*(volatile float *)&v->x;  // FSUB [ESI-8] @004d791d (stored float)
        ld dz = (ld)camPos[2] - (ld)*(volatile float *)&v->z;  // FSUB [ESI] @004d7922
        volatile float dxs = (float)dx;                  // FST [ESP+0x20] @004d792d/004d795c
        ld dist = dz * dz + dx * (ld)dxs;
        int32_t bucket = x87_ftol(dist * (ld)self->depthBucketScale); // CALL 0x005283d0 @004d7942/004d7971
        if (bucket >= 8)                                 // CMP EAX,8 / JL keep else 7
            bucket = 7;
        if (self->isHardwareD3D != 0)                    // 004d7926 TEST [EBX+8] / JZ
            v->color = self->colorRampARGB[bucket];      // 004d7953-57 [EBX+EAX*4+0x70]
        else
            v->color = (uint32_t)self->paletteRamp[bucket]; // MOV CL byte + XOR ECX @004d7982-8b
    }
    return 0;                                            // EAX = 0 loop exit @004d7995 (DEC -> 0)
}
RE_REPLACE_SIG(0x004d7870, CSnowWeatherSystem_InitializeParticles, "sky", "83ec08538b");

// ----------------------------------------------------------------------------
// 0x004d7de0 __thiscall(self, unused, const float *camPos [entry+0x08], float
// *particlePos [entry+0x0c]), RET 0xc. One respawned snow particle (called from
// the update at 0x004d7d5a): angle = rand()%360 (IDIV 0x168 @0x004d7df1),
// particlePos[0/2] = cos/sin * (80-bit (rand&0x7ff) * g_Float_00567b1c *
// spawnRadius) - the third rand (0x004d7e4e) * K * respawnJitterY +
// (x^2+y^2)*invSpawnRadiusSq * ceilingHeight + respawnBaseY go to [1]; camera
// offsets added last ([0] @0x004d7e8d, [2] @0x004d7e96) with one FSTP ST0
// discard (0x004d7e91, kept as the (void) expression). x87 chain re-read in
// full 0x004d7de0..0x004d7e9f (session 134, F5/A969c): radius and pz stay
// 80-bit, only particlePos[0/2] and distSqNorm get a 32-bit store.
void __attribute__((thiscall)) CSnowWeatherSystem_RespawnSnowParticle(CSnowWeatherSystem *self, void *unused0, const float *camPos, float *particlePos) {
    (void)unused0;
    int32_t angleIdx = Crt_Rand() % 360;
    int32_t rRand = Crt_Rand() & 0x7ff;
    // FILD [ESP+0x1c] @0x004d7e07, FMUL [0x00567b1c] @0x004d7e14, FMUL [EDI+0x48]
    // @0x004d7e1a: radius NEVER spills to a 32-bit slot here; px (LUT +0x04) and
    // pz (LUT +0x00) each multiply it 80-bit.
    ld radius = (ld)rRand * (ld)g_Float_00567b1c * (ld)self->spawnRadius;
    particlePos[0] = (float)((ld)g_SinCosLUT_5e0a50[angleIdx].cosVal * radius); // FMUL ST1 @0x004d7e1f, FSTP [ESI] @0x004d7e21
    volatile float px = particlePos[0];              // MOV EDX,[ESI] @0x004d7e23 + FLD [ESP+0x1c] @0x004d7e30
    ld pz = radius * (ld)g_SinCosLUT_5e0a50[angleIdx].sinVal; // FMUL mem @0x004d7e25 (radius still live)
    // Q0017 fix, confirmed in asm: FSTP dword [ESI+0x8] @0x004d7e40 stores pz
    // ROUNDED to particlePos[2] before 0x004d7e96 reloads [ESI+0x8] as a float for
    // the camera sum. Without this store the C read the caller's old value instead.
    particlePos[2] = (float)pz;
    // pz*pz squared 80-bit (FMUL ST2 @0x004d7e36) BEFORE pz is rounded to
    // particlePos[2] (FSTP [ESI+8] @0x004d7e40); px*px multiplies the rounded
    // slot copy (FMUL [ESP+0x1c] @0x004d7e3a); FADDP @0x004d7e45, then
    // FMUL [EDI+0x50] and ONE FSTP dword [ESP+0xc] @0x004d7e4a.
    ld distSq80 = (pz * pz + (ld)px * (ld)px) * (ld)self->invSpawnRadiusSq;
    volatile float distSqNorm = (float)distSq80;

    int32_t yRand = Crt_Rand() & 0x7ff;
    ld yNorm = (ld)yRand * (ld)g_Float_00567b1c;     // FILD @0x004d7e60, FMUL @0x004d7e6c: stays 80-bit
    // term1 = ceilingHeight*distSqNorm (FMUL [ESP+0xc] @0x004d7e76), term2 =
    // respawnJitterY*yNorm (FMUL ST1 @0x004d7e7c), FADDP ST2 @0x004d7e80,
    // FADD [EDI+0x54] @0x004d7e84: one rounding at the FSTP [ESI+4] @0x004d7e88.
    particlePos[1] = (float)((self->respawnJitterY * yNorm +
                              (ld)self->ceilingHeight * (ld)distSqNorm) +
                             (ld)self->respawnBaseY);
    // FLD [ESI] @0x004d7e72 kept px on the stack through the ySum; FADD [EAX]
    // @0x004d7e8d (FSTP [ESI] @0x004d7e8f). yNorm discarded FSTP ST0 @0x004d7e91.
    particlePos[0] = (float)((ld)particlePos[0] + (ld)camPos[0]);
    (void)yNorm;
    // FLD [EAX+8] @0x004d7e93, FADD [ESI+8] @0x004d7e96: reloads the stored pz.
    particlePos[2] = (float)((ld)camPos[2] + (ld)particlePos[2]);
}
RE_REPLACE_SIG(0x004d7de0, CSnowWeatherSystem_RespawnSnowParticle, "sky", "515356578b");

// ----------------------------------------------------------------------------
// 0x004d7eb0 __thiscall(self, const WeatherVertex *vertex [entry+0x04]), RET 4.
// ProjectPointToScreen (fastcall ECX=g_ViewProjMatrix EDX=vertex, RET 8) into a
// 0xc stack local; draw when out[8] (=.z, TEST/JLE @0x004d7ed4) > 0 via
// CALL [0x005b3890] @0x004d7ee8: fastcall ECX = pt.x (reloaded), EDX = pt.y,
// stack (pt.z, colour, ctx 0x005b3a80), callee RET 8.
// 1998 quirk NOT reproduced (same as 0x004d62d0 above): the original pushes
// ECX with stale upper bits - ECX was 0x005b7598, only CL replaced by the
// colour byte, so the pushed dword is 0x005b7500|colour. Runtime A/B watch.
// M144-12 callee check CLOSED that watch for the COLOUR bits (asm read THIS
// session; slot targets stored by GraphicsEngine_Init at 0x00471441/0x00471524):
// 0x00475640 writes the colour slot's BYTE (0x0047568c-90 `MOV CL,[ESP+0xc]`,
// `MOV [dst],CL`), 0x004756a0 uses palette[AND 0xff] of the slot
// (0x004756e1-e5: `MOV EDX,[ESP+0xc]`, `AND EDX,0xff`; 0x004756f0 `MOV CX,
// [EDX*2+0x5b3fb8]`). The only WORD-wide stack read in either (0x00475674/
// 0x004756d4 `CMP DX,word ptr [ESP+0x8]` after PUSH ESI) is the entry
// [ESP+4] slot = the z argument, a clean projection value, NOT the colour
// slot. Stale bits 8..31 of the pushed colour are provably unused by both
// variants.
void __attribute__((thiscall)) CSnowWeatherSystem_DrawSoftwareSnowPoint(CSnowWeatherSystem *self, const WeatherVertex *vertex) {
    (void)self;
    ScreenPoint3i pt;
    CMatrix4x4_ProjectPointToScreen(g_ViewProjMatrix, vertex, &pt, g_ViewportParams);
    if (pt.z > 0) {
        (*g_DrawSoftwarePointFn)(pt.x, pt.y, pt.z, (uint8_t)vertex->color, g_SoftwareRenderCtx);
    }
}
RE_REPLACE_SIG(0x004d7eb0, CSnowWeatherSystem_DrawSoftwareSnowPoint, "sky", "83ec0c8d44");

// 0x004d7f00 snow vtable slot 6 (+0x18) - the sibling of rain 0x004d64b0 (asm
// 279100-279236 read IN FULL this session; float lines quote
// `python tools/scripts/x87expr.py 0x004d7f00`). Same device-call scaffold (SetMaterial
// +0x64, SetRenderState +0x5c 5x/4x), same record shape, but THREE real differences
// from rain, all confirmed operand-by-operand: (1) the loop walks vertices from
// ECX = self+0xa0 (x=[ECX-4], y=[ECX], z=[ECX+4]) and the scratch EDX base is
// 0x005d4a1c (array passed to the draw = 0x005d4a10), (2) the draw is +0x74(device,
// 1, 3, 0x005d4a10, count, 8) = POINTLIST not LINELIST (sky_map note "snow (1,3,
// 0x5d4a10,…) POINTLIST"), and (3) the y/z matrix weights are SWAPPED in every
// projection and the denominator adds in a different order:
//   x87expr 004d7f94: w = g_0053d3ec / (((([ECX-4]*[0xc] + ([ECX+4]*[0x2c])) + ([ECX]*[0x1c])) + [0x3c])
//   x87expr 004d7fb9: -0x2c = (([EAX]*[ECX-0x24] + ([ECX-0x1c]*[0x20])) + ([ECX-0x20]*[0x10]) + [0x30]) * w80
//   x87expr 004d7fe3: -0x28 = (([ECX-0x20]*[0x14] + ([ECX-0x1c]*[0x24])) + ([ECX-0x24]*[0x4]) + [0x34]) * [EDX-0x20]
//   x87expr 004d800b: -0x24 = (([ECX-0x20]*[0x18] + ([ECX-0x24]*[0x8])) + ([ECX-0x1c]*[0x28]) + [0x38]) * [EDX-0x20]
//   x87expr 004d8016/004d801f: final *halfWidth+centerX / *negHalfHeight+centerY reloads
int32_t __attribute__((thiscall)) CSnowWeatherSystem_DrawHardware(CSnowWeatherSystem *self, void *device, void *arg2, const float *m) {
    (void)arg2;
    void **dev = *(void ***)device;
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x19])(device, 1, self->materialHandle); // @004d7f12
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 1, 0x0);  // @004d7f1c
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0xe, 0x0);// @004d7f26
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x13, 5); // @004d7f30
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x14, 6); // @004d7f3a
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x15, 7); // @004d7f44
    if (self->activeVertexCount > 0) {                   // MOV EAX,[EDI+0xc09c] @004d7f47 / JLE tail @004d7f51
        // M140g-7 (asm 279136-279175 THIS session): like rain, INC/ADD ECX,0x20 /
        // ADD EDX,0x20 sit at @004d7f82-86 between the denominator FLDs and the
        // projections: [ECX-0x24/-0x20/-0x1c] == cur->x/y/z (same vertex), and
        // [EDX-0x2c] = 0x005d4a10+0x20i is the array the POINTLIST call draws. The
        // 142l-6 body's pv = cur-1 was wrong, and it also paired m[8]/m[4] with
        // y/z the other way round than the x87expr operand lines show (z takes
        // [0x20]=m[8] in px, y takes [0x10]=m[4]).
        for (int32_t i = 0; i < self->activeVertexCount; ++i) {   // reload [EDI+0xc09c] per iteration
            WeatherVertex *cur = &self->vertices[i];     // pre-ADD ECX = self+0xa0+0x20i: x=[-4] y=[0] z=[+4]
            uint8_t *d = (uint8_t *)(uintptr_t)0x005d4a3cu + 0x20u * (uint32_t)i;  // MOV EDX,0x5d4a1c @004d7f5c + ADD @004d7f86
            ld denom = ((ld)cur->x * (ld)m[3] + (ld)cur->z * (ld)m[11]) + (ld)cur->y * (ld)m[7];
            denom = denom + (ld)m[15];
            ld w80 = (ld)g_One_0053d3ec / denom;
            *(float *)(d - 0x20) = (float)w80;           // FST @004d7f94
            ld px = ((ld)m[0] * (ld)cur->x + (ld)cur->z * (ld)m[8]) + (ld)cur->y * (ld)m[4];
            *(float *)(d - 0x2c) = (float)((px + (ld)m[12]) * w80);   // FSTP @004d7fb9; FSTP ST0 @004d7fbc
            ld py = (((ld)cur->y * (ld)m[5] + (ld)cur->z * (ld)m[9]) + (ld)cur->x * (ld)m[1]) + (ld)m[13];
            *(float *)(d - 0x28) = (float)(py * (ld)*(const float *)(d - 0x20));     // @004d7fe0 FMUL [EDX-0x20]
            ld pz = (((ld)cur->y * (ld)m[6] + (ld)cur->x * (ld)m[2]) + (ld)cur->z * (ld)m[10]) + (ld)m[14];
            *(float *)(d - 0x24) = (float)(pz * (ld)*(const float *)(d - 0x20));     // @004d8008
            *(float *)(d - 0x2c) = (float)((ld)*(const float *)(d - 0x2c) * (ld)self->halfWidth + (ld)self->centerX);   // @004d8016
            *(float *)(d - 0x28) = (float)((ld)*(const float *)(d - 0x28) * (ld)self->negHalfHeight + (ld)self->centerY); // @004d801f
            *(uint32_t *)(d - 0x1c) = (uint32_t)cur->color; // MOV EBP,[ECX-0x14] (post-ADD = cur+0xc) @004d8022 -> [EDX-0x1c] @004d8025
        }
    }
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t, void *, uint32_t, uint32_t))dev[0x1d])(
        device, 1, 3, (void *)(uintptr_t)0x005d4a10u, (uint32_t)self->activeVertexCount, 8); // +0x74 POINTLIST @004d804c
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x15, 1);  // @004d8056
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x13, 2);  // @004d8060
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0x14, 1);  // @004d806a
    ((int32_t (__stdcall *)(void *, uint32_t, uint32_t))dev[0x17])(device, 0xe, 1);   // @004d8074
    return 1;                                            // 004d8079 / RET 0xc
}
RE_REPLACE_SIG(0x004d7f00, CSnowWeatherSystem_DrawHardware, "sky", "53568b7424");

// ----------------------------------------------------------------------------
// 0x004d8230 __thiscall(self), plain RET. Base dtor: material (+0x24) released
// through its vtable +0x08 (CALL [ECX+0x8] @0x004d8243, PUSH EAX, no ADD ESP ->
// stdcall RET 4), +0x24 zeroed only when non-NULL (quirk: MOV [ESI+0x24],0 sits
// INSIDE the branch @0x004d8246), +0x28 always zeroed, vtable -> 0x0053d440.
void __attribute__((thiscall)) CWeatherParticleSystem_Dtor(CWeatherParticleSystem *self) {
    void *mat = self->material;
    self->vtable = g_Vtable_WeatherBase;
    if (mat != NULL) {
        void **vtbl = *(void ***)mat;
        ((uint32_t (__stdcall *)(void *))vtbl[2])(mat);   // Release, +0x08
        self->material = NULL;
    }
    self->materialHandle = 0;
}
RE_REPLACE_SIG(0x004d8230, CWeatherParticleSystem_Dtor, "sky", "568bf18b46");

// 0x004d8260 base vtable 0x0053d440 slot 2 (+0x08): the no-particle sibling of rain
// 0x004d5b80 / snow 0x004d7870. Three bytes of machine code, RET 0x8 (c2 08 00)
// followed by 13 bytes of 0x90 padding - Ghidra read_memory 0x004d8260 length 32
// THIS session; decomp/strat_all.asm 279339-279340 shows only the RET. The 1998 body
// never sets EAX; per the project rule (no mimicking undefined state) the rebuild
// returns a fixed 0 - unreachable in a running game, where only rain/snow objects
// exist (SetActiveWeatherSystem 0x004d82c0 allocates those two classes only).
int32_t __attribute__((thiscall)) CWeatherParticleSystem_InitParticlesNoop(CWeatherParticleSystem *self, void *viewMat, const float *camPos) {
    (void)self; (void)viewMat; (void)camPos;
    return 0;                                      // kFixedOnUnsettableEAX: 1998 leaves EAX undefined
}
RE_REPLACE_SIG(0x004d8260, CWeatherParticleSystem_InitParticlesNoop, "sky", "c208009090");

// 0x004d8270 base vtable slot 3 (+0x0c): no-op sibling of the (not yet rebuilt) rain
// 0x004d5ba0 / snow 0x004d79b0 slot-3 pair - RET 0x10 (c2 10 00) + 0x90 padding
// (read_memory 0x004d8270 this session: "c2 10 00 90 90 ..."), 4 stack args, EAX
// undefined in 1998 (fixed 0 here, same rule and same unreachability as 0x004d8260).
int32_t __attribute__((thiscall)) CWeatherParticleSystem_RenderSetupNoop(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3, void *arg4) {
    (void)self; (void)arg1; (void)arg2; (void)arg3; (void)arg4;
    return 0;                                      // 004d8270 c21000, no body
}
RE_REPLACE_SIG(0x004d8270, CWeatherParticleSystem_RenderSetupNoop, "sky", "c210009090");

// ----------------------------------------------------------------------------
// 0x004d8280 __thiscall(self, uint32_t flags - MOV AL,[ESP+0x8]; TEST AL,0x1),
// RET 4. Base scalar deleting dtor (base vtable 0x0053d440 slot 0): inlines the
// dtor above (with the same in-branch +0x24 zeroing quirk @0x004d8296), then
// Mem_Free(self) when flags&1; returns self.
CWeatherParticleSystem *__attribute__((thiscall)) CWeatherParticleSystem_ScalarDeletingDtor(CWeatherParticleSystem *self, uint32_t flags) {
    void *mat = self->material;
    self->vtable = g_Vtable_WeatherBase;
    if (mat != NULL) {
        void **vtbl = *(void ***)mat;
        ((uint32_t (__stdcall *)(void *))vtbl[2])(mat);
        self->material = NULL;
    }
    self->materialHandle = 0;
    if ((flags & 1u) != 0) {
        Mem_Free(self);
    }
    return self;
}
RE_REPLACE_SIG(0x004d8280, CWeatherParticleSystem_ScalarDeletingDtor, "sky", "568bf18b46");

// ----------------------------------------------------------------------------
// ---- chunk 3 (25/25), session 38 2026-10-28 ----
// 0x004d82c0 __fastcall(ECX = int32_t weatherType), RET 0 (both exits POP EDI/ESI,
// ADD ESP,0x40, plain RET @0x004d8467..0x004d8475). The only creator of the
// weather system (call sites 0x004ac91d/0x004b6c5a/0x004c6a0b; RE_NOTES §6.3:
// mission loader / script opcode 0xED). Destroys the old g_ActiveWeatherSystem_5e0a44
// first (MOV EDX,[EAX]; PUSH 1; MOV ECX,EAX; CALL [EDX] @0x004d82e4, then
// MOV [0x005e0a44],0), builds a 3-float camPos (all slots pre-zeroed
// @0x004d82c6/0x004d82cc/0x004d82da) from the camera focus object when present:
// [[0x005bde80]]+0x1fc / [0x00589a84] / [[0x005bde80]]+0x200 (0x004d8303..0x004d831d).
// weatherType 1 -> rain: Mem_Alloc(0xc0ac) @0x004d837a, CRainWeatherSystem_Ctor
// CALL @0x004d83b8; weatherType 2 -> snow: Mem_Alloc(0xc0a0) @0x004d8335,
// CSnowWeatherSystem_Ctor CALL @0x004d8373; alloc failure stores 0
// (0x004d83bf/0x004d83c1); type 0 or other creates nothing (JZ chain
// 0x004d8321..0x004d832f). Both ctor sites push the same 7 stack args
// (0x004d8350..0x004d8370 / 0x004d8395..0x004d83b5): g_pWorldParam_5fd484, g_pRenderContext_5fd490,
// g_IsSoftwareRenderer_5fdc74, g_IsPalettizedMode, the immediate 0x00558e08 (view
// matrix), &camPos, 0x3f800000 (1.0f); ECX = fresh memory. Then (0x004d83c6) if
// the new system is non-NULL and g_pRenderCameraParam_5b7150 non-NULL: vp.dwSize = 0x2c
// @0x004d83dc, GetViewport CALL [EDX+0x40] (vtable slot 16) @0x004d83e8, and
// +0x10..+0x1c get the zero-extended FILD floats dwWidth*[0x0053d41c] 0.5f,
// dwHeight*[0x0053d428] -0.5f, dwX+halfWidth, dwY-negHalfHeight
// (0x004d83f0..0x004d844b). Finally enabled(+0x04) = (g_WeatherDetailLevel == 2)
// ? 1 : 0 @0x004d8457 (the re-test of the global @0x004d8453 is a redundant 1998
// guard, kept).
void __fastcall SetActiveWeatherSystem(int32_t weatherType) {
    float camPos[3];
    camPos[0] = 0.0f;
    camPos[1] = 0.0f;
    camPos[2] = 0.0f;

    if (g_ActiveWeatherSystem_5e0a44 != NULL) {
        void **vtbl = *(void ***)g_ActiveWeatherSystem_5e0a44;
        ((void (__attribute__((thiscall)) *)(CWeatherParticleSystem *, uint32_t))vtbl[0])(g_ActiveWeatherSystem_5e0a44, 1);
        g_ActiveWeatherSystem_5e0a44 = NULL;
    }

    if (g_pCameraController_5bde80 != NULL) {
        void *inner = *(void **)g_pCameraController_5bde80;
        if (inner != NULL) {
            camPos[0] = *(const float *)((const uint8_t *)inner + 0x1fc);
            camPos[1] = g_DefaultWeatherCamY_589a84;
            camPos[2] = *(const float *)((const uint8_t *)inner + 0x200);
        }
    }

    if (weatherType == 1) {
        CRainWeatherSystem *mem = (CRainWeatherSystem *)Mem_Alloc(sizeof(CRainWeatherSystem));
        if (mem != NULL) {
            g_ActiveWeatherSystem_5e0a44 = CRainWeatherSystem_Ctor(
                mem, g_pWorldParam_5fd484, g_pRenderContext_5fd490, g_IsSoftwareRenderer_5fdc74, g_IsPalettizedMode,
                &g_ViewMat_00558e08, camPos, 1.0f);
        } else {
            g_ActiveWeatherSystem_5e0a44 = NULL;
        }
    } else if (weatherType == 2) {
        CSnowWeatherSystem *mem = (CSnowWeatherSystem *)Mem_Alloc(sizeof(CSnowWeatherSystem));
        if (mem != NULL) {
            g_ActiveWeatherSystem_5e0a44 = CSnowWeatherSystem_Ctor(
                mem, g_pWorldParam_5fd484, g_pRenderContext_5fd490, g_IsSoftwareRenderer_5fdc74, g_IsPalettizedMode,
                &g_ViewMat_00558e08, camPos, 1.0f);
        } else {
            g_ActiveWeatherSystem_5e0a44 = NULL;
        }
    }

    if (g_ActiveWeatherSystem_5e0a44 != NULL) {
        if (g_pRenderCameraParam_5b7150 != NULL) {
            D3DVIEWPORT2_Re vp;
            vp.dwSize = sizeof(D3DVIEWPORT2_Re);
            void **vpVtbl = *(void ***)g_pRenderCameraParam_5b7150;
            ((int32_t (__stdcall *)(void *, D3DVIEWPORT2_Re *))vpVtbl[16])(g_pRenderCameraParam_5b7150, &vp);

            // Four FILD qword [ESP+0x8] steps @0x004d83fc/0x004d8415/0x004d842e/
            // 0x004d8444: each viewport DWORD is zero-extended into the qword slot
            // pair (MOV [ESP+0x8],field + MOV [ESP+0xc],0) and loaded into 80-bit
            // with NO int->float pre-rounding; FMUL [0x0053d41c]/[0x0053d428] and
            // the FADD/FSUB of the STORED float fields ([EAX+0x10] @0x004d8436,
            // [EAX+0x14] @0x004d8448), one FSTP dword each (ws+0x10..0x1c).
            CWeatherParticleSystem *ws = g_ActiveWeatherSystem_5e0a44;
            ws->halfWidth = (float)((ld)(uint32_t)vp.dwWidth * (ld)g_Float_0053d41c);
            ws->negHalfHeight = (float)((ld)(uint32_t)vp.dwHeight * (ld)g_Float_0053d428);
            ws->centerX = (float)((ld)(uint32_t)vp.dwX + (ld)ws->halfWidth);
            ws->centerY = (float)((ld)(uint32_t)vp.dwY - (ld)ws->negHalfHeight);
        }
        if (g_ActiveWeatherSystem_5e0a44 != NULL) {
            g_ActiveWeatherSystem_5e0a44->enabled = (g_WeatherDetailLevel == 2) ? 1 : 0;
        }
    }
}
RE_REPLACE_SIG(0x004d82c0, SetActiveWeatherSystem, "sky", "83ec4033c0");

// ============================================================================
// ---- M029 chunk 1 (12/25), session 39 2026-10-28 ----
// Seven CWeatherParticleSystem members: SetParticleDensity 0x004d8480,
// UpdateViewport 0x004d84c0, Ctor 0x004d8570, InitDefaultPhysicsParams
// 0x004d85f0, CreateD3DMaterial 0x004d8650, BuildPackedColorRamp 0x004d8770,
// BuildPaletteIndexRamp 0x004d8980. Every body re-read against
// decomp/strat_all.asm this session (0x004d84c0's four FILD/FMUL/FSTP steps
// transcribed from 0x004d84c0..0x004d8528). x87 rule: `ld` locals are the
// original FPU-stack intermediates, `float` stores are the original FSTP
// dwords, x87_ftol is MSVC __ftol (0x005283d0). The pragma is placed here
// (not at file top) so the already-verified I14 bodies above keep their
// emitted codegen; everything below follows the x87.h contract.
#include "x87.h"
#pragma GCC optimize("excess-precision=standard")

// 0x004d8480 __thiscall(self, float density), RET 4. Accepts the density only
// inside [0.0f, 1.0f]; stores it at +0x20. (d9442404 FLD [ESP+4]; two FCOMP +
// TEST AH patterns exactly as the x87.h comment block describes.)
int32_t __attribute__((thiscall)) CWeatherParticleSystem_SetParticleDensity(CWeatherParticleSystem *self, float density)
{
    if (!(density >= g_WeatherDensityMin))   // FCOMP [0x0053d424]; TEST AH,0x1; JNZ -> return 0
        return 0;
    if (density > g_WeatherDensityMax)       // FCOMP [0x0053d42c]; TEST AH,0x41 branch pair
        return 0;
    self->density = density;                 // FSTP [ECX+0x20]
    return 1;
}
RE_REPLACE_SIG(0x004d8480, CWeatherParticleSystem_SetParticleDensity, "sky", "d9442404d8");

// 0x004d84c0 __thiscall(self, const D3DVIEWPORT2_Re *vp), RET 4. Viewport dwords
// +0xc (width), +0x10 (height), +4 (x), +8 (y) each FILD-ed as a ZERO-EXTENDED
// dword (XOR EDX,EDX), scaled by 0.5f/-0.5f, then the centre uses the STORED
// (rounded) +0x10/+0x14 values: FADD for centerX, FSUB for centerY (0x004d851f).
void __attribute__((thiscall)) CWeatherParticleSystem_UpdateViewport(CWeatherParticleSystem *self, const D3DVIEWPORT2_Re *vp)
{
    self->halfWidth     = (float)((ld)(uint32_t)vp->dwWidth  * (ld)g_Float_0053d41c);  // +0x10, FSTP @0x004d84e3
    self->negHalfHeight = (float)((ld)(uint32_t)vp->dwHeight * (ld)g_Float_0053d428);  // +0x14, FSTP @0x004d84fb
    self->centerX       = (float)((ld)(uint32_t)vp->dwX + (ld)self->halfWidth);         // +0x18, FADD [ECX+0x10] @0x004d850e
    self->centerY       = (float)((ld)(uint32_t)vp->dwY - (ld)self->negHalfHeight);     // +0x1c, FSUB [ECX+0x14] @0x004d851f
}
RE_REPLACE_SIG(0x004d84c0, CWeatherParticleSystem_UpdateViewport, "sky", "83ec088b44");

// 0x004d8530 vtable slot 4 (+0x10) of ALL THREE vtables (0x0053d390 rain, 0x0053d400
// snow, 0x0053d450 base - Ghidra get_xrefs_to this session): the weather draw
// dispatcher (asm 279561-279578 read IN FULL this session; thiscall, RET 0xc, 3 stack
// args). [ECX+4] enabled == 0 -> EAX=1 (004d8537-3c). Else the three args are pushed
// in order (004d853f-54: [ESP+0xc]=arg1 first, then arg2, arg3) and the callee is
// vtable+0x18 (slot 6 = hardware particle draw 0x004d64b0/0x004d7f00) when
// [ECX+8] != 0 (004d8543/004d8550 TEST, JZ 004d8555), else vtable+0x14 (slot 5 = the
// 0x004d77e0 stub above; base = CRT purecall 0x00528770). The callee's EAX is returned.
int32_t __attribute__((thiscall)) CWeatherParticleSystem_Draw(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3) {
    if (self->enabled == 0)
        return 1;                                                       // 004d8533 TEST / 7508 JNZ
    void **vtbl = (void **)self->vtable;
    if (self->isHardwareD3D != 0)                                       // 004d8550 TEST / JZ @55
        return ((int32_t (__attribute__((thiscall)) *)(void *, void *, void *, void *))vtbl[6])(self, arg1, arg2, arg3); // CALL [EAX+0x18] @004d8557
    return ((int32_t (__attribute__((thiscall)) *)(void *, void *, void *, void *))vtbl[5])(self, arg1, arg2, arg3);      // CALL [EAX+0x14] @004d855d
}
RE_REPLACE_SIG(0x004d8530, CWeatherParticleSystem_Draw, "sky", "8b410485c0");

// 0x004d8570 __thiscall(self, int32_t arg8, int32_t argC), RET 8, returns this.
// Base ctor: +0x00 = base vtable, +0x08/+0x0c = the two int params (rain/snow
// ctors pass their isSoftware/isPalettized pair), +0x04 = 1, density/material/
// materialHandle zeroed, then a one-time 360-entry sin/cos LUT at 0x005e0a50
// (FILD i; FMUL qword deg2rad; FSIN/FCOS; FSTP dwords), flag 0x005e0a48.
CWeatherParticleSystem *__attribute__((thiscall)) CWeatherParticleSystem_Ctor(CWeatherParticleSystem *self, int32_t arg8, int32_t argC)
{
    self->vtable         = g_Vtable_WeatherBase;   // 0x0053d440
    self->isHardwareD3D  = arg8;
    self->unk_0c         = argC;
    self->enabled        = 1;
    self->density        = 0.0f;
    self->material       = NULL;
    self->materialHandle = 0;
    if (g_WeatherLutBuilt == 0) {
        for (int32_t i = 0; i < 360; ++i) {
            ld a = (ld)i * (ld)g_Double_DegToRad;            // FILD dword; FMUL qword
            g_SinCosLUT_5e0a50[i].sinVal = (float)x87_fsin(a);
            g_SinCosLUT_5e0a50[i].cosVal = (float)x87_fcos(a);
        }
        g_WeatherLutBuilt = 1;
    }
    return self;
}
RE_REPLACE_SIG(0x004d8570, CWeatherParticleSystem_Ctor, "sky", "8b5424048b");

// 0x004d85f0 __thiscall(self, float fallSpeed), RET 4, returns 1. The original
// stores raw immediates (0xC7 41 xx ..) - listed with the bits and the named
// field under each. fallSpeed (+0x68) is the stack arg: rain 80.0f, snow 65.0f.
int32_t __attribute__((thiscall)) CWeatherParticleSystem_InitDefaultPhysicsParams(CWeatherParticleSystem *self, float fallSpeed)
{
    self->spawnRadius        = 400.0f;              // +0x48  0x43c80000
    self->fallSpeed          = fallSpeed;           // +0x68  arg
    self->respawnCounter     = 0;                   // +0x64
    self->colorUpdateCounter = 0;                   // +0x90
    self->warmupFrames       = 0.0f;                // +0x40
    self->smoothFactor       = 0.0f;                // +0x3c
    self->spawnRadiusSq      = 160000.0f;           // +0x4c  0x481c4000 (=400*400)
    self->invSpawnRadiusSq   = u2f(0x369d4952u);    // +0x50  ~1/160000f
    self->respawnBaseY       = 300.0f;              // +0x54  0x43960000
    self->floorY             = 50.0f;               // +0x58  0x42480000
    self->ceilingHeight      = 250.0f;              // +0x5c  0x437a0000
    self->respawnJitterY     = 62.5f;               // +0x60  0x427a0000
    self->depthBucketScale   = u2f(0x38378034u);    // +0x6c  ~4.37e-5f
    self->windScale          = 80.0f;               // +0x44  0x42a00000 (immediate, not the arg)
    return 1;
}
RE_REPLACE_SIG(0x004d85f0, CWeatherParticleSystem_InitDefaultPhysicsParams, "sky", "8b442404c7");

// 0x004d8650 __thiscall(self, void *d3d, void *d3dDevice, int32_t rampSize),
// RET 0xc. Release the old material (vtable +0x08, same idiom as the base dtor
// above), clear +0x24/+0x28, bail with 1 when +0x08 == 0 (reply name d3dObj);
// build a 0x50-byte all-white D3DMATERIAL on the stack (REP STOSD 0x14, then
// dwords 1..12 and 17 = 1.0f, dword 19 = rampSize) and run the D3D2 sequence
// CreateMaterial (d3d vtable +0x14) / SetMaterial (material +0x0c) /
// GetHandle (material +0x14). 1 on success, 0 on any failing step.
int32_t __attribute__((thiscall)) CWeatherParticleSystem_CreateD3DMaterial(CWeatherParticleSystem *self, void *d3d, void *d3dDevice, int32_t rampSize)
{
    if (self->material != NULL) {
        void *mat = self->material;
        void **vtbl = *(void ***)mat;
        ((uint32_t (__stdcall *)(void *))vtbl[2])(mat);   // Release, vtable +0x08
        self->material = NULL;                            // zeroed INSIDE the branch (as in the dtor quirk)
    }
    self->materialHandle = 0;
    if (self->isHardwareD3D == 0)
        return 1;

    uint32_t mat[0x14];                                   // 0x50-byte D3DMATERIAL (dwSize 0x50 @0x004d86a7)
    for (int k = 0; k < 0x14; ++k)
        mat[k] = 0;                                       // REP STOSD count 0x14
    mat[0] = 0x50;                                        // dwSize
    for (int k = 1; k <= 12; ++k)
        mat[k] = 0x3f800000u;                             // diffuse/specular/ambient RGBAi = 1.0f
    mat[17] = 0x3f800000u;                                // power (+0x44) = 1.0f
    mat[19] = (uint32_t)rampSize;                         // dwRampSize (+0x4c)

    void **d3dVtbl = *(void ***)d3d;
    if (((int32_t (__stdcall *)(void *, void **, void *))d3dVtbl[5])(d3d, &self->material, NULL) != 0)
        return 0;                                         // CreateMaterial, +0x14
    void **matVtbl = *(void ***)self->material;
    if (((int32_t (__stdcall *)(void *, const uint32_t *))matVtbl[3])(self->material, mat) != 0)
        return 0;                                         // SetMaterial, +0x0c
    matVtbl = *(void ***)self->material;
    return ((int32_t (__stdcall *)(void *, void *, uint32_t *))matVtbl[5])(self->material, d3dDevice, &self->materialHandle) == 0 ? 1 : 0;  // GetHandle, +0x14
}
RE_REPLACE_SIG(0x004d8650, CWeatherParticleSystem_CreateD3DMaterial, "sky", "83ec505356");

// 0x004d8770 __thiscall(this UNUSED - ECX never read), RET 0x10. Linear ARGB
// ramp of `count` entries from colorA to colorB into `out`. x87 model verified
// against the body this session: r0/g0 of colorA are NEVER rounded (stay on the
// FPU stack), b0/a0/stepF and the four per-step deltas ARE stored as dwords;
// each output byte is ftol(acc * 255.0f) & 0xff, accumulated additively.
// count == 1 divides by zero ON PURPOSE (FDIVR 0.0f/0 -> +inf under the masked
// x87 default; STEP-3 watchlist item, do not "fix").
int32_t __attribute__((thiscall)) CWeatherParticleSystem_BuildPackedColorRamp(CWeatherParticleSystem *self, int32_t count, uint32_t colorA, uint32_t colorB, uint32_t *out)
{
    (void)self;
    const ld k = (ld)g_Float_0053d438;                    // 1/255f
    const ld S = (ld)g_Float_0053d43c;                    // 255.0f
    ld step = (ld)1.0f / (ld)(count - 1);                 // FILD (count-1); FDIVR - count==1 -> +inf
    ld r0 = (ld)((colorA >> 16) & 0xff) * k;              // unrounded (FPU stack)
    ld g0 = (ld)((colorA >> 8) & 0xff) * k;               // unrounded (FPU stack)
    float b0 = (float)((ld)(colorA & 0xff) * k);          // FSTP [ESP+0x58]
    float a0 = (float)((ld)(colorA >> 24) * k);           // FSTP [ESP+0x10]
    float stepF = (float)step;                            // FSTP [ESP+0x5c]
    ld r1 = (ld)((colorB >> 16) & 0xff) * k;
    ld g1 = (ld)((colorB >> 8) & 0xff) * k;
    ld b1 = (ld)(colorB & 0xff) * k;
    ld a1 = (ld)(colorB >> 24) * k;
    float dR = (float)((r1 - r0) * (ld)stepF);            // delta stored as dword
    float dG = (float)((g1 - g0) * (ld)stepF);
    float dB = (float)((b1 - (ld)b0) * (ld)stepF);
    float dA = (float)((a1 - (ld)a0) * (ld)stepF);

    if (count > 0) {
        ld r = r0, g = g0, b = (ld)b0, a = (ld)a0;        // g/r continue UNROUNDED from colorA
        int32_t n = count;
        do {
            uint32_t ca = (uint32_t)x87_ftol(a * S) & 0xff;
            uint32_t cr = (uint32_t)x87_ftol(r * S) & 0xff;
            uint32_t cg = (uint32_t)x87_ftol(g * S) & 0xff;
            uint32_t cb = (uint32_t)x87_ftol(b * S) & 0xff;
            r += (ld)dR;
            g += (ld)dG;
            b += (ld)dB;
            a += (ld)dA;
            *out++ = (ca << 24) | (cr << 16) | (cg << 8) | cb;
        } while (--n != 0);
    }
    return 1;
}
RE_REPLACE_SIG(0x004d8770, CWeatherParticleSystem_BuildPackedColorRamp, "sky", "83ec408b44");

// 0x004d8980 __thiscall(this UNUSED), RET 0xc. For each of `count` colours, call
// Palette_FindClosestColorIndex (0x00475a60) with ECX = c >> 16, EDX = c >> 8
// (UNMASKED - the callee masks), stack byte = c & 0xff (the original pushed EAX
// with only AL set; upper bytes stale - we pass 0, STEP-3 watchlist item).
int32_t __attribute__((thiscall)) CWeatherParticleSystem_BuildPaletteIndexRamp(CWeatherParticleSystem *self, int32_t count, const uint32_t *colors, uint8_t *out)
{
    (void)self;
    for (int32_t i = 0; i < count; ++i) {
        uint32_t c = colors[i];
        out[i] = Palette_FindClosestColorIndex(c >> 16, c >> 8, c & 0xff);
    }
    return 1;
}
RE_REPLACE_SIG(0x004d8980, CWeatherParticleSystem_BuildPaletteIndexRamp, "sky", "558b6c2408");
