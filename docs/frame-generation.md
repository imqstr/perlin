# Frame generation and performance

Perlin's portable generator uses extrapolation, not the NVIDIA DLSS Frame Generation SDK.
Real frames are not deliberately capped at a fraction of the selected FPS limit. Generated
frames run only when the pacing budget, screen state, camera continuity and backend allow it.
Real and generated GPU work have separate asynchronous timestamp samples on supported backends.
The pacing budget uses both CPU and GPU cost, skips missed capped deadlines, and backs off for
90 real frames after excessive generation cost. The accompanying Conduit exposes a nonblocking
frame-slot readiness check on Vulkan, D3D12 and Metal. This does not guarantee that acquiring
or presenting a swapchain image is nonblocking. Generated frames can still cost GPU time and
delay a subsequent real frame.

The generator captures depth and HUD-less color before hand/UI drawing, along with the final
composited real frame. Two sets of depth and world color textures are exchanged each capture.
A prior frame is valid only when it corresponds to the immediately preceding real camera frame.
Camera transforms and depth consistency are combined with a confidence-gated residual motion
field computed once per real-frame pair, then reused for generated frames. The RGBA8 field encodes
backward displacement within +/-24 output pixels per axis plus a validity flag. It uses 4/6/8
pixel tiles on discrete devices and 8/12 pixel tiles on integrated or unified-memory devices. At
1080p, an 8-pixel tile means 32,400 search locations instead of 2,073,600 per-pixel searches
(64 times fewer locations, not a measured speedup). A coarse search and three refinements reject
ambiguous matches; the full-resolution resolve validates color, depth, nearby vector agreement
and forward reprojection error. If the motion target is unsupported, camera-based reconstruction
remains available. Ambiguous pixels retain their current-frame appearance. The
hand and UI are protected by a screen-space color comparison (not a dedicated UI alpha mask).
History is discarded on incompatible output changes; dynamic resolution changes must stabilize
before allocating new depth history.

The bounded image-space search is not dense object motion vectors or a production optical-flow
implementation. Large or complex independently moving geometry may not reconstruct correctly.
Runtime Java and RenderDragon shader packs remain excluded from generation because their final
composites do not guarantee compatible depth, motion, or separable overlays.

## Native frame generation integration requirements

A vendor implementation such as DLSS Frame Generation would require Conduit's native backend
interoperability, dense per-pixel motion vectors (including moving geometry), aligned depth,
HUD-less color and UI resources, explicit frame IDs and proxy-swapchain/present scheduling.
For low latency it also requires suitable CPU/GPU scheduling and input marker integration.
The accompanying Conduit implements part of these contracts; Perlin does not activate native
DLSS because the renderer still lacks dense geometry motion, dedicated UI alpha and integration
with the native swapchain lifecycle.

## Validation

Run the `FramegenPacer` and `PackFrameWork` tests and `framegen_reprojection_selftest`
through CTest. The reprojection test is a CPU math model, not execution of the GPU shader.
Before enabling on a new backend, compare real FPS, presented FPS, frame-time percentiles, input
latency, camera pans, moving entities, particles, thin geometry, water, HUD and hand. Validate
resize, resolution changes, teleport, focus loss, shader changes and device loss. Compare against
frame generation disabled; do not treat synthetic FPS alone as a performance measurement.
