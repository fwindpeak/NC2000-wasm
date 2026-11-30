# NC2000-wasm Web 前端

本目录是 [NC2000-wasm](../README.md) 的浏览器前端工程，基于 **Vue 3 + TypeScript + Vite + Less** 构建，负责加载由 Emscripten 编译出的 WebAssembly 核心，并提供虚拟键盘、ROM 管理、可视化文件传输（`put`/`putx`/`get`）、VFS 浏览器和命令终端等交互界面。

## 技术栈

- **框架**：Vue 3 (`<script setup lang="ts">`) + Pinia
- **构建**：Vite 7 + `vue-tsc` + Less
- **包管理**：Bun（推荐，兼容 npm/pnpm）

## 目录结构

```text
web/
├── public/
│   ├── resource/              # LCD 格栅与侧边图标资源（运行时加载至 VFS /resource）
│   └── roms/                  # 内置 ROM 文件（运行时加载至 VFS /roms）
├── src/
│   ├── App.vue                # 应用主入口：WASM 初始化、抽屉控制、命令终端、键盘事件隔离
│   ├── components/
│   │   ├── FileTransfer.vue   # 文曲星可视化文件传输（put / putx / get / create_folder / 自动加速）
│   │   ├── FileManager.vue    # Emscripten 内存虚拟文件系统（VFS）浏览器
│   │   ├── RomUploader.vue    # 本地自定义 ROM 选择与拖拽上传（.nor/.nand/.nand0）
│   │   └── VirtualKeyboard.vue# 文曲星屏幕虚拟键盘（通过 SDL 事件注入按键）
│   ├── utils/
│   │   └── gbk.ts             # 零依赖 GBK ↔ UTF-8 编解码与命令字节编码（兼容 macOS NFD）
│   ├── types/
│   │   └── wqxsim.d.ts        # Emscripten 生成模块的类型声明
│   └── generated/             # ../build.sh 生成的 wqxsim.js & wqxsim.wasm（已 gitignore）
├── vite.config.ts             # Vite 配置（含 COOP/COEP 响应头，构建输出至 dist/）
└── package.json
```

## 常用脚本

在 `web/` 目录下执行：

```bash
# 安装依赖
bun install

# 仅编译上游 C++ 为 WASM（生成到 src/generated/wqxsim.{js,wasm}）
bun run build:wasm

# 启动本地开发服务器（需先执行一次 build:wasm 生成 WASM）
bun run dev

# 仅构建前端（类型检查 + Vite 打包到 dist/）
bun run build

# 一键全量构建（WASM 编译 + 前端打包）
bun run build:all

# 本地预览生产构建产物
bun run preview
```

## 前端与 WASM 交互约定

1. **模块加载**：`App.vue` 通过 `@/generated/wqxsim.js` 引入 Emscripten ES6 模块，Vite 构建时会自动打包对应的 `.wasm` 并附带内容哈希。
2. **命令注入与 GBK 编码**：
   - 前端通过 `cwrap('send_wqx_cmd', null, ['array'])` 向模拟器传递以 `\0` 结尾的原始字节流。
   - [src/utils/gbk.ts](src/utils/gbk.ts) 自动将 `put`/`putx`/`get`/`create_folder` 中的文曲星端中文文件名/目录名由 Unicode（先做 NFC 规范化兼容 macOS）转换为 **GBK** 字节，避免乱码。
3. **ROM 热切换**：切换内置 ROM 或加载自定义 ROM 时，不重入 `callMain`，而是通过 `load_nc2000 <romPath>` 命令触发模拟器内置热重载，避免破坏 Emscripten Asyncify 调用栈。
4. **表单键盘隔离**：Emscripten SDL2 会在 `window` 上全局拦截键盘事件；`App.vue` 在 `document` 冒泡阶段截断来自 `INPUT`/`TEXTAREA`/`SELECT` 的键盘事件，保证表单输入正常且不误触发文曲星按键。
5. **开发服务器响应头**：`vite.config.ts` 已为 dev server 配置 `Cross-Origin-Opener-Policy: same-origin` 与 `Cross-Origin-Embedder-Policy: require-corp`。
