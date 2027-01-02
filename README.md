<div align="center">

<img src="assets/readme-banner.png" alt="NX-GameHide" width="800">

English | [简体中文](README.zh-CN.md)

Hide and restore Nintendo Switch HOME menu games without deleting games or saves.

</div>

![Hide and restore a game](assets/demo.gif)

## Installation

Requires [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) (targets HOS 12.0.0 – 23.6.0, built with Atmosphère 1.12.3; verified on 22.5.0 and 23.6.0) and an overlay menu ([Ultrahand Overlay](https://github.com/ppkantorski/Ultrahand-Overlay), or [Tesla Menu](https://github.com/WerWolv/Tesla-Menu) + [nx-ovlloader](https://github.com/WerWolv/nx-ovlloader)).

1. Download `NX-GameHide-v<version>.zip` from [Releases](https://github.com/chuthree/nx-gamehide/releases).
2. Extract to the SD card root and merge folders.
3. Fully reboot the console.

## Usage

Close the game before changing its visibility.

1. Open **GameHide** from your overlay menu.
2. Select a game and press **A** to hide or show it.

## Uninstallation

Delete the following from your SD card and fully reboot:

- `switch/.overlays/nx-gamehide.ovl`
- `atmosphere/contents/00FF48474D000001`
- `config/nx-gamehide`

## Docs

- [Troubleshooting](docs/troubleshooting.md)
- [Building](docs/build.md)
- [Issues](https://github.com/chuthree/nx-gamehide/issues)

## License

[GPL-2.0-only](LICENSE). Third-party notices are included in the release ZIP.
