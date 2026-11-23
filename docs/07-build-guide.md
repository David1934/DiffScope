# 构建指南：从零准备 Windows / Linux / macOS 环境

本项目只依赖 **Qt 6.2+** 与 **C++17 编译器**，提供 CMake 与 qmake 两套构建方式。
以下步骤全部在命令行完成，**不需要安装 Visual Studio**。

> 统一约定：源码根目录记为 `DiffScope/`，所有命令都在该目录下执行。
> 产物名称为 `diffscope`（Windows 为 `diffscope.exe`，macOS 为 `DiffScope.app`）。

---

## 1. 依赖一览

| 依赖 | 版本 | 用途 |
| --- | --- | --- |
| C++ 编译器 | 支持 C++17 | GCC 9+ / Clang 10+ |
| CMake | 3.16+ | 主构建系统 |
| Ninja | 任意 | 推荐的 CMake 生成器，也可用 Make |
| Qt | 6.2+ | Widgets、PrintSupport、Network、Concurrent |
| Qt LinguistTools | 随 Qt 提供 | 构建时用 lrelease 生成 `.qm`（中文/繁体翻译） |
| qmake | 随 Qt 提供 | 可选的第二套构建方式 |

Qt 的 4 个模块都包含在 `qt6-base` 中，不需要额外安装 WebEngine、Quick 等大模块。
LinguistTools 属于 `qt6-tools`（MSYS2：`mingw-w64-ucrt-x86_64-qt6-tools`；
Debian/Ubuntu：`qt6-tools-dev-tools`；Fedora：`qt6-qttools-devel`；
Homebrew：`qt` 已自带 `lrelease`）。它是可选依赖：缺少时 CMake 会给出
警告并跳过中文翻译嵌入，英文界面与其余功能不受影响；qmake 构建同理，
`lrelease` 缺失时不会生成 `.qm`。

---

## 2. Windows（MSYS2 + MinGW + CMake）

### 2.1 安装 MSYS2

1. 打开 <https://www.msys2.org/>，下载 `msys2-x86_64-*.exe` 并按默认路径安装（通常是 `C:\msys64`）。
2. 从开始菜单启动 **MSYS2 UCRT64**（注意不是 MSYS2 MSYS）。后续所有命令都在这个终端里执行。

### 2.2 更新基础包

```bash
pacman -Syu
```

如果提示关闭终端，按提示关闭后重新打开 **MSYS2 UCRT64**，再执行一次：

```bash
pacman -Su
```

### 2.3 安装编译器与 Qt6

```bash
pacman -S --needed base-devel \
  mingw-w64-ucrt-x86_64-toolchain \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-qt6-base \
  mingw-w64-ucrt-x86_64-qt6-tools
```

安装完成后验证：

```bash
g++ --version
cmake --version
ninja --version
qmake6 --version      # 若提示找不到，改用 qmake --version
```

> `qt6-tools` 提供 Designer / Linguist 等工具，不是必需，但方便后续维护界面。
> `windeployqt` 由 `qt6-base` 提供，用于打包。

### 2.4 配置与编译（Release）

```bash
cd /c/Users/<你的用户名>/Documents/Trae-CN/default/DiffScope

cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j
```

产物：`build/release/diffscope.exe`。

### 2.5 配置与编译（Debug）

Debug 必须使用**独立的构建目录**，否则会覆盖 Release 的缓存：

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j
```

产物：`build/debug/diffscope.exe`。

### 2.6 运行与打包

在 MSYS2 UCRT64 终端里可直接运行（终端已包含 Qt 的 DLL 搜索路径）：

```bash
./build/release/diffscope.exe --help
```

要分发给没有装 Qt 的机器，使用 `windeployqt` 收集依赖：

```bash
mkdir -p dist/diffscope
cp build/release/diffscope.exe dist/diffscope/
windeployqt --release --compiler-runtime dist/diffscope/diffscope.exe
```

若启动时提示缺少 `libstdc++-6.dll`、`libgcc_s_seh-1.dll` 或 `libwinpthread-1.dll`，
从 `C:\msys64\ucrt64\bin` 复制这三个文件到 `dist/diffscope/` 即可。
最终把整个 `dist/diffscope/` 目录压缩分发。

### 2.7 使用 qmake（可选）

```bash
qmake6 diffscope.pro "CONFIG+=release"
make -j$(nproc)
```

或 Debug：

```bash
qmake6 diffscope.pro "CONFIG+=debug"
make -j$(nproc)
```

产物分别位于 `build/release/` 与 `build/debug/`（由 `.pro` 中的 `DESTDIR` 控制），
两套配置互不覆盖。若你的环境没有 `qmake6`，把命令换成 `qmake` 即可。

### 2.8 备选：官方 Qt 安装器（仍不用 Visual Studio）

1. 从 <https://www.qt.io/download-qt-installer> 安装 Qt 6.x，勾选
   **MinGW 64-bit** 组件与 **Qt 6.x MinGW 64-bit**。
2. 打开 "Qt 6.x (MinGW ...)" 命令行环境（安装器会创建快捷方式），其中已包含
   `g++`、`cmake`、`ninja` 与 Qt。
3. 执行与 2.4 相同的 `cmake` / `cmake --build` 命令。

---

## 3. Linux（Ubuntu / Debian）

### 3.1 安装依赖

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build \
  qt6-base-dev qt6-base-dev-tools libgl1-mesa-dev
```

Ubuntu 22.04 自带 Qt 6.2.4，满足最低版本要求；更新的发行版版本更高。

Fedora / RHEL 系使用：

```bash
sudo dnf install -y gcc-c++ cmake ninja-build qt6-qtbase-devel mesa-libGL-devel
```

### 3.2 编译 Release / Debug

```bash
cd ~/DiffScope

cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j$(nproc)

cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j$(nproc)
```

产物：`build/release/diffscope`、`build/debug/diffscope`。

### 3.3 运行

```bash
./build/release/diffscope --help
./build/release/diffscope 左侧文件 右侧文件
```

Qt 动态库由系统包管理器维护，无需额外部署；分发二进制时要求目标机器安装
`libqt6widgets6`、`libqt6printsupport6`、`libqt6network6`、`libqt6concurrent6`。

### 3.4 使用 qmake（可选）

```bash
qmake6 diffscope.pro "CONFIG+=release"
make -j$(nproc)
```

若 `qmake6` 不在 `PATH`，使用发行版路径，例如
`/usr/lib/qt6/bin/qmake` 或 `/usr/lib/x86_64-linux-gnu/qt6/bin/qmake`。

### 3.5 常见运行问题

- 报错 `could not load the Qt platform plugin "xcb"`：
  ```bash
  sudo apt install -y libxcb-cursor0 libxcb-xinerama0 libxkbcommon-x11-0
  ```
- 在 Wayland 桌面出现异常时，可强制走 X11：
  ```bash
  QT_QPA_PLATFORM=xcb ./build/release/diffscope
  ```
- 排查插件加载：`QT_DEBUG_PLUGINS=1 ./build/release/diffscope`。

---

## 4. macOS

### 4.1 安装依赖（Homebrew）

```bash
brew install cmake ninja qt
```

### 4.2 编译

Homebrew 的 Qt 不在系统默认搜索路径，必须显式指定 `CMAKE_PREFIX_PATH`：

```bash
cd ~/DiffScope

cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build/release -j$(sysctl -n hw.ncpu)

cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build/debug -j$(sysctl -n hw.ncpu)
```

产物：`build/release/DiffScope.app`（CMake 中已设置 `MACOSX_BUNDLE`）。

### 4.3 运行与打包

```bash
open build/release/DiffScope.app
# 或
./build/release/DiffScope.app/Contents/MacOS/DiffScope --help
```

打包为可分发应用：

```bash
macdeployqt build/release/DiffScope.app -dmg
```

### 4.4 使用 qmake（可选）

```bash
"$(brew --prefix qt)/bin/qmake" diffscope.pro "CONFIG+=release"
make -j$(sysctl -n hw.ncpu)
```

产物在 `build/release/DiffScope.app`（`.pro` 中 `CONFIG += app_bundle`）。

---

## 5. Debug / Release 双版本速查

| 方式 | Release | Debug |
| --- | --- | --- |
| CMake | `-B build/release -DCMAKE_BUILD_TYPE=Release` | `-B build/debug -DCMAKE_BUILD_TYPE=Debug` |
| CMake（多配置生成器） | `cmake --build build --config Release` | `cmake --build build --config Debug` |
| qmake | `qmake6 diffscope.pro "CONFIG+=release"` | `qmake6 diffscope.pro "CONFIG+=debug"` |
| 输出目录 | `build/release/` | `build/debug/` |

建议始终使用两个独立构建目录。清理时直接删除对应目录即可，不会影响源码。

---

## 6. 构建产物与验证

| 平台 | 可执行文件 |
| --- | --- |
| Windows | `build/release/diffscope.exe` |
| Linux | `build/release/diffscope` |
| macOS | `build/release/DiffScope.app` |

编译成功后做三项快速验证：

```bash
# 1. 帮助信息（验证资源与参数解析）
diffscope --help

# 2. 文本比较（准备两个小文本文件）
diffscope a.txt b.txt

# 3. 文件夹比较
diffscope --folder dirA dirB
```

`--help` 能正常输出即说明 Qt Widgets、资源系统与主窗口初始化正常；
若界面能打开并显示差异着色，说明核心引擎与 UI 链接无误。

---

## 7. 常见问题

| 现象 | 原因与处理 |
| --- | --- |
| `Could not find a package configuration file provided by "Qt6"` | Qt 不在搜索路径。用 `-DCMAKE_PREFIX_PATH=<Qt 安装前缀>` 指定；MSYS2 需在 UCRT64 终端中构建 |
| `qmake6: command not found` | 使用发行版实际路径，或改用 CMake；也可尝试 `qmake` |
| 链接时报 `undefined reference to ...Qt6::PrintSupport` | Qt 安装缺少对应模块或版本低于 6.2；Linux 安装 `qt6-base-dev`，MSYS2 安装 `qt6-base` |
| Windows 上 exe 双击没反应 | 缺少 Qt DLL；用 `windeployqt` 打包，或在 MSYS2 终端中运行查看报错 |
| 中文显示为乱码 | 源码为 UTF-8；MinGW 默认按 UTF-8 处理。若改用 MSVC，CMake 已加 `/utf-8` |
| `ninja: command not found` | 安装 ninja，或去掉 `-G Ninja` 使用系统默认生成器 |
| macOS 提示 `qt` 找不到 | 设置 `CMAKE_PREFIX_PATH="$(brew --prefix qt)"` |
| CMake 缓存了旧配置 | 删除 `build/` 对应目录后重新配置 |
| 同时装了 MSVC 版与 MinGW 版 Qt | 二者 ABI 不兼容，必须使用与编译器匹配的 Qt；本项目默认 MinGW 路线 |

---

## 8. 可选：Qt Creator

不使用 Visual Studio 的前提下，也可以用 Qt Creator 作为图形化 IDE：

1. 在 Qt Creator 中打开 `CMakeLists.txt`（或 `diffscope.pro`）。
2. 选择 Qt 6.x 的 Desktop Kit（MinGW 或系统 GCC/Clang）。
3. 在构建配置中分别创建 Debug 与 Release 两套，构建目录分别指向
   `build/debug` 与 `build/release`。

命令行方式与 Qt Creator 方式产物一致，可按习惯选择。
