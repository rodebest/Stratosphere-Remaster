# Widescreen spec (opt-in, `STRAT_WIDESCREEN=WxH`, default off = stock)

Static analysis of strat.exe v1.00 (base 0x400000) plus measured 640x480 view_trace values.
Items marked (UNVERIFIED) need a runtime check. Builds on docs/widescreen_research.md.

## 0. Findings that shape the design

1. **The stock image is anisotropic and the engine does not compensate.** With clip rect (-1,1,2,2),
   M[0]=D0=2, M[5]=-D1=2 and viewport 510x368, horizontal px/unit : vertical px/unit = 510/368 = 1.386.
   Nothing rescales it: the engine's own world->screen routine `0x4a6cd0` (ECX = 4x4 matrix, EDX = point,
   stack = viewport copy 0x5b71d8; x = clipX/w*(vpW/2) + vpW/2 + vpX, y likewise, divided by [0x5587dc]=1.0)
   uses only the combined matrix and the D3DVIEWPORT2 copy. The combined matrix `0x5b7598` = view(0x558e08) x
   proj(0x558dc8), multiplied (`CALL 0x427560`) immediately after the builder at `0x450efd..0x450f36`
   (FUN_00450800) and `0x4af50c..0x4af518` (FUN_004ae220). So every engine projection (11 callers of 0x4a6cd0:
   0x43c480, 0x445190, 0x445230, 0x44f870, 0x454c50, 0x454f40, 0x455180, 0x472d90 ...) follows M[0] automatically.
2. Stock 1024 layout view = 894x656 (ratio 1.363) vs 1.386 at 640: the authors accepted a 1.7% drift.
   Hence the "stock-equivalent" aspect depends on the screen height only (see 3.2).
3. Picking `0x4af9c0`: normalises the mouse against the view rect (0x5b6d50..5c), subtracts E (0x5bde68/6c), multiplies by
   A (`[0x5bde40]`), then `FDIV [0x5bde5c]` (0x4afbfb) and `FDIV [0x5bde58]` (0x4afc03). It reads the *globals*, so if the
   global 0x5bde58 itself holds the scaled value, picking, the builder (EDX=0x5bde58) and 0x4a6cd0 all agree. Do NOT
   scale only a copy inside the builder wrapper.
4. `maxA/maxB` (0x589a2c/30) are NOT frustum values: `0x4a7437..0x4a7485` computes the max of the float at the start of each
   0x268-byte record (0x576b7c..0x589aac) times 1.05 / 1.10 (0x53cff8/fc). Consumers (`0x4af760/76d`, FUN_004af6f0) compare a
   sqrt(dx^2+dy^2) between two objects = group/proximity distance. Aspect independent: leave alone.
5. Engine-side frustum data: FUN_004ae220 builds a block at 0x5e15c8..0x5e161c (`0x4af45d..0x4af4fd`, also 0x450f02..0x450f30) from
   A/B/C (0x5bde40/3c/38) only, never from D0 (0x5bde58 readers are only 0x4afc03 and the three builder call sites). So it is
   independent of our D0 change; whether it clips horizontally tighter than a 38-46 degree half-FOV is (UNVERIFIED). Test in stage 5.
6. Vertical-only readers of D1 (0x450d28, 0x4af274: horizon y into 0x5b8724) need no change.
7. E (0x5bde68/6c, NDC view shift, clamped +-1.5) is aspect independent.

## 1. Display mode

### 1.1 Parse
New module `src/game/widescreen.cpp`: read env `STRAT_WIDESCREEN` once ("1920x1080", also accept "1920X1080"). Valid: 1024<=W<=3840, 600<=H<=2160, W>=H*4/3 not required
(allow 4:3 too, then k=1 and output equals the stock layout path). Invalid => log and stay stock. bpp is always 16.

### 1.2 DD_FindDisplayMode (0x420730, src/game/ddraw_display.cpp)
* `is_supported_mode(w,h,bpp)`: additionally `|| (ws::active() && w==ws::W && h==ws::H)`, still `bpp==8||bpp==16`.
* The enumeration callback then keeps the mode if the driver reports it; the existing "add anyway" path
  (`if is_supported_mode(width,height,bpp) add_mode(...)`) already adds it when only 32 bpp is reported. Table cap is 16 entries
  (kMaxModes); the custom mode must be added AFTER enumeration (already so) and the 640x480 fallback stays.
* Sorting/selection unchanged; the selected index (0x5fe250) feeds `0x426302`/`0x426d12` which copy `{w,h}` from the table into 0x5b75e0/0x5b7834.
* `DD_SetDisplayMode` (0x4217f0) needs no change (ddraw/DDrawCompat decides). DDrawCompat accepting arbitrary 16 bpp WxH: (UNVERIFIED).

### 1.3 Lookup 0x428c00 (`__fastcall(ECX=int* out, EDX=format mask)` + 3 stack args w,h,bpp, RET 0xc)
Generic linear search of the table at 0x5fe254 (entries 16 B) for exact w/h/bpp (`0x428c7d..0x428c90`), remembers 640x480x16 as a fallback (`0x428c66..0x428c7b`), returns -100 if absent. **No change** once the mode is in the table. Do not hook it.

### 1.4 Option switch 0x4f45cf (inside FUN_004f43a0, `thiscall ECX=config 0x5ef048`, plain RET, 6 callers: 0x42447b, 0x4260bc, 0x426af8, 0x4e7a90, 0x4e7fdf, 0x4e8e6c)
Do not patch the jump table. **RE_WRAP 0x4f43a0**, prologue 7 bytes (`SUB ESP,0xc; PUSH EBX; PUSH EBP; MOV EBP,ECX`), `void __fastcall W(void* ecx)` calling the trampoline, then if active:
```
[0x5749a8]=W; [0x5749ac]=H; [0x5749b0]=16;
[0x544ea0]=1; [0x544ea4]=1;   // no pixel doubling
[0x574b7c]=0;                 // no separate low-res target
[0x574b78]=0; [0x574b74]=0;   // as case 0x140 at 0x4f46ac..0x4f46b8
```
This covers startup (0x42447b, followed by `0x424503/0x424521/0x424527` copying to 0x5b75e0/0x5b7834 and `0x424500` region) and all in-game applies.
Written by the game itself, do not write: 0x5b75e0/0x5b7834 (from 0x5749a8 at 0x424503 and from the mode table at 0x426302/0x426d12), 0x574a90/94 (GetSurfaceDesc), 0x5fe378/37c, 0x5fe354..60 (DD_SetDisplayMode), 0x5fe24c..254 (mode table).
Config index 5+ not needed. The Options screen still shows its own list; if the user changes the resolution option while the env is set, the wrap re-forces WxH (document).

### 1.5 Menus / FMV
The front-end block `0x50a1b3..0x50a3b5` and FMV (`0x425f89`, `0x50b1fe`) switch to 640x480x16 and hard-write 0x5b75e0=640/0x5b7834=480 (`0x50a3ae/0x50a3b5`); `0x425100` with EDX!=0 fills a hard-coded 640x480x16 init struct. Leave them (menus run in a real 640x480 mode); the mission start goes through 0x4f43a0 again and re-applies WxH. Verify that mission start re-inits via `0x4260bc`/`0x4262b5` (`FUN_00425180`) and that `[0x5fe354]` returns to WxH.

## 2. HUD layout

### 2.1 Selector 0x477b80
`__fastcall(ECX=width)`; a compare chain {0x280,0x140,0x320,0x400} writing four pointers: `0x5b6e10 L` (0x118 B), `0x5b1a8c B` (0x9a0 B), `0x5b1a5c A` (0x1b90 B), `0x5b1a50 C` (0x888 B); unknown width = no-op. Callers `0x42634f`, `0x426d42` (ECX=[0x5749a8]).
`RE_REPLACE(0x477b80, Layout_Select, ...)`: for the four stock widths copy the original behaviour (pointers per research 3.1 table); otherwise if ws active and ECX==ws::W, set B=0x54ca20, C=0x555cd0 (1024 tables; C identical everywhere, B differs only at 1024 and holds 1024 art metadata), A=generated copy, L=generated copy.

### 2.2 Struct L (0x118 B), verified by diffing 640/800/1024 (ints unless noted)
| Off | Meaning (640/800/1024) | Rule |
|---|---|---|
| 0x00,0x04 | W,H | = W,H |
| 0x1c,0x24,0x2c | bottom-bar item x: 256/336/448 (W/2-64) | +dW/2 (centred) |
| 0x20,0x28,0x30,0x38 | bottom-bar item y (H-66...) | +dH |
| 0x34 | x 159/241/353 | +dW/2 (1024 value) |
| 0x48,0x50,0x84,0x8c | right panel x (W-124,W-124,W-64,W-128) | +dW |
| 0x68 (packed int16 lo=x W-12, hi=y 141), 0x6c (lo=y H-143, hi=113) | packed rects | lo word +dW (0x68), lo word +dH (0x6c) |
| 0xc0,0xc4,0xc8,0xcc | HUD insets L,T,R,B = 2,18,128,94 | constant (absolute) |
| 0xd0..0xdc | radar: x offset from right 104, y 5, w 80, h 60 | constant (right-anchored by code: x=[0x574a94]-104) |
| int16 0xec,0xee,0xf0 | W-116, W-90, W-64 | +dW |
| int16 0x106,0x108 | 256/320 (W/2-64, ...) | +dW/2 |
| int16 0x10e,0x110,0x112,0x114 | H-130 style (350/466/634...) | +dH, base = 1024 value |
| int16 0xfa..0x104 | button grid / box sizes 52,142,110,160,300,380 | saturating: take the 1024 value |
| everything else | constant | copy |
**Generic generation rule (use for L as int16 array, and for A as int16 array of 0x1b90 B):** for each int16 element i with values v800, v1024:
`d=v1024-v800`; d==0 -> copy; d==224 -> v1024+(W-1024); d==168 -> v1024+(H-768); d==112 -> v1024+(W-1024)/2; d==84 -> v1024+(H-768)/2; other -> v1024 (saturating). Measured on A: 3199 const, 58 dW, 131 dH, 121 dW/2, 10 "const between 800 and 1024 but different at 640", 9 irregular (offsets 0x137e,0x139a,0x18c0,0x18d4,0x18d8,0x18dc,0x18f8,0x1910,0x1914: all steps of +-56 or +36, saturating), irregular 0x18c,0x1c4,0x1e0 (0 -> 128 at 800 and 1024: use 128), 0x1398,0x1832,0x1836,0x184a,0x184e,0x18b8 (copy v1024). Do the same on L treating the dword region (0x00..0xdc) as int32 pairs of int16? **No**: L's dwords are classified as dwords (table above, d on 800->1024: 112/84/224/168), the int16 tail 0xe0..0x116 as int16. Packed dwords 0x68/0x6c are handled per halfword with the same rule.
Since 800 and 1024 are both 4:3, W and H deltas are collinear; the classes are told apart by magnitude only (224 vs 168), which is unambiguous for all measured entries.
Generate once at startup into static buffers (`uint8_t L[0x118], A[0x1b90]`), then patch L[0]=W, L[4]=H. Source tables read from 0x556e68/0x556d50 and 0x5527a8/0x550c18 in the running image.
For H<768 (e.g. 1280x720) dH is negative: bottom anchors still correct; saturating box sizes may be too tall - clamp every y-type result to >=0 and check visually.

### 2.3 Art wider than authored
Panel art is fixed (1024-wide authored; right panel 128 px, bottom panel 94 px, top bar 18 px). With the rule above the right panel is anchored at W-128, centred items are shifted by (W-1024)/2, but strips between them are not drawn (their extent is fixed by the A rects). Plan:
1. Stage 6 first measures with a trace on `0x46f0d0` (dest rects, once per frame) which blits form the top bar and bottom bar at 1024.
2. Fill: after the HUD is drawn each frame (hook the present, string 0x542d10 site, or wrap the HUD draw), Blt a 1-pixel-wide source column (DDraw `Blt` with src rect {x,y0,x+1,y1} onto dest {x+1..gapEnd}) from the back buffer onto itself for the top bar (y 0..18) and bottom bar (y H-94..H) gaps. Preferred over centring, because the bottom bar contains the centred button cluster (dW/2 rule) and stays centred. Cap W at 2560 initially.
3. Optional later: tile instead of stretch.

## 3. 3D view and Hor+

### 3.1 Viewport
Produced unchanged by 0x48ca40 (`w=(surfW-L-R)*aspX[sel]`, `h=(surfH-T-B)*aspY[sel]`, centred). Example 1920x1080: 1790x968 at (2,18), sel 0, ratio 1.849. 2560x1080: 2430x968. Use `0x574a94/0x574a90` = surface W/H. HUD hidden (`0x48cad4`): insets 0, full surface.

### 3.2 Lens
Define (read vp = D3DVIEWPORT2 at 0x5b71a8: X 0x5b71ac, Y 0x5b71b0, W 0x5b71b4, H 0x5b71b8):
```
hudShown = !(vp.X==0 && vp.Y==0 && vp.W==surfW)
iLR = hudShown ? L[0xc0]+L[0xc8] : 0            // 130
W0  = round(surfH*4/3)                          // width of the stock 4:3 mode at this height
vw0 = vp.W * (W0 - iLR) / (surfW - iLR)         // stock-equivalent view width, same view-size factor
Rref = vw0 / vp.H                               // 510/368 at 640x480, 894/656 at 1024x768
k   = min(1.0, Rref * vp.H / vp.W)  = min(1, vw0/vp.W)
D0' = stockD0 * k      (stockD0 = float at 0x589a68, = 2.0 measured)
```
So at 4:3 k=1 (bit-identical to stock), vertical scale and vertical FOV unchanged (Hor+), horizontal px/unit and aspect ratio of the image preserved, extra width only reveals more world. 1920x1080 hud: k = 0.7318 (D0'=1.4636), horizontal half-FOV tan 0.6 -> 0.82 (31 -> 39.4 deg), 21:9 (2560x1080): k=0.5934.
D1 (0x5bde5c), E (0x5bde68/6c), A/B/C unchanged.

### 3.3 Where to patch
**RE_WRAP 0x4d3ea0** (builder, `__fastcall(ECX=E ptr, EDX=D ptr)`, 3 float stack args, RET 0xc, prologue 7 bytes `MOV EAX,[EDX]; PUSH 0x558dc8`). In the wrapper, before calling the trampoline: `if active: *(float*)0x5bde58 = *(float*)0x589a68 * k;` The wrapper must forward the 3 stack floats and ret 0xc (use a naked asm stub or `__fastcall(void*,void*,float,float,float)` with callee-pop - the signature does exactly that for fastcall: callee cleans 12 bytes). Rationale: runs at every camera update (0x450eda, 0x47b0fe/0x47b157, 0x4af3fe), after 0x48ca40 has set the viewport, so view-size changes, HUD toggle and level load are covered with at most a one-frame lag; no extra hook on 0x4a73ee or 0x48ca40 is needed. Because the global is rewritten (not a local copy), picking 0x4af9c0 divides by the same scaled D0. Edge: `0x589a68` is only read (single reader 0x4a73dd), so reading it each call is safe; if it is 0 (pre-level) skip.

### 3.4 Culling / picking checklist
* maxA/maxB: no change (finding 4).
* Frustum block 0x5e15c8..0x5e161c: independent of D0; test (stage 5). If objects/terrain pop at the edges, widen by scaling the two side-plane values written at `0x4af45d..0x4af486` (post-hook FUN_004ae220 not recommended; first try raising near-distance culling) - (UNVERIFIED).
* Picking 0x4af9c0: consistent by construction; test by clicking units near both view edges.
* View rect globals 0x5b6d50..5c / 0x5b3a80..8c follow the viewport.

## 4. Mouse and hard-coded 640/480

`0x4e7130` (cursor clamp) reads 0x5b75e0/0x5b7834 (`0x4e715b`, `0x4e716b`, sprite rect `0x4e7233`, `0x4e7293`): no change. ClipCursor rect 0x5b9e60 built at `0x4ab9bf..0x4ab9e5` and `0x50a525..0x50a537` from the same words: no change.

| Site | Class |
|---|---|
| 0x4f45df/07/29/3f/55 (cfg switch) | handled by 0x4f43a0 wrap (must) |
| 0x4242e8, 0x424381, 0x424497 (WinMain defaults/windowed) | OK: overridden by wrap (0x424497 path only when `[0x5b75dc]` windowed switch: cosmetic, windowed mode unsupported) |
| 0x420826 (enum filter), 0x428c66 | must-fix 0x420826 (via is_supported_mode); 0x428c66 fallback only |
| 0x424ca5 (FUN_00424970 DD init struct 640x480x16), 0x42510a (`0x425100` EDX!=0) | menu path: leave |
| 0x41b0c7 lobby exit SetDisplayMode(640,480,16) | leave (menu) but test lobby->mission |
| 0x50a1d9..0x50a3b5 forced 640 block | leave |
| FMV 0x425f89, 0x50b1fe, 0x50b670 | leave (640x480 window) |
| 0x4ff160 (width<640 gate), 0x4ff327 | cosmetic |
| ~40 `CMP [0x5b75e0],0x280` sprite/font gates (0x4e937a..0x508a0f) | OK: W>=640 selects full-res set |
| `CMP [0x5b7834],0xf0` (0x4fcb4d, 0x4fcef8, 0x504ff3) | OK |
| 0x4f0394.., 0x4f37e9.. menu text centring | already generic |
| 0x27f hits, `[reg+0x280]`, 0x471693..0x471d54 | false positives, never patch |
| Radar viewport (0x48cf80): x = [0x574a94]-104 | OK, right-anchored automatically |
| Minimap/other layout-relative rects in A | generated |
| Software 2D tables sized by [0x574a90]*4 (0x470d24/2f) | OK, scale with H |
Hard 640x480 that matter in-mission: none beyond the above (research 1.3).

## 5. Staged plan (each independently testable; all logged with `re_log`; verify using `STRAT_RE_TRACE_VIEW=1`)

**Stage 1 - native 1024x768 with stock tables (lowest risk).** Add `widescreen.cpp` with env parse; extend `is_supported_mode`; RE_WRAP 0x4f43a0 as 1.4 with W,H=1024x768 only (reject others for this stage). Expect: log `display modes: ... selected 1024x768x16`; HUD identical to option index 4; `view:` shows surf=1024/768, hudInsets 2/18/128/94, D3DVIEWPORT2 X=2 Y=18 W=894 H=656, `proj:` M[0]=2 M[5]=2. Mouse reaches (1023,767); picking OK. Compare screenshot against config index 4.

**Stage 2 - arbitrary size, borrowed layout.** Accept any WxH; RE_REPLACE 0x477b80 selecting the 1024 tables unchanged for the new width (copy L, patch L[0]/L[4] only, in a static buffer). Expect: mission loads at 1920x1080, `view:` W=1790 H=968, HUD panels mis-placed (acceptable), no crash, mouse clamped to 1919x1079 (log 0x5b75e0). Verifies display plumbing, 0x426302 re-init after menu and in-game option change.

**Stage 3 - generated layout.** Implement the 2.2 rule for L and A. Add a startup self-test: generate for W=800/H=600 and for 1024x768 and memcmp against the stock tables (must be identical; also 640 modulo the "800-only" entries). Expect: right panel at x=W-128, bottom items centred, radar at W-104, buttons clickable. Check `L[0xc0..0xdc]` unchanged in log.

**Stage 4 - Hor+ FOV.** RE_WRAP 0x4d3ea0 as 3.3 (log `ws: k=.. D0=..` once per change). Expect at 1920x1080: `proj:` M[0]=1.4636, M[5]=2, `lens:` hscale[0x5bde58]=1.4636 while src 0x589a68 stays 2.0; units keep size/shape as at 1440x1080 stock-equivalent; wider world visible. At 1024x768 with env: M[0]=2.0 exactly.

**Stage 5 - culling/picking validation.** No new hooks; run test checklist: click units at far left/right of the view, drag-select across width, check object/terrain pop-in at the edges, 21:9. If pop-in: investigate block 0x5e15c8.. (3.4).

**Stage 6 - HUD fillers.** Trace 0x46f0d0 dest rects at 1024, then implement the edge-column stretch fill for top/bottom bars after HUD draw. Verify no seams at 1920/2560.

**Stage 7 (optional)** full-size menus (NOP compare `0x50a1e0..0x50a1fc`), FMV upscale.

## 6. Risks
1. **Biggest: the generated A table and fixed-width HUD art** (hundreds of rects, irregular saturating entries, unknown extent of top/bottom bar blits beyond 1024): wrong/overlapping panels or gaps are likely and need visual iteration.
2. Engine-side frustum/visibility (block 0x5e15c8..) may clip horizontally earlier than the widened D3D frustum (UNVERIFIED).
3. DDrawCompat accepting arbitrary 16 bpp modes and the mode-table cap of 16.
4. Mission start/menu mode round-trips must re-apply WxH via the 0x4f43a0 wrap on all six call sites.

## Stage 1 implemented (STRAT_RES)
Opt-in env `STRAT_RES=WxH`, W x H in {640x480, 800x600, 1024x768} (others ignored with a log line). `src/game/resolution.cpp`
RE_WRAPs 0x4f43a0 (7-byte prologue verified), calls the original, then writes 0x5749a8/ac=W,H, 0x544ea0/a4=1, 0x574b7c=0
(0x5749b0, 0x574b74/78 left to the game; cases 0-4 do not write them). `ddraw_display.cpp::is_supported_mode` also accepts the forced mode
(already in the stock list, so effectively a no-op safeguard). 0x477b80 already selects the HUD tables for these widths. Menus/FMV unchanged.
Test: `set STRAT_RES=1024x768`, start a mission; log shows `STRAT_RES: forcing 1024x768` and `selected 1024x768x16`; return to menu
is 640x480. Unverified at runtime: mission<->menu mode round trip.

## Stages 2+4 implemented (STRAT_RES)
`STRAT_RES=WxH` now also accepts any W,H >= 1024x768 (max 4096; heights < 768 rejected). `ddraw_display.cpp::is_supported_mode` accepts the forced
mode at 8/16 bpp and `DD_FindDisplayMode` adds it to the table even if the driver does not report it.
**Stage 2:** `resolution.cpp` RE_REPLACEs 0x477b80 (`Res_LayoutSelect`): stock widths run the original compare chain exactly; for forced
W>=1024,H>=768 (not 1024x768) B=0x54ca20, C=0x555cd0 (game tables) and A/L are PATCHED COPIES in static buffers generated per int16 element from the game's
800/1024 tables (d=v1024-v800: 0 copy, 224 -> +dW, 168 -> +dH, 112 -> +dW/2, 84 -> +dH/2, else v1024); L[0]=W, L[4]=H. Game tables never written. Log `layout: WxH uses patched 1024 tables`.
**Stage 4:** `resolution.cpp` now owns the RE_WRAPs of 0x48ca40 and 0x4d3ea0 (moved from `view_trace.cpp`, which exports `ViewTrace_OnView/OnProj`, active with
STRAT_RE_TRACE_VIEW=1); the old ad-hoc Hor+ code in the 0x4a7040 trace wrapper was removed. `k = min(1, (510/368)/(vpW/vpH))` with vp = D3DVIEWPORT2 W/H (0x5b71b4/b8);
`[0x5bde58] = [0x589a68]*k`, applied after 0x48ca40 and before 0x4d3ea0's original, only for forced non-stock sizes (stock sizes untouched). Picking 0x4afbfb/03 divides by 0x5bde5c and 0x5bde58, so it stays consistent. Log `ws: k=.. D0=.. view=WxH` on change.
Test: `STRAT_RES=1920x1080` -> `view: D3DVIEWPORT2 ... W=1790 H=968`, `ws: k=0.74953 D0=1.49906 view=1790x968`, M[0]~1.499, M[5]=2.

## Stage 2 crash analysis (STRAT_RES=1920x1080, AV at 0x46f08e)

**Crash site.** 0x46f08e is the opaque (flag==0) inner loop of the 16-bit software sprite blitter at 0x46ef60
(`__stdcall`-ish: ECX=dest x, EDX=dest y, stack: sprite descriptor*, clip rect*, transparency flag; `RET 0xc`).
The colour-keyed variant of the same loop is 0x46f05f. It is installed in the function pointer 0x5b3a4c (0x471376;
8-bit twin 0x46ee20) and called indirectly (`CALL [0x5b3a4c]`, ~40 sites, e.g. 0x479d11.. HUD panel drawing).
It reads descriptor +4/+6 (srcX/srcY), +8/+0xa (w/h), +0xc/+0xe (hotspot), +0x10 -> art surface info (+0 pitch,
+0x18 row-pointer table). It clips the DEST rect against the clip rect (default 0x5b3f98 = screen size), but
never checks the SOURCE: it copies w x h pixels starting at (srcX,srcY) of the art.

**Layout table A (0x5527a8 / 0x550c18) is an array of 252 sprite descriptors, 0x1c bytes (14 int16) each**:
`{x, y, srcX, srcY, w, h, hotX, hotY, ptr10(32), ptr14(32), id18/id19, pad}`. The loader 0x470750 fills the
pointers at +0x10/+0x14 into whatever table 0x5b1a5c points at (so it fills our copy; called later from 0x4ab9a6).

**Root cause.** The generation rule treated every int16 as a position. Diffing 800 vs 1024 shows that in A the
`d` values hit sizes: entry 178 (0x1378) and 179 (0x1394) w=300 (800: 188, d=112), entry 222 (0x1848) h=275
(800: 107, d=168). The rule turned them into 300+448=748 wide and 275+312=587 high source rects, reading far past
the art (and a row table of fixed length) -> AV. Entry 229 x=800 (d=168) was also shifted by dH instead of dW/2.

**Fix.** For A, only idx 0 (dest x: d224 -> +dW, d112 -> +dW/2, d168 -> +dW/2 since entry 229 sits next to the
centred entry 228, else fixed) and idx 1 (dest y: d168 -> +dH) change. srcX/srcY/w/h/hotspot/pointers/ids stay
exactly as the 1024 art. L keeps the old generic rule (it is not a descriptor table). Consequence: the top bar
halves (178/179, 300 wide) and other 1024 panels keep authored size; gaps appear where the screen is wider.
Also replaced the type-punned writes of g_L[0..3] with memcpy (no strict-aliasing warnings).

**Not done / open.** No RE_WRAP clip safety net: the blitter has no source-bounds info and its prologue
(`SUB ESP,0xc` + stack args) was not wrapped. If a crash persists, check other descriptor users of B/C (still the
unmodified 1024 tables) and any direct reads of L entries used as extents.
