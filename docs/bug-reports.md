# Bug and crash reports

Players report bugs and ideas from the game. "Report Issues" is in the pause menu and in the Perlin settings, also on the title screen. Reports go to the [report server](../tools/bug-report/README.md), which passes them on to a private Discord channel. CMake sets its address in `PERLIN_BUG_REPORT_URL`.

## What a report contains

- What the player wrote: a title, a description and, if they like, their Discord name.
- The version and commit of Perlin, the system, the graphics card, the graphics API, the edition and version of the game, and whether it was on a server, in singleplayer or in the menu.
- `perlin.log` of this session, and `perlin.prev.log` when the previous session crashed. A log longer than 1 MB keeps its first 64 KB and its end. Sign-in tokens are masked and nothing else is changed, so a log can contain server addresses and the player's name.

`src/client/systems/diagnostics/report/` decides what a report contains and when a crash is reported. It needs no screen, network or clock. `src/client/services/reports/` reads the files and sends.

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

Mods cannot cause a false report. They run in an interpreter, where a trap is an error value and not a signal.

Holding F3 and C crashes the game on purpose. That is a crash like any other.
