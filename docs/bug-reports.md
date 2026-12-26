# Bug and crash reports

What Perlin sends besides reports is in [Privacy](../PRIVACY.md).

Players report bugs and ideas from the game. "Report Issues" is in the pause menu and in the Perlin settings, also on the title screen. Reports go to the [report server](../tools/bug-report/README.md), which passes them on to a private Discord channel. CMake sets its address in `PERLIN_BUG_REPORT_URL`.

## What a report contains

- What the player wrote: a title, a description and, if they like, their Discord name.
- The version and commit of Perlin, the system, the graphics card, the graphics API, the edition and version of the game, and whether it was on a server, in singleplayer or in the menu.
- `perlin.log` of this session, and `perlin.prev.log` when the previous session crashed. A log longer than 1 MB keeps its first 64 KB and its end. Sign-in tokens, passwords in commands such as `/login`, device ids and the name of the user's folder are masked. What others wrote in the chat is left out. The log still contains the player's name, server addresses and the player's own messages and commands. The report form and the crash report setting say so.

`src/client/systems/diagnostics/report/` decides what a report contains and when a crash is reported. It needs no screen, network or clock. `src/client/services/reports/` reads the files and sends.

The report form's **Data Sharing** page lets players choose which of the five categories to include. All start enabled and are saved with the client's settings. The choices apply to both logs and to automatic crash reports, including retries. With a category disabled, the client exports selected diagnostics and permitted fields from the attached logs. The report text and Perlin build still go along.

## Answers

The game remembers the reports this installation has sent in `reports.json`, crash reports too: number, title, kind, time, the last answer and the key that deletes the report. When it starts and there are any, it downloads the file with all answers and looks for its own numbers in it. It does not send the numbers. Without a sent report it downloads nothing, and neither do runs with `--headless` or `--hidden`.

The file is `answers.json` on the site that takes the reports. CMake sets its address in `PERLIN_REPORT_ANSWERS_URL`. Cloudflare serves it without the Worker, so no flood of requests to the report server can take it down.

The title screen then shows news once: a fix that is in the running build, a question, or that it is not a bug. A fix that is not in this build yet waits for the automatic update. Where Perlin does not update by itself, the player is told to update. "Being worked on" is only shown in "My Reports", which opens from the report form. "Still Broken" and "Answer" open the form with the number of the old report.

Only reports sent from the game can be answered, because the game does not know who wrote an issue on GitHub. The [report server](../tools/bug-report/README.md#answer-a-report) describes how to answer.

X in "My Reports" deletes a report from Discord. It stays in the list as "Being deleted" until the server has done it, and every start tries again. Reports from before the server sent keys have no X.

An answer is plain text of at most 200 characters. The game opens no link and runs nothing because of it, and it ignores the answers to reports of others.

## Crash reports

"Send Crash Reports Automatically" is off by default. When it is on, a crash is sent at the next start, with `perlin.prev.log`.

Only the crash handler in `src/client/platform/crash/` can call something a crash. It writes a trace to the log and leaves `crash.marker` in the data folder, with the run, the signal or exception and the addresses of the top frames relative to their modules. A missing clean exit says nothing: force quit, a kill, logging out, a power loss or a hang leave no marker. Neither do tests, benchmarks, exports, previews, runs with `--headless`, `--hidden` or `--control-port`, and runs under a debugger.

The next start removes the marker before anything else. It counts when it is complete, belongs to the run of `perlin.prev.log`, and that log holds the same frames. The same crash of the same build is sent once, and three crash reports leave an installation per day at most. A report that finds no network waits for one later start. `crash-reports.json` remembers what was sent.

| System | Crashes are noticed |
| --- | --- |
| Windows | Unhandled exceptions, `std::terminate`, `abort`, heap corruption. A stack overflow only when Windows still has room to call the handler. |
| macOS | Fatal signals. macOS does not tell who sent a `SIGSEGV`, so the handler checks that the interrupted instruction really cannot run. When it cannot be sure, it leaves no marker. |
| Linux with glibc | Fatal signals from the process itself or the kernel. |
| Android | The same as Linux. When Android repairs the fault and the game goes on, the marker is removed. |
| BSD, iOS, Xbox, Web | Never. They have no crash handler, and the switch is not shown. |

A stack overflow on macOS and Linux ends the process before the handler can run, so it is not reported.

Mods cannot cause a false report. A trap in an interpreted mod is an error value. The engine of compiled mods handles the signals of its own code first, and passes the others on to the crash handler.

Holding F3 and C crashes the game on purpose and leaves no marker.
