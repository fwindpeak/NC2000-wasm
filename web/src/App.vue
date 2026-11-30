<script setup lang="ts">
import { ref, reactive, shallowRef, onMounted, onUnmounted, nextTick } from 'vue';
import WqxsimModule from '@/generated/wqxsim.js';
import VirtualKeyboard from '@/components/VirtualKeyboard.vue';
import FileTransfer from '@/components/FileTransfer.vue';
import FileManager from '@/components/FileManager.vue';
import RomUploader, { type CustomRomPayload } from '@/components/RomUploader.vue';
import { encodeCommandForWqx } from '@/utils/gbk';

interface RomConfig {
  name: string;
  args: string[];
  files: Array<{
    url: string;
    vfsPath: string;
  }>;
}

// ROM 配置
const romConfigs = reactive<Record<string, RomConfig>>({
  'nc2000': {
    name: 'nc2000/2600 官方3.5',
    args: ['--nc2000', '--rom', 'roms/nc2000'],
    files: [
      { url: 'roms/nc2000.nand', vfsPath: '/roms/nc2000.nand' },
      { url: 'roms/nc2000.nand0', vfsPath: '/roms/nc2000.nand0' },
      { url: 'roms/nc2000.nor', vfsPath: '/roms/nc2000.nor' }
    ]
  },
  'nc2600c_fc42': {
    name: 'nc2600c 非常4.2 by 41824984 - 24MB扩容',
    args: ['--nc2000', '--rom', 'roms/fc42'],
    files: [
      { url: 'roms/fc42.nand', vfsPath: '/roms/fc42.nand' },
      { url: 'roms/fc42.nand0', vfsPath: '/roms/fc42.nand0' },
      { url: 'roms/fc42.nor', vfsPath: '/roms/fc42.nor' }
    ]
  }
});

// 需要加载的文件
const filesToLoad = [
  // Resource files
  { url: 'resource/lcdstripe_slice_w938.json', vfsPath: '/resource/lcdstripe_slice_w938.json' },
  { url: 'resource/lcdstripe_slice_w1313.json', vfsPath: '/resource/lcdstripe_slice_w1313.json' },
  { url: 'resource/lcdstripe_w938.bmp', vfsPath: '/resource/lcdstripe_w938.bmp' },
  { url: 'resource/lcdstripe_w1313.bmp', vfsPath: '/resource/lcdstripe_w1313.bmp' },
  // ROM files
  { url: 'roms/nc2000.nand', vfsPath: '/roms/nc2000.nand' },
  { url: 'roms/nc2000.nand0', vfsPath: '/roms/nc2000.nand0' },
  { url: 'roms/nc2000.nor', vfsPath: '/roms/nc2000.nor' },
  { url: 'roms/fc42.nand0', vfsPath: '/roms/fc42.nand0' },
  { url: 'roms/fc42.nor', vfsPath: '/roms/fc42.nor' },
  { url: 'roms/fc42.nand', vfsPath: '/roms/fc42.nand' },
];

const isDrawerOpen = ref(false);
const currentRom = ref('nc2000');
const currentZoom = ref(1.0);
const isFitMode = ref(false);
const autoFitEnabled = ref(false);
const statusText = ref('Downloading...');
const progressValue = ref(0);
const progressMax = ref(0);
const showProgress = ref(false);
const showSpinner = ref(true);
const outputText = ref('');
const romStatusText = ref('');
const commandText = ref('');
const commandHistory = ref<string[]>([]);
const historyCursor = ref(-1);
const showOutputLog = ref(true);
let pushMessageFunction: ((message: Uint8Array) => void) | null = null;


// DOM 元素引用
const canvasRef = ref<HTMLCanvasElement | null>(null);
const zoomContainerRef = ref<HTMLDivElement | null>(null);
const outputRef = ref<HTMLTextAreaElement | null>(null);
const romUploaderRef = ref<InstanceType<typeof RomUploader> | null>(null);
const fileManagerRef = ref<InstanceType<typeof FileManager> | null>(null);

// WASM 实例
const wasmInstance = shallowRef<any>(null);


// 切换抽屉状态
function toggleDrawer() {
  isDrawerOpen.value = !isDrawerOpen.value;
}

// 关闭抽屉
function closeDrawer() {
  isDrawerOpen.value = false;
}

// 应用缩放
function applyZoom(zoomLevel: number) {
  currentZoom.value = parseFloat(zoomLevel.toString());
  if (zoomContainerRef.value) {
    zoomContainerRef.value.style.transform = `scale(${currentZoom.value})`;
  }
}

// 重置缩放
function resetZoom() {
  applyZoom(1.0);
  isFitMode.value = false;
  autoFitEnabled.value = false;
}

// 适应屏幕缩放
function fitToScreen() {
  if (!zoomContainerRef.value) return;

  // 获取视口高度和宽度
  const viewportHeight = document.body.clientHeight;
  const viewportWidth = document.body.clientWidth;
  console.log('viewportWidth', viewportWidth);

  // 获取缩放容器的原始尺寸
  const containerRect = zoomContainerRef.value.getBoundingClientRect();
  const containerHeight = containerRect.height;
  const containerWidth = containerRect.width;

  // 计算可用空间
  const availableHeight = viewportHeight - 250;
  const availableWidth = viewportWidth - 20;

  // 计算缩放比例
  const heightScale = availableHeight / containerHeight;
  const widthScale = availableWidth / containerWidth;

  // 使用较小的缩放比例
  const fitZoom = Math.min(heightScale, widthScale);
  // const minZoom = Math.max(fitZoom, 0.2);

  console.log('fitZoom', fitZoom, availableWidth, containerWidth);

  applyZoom(fitZoom);
}

// 设置缩放控制
function setupZoomControls() {
  // 窗口大小变化时，如果是适应屏幕模式或自动适应模式，则重新计算
  window.addEventListener('resize', () => {
    if (isFitMode.value || autoFitEnabled.value) {
      fitToScreen();
    }
  });
}

// 应用ROM更改
async function applyRomChange() {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM模块尚未加载完成，请稍后再试';
    return;
  }

  try {
    romStatusText.value = '正在切换ROM...';

    // 重新加载WASM
    await restartWithNewRom();
    const romConfig = romConfigs[currentRom.value];
    romStatusText.value = romConfig ? `已切换到: ${romConfig.name || ''}` : `已切换到未知 ROM`;
  } catch (error) {
    console.error('切换ROM时出错:', error);
    romStatusText.value = `切换ROM失败: ${(error as Error).message}`;
  }
}

// 根据 ROM 启动参数构造模拟器热切换命令（如 "load_nc2000 roms/fc42"）
function buildReloadCommand(args: string[]): string {
  let cmd = 'load_nc2000';
  let romPath = '';
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--nc2000') cmd = 'load_nc2000';
    else if (arg === '--nc3000') cmd = 'load_nc3000';
    else if (arg === '--nc1020') cmd = 'load_nc1020';
    else if (arg === '--nc1020tw') cmd = 'load_nc1020tw';
    else if (arg === '--pc1000') cmd = 'load_pc1000';
    else if (arg === '--rom' && i + 1 < args.length) {
      romPath = args[++i] ?? '';
    }
  }
  return romPath ? `${cmd} ${romPath}` : cmd;
}

// 使用新ROM重新启动（通过模拟器内置热切换命令，避免重入 callMain 破坏 Asyncify 栈）
async function restartWithNewRom() {
  if (!wasmInstance.value) {
    throw new Error('WASM实例未初始化');
  }

  if (!pushMessageFunction) {
    pushMessageFunction = wasmInstance.value.cwrap('send_wqx_cmd', null, ['array']);
  }

  const romConfig = romConfigs[currentRom.value];
  const reloadCmd = buildReloadCommand(romConfig?.args || []);

  console.log(`使用热切换命令加载新ROM: ${reloadCmd}`);
  pushMessageFunction!(encodeCommandForWqx(reloadCmd));
  console.log("wqxsim 已发送新ROM切换指令。");
}

// 加载自定义上传的 ROM（支持 NC2000/NC3000/NC1020/NC1020TW/PC1000）
async function handleCustomRomLoad(payload: CustomRomPayload) {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM模块尚未加载完成，请稍后再试';
    return;
  }

  try {
    const modelLabel = payload.model.toUpperCase();
    romStatusText.value = `正在写入自定义 ${modelLabel} ROM: ${payload.name}...`;
    const FS = wasmInstance.value.FS;
    const romKey = `custom_${payload.model}_${Date.now()}`;
    const vfsBase = `/roms/${romKey}`;
    const files: Array<{ url: string; vfsPath: string }> = [];

    FS.mkdirTree('/roms');
    const norBuf = await payload.nor.arrayBuffer();
    FS.writeFile(`${vfsBase}.nor`, new Uint8Array(norBuf));
    files.push({ url: '', vfsPath: `${vfsBase}.nor` });

    if (payload.model === 'nc2000' || payload.model === 'nc3000') {
      if (!payload.nand || !payload.nand0) {
        throw new Error(`${modelLabel} 需要同时提供 .nor、.nand、.nand0 文件`);
      }
      const [nandBuf, nand0Buf] = await Promise.all([
        payload.nand.arrayBuffer(),
        payload.nand0.arrayBuffer(),
      ]);
      FS.writeFile(`${vfsBase}.nand`, new Uint8Array(nandBuf));
      FS.writeFile(`${vfsBase}.nand0`, new Uint8Array(nand0Buf));
      files.push(
        { url: '', vfsPath: `${vfsBase}.nand` },
        { url: '', vfsPath: `${vfsBase}.nand0` },
      );
    } else {
      if (!payload.rom) {
        throw new Error(`${modelLabel} 需要同时提供 .nor 和 .rom 文件`);
      }
      const romBuf = await payload.rom.arrayBuffer();
      FS.writeFile(`${vfsBase}.rom`, new Uint8Array(romBuf));
      files.push({ url: '', vfsPath: `${vfsBase}.rom` });
    }

    romConfigs[romKey] = {
      name: `[${modelLabel}] ${payload.name}`,
      args: [`--${payload.model}`, '--rom', `roms/${romKey}`],
      files,
    };

    currentRom.value = romKey;
    await applyRomChange();
  } catch (error) {
    console.error('加载自定义ROM失败:', error);
    romStatusText.value = `加载自定义ROM失败: ${(error as Error).message}`;
  }
}

// 支持将 ROM 文件直接拖拽到页面任意位置
function handleGlobalDrop(event: DragEvent) {
  const files = event.dataTransfer?.files;
  if (!files || files.length === 0) return;

  const hasRomFile = Array.from(files).some((file) => {
    const lower = file.name.toLowerCase();
    return (
      lower.endsWith('.nor') ||
      lower.endsWith('.nand') ||
      lower.endsWith('.nand0') ||
      lower.endsWith('.rom')
    );
  });

  if (hasRomFile) {
    isDrawerOpen.value = true;
    romUploaderRef.value?.addFiles(files);
  }
}

// 设置屏幕适应
function setUpScreenFit() {
  // 设置缩放控制
  setupZoomControls();

  // 延迟执行自动适应屏幕
  setTimeout(() => {
    fitToScreen();
    isFitMode.value = true;
    autoFitEnabled.value = true;
  }, 100);
}




// 判断事件目标是否为可编辑表单元素（防止 SDL2 劫持输入框键盘事件）
function isEditableElement(target: EventTarget | null): boolean {
  const el = target as HTMLElement | null;
  if (!el) return false;
  const tag = el.tagName;
  return tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT' || el.isContentEditable;
}

function blockSdlKeyboardInInputs(event: KeyboardEvent) {
  if (isEditableElement(event.target) || isEditableElement(document.activeElement)) {
    event.stopPropagation();
    event.stopImmediatePropagation();
  }
}

// 统一发送命令到模拟器 C++ 侧
function executeWqxCommand(rawCmd: string, recordHistory = true): boolean {
  const command = rawCmd.trim();
  if (!command || !wasmInstance.value) return false;

  if (!pushMessageFunction) {
    try {
      pushMessageFunction = wasmInstance.value.cwrap('send_wqx_cmd', null, ['array']);
    } catch (error) {
      console.error('无法获取 send_wqx_cmd 函数:', error);
      return false;
    }
  }

  let encodedCmd: Uint8Array;
  try {
    encodedCmd = encodeCommandForWqx(command);
  } catch (error) {
    appendOutput(`[编码错误] ${(error as Error).message}`);
    return false;
  }

  pushMessageFunction!(encodedCmd);
  appendOutput(`> ${command}`);

  if (recordHistory) {
    if (commandHistory.value[commandHistory.value.length - 1] !== command) {
      commandHistory.value.push(command);
      if (commandHistory.value.length > 30) {
        commandHistory.value.shift();
      }
    }
    historyCursor.value = -1;
  }

  return true;
}

const outputListeners = new Set<(line: string) => void>();

function onOutput(listener: (line: string) => void): () => void {
  outputListeners.add(listener);
  return () => {
    outputListeners.delete(listener);
  };
}

function appendOutput(text: string) {
  outputText.value += text + '\n';
  if (outputText.value.length > 30000) {
    outputText.value = outputText.value.slice(-20000);
  }
  nextTick(() => {
    if (outputRef.value) {
      outputRef.value.scrollTop = outputRef.value.scrollHeight;
    }
  });
}

// 从命令输入框发送命令
function sendCommand() {
  if (!commandText.value.trim()) return;
  if (executeWqxCommand(commandText.value)) {
    commandText.value = '';
  }
}

function handleCommandKeydown(event: KeyboardEvent) {
  if (event.key === 'ArrowUp') {
    if (commandHistory.value.length === 0) return;
    event.preventDefault();
    if (historyCursor.value === -1) {
      historyCursor.value = commandHistory.value.length - 1;
    } else if (historyCursor.value > 0) {
      historyCursor.value--;
    }
    commandText.value = commandHistory.value[historyCursor.value] ?? '';
  } else if (event.key === 'ArrowDown') {
    if (historyCursor.value === -1) return;
    event.preventDefault();
    if (historyCursor.value < commandHistory.value.length - 1) {
      historyCursor.value++;
      commandText.value = commandHistory.value[historyCursor.value] ?? '';
    } else {
      historyCursor.value = -1;
      commandText.value = '';
    }
  }
}

function fillCommand(cmd: string) {
  commandText.value = cmd;
}

function clearOutputLog() {
  outputText.value = '';
}

// 异步加载和运行WASM
async function loadAndRun() {
  try {
    // 加载 Wasm 模块
    const Module = {
      print: (...args: any[]) => {
        console.log(...args);
        const line = args.join(' ');
        appendOutput(line);
        outputListeners.forEach((listener) => {
          try {
            listener(line);
          } catch (e) {
            console.error('output listener error:', e);
          }
        });
      },
      canvas: canvasRef.value,
      setStatus: (text: string) => {
        console.log('setStatus', text);
        if (text.includes('loading...')) {
          showSpinner.value = true;
        } else {
          showSpinner.value = false;
        }

        statusText.value = text;
      },
      totalDependencies: 0,
      monitorRunDependencies: function (left: number) {
        console.log('monitorRunDependencies', left);
        this.totalDependencies = Math.max(this.totalDependencies, left);
        this.setStatus(left ? 'Preparing... (' + (this.totalDependencies - left) + '/' + this.totalDependencies + ')' : 'All downloads complete.');
      },
      onRuntimeInitialized: function () {
        console.log('onRuntimeInitialized');
      }
    };

    Module.setStatus('Downloading...');

    window.onerror = () => {
      Module.setStatus('Exception thrown, see JavaScript console');
      showSpinner.value = false;
      Module.setStatus = (text) => {
        if (text) console.error('[post-exception status] ' + text);
      };
      return false;
    };

    const instance = await WqxsimModule(Module);
    wasmInstance.value = instance;

    console.log("Wasm 模块已加载，准备文件系统...", instance);

    // 获取 FS API
    const FS = instance.FS;

    // 下载所有文件
    Module.setStatus(`Downloading ${filesToLoad.length} asset(s)...`);
    const fetchPromises = filesToLoad.map(async (file) => {
      const response = await fetch(file.url);
      if (!response.ok) {
        throw new Error(`Failed to fetch ${file.url}: ${response.statusText}`);
      }
      const data = await response.arrayBuffer();
      return { data: new Uint8Array(data), path: file.vfsPath };
    });

    const loadedFiles = await Promise.all(fetchPromises);

    // 将所有已下载的文件写入 VFS
    Module.setStatus('Files downloaded. Writing to virtual file system...');
    for (const file of loadedFiles) {
      const lastSlashIndex = file.path.lastIndexOf('/');
      const dirPath = lastSlashIndex > 0 ? file.path.substring(0, lastSlashIndex) : '.';
      FS.mkdirTree(dirPath);
      FS.writeFile(file.path, file.data);
      console.log(`VFS: Wrote ${file.path}`);
    }


    console.log("文件系统已准备就绪。即将启动 main()...");
    Module.setStatus(' ');

    // 在 callMain 启动主循环前先绑定 C 侧暴露的 send_wqx_cmd 函数（使用 array 传递原始字节以支持 GBK 文件名）
    try {
      pushMessageFunction = instance.cwrap('send_wqx_cmd', null, ['array']);
      console.log('已获取 send_wqx_cmd 函数');
    } catch (error) {
      console.error('无法获取 send_wqx_cmd 函数:', error);
    }

    // 使用当前选择的ROM配置
    const romConfig = romConfigs[currentRom.value] || { args: [] };
    // 手动调用 main()
    instance.callMain(romConfig.args);
    console.log("wqxsim 已启动。");

  } catch (err) {
    statusText.value = 'Error during startup. See console.';
    console.error(err);
    showSpinner.value = false;
  }
}

// 处理自动适应屏幕变化
function handleAutoFitChange(event: Event) {
  const target = event.target as HTMLInputElement;
  autoFitEnabled.value = target.checked;
  if (autoFitEnabled.value) {
    fitToScreen();
    isFitMode.value = true;
  } else {
    isFitMode.value = false;
  }
}

// 处理缩放滑块变化
function handleZoomSliderChange(event: Event) {
  const target = event.target as HTMLInputElement;
  applyZoom(parseFloat(target.value));
  isFitMode.value = false;
  autoFitEnabled.value = false;
}

// 生命周期钩子
onMounted(() => {
  // 在 document 冒泡阶段拦截来自表单输入框的键盘事件，避免被 Emscripten SDL2 劫持
  document.addEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.addEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.addEventListener('keypress', blockSdlKeyboardInInputs, false);

  // 设置屏幕适应
  setUpScreenFit();

  // 加载和运行WASM
  loadAndRun();
});

onUnmounted(() => {
  document.removeEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keypress', blockSdlKeyboardInInputs, false);
});
</script>

<template>

  <div class="app" @dragover.prevent @drop.prevent="handleGlobalDrop">


    <!-- 抽屉式控件容器 -->
    <div class="drawer" :class="{ open: isDrawerOpen }">
      <h2>- </h2>

      <!-- ROM Selection -->
      <div class="control-section">
        <h3>ROM选择</h3>
        <select v-model="currentRom" class="full-width">
          <option v-for="(config, key) in romConfigs" :key="key" :value="key">
            {{ config.name }}
          </option>
        </select>
        <button @click="applyRomChange" class="primary-button full-width">应用</button>
        <div class="status-text">{{ romStatusText }}</div>
        <RomUploader
          ref="romUploaderRef"
          :wasm-ready="Boolean(wasmInstance)"
          @load-rom="handleCustomRomLoad"
        />
      </div>

      <!-- 缩放控制 -->
      <div class="control-section">
        <h3>缩放控制</h3>
        <div class="zoom-controls">
          <label for="zoom-slider">缩放:</label>
          <input type="range" id="zoom-slider" min="0.2" max="3" step="0.1" :value="currentZoom"
            @input="handleZoomSliderChange" class="full-width">
          <div class="zoom-display">
            <span>{{ Math.round(currentZoom * 100) }}%</span>
            <button @click="resetZoom" class="secondary-button">重置</button>
          </div>
        </div>
        <label class="checkbox-label">
          <input type="checkbox" id="auto-fit" :checked="autoFitEnabled" @change="handleAutoFitChange">
          <span>自适应屏幕</span>
        </label>
      </div>

      <!-- 文曲星文件传输（可视化 put / putx / get） -->
      <FileTransfer
        :wasm-instance="wasmInstance"
        :wasm-ready="Boolean(wasmInstance)"
        :send-command="executeWqxCommand"
        :on-output="onOutput"
        @vfs-changed="fileManagerRef?.refreshCurrentDirectory()"
      />

      <!-- 命令输入与输出日志 -->
      <div class="control-section">
        <h3>命令输入</h3>
        <div class="command-input-section">
          <input
            v-model="commandText"
            type="text"
            placeholder="输入命令，如 speed 2 / sync_time / warm_reset"
            class="full-width command-input"
            @keydown="handleCommandKeydown"
            @keyup.enter="sendCommand"
          >
          <button @click="sendCommand" :disabled="!wasmInstance || !commandText.trim()" class="primary-button full-width">
            发送命令
          </button>
        </div>

        <div class="quick-cmd-bar">
          <button type="button" class="quick-cmd-btn" :disabled="!wasmInstance" @click="executeWqxCommand('sync_time')">同步时间</button>
          <button type="button" class="quick-cmd-btn" :disabled="!wasmInstance" @click="executeWqxCommand('warm_reset')">热复位</button>
          <button type="button" class="quick-cmd-btn" :disabled="!wasmInstance" @click="executeWqxCommand('save_flash')">保存闪存</button>
          <button type="button" class="quick-cmd-btn" :disabled="!wasmInstance" @click="executeWqxCommand('speed 1')">1x 速度</button>
        </div>

        <!-- 命令历史 -->
        <div v-if="commandHistory.length > 0" class="command-history">
          <h4>历史记录（点击回填，支持 ↑/↓）</h4>
          <div
            v-for="(cmd, index) in commandHistory.slice(-5).reverse()"
            :key="index"
            class="history-item clickable"
            @click="fillCommand(cmd)"
          >
            {{ cmd }}
          </div>
        </div>

        <!-- 模拟器输出日志 -->
        <div class="output-log-section">
          <div class="output-log-header">
            <button type="button" class="link-btn" @click="showOutputLog = !showOutputLog">
              {{ showOutputLog ? '▼ 隐藏输出日志' : '▶ 查看输出日志' }}
            </button>
            <button v-if="showOutputLog && outputText" type="button" class="link-btn" @click="clearOutputLog">
              清空
            </button>
          </div>
          <textarea
            v-show="showOutputLog"
            ref="outputRef"
            :value="outputText"
            readonly
            rows="6"
            class="output-log-textarea"
            placeholder="模拟器命令输出日志..."
          ></textarea>
        </div>
      </div>

      <FileManager ref="fileManagerRef" :wasm-instance="wasmInstance" :send-command="executeWqxCommand" />

    </div>

    <!-- 抽屉遮罩层 -->
    <div class="drawer-overlay" :class="{ show: isDrawerOpen }" @click="closeDrawer"></div>

    <!-- 抽屉开关按钮 -->
    <button class="drawer-toggle" @click="toggleDrawer">☰</button>

    <div class="header">
      <h1>WQXSIM</h1>
      <div class="status">
        <div class="spinner" v-show="showSpinner"></div>
        <div class="emscripten">{{ statusText }}</div>
      </div>
    </div>

    <div class="emscripten">
      <progress :value="progressValue" :max="progressMax" v-show="showProgress"></progress>
    </div>

    <!-- 缩放容器，包含屏幕和虚拟键盘 -->
    <div ref="zoomContainerRef" class="zoom-container">
      <div class="emscripten_border">
        <canvas ref="canvasRef" class="emscripten" oncontextmenu="event.preventDefault()" tabindex="-1" width="972"
          height="435"></canvas>
        <div class="screen_num">
          <span v-for="n in [1, 2, 3, 4, 5, 6, 7, 8, 9]">{{ n }}</span>
        </div>
      </div>
      <VirtualKeyboard :wasmInstance="wasmInstance" />
    </div>

  </div>

</template>

<style lang="less">
// 基础样式
body {
  font-family: Arial, sans-serif;
  margin: 0;
  padding: 0;
  // display: flex;
  // flex-direction: column;
  // align-items: center;
  // background-color: #f0f0f0;
  // overflow-x: hidden;

  select {
    padding: 8px;
    margin-bottom: 10px;
    border-radius: 4px;
    border: 1px solid #ccc;
  }
}

.app {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
}

// 移动设备检测
.mobile-device {
  --drawer-width: 280px;
}

// 桌面设备样式
.desktop-device {
  --drawer-width: 350px;
}

// 抽屉样式
.drawer {
  position: fixed;
  top: 0;
  left: 0;
  width: var(--drawer-width);
  height: 100vh;
  background-color: #fff;
  box-shadow: 2px 0 10px rgba(0, 0, 0, 0.1);
  z-index: 1000;
  transform: translateX(-100%);
  transition: transform 0.3s ease-out;
  overflow-y: auto;
  padding: 20px;
  box-sizing: border-box;

  h2 {
    margin-top: 0;
    color: #333;
    border-bottom: 1px solid #eee;
    padding-bottom: 10px;
  }

  h3 {
    margin-top: 0;
    margin-bottom: 10px;
    font-size: 16px;
  }

  .control-section {
    margin-bottom: 20px;
  }

  .full-width {
    width: 100%;
  }

  .primary-button {
    padding: 8px;
    background-color: #3498db;
    color: white;
    border: none;
    border-radius: 4px;
    cursor: pointer;
    margin-bottom: 10px;

    &:hover {
      background-color: #2980b9;
    }

    &:disabled {
      background-color: #bdc3c7;
      cursor: not-allowed;
    }
  }

  .secondary-button {
    padding: 5px 10px;
    background-color: #3498db;
    color: white;
    border: none;
    border-radius: 3px;
    cursor: pointer;

    &:hover {
      background-color: #2980b9;
    }
  }

  .status-text {
    margin-top: 5px;
    font-size: 12px;
    color: #666;
  }

  .zoom-controls {
    margin-bottom: 10px;

    label {
      display: block;
      margin-bottom: 5px;
    }

    .zoom-display {
      display: flex;
      justify-content: space-between;
      margin-top: 5px;

      span {
        font-weight: bold;
      }
    }
  }

  .checkbox-label {
    display: flex;
    align-items: center;

    input {
      margin-right: 8px;
    }
  }

  .command-input-section {
    display: flex;
    flex-direction: column;
    gap: 10px;
  }

  .command-input {
    box-sizing: border-box;
    padding: 8px;
    border-radius: 4px;
    border: 1px solid #ccc;
    font-family: monospace;
  }

  .quick-cmd-bar {
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
    margin-top: 2px;
  }

  .quick-cmd-btn {
    padding: 4px 8px;
    font-size: 12px;
    border: 1px solid #cbd5e1;
    border-radius: 4px;
    background-color: #f8fafc;
    color: #334155;
    cursor: pointer;

    &:hover:not(:disabled) {
      background-color: #e2e8f0;
    }

    &:disabled {
      opacity: 0.5;
      cursor: not-allowed;
    }
  }

  .command-history {
    margin-top: 12px;
    border-top: 1px solid #eee;
    padding-top: 8px;
  }

  .command-history h4 {
    margin: 0 0 8px 0;
    font-size: 13px;
    color: #666;
  }

  .history-item {
    font-family: monospace;
    font-size: 12px;
    padding: 4px 6px;
    color: #444;
    word-break: break-all;
    border-radius: 3px;

    &.clickable {
      cursor: pointer;

      &:hover {
        background-color: #f1f5f9;
      }
    }
  }

  .output-log-section {
    margin-top: 12px;
    border-top: 1px solid #eee;
    padding-top: 8px;
  }

  .output-log-header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    margin-bottom: 6px;
  }

  .link-btn {
    background: none;
    border: none;
    padding: 0;
    font-size: 12px;
    color: #3498db;
    cursor: pointer;

    &:hover {
      text-decoration: underline;
    }
  }

  .output-log-textarea {
    width: 100%;
    box-sizing: border-box;
    padding: 6px 8px;
    font-family: monospace;
    font-size: 11px;
    line-height: 1.4;
    border: 1px solid #cbd5e1;
    border-radius: 4px;
    background-color: #0f172a;
    color: #e2e8f0;
    resize: vertical;
  }

  &.open {
    transform: translateX(0);
  }
}

.drawer-overlay {
  position: fixed;
  top: 0;
  left: 0;
  width: 100%;
  height: 100%;
  background-color: rgba(0, 0, 0, 0.5);
  z-index: 999;
  display: none;

  &.show {
    display: block;
  }
}

.drawer-toggle {
  position: fixed;
  top: 5px;
  left: 15px;
  z-index: 1001;
  background-color: #3498db;
  color: white;
  border: none;
  border-radius: 50%;
  width: 50px;
  height: 50px;
  display: flex;
  justify-content: center;
  align-items: center;
  cursor: pointer;
  box-shadow: 0 2px 5px rgba(0, 0, 0, 0.2);
  font-size: 24px;

  &:active {
    background-color: #2980b9;
  }
}

.header {
  display: flex;
  flex-direction: column;
  align-items: center;

  h1 {
    display: flex;
    justify-content: center;
    align-items: center;
    padding: 10px;
    margin: 0;
  }
}

.emscripten_border {
  border: 1px solid #ccc;
  margin: 10px 0;
  background-color: #fff;
  display: inline-block;
}

.screen_num {
  padding-left: 218px;
  display: flex;
  justify-content: flex-start;
  gap: 70px;
}

.emscripten {
  display: block;
}

canvas.emscripten {
  border: none;
  background-color: black;
  // width: 935px;
  // height: 400px;
}

#status {
  font-size: 14px;
  text-align: center;
  margin-top: 10px;
}

.spinner {
  margin: 10px auto;
  width: 30px;
  height: 30px;
  position: relative;

  &:before {
    content: "";
    display: block;
    position: absolute;
    width: 100%;
    height: 100%;
    border-radius: 50%;
    border: 3px solid rgba(0, 0, 0, 0.1);
    border-top-color: #3498db;
    animation: spin 1s linear infinite;
  }
}

@keyframes spin {
  to {
    transform: rotate(360deg);
  }
}

#output {
  width: 100%;
  max-width: 800px;
  height: 150px;
  margin-top: 10px;
  font-family: monospace;
  resize: none;
}


.zoom-container {
  transform-origin: top center;
  // transition: transform 0.3s ease;
}
</style>