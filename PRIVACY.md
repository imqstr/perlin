# Privacy

Perlin has no analytics, no advertising and no Perlin account. We receive something from you only when you send a report, or when you let Perlin send crash reports.

This page covers the Perlin client. Other people run the servers you join, and Microsoft, GitHub, Cloudflare and Discord have privacy policies of their own.

## Reports to us

**Bug reports and ideas** are sent when you press Send. They contain:

- What you wrote, and your Discord name if you filled it in.
- The version of Perlin and of the game, your system, your graphics card and graphics API, and whether you were on a server, in singleplayer or in the menu.
- `perlin.log` of this session, and the log of the last session if it crashed. The web version sends no log.

**Crash reports** are off until you turn on "Send Crash Reports Automatically" in the Perlin settings. A crash report contains the same things, without a text from you.

**The log** contains your player name and Xbox user ID, the servers you joined, chat you saw and wrote, private messages included, the commands you ran, and names of other players. It can also contain your Discord name and whatever your mods write to it. Before it is sent, Perlin masks sign-in tokens, passwords in commands such as `/login`, your device ID and the name of your user folder. You can read the log first: it is a text file in Perlin's data folder.

**Where a report goes.** A Cloudflare Worker passes it on to a private Discord channel that the maintainers of Perlin read. The Worker keeps no copy. To stop spam it stores the number of the report with salted hashes of your IP address, of its network and of the text. It uses them for one day and deletes them when the next report after that arrives.

**How long we keep it.** Reports stay in the Discord channel until we delete them. To have yours deleted, tell us its number on [Discord](https://discord.gg/pVE3qvXaWb) or in an [issue](https://github.com/theperlinproject/perlin/issues). The number is in "My Reports". For a crash report, tell us when it was sent instead. Issues are public, so write nothing else there.

**Answers.** Perlin remembers the numbers of your reports on your device. When it starts, it downloads a [public file](https://github.com/theperlinproject/perlin/blob/report-answers/answers.json) with the answers to all reports and looks for yours. It does not tell anybody which ones are yours. The file contains numbers, a state and a short note, and nothing about you.

## What Perlin connects to

Whoever you connect to sees your IP address.

| When | With whom | What they get |
| --- | --- | --- |
| You sign in | Microsoft, Xbox and Minecraft services | You enter your password on Microsoft's page. Perlin only receives tokens. It uses them to sign in, to list your friends and Realms, and to change your Java skin when you ask for it. |
| You join a Bedrock server, a Realm or a friend's world | That server or host | Your player name, Xbox user ID, skin, language, system, device model, amount of memory as a rough class, input device, and a device ID. Minecraft sends these too, and servers can use the device ID to recognise your device. |
| You join a Java server | That server and Mojang | Your player name, Minecraft ID and game settings. |
| You open the server list | The servers in it and your local network | A request for their name and player count. |
| A server uses its own packs or pictures from the web | The address the server names | A download request. |
| Perlin starts | GitHub and Mojang | Requests for the newest version of Perlin, unless "Auto Update" is off, and for textures, sounds and fonts of the game that are new or missing. |
| You look up a Java skin | Mojang | The player name you typed. |
| You download the video encoder for replays on Windows | GitHub | A download request. |
| You use the web version | GitHub Pages and jsDelivr | Downloads of the game and its files. |
| Discord runs on your computer | Your Discord app | That you play Perlin, your player name, the name of the world, and the address of public servers. |

Your Discord profile can show this to others, and friends can use the address to join you. "Discord Status", "Show Server in Discord" and "Discord Friends Can Join" in the Perlin settings turn it off.

On Windows the device ID is a hash of the ID that Windows gave your installation. On other systems Perlin makes up a random one.

## Mods

A mod can only use the internet, your files, your microphone or your clipboard, or chat for you, after you have allowed it. What it then does with them, and with what it sees in the game, is up to its author. We do not check mods.

## On your device

Settings, worlds, screenshots, replays, logs and the list of your reports stay in Perlin's data folder. Replays contain the chat and the players you saw. Delete the folder to delete all of it.

Sign-in tokens are encrypted, with a key in the Windows data protection, the macOS or iOS keychain, the Android keystore or the Linux secret service. On a Linux or BSD system without a secret service, and in the web version, they are stored without encryption. Removing the account in Perlin deletes them from your device.

## Changes

This page changes when Perlin does. Its [history](https://github.com/theperlinproject/perlin/commits/main/PRIVACY.md) shows what was different before.
