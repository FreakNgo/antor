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

Right-click a quick link to change it. The gear on the New Tab page sets your name,
city and wallpaper. Click the shield for blocker controls.

Data lives in `%LOCALAPPDATA%\AntifyBrowser` (delete that folder to reset everything).

## Build
`./build.sh` with MinGW-w64 and python3 (cross-builds from Linux).

## Credits
Block list: StevenBlack/hosts (MIT). Earth texture: NASA Blue Marble. Weather: Open-Meteo (CC BY 4.0).
WebView2 loader and header: Microsoft.

## Licence
MIT, see LICENSE.
