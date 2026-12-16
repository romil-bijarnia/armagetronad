# src/test/ Directory

## Summary
Unit and integration tests for Armagetron Advanced components, including coding style demonstration.

**Doxygen Group**: `@defgroup Tests` - Unit and integration tests (defined in README.md)

## Details

The test directory contains test programs for verifying the correctness of Armagetron Advanced components. Tests cover parsing logic, data structures, geometry, memory management, and other critical functionality. **CodingStyle.h and CodingStyle_test.cpp demonstrate ideal coding style with functional, testable examples.**

Tests are compiled as separate programs that link against the relevant project libraries. The main test executable `unit_tests` combines most tests using the doctest framework, while `chat_prefix_test` is a legacy standalone test. Tests can be run independently or as part of the test suite during development and CI/CD pipelines.

## Directory Structure

```
.
├── README.md                 # Doxygen @defgroup Tests definition
├── TODO.md                   # Known bugs, oddities, and unwritten tests
├── CodingStyle.cpp             # Coding style demonstration implementation
├── CodingStyle.h               # Ideal coding style demonstration header
├── CodingStyle_test.cpp        # Tests for coding style examples
├── MockConsole.h               # Helper to capture/suppress console output
├── Statics.h                   # Static initialization helper
├── unit_tests_main.cpp         # Main test harness entry point
├── chat_prefix_test.cpp        # Legacy chat prefix parsing tests
├── configuration_integration_test.cpp
├── eAxis_test.cpp              # Axis class tests
├── eCoord_test.cpp             # Coordinate system tests
├── eGameObject_test.cpp        # Game object tests
├── eGrid_test.cpp              # Grid tests
├── ePath_test.cpp              # Path tests
├── ePlayerNetID_test.cpp       # Player network ID tests
├── ePlayer_test.cpp            # Player tests
├── eRectangle_test.cpp         # Rectangle geometry tests
├── eTeam_test.cpp              # Team tests
├── eTimer_test.cpp             # Timer tests
├── engine_integration_test.cpp
├── geometry_system_test.cpp
├── md5_test.cpp                # MD5 hashing tests
├── memory_management_test.cpp
├── nMessage_test.cpp           # Network message tests
├── nNetObject_test.cpp         # Network object tests
├── nNetwork_test.cpp           # Network tests
├── nServerInfo_test.cpp        # Server info tests
├── nSocket_test.cpp            # Socket tests
├── network_integration_test.cpp
├── performance_test.cpp
├── tArray_test.cpp             # Dynamic array tests
├── tCallbackString_test.cpp    # String callback tests
├── tCallback_test.cpp          # Callback system tests
├── tColor_test.cpp             # Color handling tests
├── tCommandLine_test.cpp       # Command line parsing tests
├── tConfiguration_test.cpp     # Configuration system tests
├── tConsole_test.cpp           # Console tests
├── tCrypt_test.cpp             # Cryptography tests
├── tDirectories_test.cpp       # Directory management tests
├── tEventQueue_test.cpp        # Event queue tests
├── tException_test.cpp         # Exception system tests
├── tHeap_test.cpp              # Heap memory tests
├── tLinkedList_test.cpp        # Linked list tests
├── tList_test.cpp              # List container tests
├── tLocale_test.cpp            # Localization tests
├── tMath_test.cpp              # Math utilities tests
├── tMemStack_test.cpp          # Memory stack tests
├── tRandomizer_test.cpp        # Randomization tests
├── tResourceManager_test.cpp   # Resource manager tests
├── tRing_test.cpp              # Ring buffer tests
├── tString_test.cpp            # String class tests
├── tSysTime_test.cpp           # System time tests
└── time_system_test.cpp
```

## Technologies

- **Language**: C++ (C++11 features)
- **Build System**: Autotools (integrated with main src/Makefile.am)
- **Test Framework**: doctest (primary), custom harness (legacy)
- **Dependencies**: project libraries (libtools, libnetwork, libengine, libui, librender, libtron)

## Coding Conventions

- **Test Style**: doctest framework for most tests, BDD patterns (GIVEN/WHEN/THEN) encouraged
- **Coding Style Reference**: CodingStyle.h demonstrates ideal patterns including Rule of Zero/Five, reference counting, enum flags, smart pointers (tRefPtr), const-correctness, noexcept, and more
- **Assertions**: doctest assertions and project's assertion macros (tASSERT, etc.)
- **Integration**: Tests link against actual project libraries
- **File Naming**: Test files follow `_test.cpp` naming convention

## Key Patterns

- Unit testing with doctest framework
- BDD-style test organization with GIVEN/WHEN/THEN
- Coding style examples serving as both documentation and testable code
- Direct library testing against production code
- Geometry and data structure verification
- Memory management testing with reference counting
- Exception safety testing

## Automated Tests

- `unit_tests`: Main test suite with doctest
  - **CodingStyle tests**: Demonstrates ideal coding patterns (cCounter, cReferenceCounted, smart pointers, enum flags) with BDD-style tests
  - Tests coordinate systems (eCoord, eAxis, eRectangle)
  - Tests data structures (tArray, tList, tLinkedList, tRing)
  - Tests memory management (tHeap, tMemStack)
  - Tests utilities (tString, tColor, tCallback, tRandomizer, tMath, tSysTime)
  - Tests exception handling
  - Tests command line parsing (tCommandLine)
  - Tests event queue system (tEventQueue)
  - Tests directory management (tDirectories)
  - Tests cryptographic utilities (MD5)
  - Tests engine components (eTimer, eGrid, ePath, ePlayer, eTeam, ePlayerNetID)
  - Tests network components (nSocket, nNetObject, nMessage, nServerInfo, nNetwork)
  - Tests configuration and resource management (tConfiguration, tResourceManager)
- `chat_prefix_test`: Legacy test for XML parsing
  - Tests parsing of player chat messages
  - Validates prefix formatting
  - Ensures proper handling of special characters

## Legacy renderer tests

Check that the illuminated nose lenses and wheel pool remain visible while the track beyond the wheel pool stays clear for level and banked riders.

Render both stadium lamp banks directly, reflected and directly again. Check the lens contrast against nearby haze, the low reflected light in both banks and the preserved sky. Check rigid bike projection across a partial group, banked rider positions and fallback at the near plane. Check fixed-target exchanges against repeated bloom, split views, preserved upper rows and context cleanup. The coverage tests exercise clipping, mirrored projections and invalid transforms.

Check sky coverage above the far corner of the stadium and through the glass directly below an overhead camera. The wheel test perturbs the interpolated material code while holding the lighting steady. The helmet test checks that turning through a reflected canopy strip changes the shell without giving the same highlight to the suit.

The offscreen tests compare the fresh ribbon foot with an older crossing at the same location and check that the vent's white core stays inside the side panel, with dark ribs visible between the apertures.

The ribbon tests sample moving light and refraction far behind the bike. Compare near, middle and far rails in both team colours at constant depth.

The stadium buffer test verifies caller buffer bindings, repeated draws and image equality after rebuilding GPU resources. The Legacy view tests check single-sample coverage at a rotating silhouette, reversed winding in a mirror, and the final triangle across the G15C submission boundary for both client indices and buffer offsets. Compare grouped bike indices with scalar coverage for all three winding modes and every partial final group. For 4K glow, use a compute invocation query to check the accelerated and occupied-image paths, the image binding and the output colours.

Run `Legacy view*` with the GL tests to compare a split stadium lamp with an uninterrupted one. The ribbon and wheel tests sample the hot centre separately from its coloured edge. The impact tests check that a shard's reflected brightness falls with height and cooling.

The impact tests check rotated ground contact, shard size variation and the lifetime of illuminated cuts. In the OpenGL suite, the ribbon test checks for independent variations at different heights and matching motion under the floor. The wheel test compares the direct inlay, reflected arc and a reflected patch without rim lighting. Include `Legacy wheel*` and `Legacy ribbon*` when filtering the offscreen tests.

The offscreen fairing test turns a coated surface between two light banks and checks the broad reflection and its exclusion from the rider. Enable it with `ARMAGETRON_TEST_GL=1` and include `Legacy black fairings*` when filtering by name.

`gLightwallAttachment_test.cpp` covers collapsed connections, rapid direction changes and constant ribbon height. `gLightcycleMotion_test.cpp`, `eCameraMotion_test.cpp` and `gImpactAnimation_test.cpp` cover deterministic presentation sampling. The impact tests check that fragments retain depth throughout the burst. `gLightcycleAsset_test.cpp` checks the shipped meshes for decreasing vertex counts, matching axles and materials, concentric light guides, constant wheel finishes, tyre contact, rider tuck and attachment, seam distance, banked visibility bounds and transactional rejection of malformed data. `gGraphicsStyle_test.cpp` covers repeated selection, saved appearance values, resource-default precedence, explicit autoexec overrides and unchanged display quality. `gCycleVisuals_test.cpp` exercises real resource loading and texture/model ownership transfer without an OpenGL context or game simulation. The colour tests distinguish the network spawn colour from the local player and bot presentation. The style tests also cover the default-off floor mirror, saved reflection modes and softness, sparse user configuration and recording/playback. `rBloom_test.cpp` checks camera bounds, projected size, indexed and unindexed G15C submission boundaries, ribbon edge visibility, cyan and amber emission in the bike and ribbon shaders, light transmission and flow between stationary edges, smooth interiors in the ribbon and its floor reflection, headlamp colour, directional light from passing cycles and its distance limit, subpixel trim brightness, rider banking with fixed contacts, ribbon reflections across floor mode changes, refracted scene motion and reuse inside one viewport, viewport isolation, 1080p and 4K presentation, return to direct rendering at native size, target cleanup and state restoration on a real OpenGL context when `ARMAGETRON_TEST_GL=1`. The Linux workflow runs it on software OpenGL and builds a separate client without GLEW.

`gCycleMovement_test.cpp` checks the original one-turn-per-step timing, including an exact frame boundary. `eGameObject_test.cpp` checks that drawing opaque and translucent objects preserves the simulation order.

## Notes from Humans
### MAIN GUARDRAIL: The AI Agents keep out of this section.

### GUARDRAILS

- Do run `batch/test_builds.sh debug` to verify all tests pass.

### Guidelines

- Code touched by AI agents must be largely covered by automated tests.
- Employ Test Driven Development whenever appropriate.
- Changes to the tested code are discouraged when writing tests, but sometimes required. All changes should be reported to the user and be noted in commit messages.
- It is likely you will find classes that are not currently testable in isolation. Your choices then, before doing anything else:
  - Refactor them to make them testable. On legacy branches, only do this if it is possible with minimal changes.
  - Test them integrated with the parts they cannot be removed from.
- If not in conflict with user preferences, do the adaptations that make code testable in separate commits.
- **Test Framework**: Use doctest as the default test framework. Only write ad-hoc custom test programs when explicitly demanded by the user.
- Test files end in `_test.cpp`.
- If, during writing of tests, you find bugs or odd behavior, or cannot write a test because there is something blocking it, write them down in `TODO.md`.
- Tests should test runtime behavior.
- Tests generally **NEED** nontrivial `CHECK`s or `REQUIRE`s. Tautological checks like `CHECK(true)`, `CHECK(a == a)` and `REQUIRE(true)` are **outlawed**.
  - If the only thing a test can check is "yep, this operation did not crash", just write a comment to that effect.
- If a test you wrote **SHOULD** work, but does not because of some roadblock you currently have no control over, disable the test via `#if false`, describe the roadblock in a comment, and make a note in `TODO.md`.
- Tests and most of the actual program are single threaded; consider access to globals safe. We usually have methods available to reset them to the default state after tests.
- Keep tests for one class in a single file. Use multiple `TEST_SUITE`s to group tests if appropriate.

### Allowed Operations During Tests
- All regular in-memory operations
- File read access to known files from this repository
- Initialize static systems, such as network base, translation, directories (it's unfortunate that we have them, the main program should take care of the common ones)

### Avoid During Tests
- Console output; use a local `MockConsole` object to swallow most of it

### **Forbidden** Operations During Tests
- Network access
- File write access

### Do not Write These Nonsense Tests
- Existence of functions or variables
- "Correct" values for enums

### Test Coverage
- To collect test coverage, run `COVERAGE=2 ./batch/test_builds.sh server_debug`.
- Coverage files will be either in lcov digest format in `build/test_vs_server_debug/coverage/lcov.info` or raw gcov `.gcno/.gcda` files in `build/test_vs_server_debug/src` and subdirectories.
- We do not chase 100% test coverage, but the coverage data can be used to decide which test to write next, and, more importantly, to verify that **new** or **changed** code is covered.

### Remarks

- `chat_prefix_test` is just a relic, not actively used.
- CodingStyle.h and CodingStyle_test.cpp serve as both style documentation and functional tests. The classes defined in CodingStyle.h (cCounter, cReferenceCounted, cShallowCopy, cDeepCopy, cRandomStuff) are fully functional and demonstrate proper use of project patterns.
