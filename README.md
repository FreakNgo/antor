# Antor

A fast, lightweight, private web browser for Windows. Native C (Win32) shell on the Microsoft Edge WebView2 engine. No accounts, no telemetry, no tracking.

[![Build](https://github.com/FreakNgo/antor/actions/workflows/build.yml/badge.svg)](https://github.com/FreakNgo/antor/actions/workflows/build.yml)
[![Licence: MIT](https://img.shields.io/badge/licence-MIT-blue.svg)](LICENSE)
![Platform: Windows 10/11](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-informational)

**[Download the latest release](https://github.com/FreakNgo/antor/releases/latest)**
**[Website](https://antor-site.vercel.app)**

## Screenshots
| New tab page | Shields and privacy |
|---|---|
| ![New tab page](docs/screenshots/home.png) | ![Shields and privacy](docs/screenshots/shields.png) |

| Wallpapers | Search settings |
|---|---|
| ![Wallpapers](docs/screenshots/wallpapers.png) | ![Search settings](docs/screenshots/search-settings.png) |

## Why Antor
- Small installer, low memory use, idle tabs unloaded automatically
- Built-in ad, tracker and cookie-banner blocking (shields)
- Incognito, bookmarks (import from Chrome, Edge, Brave, Firefox), history, downloads manager
- No account, no telemetry, everything stays in `%LOCALAPPDATA%\Antor`
- Open source, MIT licensed, built from public source by GitHub Actions

## Version 2.8.0

## Install
Run `Antor-Setup.exe` and follow the wizard. It copies the browser to
`%LOCALAPPDATA%\Programs\Antor` (you can change this), adds a Start menu shortcut
and, if ticked, a desktop one. No administrator password is needed. The setup file can be
deleted afterwards.

Running a newer setup file updates in place and keeps your data. Remove the browser from
Windows Settings > Apps (it asks whether to delete your data too).

`Antor-Setup.exe /quiet` installs without showing the wizard.

## Keys

| Keys | Action |
|---|---|
| Ctrl+T / Ctrl+W | new tab / close tab |
| Ctrl+Shift+T | reopen closed tab |
| Ctrl+Shift+N | incognito window |
| Ctrl+, | settings |
| Ctrl+Tab / Ctrl+Shift+Tab | next / previous tab |
| Ctrl+L | address bar |
| Ctrl+D | bookmark this page |
| Ctrl+Shift+B | show or hide the bookmarks bar on websites |
| Ctrl+Shift+O | manage bookmarks |
| Ctrl+H | history |
| Ctrl+J | downloads |
| Ctrl+Shift+Del | clear browsing data |
| Alt+Left / Alt+Right / Alt+Home | back / forward / home |
| F11 | full screen |

## Bookmarks and history
Press the star (or Ctrl+D) to bookmark. The bar is always under the top bar on the home
screen, and also on websites unless you turn that off with Ctrl+Shift+B. Click to open, Ctrl-click or middle-click for a new tab, right-click to edit or delete. The manager
page searches, adds, edits, imports and exports (the standard bookmarks HTML file, so you
can bring them over from Chrome, Edge, Brave or Firefox).

History is searchable, can be deleted one line at a time or all at once, and can be turned off.

## Incognito
Ctrl+Shift+N (or menu > New incognito window) opens a violet window that uses WebView2's
InPrivate mode: history, cookies, sign-ins, site data and tabs are not saved. Downloads and
bookmarks you make are kept, and websites and your network can still see your visits.

## Settings (Ctrl+, or menu > Settings)
Theme, accent and layout; shields and the sites you turned them off for; search engine
(Google, DuckDuckGo, Bing, Brave); unloading idle tabs (never, or after 5 to 60 minutes, default 15);
what opens on startup; history; name and city; shortcuts.

An unloaded tab reloads when you open it, so anything half-typed in it is lost. Tabs playing
sound, tabs that started a download and sign-in pop-ups are left alone.

## Memory
Low RAM mode (Settings > Tabs and memory; on by default for PCs with 6 GB or less) keeps the
current tab and the last one used loaded and unloads the rest after a minute. On those PCs the
engine also shares more of its processes between sites. A minimised window is frozen unless it is
loading or playing sound. Most of the memory is the Chromium engine and the websites themselves.

## Downloads
The Downloads page (Ctrl+J) shows progress, speed and time left, with Pause, Resume, Cancel, Open and
Show in folder. Finished downloads are remembered. Closing the browser asks first if one is running.
Default browser: Settings > Appearance registers the browser with Windows and opens Default apps.
Each download opens a Save As window, which starts in the folder used last. Turn it off in
Settings > Tabs and memory to save straight to Downloads.

## More
- **Wallpapers:** 8 minimalist ones for the Minimal theme and 8 modern ones for Zen Forest (New Tab page > gear > Wallpapers). Drawn by tools/wallpapers2.py, so they carry no licence.
- **Screenshot** (Ctrl+Shift+S or menu): saves the visible part of the page as a PNG through a Save As window.
- **Cookie banners:** hidden for the common consent tools (Settings > Shields and privacy). It hides them; it does not click Reject.
- **Passwords and autofill:** Settings > Shields and privacy. Always off in incognito.
- **Memory in use:** Settings > Tabs and memory, for this window and its engine processes.

## Themes and shields
Themes: **Minimal** (one slim bar, clean New Tab) and **Zen Forest**. Customise with the
sliders button on the New Tab page: tab position, accent colour, clock, widgets, background.

Click the shield to turn blocking off for one site, or open Advanced options for pop-ups,
ad boxes and video ads, and strict tracking protection.

On YouTube no requests are blocked (it breaks playback when they are). Instead `res/youtube.js`
removes the ad data before the player reads it, and fast-forwards any ad that still gets through.

## Data
Settings, bookmarks (`bookmarks.txt`), history and the web profile are in
`%LOCALAPPDATA%\Antor`.

## Build
`./build.sh` with MinGW-w64 and python3 (cross-builds from Linux). Output:
`dist/Antor-Setup.exe`.

## Credits
Block list: StevenBlack/hosts (MIT). Weather: Open-Meteo (CC BY 4.0).
WebView2 loader and header: Microsoft.

## 2.8.0 efficiency pass
- A minimised window runs the engine on Windows' efficiency settings and, after 20 seconds, hands its memory back (skipped while loading, playing sound or downloading); both undo when the window returns.
- The session file is only rewritten when the tabs change, so an idle browser does no disk work.
- Cast discovery, background model downloads and the translate service are off.
- See PUBLISHING.md before you share the setup.

## Code signing policy
Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).
See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md), [PRIVACY.md](PRIVACY.md) and [SECURITY.md](SECURITY.md).
Until signing is active, Windows SmartScreen may warn on first run (More info > Run anyway). Verify the
download with `SHA256SUMS.txt` from the release page.

## Contributing
See [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence
MIT, see [LICENSE](LICENSE).
