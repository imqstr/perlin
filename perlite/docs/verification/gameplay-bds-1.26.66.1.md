# Block breaking, item entities and sprinting

This revision keeps protocol 2225's input-list and explicit optional fields.
The transaction and stack request carried in PlayerAuthInput are now dispatched
through the existing item-use and inventory request handlers. A matching break
transaction takes precedence over the accompanying block-action commit. Stop
and abort end the crack animation instead of destroying a survival block.
StartGame still advertises client-authoritative breaking: the explicit client
break commit is accepted subject to the existing reach, block and permission
checks. This is not server-authoritative mining timing or anti-cheat validation.

World-item pickup uses the item's runtime ID followed by the taker's runtime
ID, both unsigned 64-bit VarInts. The world-item spawn omits inventory stack
network IDs. Partial pickups update the remaining actor instead of sending a
whole-actor pickup notification. Legacy drop transactions validate the requested
count against the actual source stack and its remainder. Falling items sweep
vertical block boundaries; unloaded chunks suspend their simulation, and the
void bound follows the dimension. Full Bedrock item collision shapes, item
merging behavior, and all item drop timings are not established by these tests.

Sprint intent is handled consistently from PlayerAction and PlayerAuthInput;
stop edges take priority. The movement attribute retains the sprint modifier
when hunger or effects refresh attributes. Hunger, death and sneaking transitions
update sprint state. Live movement, animations, and interaction with all inputs
and effects still require a Bedrock client integration test.

## Verification

Focused C++ tests were built and run for the gameplay rules, packet encoding,
partial pickup capacity, creative catalog, native feature placement and world
random/noise generation. The protocol test checks independent expected bytes
for runtime IDs larger than 32 bits and round-trips all three embedded input
payloads in a single packet. The session integration tests now include abort,
embedded break commit, matching block-action/transaction, pickup IDs and sprint
attribute refresh cases. The session suite and complete server executable have
not been built or run in the restricted dependency environment.

Protocol references:
- https://github.com/Mojang/bedrock-protocol-docs
- https://github.com/Sandertv/gophertunnel
