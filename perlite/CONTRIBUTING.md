# Contributing to Perlite

The rules of the [repository](../CONTRIBUTING.md) apply here: commits, formatting, code and comments. What is specific to the server:

- Keep each subsystem in its folder. A new mob gets its own folder under `src/world/actor/mob/<category>/` and a `Register<Mob>` call in `VanillaMobs.cpp`. Its definition says what it is and can do; `MobComponents.cpp` turns that into components. What actors do is in `src/world/actor/system/`, one system per file, in the order of `ActorTick.cpp`. A new command goes in the matching file under `src/server/commands/builtin/`.
- Every change builds and passes `ctest --test-dir build/perlite`. Add a test next to the ones in `tests/` when you change behaviour.
- Plugin-facing changes go through perlin-api, so the client and the server keep one ABI.
