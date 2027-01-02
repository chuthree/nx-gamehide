# Troubleshooting

English | [简体中文](troubleshooting.zh-CN.md)

## Games do not hide or reappear

- Close the game, exit the overlay menu, and check HOME again.
- If the overlay shows **Sysmodule offline** or changes do not take effect, re-extract the release ZIP to the SD card root (merging folders) and fully reboot.
- If the overlay shows **Sysmodule disabled**, another sysmodule is likely already MITMing `ns:am2` (such as a custom icon or game-name module). Atmosphère only allows one MITM per service — disable the conflicting module and reboot.

## Disable the plugin

- Toggle **NX-GameHide** off in Ultrahand, ovl-sysmodules, or Hekate Toolbox and reboot.
- Or create an empty `config/nx-gamehide/disable.flag` on the SD card and reboot.
- If the console cannot boot, move `atmosphere/contents/00FF48474D000001` out of `contents` via a card reader or Hekate UMS.

## Hiding behavior

- Hidden games stay hidden across reboots and are removed from HOME, Groups, and **Settings → Data Management → Software Details**.
- Game files and saves are untouched; saves still appear under **Settings → Data Management → Delete Save Data**.
- If you open Groups while a game is hidden, add it back to its groups after restoring it.
- The hidden list is stored in `config/nx-gamehide/hidden_games.txt` (one 16-digit hex title ID per line, up to 4096 entries; blank lines and `#` comments are ignored).

## Reporting a problem

1. Create an empty `config/nx-gamehide/debug.flag` on the SD card and reboot.
2. Reproduce the issue; logs are written to `config/nx-gamehide/boot.log`.
3. Open an issue with your HOS, Atmosphère, and plugin versions, steps to reproduce, and `boot.log`.
4. Delete `debug.flag` when finished.
