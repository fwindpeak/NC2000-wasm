# NC2000-wasm

在浏览器中运行文曲星全代际模拟器（WebAssembly 版），支持 **PC1000 / NC1020 / NC2000 / NC2600C / NC3000 / TC800 / TC1000** 等经典机型。

本项目基于原版 SDL2 模拟器 [wangyu-/NC2000](https://github.com/wangyu-/NC2000)，使用 Emscripten 将核心 C++ 模拟器编译为 WebAssembly，并搭配 Vue 3 + TypeScript + Vite 前端实现开箱即用的网页端体验。

🌐 **在线体验**：[https://fwindpeak.github.io/NC2000-wasm/](https://fwindpeak.github.io/NC2000-wasm/)

---

## 界面预览

### 桌面端工作区与 3D 翻盖合盖外观

| 桌面端主界面（侧边控制面板 + 拟物机身） | 3D 合盖外观（拉丝银灰 + 香槟金外壳） |
| :---: | :---: |
| ![桌面端工作区](docs/screenshots/desktop-workspace.png) | ![3D 合盖外观](docs/screenshots/desktop-folded.png) |

### 移动端与折叠屏自适应（支持 iPhone Duo 等折叠设备）

| 手机竖屏触控操作 | 折叠屏外屏（自动合盖态） | 折叠屏内屏（上下屏展开态） |
| :---: | :---: | :---: |
| <img src="docs/screenshots/mobile-portrait.png" alt="手机竖屏界面" width="240" /> | <img src="docs/screenshots/foldable-outer.png" alt="折叠屏外屏合盖态" width="240" /> | <img src="docs/screenshots/foldable-inner.png" alt="折叠屏内屏上下屏" width="260" /> |

---

## 功能特性

- **开箱即用**：无需安装任何本地环境，打开浏览器即可体验文曲星经典系统与软件，支持 PWA 离线安装与 IndexedDB 即时存档持久化。
- **拟物机身与 3D 翻盖交互**：1:1 还原经典文曲星翻盖造型，提供 NC2000 / NC3000 / **TC800** / **TC1000（TC1000S 纯音王）** 专属外壳、外盖与实体键位布局，支持流畅的 3D 合盖/开盖动效，点击卡扣或机身外壳即可交互。
- **移动端与折叠屏自适应**：
  - 针对手机小屏精简顶部控制栏与触控键盘体验。
  - 自动识别折叠屏手机（支持 **iPhone Duo** 外屏 `1398×2034` / 内屏 `1878×2670`、Galaxy Z Fold、Pixel Fold、Mate X 等机型及 W3C Device Posture / Viewport Segments API）：**外屏自动展示合盖折叠态，展开内屏自动切换为上屏 LCD + 下屏键盘的上下屏布局**（并在物理折痕分屏下自动对齐转轴）。
- **多机型 ROM 切换与自定义上传**：
  - 内置 **PC1000 / NC1020 / NC2000 / NC2600C / 非常 4.2 / NC3000 / TC800（内核 1.6 · 16 灰阶）/ TC1000（纯音王）** 等全代际典型 ROM，按需下载并支持热切换。
  - 支持通过侧边栏选择或直接拖拽本地 `.nor`、`.nand`、`.nand0`、`.rom`、`.page12` 及 `.lavadevice` 文件加载自定义 ROM（TC1000 支持缺省 `.nand0` 自动合成）。
- **可视化文件传输（浏览器 ↔ 文曲星）**：
  - 侧边栏内置**文曲星文件传输**面板，图形化封装了 `put`、`putx`、`get`、`create_folder`、`file_manager` 命令。
  - **发送到文曲星 (`put` / `putx`)**：点击或拖拽本地文件即可直接传入文曲星当前目录；对 `.bin` 自动支持解密、对 `.txt` 自动支持添加文曲星文件头。
  - **从文曲星导出 (`get`)**：输入文曲星当前目录中的文件名，自动完成导出并触发浏览器下载到本地。
  - 内置 **VFS 虚拟文件系统管理器**，可直接浏览、上传、下载、重命名、移动、删除 Emscripten 内存文件系统中的文件，并一键发送到文曲星。
- **物理键盘 + 屏幕虚拟键盘**：支持电脑键盘直接操作，也提供完整的文曲星虚拟键盘（适配移动端与触屏）。
- **内置命令行与实时输出日志**：支持发送模拟器命令、历史记录回填（↑ / ↓ 方向键）、快捷指令与实时终端回显。
- **自适应屏幕缩放**：支持手动缩放滑块与自适应窗口大小。

---

## 使用指南

点击页面左上角的 **`☰`** 按钮即可打开侧边栏控制面板。

### 1. 键盘映射

常规字母、数字与方向键与电脑物理键盘一一对应，常用特殊键位映射如下（也可直接使用页面下方的虚拟键盘）：

| 文曲星按键 | 电脑快捷键 |
| --- | --- |
| 英汉 / 名片 / 计算 / 行程 / 测验 / 时间 / 网络 | `F5` ~ `F11` |
| 开关机（ON/OFF） | `F12` |
| 发音 / 报时 | `;` / `'` |
| 求助 / 中英数 / 输入法 | `[` / `]` / `\` |
| 红外 | `Alt` |
| 跳出 | `ESC` |
| 上翻页 / 下翻页 | `,` / `?` |
| 复位 | `Ctrl + Shift + F12` |
| 快进模式切换 | `TAB` |
| 模拟器内置命令行 | `` ` ``（反引号） |

更多键位细节见上游 Wiki：[模拟器键位](https://github.com/wangyu-/NC2000/wiki/%E6%A8%A1%E6%8B%9F%E5%99%A8%E9%94%AE%E4%BD%8D)。

### 2. 切换或上传自定义 ROM

1. 打开左侧抽屉，在 **ROM 选择** 下拉框中切换内置 ROM 并点击 **应用**，模拟器会自动热切换到目标 ROM。
2. 如需运行自己的 ROM，在 **上传自定义 ROM** 区域选择目标机型并配齐对应文件（或直接将文件拖拽到页面任意位置，支持 `.nor`、`.nand`、`.nand0`、`.rom`、`.page12` 以及 TC800 `.lavadevice` 打包文件），点击加载即可。

### 3. 浏览器与文曲星互传文件

> **重要说明**：文曲星端的目标目录取决于你在文曲星**资源管理器**中当前进入的目录。传输前请先进入文曲星系统，并点击面板上的 **📂 打开资源管理器** 切换到想要操作的目录。

- **本地文件 → 文曲星（`put` / `putx`）**：
  1. 在 **文曲星文件传输** 面板切换到 **📤 发送到文曲星 (put)**。
  2. 点击选择或拖拽本地文件（如 `.bas`、`.bin`、`.txt`、`.lav`、`.pac` 等）。
  3. 确认文曲星内保存文件名（请勿包含空格）。如果选择的是 `.bin` 或 `.txt`，默认会勾选 `putx` 自动转换（`.bin` 自动解密，`.txt` 自动添加文曲星文本头），也可按需取消勾选以原样写入。
  4. 点击 **发送到文曲星**，稍候片刻即可在文曲星资源管理器中看到文件。
- **文曲星 → 本地电脑（`get`）**：
  1. 在文曲星资源管理器中进入目标文件所在目录。
  2. 在面板切换到 **📥 从文曲星导出 (get)**，输入文曲星内的文件名（以及可选的本地保存文件名）。
  3. 点击 **从文曲星导出并下载**，导出完成后浏览器会自动弹出文件下载。
- **新建目录**：点击 **📁 新建文件夹** 输入目录名即可在文曲星当前目录内创建文件夹。

### 4. 常用内置命令速查

除可视化界面外，也可以在侧边栏 **命令输入** 框中直接发送原版模拟器支持的命令（支持 `↑`/`↓` 切换历史命令并可在下方查看实时输出日志）：

| 命令 | 说明 | 示例 |
| --- | --- | --- |
| `file_manager` | 在文曲星中打开资源管理器 | `file_manager` |
| `create_folder <dir>` | 在文曲星当前目录新建文件夹 | `create_folder games` |
| `put <vfs路径> [目标名]` | 将 VFS 中的文件写入文曲星当前目录 | `put /transfer/A.bas A.bas` |
| `putx <vfs路径> [目标名]` | 自动解密 `.bin` 或给 `.txt` 加头后写入文曲星 | `putx /transfer/demo.bin` |
| `get <文曲星文件名> [vfs路径]` | 从文曲星当前目录读取文件到 VFS | `get TEST.bas /transfer/TEST.bas` |
| `save_flash` / `save_all` | 将修改后的 Flash / 状态保存到 VFS | `save_flash` |
| `speed [倍率]` | 调整模拟运行速度（不带参数恢复 1x） | `speed 2` |
| `sync_time` | 将文曲星时间与当前系统时间同步 | `sync_time` |
| `warm_reset` / `cold_reset` | 热复位 / 冷复位 | `warm_reset` |
| `load_nc2000 <rom前缀>` | 热切换 NC2000/2600 ROM | `load_nc2000 roms/fc42` |
| `load_nc3000` / `load_tc800` / `load_tc1000` | 热切换 NC3000 / TC800 / TC1000 ROM | `load_tc1000 roms/tc1000` |
| `beeper_volume <数值>` | 调整蜂鸣器音量 | `beeper_volume 0.5` |
| `speaker_volume <数值>` | 调整发音/扬声器音量 | `speaker_volume 1.0` |

完整命令文档请参考原版 Wiki：[模拟器命令](https://github.com/wangyu-/NC2000/wiki/%E6%A8%A1%E6%8B%9F%E5%99%A8%E5%91%BD%E4%BB%A4)。

---

## 目录结构

```text
NC2000-wasm/
├── .github/workflows/
│   └── deploy-pages.yml      # GitHub Actions 自动编译 WASM + 构建前端 + 部署 Pages
├── build.sh                  # Emscripten 编译脚本（输出到 web/src/generated/）
├── CMakeLists.txt            # CMake 构建配置（同时兼容原生 SDL2 与 Emscripten）
├── *.cpp / *.h / dsp_new/    # 上游 NC2000 / NC3000 / TC1000 核心模拟器源码
├── tc800/                    # TC800（16 灰阶）独立模拟器核心与桥接层
└── web/                      # Vue 3 + TypeScript + Vite 前端工程
    ├── public/
    │   ├── resource/         # LCD 液晶格栅与侧边图标素材
    │   └── roms/             # 内置 ROM 文件（PC1000/NC1020/NC2000/NC2600C/NC3000/TC800/TC1000）
    ├── src/
    │   ├── App.vue           # 主界面、抽屉控制、命令终端与键盘事件隔离
    │   ├── components/
    │   │   ├── FileTransfer.vue    # 可视化文件传输（put / putx / get / mkdir）
    │   │   ├── FileManager.vue     # Emscripten VFS 虚拟文件浏览器
    │   │   ├── LidOuterCover.vue   # 多机型 3D 翻盖外盖组件（含 TC800 / TC1000 专属外观）
    │   │   ├── RomUploader.vue     # 自定义 ROM 选择与拖拽上传
    │   │   ├── SaveManager.vue     # IndexedDB 多槽位即时存档管理
    │   │   └── VirtualKeyboard.vue # 多机型文曲星实体布局虚拟键盘
    │   └── generated/        # ./build.sh 生成的 wqxsim.js & wqxsim.wasm（已 gitignore）
    └── dist/                 # Vite 生产构建产物（已 gitignore）
```

---

## 本地开发与构建

### 环境要求

- [Emscripten](https://emscripten.org/docs/getting_started/index.html)（提供 `em++` 命令）
- [Bun](https://bun.sh/)（推荐，或 Node.js）

### 1. 安装前端依赖

```bash
cd web
bun install
```

### 2. 编译 WASM 核心

在仓库根目录执行：

```bash
./build.sh
```

或在 `web/` 目录执行：

```bash
bun run build:wasm
```

编译产物 `wqxsim.js` 和 `wqxsim.wasm` 会输出到 `web/src/generated/`（不纳入 Git 版本控制）。

### 3. 启动本地开发服务器

```bash
cd web
bun run dev
```

默认会在本地启动 Vite 开发服务器（自动配置 COOP/COEP 响应头）。

### 4. 一键完整生产构建

```bash
cd web
bun run build:all
```

该命令会依次执行 `./build.sh` 编译 WASM、`vue-tsc -b` 类型检查以及 `vite build` 打包，最终静态站点产物输出在 `web/dist/`，可使用 `bun run preview` 本地预览。

---

## GitHub Actions 自动部署 Pages

本项目已配置 [.github/workflows/deploy-pages.yml](.github/workflows/deploy-pages.yml)，推送到 `main` 分支（或手动触发 `workflow_dispatch`）时会自动完成以下流程：

1. 使用 `mymindstorm/setup-emsdk` 安装最新版 Emscripten 并执行 `./build.sh` 编译 WASM 模块
2. 使用 `oven-sh/setup-bun` 安装依赖并执行 `bun run build` 构建 `web/dist`
3. 使用官方 `actions/upload-pages-artifact` 与 `actions/deploy-pages` 自动发布至 GitHub Pages

### 仓库设置

Fork 本项目后，只需在 GitHub 仓库的 **Settings → Pages → Build and deployment → Source** 中选择 **GitHub Actions**，推送代码后即可自动上线，无需再将编译产物提交到仓库。

---

## 同步上游更新

本项目基于上游 [wangyu-/NC2000](https://github.com/wangyu-/NC2000) 仅维护少量线性提交，可使用根目录的 `sync-upstream.sh` 一键拉取上游并 rebase：

```bash
# 在当前分支执行 rebase（会自动创建 backup/* 安全备份分支）
./sync-upstream.sh

# 在新建分支执行 rebase，并在完成后自动编译验证 WASM + 前端
./sync-upstream.sh --new-branch --build

# rebase + 编译验证通过后自动 --force-with-lease 推送到远端
./sync-upstream.sh --build --push
```

---

## 版权与免责声明

- 本项目内置及引用的文曲星相关 ROM 文件均收集于互联网公开渠道，其原始版权归 **GGV（北京金远见电脑技术有限公司 / 文曲星）** 及各自原作者所有。
- 本项目与相关 ROM 仅用于个人技术研究、历史硬件保存与怀旧学习体验，**严禁用于任何商业用途**。
- 如权利人认为相关文件涉及版权问题，请通过 Issue 或联系仓库维护者，我们将在核实后第一时间删除处理。

---

## 致谢与上游项目

- 核心模拟器与硬件仿真逻辑来自上游项目 [wangyu-/NC2000](https://github.com/wangyu-/NC2000)，感谢原作者 `wangyu-` 及社区贡献者（完整项目致谢列表见上游仓库）。
- 详细硬件说明、ROM 兼容列表与高级用法请查阅 [wangyu-/NC2000 Wiki](https://github.com/wangyu-/NC2000/wiki/)。
