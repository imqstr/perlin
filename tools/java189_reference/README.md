# Java 1.8.9 reference recorder

Records what the original 1.8.9 client does in randomized play sessions, so that
the `JavaTrace` test can replay the same sessions and compare the results.

The recorder loads the client's own classes and calls the real `Minecraft.runTick`. Only
rendering, sound, the window and the socket are replaced (`src/Client.java` and the LWJGL
classes in `src/org/lwjgl`). Server packets go through the client's packet decoder and
`NetHandlerPlayClient`. Outgoing packets are written with the client's encoder.

No Minecraft files are part of this directory. You need:

- a Java 8 JDK,
- the 1.8.9 client JAR (SHA-1 `3870888a6c3d349d3771a3e9d16c9bf5e076b908`), renamed with the MCP
  `stable_22` names (for example with SpecialSource and the MCP `joined.srg`),
- the libraries listed in the 1.8.9 version manifest. Remove `META-INF` from a copy of the LWJGL
  JAR, because its sealed packages do not allow the replacement classes.

```sh
tools/java189_reference/build.sh JDK8 client-mcp.jar libs out
JDK8/bin/java -cp "out:client-mcp.jar:libs/*" Trace traces 4 600 ground shapes combat
PERLIN_JAVA_TRACES=traces build/perlin_client_tests '--gtest_filter=JavaTrace.*'
```

The arguments of `Trace` are the output directory, the number of seeds, the number of ticks and
the scenarios: `ground`, `shapes`, `steps`, `liquids`, `ladders`, `edges`, `effects`, `server`,
`flight`, `hunger`, `respawn`, `chunks`, `items`, `combat`, `mining`, `building`, `creative`,
`inventory`. The record format is described in `src/Trace.java`.
