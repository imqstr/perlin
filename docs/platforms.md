# Platforms

Every platform builds from the same CMake project and ships in the `nightly` release (see `auto-update.md`).

| Platform | Package | Graphics | Mods | Singleplayer | Updates | CI job |
|----------|---------|----------|------|--------------|---------|--------|
| Windows x64 | `Perlin-windows-x64.zip` | D3D12, D3D11, Vulkan | Wasmtime | built in | self-installs | `windows-x64` |
| Windows on ARM | `Perlin-windows-arm64.zip` | D3D12, D3D11, Vulkan | Wasmtime | built in | self-installs | `windows-arm64` (cross-compiled) |
| Linux x64 / arm64 | `Perlin-linux-*.zip`, `Perlin-linux-*.AppImage` | Vulkan | Wasmtime | built in | self-installs (AppImage replaces itself) | `linux-x64`, `linux-arm64` |
| Flatpak (x64) | `Perlin.flatpak` | Vulkan | Wasmtime | built in | downloads, desktop software center | `flatpak-x64` |
| SteamOS / Steam Deck | AppImage or Flatpak | Vulkan | Wasmtime | built in | as above | — |
| OpenBSD 7.9 x64 (experimental) | `Perlin-openbsd-x64.zip` | Vulkan/GLES if supported by the driver | wasm3 | configured | manual | `openbsd-x64` |
| NetBSD 10.2 x64 (experimental) | `Perlin-netbsd-x64.zip` | Vulkan/GLES if supported by the driver | wasm3 | configured | manual | `netbsd-x64` |
| FreeBSD x64 | `Perlin-freebsd-x64.zip` | Vulkan | wasm3 | built in | self-installs | `freebsd-x64` |
| macOS 12+ (Apple silicon, Intel) | `Perlin-macos-*.zip` | Metal | Wasmtime | built in | self-installs | `macos-arm64`, `macos-x64` |
| iOS / iPadOS 15+ | `Perlin.ipa` | Metal | wasm3 | built in | AltStore / SideStore source | `ios` |
| Android 8+ ARM64 phones and tablets | `Perlin.apk` | Vulkan, GLES | Wasmtime | built in | downloads, system installer | `android-arm64` |
| Android 8+ ARMv7 phones and tablets (initial support) | `Perlin-android-arm32.apk` | GLES 3+ | wasm3 | configured, device test pending | ABI-specific installer | `android-arm32` |
| Android 8+ x86_64 (initial support) | `Perlin-android-x64.apk` | Vulkan, GLES | Wasmtime | configured, device test pending | ABI-specific installer | `android-x64` |
| Android TV, Google TV, Fire TV | APK matching device ABI | Vulkan on 64-bit, GLES | ABI-specific | as Android | as Android | Android matrix |
| Chromebooks (Android apps; native ABI) | APK matching device ABI | Vulkan on 64-bit, GLES | ABI-specific | as Android | as Android | Android matrix |
| Web (any WebGPU browser) | `Perlin-web.zip`, GitHub Pages | WebGPU | wasm3 | built in | reload | `web` |

## Bedrock's platforms

Bedrock runs on Windows, Android (including Fire OS and Chromebooks), iOS and iPadOS, Xbox, PlayStation and Switch.
Perlin adds macOS, Linux, FreeBSD, Windows on ARM and the web. Xbox Developer Mode has a separate experimental
WindowsStore build (`Perlin-xbox-x64.zip`); the build and console compatibility must be verified. OpenBSD and NetBSD
are experimental native ports. PlayStation and Switch are not supported.

## Input by device class

- **Phones and tablets** start with touch controls. A controller hides them (Bedrock does the same); touching the
  screen brings them back. In menus a controller moves a pointer the game draws.
- **TVs** (detected with `SDL_IsTV`) start without touch controls. The remote's D-pad moves the menu pointer and the
  centre button clicks; Back is Escape. A controller works as on any other platform.
- **Chromebooks and Samsung DeX** start as a desktop: mouse and keyboard first, touch controls when the screen is
  touched.
- **The web** draws its own pointer for controllers too, since a page cannot move the system pointer.

## What a server sees

The Bedrock login reports the system Perlin runs on, the machine's own model name and the input device in use, with
Bedrock's numbers. Windows is 8 (Win32), Android 1, iOS 2, macOS 3, tvOS 10, Xbox 13 and Linux 15. The BSDs count as
Linux, and the web build reports the system of its browser. Each movement packet then carries the current input device.

## Notes per platform

- **Windows on ARM** is cross-compiled on the x64 runner with clang-cl. NVIDIA Streamline (DLSS, Reflex) is x64
  only and is left out. Mods run on wasm3.
- **FreeBSD** builds in a FreeBSD 14 VM. Slang publishes no FreeBSD shader compiler, so the build takes the Vulkan
  shader pack from the Linux job (`-DPERLIN_SHADER_PACK_PREBUILT=...`). Same backends, so the same file.
- **OpenBSD and NetBSD** use native X11 and the same shader pack as FreeBSD. See [BSD ports](bsd.md) for build, runtime and validation details.
- **Android x86_64** uses the native NDK x86_64 toolchain, not ARM translation. It requires Android 8+ and compatible graphics drivers.
- **Singleplayer** uses the embedded Perlite server on supported builds.
- **AppImage** puts the game in `usr/lib/perlin` inside the image; data stays in `~/.local/share/Perlin`. The
  updater downloads `Perlin-linux-<arch>.AppImage` beside the running one and swaps it in on exit.
- **Flatpak** data lives in `~/.var/app/io.perlin.client/data/Perlin`. The in-game updater is off there.
  `flatpak install --user Perlin.flatpak` installs the bundle. Flathub is not targeted yet: its builders have no
  network access, and this build fetches pinned sources during configure.
- **Android TV / Fire TV**: the APK has a TV banner and a `LEANBACK_LAUNCHER` entry, and asks for no touchscreen.
  Vulkan is optional. Devices must support the selected renderer; see [Android ARM32](android-arm32.md).
