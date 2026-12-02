<script setup lang="ts">
import { ref, reactive, shallowRef, computed, onMounted, onUnmounted, nextTick } from 'vue';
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

const DESKTOP_BREAKPOINT = 1024;

// ROM 配置
const romConfigs = reactive<Record<string, RomConfig>>({
  'nc2000': {
    name: 'NC2000 官方 3.5',
    args: ['--nc2000', '--rom', 'roms/nc2000'],
    files: [
      { url: 'roms/nc2000.nand', vfsPath: '/roms/nc2000.nand' },
      { url: 'roms/nc2000.nand0', vfsPath: '/roms/nc2000.nand0' },
      { url: 'roms/nc2000.nor', vfsPath: '/roms/nc2000.nor' }
    ]
  },
  'nc2600c_fc42': {
    name: 'NC2600C 非常 4.2 (24MB 扩容)',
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

// 响应式布局与侧边栏状态
const isDesktop = ref(typeof window !== 'undefined' ? window.innerWidth >= DESKTOP_BREAKPOINT : true);
const isSidebarOpen = ref(isDesktop.value);

// 侧边栏分组展开/收起状态
type GroupKey = 'rom' | 'display' | 'console' | 'transfer' | 'vfs';
const openGroups = reactive<Record<GroupKey, boolean>>({
  rom: true,
  display: false,
  console: false,
  transfer: false,
  vfs: false,
});

function toggleGroup(key: GroupKey) {
  openGroups[key] = !openGroups[key];
}

const currentRom = ref('nc2000');
const currentZoom = ref(1.0);
const isFitMode = ref(true);
const autoFitEnabled = ref(true);
const deviceBaseWidth = ref(1028);
const deviceBaseHeight = ref(840);

const statusText = ref('正在初始化...');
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
let resizeObserver: ResizeObserver | null = null;

// DOM 元素引用
const canvasRef = ref<HTMLCanvasElement | null>(null);
const stageViewportRef = ref<HTMLDivElement | null>(null);
const deviceRef = ref<HTMLDivElement | null>(null);
const outputRef = ref<HTMLTextAreaElement | null>(null);
const romUploaderRef = ref<InstanceType<typeof RomUploader> | null>(null);
const fileManagerRef = ref<InstanceType<typeof FileManager> | null>(null);

// WASM 实例
const wasmInstance = shallowRef<any>(null);

const currentRomName = computed(() => romConfigs[currentRom.value]?.name || '未知 ROM');
const isRunning = computed(() => Boolean(wasmInstance.value) && !showSpinner.value);

const zoomSizerStyle = computed(() => ({
  width: `${Math.round(deviceBaseWidth.value * currentZoom.value)}px`,
  height: `${Math.round(deviceBaseHeight.value * currentZoom.value)}px`,
}));

const zoomTransformStyle = computed(() => ({
  transform: `scale(${currentZoom.value})`,
}));

// 切换侧边栏状态
function toggleSidebar() {
  isSidebarOpen.value = !isSidebarOpen.value;
}

// 关闭侧边栏（仅移动端遮罩点击或关闭按钮）
function closeSidebar() {
  isSidebarOpen.value = false;
}

// 测量设备未缩放时的原始尺寸
function measureDeviceBaseSize() {
  if (!deviceRef.value) return;
  const w = deviceRef.value.offsetWidth;
  const h = deviceRef.value.offsetHeight;
  if (w > 0 && h > 0) {
    deviceBaseWidth.value = w;
    deviceBaseHeight.value = h;
  }
}

// 应用缩放
function applyZoom(zoomLevel: number) {
  const clamped = Math.min(2.0, Math.max(0.25, Number(zoomLevel.toFixed(3))));
  currentZoom.value = clamped;
}

// 重置缩放为 100%
function resetZoom() {
  isFitMode.value = false;
  autoFitEnabled.value = false;
  applyZoom(1.0);
}

// 适应右侧舞台区域缩放
function fitToScreen() {
  if (!stageViewportRef.value || !deviceRef.value) return;
  measureDeviceBaseSize();

  const padX = isDesktop.value ? 36 : 12;
  const padY = isDesktop.value ? 28 : 12;
  const availableWidth = Math.max(240, stageViewportRef.value.clientWidth - padX);
  const availableHeight = Math.max(200, stageViewportRef.value.clientHeight - padY);

  const widthScale = availableWidth / deviceBaseWidth.value;
  const heightScale = availableHeight / deviceBaseHeight.value;

  // 自适应最大不超过 1.15x，保证清晰度与完整屏幕比例
  const fitZoom = Math.min(widthScale, heightScale, 1.15);
  applyZoom(fitZoom);
}

function enableFitMode() {
  isFitMode.value = true;
  autoFitEnabled.value = true;
  fitToScreen();
}

function handleWindowResize() {
  const nowDesktop = window.innerWidth >= DESKTOP_BREAKPOINT;
  if (nowDesktop !== isDesktop.value) {
    isDesktop.value = nowDesktop;
    // 从桌面切到移动端时自动收起抽屉，避免遮挡
    if (!nowDesktop) {
      isSidebarOpen.value = false;
    }
  }
  if (isFitMode.value || autoFitEnabled.value) {
    fitToScreen();
  }
}

// 应用ROM更改
async function applyRomChange() {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM 模块尚未加载完成，请稍后再试';
    return;
  }

  try {
    romStatusText.value = '正在切换 ROM...';
    await restartWithNewRom();
    const romConfig = romConfigs[currentRom.value];
    romStatusText.value = romConfig ? `已切换到: ${romConfig.name || ''}` : '已切换到未知 ROM';
  } catch (error) {
    console.error('切换ROM时出错:', error);
    romStatusText.value = `切换 ROM 失败: ${(error as Error).message}`;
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
    throw new Error('WASM 实例未初始化');
  }

  if (!pushMessageFunction) {
    pushMessageFunction = wasmInstance.value.cwrap('send_wqx_cmd', null, ['array']);
  }

  const romConfig = romConfigs[currentRom.value];
  const reloadCmd = buildReloadCommand(romConfig?.args || []);

  console.log(`使用热切换命令加载新ROM: ${reloadCmd}`);
  pushMessageFunction!(encodeCommandForWqx(reloadCmd));
  console.log('wqxsim 已发送新ROM切换指令。');
}

// 加载自定义上传的 ROM（支持 NC2000/NC3000/NC1020/NC1020TW/PC1000）
async function handleCustomRomLoad(payload: CustomRomPayload) {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM 模块尚未加载完成，请稍后再试';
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
    romStatusText.value = `加载自定义 ROM 失败: ${(error as Error).message}`;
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
    isSidebarOpen.value = true;
    openGroups.rom = true;
    nextTick(() => {
      romUploaderRef.value?.addFiles(files);
    });
  }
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
        if (text.includes('loading...') || text.includes('Downloading') || text.includes('Preparing') || text.includes('Writing')) {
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
        this.setStatus(left ? `准备中 (${this.totalDependencies - left}/${this.totalDependencies})` : '就绪');
      },
      onRuntimeInitialized: function () {
        console.log('onRuntimeInitialized');
      }
    };

    Module.setStatus('正在下载核心模块...');

    window.onerror = () => {
      Module.setStatus('运行异常，请查看控制台');
      showSpinner.value = false;
      Module.setStatus = (text) => {
        if (text) console.error('[post-exception status] ' + text);
      };
      return false;
    };

    const instance = await WqxsimModule(Module);
    wasmInstance.value = instance;

    console.log('Wasm 模块已加载，准备文件系统...', instance);

    const FS = instance.FS;

    Module.setStatus(`正在下载 ${filesToLoad.length} 个资源文件...`);
    const fetchPromises = filesToLoad.map(async (file) => {
      const response = await fetch(file.url);
      if (!response.ok) {
        throw new Error(`Failed to fetch ${file.url}: ${response.statusText}`);
      }
      const data = await response.arrayBuffer();
      return { data: new Uint8Array(data), path: file.vfsPath };
    });

    const loadedFiles = await Promise.all(fetchPromises);

    Module.setStatus('正在写入虚拟文件系统...');
    for (const file of loadedFiles) {
      const lastSlashIndex = file.path.lastIndexOf('/');
      const dirPath = lastSlashIndex > 0 ? file.path.substring(0, lastSlashIndex) : '.';
      FS.mkdirTree(dirPath);
      FS.writeFile(file.path, file.data);
      console.log(`VFS: Wrote ${file.path}`);
    }

    console.log('文件系统已准备就绪。即将启动 main()...');
    Module.setStatus('');
    showSpinner.value = false;

    try {
      pushMessageFunction = instance.cwrap('send_wqx_cmd', null, ['array']);
      console.log('已获取 send_wqx_cmd 函数');
    } catch (error) {
      console.error('无法获取 send_wqx_cmd 函数:', error);
    }

    const romConfig = romConfigs[currentRom.value] || { args: [] };
    instance.callMain(romConfig.args);
    console.log('wqxsim 已启动。');

    nextTick(() => {
      if (isFitMode.value || autoFitEnabled.value) {
        fitToScreen();
      }
    });
  } catch (err) {
    statusText.value = '启动失败，请查看控制台';
    console.error(err);
    showSpinner.value = false;
  }
}

// 处理自动适应屏幕变化
function handleAutoFitChange(event: Event) {
  const target = event.target as HTMLInputElement;
  autoFitEnabled.value = target.checked;
  if (autoFitEnabled.value) {
    isFitMode.value = true;
    fitToScreen();
  } else {
    isFitMode.value = false;
  }
}

// 处理缩放滑块变化
function handleZoomSliderChange(event: Event) {
  const target = event.target as HTMLInputElement;
  isFitMode.value = false;
  autoFitEnabled.value = false;
  applyZoom(parseFloat(target.value));
}

// 生命周期钩子
onMounted(() => {
  document.addEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.addEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.addEventListener('keypress', blockSdlKeyboardInInputs, false);
  window.addEventListener('resize', handleWindowResize);

  // 监听右侧舞台与设备容器尺寸变化，PC 侧边栏展开/收起或窗口缩放时自动精确适配
  if (typeof ResizeObserver !== 'undefined') {
    resizeObserver = new ResizeObserver(() => {
      measureDeviceBaseSize();
      if (isFitMode.value || autoFitEnabled.value) {
        fitToScreen();
      }
    });
    if (stageViewportRef.value) {
      resizeObserver.observe(stageViewportRef.value);
    }
    if (deviceRef.value) {
      resizeObserver.observe(deviceRef.value);
    }
  }

  nextTick(() => {
    measureDeviceBaseSize();
    fitToScreen();
  });

  loadAndRun();
});

onUnmounted(() => {
  document.removeEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keypress', blockSdlKeyboardInInputs, false);
  window.removeEventListener('resize', handleWindowResize);
  resizeObserver?.disconnect();
});
</script>

<template>
  <div
    class="workspace-shell"
    :class="{
      'is-desktop': isDesktop,
      'is-mobile': !isDesktop,
      'sidebar-open': isSidebarOpen,
    }"
    @dragover.prevent
    @drop.prevent="handleGlobalDrop"
  >
    <!-- 左侧菜单栏：PC 常驻可收起，移动端抽屉 -->
    <aside class="sidebar" :class="{ open: isSidebarOpen }" aria-label="模拟器控制面板">
      <div class="sidebar-inner">
        <div class="sidebar-header">
          <div class="brand-lockup">
            <span class="brand-dot" :class="{ active: isRunning }"></span>
            <div>
              <h1 class="brand-title">WQXSIM</h1>
              <p class="brand-sub">文曲星仿真工作台</p>
            </div>
          </div>
          <button
            type="button"
            class="icon-btn"
            :title="isDesktop ? '收起侧边栏' : '关闭菜单'"
            aria-label="收起侧边栏"
            @click="closeSidebar"
          >
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
              <template v-if="isDesktop">
                <rect x="3" y="3" width="18" height="18" rx="3" />
                <line x1="9" y1="3" x2="9" y2="21" />
                <polyline points="15 9 12 12 15 15" />
              </template>
              <template v-else>
                <line x1="18" y1="6" x2="6" y2="18" />
                <line x1="6" y1="6" x2="18" y2="18" />
              </template>
            </svg>
          </button>
        </div>

        <div class="sidebar-scroll">
          <!-- 分组 1: ROM 与机型 -->
          <section class="menu-group" :class="{ expanded: openGroups.rom }">
            <button type="button" class="group-header" :aria-expanded="openGroups.rom" @click="toggleGroup('rom')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="4" y="4" width="16" height="16" rx="2" />
                  <rect x="9" y="9" width="6" height="6" />
                  <line x1="9" y1="1" x2="9" y2="4" /><line x1="15" y1="1" x2="15" y2="4" />
                  <line x1="9" y1="20" x2="9" y2="23" /><line x1="15" y1="20" x2="15" y2="23" />
                </svg>
                <span class="group-title">ROM 与机型</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">{{ currentRom.toUpperCase().slice(0, 8) }}</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.rom" class="group-body">
              <div class="field-block">
                <label class="field-label" for="rom-select">内置 ROM</label>
                <div class="inline-row">
                  <select id="rom-select" v-model="currentRom" class="ui-select">
                    <option v-for="(config, key) in romConfigs" :key="key" :value="key">
                      {{ config.name }}
                    </option>
                  </select>
                  <button type="button" class="ui-btn primary shrink-0" :disabled="!wasmInstance" @click="applyRomChange">
                    切换
                  </button>
                </div>
                <div v-if="romStatusText" class="status-note">{{ romStatusText }}</div>
              </div>
              <RomUploader ref="romUploaderRef" :wasm-ready="Boolean(wasmInstance)" @load-rom="handleCustomRomLoad" />
            </div>
          </section>

          <!-- 分组 2: 显示与缩放 -->
          <section class="menu-group" :class="{ expanded: openGroups.display }">
            <button type="button" class="group-header" :aria-expanded="openGroups.display" @click="toggleGroup('display')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="2" y="3" width="20" height="14" rx="2" />
                  <line x1="8" y1="21" x2="16" y2="21" />
                  <line x1="12" y1="17" x2="12" y2="21" />
                </svg>
                <span class="group-title">显示与缩放</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">{{ Math.round(currentZoom * 100) }}%</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.display" class="group-body">
              <div class="zoom-panel">
                <div class="zoom-row-head">
                  <label for="zoom-slider" class="field-label">机身缩放比例</label>
                  <span class="zoom-value">{{ Math.round(currentZoom * 100) }}%</span>
                </div>
                <input
                  id="zoom-slider"
                  type="range"
                  min="0.25"
                  max="2"
                  step="0.05"
                  :value="currentZoom"
                  class="ui-range"
                  @input="handleZoomSliderChange"
                />
                <div class="zoom-actions">
                  <button type="button" class="ui-btn subtle" @click="resetZoom">100% 原尺寸</button>
                  <button type="button" class="ui-btn subtle" @click="enableFitMode">适配窗口</button>
                </div>
                <label class="ui-checkbox">
                  <input id="auto-fit" type="checkbox" :checked="autoFitEnabled" @change="handleAutoFitChange" />
                  <span>随窗口大小自动适配</span>
                </label>
              </div>
            </div>
          </section>

          <!-- 分组 3: 快捷控制与命令 -->
          <section class="menu-group" :class="{ expanded: openGroups.console }">
            <button type="button" class="group-header" :aria-expanded="openGroups.console" @click="toggleGroup('console')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="4 17 10 11 4 5" />
                  <line x1="12" y1="19" x2="20" y2="19" />
                </svg>
                <span class="group-title">快捷控制与命令</span>
              </span>
              <span class="group-meta">
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.console" class="group-body">
              <div class="quick-cmd-bar">
                <button type="button" class="chip-btn" :disabled="!wasmInstance" @click="executeWqxCommand('sync_time')">同步时间</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance" @click="executeWqxCommand('warm_reset')">热复位</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance" @click="executeWqxCommand('save_flash')">保存闪存</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance" @click="executeWqxCommand('speed 1')">1x 速度</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance" @click="executeWqxCommand('speed 2')">2x 速度</button>
              </div>

              <div class="command-input-row">
                <input
                  v-model="commandText"
                  type="text"
                  placeholder="输入命令，如 speed 2 / sync_time"
                  class="ui-input mono"
                  @keydown="handleCommandKeydown"
                  @keyup.enter="sendCommand"
                />
                <button
                  type="button"
                  class="ui-btn primary shrink-0"
                  :disabled="!wasmInstance || !commandText.trim()"
                  @click="sendCommand"
                >
                  发送
                </button>
              </div>

              <div v-if="commandHistory.length > 0" class="command-history">
                <div class="sub-label">历史命令（点击回填，支持 ↑/↓）</div>
                <div class="history-chips">
                  <button
                    v-for="(cmd, index) in commandHistory.slice(-5).reverse()"
                    :key="index"
                    type="button"
                    class="history-chip"
                    @click="fillCommand(cmd)"
                  >
                    {{ cmd }}
                  </button>
                </div>
              </div>

              <div class="output-log-section">
                <div class="output-log-header">
                  <button type="button" class="link-btn" @click="showOutputLog = !showOutputLog">
                    {{ showOutputLog ? '收起输出日志' : '展开输出日志' }}
                  </button>
                  <button v-if="showOutputLog && outputText" type="button" class="link-btn muted" @click="clearOutputLog">
                    清空
                  </button>
                </div>
                <textarea
                  v-show="showOutputLog"
                  ref="outputRef"
                  :value="outputText"
                  readonly
                  rows="5"
                  class="output-log-textarea"
                  placeholder="模拟器命令输出日志..."
                ></textarea>
              </div>
            </div>
          </section>

          <!-- 分组 4: 文曲星文件传输 -->
          <section class="menu-group" :class="{ expanded: openGroups.transfer }">
            <button type="button" class="group-header" :aria-expanded="openGroups.transfer" @click="toggleGroup('transfer')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
                  <polyline points="17 8 12 3 7 8" />
                  <line x1="12" y1="3" x2="12" y2="15" />
                </svg>
                <span class="group-title">文曲星文件传输</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">put / get</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.transfer" class="group-body">
              <FileTransfer
                :wasm-instance="wasmInstance"
                :wasm-ready="Boolean(wasmInstance)"
                :send-command="executeWqxCommand"
                :on-output="onOutput"
                @vfs-changed="fileManagerRef?.refreshCurrentDirectory()"
              />
            </div>
          </section>

          <!-- 分组 5: 虚拟文件系统 -->
          <section class="menu-group" :class="{ expanded: openGroups.vfs }">
            <button type="button" class="group-header" :aria-expanded="openGroups.vfs" @click="toggleGroup('vfs')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z" />
                </svg>
                <span class="group-title">虚拟文件系统</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">VFS</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.vfs" class="group-body">
              <FileManager ref="fileManagerRef" :wasm-instance="wasmInstance" :send-command="executeWqxCommand" />
            </div>
          </section>
        </div>
      </div>
    </aside>

    <!-- 移动端抽屉遮罩层（仅移动端显示，PC 无蒙层） -->
    <div
      v-if="!isDesktop"
      class="drawer-overlay"
      :class="{ show: isSidebarOpen }"
      @click="closeSidebar"
    ></div>

    <!-- 右侧主工作区（PC 上始终可直接操作） -->
    <main class="stage-area">
      <header class="stage-topbar">
        <div class="topbar-left">
          <button
            v-if="!isSidebarOpen || !isDesktop"
            type="button"
            class="sidebar-trigger"
            :aria-expanded="isSidebarOpen"
            aria-label="打开控制面板"
            @click="toggleSidebar"
          >
            <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
              <rect x="3" y="3" width="18" height="18" rx="3" />
              <line x1="9" y1="3" x2="9" y2="21" />
            </svg>
            <span>控制面板</span>
          </button>

          <div class="active-rom-chip" :title="currentRomName">
            <span class="chip-dot" :class="{ online: isRunning }"></span>
            <span class="chip-name">{{ currentRomName }}</span>
          </div>
        </div>

        <div class="topbar-right">
          <div v-if="showSpinner || statusText.trim()" class="boot-status">
            <span v-show="showSpinner" class="mini-spinner"></span>
            <span class="boot-status-text">{{ statusText }}</span>
          </div>
          <div class="quick-zoom-bar">
            <button
              type="button"
              class="topbar-pill"
              :class="{ active: autoFitEnabled }"
              title="自适应当前视口"
              @click="enableFitMode"
            >
              适配
            </button>
            <button
              type="button"
              class="topbar-pill"
              :class="{ active: !autoFitEnabled && Math.abs(currentZoom - 1) < 0.01 }"
              title="100% 原始尺寸"
              @click="resetZoom"
            >
              {{ Math.round(currentZoom * 100) }}%
            </button>
          </div>
        </div>
      </header>

      <div v-show="showProgress" class="progress-wrap">
        <progress :value="progressValue" :max="progressMax"></progress>
      </div>

      <!-- 模拟器舞台视口 -->
      <div ref="stageViewportRef" class="stage-viewport">
        <div class="zoom-sizer" :style="zoomSizerStyle">
          <div ref="deviceRef" class="wqx-device" :style="zoomTransformStyle">
            <!-- 上翻盖：液晶屏面板 -->
            <div class="wqx-lid">
              <div class="lid-fascia">
                <div class="lid-brand">
                  <span class="brand-en">GOLDEN</span>
                  <span class="brand-sep">·</span>
                  <span class="brand-cn">文曲星</span>
                </div>
                <div class="lid-model-group">
                  <span class="model-tag">NC2000</span>
                  <span class="power-led" :class="{ on: isRunning, booting: showSpinner }" title="电源指示灯"></span>
                </div>
              </div>

              <!-- 烟熏玻璃屏框（严格保持 972x435 画布尺寸不缩小） -->
              <div class="wqx-lens">
                <div class="lcd-cavity">
                  <canvas
                    ref="canvasRef"
                    class="emscripten"
                    oncontextmenu="event.preventDefault()"
                    tabindex="-1"
                    width="972"
                    height="435"
                  ></canvas>
                </div>
                <div class="screen_num" aria-hidden="true">
                  <span v-for="n in [1, 2, 3, 4, 5, 6, 7, 8, 9]" :key="n">{{ n }}</span>
                </div>
              </div>
            </div>

            <!-- 翻盖转轴：无缝连接屏幕与键盘 -->
            <div class="wqx-hinge" aria-hidden="true">
              <span class="hinge-knuckle left"></span>
              <span class="hinge-bar"></span>
              <span class="hinge-knuckle right"></span>
            </div>

            <!-- 下机身：键盘面板 -->
            <div class="wqx-deck">
              <VirtualKeyboard :wasmInstance="wasmInstance" />
              <div class="deck-footer" aria-hidden="true">
                <span class="deck-engraving">ELECTRONIC DICTIONARY · DIGITAL AUDIO</span>
                <span class="deck-groove"></span>
                <span class="deck-engraving">WASM EDITION</span>
              </div>
            </div>
          </div>
        </div>
      </div>
    </main>
  </div>
</template>

<style lang="less">
:root {
  --bg-desk: #e8e6df;
  --bg-desk-accent: #f3f1eb;
  --bg-sidebar: #f7f6f2;
  --bg-surface: #ffffff;
  --bg-subtle: #efede6;
  --border-hairline: #dfdcd3;
  --border-strong: #c8c4b8;
  --ink-primary: #181a1f;
  --ink-secondary: #535865;
  --ink-muted: #7c818e;
  --accent: #1b468c;
  --accent-hover: #14366e;
  --accent-soft: #e8effa;
  --success: #1f7a4c;
  --danger: #c0392b;
  --radius-sm: 6px;
  --radius-md: 10px;
  --radius-lg: 14px;
  --sidebar-width: 356px;
  --font-sans: -apple-system, BlinkMacSystemFont, "SF Pro Text", "PingFang SC", "Hiragino Sans GB", "Microsoft YaHei", sans-serif;
  --font-mono: "SF Mono", "JetBrains Mono", Menlo, Monaco, Consolas, monospace;
}

*,
*::before,
*::after {
  box-sizing: border-box;
}

html,
body,
#app {
  margin: 0;
  padding: 0;
  width: 100%;
  height: 100%;
  overflow: hidden;
  font-family: var(--font-sans);
  color: var(--ink-primary);
  background-color: var(--bg-desk);
  -webkit-font-smoothing: antialiased;
}

.workspace-shell {
  display: flex;
  width: 100%;
  height: 100dvh;
  overflow: hidden;
  position: relative;
}

/* ==================== 左侧常驻/抽屉菜单栏 ==================== */
.sidebar {
  background: var(--bg-sidebar);
  border-right: 1px solid var(--border-hairline);
  display: flex;
  flex-direction: column;
  overflow: hidden;
  z-index: 20;
}

.workspace-shell.is-desktop .sidebar {
  position: relative;
  flex-shrink: 0;
  width: 0;
  opacity: 0;
  border-right-width: 0;
  transition: width 0.24s cubic-bezier(0.22, 1, 0.36, 1), opacity 0.18s ease;

  &.open {
    width: var(--sidebar-width);
    opacity: 1;
    border-right-width: 1px;
  }
}

.workspace-shell.is-mobile .sidebar {
  position: fixed;
  top: 0;
  left: 0;
  width: min(88vw, 356px);
  height: 100dvh;
  z-index: 1000;
  transform: translateX(-100%);
  transition: transform 0.24s cubic-bezier(0.22, 1, 0.36, 1);
  box-shadow: 12px 0 36px rgba(15, 23, 42, 0.18);

  &.open {
    transform: translateX(0);
  }
}

.sidebar-inner {
  width: var(--sidebar-width);
  max-width: 100%;
  height: 100%;
  display: flex;
  flex-direction: column;
}

.sidebar-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 14px 16px;
  border-bottom: 1px solid var(--border-hairline);
  background: var(--bg-surface);
  flex-shrink: 0;
}

.brand-lockup {
  display: flex;
  align-items: center;
  gap: 10px;
}

.brand-dot {
  width: 10px;
  height: 10px;
  border-radius: 50%;
  background: #d4a72c;
  box-shadow: 0 0 0 3px rgba(212, 167, 44, 0.2);
  transition: background-color 0.25s ease, box-shadow 0.25s ease;

  &.active {
    background: #1f9d5c;
    box-shadow: 0 0 0 3px rgba(31, 157, 92, 0.2);
  }
}

.brand-title {
  margin: 0;
  font-size: 15px;
  font-weight: 700;
  letter-spacing: 0.06em;
  color: var(--ink-primary);
  line-height: 1.2;
}

.brand-sub {
  margin: 2px 0 0;
  font-size: 11px;
  color: var(--ink-muted);
  line-height: 1.2;
}

.icon-btn {
  width: 32px;
  height: 32px;
  border: 1px solid var(--border-hairline);
  border-radius: var(--radius-sm);
  background: var(--bg-surface);
  color: var(--ink-secondary);
  display: inline-flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  transition: background-color 0.15s ease, color 0.15s ease, transform 0.1s ease;

  &:hover {
    background: var(--bg-subtle);
    color: var(--ink-primary);
  }

  &:active {
    transform: translateY(1px);
  }
}

.sidebar-scroll {
  flex: 1;
  overflow-y: auto;
  overflow-x: hidden;
  padding: 12px;
  display: flex;
  flex-direction: column;
  gap: 8px;
}

/* ==================== 折叠分组手风琴 ==================== */
.menu-group {
  background: var(--bg-surface);
  border: 1px solid var(--border-hairline);
  border-radius: var(--radius-md);
  overflow: hidden;
  transition: border-color 0.18s ease, box-shadow 0.18s ease;

  &.expanded {
    border-color: var(--border-strong);
    box-shadow: 0 1px 3px rgba(15, 23, 42, 0.05);
  }
}

.group-header {
  width: 100%;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 11px 12px;
  border: none;
  background: transparent;
  color: var(--ink-primary);
  cursor: pointer;
  text-align: left;
  transition: background-color 0.15s ease;

  &:hover {
    background: #faf9f6;
  }
}

.group-title-wrap {
  display: flex;
  align-items: center;
  gap: 8px;
  min-width: 0;
}

.group-icon {
  color: var(--accent);
  flex-shrink: 0;
}

.group-title {
  font-size: 13px;
  font-weight: 600;
  color: var(--ink-primary);
  white-space: nowrap;
}

.group-meta {
  display: flex;
  align-items: center;
  gap: 6px;
  flex-shrink: 0;
}

.group-pill {
  font-size: 11px;
  font-family: var(--font-mono);
  color: var(--ink-secondary);
  background: var(--bg-subtle);
  padding: 2px 6px;
  border-radius: 4px;
}

.chevron {
  color: var(--ink-muted);
  transition: transform 0.2s ease;
}

.menu-group.expanded .chevron {
  transform: rotate(180deg);
}

.group-body {
  padding: 12px;
  border-top: 1px solid var(--border-hairline);
  display: flex;
  flex-direction: column;
  gap: 10px;
}

/* ==================== 统一表单与按钮系统 ==================== */
.field-block {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.field-label {
  font-size: 12px;
  font-weight: 500;
  color: var(--ink-secondary);
}

.inline-row,
.command-input-row {
  display: flex;
  gap: 6px;
  align-items: center;
}

.ui-select,
.ui-input {
  flex: 1;
  min-width: 0;
  height: 34px;
  padding: 0 10px;
  font-size: 13px;
  color: var(--ink-primary);
  background: var(--bg-surface);
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-sm);
  transition: border-color 0.15s ease, box-shadow 0.15s ease;

  &:focus {
    outline: none;
    border-color: var(--accent);
    box-shadow: 0 0 0 2px rgba(27, 70, 140, 0.14);
  }

  &.mono {
    font-family: var(--font-mono);
    font-size: 12px;
  }
}

.ui-btn {
  height: 34px;
  padding: 0 12px;
  border-radius: var(--radius-sm);
  font-size: 12px;
  font-weight: 600;
  cursor: pointer;
  border: 1px solid transparent;
  transition: background-color 0.15s ease, border-color 0.15s ease, transform 0.1s ease;

  &.shrink-0 {
    flex-shrink: 0;
  }

  &.primary {
    background: var(--accent);
    color: #fff;

    &:hover:not(:disabled) {
      background: var(--accent-hover);
    }
  }

  &.subtle {
    flex: 1;
    background: var(--bg-subtle);
    color: var(--ink-primary);
    border-color: var(--border-hairline);

    &:hover:not(:disabled) {
      background: #e4e1d8;
    }
  }

  &:active:not(:disabled) {
    transform: translateY(1px);
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.status-note {
  font-size: 12px;
  color: var(--ink-secondary);
  background: var(--bg-subtle);
  padding: 6px 8px;
  border-radius: var(--radius-sm);
  line-height: 1.4;
}

.zoom-panel {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.zoom-row-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
}

.zoom-value {
  font-family: var(--font-mono);
  font-size: 12px;
  font-weight: 600;
  color: var(--accent);
}

.ui-range {
  width: 100%;
  accent-color: var(--accent);
  cursor: pointer;
}

.zoom-actions {
  display: flex;
  gap: 6px;
}

.ui-checkbox {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12px;
  color: var(--ink-secondary);
  cursor: pointer;

  input {
    accent-color: var(--accent);
    margin: 0;
  }
}

.quick-cmd-bar {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
}

.chip-btn {
  padding: 5px 9px;
  font-size: 12px;
  font-weight: 500;
  border: 1px solid var(--border-hairline);
  border-radius: var(--radius-sm);
  background: var(--bg-sidebar);
  color: var(--ink-primary);
  cursor: pointer;
  transition: background-color 0.15s ease, border-color 0.15s ease, transform 0.1s ease;

  &:hover:not(:disabled) {
    background: var(--accent-soft);
    border-color: #b7cceb;
    color: var(--accent);
  }

  &:active:not(:disabled) {
    transform: translateY(1px);
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.command-history {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding-top: 8px;
  border-top: 1px solid var(--border-hairline);
}

.sub-label {
  font-size: 11px;
  color: var(--ink-muted);
}

.history-chips {
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
}

.history-chip {
  font-family: var(--font-mono);
  font-size: 11px;
  padding: 3px 7px;
  border-radius: 4px;
  border: 1px solid var(--border-hairline);
  background: var(--bg-sidebar);
  color: var(--ink-secondary);
  cursor: pointer;
  max-width: 100%;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;

  &:hover {
    background: var(--bg-subtle);
    color: var(--ink-primary);
  }
}

.output-log-section {
  padding-top: 8px;
  border-top: 1px solid var(--border-hairline);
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
  font-weight: 500;
  color: var(--accent);
  cursor: pointer;

  &.muted {
    color: var(--ink-muted);
  }

  &:hover {
    text-decoration: underline;
  }
}

.output-log-textarea {
  width: 100%;
  padding: 8px;
  font-family: var(--font-mono);
  font-size: 11px;
  line-height: 1.45;
  border: 1px solid #262b36;
  border-radius: var(--radius-sm);
  background: #141820;
  color: #d6deeb;
  resize: vertical;
}

/* ==================== 移动端遮罩 ==================== */
.drawer-overlay {
  position: fixed;
  inset: 0;
  background: rgba(15, 23, 42, 0.38);
  backdrop-filter: blur(2px);
  z-index: 999;
  opacity: 0;
  pointer-events: none;
  transition: opacity 0.22s ease;

  &.show {
    opacity: 1;
    pointer-events: auto;
  }
}

/* ==================== 右侧模拟器舞台 ==================== */
.stage-area {
  flex: 1;
  min-width: 0;
  height: 100%;
  display: flex;
  flex-direction: column;
  background:
    radial-gradient(circle at 50% 0%, rgba(255, 255, 255, 0.65) 0%, transparent 55%),
    linear-gradient(180deg, var(--bg-desk-accent) 0%, var(--bg-desk) 100%);
  position: relative;
}

.stage-topbar {
  height: 48px;
  padding: 0 14px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  border-bottom: 1px solid rgba(24, 26, 31, 0.08);
  background: rgba(247, 246, 242, 0.78);
  backdrop-filter: blur(8px);
  flex-shrink: 0;
}

.topbar-left,
.topbar-right {
  display: flex;
  align-items: center;
  gap: 8px;
  min-width: 0;
}

.sidebar-trigger {
  height: 32px;
  padding: 0 10px;
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-sm);
  background: var(--bg-surface);
  color: var(--ink-primary);
  font-size: 12px;
  font-weight: 600;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  cursor: pointer;
  flex-shrink: 0;
  transition: background-color 0.15s ease, transform 0.1s ease;

  &:hover {
    background: var(--bg-subtle);
  }

  &:active {
    transform: translateY(1px);
  }
}

.active-rom-chip {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  padding: 4px 10px;
  border-radius: 999px;
  background: rgba(255, 255, 255, 0.72);
  border: 1px solid var(--border-hairline);
  font-size: 12px;
  color: var(--ink-secondary);
  min-width: 0;
}

.chip-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: #d4a72c;
  flex-shrink: 0;

  &.online {
    background: #1f9d5c;
  }
}

.chip-name {
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
  max-width: 240px;
}

.boot-status {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  font-size: 12px;
  color: var(--ink-secondary);
  white-space: nowrap;
}

.mini-spinner {
  width: 14px;
  height: 14px;
  border-radius: 50%;
  border: 2px solid rgba(27, 70, 140, 0.18);
  border-top-color: var(--accent);
  animation: spin 0.8s linear infinite;
}

@keyframes spin {
  to {
    transform: rotate(360deg);
  }
}

.quick-zoom-bar {
  display: inline-flex;
  align-items: center;
  background: rgba(255, 255, 255, 0.72);
  border: 1px solid var(--border-hairline);
  border-radius: var(--radius-sm);
  padding: 2px;
  gap: 2px;
}

.topbar-pill {
  height: 26px;
  padding: 0 8px;
  border: none;
  border-radius: 4px;
  background: transparent;
  color: var(--ink-secondary);
  font-size: 11px;
  font-family: var(--font-mono);
  font-weight: 600;
  cursor: pointer;
  transition: background-color 0.15s ease, color 0.15s ease;

  &:hover {
    background: var(--bg-subtle);
    color: var(--ink-primary);
  }

  &.active {
    background: var(--accent);
    color: #fff;
  }
}

.progress-wrap {
  padding: 4px 14px;
  text-align: center;

  progress {
    width: 100%;
    max-width: 320px;
  }
}

.stage-viewport {
  flex: 1;
  min-height: 0;
  overflow: auto;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 16px;
  -webkit-overflow-scrolling: touch;
}

.zoom-sizer {
  position: relative;
  flex-shrink: 0;
}

/* ==================== 拟物化文曲星 NC2000 完整一体机身 ==================== */
.wqx-device {
  position: absolute;
  top: 0;
  left: 0;
  width: 1028px;
  transform-origin: top left;
  display: flex;
  flex-direction: column;
  filter: drop-shadow(0 24px 36px rgba(24, 28, 38, 0.24)) drop-shadow(0 6px 12px rgba(24, 28, 38, 0.12));
  user-select: none;
}

/* 上翻盖：金属银灰外壳 */
.wqx-lid {
  background: linear-gradient(180deg, #e3e5e9 0%, #d3d6dc 42%, #c4c8d0 100%);
  border-radius: 22px 22px 10px 10px;
  padding: 14px 20px 16px;
  border: 1px solid #aeb3bc;
  border-bottom: none;
  box-shadow:
    inset 0 2px 1px rgba(255, 255, 255, 0.88),
    inset 0 -3px 6px rgba(32, 38, 48, 0.14),
    inset 2px 0 3px rgba(255, 255, 255, 0.45),
    inset -2px 0 3px rgba(32, 38, 48, 0.08);
}

.lid-fascia {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 0 8px 10px;
}

.lid-brand {
  display: flex;
  align-items: baseline;
  gap: 6px;
  color: #2b3547;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.75);

  .brand-en {
    font-size: 13px;
    font-weight: 800;
    letter-spacing: 0.18em;
    color: #1b468c;
  }

  .brand-sep {
    color: #7c8494;
    font-size: 12px;
  }

  .brand-cn {
    font-size: 14px;
    font-weight: 700;
    letter-spacing: 0.14em;
    color: #262c38;
  }
}

.lid-model-group {
  display: flex;
  align-items: center;
  gap: 10px;
}

.model-tag {
  font-family: var(--font-mono);
  font-size: 12px;
  font-weight: 700;
  letter-spacing: 0.12em;
  color: #464e5e;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.7);
}

.power-led {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: #484d57;
  box-shadow:
    inset 0 1px 2px rgba(0, 0, 0, 0.65),
    0 1px 0 rgba(255, 255, 255, 0.65);
  transition: background-color 0.3s ease, box-shadow 0.3s ease;

  &.booting {
    background: #eab308;
    box-shadow:
      0 0 8px rgba(234, 179, 8, 0.8),
      inset 0 1px 1px rgba(255, 255, 255, 0.6);
  }

  &.on {
    background: #22c55e;
    box-shadow:
      0 0 8px rgba(34, 197, 94, 0.75),
      inset 0 1px 1px rgba(255, 255, 255, 0.6);
  }
}

/* 烟熏亚克力镜面屏框 */
.wqx-lens {
  background: linear-gradient(180deg, #2b303a 0%, #1e222a 100%);
  border-radius: 12px;
  padding: 8px 8px 6px;
  border: 1px solid #161920;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.12),
    0 2px 4px rgba(255, 255, 255, 0.55);
}

.lcd-cavity {
  border-radius: 6px;
  overflow: hidden;
  background: #000;
  box-shadow:
    inset 0 3px 8px rgba(0, 0, 0, 0.65),
    0 0 0 1px rgba(255, 255, 255, 0.06);
  line-height: 0;
}

canvas.emscripten {
  display: block;
  border: none;
  background-color: #111;
  width: 972px;
  height: 435px;
}

/* 屏幕下方 1~9 丝印编号，保持精确对齐 LCD 底部图标 */
.screen_num {
  padding-left: 218px;
  padding-top: 5px;
  padding-bottom: 1px;
  display: flex;
  justify-content: flex-start;
  gap: 70px;
  font-family: var(--font-mono);
  font-size: 12px;
  font-weight: 700;
  color: #a9b2c3;
  letter-spacing: 0.02em;
  line-height: 1;
}

/* 翻盖圆柱转轴 */
.wqx-hinge {
  height: 22px;
  display: flex;
  align-items: center;
  padding: 0 26px;
  background: linear-gradient(
    180deg,
    #8c929d 0%,
    #b6bcc6 24%,
    #e5e8ed 45%,
    #adb3be 72%,
    #777d88 100%
  );
  border-left: 1px solid #9da3ae;
  border-right: 1px solid #9da3ae;
  box-shadow:
    inset 0 2px 3px rgba(0, 0, 0, 0.25),
    inset 0 -2px 3px rgba(0, 0, 0, 0.28);
  position: relative;
}

.hinge-knuckle {
  width: 78px;
  height: 16px;
  border-radius: 3px;
  background: linear-gradient(
    180deg,
    #7b818c 0%,
    #c9ced6 35%,
    #eceff3 50%,
    #9ea4b0 78%,
    #666c77 100%
  );
  box-shadow:
    inset 1px 0 1px rgba(255, 255, 255, 0.5),
    inset -1px 0 1px rgba(0, 0, 0, 0.3),
    0 1px 2px rgba(0, 0, 0, 0.3);
}

.hinge-bar {
  flex: 1;
  height: 4px;
  margin: 0 14px;
  border-radius: 2px;
  background: rgba(28, 32, 40, 0.32);
  box-shadow: 0 1px 0 rgba(255, 255, 255, 0.45);
}

/* 下机身：键盘面板 */
.wqx-deck {
  background: linear-gradient(180deg, #cfd3da 0%, #c6cbd3 52%, #b7bdc6 100%);
  border-radius: 10px 10px 24px 24px;
  padding: 14px 20px 14px;
  border: 1px solid #a2a8b2;
  border-top: none;
  box-shadow:
    inset 0 2px 3px rgba(255, 255, 255, 0.62),
    inset 0 -5px 8px rgba(26, 30, 38, 0.22),
    inset 2px 0 3px rgba(255, 255, 255, 0.35),
    inset -2px 0 3px rgba(26, 30, 38, 0.1);
}

.deck-footer {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 10px 10px 0;
}

.deck-engraving {
  font-family: var(--font-mono);
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.14em;
  color: #5b6270;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.65);
}

.deck-groove {
  width: 64px;
  height: 4px;
  border-radius: 999px;
  background: rgba(34, 40, 50, 0.22);
  box-shadow: 0 1px 0 rgba(255, 255, 255, 0.55);
}

/* ==================== 移动端细节适配 ==================== */
@media (max-width: 767px) {
  .stage-topbar {
    height: 44px;
    padding: 0 10px;
  }

  .chip-name {
    max-width: 110px;
  }

  .boot-status-text {
    max-width: 96px;
    overflow: hidden;
    text-overflow: ellipsis;
  }

  .stage-viewport {
    padding: 8px;
  }
}
</style>
