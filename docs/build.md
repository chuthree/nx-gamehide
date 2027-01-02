# Building

English | [简体中文](build.zh-CN.md)

## Requirements

- devkitPro (`devkitA64`, `switch-tools`, `switch-zlib`)
- Python 3.10+, Git, Make
- A C++20 host compiler with ASan/UBSan support

## Build and package

```sh
git clone --recurse-submodules https://github.com/chuthree/nx-gamehide.git
cd nx-gamehide
make dependencies
make -j2 package
```

- `make package` builds the overlay and sysmodule, runs tests, and outputs `dist/NX-GameHide-v<version>.zip`.
- Build artifacts go to `~/.cache/nx-gamehide`. `make clean` removes build files while keeping cached dependencies.

## Building a release tag

GitHub's automatic source archives omit submodule contents. To build a specific release, clone with `--recurse-submodules` or check out the tag and update submodules:

```sh
git checkout v<version>
git submodule update --init --recursive
```

## Dependencies

- `overlay/libtesla` is pinned as a Git submodule.
- `make dependencies` fetches and builds pinned Atmosphère and libnx sources under `~/.cache/nx-gamehide/deps/`.
- Exact upstream URLs, revisions, and licenses are recorded in [scripts/dependencies.json](../scripts/dependencies.json).
