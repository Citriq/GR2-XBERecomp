# Ghost Recon 2 (Xbox) - port handoff

Running record of the port: what's known, fixes and why, open issues. Keep it current.

## Game files
- `..\..\Game\`: the user's extracted disc (extract-xiso), plus the original ISO and `extract-xiso.exe`. Never edit.
  `build.bat` links it here as `assets` (a junction) on the first run.
- Root: `default.xbe` (6,074,368 bytes), `update.xbe`, `dashupdate.xbe`, `StonewallXboxDownloader.xbe`; data folders
  `actor briefings character cubicmaps dvdextras effects equip globs kits map mapobjects media mission model motion
  rankings refmaps RendererData script shell sound textures vehicles video weapons`.

## What's known about default.xbe
- Title ID 0x55530005, "Ghost Recon 2" (USA, Europe, En/Fr/De/Es/It).
- **All XDK libraries are build 5849**: XAPILIB, XBOXKRNL, LIBCPMT, LIBCMT, D3D8, D3DX8, XGRAPHC, XVOICE, XONLINES,
  UIX, XMV, DSOUND, VOICMAIL, XVOCREC. Same set as AARoaS minus XACTENG (no XACT: plain DirectSound).
  `sdk\xdk\5849\signatures.toml` exists, so `xbe_symbols` should write the config.
- `StonewallXboxDownloader.xbe`: likely the Live content downloader; not needed for single player.

## Project
- `games\GhostRecon2`: exe/dll `GhostRecon2`, log prefix `gr2`, CMake project `ghostrecon2`.
- `build.bat`: added the `..\..\Game` junction step the template was missing (AARoaS had it).

## xbe_symbols (first build, 2026-11-18)
- Found 183 of 243 functions, 12 of 12 data. 8 DirectSound functions found by .XTLID; `D3DDevice_Swap` by
  constants at 0x42AEC0.
- 60 left at 0 (trap if called). Expected harmless: Bink* (GR2 plays `.xmv` movies, no Bink), sockets
  (`accept listen recv send getsockname getsockopt WSARecvFrom`, Live/System Link only).
- **Likely real gaps** (AARoaS had these at non-zero addresses on the same XDK): `D3DDevice_CreateVertexShader`,
  `D3DDevice_SetVertexShaderConstant1`, `D3DDevice_DrawVertices`, `IDirectSound_CreateSoundBuffer`,
  `crt_sin cos tan atan log log10 sqrt`. Either GR2 doesn't link them or they're inlined/variant builds; the boot log
  names any that trap. Find them in Ghidra if so.
- Full missing list: in `build_log.txt` ("missing (0, ...").
- Harmless `'vswhere.exe' is not recognized` line in the toolchain step; clang was still found.

## Status
- [x] First build: xbe_symbols wrote `config\game.toml`; full build ~4 min (128 partitions), no errors.
- [x] First boot: fatal "A problem has occurred" screen -> fixed (empty directory mask, below).
- [x] Boot gets past resource indexing, sound banks, UIX: runs 30 s+ with no crash (2026-11-18). Not yet seen by
  the user past the fix: next test is what's on screen (intro movies, title, menu).

## Diagnostics
- `run_verbose.bat`: sets `XBE_LOG=info` (new in the SDK logger, `runtime\core\log.cpp`): a release build then
  logs info/warn lines too (file opens, folder listings, `missing` files). Plain `run_game.bat` logs errors only.
- The game's own fatal error is hooked (`hooks.cpp`, 0x7C7C0) and logs its message + guest stack as
  `game fatal error N: "..."`.

## Addresses
| Address | What |
|---|---|
| 0x0001DF71 | entry |
| 0x000591A0 | boot splash: creates the 640x480 device, shows `d:\shell\art\splash.xpr` (or `splash_emea.xpr` for languages 3-6), PersistDisplay |
| 0x0007C7C0 | fatal error (level, printf fmt, ...): formats into 0x5B6F30, then 0x1DB90 -> 0x88EB0 -> 0x24D30 shows the "A problem has occurred. Please restart your Xbox" image from an XBE section, forever |
| 0x0007ACE0 | IkeUIMgr setup: loads `strings_x.res`/`game_x.res` etc. through the resource manager |
| [0x005C0A44] | resource manager (made in 0x8B2E0 via 0x107580). 0x107D30 registers extension -> folder (`res`->`d:\shell`, `xpr`->`d:\shell\art`, `mis`->`d:\mission`, ...). The index is built by listing `d:\` recursively; 0x106E80 looks a name up (binary search 0x109A80) |
| 0x0007A720 | IkeUIMgr::DoUpdate: creates UIX from `d:\media\stonewall.uix` (0x13E627) |
| 0x0013E627 | UIX create (path, language, out), singleton at [0x5D6658] |
| 0x004830F6 | XOnlineGetUsers (thunk on the XOnline object [0x5D65A0]) - hooked |
| 0x0042D5D0 / 0x42D610 | D3DDevice_SetVertexData2f / next SetVertexData variant (not named by xbe_symbols; immediate mode, handled through the scratch push buffer: the "MakeSpace from 0042D5E3/0042D623" log lines are expected) |
| 0x002D59D0 | thread start routine (sound), added to `[functions]` |

## Fixes
1. **Empty directory mask** (SDK, `runtime\kernel\files.cpp` NtQueryDirectoryFile): GR2 lists `d:\` with an
   empty mask, which means "all" on the Xbox. The runtime matched nothing, so the resource index was empty and the
   first string lookup (`strings_x.res`) hit the game's fatal error screen. Empty mask -> `*`.
2. **D: read only** (SDK, `files.cpp`): GR2 writes a debug `d:\memory.log`; the runtime created it in the user's
   `Game\` folder. The extracted game folder now behaves like the DVD: no create/write/delete/rename, opens are
   `rb`. (The stray `Game\memory.log` was moved to `_to_delete\GR2_memory.log`.)
3. **Missing function 0x2D59D0** (`config\game.toml` `[functions]`): a thread start only reached through
   CreateThread; trapped as "indirect call to unknown code".
4. **XOnlineGetUsers** (`hooks.cpp`, 0x4830F6): returns no accounts instead of XONLINE_E_NOT_INITIALIZED
   (0x80150005), which made UIX's create fail and the game crash on the null UIX object (0x13DEF8). Same as AARoaS.
5. **build.bat**: touches the DLL after each build (from AARoaS): a runtime-only change relinked only the exe, and
   the exe then saw the DLL as stale and started recompiling the game itself at launch.
6. SDK logging: `XBE_LOG` env var for release builds; folder opens and listings logged at info.

## Open issues
- **XMV movies**: AARoaS crashed on the first movie frame until `D3DDevice_UpdateOverlay` was hooked (no 5849
  signature; it writes NV2A overlay registers). GR2 links XMV and `D3DDevice_EnableOverlay` is 0 in the config.
  Expect the same: find UpdateOverlay (stdcall, 5 args) and hook it to `d3d::PresentOverlay` as AARoaS does.
- `z:\...` "missing" lines at boot are the game checking its utility-drive cache before copying from D:; normal.
- Template gaps found (fixed here, not yet in `Framework\Template` / `templates\game`): the assets junction step
  and the DLL touch in `build.bat`.

## Session 2 (2026-11-18): intros play; skipping the last one froze
- Intro movies (logoubi, logoredstorm, intro .xmv) all play: GR2 draws XMV frames itself (immediate mode), the
  UpdateOverlay worry above did not apply so far.
- **Freeze after skipping intro.xmv** (picture held, game alive): F9 thread dump showed the main thread spinning in
  0x2E36F0 at 0x2E3710: `while (stream->GetStatus() & PLAYING)` on a music stream (eax B0167FD0) the game made at
  boot and `Pause(1)`d with no packets (0x2E32BC). The runtime's Pause set the stream "on", so it reported
  PLAYING|PAUSED forever. **Fix (SDK, `runtime\xdk\dsound.cpp` SetStreamPause)**: without XACT linked, Pause(1) on
  an idle stream (no packets, never started) leaves it off. XACT titles (AARoaS) keep the old behaviour.
- SDK diagnostics added: **F9 now also dumps every guest thread's stack** (`kernel::DumpThreads`), the log says
  "Window closed ..." on a close, and HalInitiateShutdown logs with a stack.
- 0x2D4450: music track start (calls 0x2E36F0). 0x2D59D0: the sound thread.
- **Crash loading the main menu** (null read in D3D internal 0x42E020, from 0x434410's state flush): the game
  writes raw push buffer through `D3DDevice_BeginPush`, which xbe_symbols had left at 0, so the original ran the
  library's lazy state flush on the runtime's device. **Set by hand in `game.toml`**: `D3DDevice_BeginPush =
  0x42F760` (flush 0x434410, then MakeSpace count + 1), `D3DDevice_EndPush = 0x42F780` (device->push = p, ret 4).
  Same as AARoaS (its 0x3C3080/0x3C30A0). An unattended run then went 113 s without an error (menu not confirmed).

## Session 3 (2026-11-18/19): main menu reached; menu text (and the game's 2D) invisible
- ESRB, title and main menu frame show (the frame, logo, arrows and bar are the menu's shell movie, the full screen
  `h` draw). The game's own 2D (menu text in `font1.xpr` A8, the A-button label, pieces in DXT1) drew nothing.
- Ruled out with F9 detail (now in the SDK, see below): vertices and UVs sane, font texture reaches the renderer
  intact (texture dump), immediate mode decode right, alpha test right, no particle holding.
- **Cause**: UIX saves and restores D3D state around its drawing (capture 0x148081, apply 0x148214, from
  0x13EE60/0x13F48E). It reads the shaders with `D3DDevice_GetVertexShader` (0x42DA10) and
  `D3DDevice_GetPixelShader` (0x42E470), which xbe_symbols does not know: the originals read the device's own fields
  (device 0x43A1C0, +0x798 / +0x784), which the runtime does not keep. They returned stale internals; UIX then
  "restored" pixel shader 0x43AAE4 (device+0x924), and every later 2D draw used that garbage combiner.
- **Fix (SDK `runtime\xdk\d3d8.cpp`)**: `D3DDevice_GetVertexShader` / `D3DDevice_GetPixelShader` implemented,
  returning the runtime's bound handles (placeholder SYM defines like BeginPush, so older configs still build).
  **GR2 `game.toml`**: both set by hand. Untested in game yet.
- **F9 detail (SDK)**: per draw, one `draw trace:` line (shader handle, texture header/format, blend, alpha test,
  colour write, depth, cull) plus, for UP draws, the first vertices as floats and whether the texture memory holds
  data; and the vertex/pixel shader and stage 0/1 ops. Capped at 120 lines per F9.
- `dump_textures` in settings.toml (beside the exe) dumps every texture to `out\build\release\textures\dumps`
  (local only, never committed). Used once, turned off again.
- `aspect = 1` is 4:3 (the user's choice: 16:9 stretches, no widescreen hooks yet).
- Retest: **still no text**. The getters were not the cause (keep them: correct anyway). The pixel shader 0x43AAE4 is
  legitimate: `0x42E430` is **D3DDevice_SetPixelShaderProgram(def)** (builds a shader in the device at +0x924:
  {1, 0, def}, then SetPixelShader on it). The game sets it from 0x32D10 / 0x33460 with definitions built at run
  time. So the open question is the combiner program itself and how the runtime translates it. The runtime now logs
  each distinct pixel shader once (`d3d: pixel shader ... def ...`, info level: run_verbose.bat).
- Unnamed, found by hand (not yet in the config): 0x42E490 GetPixelShaderProgram(ps, def out), 0x42DFE0 and
  0x42E020 (internal pushes), 0x42D670 SetVertexDataColor, 0x42D610 SetVertexData4f, 0x42D5D0 SetVertexData2f.
- Not the alpha test either (`run_noalphatest.bat`, env `XBE_NO_ALPHATEST`: diagnostic only, kept).
- **Real cause (vertex program)**: F9 now prints the vertex program as HLSL and the non-zero constants. The UI
  (A button, arrows: EndPush inline arrays, x y z u v) and the text (immediate mode, position `(1, x, y, 1)`, colour
  in v5, UV in v9) both drew with the same program: `oPos.xy = v0.xy * c0.xy + c0.zw` + viewport (c-38/c-37). For
  the text the game had loaded c-96..c-93 with a 4x4 transform (`SetVertexShaderConstantNotInlineFast(0, .., 16)`;
  Fast registers are hardware numbering) and c0 = (1,0,0,0): it expects its own transform program.
  GR2 selects program slot 12 once through **D3DDevice_SelectVertexShaderDirect** (0x42D9B0: copies the attribute
  format into the device's direct record 0x43C738, then SelectVertexShader(0x43C739, 12)) and loads each effect's
  program into slot 12 with `0x333F0` -> LoadVertexShaderProgram(prog, 12), without selecting again. The console runs
  program memory from the selected start, so the new program takes effect; the runtime had copied the program at
  Select time and kept the 2D one.
- **Fix (SDK `d3d8.cpp`)**: SelectVertexShader records the slot; LoadVertexShaderProgram / LoadVertexShader over that
  slot re-select (`ReselectAfterLoad`). SetVertexShader clears the record. Untested in game yet.
- Also found: 0x42DC80 SetVertexShaderInputDirect (-> 0x42E280 SetVertexShaderInput), 0x42D9F0 a device getter
  (+0x1928). Text draw: 0x18B130 (Begin 5, per vertex SetVertexData2f(9,u,v), SetVertexDataColor(5,c),
  SetVertexData4f(-1, depth, x, y, 1)), text setup 0x190550 / 0x190DF0. Pixel shader program 0x32D10.

## Session 4 (2026-11-19): menu text shows; crash after entering a profile name
- **Vertex program reload fix confirmed**: title "Please press START", main menu (Options / Single Player /
  Multiplayer, "A Accept", "Sign-In Failed") all render. 
- **Crash after the profile name** (loading the hero model `mitchell`): null read in the D3D state flush again
  (0x42E020 via 0x434410), from **D3DDevice_RunPushBuffer** (0x42EF70: (pb, fixup), flush, then a CALL into the push
  buffer data; ret 8) which xbe_symbols leaves unnamed. The runtime already implements it (Nightfire). Set by hand.
- Pre-empted the same crash: every D3D function calling the flush (0x434410 / 0x434390 / 0x4345B0 / 0x42E020) is now
  named except D3D internals: added **D3DDevice_DrawIndexedVerticesUP = 0x42D230** (ret 0x14, flush 0x4345B0 like
  DrawVerticesUP). 0x42AFB0 / 0x42AB80 / 0x42A660 / 0x42A780 are only reached from Swap / CreateDevice internals.
  Untested in game yet.
- "Sign-In Failed" on the menu: Xbox Live (no accounts via the XOnlineGetUsers hook). Expected.
- Retest: profile made, **in game**, but the view is white with a garbled shape (screenshot 2026-11-19).
  The vertex program reload fix holds in 3D too (several 14-instruction programs under the direct handle 0x43C739).
- **Vertex arrays in push buffers (SDK `d3d8.cpp` RunCommands)**: recorded push buffers (RunPushBuffer, 5.6 KB and
  9.6 KB, likely characters) draw with SET_VERTEX_DATA_ARRAY_OFFSET/FORMAT (0x1720/0x1760) and ARRAY_ELEMENT16/32 /
  DRAW_ARRAYS (0x1800/0x1808/0x1810), which the runtime skipped ("not run", 16x). Now each indexed vertex is read
  from its arrays (types UB_D3D, UB_OGL, S1, S32K, F, CMP) into the immediate primitive's slots and drawn by
  EndPrimitive. RunPushBuffer fixups are still not applied (the log says so if any come).
- White screen: cause not found yet. F9 detail now keeps the first 40 draws plus every 2D / blended / UP draw up to
  200 lines, to reach the post effects at the end of the frame.
- Retest: dark ground now shows at the near bottom edges, the rest still white. Log: "vertex array primitive
  without a position array dropped" x4: some recorded push buffers set no arrays and index the streams bound before
  RunPushBuffer. **SDK**: such a primitive now draws from the bound streams like DrawIndexedVertices (16 bit
  indices); array formats reset per command run (D3D's own array setup is not tracked).
- White view: near ground visible, far white = looks like fog. The world programs compute fog themselves:
  `oFog = (c13.x - distance) / (c13.x - c13.y)` (1 near, 0 far), which the runtime treats as linear 1..0 when the fog
  table mode is NONE. F9 now logs fog enable / table mode / start / end / density / colour and c13 per traced draw.
- Retest: game playable, HUD draws (radar, ammo, crosshair, names); world white. Fog ruled out (F9: fog off for most
  draws, colour FF213021).
- **Frame capture** (`run_capture.bat`, F3, `out\build\release\capture\<time>\`): the GPU-side frame had 29 draws:
  sky, a bloom chain (320x200 ping-pong), a colour remap (draw 15 builds a 256x256 table from a 256x8 one; draw 16:
  texreg2ar / texreg2gb lookups of the frame) and the HUD. **None of the ~1500 world draws the F9 trace counts.**
- **Cause**: the world binds its vertex buffers with **D3DDevice_SetVertexShaderInput** (0x42E280; reached from
  SetVertexShaderInputDirect 0x42DC80, which first copies the attribute format into the direct record 0x43C738), not
  SetStreamSource. Unknown to the runtime, so `g_state.streams` stayed empty, `CollectRegs` found no inputs and
  `Assemble` dropped every world draw silently.
- **Fix (SDK `d3d8.cpp`)**: SetVertexShaderInput implemented: streams from the list (vb, stride), each stream's
  offset added to its inputs, layout re-read from the handle's guest record, program kept; handle 0 restores the
  SetStreamSource streams. GR2 config: `D3DDevice_SetVertexShaderInput = 0x42E280`. Untested in game yet.
  Known gap: a later Select / program reload rebuilds inputs without those stream offsets.

## Milestone (2026-11-19): in game and playable
- World, characters, foliage, sky, HUD all render; ~30 FPS. Startup of a mission flashes white briefly first.
- **Open issues** (from the user's screenshots):
  - A bright opaque square under/around the player (likely the player's shadow / blob decal drawn as an opaque quad).
  - White flash when the level starts (probably frames before SetVertexShaderInput streams are set, or the remap pass
    on an empty frame).
  - 30 FPS: settings `fps_cap = 1` is "Refresh Rate", so the 30 lock is the game's own (it presents every second
    vblank or paces itself). Unlocking needs game work like AARoaS's fixed 30 Hz steps (`recoil.cpp`, HANDOFF
    "Frame rate"): find the frame pacing first, then what is tied to frame count.
  - Widescreen: user plays 4:3 (aspect = 1) since 16:9 stretches.
- **Bright square under the player** (capture 094325): GR2's character shadows are depth shadow maps. Casters are
  drawn into a 300x300 D16 target (0x83459000, zbias -3), then the ground patches near the player are drawn again
  with `dest * (1 - src)`, src = shadow amount from 4 comparison taps (PCF). Before that pass the ground is lit
  everywhere; after it everything outside the map's area was dark, the square inside it normal. So the "bright
  square" was the correct ground, the rest wrongly shadowed: taps past the map's edge failed the compare.
  **Fix (SDK `gpu\d3d12.cpp` sampler setup)**: under reversed depth (`g_reversed_depth`), a shadow sampler's border
  colour is inverted too (a far border read as near). Logs the shadow stage's address modes / border once (info).
  Untested in game yet; if the address mode turns out not to be BORDER, look again.
- **Shadow fix confirmed** (user screenshot 2026-11-19): the soldier casts a proper shadow, no square. Log: the four
  shadow stages use address 4 (BORDER) with border FFFFFFFF, shadow func 0x204, as assumed.
- **White flash at mission start: gone** (user, 2026-11-19), most likely with SetVertexShaderInput (the first frames
  had no world draws). No warnings or dropped draws in the verbose log.
- Remaining known: the game's own 30 FPS lock; widescreen (4:3 for now). Ask the user for further visual issues.

## Frame rate (2026-11-19)
- The 30 FPS lock is the game's own limiter **0x7E110** (once a frame from 0x7EDB0): QueryPerformanceCounter
  (0x139AE0) / QueryPerformanceFrequency (0x139AF1) time the frame; if the setting **"frametimecap"** (float ms at
  **0x57BF1C**, registered by 0x4148B0 with the name at 0x515CF8) is larger, it Sleeps (0x21B21) for the rest.
  Found with the new SDK wait diagnostic (`XBE_WAITS=1`: time in kernel waits/delays by caller every 2 s; main
  thread ~775 ms/s in Sleep from 0x7E1DC). Other timing: 0x139C99 = GetTickCount (reads KeTickCount).
- **Fix (`hooks.cpp`)**: 0x7E110 hooked, sets frametimecap to 0 before the original runs. The runtime's Max Frame
  Rate (default the monitor's refresh rate) paces instead. Title screen measured 114-187 FPS (run_perf).
- To check in play: movement / animation / recoil / AI / physics / cutscene speed at high frame rates. The game
  measures its frame time with QPC, so it may cope; if something runs fast, step it at 30 Hz like AARoaS
  (`recoil.cpp`) or set GameInfo::max_fps.
- Note: measuring unattended needs `pause_on_focus_loss = false` (a minimized window pauses the game).
- **Confirmed in play** (user, 2026-11-19): in game uncapped (~124 FPS seen) and smooth in a short session. The user
  notes the menus were never capped; the limiter only held gameplay at 30. Longer play still to check for anything
  tied to frame count (recoil, animation, AI, physics, cutscenes).
- **Render Resolution** (user: "doesn't match the settings"): measured, works. New info log `d3d12: target <addr>
  <guest> made <host> (scale)`. render_percent 100 -> scale 3.0 (1920x1440 targets for the 4:3 area of a 1440p
  desktop), 50 -> 1.5 (960x720). ApplySettings runs after every Present, so F10 changes rebuild the targets live.
  At 100% the 4:3 picture is already 1:1 with the screen; above that is only supersampling.
- Found on the way (performance, not fixed): target memory 0x83459000 is used at 640x480 and 256x256 (colour remap
  table) every frame, so the runtime drops and recreates a 1920x1440 and a 768x768 target twice a frame
  ("3.0 new targets" per frame in run_perf). Worth caching targets per size at one address.
- **Grainy picture at every Render Resolution** (user screenshots 50/100/200%, AF 16x, MSAA 8x + SMAA: grain stays,
  also on the radar). Cause, likely: the SDK's render-target half-pixel shift `rtshift * (ddx(uv) + ddy(uv))`
  (shaders.cpp TexUv) was also applied to **dependent reads**. GR2's colour remap (texreg2ar / texreg2gb into the
  256x256 table) reads with the frame's own colours as coordinates, so the shift moved every pixel's lookup by the
  local texture contrast: grain over the whole frame. **Fix (SDK)**: no shift for dependent modes (bump env 6/7,
  dot_st 9, 0xB-0xE, dependent ar/gb 0xF/0x10). Shader cache is keyed by source, recompiles by itself. Untested.
- **Grain fix confirmed** (user, 2026-11-19): picture clean at 100%.
- **Open: water reflections flicker strongly** (river near the start). To capture with F3 looking at the water.
  Suspects: the reflection target and the per-frame target recreation at 0x83459000 (two sizes a frame), or the
  bump env map read of an upscaled target.
- **Water** (capture 102215): each water patch is built in the offscreen target 0x83459000 (cleared colour only,
  flags F0): base, multiply, alpha-only mask (colour write 8), then two additive passes: dot_st (normal map t0 ->
  dp1/dp2 into a 64x64 L8 table 0x83D7E000) and a reflection lookup (refl3 into cube 0x82721000); then a full screen
  quad blends it over the frame (SRCALPHA). **Flicker fix (SDK shaders.cpp TexFetch)**: dependent reads use
  `SampleLevel(.., 0)`: their coordinates come from normal map texels, so implicit derivatives picked a random mip
  per pixel and frame. Game extension cube hooks still apply. Untested in game yet.
- Retest: still flickering, **the whole stream** (user). The top-level dependent read fix stays (correct anyway).
- **Target thrash fixed (SDK `gpu\d3d12.cpp` SizedTargetKey)**: colour targets smaller than the guest size now get
  their own key per size (as small depth targets already did), so 0x83459000 at 640x480 (water) and 256x256 (remap
  table) no longer evict each other twice a frame. run_perf: "new targets" 3.0 -> 0.0 per frame. CPU read-backs
  (Sync, RecordLate) find a colour target of any size at an address (`ColourTargetAt`). Whether this was the water
  flicker: untested.
- Water flicker = the reflections shift rapidly, standing still or moving, also at 30 FPS (not frame rate). Not
  MSAA. `XBE_WATCH_RT=<hex>` (run_watch_water.bat, SDK d3d8.cpp): logs the water passes' textures and vertex
  constants per frame. Standing still: constants and texture headers identical frame to frame, so not the inputs.
  Captures show the ripple normal map at different data (0x82C70000 / 0x82C6D000) under one header: suspect a
  flipbook re-pointed per frame. The watch now also logs every water draw's four texture data pointers per frame.
- Watch data (standing still): the ripple normal map (stage 0 of the dot_st / reflection passes) is a **flipbook of
  ~30 DXT1 128x128 frames, 0x3000 apart, stepped in order (descending addresses) at 30 Hz and looping once a
  second** (one header re-pointed). Everything else constant. So the inputs are regular and the runtime draws each
  frame with the right picture: the fast shifting reflections may be the original look. Decoding checked: dot
  mapping 1 = (x-128)/127 (continuous), stage 2 of dot_st uses mapping 0. Next: compare with footage of the
  original before changing anything.
- Renderer side checked: texture headers are copied when each draw is sent (render_thread Header), textures cached
  by data address, so flipbook frames cannot mix. New diagnostic `XBE_PIN_TEX=lo-hi` (SDK render_thread.cpp): a
  texture whose data lies in the range is drawn from lo. `run_pin_water.bat` pins the ripple flipbook
  (0x02BB0000-0x02C70000) to one picture: decides whether the flicker is the flipbook animation itself.
- **User's console comparison** (2026-11-19): on the console the water shows fine moving ripples, no clear mirror;
  ours shows a sharp mirror of the trees that jumps to new angles every 1/30 s. So the ripple normal map is spread
  over far too large an area: the reflection pass maps it with `oT0 = v9 * c7.xy + c7.zw`, and the logged c7 =
  (0.353, 0.185, 0.917, -0.79) is a unit vector (a matrix row), not a ripple tiling scale. Something else writes c7
  last. Checked and fine: constant setters' numbering (callers pass hardware register, +0x60), the bulk loader
  0x32C20, NORMPACKED3 decode, reflection eye/basis vectors.
- New diagnostic `XBE_WATCH_CONST=<hardware reg>` (SDK d3d8.cpp): logs who writes it (setter, return address,
  value; pushed command writes too). `run_watch_c7.bat` watches c7 (hw 103).
- **Correction**: generated HLSL `c[N]` is the hardware register N (D3D c(N-96)). The water reads `c[7]` = hw 7 =
  D3D c-89, not D3D c7 (hw 103; that one is a camera block written by 0x18CE06, rightly a matrix row). Captures
  show hw 7 = (12,40,0,0), (15,60,0,0) for some draws (tiling scales) but (1,1,0,0) for many. Theory: the water
  draws with a stale (1,1) -> ripple map stretched 12-60x -> one swinging mirror. `run_watch_c7.bat` now watches
  hw 7; the per-frame watch prints hardware numbering ("hwN").
- Watch (hw 7 per water draw): base (1,1), multiply (10,30), mask (1,1), dot_st (10,30), reflection (15,60) x2,
  every patch, every frame. **Scale is right; theory dropped.**
- The ripple normal map is a normal offset-encoded one (avg RGB 127,126,255). The water decodes it with dot
  mapping 1 (MINUS1_TO_1_D3D), which the SDK (as xemu) reads as offset (x-128)/127: smooth normals, a clean
  mirror (ours). If NV2A reads mapping 1 as two's complement (D3D signed), texels at 127/128 decode to about +1/-1:
  choppy, mirror-less ripples like the console screenshot. Test switch `XBE_DOTMAP1=signed` (SDK shaders.cpp
  DotInput), `run_dotmap_test.bat`. COLORSIGN (kTssColorSign) is not implemented in the SDK at all (noted).
- `XBE_DOTMAP1=signed` made it worse (yellow flashes): offset decoding is right. Launcher moved to
  `_to_delete\GR2_run_dotmap_test.bat`; the env switch stays in the SDK (inactive unless set).
- New lead: the reflection is camera-independent (user). Its eye vector E = M * normalize(hw4 - vertex) with
  hw36-38 = a fixed axis swap (fine). hw4 (eye position) is a real camera position in some draws, (0,0,-3) in others.
  If the reflection passes see the wrong hw4, E points at a fixed spot. Watch now logs hw4 per water draw.
- Watch: hw4 = the real camera position on every water pass, moving smoothly. **Eye theory dropped.** The reflect
  translation (shaders.cpp case 0xC) matches NV2A: N = (tc1..3.xyz . n), E = (tc1..3.w), R = 2N(N.E)/(N.N) - E.
- New theory: the mirror jumping as a whole every 1/30 s means one near-uniform normal per frame, i.e. the ripple
  map read at a tiny mip (or its uv barely moving). Watch now logs "watch sampler:" lines (stage 0 format, filters,
  LOD bias, max mip, anisotropy, the first vertices' v9) for the reflection pass.
- Sampler watch: ripple map 0x07780C29 = DXT1 128x128, 8 mips; linear/linear/linear, LOD bias -1, aniso 2, wrap.
  v9 spans ~0.2 x 0.02 per few vertices (x15 x60 = a few tiles): normal, not a tiny-mip blur. **Theory dropped.**
  Odd: water stride 24 with v0 float3 + v9 float2 at 16 leaves 4 bytes, yet v1-v3 are three NORMPACKED3. The watch
  now logs every input (stream, offset, type, vertex 0's dword) to check the tangent basis is read right.
- Inputs: reflection pass v1, v2 from stream 1 (stride 8, two NORMPACKED3), v3 at stream 0 +12: T (0,1,0),
  B (1,0,0), N (0,0,1) for flat water. Read right. **Basis theory dropped.** All inputs check out.
- **Fix try (SDK shaders.cpp TexFetch cube)**: dependent cube reads go back to implicit LOD (`Sample`). The console
  derives the LOD from how fast the reflected direction changes across pixels, which over ripples blurs the cube
  into ripples; our level 0 gave a sharp mirror that jumped with each flipbook frame. 2D dependent reads (dot_st
  table, bump env map) keep level 0. Untested.
- Cube LOD change: no difference (user). Colour sign 0; ripple map has real ripples (G 48..190, sd 15).
- **Likely cause found (SDK `gpu\d3d12.cpp` SetTextureViewsAndSamplers)**: `UnitTexcoords` turns wrap into clamp
  when a small draw's float2 inputs all lie in 0..1 (meant for HUD sprites). The water's v9 is in 0..1 but its
  vertex program tiles it 15x60, so the ripple map was clamped: its edge row stretched over the river (a sharp
  mirror with stair-step streaks, jumping with each flipbook frame). Now skipped under a vertex program.
  Watch for thin dark lines on HUD sprites drawn with vertex programs (the case the clamp was for).
- **Water fixed** (user, 2026-11-19): fine moving ripples over the riverbed, like the console. Clean run log.
  Kept: dependent 2D reads at level 0, cube reads with implicit LOD. The watch diagnostics (XBE_WATCH_RT etc.)
  stay in the SDK, inactive unless set.

## Widescreen (2026-11-19)
- The game has no 16:9 mode of its own: with Aspect 16:9 (console reports a widescreen TV) it drew 4:3 stretched (user).
- Camera matrix update = 0x360E0 (thiscall, this = camera): perspective when [+4] == 0; horizontal FOV +0x38 (radians),
  aspect +0x3C, near +0x54, far +0x58; half width near*tan(fov/2), half height /aspect; off centre frustum 0x44609E
  into +0xAC, view*projection at +0xEC (rep movsd from 0x10C860), frustum extents +0x44..+0x50 kept (culling).
  Global default FOV at [[0x5B7624]+0x78].
- Hook `src\game\widescreen.cpp`: in 16:9, 4:3 perspective cameras get fov' = 2 atan(tan(fov/2) * 4/3) and aspect
  * 4/3 for the call, then put back. Untested. HUD still drawn 4:3 stretched (next: screen_2d / HUD placement).
- 3D widening confirmed good (user). User wants menus kept 4:3: `GameInfo::screen_2d = true` (SDK screen2d.cpp:
  frames without 3D shown 4:3, menus over 3D kept 4:3 about the centre, HUD pieces anchored by thirds). Its rules
  were tuned on AARoaS; GR2 may need retuning with F9 traces. Untested.
- screen_2d alone did nothing: GR2's 2D is not XYZRHW but screen space vertex programs (oPos.xy = v0.xy * c0.xy +
  c0.zw, c0 = (2,-2,-1,1), v0 in 0..1), so every frame counted as 3D. **SDK addition**: `ScreenSpaceProgram`
  (shaders.cpp: writes oPos, no dp4/dph to it), `GameInfo::canvas_program` (game maps v0 to clip), screen2d
  `ProgramCanvas` (such draws do not mark the frame 3D) and `ClassifyProgram` (box -> Decide anchor), DrawConstants
  `canvas` (x' = k x + (1-k) a w in the program epilogue). GR2's mapping in game_info.cpp. Untested.
- Trace (F9): the main menu counted as 3D because all text (menus and HUD) is drawn by a 3D program (47D8F163...)
  through a fixed text camera (w row hw3 = (1,0,0,0), 45 degrees, near 1, far 1000, letters at x = 1). The camera
  hook widened that camera too: letters squeezed off their boxes. Now: hook skips near == 1 cameras; GR2's
  `canvas_program` (SDK signature now (vsc, screen_space, v0, clip), v0 null = "is it 2D?") also takes text-camera
  draws, projecting v0 through hw0-3. 2D placement limited to full frame viewports (not bloom/table passes).

## Open issues
- **MSAA + water**: with MSAA on, black lines/seams show in the water (user, 2026-11-19). To look at later.
- Retest (user): main menu good, HUD panels placed right ("right same" in the 2D trace). Left: the HUD's 3D weapon
  pictures (panel and weapon selector) and the pause menu (still stretched, needs an F9 on it).
- Cameras seen: world 0xA9A4D0 fov 1.571 (90) near 0.1 far 1000; HUD weapon picture = same object at fov 0.785
  near 0.1; text 0xA9A9C0 fov 0.785 near 1; shadow 0xB3D2B0 aspect 0.635 near 0.1 far 300.
- Weapon pictures: the hook keeps the 45 degree near 0.1 camera 4:3 and marks its draws (`gpu::State::canvas3d`, SDK,
  cleared at each present); screen2d places marked draws like 2D (box from hw0-3, or the last 2D run's anchor).
  Risk: a world zoom of exactly 45 degrees would be taken for it. The hook logs each camera kind with its caller.
- Retest: HUD panels were already shifted right (narrowed 0.75 toward the edge: ammo panel 0.49..0.86 -> 0.62..0.90).
  Weapon pictures still wrong: the hook's mark never lined up, as all cameras are set up before any draw (log:
  picture, text, shadow, world camera updates in a row). Now told apart per draw in `PictureCamera`: |hw0.xyz| /
  |hw1.xyz| = 0.75 for a 4:3 camera, 0.5625 for the widened world (16:9 only). The SDK canvas3d mark stays unused.
- Pause menu: its panel is -0.86..0.86 x -0.91..0.92, too tall for the AARoaS "band" rule. New SDK option
  `canvas_inset_menu`: a panel across and down but inset (< 1.95 wide) starts a menu, kept 4:3 centred.
- New SDK option `canvas_side` (AnchorOf threshold, default 1/3); GR2 0.5 so the weapon selector's pistol (middle
  near -0.33) stays centred with its frame.
- Retest: pause menu good (user). Weapon selector frame narrowed right. The 3D weapon pictures are still not taken
  (no Decide lines for them): PictureCamera's 0.75 ratio test does not match their draws. The F9 2D trace now logs
  each 3D draw's program and clip shape once (ratio |hw0|/|hw1|, hw0, hw3) to find them.
- Found (F9 shape trace): the weapon pictures are flat (ortho, hw3 = (0,0,0,1)) 3D draws into a small viewport of
  the frame (102x45 panel, 80x51 selector). SDK screen2d `SubViewport`: a program draw into part of a frame sized
  target is a HUD picture, placed by its viewport box (shadow maps excluded: their target is small). The scissor
  (= guest viewport) is narrowed with the draw (d3d12.cpp SetViewportScissor), else the moved picture was clipped.
  Removed: the ratio test (PictureCamera) and the hook's 45 degree "picture" camera rule (both wrong guesses).
- Retest: weapon pictures fixed. Left: radar sometimes centred, ammo digits drifting left while moving and turning.
  Trace: those pieces were "centre world": the AARoaS rule (a piece that moved since last frame follows the world:
  centred) caught the radar's turning markers and changing digits, and it sticks while the box stays. New SDK
  option `canvas_world` (default true); GR2 false. Objective markers over the world (blue triangles) are now
  placed by their side instead: watch whether they sit off their target near the screen edges.
- Still drifting with canvas_world off: trace shows radar and ammo digits "centre same" / "centre joins". A large
  layer among the HUD pieces (-0.80..0.80 x -1.06..1.07, centred) touches every piece, so runs joined it and
  last-frame memory kept the centre. New SDK option `canvas_runs` (default true); GR2 false: each piece is
  anchored by its own middle (AnchorOf, side 0.5), no grouping or memory. Untested.
- Retest: pieces stay together, but the whole HUD went to the middle by turns (moving, stance, looking). Cause: the
  layer behind the HUD (-0.80..0.80 x -1.06..1.07 at rest) grows with movement; at >= 1.7 wide it passed the
  inset-menu rule, and the HUD after it was centred as a menu. The rule now needs the panel inset on all four sides
  (the pause panel is -0.86..0.86 x -0.91..0.92; that layer runs past the top and bottom). Untested.
- Still centred at fixed headings (user: N, S, NNW, SE). Trace of those frames: the first 2D piece is far off the
  screen (e.g. -12.1..-8.9, 4.8..10.9 wide), a band "across" -> menu -> the whole HUD centred. Likely markers for
  things beside or behind the player. ClassifyProgram now clips each box to the screen before Decide; a piece wholly
  off it is kept and touches no menu state. Untested.
- Regression (user screenshot): a cutscene was squeezed into the middle with stale slices at the sides. Cutscenes
  draw the scene in a letterbox viewport, which SubViewport took for a HUD picture (its band then made the frame a
  menu). SubViewport now needs a small viewport (at most half the target each way; the pictures are ~100 px). Untested;
  the heading fix (off-screen clip) is also still untested.
- Regression from the off-screen clip: the full screen passes map to 0..2 under GR2's c0 mapping (their own c0),
  were clipped to 0..1 and narrowed ("0,0-1,1 centre", 96 times in the trace); the frame copy then repeated the
  narrowed frame into slices, in play and cutscenes. A box screen sized both ways (>= 1.7 x 1.7) is now judged
  whole again (Keep); only narrower pieces are clipped. Untested.
- Retest: play and cutscenes clean, HUD stays right while panning (user, "so close"). Scope view broke it: a piece of
  the scope overlay is a band (-1.0..0.83 x -0.73..-0.10) and the AARoaS band rule made the frame a menu. New SDK
  option `canvas_band_menu` (default true); GR2 false (its menus come from canvas_inset_menu). Untested.
- Open: the scope overlay is drawn full width (stretched to an oval on 16:9). AARoaS kept scopes 4:3 via overlay
  recipes (optional\overlays.cpp); not done for GR2.
- Scope trace (band rule off): the ring is one of the full screen layers (0..2 under GR2's c0 mapping), the HUD
  pieces all placed right. **Round scope (SDK)**: ClassifyProgram returns Spread for a blended, textured layer over
  the whole screen; the renderer keeps it full screen and reads stage 0 at 4:3 in the middle (epilogue canvas.z = 2:
  tc0.x about canvas.y, 0.5 or half a linear texture's width), sampler wrap -> clamp so the black edge carries to the
  sides. A render target read (frame copies, effects) drops back to Keep (UploadConstants). Untested.
- Retest: HUD stays right while scoped (user). Ring still oval: the layer trace shows no blended guest-texture
  layer (the only blended one reads the water target). The 3D trace shows the scope drawn at the camera by the text
  program (47D8F163...) through the widened world camera: hw0.w, hw1.w ~ 0, hw3.w = 0, z off. GR2's
  canvas_program now also takes such draws (`AtCamera`), projected through hw0-3, so the layer -> Spread rule reads
  the ring 4:3. Risk: other at-camera draws (sky, vignette) are also taken as 2D now. Untested.
- AtCamera reverted: it also took the sky's blended cloud layers (at the camera too) and spread them: the sky
  flickered (user). The ring still was not among the spread draws. Scope stays oval for now.
- **Open: round scope.** Next approach, as AARoaS did (optional\overlays.cpp): identify the scope ring by its
  texture (texture dumping / hash), then spread or narrow only that draw. The SDK spread path for program draws
  (canvas.z = 2, clamp) is in place and can be keyed off such a match.

## Skip Intros (2026-11-19)
- Boot screen: vtable 0x53C410 (made by 0x2F2A60), movie table 0x5B132C (logoubi, logoredstorm, intro by region at
  0x5B1338/3C, attract variants 0x5B1340..54). Per frame update 0x2F31E0 updates its player (+0xA8) and advances
  (0x2F3080/0x2F2D00) once the player's playing byte (+0x88, screen +0x130) is clear (cleared by the player at
  0x2EC96E on the XMV end).
- `src\game\intro.cpp`: with Settings::skip_intros the byte is cleared before the update for the first 3 movies;
  `GameInfo::skip_intros = true` shows the overlay option. Unattended run: all three skipped by 2.7 s, no errors.
  skip_intros left on in settings.toml (the user asked for it to speed up relaunches).
- The ESRB notice is a movie too (esrb.xmv / esrb_european.xmv, 0x5B1350/54), the boot screen's 4th: now skipped
  (kBootMovies 4). Unattended run: four skips by 2.6 s, no errors.
- Scope, round try 2: at-camera trace (F9) shows only the 5 sky faces at the camera, same scoped or not. Scoped,
  there is one more full screen pass, and every pass reads the frame in stage 0: so the ring is likely a mask in
  another stage of a pass mixing the sharp and blurred frame. Spread is now per stage: ClassifyProgram makes any
  full screen layer Spread (16:9, 3D frame); UploadConstants picks the stages holding guest pictures (not render
  targets, not linear) into canvas.w, and the epilogue reads those tcN at 4:3 about 0.5 (clamped). A pass with only
  frame reads stays Keep. The layer trace now lists all four stages' data. Untested.
- **Scope round** (user, 2026-11-19): the per stage spread works. Edges: the clamped edge texels streaked past the
  4:3 area. The pixel shader of a spread layer now outputs black where a spread stage reads outside 0..1 across
  (shaders.cpp PixelHlsl, canvas.z == 2): black sides. Untested.
- Regression: all black in play. Frame copy passes carry stale guest textures in stages their pixel shader does not
  read; those got spread, their default coordinates read as outside 4:3, the whole pass black. The spread mask now
  takes only stages the shader reads with their own coordinates (program texture mode 1, project2d; fixed function:
  stages before the first disabled one). Untested. Risk: a play-time full screen pass that reads a picture of its own
  would get black sides too.
- Scope oval again with mode 1 only. Trace: the scope pass is the blended layer t0 0x83459000 (target), t1 026CF000,
  t2 026BF000 (guest: the ring), t3 the frame; the frame copies have the 256x8 remap table (0271F000) in t3, read
  dependently (that stage made them black). Spread stages now: program texture mode 1 or 2 (project2d/3d), still not
  dependent reads. Layer trace now prints the texture modes (ps def[0]). Untested.
- Still oval: the mode test read ps def[0] (alpha inputs), not the texture modes. Texture modes live in render state
  kRsPsTextureModes (as MakePixelKey reads them); the test and the layer trace use that now. Untested.
- **Scope round with the right mode source** (user). Black sides popped in with the slow zoom (the ring starts big
  and clear). Replaced: past 4:3 a spread stage is re-read at its nearest edge, blurred (SampleLevel mip 5), so the
  sides follow the scope (clear early in the zoom, dark body at the end) without the clamp streaks (shaders.cpp
  SpreadEdge, after each stage fetch, both pixel shader paths). Untested.
- Edge fill works; a line showed at the 4:3 edge (sharp to blurred switch). Now (shaders.cpp SpreadEdge/SpreadFade):
  the stage fades from sharp into the blurred edge over the last 0.08 of u inside 4:3; past it the output fades to
  black toward the screen edges, scaled by how dark it already is (dark scope body -> black; clear early zoom stays).
  Unattended run: shaders compile, no errors. Not seen in game yet.
- Sky shot: still a line at the 4:3 edges, no fade. The mip 5 blur averaged across the ring's bright middle (edge
  fill brighter than the body inside 4:3), and the fade was scaled by darkness (bright sky: none). Now: edge column
  blurred up/down only (9 taps, mip 1) with a 0.06 cross fade, and past 4:3 the output fades to black toward the
  screen edges unconditionally. Shaders compile (unattended run). Not seen in game yet.
- Sky shot: fade to black works; a brighter strip remained at the 4:3 edges (the mask's outermost texels are a
  lighter border). The edge fill now comes from 0.04 inside the edge (clamp(u, 0.04, 0.96)), cross faded over
  past -0.1..-0.04. Shaders compile. Not seen in game yet.
- **Scope 16:9 accepted as passable** (user, 2026-11-19): round ring, sides fade to black without a seam. Possible
  touch up later. Ships no game data: the ring is the game's own texture, re-read at draw time by the SDK's shaders
  (no dumped or edited textures, no texturedumper maker needed).
- Cutscene letterbox: a line of the world one console pixel wide at the right and bottom screen edges (user). The
  program epilogue's far edge pull (to surf.x / surf.y) now takes any vertex within the last console pixel
  (>= surf - 1.001), not only exactly half a pixel short (QuadHlsl's matching strings updated). Shaders compile.
  Not seen in game yet.
- Scope reticle: the U under the red dot slid sideways when moving and turning, plus a stray piece (user). Trace:
  the scope picture is one layer bigger than the screen (-1.43..1.42) that sways; the spread narrowed it about its
  own middle, so the ring kept the full sway while the dot (drawn apart) stayed. The spread moved from the vertex
  shader to the pixel shader, about the screen's middle: u += (1/k - 1) * (pos.x - W/2) * ddx(u), W = bound target's
  host width (canvas.y). Edge fill and fade use that u. Shaders compile. Not seen in game yet.
- Reticle dot (16:9 only, user): the scope layer carries several guest pictures; the reticle's own picture edge
  lies near the screen middle, and the edge fill (judged by each picture's u) smeared a tick there. Edge fill and
  fade now judge by screen position (sx4 = pixel clip x): fill over |x| 0.66..0.74 from each stage's column at
  x = +-0.74 (its slope du%d, taken in the uniform block), fade to black over |x| 0.75..1. Shaders compile.
  Not seen in game yet.
- Dot still there with the screen based edge fill (user). Trace of that frame: the scope picture is a single
  texture layer (02E57000, 2D program 48A4..., -1.43..1.42, spread); the only centre 2D piece is
  -0.189..0.180 x -0.239..0.252 (centre). Test switch `XBE_NO_SPREAD=1` (SDK d3d12.cpp, `run_nospread.bat`) turns
  the spread off, to tell whether the spread or the reticle pieces' placement makes the dot.
- XBE_NO_SPREAD test (user): no dot without the spread, so the spread made it. The scope picture is several quads
  of one sheet in one draw (ring, arc, ticks); a per pixel texture spread made the ticks read other parts of the
  sheet. Now a layer reaching past +-1.32 both ways (the scope, -1.43..1.42) is narrowed as geometry about the
  middle (Centre, like the HUD): still covers the screen, every piece 4:3, sides the scope's own body. The
  narrowed scissor (for HUD pictures) now applies only to draws in a viewport of their own, so full screen draws
  keep the whole screen. The spread stays for layers that do not reach that far. Not seen in game yet.
- Scope narrowed as geometry: dot gone, but it blipped for a frame on stopping (user): the sway settling took one
  side under the 1.32 threshold, so that frame fell back to the texture spread. Threshold now: width >= 2.4 and
  reaching past +-1.05 both sides; and the epilogue pins a narrowed vertex that was past |1.2| to at least the screen
  edge, so a swayed picture still covers the screen. Not seen in game yet.
- Still blips on stopping (user). A "centred boxes only" spread rule was tried and undone before testing: the
  scope's round vignette comes from a 0..2 box composite (t1/t2 ring masks) and would go oval. Instead the renderer
  now logs each distinct spread layer once ("2d: spread layer, stages ..." with its four stage data and modes) to
  find the pass that only appears in the blip frame.
- Spread layer log (user run with blips): the scope picture (02E57000, stage 0) was spread in some frame, i.e. its
  box fell short of the geometry rule then (sway/zoom settling). The geometry (Centre) rule now takes any layer
  reaching past +-1.04 both ways; the epilogue pins narrowed vertices that were past |1.03| to the screen edge.
  The vignette composite (03459000 + 026CF000/026BF000 masks, a 0..2 box) keeps the spread. Not seen in game yet.
- Still blipped: the log showed the scope picture (02E57000) spread in some frame despite the box rule. Now decided
  by content in UploadConstants: a layer whose only own picture is stage 0 (mask 1) is always narrowed as shapes
  (Centre, canvas.z 1), never spread; mixes of several pictures (the vignette, mask 6) stay spread. Edge hold in
  the epilogue now from |x| >= 0.99. Not seen in game yet.

## Quick wins (2026-11-19)
- **Field of View**: `GameInfo::fov = 90` (the world camera's 1.571 rad); widescreen.cpp scales the world camera's
  tan(fov/2) by app::FovScale() (aim and scope zooms in proportion), then widens for 16:9.
- **Ambient occlusion**: `GameInfo::ambient_occlusion = true`; widescreen.cpp arms it with the world camera's
  projection (+0xAC) after each world camera update (logs "gr2: AO armed" once). Third person: no weapon split
  (d3d::Occlusion not called); the runtime's draw order rules decide when it runs. Check with F9.
- **Hide HUD / Toggle HUD**: Hide HUD was already in the overlay (screen_2d). Key action "Toggle HUD" (H, PadTarget
  Game 0) polled in the frame limiter hook (hooks.cpp 0x7E110), switches and saves Hide HUD.
- Built; unattended run clean (AO off by default, so not armed in that run). Not tested in game yet.
- User test: Hide HUD (overlay and H) and Field of View work. **Ambient occlusion does nothing** (tabled by the user,
  2026-11-19): check whether ArmOcclusion accepts GR2's projection (needs m[11] == 1, m[15] == 0) and when BeforeDraw
  runs it (F9) when picked up again.

## Keyboard and mouse (2026-11-19)
- Controller Setup (Default scheme, user screenshot): LT Reference Map, RT Fire, left stick Move (click Action),
  right stick Look (click Zoom), Y Command / Lock / Range, X Vision, B Inventory, A Reload, black Team Regroup / Gun
  Camera, white Toggle Fire / Designate Target, d-pad left/right Peek, up/down Stance, back Scoreboard, start Start.
- Key actions in game_info.cpp (rebindable in the overlay): WASD, LMB Fire, RMB Zoom, R Reload, MMB/2 Inventory, N/V
  Vision, G Command, T Regroup, B Toggle Fire, F/Enter Action, Q/E Peek, Space/Ctrl,C Stance, M Map, Tab Scoreboard,
  Esc Pause, H Toggle HUD. Not tested yet.
- Pad polling: 0xCE5D0 calls XInputGetState (0x5070C2) for each device in a table at +0x190 (state at +4).
- Mouse look: the camera's turn and tilt are not known yet. `src\game\findcam.cpp` (F11 in play): pushes the right
  stick (GameInfo::pad) right/left then up/down for 30 frames each and compares every float in committed memory;
  logs "findcam: yaw/pitch" candidates (stable when idle, changed, back after the return).
- findcam run 1: yaw lead = record at 0x00D12AA0: (x, y, angle, +-0.005) twice (0xD12AA0 and 0xD12AB0), angles 3.0020
  and 3.2508 rad returned exactly after right/left (wrapping at 2 pi). Pitch unclear (12k candidates, list capped);
  camera object +0x10 (0xA9A4E0: 2.47 -> 2.11 -> 2.51) a lead. Search extended: exact returners first, candidates
  near both records, a dump of the record, and pointers to it (game data first) for a fixed path.
- Keys tested: feel good (user). findcam run 2: the "exact" list filled with 0/1 flags; pitch exact found rotation
  matrices (0x0077D188...). The search now pushes in two halves (8 + 8 frames) and keeps only radians that move
  1.7-3.5x as far after the second half (steady or ramping), wrap-aware, and come back; then logs pointers to the
  best yaw and pitch ("owner", game data first) for a fixed path.
- findcam run 3: no yaw candidate, pitch only matrix values. Widened: pushes of 20 + 20 frames, no upper limit on the
  ramp (look acceleration), degrees allowed (wrap 360), smaller minimum change.
- findcam run 4: **turn found**: 0x01595BE0 (and copies 0xB4 apart at 0x01595C94, 0x01595D48; 0x01595D70 the
  opposite sign): 0 -> -1.365 -> -2.585 -> -0.27 rad (right is negative; 0 because the user had only turned with the
  keyboard). Same address in run 1. Pitch: only camera-derived values listed (0x7EED84/0xA6EA88 polar angle 2.47).
  Next run lists every candidate in 0x01595000-0x01597000, dumps the record and its owners.
- findcam run 5: turn record moved to 0x01595970 (copies 0xB4 apart, opposite sign at +0x190); **tilt** at turn +0x594
  (0x01595F04: 0 -> 0.26 -> 0.60 -> 0.01 looking up). Address moves between runs. A heap pointer at 0x0096B578 ->
  0x015958A4 (turn +0xCC, tilt +0x660), but 0x218380 (uses +0x660) is a sound timer: not the camera object.
- Plan: rather than a pointer chain, find the game's processed stick value (0 at rest, ~+1 held right, ~-1 left) to
  write mouse movement into (allows faster than full stick). findcam now also logs "turn/tilt stick" candidates.
- findcam run 6: turn record moved again (0x015954B0; tilt again at +0x594). The "stick" search found only +-1
  values in contiguous memory (vertex data), no input value. Static search for code touching offsets 0x594 apart
  found only a big constructor (0x838E0).
- Next: a hardware write watch (findcam.cpp): after the search, debug register 0 on the found turn value on every
  thread; each write is mapped back to the game function (dispatch::GuestAt) and logged ("written by game
  function"), 3 s or 64 writes, the stick held a little right meanwhile so the game writes it.
- Write watch (run 7): every write to the turn value came from **0x1F4AF0, a 0xB4-byte record copy** (thiscall,
  this = destination, [esp+4] = source): the game keeps snapshots of a camera state record (hence the copies 0xB4
  apart). Callers: 0x1F8E94, 0x1F8EA0 (a camera reset), 0x1FD008, 0x216DF3, 0x218AD1, 0x21952A. The copy is now
  hooked to log each caller once with destination and source, to find the per-frame one and the live record.
- Goal stays raw mouse look: mouse counts added to the live turn/tilt each frame (no stick emulation).
- Run 8: the copy routine's callers copy another record (0x01565xxx), not the turn's; the watch then named 0x1F49E0
  (a timestamped sample history): GuestAt's "nearest function below" guess is not reliable for this. The watch handler
  now copies the faulting thread's game registers and the code addresses on its game stack (kernel::Current()->ctx)
  for the first 4 writes, logged as "findcam: write N".
- **Found the camera** (run 9, game stack at the watched write): 0x218790 = the player camera controller's per
  frame update (this = controller). Live record at this+0x218 (0xB4 bytes), last frame's copy at this+0x164 (0x1F4AF0
  at 0x218AD1), another at this+0x2CC. The record's update **0x213110** (this = record, [esp+4] = game time, called at
  0x21892E): dt = time - rec+0x14; rec+0x20 turn += rec+0x5C (turn speed) * dt, wrapped by 0x1EE3E0; rec+0x24 tilt
  += rec+0x60 * dt, clamped (0x5238F0 / 0x52AE34); 0x212F40 rebuilds the orientation. (The searched value, rec+0x8C,
  is derived.)
- **Raw mouse look** (`src\game\mouse_look.cpp`): hooks 0x213110 for the call from 0x218933 only; adds the frame's
  mouse movement / dt to both speeds for that call, puts them back after. Mouse counts taken once a frame in the
  frame limiter hook (input::TakeMouse; dropped while a menu or the overlay has the mouse). 0.0008 rad per count at
  sensitivity 1; overlay Mouse X / Y and inverts apply. Signs guessed (right = turn down, up = tilt up). The copy
  routine hook was removed. Built, unattended run clean; not tested in play yet.
- Mouse look test 1: no input registered (user); no "mouse look on" line, so the hook never applied. Diagnostics
  added: "mouse look: mouse moved" (TakeMouse got movement) and each caller of 0x213110 once.
- Mouse look test 2 (speeds): hook applied, camera did not move. Test 3 (mouse added to the angles +0x20/+0x24
  directly): still nothing; trace showed record 0x01565228's tilt reset to 0 and turn drifting every frame: it is a
  **teammate's** record (0x218790 runs for every character; run 8 already showed 0x01565xxx is not the player's).
  Fix: a probe finds the player's record: while the mouse is in play and no player record is known (or not updated
  for 30 frames), the right stick is pushed (pad hook MouseLookPad) until a record from 0x218933 has a nonzero turn
  speed (+0x5C); that one is the player's, its speed zeroed for 4 frames so the push doesn't show. Gives up after 20
  frames, retries after 120.
- Test 4: the probe never found a record (no speed at +0x5C on any record from 0x218933 while the stick was pushed),
  yet the pushed stick turned the view right. 0x213110 read: it only wraps, clamps and rebuilds (0x212F40) when
  |speed| > [0x510734], so angles added with speed 0 are never applied: back to the speed method. Probe now logs every
  record it sees (turn, tilt, speeds) to see where the stick's speed goes.
- Test 5 (probe log): 10 records go through 0x218933 each frame, every speed reads 0 at the call; the player's
  (0x01595C08 this run, turn 6.2826 -> 6.2732 accelerating while pushed) has its turn written elsewhere by the stick.
  Probe now tracks every record's turn change; the one whose change drops by > 0.0012 rad/frame against its own
  pre-probe change (3rd frame on) is the player's; its turn is then put back to the probe's start over 6 frames.
  Mouse applied as speed for the call (forces the wrap/clamp/rebuild).
- Test 6: **mouse look works** and feels good (user). Y was inverted with Invert Y off: tilt sign flipped (tilt =
  +mouse dy * k).
- Test 7: "broke the mouse": the one-way probe picked a teammate (0x01565228, turning on its own). Probe now pushes
  right 8 frames then left 12, decides at the end: the record whose turn change fell > 0.0012 below its pre-probe
  change while right and then rose > 0.003 (max left - min right), the largest rise wins; turn restored over 8 frames.
- Test 8: two-way probe also picked a teammate (0x014AF0D8). Probing is unreliable: the plan is to identify the player
  for certain. F12 diagnostic (mouse_look.cpp): stick half right 60 frames, logs every record's whole turn with its
  controller's vtable and fields, then arms findcam's write watch (FindCamWatch) on the record that turned most, to
  name the game code that turns the player's camera from the stick (hook it: its `this` is the player's).
- **F12 test (run 9b): the player's camera found for certain.** Record 0x01565228 (controller 0x01565010) turned
  -1.86 rad with the stick, the rest ~0. Write watch on its turn: written by 0x1F4C80 called at 0x219325 from
  0x219260 (the controller's input step, esi = controller). 0x219260 passes the frame's stick input (+0x3CC turn,
  +0x3D4 tilt; cleared after) to 0x1F4C80 (turn: input processed, added to +0x238, wrapped, 0x212F40 rebuild) and
  0x1F1C20 (tilt: added to +0x23C, clamped [0x5238F0]/[0x529DD8] or [0x529E20]/[0x529DDC], rebuild). Both skip if
  byte [0x5DAB2C] is set for the player. The game's "is player" (vtable 0x52A3F8 + 0x90 = 0x1F6B30): bit 2 of
  controller + 0x67C and 0x1E2520 (local). The probe approach was wrong all along: angles added in 0x213110 were
  overwritten next frame by this path (or never rebuilt with speed 0).
- **Mouse look rewritten** (mouse_look.cpp): hooks 0x1F4C80 (from 0x21932A) and 0x1F1C20 (from 0x219352); for the
  player's controller (+0x67C & 2), the frame's mouse turn/tilt added to +0x238/+0x23C before the call. No probe, no
  0x213110 hook, no stick pushing. Signs kept from the working test (right = turn down, tilt = +dy).
- Test 10: **mouse look works for certain** ("feels fantastic"). Added zoom sensitivity (as AARoaS): turn and tilt
  times the player's view angle / the game's 90 degrees (widescreen.cpp keeps the angle of 0x360E0's world camera
  called from 0x53B45 before the FOV slider, g_view_fov; capped at 1). Logs "mouse look zoom" on each change: check
  that 0x53B45's camera is the one the scope narrows.
- Zoom sensitivity: works (user).
- **Movement speeds** (movement.cpp, the pad hook MovementPad, which also calls FindCamPad): the game's speed is the
  left stick's length (slow walk / walk / run). Keys' full stick shortened: Walk 85% by default (60% was a slow walk in game), Run (Game action 1,
  LShift) full, Slow Walk (Game action 2, Space) 50% (30% was in the dead zone; 85% walk confirmed); diagonal slow walk 45% each axis (35% each did not move: the dead zone is per axis); Hold/Toggle from Settings::sprint_mode / slow_walk_mode; the
  last switched on wins. Only a stick at the keys' exact values is changed (a controller is left alone). 60/30 are
  guesses: the game's thresholds not looked up yet. Defaults: Stance Up C, Stance Down X (the user's rebinds).
  SDK: GameInfo::movement_modes now shows only the Sprint row, named by GameInfo::sprint_name ("Run" here);
  GameInfo::lean_modes shows Lean and Aim (AARoaS would need lean_modes = true too).
- Movement speeds confirmed in play (user): walk 85%, slow walk 50% / 45% per axis diagonal, Run full.
- **Camera keys** (camera_view.cpp, CameraFrame from the frame limiter hook):
  - First / Third Person (Game action 3, P): calls the game's debug console command "togglecameraview" (handler
    0x238E50, registered at 0x41FEA9 with name 0x52DC94): posts message 0x6F with the current view
    ([0x5B75FC] vtable+0x100). Console tunables near it: setcameraback 0x5AD958 (1.25), setcameraright 0x5AD95C (0.12),
    setcameraup 0x5AD960 (0.36), 0x5AD964 (0.5, another up). Camera settings registered by 0x41F4xx-0x41FBxx with
    0x1C000(name, &var, type): uprightcamerapositionx/y/z 0x5DAD04/0x5DAD08/0x5AD514, ...
  - Swap Shoulder (Game action 4, Z): the OTS camera set up 0x2375B0 (this = camera, [this] = controller) uses
    -[0x5AD95C] when controller+0x2C8 bit 6 (lean left?) is set; the swap negates [0x5AD95C] and spoils the camera's
    cached left flag (+0x188 = 0xFF) for 4 frames so it recomputes. Other users of 0x5AD95C: 0x2361F2, 0x236CBB,
    0x237855 (camera resets). Not tested yet; 0.12 m may be only part of the shoulder offset.
- Camera keys tested: both work (user). Swap was slow while leaning left: the OTS camera moves by a blend at
  camera+0x18C (0x362730 start: [ecx+0x24] duration, +0x40 start time, +0x0C target; 0x362860 runs it); the flag-change
  path times it as distance / offset length, and a state-change path (0x237927, when [controller+0x124] vtable+0x1B4 is
  false) uses a fixed 1.0 s. Now a swap's blend started this frame is restarted at 0.2 s if longer; durations logged
  ("shoulder swap blend") to see which path leaning takes.
- **Shoulder offsets** (overlay, Recomp tab, Camera section): Right / Left Shoulder Offset, 0 to +0.1 m (was 0.5: user) (0 = the
  game's 0.12 m), added to that side's offset; camera_view.cpp writes [0x5AD95C] = (0.12 + offset) * side each frame
  and makes the camera recompute (0.2 s blend) when it changes. Stance camera values left alone (user: keep simple).
  SDK: GameInfo::values (GameValue: key, label, section, lo, hi, step, default, format, hint) = game sliders on the
  Recomp tab, saved as Settings::values, read with app::Value(i); the tab's Defaults resets them.
- **Menus, step 1** (menus.cpp, MenusFrame from the frame limiter hook): input::SetGameMenu(!Frame3D() || paused),
  paused = the game clock ([0x5DA048]+0xBC) unchanged 3 frames in a 3D frame (unverified). Runtime menu keys then
  apply (Enter/Space A, Esc/Backspace/right click B, arrows/wheel d-pad, Q/E shoulders); cursor free. Clicks off
  (SetMenuClick false) until GR2's menu items are found (step 2: hover and click). To check: whether B closes the
  pause menu; cutscenes in 3D with the clock running count as play.
- Menus step 1 tested: everything works (user), including the pause menu.
- **Later (user's list):**
  - Run inertia: ramp from walk to run speed over 1-2 s (and back). The stick can't do it (the game's speeds are
    thresholds); needs the soldier's speed/velocity code (candidate: controller +0x2BC vector) hooked for the player
    (+0x67C & 2). Watch the run animation and the accuracy while moving. A final addition.
  - Diagonal right walk: the soldier's body twitches over and over (on console too). Idea: the game picks the
    animation (forward / strafe) by the stick's angle; the keys give exactly 45 degrees, maybe right on the boundary
    between two choices so it flips. First test: nudge the keys' diagonal a few degrees (movement.cpp) and see if
    it stops; else find the animation choice and add hysteresis.
  - Only at Walk (not Run or Slow Walk). Test 1: walk/run diagonals tilted to 40 degrees: still twitched, reverted.
    So not the 45 degree angle. Next time: maybe the walk speed (85%) sits near a gait threshold on a diagonal, or
    the animation choice itself (add hysteresis). Tabled.
- **Audio (open):** user: many voices missing in play, gunfire sometimes missing, own gunfire very quiet. Static
  check: every game call into DSOUND (0x4E79E0-0x505F1C) reaches a named HLE function (jmp thunks 0x4E9083..97,
  0x4E9D6A/6F, 0x4EA3CF go to named stream methods; 0x4E7D3F/44 are XAudioCreatePcm/AdpcmFormat helpers; 0x4E8F23
  calls an import). So not a missing symbol: next an F9 sound record in combat.
- **F9 sound record (combat):** 192 buffers, 46 playing. Bins used: speakers 0/1/4/5, centre alone (2), 3D voices on
  crosstalk 6-9 (-10..-17 dB), and **send bin 25 alone (31 sounds)**. GR2's effects image (now logged per effect,
  SDK dsp_image.cpp): 0 gain (init), 1 filter in25->0x490, 2 [205DF40F9FE0159B] in26->0x4D0, 3 [A6C32F24B03C5008,
  340 bytes] 0x490->0x4B0, 4 gain 0x4D0/0x4F0->out0/out1, 5 mixer 0x4B0+0x4F0->out2 (centre), 6 reverb in10->out6-9,
  7 crosstalk in6-9->out0/1/4/5, 8-11 [205D...] in place on bins 27-30 (6, 0x3E8FA0: rate converters). So bin 25
  (radio voices, filter then effect 3) died at effect 3. **Fix (SDK):** Kind::PassThrough for those two hashes (input
  to output, added if flag 2). Effect 3 is likely a radio distortion: not reproduced. Untested.
  Own gunfire quiet: not explained yet (a centre-only sound? the user's output is 5.1 on an 8 channel device).
- Stereo output made no difference (user, stereo headphones). User: own gunfire inaudible; ambient (distant gunfire,
  helicopters) drowns everything; map dependent; mission 2 has loud sounds playing all the time. F9 now also lists
  every voice playing, loudest first (SDK dsound.cpp DumpRecentSound): volume, headroom, bins with mB, 3D mode,
  position, min/max distance, attenuation, submix; and the listener position.
- **F9 live list (mission 2):** ~30 mono sources at full level with **no mix bins of their own and an output
  submix** (SetOutputBuffer): the runtime mixed them into the submix *and* onto the default speakers (front L/R)
  at full volume: every distant 3D sound at 100%, drowning the rest. No voice uses DS 3D (3d 0): GR2 does its own 3D
  through the submixes' levels and crosstalk bins. **Fix (SDK dsound.cpp MixVoice):** a source with a submix and no
  mix bins of its own is heard through the submix alone (XACT sources set bins, so AARoaS unchanged). F9 now lists
  fed submixes too, and shows submix-only sources as 0. Untested. Centre-only (bin 2) full-level sources with a submix
  also seen (own weapon?): left as they are for now.
- Test: wall of sound remained. F9: the submixes are DS3D buffers (CTRL3D, bins 6-9 + 10); ~25 of them ~400 m away
  with min 20 / max 100 play at 20% each (DS3D holds the level past max distance), summing to the wall. **Fix (SDK):**
  DSBCAPS_MUTE3DATMAXDISTANCE (0x20000) honoured on buffers and streams: silent past max distance. F9 now logs each
  voice's DSBCAPS flags. If GR2 doesn't set the flag, next: compare with the console's behaviour (voice limit by
  distance? the game's own culling?).
- Test: wall unchanged, own gunfire audible but quiet, voices a bit better. F9 flags: GR2's submixes are 0x2010
  (CTRL3D | MIXIN), **no MUTE3DATMAXDISTANCE** (that SDK change kept, harmless). Many sources set their own bins
  (0/1/4/5 at 0 mB, or centre 2) *and* feed a submix: both were mixed. **Fix (SDK dsound.cpp DropSpeakers):** a
  source with a submix loses its speaker and crosstalk bins (0-9 except LFE 3); sends (10+) and LFE stay. Still
  open if the wall remains: ~20 submixes ~400 m away (min 20, max 100) at DS3D's 20% floor past max distance.
- **Learned from the other GR2 port** (ElKev118/xboxrecomp gr2-port, which emulates the APU; read via the web):
  - GR2's **rain is ~60 voices playing one drop sample** a few ms apart (16 ms tick). They detect "dense" voices:
    a 3D voice whose source sample base address has >= 8 voices playing it; it gets an "Ambience" gain (default
    0.6, slider 0-100%) plus a per-voice 0-20 ms delay (comb-filter ring otherwise). Our trace: ~20 submixes at the
    same two spots ~400 m away = the rain.
  - GR2's **reverb send (bin 10) is the loudest bin**, ~10x the direct pair; played dry it buried voices. They mix
    their own reverb at 0.08 and don't run the title's DSP effects.
  - Combat mix runs 3-4.6x full scale: master 0.5 (-6 dB) plus a limiter (ceiling 0.9, instant attack, 120 ms
    release).
  - A voice reaches only the bins its slots name (no duplicate to speakers): matches the DropSpeakers fix.
  - Rumble (helicopters, explosions) is 2 kHz LFE recordings stretched 24x: needs a low-pass or it rings.
  Plan (no chip emulation): in dsound.cpp, an Ambience gain on voices sharing sample data with >= 8 others (+ small
  delays), check the reverb level and add a master headroom/limiter.
- **Applied (SDK dsound.cpp, fixed values, no setting, per the user):** MarkDense each block: a buffer whose sample
  (data + play_start) is playing on >= 8 voices is "dense" (the rain) and plays at kAmbience 0.6 (its bins and its
  dry into the submix). Limiter on the speaker bins after the DSP: ceiling 0.9, instant attack, 120 ms release.
  Reverb left as the game's own I3DL2 effect (the other port's 0.08 was for its homemade dry reverb). Not done: the
  0-20 ms per-voice delay on dense voices (comb ring) - add if the rain rings metallic. Untested; tune the 0.6.
- **Freeze after blowing the bridge (mission 2):** main thread in 0x2E36F0's `while (GetStatus & PLAYING)` (0x2E3710)
  on stream B01679D0, again. Runtime gaps: Discontinuity on an empty stream stopped it only if it had played a packet
  (`active`); one started by Pause but never fed (`on`) stayed PLAYING; FlushEx with flags returned early the same
  way. **Fix (SDK dsound.cpp):** both stop a started-never-fed stream, for non-XACT titles only (AARoaS unchanged).
  Stream pause / flush / flush ex / discontinuity now noted in F9's history.
- Background gunfire/helicopters still too loud (user). F9 (no rain there): 3D submixes and engine streams at sane
  levels; every submix also sends 0 mB to the reverb (bin 10). **F9 now meters** (mean power over ~1 s, dB): direct
  (bins 0-9 before the DSP), reverb send (bin 10), output, after the limiter. Next: compare them in a loud moment.
- Freeze fix confirmed (ran past the bridge to 337 s; F9 history shows Discontinuity on empty streams from 0x2E350F).
- Meter (two F9s): direct -9.4 / -11.6 dB, reverb send -12.2 / -14.8, output -12.1 / -11.9, limiter idle. Overall
  level and reverb fine: the problem is balance (voices and own gun under the background). Try: effect 3 (A6C3...,
  before the dialogue mixer, likely a compressor) passes through at **x2 (+6 dB)**, SDK dsp_image.cpp Effect::gain.
  Tune by ear.
- Correction from the user: F9 press 1 was the **loud opening** (distant battle), press 2 the quiet after the bridge.
  Press 1: ~60 fed 3D submixes stacked at (0.8, 11.7, 375) and (2.2, 11.8, 371), ~400 m off, each 0.2 (past max 100),
  together near full scale. Press 2: those gone. **MarkDense extended (SDK):** >= 8 fed 3D submixes in one 2 m cell
  are dense too (x0.6, kAmbience). F9 tags dense voices. Lower kAmbience if still too loud.
- Dense cluster rule: "more balanced" (user). Then: own gun played a second and cut out (mission 2 after another
  mission). F9: the gun is stereo 2D (2ch 48 kHz, bins 0/1 + reverb, vol 0.71) and was still playing (7 shots);
  ~20 LFE only one-shots (bins 3@0, full level, slowed rumble) were playing too. **The limiter measured the sub**:
  its peak ducked the whole mix to silence. **Fix:** the sub is left out of the limiter's peak (it is dropped by the
  stereo downmix anyway; a 5.1 sub can still clip). GR2 buffers all point at the whole 5 MB bank and play a region
  (SetPlayRegion 0x2E273C then SetLoopRegion): handled. GR2 clears submixes with SetOutputBuffer(0) (0x2E24CA,
  0x2E25D7); sets them at 0x2E278D; submix bins 6,8,7,9,(10) via SetMixBins 0x2E2A60.
- Gun cut-out: fixed (user). **In-game hold menus with the mouse** (user: hold the button, pick with the D-pad,
  highlighting selects; mouse direction should hold the D-pad): SDK GameInfo::radial_menu_analogs (more buttons,
  a bit each) and radial_menu_dpad (the mouse's way holds the nearest D-pad direction instead of the left stick;
  movement keys still move). The runtime's radial menu already stops mouse look while the button is held. GR2:
  Inventory (B, analog 1). Other hold menus (Command on Y?) to add when the user names them.
- Hold menus work (user), but moving from one direction to another picked the first and closed the menu (same on
  controller): the game picks when a D-pad direction is let go. **Experiment (SDK keyboard.cpp):** while the menu
  is held nothing is let go: the last two directions pointed at stay held, a new direction is a new press, all let
  go with the menu button. All four face buttons now open menus (radial_menu_analogs 0x0F: A Reload R, B Inventory,
  X Vision, Y Command G). If the game reads held directions badly, next: find its menu code and pick on the menu
  button's release instead.
- Held-two-directions trick: works once only (a third direction lets one go: picked). User wants keyboard/mouse
  only to pick on the menu button's release, the controller left as the console has it. **menu_probe.cpp (F12 in
  play):** drives the Inventory menu through the pad (B held, left, left + up, let go), diffs memory for a small
  whole number steady per step and different for nothing / left / up (the highlight), logs 40 candidates, then
  repeats with findcam's write watch on the first, logging the game code that writes it.
- Probe run 1: 1060 candidates; the watched first one (0x5C05A4, 16/47/45) was a counter. Best match:
  **0x008A81C8: open 2, left 1, up 0, after 2** (a highlighted slot, back to 2 on close); also 0x008A92D8 (0/1/2/2).
  Probe now watches the first candidate back at its open value once closed, small, different per direction.
- Probe run 2: candidates moved (0x8A81C8 gone), the filter found nothing to watch. Stable across both runs:
  **0x00CF6BA8: open -1 (nothing highlighted), left 2, up 1, after 1 (keeps the pick)** = the highlight. Probe now
  watches it.
- Probe run 3: watch on 0x00CF6BA8 caught the writer: **0x67A30**, the hold menus' input handler (this = menu
  manager 0x00CF6B00, highlight +0xA8; event codes 0x2D-0x30 = D-pad -> slots 1,3,2,0; pressed -> 0x1A8890
  highlight; released -> **0x66790(slot, player)** pick, thiscall ret 8, at 0x67AD8).
- **Pick on release for keyboard/mouse only:** menus.cpp hooks 0x66790 and skips it when called from 0x67ADD while
  input::RadialMenuHeld() (SDK: a D-pad hold menu held from the keyboard). SDK keyboard.cpp: one direction at a time
  (the two-held trick removed); on the menu key's release its button stays held 120 ms, the last direction pressed
  again 60 ms and let go: the game picks it. Controller untouched. menu_probe.cpp (F12) still compiled: move to
  _to_delete once confirmed.
- Hold menus pick on release: **works perfectly** (user). Remaining before commit (user): Profile List menu
  stretched; name entry wheel (stick picks letters, ACCEPT in the middle on release) needs a keyboard solution;
  keyboard/mouse button glyphs as AARoaS.
- **Profile List stretch:** it draws a 3D soldier, so Frame3D() called it play. SDK screen2d::SetMenuFrame(bool):
  the game says a menu is up, Frame3D() false. GR2 (menus.cpp): no player view camera set up (0x53B45,
  widescreen.cpp g_view_setups) for 5 frames and the clock not still = front end menu. Logged "gr2: menus: front
  end". Untested.
- **Name wheel probe (F8 on Name Profile):** stick at A (up), C, Z (26 letters clockwise); finds k / k+2 / k+25,
  then watches it for the wheel's code.
- Test: Profile List still stretched: the front end's clock stands still like the pause menu (logged "paused"), so
  the clock condition kept front_end off. Dropped: front end = no 0x53B45 view setup for 5 frames (front end cameras
  come from 0x5389E, 0x1A7073/0x1A73BC soldier). Watch the pause menu. Name probe 1: 1 value moved +2 for C, failed
  my Z rule; now every candidate logged with its A, C, Z values.
- Profile List 4:3 and pause menu unchanged: **confirmed** (user). Name probe 2: 0x005C05B8 (A0 C2 Z2, input
  system, written by 0xCE870 every frame) and **0x82F678B8 (A0 C2 Z0)**, UI memory. Watch now skips < 0x01000000.
- Name probe 3: only the input system's 0x5C05B8 again; the wheel seems to keep no highlighted letter (it reads the
  stick each frame). Strings for the wheel are not in default.xbe (only update.xbe has "Special Characters"). Plan:
  detect the wheel by its textures (ring / ACCEPT) and find the button glyph textures for key icons in one texture
  dump (settings.toml dump_textures = true, set 2026-11-20; set back to false after).
- **Texture dump (2026-11-20, 129 textures; dumping off again):** button atlas **256x256 0c7947fb12cc4f4b**
  (A 208,206 / X 232,206 / B 208,230 / Y 232,230 / Start 232,182, 24 px; L and R on 128x128 c6fc01ec2e46e986 with
  a ring arc); name wheel's middle emblem **64x64 fb8e58ffd97307fa**, white arc 64x32 014821b7f83c27a1; controller
  diagram 128x128 727e4be9ddf08304.
- **SDK texturedumper::Watch / DrawnWithin / Drawn:** a game watches texture keys; the renderer (d3d12.cpp, Tex::key
  kept at LatchPackKey, Drawn at each bind) notes when each was drawn. Adding a watch re-keys every texture.
  (A sed mishap mangled texturedumper.cpp: restored from git, the bad copy in _to_delete\.)
- **Name typing (name_entry.cpp, pad hook):** wheel up = emblem drawn in 200 ms -> input::SetTextEntry; typed letter
  -> stick at (k * 360/26) clockwise from up, A, let go (70 ms steps); Backspace -> Y (Delete); Enter -> stick let go
  then A (ACCEPT); the runtime's other on-screen keyboard keys (L, R, X, Start) cleared. Letters only.
- **Key icons (key_icons.cpp):** AddMaker saves the player's atlas to replacement\@kbsrc\ (never on); GDI+ draws a 4x
  copy with key caps (AARoaS style) into @kbmenu (Enter, Esc, X, Y) and @kbplay (Reload, Inventory, Vision,
  Command, Pause Menu bindings; redrawn on rebinds); groups follow input::UsingPad and the game menu state.
- Test: key icons show (ENTER / ESC / Y) but menu backgrounds changed (brighter rectangular panels, striped top
  frame): the atlas also holds the menu frame and see-through panels; GDI+'s scaling faded the border texels.
  **Fix:** the 4x copy is done by hand as GPU bilinear (texel centres, clamp, premultiplied alpha).
- Typing on the wheel did not work (not looked into). User's idea instead, done: **the cursor points the stick** from
  the wheel's middle (0.5 W, 0.514 H; inside 0.15 H the stick is let go: ACCEPT), left click = A (menus.cpp
  SetMenuClick(NameWheelUp())). name_entry.cpp rewritten; SetTextEntry no longer used.
- Test: neither fixed. Wheel: no "name wheel" line ever: the watched emblem (fb8e...) shows only while a letter is
  lit, which needs the stick, which needed the wheel known. **Now watches the L / R icons (c6fc01ec2e46e986)**, up
  the whole time. Icons: the 4x copies were redrawn (9:13) with the hand-made bilinear; the background difference
  may be GR2's own animated menu wipe (tiled panels, segmented top bar) caught at another moment: to compare on one
  screen, switching device there.
- Confirmed: menu backgrounds change only while the keyboard icons are in use (the replacement atlas). Likely point
  sampled panels: any blending in the 4x copy changes the texels read. **Now an exact 4x block copy** (the nearest
  neighbour variant had never been built). Name wheel: detected in that run ("name wheel up" at 87 s).
- Exact 4x copy: **menu backgrounds fixed**; **name wheel with the mouse works well** (user). Left click now presses
  A in every game menu (SetMenuClick(true)), on the highlighted item: hovering does not move the highlight (would
  need each menu's item positions). Diagnostics still compiled: findcam.cpp (F11), menu_probe.cpp (F12, F8).
- **Start prompts follow the device (prompts.cpp):** shell\strings_x.res (UTF-16) "Please press START to begin."
  and "Press START to close." found in guest memory (searched every ~300 frames, up to 10 tries, done once found)
  and their START rewritten in place as ENTER (keyboard/mouse) or START (controller). Untested.
- Prompt swap test: still START. Found 3 copies, but at 5.7 s (search every 300 frames) after the title screen came up
  at 2.4 s: its text is laid out once. Now searched every 20 frames from the start (up to 200 tries), logged once.
  Live switching may then need the screen to be rebuilt. User wants hover / arrows navigation in menus later (the main
  menu's up / down arrows).
- Prompt swap by memory: still START (found at 2.6 s, the title up at 2.4 s; laid out as the file loads). User: just
  say ENTER always, as AARoaS (a PC port). **prompts.cpp is now GameInfo::patch_file:** shell\strings_x.res gets
  START -> ENTER in the two prompts as the game first opens it (kept in overrides\shell\strings_x.res beside the
  exe; the disc untouched). The memory swap version is in _to_delete\prompts_memory_swap.cpp.
- ENTER prompt works and Enter continues (user). But the start went from the front end at 2.4 s to 7.3 s: the SDK's
  patch_file read every disc file whole on first open (sound banks, movies) to offer it. **SDK GameInfo::patch_wants**
  (asked first with the path; only wanted files are read). GR2: PatchWants = shell\strings_x.res only.
- Still slow after patch_wants (5.7 s). Ruled out by unattended timed launches: texture replacement (custom_textures
  off: same), the Z: cache being rewritten (not). Cause: files.cpp's **second patch_file path, for the cache drive
  (Z:)**, also read every cached file whole (272 MB). patch_wants now asked there too; the overrides\ stand-ins are
  also listed once instead of matched on disk at every open. **Start back to 2.8 s** (front end), measured.
- **Diagnostics removed** (user): findcam.cpp (F11, write watch) and menu_probe.cpp (F12 hold menu probe, F8 name
  wheel probe) moved to _to_delete\GhostRecon2_diagnostics\ (bring back to search memory or watch a value again).
- **Main menu arrows with the mouse (menu_mouse.cpp, GameInfo::ui):** main menu = its logo strip (512x128
  2d40ac1bd675ccdd) drawn in 200 ms. Arrows measured at x +0.086 H from the middle, y 0.338 / 0.751 H (click area
  +-0.10 / +-0.05 H). A click there presses D-pad up / down (PressMenuButtons 90 ms) and menus.cpp keeps the A click
  off there. Beside each arrow, overlay icons (ImGui foreground, key icon colours): an arrow key cap and a mouse with
  the wheel lit and its direction; lit on hover. Keyboard / mouse only. Other menus' arrows not done yet.
- Main menu arrows and icons: **work, look great** (user). Then (user): a click accepts only on the highlighted item
  or the ENTER prompt (as AARoaS); left / right click icons right of Accept. **Done (menu_mouse.cpp rewritten):** list
  menus known by the green highlight bar (256x128 4ac2c96fc89f0f0d), so every carousel menu gets the arrows; boxes in
  heights: item x +0.08 +-0.33, y 0.538 +-0.05; prompt bar y 0.876: Accept x -0.09..0.09 (A), Back x -0.30..-0.16
  (B, not on the main menu = logo strip); icons: left click at x 0.19, right click at 0.27 (clickable too). The A
  click is the runtime's (SetMenuClick only there; anywhere on the name wheel). Other menu layouts (pause menu,
  Profile List) take Accept only on the prompt for now.
- Test: mouse icons showed on the title screen (no prompt bar) and the arrows / icons over the in-game Start menu's
  confirm dialog. **Now only on front end list menus:** menus.cpp passes menu && front_end; menu_mouse.cpp also
  needs the highlight bar drawn. Front end confirm dialogs over a list menu may still show them (not seen yet).
- Start menu in play: clean, but clicks no longer worked there (all mouse handling was off). Now: the list menus
  (highlight bar drawn) take the item / Accept / Back clicks in play too; the arrows and every icon only in the front
  end (MenuMouseFrame(in_menu, front_end)). Watch: its confirm dialog keeps the list's bar drawn behind, so a click
  in the item band there would be A (proceed).
- Start menu clicks and front end menu mouse: **work well** (user, 2026-11-21).
- Naming (user): their "start menu" = the title screen (Please press ENTER: nothing there); the "pause menu" = the
  in-play screen titled START MENU: it gets the front end's mouse layer too (arrows, icons, clicks). To do: its
  confirm dialog ("leave the mission?") keeps the list's bar drawn behind; texture dump on for one run to find a
  dialog-only texture (dump list saved before the run).
- Dump with the pause menu's confirm dialog: 160 new textures, all mission ones (terrain, signs, foliage); nothing
  dialog only: the dialog is drawn untextured (black box, border) with the font and the button atlas. Dumping off.
- **SDK texturedumper::WatchBoxes / DrawnBoxes** (user chose "find where things draw"): for watched keys, the boxes
  of the last whole frame's draws with that texture on stage 0, in the 4:3 canvas's clip space (screen2d::CanvasBox:
  the draw's positions through GameInfo::canvas_program). d3d12.cpp keeps stage 0's key (stage0_key_) and records
  after BindStageTexturesAndTargets; EndFrameBoxes at present. GR2 (menu_mouse.cpp AcceptShown): the mouse layer
  only while a button atlas draw centres on the prompt bar's Accept place (none during the pause menu's dialog).
  The first two menus' atlas boxes are logged ("menu mouse: atlas drawn at") to check prompts are drawn singly.
- Draw boxes work: pause menu and front end clean, the dialog shows nothing (user). Then (user): left / right click
  in the dialog, left click on the title screen. **Done:** dialog = list bar drawn and no Accept on the prompt bar;
  title = its big logo (512x512 3806a227e2dab436); there a left click anywhere is A (SetMenuClick via
  g_click_anywhere) and in the dialog a right click presses B too.
- Title click did not work: 3806a227e2dab436 is a stand alone logo, not on the title screen. Now the title picture
  1024x512 48d779863b944210 (or that logo); an unattended launch logged "title screen up" at 2.7 s. Dialog clicks:
  work (user).
- **Objective markers slid sideways in 16:9** (user, 4:3 fine): world tags placed by the game through the widened
  camera, then anchored by the runtime (Centre: x * 3/4). **SDK:** screen2d Canvas::Tag (position kept, shape narrowed
  about its own middle: the epilogue's pivot canvas.y = TagPivot), GameInfo::canvas_tag(texture key, uv box, clip box)
  asked in ClassifyProgram (wide, not a full layer); d3d12 Draw sets stage 0's latched key (textures_ by data address)
  before Classify (SetDrawTexture); screen2d TexCoordBox reads the first in-range float register after the position.
  **GR2 WorldTag (widescreen.cpp):** the button atlas's triangle cell (atlas px u 133..162, v 223..252, a guess);
  every atlas piece seen in play logged once ("atlas piece u .. v .. at ..") to find the real marker cells.
- Atlas pieces in play: u 0..256 v 0..240 (the ammo panel, one batched draw), u 49..69 v 131..151 at x -1 (the off
  screen pointer: stays anchored), **u 135..159 v 229..253 (the marker)**: the guessed cell ended at v 252, so it
  never matched; now u 133..161, v 227..256.
- Objective marker (blue chevron) now stays put (user). The teammates' markers (smaller lighter triangle) still
  slide: not from that atlas cell. WorldTag now logs every small piece once ("small piece <texture> uv .. at ..")
  to find them.
- Small pieces in play: radar (128x256 7f17631dba3c5287, top right), reticle, ammo panel, the off screen pointer;
  **no teammate marker**. Suspect: drawn with packed positions (ClassifyProgram's "positions unreadable" branch
  returns Centre before canvas_tag). That branch now logs each such draw once ("2d: positions unreadable: texture
  .. uv .. format ..").
- No draws with unreadable positions. The atlas piece u 49..69 v 131..151 was at x -0.97 one run and -0.57 the next:
  it moves with the world: **the teammates' marker** (the soft triangle, turned and tinted). Added to WorldTag's
  cells. The piece logs (small piece, atlas piece, positions unreadable) are still in: remove once confirmed.
- Teammate markers stay over the teammates: **fixed** (user). Marker diagnostics removed (piece logs in WorldTag, the unreadable positions log in screen2d).
- Not fully fixed (user, screenshots): distant teammates' markers sat off their targets, pulled together in pairs and
  clusters: GR2 draws several markers in one draw, and the Tag's single pivot (the draw's middle) narrowed them all
  toward the group's middle. **Now (SDK screen2d):** a tagged draw with more than 6 vertices is kept as the game drew
  it (positions exact, each piece 4/3 wider); a single piece stays Tag.
- Batched markers kept: better (over heads up close) but distant markers still slide (user). They look doubled (a
  triangle and a paler one): perhaps one draw from two atlas cells, so its uv box misses the cell. Atlas piece
  logging back in WorldTag (temporary).
- Atlas log with distant teammates: only the teammate cell (u 49..69 v 131..151) and the ammo panel: the distant
  markers are recognised; their placing is wrong. Temporary **F7** (menu_mouse.cpp, SDK screen2d::SetTagBatchMode)
  cycles tagged batches (> 6 vertices): 0 as drawn, 1 centred (x 3/4: right if the game placed them with its 4:3
  view), 2 a Tag about the group's middle. Logged "grouped markers: ..". Pick the one that holds, then hard set it.
- F7 comparison (user): **as drawn** best for the grouped (distant) markers: they stay on the heads, a little drift
  left. F7, SetTagBatchMode and the atlas log removed; batches stay Keep. Open: whether the remaining drift of
  distant markers also happens in 4:3 (then it is the game's own) or only in 16:9 (another camera for them).
- 4:3 is rock steady (user), so 16:9 only. The view camera 00A9A4D0 is set up three times a frame: from 0x53E99 and
  0x53EE4 (aspect 1.524, left 4:3 as "kept") then 0x53B45 (the view, widened). Now 0x53E99/0x53EE4 set ups (near 0.1,
  aspect 1.2..1.7) are widened the same way (widescreen.cpp kFromSetUpA/B); AO is still armed only by the others.
  To test: distant markers, plus water reflections, view edge culling, cutscenes for regressions.
- Correction: the 1.524 set ups (0x53E99/0x53EE4) only happen once at load; in play 0x53EE4 runs at 4:3 and was
  already widened. Change reverted. F7 read watch on the camera's FOV/aspect (marker_watch.cpp, now in _to_delete):
  no game code places markers from those fields (readers: 0x54A50 SetFov, 0x53AE0 viewport sets aspect = w/h then
  calls 0x360E0, 0x5B900 zoom compare, 0x63510 size/LOD const/fov). So markers use the widened matrices.
  Screenshots: distant (batched) markers now sit right even near the edges; a close one sits ~30 px off its head
  near the centre: an error growing with closeness, not with distance from the centre, i.e. a camera position
  (parallax/lag) mismatch, not FOV. Open: does the close offset also happen in 4:3?
- 4:3 check (user screenshot): the close teammate's marker sits off its head to the right in 4:3 too, so the close
  offset is not the widescreen's. Likely the game's own: markers placed from a camera without the over the shoulder
  offset (the camera sits right, so near heads show left of their markers). The 16:9 drift itself is fixed.
- Confirmed on a real Xbox (user): the close marker starts over the head and drifts off the same way. The game's
  own behaviour; not pursued. Markers closed.
- **Tip box text out of its box in 16:9** (user): GR2 places 2D piece by piece (canvas_runs off), so the short last
  line ("your HUD.") sat left of the middle and went to the left edge. screen2d now keeps this frame's panels (a
  piece >= 0.3 x 0.1 clip, on screen, under half the height) and a later piece wholly inside one takes its anchor.
  Confirmed (user): the tip box's lines stay in it, the HUD unchanged.
- **MSAA seams** (user, screenshots: a line down the ammo panel's left side, dashes either side of the radar's N,
  lines along the water's tile edges; any MSAA level). Cause taken as the classic one: edge pixels whose centre lies
  outside the triangle read the texture coordinates extrapolated past the edge (the HUD atlas's neighbouring cells).
  SDK shaders.cpp: tc0..tc3 now `centroid` (no change with one sample). The shader cache recompiles once. To test.
- Centroid fixed the HUD (user). Water lines stayed: the water is built patch by patch in the frame sized offscreen
  target 0x83459000 (MSAA because frame sized), then laid over the frame; hairline cracks between patches catch
  samples that stay clear. SDK d3d12.cpp: draws into an MSAA colour target never presented get every sample at the
  pixel centre (programmable sample positions, ID3D12GraphicsCommandList1::SetSamplePositions) so they rasterize as
  one sample; the frame keeps MSAA. Logs "programmable sample positions yes/no" and each such target once. Caveat:
  depth written with the normal positions is tested with centre ones there (undefined by spec; watch for artefacts).
- First try took the frame buffers (0x83720000/0x8384C000) for off screen too: MSAA gone (user). Presented
  addresses are now compared without the 0x80000000 bit; logs "presents ..". Real cause of the water seams (capture
  102215): each patch is built in 0x83459000 (first pass writes depth LESSEQUAL, the rest EQUAL), then laid over the
  frame by its own full screen quad (SRCALPHA). An edge pixel half covered by each of two patches is blended at about
  half twice, leaving ~25% of the riverbed: the dark line. Centre samples in the water target fix that.
  Confirmed (user): water lines gone, MSAA on the scene back. Log: presents 03720000/0384C000; only 83459000 centred.
- **AO does nothing: found** (F9 with AO on): armed (C) and run (A) at the right point, just before the depth clear
  that precedes the player's model (`... o Z A o5 b5 ...`), the projection accepted (0.75 1.333 1.0004 1 / -0.1 0).
  The SDK's AO radius was a constant 80 world units (Unreal's ~1.5 m); GR2 is in metres, so it searched 80 m.
  New `GameInfo::ao_radius` (default 80), GR2 1.5. Note: the player's own model is drawn after that clear, so it
  gets no AO (like AARoaS's weapon).
- Still nothing (user, even 200%). New skip log: AO ran with target 03459000 at 256x256 (the colour remap table) and
  no depth: GR2 makes the world ending depth clear with that table bound. SDK d3d8.cpp: the occlusion now goes over
  the world's own targets and viewport, remembered from the last depth writing draw into a presented frame buffer
  since arming (g_ao_frames, filled at Swap; the water picture also writes depth, so it must not count). Possible
  next issue: the water composite (flat, no depth) may set AO off mid world where water shows.
  Confirmed (user): AO works in play, nothing amiss in a short test.
- **AO by the view** (user): F9 traces `Z C3 f5 o44 b2 o b2 o Z A o5 b9 ...` (AO shown) vs `... o29 b2 o b2 o Z o5
  b9 o b2 n b2 U8 u57 A f10` (none): the world, a depth clear, then the player and effects. The clear sets AO off
  only after kWorldDraws (48) draws since arming; facing away from the team the world was 35, so AO ran after the
  player over cleared depth. New `GameInfo::ao_world_draws` (default 48), GR2 8.
- ao_world_draws 8 put AO before the grass (geometry only; user). Capture 161500 (facing away): world 0-115 into
  03720000/035F4000; 0116 depth clear of the **300x300 shadow map** (rt = ds = 03459000), shadow drawn and multiplied
  onto the scene (0117-0131); water patches with their composites (0142, 0153: flat, t0 = the water target); then
  the **grass** 0154-0172 (DrawVerticesUP quads: opaque writing depth, then a blended LESS pass); then the rest, HUD.
  SDK d3d8.cpp: a clear of another depth buffer than the world's neither runs AO nor releases held particles; a flat
  draw whose texture is a target the game drew into (a composite) does not end the world. GR2's ao_world_draws line
  removed (field kept in the SDK, default 48). Expected: AO at the HUD's first flat draw, after the grass.
  Confirmed (user): AO stays on in every direction.

## Draw distance (2026-11-21)
- The game registers ~300 tuning values by name (call 0x1C000: push type, push variable, push name string; ecx
  0x5B73E0), frametimecap among them. Listed from the generated code + the XBE's strings (scratch scripts). Useful:
  modelProjSizeScale 0x57B24C (1.0), modelProjSizeLimit 0x57B248 (FLT_MAX), PixelSizeNoDrawModel/Mesh 0x57B250/4 (2),
  PixelSizeEnable 0x57B158 (1), PixelSizePixelDiffuse/PixelSpecular/VertexSpecular/Env 0x5AB5E4.. (7),
  grassdistalpha 0x5AE470 (10), grasswashradius 0x5AE468 (10), hidecharacterdistance 0x5AD97C (0.15),
  decalDropOutDistance 0x5AE4D8 (50), decalFadeBeginDistance 0x5AE4DC (10), projShadowDistFadeStart/End 0x57B068/C
  (10/15), projShadowFarMult 0x57B074 (100), shadowMapFadeStart/End 0x57B0A4/8 (15/20), textureMipBiasLevel 0x5AC354
  (-1), textureAnisoLevel 0x5AC358 (2), drawFoliageNodes 0x57C39B, showForestTrees.
- New sliders (Graphics): Level of Detail = modelProjSizeScale x1..4, Grass Distance = grassdistalpha 10 x1..4,
  written each frame in hooks.cpp's frame limiter hook. Untested: whether each does what its name says.
- User: Level of Detail worked in reverse (4x nearer), Grass Distance did nothing, and the sliders sat in a new
  section at the bottom. Now: modelProjSizeScale = 1 / slider (1x..4x -> 1..0.25). Grass slider removed:
  grassdistalpha only marks near cells for the second alpha pass (0x26CC4F); the grass reach is the grass object's
  [+0x218] * [+0x21C] (0x26CBBB), to look at. SDK menu.cpp: a game slider whose section is one of the overlay's own
  (Display, Graphics, Audio, General) is listed at that section's end (GameValuesIn).
- Level of Detail confirmed (user: "works beautifully"). **Grass Distance** (value 3, grass.cpp): the grass object
  keeps the level's distance at +0x218 and a multiplier at +0x21C. Its per-frame draw 0x26DFF0 calls 0x26C080 (sets
  +0x21C = 1, picks the grid cells around the camera from +0x218), then the cell pass 0x26C6A0 (cells nearer than
  +0x218 * +0x21C, 0x26CBBB; edge fade scaled by +0x21C, 0x26B889). Hook: +0x218 scaled during 0x26C080 then put
  back, +0x21C set to the multiple after it. Logs "gr2: grass reach". Unknown: a cap on cells/geometry (grass
  buffers are fixed memory types); watch for missing patches or a crash at 4x.

## To do: remaining menus (user, 2026-11-21, for later)
- Menus still without left click support, and glyphs not yet keyboard ones (user screenshots): the After Action
  Review's high score dialog (Press ENTER to continue: no click), Select Map (list arrows, Accept/Back), Load Campaign
  (list, plus **X Create New** and **Y Delete** still show pad letters), and the **Menu** prompt with the ▷ (Start/
  play) icon on these screens. Same approach as menu_mouse.cpp / key_icons.cpp (click spots by the button atlas,
  key icons for X/Y/Start).
- Grass Distance confirmed (user: "working perfectly"). AO in grass still stopped a few metres out: grassdistalpha
  (10 m) decides which cells get the solid depth writing pass (0x26CC4F); farther grass is blended only, no depth,
  so no AO. New slider **Grass AO Distance** (value 4): grassdistalpha = 10 x 1..4, set each frame in hooks.cpp.
  To test: AO farther into the grass; whether far grass looks harsher cut out; cost.
- Grass AO Distance raised to 8x (80 m) on request. The level's grass reach logged 30 m (x4 = 120 m).
  Confirmed (user): all working, game looks great.
- **Remaining menus (started 2026-11-21)**: menu_mouse.cpp now takes a menu from the button atlas's icons: Accept's
  icon on the bar = a menu (not only the green list bar's carousel); icons but none there = a dialog (left click
  anywhere A, right B: the After Action Review's "Press ENTER to continue"). Picture list screens (Select Map, Load
  Campaign: Menu icon at x -0.52 on the bar, no list bar): arrows at x 0, y 0.249 / 0.787, the picture and text a
  click on A, Menu a click on Start, X and Y prompts clickable from their icon to the next; the mouse icons go above
  Accept and Back when prompts sit right of Accept. Menus' Start key: Tab (SDK core/keyboard.cpp), its icon a TAB cap
  (key_icons.cpp). Logs "gr2: menu mouse: icons at ..." for each new prompt arrangement. Positions from screenshots:
  to check in game.
  Confirmed (user): the remaining menus work with the mouse and Tab (tested before commit d382091).
- **Scoreboard** (Back / Tab in play; user): (1) its rows were stretched: bands 0.86 of the width count as "across"
  (2 * kFill) and were kept full width. SDK screen2d.cpp: with canvas_inset_menu, an across band short of the sides
  and on screen up and down is Centre (4:3). (2) Tab opened and closed it in one press: the scoreboard pauses the
  game, the keyboard switched to the menu layout and Back let go at once. SDK keyboard.cpp: keys held from play into
  a menu keep pressing their play buttons until let go; and Back / Start play keys the menus do not use (Tab) keep
  working in menus, so Tab closes it again. The menus' Start key moved from Tab to **M** (icon too).

## To do (user, 2026-11-21, for later)
- The menus' arrow key and mouse wheel icons (menu_mouse.cpp, drawn beside the list arrows) **flicker and change
  place**. Likely causes to check: the layout picked per frame flips between the carousel (green list bar,
  Drawn(kListBar) within 200 ms) and the picture list (Menu icon on the bar), or Accept's icon (AtlasIcons, last
  frame's boxes) missing in some frames so the icons drop out; fix by holding the layout for a few frames / taking
  the arrows' place from the screen once per menu.

## To do list (user, 2026-11-25)
Menus and cutscenes:
- Menu arrow / wheel icons flicker and move (above).
- Skip a mission's opening cutscene with a left click.
- Cutscenes sometimes vibrate (shake oddly).
- Choosing the loadout at a mission's start with keyboard and mouse (the user has an idea for it).
Graphics:
- **Rain streak with Grass Distance above 1x** (second mission, raining; user screenshots): long fixed streaks
  hang in the air and float in the environment; gone at 1x. Suspect: the rain (or its splashes, rainsplashrange)
  shares the grass object's fields or draw storage, or more grass cells overrun a shared buffer.
- **AO through smoke** (DONE 2026-11-26, see "AO through smoke" below; cutscene over the destroyed bridge: the logs' AO shows through the smoke; same as AARoaS
  had): smoke drawn before AO, or not held as particles.
- **Random darkening**: the screen goes darker for a while then back (sometimes on death); user screenshots of the
  same street, dark and normal: the HUD missing in the dark one (a cutscene or death view?).
Controls:
- Run inertia; walk-diagonal twitch.
Audio:
- **Audio issues** throughout the game (not only one mission): to address.
- Icon flicker (1): menu_mouse.cpp now holds each thing seen in the last frame's atlas icons (Accept, any icon, Menu, X, Y, Back, prompts right of Accept) for 250 ms, so a frame with empty or partial boxes no longer drops the menu or flips the layout. To test.
  Real cause (user video, Single Player): while the carousel scrolls it stops drawing its green bar, and with the Menu prompt up it looked like a picture list; the arrow icons jumped there and back. The layout (none / carousel / picture list) now changes only after the new one has held 700 ms.
  Profile List (user): its icons waited 0.7 s in the carousel's places first. Now a layout change with different prompts on the bar (a hash of the bar icons' places; the Profile List adds X and Y) is another screen and switches at once; the same prompts (a scroll) still wait 0.7 s. Single Player -> Select Map has the same prompts, so it still waits.
  Select Map / mission selection still waited (same prompts). Now the layout waits only within 1.2 s of a scroll input (Up/Down keys, the wheel, a click on an arrow): the carousel drops its bar only when scrolled, so otherwise the change is a new screen, switched at once.
  F7 dump (SDK screen2d::DumpDraws, logs '2d dump:' lines; F7 binding removed again): the chevron arrows are drawn from the button atlas (cell u 0.527..0.645 v 0.281..0.367, 12 verts), Single Player x 0.024..0.149 y 0.318/0.730, Select Map x -0.064..0.061 y 0.226/0.763. menu_mouse.cpp now takes the arrows' boxes from the atlas icons (0.09..0.17 wide, 0.03..0.06 high, above the bar; held 300 ms) and puts the arrow key / wheel icons right of them and the click spots on them: no layout guess for the arrows. The layout (debounced) still picks the item and Menu/X/Y spots.
  Arrow icons confirmed placed right (user). The chevrons bob, and the icons bobbed with them: each arrow's place is now held at the middle of its bob (Anchor: lowest and highest centre seen while it stays within 0.04 and the same x).
- **Skip cutscenes with a left click** (2): any button skips (user), but a click is Fire (RT) in play, which does
  not. SDK: d3d::Letterbox() (d3d8.cpp: a depth writing world draw into a full width, short viewport, y >= 20,
  h <= 420, this frame or the last); keyboard.cpp applies PressMenuButtons / PressMenuAnalog in play too.
  GR2 menus.cpp: in play with a letterbox, a left click presses A (90 ms). Logs "gr2: cutscene up/over". To test;
  also confirms whether cutscenes are letterboxed by viewport (if the log never says "cutscene up", they are not).
  First try did not skip: the log showed the mission's opening cutscene counts as the front end (menu input, 'no play view'), so the play-only check never ran. Now menu_mouse.cpp: a menu showing no button prompts (no atlas icons for 250 ms) and not the title is click-anywhere = A ('gr2: menu mouse: no prompts'). menus.cpp logs 'gr2: letterbox on/off (menu/play)' to learn whether cutscenes are letterboxed by viewport.
  Confirmed (user): a left click skips the opening cutscene.
- **Equipment Setup with the mouse** (to do 4; user's design): known by its prompts (Accept and X Squad Details, no
  Back, no arrows; logs "equipment setup up"). Slots from the screenshot (heights from the middle): up -0.16..0.16
  y 0.30..0.484, down y 0.613..0.80, left -0.25..-0.067 y 0.39..0.71, right 0.064..0.247. Hovering a slot presses its
  D-pad way once (highlight); a click is A (opens it, again takes the choice; hovering then presses nothing); the
  wheel steps left / right there (SDK input::SetMenuWheelSideways); Accept on the bar as before. To test: whether a
  D-pad way picks that slot outright, and whether Accept advances.
  User: the D-pad way picks the slot outright (no A), so hovering picked at once; the wheel did nothing. Log: picking a slot opens a choice screen with Back and two small icons at x +-0.21, y 0.207..0.249 (no longer 'equipment', so the wheel stayed up/down). Now: hover does nothing; a click on a slot presses its D-pad way; the choice screen (those two icons) has the wheel sideways, the icons clickable left / right, a click on the middle (-0.27..0.27, 0.29..0.81) A. Logs 'equipment choice up/gone'.
  Three stages (user): slot (its D-pad way opens it), class (top slot only), weapon; A advances each. A slot's click went on to the weapon stage: the runtime's click is held-based, and the button still down when the class screen came up pressed A there. The choice screens' middle is now its own spot (kSpotPick) pressing A only on a fresh press; side arrow spots widened to x +-0.15..0.34 (drawn at +-0.28).
  'Works well enough' (user). A slot with no choices (the rocket launcher) has no side arrows, so the middle click was off there: now any screen with Accept, X and Back (no arrows) takes a fresh middle click as A (slot_open). Also true on Profile List / Load Campaign (X Create New + Back), where a middle click accepting matches their item click.
  Still stuck (user screenshot): a slot with no choices shows exactly the setup's own prompts (Accept, X; no Back, no arrows), so it cannot be told apart. Now the slot last opened by a click, clicked again, is A (g_slot_opened; forgotten on leaving, on a middle or Accept click, and on Enter / Space / Escape).
  Confirmed (user): Equipment Setup works with the mouse.

## Audio: distant sounds (2026-11-25)
- User compared with the console: at mission 2's start (rain) only the rain and some thunder are heard; ours plays
  loud gunfire and a helicopter: distant sound leaking. Earlier F9s: ~60 fed DS3D submixes ~400 m away (min 20,
  max 100) each at 0.2 = min / max (DS3D holds the level past max distance).
- The SDK ignored IDirectSound_SetRolloffFactor (and the stream's): attenuation was min / d, factor 1. Now (SDK
  dsound.cpp Attenuation): min / (min + factor (d - min)), d held at max; the listener's factor g_rolloff, a
  stream's own if it set one. Logs "dsound: listener rolloff factor", "stream rolloff factor", "distance factor".
  To test: whether GR2 sets a factor at all (if no log line, this is not the console's difference: next suspects
  a voice limit by priority, the console's HRTF/3D voices culling, or the game's own sound culling).
- Test: no rolloff, distance factor log lines: GR2 never sets them (change kept, no effect here). Next suspect: the console's 64 hardware 3D voices (a CTRL3D buffer past them fails to be made there, so the distant battle may never play on the console). Diagnostic (SDK dsound.cpp Note3DVoices): logs 'dsound: N 3D voices alive (M submixes)' at each new high (every 8, then each past 56).
- 3D voice count: exactly 64, all submixes made once at start (GR2's own pool): within the console's limit, theory dropped. Next: the SDK ignored SetI3DL2Source (buffers and streams), the title's per-source direct / room levels with obstruction and occlusion (terrain in the way). Now (SDK dsound.cpp SetI3DL2, BinScale): direct = lDirect + obstruction HF x LF ratio + occlusion HF x LF ratio (mB) on speaker and crosstalk bins; room = lRoom + occlusion on the sends; HF filtering not done. Logs the first 16 'dsound: I3DL2 source' with a cut. To test at mission 2's start.
  Result: GR2 does send I3DL2 sources (e.g. direct -100, room -400, obstruction -2000 x 0.30). User: gunfire heard at first, then damped quickly as the camera came down to the player and went almost silent.
  Retest (user): not fixed: the opening gunfire trailed on longer, and running through the level a loud gunfire boom comes now and then before it goes quiet. Need an F9 right after a boom (the live voice list: which voice, its level, I3DL2 direct/room, distance).
- F9s (many, user): the only loud distant sounds are always the same 50-60 submixes ~410 m off (two points), each 0.126 after the I3DL2 levels: the distant battle; booms = gunfire fed into them. GR2's I3DL2 says obstruction -2000 mB HF x 0.30 LF: lows -6 dB but highs -20 dB; we cut the lows only. **Added (SDK dsound.cpp):** v.i3dl2_hf = 10^((direct + directHF + obstruction HF + occlusion HF - lows)/2000); MixVoice splits each channel with a one pole low pass at 5 kHz (I3DL2's reference) and scales the highs by it. To test: the distant battle should become a dull rumble.
  HF filter: no change (user). Next: the sources feeding those submixes (their own volume, I3DL2, routing): need an F9 during the distant gunfire (the last captures were overwritten by a run without F9).
- F9 feeders: the ~60 dense submixes at ~371/375 m are fed by one drop sample on many voices: they are the **rain**, not the battle (the earlier distance/I3DL2/HF work turned the rain down). The battle candidates: 3 non-dense 3D submixes ~370 m off (min 30, max 2000, att ~0.07, i3dl2 0.45) and two 2ch streams panned by the game (crosstalk bins, vol 0.2-0.3). Temporary F6 (hooks.cpp -> SDK dsound::SetMuteGroup): mutes 1 far 3D submixes (min >= 25, not rain), 2 stereo panned streams, 3 the rain, 0 none; logs 'dsound: muted ...'.
- F6 test (user): group 2 (the 2ch streams) is the **rain**; group 3 (dense: the ~60 submixes ~400 m off, min 20 max 100, fed by a repeated sample) is the **distant battle** (my labels were reversed); group 1 nothing. On the console the battle is silent. **Fix:** new GameInfo::sound_fade_past_max (SDK dsound.cpp Locate): a 3D voice past its max distance fades to silence over another quarter of it (DS3D holds the max-distance level); GR2 on. F6 (temporary) still in hooks.cpp. Also noted: with the rain muted the battle sounded broken up / distorted at times (look at later).
- Fade past max: 'MUCH better, almost perfect' (user). A loud gunshot still comes through now and then: both F9s show the loudest 3D sounds right by the listener (2-9 m: a submix at the player's own spot heard 1.0 at 45.8 s, others 4-9 m, i3dl2 ~1, min 2.2 max 2000), no distant ones. So these are near sounds (the player's or a teammate's), not leakage; asked the user whether teammates were firing.
  User: the shot came twice, moments before real gunfire broke out between the team and the enemy; will retest with a clean sample (F9 at the shot, ideally before any firing starts).
- Clean sample (user: no one firing, mission start; 'the same gunfire sound I've heard the entire time', loud, distorted): every F9 has as loudest 1ch 44.1 kHz buffers (dense, fed into a submix) that also send **bin 25 at 0 mB** (heard 1.0); output -8..-10 dB vs direct -17..-19: the effects path adds it. Bin 25 -> effect 1 filter -> effect 3 (A6C3..., passed through at x2 +6 dB, our guess) -> effect 5 mixer -> centre. Suspect bin 25 is not (only) radio: the console's effect 3 likely tames it. F6 now has group 4: bin 25 muted for every voice (see what else goes: radio?).
- F6 (user): groups 3 (dense battle voices) and 4 (bin 25) both silence the shot: a distant battle source's own bin 25 send (0 mB) skipped its submix's distance. **Fix (SDK dsound.cpp MixVoice):** a source feeding a 3D submix has its sends (kFirstSend up) scaled by the submix's place (BinScale of Locate(*sub): distance, fade past max, I3DL2 room). F6 still in.
  Confirmed (user): 'perfect now, pretty much matches the Xbox'. F6 mute diagnostic removed (hooks.cpp, dsound.cpp); rebuilt. Kept: rolloff factors, I3DL2 source levels + HF split, fade past max (GR2), submix level on a source's sends, the 3D voice count log.

## Deliberate hold for hold-menu keys (2026-11-25)
- User: a quick R (Reload, A) tap sometimes opened the A hold menu. Likely the game counts the hold in frames (short at 90-200 FPS). SDK keyboard.cpp: a key bound to a radial_menu_analogs button presses it only once held 300 ms (kMenuHoldMs); let go sooner, a 60 ms press is sent (a tap); RadialOpen (mouse steering) only after the 300 ms too. Applies to R, the Inventory key, V, G (and their mouse binds). To test.
- Works (user), but Inventory (middle mouse) felt slow to open. Now only the buttons in the new GameInfo::radial_tap_analogs get the 300 ms hold (GR2: 0x01, A = R Reload); Inventory, Vision, Command open at once as before.

- 2026-11-27 (user): R stays at 300 ms; the other hold-menu keys (B Inventory: middle mouse / 2, X Vision, Y Command)
  now also wait: Vision and Command 150 ms, Inventory none (200, 150, 100 for all and Inventory 50 tried first; a quicker tap is a short press). SDK GameInfo::radial_hold_ms[8] (0: 300); GR2
  radial_tap_analogs 0x0D, radial_hold_ms {300, 0, 150, 150}. Confirmed (user): feels perfect. Follows the action, not the key (any rebind).

## Rain streaks with Grass Distance > 1x (2026-11-26)
- The grass's fade (0x26B840..: [type+0xB4] x the multiplier +0x21C, which Grass Distance sets) is loaded into vertex constant c7 (hw 0x67) via 0x42DA30 = D3DDevice_SetVertexShaderConstant1Fast (HLE'd by the SDK): (distance, 1/d, 0.5/d, [type+0xB0]). It stays loaded after the grass; suspect the rain's shader reads c7 too and got the farther fade (streaks). grass.cpp hooks 0x26DFF0 (the grass draw): if c7 changed during it and k != 1, loads c7 again at 1x (d/k, x k, x k) through 0x42DA30. SDK: d3d::VertexConstant(reg, out) reads a constant back. Logs 'grass fade c7 put back'. To test in mission 2's rain at Grass Distance 2-4x.
- Test (user, overlay steps): grass appeared floating in the sky with the streaks from 3.5x (105 m), more at 4x: the streaks are **grass**, not rain. 0x26C080 clamps the cell window to the grid, so not out of bounds; ~100 m looks like the limit of how the grass's positions are kept. **Fix:** grass.cpp caps the reach at 95 m (k <= 95 / reach; logs 'grass reach R x k (= m)'). The c7 reset and SDK d3d::VertexConstant were removed (wrong lead).
  Cap switched off again (commented in grass.cpp) for the user's comparison: they believe grass rendered past 100 m without trouble. The log line 'gr2: grass reach R x k (= m)' gives the real reach per level.
- Comparison (user): grass draws past 100 m fine in both shots: the 95 m cap stays off. The streaks only appear at one spot on the map. Grass internals: the cell pass flags cells (bit 0 visible, bit 1 near, via 0x26BA70; bit 2 'has grass' read at 0x26D6A5) in [grass+0xF4] per (row * (cols+1) + col); the corners come from a 2D grid transform (+0x4C..+0x6C). The draw (0x26D5xx..) writes the blades straight into the push buffer (0x417FC / 0x40001818 inline vertices) per grid point from (col, row) and per-point data: the floating blades are bad per-point heights in cells never reached at 1x. Not yet decoded; a cell list on F9 alone would not show the heights.

## AO through smoke (2026-11-26)
- F9 (95.5 s): 'Z C3 f5 o519 ... U23 u48 A f10 U C': 48 particle draws (DrawVerticesUP, blended, no depth write; the 07480629 kind among them) held and drawn after AO, as in AARoaS. So in that frame smoke is over the AO (only translucent smoke lets it show, which is right). Unclear whether the press was in the bridge cutscene: if its smoke is drawn as vertex buffer draws (b, not held), AO would land on top of it there.
  User: the press was in the bridge cutscene. So the smoke there is already drawn after AO; what shows is AO under translucent smoke (the order is right). A fix would be a smoke coverage mask: draw the held particles' alpha into a mask before the AO is applied and fade the darkening by it (renderer work: held draws into a separate target with an alpha-only shader).
- Another mission (user screenshot + F9, 85.1 s): trees behind mortar smoke look ash covered. Trace 'Z C3 ... u6 A f10 ...': only 6 particles held; the smoke puffs are DrawVerticesUP, blend 302/303, **ZENABLE 0** with the zwrite flag on, through the world program: HoldsParticle skipped untested draws (the AARoaS briefing map rule), so the smoke went before the AO. **Fix (SDK d3d8.cpp HoldsParticle):** an untested blended draw through a 3D vertex program (not screen2d::ProgramCanvas) is held too, its zwrite taken as off. Also (SDK d3d12.cpp): vertex program fog now gives the AO fade its distances from c13 (linear c13.y..c13.x), where it had none.
  Test (4 F9s): smoke held when it builds up (u31, u28 before A): the smoke fix works. AO flashing / breaking as the view turned came from the c13 fog reading (log: fog end 0.1-0.3, so the AO faded out wherever those draws set it): **reverted** (c13 is not fog distances in these programs).
- Still soot behind smoke (user screenshots): smoke drawn over the AO only hides it where opaque. **Smoke mask (SDK, user chose this over a distance fade):** d3d8.cpp RunOcclusion: when particles are held, SmokeMask clears a frame sized LIN_A8R8G8B8 surface (NewSurface, made once per size) and DrawHeld(&mask) draws the held particles into it, colour write alpha only (0x01000000), kept held; Backend::Occlusion(s, p, smoke) (render_thread.cpp carries the surface); d3d12.cpp resolves it (Single) and binds it as t2 of occlusion_apply, whose darkening is scaled by 1 - mask alpha. Logs 'd3d8: smoke mask WxH' once. The c13 fog attempt was reverted. To test.
  Test: no change, and the log had no 'smoke mask' line: with 22 'u' draws before A, nothing was held (g_held_n 0), so the mask never ran. HoldsParticle now logs on F9 why a blended draw is not held ('draw trace:   not held: ...').
- F9 'not held' log: 26 x 'untested, program 1 canvas 1': GR2 draws the smoke through a screen space program (screen2d::ProgramCanvas, as its HUD), so HoldsParticle refused it. Now any untested blended draw through a vertex program is held (canvas or not): the HUD comes after the occlusion (its first flat draw runs it) and nothing is held after it. Watch: HUD pieces or markers drawn mid-world would now be held (drawn after the AO, in order).
- Mask made (log 'smoke mask 640x480') but no change: in the frame AO ran early ('U A T u13 f10': the 'after' rule on an alpha tested blended layer), so the 13 smoke draws came after it unheld and the mask was empty. **Two-stage AO (new GameInfo::ao_smoke_mask, GR2 on):** RunOcclusion only works the occlusion out (Backend::Occlusion stage 1: occlusion + blur kept in ao_[1], constants kept), sets g_ao_pending; particles stay held while pending; layer/after triggers no longer release; at the world's end (screen space or flat draw, depth clear, Swap: ReleaseParticles -> FinishOcclusion) SmokeMask draws all held particles into the mask and stage 2 lays the kept occlusion faded by it, then the particles are drawn. render_thread.cpp carries the stage (Cmd a). Without the flag (AARoaS) unchanged.
- User A/B (AO off vs on, same view): trees hidden by the smoke with AO off, dark tree detail through it with AO on: AO it is. Trace shows the two-stage order working (A ... u15 held ... f10). Suspect the mask's density: drawn with each puff's own SRCALPHA/INVSRCALPHA, the alpha channel got a^2 per layer (30% puff -> 9%). Now the mask draws use ONE/INVSRCALPHA (coverage a + d(1-a)).
- Coverage blend: better, still showing (user; objects' AO right). With AO off the trees show faintly through this smoke (it is part transparent); the AO's dark edges stand out more than the faint trees. occlusion_apply now keeps (1 - mask)^3 of the darkening (40% see-through -> 6%).
- Leak varies by frame (user, F9 x4: one fine, three leaking): all four traces identical ('... U A T u6 f13'), the 6 held puffs masked; so the leaking smoke is drawn another way: vertex buffer / push buffer blended draws (b runs after the world, before A) are never held. **MaskAlso (SDK d3d8.cpp):** while the occlusion is armed or pending (ao_smoke_mask), a draw blending over (dest INVSRCALPHA), not writing depth, through a vertex program, is drawn into the mask too, right after itself (DrawVertices, DrawIndexedVertices, push buffer arrays); multiply passes and the HUD left out. MaskFor clears the mask once per frame; FinishOcclusion uses it when anything went in.
- Instrumented F9 (m = drawn into the mask in place, F / 0 = occlusion laid with / without mask): 4 leaking frames '... U A T u6 F f13 ...': **no m** (no in-place draw qualified), mask used with the 6-7 held puffs only. The 2d trace after F: six full screen layers through a screen space program (74581ABE2532D7FF) blending over the view, textures 03459000 (the off screen picture, as the water uses) / 03D7F000 / 0384C000 (the frame). Hypothesis: the smoke is rendered off screen and laid over the view after the AO. Next diagnostic: F9 marks render target changes ('>' plus 'draw trace: render target ...'), to see what triggers F and whether smoke is drawn into 03459000.
- Target trace ('>' + 'render target'): before A the targets go shadow map 03459000 300x300, scene, water 03459000 640x480 (twice); after F only bloom / colour remap passes (03499000 and 034D7800 320x200, 03459000 256x256, 400x300). So the six full screen layers after F are bloom and remap, **not smoke**: the only smoke is the held puffs (u6), already in the mask. Next diagnostic: F7 (temporary, hooks.cpp -> SDK d3d::ShowSmokeMask, g_ao.p[8] -> fog.y) replaces the AO with the mask: black where it counts as smoke (1 - alpha, before the cube).
- F7 mask view (user): no black at all, it only looked like AO off: the mask reads empty everywhere, which explains why no mask change did anything. Logs added: 'd3d8: smoke mask ...: N held particles drawn into it' and 'd3d12: smoke mask ...: target found/missing WxH (scene), samples, format, resolved, drawn' (first 6 each).
- Mask lookup log: found, 1920x1440 8x MSAA, format 87 (B8G8R8A8), resolved, drawn: the reading side is fine. The held count line used LOG_FIRST (info level, not in run_log): now LOGR. New: 'd3d12: smoke mask draw: ...' logs the first 12 draws into the mask: assembled or not, the screen2d canvas class (the smoke goes through a screen space program: 2D placement could hide or move it), blend and colour write.
- Mask draw log: the held puffs reach the mask (prim 8, canvas 6 Spread for a 4 vertex full screen quad, 0 for the rest), blend ONE / INVSRCALPHA, colour write 01000000; blend state builds alpha factors the same as colour; 4 SRV slots bound; the resolved copy is marked stale on draws. Yet F7 showed nothing. Binary test now: with F7 on, the mask clear is alpha 0x80: the whole screen half dark = the mask is read (then the draws add no alpha); no change = the apply pass does not read it.
- Binary test (user): one view half dark with the smoke darkest (mask read and filled), another view no change. F9 there: 'U u4 > A 0': the 4 puffs were held, then SetRenderTarget (to the bloom target) released them before the occlusion ran, so it was laid with no mask. **Fix:** d3d8.cpp LeaveTarget (SetRenderTarget / Fast): with smoke held and AO still armed (world done), RunOcclusion first, so ReleaseParticles lays it with the mask. Mask clear back to 0. To test.
- Test 2 F9: 'b27 u b15 A F > o b2 n b2 > U T2 u25 > f': AO now ran at a switch to 03459000 640x480 with the scene's own depth (035F4000), a side pass; the scene came back with 25 more puffs drawn unmasked. LeaveTarget(zs) now does nothing (holds on) when the new target shares the scene's depth buffer and AO is armed or pending. To test.
- Test 3 F9 trace is right (all puffs held, 'U u20 A F'), still leaking. F7 shot: with the puffs left out the haze is still there: it is the world programs' own fog. Their code: oFog = (|c4 - v0| - c13.y) / (c13.x - c13.y), hardware c13 (trace 'c-83') = start, end: 105-140 m clear, 7-70 m in the mortar smoke. The old c13 attempt read xbox c13 (hardware 109), the wrong register. **Fix:** GameInfo::ao_program_fog (GR2 13): d3d12 takes the range from program fogged world draws as fog mode 4, the AO shader fades by distance from the camera (not depth). Log 'ambient occlusion under fog mode 4, start, end' shows it. To test.
- **Works (user, 2026-11-26):** AO no longer shows through the smoke; long range AO kept in clear weather. Log: fog mode 4 ranges 7-70, 105-140, 50-200 m etc. Diagnostics removed: F7 / ShowSmokeMask, the mask view in the shader, the smoke mask draw/lookup logs (one 'smoke mask ... read' line kept). The AO fog log now only on stage 1 (stage 2 logged an empty fog every frame: 11k lines) and range changes capped at 8.
- Muzzle flash lit the ground ahead, AO on only (user, after 52fd13f): held after smoke, additive (1/1) and multiply (0/301, 306/0) draws went into the smoke mask (firing frame F9) and lifted the AO there. DrawHeld(mask) now takes only dest INVSRCALPHA draws. To test.
- Still there, plus grass AO off/on by distance (user). F9: 'U A T b2 U40 u124 F' (AO looks off) vs 'U b2 U40 u137 A F' (on): T = an alpha tested blended depth writing vb draw (foliage, tex 01488588) set off the 'after' rule, AO worked out before the near grass's solid pass (U40, alpha test ref 80, zwrite). **Fix:** with ao_smoke_mask BeforeDraw runs the occlusion only on screen/flat draws (plus target leave, depth clear, Swap), not on after/layer/world-count triggers. The INVSRCALPHA-only mask filter kept. To test.
- After that: sky flickers darker when firing, GTAO only (SSAO fine, AO off fine), new since the end-only change. F9 traces all 'U T b2 U32 uN A F', no clear flash draw. TEMPORARY diagnostic in occlusion_apply: magenta where a/z NaN, cyan where z > 500 and a < 0.98. Remove after.
- New diagnostic key (SDK, keep or remove later): **F8 saves the last 12 presented frames** at half size as BMPs under out\build\release\frames\<time> (d3d12.cpp HistoryFrame / SaveHistory, a half size shrink each frame into a ring; main.cpp F8). Current build also tints green every pixel AO darkens (temporary).
- F8 frames (third person, GTAO, sky): the whole sky green = darkened by AO in every frame (no cyan: its depth under 500 m), but for a big ellipse when firing (a see-through sprite of the shot in the smoke mask lifting it): the flicker is the sky going lit/dark. The sky should get none. Diagnostic now colours darkened pixels by the distance AO sees: red < 10 m, green < 50, blue < 150, yellow beyond.
- Banded F8 frames: the sky is 150-500 m (yellow). The log's AO fog range jumped each frame in a 1:2 ratio (414/207/142/110 m...): since the end-only change the last fogged draw before the occlusion is the grass, whose program holds its own (x, 2x) fade in c13. **Fix:** d3d12 takes the program fog range only from solid draws (no blend, no alpha test). Tint diagnostics removed; F8 kept. To test.
- **Fixed (user, 2026-11-26):** sky steady when firing; log AO fog range steady 75-150 m. F8 (last 12 frames) kept as a diagnostic key.

## Random darkening (2026-11-27)
- Happens as a ~1 s dark flash, e.g. on dying (user). F8 with 12 frames came too late (frames 120616: steady
  brightness, "You have died" dialog; F9 trace: one A F, a second world camera 'C' at the frame's end).
- F8 now keeps ~3 s: 300 frames at a quarter size (about 200 MB of video memory), saved as 000..299.bmp plus
  frames.txt (per frame: present, brightness, whether AO was laid, its fog). Saving freezes the game a few seconds.

## Cutscene vibration (2026-11-27)
- Caught with F8 (frames 121215, the briefing cutscene with Jacobs after dying and restarting): measured frame to
  frame shift of the whole picture: the cutscene changes every 3rd present (30 FPS) and its picture jumps +1 / -1
  px at quarter size (4 px full) every change, mostly sideways: the camera alternates between two places each
  cutscene frame (15 Hz). AO off in it (frames.txt).
- Diagnostic (TEMPORARY): widescreen.cpp keeps every camera set up (0x360E0: frame, camera, caller, fov, aspect,
  view x projection +0xEC) for the last 600; hooks.cpp writes them to the log on F8 ('cam ...' lines).
- Two F8 captures (user): first cutscene fine (30 FPS updates, no shift); after dying and restarting, every update
  shifts +-1 px (quarter size). Camera history (0x360E0): the cutscene camera 00B3D2B0 (from 0x1A7073) holds only
  its projection, the same both times: its place is set elsewhere. Max Frame Rate 30: still shakes (not timing).
- Diagnostic (TEMPORARY, SDK d3d8.cpp): each frame's first depth writing program draw's constant rows 0..4 (world x
  view x projection, camera place) for the last 400 frames, into the log on F8 ('const ...' lines).
- Constants capture: the first cutscene has no depth writing program draws at all; after the restart the mission
  world is drawn too, its camera steady. An earlier F9 in the shaky cutscene was 'Z h': the briefing is one screen
  space draw (a pre-rendered picture, likely a movie). Diagnostic now also records each frame's first screen space
  DrawVerticesUP (4 vertices, texture header and data) and logs it on F8 ('screen ...' lines).
- **Cause (F8 'screen' lines + F9 files):** the briefing is d:\video\s08_briefing.xmv, drawn as one full screen
  quad (corners steady) from two buffers in turn: texture 00C4B298 (data 02F91880 / 02FC4880) and 00C4B284 whose data
  is 03459000, the memory of the 640x480 target the missions draw water and glow into. After a mission has run, that
  target exists in the renderer (kept until the game closes: "stuck" across menu and restart, user), so every other
  movie frame was read through the target path (CPU pixels uploaded into the upscaled target) and came out shifted.
- **Fix (SDK d3d12.cpp, Target::cpu in ext.h):** memory the CPU wrote since the GPU last drew into it is read as a
  guest texture (BindTexture); the flag clears when the GPU draws or clears into it (BindTargets / Clear, which first
  upload the CPU pixels). To test: the briefing after a restart; water, glow, scope for regressions.
- Confirmed (user): the briefing no longer shakes after a restart. New: a faint dotted diagonal seam in the scope's
  upper left with MSAA on (F8 frames 130538, quarter size ~(110..135, 82..102)): the join of two triangles? Unknown
  whether it predates the Target::cpu change: that now logs 'target ... written by the CPU: read as a texture'.
- No 'written by the CPU' line: not the Target::cpu change. 2D trace: the scope ring is the 'layer over the screen'
  (blend, 03459000 + ring masks 026CF000 / 026BF000 + the frame), one quad of two triangles. **Fix (SDK
  d3d12.cpp):** Spread layers on an MSAA target are drawn with all samples at the pixel centre (CentreSamples, as the
  off screen water target), so the triangles' join is not mixed. To test.
- Confirmed (user): no scope seam with MSAA; everything looks good. The temporary camera history (widescreen.cpp,
  hooks.cpp) and the d3d8.cpp constant / screen draw recorders are removed. F8 (frames + frames.txt) stays.

## Camera sliders (2026-11-27)
- Shoulder offsets' maximum 0.10 -> 0.25 m (user: halfway back to the first 0.50).
- New overlay sliders under Camera (values 5, 6; listed with the shoulder offsets since Graphics is its own
  section): **Camera Height** -0.30..+0.50 m (0x5AD960, the game's up 0.36) and **Camera Distance** -0.75..+1.50 m
  (0x5AD958, back 1.25, kept >= 0.3). camera_view.cpp writes them like the right offset and has the camera work its
  place out again (g_redo) when one changes. Confirmed (user): works well.

## Not bugs (checked against the Xbox)
- Grass patches brighten and darken as the camera pans (night vision, user screenshots 2026-11-27): not AO (same
  with AO off and every other setting); the Xbox does it too. Left as the game's own.

## Hide HUD darkens the screen (2026-11-27)
- F8 frames 135917: brightness 87 -> 77 exactly while Hide HUD is on; the HUD-off frames lack the glow over bright
  areas. F9 (HUD hidden): the two full screen glow layers are Spread either way, so the loss is in the glow passes
  into the small targets (03499000 / 034D7800 320x200, 03459000 256x256). screen2d ClassifyProgram keeps passes into
  targets under 600x440, but Classify (fixed function, ortho) had no such check: with hide they could be Hide.
- **Fix (SDK screen2d.cpp Classify):** fixed function draws into a target under 600x440 are Keep; logs '2d: a fixed
  function pass into a WxH target kept (not the HUD)' when Hide HUD is on (confirms the cause). To test.
- Still darker (user); the log had no 'fixed function pass kept' line: not the cause, reverted. Diagnostic
  (TEMPORARY, d3d12.cpp Draw): during an F9 trace each draw Hide HUD leaves out is logged ('2d trace: HIDDEN rt ...').
- F9 HIDDEN list (HUD hidden): 48 HUD-style draws, all screen space programs into the frame; one stands out, a
  126-vertex mesh with its own texture 03409000, drawn before the HUD icons. The F8 pair (HUD on/off) shows the loss
  in the bright parts only (sky 231 -> 171, dark parts ~unchanged): a glow layer, not a HUD piece.
- **Fix (SDK d3d12.cpp Draw):** a draw Hide HUD would leave out is kept when its stage 0 texture is a render target
  (an effect); logs '2d: a draw reading target ... kept with the HUD hidden'. If that line never shows, 03409000 is
  not a target and the cause is elsewhere. To test.
- No 'kept with the HUD hidden' line: 03409000 is not a render target, still darker (user). TEMPORARY experiment
  (d3d12.cpp): a hidden draw of >= 100 vertices is kept ('2d: experiment: ...'), to prove or rule out the mesh.
- Experiment (user): keeping the >= 100 vertex draw kept the brightness, and it was the ammo panel (left showing,
  stretched): the panel itself is not the glow; any draw into the frame after the glow brought it back.
- **Cause:** a draw reading its own MSAA target (the glow composite reads the frame) makes the one sample copy in
  BindTexture -> Single (one_fresh = true) after BindTargets had marked it stale, and nothing marked it stale again
  before the draw wrote the frame. Present then showed the copy from before the glow unless a HUD draw came after.
- **Fix (SDK d3d12.cpp BindStageTexturesAndTargets):** the bound targets' one_fresh is cleared after the textures are
  bound. Render target rule, experiment and HIDDEN log removed. Confirmed (user): Hide HUD keeps the brightness.

## Grass streaks into the sky, found (2026-11-27)
- Also on a mission without rain (user). Decoded the grass draw (0x26CE80): each blade's height is a bilinear blend
  of its cell's four corners in the height grid [grass+0xF8] ((cols+1) x (rows+1) floats; cols [+0x3C], rows
  [+0x40]; 0x26DACE..). The level load (0x26E9..0x26EE62) fills the grid with a placeholder [0x530F08] (0x26EA07),
  then reads only cols x rows heights from the level file (0x26EE25): the last column and row stay the placeholder
  (the flags' last column is copied over at 0x26EB66, the heights' never). Cells on the grid's far edge blend blades
  toward it: streaks into the sky, only where the map's edge is within the (scaled) reach.
- **Fix (grass.cpp FillGrassEdges, from the 0x26C080 hook):** while the far corner is still the placeholder, the last
  column / row points take their inner neighbour's height. Logs 'gr2: grass heights CxR: N edge points filled
  (placeholder P; M inside)' (N should be cols + rows + 1). To test at Grass Distance 4x where the streaks were.
- Test (user, F8 141941): streaks still there. Log: 75x90, 166 edge points filled, placeholder -999 (would pull
  blades down, not up): a real gap, kept, but not the streaks. Capture: thin vertical lines from the ground high
  into the sky. TEMPORARY experiment: F6 skips the blade draw (grass.cpp hook on 0x26CE80, ret 4), to tell whether
  the lines are grass at all.
- F6 (user): the lines vanish with the blades off: they are grass. The blades are written as floats (4 vertices x 5
  dwords, 0x50 bytes per blade, push buffer 0x40001818), so no packing limit. Next suspect: the grass vertex program
  (its fade constants change with Grass Distance). Diagnostic: F9 now logs each program first drawn late in the
  frame (code and all constants, 'late program'), and the grass draw is marked ('grass blades begin/end').
- F9 at 4x: the grass draw (between the marks) is DrawVerticesUP through program 2087DB5BEF91BBC1 (80 instructions,
  alpha test ref C8, zwrite): world space, z up; c7 = (80, 0.025, 40, 0.3), c20 = (97.9, -128.8, 0.7, 1.43) (camera
  x y?); the sway moves blade tops in x y only. The log line cut the code short: late programs are now written
  whole with their constants to out\build\release\programs\<hash>.hlsl.
- Full grass program (programs\2087DB5BEF91BBC1.hlsl): position = v0 with x y swayed (tops), z untouched; alpha
  (oD0.w) fades by the horizontal distance to c20.xy between c7.x - c7.z and c7.x (40..80 m at 4x), alpha test C8.
  So the shader adds no height and the streaks are within 80 m: their z comes from the CPU's blade vertices, i.e.
  the height grid. Diagnostic: once per grid, the heights' range and the points > 3 m off their four neighbours'
  mean (top 12), plus the grid's transform, into the log.
- Log (mission 2): heights -200 .. 18.8 m, 731 points > 3 m off their neighbours; the worst all exactly -200 next
  to ground at ~6 m (also regions around -145 / -41 means: clusters). Grid: x = 115.15 - 3 col, y = -125.36 + 3 row
  (camera c4 = (9.3, 47.1, 19.7), z up). **Fix (grass.cpp):** at load, -200 holes take the mean of their real
  eight neighbours, pass after pass; logs 'N holes (-200) filled'. To test: streaks gone at 4x; no grass floating
  over water or gaps where the holes were.
- **Confirmed (user): streaks gone at 4x.** Cleaned up: F6, the grass draw marks, the spike report and
  d3d::Tracing removed; grass.cpp FixGrassHeights keeps the hole fill and the edge fill (one log line per grid).
  Kept (SDK d3d8.cpp): F9 writes each program first drawn past the trace's line limit, whole with its constants, to
  out\build\release\programs\<hash>.hlsl. Grass Distance can go past 4x again if wanted (the 100 m idea was wrong).
- Level of Detail and Grass Distance raised to 8x on request (game_info.cpp, grass.cpp clamp). To test: look and cost.
- From 5x the far grass showed sharp through the rain's fog (user screenshot): the grass is drawn with fog off and its
  program has no fog; the game relies on its alpha fade (c7 = (end, 2/end, end/2, sway), end = 20 m per 1x on
  mission 2) ending before the world fog (c13 hardware, 50..115 m there). **Fix (grass.cpp FogCap):** the multiple
  is held so the fade ends by the fog's end (per-1x end from last frame's grass c7; SDK d3d::VertexConstant reads
  constants back). Logs 'grass held to Kx of Wx'. To test: rain map at 8x, and a clear map keeps the full reach.
- Too soon (user: 4.75x right, 5x through the fog, on the second rainy map). Log: the multiple flipped 8 / 3.75
  every frame (c7 read at 0x26C080 was not reliably the grass's), fog end 150 m, 40 m per 1x. Now the per-1x fade
  end is read right after the blade draw (0x26CE80 hook: c7 / [grass+0x21C], c7 being loaded per grass type inside
  it), and the cap lets the fade end reach 1.27x the fog end (the blades are gone well before it: alpha test 0xC8),
  4.76x there. Confirmed (user): looks right.

## Floating grass at 1x (2026-11-27)
- User (F8 152141, F9): a grass patch hovering over a dip in a slope, at 1x, not tied to any setting. Grids on that
  map: 175x155 (19 holes filled), 30x34, 28x34, 100x35, 30x60. Camera at the F9 (grass program c4): x -71.9,
  y -62.1, z -20.1. Question: the game's coarse 3 m height grid over a dip (Xbox too), or our hole fill lifting grass
  the level sank on purpose. TEMPORARY diagnostic: the holes' world x y logged at load ('hole at col ...').
- Next run loaded another map: one grid 256x256 with 34443 holes (half of it): -200 marks ground with no grass,
  so the fill made up ground over whole areas. **Changed:** heights stay as the level made them; a cell touching a
  hole has its density (flags word +2) cleared, so it draws no grass. Logs 'N holes, grass taken off M cells'.
  Confirmed (user): no streaks at 8x on mission 2, and the floating patch is gone (so it was the fill).

## Grass performance (2026-11-27)
- run_perf (user, third mission's start): 1x 90 FPS (11 ms: host 4.5, 1420 draws, 299k verts); 6.35x 32 FPS (31 ms:
  host 8.5, title "other" ~22 ms, 3126 draws, 850k verts). The cost is the game's own code building blades (CPU),
  not the renderer.
- Step 1 (grass.cpp): the cells built reach +0x218 x +0x21C, but blades vanish past 0.61 x their fade end (alpha
  test 0xC8 on alpha (end - d) / (end / 2)). The reach is held to 0.62 x the longest fade end of the object's grass
  types ([grass + i*0x1C + 0xB4], i < 3, [+0xA0] set) during the draw and put back after (0x26CE80 hook). Logs
  'grass cells held to S m of reach R m per 1x' and 'fade per 1x: measured / longest'. To test: run_perf at the same
  spot and setting; nothing should look different.
- Step 1 result (run_perf, user): 32 -> 38..45 FPS (54 some ways), 850k -> 500..630k verts; log: cells held to
  24.8 m per 1x (157 m at 6.35x), fade 40 m measured = 40 m read from the types.
- Step 2 (grass.cpp ThinFarGrass, before the blade draw): the game's own thinning is a per-cell shift (flags bits
  4-5, density >> shift; set by the cell pass 0x26CCB7: max(1, d / (fade end / 2)), the end scaled by the multiple,
  so far cells kept full density). Cells seen past 2x the 1x range of sight (0.61 x the 1x fade end) get shift 2,
  past 4x shift 3. Camera from 0x26C080's argument (+8, +0xC); order C080 (0x26E020), cell pass C6A0 (0x26E028),
  blades CE80 (0x26E4A6). Logs 'far grass thinned: N halved, M quartered'. To test: run_perf, and how far grass looks.
- Step 2 result (user): passable, more pop-in; log: only 181 cells halved, ~750k verts, 36 FPS (no gain): removed.
  The cost is the near and middle grass. TEMPORARY measure: the blade builder (0x26CE80) timed, 'grass blade
  builder: X ms a call' each second. Next idea (user asked about multithreading): rebuild the blade builder natively
  (decoded above: cells, per-point density nibbles, height grid, 4 vertices x 5 dwords per blade, 0x417FC / 0x40001818
  batches of 100), checked bit for bit against the game's output, then spread over threads.
- Measured (user, run_perf, same spot 6.35x): the blade builder 0x26CE80 takes 11-14 ms per frame (one call a
  frame) of a 24-27 ms frame (38-43 FPS); 1x frames are 11 ms. A native builder (and threads) could win most of
  those 13 ms: ~70-90 FPS there. Not started: waiting for the user's go-ahead (large: the function is ~1000
  instructions; state set up through the game's own calls, the blade loop native, checked byte for byte).
- **Native builder started (user's go-ahead):** src/game/grass_builder.cpp. The game's 0x26CE80 still does its set up,
  passes, texture binds and teardown; the line marks (flags bit 2) are hidden from it during the call, and at the point
  it would have written a line (entry of the next 0x26B800 from 0x26D603 / 0x26B730 from 0x26D5C6, or 0x191250 from
  0x26DF93) the line's blades are written natively (BeginPush / EndPush blocks of 100, as the game). Blade math is
  0x26D704..0x26DED3 transcribed (same float ops, same order). Loop locals read from the game's frame (ebp = entry
  esp - 4: [ebp-0x2C] outer, -0x7C/-0x6C/-0x90 inner start/end/step, byte [ebp+0x0B] outer is columns).
  F6: one frame built both ways and compared (SDK d3d::CapturePushes records EndPush blocks): 'grass builder compare:
  MATCH / DIFFER at dword ...'. F5: native on / off (off at start). Timer still logs the builder's ms.
- **Compare: MATCH** first time (843168 dwords, 612 lines, 41958 blades). run_perf at the third mission's start,
  slider 8x (6.35x by the fog cap): game's builder ~60 FPS, 8.6 ms a call; native (F5) ~76 FPS, 5.2 ms a call.
  Native is now the default (F5 back to the game's). Measure added: 'native grass: X ms maths, Y ms blocks to the
  renderer (N blocks ...)' a second, to find where the 5.2 ms goes (expected: ~700 blocks = draws in the renderer).
- Split (run_perf): native maths 0.9 ms, blocks to the renderer 5.7 ms (1030 blocks, 54742 blades): the draws are
  the cost. The SDK's RunCommands joins a block's inline arrays (0x1818, each <= 2047 dwords = 100 blades) into one
  draw. Now: one block per line (BEGIN, a 0x1818 header per 100, END), and pass 0 (alpha tested, depth writing: order
  free) gathers each type's blades of every line into one draw at the type's last line (outer + step == end; at most
  20000 blades a draw: the UP ring takes 2 MB); pass 1 (blended) line by line. F6 compare still checks the maths
  against the game's 100-blade blocks. To test: run_perf and the grass's look (near grass, transparency).
- Joined blocks (user): 1030 -> ~300 blocks, still ~5 ms: the cost is the SDK's command reader going through every
  dword (~1.1M a frame), not the draw count. Now the native builder draws through DrawVerticesUP (0x42D0C0: quads,
  n x 4 vertices of 20 bytes) from its own guest buffer (mem::AllocContiguous), one memcpy into the SDK's ring.
  User also saw dark patches in near grass (unsure if new): to check with F5 (the game's builder) at the same spot.
- DrawVerticesUP (user's run_perf): game's builder ~49 FPS (10.4 ms), native ~72-74 FPS (3.8 ms: maths 0.8, draws
  2.8, ~280 draws of which ~270 are pass 1 lines). Dark patches in near grass: the same with F5 and on the Xbox (the
  game's). TRIAL kMergeNear: pass 1 gathered by type too (draw order between types changes where they overlap);
  user to compare near grass with F5.
- **Near grass merged too: kept (user).** run_perf: 7 draws a frame, ~0.9 ms maths + ~1.5 ms draws for ~60k blades;
  82 FPS in the heaviest view, 90 (the cap) elsewhere (from 32 at the start of this work, ~49 with the game's
  builder now). And the near grass's shading jump while panning (the "not AO" flicker, the Xbox too) is gone: the
  game interleaved the types line by line in a view-dependent walk; by type the layering holds (user, F5 compare).
  Timers removed; F5 (the game's builder) and F6 (bit-for-bit compare) kept as diagnostics.
- F5 / F6 removed (user: ours only). Launch setting instead (environment): GR2_GRASS=game, the game's builder;
  GR2_GRASS=compare, one frame in every 600 built both ways and compared ('grass builder compare' in the log).

## AO rework: placing it by the game's own functions (2026-11-27, started)
- Goal: run AO at the game's world / effects boundary, found from its own renderer, instead of the SDK's draw
  pattern rules (smoke, grass, sky, flash issues). Diagnostic: F9 now logs the game's call stack at the first draw of
  each trace letter ('draw trace: game stack at the first ...'; SDK d3d8.cpp DrawCtx in the draw HLEs), and the
  grass draw's callers once at the first grass (grass.cpp). Next: read the scene renderer from those addresses.
- F9 stacks (user): world draws (o, b, f) through 0x5278D from 0x5160F / 0x534A5 (virtual [edx+0x3C]); the grass
  ('U', 'u') from the native builder. Up the grass's stack: 0x57A29 -> 0x550A0 (the view renderer) -> 0xAD410 -> ...
  0x550A0 calls, in order: 5B4B0, ABD20, 5AD50, ACCA0, 5AD90, AD410, 5ADC0, 54FD0, B3650, 5B870, 3B7CC0, 5BDE0.
  TEMPORARY diagnostic render_marks.cpp: each marked in the F9 frame trace ('[ABD20] ... [/ABD20]'; SDK
  d3d::TraceMark), to see which draws the world and which the effects.
- Marked F9 (user): [view] [5B4B0] [ABD20] f6 o.. b.. (world, shadow/reflection passes) [/ABD20] [5AD50] [ACCA0]
  > o b2 n b2 > U x3 T (water passes, grass, foliage) [/ACCA0] [5AD90] [AD410] [5ADC0] u11 (particles) [/5ADC0]
  [54FD0] [B3650] [5B870] [5BDE0] A F > f ... (post: glow; the old rules ran AO here) [/5BDE0] [/view] U20 f3 (HUD).
- **AO by the game's structure:** ao_hooks.cpp hooks 0x550A0 (d3d::WorldBegin / WorldEnd: the SDK's draw pattern rules
  stand aside, WorldEnd runs AO if the effects never came) and 0x5ADC0 (OcclusionBegin: AO from the finished depth;
  OcclusionEnd: laid under the smoke mask, then the held particles). SDK d3d8.cpp g_world_hooked turns off BeforeDraw's
  triggers, LeaveTarget and the depth clear's release while set; Swap clears it. render_marks.cpp became ao_hooks.cpp.
  To test: smoke, grass at distance, water, sky, firing, first person (the weapon's depth clear rule is off inside the
  view), cutscenes and menus.
- Water broke (user, F8 182532: riverbed bare at some angles; F9 '... > U > o b2 n b3 > U b2 U u [effects] A u80 F
  [/effects]'): the water patches' full screen draws (blended, untested, a program, reading the offscreen target
  0x83459000) were held now past target changes and drawn at OcclusionEnd, the target holding another patch by then.
  **Fix (SDK HoldsParticle):** with g_world_hooked, a draw reading a target drawn this frame (g_drawn_targets,
  BeforeDraw's set made file scope) is not held. To test: water at all angles.
- **Confirmed (user): everything looks good** (water at all angles, smoke, first person). The grass's one-off caller
  stack log removed; F9 keeps logging the game's stack at each draw kind's first draw (useful for the next hooks).

## Grass streaks in the sky above 6x, light patch flicker (2026-11-27)
- User: at Grass Distance > 6x thin horizontal streaks flash in the sky between trees (F8 184135: frames 289, 295,
  six apart, one frame each); a lighter patch of near grass flickers, also only at high Grass Distance.
- First check: run_grass_game.bat (GR2_GRASS=game: the game's own builder, all else the same) at the same spot, 8x.
  The same there: the game's at that reach; gone there: ours (merged draws, kMerge 20000, the SDK's UP ring 4 MB).
- run_grass_game.bat (user): both gone with the game's builder: ours. **Cause (SDK UpVertices):** the DrawVerticesUP
  ring (4 MB, two halves fenced in turn) let a draw straddle the halves; the half it began in had been fenced before
  it, so the next turn round could write over its vertices before the GPU read them. The native grass's merged draws
  (up to 1.6 MB, ~5 MB a frame at 8x) wrap the ring within a frame. **Fix:** a draw is kept within one half (else it
  starts at the next half). To test: 8x at that spot, both the sky streaks and the light patch.
- Sky streaks gone (user). Light patch stayed, from 5.5x (5.25x fine). F9 of a bright frame: pass 1 type ADA948 drawn
  as 20106 blades, then the other types, then 764 more: the kMerge flush mid pass cut a type in two around the next
  type, the cut moving with the count: the near grass's blend order jumped. **Fix:** a type's blades are drawn only at
  its last line, in kMerge pieces back to back (no mid-pass flush). Confirmed (user): gone at 8x.

## Persistent Bodies (2026-11-27)
- AARoaS raised its pending-destroy limit (bodies.cpp); the SDK already has Settings::persistent_bodies and the
  overlay's Off / 32 / 64 / 128 / All (GameInfo::persistent_bodies). GR2's own rule unknown (user: bodies go by a mix
  of time, count and view; no game option for it).
- Leads: 'hidecorpse' is a debug command (0x53680) toggling name labels (0x5B577D), not removal. 'ShowDeadBodies' is a
  PlatformOptions.dat Effects setting (name table 0x57C328; options object +0x1C, ShowBlood +0x1D; object at
  app+0x934, getter 0x92390, called through a table). The game counters (0x7E3BA..: frame statistics, the frame
  limiter's object) show Loaded / Active / DeadHumanCount at +0x28 / +0x2C / +0x30, copied from a source object's
  +0x1C / +0x20 / +0x24 by 0x71200.
- TEMPORARY diagnostic (hooks.cpp): those three counts logged as they change ('gr2: humans loaded L active A dead D').
- Count log (user killed 9, bodies vanished mostly when looked away): dead went 1..9 and never down, loaded 60, active
  16-17: bodies are not removed, only not drawn again. So the rule is in the drawing (a dead human out of view not
  drawn again?). Diagnostic: F9 logs the game's stack at the first RunPushBuffer (characters are recorded push
  buffers) to find the per-human draw and its dead check.
- User also saw the sky showing through tree foliage with AO on: see "White haze over the trees" below.
- Corrections and findings (2026-11-27, bodies.cpp diagnostics; the 0x71200 / ShowDeadBodies notes above are wrong:
  the counts come from the world's update 0x1C6010, ShowDeadBodies (profile +0x1C, saved 0xA8B90, loaded 0xA9750) is
  read by nothing else):
  - The world's update 0x1C6010 (ecx = world + 4; [0x5DA460] = the world) walks the actor list [+0x164] (next
    [actor+0xC4], sentinel +0x1C4), on the interface at actor+0x1C: [+0x50] human (Loaded), [+0xA0] dormant
    ([+0xE2], 0x1F69B0; skipped), update [actor]+0xE0 (0x219260 for soldiers, vtable 0x52A3F8, interface 0x52A340),
    [+0x50] (Active), [+0x40] dead (0x1F69D0: [interface+0x268] = actor+0x284 != FLT_MAX, the time of death;
    DeadHumanCount, counted again each frame, 0x1C60BE / 0x1C6303).
  - ~5 s after death a body settles: actor+0x64 1 -> 4 (0x1E3C69 and others), position written at +0x458; the actor
    grid 0x1B8FD0 skips state 4. Watching the settled body (its 0x800 bytes and two levels of pointers) and the mesh
    items drawn (0x51830 from the scene pass 0x18E2B0) found no draw-side flag.
  - The cause on the first solo mission: the same few soldier objects are reused. The log shows 3 actors dead, then all
    three back alive together, killed again, alive again, at a fixed 10 s beat (25.5 s, 35.5 s); loaded stays 37,
    DeadHumanCount drops to 0 at each beat. A body vanishes when its object becomes a new enemy. Not through the
    world's actor-by-name (vtable +0x1C, 0x1B0400; the script respawn 0x24CB75 uses it), not inside 0x1C6010,
    0x219260 or the script handler 0x24A2B0 (wrapped, no revive seen inside): the reuse runs elsewhere.
  - User: bodies also vanish on missions without respawning enemies: to check there with the same log.
  - Keeping a body then means a stand-in (the object itself is the next enemy), or holding the reuse back.
- THE RULE (found 2026-11-27, F7 snapshot diff on a mission without respawns: every vanished body's actor+0x4F0 had
  risen by the time between the presses): the soldier's update (0x218F80, 0x2190E9..0x2191AC) counts the time since
  death at actor+0x4F0; past [0x52AF38] (10 s), 3 s out of view ([0x5129A0]; +0x4F4 the time unseen; view test
  [interface]+0x38 -> +0x38) hide the body; past [0x52AF34] (60 s; 10 s when actor+0x477 is set) hidden even in view.
  Hiding = [actor+0x28]'s [+0x54](1), called every frame from then on. Skipped when [interface]+0x68 is true.
- Fix (bodies.cpp, in the world's update hook): setting on -> both limits 1e30 (read only there); 32 / 64 / 128: the
  dead past the count, oldest by +0x4F0 first, hidden by the same call once out of view. Off -> 60 / 10 put back.
  GameInfo .persistent_bodies = true (overlay option). The temporary count log (hooks.cpp) removed.
- Respawn missions (first solo mission): the dead soldier's object is reused for the next enemy (10 s beat), so its
  body still goes; not covered (would need a stand-in body).
- The F9 RunPushBuffer stack log (d3d8.cpp, 'P' once per trace) kept as a diagnostic.
- ShowBlood (profile +0x1D, PlatformOptions.dat, TRUE by default: 0xA8C1D) gates three effect handlers (0x5C5E0,
  0x5C670, 0x5CAC0, called through a table). On hits 0x5C5E0 runs with it on and asks the effects manager
  ([0x5B5834] +0x68) for effect 0x11 at the hit point; the other two never ran. No blood shows, AO on or off, and the
  user checked the real Xbox: the same, no blood. Nothing to fix (diagnostic blood.cpp moved to _to_delete).

## White haze over the trees with AO on (2026-11-27)
- Seen as "the sky through the trees": with AO on a white haze lay over the trees and the player (F8: frame brightness
  59 AO off, 71 on; any AO strength). F7 test modes (temporary): only "particles not held" cleared it; AO laid with no
  darkening still hazed. F9 with each held draw logged: held #1 was a draw with no depth test (program
  0A5854C39B6FD979, blend over) made during the world, before the trees: a sky haze layer the trees cover. The SDK held
  it as untested smoke (HoldsParticle's smoke3d rule) and replayed it after the effects, over everything. The grass's
  blended pass (program 2087DB5BEF91BBC1) was held from the world as well.
- Fix (SDK, d3d8.cpp): g_in_effects, set by OcclusionBegin .. OcclusionEnd (cleared at WorldEnd and Swap). With the
  game's hooks (g_world_hooked), only draws inside the effects are held (HoldsParticle) or drawn into the smoke mask
  (MaskAlso); the world's own blended draws stay in place, under the AO as the rest of the world.
- To watch: smoke drawn by the world stage rather than the effects would now be darkened by AO (mortar smoke was in the
  effects in the F9 traces).

## Respawning enemies' bodies (2026-11-27, open)
- Write watch (respawn_watch.cpp, TEMPORARY: debug registers on actor+0x284, the time of death) on the first solo
  mission: the three soldiers of a team are revived together (+0x284 back to FLT_MAX) by 0x212E00's area, stack
  0x1F8D72 <- 0x1BED45 <- 0x208C01 <- 0x1FF8B8 <- 0x1D76A7 <- 0x195957/0x195B4F/0x195879 (event dispatch) <-
  0x1BEB92 <- 0x244CEF <- 0x245BB3 <- 0x1D9B1C. 0x1BEA80 (world, arg = a team) sends event 0x49 per member and 0x1C2
  for the team through [0x5DA03C] +0x2C; 0x244BC0 is the script side that calls it. The same actor objects are reset
  at the team's spawn point: the body is the next enemy. Pool soldiers wait dead with time of death 0.
- Options: a real corpse (a new soldier made by the game's own spawn, like the script's "_Spawned Actor" at
  0x24CBF6, left dead where the body lay), or a drawn stand-in (the body's last draws replayed each frame).
- Measured (2026-11-27): the soldier factory 0x1AF310 ran 37 times, all at load; every soldier is built by the world's
  spawn 0x1C6520 (8 arguments, args[0] a 0x90-byte description, vtable 0x516184) and appears in the object table
  ([0x5DA45C] +0xA0 entries, +0xA8 count, entry +8 the object) at once. The member respawn 0x1BEBC0 finds its soldier
  by id ([[event+0x4C]] +0x34). The descriptions and the 11 blocks they point to were unchanged at every respawn. A
  soldier does not hold its own entry (none in its 0x800 bytes).
- Built (respawn_bodies.cpp): each soldier's spawn arguments kept at load; at a member respawn whose soldier is a body
  (time of death not FLT_MAX nor 0: the spares wait with 0) and the setting on, a fresh soldier is spawned from the same
  arguments and the two objects swap entries: the respawn takes the fresh one, the body stays. At most 96 per level.
  To verify in game: the respawned enemies behave normally, no crash, the bodies stay.
- First try crashed (user, 2026-11-28): the spawn was called inside event 0x49's handler; the spawn's own event (0x1AC)
  was then queued, the first build gave nothing, the next two found the late ones, and 0.5 s later a null read in
  0x1FF2A0 (world update). Measured next: a respawning team's soldiers come out of the spawn already waiting (time of
  death 0; ids 32..34, team 5 on the first solo mission; their arguments are like the others'). Now: a spare is built
  from a body's own arguments during the world's update (bodies.cpp -> RespawnBodiesFrame), waiting like the level's;
  the member respawn swaps the body and its spare in the object table. bodies.cpp no longer counts waiting soldiers
  (time of death 0) as bodies.
- Second try crashed too: a spare built when a soldier died came out active (built in play the spawn activates:
  time of death FLT_MAX, spawn times +0x178/+0x22C/+0x2E0, +0x8 0x31 not 0x21; a load-time waiter is never
  activated), had no squad slot (+0xE8 -1, set by the respawn's 0x1F8B00) and the world's squad update read through it
  (0x1FF2A0). (A soldier is 0x688 bytes, the factory's size: past that a snapshot is the next heap block.)
- Now: the team respawn 0x1BEA80 is hooked (outside events: a spawn there is immediate); before the game's own a fresh
  soldier is built for each body of that team, and the member respawns right after swap them in, so the respawn sets
  the fresh one up before any world update. A team's members are learned by squad (spawn arguments 1..3) at its
  respawns; its first wave is the level's waiting soldiers.
- Third try crashed in 0x1FF2A0 on the fresh soldier itself, after its respawn: 0x1BEA80 runs once per soldier (its
  "team" id is the soldier's id; the fresh ones built for the other bodies were left over), and the squad system
  (world + 0x310: +0 count, +4 cells) numbers every human once at its first update (0x1FF8D0 -> +0xE8); later objects
  get a cell from 0x1FF9A0 (the "object added" handler 0x1FFB30, type 0x36 only). Now: one fresh soldier per call, for
  that soldier's body, and after the game's respawn the fresh one gets a cell from 0x1FF9A0 when its +0xE8 is none.
- Fourth try: no crash, bodies kept, fresh soldiers respawned with cells 47..49, but stood idle (user screenshot).
  Compared with the original right after its first respawn: a soldier keeps its own object id at +0x10C (the original
  0x20 = 32, the fresh -1) and used cell +0xE8 = 32; +0xD8 0 (fresh -1), +0x424 0x23 (fresh 0). +0xC0 / +0xC4 are the
  actor list's links. Now at the swap the fresh one takes the body's id (+0x10C) and cell (+0xE8), the body gets the
  fresh one's id and a new cell, and +0xD8 / +0x424 are copied from the original's state after its first respawn.
- Fifth try (2026-11-28): ids 33 and 34 swapped cleanly (fresh soldiers took id 33/34 and cells 33/34, +0x424
  0x2C/0x23), but for id 32 the spawn was queued again ("gave no soldier", table 50 -> 50) although 0x1BEA80 was
  called the same way: the late soldier (010B4C90) appeared outside the swap, active with no cell, and crashed
  0x1FF2A0. Whether the fresh ones fight is not known yet.
- PAUSED (user, 2026-11-28). respawn_bodies.cpp has kRespawnBodies = false: spawn arguments are recorded, nothing is
  built or swapped; the AfterRespawn snapshot / pointer scan diagnostics are still in it (TEMPORARY). Next:
  find when the spawn's event (0x1AC through [0x5DA03C] +0x2C) is dispatched at once and when queued (the dispatcher
  0x195850..0x195B4F), or handle a late soldier (find it when it appears, then swap it in at that point or park it as
  waiting); then check that the fresh soldiers fight.
- Resumed (2026-11-28): the router [0x5DA03C] (vtable 0x524DC0; +0x2C = 0x195850 -> +0x08 = 0x1958E0) queues an
  event while its hold count +0xC8 is above 0 (0x195B60: hold / release events raise and lower it, the queue at +0xA0
  delivered at 0). The id 32 respawn ran inside a hold. Now the hold is set to 0 for our spawn alone and put back;
  kRespawnBodies on again; the diagnostics (pointer scan, diff) removed, the after-first-respawn snapshot kept.
- Identity swap worked (no crash, ids/cells right) but the fresh ones idle. Memory scan of what points at a body vs at
  its fresh soldier (by the nearest vtable above each reference): the body sits in an object of class 0x52BC0C made at
  load (014B12E8: +0x24C, +0x25C, +0x26C, +0x27C), the fresh one in another 0x52BC0C object (+0x9C); the rest are each
  soldier's own parts (0x52A150, 0x52A778, ... runs) or shared lists holding both. Now at the swap every pointer to the
  body inside a 0x52BC0C object is turned to the fresh soldier (a whole-memory scan per swap).
- Option 2 (2026-11-28, user's choice): the original respawns untouched; a fresh soldier becomes the corpse. Dump at a
  body's respawn (state 4): model +0x28 (class 0x5110A8, no pointer back to the soldier), skeleton component +0x148
  (25 bones; owner at +4); +0x780/+0x784 empty and +0x458 zero on this map. Now (kCorpseStandIn): at a body's
  respawn a fresh soldier is built (hold lifted), the two exchange +0x28 and +0x148 (owners fixed), the fresh one gets
  the body's +0x64 / +0x284 / +0x4F0 / +0x4F4 and position triples (+0x40, +0x1FC, +0x2B0, +0x364, +0x394) and a
  squad cell; then the game's respawn runs on the original.
- Option 2 result (2026-11-28): the first build of the batch was late again with no hold active (the hold theory was
  wrong or incomplete: 0x195B10 also gates delivery on 0x1969B0 / 0x196780, not looked at); that late soldier crashed
  0x1FF2A0 as before. For ids 33/34 the model and skeleton changed hands, but the bodies still vanished: the model is
  not simply drawn where it is. kCorpseStandIn OFF; nothing built or swapped; regular Persistent Bodies unaffected.
- SHELVED (user, 2026-11-28). The unfinished code is in _to_delete\respawn_bodies_shelved\respawn_bodies.cpp (spawn
  argument recording, the hold lift, the identity swap with squad controller retarget, the option 2 look transfer,
  diagnostics), out of the build. Kept in the build: bodies.cpp ignores waiting soldiers (time of death 0) when
  counting bodies. To resume: first find why a mid-mission spawn's event (0x1AC) is sometimes delivered late (0x195B10:
  0x1969B0 / 0x196780), then either the AI links (swap approach) or what draws a body (stand-in approach).

## Audio wrong on a later mission load: F7 sound check (2026-11-28)
- User: a mission's first load sounds right; after backing out and picking an older mission, sometimes it doesn't
  (own gun quiet). Elusive, so a tool for playtesting (SDK, all games):
  - **F7** (app/main.cpp -> dsound::SoundCheck): 'sound check N' block in run_log: the summary (voices alive by kind,
    3D, sending to a submix, playing / fed; buffers and streams made and let go since start; rolloff; mix bin headroom
    changes; level meters), then the last 64 sounds started (buffer Play, a stream's first packet after quiet), each
    with the loudest bin gain it was mixed at in its first 3 s (peak), the level it sent into its submix (dry), that
    submix's distance attenuation (sub) and distance (dist), then F9's sound dump (voices playing now, last events).
  - Every 30 s the summary line alone ('sound summary (every 30 s)'), from the mixer: a timeline.
  - GR2 hooks.cpp: 'gr2: ===== mission world N set up =====' when the world pointer [0x5DA460] changes.
  - Use: F7 right after a sound is wrong, and once on a load where it is right (ideally the same mission's first
    load), then compare the same sound's peak / dry / sub between the two, and the alive counts over the session.
- First playtest with F7 (2026-11-28; several missions, crackling at the last one's start, gun briefly silent at the
  last F7): no leak: all session long 128 buffers + 64 3D submixes alive (made once, the game's pools), streams come
  and go; the world pointer never changed between missions (the mission mark showed once). Levels normal on the 30 s
  lines. At the silent shot 102 voices played, 52 sources into the 64 submixes. GR2 plays every buffer from one 5 MB
  bank (data 82F09000, 5242880 bytes): a sound is its play region, not its data. A few starts had volume but were
  never mixed. Tool extended: each start logs its play region + freq and blocks mixed, a NOT HEARD reason (never
  mixed, stopped, paused, held for sync, volume 0, no bins, submix missing / paused, no packets); dsound Render logs a
  crackle meter (clicks: a step > 0.5 full scale between samples; samples at full scale) once a second when any;
  xaudio2.cpp logs 'audio: the output ran dry N times in the last second (queue, slowest mix)' (was info level).
- Second playtest (2026-11-29; F7 at pops, at a silent gun, at a missing command voice): every NOT HEARD sound was
  "never mixed: paused", the same gunshot sample (region EADA8+51D8, 48 kHz) in two checks. The XDK's own
  CMcpxBuffer::Pause (GR2 0x4EFE02, from IDirectSoundBuffer_Pause 0x4E902B -> 0x4E851D) does nothing unless the voice
  is playing (status & 3 == 3); the SDK paused any buffer, so buffers idle when the game paused them all (a pause, a
  load) stayed paused and the next sound played on them was silent. **Fix (SDK dsound.cpp):** Pause ignored on a
  buffer not playing; Play from stopped starts unpaused. To verify: own gunfire, after pausing and reloading.
  Command voice at check 3: two 24 kHz speech-like streams were fed and mixed normally; not explained yet.
  Crackle meter: many clicks (up to ~1460 a second, steps above full scale) in combat; no output dropouts logged.
  Not yet matched with the user's pops (gunfire transients may count too).

## Grass through fog (2026-11-29)
- User screenshot + F9: with Grass Distance past 1x blades stand crisp in the fog over fogged ground. The blade
  program (2087DB5BEF91BBC1) has no fog output and the draw has fog off; it takes the camera from c[100] (R3 - c100)
  and multiplies the vertex's packed alpha (v2.z) into oD0.w. grass_builder.cpp Blades(): each blade's alpha scaled
  by the world's linear fog clearness at its distance ((end - d) / (end - start), c13 start/end as FogCap), blades
  past the fog's end dropped; native drawing only (not GR2_GRASS=compare). Logs 'gr2: grass fog fade: camera, fog'
  three times. To verify.
- Third playtest (2026-11-29): no NOT HEARD sounds at all (the pause fix holds). The pop: 74..75 s, 195 clicks and
  476 samples at full scale in one second (F7 at 78.6). The output limiter (dsound.cpp Limiter, ceiling 0.9) leaves
  the sub out of its peak (GR2's ~20 LFE-only rumble voices ducked everything) and so never limited the sub: in
  explosions it went past full scale and the device clipped it. Now the sub has a limiter of its own (same ceiling,
  its own gain). Crackle meter lines now give clicks / full-scale samples per channel. To verify.
- Grass fog fade: still showing (user screenshot). It read fog 50..150 m when the grass draws, but solid draws use
  20..60 / 30..90 / 50..150 too (AO log; always end = 3 x start): the terrain likely fogs nearer. F9 now lists each
  fog range of the frame ('frame trace: fog c13 S..E: N draws, the first X (program H)') to find the terrain's.
- Fourth playtest (2026-11-29): no samples at full scale anywhere (the sub limiter works); the "static" pops at
  F7 (81 s) left only 3 clicks at 80 s: not clipping. F7 now adds the output's last 4 s by 10 ms block (front pair:
  peak, RMS, hf = RMS of sample to sample steps), the 12 blocks with the most high end, each with the sounds started
  in the 100 ms before it.
- Grass fog, second try: the F9 fog list showed each object's draw loads c13 rescaled to its own size (ranges 16..48
  up to 50..150, end = 3 x start, five programs); the flat world draws and the grass have 50..150 (world metres).
  Alpha fading by fog was the wrong model (it lets the half fogged ground through). SDK: gpu::State fog_depth (+ start,
  end, colour), set by d3d::FogByDepth(on, start, end, colour); FillFogConstants gives mode 13, the vertex shader
  epilogue then fogs linearly by clip w (fogamt = (end - w) / (end - start)); the fog colour from the call.
  d3d::RenderState(rs) reads a render state. grass.cpp: around the blade draw (0x26CE80) FogByDepth with c13 and
  D3DRS_FOGCOLOR (138); logs 'gr2: grass fogged by depth'. The builder's alpha fade removed. To verify.
- Grass fogged by depth: confirmed better (user, 2026-11-29).
- Static pops, fifth playtest (7 F7s): the output's rough blocks (hf/rms) up to 0.92 against ~0.35-0.5 normally;
  check 3: ~0.6 s loud and rough at the limiter's ceiling with nothing starting; checks 5/6: a spike as two sounds
  start together (F8E90+5B20 48 kHz, 5F058+1DD0 44.1 kHz). The mix level alone can't tell a noisy sound from a
  distorting mix: each voice now measures its own signal's roughness (first channel as resampled, RMS of steps / RMS:
  white noise ~1.4, clean sounds far less) and its format tag; F7 lists the 10 roughest sounds started in the last 4 s
  and adds tag / rough to each start line. Suspect: Xbox ADPCM decoding of some sounds (static).
- Static pops, sixth playtest (13 F7s, 2026-11-30): every one of the roughest sounds is a 44.1 kHz mono ADPCM one
  (rough 0.6-0.9, all others 0.3-0.5; play starts all 0x...58 past a 0x200 boundary, e.g. 52A58, 55458, 61458,
  F0058, the same start with different lengths); most were mixed far off (sub 0.01-0.04), but the noisiest output
  blocks (hf/rms 0.70-0.76, normally ~0.35) came right after 52A58+28EC 44.1 kHz started at sub 0.38. Crackle meter:
  clicks mostly on the rear pair and centre. Next (built): each ADPCM sound's first 256 block headers are checked at
  its first mix (index 0..88, reserved byte 0); F7's roughest list shows 'bad ADPCM headers N of M'. Bad headers:
  what the 44.1 kHz sounds play there is not ADPCM blocks (their offset or format is read wrong).
- Seventh playtest (8 F7s, 2026-11-30): 0 bad headers on every sound (the 44.1 kHz ones are noisy by design, decoding
  ruled out); the front pair's blocks all normal (hf/rms max 0.54). The crackle meter instead showed the LFE (8
  channel device, 7.1) with 200-294 clicks a second alone, steps up to 1.27: the sub carried full range sound. The
  console's Dolby Digital encoder band-limits LFE to 120 Hz. Fix (SDK dsound.cpp SubLowPass): 2nd order Butterworth
  120 Hz low pass on the LFE before the limiter. To verify: pops gone; crackle meter no longer counts LFE clicks.
  Centre bursts (883 clicks in a second) remain unexplained (maybe gunfire, the meter can't tell).
- Eighth playtest (6 F7s, 2026-11-30): LFE clicks gone. The user's pops come in quiet scenes (ambience and voices
  only, no gunfire), and the crackle meter (step > 0.5) saw nothing at them: smaller jumps. Next (built, SDK
  dsound.cpp): a per voice pop finder. Each voice's output (its own signal x its loudest speaker gain, through a
  submix dry x distance) is watched for a jump over 0.02 in one sample: 'start' (first sample away from zero),
  'step' (over 6x its usual step, after 32 frames: a loop seam or bad data), 'ran out' (data ended away from zero),
  'stopped' / 'paused' (not mixed the next block while away from zero). Logged as 'sound: pop ...' (300 max) and
  listed by F7 for the last 4 s.
- Ninth playtest (8 F7s): the 'step' rule fired on the sounds' own 24 kHz transients (0.02-0.07, each twice from the
  2x resampling) and filled the 128 event ring, pushing start/stop events out. Seen anyway: check 2 three stops /
  run-outs (0.02-0.04) and a start; check 5 a looping 48 kHz sound (5B658+A950) starting at 0.156 at full level.
  'step' removed; 'freed' added (a voice released while sounding); log limit 2000.
- Tenth playtest (10 F7s): checks 1-6 each had several start / stop / run-out jumps of 0.02-0.05, mostly 24 kHz clips
  ~0.3 s long at consecutive bank offsets (13DEF0, 13F03C, 1424F8, 1446DC, 14584C, 147C4C...): voice lines played
  as word clips one after another, each starting and ending away from zero. Checks 7-10: none (no stream starved
  either; unexplained, maybe under 0.02). The SDK ignored SetEG (the console voices' envelopes) and StopEx's
  release. Fix (SDK dsound.cpp, kDeclick 96 frames = 2 ms): every voice fades in over its first 2 ms, a buffer out
  over its last 2 ms before its end, and a stopped buffer that was sounding (StopFaded) is mixed 2 ms more fading
  out, its position put back after. SetEG and StopEx now logged (16 each) to see whether GR2 relies on envelopes.
  To verify: pops gone; F7 pop lists empty or far smaller.
- Eleventh playtest (10 F7s): pop finder events 5 in the whole run (~98 before), every F7 list empty: the de-click
  works. GR2 never calls SetEG; StopEx always flags 0 (no release envelope). The user still pressed F7 10 times, so
  something else pops. No output underruns logged. Next (built): a stream packet that is not whole ADPCM blocks is
  logged (its next packet would start mid block), and F7 lists jumps at the output itself on any speaker (over 0.03
  and 10x that speaker's steps of the last ~10 ms), whatever made them.
- Twelfth playtest (13 F7s): no stream packet off the ADPCM blocks, no voice start / stop pops. Every check has an
  output burst 0.3-1 s before the F7 (reaction time): within one ~10 ms block, dozens of samples swing +-0.1-0.6 with
  alternating signs from a near silent speaker (usual step ~0.01): white noise, static. Mostly the back pair
  (BL BR) first, then fronts / centre. Nothing starts or stops then, and the back pair is fed mostly by the
  effects image (reverb, crosstalk, the unknown pass-through effects 2, 3, 8-11). Next (built): dsp::Report() per
  block, each effect's output high end (mean squared step over its pointer buffers) against its own recent average
  and the voices' bins going in, attached to the first output jump of the block; output jumps one per speaker per
  block.
- Thirteenth playtest (14 F7s): at most bursts the voices' bins going in were already far past their average (x5 to
  x78) with the reverb / crosstalk following, so the noise mostly comes from a voice, not an effect; some blocks
  show the dialogue chain (1 filter -> 3 pass through -> 5 mixer) at x100+ with the bins' max unmoved (one dialogue
  bin, hidden in the max), and the reverb alone x407 / x3167 twice. Next (built): each voice's output high end per
  block (blk_hf), and at each output jump the 3 voices with the most, named by play region.
- Fourteenth playtest (5 F7s): two sources. (a) checks 1, 2, 4: a 2ch 48 kHz non-3D sound, 1065C0+F1E0, vol 0.63,
  restarted every 0.2-0.4 s, its first block's high end identical each time (9.29, 1000x the rest): most likely the
  player's automatic fire (user asked). (b) check 5 and parts of 2-4: the 44.1 kHz stereo ambience stream B01676D0
  (vol 0.69, bins 0 1 4 5) on top, single sample jumps of 0.03-0.13 on all four speakers together, 6-7 in 4 s, from
  a usual step of ~0.003. Content (a snap) or a decoding fault? Next (built): big jumps (> 0.03) in ADPCM voices
  counted by where they fall in the 64 frame block (across a join / at a block's first frame / elsewhere; streams
  apart), printed by F7: a decoder fault piles up at the joins, content spreads 1/64 each.
- User: (a) was their own fire; the pops come most where a group of enemies must be killed (combat). Gunfire
  replays one buffer while its last shot still sounds. Play on a playing buffer: from the start (flag 2) now logs a
  'restarted' pop when cut away from zero; without it the sound goes on where it is, its gains and de-click fade
  not begun again (the fade in would have dipped it to silence, a click of its own). Play is noted with "from
  start" / "(playing already)".
- Fifteenth playtest (7 F7s, combat area): ADPCM decoding ruled out for good: of 1.07 M big jumps (> 0.03), 16934
  across a block join and 16903 at a block's first frame, against 16750 each for even content (streams alone 89 /
  112 of 8218, even 128): the ambience stream's jumps are its recording. Gunfire: 46 plays from the start of 2ch
  48 kHz shot sounds (1065C0, 1339C0, 2151C0, each +F1E0), 'restarted' cuts of 0.02-0.05 while the last shot
  sounded. Fix: a buffer played from the start while sounding keeps its old position going under the new start,
  fading out over kDeclick (Voice tail / tail_pos), also when it was in its stop fade.
- Sixteenth playtest (11 F7s, last 5-8 caught pops well): still pops. In the quiet checks the top voice at each
  output jump is mostly the 44.1 kHz stereo ambience stream B01676D0 (bins 0 1 4 5, level 0.346): jumps of
  0.05-0.1 on all four speakers together. Decoding already ruled out (jumps spread evenly in the blocks and
  packets). Per voice filter suspected (SetFilter is a no-op in the SDK): ruled out, GR2 does not link
  IDirectSoundBuffer_SetFilter or CDirectSoundStream_SetFilter (image_symbols.h HAS_ 0; the 40 others it uses are
  found), nor SetEG. SetFilter calls are now logged anyway (NoteFilter). Left: the ambience recording's own
  transients (same on the console?). Next: the user compares the same spot on the Xbox by ear.
  The F7 sound diagnostics (pop finder, output jumps, dsp::Report, voice high end, ADPCM jump positions) are still in:
  remove once the audio is settled.
- User compared the same spot on the Xbox (2026-12-01): no pops there; they are ours. Suspect: the SDK's limiter
  (Limiter, ours, the console has none): instant attack, the gain drops in one sample at a peak, so every speaker,
  the quiet ambience too, steps at once (jumps on all four speakers together, in combat). Next (built): each output
  jump carries the limiter gain the frame before and at it; F7 counts jumps with the gain moving > 0.01 in that
  frame against without.
- Limiter ruled out (5 F7s): the gain moved at 0 of 577 output jumps. User: the pops come standing still with
  nothing happening too, not only in combat. Next (built): F7 writes the last 4 s to out\build\release\sound_checks
  (git ignored: game audio): check_N_output.wav (6 ch float, as sent to the device) and, per stream mixed in that
  time, check_N_stream_OBJ.wav (its own decoded 2 ch, before levels / fades) with _where.bin (uint32 pairs per
  frame: packet address, frame in it). To analyse sample by sample where each pop starts.
- Capture run (8 F7s): at the detector's output jumps, all three streams (B01676D0 44.1 kHz ambience, B0167750 /
  B01677D0 24 kHz) are smooth (steps 0.01-0.04 after their levels): the streams are cleared. Sample by sample the
  "jumps" are ordinary waveform (+-0.1 every ~20 samples, the same on all four speakers) in a quiet passage: the
  detector cannot tell a pop from a loud bright sound. Next: the user listens to the WAVs and gives the check and
  second of a pop; that spot is then traced. Analysis scripts in the session scratchpad (pops.ps1, around.ps1).
- User: check_8_output.wav is "basically all clicks (4-5)". Its six detector events (-3.02 -2.29 -1.77 -1.46 -1.18
  -0.53 s) are mostly one sided (left pair or right pair, 0.07-0.2 in 2-3 samples); the voices named are only the
  quiet streams, but the reverb's high end is x187 / x566 / x723 / x5019 its recent average at them (voices in x10 to
  x119). Cause (likely): dsp::SetListener passed every IDirectSound_SetI3DL2Listener to Reverb::Set, which fades the
  reverb out (128 ticks at 24 kHz), swaps the settings and fades back in: a ~10 ms dip of the whole reverb tail per
  call. Fix (SDK dsp_image.cpp): settings identical to the last applied are ignored (reset at Load, the reverb
  rebuilt off); the log says every 30 s 'reverb settings: N calls, M changed something'. To verify by ear.
- Still clicking, and no 'reverb settings' line at all: GR2 hardly calls SetI3DL2Listener; not the cause (the
  dedupe is kept, harmless). The reverb's ratio at the pops was against a near silent recent average. Re-read: the
  check 8 pops are one sided (left pair or right pair), a 3D sound's shape, and 3D sound goes through submixes,
  which the voice list left out. A submix's ITD ear history (ear[], 64 samples, delays up to 31) and its I3DL2 high
  cut state (hf_low) were kept while it sat unfed: when its feed stopped, the delayed ear's last samples were cut
  mid wave; when fed again, the delayed ear first played the previous sound's samples. Fix (SDK dsound.cpp Render):
  a submix is mixed one block more after its feed stops, input silent (fed_last), so the delayed ear plays out and
  its history and filter end silent; a direct voice's ear and hf_low are cleared when a new sound starts on it.
  To verify by ear.
- Still clicking (11 F7s through a cluster): merged timeline of checks 3-11 shows one sided steps of 0.04-0.14 a
  few times a second (and 0.5-1.1 at 108-111 s, gunfire); waveform analysis cannot tell them from content, the
  checks' alignment is +-15 ms. Next (built): F6 sound test (SDK dsound.cpp g_test, label top left via
  app/menu.cpp, logged 'sound test: ...'): normal -> no ear delay (ITD) -> no high cut (I3DL2 HF) -> no effects
  (dsp::Run skipped) -> streams muted -> 3D sounds muted -> other sounds muted -> normal. The user stands in the
  clicking spot and says with which mode the clicks stop.
- F6 results (user): clicks with normal, no high cut, streams muted, other sounds muted; none with no ITD, no
  effects, 3D muted. But all three of those silence the 3D sounds (no ITD left the ear rows SplitEars moves their
  gains to empty; 3D bins 6-9 reach the speakers only through the effects image), so: the clicks are in the 3D
  sounds. Next (built), modes inside the 3D path, all audible: 3D ear delay zero (itd 0) -> 3D held (a submix's
  gains and itd frozen) -> crosstalk effect off (dsp::SetCrosstalkOff, inputs straight through) -> 3D muted.
- F6 results 2 (user): pops with crosstalk off and with ear delay zero; none with 3D held or 3D muted: the pops come
  from a 3D voice's levels changing (Levels: att, I3DL2 direct, front / back share; no left / right term). Next
  (built): 'sound: 3D level jump OBJ a -> b' when a 3D voice's summed speaker and crosstalk gain moves > 0.1 and
  > 30% in one block, with att, direct, front, back and azimuth before and after (400 lines max).
- 3D level jump log (30 s standing in the spot, 400 lines): submixes still sounding have their distance level
  collapse in one block at an unchanged azimuth (att 0.396 -> 0.010 at -173; one rises and is cut 8 ms later), and
  submixes start from att 0 at a stale place. Cause: the SDK applied every 3D setting at once and
  IDirectSound_CommitDeferredSettings was a no-op, but GR2 (which links CommitDeferredSettings) sends them
  DS3D_DEFERRED: positions moved before their sounds did. Fix (SDK dsound.cpp): with apply & 1 the buffer's
  SetPosition, SetMin/MaxDistance, SetI3DL2Source, SetMode, SetAllParameters and the listener's SetPosition,
  SetAllParameters, SetOrientation queue (g_deferred_voice by object, g_deferred_listener) until Commit, which
  applies them all (logs the first 4 commits' counts). To verify by ear; the 3D level jump log should shrink.
- That build: no sound at all once a level loaded (user). Commits came (21 voice + 2 listener settings), but the
  deferred SetI3DL2Source kept the structure's address and read it at the commit, when GR2's structure (on its
  stack) held something else: 'direct inf', and inf / NaN through the mix held the limiter at 0. Fixed: the 9
  words are read at the call (ReadI3DL2 / I3DL2Words) and applied at the commit, buffers and streams; SetI3DL2
  ignores non-finite levels; the limiter zeroes any non-finite sample.
- Sound back; 3D level jumps 7 in the run (were ~400 in 30 s): the deferred settings work. The user still heard a
  pop at the mission's start: 7.914 s 'pop paused 0.131' on stream B0167FD0 (44.1 kHz, the loading music), cut in
  one sample, and a stream running dry ('ran out' x5). Fix (SDK dsound.cpp): each voice keeps its last frame's output
  per bin (out_last, from last_row and the lanes' gains); a cut (not mixed the next block: paused, a stream run dry
  mid block, freed while sounding) adds it to g_decays, which decays to zero (x0.97 per frame, ~3 ms) on top of the
  mix; a voice back after a cut fades in again (pop_n = 0). Not covered: a source's dry into its submix.
- Next run: still some pops (user); the pop finder logged none at all; 146 3D level jumps in the run, mostly a
  submix moved between its parked place (att 0, direct 0.447) and a new sound's place as sounds start / end.
  Now (built): a jump is logged one by one only when the submix has input that block (RMS >= 0.001, with it);
  input-less ones are counted ('3D level jumps with no input so far'). The user presses F7 at each pop to match.
- That run (8 F7s): every F7 follows, within ~0.1-1 s, a submix parked (level X -> 0, att -> 0, direct -> 0.447,
  azimuth to ~70) with loud input that block (RMS 0.24-0.65, the same values recurring: 0.6307, 0.2418 = the same
  sound content each time); one input-less jump in the whole run. Next (built): each such jump (input > 0.05) lists
  its feeding sources (playing / stopping, seconds since start, play region, position, dry level): a new sound
  started before its voice moved, or a sound cut off mid play by the park?
- Answer (5 F7s): every one is fed by a NEW sound in its first block (0.010 s in, pos 480; 48 kHz shots / impacts
  EADA8, EA3D0, E4C58, 5CE0C): GR2 plays the source at once and sends its voice's place DS3D_DEFERRED, committed a
  little later; our mixer started the sound before the commit, so its first 10 ms (its attack, the loudest part)
  played at the voice's stale place and level, then the commit moved it: a 10 ms burst = the pop. Fix (SDK
  dsound.cpp): once the title has committed (g_commit_seen), a 3D source played (is3d or with a submix, not a replay
  that goes on) waits (wait_commit) until the next CommitDeferredSettings before it is mixed; 100 ms at most.
  To verify by ear.
- Still some (user): the same jumps, now after the hold: the commit itself parks the submix (GR2 starts a 3D sound
  silent and places it a frame later), so the pop was the submix's level ramp from the previous sound's place
  (has_gain kept) to the park across the new sound's first block: its attack at the old level. Fix: Play of a new
  source on a submix no other playing source shares clears the submix's has_gain, so it takes its current level at
  once (the hold and this together: the first block silent, as GR2 meant).
- **Confirmed (user, 2026-12-01): no pops in the playtest.** Log: 0 3D level jumps with input (were ~190 a run),
  0 pop finder events. The pops' fixes that stay: DS3D_DEFERRED honoured with CommitDeferredSettings, 3D sources
  held for the commit, a submix's level fresh for a new sound, the de-click fades (start / end / stop / restart
  tail / cut decay), submix flush block, sub (LFE) 120 Hz low pass, I3DL2 words copied at the call, non-finite
  guards.
- Cleanup (2026-12-01): removed the F6 sound test (dsound, dsp crosstalk switch, main.cpp key, menu.cpp label),
  the F7 WAV captures, the output jump detector and limiter gain record, dsp::Report, per voice high end, the
  ADPCM jump counts and header check, the pop finder ring and log, the 3D level jump log, the SetFilter / SetEG /
  StopEx logs, and the reverb settings dedupe (it fixed nothing; dsp_image.cpp/.h are back as committed). Kept: the
  fixes above, F7's earlier sound check (starts, roughness, output blocks), the crackle meter, the 'commit:' and
  'stream packet not whole ADPCM blocks' one-off logs. Old captures stay in out\build\release\sound_checks (git
  ignored; game audio): the user may delete them. The analysis scripts were in the session scratchpad.
- Grass popping in and out by the fence at mission 1's start (user screenshots + F9, 2026-11-30). Mission 1 has two
  grass objects (64x32 and 128x96 grids; the first at the full 8x reach, the second held to 5.08x by the fog). Next:
  A/B with run_grass_game.bat (the game's builder) and with Grass Distance 1x.
- Fence popping diagnostic 1 (2026-11-30): the two objects are picked and drawn in turn (pick A, draw A, pick B,
  draw B): the single-object reach hold works; visible cell counts change smoothly with the camera. Cell pass (0x26C6A0):
  R = +0x218 x +0x21C; within R the cell's box is frustum tested (0x367B0: fail clears bits 0, 1); near (bit 1) within
  grassdistalpha [0x5AE470]; density level bits 4-5 = min(int(d / (R / 2)), 1); cross fade in byte 1. Diagnostic 2:
  per object, per second, the cells whose visible / near / density / cross fade flags changed between draws.
- Diagnostic 3 (cells within 15 m of the camera, c100; cell centre from the grid transform): cells 9-13 m away turned
  not drawn (bits 0 and 1 cleared) while well within reach (126 m) and others came on late. Cell pass: within reach the
  box goes to the view's 0x367B0: frustum planes (view +0x12C, 0x37780), then the view's occluders (list +0x18C, count
  +0x19C, each [+0x10](box) true = hidden) -> 1 = not drawn. Mission 1's fence area has occluders; at 1x no grass
  reached past them. **Fix:** grass.cpp wraps 0x26C6A0 (g_cell_pass) and 0x367B0: during the cell pass the occluder
  count is set to 0 for the test (frustum kept). Logs 'grass cells tested without the view's N occluders' once. The
  near-cell / flag-change / per-draw diagnostics in the 0x26CE80 hook are TEMPORARY. To verify.
- Not occluders: the view had none (the skip never logged), removed. F8 (135228, frames 274 -> 275): the patch right
  of the soldier, mid screen, comes and goes; the user can toggle it by turning the camera alone. So 0x37780 (box vs
  the view's 6 planes at +0x12C: normal xyz, distance, 16 bytes each) rejects cells in view. Diagnostic: a cell within
  15 m rejected during the cell pass is logged with its box, the view position (+8) and each plane with the box's
  farthest corner along it ('gr2: grass cell rejected').
- Rejections that flip (accepted -> rejected) within 15 m: all at a side plane by 0.02-0.03 m (cells at the screen's
  edge; the side planes ~105 deg across, widescreen right): the frustum test is not it. The cell pick 0x26C080 is a
  square window of reach cells around the camera (not by direction). Next diagnostic (grass_builder.cpp): blades built
  within 15 m of the camera per draw, by pass and type, logged when they jump > 25% from the object's last draw, with
  the loop direction (rows / columns, chosen by the camera's heading).
- On-screen near blades (projected with c96..c99): at one camera spot (-167.2, 108.0) they flip 605 <-> 185 as the
  camera turns (both passes, both types): visible grass skipped. The draw's lines span the whole C080 window
  ([ebx+4..0x10], far to near by the camera's heading): not the line range. So cells are marked not drawn. The
  rejection logger now logs only flips while the camera stays put (turning on the spot), each plane with the box's
  nearest..farthest corner values.
- Rejections while turning on the spot: all just past a side or the bottom plane (0..0.06 m; bottom for cells 2-4 m
  under the camera). The frustum is 102 x 71 deg (16:9), matching the draw: the culling looks legitimate, and the
  on-screen blade count (projection from c96..c99, my reconstruction) may be off. TEST build: cells within 25 m are never
  culled by 0x367B0 during the cell pass ('gr2: grass TEST' logged once). If the popping stops, culling it is (keep it
  as the fix); if not, culling is ruled out.
- TEST (no culling within 25 m): still pops -> culling ruled out. Next: d3d8.cpp UpVertices cuts any draw above half the
  4 MB ring (2 MB) silently; the game's builder's push buffer grass is joined into one draw (could exceed it). TEMPORARY
  log 'd3d8: UP ring in the last second: largest, cut, bytes, half turns' when anything is cut or > 4 MB a second.
- Floating grass on the night vision map (user screenshots, F9): its grids had 205 / 105 edge points filled (the last
  row / column copied from the inner neighbour by FixGrassHeights). TEMPORARY logs: each grid's corners in the world
  ('gr2: grass grid'), the camera every 5 s ('gr2: grass camera at'): is the floating patch on a grid edge?
- UP ring: never cut (largest ~0.9 MB), 120-280 MB/s, 60-140 half turns a second; the render thread copies each draw's
  vertices into its own upload buffer when it records it (UploadVertexBuffers), so a turned half is safe: ring ruled out.
- Next diagnostic (grass_builder.cpp): with the near blade jumps, the on-screen cells within 15 m (centre at the four
  corners' mean height, projected with c96..c99): how many, with the visible bit, in a marked line (flags bit 2 of the
  line's first point, as captured at the draw's start), with grass. Which drops with the blades: cell pass or marks.
- Floating grass found: the night map's grids 108x96 (x 108.2 .. -107.8, y -17.2 .. 174.8) and 72x32 (x 141.6 .. -74.4,
  y -111.7 .. -15.7); F9 camera at 25.7 -15.0, on the 72x32's last row (y -15.7), whose heights FixGrassHeights copies
  from the row inside (every last row / column point is the placeholder: 205 = 108 + 96 + 1, 105 = 72 + 32 + 1). Fix:
  the cells of the last column and row lose their grass too (density cleared, like hole cells); the neighbouring grid
  covers the ground. To verify.
- Edge cells taken off left a bare strip (user). Now the edge points continue the slope of the two points inside
  (2 h1 - h2; a hole inside: copied), the edge cells keep their grass. To verify.
- Slope guess: grass back, still a little above a hill (user screenshot, 2026-11-30). Now FixGrassHeights keeps a list
  of the grids fixed in this mission world (dropped when [0x5DA460] changes or a grid is let go / loaded again); an edge
  point lying over another grid's own (file) points takes that grid's ground (bilinear), the slope guess elsewhere. All
  the grids' edges are redone when one is added. Logs 'grass grid CxR: N of M edge points from another grid's ground
  (the slope guess off by up to X m)'. Still a little above (user).
- **Settled (user, 2026-11-30): the bare strip is right**: the Xbox shows no grass there. FixGrassHeights now makes
  the edge points holes (-200), so the hole pass clears the last column and row cells' density. The grid list, the
  slope guess and the grid-corner log are removed.
- **Popping cause found** (log 2026-11-30): every visible on-screen cell left unmarked was in row 0, mark point 0.
  The cell pass writes row r's mark to point (0, r) and then column c's to point (c, 0) (0x26CE16..0x26CE76: set if
  any near bit in the column's window rows, else cleared), so column 0's mark overwrites row 0's. Above 2x the window
  reaches column 0 and row 0's grass follows column 0's near cells, i.e. the view. Fix (grass.cpp, wrapper of
  0x26C6A0): after the pass, row 0's mark is set again if the window holds row 0 and a visible cell in it. The 0x367B0
  hook (25 m TEST, rejection logger) removed. **Confirmed (user, 2026-11-30): grass stays at the fence**; log: no
  unmarked visible cells, every near visible cell marked. The TEMPORARY diagnostics are removed (grass.cpp per-draw /
  flag-change / near-cell / camera / pick-order logs, grass_builder.cpp near blades and unmarked-line log, d3d8.cpp
  UP ring log).
- Popping found (night map run's mission 1 part, camera still at -167.4 108.1): on-screen near cells 15, all with the
  visible bit, but only 15 / 7 of them in a marked line by turns; blades 640 / 208 with them. Row marks: the cell pass
  (row loop rows [+0xC..+0x10], cols [+4..+8]) resets [ebp-1] per row, sets it in the visible path (0x26CC9E), and at
  the row's end sets / clears bit 2 of point (0, row) (0x26CDD6..); column marks after it from the near bit into
  point (col, 0) (0x26CE16..). Next log: each visible on-screen near cell in an unmarked line (cell, flags, the mark
  point's flags now and as captured, the window).
