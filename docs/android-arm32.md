# Android ARM32 (initial support)

Build uses the same Android application and CMake source as ARM64. GitHub Actions
runs `android-arm64`, `android-arm32` and `android-x64` independently in the Build workflow.
The release job waits for all three ABI jobs, as for other required platform builds.

| | ARM64 | ARM32 | x86_64 |
|---|---|---|---|
| Android ABI | arm64-v8a | armeabi-v7a | x86_64 |
| APK | Perlin.apk | Perlin-android-arm32.apk | Perlin-android-x64.apk |
| Minimum SDK | 26 (Android 8.0) | 26 (Android 8.0) | 26 (Android 8.0) |
| Renderer | Vulkan or OpenGL ES | OpenGL ES 3+ | Vulkan or OpenGL ES |
| Plugin runtime | Wasmtime | wasm3 | Wasmtime |
| OpenSSL target | android-arm64 | android-arm | android-x86_64 |

Install the APK matching the device's supported ABIs. All APKs have the same
application ID. They are not independently installed applications. Updates
require the same permanent signing key and use the ABI-specific release filename.
See [Android release signing](auto-update.md#android-one-time-release-signing-setup) for the one-time CI setup.

Local Gradle builds use `-Pabis=armeabi-v7a`, `-Pabis=x86_64`, or `-Pabis=arm64-v8a` (the default).
Build one ABI per APK. Supply the existing SDL checkout and OpenSSL base directory
with the corresponding ABI's install in its own subdirectory, as the workflow does.

## ARM32 limitations

- The currently integrated Conduit Vulkan implementation has pointer-sized
  assumptions for native resource handles. Vulkan's non-dispatchable handles
  have a 64-bit representation on 32-bit targets. ARM32 uses GLES until that
  backend is ported and validated. Vulkan remains optional in the manifest.
- The ARM32 tuning profile limits requested render distance to 16 chunks,
  reduces worker counts and mesh-cache allocation, and uses at most two GPU
  frames in flight. The two-GiB tuning budget is not a hard cap on all allocations.
  The WASM runtime caps each linear memory to 256 MiB and uses a smaller native
  call-stack budget. Large packs and multiple plugins may still exhaust address
  space. These conservative initial defaults do not apply to the 64-bit ABIs.
- With NDK r27's LLVM ARM backend, `musttail` cannot reliably compile wasm3
  operation dispatch with stack arguments. ARM32 uses wasm3's supported
  non-mandatory tail-call configuration, with checked native-stack dispatch
  and iterative constant initializers in Perlin's compatibility code. Normal
  compiler sibling-call optimisation remains enabled, but very large straight-line
  functions or deep calls can trap at the native-stack budget. WASM execution
  is not yet benchmarked on ARM32. No wasm3 sources are patched.
- Singleplayer (embedded Perlite), touch/controller input, NetherNet and
  normal plugin loading remain enabled. This is not a guarantee that every mod,
  shader pack or older device will work.
- Android HTTP downloads now report progress through JNI to native atomics,
  avoiding non-atomic Java writes into C++ atomic objects on every ABI.

## Dependency resolution and CI

All Android builds prefer the Google Cloud Maven Central mirror, then the
original Maven Central repository (and Gradle Plugin Portal for plugins).
Google Maven is still used for Android dependencies. The mirror reduces direct
Maven Central rate limiting on shared CI addresses; it cannot guarantee a
working network or repository. Gradle still uses HTTPS and its ordinary cache.
The retry helper is limited to the native configure/dependency-fetch stage;
compiler failures in the subsequent APK assembly stop the job directly without
purging successfully fetched CPM packages.

## Validation

CI runs ABI configuration/negative APK fixtures, the worker and atomic regression,
and the desktop-JVM integration test of the actual JNI bridge. The NDK compiler
syntax-checks the architecture-specific headers before the full Gradle build.
The ARM32 job also runs the actual fetched wasm3 on the CI host with ordinary
sibling-call optimisation deliberately disabled for the test. It exercises
memory32/64 bulk memory, integer/floating-point results, long constant
initializers, loops, recursion, return_call, stack exhaustion/recovery and a
small worker stack. It verifies that non-ARM32 targets do not inherit the
fallback. This host test is not execution of the ARM Android binary.
Each produced APK is checked for correct ELF class, CPU machine, required files,
absence of mixed ABIs, archive integrity and Android signing.

On a real device check `perlin.log` for:

```
[android] abi=armeabi-v7a pointer_bits=32 wasm_runtime=wasm3
```

The renderer should report OpenGL ES. Test login, asset download/cancellation,
world creation and reload, multiplayer, plugin load, touch/controller input,
resume and sustained memory use. These full-device tests and the first Android
NDK build are still pending; this source update does not include a compiled APK.
