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

The text of a report is only in Discord.

## Limits

`wrangler.jsonc` holds the limits. Every report counts for the line it came from, for the lines next to it and for everybody:

| | Per hour | Per day |
| --- | --- | --- |
| One IPv4 address, or one IPv6 `/64` | 3 | 10 |
| One IPv4 `/24`, or one IPv6 `/48` | 10 | 30 |
| Everybody | 40 | 200 |

One object counts all reports one after the other, so sending many at once does not get around the limits. The same text is accepted once a day. Addresses are kept for one day, as a salted hash. Many requests in one minute are refused before they are read, but Cloudflare counts those only roughly.

Somebody with many lines can still use up the reports of everybody, or the free requests of the Cloudflare account. New reports are then refused until the hour or the day is over, and the game keeps the text. Answers do not go through the server.

## Request

`POST /report` with a form:

| Part | Content |
| --- | --- |
| `report` | JSON with `title`, `description`, `version` and optionally `kind` (`bug`, `idea` or `crash`), `contact`, `commit`, `os`, `gpu`, `renderer`, `game`, `place` |
| `log`, `previousLog` | Optional text files, 1 MB each |

It answers `201 {"id": "7K3QF2AB"}`, or another status and `{"error": "too_many"}`. The errors are in `src/report.js` and `src/index.js`. The first reports have numbers of six digits.

## Answer a report

The number of a report is at the bottom of its Discord message.

```sh
node tools/bug-report/answer.mjs fixed 7K3QF2AB --commit 797b67042 --note "The FOV ends with the camera."
node tools/bug-report/answer.mjs needs-info 7K3QF2AB --note "Which server was it?"
node tools/bug-report/answer.mjs working|not-a-bug|clear 7K3QF2AB
node tools/bug-report/answer.mjs show 7K3QF2AB
```

Several numbers get the same answer, for one bug that many players reported. `fixed` takes a commit that is on `main` and has a build. The game tells the player when their build has it.

The command needs `git` and `gh`, signed in as somebody who can push to this repository. It changes `answers.json` on the branch `report-answers`. The game downloads that file from GitHub, which can take five minutes to show a change. Answers older than a year are dropped.

The file is public and git keeps every version of it. Do not write names, addresses or anything else about a player in a note.

Test it with `node --test tests/services/bug_report_server_selftest.mjs`.
