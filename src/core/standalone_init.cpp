// M127d-10: start-up of the standalone exe (TASKS.md line "127d-10"). The whole file only
// exists with -DSTRAT_STANDALONE; in the proxy-DLL build this is an empty TU, the steps run
// in DllMain (src/loader/dinput_proxy.cpp) and re_startup (src/core/startup.cpp) instead.
//
// The proxy DllMain sequence and where each step is here:
//   DisableThreadLibraryCalls(inst)          - DLL-only, skipped (no DllMain in the exe)
//   crt_compat_set_lib_live(1)               - skipped: the exe has no 1998 SmartHeap/CRT
//                                              image to forward to; the compat bridges call
//                                              MinGW directly (lines 127d-5/6/7)
//   re_log_init()                            - kept, FIRST re_log below it
//   re_startup():
//     re_log(banner)                         - kept (standalone banner)
//     is_expected_build()                    - skipped: checks the 1998 exe bytes, which
//                                              only the proxy must not patch over
//     STRAT_RE_SELFTEST branch               - skipped: no 1998 entry point to patch, and
//                                              src/selftest + src/core/selftest.cpp are not
//                                              linked into the exe (build.ps1)
//     re_install_all()                       - hook install EXCLUDED by the line; its
//                                              non-hook steps are in Strat_StandaloneFramework
//     run marker + cursor repair             - kept: Strat_StandaloneRunMarker
//   DLL_PROCESS_DETACH: re_shutdown()        - kept via atexit (a crash leaves the marker,
//                                              exactly like TerminateProcess in the proxy)
// The full list with reasons: docs/standalone_link.md "Start-up of the exe".
//
// 128-fix-13a (session 327): Strat_ApplyExtraVtableFixups() below extends
// Strat_ApplyCodeFixups (generated, src/data/image.c) with the slots whose 1998
// target is a LAB_ block: check_hooks rule (a) cannot hook those, so the
// generated table leaves them at the raw 1998 VA (which lands in zeroed
// .o_resv in this exe). Rebuilt bodies live inside #ifdef STRAT_STANDALONE in
// their subsystem files; this table wires their pointers into the .o_rdata
// slot VAs at start-up. Completed by 128-fix-13b..13d: with 13d (session 339)
// every unresolved slot of all 48 fptr tables that have one is a row here
// (docs/standalone_link.md, "Coverage verification"); only the initterm stub
// list fptr_0053f004 stays raw, by design.
#include "re.h"

#ifdef STRAT_STANDALONE

#include "crt_compat.h" // crt_compat_init_fpu: FLDCW 0x027f, the MSVC 6 CRT default
#include "runtime_image.h" // Strat_LoadRuntimeImage (zero-asset runtime PE/resource loader)
#include "../debug/headless_sim.h"
#include <stdlib.h>     // atexit
#include <string.h>     // memcpy
#include <mmsystem.h>   // timeBeginPeriod/timeEndPeriod (140c; -lwinmm is linked)

// generated into src/data/image.c by tools/scripts/gen_data.py (TASKS.md line 127d-9)
extern "C" void Strat_ApplyCodeFixups(void);
extern "C" void *const strat_re_callee_0x0040ffa0;
// src/core/re.cpp: re_install_all's non-hook prologue (crash filter, main tid, watchdog)
extern "C" void Strat_StandaloneFramework(void);
// src/core/startup.cpp: re_startup's run-marker + cursor-repair step, and its
// DLL_PROCESS_DETACH side (re_shutdown)
void Strat_StandaloneRunMarker(void);
void Strat_StandaloneRunMarkerEnd(void);

// ---------------------------------------------------------------------------
// 128-fix-13a: the hand-written slot table (one row per .o_rdata slot whose
// target was rebuilt standalone-only; rows generated from
// `python tools/scripts/gen_data.py --list-code-ptrs`, see RE_NOTES session
// 327). Prototypes match the definitions in the subsystem files exactly.
// ---------------------------------------------------------------------------
extern "C" {
void __attribute__((thiscall)) NetPacketHandler_Update_Noop_00407bd0(void *self, void *transport);
void __attribute__((thiscall)) NetPacketHandler_SendHook_Noop_00407be0(
    void *self, void *transport, void *pDpidFrom, void *pDpidTo, uint32_t opcode, void *pBody);
void *__attribute__((thiscall)) NetPacketHandler_ScalarDeletingDtor_Base_0040b120(
    void *self, uint32_t flags);
void *__attribute__((thiscall)) CBitStreamBuffer_ScalarDeletingDtor2_0041e910(
    void *self, uint32_t flags);
void CrtPurecall_00528770(void);
// 128-fix-13a batch B1 (net_opcodes.cpp): the first six HandlePacket slots.
uint32_t __attribute__((thiscall)) NetPacketHandler_ProcessAcks_00407bf0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_PlayerTableMessages_00407e50(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_ForwardToSyncManager_004081b0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_StoreRemotePlayerPos_004083f0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_ApplyStateToEntity_004086e0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_AlwaysAccept_00408a80(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
// 128-fix-13a batch B2 (net_opcodes.cpp): ten more slots.
uint32_t __attribute__((thiscall)) NetPacketHandler_AppendDynArrayElement_0040b7f0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_ForwardKeepAlive_0040c040(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_SetFlag10_0040c2b0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
void __attribute__((thiscall)) NetPacketHandler_PostSendStampQueueCount_0040c7f0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_PlayerHighWaterGates_0040d150(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_SetReadyOrStartBattle_0040d5e0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_PlaySoundPosPayload_0040e800(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_SessionStateSendText_0040eb00(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_SetSyncSlotFlag_0040ede0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_FrameHandlerSwitch_0040e410(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
// 128-fix-13a batch B3 (net_opcodes.cpp): three more slots.
uint32_t __attribute__((thiscall)) NetPacketHandler_FileTransferPacket_004096a0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_RecordHighWater_0040b140(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_GameStatsCellWrite_0040d8c0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
// 128-fix-13a batch B4 (net_opcodes.cpp): five more slots.
uint32_t __attribute__((thiscall)) NetPacketHandler_JumpgateNetState_0040bdd0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_EntityNetStateOrTick_0040a990(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_GameStatsCellWrite2_0040da30(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_PoolQueuePush_0040de80(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_BattleStateToLog_0040f1e0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
// 128-fix-13a batch B5 (net_opcodes.cpp).
uint32_t __attribute__((thiscall)) NetPacketHandler_TransformQueueInsert_0040c4e0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_EntityDamageStamp_0040cce0(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
uint32_t __attribute__((thiscall)) NetPacketHandler_FileTransferUpdate_00409d50(
    void *self, void *transport);
uint32_t __attribute__((thiscall)) NetPacketHandler_ReregisterNetIds_0040b8d0(
    void *self, void *a2);
uint32_t __attribute__((thiscall)) NetPacketHandler_FortressShieldHit_00408e00(
    void *self, void *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody);
// 128-fix-13b (session 328, entities.cpp): CStaticEntity/CWorld*Entity family and
// LedgeBuilder standalone bodies; tables fptr_0053c2f8/318/330/350 and fptr_0053c3d0.
void __attribute__((naked)) StaticEntity_ForwardToDerivedSlot4_00463990(void);
void *__attribute__((thiscall)) StaticEntity_ScalarDeletingDtor_004639a0(
    void *self, uint32_t flags);
void __attribute__((thiscall)) PopupTurret_FirePhaseAccumulate_00463e40(void *self);
uint32_t __attribute__((thiscall)) PopupTurret_SpawnPosition_00463eb0(void *self, float *pPos3);
void *__attribute__((thiscall)) LedgeBuilder_Build_00464d00(
    void *self, float cellSize, float yScale);
void __attribute__((thiscall)) StaticEntity_Update_00463a60(void *self);
uint32_t __attribute__((thiscall)) Turret_ComputeSpawnPos_00463ac0(void *self, float *pOut3);
void __attribute__((thiscall)) Turret_FireProjectile_00463c90(void *self, const float *pAim3);
void __attribute__((thiscall)) PopupTurret_FireProjectile_00463f20(void *self, const float *pAim3);
void __attribute__((thiscall)) StaticEntity_TakeDamage_00465c90(void *self, const float *pPos3,
                                                                float damage);
void __attribute__((thiscall)) StaticEntity_AmbientSpawn_00465e90(void *self);
uint32_t __attribute__((thiscall)) LedgeBuilder_ExtractMergedPoints_00464d40(
    void *self, void *arg1, const uint8_t **ppOutBuf, uint32_t *pOutCount, uint32_t arg4);
uint32_t __attribute__((thiscall)) LedgeBuilder_ExtractFilteredPoints_00461f10(
    void *self, float minRecY, uint32_t *pOutPair, uint32_t arg3);
uint32_t __attribute__((thiscall)) LedgeBuilder_BuildCellGrid_00464f20(void *self);
uint32_t __attribute__((thiscall)) LedgeBuilder_MarkSharedEdges_004653f0(
    void *self, uint32_t arg1);
uint32_t __attribute__((thiscall)) LedgeBuilder_PairSharedEdges_004656e0(void *self);
// 128-fix-13c (session 329, heightfield.cpp): CHeightfieldGrid base/top/bottom
// vtables fptr_0053cdf8/0053ce28/0053ce58.
long double __attribute__((thiscall)) HF_BaseGetHeight_00495440(void *self, int32_t gx, int32_t gz);
void __attribute__((thiscall)) HF_ClearHeights_004970d0(void *self);
long double __attribute__((thiscall)) HF_TopBottomGetHeight_00497290(void *self, int32_t gx, int32_t gz);
void __attribute__((thiscall)) HF_BaseOffsetNonZeroHeights_00495700(void *self, float delta);
void __attribute__((thiscall)) HF_BaseClearHeights_00495680(void *self);
void __attribute__((thiscall)) HF_BaseSetHeight_004956b0(void *self, int32_t gx, int32_t gz, float v);
long double __attribute__((thiscall)) CCollisionObject_GetHeightZero_0048df70(void *self, uint32_t a1, uint32_t a2);
uint32_t __attribute__((thiscall)) CJumpgateMeshBuilder_ReturnZero_004a0c00(void *self, uint32_t a1, uint32_t a2);
void *__attribute__((thiscall)) MeshGeomExtractor_VirtualDtor_00492070(void *self, uint32_t flags);
void *__attribute__((thiscall)) MeshGeomExtractor_VtBuildHeightfield_004921a0(void *self, float cellSize, uint32_t p2Bits);
int32_t __attribute__((thiscall)) HF_BaseWriteData_00496a80(void *self, void *stream);
int32_t __attribute__((thiscall)) HF_BaseReadData_00496ad0(void *self, void *stream);
int32_t __attribute__((thiscall)) HF_TopBottomWriteHeader_00497370(void *self, void *stream);
int32_t __attribute__((thiscall)) HF_TopBottomReadHeader_004973e0(void *self, void *stream);
int32_t __attribute__((thiscall)) HF_TopBottomWriteData_00497440(void *self, void *stream);
int32_t __attribute__((thiscall)) HF_TopBottomReadData_004974c0(void *self, void *stream);
// 128-fix-13c batch 9 (session 335, heightfield.cpp): the heightfield vtable
// +0x18 "raycast" slot shared by the base (0x0053ce10) and top (0x0053ce40) grids.
int32_t __attribute__((thiscall)) HF_RaycastSegmentToSurface_00495840(
    void *self, void *p1, void *p2, void *outHit);
// 128-fix-13c batch 10 (session 336, heightfield.cpp): the BOTTOM grid's own
// +0x18 raycast body (slot 0x0053ce70).
int32_t __attribute__((thiscall)) HF_RaycastSegmentToSurface_00497700(
    void *self, void *p1, void *p2, void *outHit);
// 128-fix-13c batch 5 (session 331): collision-table slots (world.cpp bodies).
int32_t __attribute__((thiscall)) CCollisionObjectDerived_EnsureDebugBuffers_004946d0(
    void *self, void *pD3D, void *pDev, void *a3, uint32_t a4);
int32_t __attribute__((thiscall)) CCollisionObjectDerived_RenderDebugDraw_00494730(
    void *self, void *pDev, void *pViewport, int32_t bHighlight);
int32_t __attribute__((thiscall)) CCollisionObject_ForEachContourCallSlot8_00493050(
    void *self, void *a1);
long double __attribute__((thiscall)) CCollisionObjectDerived_GetHeightBilinear_00494100(
    void *self, float x, float z);
// 128-fix-13c batch 7 (session 333): entry-3 slots of both collision tables
// (world.cpp bodies).
int32_t __attribute__((thiscall)) CCollisionObject_TestPointBoxAndHeightfield_004931d0(
    void *self, void *a1, const float *pXZ, void *a2);
int32_t __attribute__((thiscall)) CCollisionObjectDerived_TestSegmentBoxAndHeightfield_004943a0(
    void *self, const float *q, const float *p, float *outPos);
// 128-fix-13c batch 8 (session 334): collision entry-8 slots of ccc8/cd78
// (world.cpp body, one target, two slots).
int32_t __attribute__((thiscall)) CCollisionObject_TestSegmentWallReflect_0048df80(
    void *self, float *probe, void *poly);
int32_t __attribute__((thiscall)) CCollisionObject_BuildFortressContourEdges_00492da0(
    void *self, void *fort);
int32_t __attribute__((thiscall)) CCollisionObjectDerived_TestSegmentWallReflect_00493b10(
    void *self, float *probe, void *poly);
// 128-fix-13c batch 11 (session 337): fptr_0053ccc8 entry 2 (slot 0x0053ccd0),
// the jumpgate trigger-zone fortress test (world.cpp body).
int32_t __attribute__((thiscall)) CJumpgateObject_TestFortressTriggerZone_0048fc70(
    void *self, void *fort);
// 128-fix-13c batch 11 (session 337): fptr_0053ccc8 entry 3 (slot 0x0053ccd4),
// the jumpgate point-vs-pillars test (world.cpp body).
int32_t __attribute__((thiscall)) CJumpgateObject_TestPointPillars_00490520(
    void *self, const float *pStart, const float *pEnd, void *arg3);
// 128-fix-13c batch 12 (this session): fptr_0053ccc8 entries 4 and 7
// (slots 0x0053ccd8 / 0x0053cce4), world.cpp bodies.
int32_t __attribute__((thiscall)) CJumpgateObject_TestProbeSegmentAndReflect_00491330(
    void *self, float *probe);
int32_t __attribute__((thiscall)) CJumpgateObject_RenderDebugWireframe_00491ca0(
    void *self, void *pD3DDev, uint32_t hMatrix, int bRenderHeightfield);
// 128-fix-13c batch 6 (session 332): MeshColliderBuilder vtable slots (terrain.cpp bodies).
int32_t __attribute__((thiscall)) MeshColliderBuilder_SliceEdgesByPlaneY_00462860(
    void *self, float planeY);
int32_t __attribute__((thiscall)) MeshColliderBuilder_BuildTriangleEdgeRecords_00462500(
    void *self);
int32_t __attribute__((thiscall)) MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0(
    void *self);
// M140u-2 (session 541): RET 0x10 at every return (00461b9f/c10/c2b/c41/c5a/cc5/efb) -
// FOUR stack args, no 5th slot; the old 6-parameter spelling (pops 0x14) was wrong.
int32_t __attribute__((thiscall)) MeshColliderBuilder_BuildSlicedContourLoop_00461b70(
    void *self, float planeY, uint32_t *a2, uint32_t *a3, int32_t a4);
// 128-fix-13d (session 339, menu_widgets.cpp): the CMenu*Widget vtable cluster
// fptr_0053d840 (gen_data slots 0x0053d840..0x0053d97c). Batch 1: the shared
// thunks (event codes 1/2/4, sibling-slot-4 forward) and the two scalar
// deleting dtors. MenuWidget* == CMenuWidget* (sprite.h typedef).
void *__attribute__((thiscall)) CMenuWidget_ScalarDeletingDtor_004ef550(void *self, uint32_t flags);
void *__attribute__((thiscall)) CMenuLabelWidget_ScalarDeletingDtor_004ef750(void *self, uint32_t flags);
void __attribute__((thiscall)) CMenuWidget_NotifyCallback1_004efa10(void *self, uint32_t slotArg);
void __attribute__((thiscall)) CMenuWidget_SetEnabledAndNotify2_004ef9f0(void *self, uint32_t slotArg);
int __attribute__((thiscall)) CMenuWidget_TailNotify4_004efa50(void *self);  // F9a/A921p: plain RET (0x004efa5e), no stack arg
int __attribute__((thiscall)) CMenuWidget_RunNextSiblingSlot4_004efa60(void *self, void *a1, void *a2);
// 128-fix-13d batch 2 (menu_widgets.cpp): derived-widget vtable overrides.
void __attribute__((thiscall)) CMenuDropdownWidget_Slot0SyncTextAndRender_004f0b30(
    void *self, uint32_t color);
int __attribute__((thiscall)) CMenuSliderWidget_OnClickOpenPopup_004f1620(
    void *self, uint32_t slotArg);
// 128-fix-13d batch 3 (menu_widgets.cpp): multi-dropdown entry 0, fort-selector
// OnClick.
void __attribute__((thiscall)) CMenuMultiColumnDropdownWidget_Slot0TextSyncAndSecondaryDraw_004f0bd0(
    void *self, uint32_t arg1);
int __attribute__((thiscall)) CMenuFortSelectorWidget_OnClickOpenPopup_004f16e0(
    void *self, uint32_t slotArg);
// 128-fix-13d batch 4 (menu_widgets.cpp): fort-selector entry 0.
void __attribute__((thiscall)) CMenuFortSelectorWidget_Slot0RefreshAndRender_004f0f90(
    void *self, uint32_t color);
// 128-fix-13d batch 5 (menu_widgets.cpp): file-list-box entry 0.
void __attribute__((thiscall)) CMenuFileListBoxWidget_Slot0LayoutAndRender_004f0d30(
    void *self, void *surface);
// 128-fix-13d batch 6 (menu_widgets.cpp): file-list-box entry 2.
int __attribute__((thiscall)) CMenuFileListBoxWidget_Slot2WheelAndClickSelect_004f1860(
    void *self, uint32_t slotArg);
// 128-fix-13d batch 7 (menu_widgets.cpp): action-widget mode dispatcher.
int __attribute__((thiscall)) CMenuActionWidget_ModeSwitchOnClick_004f1170(
    void *self, uint32_t slotArg);
// 128-fix-13d batch 8 (crt_compat.cpp): the fptr_0054121c CRT C-initializer
// list - loud stubs (the standalone CRT init is MinGW's own).
void CrtInitSmartHeapCtlBlock_005284f0(void);
void CrtInitSmartHeapHandleTable_005295a0(void);
void CrtInitObjectHook_0052a070(void);
// 127g-7a (component.cpp): 14 rebuilt tick behaviours.
void __attribute__((thiscall)) Comp_TickBehavior_Compass(void *self);      // 0x00446860
void __attribute__((thiscall)) Comp_TickBehavior_Oscillate(void *self);    // 0x00446c10
void __attribute__((thiscall)) Comp_TickBehavior_TwoParam(void *self);     // 0x00446fa0
void __attribute__((thiscall)) Comp_TickBehavior_StepSequence(void *self); // 0x00448ef0
void __attribute__((thiscall)) Comp_TickBehavior_Actuator(void *self);     // 0x00449900
void __attribute__((thiscall)) Comp_TickBehavior_DualSensor(void *self);   // 0x0044a540
void __attribute__((thiscall)) Comp_TickBehavior_ThreeAxis(void *self);    // 0x0044aaf0
void __attribute__((thiscall)) Comp_TickBehavior_TwoChannel(void *self);   // 0x0044ad10
void __attribute__((thiscall)) Comp_TickBehavior_Perimeter(void *self);    // 0x0044ba10
void __attribute__((thiscall)) Comp_TickBehavior_Cyclic(void *self);       // 0x0044c5e0
void __attribute__((thiscall)) Comp_TickBehavior_Periodic(void *self);     // 0x0044ca90
void __attribute__((thiscall)) Comp_TickBehavior_DualSequence(void *self); // 0x0044d080
void __attribute__((thiscall)) Comp_TickBehavior_TimedPulse(void *self);   // 0x0044d330
void __attribute__((thiscall)) Comp_TickBehavior_Proximity(void *self);    // 0x0044dac0
}

// M142l-6 (session 573, sky.cpp): weather particle-system vtable bodies (the rows are
// at their slot VAs at the end of the table). sky.h owns the class definitions; the
// incomplete types here mangle identically, so these declarations bind to sky.cpp.
struct CWeatherParticleSystem; struct CRainWeatherSystem; struct CSnowWeatherSystem;
int32_t __attribute__((thiscall)) CRainWeatherSystem_SetParticleDensity(CRainWeatherSystem *self, float density);
int32_t __attribute__((thiscall)) CRainWeatherSystem_InitializeParticlesThunk(CRainWeatherSystem *self, void *viewMat, const float *camPos);
int32_t __attribute__((thiscall)) CRainWeatherSystem_DrawHardware(CRainWeatherSystem *self, void *device, void *arg2, const float *m);
int32_t __attribute__((thiscall)) CSnowWeatherSystem_SetParticleDensity(CSnowWeatherSystem *self, float density);
int32_t __attribute__((thiscall)) CSnowWeatherSystem_InitializeParticles(CSnowWeatherSystem *self, void *viewMat, const float *camPos);
int32_t __attribute__((thiscall)) CSnowWeatherSystem_DrawHardware(CSnowWeatherSystem *self, void *device, void *arg2, const float *m);
int32_t __attribute__((thiscall)) CWeatherParticleSystem_DrawSoftwareStub(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3);
int32_t __attribute__((thiscall)) CWeatherParticleSystem_InitParticlesNoop(CWeatherParticleSystem *self, void *viewMat, const float *camPos);
int32_t __attribute__((thiscall)) CWeatherParticleSystem_RenderSetupNoop(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3, void *arg4);
int32_t __attribute__((thiscall)) CWeatherParticleSystem_Draw(CWeatherParticleSystem *self, void *arg1, void *arg2, void *arg3);
static const struct { unsigned va; void *fn; } strat_extra_vt_fixups[] = {
    { 0x0053b108, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b10c, (void *)&NetPacketHandler_ProcessAcks_00407bf0 },
    { 0x0053b110, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b114, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b118, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b120, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b124, (void *)&CrtPurecall_00528770 },
    { 0x0053b128, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b12c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b130, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b148, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b14c, (void *)&NetPacketHandler_PlayerTableMessages_00407e50 },
    { 0x0053b150, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b154, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b158, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b170, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b174, (void *)&NetPacketHandler_ForwardToSyncManager_004081b0 },
    { 0x0053b178, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b17c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b180, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b198, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b19c, (void *)&NetPacketHandler_StoreRemotePlayerPos_004083f0 },
    { 0x0053b1a0, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b1a4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b1a8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b1c0, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b1c4, (void *)&NetPacketHandler_ApplyStateToEntity_004086e0 },
    { 0x0053b1c8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b1cc, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b1d0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b1e8, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b1f0, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b1f4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b1f8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b210, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b214, (void *)&NetPacketHandler_AlwaysAccept_00408a80 },
    { 0x0053b218, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b21c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b220, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b240, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b244, (void *)&NetPacketHandler_FortressShieldHit_00408e00 },
    { 0x0053b248, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b24c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b250, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b258, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b260, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b264, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b268, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b270, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b278, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b27c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b280, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b29c, (void *)&NetPacketHandler_FileTransferPacket_004096a0 },
    { 0x0053b2a0, (void *)&NetPacketHandler_FileTransferUpdate_00409d50 },
    { 0x0053b2a4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b2a8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b2c0, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b2c4, (void *)&NetPacketHandler_EntityNetStateOrTick_0040a990 },
    { 0x0053b2c8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b2cc, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b2d0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b2e8, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b2f0, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b2f4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b2f8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b310, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b314, (void *)&NetPacketHandler_RecordHighWater_0040b140 },
    { 0x0053b318, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b31c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b320, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b354, (void *)&NetPacketHandler_AppendDynArrayElement_0040b7f0 },
    { 0x0053b358, (void *)&NetPacketHandler_ReregisterNetIds_0040b8d0 },
    { 0x0053b35c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b360, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b378, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b37c, (void *)&NetPacketHandler_JumpgateNetState_0040bdd0 },
    { 0x0053b380, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b384, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b388, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b3a0, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b3a4, (void *)&NetPacketHandler_ForwardKeepAlive_0040c040 },
    { 0x0053b3a8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b3ac, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b3b0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b3c8, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b3cc, (void *)&NetPacketHandler_SetFlag10_0040c2b0 },
    { 0x0053b3d0, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b3d4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b3d8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b3f0, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b3f4, (void *)&NetPacketHandler_TransformQueueInsert_0040c4e0 },
    { 0x0053b3f8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b3fc, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b400, (void *)&NetPacketHandler_PostSendStampQueueCount_0040c7f0 },
    { 0x0053b418, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b41c, (void *)&NetPacketHandler_EntityDamageStamp_0040cce0 },
    { 0x0053b420, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b424, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b428, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b440, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b444, (void *)&NetPacketHandler_PlayerHighWaterGates_0040d150 },
    { 0x0053b448, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b44c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b450, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b468, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b46c, (void *)&NetPacketHandler_SetReadyOrStartBattle_0040d5e0 },
    { 0x0053b470, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b474, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b478, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b490, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b494, (void *)&NetPacketHandler_GameStatsCellWrite_0040d8c0 },
    { 0x0053b498, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b49c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4a0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4a8, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b4ac, (void *)&NetPacketHandler_GameStatsCellWrite2_0040da30 },
    { 0x0053b4b0, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b4b4, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4b8, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4d4, (void *)&NetPacketHandler_PoolQueuePush_0040de80 },
    { 0x0053b4d8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b4dc, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4e0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b4f8, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b4fc, (void *)&NetPacketHandler_FrameHandlerSwitch_0040e410 },
    { 0x0053b500, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b504, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b508, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b538, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b53c, (void *)&NetPacketHandler_PlaySoundPosPayload_0040e800 },
    { 0x0053b540, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b544, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b548, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b560, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b564, (void *)&NetPacketHandler_SessionStateSendText_0040eb00 },
    { 0x0053b568, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b56c, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b570, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b588, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b58c, (void *)&NetPacketHandler_SetSyncSlotFlag_0040ede0 },
    { 0x0053b590, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b594, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b598, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b5b0, (void *)&NetPacketHandler_ScalarDeletingDtor_Base_0040b120 },
    { 0x0053b5b4, (void *)&NetPacketHandler_BattleStateToLog_0040f1e0 },
    { 0x0053b5b8, (void *)&NetPacketHandler_Update_Noop_00407bd0 },
    { 0x0053b5bc, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b5c0, (void *)&NetPacketHandler_SendHook_Noop_00407be0 },
    { 0x0053b5dc, (void *)&CrtPurecall_00528770 },
    { 0x0053b734, (void *)&CBitStreamBuffer_ScalarDeletingDtor2_0041e910 },
    // 128-fix-13b batch A (session 328): turret-family dtor/thunk, the two popup
    // slots and the LedgeBuilder Build slot.
    { 0x0053c2f8, (void *)&StaticEntity_ScalarDeletingDtor_004639a0 },
    { 0x0053c318, (void *)&StaticEntity_ScalarDeletingDtor_004639a0 },
    { 0x0053c320, (void *)&StaticEntity_ForwardToDerivedSlot4_00463990 },
    { 0x0053c330, (void *)&StaticEntity_ScalarDeletingDtor_004639a0 },
    { 0x0053c340, (void *)&PopupTurret_FirePhaseAccumulate_00463e40 },
    { 0x0053c344, (void *)&PopupTurret_SpawnPosition_00463eb0 },
    { 0x0053c350, (void *)&StaticEntity_ScalarDeletingDtor_004639a0 },
    { 0x0053c3d4, (void *)&LedgeBuilder_Build_00464d00 },
    // 128-fix-13b batch B: the shared Update / ComputeSpawnPos / FireProjectile
    // trio of the world-turret (0x0053c2f8) and lava-vent (0x0053c350) tables;
    // Update is also the popup table's entry 2.
    { 0x0053c300, (void *)&StaticEntity_Update_00463a60 },
    { 0x0053c30c, (void *)&Turret_ComputeSpawnPos_00463ac0 },
    { 0x0053c310, (void *)&Turret_FireProjectile_00463c90 },
    { 0x0053c338, (void *)&StaticEntity_Update_00463a60 },
    { 0x0053c358, (void *)&StaticEntity_Update_00463a60 },
    { 0x0053c364, (void *)&Turret_ComputeSpawnPos_00463ac0 },
    { 0x0053c368, (void *)&Turret_FireProjectile_00463c90 },
    { 0x0053c348, (void *)&PopupTurret_FireProjectile_00463f20 },  // batch C
    // 128-fix-13b batch D: TakeDamage (entry 3, all four tables) and the
    // ambient-spawn slot 4 of the world/lava + base tables.
    { 0x0053c304, (void *)&StaticEntity_TakeDamage_00465c90 },
    { 0x0053c308, (void *)&StaticEntity_AmbientSpawn_00465e90 },
    { 0x0053c324, (void *)&StaticEntity_TakeDamage_00465c90 },
    { 0x0053c328, (void *)&StaticEntity_AmbientSpawn_00465e90 },
    { 0x0053c33c, (void *)&StaticEntity_TakeDamage_00465c90 },
    { 0x0053c35c, (void *)&StaticEntity_TakeDamage_00465c90 },
    { 0x0053c360, (void *)&StaticEntity_AmbientSpawn_00465e90 },
    { 0x0053c3d8, (void *)&LedgeBuilder_ExtractMergedPoints_00464d40 },  // batch E
    { 0x0053c3dc, (void *)&LedgeBuilder_ExtractFilteredPoints_00461f10 },
    { 0x0053c3e0, (void *)&LedgeBuilder_BuildCellGrid_00464f20 },  // batch F
    { 0x0053c3e4, (void *)&LedgeBuilder_MarkSharedEdges_004653f0 },
    { 0x0053c3e8, (void *)&LedgeBuilder_PairSharedEdges_004656e0 },
    // 128-fix-13c batch 1 (heightfield.cpp): CHeightfieldGrid base (fptr_0053cdf8)
    // and top/bottom (fptr_0053ce28/0053ce58) method slots, read 0x0053ccc8..0x0053cf7c
    // from Ghidra THIS session.
    { 0x0053ce04, (void *)&HF_BaseOffsetNonZeroHeights_00495700 },   // +0x0c
    { 0x0053ce08, (void *)&HF_BaseGetHeight_00495440 },              // +0x10
    { 0x0053ce2c, (void *)&HF_ClearHeights_004970d0 },               // top +0x04
    { 0x0053ce5c, (void *)&HF_ClearHeights_004970d0 },               // bottom +0x04
    { 0x0053ce38, (void *)&HF_TopBottomGetHeight_00497290 },         // top +0x10
    { 0x0053ce68, (void *)&HF_TopBottomGetHeight_00497290 },         // bottom +0x10
    { 0x0053cdfc, (void *)&HF_BaseClearHeights_00495680 },           // base +0x04
    { 0x0053ce00, (void *)&HF_BaseSetHeight_004956b0 },              // base +0x08
    { 0x0053ccdc, (void *)&CCollisionObject_GetHeightZero_0048df70 },// ccc8 entry 5
    { 0x0053cd8c, (void *)&CCollisionObject_GetHeightZero_0048df70 },// cd78 entry 5
    { 0x0053cf64, (void *)&CJumpgateMeshBuilder_ReturnZero_004a0c00 },// cf60 entry 1
    { 0x0053cd20, (void *)&MeshGeomExtractor_VirtualDtor_00492070 },  // extractor entry 0
    { 0x0053cd24, (void *)&MeshGeomExtractor_VtBuildHeightfield_004921a0 }, // extractor entry 1
    { 0x0053ce1c, (void *)&HF_BaseWriteData_00496a80 },               // base +0x24
    { 0x0053ce20, (void *)&HF_BaseReadData_00496ad0 },                // base +0x28
    { 0x0053ce44, (void *)&HF_TopBottomWriteHeader_00497370 },        // top +0x1c
    { 0x0053ce74, (void *)&HF_TopBottomWriteHeader_00497370 },        // bottom +0x1c
    { 0x0053ce48, (void *)&HF_TopBottomReadHeader_004973e0 },       // top +0x20
    { 0x0053ce78, (void *)&HF_TopBottomReadHeader_004973e0 },       // bottom +0x20
    { 0x0053ce4c, (void *)&HF_TopBottomWriteData_00497440 },        // top +0x24
    { 0x0053ce7c, (void *)&HF_TopBottomWriteData_00497440 },        // bottom +0x24
    { 0x0053ce50, (void *)&HF_TopBottomReadData_004974c0 },         // top +0x28
    { 0x0053ce80, (void *)&HF_TopBottomReadData_004974c0 },         // bottom +0x28
    { 0x0053ce10, (void *)&HF_RaycastSegmentToSurface_00495840 },    // base +0x18
    { 0x0053ce40, (void *)&HF_RaycastSegmentToSurface_00495840 },    // top +0x18
    { 0x0053ce70, (void *)&HF_RaycastSegmentToSurface_00497700 },    // bottom +0x18
    // 128-fix-13c batch 5 (session 331): fptr_0053cda0 entries 6 and 7.
    { 0x0053cdb8, (void *)&CCollisionObjectDerived_EnsureDebugBuffers_004946d0 },
    { 0x0053cdbc, (void *)&CCollisionObjectDerived_RenderDebugDraw_00494730 },
    // fptr_0053cd78/cda0 entry 4 (one body, two slots).
    { 0x0053cd88, (void *)&CCollisionObject_ForEachContourCallSlot8_00493050 },
    { 0x0053cdb0, (void *)&CCollisionObject_ForEachContourCallSlot8_00493050 },
    // fptr_0053cda0 entry 5 (derived GetHeight).
    { 0x0053cdb4, (void *)&CCollisionObjectDerived_GetHeightBilinear_00494100 },
    // 128-fix-13c batch 6 (session 332): fptr_0053cf60 entries vtable +0x08..+0x18.
    { 0x0053cf68, (void *)&MeshColliderBuilder_BuildSlicedContourLoop_00461b70 },
    { 0x0053cf70, (void *)&MeshColliderBuilder_BuildTriangleEdgeRecords_00462500 },
    { 0x0053cf74, (void *)&MeshColliderBuilder_SliceEdgesByPlaneY_00462860 },
    { 0x0053cf78, (void *)&MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0 },
    // 128-fix-13c batch 7 (session 333): collision entry-3 slots, table values
    // read from Ghidra read_memory of 0x0053ccc8.. THIS session.
    { 0x0053cd84, (void *)&CCollisionObject_TestPointBoxAndHeightfield_004931d0 }, // cd78 +0x0c
    { 0x0053cdac, (void *)&CCollisionObjectDerived_TestSegmentBoxAndHeightfield_004943a0 }, // cda0 +0x0c
    // 128-fix-13c batch 8 (session 334): entry-8 of fptr_0053ccc8 and
    // fptr_0053cd78 (base class wall test). Slot values re-read THIS session
    // (Ghidra read_memory 0x0053ccc8 len 0x1C0 + gen_data --list-code-ptrs).
    { 0x0053cce8, (void *)&CCollisionObject_TestSegmentWallReflect_0048df80 }, // ccc8 entry 8
    { 0x0053cd98, (void *)&CCollisionObject_TestSegmentWallReflect_0048df80 }, // cd78 entry 8
    { 0x0053cd80, (void *)&CCollisionObject_BuildFortressContourEdges_00492da0 }, // cd78 entry 2
    { 0x0053cda8, (void *)&CCollisionObject_BuildFortressContourEdges_00492da0 }, // cda0 entry 2
    // cda0 entry 8 (derived wall test), slot value re-read THIS session.
    { 0x0053cdc0, (void *)&CCollisionObjectDerived_TestSegmentWallReflect_00493b10 },
    // 128-fix-13c batch 11 (session 337): ccc8 entry 2, slot value re-read
    // THIS session (Ghidra read_memory 0x0053ccc8 len 0x24 -> 0x0048fc70).
    { 0x0053ccd0, (void *)&CJumpgateObject_TestFortressTriggerZone_0048fc70 }, // ccc8 entry 2
    { 0x0053ccd4, (void *)&CJumpgateObject_TestPointPillars_00490520 }, // ccc8 entry 3
    // 128-fix-13c batch 12 (this session): ccc8 entries 4 and 7 (world.cpp
    // bodies; entry-4 slot value from gen_data/session-337 vtable dump).
    { 0x0053ccd8, (void *)&CJumpgateObject_TestProbeSegmentAndReflect_00491330 }, // ccc8 entry 4
    { 0x0053cce4, (void *)&CJumpgateObject_RenderDebugWireframe_00491ca0 }, // ccc8 entry 7
    // 128-fix-13d batch 1 (session 339, menu_widgets.cpp bodies): the widget
    // vtable cluster fptr_0053d840. Slot VAs + 1998 targets from the
    // gen_data.py --list-code-ptrs run THIS session. Shared thunks repeat:
    // 0x004efa50 (TailNotify4) slots 3/11/19/75, 0x004efa60 (sibling slot 4)
    // slots 4/12/20/76.
    { 0x0053d840, (void *)&CMenuWidget_NotifyCallback1_004efa10 },            // entry 0
    { 0x0053d844, (void *)&CMenuWidget_SetEnabledAndNotify2_004ef9f0 },       // entry 1
    { 0x0053d84c, (void *)&CMenuWidget_TailNotify4_004efa50 },                // entry 3
    { 0x0053d850, (void *)&CMenuWidget_RunNextSiblingSlot4_004efa60 },        // entry 4
    { 0x0053d85c, (void *)&CMenuWidget_ScalarDeletingDtor_004ef550 },         // entry 7 (base dtor)
    { 0x0053d86c, (void *)&CMenuWidget_TailNotify4_004efa50 },                // entry 11
    { 0x0053d870, (void *)&CMenuWidget_RunNextSiblingSlot4_004efa60 },        // entry 12
    { 0x0053d88c, (void *)&CMenuWidget_TailNotify4_004efa50 },                // entry 19
    { 0x0053d890, (void *)&CMenuWidget_RunNextSiblingSlot4_004efa60 },        // entry 20
    { 0x0053d96c, (void *)&CMenuWidget_TailNotify4_004efa50 },                // entry 75
    { 0x0053d970, (void *)&CMenuWidget_RunNextSiblingSlot4_004efa60 },        // entry 76
    { 0x0053d97c, (void *)&CMenuLabelWidget_ScalarDeletingDtor_004ef750 },    // entry 79 (label dtor)
    // 128-fix-13d batch 2: dropdown vtable entry 0 and slider entry 2.
    { 0x0053d900, (void *)&CMenuDropdownWidget_Slot0SyncTextAndRender_004f0b30 }, // entry 48
    { 0x0053d8c8, (void *)&CMenuSliderWidget_OnClickOpenPopup_004f1620 },          // entry 34
    // 128-fix-13d batch 3: multi-dropdown entry 0, fort-selector entry 2.
    { 0x0053d8e0, (void *)&CMenuMultiColumnDropdownWidget_Slot0TextSyncAndSecondaryDraw_004f0bd0 }, // entry 40
    { 0x0053d8a8, (void *)&CMenuFortSelectorWidget_OnClickOpenPopup_004f16e0 },     // entry 26
    // 128-fix-13d batch 4: fort-selector entry 0.
    { 0x0053d8a0, (void *)&CMenuFortSelectorWidget_Slot0RefreshAndRender_004f0f90 }, // entry 24
    // 128-fix-13d batch 5: file-list-box entry 0.
    { 0x0053d860, (void *)&CMenuFileListBoxWidget_Slot0LayoutAndRender_004f0d30 },   // entry 8
    // 128-fix-13d batch 6: file-list-box entry 2.
    { 0x0053d868, (void *)&CMenuFileListBoxWidget_Slot2WheelAndClickSelect_004f1860 }, // entry 10
    // 128-fix-13d batch 7: action-widget entry 2.
    { 0x0053d948, (void *)&CMenuActionWidget_ModeSwitchOnClick_004f1170 },             // entry 66
    // 128-fix-13d batch 8 (crt_compat.cpp): fptr_0054121c CRT C-initializer
    // list, all three slots -> loud stubs (the standalone CRT/heap init runs
    // through MinGW startup; these must never execute - see crt_compat.cpp).
    { 0x0054121c, (void *)&CrtInitSmartHeapCtlBlock_005284f0 },       // entry 0
    { 0x00541220, (void *)&CrtInitSmartHeapHandleTable_005295a0 },    // entry 1
    { 0x00541224, (void *)&CrtInitObjectHook_0052a070 },              // entry 2
    // 127g-6: 35 __purecall slots (0x00528770) in weather base, CVirtualFile,
    // observer lists, CFileManagerBase, PopupBase, and modal base vtables.
    { 0x0053d454, (void *)&CrtPurecall_00528770 },
    { 0x0053d458, (void *)&CrtPurecall_00528770 },
    { 0x0053d50c, (void *)&CrtPurecall_00528770 },
    { 0x0053d510, (void *)&CrtPurecall_00528770 },
    { 0x0053d514, (void *)&CrtPurecall_00528770 },
    { 0x0053d518, (void *)&CrtPurecall_00528770 },
    { 0x0053d51c, (void *)&CrtPurecall_00528770 },
    { 0x0053d528, (void *)&CrtPurecall_00528770 },
    { 0x0053d534, (void *)&CrtPurecall_00528770 },
    { 0x0053d538, (void *)&CrtPurecall_00528770 },
    { 0x0053d53c, (void *)&CrtPurecall_00528770 },
    { 0x0053d544, (void *)&CrtPurecall_00528770 },
    { 0x0053d548, (void *)&CrtPurecall_00528770 },
    { 0x0053d54c, (void *)&CrtPurecall_00528770 },
    { 0x0053d550, (void *)&CrtPurecall_00528770 },
    { 0x0053d554, (void *)&CrtPurecall_00528770 },
    { 0x0053d55c, (void *)&CrtPurecall_00528770 },
    { 0x0053d560, (void *)&CrtPurecall_00528770 },
    { 0x0053d564, (void *)&CrtPurecall_00528770 },
    { 0x0053d568, (void *)&CrtPurecall_00528770 },
    { 0x0053d56c, (void *)&CrtPurecall_00528770 },
    { 0x0053d570, (void *)&CrtPurecall_00528770 },
    { 0x0053d574, (void *)&CrtPurecall_00528770 },
    { 0x0053d578, (void *)&CrtPurecall_00528770 },
    { 0x0053d57c, (void *)&CrtPurecall_00528770 },
    { 0x0053d5ac, (void *)&CrtPurecall_00528770 },
    { 0x0053d5b0, (void *)&CrtPurecall_00528770 },
    { 0x0053d5b4, (void *)&CrtPurecall_00528770 },
    { 0x0053d5b8, (void *)&CrtPurecall_00528770 },
    { 0x0053d5bc, (void *)&CrtPurecall_00528770 },
    { 0x0053d80c, (void *)&CrtPurecall_00528770 },
    { 0x0053d810, (void *)&CrtPurecall_00528770 },
    { 0x0053d814, (void *)&CrtPurecall_00528770 },
    { 0x0053d818, (void *)&CrtPurecall_00528770 },
    { 0x0053da34, (void *)&CrtPurecall_00528770 },
    // 127g-7a: 14 rebuilt tick behaviours in g_BehaviorTickCbTable_566448
    // (.o_data 0x00566448..0x005665c4) so save/load pointer->index matches
    // the Comp_TickBehavior_* pointers stored on components.
    { 0x00566448, (void *)&Comp_TickBehavior_DualSensor },
    { 0x00566450, (void *)&Comp_TickBehavior_ThreeAxis },
    { 0x00566458, (void *)&Comp_TickBehavior_TwoChannel },
    { 0x00566460, (void *)&Comp_TickBehavior_Perimeter },
    { 0x00566468, (void *)&Comp_TickBehavior_Cyclic },
    { 0x00566470, (void *)&Comp_TickBehavior_Periodic },
    { 0x00566474, (void *)&Comp_TickBehavior_DualSequence },
    { 0x00566478, (void *)&Comp_TickBehavior_TimedPulse },
    { 0x00566484, (void *)&Comp_TickBehavior_Proximity },
    { 0x00566588, (void *)&Comp_TickBehavior_Compass },
    { 0x0056658c, (void *)&Comp_TickBehavior_Oscillate },
    { 0x00566590, (void *)&Comp_TickBehavior_TwoParam },
    { 0x005665b8, (void *)&Comp_TickBehavior_StepSequence },
    { 0x005665c4, (void *)&Comp_TickBehavior_Actuator },
    // M142l-6 (session 573, sky.cpp): the weather particle-system vtable cluster -
    // rain 0x0053d380, snow 0x0053d3f0, base CWeatherParticleSystem 0x0053d440
    // (Ghidra read_memory 0x0053d370 length 256 + get_xrefs_to this session). One row
    // per slot whose 1998 target VA is now a rebuilt sky.cpp body; the +0x00 scalar
    // deleting dtors keep their existing resolution (called by VA, not through the
    // vtable, in the rebuilt callers) and rain/snow +0x0c (0x004d5ba0/0x004d79b0) are
    // still un-rebuilt so their slots keep pointing at the lifted/standalone code.
    { 0x0053d384, (void *)&CRainWeatherSystem_SetParticleDensity },          // rain +0x04
    { 0x0053d388, (void *)&CRainWeatherSystem_InitializeParticlesThunk },    // rain +0x08
    { 0x0053d390, (void *)&CWeatherParticleSystem_Draw },                   // rain +0x10
    { 0x0053d394, (void *)&CWeatherParticleSystem_DrawSoftwareStub },       // rain +0x14
    { 0x0053d398, (void *)&CRainWeatherSystem_DrawHardware },               // rain +0x18
    { 0x0053d3f4, (void *)&CSnowWeatherSystem_SetParticleDensity },         // snow +0x04
    { 0x0053d3f8, (void *)&CSnowWeatherSystem_InitializeParticles },        // snow +0x08
    { 0x0053d400, (void *)&CWeatherParticleSystem_Draw },                   // snow +0x10
    { 0x0053d404, (void *)&CWeatherParticleSystem_DrawSoftwareStub },       // snow +0x14
    { 0x0053d408, (void *)&CSnowWeatherSystem_DrawHardware },               // snow +0x18
    { 0x0053d448, (void *)&CWeatherParticleSystem_InitParticlesNoop },      // base +0x08
    { 0x0053d44c, (void *)&CWeatherParticleSystem_RenderSetupNoop },        // base +0x0c
    { 0x0053d450, (void *)&CWeatherParticleSystem_Draw },                   // base +0x10
};

void Strat_ApplyExtraVtableFixups(void)
{
    unsigned i;
    DWORD old, tmp;
    // The window covering every slot VA in the table (0x0053b108..0x005665c4
    // inclusive; 128-fix-13b..13d covered .o_rdata and 0x0054121c, 127g-7a
    // extends to g_BehaviorTickCbTable_566448 at 0x00566448..0x005665c4).
    // .o_rdata may be PAGE_READONLY in the PE headers: make writable, then restore.
    if (VirtualProtect((LPVOID)0x0053b108u, 0x005665c4u + 4u - 0x0053b108u, PAGE_READWRITE, &old)) {
        for (i = 0; i < sizeof(strat_extra_vt_fixups) / sizeof(strat_extra_vt_fixups[0]); i++)
            *(void **)(uintptr_t)strat_extra_vt_fixups[i].va = strat_extra_vt_fixups[i].fn;
        // 140a-1: 0x00412390 is a 5-byte JMP 0x0040ffa0 thunk (CNetTransport_CloseDirectPlaySession)
        // in CNetHostTransport (0x0053b678[1]) and CNetClientSession (0x0053b680[1]) vtables.
        *(void **)(uintptr_t)0x0053b67cu = strat_re_callee_0x0040ffa0;
        *(void **)(uintptr_t)0x0053b684u = strat_re_callee_0x0040ffa0;
        VirtualProtect((LPVOID)0x0053b108u, 0x005665c4u + 4u - 0x0053b108u, old, &tmp);
    } else {
        re_log("128-fix-13a: VirtualProtect(.o_rdata slots) failed (%lu), writing anyway",
               GetLastError());
        for (i = 0; i < sizeof(strat_extra_vt_fixups) / sizeof(strat_extra_vt_fixups[0]); i++)
            *(void **)(uintptr_t)strat_extra_vt_fixups[i].va = strat_extra_vt_fixups[i].fn;
        // 140a-1: 0x00412390 is a 5-byte JMP 0x0040ffa0 thunk (CNetTransport_CloseDirectPlaySession)
        // in CNetHostTransport (0x0053b678[1]) and CNetClientSession (0x0053b680[1]) vtables.
        *(void **)(uintptr_t)0x0053b67cu = strat_re_callee_0x0040ffa0;
        *(void **)(uintptr_t)0x0053b684u = strat_re_callee_0x0040ffa0;
    }
}

// Post-_cinit static constructor constant data (0x0053f000..0x00541214 .CRT)
// Captured at WinMain (0x00424100) entry of 1998 strat.exe, excluding CRT/SmartHeap,
// raw 1998 code pointers, runtime timer slots, and the 8 static CDynArray heap ptrs.
// Provenance: a memory dump (build/p_sim/data_at_winmain.bin, not in git) diffed against
// the standalone image; no generator script is committed. M142k (session 551, 2026-11-25)
// re-verified it by emulating the 2180 initterm stubs of game/strat.exe
// (python scratch/check.py, same logic as tools/test/standalone_ctor_check.py): of the
// 2815 dwords here (54 added by M142k from the net float chain table 0x00573b20..), 2710
// are reproduced exactly by the emulation, 1 (0x005e1618) is 1 ULP apart because the blob
// keeps the 1998-hardware FDIV result and the emulator's softfloat differs, and 104 lie in
// 0x005ee06c..0x005f03f3 plus the failed-API-ctor slots (1998 CRT start-up state and the
// MONO env probe 0x004e0070 - written by ctors the emulator cannot run, see
// docs/standalone_purity_audit.md). The 10 dwords [0x005e236c] and [0x005e23e8..0x005e2408]
// are 1998 heap pointers, replaced by real allocations at the end of Strat_InitStaticCtors.
// The only ctor-written dwords NOT replayed are (audit doc, rows 2-4): the 51 handler
// pointers 0x0057464c..0x005748a4 (raw 1998 code ptrs; their only reader 0x0041c24d is
// inside rebuilt 0x0041c150 (d3dapp.cpp:4416) and no rebuild reads the table), and the
// 9 heap-pointer slots reallocated by Strat_InitStaticDynArray / NetOpcodeTable_Initialize
// below. Every value in this blob was ctor-written in 1998 (0 mismatches in the audit's
// reverse direction beyond those 60 explained entries).
void *__thiscall CSceneRenderQueue_Construct(void *self); // renderqueue.cpp, 0x004c71c0
void NetOpcodeTable_Initialize(void);                      // net_opcodes.cpp, 0x00407520
// 128-fix-17: the FastKey static-ctor thunks (LAB_004e4680 / LAB_004a3b40, both calling
// FK_Init 0x004e0350) have no rebuilt twin - run them after the data replay below.
extern "C" void Strat_InitFastKeyCtors(void);              // game/fastkey.cpp
static const uint32_t k_cinit_vals[] = {
    0x40490fdbu, 0x00000301u, 0x3f800000u, 0x447a0000u, 0x40000000u, 0x00000400u, 0x40000000u, 0x00000201u,
    0x447a0000u, 0x40000000u, 0x00000400u, 0x40000000u, 0x3f931752u, 0xffff0000u, 0xff000000u, 0x3f747ae1u,
    0x3e99999au, 0x3ed961d8u, 0xffff0000u, 0xff000000u, 0x3f747ae1u, 0x3e99999au, 0xbed961d8u, 0xffff0000u,
    0xff000000u, 0x3e99999au, 0xbf931752u, 0xffff0000u, 0xff000000u, 0xbf747ae1u, 0x3e99999au, 0xbed961d8u,
    0xffff0000u, 0xff000000u, 0xbf747ae1u, 0x3e99999au, 0x3ed961d8u, 0xffff0000u, 0xff000000u, 0x3f931752u,
    0xff00ff00u, 0xff000000u, 0x3f747ae1u, 0x3e99999au, 0x3ed961d8u, 0xff00ff00u, 0xff000000u, 0x3f747ae1u,
    0x3e99999au, 0xbed961d8u, 0xff00ff00u, 0xff000000u, 0x3e99999au, 0xbf931752u, 0xff00ff00u, 0xff000000u,
    0xbf747ae1u, 0x3e99999au, 0xbed961d8u, 0xff00ff00u, 0xff000000u, 0xbf747ae1u, 0x3e99999au, 0x3ed961d8u,
    0xff00ff00u, 0xff000000u, 0x3f931752u, 0xff0000ffu, 0xff000000u, 0x3f747ae1u, 0x3e99999au, 0x3ed961d8u,
    0xff0000ffu, 0xff000000u, 0x3f747ae1u, 0x3e99999au, 0xbed961d8u, 0xff0000ffu, 0xff000000u, 0x3e99999au,
    0xbf931752u, 0xff0000ffu, 0xff000000u, 0xbf747ae1u, 0x3e99999au, 0xbed961d8u, 0xff0000ffu, 0xff000000u,
    0xbf747ae1u, 0x3e99999au, 0x3ed961d8u, 0xff0000ffu, 0xff000000u, 0x3f931752u, 0xffffff00u, 0xff000000u,
    0x3f747ae1u, 0x3e99999au, 0x3ed961d8u, 0xffffff00u, 0xff000000u, 0x3f747ae1u, 0x3e99999au, 0xbed961d8u,
    0xffffff00u, 0xff000000u, 0x3e99999au, 0xbf931752u, 0xffffff00u, 0xff000000u, 0xbf747ae1u, 0x3e99999au,
    0xbed961d8u, 0xffffff00u, 0xff000000u, 0xbf747ae1u, 0x3e99999au, 0x3ed961d8u, 0xffffff00u, 0xff000000u,
    0x442a0000u, 0x443b8000u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x00000001u, 0x000000f7u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x0000000du, 0x0000000eu, 0x0000000fu, 0x00000010u, 0x00000011u, 0x00000012u,
    0x00000013u, 0x00000014u, 0x00000015u, 0x00000016u, 0x00000017u, 0x00000018u, 0x00000023u, 0x00000024u,
    0x00000025u, 0x00000026u, 0x00000027u, 0x00000028u, 0x00000029u, 0x0000002au, 0x0000002bu, 0x0000002cu,
    0x0000002du, 0x0000002eu, 0x0000002fu, 0x00000030u, 0x00000032u, 0x00000033u, 0x00000038u, 0x00000039u,
    0x0000003au, 0x0000003bu, 0x0000003cu, 0x0000003du, 0x0000003eu, 0x0000003fu, 0x00000040u, 0x00000041u,
    0x00000042u, 0x00000043u, 0x00000044u, 0x00000045u, 0x00000046u, 0x00000047u, 0x00000048u, 0x00000049u,
    0x0000004au, 0x0000004cu, 0x0000004du, 0x0000004eu, 0x0000004fu, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x451c4000u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0xbfa0a3d7u, 0xbfa0a3d7u, 0x3f397db9u, 0xbf20a3d7u, 0x3f8b1e4au,
    0x3fb97db9u, 0x3f20a3d7u, 0x3f8b1e4au, 0x3fa0a3d7u, 0x3f397db9u, 0x3fa0a3d7u, 0x3fa0a3d7u, 0xbf397db9u,
    0x3f20a3d7u, 0xbf8b1e4au, 0xbfb97db9u, 0xbf20a3d7u, 0xbf8b1e4au, 0xbfa0a3d7u, 0xbf397db9u, 0xbfc90fdbu,
    0xbf860a92u, 0xbf060a92u, 0x3f060a92u, 0x3f860a92u, 0x3fc90fdbu, 0x40060a92u, 0x40278d36u, 0x40490fdbu,
    0xc0278d36u, 0xc0060a92u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0xbdd67751u, 0xbd567751u, 0x3d567751u, 0x3dd67751u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f860a92u,
    0x40060a92u, 0x40490fdbu, 0xc0060a92u, 0xbf860a92u, 0xffffffffu, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0xffffffffu, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x00000001u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0xc0a0a3d7u, 0xc020a3d7u, 0x408b1e4au, 0x4020a3d7u, 0x408b1e4au, 0x40a0a3d7u, 0x4020a3d7u, 0xc08b1e4au,
    0xc020a3d7u, 0xc08b1e4au, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0xc020a3d7u, 0xbfb97db9u, 0xc0397db9u, 0x4020a3d7u,
    0xbfb97db9u, 0x4020a3d7u, 0x3fb97db9u, 0x40397db9u, 0xc020a3d7u, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x00000001u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x00000001u, 0x3fa0a3d7u, 0x00000001u, 0x00000001u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x00000001u, 0x3f8b1e4au, 0x3f0b1e4au, 0x00000001u, 0x00000001u,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x0000001eu, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u,
    0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u, 0x4a742400u,
    0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u,
    0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u,
    0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u,
    0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u,
    0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x44fa0000u, 0x00000002u, 0x3f800000u, 0x3f800000u, 0x44fa0000u,
    0x44fa0000u, 0xffffffffu, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x00000002u, 0x00000001u, 0x443b8000u,
    0x442a0000u, 0x48e1c800u, 0x3a78c9bbu, 0x02020202u, 0x05050505u, 0x08080808u, 0x0a0a0a0au, 0x0d0d0d0du,
    0x10101010u, 0x12121212u, 0x15151515u, 0x18181818u, 0x1a1a1a1au, 0x1d1d1d1du, 0x20202020u, 0x22222222u,
    0x25252525u, 0x28282828u, 0x2a2a2a2au, 0x2d2d2d2du, 0x30303030u, 0x33333333u, 0x35353535u, 0x38383838u,
    0x3b3b3b3bu, 0x3d3d3d3du, 0x40404040u, 0x43434343u, 0x45454545u, 0x48484848u, 0x4b4b4b4bu, 0x4d4d4d4du,
    0x50505050u, 0x53535353u, 0x55555555u, 0x58585858u, 0x5b5b5b5bu, 0x5d5d5d5du, 0x60606060u, 0x63636363u,
    0x66666666u, 0x68686868u, 0x6b6b6b6bu, 0x6e6e6e6eu, 0x70707070u, 0x73737373u, 0x76767676u, 0x78787878u,
    0x7b7b7b7bu, 0x7e7e7e7eu, 0x80808080u, 0x83838383u, 0x86868686u, 0x88888888u, 0x8b8b8b8bu, 0x8e8e8e8eu,
    0x90909090u, 0x93939393u, 0x96969696u, 0x99999999u, 0x9b9b9b9bu, 0x9e9e9e9eu, 0xa1a1a1a1u, 0xa3a3a3a3u,
    0xa6a6a6a6u, 0xa9a9a9a9u, 0xababababu, 0xaeaeaeaeu, 0xb1b1b1b1u, 0xb3b3b3b3u, 0xb6b6b6b6u, 0xb9b9b9b9u,
    0xbbbbbbbbu, 0xbebebebeu, 0xc1c1c1c1u, 0xc3c3c3c3u, 0xc6c6c6c6u, 0xc9c9c9c9u, 0xccccccccu, 0xcecececeu,
    0xd1d1d1d1u, 0xd4d4d4d4u, 0xd6d6d6d6u, 0xd9d9d9d9u, 0xdcdcdcdcu, 0xdedededeu, 0xe1e1e1e1u, 0xe4e4e4e4u,
    0xe6e6e6e6u, 0xe9e9e9e9u, 0xececececu, 0xeeeeeeeeu, 0xf1f1f1f1u, 0xf4f4f4f4u, 0xf6f6f6f6u, 0xf9f9f9f9u,
    0xfcfcfcfcu, 0xffffffffu, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x00007fffu, 0x00007fffu,
    0xffff8000u, 0xffff8000u, 0x3f800000u, 0x3f800000u, 0x459c4000u, 0x3f3504f3u, 0x3f3504f3u, 0xbf3504f3u,
    0x459c4000u, 0x45dcf88bu, 0x45edca91u, 0x0000006fu, 0x028014a8u, 0x00000001u, 0x00000002u, 0x02811770u,
    0x028014c8u, 0x028015d0u, 0x02801638u, 0x028016a0u, 0x02801708u, 0x02801770u, 0x02801898u, 0x028018b8u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x000b0000u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x12c80bdfu, 0x00000002u, 0x00000100u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x00000100u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x00000100u, 0x00000100u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x22bc09c3u,
    0x00000002u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fcccccdu, 0x00000154u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000007u,
    0x00000007u, 0x00000005u, 0x03020100u, 0x07060504u, 0x0b0a0908u, 0x0f0e0d0cu, 0x13121110u, 0x17161514u,
    0x1b1a1918u, 0x1f1e1d1cu, 0x23222120u, 0x27262524u, 0x2b2a2928u, 0x2f2e2d2cu, 0x33323130u, 0x37363534u,
    0x3b3a3938u, 0x3f3e3d3cu, 0x43424140u, 0x47464544u, 0x4b4a4948u, 0x4f4e4d4cu, 0x53525150u, 0x57565554u,
    0x5b5a5958u, 0x5f5e5d5cu, 0x63626160u, 0x67666564u, 0x6b6a6968u, 0x6f6e6d6cu, 0x73727170u, 0x77767574u,
    0x7b7a7978u, 0x7f7e7d7cu, 0x83828180u, 0x87868584u, 0x8b8a8988u, 0x8f8e8d8cu, 0x93929190u, 0x97969594u,
    0x9b9a9998u, 0x9f9e9d9cu, 0xa3a2a1a0u, 0xa7a6a5a4u, 0xabaaa9a8u, 0xafaeadacu, 0xb3b2b1b0u, 0xb7b6b5b4u,
    0xbbbab9b8u, 0xbfbebdbcu, 0xc3c2c1c0u, 0xc7c6c5c4u, 0xcbcac9c8u, 0xcfcecdccu, 0xd3d2d1d0u, 0xd7d6d5d4u,
    0xdbdad9d8u, 0xdfdedddcu, 0xe3e2e1e0u, 0xe7e6e5e4u, 0xebeae9e8u, 0xefeeedecu, 0xf3f2f1f0u, 0xf7f6f5f4u,
    0xfbfaf9f8u, 0xfffefdfcu, 0x00000001u, 0x00000002u, 0x00000001u, 0x00000002u, 0x00000008u, 0x00000001u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3fcccccdu, 0x00000154u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000007u, 0x00000007u, 0x00000005u, 0x03020100u, 0x07060504u, 0x0b0a0908u,
    0x0f0e0d0cu, 0x13121110u, 0x17161514u, 0x1b1a1918u, 0x1f1e1d1cu, 0x23222120u, 0x27262524u, 0x2b2a2928u,
    0x2f2e2d2cu, 0x33323130u, 0x37363534u, 0x3b3a3938u, 0x3f3e3d3cu, 0x43424140u, 0x47464544u, 0x4b4a4948u,
    0x4f4e4d4cu, 0x53525150u, 0x57565554u, 0x5b5a5958u, 0x5f5e5d5cu, 0x63626160u, 0x67666564u, 0x6b6a6968u,
    0x6f6e6d6cu, 0x73727170u, 0x77767574u, 0x7b7a7978u, 0x7f7e7d7cu, 0x83828180u, 0x87868584u, 0x8b8a8988u,
    0x8f8e8d8cu, 0x93929190u, 0x97969594u, 0x9b9a9998u, 0x9f9e9d9cu, 0xa3a2a1a0u, 0xa7a6a5a4u, 0xabaaa9a8u,
    0xafaeadacu, 0xb3b2b1b0u, 0xb7b6b5b4u, 0xbbbab9b8u, 0xbfbebdbcu, 0xc3c2c1c0u, 0xc7c6c5c4u, 0xcbcac9c8u,
    0xcfcecdccu, 0xd3d2d1d0u, 0xd7d6d5d4u, 0xdbdad9d8u, 0xdfdedddcu, 0xe3e2e1e0u, 0xe7e6e5e4u, 0xebeae9e8u,
    0xefeeedecu, 0xf3f2f1f0u, 0xf7f6f5f4u, 0xfbfaf9f8u, 0xfffefdfcu, 0x00000001u, 0x00000002u, 0x00000001u,
    0x00000002u, 0x00000008u, 0x00000001u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u,
    0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au,
    0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u,
    0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
    0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au,
    0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u,
    0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u,
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x000023f0u, 0x00000602u, 0x00000006u, 0x00000002u,
    0x00000001u, 0x028000b8u, 0x02813a30u, 0x005f0448u, 0x6afec371u, 0xffc401e4u, 0xffffffffu, 0xffffffffu,
    0x020007d0u, 0xffffffffu, 0xffffffffu, 0x020007d0u, 0xffffffffu, 0xffffffffu, 0x020007d0u, 0xffffffffu,
    0xffffffffu, 0x020007d0u, 0x10100000u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101010u,
    0x10101010u, 0x20200000u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u,
    0x00000020u, 0x10000000u, 0x10001000u, 0x20000000u, 0x20002000u, 0x00000010u, 0x20000000u, 0x00200000u,
    0x20000000u, 0x10101000u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101010u, 0x10101000u,
    0x10101010u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202020u, 0x20202000u,
    0x20202020u, 0x00000020u, 0x63626100u, 0x67666564u, 0x6b6a6968u, 0x6f6e6d6cu, 0x73727170u, 0x77767574u,
    0x007a7978u, 0x43424100u, 0x47464544u, 0x4b4a4948u, 0x4f4e4d4cu, 0x53525150u, 0x57565554u, 0x005a5958u,
    0x83000000u, 0x009a0000u, 0x009e009cu, 0x008a0000u, 0xff8e008cu, 0x00aa0000u, 0x0000b500u, 0x00ba0000u,
    0xe3e2e1e0u, 0xe7e6e5e4u, 0xebeae9e8u, 0xefeeedecu, 0xf3f2f1f0u, 0x00f6f5f4u, 0xfbfaf9f8u, 0xdffefdfcu,
    0xc3c2c1c0u, 0xc7c6c5c4u, 0xcbcac9c8u, 0xcfcecdccu, 0xd3d2d1d0u, 0x00d6d5d4u, 0xdbdad9d8u, 0x9fdedddcu,
    0x000004e4u,
    // M142k (session 551) additions, consumed by the three new k_cinit_runs at the end of
    // that array: the net float chain table 0x00573b20..0x00573bfc written by the initterm
    // stubs 0x00401000..0x00405ab0 (asm read THIS session, e.g. 00401000 FLD [0x53b008];
    // FMUL [0x53b004]; FMUL [0x53b00c]; FSTP [0x573b4c] and 00401080 FLD [0x53b008];
    // FDIV [0x53b004]; FSTP [0x573b50]; rest "FLD <table slot>; FMUL dword [0x53b00c]
    // (= 0.5f); FSTP"). Slots 0x00573bbc (g_pModal573bbc) and 0x00573bf4 are NOT written
    // by any stub. The three 13-value groups and the tail pair are the identical
    // float cycle already captured at 0x00573c00+ of this table.
    0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u,
    0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u,
    0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u,
    0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u,
    0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au, 0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au,
    0x3f20a3d7u, 0x3ea0a3d7u, 0x3f20a3d7u, 0x3fa0a3d7u, 0x3f397db9u, 0x3f397db9u, 0x3eb97db9u, 0x3f8b1e4au,
    0x3f0b1e4au, 0x3fa0a3d7u, 0x400b1e4au, 0x3fb97db9u, 0x3f8b1e4au, 0x3f20a3d7u,
};
static const struct { uint32_t va; uint16_t count; } k_cinit_runs[] = {
    {0x00548538u, 1}, {0x00548548u, 1}, {0x00548550u, 2}, {0x0054855cu, 1},
    {0x00548564u, 2}, {0x00548570u, 1}, {0x0054857cu, 1}, {0x00548584u, 1},
    {0x0054858cu, 2}, {0x00556678u, 1}, {0x00556680u, 2}, {0x00556690u, 3},
    {0x005566a0u, 2}, {0x005566b0u, 3}, {0x005566c0u, 2}, {0x005566d4u, 2},
    {0x005566e0u, 2}, {0x005566f0u, 3}, {0x00556700u, 2}, {0x00556710u, 3},
    {0x00556720u, 2}, {0x00556738u, 1}, {0x00556740u, 2}, {0x00556750u, 3},
    {0x00556760u, 2}, {0x00556770u, 3}, {0x00556780u, 2}, {0x00556794u, 2},
    {0x005567a0u, 2}, {0x005567b0u, 3}, {0x005567c0u, 2}, {0x005567d0u, 3},
    {0x005567e0u, 2}, {0x005567f8u, 1}, {0x00556800u, 2}, {0x00556810u, 3},
    {0x00556820u, 2}, {0x00556830u, 3}, {0x00556840u, 2}, {0x00556854u, 2},
    {0x00556860u, 2}, {0x00556870u, 3}, {0x00556880u, 2}, {0x00556890u, 3},
    {0x005568a0u, 2}, {0x005568b8u, 1}, {0x005568c0u, 2}, {0x005568d0u, 3},
    {0x005568e0u, 2}, {0x005568f0u, 3}, {0x00556900u, 2}, {0x00556914u, 2},
    {0x00556920u, 2}, {0x00556930u, 3}, {0x00556940u, 2}, {0x00556950u, 3},
    {0x00556960u, 2}, {0x00566d0cu, 2}, {0x00573c00u, 11}, {0x00573c60u, 47},
    {0x00573d20u, 7}, {0x00573d40u, 130}, {0x00573f4cu, 117}, {0x00574124u, 182},
    {0x00574400u, 78}, {0x00574548u, 26}, {0x005745c0u, 6}, {0x005745f0u, 7},
    {0x00574610u, 13}, {0x00574648u, 1}, {0x00574654u, 1}, {0x00574660u, 1},
    {0x0057466cu, 1}, {0x00574678u, 1}, {0x00574684u, 1}, {0x00574690u, 1},
    {0x0057469cu, 1}, {0x005746a8u, 1}, {0x005746b4u, 1}, {0x005746c0u, 1},
    {0x005746ccu, 1}, {0x005746d8u, 1}, {0x005746e4u, 1}, {0x005746f0u, 1},
    {0x005746fcu, 1}, {0x00574708u, 1}, {0x00574714u, 1}, {0x00574720u, 1},
    {0x0057472cu, 1}, {0x00574738u, 1}, {0x00574744u, 1}, {0x00574750u, 1},
    {0x0057475cu, 1}, {0x00574768u, 1}, {0x00574774u, 1}, {0x00574780u, 1},
    {0x0057478cu, 1}, {0x00574798u, 1}, {0x005747a4u, 1}, {0x005747b0u, 1},
    {0x005747bcu, 1}, {0x005747c8u, 1}, {0x005747d4u, 1}, {0x005747e0u, 1},
    {0x005747ecu, 1}, {0x005747f8u, 1}, {0x00574804u, 1}, {0x00574810u, 1},
    {0x0057481cu, 1}, {0x00574828u, 1}, {0x00574834u, 1}, {0x00574840u, 1},
    {0x0057484cu, 1}, {0x00574858u, 1}, {0x00574864u, 1}, {0x00574870u, 1},
    {0x0057487cu, 1}, {0x00574888u, 1}, {0x00574894u, 1}, {0x005748a0u, 1},
    {0x005748acu, 26}, {0x00574918u, 26}, {0x0057499cu, 1}, {0x005749a4u, 1},
    {0x005749bcu, 1}, {0x005749c4u, 1}, {0x005749ccu, 1}, {0x00574a68u, 1},
    {0x00574a70u, 3}, {0x00574af4u, 2}, {0x00574b04u, 3}, {0x00574ba4u, 13},
    {0x00574c04u, 26}, {0x00574c7cu, 1}, {0x00574c90u, 3}, {0x00574ca0u, 1},
    {0x00574cd4u, 1}, {0x00574ce0u, 7}, {0x00574d00u, 1}, {0x00574d08u, 4},
    {0x00574d1cu, 6}, {0x00574d38u, 4}, {0x00574d4cu, 8}, {0x00574d70u, 9},
    {0x005753dcu, 3}, {0x005754e8u, 1}, {0x00576734u, 3}, {0x00576874u, 18},
    {0x005768c0u, 2}, {0x005768ccu, 28}, {0x00576940u, 2}, {0x0057694cu, 2},
    {0x005898b8u, 1}, {0x005898dcu, 3}, {0x00589b08u, 5}, {0x00589b24u, 5},
    {0x00589c28u, 1}, {0x00589c90u, 1}, {0x00589ce0u, 1}, {0x00589e34u, 1},
    {0x00589f78u, 1}, {0x0058a01cu, 1}, {0x0058a068u, 1}, {0x0058a0d0u, 1},
    {0x0058ad5cu, 2}, {0x0058afe4u, 1}, {0x0058bc70u, 1}, {0x0058be2cu, 2},
    {0x0058be38u, 1}, {0x0058c018u, 8}, {0x005ac038u, 5}, {0x005ac050u, 1},
    {0x005ac058u, 3}, {0x005ac8bcu, 1}, {0x005ac8dcu, 1}, {0x005ac90cu, 1},
    {0x005ac93cu, 3}, {0x005ac94cu, 3}, {0x005ac95cu, 26}, {0x005ac9c8u, 13},
    {0x005aca70u, 65}, {0x005acb78u, 6}, {0x005acb94u, 8}, {0x005acbc4u, 4},
    {0x005acbfcu, 1}, {0x005acc1cu, 1}, {0x005acc38u, 2}, {0x005acc60u, 4},
    {0x005b11e8u, 1}, {0x005b11f0u, 1}, {0x005b11f8u, 5}, {0x005b1210u, 4},
    {0x005b1234u, 4}, {0x005b1a48u, 1}, {0x005b1a54u, 2}, {0x005b1a60u, 1},
    {0x005b1a88u, 1}, {0x005b1a90u, 4}, {0x005b36b0u, 1}, {0x005b3828u, 1},
    {0x005b3874u, 1}, {0x005b3914u, 1}, {0x005b3a48u, 1}, {0x005b3ec8u, 1},
    {0x005b3ee4u, 1}, {0x005b3ef8u, 1}, {0x005b3f84u, 1}, {0x005b3f8cu, 1},
    {0x005b6d64u, 2}, {0x005b6d70u, 1}, {0x005b6d90u, 2}, {0x005b6d9cu, 5},
    {0x005b6db4u, 16}, {0x005b6df8u, 1}, {0x005b6e00u, 4}, {0x005b6e14u, 1},
    {0x005b6e68u, 7}, {0x005b6ea4u, 1}, {0x005b6ebcu, 2}, {0x005b6eccu, 1},
    {0x005b6f4cu, 1}, {0x005b7090u, 1}, {0x005b70ccu, 2}, {0x005b70e0u, 1},
    {0x005b70e8u, 1}, {0x005b70fcu, 2}, {0x005b7108u, 1}, {0x005b7110u, 5},
    {0x005b7128u, 5}, {0x005b7144u, 3}, {0x005b7154u, 1}, {0x005b715cu, 3},
    {0x005b71a0u, 1}, {0x005b7204u, 4}, {0x005b7218u, 43}, {0x005b72c8u, 4},
    {0x005b72dcu, 1}, {0x005b7330u, 5}, {0x005b7398u, 3}, {0x005b73acu, 13},
    {0x005b73ecu, 26}, {0x005b745cu, 13}, {0x005b7494u, 3}, {0x005b74acu, 2},
    {0x005b74ccu, 1}, {0x005b74dcu, 1}, {0x005b74e4u, 1}, {0x005b74ecu, 1},
    {0x005b74fcu, 3}, {0x005b750cu, 1}, {0x005b752cu, 2}, {0x005b753cu, 1},
    {0x005b7544u, 4}, {0x005b7558u, 13}, {0x005b7880u, 1}, {0x005b7a7cu, 1},
    {0x005b7bd0u, 1}, {0x005b7ce8u, 1}, {0x005b85d8u, 1}, {0x005b9cd8u, 1},
    {0x005ba194u, 1}, {0x005ba2d8u, 1}, {0x005bc348u, 1}, {0x005bc494u, 1},
    {0x005bd4f0u, 2}, {0x005bd4fcu, 1}, {0x005bd928u, 1}, {0x005bdd8cu, 43},
    {0x005bde44u, 4}, {0x005bde60u, 2}, {0x005bde70u, 3}, {0x005bde88u, 1},
    {0x005bde94u, 3}, {0x005bdeb0u, 1}, {0x005bdec0u, 1}, {0x005bdeccu, 2},
    {0x005bdedcu, 5}, {0x005bdef4u, 10}, {0x005bdf20u, 42}, {0x005bdfd0u, 13},
    {0x005be06cu, 3}, {0x005be08cu, 1}, {0x005be094u, 9}, {0x005be0f8u, 39},
    {0x005be198u, 8}, {0x005be1bcu, 54}, {0x005be2e8u, 2}, {0x005be2f4u, 3},
    {0x005be318u, 3}, {0x005be328u, 1}, {0x005be33cu, 1}, {0x005be384u, 1},
    {0x005be38cu, 1}, {0x005be394u, 1}, {0x005be490u, 2}, {0x005be49cu, 3},
    {0x005be4acu, 13}, {0x005be508u, 8}, {0x005be568u, 31}, {0x005be5e8u, 5},
    {0x005be600u, 1}, {0x005be618u, 1}, {0x005be624u, 4}, {0x005be644u, 116},
    {0x005ca87cu, 1}, {0x005ca890u, 2}, {0x005ca908u, 1}, {0x005d4910u, 1},
    {0x005d492cu, 1}, {0x005d4934u, 1}, {0x005d493cu, 1}, {0x005d49a4u, 5},
    {0x005d49d8u, 13}, {0x005e0a10u, 13}, {0x005e1590u, 4}, {0x005e15c8u, 6},
    {0x005e1610u, 4}, {0x005e236cu, 1}, {0x005e23a8u, 2}, {0x005e23e8u, 9},
    {0x005e2410u, 13}, {0x005e2450u, 13}, {0x005eaec8u, 13}, {0x005eaf00u, 13},
    {0x005eaf38u, 13}, {0x005eaf74u, 4}, {0x005eafa4u, 1}, {0x005edfb0u, 3},
    {0x005edfc0u, 5}, {0x005ee06cu, 1}, {0x005ee088u, 2}, {0x005ee098u, 2},
    {0x005ee2a0u, 1}, {0x005ee3a8u, 3}, {0x005ee5b8u, 2}, {0x005ee6c0u, 5},
    {0x005ee6d8u, 1}, {0x005ee6e0u, 3}, {0x005ee704u, 2}, {0x005ee728u, 1},
    {0x005ee744u, 3}, {0x005ee768u, 1}, {0x005ee770u, 1}, {0x005eed78u, 2},
    {0x005eed94u, 1}, {0x005eedacu, 2}, {0x005eedb8u, 2}, {0x005eedc4u, 13},
    {0x005eee70u, 13}, {0x005eeea8u, 1}, {0x005eefb8u, 4}, {0x005eefccu, 1},
    {0x005eefd4u, 2}, {0x005eefe0u, 2}, {0x005eeff0u, 3}, {0x005ef000u, 13},
    {0x005ef038u, 10}, {0x005ef064u, 68}, {0x005ef178u, 2}, {0x005ef184u, 1},
    {0x005ef18cu, 1}, {0x005ef198u, 3}, {0x005ef1a8u, 8}, {0x005ef1ccu, 68},
    {0x005ef2e0u, 2}, {0x005ef2ecu, 1}, {0x005ef2f4u, 1}, {0x005ef300u, 6},
    {0x005ef32cu, 104}, {0x005efb58u, 86}, {0x005efcb4u, 23}, {0x005efd14u, 26},
    {0x005efd80u, 34}, {0x005efe0cu, 53}, {0x005efee4u, 12}, {0x005eff28u, 1},
    {0x005eff30u, 1}, {0x005eff40u, 1}, {0x005eff48u, 1}, {0x005eff5cu, 1},
    {0x005eff80u, 1}, {0x005eff9cu, 2}, {0x005effacu, 2}, {0x005effc4u, 3},
    {0x005efff8u, 2}, {0x005f0040u, 6}, {0x005f00a8u, 5}, {0x005f0124u, 6},
    {0x005f0140u, 1}, {0x005f0150u, 1}, {0x005f0168u, 2}, {0x005f0188u, 2},
    {0x005f019cu, 3}, {0x005f01b4u, 3}, {0x005f01ccu, 3}, {0x005f01e4u, 1},
    {0x005f0228u, 7}, {0x005f0248u, 7}, {0x005f026cu, 3}, {0x005f0280u, 3},
    {0x005f0290u, 1}, {0x005f029cu, 2}, {0x005f02a8u, 17}, {0x005f0330u, 7},
    {0x005f0350u, 7}, {0x005f0370u, 1}, {0x005f0378u, 2}, {0x005f0388u, 2},
    {0x005f0398u, 1}, {0x005f03a4u, 2}, {0x005f03b0u, 17},
    // M142k: the net float chain table (see the added k_cinit_vals block above). These runs
    // replay after the CRT-region runs; no slot here is written by any other run (they are
    // disjoint from every earlier run and untouched at 1998 runtime between _cinit and
    // WinMain), so appending them cannot overwrite replayed state.
    {0x00573b20u, 39}, {0x00573bc0u, 13}, {0x00573bf8u, 2},
};

// Allocate one static CDynArray global (matches 0x00465a10 and 0x0049e3d0..0x0049e910):
// hdr = crt_malloc(0x18), data = crt_malloc(0x20), nCount=0, nElemSize=4, nCapacity=8,
// nGrowBy=8, bZeroInit=0; stores hdr at ptrVa and 1 at flagVa.
static void Strat_InitStaticDynArray(uint32_t ptrVa, uint32_t flagVa)
{
    uint32_t *hdr = (uint32_t *)crt_malloc(0x18u);
    if (hdr != NULL) {
        void *buf = crt_malloc(0x20u);
        if (buf == NULL) {
            crt_free(hdr);
            hdr = NULL;
        } else {
            hdr[0] = (uint32_t)(uintptr_t)buf;
            hdr[1] = 0u; // nCount
            hdr[2] = 4u; // nElemSize
            hdr[3] = 8u; // nCapacity
            hdr[4] = 8u; // nGrowBy
            hdr[5] = 0u; // bZeroInit
        }
    }
    *(void **)(uintptr_t)ptrVa = hdr;
    *(uint32_t *)(uintptr_t)flagVa = 1u;
}

// LAB_004a3d30: MOV EAX,[0x005bd928]; PUSH EAX; CALL [timeEndPeriod]; RET (140c).
static void Strat_TimeEndPeriod_004a3d30(void)
{
    timeEndPeriod(*(const uint32_t *)(uintptr_t)0x005bd928u);
}

static void Strat_InitStaticCtors(void)
{
    unsigned idx = 0;
    for (unsigned r = 0; r < sizeof(k_cinit_runs) / sizeof(k_cinit_runs[0]); ++r) {
        uint32_t *dst = (uint32_t *)(uintptr_t)k_cinit_runs[r].va;
        for (unsigned k = 0; k < k_cinit_runs[r].count; ++k)
            dst[k] = k_cinit_vals[idx++];
    }
    // Replay ctor 0x004e7500 copy of the default options profile string at 0x0056c9ec
    // from the loaded .data section instead of embedding the ASCII string in source.
    memcpy((void *)(uintptr_t)0x005ef050u, (const void *)(uintptr_t)0x0056c9ecu, 16u);
    memcpy((void *)(uintptr_t)0x005ef1b8u, (const void *)(uintptr_t)0x0056c9ecu, 16u);
    // 0x004a3c40 static timer constants (non-timeGetTime slots):
    *(uint32_t *)(uintptr_t)0x005bd92cu = 1u;          // 004a3c71
    *(uint32_t *)(uintptr_t)0x005bd954u = 0x20u;       // 004a3ce3
    *(uint32_t *)(uintptr_t)0x005bd958u = 0x1fu;       // 004a3ced
    *(uint32_t *)(uintptr_t)0x005bd95cu = 0x3d000000u; // 004a3cf7 (0.03125f = 1/32)
    // 140c (verify_image.py imports): the same ctor calls timeBeginPeriod([0x005bd928] = 30)
    // at 0x004a3c51 and registers LAB_004a3d30 with atexit (CALL 0x005284d0 at 0x004a3d13),
    // which calls timeEndPeriod([0x005bd928]) at 0x004a3d36. The data replay above did not.
    timeBeginPeriod(*(const uint32_t *)(uintptr_t)0x005bd928u);
    atexit(Strat_TimeEndPeriod_004a3d30);
    // 8 static CDynArray constructors (0x00465a10, 0x0049e3d0..0x0049e910):
    Strat_InitStaticDynArray(0x005acb90u, 0x005acb94u); // 0x00465a10
    Strat_InitStaticDynArray(0x005b74c8u, 0x005b74ccu); // 0x0049e3d0
    Strat_InitStaticDynArray(0x005b7540u, 0x005b7544u); // 0x0049e4b0 (g_pObstacleList_5b7540)
    Strat_InitStaticDynArray(0x005b7538u, 0x005b753cu); // 0x0049e590 (g_TerrainChunkArray_5b7538)
    Strat_InitStaticDynArray(0x005b7490u, 0x005b7494u); // 0x0049e670
    Strat_InitStaticDynArray(0x005b74e8u, 0x005b74ecu); // 0x0049e750
    Strat_InitStaticDynArray(0x005b74e0u, 0x005b74e4u); // 0x0049e830
    Strat_InitStaticDynArray(0x005b7508u, 0x005b750cu); // 0x0049e910

    // The table above also holds 10 dwords that the 1998 ctor 0x004d8b60 (MOV ECX,0x5e1590;
    // CALL 0x004d8c00) fills with HEAP pointers: [0x005e236c] and [0x005e23e8..0x005e2408]. The
    // capture copied the 1998 process's addresses (0x028014a8, 0x02811770..) - not memory of
    // this process. Re-run those two allocating sub-constructors here (emulation of the 2180
    // initterm stubs, tools/test/standalone_ctor_check.py, found no other ctor-stored heap pointer in the table):
    //  - 0x004d8c18 CALL 0x0045f620 (ECX = 0x5e1590+0xd78 = 0x5e2308): [+0x64] = CDynArray
    //    hdr crt_malloc(0x18) + data crt_malloc(0x600): count 0, elem 4, cap 0x180, grow 0x40,
    //    zero-init 0 (0045f625..0045f67c);
    //  - 0x004d8c23 CALL 0x004c71c0 (ECX = 0x5e1590+0xe58 = 0x5e23e8) = CSceneRenderQueue_Construct.
    {
        uint32_t *hdr = (uint32_t *)crt_malloc(0x18u);
        if (hdr != NULL) {
            void *buf = crt_malloc(0x600u);
            if (buf == NULL) {
                crt_free(hdr);
                hdr = NULL;
            } else {
                hdr[0] = (uint32_t)(uintptr_t)buf;
                hdr[1] = 0u;     // 0045f65b
                hdr[2] = 4u;     // 0045f65e
                hdr[3] = 0x180u; // 0045f665
                hdr[4] = 0x40u;  // 0045f66c
                hdr[5] = 0u;     // 0045f673
            }
        }
        *(void **)(uintptr_t)0x005e236cu = hdr;              // 0045f67c MOV [ESI+0x64],EDI
    }
    CSceneRenderQueue_Construct((void *)(uintptr_t)0x005e23e8u);

    // The table copies the gate [0x00573d38] = 0xf7 but not the table pointer [0x00573d3c] that
    // the 1998 ctor 0x0041b6f0 got from its first step (0041b700..0d: [0x573d38] == 0 ->
    // CALL 0x00407520), so every WireOpcode() would read NULL[op]. Run that step for real.
    *(uint32_t *)(uintptr_t)0x00573d38u = 0u;
    NetOpcodeTable_Initialize();                                // 0041b70d CALL 0x00407520

    // 128-fix-17: run the two FastKey static-ctor thunks (0x004e4680, 0x004a3b40) LAST.
    // The table above restores their 1998 post-ctor guard slots ([0x005ee6cc] hook handle
    // 0x12c80bdf, [0x005ee6d0] refcount 2), which are state of the 1998 process; the call
    // puts them back to the pre-ctor .bss state and runs FK_Init 0x004e0350 for real, so
    // WH_KEYBOARD is hooked (standalone hook proc FK_KeyHookProc, fastkey.cpp:200+) and
    // the key tables get filled. FK_Init zeroes the six 256-byte tables (0x5ee0a0/1a0/
    // 2a8/3b8/4b8/5c0); no captured run of this table lies inside them (closest:
    // {0x005ee098u,2} ends at 0x5ee09c, {0x005ee2a0u,1}, {0x005ee3a8u,3} starts at 0x5ee3a8,
    // {0x005ee5b8u,2} starts at 0x5ee5b8), so nothing replayed here is lost.
    // 139b: the call itself moved to the end of Strat_StandaloneInit (after
    // HeadlessSim_InitIfEnabled), still after this data replay - see there.
}

// ---------------------------------------------------------------------------
// 140b (V2): runtime guard for the 1998 code range. In strat_re.exe the 1998 .text
// 0x00401000..0x0053afff is the zero-filled .o_resv reservation (src/data/image.c,
// build.ps1's linker script): no byte there is code of this exe. A stray jump, call or
// data read into it (a raw 1998 code VA left in a slot, a LAB_ target nobody rebuilt, a
// table the 1998 code kept in .text such as c_dfDIMouse of 128-fix-2) used to run or read
// zeroes silently. The range is made PAGE_NOACCESS here and a vectored handler logs
//   stray 1998 address <eip> from <return address>      (execution)
//   stray 1998 data <read|write> <addr> at <eip> ...     (data access)
// to strat_re.log before the crash filter takes over (the fault is not handled: the game
// stops at the first stray access, the log line names it). STRAT_RE_GUARD_1998=0 turns
// the guard off; STRAT_RE_GUARD_TEST=1 calls 0x00401000 once after installing it (the
// test of the line: the log must show the execute line, then the crash block).
// ---------------------------------------------------------------------------
static const uintptr_t k_o_resv_lo = 0x00401000u;
static const uintptr_t k_o_resv_hi = 0x0053b000u;   // .o_rdata starts here

static LONG CALLBACK Strat_Guard1998Veh(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *er = ep->ExceptionRecord;
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2)
        return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t addr = (uintptr_t)er->ExceptionInformation[1];
    if (addr < k_o_resv_lo || addr >= k_o_resv_hi)
        return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT *c = ep->ContextRecord;
    uint32_t top = 0, second = 0;
    if (!IsBadReadPtr((const void *)(uintptr_t)c->Esp, 8)) {
        top    = ((const uint32_t *)(uintptr_t)c->Esp)[0];
        second = ((const uint32_t *)(uintptr_t)c->Esp)[1];
    }
    const ULONG_PTR kind = er->ExceptionInformation[0];   // 0 read, 1 write, 8 execute (DEP)
    if (kind == 8 || (uintptr_t)c->Eip == addr)
        re_log("stray 1998 address %08x from %08x (esp %08x, [esp+4] %08x)",
               (unsigned)addr, (unsigned)top, (unsigned)c->Esp, (unsigned)second);
    else
        re_log("stray 1998 data %s %08x at %08x (esp %08x, [esp] %08x)",
               kind == 1 ? "write" : "read", (unsigned)addr, (unsigned)c->Eip,
               (unsigned)c->Esp, (unsigned)top);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void Strat_Guard1998Range(void)
{
    const char *e = getenv("STRAT_RE_GUARD_1998");
    if (e && e[0] == '0') {
        re_log("140b: 1998 code-range guard OFF (STRAT_RE_GUARD_1998=0)");
        return;
    }
    DWORD old = 0;
    if (!VirtualProtect((LPVOID)k_o_resv_lo, k_o_resv_hi - k_o_resv_lo, PAGE_NOACCESS, &old)) {
        re_log("140b: VirtualProtect(.o_resv %08x..%08x, NOACCESS) failed (%lu): no guard",
               (unsigned)k_o_resv_lo, (unsigned)(k_o_resv_hi - 1), GetLastError());
        return;
    }
    AddVectoredExceptionHandler(1, Strat_Guard1998Veh);
    re_log("140b: 1998 code range %08x..%08x is PAGE_NOACCESS (was %08lx); stray accesses are logged",
           (unsigned)k_o_resv_lo, (unsigned)(k_o_resv_hi - 1), old);
    const char *t = getenv("STRAT_RE_GUARD_TEST");
    if (t && t[0] == '1') {
        re_log("140b: STRAT_RE_GUARD_TEST=1: calling 0x00401000 (expect a stray line, then a crash)");
        ((void (*)(void))k_o_resv_lo)();
    }
}

extern "C" void Strat_StandaloneInit(void)
{
    // 127g-16: .o_rdata/.o_data hold fixed 1998 addresses without relocations;
    // abort loudly if the OS relocated the image away from 0x00400000.
    if ((uintptr_t)GetModuleHandleA(NULL) != 0x00400000u) {
        re_log_init();
        re_log("FATAL: strat_re.exe relocated to %p (expected 0x00400000); aborting",
               (void *)GetModuleHandleA(NULL));
        ExitProcess(1);
    }

    // Zero-asset standalone build: populate .o_rdata (0x0053b000) and .o_data (0x0053f000)
    // and open the Win32 resource datafile from the user's own strat.exe before applying fixups.
    Strat_LoadRuntimeImage();

    // FIRST (line 127d-10): point the code slots of the 1998 data image (vtables, callback
    // tables in rdata.c/data.c) at the rebuilt functions, before any game code reads one.
    Strat_ApplyCodeFixups();
    // 128-fix-13a: the LAB_-target slots the generated table cannot name.
    Strat_ApplyExtraVtableFixups();
    // Run 1998 .CRT$XCU static constructor data + 8 static CDynArray allocations.
    Strat_InitStaticCtors();
    extern void Strat_InitNetHandlerTable(void);
    Strat_InitNetHandlerTable();

    // The x87 at the MSVC 6 control word 0x027f (PC 53-bit, RC nearest, exceptions masked)
    // before the first game float; MinGW leaves the x87 at 0x007f (PC 64-bit). Evidence:
    // the pow core compares the saved CW with 0x27f at 0x0052a569 (docs/crt_calls.md).
    crt_compat_init_fpu();

    // DllMain: the log lock before the first re_log (review 4.3).
    re_log_init();
    re_log("Stratosphere standalone exe: no 1998 image, callees bind by name, no hooks installed");

    // re_install_all's steps except the hook installation, at its point in the sequence:
    // crash filter, main-thread id, hang watchdog (STRAT_RE_WATCHDOG=1).
    Strat_StandaloneFramework();
    // 140b: after the log and the crash filter exist, before any game code runs.
    Strat_Guard1998Range();
    HeadlessSim_InitIfEnabled();

    // 128-fix-17 / 139b: the FastKey + FastMouse static-ctor thunks (fastkey.cpp
    // Strat_InitFastKeyCtors), after the ctor DATA replay above (Strat_InitStaticCtors) and
    // after the headless IAT patch. In the proxy the order is the same: DllMain (headless
    // init) runs before strat.exe's _cinit, so the headless SetWindowsHookExA capture sees the
    // WH_KEYBOARD / WH_MOUSE installs. Called here before that, the hooks went to the real
    // OS and a headless input script never reached them.
    Strat_InitFastKeyCtors();

    // re_startup's tail: the "strat_re.running" marker (stale marker or
    // STRAT_RE_CURSOR_REPAIR=1 -> Cursor_RepairSystemCursors), and the detach side.
    Strat_StandaloneRunMarker();
    atexit(Strat_StandaloneRunMarkerEnd);
}

#endif // STRAT_STANDALONE
