# 故障排查

[English](troubleshooting.md) | 简体中文

## 游戏没有隐藏或无法恢复

- 先退出游戏并关闭侧边栏插件菜单，再回到 HOME 查看。
- 若界面提示「后台未运行」或更改未生效，请重新解压完整安装包到 SD 卡根目录（合并文件夹）并完整重启。
- 若界面提示「后台未启用」，通常是同时启用了其他拦截 `ns:am2` 的模块（如自定义图标或改名插件）。Atmosphère 同一时间只允许一个模块 MITM 同一服务，停用冲突模块后重启即可。

## 停用插件

- 在 Ultrahand、ovl-sysmodules 或 Hekate Toolbox 中关闭 **NX-GameHide** 后重启。
- 或在 SD 卡上创建空文件 `config/nx-gamehide/disable.flag` 后重启。
- 若主机无法开机，可通过读卡器或 Hekate UMS 将 `atmosphere/contents/00FF48474D000001` 移出 `contents` 目录。

## 隐藏说明

- 隐藏状态在完整重启后依然生效，游戏会从 HOME、分组和「设置 → 数据管理 → 软件的详情管理」中隐藏。
- 游戏本体和存档不会被修改，存档仍会显示在「设置 → 数据管理 → 删除保存数据」中。
- 隐藏期间如果打开过分组，恢复后需手动将游戏重新加入分组。
- 隐藏名单保存在 `config/nx-gamehide/hidden_games.txt`，每行一个 16 位十六进制 Title ID（最多 4096 项，空行和 `#` 注释自动忽略）。

## 反馈问题

1. 在 SD 卡上创建空文件 `config/nx-gamehide/debug.flag` 并重启。
2. 复现问题，日志会自动写入 `config/nx-gamehide/boot.log`。
3. 提交 Issue，附上 HOS 版本、Atmosphère 版本、插件版本、复现步骤和 `boot.log`。
4. 排查完成后删除 `debug.flag`。
