# MoLang in Perlin

Perlin uses the standalone [molang](https://github.com/theperlinproject/molang)
library for every MoLang expression: entity animation and animation controllers,
render controllers, attachables, particles and resource-pack scripts. Perlin keeps
only game-specific code: the query implementations in `EntityQuery.cpp`
(`EntityHost`), variable setup per entity, and the particle and animation systems.

## Dependency

`cmake/PerlinMolang.cmake` fetches the latest library from `main` with FetchContent,
like JSON UI. `PERLIN_MOLANG_REF` can name another branch, tag or commit when
needed. For development against a local checkout:

```sh
cmake -S . -B build -DPERLIN_MOLANG_DIR=/path/to/molang
```

Library changes pushed to `main` are picked up by the next configure.

## Writing host code

- Set variables by symbol in per-frame code: intern names once
  (`static const auto k = molang::Intern("attack_time")`) and call
  `scope.variables.SetNumber(k, value)`. String lookups still work and use a
  per-thread cache, but avoid them in loops.
- Shared read-only variables (for example an emitter's variables seen by its
  particles) go in a `VariableTable` referenced by `Scope::parent`; writes stay in
  the scope.
- `Scope::random` holds per-scope random state. Seed it deterministically (entity
  ids, particle randoms) so results do not depend on evaluation order or thread.
- Expressions are compiled once and shared (`Expr::Parse` deduplicates identical
  source across packs). Never copy or mutate a compiled expression.

## Batching

Expressions without variable writes or random numbers can run over many lanes at
once from structure-of-arrays columns (`Expr::Batch()`, `Expr::EvaluateColumns`).
`DataParticles` groups particles by definition each frame, builds input columns
directly from particle and emitter fields (including curves, evaluated as columns
in definition order) and evaluates appearance and motion expressions in batches.
Definitions whose expressions write variables or use random numbers, and lanes
whose inputs are not plain numbers, keep the per-particle scope path.
The `ParticleBatch` test checks that both paths produce bit-identical quads.

The library selects SIMD, JIT and GPU execution itself; there are no Perlin
settings for it. `MOLANG_SIMD=scalar|sse2|sse4.1|avx|avx512|neon` forces a kernel
for diagnostics only.
