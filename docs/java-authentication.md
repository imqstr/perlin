# Java authentication

Java Edition uses the legacy Microsoft Live public client ID
`00000000402b5328`. This is the identifier associated with the official Java
launcher (title `1794566092`), not a secret. The title ID is not required by
this implementation's Xbox user-token / XSTS exchange. Use only application
identities authorized by Microsoft; the fixed identity's availability for
independent clients is not established by the local tests.

Select Add Java Account from Accounts; no launch flag is required. The existing device
code UI handles the Microsoft login. No application ID configuration is
required or supported. The Bedrock login path is unchanged.

Java uses the Live Connect device-code and token endpoints, the Xbox Live
MBI_SSL scope and the `t=` RPS ticket. A valid Minecraft entitlement and Java
profile are required before caching a refresh token. A saved refresh token
is bound to its issuing client ID. Old tokens issued to a different identity
are never sent and require a fresh login. An invalid_grant response to refresh
clears the matching token and triggers fresh device authorization when a prompt
is available.

The `Java189Oauth` test exercises the real JavaLogin code against synthetic HTTP
responses and an in-memory token store, including online-mode session join,
client-ID isolation, migration, refresh and expired-token recovery,
verification-link validation and entitlement rejection. It performs no live
Microsoft requests. Legacy Launcher's full authentication source was not
available during the original audit; this implementation follows the documented
Live Connect flow, not a direct port. Full-client build and live sign-in remain
to be verified.
