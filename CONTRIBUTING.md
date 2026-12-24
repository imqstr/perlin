# Contributing

## Commits and pull requests

Use Conventional Commits for every commit subject and pull request title. Write `type: description` or `type(scope): description` with a short, imperative description. Use `feat` for features, `fix` for bug fixes, `docs` for documentation, and the type that best describes other changes.

Examples include `fix(singleplayer): skip Microsoft sign-in prompts` and `docs: document the release process`.

## Building

Start at [CMakePresets.json](CMakePresets.json) for the available configurations. The [source layout](docs/source-layout.md) explains the build modules and platform projects. See [platforms](docs/platforms.md) for what each platform ships.

The Bedrock JSON UI engine is provided by `jsonui::jsonui`. CMake fetches `theperlinproject/jsonui` from `main` by default. Set `-DPERLIN_JSONUI_DIR=/path/to/jsonui` to develop both repositories together, or `-DPERLIN_JSONUI_REF=<commit>` to pin an upstream revision. Perlin retains its game-specific renderers and input integration.

With Clang and lld installed, use the preset `unix-ninja-dev` while you work on Linux. It precompiles the largest client headers, which makes it several times faster than the other presets.

Tests are off by default:

```sh
cmake --preset <preset> -DPERLIN_BUILD_TESTS=ON
cmake --build build/<preset>
ctest --test-dir build/<preset>
```

## Bedrock releases

Use the [Bedrock update guide](docs/bedrock-updates.md) to compare a pinned release, regenerate codecs and verify current and legacy servers.

## Code

See [Source layout](docs/source-layout.md) for the session, renderer and screen boundaries.

- C++23. `.clang-format` is the formatter (clang-format 17 or newer). Keep statements and control flow on separate lines; do not minify hand-written source. Preserve generated tables, bundled data, and third-party sources.
- Format the files you touch with `python tools/format_sources.py <paths>`. Add `--check` to report formatting differences without writing. Paths may be individual C++ files or directories. Avoid unrelated formatting churn in feature changes.
- Protect embedded Emscripten JavaScript (`EM_JS`, `EM_ASM`, and their variants) with `// clang-format off` and `// clang-format on`. Use a multiline body with its closing brace aligned to the macro invocation. `node tests/core/web_embedded_js_selftest.mjs` checks the actual JavaScript before the web build.
- Shared helpers have one home: string handling is `src/util/Strings.hpp`, paths `src/util/Paths.hpp`, file I/O `src/util/FileIo.hpp`. Before writing a local `Trim`, `Lower` or `StartsWith`, check those and the standard library (`std::string_view::starts_with`, `ends_with` and `contains` cover the prefix and substring cases).
- Avoid legacy Windows SDK macro names (`near`, `far`, `small`, `NEAR`, `FAR`) as C/C++ identifiers. `tools/check_win32_identifiers.py` checks this at configure time on every platform; do not globally undefine SDK macros.
- Comments only where the code cannot say it: non-obvious algorithms, platform requirements, thread-safety and lifetime rules, protocol behavior.
- A change that fixes a bug or adds behaviour comes with a test, see [Tests](#tests).

## Tests

The C++ tests use [GoogleTest](https://google.github.io/googletest/) and are built with `-DPERLIN_BUILD_TESTS=ON`. Each area has a folder in `tests/`, one program and one file in `cmake/tests/`: the tests of `tests/movement/` run in `perlin_movement_tests` and are listed in `cmake/tests/Movement.cmake`.

- Add a `TEST` to the file about the same subject, or a new file to the list of its area. A test does not depend on the tests before it, and its name says what holds: `TEST(Swimming, FlyingPlayersDoNotSwim)`.
- The tests of one area share a program. Keep the helpers of a file in an unnamed namespace. Helpers and data that several areas use are in `tests/support/`.
- Compare with `EXPECT_EQ`, `EXPECT_NEAR` and the other macros that print both values. Use `ASSERT_*` only when the lines after it make no sense without it. Add a message only for what the line does not say.
- A test that needs something that is not always there (a graphics device, an extracted vanilla pack) calls `GTEST_SKIP()` without it.

```sh
cmake --build build --target perlin_movement_tests
build/perlin_movement_tests --gtest_filter='Swimming.*'
ctest --test-dir build --output-on-failure -j4
```

## Plugins and the API

Plugin-facing behaviour is defined in [perlin-api](https://github.com/theperlinproject/perlin-api), not here. Change the API there (see its `docs/contributing.md`); change how Perlin implements it in `src/client/systems/mods/` and `src/client/features/mods/`. Perlin-specific host behaviour is documented in `docs/plugin-host.md`.
