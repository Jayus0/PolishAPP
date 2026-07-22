# Polishing APP

抛光应用上位机软件，基于 Qt 构建图形界面，集成 VTK 三维可视化与 PCL 点云处理，通过 TCP / WebSocket 与设备通信。

当前打包版本：**2.6.7**

---

## 技术栈与版本

| 组件 | 版本 | 说明 |
|------|------|------|
| **Qt** | **5.15.2** | Modules: `core` / `gui` / `widgets` / `network` / `websockets` |
| **VTK** | **8.2** | 头文件：`/usr/local/include/vtk-8.2`，库：`/usr/local/lib` |
| **PCL** | **1.13** | 头文件：`/usr/local/include/pcl-1.13`，库：`/usr/local/lib` |
| **Eigen3** | 系统安装 | `/usr/include/eigen3` |
| **C++ 标准** | C++14 | `CONFIG += c++11`，编译选项 `-std=c++14 -pthread` |
| **日志** | spdlog | 项目内嵌 |

---

## 运行环境

### 开发 / 编译环境（推荐）

- **操作系统**：Linux（x86_64 / amd64），建议 Ubuntu 系列
- **构建工具**：Qt Creator 或 `qmake` + `make`
- **Qt 路径示例**：`/home/user/Qt/5.15.2/gcc_64`
- **依赖库安装路径**（与 `Polishing_APP.pro` 一致）：
  - VTK / PCL：`/usr/local`
  - Eigen3：`/usr/include/eigen3`
- **显卡 / 显示**：支持 OpenGL 的驱动；桌面环境需 X11（xcb 平台插件）

### 已打包 .deb 的目标运行环境

通过打包脚本生成的自包含 `.deb` 包，目标机需满足：

| 项目 | 要求 |
|------|------|
| 架构 | **amd64** |
| 系统库 | glibc、`libstdc++6`、`libgcc-s1`（由系统提供，不打入包内） |
| 图形 | OpenGL 驱动、`libgl1` / `libegl1` |
| 窗口系统 | X11 相关基础库（见下方 Depends） |
| 包依赖 | `libgl1`, `libx11-6`, `libxcb1`, `libxkbcommon0`, `libxkbcommon-x11-0`, `libfontconfig1`, `libfreetype6`, `libdbus-1-3`, `libegl1`, `libxcb-xinerama0`, `libstdc++6`, `libgcc-s1` |

包内已捆绑：Qt 5.15、VTK、PCL、ICU、Boost 等运行时依赖，一般无需再单独安装这些库。

---

## 功能概览

- 登录与主界面
- 仪表盘 / 任务相关页面
- 历史记录
- 参数设置
- 人员管理
- VTK 三维显示
- TCP / WebSocket 通信

---

## 项目结构（简要）

```
Polishing_APP/
├── Polishing_APP.pro          # qmake 工程文件
├── main.cpp
├── ui/                        # 界面（登录、主窗口、仪表盘、历史、设置等）
├── commuication/              # TCP / WebSocket 通信
├── helper/
│   ├── vtk/                   # VTK 显示封装
│   ├── config/                # JSON 配置
│   ├── log/                   # 日志
│   └── common/
├── spdlog/                    # 日志库
├── icons/
└── resources.qrc
```

---

## 编译

1. 确认已安装 **Qt 5.15.2**、**VTK 8.2**、**PCL 1.13**、**Eigen3**，路径与 `Polishing_APP.pro` 中一致（或按本机路径修改 `.pro`）。
2. 使用 Qt Creator 打开 `Polishing_APP.pro`，选择 **Desktop Qt 5.15.2** Kit，Release/Debug 编译；或：

```bash
qmake Polishing_APP.pro
make -j$(nproc)
```

3. 生成可执行文件：`Polishing_APP`（路径取决于构建目录）。

---

## 打包（.deb）

打包脚本：`pack.sh`（将已编译的 `Polishing_APP` 及其 Qt / VTK / PCL 等依赖打成全自包含的 Debian 包）。

### 用法

```bash
chmod +x pack.sh
./pack.sh
```

### 可通过环境变量覆盖默认路径

| 变量 | 默认值 | 说明 |
|------|--------|------|
| `BUILD_DIR` | `/home/user/demo/build-Polishing_APP-unknown-Release` | 含可执行文件的构建目录 |
| `QT_DIR` | `/home/user/Qt/5.15.2/gcc_64` | Qt 安装前缀 |
| `VTK_LIB_DIR` | `/usr/local/lib` | VTK 库目录 |
| `PCL_LIB_DIR` | `/usr/local/lib` | PCL 库目录 |
| `ICON_PATH` | `/home/user/32_32.png` | 应用图标 |

示例：

```bash
BUILD_DIR=/path/to/build \
QT_DIR=/path/to/Qt/5.15.2/gcc_64 \
VTK_LIB_DIR=/usr/local/lib \
PCL_LIB_DIR=/usr/local/lib \
ICON_PATH=/path/to/icon.png \
./pack.sh
```

### 打包机需具备的命令

`dpkg-deb`、`ldd`、`readelf`、`awk`、`find`

### 安装 / 运行 / 卸载

```bash
sudo dpkg -i polishing-app_2.6.7.deb   # 输出路径以脚本打印为准
Polishing_APP
sudo dpkg -r polishing-app
```

安装后启动入口：`/usr/bin/Polishing_APP`（launcher 会设置 `LD_LIBRARY_PATH` 与 Qt 插件路径）。
