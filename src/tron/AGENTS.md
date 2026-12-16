# src/tron/ Directory

## Summary
Game logic and main application layer implementing the Armagetron lightcycle game. Built as `libtron.a` and the main executables.

**Doxygen Group**: `@defgroup Game` - Game library. Concrete classes for cycles, walls, score keeping (defined in README.md)

## Details

This directory contains the high-level game logic that builds upon the engine layer. It implements the actual Tron/lightcycle gameplay, AI opponents, game modes, menus, and application flow. The library is built as `libtron.a` and includes the main entry points for both the client (`armagetronad_main`) and dedicated server (`armagetronad_main_master`).

Key components include: the main game class (`gGame`) managing game state, rounds, and settings; AI system (`gAIBase`, `gAICharacter`) for computer-controlled players; arena management (`gArena`); cycle physics and movement (`gCycle`, `gCycleMovement`); game entities like explosions (`gExplosion`), walls (`gWall`), win zones (`gWinZone`), sensors (`gSensor`), sparks (`gSparks`), particles (`gParticles`); spawn system (`gSpawn`); HUD and UI (`gHud`, `gLanguageMenu`, `gLogo`, `gMenus`); server browser (`gServerBrowser`); game parsing (`gParser`) for map/config files; team management (`gTeam`); camera control (`gCamera`); and friends/server favorites system.

The `gGame` class inherits from `nNetObject` for network synchronization. Game settings (`gGameSettings`) configure match parameters. The module coordinates between engine (physics), network (multiplayer), render (graphics), and UI (menus) layers.

## Directory Structure

```
.
├── README.md             # Doxygen @defgroup Game definition
├── gAIBase.cpp            # AI base class
├── gAIBase.h             # AI base class header
├── gAICharacter.cpp       # AI character implementation
├── gAICharacter.h        # AI character implementation header
├── gArena.cpp             # Arena/level management
├── gArena.h              # Arena/level management header
├── gArmagetron.cpp        # Main game entry point
├── gCamera.cpp            # Game camera control
├── gCamera.h             # Game camera control header
├── gCycle.cpp             # Lightcycle game logic
├── gCycle.h              # Lightcycle game logic header
├── gCycleMovement.cpp     # Cycle movement physics
├── gCycleMovement.h      # Cycle movement physics header
├── gExplosion.cpp         # Explosion effects
├── gExplosion.h          # Explosion effects header
├── gFloor.cpp             # Floor rendering
├── gGame.cpp              # Main game loop and state
├── gGame.h               # Main game loop and state header
├── gHud.cpp               # Heads-up display
├── gHud.h                # Heads-up display header
├── gLanguageMenu.cpp      # Language selection menu
├── gLanguageMenu.h       # Language selection menu header
├── gLogo.cpp              # Logo display
├── gLogo.h               # Logo display header
├── gMenus.cpp             # Menu system
├── gMenus.h              # Menu system header
├── gParser.cpp            # Configuration/map parsing
├── gParser.h             # Configuration/map parsing header
├── gParticles.cpp         # Particle effects
├── gParticles.h          # Particle effects header
├── gSensor.cpp            # Sensor logic
├── gSensor.h             # Sensor logic header
├── gServerBrowser.cpp     # Server browser
├── gServerBrowser.h      # Server browser header
├── gSparks.cpp            # Spark effects
├── gSparks.h             # Spark effects header
├── gSpawn.cpp             # Player spawning system
├── gSpawn.h              # Player spawning system header
├── gStuff.cpp             # Miscellaneous game utilities
├── gStuff.h              # Miscellaneous game utilities header
├── gTeam.cpp              # Team management
├── gTeam.h               # Team management header
├── gWall.cpp              # Wall management
├── gWall.h               # Wall management header
├── gWinZone.cpp           # Win zone logic
├── gWinZone.h            # Win zone logic header
├── gFriends.cpp           # Friends list management
├── gFriends.h            # Friends list management header
├── gServerFavorites.cpp   # Server favorites
└── gServerFavorites.h    # Server favorites header
```

## Technologies

- **Language**: C++
- **Build System**: Autotools
- **Dependencies**: libengine.a, libui.a, libnetwork.a, librender.a, libtools.a, thirdparty/particles

## Coding Conventions

- **Class Prefix**: `g` for game logic classes (gGame, gCycle, gArena, etc.)
- **Naming**: `sg_` prefix for global game state variables/functions
- **Game Loop**: `GameLoop(bool input)` in `gGame` drives simulation and rendering
- **Network Objects**: `gGame`, `gCycle` inherit from `nNetObject` for sync
- **Settings**: `gGameSettings` struct for match configuration
- **Menus**: `gMenus` implements in-game menu system
- **AI**: State-based AI with difficulty levels
- **Game States**: Finite state machine for match progression

## Key Patterns

- Singleton pattern for game state management
- State pattern for game modes and AI
- Observer pattern for game events
- Factory pattern for game object creation
- Mediator pattern for game coordination
- Command pattern for player actions

## Build System

- Compiled as `libtron.a` static library
- Main executables: `armagetronad_main` (client), `armagetronad_main_master` (dedicated server)
- `armagetronad_main` sources: `tron/gFloor.cpp` (entry point)
- `armagetronad_main_master` sources: `network/master.cpp`
- LDADD: `libtron.a libenginecore.a libengine.a libnetwork.a libui.a librender.a libtools.a`
- Includes `-I${top_srcdir}/src/thirdparty/particles -I${top_srcdir}/src/tron`

## Cycle sound

`CYCLE_ENGINE_SOUND` controls the continuous motor for all cycles on this client at spawn. Keep turn and impact cues independent of it.

## Optional Legacy graphics

The bright wedge at the rear tyre follows distance along the fitted wall. Keep its falloff aligned in the main and reflected views. The side vent lights the authored slats in the body recess. Keep the rider, tyres and nearby bodywork outside this effect.

The articulated rider uses optical X to distinguish the shell (+1) and visor (−1) from the suit (0). Only the helmet catches the extra canopy strip. Round wheel finish IDs after interpolation. Preserve cyan and amber edges around the bright light guides.

The Legacy fairing uses black metal under a clear coat. Keep the narrow overhead glints separate from the cloth, visor and emissive inlays. The fast material uses a single filtered strip. Wheel finishes come from the third optical component, which the rider uses separately for pose weights.

`gGraphicsStyle.cpp` owns the Classic/Legacy choice and appearance preference persistence. Presets are applied on a real style change; selecting the current style preserves user overrides unless switching out of an active Moviepack. Saved appearance values are restored after resource defaults and before autoexec, so explicit configuration overrides still work. `GRAPHICS_STYLE_DEFAULT` applies a fallback preset only while no style is selected.

`gCycleVisuals.cpp` owns Classic/moviepack loading and texture ownership transfer. A live cycle refreshes these resources when its requested presentation changes; track the loaded format separately from the requested preference. Legacy uses a shared mesh and releases per-cycle Classic textures. The rear lights require active braking with reserve remaining. Model, stadium and optical-effect implementations are in `.cpp` files behind their small public headers. Simulation steering and collision geometry remain separate.

The Display Settings switch and the detailed Floor Mirror menu both use `sr_floorMirror`. Show any nonzero mode as on. Enabling from off selects objects and walls. Legacy uses `InlaidFloor` by default when floor mirroring is off. With a textured floor, `gArenaBackdrop` and `gLightwallMaterial` then add local reflections under the lamps and ribbons. With mirrors off, the tyre contact shadows and soft light pools ground the bike. The full mirror pass handles mirrored bikes when enabled. Use the same longitudinal coordinate for each ribbon and its reflection, with the floor at v=1 for the reflection. Draw the floor spill before the membrane. Round the footprint at the physical ends and where the fitted section takes over from the straight wall. Set `floorSheen` at draw time so cached walls can switch back to full mirrors without doubling the highlights. Check the join at the rear tyre during turns. Stadium bounds include these reflections and must only be culled outside display list recording.

Use `gLightColour` to keep lightcycle and ribbon emission in the rider's colour. Limit the combined RGB channels with a common scale and keep pale highlights confined to the filament. Keep the cool white nose lenses and local glow. Leave the track ahead free of a projected headlight cone. Wheel and suit inlays stay in the player's colour. Keep the dark glass, cyan fixture light and atmospheric haze on the single arena floor.

Keep sharp markings separate from their soft light spill. The wheel and ribbon shaders integrate the pale core and coloured edges across each pixel. The inlaid track spans four configured grid intervals per axis. Its curved lanes and recessed panel outlines are baked into mirrored quadrants of one 2048×2048 texture with mipmaps on the single playing plane. Keep the interior of each trail translucent. Animate broad patches along its length and mirror the same light below the floor. Check the trim and rail edges in motion as well as in stills.

Draw the stadium lenses and their concentrated halos in the direct view. Only the broader diffuse spill reaches the mirror. Keep bike lights, ribbons, sky and glass independent of the lamp brightness. Detect the floor pass from the model-view transform without recording a view-specific omission in display lists.

The stadium draws solid surfaces for all rim sections before blending light across them. Each segment keeps indexed geometry on the GPU and bounds per group of 24 triangles. Reject a group only if its full bounds are outside the camera. Keep the original arrays for display lists, context recreation and older drivers. Release buffers on eviction and before a context change. A split fixture has just one halo owner. With mirrors off, only soft pools of light reach the floor. Leave sharp lamp images to the mirror pass. Sample the cloud layer by view direction to keep it continuous around corners. Extend sky coverage above the stands so a low view across the diagonal never sees a gap. In perspective floor reflections, the uppermost sky vertices meet above the camera to close the opening seen from overhead. Keep label height relative to the Legacy bike and the original camera framing.

The cycle shader samples the canopy in arena coordinates. The camera target collects directional light from nearby cycles in one player-list pass. Other nearby bikes sample the target only. Use each cycle’s local presentation colour, and keep all of this lighting out of gameplay and network state. Group 3 uses the bike's visual bank for upper-body movement, with zero travel at the grips and pegs. A negative visor U and positive travel identify articulated assets. Older exports still need the suit mask. Match the light visibility bounds to the full beam at maximum speed and bank.

`gLegacyView` uses the active projection for visibility and screen size. Keep the camera target at the resolution selected for this session. Native and 4K use the authored mesh, Full HD and fast HD use the sport mesh, and fast low resolution uses the race mesh. Opponents can switch to the sport, race or distant mesh as they recede. Require matching material slots, matching axles and fewer vertices for each reduced mesh. Fall back to the authored model if a variant is unavailable. The tyre contact surface, wheel animation and construction lights all use the same axle height. Camera and collision calculations are independent of mesh selection.

On Asahi G15C, submit Legacy stadium and bike triangles through `gLegacyView::DrawTriangles`. Keep buffer offsets in bytes and advance client indices in elements. Share the 8192-triangle budget between bikes, arena segments and views, resetting only after a real swap. Let the swap submit the final group if it exactly fills the budget. The local M3 Max driver has exhausted its parameter buffer on large scenes. For single-sample bike draws, project with the same lean and axle transforms as the shader. Keep uncertain pixel coverage, preserve triangle order and use the static buffers for multisampling, near-plane crossings and other drivers. On AArch64, project rigid positions in groups of four with NEON and keep the scalar rider transform for banked poses. Test four triangles together with NEON. Match the scalar coverage predicate and draw only the compacted prefix of the reusable index buffer.

Sample the fragment impulse independently of the initial position in `gImpactAnimation`. Each shard has two shallow caps around a scalene triangle. Use the lowest rotated corner for ground contact. Keep the illuminated cut, its halo and its reflected face tied to the same age-based sample in `gExplosion.cpp`. Skip the local reflected face when full mirrors already draw the fragments. Preserve the short local flash and separate the visual timing from the wall opening.

The trail uses filtered folds of light along the full translucent sheet. Keep the moving floor light and refraction aligned through turns. Preserve the coloured rails at a distance. In the main view the first membrane samples one reduced copy of the opaque viewport for refraction. Every edge pass runs before the first membrane. Reset the copy on each view, clamp it to that viewport, and release it on context changes. Fast rendering, multisampling and older drivers use the translucent sheet without the scene copy. Compare a side glance, a turn and a collision at gameplay distance.

Keep wire colours and bot selection independent of the host’s display settings. Legacy materials and mesh lookups belong only to Legacy drawing; suit-mask sampling requires an active material shader. Preserve the recorded configuration load order, and only restore settings explicitly supplied by the user over the chosen preset.

Preserve the PR turn queue. Each simulation step processes at most one buffered turn, and only after the legal turn time.
