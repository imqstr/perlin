# Privacy

Perlin has no analytics, no advertising and no Perlin account. We receive something from you only when you send a report, or when you let Perlin send crash reports. We do not sell or share it, and we do not build profiles or let a program decide anything about you.

This page covers the Perlin client. Other people run the servers you join, and Microsoft, GitHub, Cloudflare and Discord have privacy policies of their own.

**Who is responsible:** the maintainers of The Perlin Project, volunteers who make Perlin as open source. Reach us on [Discord](https://discord.gg/pVE3qvXaWb).

## Reports to us

**Bug reports and ideas** are sent when you press Send. They contain:

- What you wrote, and your Discord name if you filled it in.
- The version of Perlin and of the game, your system, your graphics card and graphics API, and whether you were on a server, in singleplayer or in the menu.
- `perlin.log` of this session, and the log of the last session if it crashed. The web version sends no log.

**Crash reports** are off until you turn on "Send Crash Reports Automatically" in the Perlin settings. A crash report contains the same things, without a text from you. You can turn the setting off again at any time.

**Data Sharing** in the report form lets you choose whether to include system info, log files, player names, server addresses, and your chat and commands. All five choices start enabled. Perlin saves your choices on this device and uses them for future reports, including automatic crash reports. The text you enter, optional contact, and Perlin version still go with the report. When you limit what a log can share, Perlin sends selected diagnostic lines and the categories you allowed.

**The log** contains your player name and Xbox user ID, the servers you joined, the chat messages and commands you sent, private messages included, and names of other players. It can also contain your Discord name and whatever your mods write to it. Before it is sent, Perlin leaves out what others wrote in the chat and masks sign-in tokens, passwords in commands such as `/login`, your device ID and the name of your user folder. You can read the log first: it is a text file in Perlin's data folder.

**Why we may use it.** We use reports only to find and fix problems, and to answer you. The reason is your consent: you press Send, or you turn on crash reports. You never have to, and Perlin works the same without. Against spam we rely on our legitimate interest in a channel that stays usable.

**Who gets it.** A Cloudflare Worker passes a report on to a private Discord channel that only the maintainers of Perlin read. Cloudflare and Discord also process data in the United States. Both say that they take part in the EU-U.S. Data Privacy Framework.

**How long we keep it:**

| What | How long |
| --- | --- |
| The report with its logs, on Discord | 90 days, then the Worker deletes it. Sooner when you delete it. |
| The number of the report, where it is on Discord and a hash of the key that deletes it, on Cloudflare | As long as the report |
| Against spam: salted hashes of your IP address, of its network and of the text, on Cloudflare | One day |

**Answers.** Perlin remembers your reports on your device. When it starts, it downloads a [public file](https://perlin-reports.pages.dev/answers.json) with the answers to all reports and looks for yours. It does not tell anybody which ones are yours. The file contains numbers, a state and a short note, and nothing about you.

## Your rights

**Delete a report yourself:** open Report Issues, then My Reports, and press X. Crash reports are in the list too. This works on the device that sent the report.

You can also ask us what we have about you, for a copy in a common format, to correct or delete it, to stop using it for a while, or object to its use. You can take back your consent at any time. Everybody has these rights with us, wherever they live. Write to us on Discord with the number of the report, or the player name and the day for an older one. We answer within a month, and we may ask for something that shows the report is yours.

If you think that we handle your data wrongly, you can complain to the data protection authority of your country, for example the [CNIL](https://www.cnil.fr/en) in France.

**Children.** If you are too young to agree to this yourself where you live, for example under 13 in the United States or under 15 in France, ask a parent before you send a report or turn on crash reports. Parents can have a report deleted in the same way.

If reports ever get into the wrong hands, we say so on Discord and GitHub and tell the authority in charge.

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
| Perlin starts and you have sent a report | Cloudflare | A request for the file with the answers. |
| You look up a Java skin | Mojang | The player name you typed. |
| You download the video encoder for replays on Windows | GitHub | A download request. |
| You use the web version | GitHub Pages and jsDelivr | Downloads of the game and its files. |
| Discord runs on your computer | Your Discord app | That you play Perlin, your player name, the name of the world, and the address of public servers. |

This is on by default. Your Discord profile can show it to others, and friends can use the address to join you. "Discord Status", "Show Server in Discord" and "Discord Friends Can Join" in the Perlin settings turn it off.

On Windows the device ID is a hash of the ID that Windows gave your installation. On other systems Perlin makes up a random one.

## Mods

A mod can only use the internet, your files, your microphone or your clipboard, or chat for you, after you have allowed it. What it then does with them, and with what it sees in the game, is up to its author. We do not check mods.

## On your device

Settings, worlds, screenshots, replays, logs and the list of your reports stay in Perlin's data folder. Perlin uses no cookies. The web version keeps the same things in the storage of your browser, because it cannot run without them. Replays contain the chat and the players you saw. Delete the folder to delete all of it.

Sign-in tokens are encrypted, with a key in the Windows data protection, the macOS or iOS keychain, the Android keystore or the Linux secret service. On a Linux or BSD system without a secret service, and in the web version, they are stored without encryption. Removing the account in Perlin deletes them from your device.

## Website and changes

The website is hosted by GitHub, Inc., 88 Colin P. Kelly Jr. Street, San Francisco, CA 94107, USA.

This page changes when Perlin does. Its [history](https://github.com/theperlinproject/perlin/commits/main/PRIVACY.md) shows what was different before.
