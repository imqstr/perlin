# Bug report server

A Cloudflare Worker that takes the reports players send from the game and posts them, with their logs, to a private Discord channel. It works with a forum channel (one thread per report) and with a text channel.

Its address is `https://perlin-reports.pages.dev/report`. The Worker itself has none: `address/` is a Cloudflare Pages project that passes requests on to it.

The address of the channel's webhook is a secret of the Worker. It is not in this repository.

## Deploy

```sh
cd tools/bug-report
npx wrangler secret put DISCORD_WEBHOOK   # paste the webhook's address, only the first time or to replace it
npx wrangler secret put ANSWER_TOKEN      # a long random text, only the first time or to replace it
npx wrangler deploy
cd address && npx wrangler pages deploy --branch main   # only when address/ changes
```

`wrangler.jsonc` holds the limits: reports per address and hour, per address and day, and for everybody per day. The same text is accepted once a day. Addresses are kept for one day, as a salted hash. Answers are kept until somebody clears them. The text of a report is only in Discord.

## Request

`POST /report` with a form:

| Part | Content |
| --- | --- |
| `report` | JSON with `title`, `description`, `version` and optionally `kind` (`bug`, `idea` or `crash`), `contact`, `commit`, `os`, `gpu`, `renderer`, `game`, `place` |
| `log`, `previousLog` | Optional text files, 1 MB each |

It answers `201 {"id": "7K3QF2AB"}`, or another status and `{"error": "too_many"}`. The errors are in `src/report.js` and `src/index.js`. The first reports have numbers of six digits.

`POST /answers` with `{"ids": ["7K3QF2AB"]}`, at most 50, returns the answers there are: `{"answers": {"7K3QF2AB": {"state": "fixed", "build": 2101, "note": "It floats now."}}}`. `PUT /answers` with `ids`, `state`, `build` and `note` gives one answer to all of them. It needs the token.

## Answer a report

The number of a report is at the bottom of its Discord message.

```sh
node tools/bug-report/answer.mjs fixed 7K3QF2AB --commit 797b67042 --note "The FOV ends with the camera."
node tools/bug-report/answer.mjs needs-info 7K3QF2AB --note "Which server was it?"
node tools/bug-report/answer.mjs working|not-a-bug|clear 7K3QF2AB
node tools/bug-report/answer.mjs show 7K3QF2AB
```

Several numbers get the same answer, for one bug that many players reported. `fixed` takes a commit that is on `main` and has a build. The game tells the player when their build has it. The command needs `git` and `gh`.

The token is read from `~/.config/perlin-reports/token` or `PERLIN_REPORTS_TOKEN`. Whoever has it can show 200 characters of plain text to players who sent a report. To replace it, put another one with `npx wrangler secret put ANSWER_TOKEN`.

A number is random and not a secret, and anybody who knows it can read its answer. Do not write names, addresses or anything else about a player in a note.

Test it with `node --test tests/services/bug_report_server_selftest.mjs`.
