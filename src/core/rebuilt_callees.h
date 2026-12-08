/* src/core/rebuilt_callees.h - GENERATED, do not edit by hand.
 * M127b: in the standalone build (build.ps1 -Standalone, compiled with -DSTRAT_STANDALONE)
 * every RE_FUNC(type, 0x...) address resolves through a name defined here:
 *   - a VA that has an RE_REPLACE(_SIG) hook   -> extern "C" void *const strat_re_callee_<va>,
 *     defined by the hook's own file (RE_FN_PTR_DEF_ in src/core/re.h) as (void *)&<canonical name>;
 *     so the call binds to the rebuilt function, and an unbuilt hook is a LINK error, not a
 *     jump into unrelated code (docs/standalone_link.md bucket 2).
 *   - a VA with no hook (that function is not rebuilt yet) -> a macro yielding the raw address,
 *     so the standalone build still compiles; those VAs are the M127d buckets.
 *
 * Regenerate: python tools/scripts/gen_rebuilt_callees.py   (scan rules: its docstring;
 * --check is run by build.ps1 -Standalone, --list-raw lists the raw-address callees).
 * Counts: 2498 RE_REPLACE(_SIG) hooks, 1 RE_WRAP (deliberately not resolved, M127c),
 * 1276 distinct RE_FUNC callee VAs (1274 hooked, 2 not rebuilt), 86 spelling aliases.
 */
#pragma once
#ifdef STRAT_STANDALONE
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* Ehvec_Dtor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004011a0;
/* CNetWorldSyncManager_Ctor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004011e0;
/* CNetWorldSyncManager_Dtor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401350;
/* CNetWorldSyncManager_FlushInitialSpawns  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401420;
/* CNetWorldSyncManager_CreateEntityProxy  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401600;
/* CNetWorldSyncManager_HandleIncomingPacket  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401700;
/* CNetDelayedEvent_CopyPayloadByOpcode  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401930;
/* CNetWorldSyncManager_SendSpawnPacket_1C  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401c70;
/* NetOpcode_GetWireByte  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401d60;
/* DoublyLinkedList_UnlinkNode  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401d80;
/* CFreeListPool_Grow_0x114  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401dd0;
/* CFreeListPool_Grow_0x134  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00401f30;
/* CNetEntityProxy_Ctor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402230;
/* CNetEntityProxy_BindEntity  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004022b0;
/* CNetEntityProxy_SendOpcode_1D  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004022d0;
/* CNetEntityProxy_ResetCoalesceState  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004023e0;
/* CNetEntityProxy_SendTileFlag_1F  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402400;
/* CNetEntityProxy_FlushCoalesceBuffer  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004024a0;
/* CNetEntityProxy_AppendCoalescedPair_1E  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402500;
/* CNetEntityProxy_SendOpcode_20  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004025b0;
/* CNetEntityProxy_SendSpawnSubObject_21  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402690;
/* CNetEntityProxy_WriteHeaderIdAndSeq  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004027c0;
/* CNetEntityProxy_SendSubObjectAction_22  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004027f0;
/* CNetEntityProxy_SendSubObjectState_23  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004028f0;
/* CNetEntityProxy_SendTargetedWeaponPacket  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004029f0;
/* CNetEntityProxy_SendUnsequencedEffect_28  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402ab0;
/* CNetEntityProxy_SendSequencedEffect_30  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402b60;
/* CNetEntityProxy_SendDestroySubObject_31  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402c70;
/* CNetEntityProxy_SendPeerAction_29  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402d60;
/* CNetEntityProxy_SendPeerBuildTile_2A  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402df0;
/* CNetEntityProxy_SendEntityDisconnect_2B  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402ea0;
/* CNetEntityProxy_QueueOrExecutePacket  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00402f80;
/* CNetEntityProxy_ExecutePacket  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004030e0;
/* CHashTable_FindValueByKey  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004035f0;
/* CNetEntityProxy_HandleWeaponImpact_24_25_26  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403640;
/* SWeaponImpactParams_Clear  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403850;
/* CNetEntityProxy_HandleDestroySubObject_31  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403880;
/* CNetEntityProxy_HandlePeerAction_29  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403900;
/* CNetEntityProxy_HandlePeerBuildTile_2A  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403920;
/* CHashTable_FindNodeByKey  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403b90;
/* DoublyLinkedList_PushFront  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403bd0;
/* CHashTable_GetBucketIndex  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403c00;
/* CFreeListPool_Alloc_0x114  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403c20;
/* CNetChatManager_Init  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403f40;
/* NullSub_00403f60  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403f60;
/* CNetChatManager_FormatAndDisplayChat  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00403f70;
/* NullSub_DebugLogStub  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00404200;
/* CNetChatManager_OnKeyDown  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00404210;
/* NetPeerMask_MaskOutPlayerSlot  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00404510;
/* CNetChatManager_OnChar  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00404550;
/* CNetChatManager_GetRecipientPromptString  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004045a0;
/* CNetChatManager_BuildRecipientPeerMask  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404720;
/* CNetPlayerTable_ResolveLocalPlayerSlot  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404960;
/* CMultiLineTextEdit_Ctor  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404b90;
/* CMultiLineTextEdit_Dtor  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404cb0;
/* CMultiLineTextEdit_SetFocus  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404d10;
/* CMultiLineTextEdit_Render  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404d70;
/* CMultiLineTextEdit_OnChar  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00404de0;
/* CMultiLineTextEdit_OnKeyDown  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405070;
/* CMultiLineTextEdit_Clear  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405200;
/* CSingleLineTextEdit_Ctor  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405240;
/* CSingleLineTextEdit_Dtor  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405330;
/* CSingleLineTextEdit_SetFocus  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405380;
/* CSingleLineTextEdit_KillFocus  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004053e0;
/* CSingleLineTextEdit_Render  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405410;
/* CSingleLineTextEdit_OnChar  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004054f0;
/* CSingleLineTextEdit_OnKeyDown  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405690;
/* CSingleLineTextEdit_SetText  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004058a0;
/* CSingleLineTextEdit_SetFont  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004058e0;
/* SWeaponImpactParams_ClearOffset8  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405950;
/* CNetRateTimer_InitWithJitter  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405980;
/* CNetRateTimer_ResetWithJitter  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x004059f0;
/* NetObserverCamera_SetSlotActive  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405a70;
/* CNetSessionDesc_Init  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405b50;
/* CNetSessionDesc_CopyCtor  <- src/game/net_chat.cpp */
extern void *const strat_re_callee_0x00405b70;
/* CNetSessionDesc_FreeStrings  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00405c50;
/* CNetSessionDesc_SetSessionName  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00405c80;
/* CNetSessionDesc_SetPassword  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00405cf0;
/* CNetSessionDesc_Assign  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00405d60;
/* CGameEntity_InitNetReplication  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406190;
/* CNetPlayerTable_FindSlotByDPID  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406310;
/* CGameEntity_TermNetReplication  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406370;
/* CGameEntity_GetNetSpawnIds  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406450;
/* CGameEntity_BroadcastSpawn  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406540;
/* CGameEntity_ResetNetUpdateTimers  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406600;
/* CGameEntity_InterpolateNetTransform  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406660;
/* CGameEntity_ProcessQueuedTransformUpdates  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406890;
/* CNetTransformBST_FreeSubtreeToPool  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406a90;
/* CNetTransformHistory_PushSample  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406ad0;
/* CGameEntity_TraverseTransformBSTInOrder  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406b80;
/* CGameEntity_BroadcastTransformUpdateByDistanceLOD  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406c80;
/* CGameEntity_ApplyReceivedStatePacket  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406ea0;
/* CGameEntity_SendActiveSubObjectsList_10  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00406f70;
/* CGameEntity_SendEnergyTransfer_11  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00407040;
/* CGameEntity_SendVelocityImpulse_12  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00407080;
/* CGameEntity_AllocateSubObjectNetId  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004070c0;
/* CHashTable_FindTransformQueueByNetId  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004070f0;
/* CNetKeepAliveTimer_Init  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x004072d0;
/* CNetKeepAliveTimer_Update  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00407320;
/* CNetKeepAliveTimer_IsHostAlive  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x00407410;
/* CNetKeepAliveTimer_IsPeerAlive  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00407430;
/* CNetKeepAliveTimer_OnReceiveKeepAlivePing  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00407450;
/* NetOpcodeTable_Initialize  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00407520;
/* CNetPacketDispatcher_Ctor  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x004077e0;
/* NetSend_CoalescedPairs_1E  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x004081d0;
/* NetSend_LocalSlotInfo_0E  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00408430;
/* NetSend_PeerOpcode_13  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00408740;
/* NetRecv_ChatPacket_09  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00408960;
/* NetSend_ChatPacket_09  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x004089c0;
/* NetSend_ActiveSubObjects_10  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409070;
/* NetRecv_EnergyTransfer_11  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409100;
/* NetSend_EnergyTransfer_11  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409270;
/* NetRecv_VelocityImpulse_12  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x004092f0;
/* NetSend_VelocityImpulse_12  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x004093a0;
/* CNetFileTransferManager_ScalarDeletingDtor  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409650;
/* CNetFileTransferManager_SendFile  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409820;
/* CNetSequenceCounter_NextSeq  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409bf0;
/* VFile_ReadWithProgressCallback  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409c10;
/* CDynArray_InsertAt  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409c40;
/* CNetTransport_SendReliablePacketWrapper  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409d20;
/* CNetFileTransferManager_OnReceiveFileHeader_32  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x00409ed0;
/* CNetFileTransferManager_OnReceiveFileChunk_34  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a170;
/* CNetFileTransferManager_OnReceiveFileComplete_35  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a3a0;
/* CNetFileTransferManager_SendNextChunk_34  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a580;
/* NetFile_AccumulateByteChecksum  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a660;
/* CNetFileXfer_FindTransferIndexById  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a690;
/* CNetFileXfer_CloseAndRemoveTransfer  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040a6d0;
/* NetSend_BroadcastOpcode_43  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040aaa0;
/* NetSend_PeerOpcode_44  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040aae0;
/* CNetPlayerStateSync_OnReceivePlayerString_39  <- src/game/net_opcodes.cpp */
extern void *const strat_re_callee_0x0040ad70;
/* CNetPlayerStateSync_SendPlayerString_39  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040adf0;
/* CNetPlayerStateSync_PopUpdatedPlayerString  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040aea0;
/* CNetLobbySync_SendSetting_37  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040b220;
/* CNetLobbySync_SendSlotData_38  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040b2b0;
/* CNetLobbySync_PopUpdatedSetting_37  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040b310;
/* CNetLobbySync_PopUpdatedSlotData_38  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040b350;
/* CNetHandler_0053b350_VectorDeletingDtor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040b7a0;
/* NetSendOp0D  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040bbc0;
/* NetSend_BroadcastOpcode_45  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040be30;
/* NetSend_ClientKeepAlivePing_01  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c060;
/* NetSend_HostKeepAliveBroadcast_01  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c0a0;
/* NetSend_PeerOpcode_3A  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c2c0;
/* CNetTransformPacket_CopyFromWire  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c6d0;
/* CNetTransformBST_InsertNodeByTimestamp  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c720;
/* CNetTransformList_FindBySubIndex  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c770;
/* NetSend_TransformUpdate_08  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c7a0;
/* CFreeListPool_Alloc_0x20_ZeroOffset10  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c810;
/* CFreeListPool_Alloc_0x7C_TransformNode  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c8b0;
/* CHashTable_InsertTransformQueue  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c950;
/* CNetTransformNode_InitBSTLinks  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c990;
/* CFreeListPool_Alloc_0x7C_Raw  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040c9a0;
/* NetSendOp40  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040cea0;
/* NetSendOp41  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040cee0;
/* Net_SendFullPlayerTable_07  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d270;
/* Net_SendPlayerNameChange_06  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d320;
/* Net_SendPlayerSlotFlags_05  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d3a0;
/* NetSend_BroadcastOpcode_0C  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d620;
/* NetSend_ResetOpcode_0C  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d670;
/* NetSend_BroadcastOpcode_3C  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d970;
/* NetSend_BroadcastOpcode_3D  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040d9d0;
/* NetSend_BroadcastOpcode_3E  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040dae0;
/* NetSend_BroadcastOpcode_3F  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040db40;
/* CNetCommandQueue_VectorDeletingDtor  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040dde0;
/* NetSend_CommandPacket_36  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040df10;
/* CNetCommandQueue_SendAndEnqueue_36  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040df50;
/* CNetCommandQueue_PopFront  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040e020;
/* CNetCommandQueue_PeekFront  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040e080;
/* CNetCommandQueue_Clear  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040e0b0;
/* Net_PoolGrow18  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040e0f0;
/* NetSend_SpatialAudioOrEffectInRadius_0F  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040e830;
/* NetSend_BroadcastPing_0B  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040eb70;
/* NetSend_DirectDPIDPing_0B  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040ebc0;
/* CNetSyncBarrier_SendLocalReady_3B  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040ee30;
/* CNetSyncBarrier_SendAllReady_3B  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040ef30;
/* CNetSyncBarrier_ResetReadyFlags  <- src/game/net_sync.cpp */
extern void *const strat_re_callee_0x0040ef80;
/* CNetSyncBarrier_AreAllActivePlayersReady  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040efa0;
/* NetSend_BroadcastOpcode_0A  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f260;
/* CNetTransport_Ctor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f450;
/* CDynArray_Create  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f900;
/* CNetBandwidthStats_Clear  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f990;
/* CNetTransport_ScalarDeletingDtor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f9d0;
/* CNetTransport_Dtor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040f9f0;
/* CDynArray_Destroy  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040fbd0;
/* CNetTransport_LockSessionViaDummyGroup  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040fc00;
/* CNetTransport_UnlockSessionViaDummyGroup  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040fc80;
/* CNetTransport_OpenDirectPlaySession  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040fcc0;
/* CNetTransport_CreateLocalPlayerAndStartWorker  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040fea0;
/* CNetTransport_CloseDirectPlaySession  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040ffa0;
/* CNetTransport_UpdateAndDispatchQueues  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x0040ffe0;
/* CNetBandwidthStats_UpdateRollingAverage  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004101f0;
/* CNetTransport_PurgeExpiredReceivedSeqIds  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410290;
/* CNetPacketDispatcher_DispatchSinglePacket  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004103e0;
/* CNetPacketDispatcher_DispatchCoalescedBundle  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004104d0;
/* CNetPacketDispatcher_RebuildAndSortHandlerTable  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410660;
/* CNetTransport_RemoveAndFreeUnreliableNode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004107d0;
/* CNetPacketHeap_FreeBlockByHeaderPtr  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410860;
/* CNetTransport_PurgeExpiredUnreliableQueues  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410940;
/* CNetPacketHeap_FreeBlockByPayloadPtr  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410a20;
/* CNetTransport_FlushUnreliableSendQueue  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410b00;
/* CNetPacketDispatcher_InvokePreSendHooks  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410da0;
/* CNetPacketDispatcher_BinarySearchHandlerByOpcode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00410fb0;
/* CNetPacketDispatcher_InstantiateHandlerAt  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411000;
/* CNetPacketDispatcher_DestroyHandlerAt  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411060;
/* NetPacket_ExtractOpcode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004110e0;
/* NetPacket_IsReliableFlagSet  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411100;
/* CNetTransport_FlushReliableRetryQueue  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411120;
/* CNetTransport_FlushCoalescedSendBuffers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004114c0;
/* CNetTransport_CoalesceOrSendUnreliable  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411740;
/* CNetPacketDispatcher_InvokePostSendHookSingle  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004119c0;
/* CNetPacketDispatcher_InvokePostSendHookBundle  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411a60;
/* CNetTransport_DirectPlaySendRaw  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411b60;
/* CNetTransport_FlushPendingAckBatchesAllPlayers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411d80;
/* CNetPlayerTable_GetPlayerDPIDSafe  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411f80;
/* SCoalesceSendBuffer_AppendPacket  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00411fe0;
/* SCoalesceSendBuffer_Reset  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412040;
/* CNetTransport_PurgeQueuesForPlayerSlot  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412070;
/* CFreeListPool_Alloc  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004120c0;
/* CHashTable_Init  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412160;
/* CNetTransport_JoinSession  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412370;
/* DPlay_ErrorToString  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412540;
/* CNetPlayerTable_Ctor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412960;
/* CNetPlayerTable_Dtor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004129d0;
/* CNetPlayerTable_RegisterCallbacks  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412a10;
/* CNetPlayerTable_SetLocalPlayerDPID  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412a40;
/* CNetPlayerTable_SetPlayerName  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412ad0;
/* CNetPlayerTable_SetPlayerSlotField  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412b30;
/* CNetPacketDispatcher_FindHandlerObjectByOpcode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412c80;
/* CNetPlayerTable_SetPlayerSlotBothFields  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412da0;
/* CNetPlayerTable_AddPlayer  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00412f40;
/* CNetPlayerTable_RemovePlayerByDPID  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413120;
/* CNetPlayerTable_NotifySessionLost  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004131f0;
/* CNetPlayerTable_BroadcastFullTableIfHost  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413210;
/* CNetPacketDispatcher_InstantiateAllHandlers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413360;
/* CNetPacketDispatcher_DestroyAllHandlers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004133d0;
/* CNetPlayerTable_ReallocateAndCopySlots  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413460;
/* CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004135c0;
/* CNetPlayerTable_BroadcastNameAndSyncDPlay  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413900;
/* CNetPacketDispatcher_InvokeAckHookSingle  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413ea0;
/* CNetPacketDispatcher_InvokeAckHookBundle  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00413f40;
/* CNetTransport_InitSendBuffersAndRateLimits  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004141e0;
/* CNetTransport_ClearAllUnreliableQueues  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004143c0;
/* CNetTransport_RemoveUnreliablePacketsForTarget  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414480;
/* CNetTransport_RemoveReliablePacketsForTarget  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414570;
/* CNetTransport_SendPacketByPeerMask  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414650;
/* CNetPacketHeap_AllocBlock  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004148e0;
/* CNetTransport_AllocateNextReliableSeqId  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004149a0;
/* CNetTransport_EnqueueUnreliablePacketNode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414a40;
/* CNetTransport_EnqueueReliablePacketNode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414b20;
/* CNetTransport_ServiceSendQueuesAndTimeouts  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414bf0;
/* CNetTransport_FlushPendingAckBatchForPlayer  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00414df0;
/* CNetTransport_SendPacketToDPID  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415010;
/* CNetTransport_CountPendingReliablePackets  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415230;
/* CNetTransport_CheckDuplicateAndQueueAck  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415260;
/* CNetTransport_ProcessReceivedAck  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415520;
/* CHashTable_RemoveNodeByKey  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004156b0;
/* CHashTable_Iterator_Create  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415720;
/* CHashTable_Iterator_Next  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415740;
/* Net_PoolAlloc16  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415780;
/* CFreeListPool_Alloc_0x0C_HashNode  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004158f0;
/* Net_PoolGrow20  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415a60;
/* CNetTransport_HostNewSession  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415d50;
/* CDirectPlayLobby_Ctor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415f70;
/* CDirectPlayLobby_ScalarDeletingDtor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415fa0;
/* CDirectPlayLobby_EnumerateServiceProviders  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00415fd0;
/* CDynArray_GetCountSafe  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416060;
/* DPProviderArray_CopyByIndex  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416080;
/* DPProviderArray_FindByName  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004160d0;
/* CDirectPlayLobby_CreateDirectPlay3Instance  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416160;
/* CDirectPlayLobby_InitializeProviderByName  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416200;
/* CDirectPlayLobby_ReleaseDirectPlayInstance  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416290;
/* CDynArray_FreeAndNullPtr  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004162b0;
/* CDirectPlayLobby_CreateHostTransportSession  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004162e0;
/* CNetHostTransport_ScalarDeletingDtor  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416590;
/* CDirectPlayLobby_EnumerateSessionsAndPlayers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x004165c0;
/* CDirectPlayLobby_SortEnumeratedSessionsAndPlayers  <- src/game/net_transport.cpp */
extern void *const strat_re_callee_0x00416850;
/* DPGameSessionList_GetCount  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00416910;
/* DPGameSessionList_GetSessionDesc  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00416930;
/* CNetClientSession_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00416980;
/* CNetProviderFactory_JoinGameSession  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004169b0;
/* DPGameSessionList_Destroy  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00416c00;
/* DPGameSessionList_EnumSessionsCallback  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00416e10;
/* CDPGameSessionInfo_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00417100;
/* CNetConnectionWizard_Ctor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004172c0;
/* CNetConnectionWizard_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00417390;
/* CNetConnectionWizard_RunPropertySheet  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00417410;
/* CNetConnectionWizard_JoinGamePageDlgProc  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00417ff0;
/* CNetConnectionWizard_IsDirectPlayProviderIPXorTCP  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004182d0;
/* CNetConnectionWizard_EnumSessionsWorkerThread  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418340;
/* CNetConnectionWizard_AreSessionListsEqual  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004183a0;
/* CNetConnectionWizard_RefreshGameSessions  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418660;
/* CNetConnectionWizard_InitJoinGamePage  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418860;
/* CImageListWrapper_AddBitmap  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418ac0;
/* CImageListWrapper_LoadAndAddBitmap  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418ae0;
/* CNetConnectionWizard_PopulateSessionTreeView  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418b40;
/* CNetConnectionWizard_UpdateWizardButtons  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418e10;
/* CNetConnectionWizard_CleanupOrFinishJoinGame  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00418f50;
/* CNetConnectionWizard_SaveTreeViewSelection  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419150;
/* CNetConnectionWizard_RestoreTreeViewSelection  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419290;
/* CWnd_CenterWindowOnParent  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419660;
/* CNetConnectionWizard_ReportError  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419700;
/* CNetMessageQueueMap_Ctor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004198e0;
/* CNetMessageQueueMap_Dtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004199f0;
/* CNetMessageQueueMap_PurgeStaleQueues  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419aa0;
/* CNetMessageQueueMap_RemoveQueueByKey  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419bd0;
/* Net_MsgEntryScalarDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419cb0;
/* CProjectileOrEffect_RegisterNetworkId  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419e70;
/* Effect_UnregisterAndBroadcastDestroy  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00419f80;
/* CProjectileOrEffect_ApplyNetworkStatePacket  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a180;
/* CProjectileOrEffect_SendNetworkStateUpdate  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a320;
/* CNetDistanceCuller_ComputeRecipientMask  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a4f0;
/* CProjectileOrEffect_ProcessIncomingNetPackets  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a5f0;
/* CProjectileOrEffect_InitFromTemplateIndex  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a700;
/* CNetMessageQueueEntry_SpawnRemoteEffect  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a830;
/* EffectManager_PurgeOrphanedRemoteEffects  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041a960;
/* CProjectileOrEffect_InitLocalEffect  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041aa60;
/* CFreeListPool_ReturnNode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ab00;
/* Hook_RegCreateKey  <- src/game/registry_fixes.cpp */
extern void *const strat_re_callee_0x0041ab20;
/* CRegistryKey_Close  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ab60;
/* CRegistryKey_SetValue  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ab80;
/* CRegistryKey_QueryValue  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041abb0;
/* CNetLobbyStateMachine_ResetState  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ae00;
/* CNetLobbyStateMachine_Tick  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ae10;
/* NetLobby_SetupLoadingBackgroundAndCursor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041b280;
/* DDraw_ClearBackBufferWithColor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041b460;
/* DDraw_BltWithRetry  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041b4d0;
/* CMultiplayerSetupScreen_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041b530;
/* CNetSessionFacade_Ctor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041bff0;
/* CNetWorldSyncManager_InitAndRunWizard  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041c150;
/* CNetWorldSyncManager_WaitForHostStart  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041c4f0;
/* CNetWorldSyncManager_PollConnectionStatus  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041c7c0;
/* CNetWorldSyncManager_SetCallbacks  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041c990;
/* CNetWorldSyncManager_FindSlotByPlayerNumber  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041c9b0;
/* CNetWorldSyncManager_GetPlayerNumberBySlot  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ca30;
/* CNetWorldSyncManager_SetPlayerSlotField0  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ca90;
/* NetConfig_LoadPlayerNameFromRegistry  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cac0;
/* NetConfig_SavePlayerNameToRegistry  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cb50;
/* CNetWorldSyncManager_ResetWorldState  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cba0;
/* CNetWorldSyncManager_DisconnectSession  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cd30;
/* CNetWorldSyncManager_ShutdownAndDestroyGlobal  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ce00;
/* CNetWorldSyncManager_PumpNetwork  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cef0;
/* CNetWorldSyncManager_EnablePacketLogger  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cf00;
/* CNetWorldSyncManager_DisablePacketLogger  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cf50;
/* CNetWorldSyncManager_TickWorldSync  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041cf80;
/* CNetWorldSyncManager_PurgeStaleObjects  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d030;
/* CNetWorldSyncManager_SetWorldSyncActive  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d050;
/* CNetWorldSyncManager_SendFileBlocking  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d080;
/* CNetWorldSyncManager_OnPlayerJoined  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d280;
/* CNetWorldSyncManager_OnPlayerLeft  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d3a0;
/* CNetWorldSyncManager_RegisterReplicatedEntity  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d6c0;
/* CNetWorldSyncManager_AppendStatusDialogText  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d860;
/* CNetWorldSyncManager_UpdatePreGameSync  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041d920;
/* CNetWorldSyncManager_SetPlayerReady  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041dbe0;
/* CNetWorldSyncManager_StartBattle  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041dda0;
/* CNetWorldSyncManager_AreAllEntitiesSynchronized  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041df00;
/* CNetPacketLogger_Tick  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041df80;
/* CFreeListPool_ResetAndClear  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041dfb0;
/* CFortressComponent_RegisterNetworkId  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e220;
/* CFortressComponent_BindRemoteNetworkId  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e390;
/* CFortressComponent_SendNetworkStateUpdate  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e410;
/* CFortressComponent_SerializeStateToBitstream  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e630;
/* CBitStream_Ctor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e7c0;
/* CBitStream_SerializeBit  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e850;
/* CBitStreamBuffer_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e930;
/* CFortressComponent_DeserializeStateFromBitstream  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041e970;
/* CFortressComponent_ProcessIncomingNetPacketsAndTick  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041eba0;
/* CFortressComponent_ResetControlState  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ecf0;
/* CFreeListPool_GrowByChunk  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ed20;
/* CNetComponentParam_PackNormalizedFloatPair  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f010;
/* CBitStream_ClampBitLength  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f2c0;
/* CNetComponentParam_UnpackNormalizedFloatPair  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f2e0;
/* CFortressComponent_AllocNetParamArray  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f510;
/* CFortressComponent_ConfigureNetParam  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f580;
/* CFortressComponent_SetNetParamValue  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f710;
/* CFortressComponent_WriteNetParamToBitstream  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041f8d0;
/* CBitStream_SerializeBits  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041fbc0;
/* BitfieldByte_SetOrClearBit  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041fca0;
/* CFortressComponent_ReadNetParamFromBitstream  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041fcd0;
/* CFortressComponent_IsNetParamDirty  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041ffc0;
/* CFortressComponent_GetNetParamValue  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0041fff0;
/* CFortressComponent_FreeNetParamArray  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004201f0;
/* CQuantizationTable_Init  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00420220;
/* CQuantizationTable_Free  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00420280;
/* D3DApp_DDrawCreate  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004205f0;
/* DD_FindDisplayMode  <- src/game/ddraw_display.cpp */
extern void *const strat_re_callee_0x420730;
/* D3DApp_GetSurfaceDesc  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00420920;
/* D3DApp_CreateFrontAndBackBuffers  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00420950;
/* D3DApp_CreateAndAttachPalette  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421240;
/* D3DApp_CreateZBuffer  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421450;
/* D3DApp_ReleaseSurfaces  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421670;
/* D3DApp_SetCooperativeLevel  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421720;
/* DD_SetDisplayMode  <- src/game/ddraw_display.cpp */
extern void *const strat_re_callee_0x4217f0;
/* D3DApp_RestoreDisplayMode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421870;
/* D3DApp_GetDisplayMode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004218d0;
/* D3DApp_ClearBuffers  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421950;
/* D3DApp_BPPToDBD  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421b00;
/* D3DApp_TotalVideoMemory  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421b90;
/* DDrawUtil_CreateOffscreenSurface  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421dc0;
/* DDrawUtil_LoadBitmapSurface  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421ea0;
/* DDrawUtil_ReLoadBitmapSurface  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421f50;
/* DDrawUtil_CopyBitmapToSurface  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00421fc0;
/* DDrawUtil_GetSurfaceRect  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422100;
/* DDrawUtil_ColorMatch  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422140;
/* DDrawUtil_SetColorKey  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422230;
/* D3DApp_CreateWindowAndDevice  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422260;
/* D3DApp_WindowProcHandler  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422580;
/* D3DApp_ShowBackBuffer  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422750;
/* D3DApp_AddDirtyRects  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422a50;
/* D3DApp_Pause  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422af0;
/* D3DApp_GetLastErrorString  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422c90;
/* D3DApp_Destroy  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422ca0;
/* D3DApp_ErrorToString  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00422d60;
/* D3DApp_QueryDirect3DInterfaces  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004234c0;
/* D3DApp_EnumDrivers  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00423530;
/* D3DApp_EnumDeviceCallback  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00423590;
/* D3DApp_CreateD3DDevice  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004237f0;
/* D3DApp_SetRenderState  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00423b40;
/* WinMain  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00424100;
/* D3DApp_DDEnumCapsCallbackSys_00424760  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00424760;
/* D3DApp_DDEnumCapsCallbackHw_00424870  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00424870;
/* Win_CreateMainWindow  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00424970;
/* Stratosphere_BuildDisplayConfig  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425100;
/* Stratosphere_InitD3DAndClipper  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425180;
/* Stratosphere_CreateD3DViewport  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425360;
/* Stratosphere_ReleaseD3DViewport  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425510;
/* D3D_Present  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425530;
/* SoftwareCursor_OnFrontBufferChanged  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425860;
/* SoftwareCursor_OnBackBufferChanged  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004258c0;
/* Stratosphere_SetAppActiveFlag1  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425ae0;
/* Stratosphere_SetAppActiveFlag2  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425af0;
/* App_Shutdown  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425b00;
/* Stratosphere_FatalErrorBox  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425cb0;
/* Stratosphere_InitCommandLineMultiplayer  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425d80;
/* Stratosphere_PlayIntroFMVs  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00425e70;
/* D3DApp_ApplyWindowStyle  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00426000;
/* D3DApp_StartGameFrameStep  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004260a0;
/* Menu_FrameStep_00426580  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00426580;
/* Menu_FrameStep_004266c0  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004266c0;
/* Stratosphere_ClearScreenBuffers  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004267f0;
/* D3DApp_AddDisconnectedPlayerId  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00426890;
/* D3DApp_HandleConnectionLost  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004268b0;
/* D3DApp_ConnectionLostModalDone  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00426910;
/* VFile_PrintfFormatted  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00426940;
/* D3DApp_DisplayModeReapplyFrameStep  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00426ab0;
/* Stratosphere_TeardownGameSubsystems  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427080;
/* CFontManager_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004273f0;
/* CTacticalMapScreen_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427410;
/* CBaseObject_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427430;
/* CTextInputBuffer_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427450;
/* CDirtyRectTracker_ScalarDeletingDtor  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427470;
/* Vec3_Normalize  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427490;
/* Vec3_CrossProduct  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427520;
/* Mat4_Multiply  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427560;
/* SingleInstanceMutex_Acquire  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004277a0;
/* SingleInstanceMutex_Release  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004277d0;
/* Display_Is16ColorMode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004277f0;
/* Cursor_Hide  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x427830;
/* Cursor_Restore  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x4278d0;
/* SoftwareCursor_InitAndLoadCursors  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427950;
/* CSoftwareCursorManager_SetHidden  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427d10;
/* CSoftwareCursorManager_SaveUnderAndDraw  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00427e10;
/* CSoftwareCursorFrame_BltToSurface  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428070;
/* Rect_OffsetToLocal  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428120;
/* Rect_Intersect  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428160;
/* CSoftwareCursorManager_ClampPosition  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004281e0;
/* CSoftwareCursorManager_FixedToPixel  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428220;
/* CSoftwareCursorManager_PixelToFixed  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428240;
/* CSoftwareCursorManager_SyncSharedPosition  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428260;
/* SoftwareCursor_Destroy  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428320;
/* CSoftwareCursorSprite_AdvanceAnimation  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428470;
/* CSoftwareCursorManager_GetPixelPosition  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004284d0;
/* SoftwareCursor_ReleaseStandardHandles  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428510;
/* LoadingProgressBar_ComputeTotal  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428590;
/* LoadingProgressBar_Create  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004285c0;
/* KeyboardHook_InstallSystemKeyBlocker  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004286d0;
/* KeyboardHook_UninstallSystemKeyBlocker  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428710;
/* KeyboardHook_LowLevelProc  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428750;
/* BlackBackdropWindow_Create  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004287e0;
/* BlackBackdropWindow_ShowFullscreen  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428880;
/* BlackBackdropWindow_Hide  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004288e0;
/* BlackBackdropWindow_Destroy  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428930;
/* D3DApp_ResetGlobals  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428970;
/* D3DApp_InvokeDestroyCallback  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x004289e0;
/* D3DApp_InvokeInitCallback  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428a10;
/* D3DApp_PickDriver  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428a40;
/* D3DApp_FilterDisplayModes  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428b60;
/* D3DApp_PickDisplayMode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428c00;
/* D3DApp_VerifyDriverAndMode  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428ce0;
/* D3DApp_InitDirtyRects  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00428fc0;
/* D3DApp_CopyRectList  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429010;
/* D3DApp_MergeRectLists  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429060;
/* D3DApp_UpdateWindowDimensions  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429400;
/* Strat_ReportError  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429470;
/* CFortress_RecalculateAggregateStats  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429680;
/* CFortress_UpdateMassAndSpeedMultipliers  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429b00;
/* CFortress_ValidateRepairBlueprints  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429bf0;
/* CFortress_SelectHighestPriorityRepairBlueprint  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429d20;
/* CFortress_CanAffordComponent  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429f10;
/* CFortress_TickAutoRebuildAndTileRepair  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x00429f70;
/* CFortress_ClearRepairBlueprints  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0042a2f0;
/* Fortress_SaveFortFile  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042a520;
/* Fortress_LoadFortFile  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042a610;
/* CFortress_RebuildGeometryAndPhysics  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0042a7b0;
/* FortFile_Check  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042a7c0;
/* FortFile_InitFromFortress  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042a910;
/* FortFile_Write  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042ab00;
/* FortFile_Read  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042ac30;
/* FortFile_Validate  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042af40;
/* CFortFileSerializer_ValidateTileConnectivityAndCost  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042b290;
/* CFortFileSerializer_ResetToMinimalDefaultFort  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042b540;
/* CFortFileSerializer_FloodFillAdjacentTiles  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042b6e0;
/* CFortFileSerializer_TryConnectHexTile  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042b780;
/* CFortFileSerializer_UpdateNeighborAdjacencyMask  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042ba20;
/* CFortFileSerializer_HasNeighborTileInDirection  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042bb50;
/* CFortFileSerializer_ValidateAndPlaceComponents  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042bbf0;
/* CFortFileSerializer_TryPlaceComponentFootprint  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042bf10;
/* FortFile_ApplyToFortress  <- src/game/fortfile.cpp */
extern void *const strat_re_callee_0x0042c180;
/* CFortFileUnitRecord_Deserialize  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042c3c0;
/* CFortFileUnitRecord_InstantiateOnFortress  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042c590;
/* CFortress_Construct  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042cb20;
/* CFortress_Destruct  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042ce30;
/* CFortress_InitFromSpawn  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042cf50;
/* CFortress_LoadFromSaveStream  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042d690;
/* CFortress_Shutdown  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042d870;
/* CFortress_AddOrFortifyHex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042daf0;
/* CFortress_SetHexStateSilent  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042dd10;
/* CFortress_HealHex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042ddd0;
/* CFortress_SellOrStripHexOrUnit  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042df80;
/* CFortress_DestroyHexAndCheckCalving  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042e340;
/* CFortress_ClearHexToEmpty  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042f4d0;
/* CFortress_ApplyHexImpactImpulse  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042f580;
/* CFortress_FloodFillHexGrid  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042f820;
/* CFortress_Build2DCollisionPolygon  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042f940;
/* CFortress_Generate3DRockMesh  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0042fc00;
/* CFortress_ComputeRockMeshVertexNormals  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004305a0;
/* CFortress_ExtractLightVectorsFromMatrix  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004308a0;
/* CFortress_UpdateRockMeshVertexLighting  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004308f0;
/* Fortress_RebuildAllActiveMeshes  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00430a40;
/* CFortress_ComputeBoundingRadiusAndBox  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00430a80;
/* CFortress_RebuildFortressGeometryIfDirty  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00430bd0;
/* CFortress_Rebuild3DMeshAndPerimeter  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00430c40;
/* CFortress_EvaluateRammingCollisionZone  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00430e00;
/* CFortress_MarkRammingHexRecursive  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431190;
/* CFortress_ApplyRammingCollisionDamage  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431470;
/* CFortress_BuildRotationScaleMatrix  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004315c0;
/* Fortress_BuildWorldTransform  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431660;
/* Fortress_RenderRockMeshAndShadow  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431710;
/* Fortress_RenderAllComponentsAndEffects  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431b30;
/* Fortress_ResetAllRockVertexColors  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431bb0;
/* Fortress_UpdateComponentsAndPowerDistribution  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00431be0;
/* Fortress_ScanNearbyFortresses  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004323c0;
/* Fortress_IsLineOfFireClearOfAllies  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004325a0;
/* Fortress_ScanNearbyWorldStructures  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00432870;
/* CFortress_UpdateTick  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00432a90;
/* CFortress_ProcessControlInputs  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00432d10;
/* CFortress_CalculatePropulsionCoefficients  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00433000;
/* CFortress_RefreshActiveStateFlags  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00433550;
/* CFortress_UpdateSpawnAndSinkScale  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00433580;
/* CFortress_IntegratePhysicsStep  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00433660;
/* CFortress_FindNextBridgeHexToBuild  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00433fc0;
/* CFortress_StepHexInDirection  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00434380;
/* CFortress_FindEnclosedHoleHexToBuild  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00434410;
/* CFortress_ValidateHexAction  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00434660;
/* CFortress_IsHexOccupied  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00434e40;
/* CFortressInfluenceGrid_AddUnitInfluenceToHex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00434e80;
/* CDynArray_RemoveAt  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435230;
/* CDynArray_GetElementPtr  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004352b0;
/* CFortressInfluenceGrid_RemoveUnitInfluence  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004352e0;
/* SInfluenceListNode_FindUnitIndex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435620;
/* CFortress_UpdateHexAndNeighborsTopology  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435660;
/* CFortress_IsNeighborHexOccupied  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435910;
/* CFortress_RebuildAllHexNeighborMasks  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004359c0;
/* CFortress_UpdateMaxStructureHeight  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435c00;
/* CFortress_GetFloatstonePointValue  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435c90;
/* CFortress_UpgradeFloatstone  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435d00;
/* CFortress_DowngradeFloatstone  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435de0;
/* CFortress_OnExternalComponentDestroyed  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435ed0;
/* CFortress_OnProjectileDestroyed  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00435f80;
/* CFortress_OnOtherFortressDestroyed  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436050;
/* CFortress_QueueHexBuildAction  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436100;
/* CFortress_QueueUnitRebuildFromBlueprint  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004361c0;
/* CFortress_QueueNewUnitBuild  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436220;
/* CFortress_CanPlaceUnitFootprint  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436260;
/* CFortress_BuildMissingHexesForUnitFootprint  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004363f0;
/* CFortress_SimulateHexBuildTotalCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436530;
/* CFortress_SimulateUnitPlacementTotalCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436780;
/* CFortress_SimulateBridgeHexBuildRecursive  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436bb0;
/* CFortress_SimulateHoleFillHexBuild  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00436f80;
/* CFortress_ProcessPendingBuildActions  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00437210;
/* CFortress_HasAnyOccupiedNeighborHex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004378b0;
/* CFortress_HasAnyComponentNeighborHex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00437950;
/* CFortress_BuildSweptCollisionBox2D  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00437a00;
/* CFortress_UpdateObstacleAvoidanceSteering  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00437c30;
/* CFortress_CheckProjectileHazardAvoidance  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00437d00;
/* CFortress_CheckFortressAvoidance  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00438250;
/* CFortress_CheckTerrainAvoidanceAndCollision  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004387d0;
/* CTerrainObstacle_ClipEdgesAgainstSweptBox  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00438ea0;
/* CFortress_ApplyAvoidanceSteeringOverride  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00439260;
/* AngleIntervalList_SubtractWedge  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004396c0;
/* CFortress_RecordImpactedPolygonEdge  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004397f0;
/* CFortress_EvaluateTargetQuery  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x004398c0;
/* CFortress_CheckTargetFortressRangeAndLOS  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00439c50;
/* CFortress_CheckWorldPointRangeAndLOS  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x00439fc0;
/* CFortress_FindClosestVisibleResourceDeposit  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043a310;
/* CFortress_UpdateExposedCoreOverload  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043a3b0;
/* CFortress_RenderPlacementPowerConduits  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043a690;
/* CFortress_RenderPlacementArcAndArrow  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043ab60;
/* CFortress_CanDowngradeFloatstone  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043ad40;
/* CFortress_TrimHexesOutsideFloatstoneRadius  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043adf0;
/* CFortress_CanAffordResourceCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043aec0;
/* CFortress_DeductResourceCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b010;
/* CFortress_AddResources  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b430;
/* CFortress_PruneUnfortifiedPerimeterHexes  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b4f0;
/* CFortress_UpdateBudgetSizeTierFromCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b7c0;
/* CFortress_AllocateRemainingBudgetToResources  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b870;
/* CFortress_NormalizeResourceRatios  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043b9e0;
/* CFortress_EnforceBudgetTierCap  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043ba70;
/* CFortress_CalculateTotalPointCost  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043bc90;
/* CFortress_StartDeathSequence  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043be70;
/* CFortress_UpdateDeathSequence  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043bf80;
/* CFortress_GetScreenSpaceBoundingRect  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043c480;
/* CFortress_ToggleSelectedComponentsPower  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043c690;
/* CFortress_AddHarvestedResource  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043c9a0;
/* DamageAttribution_UpdateLastAttacker  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043ca70;
/* Player_ArePlayersEnemies  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043caf0;
/* CFortress_RaiseAlertTimerByDamageType  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043cb60;
/* CFortress_RaiseAlertTimerByIndex  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043cbb0;
/* CFortress_DestroyManagedEffectArray  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043cbd0;
/* Footprint_InitLookupTables  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043cdc0;
/* Footprint_DumpTxt  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043cff0;
/* Footprint_BuildHexRotationTables  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043d0f0;
/* CFortress_EvaluateUnitPlacementFootprintPreview  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043d200;
/* Footprint_RenderFloatstoneRadiusRing  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043d780;
/* Footprint_RenderGhostUnitModel  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043d850;
/* Footprint_RenderPlacementHexHighlights  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043dac0;
/* CompCtor  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043dce0;
/* CFortressComponent_CtorFromSave  <- src/game/fortress.cpp */
extern void *const strat_re_callee_0x0043ec70;
/* CFortressComponent_Dtor  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0043f730;
/* CFortressComponent_RebuildAdjacentComponentSet  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004403f0;
/* CPtrSet_ScalarDeletingDestructor  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004406e0;
/* CFortressComponent_GetPrimaryEnergyDemand  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00440710;
/* CFortressComponent_GetSecondaryEnergyDemand  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004407b0;
/* CFortressComponent_UpdateTick  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00440850;
/* ClampTargetPoint  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00440c00;
/* Component_AimTurretAtTarget  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00440f60;
/* CFortressComponent_UpdateWeaponTargetingAndFire  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00441290;
/* CFortress_PredictFuturePositionAndHeading  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00442930;
/* CFortressComponent_AcquireAutoTarget  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00442bf0;
/* CFortressComponent_ApplyDamage  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00442e30;
/* CFortressComponent_RepairHealth  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00442fb0;
/* CFortressComponent_UpdateDamageSmokeState  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443170;
/* CPtrSet_Init  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443230;
/* CPtrSet_CopyConstruct  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443260;
/* CPtrSet_Destroy  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004432b0;
/* CPtrSet_AddUnique  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004432c0;
/* CPtrSet_Contains  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443300;
/* CPowerGridManager_Destroy  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443340;
/* CPowerGridManager_BuildConnectedGroups  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004433c0;
/* CPowerGridManager_FloodFillGroupDFS  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443580;
/* CPowerGridManager_DistributePowerAndEnergy  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443610;
/* CDamageStatScaler_RegisterScalableStat  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443c30;
/* CDamageStatScaler_UpdateStatsForHealth  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443ce0;
/* CFortressComponent_OnCoreDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443f80;
/* CFortressComponent_OnDestroyed_ScatterFloatstones  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00443fc0;
/* CAttackTarget_OnComponentDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004441f0;
/* CAttackTarget_OnFortressDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444230;
/* CAttackTarget_OnEntityDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444300;
/* CFortressComponent_ConsumeWeaponShotEnergyAndReload  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444340;
/* CFortressComponent_GetEffectiveMaxRange  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004443d0;
/* CFortressComponent_SpawnWeaponProjectile  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444460;
/* CFortressComponent_SpawnBallisticArtilleryProjectile  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444a10;
/* CFortressComponent_GetMuzzleWorldPosition  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444bf0;
/* CFortressComponent_NotifyComponentDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444dd0;
/* CFortressComponent_NotifyFortressDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00444eb0;
/* CFortressComponent_NotifyEntityDestroyed  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445090;
/* Comp_RemoveFromTargetQueue  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445110;
/* Comp_PushTargetQueueFront  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445160;
/* Comp_UpdateScreenPos  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445190;
/* Comp_ComputeScreenBounds  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445230;
/* Comp_FireHandler_01  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445a20;
/* Comp_TickBehavior_RepairBeam  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445ae0;
/* Comp_FireHandler_02  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445ce0;
/* Comp_TickBehavior_PulseChannel  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00445f90;
/* Comp_InitBehavior_Compass  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004466e0;
/* Comp_TickBehavior_Compass  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00446860;
/* Comp_InitBehavior_Oscillate  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00446af0;
/* Comp_TickBehavior_Oscillate  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00446c10;
/* Comp_InitBehavior_TwoParam  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00446f20;
/* Comp_TickBehavior_TwoParam  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00446fa0;
/* Comp_FireHandler_06  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004471b0;
/* Comp_TickBehavior_RingSpawn  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004472d0;
/* Comp_FireHandler_07  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004476c0;
/* Comp_TickBehavior_ChannelTorque  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004477e0;
/* Comp_FireHandler_08  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447990;
/* Comp_TickBehavior_ChannelTorque2  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447ab0;
/* Comp_FireHandler_09  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447c60;
/* Comp_TickBehavior_VelocityDamp  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447ce0;
/* Comp_FireHandler_10  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447e40;
/* Comp_TickBehavior_SlotToggle  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00447f70;
/* Comp_FireHandler_11  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004480f0;
/* Comp_TickBehavior_ArtilleryBurst  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004481a0;
/* Comp_ToggleBehavior_Consumer  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448260;
/* Comp_TickBehavior_Consumer  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448500;
/* Comp_FireHandler_13  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448640;
/* Comp_TickBehavior_OscillateSpawn  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448720;
/* Comp_FireHandler_14  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448830;
/* Comp_TickBehavior_MuzzleLead  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004488a0;
/* Comp_InitBehavior_StepSequence  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448df0;
/* Comp_TickBehavior_StepSequence  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00448ef0;
/* Comp_FireHandler_16  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449410;
/* Comp_TickBehavior_RotaryGun  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004494b0;
/* Comp_FireHandler_17  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449760;
/* Comp_TickBehavior_MuzzleFlash  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449780;
/* Comp_InitBehavior_Actuator  <- src/game/component.cpp */
extern void *const strat_re_callee_0x004497e0;
/* Comp_TickBehavior_Actuator  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449900;
/* Comp_FireHandler_19  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449ae0;
/* Comp_TickBehavior_WeaponShot  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449b30;
/* Comp_SpawnAttachedEffect  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449be0;
/* Comp_InitAllBehaviorSlots  <- src/game/component.cpp */
extern void *const strat_re_callee_0x00449f50;
/* Comp_BindCoreComponentAndInitSlots  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a110;
/* Comp_BindCoreComponent  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a150;
/* Comp_InitBehavior_DualSensorAnim  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a190;
/* Comp_TickBehavior_DualSensor  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a540;
/* Comp_InitBehavior_SingleSensorAnim  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a670;
/* Comp_TickBehavior_SingleSensorAnim  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044a8b0;
/* Comp_InitBehavior_ThreeAxisAnim  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044aa40;
/* Comp_TickBehavior_ThreeAxis  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044aaf0;
/* Comp_InitBehavior_ChannelRelay  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044abc0;
/* Comp_TickBehavior_ChannelRelay  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ac10;
/* Comp_InitBehavior_TwoChannelToggle  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ac80;
/* Comp_TickBehavior_TwoChannel  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ad10;
/* Comp_InitBehavior_Shield  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044b190;
/* Comp_TickBehavior_Shield  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044b2e0;
/* Comp_InitBehavior_PerimeterSweep  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044b5b0;
/* Comp_TickBehavior_Perimeter  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ba10;
/* Comp_InitBehavior_Type8  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044bf70;
/* Comp_TickBehavior_Type8  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044c180;
/* Comp_InitBehavior_CyclicActuator  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044c4b0;
/* Comp_TickBehavior_Cyclic  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044c5e0;
/* Comp_InitBehavior_Type10  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044c730;
/* Comp_TickBehavior_Type10  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044c770;
/* Comp_InitBehavior_PeriodicEffect  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ca10;
/* Comp_TickBehavior_Periodic  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ca90;
/* Comp_InitBehavior_DualChannelSequence  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ce80;
/* Comp_TickBehavior_DualSequence  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044d080;
/* Comp_InitBehavior_TimedPulse  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044d2c0;
/* Comp_TickBehavior_TimedPulse  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044d330;
/* Comp_InitBehavior_Type14  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044d370;
/* Comp_TickBehavior_Type14  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044d410;
/* Comp_InitBehavior_Type15  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044da10;
/* Comp_TickBehavior_Type15  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044da30;
/* Comp_InitBehavior_ProximityDetector  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044da50;
/* Comp_TickBehavior_Proximity  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dac0;
/* Comp_InitBehavior_LinearRamp  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dc90;
/* CFortressComponent_TickBehavior_LinearChannelRamp  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dd10;
/* Comp_DefaultTableHandler  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dd70;
/* CFortressComponent_StepAnimChannel  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dd80;
/* CFortressComponent_EvaluateSensorInput  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044dee0;
/* CFortressComponent_ExecuteTriggerAction  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044e4b0;
/* CFortressComponent_GetDistanceToNearestTerrainFeature  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ea40;
/* CFortressComponent_ApplyRadialTerrainEffect  <- src/game/component.cpp */
extern void *const strat_re_callee_0x0044ebb0;
/* CEditorPlacedObject_InitFromTemplate  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044f3b0;
/* CEditorPlacedObject_RebuildWorldCollisionAndTerrain  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044f5a0;
/* CEditorPlacedObject_UpdateTransformMatrix  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044f850;
/* CEditorPlacedObject_ComputeScreenBoundingBox  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044f870;
/* CEditorPlacedObject_DestroyAndReturnToFreeList  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044fc70;
/* CEditorPlacedObject_FindObjectLinkingToThis  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044fd70;
/* WorldEditor_EnterEditorMode  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044fdf0;
/* WorldEditor_InitLayersAndPools  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x0044fe90;
/* WorldEditor_ShutdownAndFreePools  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004501b0;
/* ModelProto_Dtor  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00450320;
/* WorldEditor_MainFrameLoop  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00450360;
/* Clock_MenuTick  <- src/game/clock_fixes.cpp */
extern void *const strat_re_callee_0x00450570;
/* CEditorCamera_UpdateInputAndMatrices  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00450800;
/* CEditorCamera_ResetToDefaultPose  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00450f50;
/* WorldEditor_UpdateInputAndTools  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00450f90;
/* WorldEditor_Render2DOverlaysAndHUD  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00454590;
/* WorldEditor_RenderStatusTextAndButtons  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00454800;
/* WorldEditor_Render3DObjectsAndPickHover  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00454c50;
/* WorldEditor_RenderSelectionGizmos  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00454e00;
/* CEditorPlacedObject_Render3DAxisGizmo  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00454f40;
/* WorldEditor_RenderCameraTargetCrosshair  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455180;
/* WorldEditor_RenderObjectLinkLines  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455280;
/* WorldEditor_ReadZBufferUnderCursor  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455360;
/* WorldEditor_UpdatePlacementTransformKeys  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455450;
/* WorldEditor_RenderRubberBandSelectionBox  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455c40;
/* WorldEditor_UpdateSelectionHotkeys  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00455ce0;
/* WorldEditor_ApplyTranslationToSelected  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456100;
/* WorldEditor_ApplyRotationToSelected  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456280;
/* WorldEditor_ApplyScaleToSelected  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004565b0;
/* WorldEditor_RenderLayerControlPanel  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456840;
/* WorldEditor_HandleLayerControlPanelClick  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456930;
/* WorldEditor_CancelActiveTransformDrag  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456b60;
/* WorldEditor_HandleToolbarAndButtonClicks  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456c60;
/* CEditorListBoxModal_Render  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00456fb0;
/* CEditorListBoxModal_UpdateInput  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004570a0;
/* CEditorListBoxModal_ConfirmSelection  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457390;
/* CEditorListBoxModal_Open  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457540;
/* WorldEditor_MaskFlagsOnAllObjects  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457670;
/* WorldEditor_SelectObjectsInScreenBox  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004576e0;
/* WorldEditor_GetFirstObjectInLayers  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004578f0;
/* WorldEditor_GetNextObjectInLayers  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457930;
/* WorldEditor_DoesLayerMatchFilter  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457980;
/* WorldEditor_MoveOrCopySelectedToLayer  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457a80;
/* WorldEditor_CloneSelectedObjectsWithOffset  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457c80;
/* WorldEditor_PurgePendingDeleteObjects  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00457fb0;
/* WorldEditor_RenderActiveToolReadout  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004580a0;
/* CEditorTextInputModal_Render  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458560;
/* CEditorTextInputModal_UpdateInput  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458680;
/* CEditorTextInputModal_ExecuteConfirmedCommand  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458900;
/* CEditorTextInputModal_Open  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458b40;
/* CFixedPtrArray79_Add  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458c50;
/* WorldEditor_SaveLayerToFile  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00458c70;
/* WorldEditor_LoadLayerFromFile  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00459150;
/* CEditorModelDescriptor_GetOrLoadModelPtr  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x004599d0;
/* WorldLoader_LoadMissionSpawnPoints  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00459a30;
/* WorldLoader_ScanLayerFileForSpawnPoints  <- src/game/world_editor.cpp */
extern void *const strat_re_callee_0x00459b90;
/* EditorObject_LinkSelectedSameTypeObjects  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00459e20;
/* EditorObject_CopyPropertyToSelectedObjects  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00459f40;
/* LoadWorldModels  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045a090;
/* WorldNav_BuildAllPairsShortestPaths  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045ac50;
/* WorldEditor_RenderWaypointNavGraph  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045b350;
/* WorldEditor_RenderCursorNearestWaypoints  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045b5c0;
/* WorldEditor_RenderCursorPathToSelectedWaypoint  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045b960;
/* Math2D_EdgeCrossProduct  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045bf30;
/* Math2D_MinOf4Points  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045bf70;
/* Math2D_MaxOf4Points  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045c020;
/* WindObject_GetRotatedCorners  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045c0d0;
/* WindGrid_RebuildFromWindObjects  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045c4e0;
/* WindGrid_SampleAtWorldXZ  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045cc30;
/* GroundTileMap_SetViewportTransform  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045ce50;
/* GroundTileCell_MaskSubTilesUnderTerrain  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045cf40;
/* GroundTileCell_ComputeSubTileTerrainShadowIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d100;
/* GroundTileMap_InitSubTileOffsetsAndUVTable  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d240;
/* GroundVisibleSet_Clear  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d390;
/* GroundVisibleSet_AddTileCoord  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d3e0;
/* GroundVisibleSet_TransformVisibleTiles  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d4e0;
/* GroundTile_TransformSubTiles  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0045d5a0;
/* GroundFog_ApplyVertexFogColor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045eec0;
/* GroundTileCell_TransformSingleSubTileVertex  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045efd0;
/* GroundVisibleSet_GetSubVertexPtr  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f180;
/* GroundVisibleSet_GetTileBaseVertexIndex  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f1a0;
/* GroundVisibleSet_RenderSubTileQuad  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f1c0;
/* GroundVisibleSet_ResetVertexColors  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f4d0;
/* GroundVisibleSet_EnsureVertexBufferCapacity  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f510;
/* GroundVisibleSet_ClearVertexFrameStamps  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f5f0;
/* GroundTileMap_Ctor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f620;
/* GroundTileMap_Dtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f6f0;
/* GroundTileMap_InitAndLoadMask  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045f770;
/* GroundTileCell_OperatorDeleteArray  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fb90;
/* GroundTileMap_SetTextureAndBlendTables  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fbd0;
/* GroundTileMap_GenerateAndSaveMaskFile  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fc10;
/* GroundTileMap_FreeTileGrid  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fe10;
/* GroundTileMap_SetRenderMode  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fe70;
/* GroundTileMap_RenderVisibleTiles  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x0045fe90;
/* GroundTileMap_TransformAllTilesForOverview  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004600a0;
/* SectorListEmpty_WriteToStream  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460210;
/* SectorListSmall_AllocCounterBlock  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460280;
/* SectorListSmall_AddOrIncrementSector  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004602c0;
/* SectorListSmall_PromoteMaxSector  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460360;
/* SectorListSmall_WriteToStream  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004603c0;
/* SectorListDynamic_Dtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460450;
/* SectorListBuilder_BeginBuild  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460470;
/* SectorListBuilder_AddSectorKey  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004604f0;
/* SectorListBuilder_FinalizeAndSort  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460620;
/* SectorListDynamic_ContainsKey  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460700;
/* SectorListBuilder_CreateOptimalSectorList  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460750;
/* SectorListDynamic_WriteToStream  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460880;
/* SectorListBuilder_ReadFromStream  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460900;
/* SectorListEmpty_GetSectorAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460b20;
/* SectorListEmpty_ContainsKey  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460b30;
/* SectorListSmall_ScalarDeletingDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460b50;
/* SectorListSmall_SetSectorKeyAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460b70;
/* SectorListSmall_SetSectorAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460bb0;
/* SectorListSmall_GetSectorCount  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460bd0;
/* SectorListSmall_GetSectorAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460be0;
/* SectorListSmall_ContainsKey  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c00;
/* SectorListDynamic_SetGridCellKeyAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c30;
/* SectorListDynamic_SetSectorAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c50;
/* SectorListDynamic_GetSectorCount  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c70;
/* SectorListDynamic_GetSectorAt  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c80;
/* SectorListDynamic_ScalarDeletingDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460c90;
/* TileMapImage_LoadFromFile  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460cd0;
/* TileMapImage_Allocate  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460e40;
/* TileMapImage_Free  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460ec0;
/* TileMapImage_ReplaceZeroBytesWithOne  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460ee0;
/* TileMapImage_ReadBlock  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460f10;
/* TileMapImage_WriteBlock  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00460fa0;
/* TileMapImage_SaveToFile  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461030;
/* TileMapImage_FlipVertically  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461130;
/* MeshSlice_InitSignLookupTable  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461540;
/* MeshColliderBuilder_Ctor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461780;
/* MeshColliderBuilder_ScalarDeletingDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004618c0;
/* MeshColliderBuilder_Dtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461a10;
/* MeshColliderBuilder_VtBuildHeightfield_00461b50  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461b50;
/* MeshColliderBuilder_BuildSlicedContourLoop_00461b70  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00461b70;
/* LedgeBuilder_ExtractFilteredPoints_00461f10  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00461f10;
/* ContourList_Free  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004620d0;
/* MeshColliderBuilder_BuildContourPolygons  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462120;
/* MeshColliderBuilder_BuildTriangleEdgeRecords_00462500  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462500;
/* MeshSliceEdge_ScalarDeletingDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004627e0;
/* MeshSliceEdgeArray_ScalarDeletingDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462800;
/* MeshColliderBuilder_SliceEdgesByPlaneY_00462860  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462860;
/* MeshColliderBuilder_LinkSliceEdgesAtHitPoints_004629b0  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004629b0;
/* Vec3f_Equals  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462e20;
/* MeshSliceEdge_Equals  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462e60;
/* MeshSliceEdge_Ctor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462e90;
/* MeshSliceEdge_BaseDtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462ea0;
/* Vec3f_IsDistanceXZSquaredLessThan  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462eb0;
/* MeshColliderBuilder_ChainSliceEdgesIntoLoops  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00462f00;
/* Polygon2D_RemoveColinearVertices  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004631b0;
/* MeshColliderBuilder_FindOrAddUniqueVertex  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004632d0;
/* Polygon2D_EnsureClockwiseWinding  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00463470;
/* Turret_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00463920;
/* Turret_InitStats  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x004639c0;
/* Turret_ScanNearest  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00463b70;
/* Turret_ValidateTarget  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00463c30;
/* PopupTurret_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00463d20;
/* LavaVent_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464030;
/* Floatstone_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464280;
/* Floatstone_ResetTimers  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464420;
/* Floatstone_Update  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464480;
/* Floatstone_OnHit  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464680;
/* Floatstone_ApplyDamage  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x004646c0;
/* Floatstone_RegisterNetId  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464960;
/* Matrix_CopyOrtho  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464a00;
/* LedgeBuilder_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464cb0;
/* LedgeBuilder_Dtor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00464cd0;
/* Triangle3D_UnitNormal  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x004652f0;
/* Mesh_DoEdgesShareXZ  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465520;
/* StaticEntity_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465af0;
/* StaticEntity_ClearDamage  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465c80;
/* StaticEntity_ApplyNetState  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465e60;
/* StaticEntity_RegisterNetId  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465f00;
/* StaticEntity_InitNetAuthority  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00465fa0;
/* Proj_Ctor  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00466430;
/* Proj_MoveToActive  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00466510;
/* CProjectileOrEffect_ActivateAndInitModel  <- src/game/entities.cpp */
extern void *const strat_re_callee_0x00466540;
/* Proj_DeactivateAndReturnToPool  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466590;
/* Proj_Destroy  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466620;
/* Proj_OnFortressDestroyed  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466670;
/* Proj_OnComponentDestroyed  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466990;
/* Proj_InitFromArchetype  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466a90;
/* Proj_SpawnFromWorldEntity  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466d80;
/* Proj_SpawnEffect  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00466e50;
/* Proj_LinkActive  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00467020;
/* Proj_SpawnFromFortress  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00467050;
/* Proj_SpawnFromComponent  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004671d0;
/* Proj_SpawnSubMunition  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00467380;
/* Proj_SpawnWithVelocity  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00467550;
/* Proj_UpdatePhysicsStep  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004675a0;
/* Proj_SimulateMovementStep  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00467620;
/* Proj_AcquireTargetHex  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00468c70;
/* Proj_FindNearestEnemyFortress  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004692e0;
/* Proj_PredictInterceptTime  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004693c0;
/* Proj_UpdateLifetime  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00469840;
/* Proj_StepAnimation  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004699e0;
/* Proj_AdvanceAnimChannel  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00469b10;
/* Proj_SubmitRender  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00469cb0;
/* Proj_ApplyDecoyAttraction  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00469e20;
/* FireComponentWeapon  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00469f80;
/* FireWorldTurretAtPos  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046a1b0;
/* Proj_FireComponentWeaponAtMovingHex  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046a2f0;
/* ApplyAccuracyScatter  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ab40;
/* Fortress_SpawnRadialDebrisRing  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ac50;
/* ParticleSpawnBurst  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ae40;
/* SpawnParticleSpread  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046aea0;
/* FloatstoneBurst  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046b120;
/* Proj_SpawnChunkEffect  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046b430;
/* SpawnHexSurfaceEffect  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046b6e0;
/* SpawnWorldSpaceWithVel  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046b7c0;
/* CollisionUpdate  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046b8f0;
/* TriggerImpactEffects  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046c590;
/* ExecuteSpecialPayload  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046c840;
/* NarrowTop  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046d1d0;
/* Proj_CheckFortress3DHexGrid  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046d7a0;
/* Proj_CheckFortressHullPolygonCollision  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046d960;
/* Proj_CheckFortressDomeSphere  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046de90;
/* Fortress_SpawnAttachedHexEffect  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046dff0;
/* Fortress_DestroyAttachedEffectsByMask  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e0e0;
/* Fortress_DestroyAttachedHexEffectsByMask  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e1b0;
/* Fortress_ConvertAttachedEffectsToWorldProjectiles  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e2b0;
/* Fortress_TransformLocalPointToWorld  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e500;
/* Proj_CopyStateFrom  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e5b0;
/* Proj_SpawnRadialSubMunitions  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046e8f0;
/* Proj_RegisterIncomingWarning  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ea70;
/* Cursor_DestroyHardwareCursors  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ec70;
/* Cursor_SetActiveCursor  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ecc0;
/* Cursor_RenderSoftwareCursor  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ed90;
/* Sprite_Draw8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ee20;
/* Sprite_Draw16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046ef60;
/* Sprite_BlitHardwareWrapper  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f0b0;
/* Sprite_BlitHardwareSurface  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f0d0;
/* Sprite_BlitZ8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f220;
/* Sprite_BlitZ16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f380;
/* GlyphRun_Blit8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f4f0;
/* GlyphRun_Blit16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f610;
/* Sprite_TileBlit8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f750;
/* Sprite_TileBlit16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046f8e0;
/* Radar_TerrainBlit8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046fab0;
/* Radar_TerrainBlit16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x0046fe70;
/* Sprite_MaskedBlit8Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470240;
/* Sprite_MaskedBlit16Bit  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004704c0;
/* SpriteManager_BindSpriteSheetPointers  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470750;
/* Beam_ClearAll  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470a70;
/* Beam_UpdateTimers  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470a90;
/* Beam_AddBeam  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470ad0;
/* GraphicsEngine_Init  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00470d20;
/* Font_InitAllFonts  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x004715f0;
/* Font_ParseGlyphRange  <- src/game/projectile.cpp */
extern void *const strat_re_callee_0x00471650;
/* CBitmapFont_DrawString8Bit  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471700;
/* CBitmapFont_DrawString16Bit  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471880;
/* CBitmapFont_DrawStringOpaque8Bit  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471a20;
/* CBitmapFont_DrawStringOpaque16Bit  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471c00;
/* CBitmapFont_MeasureStringWidth  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471e10;
/* CBitmapFont_WrapLineToWidth  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471ea0;
/* CBitmapFont_CountWrappedLines  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00471fa0;
/* CBitmapFont_ExtractWrappedLineByIndex  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00472050;
/* CBitmapFont_HitTestCharIndexAtX  <- src/game/bitmap_font.cpp */
extern void *const strat_re_callee_0x00472110;
/* GraphicsEngine_LockBackAndZBuffers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004721b0;
/* GraphicsEngine_UnlockBackAndZBuffers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00472250;
/* GraphicsEngine_Render3DOverlaysAndBlitViewport  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00472280;
/* GraphicsEngine_RenderSelectionBoxAndConsole  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004724f0;
/* HudManager_LockAndRenderToCacheSurface  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004726a0;
/* CFortressComponent_RenderPowerGridConduits  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00472760;
/* PowerGrid_RenderConduitModelBetweenPoints  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00472840;
/* Wireframe3D_AddPolarArcSector  <- src/game/wireframe3d.cpp */
extern void *const strat_re_callee_0x00472ab0;
/* Wireframe3D_AddPolarLineSegment  <- src/game/wireframe3d.cpp */
extern void *const strat_re_callee_0x00472bb0;
/* Wireframe3D_AddHorizontalLineSegment  <- src/game/wireframe3d.cpp */
extern void *const strat_re_callee_0x00472cb0;
/* Wireframe3D_Add3DLineSegment  <- src/game/wireframe3d.cpp */
extern void *const strat_re_callee_0x00472d20;
/* Wireframe3D_FlushQueuedLines  <- src/game/wireframe3d.cpp */
extern void *const strat_re_callee_0x00472d90;
/* CFortress_RenderBuildBoundaryAndHeadingArrow  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00472e80;
/* UnitDef_RenderFiringArcPreview  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00473150;
/* UnitDef_RenderFootprintOrientationArrow  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004735e0;
/* CFortressComponent_RenderActiveFiringArcAndShield  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004736f0;
/* Draw2D_OutlineRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00473e60;
/* Draw2D_HLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00473ee0;
/* Draw2D_HLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00473f50;
/* Draw2D_VLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00473fd0;
/* Draw2D_VLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474040;
/* Draw2D_FillRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004740c0;
/* Draw2D_ProgressBar  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474100;
/* Draw2D_DarkenHLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474230;
/* Draw2D_DarkenHLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474290;
/* Draw2D_DarkenVLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474300;
/* Draw2D_DarkenVLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474370;
/* Draw2D_ZBufferedClippedLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004743e0;
/* Draw2D_ZBufferedClippedLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004747a0;
/* Draw2D_ClippedLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474b50;
/* Draw2D_ClippedLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00474e00;
/* Draw2D_ZBufferedHLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004750c0;
/* Draw2D_ZBufferedHLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475140;
/* Draw2D_ZBufferedVLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004751e0;
/* Draw2D_ZBufferedVLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475280;
/* Draw2D_ZBufferedDarkenHLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475330;
/* Draw2D_ZBufferedDarkenHLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004753c0;
/* Draw2D_ZBufferedDarkenVLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475460;
/* Draw2D_ZBufferedDarkenVLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475500;
/* Draw2D_PutPixel8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004755b0;
/* Draw2D_PutPixel16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004755f0;
/* Draw2D_ZBufferedPoint8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475640;
/* Draw2D_ZBufferedPoint16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004756a0;
/* Draw2D_ZBufferedLine8Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475710;
/* Draw2D_ZBufferedLine16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475850;
/* HexOverlay_RenderColored3DHex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004759c0;
/* Palette_FindClosestColorIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00475a60;
/* D3DHelper_BuildHexExecuteBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004763e0;
/* UnitPreview_Render3DComponentModel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00476790;
/* CSpriteSheet_AllocateBlank  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004769a0;
/* CSpriteSheet_LoadFromLbmFile  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00476b10;
/* CLbmImage_ScalarDeletingDtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00476f70;
/* CSpriteSheet_Dtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00476ff0;
/* CSpriteSheet_Convert8BitTo16Bit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477050;
/* CSpriteSpanMask_Ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477150;
/* CSpriteSpanMask_Dtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477230;
/* LineBatcherCtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477400;
/* CD3DLineBatcher_InitMaterialsAndColorMap  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477410;
/* CD3DLineBatcher_FlushAllBuckets  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004774a0;
/* CD3DLineBatcher_ResetBuckets  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004775e0;
/* CD3DLineBatcher_AddLine3D  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477620;
/* UnitDef_CountValidStatLines  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477910;
/* UnitDef_FormatStatLineByIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477980;
/* Res_LayoutSelect  <- src/game/resolution.cpp */
extern void *const strat_re_callee_0x477b80;
/* CHudManager_Construct  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477c50;
/* CHudManager_Destruct  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477d20;
/* CHudManager_CheckResolutionOrModeChange  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477d30;
/* CHudManager_UpdateAllPanelStates  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477e00;
/* CHudManager_InvalidateAll  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477fb0;
/* CHudManager_CheckModalDialogStateChange  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00477fe0;
/* CHudManager_UpdateResourceCountersState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004780a0;
/* CHudManager_UpdateCompassAndWaypointsState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00478170;
/* CHudManager_UpdateSpeedIndicatorState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00478410;
/* CHudManager_UpdateWindIndicatorState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004784b0;
/* CHudManager_UpdateUnitPreviewState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00478670;
/* CHudManager_UpdateInspectorState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00478810;
/* CHudManager_RenderDirtyPanels  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004795f0;
/* CHudManager_RenderGameplayTreeAndButtons  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004797a0;
/* CHudManager_RenderDirectToScreenOverlays  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004798b0;
/* CHudManager_BlitDirtyRectsToScreen  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00479a10;
/* CHudManager_EndFrameAndSwapDirtyBuffers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00479b50;
/* CHudManager_RenderStaticHudFrame  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00479c00;
/* CHudManager_RenderResourceCounters  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047a0e0;
/* CHudManager_RenderCompassStrip  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047a300;
/* CHudManager_RenderSpeedIndicator  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047a6e0;
/* CHudManager_RenderWindIndicator  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047a7e0;
/* CHudManager_RenderMultiModeStatusPanel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047a9a0;
/* CHudManager_RenderWrappedObjectiveText  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047aeb0;
/* CHudManager_Render3DUnitPreviewViewport  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047af70;
/* CHudManager_RenderInspectorPanel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047b230;
/* CHudManager_ClearInspectorRows  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047cd00;
/* CHudManager_RenderTargetJewelStatusText  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047cf00;
/* CHudManager_RenderChatInputBox  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d010;
/* CHudManager_RenderTopMessageBanner  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d370;
/* CHudManager_RenderBottomMessageBanner  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d590;
/* CHudManager_BlitChatBoxToScreen  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d7b0;
/* CHudManager_BlitTopMessageBannerToScreen  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d8b0;
/* CHudManager_BlitBottomMessageBannerToScreen  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047d9a0;
/* CHudManager_RenderViewportBorderFill  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047da90;
/* CHudManager_BlitSpriteAndAddDirtyRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047de30;
/* CHudManager_BlitSpriteAtPosAndAddDirtyRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047dea0;
/* CHudManager_AddSpriteDirtyRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047df20;
/* CHudManager_AddDirtyRectXYWH  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047df70;
/* CHudManager_AddDirtyRect  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047dfb0;
/* CHudManager_SubtractRectFromDirtyList  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047e160;
/* CHudManager_MergeDirtyRectLists  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047e410;
/* CHudManager_InvalidateStatusPanelIfMode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047e960;
/* CHudManager_InvalidateStatusPanel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047e980;
/* Cheat_ExecuteByIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047e990;
/* Cheat_DecodeAndExecuteString  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f3e0;
/* CUiTreeNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f600;
/* CUiTreeNode_Return0  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f6c0;
/* CUiTreeNode_GetNodeType  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f6d0;
/* CUiTreeNode_GetColorScheme  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f6e0;
/* CUiTreeNode_GetLabelPtr  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f6f0;
/* CUiTreeNode_scalar_deleting_dtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f700;
/* CUiTreeNode_dtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f720;
/* CUiTreeNode_RebuildFortBuildTree  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f7d0;
/* CUiTreeNode_InsertFortressNodeSorted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f820;
/* CUiTreeNode_UpdateCategorySeparators  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f900;
/* CUiTreeNode_LayoutChildrenRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047f9f0;
/* CUiTreeNode_RenderChildrenRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047fa20;
/* CUiTreeNode_AssignSequentialFlatIndices  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047fa50;
/* CUiTreeNode_LayoutNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047fa80;
/* CUiTreeNode_RenderNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0047faf0;
/* CUiTreeNode_DrawBracketSprites  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00480b30;
/* CUiTreeNode_ShowInfoTip  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00480c20;
/* CUiTreeNode_BlitInfoTipToBackBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00480e20;
/* CUiTreeNode_HitTestButtons  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00480ed0;
/* CUiTreeNode_HitTestScrollableTree  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00480f30;
/* CUiTreeNode_SelectActivateNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481090;
/* CUiTreeNode_CheckVisibilityChain  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481170;
/* CUiTreeNode_DeselectAllRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004811b0;
/* CUiTreeNode_DeselectEntireTree  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481220;
/* CUiTreeNode_CollapseEntireTree  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481240;
/* CUiTreeNode_CollapseBranchRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481280;
/* CUiTreeNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004812b0;
/* CUiTreeNode_HitTestNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004816c0;
/* CUiTreeNode_BoxSelectTreeNodes  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004818f0;
/* CUiTreeNode_BoxSelectNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481980;
/* CUiTreeNode_DrawLabelGlyphs  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481c10;
/* CUiTreeNode_ModifyStateFlagsRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481d30;
/* CUiTreeNode_ApplyToChildren  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481d80;
/* CUiTreeNode_UpdateChildrenAndPruneDeleted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481db0;
/* CUiTreeNode_Update3DBracketsForChildren  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481df0;
/* CUiTreeNode_Update3DBracketsRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481e40;
/* CUiTreeNode_HitTest3DBrackets  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481e80;
/* CUiTreeNode_FindNodeBy3DBracketHit  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481ed0;
/* CUiTreeNode_Render3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00481f30;
/* CUiTreeNode_TriggerAlertFlash  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00482290;
/* CUiFortressNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00482300;
/* CUiFortressNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00482450;
/* CUiFortressNode_DetachFortress  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00482490;
/* CUiFortressNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004824b0;
/* CUiFortressNode_EvaluatePointRadarVisibility  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00482cc0;
/* CUiFortressNode_InsertComponentNodeSorted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483170;
/* CUiFortressNode_InsertRepairSlotNodeSorted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483440;
/* CUiFortressNode_Compute3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004836e0;
/* CUiFortressNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483730;
/* CUiFortressNode_SelectNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004837a0;
/* CUiFortressNode_DeselectAllRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483810;
/* CUiFortressNode_Render3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004838a0;
/* CUiBuildListRootNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483aa0;
/* CUiBuildListRootNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483db0;
/* CUiBuildListRootNode_ClearFortressLink  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483e00;
/* CUiBuildListRootNode_InsertBuildableUnitSorted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00483e30;
/* CUiBuildListRootNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004840b0;
/* CUiComponentNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004842c0;
/* CUiComponentNode_GetTypeIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484420;
/* CUiComponentNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484430;
/* CUiComponentNode_DetachComponent  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484470;
/* CUiComponentNode_ComponentIs  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484490;
/* CUiComponentNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004844b0;
/* CUiComponentNode_ApplyArgToComponentAndChildren  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004849b0;
/* CUiComponentNode_OnSelectionChanged  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484a00;
/* CUiComponentNode_Compute3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484a30;
/* CUiRepairSlotNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484a70;
/* CUiRepairSlotNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484b10;
/* CUiRepairSlotNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484b40;
/* CUiTreeNode_Compute3DBracketStub  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484ca0;
/* CUiRepairSlotNode_SelectNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484cb0;
/* CUiWorldObjectNode_GetIndexedShort  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484d00;
/* CUiWorldObjectNode_OnControlChar  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484d20;
/* CUiWorldObjectNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484d80;
/* CUiWorldObjectNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484e60;
/* CUiWorldObjectNode_DetachObject  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484ea0;
/* CUiWorldObjectNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00484ec0;
/* CUiWorldObjectNode_Compute3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004854b0;
/* CUiWorldObjectNode_HitTest3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004854e0;
/* CUiWorldObjectNode_Render3DBracket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485540;
/* CUiCategoryFolderNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004856e0;
/* CUiCategoryFolderNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004857c0;
/* CUiCategoryFolderNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004857f0;
/* CUiBuildUnitNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004858c0;
/* CUiBuildUnitNode_GetDefIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485950;
/* CUiBuildUnitNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485960;
/* CUiBuildUnitNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485990;
/* CUiBuildUnitNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485a90;
/* CUiLandToolNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485b20;
/* CUiLandToolNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485b50;
/* CUiLandToolNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485d70;
/* CUiSeparatorNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485e20;
/* CUiSeparatorNode_LayoutNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485e50;
/* CUiSeparatorNode_RenderNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485e60;
/* CUiSeparatorNode_HitTestNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485ef0;
/* CUiSeparatorNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485f00;
/* CUiTreeNode_ReturnOneStub  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00485ff0;
/* CUiTargetJewelNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486000;
/* CUiTargetJewelNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486030;
/* CUiTargetJewelNode_RenderNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004860b0;
/* CUiTreeNode_NoOpStub  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486170;
/* CUiTargetJewelNode_HitTestNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486180;
/* CUiTargetJewelNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004861f0;
/* CUiHudButtonNode_ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486340;
/* CUiHudButtonNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486520;
/* CUiHudButtonNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486550;
/* CUiHudButtonNode_RenderNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00486af0;
/* CUiHudButtonNode_HitTestNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00487450;
/* CUiHudButtonNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004874e0;
/* CUiInfoPanelButtonNode_scalar_deleting_destructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00487a10;
/* CUiInfoPanelButtonNode_UpdateState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00487a40;
/* CUiInfoPanelButtonNode_RenderNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00487c60;
/* CUiInfoPanelButtonNode_HitTestNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488170;
/* CUiInfoPanelButtonNode_OnCtrlKeyCommand  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004882c0;
/* CUiInfoPanelButtonNode_CheckVisibilityChain  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488a60;
/* CUiInfoPanelButtonNode_ClearSelectionState  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488a70;
/* UiTree_ResetSelGlobals  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488aa0;
/* UiTree_EvaluateContextButtonMask  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488af0;
/* UiTree_InitAll  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00488d90;
/* UiTree_InitMinimalTreesAndRadar  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004899a0;
/* UiTree_ShutdownAll  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489ad0;
/* UiTree_DestroyWorldAndBuildTrees  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489c10;
/* UiTree_PopulateWorldAndBuildTrees  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489c60;
/* Font_DrawCenteredAtPoint  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489ed0;
/* Font_DrawCenteredAtXY  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489f10;
/* Font_DrawRightAlignedAtXY  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489f50;
/* UiTree_Render3DTargetBracketsAndWaypoints  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00489f90;
/* UiTree_UpdateAllTreesAndScrollbars  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048a130;
/* CUiScrollBar_Render  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048a4f0;
/* CUiScrollBar_HitTestPart  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048a7a0;
/* CUiScrollBar_HandleMouseEvent  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048a830;
/* CUiScrollBar_UpdateContinuousScrollAndDrag  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048a950;
/* CUiScrollBar_ClampAndRecalcThumb  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ab60;
/* UiTree_InsertWorldObjectSorted  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ac20;
/* Waypoint_FindNextActiveIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048aec0;
/* CFortress_IsPointOccludedByTerrain  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048af40;
/* Radar_InitAndGenerateTerrainMap  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b350;
/* CRadarDisplay_Init  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b890;
/* CRadarDisplay_ZoomOut  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b900;
/* CRadarDisplay_ZoomIn  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b930;
/* CRadarDisplay_UpdateEffectiveRangeAndScale  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b960;
/* CRadarDisplay_Render  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048b9e0;
/* Math_RoundFloatToInt  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c610;
/* CRadarDisplay_WorldXZToRadarPixel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c650;
/* CRadarDisplay_RadarPixelToScreenPixel  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c790;
/* CRadarDisplay_IsPixelInsideCircularMask  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c7c0;
/* Viewport_SetRenderTargetSurface  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c9e0;
/* Viewport_ClearUnitPreviewZBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048c9f0;
/* Viewport_UpdateMain3D  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ca40;
/* Viewport_CreateUnitPreviewViewport  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048cef0;
/* Viewport_ConfigureUnitPreviewViewport  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048cf80;
/* Jumpgate_BuildBothFootprintContours  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048d220;
/* Jumpgate_BuildBasePillarQuad2D  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048d2b0;
/* Jumpgate_BuildTeleportTriggerZoneQuad2D  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048d540;
/* Jumpgate_Build4ArchPillarOBBs  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048d740;
/* Matrix4x4_RotateLocalZDeg  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048dad0;
/* CJumpgateObject_Ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048dd80;
/* Segment2D_DoSegmentsIntersectXZ  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048e410;
/* Segment2D_ComputeIntersectionPointXZ  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048e580;
/* CCollisionObject_RaycastHeightfieldAndNormal  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048e610;
/* CHeightfieldGrid_GridXToWorldX  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x0048e9e0;
/* CHeightfieldGrid_GridZToWorldZ  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x0048e9f0;
/* CHeightfieldGrid_GetGridPointWorldPos  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x0048ea00;
/* Vector3_Distance  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ea50;
/* Projectile_ReflectVelocityOffNormal  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ea90;
/* CJumpgateObject_ScalarDeletingDestructor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ec80;
/* CJumpgateObject_ResetStateAndTimers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ecc0;
/* CJumpgateObject_AddPillarOBB  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ed20;
/* Mat4x4_Invert  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048f060;
/* Mat4x4_ComputeAdjoint  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048f380;
/* Mat4x4_TransformPoint  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048fb40;
/* Vector3_NegateXZ  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048fbc0;
/* Vector3_NormalizeInPlace  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048fbe0;
/* CJumpgateObject_InitTriggerZoneContour  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048fc50;
/* CCollisionObject_TestFortressPolygonAgainstContour  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0048ff00;
/* CCollisionObject_ClipContourEdgesToAABB  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00490180;
/* CCollisionObject_IntersectActiveEdgesWithFortress  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00490250;
/* COrientedBoundingBox_RaycastSegment  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004908d0;
/* COrientedBoundingBox_ClipSegmentToLocalBox  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00490d80;
/* Ray1D_ComputeSlabIntersectionT  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491250;
/* Obb_IsPointAtTInsideBox  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004912a0;
/* CJumpgateObject_UpdateAnimationAndTeleportFortresses  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491790;
/* CJumpgateObject_ApplyNetStatePacket  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491c00;
/* CJumpgateObject_BuildDebugExecuteBuffers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491c30;
/* CJumpgateObject_RegisterNetEntityId  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491d00;
/* CHashTable_InsertNode  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00491da0;
/* MeshGeomExtractor_Ctor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00491f80;
/* MeshGeomExtractor_Dtor  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00492110;
/* CMeshGeometryExtractor_BuildHeightfieldFromMesh  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004921c0;
/* Math2D_PointEdgeSignedArea  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004929b0;
/* Math_SignWithEpsilon  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x004929e0;
/* CMeshGeometryExtractor_ExtractTransformedVertices  <- src/game/terrain.cpp */
extern void *const strat_re_callee_0x00492a20;
/* CCollisionObject_Ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00492d60;
/* CCollisionObject_ScalarDtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004930a0;
/* CCollisionObject_Dtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493130;
/* CCollisionObject_SetModelInstance  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004931b0;
/* CCollisionObject_ForwardDamageToWorldEntity  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493250;
/* CCollisionObject_InitSingleContour  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493270;
/* CCollisionObject_InitMultipleContours  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004932f0;
/* CCollisionObject_ComputeContourBounds  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004933c0;
/* CCollisionObject_BuildDebugExecuteBuffers  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493530;
/* CCollisionObject_RenderDebugWireframe  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493590;
/* CCollisionObject_BuildContourExecuteBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004935e0;
/* CCollisionObject_CreateContourDebugMaterial  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004938d0;
/* CCollisionObject_ToggleDebugHighlightColor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004939a0;
/* CTerrainCollisionObject_ScalarDeletingDtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00493a80;
/* Matrix4x4_TransformPoint_Duplicate  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00494080;
/* Physics_CheckAllFortressesAgainstTerrain  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00494790;
/* CFortress_ComputeTerrainCollisionNormal  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00494910;
/* CFortress_ResolveTerrainCollisionAndDamage  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00494b80;
/* CHeightfieldGrid_scalar_deleting_dtor  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00495460;
/* CHeightfieldGrid_Ctor  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00495490;
/* CHeightfieldGrid_SaveToStream  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00495620;
/* CHeightfieldGrid_LoadFromStream  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00495650;
/* CHeightfieldGrid_IsPointBelowSurface  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00495770;
/* RayIter_Init  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00495f50;
/* RayIter_NextCell  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496000;
/* CHeightfieldGrid_GetClampedGridPointWorldPos  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004960b0;
/* Segment3D_IntersectHorizontalPlane  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496120;
/* CHeightfieldGrid_ComputeCellExitPoint3D  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004961d0;
/* CHeightfieldGrid_WriteHeaderToStream  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004965f0;
/* CHeightfieldGrid_ReadHeaderFromStream  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496850;
/* CHeightfieldGrid_CreateMatrixAndBuildDebugBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496b60;
/* CHeightfieldGrid_EnsureDebugBufferBuilt  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496bc0;
/* CHeightfieldGrid_RenderDebugWireframe  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496bf0;
/* CHeightfieldGrid_BuildDebugExecuteBuffer  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496c40;
/* CHeightfieldGrid_CreateDebugMaterial  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00496ff0;
/* ModelType2_Ctor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004970b0;
/* CTopHeightfieldGrid_SetCellHeight  <- src/game/world.cpp */
extern void *const strat_re_callee_0x00497110;
/* HF_OffsetNonZeroHeights  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004971c0;
/* HF_TopScalarDtor  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004972e0;
/* HF_TopCtor  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00497330;
/* HF_BottomCtorDefault  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004975c0;
/* HF_BottomCtor  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004975e0;
/* HF_BottomContainsPoint  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00497620;
/* HF_RayIterReset  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00497ef0;
/* HF_LineClip_04  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00497f40;
/* HF_LineClip_05  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498020;
/* HF_LineClip_07  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498160;
/* HF_LineClip_08  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004982a0;
/* HF_LineClip_13  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498440;
/* HF_LineClip_14  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498520;
/* HF_LineClip_15  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004985a0;
/* HF_LineClip_16  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498680;
/* HF_LineClip_17  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004987c0;
/* HF_LineClip_18  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498870;
/* HF_LineClip_23  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004989b0;
/* HF_LineClip_24  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498af0;
/* HF_LineClip_26  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498bd0;
/* HF_LineClip_27  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498d70;
/* HF_LineClip_34  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498eb0;
/* HF_LineClip_35  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498f40;
/* HF_LineClip_37  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00498ff0;
/* HF_LineClip_38  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00499110;
/* HF_LineClip_44  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004992b0;
/* HF_LineClip_45  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00499310;
/* HF_LineClip_46  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004993d0;
/* HF_LineClip_47  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00499500;
/* HF_LineClip_48  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004995c0;
/* HF_LineClip_56  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x004996d0;
/* HF_LineClip_57  <- src/game/heightfield.cpp */
extern void *const strat_re_callee_0x00499810;
/* Obb_Ctor  <- src/game/obb.cpp */
extern void *const strat_re_callee_0x00499a90;
/* Obb_EnsureDebugBuffer  <- src/game/obb.cpp */
extern void *const strat_re_callee_0x00499aa0;
/* Obb_RenderDebug  <- src/game/obb.cpp */
extern void *const strat_re_callee_0x00499ae0;
/* Obb_BuildDebugBuffer  <- src/game/obb.cpp */
extern void *const strat_re_callee_0x00499b10;
/* Obb_CreateDebugMaterial  <- src/game/obb.cpp */
extern void *const strat_re_callee_0x00499ec0;
/* Physics_CheckAllFortressHullPairCollisions  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a120;
/* Fortress_TestHullPairCollision  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a1a0;
/* CFortress_TransformBoundaryToWorld  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a390;
/* CFortress_ClipWorldBoundaryEdgesToAABB  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a500;
/* ClipQuadEdgesToAABB  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a5f0;
/* Fortress_ClipHullEdgesToAABB  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a6d0;
/* Fortress_IntersectHullEdgePairs  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049a7c0;
/* Fortress_IntersectSegmentWithHull  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049ab70;
/* CFortress_ResolveRammingCollision  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049af90;
/* Fortress_RaycastHexGridAndShields  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049c1d0;
/* ApplySplashDamageAtHex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049ca70;
/* ApplyDirectDamageAtHex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049ccb0;
/* CFortress_ResolveHexOrComponentDamage  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049ce00;
/* CFortress_ApplyDamageToHexRecursive  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049d3c0;
/* CFortress_ApplyImpactTiltImpulse  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049d980;
/* CFortress_DampImpactTilt  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049db60;
/* Fortress_AbsorbHitWithShieldProjectors  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049dbf0;
/* Fortress_AbsorbDamageWithDomeShields  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049de60;
/* Math3D_IntersectLineWithSphereOrigin  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049dfa0;
/* Fortress_ClampProjectileHitToDomeShield  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049e130;
/* C3DModelInstance_BuildOrLoadCollisionData  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049ecf0;
/* C3DModelInstance_LoadCollisionCacheFile  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049f1b0;
/* C3DModelInstance_SaveCollisionCacheFile  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049f4b0;
/* FileStream_WriteBlocks  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049f6e0;
/* CollisionCache_FormatHexCoordinateFilename  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049f710;
/* WorldCollision_RegisterBuildingOrTurret  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049f840;
/* WorldCollision_RegisterMountainOrRock  <- src/game/world.cpp */
extern void *const strat_re_callee_0x0049fcf0;
/* WorldCollision_RegisterLedge  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0140;
/* WorldModel_PrecomputeMountainCollision  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a04d0;
/* WorldModel_PrecomputeLedgeCollision  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0690;
/* WorldCollision_RegisterJumpgate  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0840;
/* CJumpgateMeshBuilder_ScalarDeletingDtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0c10;
/* WorldCollision_InitAllPlacedObjectShadowsAndModels  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0c40;
/* WorldCollision_DestroyAllObjectsAndSectorMaps  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a0ea0;
/* CDynArray_Clear  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a1130;
/* RebuildSectorMaps  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a1170;
/* WorldPath_BuildWorldFilePath  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a1e90;
/* WorldPath_BuildMissionSpecificFilePath  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a1f30;
/* CDynArray_GetElementPtrOrNull  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a2060;
/* CDynArray_GetElementPtrClamped  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a20b0;
/* C3DModelInstance_ComputeMeshCellSizeAndVerticalScale  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a2200;
/* CTerrainMeshNormalBuilder_ScalarDeletingDtor  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a28b0;
/* ModelInst_TransformVerticesAtIdentity  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a28d0;
/* C3DModelInstance_TransformVerticesToWorld  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a2960;
/* CSectorMap_BuildFromObjectCallback  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a29e0;
/* CSectorMap_SaveToFile  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a2dc0;
/* CSectorMap_LoadFromFile  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a2fd0;
/* CSectorMap_ExpandByNeighborhoodRadius  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a3320;
/* CSectorMap_Destroy  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a3670;
/* CObjectArray_DeleteAllObjects  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a36c0;
/* CSectorMap_FindEntryOrInsertIndex  <- src/game/world.cpp */
extern void *const strat_re_callee_0x004a3700;
/* Clock_MissionTick  <- src/game/clock_fixes.cpp */
extern void *const strat_re_callee_0x004a3d40;
/* GameClock_GetElapsedTimeMs  <- src/game/clock_fixes.cpp */
extern void *const strat_re_callee_0x004a43c0;
/* Clock_AdvanceTime  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a43e0;
/* Explore_PurgeDisconnectedPlayerEntities  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a4470;
/* Explore_UpdateWorldRayPickAndHoverState  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a4570;
/* CFortress_CheckComponentWeaponRangeRingHover  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a4870;
/* CFortress_PickHexAndComponentAtWorldPos  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a4c00;
/* Explore_UpdatePlayerInputAndCursor  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a4e40;
/* Explore_ProcessMouseQueueEvents  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a5040;
/* Explore_DetermineCursorContextAndActionType  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a5180;
/* Explore_HandleMouseClickAction  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a5d00;
/* Explore_RenderCursorOrPlacementPreview  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a65b0;
/* Explore_RenderAllComponentShieldsAndFiringArcs  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6900;
/* Explore_ClearHoverSelectionFlags  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a69a0;
/* Explore_RenderActiveFortressOverlays  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6a10;
/* Explore_SelectAllPlayerComponents  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6b30;
/* Explore_BoxSelectComponentsInScreenRect  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6ba0;
/* CMatrix4x4_ProjectPointToScreen  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6cd0;
/* CMatrix4x4_TransformPoint3D  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6e30;
/* HexGrid_LocalPosToAxialHex  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6ea0;
/* HexGrid_AxialHexToLocalPos  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a6fe0;
/* Explore_LoadUnitData  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a7040;
/* Explore_BuildSpiralHexDistanceTable  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a74a0;
/* Explore_SyncNetworkEntitiesToPlayer  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a7600;
/* Explore_CreateMaterialWithTexture  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a7840;
/* Explore_InitD3DDefaultMatricesAndStates  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a79c0;
/* Explore_RegisterAndPreloadAllUnitAndMiscModels  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004a7c10;
/* Explore_InitFortressHexMaterials  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004aa5b0;
/* Explore_InitGameWorld  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004aa6c0;
/* Explore_InitCutsceneWorld  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ac990;
/* Explore_UpdateDisplayPalette  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ac9a0;
/* Explore_ShutdownGameWorld  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004acac0;
/* CModelAsset_ScalarDeletingDestructor  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad290;
/* SAnimTexPatchNode_DestroyChain  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad3d0;
/* SModelSubNode_Destroy  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad410;
/* CPtrList_PopFront  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad470;
/* CPtrList_GetCurrent  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad4d0;
/* CPtrList_AdvanceCursor  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad500;
/* CDynArrayPtrOwner_FreeAllElements  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad540;
/* CFortressPoolOwner_DestroyAllFortresses  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad580;
/* Explore_FatalErrorExit  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad770;
/* FastMath_Atan2  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad920;
/* FastMath_Tan  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ad9f0;
/* FastMath_Cos  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004ada30;
/* FastMath_RandomMod  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004adab0;
/* FastMath_NormalizeAngleRadians  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004adac0;
/* FastMath_AngleDeltaRadians  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004adb20;
/* FastMath_Vec2DotNormalized  <- src/game/explore.cpp */
extern void *const strat_re_callee_0x004adb70;
/* CCameraController_Ctor  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004addb0;
/* CCameraController_ResetStateForFortress  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ade70;
/* CCameraController_SnapToTargetFortress  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004adf50;
/* CCameraController_SetTargetFortress  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004adfe0;
/* CCameraController_OnFortressDestroyed  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ae010;
/* CCameraController_CycleNextFortress  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ae180;
/* CCameraController_ReturnToHomeFortress  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ae1c0;
/* CCameraController_ToggleCameraPreset  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ae1f0;
/* CCameraController_UpdateAndApplyMatrices  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004ae220;
/* CCameraController_UpdateAutoCombatZoom  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004af6f0;
/* CFortress_GetHorizontalDistanceTo  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004af820;
/* CFortress_GetHorizontalDistanceSqTo  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004af860;
/* CCameraController_InterpolatePitchAndDistance  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004af8a0;
/* CCameraController_UnprojectScreenToHorizontalPlane  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004af9c0;
/* CCameraController_CycleNextUnitInCategory  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004afd10;
/* CCameraController_CycleNextValidUnitCategory  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004afdc0;
/* CCameraController_InitDefaultUnitSelections  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004afe60;
/* CCameraController_EnsureValidBuildRotation  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004afeb0;
/* CCameraController_RotateBuildFootprint  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004afed0;
/* CCameraController_ToggleAutoCombatZoom  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004aff50;
/* CCameraController_RotateYawLeft  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004aff70;
/* CCameraController_RotateYawRight  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0000;
/* CCameraController_ToggleBuildMode  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0090;
/* CCameraController_SyncZoomOverrideWithBuildMode  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0140;
/* CameraController_ToggleFlag98  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0170;
/* CCameraController_AdjustPitchForTerrainCollision  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0180;
/* CCameraController_ComputeEyeAndLookAtPositions  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0500;
/* CCameraController_RaycastTerrainObstacles  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b05b0;
/* CCameraController_GetMaxTerrainHeightAtXZ  <- src/game/camera.cpp */
extern void *const strat_re_callee_0x004b0890;
/* CCameraController_ExitBuildModeIfMapViewActive  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b0990;
/* CScriptVM_ctor  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b0b70;
/* CScriptVM_dtor  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b1020;
/* CScriptVM_SetEntryPoint  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b1080;
/* CScriptVM_ExecuteSlice  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b10a0;
/* ScriptVM_WildcardStringMatch  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b3db0;
/* CScriptVM_SetFortressRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b3e70;
/* CScriptVM_SetWorldObjectRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4060;
/* CScriptVM_SetComponentRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4210;
/* CScriptVM_SetProjectileRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4420;
/* CScriptVM_SetStringRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4580;
/* CScriptVM_GetFortressRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b49e0;
/* CScriptVM_GetWorldObjectRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4b50;
/* CScriptVM_GetComponentRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4cc0;
/* CScriptVM_GetProjectileRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4e80;
/* CScriptVM_GetStringRegister  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b4f70;
/* CScriptVM_SetPropertyFloat  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b51b0;
/* CScriptVM_GetPropertyFloat  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b7920;
/* CScriptVM_GetFortressToFortressDistance  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9b00;
/* CScriptVM_GetObjectToFortressDistance  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9c50;
/* CScriptVM_GetFortressToObjectDistance  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9d40;
/* CScriptVM_GetObjectToObjectDistance  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9e30;
/* CScriptVM_ApplyCompoundAssignment  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9f10;
/* CScriptVM_PrintMessageToLog  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004b9ff0;
/* CScriptVM_RenderConsoleLines  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004ba290;
/* ScriptVM_SendNetworkScriptVars  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004ba370;
/* Mission_LoadMissionScriptFile  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004ba480;
/* Mission_LoadAIScriptFile  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004ba830;
/* CScriptVM_SpawnFortressFromScript  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004babb0;
/* CScriptVM_ClearFortressReferences  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bac80;
/* CScriptVM_ClearComponentReferences  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bacf0;
/* CScriptVM_ClearProjectileReferences  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bad50;
/* CScriptVM_SetTutorialCursorTarget  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004badb0;
/* AI_ComputeWaypointPathDistance  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bb2b0;
/* CFortress_ExecuteAIManeuverTowardFortress  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bbe80;
/* CFortress_ExecuteAIManeuverTowardPoint  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bc0f0;
/* CFortress_UpdateObstacleAvoidanceWaypoint  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bc2d0;
/* CFortress_ComputeAISteeringTurnCommand  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bce30;
/* CFortress_PredictAngularVelocityError  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bcf30;
/* CFortress_ComputeAIPursuitVectorToFortress  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bd120;
/* CFortress_ComputeAIApproachVectorToPoint  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bd320;
/* CFortress_ComputeAIMatchVelocityWithFortress  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bd410;
/* CFortress_ComputeAIFlankingVectorToFortress  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bd500;
/* CFortress_ComputeAIFlankingVectorToPoint  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bd880;
/* CFortress_SelectBestEnemyComponentTarget  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bdba0;
/* ScriptVM_EnterCutsceneMode  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bdc90;
/* ScriptVM_ExitCutsceneMode  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bdde0;
/* ScriptVM_CheckAndExitCutsceneIfBuildClosed  <- src/game/scriptvm.cpp */
extern void *const strat_re_callee_0x004bdf20;
/* CFortress_ClampAllComponentEnergyToMax  <- src/game/fortress_ai.cpp */
extern void *const strat_re_callee_0x004bdf40;
/* Savegame_Save  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004be140;
/* CSaveGameManager_ValidateAndApplyHeader  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004be560;
/* Savegame_Load  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004be5e0;
/* CSaveGameManager_WriteHeaderChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004be8b0;
/* CSaveGameManager_AssignSequentialSaveIds  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004bea40;
/* CFortress_WriteSaveChunks  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004bec70;
/* CFortress_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004bed60;
/* CFortress_DeserializeFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004bf710;
/* CScriptVM_SerializeAIScriptToRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c0d40;
/* CScriptVM_SerializeMissionScriptToRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c0fe0;
/* CScriptVM_DeserializeAIScriptFromRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c12b0;
/* CScriptVM_DeserializeMissionScriptFromRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c1870;
/* SaveGame_GetUnitTypeDefById  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c1eb0;
/* CSavePointerFixupTable_ResolveOrQueueFortressPtr  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c1ed0;
/* CSavePointerFixupTable_ResolveOrQueueProjectilePtr  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c1fd0;
/* CSavePointerFixupTable_ResolveOrQueueComponentPtr  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c20d0;
/* CSavePointerFixupTable_ResolveOrQueueWorldObjectPtr  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c21d0;
/* CFortress_WriteComponentsChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c22d0;
/* CFortressComponent_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c23c0;
/* CFortressComponent_DeserializeFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c28a0;
/* CSaveGameManager_WriteProjectileListChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3060;
/* CProjectileOrEffect_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3160;
/* CProjectileOrEffect_DeserializeFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3530;
/* CSaveGameManager_WriteWorldObjectsChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3a40;
/* CWorldObject_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3b20;
/* CWorldObject_DeserializeFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3bf0;
/* CCameraController_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c3ea0;
/* CCameraController_DeserializeFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c4080;
/* CSaveGameManager_LoadGameFromFile  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c4460;
/* SavePointerFixupTable_ResolveAllPendingFixups  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c55e0;
/* SavePointerFixupTable_Ctor  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c5830;
/* SavePointerFixupTable_Dtor  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c5ad0;
/* CSaveGameManager_WriteUIWindowHierarchyChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c5cb0;
/* CUIWindow_WriteWindowTreeRecursive  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c5f50;
/* CUIWindow_DeserializeBaseFromSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c5fb0;
/* CUIWindow_SerializeBaseToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6310;
/* CUIWindowType1_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6490;
/* CUIWindowType2_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c64e0;
/* CUIWindowType3_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6520;
/* CUIWindowType4_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c65b0;
/* CUIWindowType5_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6600;
/* CUIWindowType6_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6640;
/* CUIWindowType7_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6660;
/* CUIWindowType8_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6690;
/* CUIWindowType9_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c66c0;
/* CUIWindowType10_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c66f0;
/* CUIWindowType11_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6720;
/* CUIWindowType12_SerializeToSaveRecord  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6750;
/* SaveGame_CheckSaveFileValid  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6780;
/* SaveGame_LoadGameAndSwitchLevelIfNeeded  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6800;
/* Savegame_WriteEmbeddedFile  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6b50;
/* Savegame_ExtractEmbeddedFile  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6cf0;
/* CSaveGameManager_WriteCustomFortressFiles  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6e30;
/* CSaveGameManager_WriteTerrainModificationChunk  <- src/game/savegame.cpp */
extern void *const strat_re_callee_0x004c6f30;
/* CSceneRenderQueue_Construct  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c71c0;
/* CSceneRenderQueue_Destruct  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c74a0;
/* CSceneRenderQueue_EnqueueUnitModelInstance  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c7610;
/* CSceneRenderQueue_EnqueueFortressMesh  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c7820;
/* CSceneRenderQueue_EnqueueMiscModelInstance  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c78f0;
/* CSceneRenderQueue_FlushAndRenderAll  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c7b40;
/* CSceneRenderQueue_SortTranslucentListByDepth  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c7f10;
/* CD3DExecuteBufferInspector_Construct  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c8030;
/* CD3DExecuteBufferInspector_Destruct  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c8090;
/* CD3DExecuteBufferInspector_TransformVertex  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c80a0;
/* CD3DExecuteBufferInspector_GetTransformedVertexPosition  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004c8360;
/* CD3DExecuteBufferTriangleExtractor_Construct  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c83a0;
/* CD3DExecuteBufferTriangleExtractor_Destruct  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c85a0;
/* STextureFrame_Destroy  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c8920;
/* CMaterialAsset_DestroyList  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c89c0;
/* CTextureAsset_DestroyList  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c8aa0;
/* UnitFile_LoadMaterial  <- src/game/unit_texture2.cpp */
extern void *const strat_re_callee_0x004c8c20;
/* UnitFile_SkipTextureFrames  <- src/game/unit_texture.cpp */
extern void *const strat_re_callee_0x004c93a0;
/* UnitFile_LoadTextureFrame8  <- src/game/unit_texture.cpp */
extern void *const strat_re_callee_0x004c9490;
/* UnitFile_LoadTextureFrame16  <- src/game/unit_texture.cpp */
extern void *const strat_re_callee_0x004c96b0;
/* TextureEntry_UploadToVideoMemory  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c9930;
/* Palette_Convert24To16  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004c9a60;
/* UnitFile_LoadTextureAsset  <- src/game/unit_texture2.cpp */
extern void *const strat_re_callee_0x004c9b10;
/* Texture_Create8BitAssetFromFile  <- src/game/unit_texture3.cpp */
extern void *const strat_re_callee_0x004ca100;
/* STextureFrame_ReleaseInterfaces  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004cadd0;
/* CImageFrame_DestroyChain  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004cae10;
/* Texture_Load16BitTextureAssetFromFile  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cae90;
/* Texture_CreateAssetFromFile  <- src/game/texture_asset.cpp */
extern void *const strat_re_callee_0x004cb9c0;
/* SModelSubNode_VectorDeletingDestructor  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cbb80;
/* SAnimTexPatchNode_ScalarDeletingDestructor  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cbc90;
/* CModelAsset_Dtor  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cbe30;
/* ModelRegistry_RegisterModelEntry  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cbf70;
/* LoadUnit_EnsureDefaultWhiteMaterial  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cbfb0;
/* ModelRegistry_DestroyModelTable  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cc110;
/* SModelMeshGroup_ReleaseExecuteBuffer  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cc2f0;
/* LoadUnit_SortTopThreeTerrainMaterialsByWidth  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cc310;
/* LoadUnit_LoadOrCompileUnitModel  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cc540;
/* LoadUnit_EmitPreRenderStateInstructions  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004ccf30;
/* LoadUnit_EmitPostRenderStateInstructions  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cd060;
/* LoadUnit_ReadModelSubNodeAndMaterials  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cd170;
/* LoadUnit_ReadMeshGroupsAndBuildExecuteBuffers  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cd670;
/* CMatrix4x4_SetIdentity  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cdd20;
/* LoadUnit_ReadModelAssetHierarchy  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cdd60;
/* CPtrList_ResetCursorToHead  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cdf70;
/* CPtrList_RemoveAtCursor  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004cdf90;
/* Modelmgr_Init  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce200;
/* Modelmgr_Destroy  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce270;
/* Modelmgr_SetDirectory  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce360;
/* Modelmgr_AddRecord  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce3b0;
/* Modelmgr_SetAt  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce780;
/* Modelmgr_FreeSubObject  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce7d0;
/* Modelmgr_FindIndex  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce830;
/* Modelmgr_LoadAll  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ce8c0;
/* Modelmgr_GetModel  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ceac0;
/* Modelmgr_LoadP3  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ceb00;
/* Modelmgr_LoadM3  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cec50;
/* Modelmgr_FileToModel  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cedc0;
/* Modelmgr_SaveFile  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cef00;
/* Modelmgr_BuildCacheName  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004ceff0;
/* Modelmgr_CacheSaveRecords  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cf200;
/* Modelmgr_CacheLoadMesh  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cf330;
/* Modelmgr_CacheSaveArray  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cf5e0;
/* Modelmgr_CacheLoadArray  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cf750;
/* Modelmgr_ReadFixedVertices  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cfa50;
/* Modelmgr_BuildGrayPalette  <- src/game/modelmgr.cpp */
extern void *const strat_re_callee_0x004cfe60;
/* Render_InitDefaultLightingAndLODTable  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0290;
/* Render_MasterFrameUpdate  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0350;
/* CModelInstance_ComputeWorldMatrixAndSelectLOD  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0990;
/* Render_ClearViewportZBuffer  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0b80;
/* Render_RebuildAllFortressAndObjectLighting  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0bd0;
/* CModelInstance_RenderHierarchical  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d0dd0;
/* CFogTableManager_LookupFogColorByDistSq  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1560;
/* SModelSubNode_EvaluateKeyframeAnimation  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1590;
/* CModelInstance_GetSubNodeWorldPositionById  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1740;
/* CFortressShadowRenderer_Construct  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d19b0;
/* CFortressShadowRenderer_Destroy  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1a50;
/* CFortressShadowRenderer_InitAndBuildExecuteBuffer  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1ab0;
/* CFortressShadowRenderer_ReleaseSharedMatrix  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1b00;
/* CFortressShadowRenderer_UpdateAndRender  <- src/game/renderqueue.cpp */
extern void *const strat_re_callee_0x004d1b30;
/* ShadowRenderer_ComputeBoundaryRays  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d1ba0;
/* ClipRayToFortressPolygon  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d1c20;
/* ProjectShadowVerticesToTerrain  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d1f60;
/* Terrain_HeightAtXZ  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2320;
/* Shadow_EnsureSharedMaterial  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2410;
/* BuildExecuteBuffer  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d24d0;
/* EmitShadowVertices  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2650;
/* EmitShadowInstructions  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2740;
/* Mat4_RotateYCosSin  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2940;
/* Vec3_Length  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2bd0;
/* Mat4_MulAffineSafe  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2c00;
/* Mat4_MulAffine  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2e10;
/* Mat4_MulDiagScale  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d2fe0;
/* Euler_ToMatrixZXY  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3070;
/* Euler_ToMatrixYXZ  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d31e0;
/* Euler_UniformScale  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3350;
/* Euler_PivotScaleZXY  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d34f0;
/* Euler_PivotScaleYXZ  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d36b0;
/* Euler_NonUniformScaleZXY  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3870;
/* Euler_TranslatedScaleZXY  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3a10;
/* Mat4_FromAxisAngle  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3bb0;
/* Render_SetViewMatrixFromCameraPosAndAngles  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3d70;
/* Render_SetProjectionMatrixFromFrustum  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3ea0;
/* String_Duplicate  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3f50;
/* File_ResolveAssetPath  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d3f90;
/* CMaterialAsset_FindByName  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d43c0;
/* CTextureAsset_FindByName  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4420;
/* Stream_ReadNullTerminatedString  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4480;
/* CLODThresholdTable_Ctor  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d46c0;
/* CLODThresholdTable_InitThresholds  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4720;
/* CLODThresholdTable_SetQualityPreset  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d47d0;
/* CLODThresholdTable_SelectLODForDistanceSq  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d47f0;
/* CLODThresholdTable_RecalculateSquaredThresholds  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4860;
/* CModelAsset_SetAllExecuteBuffersVertexAlpha  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d48f0;
/* ExecBuffer_SetAllVertexAlpha  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4970;
/* CFogTableManager_SetFogParametersIfChanged  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4e30;
/* CFogTableManager_RebuildFogTable  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4e70;
/* CFogTableManager_InitDeviceFogCaps  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d4fe0;
/* CModelInstance_CacheModelSpaceVertices  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d5090;
/* CModelInstance_FreeCachedModelSpaceVertices  <- src/game/explore_render.cpp */
extern void *const strat_re_callee_0x004d51d0;
/* CFogAndSkyRenderer_BuildAndExecuteFogStateBuffer  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5200;
/* CFogAndSkyRenderer_CreateSoftwareFogEnableDisableBuffers  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5460;
/* CFogAndSkyRenderer_ReleaseSoftwareFogBuffers  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d56a0;
/* CFogAndSkyRenderer_UpdateTerrainTileSpecularFogVertices  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d56d0;
/* CFogAndSkyRenderer_ResetVertexSpecularAndDiffuse  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5810;
/* CRainWeatherSystem_Ctor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d59f0;
/* CRainWeatherSystem_ScalarDeletingDtor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5b00;
/* CRainWeatherSystem_SetParticleDensity  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5b30;
/* CRainWeatherSystem_InitializeParticlesThunk  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d5b80;
/* Cam2_Update  <- src/game/clock_fixes.cpp */
extern void *const strat_re_callee_0x004d5ba0;
/* CRainWeatherSystem_ComputeWindVelocityVector  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d61a0;
/* CRainWeatherSystem_IntegrateParticlePosition  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d61f0;
/* CRainWeatherSystem_AssignSoftwarePaletteColorByDepth  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d6230;
/* CRainWeatherSystem_GetDepthColorBucketIndex  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d6290;
/* CRainWeatherSystem_DrawSoftwareRainStreak  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d62d0;
/* CRainWeatherSystem_InitializeParticles  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d6340;
/* CRainWeatherSystem_DrawHardware  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d64b0;
/* FindClosestPaletteIndexRGB  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d67e0;
/* CSkyPalette_LoadWorldSkyPalette  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d68f0;
/* CSkyAndHorizonRenderer_InitializeClearAndFogColors  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d6a00;
/* LoadWorldEnvironmentAndInitializeAI  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d6f80;
/* CSkyAndHorizonRenderer_RenderSkyAndHorizonFill  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d70c0;
/* CSnowWeatherSystem_Ctor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7620;
/* CWeatherParticleSystem_DrawSoftwareStub  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d77e0;
/* CSnowWeatherSystem_ScalarDeletingDtor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d77f0;
/* CSnowWeatherSystem_SetParticleDensity  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7820;
/* CSnowWeatherSystem_InitializeParticles  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7870;
/* CamChase_UpdateFrame  <- src/game/clock_fixes.cpp */
extern void *const strat_re_callee_0x004d79b0;
/* CSnowWeatherSystem_RespawnSnowParticle  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7de0;
/* CSnowWeatherSystem_DrawSoftwareSnowPoint  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7eb0;
/* CSnowWeatherSystem_DrawHardware  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d7f00;
/* CWeatherParticleSystem_Dtor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8230;
/* CWeatherParticleSystem_InitParticlesNoop  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8260;
/* CWeatherParticleSystem_RenderSetupNoop  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8270;
/* CWeatherParticleSystem_ScalarDeletingDtor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8280;
/* SetActiveWeatherSystem  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d82c0;
/* CWeatherParticleSystem_SetParticleDensity  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8480;
/* CWeatherParticleSystem_UpdateViewport  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d84c0;
/* CWeatherParticleSystem_Draw  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8530;
/* CWeatherParticleSystem_Ctor  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8570;
/* CWeatherParticleSystem_InitDefaultPhysicsParams  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d85f0;
/* CWeatherParticleSystem_CreateD3DMaterial  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8650;
/* CWeatherParticleSystem_BuildPackedColorRamp  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8770;
/* CWeatherParticleSystem_BuildPaletteIndexRamp  <- src/game/sky.cpp */
extern void *const strat_re_callee_0x004d8980;
/* SceneVis_Construct  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d8c00;
/* SceneVis_InitWorldGridAndStaticProps  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d8d30;
/* SceneVis_Destroy  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d90b0;
/* DynArray_GetPointerAt  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9130;
/* SceneVis_CullFrustumAndCollect  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9160;
/* GridPoint_Destruct  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d98d0;
/* QuadFootprint_AddWorldCorner  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d98e0;
/* GroundVisSet_UpdateLOD  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9960;
/* SceneVis_RasterizeQuad  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9990;
/* RayIter_StepWithDiagonal  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9e40;
/* SceneVis_RasterizeTriangle  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004d9f30;
/* SceneVis_RasterizeSpan  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da120;
/* GroundTileMap_MarkTileVisible  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da360;
/* SceneVis_GetCell  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da3b0;
/* SceneVis_BinListIntoCells  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da3e0;
/* SceneVis_ActivateCell  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da5b0;
/* SceneVis_BinStaticPropsForCell  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da7d0;
/* SceneVis_AllocNodeForFootprint  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004da930;
/* CSceneVisibilityManager_AllocateRenderNodeInCell  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004daa10;
/* Vec3_Scale  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004daa60;
/* Vec3_MultiplyAdd  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004daa90;
/* CSceneVisibilityManager_RenderVisibleScene  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004daac0;
/* CSceneVisibilityManager_Allocate2DCellGrid  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004dac60;
/* RenderDefaultPropMaterialState  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004dad00;
/* CreateDefaultPropMaterialExecuteBuffer  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004dad50;
/* CStaticPropCellMap_BinarySearchCell  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004dae50;
/* CTerrainMeshNormalBuilder_ctor  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004db040;
/* CTerrainMeshNormalBuilder_dtor  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004db140;
/* CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004db1d0;
/* CTerrainMeshNormalBuilder_CacheMeshVertices  <- src/game/scenevis.cpp */
extern void *const strat_re_callee_0x004db790;
/* CFileManager_CreateGlobalInstance  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004db930;
/* CFileManager_FileExistsInArchives  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004db9d0;
/* CFileManager_OpenFile4  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dba70;
/* CFileManager_ScalarDeletingDtor  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dba90;
/* CFileManager_DestroyGlobalInstance  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbab0;
/* CVirtualFile_ScalarDeletingDtor  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbad0;
/* CVirtualFile_GetChar  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbb20;
/* CVirtualFile_PutChar  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbb50;
/* CVirtualFile_GetString  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbb80;
/* CVirtualFile_WriteString  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbbe0;
/* CFileObserverList_ScalarDeletingDtor  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004dbc10;
/* VFS_Open  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dbcf0;
/* VFS_Open5  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dbd30;
/* VFS_Close  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dbd80;
/* CDiskFile_ScalarDeletingDtor  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbed0;
/* VFS_HasField18  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dbf40;
/* CDiskFile_Tell  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbf50;
/* CDiskFile_Printf  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbf70;
/* CDiskFile_Seek  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dbfc0;
/* CDiskFile_Read  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc000;
/* CDiskFile_Write  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc060;
/* CDiskFile_OpenWin32Handle  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc0c0;
/* CMemMappedFile_ScalarDeletingDtor  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc180;
/* VFS_HasField28  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dc210;
/* CMemMappedFile_Tell  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc220;
/* CMemMappedFile_Seek  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc230;
/* CMemMappedFile_Read  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc280;
/* CMemMappedFile_GetChar  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc2f0;
/* CMemMappedFile_IsEOF  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc320;
/* CMemMappedFile_CreateMapping  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc330;
/* CArchiveFile_Construct  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc3c0;
/* CArchiveFile_IsOpen  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc500;
/* CArchiveFile_Flush  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc520;
/* CArchiveFile_Tell  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc530;
/* VFS_RetNeg1_8  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc540;
/* CArchiveFile_Write  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc550;
/* VFS_RetNeg1_4  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc560;
/* CArchiveFile_ScalarDeletingDtor  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc570;
/* CArchiveFile_Seek  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc600;
/* CArchiveFile_Read  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc660;
/* CArchiveFile_IsEOF  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc730;
/* LZH_FatalError  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc750;
/* LZH_ReadPtLenTable  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dc790;
/* LZH_DecodeBlock  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dcb20;
/* LZH_ReadCLenTable  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dcfc0;
/* LZH_MakeDecodeTable  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dd3d0;
/* CArchiveFile_FillBufferOrDecompress  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dd660;
/* CFileManager_Destruct  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dd8e0;
/* CZprArchiveEntry_Construct  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004dda80;
/* CFileManager_OpenFileInternal  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004ddaa0;
/* CFileManager_MountZprArchivesPass  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004ddd90;
/* VFS_NotifyRead  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4de290;
/* VFS_NotifyWrite  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4de2c0;
/* VFS_AddListener  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4de2f0;
/* VFS_RemoveListener  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4de310;
/* CObserverList_PushFront  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de340;
/* CObserverList_PopFront  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de3c0;
/* CObserverList_PushBack  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de430;
/* CObserverList_PopBack  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de4b0;
/* CObserverListIterator_Destruct  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de520;
/* CObserverListIterator_RewindToHead  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de590;
/* CObserverListIterator_Next  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de5d0;
/* CObserverListIterator_Prev  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de640;
/* CObserverListIterator_RewindToTail  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de6b0;
/* CObserverListIterator_InsertBeforeCurrent  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de6f0;
/* CObserverListIterator_InsertAfterCurrent  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x004de7c0;
/* CObserverListIterator_RemoveCurrent  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de8a0;
/* CObserverList_ScalarDeletingDtor  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de920;
/* CObserverList_RemoveNode  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de950;
/* CObserverList_OnNodeUnlink  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de9c0;
/* CObserverListIterator_Construct  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004de9f0;
/* VFS_IterReset  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dea60;
/* CObserverListIterator_OnNodeUnlink  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004deac0;
/* CObserverListNode_ScalarDeletingDtor  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004deb10;
/* CObserverListIterator_ScalarDeletingDtor  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004deb60;
/* CObserverList_UnregisterIterator  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004debe0;
/* CObserverList_NotifyIteratorsOfRemoval  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004dec30;
/* VFS_NodeInit  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x4dec60;
/* CSplashWindow_Destroy  <- src/game/observer.cpp */
extern void *const strat_re_callee_0x004dee20;
/* SOS_DecompressADPCM  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x004deeb4;
/* FK_SetOwner  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0060;
/* FK_PackPoint  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0150;
/* FK_Init  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0350;
/* FK_KeyDown  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e08f0;
/* FK_FrameStep  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0980;
/* FK_GetKey  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e09e0;
/* FK_PopKey  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0a80;
/* FM_Init  <- src/game/fastkey.cpp */
extern void *const strat_re_callee_0x4e0c90;
/* FM_MouseHook  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e0e70;
/* FM_RecordMouseEvent  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e0ec0;
/* FM_UpdateModifiers  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1260;
/* FM_LeftDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e12d0;
/* FM_RightDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1380;
/* FM_MiddleDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1430;
/* FM_MiddleDouble  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e14e0;
/* FM_FrameSnapshot  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1580;
/* FM_IsLeftDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1730;
/* FM_IsRightDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1740;
/* FM_IsMiddleDown  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1750;
/* FM_GetLeftPress  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1760;
/* FM_GetMiddlePress  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e17b0;
/* FM_GetRightPress  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1800;
/* FM_GetLeftRelease  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1850;
/* FM_GetMiddleRelease  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e18a0;
/* FM_GetRightRelease  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e18f0;
/* FM_PopEvent  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e1940;
/* FM_ClearMouse  <- src/game/fastmouse.cpp */
extern void *const strat_re_callee_0x4e19e0;
/* CSoftwareCursorManager_Ctor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1a50;
/* CSoftwareCursorManager_Dtor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1c00;
/* CSoftwareCursorManager_InitializeDirectInputAndThread  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1c20;
/* CSoftwareCursorManager_SetCoordinateShiftScale  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1e80;
/* CSoftwareCursorManager_Shutdown  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1f00;
/* CSoftwareCursorManager_HandleWindowMessage  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e1ff0;
/* CSoftwareCursorManager_SetCursorFilenameSuffix  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2240;
/* CSoftwareCursorManager_LoadAnimatedCursor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2270;
/* CSoftwareCursorManager_DestroyCursorSprite  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e24f0;
/* CSoftwareCursorManager_SetActiveCursorSprite  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2530;
/* CSoftwareCursorManager_UpdateAndBlitCursor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2880;
/* CSoftwareCursorManager_SaveBackgroundUnderCursor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2a90;
/* CSoftwareCursorManager_ClipCursorRects  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2b60;
/* CSoftwareCursorManager_RetryBltSurface  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2c10;
/* CSoftwareCursorManager_SetClipWindow  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2c60;
/* CSoftwareCursorManager_FlipWithSoftwareCursor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e2d50;
/* CSoftwareCursorManager_BlitDirtyRectsWithSoftwareCursor  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e3080;
/* CCursorSprite_OffsetByHotspot  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e32e0;
/* CSoftwareCursorManager_PostMouseEventToWindow  <- src/game/cursor.cpp */
extern void *const strat_re_callee_0x004e3580;
/* CJoystickInput_InitializeDirectInputJoystick  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3c30;
/* CJoystickInput_Shutdown  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3cb0;
/* CJoystickInput_PollJoystickState  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3ce0;
/* CTextInputBuffer_ctor  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3e80;
/* CTextInputBuffer_dtor  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3f10;
/* CTextInputBuffer_Clear  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3f40;
/* CTextInputBuffer_SetMaxLength  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3f80;
/* CTextInputBuffer_OnCharInput  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e3fd0;
/* CTextInputBuffer_OnSpecialKeyInput  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4100;
/* CTextInputBuffer_OverwriteStringAt  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e42a0;
/* CTextInputBuffer_SetCharCallback  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4300;
/* CTextInputBuffer_SetKeyCallback  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4310;
/* CTextInputBuffer_GetCharCallback  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4320;
/* CTextInputBuffer_GetKeyCallback  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4330;
/* CInputMapper_UpdateMappedKeyTable  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e46e0;
/* CInputMapper_WasKeyPressed  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4780;
/* CInputMapper_WasKeyReleased  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e4830;
/* CInputMapper_IsKeyDown  <- src/game/input.cpp */
extern void *const strat_re_callee_0x004e48e0;
/* Projectile_DestroyChain  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e4920;
/* Mission_Restart  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e4940;
/* Input_ProcessGameHotkeys  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e4c80;
/* Input_IsRawKeyPressed  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6350;
/* Input_ClearRawKeyState  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6390;
/* CursorMgr_SyncMouseButtonsToKeyTable  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e63c0;
/* Input_ProcessGroupAndCheatHotkeys  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6410;
/* Deref_GetFirstDword  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6940;
/* CursorMgr_UpdateDemoPlaybackCursor  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6950;
/* CursorMgr_RestoreSavedBackground  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6ba0;
/* HasDemoCursorReachedTarget  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6c70;
/* CursorGallery_Construct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6e40;
/* CursorGallery_Destruct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6e60;
/* CursorGallery_AllocateCursorSlots  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6ef0;
/* CursorGallery_LoadAnimatedCursorSlot  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e6fa0;
/* CursorGallery_SetCursorStyle  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e7030;
/* CursorGallery_RenderSoftwareCursorAt  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e7130;
/* CursorGallery_RestoreCursorBackground  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e7310;
/* OptionsMenu_BindWidgetCallbacks  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e7520;
/* OptionsMenu_ApplyMusicVolume  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e7ac0;
/* OptionsMenu_UpdateKeybindCapture  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e8eb0;
/* OptionsMenu_IsCapturingKeybind  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e9090;
/* Tooltip_DestroyHover  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e90a0;
/* Tooltip_UpdateHover  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e90d0;
/* MenuEngine_UpdateAndRender  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e9550;
/* MenuEngine_Construct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e9dd0;
/* MenuEngine_Destruct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e9f10;
/* MenuEngine_OpenMenuPage  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004e9fd0;
/* MenuEngine_ReleaseAllSurfacesAndSprites  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ea400;
/* MenuEngine_LoadBorderSpritesAndCreateSurfaces  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ea5b0;
/* MenuEngine_AnimateMenuIrisOpen  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ea8f0;
/* MenuEngine_DrawOuterFrameBorders  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eaa60;
/* MenuEngine_DrawCenterEdgeOrnaments  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eac00;
/* MenuEngine_DrawOuterCornerOrnaments  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eadb0;
/* MenuEngine_ResetSlidingDoorPositions  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eaf40;
/* MenuEngine_StepSlidingDoorsOpen  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb070;
/* MenuEngine_StepSlidingDoorsClose  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb250;
/* MenuEngine_InitInnerDoorFrameRects  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb3f0;
/* MenuEngine_UpdateInnerDoorFrameRects  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb5c0;
/* MenuEngine_RenderCurrentMenuPageWidgets  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb700;
/* MenuEngine_ClearMenuBackgroundAndDrawBorder  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eb9a0;
/* MenuEngine_ProcessInputAndActivePopups  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ebc10;
/* MenuEngine_PlayMenuSoundEffect  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec220;
/* MenuEngine_ForceRedrawCurrentMenuPage  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec280;
/* MenuEngine_CreateDropdownListPopup  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec470;
/* MenuEngine_CreateSliderPopup  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec4e0;
/* MenuEngine_CreateConfirmPopup  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec540;
/* MenuPopupBase_ScalarDeletingDestructor  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec5a0;
/* MenuPopupBase_DrawPopupFrameBorders  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004ec630;
/* MenuDropdownPopup_ScalarDeletingDestructor  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004eca10;
/* CMenuDropdownPopup_Dtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004eca30;
/* CMenuDropdownPopup_SetItemEnabledFlags  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ecb20;
/* CMenuDropdownPopup_Init  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ecb50;
/* CMenuDropdownPopup_Render  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ecd90;
/* CMenuDropdownPopup_ProcessInput  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ed080;
/* CMenuDropdownPopup_ExecuteRenderCommands  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ed770;
/* CMenuTextInputPopup_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004edbe0;
/* CMenuTextInputPopup_Init  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004edca0;
/* CMenuTextInputPopup_Draw  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004edea0;
/* CMenuTextInputPopup_ProcessInput  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004edfc0;
/* CMenuTextInputPopup_Render  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ee210;
/* CMenuConfirmPopup_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ee300;
/* CMenuConfirmPopup_Init  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ee3d0;
/* CMenuConfirmPopup_Draw  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ee970;
/* CMenuConfirmPopup_ProcessInput  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004eeae0;
/* CMenuConfirmPopup_ExecuteRenderCommands  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004eef20;
/* Menu_LoadBinaryResourceFile  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef250;
/* MenuScript_ParseMenuPagesAndWidgets  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef300;
/* CMenuWidget_Construct  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef530;
/* MenuScript_CreateWidgetByType  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef570;
/* CMenuActionWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef790;
/* CMenuPageLinkWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef7d0;
/* CMenuDropdownWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef810;
/* CMenuMultiColumnDropdownWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef870;
/* CMenuSliderWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef8d0;
/* CMenuFortSelectorWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef920;
/* CMenuConditionalGroupWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef970;
/* CMenuFileListBoxWidget_ScalarDeletingDtor  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004ef9b0;
/* CMenuWidget_OnClickDefault  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efa30;
/* CMenuWidget_BindCallbackByLabelString  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efa80;
/* CMenuWidget_InvokeAllBoundCallbacks  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efb10;
/* CMenuConditionalGroupWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efb40;
/* CMenuConditionalGroupWidget_ParseScriptData  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efb80;
/* CMenuLabelWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efbe0;
/* CMenuActionWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efc90;
/* CMenuPageLinkWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efd30;
/* CMenuDropdownWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004efde0;
/* CMenuMultiColumnDropdownWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004eff10;
/* CMenuSliderWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f00e0;
/* CMenuFortSelectorWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f0200;
/* CMenuFileListBoxWidget_InitFromScript  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f02c0;
/* CMenuWidget_RenderAlignedText  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f0360;
/* CMenuWidget_RenderBracketedGroupText  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f08f0;
/* CMenuConditionalGroupWidget_Render  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f0a90;
/* CMenuLabelWidget_Render  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f0ce0;
/* CMenuPageLinkWidget_OnClick  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1110;
/* CMenuDropdownWidget_OnClick  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1510;
/* CMenuMultiColumnDropdownWidget_OnClick  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f15a0;
/* CMenuActionWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1ad0;
/* CMenuPageLinkWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1ba0;
/* CMenuDropdownWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1c70;
/* CMenuMultiColumnDropdownWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1d40;
/* CMenuSliderWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1e10;
/* CMenuFortSelectorWidget_RenderHighlighted  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1ee0;
/* CMenuWidget_BindCallbackByControlID  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f1fb0;
/* CMenuWidget_PositionPopupNearWidget  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f2010;
/* DestroyAllMenuPagesAndWidgets  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f20d0;
/* LoadStringTableResource  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f2150;
/* FreeStringTableResource  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f2370;
/* CFortListEntry_CreateFromFortFile  <- src/game/menu_widgets.cpp */
extern void *const strat_re_callee_0x004f23d0;
/* FortSelector_ScanFortsDirectoryAndBuildList  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f2540;
/* FileListBox_DrawListBoxBorders  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f2b40;
/* FileListEntry_CreateFromFindData  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f2de0;
/* ScanDirectoryAndBuildSortedFileList  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3090;
/* FileListBox_RenderFileItems  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3570;
/* FileListBox_RenderHeaderTitle  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f39f0;
/* FileListBox_UpdateSelectedFileLabelWidget  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3b50;
/* MenuWidget_SelectMatchingItemInFileListBox  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3cf0;
/* MenuPage_BindCallbackByControlId  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3e50;
/* MenuPage_BindCallbackByLabel  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3e90;
/* MenuPage_InvokeAllCallbacksRecursive  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f3ee0;
/* OptionsMenuState_Constructor  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f40a0;
/* OptionsMenuState_Destructor  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f40c0;
/* UpdateMenuEngineWrapper  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f40e0;
/* Hook_Keymap_InitDefault  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f42a0;
/* Hook_Options_SetDefaults  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f42b0;
/* GameOptions_ApplyToEngineGlobals  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f43a0;
/* Hook_Options_SetCurrentSettingsName  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4710;
/* Hook_Options_Save  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4740;
/* Hook_Options_Load  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4870;
/* Hook_Options_LoadCurrentOrDefault  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4aa0;
/* Hook_Options_LoadDefault  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4d60;
/* GameOptions_InitDefaultsInternal  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f4f40;
/* GameOptions_InitDefaultGraphicsSettings  <- src/game/options.cpp */
extern void *const strat_re_callee_0x004f5020;
/* FortYardScreen_UpdateAndRender  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x004f5220;
/* CFortYardScreen_Ctor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f5320;
/* CFortYardScreen_Dtor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f5830;
/* CFortYardScreen_InitBackgroundSurfaceAndState  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f5b10;
/* CFortYardScreen_HitTestMaskAtCursor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f5d40;
/* CFortYardScreen_ProcessInputAndActions  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f5e60;
/* CFortYardScreen_RenderHUDAndResourceMeters  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f75e0;
/* CFortYardScreen_InitDefaultProtoFortress  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f7c80;
/* CFortYardScreen_RenderCostDeltaPreview  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f7de0;
/* CFortYardScreen_DowngradeFortressClass  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f7ea0;
/* CFortYardScreen_AnimateFortPointBalanceChange  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f7f60;
/* CFortYardScreen_HitTestUIZone  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f8070;
/* CFortYardScreen_NoOp  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f81f0;
/* CFortYardScreen_LoadFortressFileIntoYard  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f8200;
/* CFortYardScreen_SaveFortressFileFromYard  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f83c0;
/* CFortYardScreen_RecalculateResourceAllocations  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f84e0;
/* CFortYardScreen_ConfirmDecreaseTechLevelCallback  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f85f0;
/* CFortYardScreen_ResetToBlankProtoFort  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f8700;
/* OpenEncyclopediaScreen  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f8b70;
/* CEncyclopediaScreen_Ctor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f8bc0;
/* CEncyclopediaScreen_Cleanup  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f91f0;
/* CEncyclopediaScreen_UpdateAndRender  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f9390;
/* CEncyclopediaScreen_InitTransitionAndCategoryTab  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f9580;
/* CEncyclopediaScreen_StepOpenTransition  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f97a0;
/* CEncyclopediaScreen_HitTestMaskAtCursor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f9910;
/* CEncyclopediaScreen_ProcessInputAndCategoryTabs  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004f99c0;
/* CEncyclopediaScreen_PopulateUnitCategoryLists  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fa1f0;
/* CEncyclopediaScreen_RenderUnitListBox  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fa500;
/* CEncyclopediaScreen_HandleUnitListInput  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fa700;
/* CEncyclopediaScreen_RenderUnitStatsTable  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fa9c0;
/* CEncyclopediaScreen_RenderUnitDescriptionAndSprite  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004faa90;
/* ClearByteAtOffset3C  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fac00;
/* CChronicleScreen_Ctor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fadb0;
/* CChronicleScreen_Dtor  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fafa0;
/* CChronicleScreen_UpdateAndRender  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fb150;
/* CChronicleScreen_ProcessButtonsAndNavigation  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fb3c0;
/* CChronicleScreen_InitMissionPage  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fb790;
/* CChronicleScreen_StepOpenTransition  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fbaf0;
/* CChronicleScreen_AnimateShutterAndRenderOverlay  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fbc50;
/* CChronicleScreen_LoadMissionScriptData  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fbdc0;
/* CChronicleScreen_RenderPageContent  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fbed0;
/* CChronicleScreen_RenderPageEmbeddedImage  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fc0a0;
/* CChronicleScreen_RenderPageWrappedTextBlock  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fc2b0;
/* CChronicleScreen_RenderWordAroundImageBoxes  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fc3c0;
/* CChronicleScreen_UpdateDebugMissionJumpModal  <- src/game/screens.cpp */
extern void *const strat_re_callee_0x004fc570;
/* CModalDialogBase_ScalarDeletingDestructor  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fcab0;
/* CModalDialogBase_Render  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fcae0;
/* COkModalDialog_Construct  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fcaf0;
/* COkModalDialog_ScalarDeletingDestructor  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fccb0;
/* COkModalDialog_ProcessInput  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fccf0;
/* COkModalDialog_Render  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fce30;
/* COkCancelModalDialog_Construct  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fce60;
/* COkCancelModalDialog_ScalarDeletingDestructor  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd150;
/* COkCancelModalDialog_ProcessInput  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd1b0;
/* COkCancelModalDialog_Render  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd340;
/* ShowOkModalDialog  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd390;
/* ShowOkCancelModalDialog  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd410;
/* UpdateAndRenderActiveModalDialog  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x004fd490;
/* CDaveArchive_CloseGlobalFile  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fd500;
/* CDaveArchive_GetHeaderSizeByChunkType  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fd520;
/* CDaveArchive_UnpackChunkHeader  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fd580;
/* CDaveArchive_OpenAndReadDirectory  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fd830;
/* CDaveArchive_LoadCachedChunkHeader  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fda80;
/* CDaveArchive_LoadChunkFromDisk  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fdb30;
/* CDaveFont_LoadFontDescriptorChunk  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fdf30;
/* CDaveArchive_LoadPaletteChunk  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe0a0;
/* CDaveFont_ReleaseFontChunks  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe240;
/* CDaveFont_FindFontEntryByNameOrIndex  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe360;
/* CDaveArchive_GetOrLoadChunkData  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe480;
/* CDaveArchive_FreeAllLoadedChunks  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe570;
/* CDaveDirEntry_FreeChunk  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe620;
/* CDaveArchive_DecompressImageChunk  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe690;
/* LZSS_DecompressBuffer  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fe8d0;
/* CDirtyRectTracker_Construct  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004feb80;
/* CDirtyRectTracker_Destruct  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fec50;
/* CDirtyRectTracker_AddDirtyRect  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fed10;
/* CDirtyRectTracker_RestoreDirtyRectsFromSurface  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fee80;
/* CFontManager_Construct  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004ff0c0;
/* CFontManager_Destruct  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004ff100;
/* CFontManager_SelectAndLoadFont  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004ff140;
/* CFontManager_DrawTextLine  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004ffc10;
/* CFontManager_DrawFormattedIntOrTime  <- src/game/font.cpp */
extern void *const strat_re_callee_0x004fff50;
/* CFontManager_DrawVerticalTextCentered  <- src/game/font.cpp */
extern void *const strat_re_callee_0x005000b0;
/* CFontManager_DrawVerticalTextBottomAligned  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500240;
/* CFontManager_DrawWrappedTextBox  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500370;
/* CFontManager_GetStringWidth  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500550;
/* CFontManager_GetStringMaxHeight  <- src/game/font.cpp */
extern void *const strat_re_callee_0x005005d0;
/* CFontManager_GetCharWidth  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500630;
/* CFontManager_GetSubstringWidth  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500690;
/* CFontManager_WrapStringIntoLines  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500730;
/* CFontManager_GetWrappedTextHeight  <- src/game/font.cpp */
extern void *const strat_re_callee_0x005008e0;
/* AdvanceBackbufferPageIndex  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500b00;
/* LockSurfaceAndGetBits  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500b40;
/* LockSurfaceAndGetPixelsWithDesc  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500b80;
/* QuickSurfaceCreate  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500bc0;
/* ConvertSurface1555To565_R6  <- src/game/font.cpp */
extern void *const strat_re_callee_0x00500cd0;
/* ConvertSurfaceKeepLow5_00500d10  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500d10;
/* ConvertSurfaceShiftAll_00500d50  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500d50;
/* ConvertColor1555ToNative16Bit  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500d80;
/* Atlas8To16bpp_00500de0  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500de0;
/* Load8BitMaskImageFromArchive  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500e80;
/* Load16BitImageFromArchive  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00500f40;
/* Scale8BitImageNearest  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501170;
/* Scale16BitImageNearest  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501230;
/* BlendImageFeatherEdgesOntoSurface  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501300;
/* TintSurfaceRectWithFeather  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501750;
/* CDaveArchive_ClearDirectoryPointers  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x005019f0;
/* Draw16BitOutlineBox  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501a00;
/* Draw8BitOutlineBox  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501bf0;
/* DimSurfaceRect50Percent  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501dd0;
/* RemoveDirectoryRecursive  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00501ec0;
/* CreateDirectoryForce  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502030;
/* EnsureEmptyDirectoryExists  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502060;
/* Surface_SoftwareBlit  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502220;
/* SoftwareFillSurfaceRect  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502580;
/* Draw16BitMapMarkerIcon  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x005027b0;
/* Draw8BitMapMarkerIcon  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502920;
/* Draw16BitSolidRectClipped  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502a40;
/* Draw8BitSolidRectClipped  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502b40;
/* Surface_SoftwareBlitScanlines16Bit  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502c40;
/* CSpriteSurface_Ctor  <- src/game/image_util.cpp */
extern void *const strat_re_callee_0x00502ef0;
/* CSpriteSurface_Dtor  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00502f30;
/* SpriteSheet_Load3  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00502f80;
/* SpriteSheet_Load4  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503280;
/* CSpriteSurface_ReleaseSurface  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503500;
/* CSpriteSurface_BlitTransparentTo  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503550;
/* CSpriteSurface_OffsetPosition  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005035a0;
/* CAnimatedSprite_Init  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005035f0;
/* CAnimatedSprite_LoadFramesFromArchive  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503620;
/* CAnimatedSprite_LoadScaledFramesFromArchive  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503780;
/* CAnimatedSprite_ReleaseAllFrames  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005038f0;
/* CAnimatedSprite_BlitWithBackground  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005039c0;
/* CAnimatedSprite_BlitCurrentFrame  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503ae0;
/* CAnimatedSprite_RestoreSaveNewAndBlit  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503b30;
/* CAnimatedSprite_RestoreBackground  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503cb0;
/* CAnimatedSprite_BlitIfFrameChanged  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503d50;
/* CAnimatedSprite_AdvanceFrameFixedPoint  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503d90;
/* CAnimatedSprite_SetFrameIndex  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00503e30;
/* CFogOfWarSpanMap_Construct  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504010;
/* CFogOfWarSpanMap_Destruct  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005040d0;
/* CFogOfWarSpanMap_RevealScanlineSpan  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504140;
/* CFogOfWarSpanMap_SerializeToNormalizedSpans  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504270;
/* CFogOfWarSpanMap_DeserializeFromNormalizedSpans  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504340;
/* MeasureTooltipDimensions  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504710;
/* CTooltipBox_Ctor  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x005047d0;
/* CTooltipBox_Destruct  <- src/game/sprite.cpp */
extern void *const strat_re_callee_0x00504b20;
/* CTooltipBox_Render  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00504b40;
/* CFileDialogScreen_Construct  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00504ed0;
/* CFileDialogScreen_Destruct  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00505770;
/* CFileDialogScreen_UpdateAndRender  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x005059a0;
/* CFileDialogScreen_InitTransitionAndFileList  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00505d00;
/* CFileDialogScreen_StepOpenTransition  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00506130;
/* CFileDialogScreen_RenderBackgroundAndList  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00506250;
/* CFileDialogScreen_HitTestMaskAtCursor  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x005063c0;
/* CFileDialogScreen_ProcessMainDialogInput  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00506420;
/* CFileDialogScreen_PopulateDrives  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00506950;
/* CFileDialogScreen_OpenDriveDropdownPopup  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00506bd0;
/* CFileDialogScreen_ProcessDriveDropdownInput  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507080;
/* CFileDialogScreen_RenderCurrentDirectoryPath  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507320;
/* CFileDialogScreen_RenderFileListItems  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507490;
/* CFileDialogScreen_RenderScrollArrows  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507660;
/* CFileDialogScreen_RefreshDirectoryFileList  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x005077d0;
/* CFileDialogScreen_ProcessFileListAndScrollInput  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507880;
/* CFileDialogScreen_RenderFileNameEditBox  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507b60;
/* CFileDialogScreen_SyncSelectionWithEditBox  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507c60;
/* CFileDialogScreen_OnConfirmLoadOrSave  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507d40;
/* CFileDialogScreen_ExecuteFileLoad  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00507f40;
/* CFileDialogScreen_ExecuteFileSave  <- src/game/dialogs.cpp */
extern void *const strat_re_callee_0x00508370;
/* CFileDialogOverwriteConfirm_Init  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x005086b0;
/* CFileDialogOverwriteConfirm_StepTransition  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508830;
/* CFileDialogOverwriteConfirm_Render  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508950;
/* CFileDialogOverwriteConfirm_ProcessInput  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508ac0;
/* FreePointerIfNonNull  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508ce0;
/* CMainMenuBackground_Construct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508ea0;
/* CMainMenuBackground_Destruct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508f60;
/* CMainMenuBackground_ResetState  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508fb0;
/* CMainMenuBackground_SnapCloudToBottom  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508fd0;
/* CMainMenuBackground_SetCloudY  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00508ff0;
/* CMainMenuBackground_RenderScrollingClouds  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509040;
/* CMainMenuBackground_UpdateAndRenderTitleLogoAnim  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509120;
/* CMainMenuBackground_SkipTitleLogoAnim  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509300;
/* CMainMenuBackground_AdvanceLogoStateOnClick  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509320;
/* RenderMainMenuScreen  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509350;
/* CMainMenuButton_Construct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509610;
/* CMainMenuButton_Destruct  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509650;
/* CMainMenuButton_ProcessHoverAndClick  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x005096a0;
/* UpdateMainMenuLoop  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509850;
/* InitMainMenuButtons  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509a50;
/* RenderMainMenuButtons  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509e40;
/* Menu_UpdateButtons  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x509f10;
/* ResetAllMainMenuButtons  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x00509f80;
/* MenuFrameStep_Init  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0050a170;
/* MenuTeardownFrameHandler  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0050a9b0;
/* MenuMsgFilter_0050ac90  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0050ac90;
/* MenuFrameStep_Run  <- src/game/d3dapp.cpp */
extern void *const strat_re_callee_0x0050ad30;
/* FlipOrBlitPrimarySurface  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x0050af80;
/* PlayCampaignMissionFMV  <- src/game/menu.cpp */
extern void *const strat_re_callee_0x0050b030;
/* CMainMenuButton_ScalarDeletingDestructor  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b320;
/* CMenuEngine_ScalarDeletingDestructor  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b340;
/* CMainMenuBackground_ScalarDeletingDestructor  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b360;
/* CSubMenuPopup_Construct  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b520;
/* CSubMenuPopup_UpdateAndRender  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b6a0;
/* CSubMenuPopup_DimScreenAndInitTransition  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050b800;
/* CSubMenuPopup_StepOpenTransition  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050bad0;
/* CSubMenuPopup_ProcessInput  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050bbc0;
/* CSubMenuPopup_RenderMenuItems  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050bd50;
/* CSubMenuPopup_MapSelectionToActionID  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050bdf0;
/* CSubMenuPopup_ExecuteSelectedAction  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050be70;
/* CTacticalMapScreen_Construct  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050c300;
/* CTacticalMapScreen_Destruct  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050c3b0;
/* CTacticalMapScreen_InitializeAssetsAndLayout  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050c510;
/* CTacticalMapScreen_ResetFogOfWarSpanMap  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050ca80;
/* CTacticalMapScreen_LoadWorldMapBackground  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050cae0;
/* CTacticalMapScreen_UpdateAndRenderInGameMap  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050ce20;
/* CTacticalMapScreen_UpdateAndRenderMissionBriefing  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050d7b0;
/* CTacticalMapScreen_OpenInGameMapOverlay  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050da80;
/* CTacticalMapScreen_WorldToMapPixelCoords  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050daa0;
/* CTacticalMapScreen_DrawFortressDirectionIndicator  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050db40;
/* RasterizeCircleOutlineMask  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050df00;
/* FillRasterizedCircleInteriorMask  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e040;
/* CTacticalMapScreen_RevealRadarCircleInFogOfWar  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e110;
/* CTacticalMapScreen_RenderFogOfWarCheckerboard  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e2e0;
/* CTacticalMapScreen_BuildRadarCircleMask  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e6c0;
/* CTacticalMapScreen_BlitClearRadarCircle  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e760;
/* CTacticalMapScreen_ProcessInput  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050e990;
/* CTacticalMapScreen_ProcessBriefingInput  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050ebf0;
/* CTacticalMapScreen_RenderMissionObjectivesList  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050efd0;
/* CTacticalMapScreen_RenderWorldTitleCentered  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050f210;
/* CTacticalMapScreen_RenderBriefingTextToSurface  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050f2c0;
/* CTacticalMapScreen_StepBriefingOpenTransition  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050f430;
/* CTacticalMapScreen_RenderBriefingScrollArrows  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050f780;
/* CTacticalMapScreen_RenderMapCalloutLabels  <- src/game/tacmap.cpp */
extern void *const strat_re_callee_0x0050f890;
/* CMultiplayerSetupScreen_Construct  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x0050ff50;
/* CMultiplayerSetupScreen_Destruct  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00510970;
/* CMultiplayerSetupScreen_UpdateAndRender  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00510cb0;
/* CMultiplayerSetupScreen_InitializeControlsAndPlayers  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005110a0;
/* CMultiplayerSetupScreen_StepOpenTransition  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00511970;
/* CMultiplayerSetupScreen_RenderBackgroundAndPlayerBanners  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00511af0;
/* CMultiplayerSetupScreen_HitTestMaskAtCursor  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00511bf0;
/* CMultiplayerSetupScreen_HandleMouseAndKeyboardInput  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00511cb0;
/* CMultiplayerSetupScreen_RenderPlayerSlotsAndFortInfo  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00513f60;
/* CMultiplayerSetupScreen_AssignDefaultTeamNamesAndColors  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00514490;
/* CMultiplayerSetupScreen_RenderGameSettingsAndButtons  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005145e0;
/* CMultiplayerSetupScreen_RenderTextEditCursorBlink  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005149e0;
/* CMultiplayerSetupScreen_UpdateSlotStatesAndCheckBandwidth  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00514ba0;
/* CMultiplayerSetupScreen_RenderMissionListAndBriefingPreview  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00514f10;
/* CMultiplayerSetupScreen_HandleMissionListScrollAndSelect  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00515310;
/* CMultiplayerSetupScreen_HandleBriefingTextScroll  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00515630;
/* CMultiplayerSetupScreen_FormatMissionBriefingSurface  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005157d0;
/* CMultiplayerSetupScreen_ValidateAndLaunchGame  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005158b0;
/* CMultiplayerSetupScreen_CopyPlayerFortFileToTempCFF  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00516500;
/* CMultiplayerSetupScreen_LoadValleyMissionScript  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00516690;
/* CMultiplayerSetupScreen_InitMissionSlotsAndDefaultForts  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00516790;
/* CMultiplayerSetupScreen_OpenFortSelectionDropdown  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005171d0;
/* CMultiplayerSetupScreen_SelectRandomCustomFortForPlayer  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00517370;
/* CMultiplayerSetupScreen_ResetPlayerSlotToDefault  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00517430;
/* CMultiplayerSetupScreen_InitNetworkSyncAndCallbacks  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005177a0;
/* CMultiplayerSetupScreen_TickNetworkLobbySync  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00517a80;
/* CMultiplayerSetupScreen_TransferFortFilesAndWaitForReady  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518170;
/* CMultiplayerSetupScreen_PackPlayerSlotNetState  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005183e0;
/* CMultiplayerSetupScreen_UnpackHostSettingsNetState  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005184b0;
/* CMultiplayerSetupScreen_UnpackPlayerSlotNetState  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x005185b0;
/* CMultiplayerSetupScreen_UnpackPlayerChatTextNetState  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518680;
/* CMultiplayerSetupScreen_CloseActiveDropdownMenu  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518760;
/* CMultiplayerDropdownMenu_Construct  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518860;
/* CMultiplayerDropdownMenu_Destruct  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518940;
/* CMultiplayerDropdownMenu_CreateAndRenderSurface  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518bc0;
/* CMultiplayerDropdownMenu_UpdateMouseHover  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518de0;
/* CMultiplayerLobbySavedState_Clear  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518ee0;
/* CMultiplayerLobbySavedState_SaveFromScreen  <- src/game/mpsetup.cpp */
extern void *const strat_re_callee_0x00518f50;
/* CMultiplayerLobbySavedState_RestoreToScreen  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x00519120;
/* CGameStatsScreen_Constructor  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x005194d0;
/* CGameStatsScreen_Destructor  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x00519560;
/* CGameStatsScreen_TickAndRender  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x005195f0;
/* CGameStatsScreen_InitScreenLayoutAndSurface  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x005199f0;
/* CGameStatsScreen_RenderRowLabelsAndHeaders  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x00519d40;
/* CGameStatsScreen_RenderNumericStatColumns  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051a060;
/* CGameStatsScreen_ComputeTallyStepIncrements  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051a3a0;
/* CGameStatsScreen_AdvanceTallyCounters  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051a6e0;
/* CGameStatsScreen_RenderTitleAndObjectiveStatuses  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051aab0;
/* CGameStatsScreen_CalculateAccuracyAndTotalScores  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051ad30;
/* CGameStatsScreen_InitCampaignSavegameFortPaths  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051aed0;
/* CGameStatsScreen_AddShotsFired  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b060;
/* CGameStatsScreen_AddShotsHit  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b0a0;
/* CGameStatsScreen_AddFloatstoneGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b0e0;
/* CGameStatsScreen_AddOreGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b120;
/* CGameStatsScreen_AddCrystalGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b160;
/* CGameStatsScreen_SetEnemyUnitsKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b1a0;
/* CGameStatsScreen_SetEnemyUnitValueKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b1d0;
/* CGameStatsScreen_SetEnemyFortsKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b200;
/* CGameStatsScreen_SetEnemyFortValueKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b230;
/* CGameStatsScreen_SetOwnUnitsLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b260;
/* CGameStatsScreen_SetOwnUnitValueLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b290;
/* CGameStatsScreen_SetOwnFortsLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b2c0;
/* CGameStatsScreen_SetOwnFortValueLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b2f0;
/* CGameStatsScreen_SetShotsFired  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b320;
/* CGameStatsScreen_SetShotsHit  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b350;
/* CGameStatsScreen_SetFloatstoneGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b380;
/* CGameStatsScreen_SetOreGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b3b0;
/* CGameStatsScreen_SetCrystalGathered  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b3e0;
/* CGameStatsScreen_SetObjective1Status  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b420;
/* CGameStatsScreen_SetObjective2Status  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b4a0;
/* CGameStatsScreen_SetObjective3Status  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b520;
/* CGameStatsScreen_SetPlayerVictoryFlag  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b5a0;
/* CGameStatsScreen_SetPlayerMissionTime  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b5d0;
/* CGameStatsScreen_SetTeamEnemyUnitsKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b600;
/* CGameStatsScreen_SetTeamEnemyFortsKilled  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b640;
/* CGameStatsScreen_SetTeamOwnUnitsLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b680;
/* CGameStatsScreen_SetTeamOwnFortsLost  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b6c0;
/* CGameStatsScreen_RecordFortDestruction  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b700;
/* CGameStatsScreen_RecordUnitDestruction  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b850;
/* CGameStatsScreen_RecordFortValueDamage  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051b9f0;
/* CGameStatsScreen_GetTeamDispName  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051bb90;
/* CGameStatsScreen_GetActiveSlotOrDefault  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051bc00;
/* CGameStatsScreen_ResetAllMatchCounters  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051bc20;
/* CLoadingProgressBar_Constructor  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051bed0;
/* CLoadingProgressBar_Destructor  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051c090;
/* CLoadingProgressBar_MaybeAdvanceBar  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051c250;
/* CLoadingProgressBar_AdvanceBarPixels  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051c2b0;
/* CLoadingProgressBar_EnsureDefaultRegistryHashes  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051c530;
/* CLoadingProgressBar_DisplaySplashBitmap  <- src/game/stats.cpp */
extern void *const strat_re_callee_0x0051cd00;
/* CLoadingProgressBar_FillSurfaceRect  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051ce50;
/* CLoadingProgressBar_ConvertRgbToSurfacePixel  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051ced0;
/* CLoadingProgressBar_SafeBltWithRetry  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051cf50;
/* CSmackMoviePlayer_Constructor  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051d2f0;
/* CSmackMoviePlayer_Destructor  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051d310;
/* CSmackMoviePlayer_InitDisplayAndSurfaces  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051d320;
/* CSmackMoviePlayer_BltOffscreenRectToPrimary  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051d740;
/* CSmackMoviePlayer_PlayMovieFile  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051d880;
/* CSmackMoviePlayer_AcquirePrimarySurface  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051dc10;
/* CSmackMoviePlayer_Cleanup  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051dcd0;
/* CSmackMoviePlayer_UpdatePaletteFromSmack  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051dd90;
/* CSmackMoviePlayer_RenderNextFrame  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051dde0;
/* CSmackMoviePlayer_CoalesceDirtyRects  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x0051e3d0;
/* StratIOProc  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051eac0;
/* SoundInit  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051ed00;
/* SoundShutdown  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051ed50;
/* SoundInitDevice  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051ef20;
/* SoundWavOpen  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051f360;
/* SoundWaveFormatRead  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051f480;
/* SoundStreamRefill  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051f6f0;
/* SoundStreamPump  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x0051fba0;
/* Sound_ResetStreamPos  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x5200e0;
/* SoundCreateNode  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00520150;
/* SoundPlayObject  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005205a0;
/* Sound_Play  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x5208a0;
/* Sound_Pause  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520930;
/* Sound_Crossfade  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520980;
/* Sound_Stop  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520a60;
/* Sound_ReleaseNode  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520ab0;
/* Sound_DestroyStream  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520bb0;
/* Sound_SetVolume  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520cb0;
/* Sound_StopFade  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x520d00;
/* SoundCreateObject  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00520d60;
/* SoundCreateBuffer  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00520f10;
/* SoundBankLoad  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00521200;
/* SoundStreamCreate  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00521810;
/* SoundWavLength  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00521e90;
/* SoundThreadProc  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00521f40;
/* Sound_IsPlaying  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x521fa0;
/* SoundSetChannelVol  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00521fe0;
/* SoundPlayChannel  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005220f0;
/* SoundAccumChannel  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005221c0;
/* SoundQueueChannel  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005221e0;
/* SoundSetChannelPos  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005223c0;
/* SoundGetChannelMaxDist  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00522790;
/* SoundFlushQueues  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x005227b0;
/* SoundAccumulate  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00522990;
/* SoundAccumFlush  <- src/game/msound.cpp */
extern void *const strat_re_callee_0x00522a30;
/* CDRom_FindNextCDDriveLetter  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x00522b20;
/* CDRom_InitAndVerifyGameDisc  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x00522bd0;
/* CDRom_ReverifySetupFiles  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x00522e80;
/* VFS_ReturnZero  <- src/game/vfs.cpp */
extern void *const strat_re_callee_0x00530b70;
/* crtGetLocaleInfoA  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x00537720;
/* CBitmapImage_ScaleNearestNeighbor  <- src/game/smack_player.cpp */
extern void *const strat_re_callee_0x00537be0;
/* Image_Load  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00537cd0;
/* Image_LoadLBM  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00537de0;
/* Image_LoadPCX  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00537f10;
/* Image_LoadGIF  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00538040;
/* Image_LoadFLIC  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00538170;
/* LBM_Load  <- src/game/image_lbm.cpp */
extern void *const strat_re_callee_0x00538340;
/* LBM_Save  <- src/game/image_lbm.cpp */
extern void *const strat_re_callee_0x00538930;
/* LBM_UnpackByteRun1  <- src/game/image_lbm.cpp */
extern void *const strat_re_callee_0x00538d10;
/* LBM_PackByteRun1  <- src/game/image_lbm.cpp */
extern void *const strat_re_callee_0x00538dd0;
/* LBM_FindChunk  <- src/game/image_lbm.cpp */
extern void *const strat_re_callee_0x00539040;
/* PCX_ReadHeader  <- src/game/image_pcx.cpp */
extern void *const strat_re_callee_0x00539150;
/* PCX_DecodeScanline  <- src/game/image_pcx.cpp */
extern void *const strat_re_callee_0x00539270;
/* PCX_Load  <- src/game/image_pcx.cpp */
extern void *const strat_re_callee_0x00539350;
/* ImageStream_ReadUInt16LE  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00539540;
/* ImageStream_ReadBytes  <- src/game/image_dispatch.cpp */
extern void *const strat_re_callee_0x00539570;
/* Gif_SkipSubblocks  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x005395a0;
/* Stream_ReadByte  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x005395f0;
/* Gif_ReadScreenDescriptor  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x00539620;
/* Gif_ReadImageDescriptor  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x005396e0;
/* Gif_ReadPlainTextExtension  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x00539790;
/* Gif_ReadApplicationExtension  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x00539840;
/* Gif_GetBit  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x00539910;
/* Gif_GetCode  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x005399c0;
/* Gif_Load  <- src/game/image_gif.cpp */
extern void *const strat_re_callee_0x00539a10;
/* Flic_Open  <- src/game/image_flic.cpp */
extern void *const strat_re_callee_0x0053a400;
/* Flic_Close  <- src/game/image_flic.cpp */
extern void *const strat_re_callee_0x0053a4f0;
/* Flic_ReadFrame  <- src/game/image_flic.cpp */
extern void *const strat_re_callee_0x0053a510;
#ifdef __cplusplus
}
#endif

/* alternate spellings of a hooked VA (call sites write 0x403f60 for 0x00403f60) */
#define strat_re_callee_0x403f60 strat_re_callee_0x00403f60
#define strat_re_callee_0x00420730 strat_re_callee_0x420730
#define strat_re_callee_0x004217f0 strat_re_callee_0x4217f0
#define strat_re_callee_0x422d60 strat_re_callee_0x00422d60
#define strat_re_callee_0x00427830 strat_re_callee_0x427830
#define strat_re_callee_0x004278d0 strat_re_callee_0x4278d0
#define strat_re_callee_0x429470 strat_re_callee_0x00429470
#define strat_re_callee_0x42a520 strat_re_callee_0x0042a520
#define strat_re_callee_0x42cf50 strat_re_callee_0x0042cf50
#define strat_re_callee_0x42d870 strat_re_callee_0x0042d870
#define strat_re_callee_0x430a40 strat_re_callee_0x00430a40
#define strat_re_callee_0x435d00 strat_re_callee_0x00435d00
#define strat_re_callee_0x435de0 strat_re_callee_0x00435de0
#define strat_re_callee_0x43ad40 strat_re_callee_0x0043ad40
#define strat_re_callee_0x43b4f0 strat_re_callee_0x0043b4f0
#define strat_re_callee_0x43b9e0 strat_re_callee_0x0043b9e0
#define strat_re_callee_0x43bc90 strat_re_callee_0x0043bc90
#define strat_re_callee_0x00477b80 strat_re_callee_0x477b80
#define strat_re_callee_0x47f7d0 strat_re_callee_0x0047f7d0
#define strat_re_callee_0x4a7040 strat_re_callee_0x004a7040
#define strat_re_callee_0x4ad770 strat_re_callee_0x004ad770
#define strat_re_callee_0x4adf50 strat_re_callee_0x004adf50
#define strat_re_callee_0x4afe60 strat_re_callee_0x004afe60
#define strat_re_callee_0x4c8920 strat_re_callee_0x004c8920
#define strat_re_callee_0x4d3f90 strat_re_callee_0x004d3f90
#define strat_re_callee_0x4d4e30 strat_re_callee_0x004d4e30
#define strat_re_callee_0x004dbcf0 strat_re_callee_0x4dbcf0
#define strat_re_callee_0x004dbd80 strat_re_callee_0x4dbd80
#define strat_re_callee_0x004de290 strat_re_callee_0x4de290
#define strat_re_callee_0x004de2c0 strat_re_callee_0x4de2c0
#define strat_re_callee_0x004de2f0 strat_re_callee_0x4de2f0
#define strat_re_callee_0x004de310 strat_re_callee_0x4de310
#define strat_re_callee_0x004dea60 strat_re_callee_0x4dea60
#define strat_re_callee_0x004e0060 strat_re_callee_0x4e0060
#define strat_re_callee_0x004e0150 strat_re_callee_0x4e0150
#define strat_re_callee_0x004e0980 strat_re_callee_0x4e0980
#define strat_re_callee_0x004e0a80 strat_re_callee_0x4e0a80
#define strat_re_callee_0x004e0ec0 strat_re_callee_0x4e0ec0
#define strat_re_callee_0x004e1580 strat_re_callee_0x4e1580
#define strat_re_callee_0x004e1730 strat_re_callee_0x4e1730
#define strat_re_callee_0x004e1740 strat_re_callee_0x4e1740
#define strat_re_callee_0x004e1750 strat_re_callee_0x4e1750
#define strat_re_callee_0x004e1760 strat_re_callee_0x4e1760
#define strat_re_callee_0x004e17b0 strat_re_callee_0x4e17b0
#define strat_re_callee_0x004e1800 strat_re_callee_0x4e1800
#define strat_re_callee_0x004e1850 strat_re_callee_0x4e1850
#define strat_re_callee_0x004e18a0 strat_re_callee_0x4e18a0
#define strat_re_callee_0x004e18f0 strat_re_callee_0x4e18f0
#define strat_re_callee_0x004e1940 strat_re_callee_0x4e1940
#define strat_re_callee_0x004e19e0 strat_re_callee_0x4e19e0
#define strat_re_callee_0x4e7030 strat_re_callee_0x004e7030
#define strat_re_callee_0x4e7520 strat_re_callee_0x004e7520
#define strat_re_callee_0x4e90d0 strat_re_callee_0x004e90d0
#define strat_re_callee_0x4ec470 strat_re_callee_0x004ec470
#define strat_re_callee_0x4fd410 strat_re_callee_0x004fd410
#define strat_re_callee_0x4fd830 strat_re_callee_0x004fd830
#define strat_re_callee_0x4ff140 strat_re_callee_0x004ff140
#define strat_re_callee_0x4ffc10 strat_re_callee_0x004ffc10
#define strat_re_callee_0x5000b0 strat_re_callee_0x005000b0
#define strat_re_callee_0x500240 strat_re_callee_0x00500240
#define strat_re_callee_0x500550 strat_re_callee_0x00500550
#define strat_re_callee_0x5005d0 strat_re_callee_0x005005d0
#define strat_re_callee_0x500bc0 strat_re_callee_0x00500bc0
#define strat_re_callee_0x500e80 strat_re_callee_0x00500e80
#define strat_re_callee_0x502ef0 strat_re_callee_0x00502ef0
#define strat_re_callee_0x502f30 strat_re_callee_0x00502f30
#define strat_re_callee_0x502f80 strat_re_callee_0x00502f80
#define strat_re_callee_0x503500 strat_re_callee_0x00503500
#define strat_re_callee_0x503550 strat_re_callee_0x00503550
#define strat_re_callee_0x5035f0 strat_re_callee_0x005035f0
#define strat_re_callee_0x503620 strat_re_callee_0x00503620
#define strat_re_callee_0x5038f0 strat_re_callee_0x005038f0
#define strat_re_callee_0x503ae0 strat_re_callee_0x00503ae0
#define strat_re_callee_0x503d90 strat_re_callee_0x00503d90
#define strat_re_callee_0x503e30 strat_re_callee_0x00503e30
#define strat_re_callee_0x504ed0 strat_re_callee_0x00504ed0
#define strat_re_callee_0x5096a0 strat_re_callee_0x005096a0
#define strat_re_callee_0x005208a0 strat_re_callee_0x5208a0
#define strat_re_callee_0x00520930 strat_re_callee_0x520930
#define strat_re_callee_0x00520980 strat_re_callee_0x520980
#define strat_re_callee_0x00520a60 strat_re_callee_0x520a60
#define strat_re_callee_0x00520bb0 strat_re_callee_0x520bb0
#define strat_re_callee_0x00520cb0 strat_re_callee_0x520cb0
#define strat_re_callee_0x00520d00 strat_re_callee_0x520d00
#define strat_re_callee_0x00521fa0 strat_re_callee_0x521fa0
#define strat_re_callee_0x522e80 strat_re_callee_0x00522e80

/* RE_WRAP originals: the wrapper is not built into the standalone image (M127c), so these
   addresses stay raw - they are original entry points the exe no longer contains. */

/* callee VAs with no RE_REPLACE hook: not rebuilt yet (M127d/127e buckets) */
#define strat_re_callee_0x004811a2 ((void *)(uintptr_t)0x004811a2)
#define strat_re_callee_0x00520d3d ((void *)(uintptr_t)0x00520d3d)

#endif  /* STRAT_STANDALONE */
