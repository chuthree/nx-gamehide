<div align="center">

<img src="assets/readme-banner.png" alt="NX-GameHide / 游戏隐藏" width="800">

[English](README.md) | 简体中文

在不删除游戏和存档的情况下，隐藏和恢复 Nintendo Switch 主界面的游戏。

</div>

![隐藏和恢复游戏演示](assets/demo.gif)

## 安装

需要 [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere)（适用于 HOS 12.0.0 – 23.6.0，基于 Atmosphère 1.12.3 构建；已实机验证 22.5.0、23.6.0）和侧边栏插件菜单（[Ultrahand Overlay](https://github.com/ppkantorski/Ultrahand-Overlay)，或 [Tesla Menu](https://github.com/WerWolv/Tesla-Menu) + [nx-ovlloader](https://github.com/WerWolv/nx-ovlloader)）。

1. 从 [Releases](https://github.com/chuthree/nx-gamehide/releases) 下载 `NX-GameHide-v<版本号>.zip`。
2. 解压到 SD 卡根目录并合并文件夹。
3. 完整重启主机。

## 使用

操作前请先退出对应游戏。

1. 在侧边栏插件菜单中打开 **GameHide**。
2. 选中游戏，按 **A** 切换隐藏或显示。

## 卸载

删除 SD 卡上的以下路径并完整重启主机：

- `switch/.overlays/nx-gamehide.ovl`
- `atmosphere/contents/00FF48474D000001`
- `config/nx-gamehide`

## 文档

- [故障排查](docs/troubleshooting.zh-CN.md)
- [构建说明](docs/build.zh-CN.md)
- [反馈问题](https://github.com/chuthree/nx-gamehide/issues)

## 许可证

[GPL-2.0-only](LICENSE)。第三方许可声明随安装包提供。
