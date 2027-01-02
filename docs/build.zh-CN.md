# 构建说明

[English](build.md) | 简体中文

## 环境要求

- devkitPro（`devkitA64`、`switch-tools`、`switch-zlib`）
- Python 3.10+、Git、Make
- 支持 ASan/UBSan 的 C++20 主机编译器

## 构建与打包

```sh
git clone --recurse-submodules https://github.com/chuthree/nx-gamehide.git
cd nx-gamehide
make dependencies
make -j2 package
```

- `make package` 会编译插件和后台模块、运行测试，并在 `dist/NX-GameHide-v<版本号>.zip` 生成安装包。
- 构建中间文件位于 `~/.cache/nx-gamehide`。运行 `make clean` 会清理项目构建产物，但保留已缓存的依赖。

## 构建指定发布版本

GitHub 自动生成的源码压缩包不包含 submodule 内容。构建指定版本时，请使用 `--recurse-submodules` 克隆，或切换到对应 Tag 后更新子模块：

```sh
git checkout v<版本号>
git submodule update --init --recursive
```

## 依赖说明

- `overlay/libtesla` 以固定版本的 Git submodule 引入。
- `make dependencies` 会在 `~/.cache/nx-gamehide/deps/` 下载并构建固定版本的 Atmosphère 与 libnx 源码。
- 上游仓库地址、具体提交和许可证均记录在 [scripts/dependencies.json](../scripts/dependencies.json) 中。
