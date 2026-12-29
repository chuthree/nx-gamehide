# Troubleshooting

## Games do not hide or reappear

Close the game, exit Tesla and check HOME again. If the sysmodule is offline or changes still do not appear, extract the full installation package again and fully reboot.

Only one sysmodule can MITM `ns:am2`. If another module that MITMs `ns:am2` (for example, a custom icon or game-name module) is enabled, `nx-gamehide` cannot intercept `ns:am2` and the overlay reports the sysmodule as disabled. Disable the conflicting `ns:am2` MITM module and reboot.

## Disable the plugin

Create an empty `config/nx-gamehide/disable.flag` on the SD card and fully reboot.

If the console cannot boot, use a card reader or Hekate UMS to move `atmosphere/contents/00FF48474D000001` out of `contents`, then boot again.

## Hidden list

The list is saved in `config/nx-gamehide/hidden_games.txt` with one 16-digit hexadecimal title ID per line (up to 4096 entries). Blank lines, `#` comments, and unrecognized lines are ignored.

## Reporting a problem

To capture a debug log, create an empty `config/nx-gamehide/debug.flag` on the SD card and reboot; logs are written to `config/nx-gamehide/boot.log`. When reporting an issue, include system and plugin versions, steps to reproduce, and `boot.log`. Remove `debug.flag` when finished.
