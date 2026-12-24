# Bug report server

A Cloudflare Worker that takes the reports players send from the game and posts them, with their logs, to a private Discord channel. It works with a forum channel (one thread per report) and with a text channel.

Its address is `https://perlin-reports.pages.dev/report`. The Worker itself has none: `address/` is a Cloudflare Pages project that passes requests on to it.

The address of the channel's webhook is a secret of the Worker. It is not in this repository.

## Deploy

```sh
cd tools/bug-report
npx wrangler secret put DISCORD_WEBHOOK   # paste the webhook's address, only the first time or to replace it
npx wrangler deploy
cd address && npx wrangler pages deploy --branch main   # only when address/ changes
```

`wrangler.jsonc` holds the limits: reports per address and hour, per address and day, and for everybody per day. The same text is accepted once a day. Addresses are kept for one day, as a salted hash.

## Request

`POST /report` with a form:

| Part | Content |
| --- | --- |
| `report` | JSON with `title`, `description`, `version` and optionally `kind` (`bug`, `idea` or `crash`), `contact`, `commit`, `os`, `gpu`, `renderer`, `game`, `place` |
| `log`, `previousLog` | Optional text files, 1 MB each |

It answers `201 {"id": "7K3QF2"}`, or another status and `{"error": "too_many"}`. The errors are in `src/report.js` and `src/index.js`.

Test it with `node --test tests/services/bug_report_server_selftest.mjs`.
