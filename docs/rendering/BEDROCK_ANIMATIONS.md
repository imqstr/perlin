# Bedrock animation checks for 26.70

Java-style animations remain the default. Video → Bedrock Animations selects built-in player movement. A plugin can select the style independently for each perspective.

## Where packs still apply

- First-person hands use the built-in renderer for both arm widths and either hand. The arm, maps, bows, crossbows, tridents, shields, spyglasses and spears hang on the player model, 0.9375 of its size, and follow the pack's first-person clips. `first_person_hand_selftest` plays those clips next to them when `PERLIN_VANILLA_PACK` is set. An attachable whose bone names a parent hangs 24 pixels below it and turns around its own pivot. Flat items, eating, drinking, the horn and the brush are placed by the game's code, not by the pack.
- Third-person player motion uses the built-in pose, including for custom rigs with matching bones. Pack controllers and server requests that resolve to pack clips are bypassed. Held-item attachables use their bind pose. Player scale comes from actor metadata.
- The built-in pose updates each rendered frame during gameplay. Switching the toggle invalidates cached player render layers, including while paused.
- Packs still provide appearance, including skin geometry, textures, materials, render-controller visibility and item models. Extra bones without a built-in motion stay in their bind pose. Non-player entities keep their animation graphs.

## What the reference establishes

These observations come from a read-only inspection of the 26.70 Windows client's query registrations, evaluators and controller schema. The tests use original synthetic clips. The native pose calculations also use measurements from the locally installed Bedrock samples. The client registrations identify the animation inputs but do not establish the final on-screen transforms.

- The deprecated first-person query returns zero. The first-person variable and context still identify the view.
- Walk distance counts grounded movement outside sneaking and uses a factor of 0.6. Modified distance uses an interpolated walk cycle. Modified speed is capped at one before the baby multiplier of 1.5.
- The walking camera bob approaches a horizontal speed capped at 0.1 by 8% each tick. The view uses the negative walk phase, absolute vertical cosine, and a lateral sine that also drives roll. For a level camera the lateral and vertical view offsets are scaled by 0.234 and 1.05 respectively, and roll is scaled by 1.8 degrees.
- Base and modified swing durations are in seconds. Attack progress is a separate variable.
- A player shares one swing counter across both hands. The client starts a replacement swing at or after the integer halfway tick of the current swing. The stronger of Haste and Conduit Power subtracts ticks, with no minimum duration. Mining Fatigue adds ticks when neither speed-up effect is active.
- The legacy main-hand counters use ticks. Remaining use time is in seconds unless the caller supplies a normalization range. A normalized countdown goes from the supplied value to zero. The elapsed and maximum use evaluators multiply tick counts by 20 in this version, despite the elapsed query's description mentioning seconds.
- A crossbow charges in 25 ticks, reduced by five ticks per active Quick Charge level. The icon eases normalized charge with `(t² + 2t) / 3` and selects one of five frames from the whole-tick countdown. Loaded arrows and rockets use distinct frames.
- Controller state time is in seconds. A state can specify an outgoing transition duration or a time-to-weight curve. A missing initial curve weight defaults to one. The shortest-path option applies to each rotation axis.

## Perlin choices and remaining checks

- Compare first-person hands, item grips, charge and eating motion, equip transitions and bob against captured gameplay. Repeat with an animation pack that replaces the player controller and held-item clips. No live comparison with Ambient’s pack has been performed.
- The camera and hand use simulated horizontal travel. The camera and the hand extrapolate the latest walk-distance step and interpolate the velocity-driven bob amplitude. Everything in the hands moves with the steps, and what hangs on the arm also follows the pack's walk clip. The game advances that clip's strength once per frame, so Perlin uses the speed it has at 60 frames per second. The hands trail a turning camera by up to five degrees on a damped spring. Third-person tracking measures interpolated displacement. Perlin treats steps above eight blocks as discontinuities. The camera and held-item transforms still need side-by-side capture comparisons.
- Third-person stride, crouch, riding, attack and item use read actor state directly. Crawl follows movement distance. Swimming tracks elapsed stroke time and uses actor age for the kick. Check stroke entry, gliding, special attacks and interrupted use against gameplay. Custom held-item controller instances belong to each player view and hand.
- The toggle shares one local swing timer between first- and third-person views and applies the same 20 Hz progression to received player swings. It uses six ticks as the base duration. Remote effect modifiers, item-specific swing lengths, remote offhand selection and custom item use limits remain approximate.
- Controller fades retain the outgoing pose relative to earlier layers. This avoids repeating entry scripts and particle events. Compare interrupted fades, nested controllers and animated outgoing poses against live playback.
- Server animation requests retain their existing dispatch, replacement and blend-out rules. Stop expressions now see elapsed state time independently of looped clip time. Check replacement, explicit next states and replay seeks with a server. No packet format changes are required.

The focused fixtures are `bedrock_animation_selftest`, `entity_animation_selftest`, `attachable_selftest`, `molang_query_selftest` and `visual_defaults_selftest`. They cover pose samples, animation clocks, query behavior and style selection. Visual comparisons and end-to-end multiplayer tests remain separate.
