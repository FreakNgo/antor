# Antify Browser

Native C (Win32) browser shell on the Microsoft Edge WebView2 engine.

## Use
Run `AntifyBrowser.exe`, pick a theme, start browsing.

| Keys | Action |
|---|---|
| Ctrl+T / Ctrl+W | new tab / close tab |
| Ctrl+Tab | next tab |
| Ctrl+L | address bar |
| Ctrl+D | bookmark this page |
| Ctrl+J | downloads |
| Alt+Left / Alt+Right / Alt+Home | back / forward / home |
| F11 | full screen |

Themes: **Minimal** (one slim bar, clean New Tab) and **Zen Forest**.

Customise (sliders button, bottom right of the New Tab page, or in the menu): tab position
(side rail or top bar) and rail side for Zen, accent colour, clock style, size and position,
which widgets show, background mood, darkening, your own picture, name and city.
Right-click a quick link to edit or remove it.

Click the shield for the shields panel: turn blocking off for one site, or open Advanced
options for pop-ups, ad boxes and video ads, and strict tracking protection.

On YouTube no requests are blocked (it breaks playback when they are). Instead `res/youtube.js`
removes the ad data before the player reads it, and fast-forwards any ad that still gets through.

Data lives in `%LOCALAPPDATA%\AntifyBrowser` (delete that folder to reset everything).

## Build
`./build.sh` with MinGW-w64 and python3 (cross-builds from Linux).

## Credits
Block list: StevenBlack/hosts (MIT). Weather: Open-Meteo (CC BY 4.0).
WebView2 loader and header: Microsoft.

## Licence
MIT, see LICENSE.
