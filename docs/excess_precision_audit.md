# x87 excess-precision audit (2026-11-08, Claude)
## Why
g++ (MinGW i686, x87 math) compiles C++ with `-fexcess-precision=fast` by default: a `float` local or a `(float)` cast may or may NOT be rounded to 24 bits, at the compiler's choice. Rebuilt functions mirror the original's FSTP/FST float spills, so a rebuild can be right or wrong depending on register allocation, and a later unrelated edit can flip it.
## Method
1. Built the whole tree twice, default vs `-fexcess-precision=standard` (every float cast/assignment rounds), from a src snapshot (build/snap; the loop's in-progress world.cpp replaced by HEAD), into build/xp and build/fast, not game/.
2. Ran the full differential self-test on both.
3. objdump'd both DLLs and compared every function's instruction stream (addresses normalised).
## Results
- Strict mode first FAILED 3 tests that pass by default, so their sources only worked by accident:
  - `0x004692e0 Proj_FindNearestEnemyFortress`: `float dx/dz/d`, `r*r`, `rad*rad` relied on staying 80-bit; now `long double`. The `X87_C0/C3/C0C3` helpers (projectile.h) took `double`, which re-rounds an 80-bit operand; now `long double`.
  - `0x004ad920 FastMath_Atan2`: `float angle` double-rounded; now `long double`. Also `3.14159274f` as a decimal literal: under strict mode g++ may evaluate it as the long double 3.14159274, not the float 0x40490fdb. Case y=437.5, x=-122 came out 1 ulp low. pi, 0.5 and 0.25 are now loaded from .rdata (0x0053d038/44/48) like the original.
  - `0x004bd320 CFortress_ComputeAIApproachVectorToPoint`: only via its FastMath_Atan2 call.
- After the fixes: **624/624 self-tests pass in BOTH modes.**
- **Decision: keep the default mode in build.ps1.** Strict mode changes the value of every non-representable decimal `f` literal used in arithmetic, which would silently move many rebuilt constants. Rule for new code instead: a value the original keeps in an x87 register is `long double`; a value it FSTPs/FSTs to a dword slot is `volatile float`; a float constant the original loads from .rdata is read with `RE_GLOBAL(const float, VA)` (or written as a hex-float literal), never as a decimal literal.
- Machine code differs between the two modes in 254 functions: 43 self-tested (proven right in both modes), 105 non-hook helpers/statics (checked through their callers only where those are tested), and **106 hooked functions with NO self-test**. Each of these needs a review against the asm: check every `float` local/cast in it against whether the original spills that value (FSTP/FST dword) or keeps it in a register, and apply the rule above. Good candidates for the Gemini audit runner.

## Worked example: FST vs FSTP (AI Studio Q0001)
`0x004af9c0 CCameraController_UnprojectScreenToHorizontalPlane` was blocked by a 1-ulp X/Z mismatch from I38 until
2026-11-08. `decomp/aistudio_chunks/ask_replies/Q0001_answer.txt` (Argon) found the cause: `normY` is spilled with
`FSTP dword` (rounded to f32), while `normX` uses the non-popping `FST dword` at `0x004afc51`, so later uses read the
80-bit register value, not the stored float. Re-traced by Claude and applied in `src/game/camera.cpp` (comment at
the function). When a review finds an `FST` (no pop) followed by register reuse, the C must keep that value in `long double`.

## Hooked, untested, mode-dependent (106)

| VA | function |
|---|---|
| 0x00406190 | CGameEntity_InitNetReplication |
| 0x00406660 | CGameEntity_InterpolateNetTransform |
| 0x00406c80 | CGameEntity_BroadcastTransformUpdateByDistanceLOD |
| 0x0040e830 | NetSend_SpatialAudioOrEffectInRadius_0F |
| 0x004141e0 | CNetTransport_InitSendBuffersAndRateLimits |
| 0x00445230 | Comp_ComputeScreenBounds |
| 0x004466e0 | Comp_InitBehavior_Compass |
| 0x00446af0 | Comp_InitBehavior_Oscillate |
| 0x00448500 | Comp_TickBehavior_Consumer |
| 0x00448df0 | Comp_InitBehavior_StepSequence |
| 0x004497e0 | Comp_InitBehavior_Actuator |
| 0x0044a190 | Comp_InitBehavior_DualSensorAnim |
| 0x0044a670 | Comp_InitBehavior_SingleSensorAnim |
| 0x0044a8b0 | Comp_TickBehavior_SingleSensorAnim |
| 0x0044b5b0 | Comp_InitBehavior_PerimeterSweep |
| 0x0044c4b0 | Comp_InitBehavior_CyclicActuator |
| 0x0044ce80 | Comp_InitBehavior_DualChannelSequence |
| 0x0045f770 | GroundTileMap_InitAndLoadMask |
| 0x00462120 | MeshColliderBuilder_BuildContourPolygons |
| 0x00466a90 | Proj_InitFromArchetype |
| 0x00466e50 | Proj_SpawnEffect |
| 0x00467620 | Proj_SimulateMovementStep |
| 0x004693c0 | Proj_PredictInterceptTime |
| 0x00469cb0 | Proj_SubmitRender |
| 0x00469e20 | Proj_ApplyDecoyAttraction |
| 0x00469f80 | FireComponentWeapon |
| 0x0046a2f0 | Proj_FireComponentWeaponAtMovingHex |
| 0x0046ab40 | ApplyAccuracyScatter |
| 0x0046ac50 | Fortress_SpawnRadialDebrisRing |
| 0x0046aea0 | SpawnParticleSpread |
| 0x0046b120 | FloatstoneBurst |
| 0x0046b430 | Proj_SpawnChunkEffect |
| 0x0046b6e0 | SpawnHexSurfaceEffect |
| 0x0046b7c0 | SpawnWorldSpaceWithVel |
| 0x0046c590 | TriggerImpactEffects |
| 0x0046c840 | ExecuteSpecialPayload |
| 0x0046d1d0 | NarrowTop |
| 0x0046de90 | Proj_CheckFortressDomeSphere |
| 0x0046e2b0 | Fortress_ConvertAttachedEffectsToWorldProjectiles |
| 0x0046e8f0 | Proj_SpawnRadialSubMunitions |
| 0x004921c0 | CMeshGeometryExtractor_BuildHeightfieldFromMesh |
| 0x004a43e0 | Clock_AdvanceTime |
| 0x004a5180 | Explore_DetermineCursorContextAndActionType |
| 0x004a7040 | Explore_LoadUnitData |
| 0x004b10a0 | CScriptVM_ExecuteSlice |
| 0x004b51b0 | CScriptVM_SetPropertyFloat |
| 0x004b7920 | CScriptVM_GetPropertyFloat |
| 0x004bb2b0 | AI_ComputeWaypointPathDistance |
| 0x004bbe80 | CFortress_ExecuteAIManeuverTowardFortress |
| 0x004bc0f0 | CFortress_ExecuteAIManeuverTowardPoint |
| 0x004bc2d0 | CFortress_UpdateObstacleAvoidanceWaypoint |
| 0x004bce30 | CFortress_ComputeAISteeringTurnCommand |
| 0x004bcf30 | CFortress_PredictAngularVelocityError |
| 0x004bd120 | CFortress_ComputeAIPursuitVectorToFortress |
| 0x004bd410 | CFortress_ComputeAIMatchVelocityWithFortress |
| 0x004bd500 | CFortress_ComputeAIFlankingVectorToFortress |
| 0x004bd880 | CFortress_ComputeAIFlankingVectorToPoint |
| 0x004c7f10 | CSceneRenderQueue_SortTranslucentListByDepth |
| 0x004c80a0 | CD3DExecuteBufferInspector_TransformVertex |
| 0x004c8c20 | UnitFile_LoadMaterial |
| 0x004ca100 | Texture_Create8BitAssetFromFile |
| 0x004ce3b0 | Modelmgr_AddRecord |
| 0x004ceff0 | Modelmgr_BuildCacheName |
| 0x004cfa50 | Modelmgr_ReadFixedVertices |
| 0x004cfe60 | Modelmgr_BuildGrayPalette |
| 0x004d0dd0 | CModelInstance_RenderHierarchical |
| 0x004d1ab0 | CFortressShadowRenderer_InitAndBuildExecuteBuffer |
| 0x004d1f60 | ProjectShadowVerticesToTerrain |
| 0x004d2650 | EmitShadowVertices |
| 0x004d3ea0 | Render_SetProjectionMatrixFromFrustum |
| 0x004d59f0 | CRainWeatherSystem_Ctor |
| 0x004d6340 | CRainWeatherSystem_InitializeParticles |
| 0x004d6a00 | CSkyAndHorizonRenderer_InitializeClearAndFogColors |
| 0x004d70c0 | CSkyAndHorizonRenderer_RenderSkyAndHorizonFill |
| 0x004d7620 | CSnowWeatherSystem_Ctor |
| 0x004d7de0 | CSnowWeatherSystem_RespawnSnowParticle |
| 0x004d82c0 | SetActiveWeatherSystem |
| 0x004d9160 | SceneVis_CullFrustumAndCollect |
| 0x004db1d0 | CTerrainMeshNormalBuilder_ComputeSmoothVertexNormals |
| 0x004e6410 | Input_ProcessGroupAndCheatHotkeys |
| 0x004f5b10 | CFortYardScreen_InitBackgroundSurfaceAndState |
| 0x004f5e60 | CFortYardScreen_ProcessInputAndActions |
| 0x004f75e0 | CFortYardScreen_RenderHUDAndResourceMeters |
| 0x004f85f0 | CFortYardScreen_ConfirmDecreaseTechLevelCallback |
| 0x004f9580 | CEncyclopediaScreen_InitTransitionAndCategoryTab |
| 0x004f97a0 | CEncyclopediaScreen_StepOpenTransition |
| 0x004fb790 | CChronicleScreen_InitMissionPage |
| 0x004fbaf0 | CChronicleScreen_StepOpenTransition |
| 0x004fbed0 | CChronicleScreen_RenderPageContent |
| 0x00501300 | BlendImageFeatherEdgesOntoSurface |
| 0x00501750 | TintSurfaceRectWithFeather |
| 0x00502f80 | SpriteSheet_Load3 |
| 0x00503280 | SpriteSheet_Load4 |
| 0x00504270 | CFogOfWarSpanMap_SerializeToNormalizedSpans |
| 0x00505d00 | CFileDialogScreen_InitTransitionAndFileList |
| 0x00506130 | CFileDialogScreen_StepOpenTransition |
| 0x0050b800 | CSubMenuPopup_DimScreenAndInitTransition |
| 0x0050bad0 | CSubMenuPopup_StepOpenTransition |
| 0x0050c510 | CTacticalMapScreen_InitializeAssetsAndLayout |
| 0x0050cae0 | CTacticalMapScreen_LoadWorldMapBackground |
| 0x0050ce20 | CTacticalMapScreen_UpdateAndRenderInGameMap |
| 0x0050d7b0 | CTacticalMapScreen_UpdateAndRenderMissionBriefing |
| 0x0050db40 | CTacticalMapScreen_DrawFortressDirectionIndicator |
| 0x0050f430 | CTacticalMapScreen_StepBriefingOpenTransition |
| 0x005110a0 | CMultiplayerSetupScreen_InitializeControlsAndPlayers |
| 0x00511970 | CMultiplayerSetupScreen_StepOpenTransition |

## Self-tested, mode-dependent (43): pass in both modes

0x004030e0 CNetEntityProxy_ExecutePacket, 0x00406ad0 CNetTransformHistory_PushSample, 0x00406b80 CGameEntity_TraverseTransformBSTInOrder, 0x00409100 NetRecv_EnergyTransfer_11, 0x0044dc90 Comp_InitBehavior_LinearRamp, 0x004631b0 Polygon2D_RemoveColinearVertices, 0x00466670 Proj_OnFortressDestroyed, 0x00468c70 Proj_AcquireTargetHex, 0x004692e0 Proj_FindNearestEnemyFortress, 0x00469b10 Proj_AdvanceAnimChannel, 0x0046e500 Fortress_TransformLocalPointToWorld, 0x00470ad0 Beam_AddBeam, 0x00472ab0 Wireframe3D_AddPolarArcSector, 0x004a4570 Explore_UpdateWorldRayPickAndHoverState, 0x004a4870 CFortress_CheckComponentWeaponRangeRingHover, 0x004a4c00 CFortress_PickHexAndComponentAtWorldPos, 0x004a6cd0 CMatrix4x4_ProjectPointToScreen, 0x004a6e30 CMatrix4x4_TransformPoint3D, 0x004a6fe0 HexGrid_AxialHexToLocalPos, 0x004ad9f0 FastMath_Tan, 0x004ada30 FastMath_Cos, 0x004bd320 CFortress_ComputeAIApproachVectorToPoint, 0x004bdf40 CFortress_ClampAllComponentEnergyToMax, 0x004bed60 CFortress_SerializeToSaveRecord, 0x004d1590 SModelSubNode_EvaluateKeyframeAnimation, 0x004d1ba0 ShadowRenderer_ComputeBoundaryRays, 0x004d1c20 ClipRayToFortressPolygon, 0x004d2fe0 Mat4_MulDiagScale, 0x004d3bb0 Mat4_FromAxisAngle, 0x004d46c0 CLODThresholdTable_Ctor, 0x004d4720 CLODThresholdTable_InitThresholds, 0x004d4e70 CFogTableManager_RebuildFogTable, 0x004d61a0 CRainWeatherSystem_ComputeWindVelocityVector, 0x004d61f0 CRainWeatherSystem_IntegrateParticlePosition, 0x004d6230 CRainWeatherSystem_AssignSoftwarePaletteColorByDepth, 0x004d6290 CRainWeatherSystem_GetDepthColorBucketIndex, 0x004daa60 Vec3_Scale, 0x004daa90 Vec3_MultiplyAdd, 0x004e6950 CursorMgr_UpdateDemoPlaybackCursor, 0x004f84e0 CFortYardScreen_RecalculateResourceAllocations, 0x00504340 CFogOfWarSpanMap_DeserializeFromNormalizedSpans, 0x0050daa0 CTacticalMapScreen_WorldToMapPixelCoords, 0x0051ad30 CGameStatsScreen_CalculateAccuracyAndTotalScores

## Non-hook helpers, mode-dependent (105)

FakeTerrainObj_GetHeight, Hook_Cam2_Update, Hook_CamChase_UpdateFrame, Polygon_WindingNeedsReverse, Res_ProjPrep, ViewTrace_OnView, ZN12_GLOBAL__N_1L15SoundAccumulateEP12SoundManageridd, ZN12_GLOBAL__N_1L17SoundCreateBufferEP12SoundManagerP11SoundObject, ZN12_GLOBAL__N_1L18SoundSetChannelPosEP12SoundManagerifffi, ZN12_GLOBAL__N_1L23MenuEngine_OpenMenuPageEPNS_10MenuEngineE, ZN12_GLOBAL__N_1L30MenuEngine_AnimateMenuIrisOpenEPNS_10MenuEngineE.part.0, ZN12_GLOBAL__N_1L31MenuEngine_StepSlidingDoorsOpenEPNS_10MenuEngineE, ZN12_GLOBAL__N_1L32CFileDialogOverwriteConfirm_InitEPNS_27CFileDialogOverwriteConfirmE, ZN12_GLOBAL__N_1L32MenuEngine_StepSlidingDoorsCloseEPNS_10MenuEngineE, ZN12_GLOBAL__N_1L41CMainMenuBackground_RenderScrollingCloudsEPvS0_, ZN12_GLOBAL__N_1L42CFileDialogOverwriteConfirm_StepTransitionEPNS_27CFileDialogOverwriteConfirmE, ZN7Options4LoadEPKc, re_st_body_104, re_st_body_107, re_st_body_1084, re_st_body_110, re_st_body_113, re_st_body_115, re_st_body_13, re_st_body_131, re_st_body_1358, re_st_body_142, re_st_body_147, re_st_body_149, re_st_body_167, re_st_body_169, re_st_body_172, re_st_body_179, re_st_body_1850, re_st_body_186, re_st_body_1919, re_st_body_1948, re_st_body_199, re_st_body_206, re_st_body_2062, re_st_body_211, re_st_body_215, re_st_body_218, re_st_body_235, re_st_body_251, re_st_body_26, re_st_body_266, re_st_body_286, re_st_body_3038, re_st_body_308, re_st_body_318, re_st_body_34, re_st_body_351, re_st_body_359, re_st_body_361, re_st_body_375, re_st_body_3809, re_st_body_409, re_st_body_410, re_st_body_4354, re_st_body_439, re_st_body_44, re_st_body_444, re_st_body_4515, re_st_body_4708, re_st_body_4729, re_st_body_4883, re_st_body_494, re_st_body_5286, re_st_body_5353, re_st_body_5408, re_st_body_5455, re_st_body_555, re_st_body_5568, re_st_body_5627, re_st_body_568, re_st_body_5735, re_st_body_5789, re_st_body_5824, re_st_body_5847, re_st_body_5866, re_st_body_5887, re_st_body_5905, re_st_body_5969, re_st_body_6040, re_st_body_609, re_st_body_619, re_st_body_65, re_st_body_709, re_st_body_71, re_st_body_710, re_st_body_75, re_st_body_753, re_st_body_771, re_st_body_78, re_st_body_84, re_st_body_924, re_st_body_962, re_st_body_985, st_ai_f, st_seedUnitTable, st_seed_hexglobals, st_vdn_val, st_we_objects, st_world_draw_float
