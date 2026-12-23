# Live client render distance

Previously the embedded Perlin host supplied `view_distance` from its startup option; Perlite applied it as a permanent maximum for the session. Both sides now separate the live request and the server's cap.

- Each `RequestChunkRadius` is clamped to 2 through 128, then to the configured maximum if nonzero. Perlite sends the granted radius and updates the chunk publisher/streaming queue on changes.
- A local world without a configured maximum follows the client's live request. A positive `view-distance` in the server configuration still limits the grant. Dedicated server first-run configuration stays at 12; `view-distance=0` enables automatic mode. Embedded `max_view_distance` is the explicit cap override, with 0 meaning automatic. Legacy embedded loopback `view_distance` is ignored as a startup hint; it remains a cap for non-loopback servers.
- Local worlds use the same rounded chunk footprint as the updated Perlin client. Non-loopback streaming retains its previous circular footprint.
- Chunk-stream order is built when the center or radius changes, not every tick. Streaming remains near-first, with bounded per-tick examination and generation/send work. The world-generation viewers update after packet handling so a newly requested radius is reflected before streaming.

Tests: `server_view_distance_test` compiled and passed with the production config parser and distance/stream-order functions. It tests all supported requests, configured caps, serialization, legacy override behavior, growth/shrink and chunk footprints. `server_embed_test` was extended to send live radius packets (8, 24, 2, 12), check replies and publisher radii, and wait for a chunk beyond the original 8-chunk radius. Its C++ syntax was checked against generated packet headers, but the integration test was not executed: the full CMake configuration cannot fetch the external perlin-api dependency in this environment.

A larger requested distance is not an instant render guarantee. Terrain needs to be generated, transmitted and meshed, and higher distances require more memory. There is no increase to the server's simulation/tick distance.
