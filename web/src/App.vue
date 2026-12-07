<script setup lang="ts">
import { ref, reactive, shallowRef, computed, watch, onMounted, onUnmounted, nextTick } from 'vue';
import WqxsimModule from '@/generated/wqxsim.js';
import VirtualKeyboard from '@/components/VirtualKeyboard.vue';
import LidOuterCover from '@/components/LidOuterCover.vue';
import FileTransfer from '@/components/FileTransfer.vue';
import FileManager from '@/components/FileManager.vue';
import SaveManager from '@/components/SaveManager.vue';
import RomUploader, { type CustomRomPayload } from '@/components/RomUploader.vue';
import { encodeCommandForWqx } from '@/utils/gbk';
import { parseLavadeviceArchive } from '@/utils/lavadevice';
import {
  downloadAssetsWithProgress,
  formatBytes,
  formatSpeed,
  type AssetFileSpec,
  type LoadPhase,
} from '@/utils/romLoader';
import {
  NAND_DIFF_CHUNK_SIZE,
  applyNandSparseDiff,
  calculateSaveRecordBytes,
  cloneBytes,
  computeNandBaseHashes,
  computeNandSparseDiff,
  deleteCustomRom,
  deleteSaveSlot,
  deserializeSaveSlot,
  getAutoSaveId,
  getCustomRom,
  getSaveSlot,
  getStorageUsageStats,
  hydrateVfsFromDb,
  listCustomRoms,
  listSaveSlotsForRom,
  putCustomRom,
  putSaveSlot,
  serializeSaveSlot,
  type PersistedRomModel,
  type RomBaseFingerprint,
  type SaveSlotKind,
  type SaveSlotRecord,
  type SaveSlotSummary,
} from '@/utils/storageDb';
import {
  detectFoldableState,
  subscribeFoldableChanges,
  type FoldableOverrideMode,
  type FoldablePosture,
  type FoldableState,
} from '@/utils/foldable';
import {
  DEFAULT_LCD_DISPLAY_CONFIG,
  LCD_COLOR_PRESETS,
  LCD_LATENCY_PRESETS,
  clampContrastOffset,
  clampLatencyLevel,
  createWasmLcdBridge,
  getLcdColorPreset,
  loadLcdDisplayConfig,
  saveLcdDisplayConfig,
  type LcdColorPresetId,
  type LcdDisplayConfig,
  type WasmLcdBridge,
  type WqxSystemBrightnessInfo,
} from '@/utils/displayConfig';

interface RomConfig {
  name: string;
  tag: string;
  sizeLabel: string;
  args: string[];
  files: AssetFileSpec[];
  isCustom?: boolean;
}

const PREF_LAST_ROM = 'wqxsim:lastRomKey';
const PREF_AUTO_SAVE = 'wqxsim:autoSaveEnabled';
const PREF_AUTO_LOAD = 'wqxsim:autoLoadState';
const PREF_FOLDABLE_AUTO = 'wqxsim:foldableAutoAdapt';
const AUTO_SAVE_INTERVAL_MS = 60_000;

function readBoolPref(key: string, fallback: boolean): boolean {
  try {
    const val = localStorage.getItem(key);
    if (val === null) return fallback;
    return val === '1' || val === 'true';
  } catch {
    return fallback;
  }
}

function writePref(key: string, val: string) {
  try {
    localStorage.setItem(key, val);
  } catch {
    // ignore quota / private mode errors
  }
}

const DESKTOP_BREAKPOINT = 1024;

// 内置典型 ROM 配置（覆盖 PC1000 / NC1020 / NC2000 / NC2600C / NC3000 全代际，按需下载）
const romConfigs = reactive<Record<string, RomConfig>>({
  nc2000: {
    name: 'NC2000 官方 3.5',
    tag: 'NC2000',
    sizeLabel: '33.5 MB',
    args: ['--nc2000', '--rom', 'roms/nc2000'],
    files: [
      { url: 'roms/nc2000.nor', vfsPath: '/roms/nc2000.nor', size: 524288 },
      { url: 'roms/nc2000.nand0', vfsPath: '/roms/nc2000.nand0', size: 33792 },
      { url: 'roms/nc2000.nand', vfsPath: '/roms/nc2000.nand', size: 34603008 },
    ],
  },
  nc2600: {
    name: 'NC2600C 官方原版',
    tag: 'NC2600C',
    sizeLabel: '21.8 MB',
    args: ['--nc2000', '--rom', 'roms/nc2600'],
    files: [
      { url: 'roms/nc2600.nor', vfsPath: '/roms/nc2600.nor', size: 524288 },
      { url: 'roms/nc2600.nand0', vfsPath: '/roms/nc2600.nand0', size: 33792 },
      { url: 'roms/nc2600.nand.gz', vfsPath: '/roms/nc2600.nand', size: 22296023 },
    ],
  },
  nc2600c_fc42: {
    name: 'NC2600C 非常 4.2（24MB 扩容）',
    tag: 'FC42',
    sizeLabel: '33.5 MB',
    args: ['--nc2000', '--rom', 'roms/fc42'],
    files: [
      { url: 'roms/fc42.nor', vfsPath: '/roms/fc42.nor', size: 524288 },
      { url: 'roms/fc42.nand0', vfsPath: '/roms/fc42.nand0', size: 33792 },
      { url: 'roms/fc42.nand', vfsPath: '/roms/fc42.nand', size: 34603008 },
    ],
  },
  nc1020: {
    name: 'NC1020 官方经典版',
    tag: 'NC1020',
    sizeLabel: '9.9 MB',
    args: ['--nc1020', '--rom', 'roms/nc1020'],
    files: [
      { url: 'roms/nc1020.nor', vfsPath: '/roms/nc1020.nor', size: 524288 },
      { url: 'roms/nc1020.rom.gz', vfsPath: '/roms/nc1020.rom', size: 9900388 },
    ],
  },
  pc1000: {
    name: 'PC1000 经典版',
    tag: 'PC1000',
    sizeLabel: '9.7 MB',
    args: ['--pc1000', '--rom', 'roms/pc1000'],
    files: [
      { url: 'roms/pc1000.nor', vfsPath: '/roms/pc1000.nor', size: 524288 },
      { url: 'roms/pc1000.rom.gz', vfsPath: '/roms/pc1000.rom', size: 9651891 },
    ],
  },
  nc3000: {
    name: 'NC3000 灰度屏旗舰',
    tag: 'NC3000',
    sizeLabel: '42.4 MB',
    args: ['--nc3000', '--rom', 'roms/nc3000'],
    files: [
      { url: 'roms/nc3000.nor', vfsPath: '/roms/nc3000.nor', size: 1048576 },
      { url: 'roms/nc3000.nand0', vfsPath: '/roms/nc3000.nand0', size: 33792 },
      { url: 'roms/nc3000.nand.gz', vfsPath: '/roms/nc3000.nand', size: 43352985 },
    ],
  },
  tc1000: {
    name: 'TC1000 纯音王',
    tag: 'TC1000',
    sizeLabel: '24.2 MB',
    args: ['--tc1000', '--rom', 'roms/tc1000'],
    files: [
      { url: 'roms/tc1000.nor', vfsPath: '/roms/tc1000.nor', size: 1048576 },
      { url: 'roms/tc1000.nand.gz', vfsPath: '/roms/tc1000.nand', size: 24303688 },
    ],
  },
  tc800: {
    name: 'TC800 · 内核 1.6（16灰阶）',
    tag: 'TC800',
    sizeLabel: '22.8 MB',
    args: ['--tc800', '--rom', 'roms/tc800'],
    files: [
      { url: 'roms/tc800.nor.gz', vfsPath: '/roms/tc800.nor', size: 1028001 },
      { url: 'roms/tc800.nand.gz', vfsPath: '/roms/tc800.nand', size: 22920959 },
      { url: 'roms/tc800.page12.gz', vfsPath: '/roms/tc800.page12', size: 4258 },
    ],
  },
});

// 模拟器 LCD 侧边栏资源文件（启动时必载，仅 ~4.8 MB）
const resourceFiles: AssetFileSpec[] = [
  { url: 'resource/lcdstripe_slice_w938.json', vfsPath: '/resource/lcdstripe_slice_w938.json', size: 5210 },
  { url: 'resource/lcdstripe_slice_w1313.json', vfsPath: '/resource/lcdstripe_slice_w1313.json', size: 5233 },
  { url: 'resource/lcdstripe_w938.bmp', vfsPath: '/resource/lcdstripe_w938.bmp', size: 1691418 },
  { url: 'resource/lcdstripe_w1313.bmp', vfsPath: '/resource/lcdstripe_w1313.bmp', size: 3286498 },
];

// 响应式布局与侧边栏状态
const isDesktop = ref(typeof window !== 'undefined' ? window.innerWidth >= DESKTOP_BREAKPOINT : true);
const isSidebarOpen = ref(isDesktop.value);

// 侧边栏分组展开/收起状态
type GroupKey = 'rom' | 'saves' | 'display' | 'console' | 'transfer' | 'vfs';
const openGroups = reactive<Record<GroupKey, boolean>>({
  rom: true,
  saves: true,
  display: false,
  console: false,
  transfer: false,
  vfs: false,
});

function toggleGroup(key: GroupKey) {
  openGroups[key] = !openGroups[key];
}

const currentRom = ref('nc2000');
const activeRomKey = ref('nc2000');
const loadedRomKeys = reactive(new Set<string>());
const resourcesReady = ref(false);
const hasBootedMain = ref(false);
let activeDownloadController: AbortController | null = null;

// 即时存档与 IndexedDB 持久化状态
const autoSaveEnabled = ref(readBoolPref(PREF_AUTO_SAVE, true));
const autoLoadState = ref(readBoolPref(PREF_AUTO_LOAD, true));
const isSaveBusy = ref(false);
const isTransferBusy = ref(false);
const currentRomSlots = ref<SaveSlotSummary[]>([]);
const saveStatusMessage = ref('');
const saveStatusType = ref<'info' | 'success' | 'error'>('info');
const storageHint = ref('');
const romBaseMetaMap = new Map<string, RomBaseFingerprint>();
let programmaticSavePending = false;
let passiveFlashTimer: number | null = null;
let autoSaveTimer: number | null = null;

watch(autoSaveEnabled, (val) => {
  writePref(PREF_AUTO_SAVE, val ? '1' : '0');
});

watch(autoLoadState, (val) => {
  writePref(PREF_AUTO_LOAD, val ? '1' : '0');
});

// 加载与下载进度状态（覆盖初始启动与切换 ROM 两种场景）
const loadState = reactive({
  active: true,
  phase: 'wasm' as LoadPhase,
  title: '正在初始化模拟器核心...',
  detail: '加载 WebAssembly 运行环境',
  percent: 0,
  loadedBytes: 0,
  totalBytes: 0,
  speedBytesPerSec: 0,
  currentFile: '',
  error: '',
  canCancel: false,
});

const currentZoom = ref(1.0);
const isFitMode = ref(true);
const autoFitEnabled = ref(true);
const deviceBaseWidth = ref(1036);
const deviceBaseHeight = ref(1000);
const stageViewportWidth = ref(typeof window !== 'undefined' ? window.innerWidth : 1280);
const stageViewportHeight = ref(typeof window !== 'undefined' ? window.innerHeight : 800);
const stageVerticalOffsetPx = ref(0);

// 屏幕显示配置（JS 层统一管理、持久化并实时同步到 WASM 渲染层）
const lcdConfig = reactive<LcdDisplayConfig>(loadLcdDisplayConfig());
const systemBrightness = reactive<WqxSystemBrightnessInfo>({ level: 0, max: 0 });
let wasmLcdBridge: WasmLcdBridge | null = null;
let systemBrightnessTimer: number | null = null;

const activeLcdPreset = computed(() => getLcdColorPreset(lcdConfig.colorPreset));
const isLcdConfigModified = computed(
  () =>
    lcdConfig.colorPreset !== DEFAULT_LCD_DISPLAY_CONFIG.colorPreset ||
    lcdConfig.pixelGap !== DEFAULT_LCD_DISPLAY_CONFIG.pixelGap ||
    lcdConfig.followSystemBrightness !== DEFAULT_LCD_DISPLAY_CONFIG.followSystemBrightness ||
    Math.abs(lcdConfig.contrastOffset - DEFAULT_LCD_DISPLAY_CONFIG.contrastOffset) > 0.001 ||
    lcdConfig.lcdLatencyLevel !== DEFAULT_LCD_DISPLAY_CONFIG.lcdLatencyLevel
);
const latencyLevelLabel = computed(() => {
  const lv = lcdConfig.lcdLatencyLevel;
  if (lv <= 0) return '关闭';
  if (lv === 50) return '50% · 标准';
  if (lv === 70) return '70% · 柔和';
  if (lv === 85) return '85% · 16灰';
  return `${lv}%`;
});
const contrastOffsetLabel = computed(() => {
  const pct = Math.round(lcdConfig.contrastOffset * 100);
  if (pct === 0) return '默认';
  return pct > 0 ? `+${pct}%` : `${pct}%`;
});
const systemBrightnessBadge = computed(() => {
  if (!hasBootedMain.value) return '未运行';
  if (systemBrightness.max <= 0) return '当前机型无系统亮度';
  return `系统 ${systemBrightness.level}/${systemBrightness.max}`;
});

function syncLcdConfigToWasm() {
  saveLcdDisplayConfig({ ...lcdConfig });
  wasmLcdBridge?.applyConfig(lcdConfig);
}

watch(
  () => ({ ...lcdConfig }),
  () => {
    syncLcdConfigToWasm();
  },
  { deep: true }
);

function setLcdColorPreset(id: LcdColorPresetId) {
  lcdConfig.colorPreset = id;
}

function handleContrastSliderInput(event: Event) {
  const target = event.target as HTMLInputElement;
  lcdConfig.contrastOffset = clampContrastOffset(parseFloat(target.value));
}

function handleLatencySliderInput(event: Event) {
  const target = event.target as HTMLInputElement;
  lcdConfig.lcdLatencyLevel = clampLatencyLevel(parseInt(target.value, 10));
}

function setLcdLatencyLevel(level: number) {
  lcdConfig.lcdLatencyLevel = clampLatencyLevel(level);
}

function resetLcdDisplayConfig() {
  Object.assign(lcdConfig, DEFAULT_LCD_DISPLAY_CONFIG);
}

function pollSystemBrightness() {
  if (!hasBootedMain.value || !wasmLcdBridge) return;
  const info = wasmLcdBridge.getSystemBrightness();
  if (info.level !== systemBrightness.level || info.max !== systemBrightness.max) {
    systemBrightness.level = info.level;
    systemBrightness.max = info.max;
  }
}

// 折叠屏设备自适应（外屏展示折叠合盖态，内屏展示上下分屏 / 物理折痕对齐）
const foldableAutoAdapt = ref(readBoolPref(PREF_FOLDABLE_AUTO, true));
const foldableOverride = ref<FoldableOverrideMode>('auto');
const foldableState = ref<FoldableState>(detectFoldableState('auto'));
let lastAppliedFoldablePosture: FoldablePosture = 'none';
let unsubscribeFoldable: (() => void) | null = null;

watch(foldableAutoAdapt, (val) => {
  writePref(PREF_FOLDABLE_AUTO, val ? '1' : '0');
});

// 机身 3D 折叠 / 展开状态（采用 GPU 合成层 Web Animations API 逐帧插值，不惧 WASM 主线程繁忙或系统减少动态设置）
const isFolded = ref(false);
const isAnimatingFold = ref(false);
const lidBaseHeight = ref(562);
let foldProgress = 0; // 0 = 完全展开 (0deg), 1 = 完全合盖 (-180deg)
let foldAnimStartProgress = 0;
let foldAnimTargetProgress = 0;
let foldAnimIsClosing = true;
let foldAnimDuration = 900;
let activeFoldAnimations: Animation[] = [];
const FOLD_CLOSE_DURATION_MS = 900;
const FOLD_OPEN_DURATION_MS = 940;

const statusText = ref('正在初始化...');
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
const stage3dRef = ref<HTMLDivElement | null>(null);
const clamshellRef = ref<HTMLDivElement | null>(null);
const lidFlipperRef = ref<HTMLDivElement | null>(null);
const lidShadeRef = ref<HTMLDivElement | null>(null);
const deckShadowRef = ref<HTMLDivElement | null>(null);
const hingeSpineRef = ref<HTMLSpanElement | null>(null);
const hingeBridgeRef = ref<HTMLSpanElement | null>(null);
const hingeEarLeftRef = ref<HTMLSpanElement | null>(null);
const hingeEarRightRef = ref<HTMLSpanElement | null>(null);
const outputRef = ref<HTMLTextAreaElement | null>(null);
const romUploaderRef = ref<InstanceType<typeof RomUploader> | null>(null);
const fileManagerRef = ref<InstanceType<typeof FileManager> | null>(null);

// WASM 实例
const wasmInstance = shallowRef<any>(null);

const currentRomName = computed(() => romConfigs[activeRomKey.value]?.name || romConfigs[currentRom.value]?.name || '未知 ROM');
const currentRomTag = computed(() => romConfigs[activeRomKey.value]?.tag || activeRomKey.value.toUpperCase().slice(0, 8));
const activeRomModel = computed(() => parseRomDescriptor(activeRomKey.value).model);
const isTc800Model = computed(() => activeRomModel.value === 'tc800');
const isTc1000Model = computed(() => activeRomModel.value === 'tc1000');
const isRunning = computed(() => hasBootedMain.value && !loadState.active && !showSpinner.value);

watch([isTc800Model, isTc1000Model], () => {
  nextTick(() => {
    measureDeviceBaseSize();
    if (isFitMode.value || autoFitEnabled.value) {
      fitToScreen();
    }
  });
});

const formattedProgressBytes = computed(() => {
  if (loadState.totalBytes <= 0) return '';
  return `${formatBytes(loadState.loadedBytes)} / ${formatBytes(loadState.totalBytes)}`;
});

const formattedDownloadSpeed = computed(() => formatSpeed(loadState.speedBytesPerSec));

const isFoldableActive = computed(
  () => foldableState.value.isFoldable && (foldableAutoAdapt.value || foldableOverride.value !== 'auto')
);
const isFoldableOuter = computed(() => isFoldableActive.value && foldableState.value.posture === 'outer');
const isFoldableInner = computed(
  () => isFoldableActive.value && (foldableState.value.posture === 'inner' || foldableState.value.posture === 'tabletop')
);
const isFoldableTabletop = computed(() => isFoldableActive.value && foldableState.value.posture === 'tabletop');
const isPortraitStage = computed(() => stageViewportHeight.value > stageViewportWidth.value);
// 折叠屏竖屏外屏合盖态：机身顺应书本折叠转轴逆时针旋转 90° 竖向满屏展示（转轴在左侧脊柱、卡扣在右侧开口边）
const isOuterCoverVertical = computed(
  () => isFoldableOuter.value && isFolded.value && isPortraitStage.value
);
const isOuterCoverCompactFit = computed(() => isFoldableOuter.value && isFolded.value);
// 合盖后实际可见外壳的纵向跨度（顶部铰链耳 ~5px 至底部卡扣舌片 +14px）与几何中心 Y
const foldedCoverVisibleHeight = computed(() => lidBaseHeight.value + 44);
const foldedCoverCenterY = computed(() => lidBaseHeight.value + 24.5);
const foldableStatusLabel = computed(() => {
  const st = foldableState.value;
  if (!st.isFoldable) return '未检测到折叠屏';
  const name = st.deviceName || '折叠屏';
  if (st.posture === 'outer') return `${name} · 外屏合盖`;
  if (st.posture === 'tabletop') return `${name} · 折痕上下屏`;
  if (st.posture === 'inner') return `${name} · 内屏上下屏`;
  return name;
});
const outerCoverHintText = computed(() =>
  isFoldableOuter.value ? '展开内屏进入上下屏 · 点击可开盖' : '点击翻开机身'
);

const zoomSizerStyle = computed(() => {
  if (isOuterCoverVertical.value) {
    return {
      width: `${Math.round(foldedCoverVisibleHeight.value * currentZoom.value)}px`,
      height: `${Math.round(deviceBaseWidth.value * currentZoom.value)}px`,
    };
  }
  if (isOuterCoverCompactFit.value) {
    return {
      width: `${Math.round(deviceBaseWidth.value * currentZoom.value)}px`,
      height: `${Math.round(foldedCoverVisibleHeight.value * currentZoom.value)}px`,
    };
  }
  return {
    width: `${Math.round(deviceBaseWidth.value * currentZoom.value)}px`,
    height: `${Math.round(deviceBaseHeight.value * currentZoom.value)}px`,
    transform: stageVerticalOffsetPx.value !== 0 ? `translateY(${stageVerticalOffsetPx.value}px)` : undefined,
  };
});

const zoomTransformStyle = computed(() => {
  if (isOuterCoverVertical.value) {
    return {
      left: '50%',
      top: '50%',
      transformOrigin: '0 0',
      transform: `rotate(-90deg) scale(${currentZoom.value}) translate(${(-deviceBaseWidth.value * 0.5).toFixed(1)}px, ${(-foldedCoverCenterY.value).toFixed(1)}px)`,
    };
  }
  if (isOuterCoverCompactFit.value) {
    return {
      left: '50%',
      top: '50%',
      transformOrigin: '0 0',
      transform: `scale(${currentZoom.value}) translate(${(-deviceBaseWidth.value * 0.5).toFixed(1)}px, ${(-foldedCoverCenterY.value).toFixed(1)}px)`,
    };
  }
  return {
    transform: `scale(${currentZoom.value})`,
  };
});

// 精确三次贝塞尔缓动求值（牛顿迭代），提供自然有阻尼感的机械翻盖手感
function evalCubicBezier(t: number, x1: number, y1: number, x2: number, y2: number): number {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  const cx = 3 * x1;
  const bx = 3 * (x2 - x1) - cx;
  const ax = 1 - cx - bx;
  const cy = 3 * y1;
  const by = 3 * (y2 - y1) - cy;
  const ay = 1 - cy - by;

  let u = t;
  for (let i = 0; i < 6; i++) {
    const x = ((ax * u + bx) * u + cx) * u - t;
    const dx = (3 * ax * u + 2 * bx) * u + cx;
    if (Math.abs(x) < 1e-5 || Math.abs(dx) < 1e-6) break;
    u = Math.min(1, Math.max(0, u - x / dx));
  }
  return ((ay * u + by) * u + cy) * u;
}

// 计算进度 p ∈ [0, 1] 对应的全部 3D 翻盖几何与光影参数
function computeFoldState(p: number) {
  const clamped = Math.min(1, Math.max(0, p));
  const angle = -180 * clamped;
  const shiftY = -(lidBaseHeight.value * 0.5) * clamped;
  const lidShade = Math.min(0.54, clamped * 1.12);
  const deckShadowOpacity = Math.min(1, Math.max(0, (clamped - 0.04) / 0.88));
  const deckShadowScale = Math.min(1, 0.12 + clamped * 0.96);
  const backPhase = Math.min(1, Math.max(0, (clamped - 0.48) / 0.52));
  const sheenX = -56 + backPhase * 96;
  const sheenPeak = Math.sin(backPhase * Math.PI);
  const sheenOpacity = backPhase <= 0 ? 0 : Math.min(0.75, 0.28 * backPhase + 0.48 * sheenPeak);
  const hingeFoldT = Math.min(1, Math.max(0, (clamped - 0.56) / 0.36));

  return {
    clamped,
    angle,
    shiftY,
    lidShade,
    deckShadowOpacity,
    deckShadowScale,
    sheenX,
    sheenOpacity,
    hingeFoldT,
  };
}

// 将静态折叠进度 p 写入 CSS 自定义变量（用于初始态、动画收尾与尺寸变化同步）
function applyFoldFrame(p: number) {
  const st = computeFoldState(p);
  foldProgress = st.clamped;
  const el = stage3dRef.value;
  if (!el) return;

  el.style.setProperty('--fold-angle', `${st.angle.toFixed(3)}deg`);
  el.style.setProperty('--fold-shift-y', `${st.shiftY.toFixed(2)}px`);
  el.style.setProperty('--lid-shade', st.lidShade.toFixed(3));
  el.style.setProperty('--deck-shadow-opacity', st.deckShadowOpacity.toFixed(3));
  el.style.setProperty('--deck-shadow-scale', st.deckShadowScale.toFixed(3));
  el.style.setProperty('--cover-sheen-x', `${st.sheenX.toFixed(2)}%`);
  el.style.setProperty('--cover-sheen-opacity', st.sheenOpacity.toFixed(3));
  el.style.setProperty('--hinge-fold-t', st.hingeFoldT.toFixed(3));
}

function cancelActiveFoldAnimations(captureCurrentProgress = false) {
  if (captureCurrentProgress && activeFoldAnimations.length > 0) {
    const primary = activeFoldAnimations[0];
    const currentTime = typeof primary?.currentTime === 'number' ? primary.currentTime : 0;
    const rawT = Math.min(1, Math.max(0, currentTime / Math.max(1, foldAnimDuration)));
    const easedT = foldAnimIsClosing
      ? evalCubicBezier(rawT, 0.42, 0.02, 0.22, 1.0)
      : evalCubicBezier(rawT, 0.34, 0.02, 0.22, 1.0);
    foldProgress = foldAnimStartProgress + (foldAnimTargetProgress - foldAnimStartProgress) * easedT;
  }
  for (const anim of activeFoldAnimations) {
    anim.onfinish = null;
    anim.cancel();
  }
  activeFoldAnimations = [];
}

// 启动 GPU 合成层多关键帧 3D 翻盖 / 合盖动画（完全在合成线程顺滑播放，支持中途无缝反向）
function animateFoldTo(targetProgress: number) {
  cancelActiveFoldAnimations(true);

  const startProgress = foldProgress;
  const delta = targetProgress - startProgress;
  if (Math.abs(delta) < 0.001) {
    applyFoldFrame(targetProgress);
    isAnimatingFold.value = false;
    return;
  }

  const flipperEl = lidFlipperRef.value;
  const clamshellEl = clamshellRef.value;
  if (!flipperEl || !clamshellEl || typeof flipperEl.animate !== 'function') {
    applyFoldFrame(targetProgress);
    isAnimatingFold.value = false;
    return;
  }

  const isClosing = delta > 0;
  const fullDuration = isClosing ? FOLD_CLOSE_DURATION_MS : FOLD_OPEN_DURATION_MS;
  const duration = Math.max(260, Math.round(fullDuration * Math.abs(delta)));

  foldAnimStartProgress = startProgress;
  foldAnimTargetProgress = targetProgress;
  foldAnimIsClosing = isClosing;
  foldAnimDuration = duration;
  isAnimatingFold.value = true;

  // 采样 20 个显式中间关键帧，彻底消除 0°→-180° 矩阵插值歧义，确保 GPU 合成线程流畅划过 -90° 立体视角
  const STEPS = 20;
  const lidFrames: Keyframe[] = [];
  const clamshellFrames: Keyframe[] = [];
  const lidShadeFrames: Keyframe[] = [];
  const deckShadowFrames: Keyframe[] = [];
  const sheenFrames: Keyframe[] = [];
  const hingeFadeFrames: Keyframe[] = [];
  const hingeEarFrames: Keyframe[] = [];

  for (let i = 0; i <= STEPS; i++) {
    const rawT = i / STEPS;
    const easedT = isClosing
      ? evalCubicBezier(rawT, 0.42, 0.02, 0.22, 1.0)
      : evalCubicBezier(rawT, 0.34, 0.02, 0.22, 1.0);
    const st = computeFoldState(startProgress + delta * easedT);

    lidFrames.push({ offset: rawT, transform: `rotateX(${st.angle.toFixed(3)}deg)` });
    clamshellFrames.push({ offset: rawT, transform: `translate3d(0, ${st.shiftY.toFixed(2)}px, 0)` });
    lidShadeFrames.push({ offset: rawT, opacity: st.lidShade });
    deckShadowFrames.push({
      offset: rawT,
      opacity: st.deckShadowOpacity,
      transform: `scaleY(${st.deckShadowScale.toFixed(3)})`,
    });
    sheenFrames.push({
      offset: rawT,
      opacity: st.sheenOpacity,
      transform: `translate3d(${st.sheenX.toFixed(2)}%, 0, 0)`,
    });
    hingeFadeFrames.push({ offset: rawT, opacity: 1 - st.hingeFoldT });
    hingeEarFrames.push({ offset: rawT, transform: `translateY(${(5 * st.hingeFoldT).toFixed(2)}px)` });
  }

  const timing: KeyframeAnimationOptions = {
    duration,
    easing: 'linear',
    fill: 'forwards',
  };

  const anims: Animation[] = [];
  const primaryAnim = flipperEl.animate(lidFrames, timing);
  anims.push(primaryAnim);
  anims.push(clamshellEl.animate(clamshellFrames, timing));

  if (lidShadeRef.value) {
    anims.push(lidShadeRef.value.animate(lidShadeFrames, timing));
  }
  if (deckShadowRef.value) {
    anims.push(deckShadowRef.value.animate(deckShadowFrames, timing));
  }
  const coverSheenEl = stage3dRef.value?.querySelector<HTMLElement>('.cover-sheen');
  if (coverSheenEl) {
    anims.push(coverSheenEl.animate(sheenFrames, timing));
  }
  if (hingeSpineRef.value) {
    anims.push(hingeSpineRef.value.animate(hingeFadeFrames, timing));
  }
  if (hingeBridgeRef.value) {
    anims.push(hingeBridgeRef.value.animate(hingeFadeFrames, timing));
  }
  if (hingeEarLeftRef.value) {
    anims.push(hingeEarLeftRef.value.animate(hingeEarFrames, timing));
  }
  if (hingeEarRightRef.value) {
    anims.push(hingeEarRightRef.value.animate(hingeEarFrames, timing));
  }

  activeFoldAnimations = anims;

  primaryAnim.onfinish = () => {
    if (activeFoldAnimations !== anims) return;
    applyFoldFrame(targetProgress);
    for (const anim of anims) {
      anim.onfinish = null;
      anim.cancel();
    }
    activeFoldAnimations = [];
    isAnimatingFold.value = false;
  };
}

// 切换文曲星机身合盖 / 开盖状态
function setFolded(nextFolded: boolean) {
  if (isFolded.value === nextFolded && !isAnimatingFold.value) return;
  measureDeviceBaseSize();
  isFolded.value = nextFolded;
  animateFoldTo(nextFolded ? 1 : 0);
  if (isFoldableOuter.value && (isFitMode.value || autoFitEnabled.value)) {
    nextTick(() => fitToScreen());
  }
}

function toggleFold() {
  setFolded(!isFolded.value);
}

// 切换侧边栏状态
function toggleSidebar() {
  isSidebarOpen.value = !isSidebarOpen.value;
}

// 关闭侧边栏（仅移动端遮罩点击或关闭按钮）
function closeSidebar() {
  isSidebarOpen.value = false;
}

// 点击顶部 ROM 标识快捷打开侧边栏并展开 ROM 切换分组
function openRomPanel() {
  isSidebarOpen.value = true;
  openGroups.rom = true;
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
  if (lidFlipperRef.value && lidFlipperRef.value.offsetHeight > 0) {
    lidBaseHeight.value = lidFlipperRef.value.offsetHeight;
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

// 同步折叠屏内外屏与折痕姿态，自动联动文曲星合盖/开盖与上下屏对齐
function syncFoldablePosture(animate: boolean) {
  const nextState = detectFoldableState(foldableOverride.value);
  foldableState.value = nextState;

  const effectivePosture: FoldablePosture =
    nextState.isFoldable && (foldableAutoAdapt.value || foldableOverride.value !== 'auto')
      ? nextState.posture
      : 'none';

  if (effectivePosture !== lastAppliedFoldablePosture) {
    lastAppliedFoldablePosture = effectivePosture;

    if (effectivePosture === 'outer') {
      if (animate) {
        setFolded(true);
      } else {
        cancelActiveFoldAnimations(false);
        isFolded.value = true;
        isAnimatingFold.value = false;
        applyFoldFrame(1);
      }
    } else if (effectivePosture === 'inner' || effectivePosture === 'tabletop') {
      if (animate) {
        setFolded(false);
      } else {
        cancelActiveFoldAnimations(false);
        isFolded.value = false;
        isAnimatingFold.value = false;
        applyFoldFrame(0);
      }
    }
  }

  if (isFitMode.value || autoFitEnabled.value) {
    fitToScreen();
  }
}

function setFoldableOverride(mode: FoldableOverrideMode) {
  foldableOverride.value = mode;
  syncFoldablePosture(true);
}

function handleFoldableAutoChange(event: Event) {
  const target = event.target as HTMLInputElement;
  foldableAutoAdapt.value = target.checked;
  if (!target.checked && foldableOverride.value === 'auto') {
    lastAppliedFoldablePosture = 'none';
    stageVerticalOffsetPx.value = 0;
  }
  syncFoldablePosture(true);
}

// 适应右侧舞台区域缩放（在折叠屏外屏合盖态自动 90° 竖向满屏；物理上下分屏模式下自动将转轴对齐至屏幕折痕）
function fitToScreen() {
  if (!stageViewportRef.value || !deviceRef.value) return;
  measureDeviceBaseSize();

  const vpW = stageViewportRef.value.clientWidth;
  const vpH = stageViewportRef.value.clientHeight;
  stageViewportWidth.value = vpW;
  stageViewportHeight.value = vpH;

  if (isOuterCoverCompactFit.value) {
    stageVerticalOffsetPx.value = 0;
    const isPortrait = vpH > vpW;
    const padX = isPortrait ? 24 : 28;
    const padY = isPortrait ? 78 : 74;
    const availableWidth = Math.max(180, vpW - padX);
    const availableHeight = Math.max(200, vpH - padY);

    const visualBaseW = isPortrait ? foldedCoverVisibleHeight.value : deviceBaseWidth.value;
    const visualBaseH = isPortrait ? deviceBaseWidth.value : foldedCoverVisibleHeight.value;
    const fitZoom = Math.min(availableWidth / visualBaseW, availableHeight / visualBaseH, 1.15);
    applyZoom(fitZoom);
    return;
  }

  const padX = isDesktop.value ? 32 : (isFoldableInner.value ? 6 : 8);
  const padY = isDesktop.value ? 24 : (isFoldableInner.value ? 6 : 10);
  const availableWidth = Math.max(240, vpW - padX);
  const availableHeight = Math.max(200, vpH - padY);

  const split = foldableState.value.split;
  if (isFoldableTabletop.value && !isFolded.value && split?.orientation === 'vertical') {
    const viewportRect = stageViewportRef.value.getBoundingClientRect();
    const creaseCenterLocalY = split.creaseTop + split.creaseHeight * 0.5 - viewportRect.top;
    const hingeHeight = 30;
    const lidH = lidBaseHeight.value;
    const hingeCenterBaseY = lidH + hingeHeight * 0.5;
    const deckH = Math.max(240, deviceBaseHeight.value - lidH - hingeHeight);

    const aboveCrease = Math.max(120, creaseCenterLocalY - split.creaseHeight * 0.5 - 6);
    const belowCrease = Math.max(120, viewportRect.height - (creaseCenterLocalY + split.creaseHeight * 0.5) - 6);

    const widthScale = availableWidth / deviceBaseWidth.value;
    const topScale = aboveCrease / (lidH + hingeHeight * 0.5);
    const bottomScale = belowCrease / (deckH + hingeHeight * 0.5);
    const fitZoom = Math.min(widthScale, topScale, bottomScale, 1.15);
    applyZoom(fitZoom);

    const scaledDeviceH = deviceBaseHeight.value * currentZoom.value;
    const defaultTop = (viewportRect.height - scaledDeviceH) * 0.5;
    const defaultHingeY = defaultTop + hingeCenterBaseY * currentZoom.value;
    const maxShift = Math.max(0, (viewportRect.height - scaledDeviceH) * 0.5);
    const rawOffset = creaseCenterLocalY - defaultHingeY;
    stageVerticalOffsetPx.value = Math.round(Math.max(-maxShift, Math.min(maxShift, rawOffset)));
    return;
  }

  stageVerticalOffsetPx.value = 0;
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
  syncFoldablePosture(true);
}

function writeFilesToVfs(FS: any, files: Array<{ path: string; data: Uint8Array }>) {
  for (const file of files) {
    const lastSlashIndex = file.path.lastIndexOf('/');
    const dirPath = lastSlashIndex > 0 ? file.path.substring(0, lastSlashIndex) : '.';
    FS.mkdirTree(dirPath);
    FS.writeFile(file.path, file.data);
    console.log(`VFS: Wrote ${file.path}`);
  }
}

function resetLoadState() {
  loadState.active = false;
  loadState.phase = 'ready';
  loadState.title = '';
  loadState.detail = '';
  loadState.percent = 100;
  loadState.speedBytesPerSec = 0;
  loadState.currentFile = '';
  loadState.error = '';
  loadState.canCancel = false;
}

function openLocalRomUploader() {
  isSidebarOpen.value = true;
  openGroups.rom = true;
}

function cancelActiveDownload() {
  if (activeDownloadController) {
    activeDownloadController.abort();
    activeDownloadController = null;
  }
  if (hasBootedMain.value) {
    currentRom.value = activeRomKey.value;
    resetLoadState();
    romStatusText.value = '已取消下载，可改用本地上传 ROM';
  } else {
    loadState.phase = 'error';
    loadState.title = '已取消在线下载';
    loadState.detail = '请点击下方重试，或直接从左侧上传本地 ROM 文件';
    loadState.error = '已取消在线下载';
    loadState.canCancel = false;
  }
  showSpinner.value = false;
  statusText.value = '';
}

async function ensureResourcesLoaded(signal?: AbortSignal) {
  if (resourcesReady.value || !wasmInstance.value) return;

  loadState.active = true;
  loadState.phase = 'downloading';
  loadState.title = '正在加载 LCD 界面资源...';
  loadState.detail = '仅首次启动加载';
  loadState.error = '';

  const loaded = await downloadAssetsWithProgress(resourceFiles, {
    signal,
    onProgress: (snap) => {
      loadState.phase = snap.phase;
      loadState.percent = snap.percent;
      loadState.loadedBytes = snap.loadedBytes;
      loadState.totalBytes = snap.totalBytes;
      loadState.speedBytesPerSec = snap.speedBytesPerSec;
      loadState.currentFile = snap.currentFile;
      statusText.value = `加载资源 ${snap.percent}%`;
    },
  });

  writeFilesToVfs(wasmInstance.value.FS, loaded);
  resourcesReady.value = true;
}

interface RomDescriptor {
  model: PersistedRomModel;
  romPath: string;
  vfsPrefix: string;
  hasNand: boolean;
  hasPage12: boolean;
}

function parseRomDescriptor(romKey: string): RomDescriptor {
  const args = romConfigs[romKey]?.args || [];
  let model: PersistedRomModel = 'nc2000';
  let romPath = `roms/${romKey}`;
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--nc2000') model = 'nc2000';
    else if (arg === '--nc3000') model = 'nc3000';
    else if (arg === '--tc1000') model = 'tc1000';
    else if (arg === '--nc1020') model = 'nc1020';
    else if (arg === '--nc1020tw') model = 'nc1020tw';
    else if (arg === '--pc1000') model = 'pc1000';
    else if (arg === '--tc800') model = 'tc800';
    else if (arg === '--rom' && i + 1 < args.length) {
      romPath = args[++i] ?? romPath;
    }
  }
  const vfsPrefix = romPath.startsWith('/') ? romPath : `/${romPath}`;
  return {
    model,
    romPath,
    vfsPrefix,
    hasNand: model === 'nc2000' || model === 'nc3000' || model === 'tc1000' || model === 'tc800',
    hasPage12: model === 'tc800',
  };
}

function setSaveFeedback(msg: string, type: 'info' | 'success' | 'error' = 'info', autoClearMs = 4500) {
  saveStatusMessage.value = msg;
  saveStatusType.value = type;
  if (autoClearMs > 0) {
    window.setTimeout(() => {
      if (saveStatusMessage.value === msg) {
        saveStatusMessage.value = '';
      }
    }, autoClearMs);
  }
}

async function refreshSaveSlotsAndStats(romKey = activeRomKey.value) {
  try {
    const [slots, stats] = await Promise.all([
      listSaveSlotsForRom(romKey),
      getStorageUsageStats(),
    ]);
    currentRomSlots.value = slots;
    const totalPersisted = stats.savesBytes + stats.vfsBytes;
    const parts: string[] = [];
    parts.push(`存档 ${stats.savesCount} 个 (${formatBytes(stats.savesBytes)})`);
    parts.push(`VFS 文件 ${stats.vfsFileCount} 个 (${formatBytes(stats.vfsBytes)})`);
    if (stats.quotaBytes && stats.quotaBytes > 0) {
      parts.push(`共 ${formatBytes(totalPersisted)}`);
    }
    storageHint.value = parts.join(' · ');
  } catch (err) {
    console.warn('刷新存档列表或存储统计失败:', err);
  }
}

function hasVfsFile(FS: any, path: string): boolean {
  try {
    const stat = FS.stat(path);
    return FS.isFile(stat.mode);
  } catch {
    return false;
  }
}

function unlinkIfExists(FS: any, path: string) {
  try {
    FS.unlink(path);
  } catch {
    // ignore
  }
}

function hasStateFileInVfs(romKey: string): boolean {
  if (!wasmInstance.value) return false;
  const { vfsPrefix } = parseRomDescriptor(romKey);
  return hasVfsFile(wasmInstance.value.FS, `${vfsPrefix}.state`);
}

/** 记录某个 ROM 的原始干净基准（NOR/NAND0/Page12 + 16KB 块哈希表，不常驻 33~66MB NAND 副本） */
function registerRomBaseMeta(
  romKey: string,
  files: { nor: Uint8Array; nand0?: Uint8Array; page12?: Uint8Array; nand?: Uint8Array }
) {
  const meta: RomBaseFingerprint = {
    nandChunkSize: NAND_DIFF_CHUNK_SIZE,
    baseNor: cloneBytes(files.nor),
    baseNand0: files.nand0 ? cloneBytes(files.nand0) : undefined,
    basePage12: files.page12 ? cloneBytes(files.page12) : undefined,
  };
  if (files.nand) {
    const { hashes, fingerprint } = computeNandBaseHashes(files.nand, NAND_DIFF_CHUNK_SIZE);
    meta.nandTotalSize = files.nand.byteLength;
    meta.nandChunkHashes = hashes;
    meta.nandFingerprint = fingerprint;
  }
  romBaseMetaMap.set(romKey, meta);
}

/** 将一条 SaveSlotRecord 应用到当前已处于原始状态的 VFS ROM 文件上 */
function applySaveRecordToPristineVfs(FS: any, romKey: string, save: SaveSlotRecord): { hasState: boolean } {
  const { vfsPrefix, hasNand, hasPage12 } = parseRomDescriptor(romKey);
  const baseMeta = romBaseMetaMap.get(romKey);

  FS.mkdirTree('/roms');
  FS.writeFile(`${vfsPrefix}.nor`, save.nor);

  if (hasPage12 && save.page12) {
    FS.writeFile(`${vfsPrefix}.page12`, save.page12);
  }

  if (hasNand) {
    if (save.nand0) {
      FS.writeFile(`${vfsPrefix}.nand0`, save.nand0);
    }
    if (save.nandFull) {
      FS.writeFile(`${vfsPrefix}.nand`, save.nandFull);
    } else if (save.nandDiff && save.nandDiff.length > 0) {
      if (
        baseMeta?.nandFingerprint &&
        save.nandBaseFingerprint &&
        baseMeta.nandFingerprint !== save.nandBaseFingerprint
      ) {
        console.warn(
          `[Save] NAND 基准指纹不匹配 (${romKey})，跳过 NAND 增量补丁以避免损坏文件系统`
        );
      } else if (hasVfsFile(FS, `${vfsPrefix}.nand`)) {
        const currentNand = cloneBytes(FS.readFile(`${vfsPrefix}.nand`) as Uint8Array);
        applyNandSparseDiff(currentNand, save.nandDiff, save.nandChunkSize || NAND_DIFF_CHUNK_SIZE);
        FS.writeFile(`${vfsPrefix}.nand`, currentNand);
      }
    }
  }

  if (save.hasState && save.state && save.state.byteLength > 0) {
    FS.writeFile(`${vfsPrefix}.state`, save.state);
    return { hasState: true };
  }
  unlinkIfExists(FS, `${vfsPrefix}.state`);
  return { hasState: false };
}

/** 将指定 ROM 的 VFS 文件恢复为原始干净基准（用于切换存档槽或恢复出厂） */
async function restorePristineRomToVfs(romKey: string): Promise<void> {
  if (!wasmInstance.value) return;
  const FS = wasmInstance.value.FS;
  const romConfig = romConfigs[romKey];
  if (!romConfig) throw new Error('未找到对应的 ROM 配置');

  const { vfsPrefix, hasNand, hasPage12 } = parseRomDescriptor(romKey);
  const baseMeta = romBaseMetaMap.get(romKey);

  FS.mkdirTree('/roms');
  if (baseMeta?.baseNor) {
    FS.writeFile(`${vfsPrefix}.nor`, baseMeta.baseNor);
  }
  if (hasNand && baseMeta?.baseNand0) {
    FS.writeFile(`${vfsPrefix}.nand0`, baseMeta.baseNand0);
  }
  if (hasPage12 && baseMeta?.basePage12) {
    FS.writeFile(`${vfsPrefix}.page12`, baseMeta.basePage12);
  }

  if (hasNand) {
    if (romConfig.isCustom) {
      const custom = await getCustomRom(romKey);
      if (custom?.nand) {
        FS.writeFile(`${vfsPrefix}.nand`, custom.nand);
        if (custom.nand0) FS.writeFile(`${vfsPrefix}.nand0`, custom.nand0);
        if (custom.page12) FS.writeFile(`${vfsPrefix}.page12`, custom.page12);
        FS.writeFile(`${vfsPrefix}.nor`, custom.nor);
      }
    } else {
      const restoreSpecs = romConfig.files.filter(
        (f) => f.vfsPath.endsWith('.nand') || (hasPage12 && !baseMeta?.basePage12 && f.vfsPath.endsWith('.page12'))
      );
      if (restoreSpecs.length > 0 && restoreSpecs.every((s) => Boolean(s.url))) {
        const loaded = await downloadAssetsWithProgress(restoreSpecs);
        writeFilesToVfs(FS, loaded);
      }
    }
  }

  unlinkIfExists(FS, `${vfsPrefix}.state`);
}

/** 首次将某个 ROM 载入 VFS 后，若 IndexedDB 存在自动存档则立即合并还原 */
async function hydrateAutoSaveIntoVfs(romKey: string): Promise<{ restored: boolean; hasState: boolean }> {
  if (!wasmInstance.value) return { restored: false, hasState: false };
  try {
    const autoSave = await getSaveSlot(getAutoSaveId(romKey));
    if (!autoSave) {
      return { restored: false, hasState: false };
    }
    const { hasState } = applySaveRecordToPristineVfs(wasmInstance.value.FS, romKey, autoSave);
    console.log(`[Save] 已从 IndexedDB 恢复 ${romKey} 存档 (hasState=${hasState})`);
    return { restored: true, hasState };
  } catch (err) {
    console.warn(`恢复 ${romKey} 存档失败:`, err);
    return { restored: false, hasState: false };
  }
}

/** 从当前 VFS 读取 .nor/.nand0/.nand/.state 并构造稀疏增量 SaveSlotRecord 写入 IndexedDB */
async function persistVfsSnapshotToDb(options: {
  romKey: string;
  slotId: string;
  name: string;
  kind: SaveSlotKind;
  includeState: boolean;
}): Promise<SaveSlotRecord> {
  if (!wasmInstance.value) {
    throw new Error('WASM 实例未初始化');
  }
  const FS = wasmInstance.value.FS;
  const { romKey, slotId, name, kind, includeState } = options;
  const { vfsPrefix, hasNand, hasPage12 } = parseRomDescriptor(romKey);

  if (!hasVfsFile(FS, `${vfsPrefix}.nor`)) {
    throw new Error('未找到当前 ROM 的 NOR 闪存文件');
  }

  const nor = cloneBytes(FS.readFile(`${vfsPrefix}.nor`) as Uint8Array);
  let nand0: Uint8Array | undefined;
  let page12: Uint8Array | undefined;
  let nandDiff: SaveSlotRecord['nandDiff'];
  let nandTotalSize: number | undefined;
  let nandChunkSize: number | undefined;
  let nandBaseFingerprint: string | undefined;
  let nandFull: Uint8Array | undefined;

  if (hasPage12 && hasVfsFile(FS, `${vfsPrefix}.page12`)) {
    page12 = cloneBytes(FS.readFile(`${vfsPrefix}.page12`) as Uint8Array);
  }

  if (hasNand) {
    if (hasVfsFile(FS, `${vfsPrefix}.nand0`)) {
      nand0 = cloneBytes(FS.readFile(`${vfsPrefix}.nand0`) as Uint8Array);
    }
    if (hasVfsFile(FS, `${vfsPrefix}.nand`)) {
      const nandView = FS.readFile(`${vfsPrefix}.nand`) as Uint8Array;
      const baseMeta = romBaseMetaMap.get(romKey);
      if (baseMeta?.nandChunkHashes && baseMeta.nandFingerprint) {
        const patches = computeNandSparseDiff(nandView, baseMeta.nandChunkHashes, baseMeta.nandChunkSize);
        const diffBytes = patches.reduce((sum, p) => sum + p.data.byteLength, 0);
        if (diffBytes > nandView.byteLength * 0.85) {
          nandFull = cloneBytes(nandView);
        } else {
          nandDiff = patches;
          nandTotalSize = nandView.byteLength;
          nandChunkSize = baseMeta.nandChunkSize;
          nandBaseFingerprint = baseMeta.nandFingerprint;
        }
      } else {
        nandFull = cloneBytes(nandView);
      }
    }
  }

  let state: Uint8Array | undefined;
  if (includeState && hasVfsFile(FS, `${vfsPrefix}.state`)) {
    state = cloneBytes(FS.readFile(`${vfsPrefix}.state`) as Uint8Array);
  } else if (!includeState && slotId === getAutoSaveId(romKey)) {
    // 仅保存闪存时移除旧的 .state，避免后续误读与新闪存不匹配的陈旧 RAM 状态
    unlinkIfExists(FS, `${vfsPrefix}.state`);
  }

  const baseRecord: Omit<SaveSlotRecord, 'storedBytes'> = {
    id: slotId,
    romKey,
    name,
    kind,
    hasState: Boolean(includeState && state && state.byteLength > 0),
    updatedAt: Date.now(),
    nor,
    nand0,
    page12,
    nandDiff,
    nandTotalSize,
    nandChunkSize,
    nandBaseFingerprint,
    nandFull,
    state,
  };

  const record: SaveSlotRecord = {
    ...baseRecord,
    storedBytes: calculateSaveRecordBytes(baseRecord),
  };

  await putSaveSlot(record);
  return record;
}

/** 发送 C++ save_all / save_flash 命令并等待写盘完成，再持久化到 IndexedDB */
async function captureAndPersistSave(options: {
  slotId: string;
  name: string;
  kind: SaveSlotKind;
  includeState: boolean;
  silent?: boolean;
}): Promise<SaveSlotRecord | null> {
  if (!wasmInstance.value || !hasBootedMain.value) return null;
  if (isSaveBusy.value || isTransferBusy.value || loadState.active) return null;

  const romKey = activeRomKey.value;
  isSaveBusy.value = true;
  programmaticSavePending = true;

  try {
    const cmd = options.includeState ? 'save_all' : 'save_flash';
    const donePromise = new Promise<void>((resolve, reject) => {
      let settled = false;
      const timer = window.setTimeout(() => {
        if (!settled) {
          settled = true;
          unsub();
          reject(new Error(`等待模拟器执行 ${cmd} 超时`));
        }
      }, 4500);

      const unsub = onOutput((line) => {
        if (settled) return;
        const matched = options.includeState
          ? /state saved to file .+!!/i.test(line)
          : /flash saved to file!!/i.test(line);
        if (matched) {
          settled = true;
          window.clearTimeout(timer);
          unsub();
          resolve();
        }
      });
    });

    const sent = executeWqxCommand(cmd, false, Boolean(options.silent));
    if (!sent) {
      throw new Error('发送保存指令失败');
    }

    await donePromise;

    const record = await persistVfsSnapshotToDb({
      romKey,
      slotId: options.slotId,
      name: options.name,
      kind: options.kind,
      includeState: options.includeState,
    });

    await refreshSaveSlotsAndStats(romKey);
    fileManagerRef.value?.refreshCurrentDirectory();

    if (!options.silent) {
      const modeText = record.hasState ? '即时存档' : '闪存';
      setSaveFeedback(
        `已保存${modeText}「${record.name}」(${formatBytes(record.storedBytes)})`,
        'success'
      );
    }
    return record;
  } catch (err) {
    console.error('保存存档失败:', err);
    if (!options.silent) {
      setSaveFeedback(`保存失败: ${(err as Error).message}`, 'error', 6000);
    }
    return null;
  } finally {
    programmaticSavePending = false;
    isSaveBusy.value = false;
  }
}

async function handleQuickSaveAll() {
  await captureAndPersistSave({
    slotId: getAutoSaveId(activeRomKey.value),
    name: '自动存档',
    kind: 'auto',
    includeState: true,
  });
}

async function handleQuickSaveFlash() {
  await captureAndPersistSave({
    slotId: getAutoSaveId(activeRomKey.value),
    name: '自动闪存',
    kind: 'auto',
    includeState: false,
  });
}

async function handleCreateNamedSlot(name: string) {
  const romKey = activeRomKey.value;
  await captureAndPersistSave({
    slotId: `slot:${romKey}:${Date.now()}`,
    name,
    kind: 'manual',
    includeState: true,
  });
}

async function handleOverwriteSlot(slotId: string) {
  const existing = currentRomSlots.value.find((s) => s.id === slotId);
  if (!existing) return;
  await captureAndPersistSave({
    slotId: existing.id,
    name: existing.name,
    kind: existing.kind,
    includeState: true,
  });
}

async function handleLoadSlot(slotId: string) {
  if (!wasmInstance.value || !hasBootedMain.value || isSaveBusy.value) return;
  const romKey = activeRomKey.value;
  isSaveBusy.value = true;
  setSaveFeedback('正在还原存档数据...', 'info', 0);

  try {
    const record = await getSaveSlot(slotId);
    if (!record) {
      throw new Error('找不到该存档数据');
    }

    await restorePristineRomToVfs(romKey);
    const { hasState } = applySaveRecordToPristineVfs(wasmInstance.value.FS, romKey, record);

    // 同步更新自动存档指向当前读取的快照，避免刷新后又回到旧进度
    if (record.id !== getAutoSaveId(romKey)) {
      const clonedAuto: SaveSlotRecord = {
        ...record,
        id: getAutoSaveId(romKey),
        name: '自动存档',
        kind: 'auto',
        updatedAt: Date.now(),
      };
      await putSaveSlot(clonedAuto);
    }

    const cmd = hasState ? 'reload_state' : 'reload';
    executeWqxCommand(cmd, false);
    await refreshSaveSlotsAndStats(romKey);
    fileManagerRef.value?.refreshCurrentDirectory();
    setSaveFeedback(
      hasState ? `已读取即时存档「${record.name}」` : `已加载闪存「${record.name}」并重启`,
      'success'
    );
  } catch (err) {
    console.error('读取存档失败:', err);
    setSaveFeedback(`读档失败: ${(err as Error).message}`, 'error', 6000);
  } finally {
    isSaveBusy.value = false;
  }
}

async function handleQuickLoadLatest() {
  const autoSlot = currentRomSlots.value.find((s) => s.kind === 'auto') || currentRomSlots.value[0];
  if (!autoSlot) {
    setSaveFeedback('当前机型暂无可读取的存档', 'error');
    return;
  }
  await handleLoadSlot(autoSlot.id);
}

function handleColdReload() {
  if (!wasmInstance.value || !hasBootedMain.value) return;
  executeWqxCommand('reload', false);
  setSaveFeedback('已执行冷重启（保留已保存的闪存文件，忽略 RAM 状态）', 'info');
}

async function handleExportSlot(slotId: string) {
  try {
    const record = await getSaveSlot(slotId);
    if (!record) {
      setSaveFeedback('未找到要导出的存档', 'error');
      return;
    }
    const bytes = serializeSaveSlot(record);
    const blob = new Blob([bytes.buffer as ArrayBuffer], { type: 'application/octet-stream' });
    const url = URL.createObjectURL(blob);
    const safeName = `${record.romKey}_${record.name}`.replace(/[\\/:*?"<>|\s]+/g, '_');
    const a = document.createElement('a');
    a.href = url;
    a.download = `${safeName}.wqxsave`;
    document.body.appendChild(a);
    a.click();
    setTimeout(() => {
      document.body.removeChild(a);
      URL.revokeObjectURL(url);
    }, 150);
    setSaveFeedback(`已导出存档: ${safeName}.wqxsave (${formatBytes(bytes.byteLength)})`, 'success');
  } catch (err) {
    console.error('导出存档失败:', err);
    setSaveFeedback(`导出失败: ${(err as Error).message}`, 'error');
  }
}

async function handleDeleteSlot(slotId: string) {
  try {
    await deleteSaveSlot(slotId);
    if (slotId === getAutoSaveId(activeRomKey.value) && wasmInstance.value) {
      const { vfsPrefix } = parseRomDescriptor(activeRomKey.value);
      unlinkIfExists(wasmInstance.value.FS, `${vfsPrefix}.state`);
    }
    await refreshSaveSlotsAndStats(activeRomKey.value);
    setSaveFeedback('存档已删除', 'info');
  } catch (err) {
    console.error('删除存档失败:', err);
    setSaveFeedback(`删除失败: ${(err as Error).message}`, 'error');
  }
}

async function handleImportSlotFile(file: File) {
  try {
    const buf = new Uint8Array(await file.arrayBuffer());
    const record = deserializeSaveSlot(buf, activeRomKey.value);
    await putSaveSlot(record);
    await refreshSaveSlotsAndStats(activeRomKey.value);
    setSaveFeedback(`已导入存档「${record.name}」，点击「读档」即可载入`, 'success');
  } catch (err) {
    console.error('导入存档失败:', err);
    setSaveFeedback(`导入失败: ${(err as Error).message}`, 'error', 6000);
  }
}

async function handleFactoryReset() {
  if (!wasmInstance.value || !hasBootedMain.value || isSaveBusy.value) return;
  const romKey = activeRomKey.value;
  isSaveBusy.value = true;
  setSaveFeedback('正在恢复原始干净 ROM...', 'info', 0);

  try {
    await deleteSaveSlot(getAutoSaveId(romKey));
    await restorePristineRomToVfs(romKey);
    executeWqxCommand('reload', false);
    await refreshSaveSlotsAndStats(romKey);
    fileManagerRef.value?.refreshCurrentDirectory();
    setSaveFeedback('已恢复出厂 ROM 并冷重启', 'success');
  } catch (err) {
    console.error('恢复出厂失败:', err);
    setSaveFeedback(`恢复失败: ${(err as Error).message}`, 'error', 6000);
  } finally {
    isSaveBusy.value = false;
  }
}

async function handleTransferPutCompleted() {
  if (!autoSaveEnabled.value || !hasBootedMain.value) return;
  // 等待文曲星固件完成文件关闭与复位后自动保存闪存和状态
  window.setTimeout(() => {
    if (!isTransferBusy.value && !isSaveBusy.value && hasBootedMain.value) {
      captureAndPersistSave({
        slotId: getAutoSaveId(activeRomKey.value),
        name: '自动存档',
        kind: 'auto',
        includeState: true,
        silent: true,
      });
    }
  }, 600);
}

/** 当用户在命令行手动执行 save_all / sa / save_flash / sf 时，被动同步到 IndexedDB */
function handlePassiveSaveStdout(line: string) {
  if (programmaticSavePending || !hasBootedMain.value || !wasmInstance.value) return;

  if (/state saved to file .+!!/i.test(line)) {
    if (passiveFlashTimer !== null) {
      window.clearTimeout(passiveFlashTimer);
      passiveFlashTimer = null;
    }
    const romKey = activeRomKey.value;
    persistVfsSnapshotToDb({
      romKey,
      slotId: getAutoSaveId(romKey),
      name: '自动存档',
      kind: 'auto',
      includeState: true,
    })
      .then((rec) => {
        refreshSaveSlotsAndStats(romKey);
        fileManagerRef.value?.refreshCurrentDirectory();
        setSaveFeedback(`命令存档已同步至 IndexedDB (${formatBytes(rec.storedBytes)})`, 'success');
      })
      .catch((err) => console.warn('被动同步 save_all 失败:', err));
    return;
  }

  if (/flash saved to file!!/i.test(line)) {
    if (passiveFlashTimer !== null) {
      window.clearTimeout(passiveFlashTimer);
    }
    const romKey = activeRomKey.value;
    passiveFlashTimer = window.setTimeout(() => {
      passiveFlashTimer = null;
      persistVfsSnapshotToDb({
        romKey,
        slotId: getAutoSaveId(romKey),
        name: '自动闪存',
        kind: 'auto',
        includeState: false,
      })
        .then((rec) => {
          refreshSaveSlotsAndStats(romKey);
          fileManagerRef.value?.refreshCurrentDirectory();
          setSaveFeedback(`闪存改动已同步至 IndexedDB (${formatBytes(rec.storedBytes)})`, 'success');
        })
        .catch((err) => console.warn('被动同步 save_flash 失败:', err));
    }, 80);
  }
}

async function triggerBackgroundAutoSave() {
  if (!autoSaveEnabled.value || !hasBootedMain.value) return;
  if (isSaveBusy.value || isTransferBusy.value || loadState.active) return;
  await captureAndPersistSave({
    slotId: getAutoSaveId(activeRomKey.value),
    name: '自动存档',
    kind: 'auto',
    includeState: true,
    silent: true,
  });
}

function handleVisibilityChange() {
  if (document.visibilityState === 'hidden') {
    triggerBackgroundAutoSave();
  }
}

async function ensureRomLoaded(romKey: string, canCancel: boolean): Promise<boolean> {
  const romConfig = romConfigs[romKey];
  if (!romConfig) {
    throw new Error('未找到对应的 ROM 配置');
  }
  if (loadedRomKeys.has(romKey)) {
    return true;
  }

  // 自定义持久化 ROM：从 IndexedDB 加载
  if (romConfig.isCustom) {
    const custom = await getCustomRom(romKey);
    if (!custom) {
      throw new Error('IndexedDB 中未找到该自定义 ROM 数据，请重新上传');
    }
    const FS = wasmInstance.value.FS;
    const { vfsPrefix } = parseRomDescriptor(romKey);
    FS.mkdirTree('/roms');
    FS.writeFile(`${vfsPrefix}.nor`, custom.nor);
    if (custom.nand) {
      FS.writeFile(`${vfsPrefix}.nand`, custom.nand);
    }
    if (custom.nand0) {
      FS.writeFile(`${vfsPrefix}.nand0`, custom.nand0);
    }
    if (custom.page12) {
      FS.writeFile(`${vfsPrefix}.page12`, custom.page12);
    }
    if (custom.rom) {
      FS.writeFile(`${vfsPrefix}.rom`, custom.rom);
    }
    registerRomBaseMeta(romKey, {
      nor: custom.nor,
      nand0: custom.nand0,
      page12: custom.page12,
      nand: custom.nand,
    });
    await hydrateAutoSaveIntoVfs(romKey);
    loadedRomKeys.add(romKey);
    return true;
  }

  if (romConfig.files.every((f) => !f.url)) {
    loadedRomKeys.add(romKey);
    return true;
  }

  // 取消前一次尚未完成的下载
  if (activeDownloadController) {
    activeDownloadController.abort();
  }
  const controller = new AbortController();
  activeDownloadController = controller;

  loadState.active = true;
  loadState.phase = 'downloading';
  loadState.title = `正在下载 ${romConfig.name}`;
  loadState.detail = `文件大小约 ${romConfig.sizeLabel}，下载完成后自动缓存至本地`;
  loadState.percent = 0;
  loadState.loadedBytes = 0;
  loadState.totalBytes = romConfig.files.reduce((sum, f) => sum + (f.size || 0), 0);
  loadState.speedBytesPerSec = 0;
  loadState.currentFile = '';
  loadState.error = '';
  loadState.canCancel = canCancel;
  showSpinner.value = true;

  try {
    const loadedFiles = await downloadAssetsWithProgress(romConfig.files, {
      signal: controller.signal,
      onProgress: (snap) => {
        loadState.phase = snap.phase;
        loadState.percent = snap.percent;
        loadState.loadedBytes = snap.loadedBytes;
        loadState.totalBytes = snap.totalBytes;
        loadState.speedBytesPerSec = snap.speedBytesPerSec;
        loadState.currentFile = snap.currentFile;
        if (snap.phase === 'decompressing') {
          loadState.title = `正在解压 ${romConfig.name}...`;
          statusText.value = '正在解压 ROM...';
        } else if (snap.phase === 'writing') {
          loadState.title = `正在写入虚拟文件系统...`;
          statusText.value = '正在写入 VFS...';
        } else {
          statusText.value = `下载 ROM ${snap.percent}%`;
        }
      },
    });

    writeFilesToVfs(wasmInstance.value.FS, loadedFiles);

    // 记录原始基准哈希，再尝试从 IndexedDB 恢复该 ROM 的自动存档
    const norFile = loadedFiles.find((f) => f.path.endsWith('.nor'));
    const nand0File = loadedFiles.find((f) => f.path.endsWith('.nand0'));
    const page12File = loadedFiles.find((f) => f.path.endsWith('.page12'));
    const nandFile = loadedFiles.find((f) => f.path.endsWith('.nand'));
    if (norFile) {
      registerRomBaseMeta(romKey, {
        nor: norFile.data,
        nand0: nand0File?.data,
        page12: page12File?.data,
        nand: nandFile?.data,
      });
    }

    await hydrateAutoSaveIntoVfs(romKey);
    loadedRomKeys.add(romKey);
    return true;
  } catch (err) {
    if ((err as Error).name === 'AbortError') {
      return false;
    }
    throw err;
  } finally {
    if (activeDownloadController === controller) {
      activeDownloadController = null;
    }
  }
}

function bootMainWithRom(romKey: string, loadStateFlag = false) {
  if (!wasmInstance.value || hasBootedMain.value) return;
  const instance = wasmInstance.value;
  try {
    pushMessageFunction = instance.cwrap('send_wqx_cmd', null, ['array']);
  } catch (error) {
    console.error('无法获取 send_wqx_cmd 函数:', error);
  }
  wasmLcdBridge = createWasmLcdBridge(instance);
  wasmLcdBridge?.applyConfig(lcdConfig);
  const romConfig = romConfigs[romKey] || { args: [] };
  const launchArgs = loadStateFlag ? [...romConfig.args, '--load-state'] : [...romConfig.args];
  activeRomKey.value = romKey;
  writePref(PREF_LAST_ROM, romKey);
  hasBootedMain.value = true;
  resetLoadState();
  showSpinner.value = false;
  statusText.value = '';
  instance.callMain(launchArgs);
  wasmLcdBridge?.applyConfig(lcdConfig);
  pollSystemBrightness();
  console.log('wqxsim 已启动:', romKey, loadStateFlag ? '(带即时存档)' : '(冷启动)');
  if (loadStateFlag) {
    setSaveFeedback('已自动恢复上次即时存档', 'success');
  }
  refreshSaveSlotsAndStats(romKey);
  fileManagerRef.value?.refreshCurrentDirectory();
  nextTick(() => {
    if (isFitMode.value || autoFitEnabled.value) {
      fitToScreen();
    }
  });
}

// 应用ROM更改（支持切换前自动存档 + 按需下载 + 恢复目标 ROM 存档 + 热切换）
async function applyRomChange() {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM 模块尚未加载完成，请稍后再试';
    return;
  }

  const targetKey = currentRom.value;
  const romConfig = romConfigs[targetKey];
  if (!romConfig) return;

  try {
    // 切换机型前先自动保存当前运行中的 ROM 进度，防止数据丢失
    if (hasBootedMain.value && autoSaveEnabled.value && activeRomKey.value !== targetKey) {
      romStatusText.value = '正在保存当前机型进度...';
      await captureAndPersistSave({
        slotId: getAutoSaveId(activeRomKey.value),
        name: '自动存档',
        kind: 'auto',
        includeState: true,
        silent: true,
      });
    }

    romStatusText.value = loadedRomKeys.has(targetKey)
      ? `正在切换到: ${romConfig.name}...`
      : `正在下载并切换到: ${romConfig.name}（约 ${romConfig.sizeLabel}）...`;

    if (!resourcesReady.value) {
      await ensureResourcesLoaded();
    }

    const ok = await ensureRomLoaded(targetKey, true);
    if (!ok) return;

    const shouldLoadState = autoLoadState.value && hasStateFileInVfs(targetKey);

    if (!hasBootedMain.value) {
      bootMainWithRom(targetKey, shouldLoadState);
    } else {
      await restartWithNewRom(targetKey, shouldLoadState);
      activeRomKey.value = targetKey;
      writePref(PREF_LAST_ROM, targetKey);
      resetLoadState();
      showSpinner.value = false;
      statusText.value = '';
      await refreshSaveSlotsAndStats(targetKey);
      fileManagerRef.value?.refreshCurrentDirectory();
      if (shouldLoadState) {
        setSaveFeedback(`已恢复「${romConfig.name}」的即时存档`, 'success');
      }
    }

    romStatusText.value = `已切换到: ${romConfig.name}`;
  } catch (error) {
    console.error('切换ROM时出错:', error);
    const msg = (error as Error).message;
    romStatusText.value = `切换 ROM 失败: ${msg}`;
    loadState.active = true;
    loadState.phase = 'error';
    loadState.title = 'ROM 下载失败';
    loadState.detail = '网络异常或超时，可点击重试，或从网盘下载后本地上传';
    loadState.error = msg;
    loadState.canCancel = hasBootedMain.value;
    showSpinner.value = false;
    statusText.value = '';
  }
}

// 根据 ROM 启动参数构造模拟器热切换命令（如 "load_nc2000 roms/fc42" 或 "load_state_nc2000 roms/fc42"）
function buildReloadCommand(args: string[], withState = false): string {
  let model = 'nc2000';
  let romPath = '';
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--nc2000') model = 'nc2000';
    else if (arg === '--nc3000') model = 'nc3000';
    else if (arg === '--tc1000') model = 'tc1000';
    else if (arg === '--nc1020') model = 'nc1020';
    else if (arg === '--nc1020tw') model = 'nc1020tw';
    else if (arg === '--pc1000') model = 'pc1000';
    else if (arg === '--tc800') model = 'tc800';
    else if (arg === '--rom' && i + 1 < args.length) {
      romPath = args[++i] ?? '';
    }
  }
  const cmd = withState ? `load_state_${model}` : `load_${model}`;
  return romPath ? `${cmd} ${romPath}` : cmd;
}

// 使用新ROM重新启动（通过模拟器内置热切换命令，避免重入 callMain 破坏 Asyncify 栈）
async function restartWithNewRom(targetKey = currentRom.value, withState = false) {
  if (!wasmInstance.value) {
    throw new Error('WASM 实例未初始化');
  }

  if (!pushMessageFunction) {
    pushMessageFunction = wasmInstance.value.cwrap('send_wqx_cmd', null, ['array']);
  }

  const romConfig = romConfigs[targetKey];
  const reloadCmd = buildReloadCommand(romConfig?.args || [], withState);

  console.log(`使用热切换命令加载新ROM: ${reloadCmd}`);
  pushMessageFunction!(encodeCommandForWqx(reloadCmd));
  console.log('wqxsim 已发送新ROM切换指令。');
}

// 删除已持久化的自定义 ROM
async function handleDeleteCurrentCustomRom() {
  const key = currentRom.value;
  const cfg = romConfigs[key];
  if (!cfg?.isCustom) return;
  if (key === activeRomKey.value) {
    romStatusText.value = '请先切换到其他 ROM 再删除当前自定义 ROM';
    return;
  }
  if (!confirm(`确定删除本地已保存的自定义 ROM「${cfg.name}」及其全部存档吗？`)) {
    return;
  }
  try {
    await deleteCustomRom(key);
    delete romConfigs[key];
    loadedRomKeys.delete(key);
    romBaseMetaMap.delete(key);
    currentRom.value = activeRomKey.value;
    await refreshSaveSlotsAndStats(activeRomKey.value);
    romStatusText.value = `已删除自定义 ROM: ${cfg.name}`;
  } catch (err) {
    romStatusText.value = `删除失败: ${(err as Error).message}`;
  }
}

// 加载自定义上传的 ROM（并持久化到 IndexedDB，刷新后无需重传）
async function handleCustomRomLoad(payload: CustomRomPayload) {
  if (!wasmInstance.value) {
    romStatusText.value = 'WASM 模块尚未加载完成，请稍后再试';
    return;
  }

  try {
    // 若当前正在慢速下载在线 ROM，先中断它，立刻切换为本地上传的 ROM
    if (activeDownloadController) {
      activeDownloadController.abort();
      activeDownloadController = null;
    }

    let resolvedModel: PersistedRomModel = payload.model;
    let resolvedName = payload.name;
    let norBytes: Uint8Array;
    let nandBytes: Uint8Array | undefined;
    let nand0Bytes: Uint8Array | undefined;
    let page12Bytes: Uint8Array | undefined;
    let romBytes: Uint8Array | undefined;

    if (payload.lavadevice) {
      romStatusText.value = `正在解包 .lavadevice 设备包: ${payload.lavadevice.name}...`;
      const archiveBuf = await payload.lavadevice.arrayBuffer();
      const parsed = await parseLavadeviceArchive(archiveBuf, payload.name);
      resolvedModel = parsed.model;
      if (!resolvedName || resolvedName === payload.lavadevice.name.replace(/\.lavadevice$/i, '')) {
        resolvedName = parsed.name;
      }
      norBytes = parsed.nor;
      nandBytes = parsed.nand;
      nand0Bytes = parsed.nand0;
      page12Bytes = parsed.page12;
      romBytes = parsed.rom;
    } else {
      if (!payload.nor) {
        throw new Error('缺少 .nor 闪存文件');
      }
      norBytes = new Uint8Array(await payload.nor.arrayBuffer());

      if (resolvedModel === 'tc800') {
        if (!payload.nand) {
          throw new Error('TC800 需要提供 .nor 和 .nand 文件（或直接上传 .lavadevice 包）');
        }
        nandBytes = new Uint8Array(await payload.nand.arrayBuffer());
        if (payload.page12) {
          page12Bytes = new Uint8Array(await payload.page12.arrayBuffer());
        } else {
          page12Bytes = new Uint8Array(131072);
          page12Bytes.fill(0xff);
        }
      } else if (resolvedModel === 'tc1000') {
        if (!payload.nand) {
          throw new Error('TC1000 需要提供 .nor 和 .nand 文件（.nand0 可选）');
        }
        nandBytes = new Uint8Array(await payload.nand.arrayBuffer());
        if (payload.nand0) {
          nand0Bytes = new Uint8Array(await payload.nand0.arrayBuffer());
        }
      } else if (resolvedModel === 'nc2000' || resolvedModel === 'nc3000') {
        if (!payload.nand || !payload.nand0) {
          throw new Error(`${resolvedModel.toUpperCase()} 需要同时提供 .nor、.nand、.nand0 文件`);
        }
        const [nandBuf, nand0Buf] = await Promise.all([
          payload.nand.arrayBuffer(),
          payload.nand0.arrayBuffer(),
        ]);
        nandBytes = new Uint8Array(nandBuf);
        nand0Bytes = new Uint8Array(nand0Buf);
      } else {
        if (!payload.rom) {
          throw new Error(`${resolvedModel.toUpperCase()} 需要同时提供 .nor 和 .rom 文件`);
        }
        romBytes = new Uint8Array(await payload.rom.arrayBuffer());
      }
    }

    const modelLabel = resolvedModel.toUpperCase();
    romStatusText.value = `正在写入并持久化自定义 ${modelLabel} ROM: ${resolvedName}...`;
    const FS = wasmInstance.value.FS;
    const romKey = `custom_${resolvedModel}_${Date.now()}`;
    const vfsBase = `/roms/${romKey}`;
    const files: AssetFileSpec[] = [];
    let totalSize = norBytes.byteLength;

    FS.mkdirTree('/roms');
    FS.writeFile(`${vfsBase}.nor`, norBytes);
    files.push({ url: '', vfsPath: `${vfsBase}.nor`, size: norBytes.byteLength });

    if (nandBytes) {
      FS.writeFile(`${vfsBase}.nand`, nandBytes);
      totalSize += nandBytes.byteLength;
      files.push({ url: '', vfsPath: `${vfsBase}.nand`, size: nandBytes.byteLength });
    }
    if (nand0Bytes) {
      FS.writeFile(`${vfsBase}.nand0`, nand0Bytes);
      totalSize += nand0Bytes.byteLength;
      files.push({ url: '', vfsPath: `${vfsBase}.nand0`, size: nand0Bytes.byteLength });
    }
    if (page12Bytes) {
      FS.writeFile(`${vfsBase}.page12`, page12Bytes);
      totalSize += page12Bytes.byteLength;
      files.push({ url: '', vfsPath: `${vfsBase}.page12`, size: page12Bytes.byteLength });
    }
    if (romBytes) {
      FS.writeFile(`${vfsBase}.rom`, romBytes);
      totalSize += romBytes.byteLength;
      files.push({ url: '', vfsPath: `${vfsBase}.rom`, size: romBytes.byteLength });
    }

    const sizeLabel = formatBytes(totalSize);
    const displayName = `[${modelLabel}] ${resolvedName}`;

    // 持久化自定义 ROM 到 IndexedDB，便于下次刷新直接加载与存档
    try {
      await putCustomRom({
        key: romKey,
        name: displayName,
        model: resolvedModel,
        sizeLabel,
        createdAt: Date.now(),
        nor: norBytes,
        nand: nandBytes,
        nand0: nand0Bytes,
        page12: page12Bytes,
        rom: romBytes,
      });
    } catch (persistErr) {
      console.warn('持久化自定义 ROM 到 IndexedDB 失败（本次会话仍可运行）:', persistErr);
    }

    registerRomBaseMeta(romKey, {
      nor: norBytes,
      nand0: nand0Bytes,
      page12: page12Bytes,
      nand: nandBytes,
    });

    romConfigs[romKey] = {
      name: displayName,
      tag: modelLabel,
      sizeLabel,
      args: [`--${resolvedModel}`, '--rom', `roms/${romKey}`],
      files,
      isCustom: true,
    };

    loadedRomKeys.add(romKey);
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
      lower.endsWith('.lavadevice') ||
      lower.endsWith('.nor') ||
      lower.endsWith('.nand') ||
      lower.endsWith('.nand0') ||
      lower.endsWith('.page12') ||
      lower.endsWith('.tc800-page12') ||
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
function executeWqxCommand(rawCmd: string, recordHistory = true, silent = false): boolean {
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
  if (!silent) {
    appendOutput(`> ${command}`);
  }

  if (recordHistory && !silent) {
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

// 异步加载和运行WASM（按需仅下载当前选中的默认 ROM，大幅提速首屏并实时展示下载进度）
async function loadAndRun() {
  try {
    loadState.active = true;
    loadState.phase = 'wasm';
    loadState.title = '正在初始化 WASM 模拟器核心...';
    loadState.detail = '首次访问需下载约 1.5 MB 运行时';
    loadState.percent = 0;
    loadState.error = '';
    loadState.canCancel = false;

    const Module = {
      print: (...args: any[]) => {
        console.log(...args);
        const line = args.join(' ');
        appendOutput(line);
        handlePassiveSaveStdout(line);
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
        } else if (!loadState.active) {
          showSpinner.value = false;
        }
        statusText.value = text;
      },
      totalDependencies: 0,
      monitorRunDependencies: function (left: number) {
        console.log('monitorRunDependencies', left);
        this.totalDependencies = Math.max(this.totalDependencies, left);
        this.setStatus(left ? `准备中 (${this.totalDependencies - left}/${this.totalDependencies})` : '');
      },
      onRuntimeInitialized: function () {
        console.log('onRuntimeInitialized');
      },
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

    console.log('Wasm 模块已加载，开始恢复持久化数据与默认 ROM...', instance);

    // 1. 恢复用户持久化 VFS 文件（/files、/transfer）
    const restoredCount = await hydrateVfsFromDb(instance.FS);
    if (restoredCount > 0) {
      console.log(`[VFS] 已从 IndexedDB 恢复 ${restoredCount} 个用户文件`);
    }

    // 2. 恢复已上传并持久化到 IndexedDB 的自定义 ROM 列表
    try {
      const savedCustomRoms = await listCustomRoms();
      for (const item of savedCustomRoms) {
        if (!romConfigs[item.key]) {
          romConfigs[item.key] = {
            name: item.name,
            tag: item.model.toUpperCase(),
            sizeLabel: item.sizeLabel,
            args: [`--${item.model}`, '--rom', `roms/${item.key}`],
            files: [],
            isCustom: true,
          };
        }
      }
    } catch (err) {
      console.warn('恢复自定义 ROM 列表失败:', err);
    }

    // 3. 记住上次使用的 ROM
    try {
      const lastRom = localStorage.getItem(PREF_LAST_ROM);
      if (lastRom && romConfigs[lastRom]) {
        currentRom.value = lastRom;
      }
    } catch {
      // ignore
    }

    await ensureResourcesLoaded();

    const initialRomKey = currentRom.value;
    const ok = await ensureRomLoaded(initialRomKey, true);
    if (!ok) return;

    if (!hasBootedMain.value) {
      const shouldLoadState = autoLoadState.value && hasStateFileInVfs(initialRomKey);
      bootMainWithRom(initialRomKey, shouldLoadState);
    }
  } catch (err) {
    const msg = (err as Error).message || '未知错误';
    statusText.value = '启动失败';
    loadState.active = true;
    loadState.phase = 'error';
    loadState.title = 'ROM 加载失败';
    loadState.detail = '在线资源下载超时或失败，请点击重试或从网盘下载后本地上传';
    loadState.error = msg;
    loadState.canCancel = false;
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

// PWA 安装提示
interface BeforeInstallPromptEvent extends Event {
  prompt: () => Promise<void>;
  userChoice: Promise<{ outcome: 'accepted' | 'dismissed' }>;
}
const deferredInstallPrompt = shallowRef<BeforeInstallPromptEvent | null>(null);

function handleBeforeInstallPrompt(event: Event) {
  event.preventDefault();
  deferredInstallPrompt.value = event as BeforeInstallPromptEvent;
}

function handleAppInstalled() {
  deferredInstallPrompt.value = null;
}

async function triggerPwaInstall() {
  const promptEvent = deferredInstallPrompt.value;
  if (!promptEvent) return;
  await promptEvent.prompt();
  await promptEvent.userChoice;
  deferredInstallPrompt.value = null;
}

// 生命周期钩子
onMounted(() => {
  document.addEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.addEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.addEventListener('keypress', blockSdlKeyboardInInputs, false);
  document.addEventListener('visibilitychange', handleVisibilityChange);
  window.addEventListener('resize', handleWindowResize);
  window.addEventListener('beforeinstallprompt', handleBeforeInstallPrompt);
  window.addEventListener('appinstalled', handleAppInstalled);
  unsubscribeFoldable = subscribeFoldableChanges(() => {
    syncFoldablePosture(true);
  });

  // 定时自动即时存档（仅在运行中且未在进行文件传输时静默保存）
  autoSaveTimer = window.setInterval(() => {
    triggerBackgroundAutoSave();
  }, AUTO_SAVE_INTERVAL_MS);

  // 定期同步文曲星系统亮度档位到前端显示徽章
  systemBrightnessTimer = window.setInterval(() => {
    pollSystemBrightness();
  }, 300);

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
    syncFoldablePosture(false);
    applyFoldFrame(isFolded.value ? 1 : 0);
    fitToScreen();
  });

  loadAndRun();
});

onUnmounted(() => {
  document.removeEventListener('keydown', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keyup', blockSdlKeyboardInInputs, false);
  document.removeEventListener('keypress', blockSdlKeyboardInInputs, false);
  document.removeEventListener('visibilitychange', handleVisibilityChange);
  window.removeEventListener('resize', handleWindowResize);
  window.removeEventListener('beforeinstallprompt', handleBeforeInstallPrompt);
  window.removeEventListener('appinstalled', handleAppInstalled);
  unsubscribeFoldable?.();
  unsubscribeFoldable = null;
  if (autoSaveTimer !== null) {
    window.clearInterval(autoSaveTimer);
    autoSaveTimer = null;
  }
  if (systemBrightnessTimer !== null) {
    window.clearInterval(systemBrightnessTimer);
    systemBrightnessTimer = null;
  }
  if (passiveFlashTimer !== null) {
    window.clearTimeout(passiveFlashTimer);
    passiveFlashTimer = null;
  }
  cancelActiveFoldAnimations(false);
  resizeObserver?.disconnect();
});
</script>

<template>
  <div class="workspace-shell" :class="{
    'is-desktop': isDesktop,
    'is-mobile': !isDesktop,
    'sidebar-open': isSidebarOpen,
  }" @dragover.prevent @drop.prevent="handleGlobalDrop">
    <!-- 左侧菜单栏：PC 常驻可收起，移动端抽屉 -->
    <aside class="sidebar" :class="{ open: isSidebarOpen }" aria-label="模拟器控制面板">
      <div class="sidebar-inner">
        <div class="sidebar-header">
          <div class="brand-lockup">
            <span class="brand-dot" :class="{ active: isRunning }"></span>
            <div>
              <h1 class="brand-title">WQXSIM</h1>
              <p class="brand-sub">文曲星模拟器</p>
            </div>
          </div>
          <button type="button" class="icon-btn" :title="isDesktop ? '收起侧边栏' : '关闭菜单'" aria-label="收起侧边栏"
            @click="closeSidebar">
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round">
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
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="4" y="4" width="16" height="16" rx="2" />
                  <rect x="9" y="9" width="6" height="6" />
                  <line x1="9" y1="1" x2="9" y2="4" />
                  <line x1="15" y1="1" x2="15" y2="4" />
                  <line x1="9" y1="20" x2="9" y2="23" />
                  <line x1="15" y1="20" x2="15" y2="23" />
                </svg>
                <span class="group-title">ROM 与机型</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">{{ currentRomTag }}</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.rom" class="group-body">
              <div class="field-block">
                <label class="field-label" for="rom-select">内置典型 ROM（按需下载）</label>
                <div class="inline-row">
                  <select id="rom-select" v-model="currentRom" class="ui-select">
                    <option v-for="(config, key) in romConfigs" :key="key" :value="key">
                      {{ config.name }} · {{ config.isCustom ? '本地已存' : (loadedRomKeys.has(key) ? '已缓存' :
                        config.sizeLabel) }}
                    </option>
                  </select>
                  <button type="button" class="ui-btn primary shrink-0"
                    :disabled="!wasmInstance || (loadState.active && loadState.phase !== 'error')"
                    @click="applyRomChange">
                    切换
                  </button>
                  <button v-if="romConfigs[currentRom]?.isCustom" type="button" class="ui-btn danger-subtle shrink-0"
                    :disabled="currentRom === activeRomKey"
                    :title="currentRom === activeRomKey ? '请先切换到其他 ROM 再删除' : '从本地 IndexedDB 删除此自定义 ROM'"
                    @click="handleDeleteCurrentCustomRom">
                    删
                  </button>
                </div>

                <!-- 侧边栏内联下载进度 -->
                <div v-if="loadState.active && loadState.phase !== 'error'" class="inline-progress-card">
                  <div class="inline-progress-head">
                    <span class="inline-progress-title">{{ loadState.title }}</span>
                    <span class="inline-progress-pct">{{ loadState.percent }}%</span>
                  </div>
                  <div class="inline-progress-track">
                    <div class="inline-progress-fill"
                      :class="{ indeterminate: loadState.phase === 'wasm' || loadState.phase === 'decompressing' || loadState.phase === 'writing' }"
                      :style="{ width: `${loadState.phase === 'wasm' ? 30 : loadState.percent}%` }"></div>
                  </div>
                  <div class="inline-progress-meta">
                    <span>{{ formattedProgressBytes || loadState.detail }}</span>
                    <span v-if="formattedDownloadSpeed">{{ formattedDownloadSpeed }}</span>
                  </div>
                </div>

                <div v-if="romStatusText" class="status-note">{{ romStatusText }}</div>

                <div class="netdisk-tip">
                  <strong>下载较慢或需要更多机型？</strong>
                  <span>在线 ROM 体积约 10~42 MB，建议从网盘预先下载完整 ROM 包到本地，直接拖入下方区域即可离线秒开。</span>
                </div>
              </div>
              <RomUploader ref="romUploaderRef" :wasm-ready="Boolean(wasmInstance)" @load-rom="handleCustomRomLoad" />
            </div>
          </section>

          <!-- 分组 2: 即时存档与持久化 -->
          <section class="menu-group" :class="{ expanded: openGroups.saves }">
            <button type="button" class="group-header" :aria-expanded="openGroups.saves" @click="toggleGroup('saves')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z" />
                  <polyline points="17 21 17 13 7 13 7 21" />
                  <polyline points="7 3 7 8 15 8" />
                </svg>
                <span class="group-title">即时存档</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">{{ currentRomSlots.length > 0 ? `${currentRomSlots.length} 存档` : 'IndexedDB'
                  }}</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.saves" class="group-body">
              <SaveManager :is-ready="isRunning" :is-busy="isSaveBusy || isTransferBusy"
                :current-rom-name="currentRomName" :slots="currentRomSlots" v-model:auto-save-enabled="autoSaveEnabled"
                v-model:auto-load-state="autoLoadState" :status-message="saveStatusMessage"
                :status-type="saveStatusType" :storage-hint="storageHint" @quick-save-all="handleQuickSaveAll"
                @quick-save-flash="handleQuickSaveFlash" @quick-load-latest="handleQuickLoadLatest"
                @cold-reload="handleColdReload" @create-slot="handleCreateNamedSlot" @load-slot="handleLoadSlot"
                @overwrite-slot="handleOverwriteSlot" @export-slot="handleExportSlot" @delete-slot="handleDeleteSlot"
                @import-slot="handleImportSlotFile" @factory-reset="handleFactoryReset" />
            </div>
          </section>

          <!-- 分组 3: 显示与缩放 -->
          <section class="menu-group" :class="{ expanded: openGroups.display }">
            <button type="button" class="group-header" :aria-expanded="openGroups.display"
              @click="toggleGroup('display')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="2" y="3" width="20" height="14" rx="2" />
                  <line x1="8" y1="21" x2="16" y2="21" />
                  <line x1="12" y1="17" x2="12" y2="21" />
                </svg>
                <span class="group-title">显示与缩放</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">{{ Math.round(currentZoom * 100) }}%</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.display" class="group-body">
              <div class="zoom-panel">
                <!-- 屏幕显示配置（JS 层实时控制 WASM 渲染） -->
                <div class="lcd-config-section">
                  <div class="foldable-section-head">
                    <span class="field-label">屏幕配色</span>
                    <button v-if="isLcdConfigModified" type="button" class="link-btn" @click="resetLcdDisplayConfig">
                      恢复默认
                    </button>
                  </div>
                  <div class="lcd-preset-grid" role="group" aria-label="屏幕配色方案">
                    <button v-for="preset in LCD_COLOR_PRESETS" :key="preset.id" type="button" class="lcd-preset-btn"
                      :class="{ active: lcdConfig.colorPreset === preset.id }" :title="preset.description"
                      @click="setLcdColorPreset(preset.id)">
                      <span class="lcd-preset-swatch"
                        :style="{ backgroundColor: preset.swatchBg, '--swatch-ink': preset.swatchInk }"
                        aria-hidden="true"></span>
                      <span>{{ preset.label }}</span>
                    </button>
                  </div>

                  <label class="ui-checkbox">
                    <input id="lcd-pixel-gap" v-model="lcdConfig.pixelGap" type="checkbox" />
                    <span>显示点阵像素间隔（关闭为无间隔）</span>
                  </label>

                  <div class="lcd-latency-block">
                    <div class="zoom-row-head">
                      <label for="latency-slider" class="field-label">液晶响应残影</label>
                      <span class="zoom-value">{{ latencyLevelLabel }}</span>
                    </div>
                    <input id="latency-slider" type="range" min="0" max="100" step="5"
                      :value="lcdConfig.lcdLatencyLevel" class="ui-range" @input="handleLatencySliderInput" />
                    <div class="lcd-latency-presets" role="group" aria-label="残影预设档位">
                      <button v-for="preset in LCD_LATENCY_PRESETS" :key="preset.level" type="button" class="seg-btn"
                        :class="{ active: lcdConfig.lcdLatencyLevel === preset.level }" :title="preset.title"
                        @click="setLcdLatencyLevel(preset.level)">
                        {{ preset.label }}
                      </button>
                    </div>
                    <div class="lcd-config-hint">
                      1000Hz 三阶物理平滑：日常推荐「标准 / 柔和」，看 16 级灰度图可切到「16灰」
                    </div>
                  </div>

                  <div class="lcd-contrast-block">
                    <div class="foldable-section-head">
                      <label class="ui-checkbox" for="lcd-follow-sys">
                        <input id="lcd-follow-sys" v-model="lcdConfig.followSystemBrightness" type="checkbox" />
                        <span>联动系统亮度</span>
                      </label>
                      <span class="foldable-badge"
                        :class="{ active: lcdConfig.followSystemBrightness && systemBrightness.max > 0 }">
                        {{ systemBrightnessBadge }}
                      </span>
                    </div>

                    <div class="zoom-row-head">
                      <label for="contrast-slider" class="field-label">
                        {{ lcdConfig.followSystemBrightness ? '对比度微调' : '屏幕对比度' }}
                      </label>
                      <span class="zoom-value">{{ contrastOffsetLabel }}</span>
                    </div>
                    <input id="contrast-slider" type="range" min="-1" max="1" step="0.05"
                      :value="lcdConfig.contrastOffset" class="ui-range" @input="handleContrastSliderInput" />
                    <div class="lcd-contrast-scale" aria-hidden="true">
                      <span>浅</span>
                      <span>默认</span>
                      <span>深</span>
                    </div>
                  </div>
                </div>

                <div class="foldable-section">
                  <div class="zoom-row-head">
                    <label for="zoom-slider" class="field-label">机身缩放比例</label>
                    <span class="zoom-value">{{ Math.round(currentZoom * 100) }}%</span>
                  </div>
                  <input id="zoom-slider" type="range" min="0.25" max="2" step="0.05" :value="currentZoom"
                    class="ui-range" @input="handleZoomSliderChange" />
                  <div class="zoom-actions">
                    <button type="button" class="ui-btn subtle" @click="resetZoom">100% 原尺寸</button>
                    <button type="button" class="ui-btn subtle" @click="enableFitMode">适配窗口</button>
                  </div>
                  <div class="zoom-actions">
                    <button type="button" class="ui-btn subtle" @click="toggleFold">
                      {{ isFolded ? '翻开文曲星机身' : '合盖折叠机身' }}
                    </button>
                  </div>
                  <label class="ui-checkbox">
                    <input id="auto-fit" type="checkbox" :checked="autoFitEnabled" @change="handleAutoFitChange" />
                    <span>随窗口大小自动适配</span>
                  </label>
                </div>

                <div class="foldable-section">
                  <div class="foldable-section-head">
                    <span class="field-label">折叠屏自适应</span>
                    <span class="foldable-badge" :class="{ active: foldableState.isFoldable }">
                      {{ foldableStatusLabel }}
                    </span>
                  </div>
                  <label class="ui-checkbox">
                    <input id="foldable-auto" type="checkbox" :checked="foldableAutoAdapt"
                      @change="handleFoldableAutoChange" />
                    <span>外屏自动合盖，内屏自动展开上下屏</span>
                  </label>
                  <div class="foldable-segmented" role="group" aria-label="折叠屏形态模式">
                    <button type="button" class="seg-btn" :class="{ active: foldableOverride === 'auto' }"
                      @click="setFoldableOverride('auto')">
                      自动检测
                    </button>
                    <button type="button" class="seg-btn" :class="{ active: foldableOverride === 'outer' }"
                      @click="setFoldableOverride('outer')">
                      模拟外屏
                    </button>
                    <button type="button" class="seg-btn" :class="{ active: foldableOverride === 'inner' }"
                      @click="setFoldableOverride('inner')">
                      模拟内屏
                    </button>
                  </div>
                </div>
              </div>
            </div>
          </section>

          <!-- 分组 3: 快捷控制与命令 -->
          <section class="menu-group" :class="{ expanded: openGroups.console }">
            <button type="button" class="group-header" :aria-expanded="openGroups.console"
              @click="toggleGroup('console')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="4 17 10 11 4 5" />
                  <line x1="12" y1="19" x2="20" y2="19" />
                </svg>
                <span class="group-title">快捷控制与命令</span>
              </span>
              <span class="group-meta">
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.console" class="group-body">
              <div class="quick-cmd-bar">
                <button type="button" class="chip-btn" :disabled="!wasmInstance"
                  @click="executeWqxCommand('sync_time')">同步时间</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance"
                  @click="executeWqxCommand('warm_reset')">热复位</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance || isSaveBusy"
                  @click="handleQuickSaveAll">即时存档</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance || isSaveBusy"
                  @click="handleQuickSaveFlash">保存闪存</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance"
                  @click="executeWqxCommand('speed 1')">1x
                  速度</button>
                <button type="button" class="chip-btn" :disabled="!wasmInstance"
                  @click="executeWqxCommand('speed 2')">2x
                  速度</button>
              </div>

              <div class="command-input-row">
                <input v-model="commandText" type="text" placeholder="输入命令，如 speed 2 / sync_time" class="ui-input mono"
                  @keydown="handleCommandKeydown" @keyup.enter="sendCommand" />
                <button type="button" class="ui-btn primary shrink-0" :disabled="!wasmInstance || !commandText.trim()"
                  @click="sendCommand">
                  发送
                </button>
              </div>

              <div v-if="commandHistory.length > 0" class="command-history">
                <div class="sub-label">历史命令（点击回填，支持 ↑/↓）</div>
                <div class="history-chips">
                  <button v-for="(cmd, index) in commandHistory.slice(-5).reverse()" :key="index" type="button"
                    class="history-chip" @click="fillCommand(cmd)">
                    {{ cmd }}
                  </button>
                </div>
              </div>

              <div class="output-log-section">
                <div class="output-log-header">
                  <button type="button" class="link-btn" @click="showOutputLog = !showOutputLog">
                    {{ showOutputLog ? '收起输出日志' : '展开输出日志' }}
                  </button>
                  <button v-if="showOutputLog && outputText" type="button" class="link-btn muted"
                    @click="clearOutputLog">
                    清空
                  </button>
                </div>
                <textarea v-show="showOutputLog" ref="outputRef" :value="outputText" readonly rows="5"
                  class="output-log-textarea" placeholder="模拟器命令输出日志..."></textarea>
              </div>
            </div>
          </section>

          <!-- 分组 4: 文曲星文件传输 -->
          <section class="menu-group" :class="{ expanded: openGroups.transfer }">
            <button type="button" class="group-header" :aria-expanded="openGroups.transfer"
              @click="toggleGroup('transfer')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
                  <polyline points="17 8 12 3 7 8" />
                  <line x1="12" y1="3" x2="12" y2="15" />
                </svg>
                <span class="group-title">文曲星文件传输</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">put / get</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.transfer" class="group-body">
              <FileTransfer :wasm-instance="wasmInstance" :wasm-ready="Boolean(wasmInstance)"
                :send-command="executeWqxCommand" :on-output="onOutput"
                @vfs-changed="fileManagerRef?.refreshCurrentDirectory(); refreshSaveSlotsAndStats()"
                @busy-change="isTransferBusy = $event" @put-completed="handleTransferPutCompleted" />
            </div>
          </section>

          <!-- 分组 5: 虚拟文件系统 -->
          <section class="menu-group" :class="{ expanded: openGroups.vfs }">
            <button type="button" class="group-header" :aria-expanded="openGroups.vfs" @click="toggleGroup('vfs')">
              <span class="group-title-wrap">
                <svg class="group-icon" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z" />
                </svg>
                <span class="group-title">文件空间 (VFS)</span>
              </span>
              <span class="group-meta">
                <span class="group-pill">持久化</span>
                <svg class="chevron" width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor"
                  stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                  <polyline points="6 9 12 15 18 9" />
                </svg>
              </span>
            </button>
            <div v-show="openGroups.vfs" class="group-body">
              <FileManager ref="fileManagerRef" :wasm-instance="wasmInstance" :send-command="executeWqxCommand"
                @storage-changed="refreshSaveSlotsAndStats()" />
            </div>
          </section>
        </div>

        <footer class="sidebar-footer">
          <button v-if="deferredInstallPrompt" type="button" class="sidebar-pwa-btn" @click="triggerPwaInstall">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
              <polyline points="7 10 12 15 17 10" />
              <line x1="12" y1="15" x2="12" y2="3" />
            </svg>
            <span>安装到桌面 / 主屏幕（支持离线）</span>
          </button>
          <p class="copyright-notice">
            <strong>ROM 版权声明：</strong>内置 ROM 均收集于网络，版权归 GGV（金远见 / 文曲星）所有，仅供个人学习研究与怀旧体验，严禁用于商业用途；如涉及侵权请联系删除。
          </p>
        </footer>
      </div>
    </aside>

    <!-- 移动端抽屉遮罩层（仅移动端显示，PC 无蒙层） -->
    <div v-if="!isDesktop" class="drawer-overlay" :class="{ show: isSidebarOpen }" @click="closeSidebar"></div>

    <!-- 右侧主工作区（PC 上始终可直接操作） -->
    <main class="stage-area">
      <header class="stage-topbar">
        <div class="topbar-left">
          <button v-if="!isSidebarOpen || !isDesktop" type="button" class="sidebar-trigger"
            :aria-expanded="isSidebarOpen" aria-label="打开控制面板" title="打开控制面板" @click="toggleSidebar">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <rect x="3" y="3" width="18" height="18" rx="3" />
              <line x1="9" y1="3" x2="9" y2="21" />
            </svg>
            <span class="label-desktop">控制面板</span>
            <span class="label-mobile">菜单</span>
          </button>

          <button type="button" class="active-rom-chip" :title="`${currentRomName}（点击切换 ROM）`" @click="openRomPanel">
            <span class="chip-dot" :class="{ online: isRunning }"></span>
            <span class="chip-name chip-name-desktop">{{ currentRomName }}</span>
            <span class="chip-name chip-name-mobile">{{ currentRomTag }}</span>
          </button>
        </div>

        <div class="topbar-right">
          <div v-if="showSpinner || statusText.trim()" class="boot-status">
            <span v-show="showSpinner" class="mini-spinner"></span>
            <span class="boot-status-text">{{ statusText }}</span>
          </div>
          <button v-if="isRunning" type="button" class="topbar-save-btn" :disabled="isSaveBusy || isTransferBusy"
            title="保存闪存与 RAM 即时状态到浏览器 IndexedDB (save_all)" @click="handleQuickSaveAll">
            <svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <path d="M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z" />
              <polyline points="17 21 17 13 7 13 7 21" />
              <polyline points="7 3 7 8 15 8" />
            </svg>
            <span class="label-desktop">{{ isSaveBusy ? '保存中...' : '即时存档' }}</span>
            <span class="label-mobile">{{ isSaveBusy ? '保存中' : '存档' }}</span>
          </button>
          <button v-if="deferredInstallPrompt" type="button" class="pwa-install-btn" title="将文曲星模拟器安装到桌面或主屏幕（支持离线运行）"
            aria-label="安装应用" @click="triggerPwaInstall">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />
              <polyline points="7 10 12 15 17 10" />
              <line x1="12" y1="15" x2="12" y2="3" />
            </svg>
            <span class="label-desktop">安装应用</span>
          </button>
          <button type="button" class="topbar-fold-btn" :class="{ folded: isFolded }" :aria-pressed="isFolded"
            :title="isFolded ? '翻开文曲星机身' : '合盖折叠文曲星'" @click="toggleFold">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
              stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <template v-if="isFolded">
                <rect x="4" y="3" width="16" height="8" rx="1.5" />
                <rect x="4" y="13" width="16" height="8" rx="1.5" />
                <line x1="8" y1="11" x2="8" y2="13" />
                <line x1="16" y1="11" x2="16" y2="13" />
              </template>
              <template v-else>
                <rect x="3" y="6" width="18" height="12" rx="2.5" />
                <circle cx="9" cy="12" r="2.2" />
                <line x1="13" y1="12" x2="18.5" y2="12" />
              </template>
            </svg>
            <span>{{ isFolded ? '开盖' : '合盖' }}</span>
          </button>
          <div class="quick-zoom-bar">
            <button type="button" class="topbar-pill" :class="{ active: autoFitEnabled }" title="自适应当前视口"
              @click="enableFitMode">
              适配
            </button>
            <button type="button" class="topbar-pill"
              :class="{ active: !autoFitEnabled && Math.abs(currentZoom - 1) < 0.01 }" title="100% 原始尺寸"
              @click="resetZoom">
              {{ Math.round(currentZoom * 100) }}%
            </button>
          </div>
        </div>
      </header>

      <!-- 模拟器舞台视口 -->
      <div ref="stageViewportRef" class="stage-viewport" :class="{
        'is-fit-mode': autoFitEnabled,
        'is-foldable-outer': isFoldableOuter,
        'is-foldable-outer-vertical': isOuterCoverVertical,
        'is-foldable-inner': isFoldableInner && !isFolded,
        'is-foldable-tabletop': isFoldableTabletop && !isFolded,
      }">
        <div class="zoom-sizer" :style="zoomSizerStyle">
          <div ref="deviceRef" class="wqx-device" :class="{ 'is-tc800': isTc800Model, 'is-tc1000': isTc1000Model }"
            :style="zoomTransformStyle">
            <div ref="stage3dRef" class="wqx-stage-3d"
              :class="{ 'is-folded': isFolded, 'is-animating': isAnimatingFold }">
              <div ref="clamshellRef" class="wqx-clamshell">
                <!-- 3D 翻盖总成：围绕下方转轴中心线在 0deg ~ -180deg 逐帧流畅翻转 -->
                <div ref="lidFlipperRef" class="wqx-lid-flipper"
                  :class="{ 'is-folded': isFolded, 'is-animating': isAnimatingFold }">
                  <!-- 上翻盖正面：香槟金外框 + 顶部卡扣 + 银灰液晶屏框 + 底部硬件功能条 -->
                  <div class="wqx-lid wqx-lid-front">
                    <!-- 上盖顶部中央翻盖卡扣（点击可快速合盖，与下机身底部卡扣槽一一对应） -->
                    <button type="button" class="lid-latch" title="点击合盖折叠" aria-label="点击合盖折叠" @click="setFolded(true)">
                      <span class="lid-latch-hook"></span>
                      <span class="lid-latch-cavity"></span>
                    </button>

                    <div class="wqx-lid-inner">
                      <!-- 内屏框（NC 系列哑光银灰拉丝，TC800 米黄条纹，TC1000S 黑炭银边纯音王） -->
                      <div class="wqx-lens" :class="{ 'tc800-lens': isTc800Model, 'tc1000-lens': isTc1000Model }">
                        <div v-if="isTc800Model" class="tc800-bezel-top" aria-hidden="true">
                          <span class="tc800-brand-cn">文曲星</span>
                          <!-- <span class="tc800-brand-url">www.ggv.com.cn</span> -->
                        </div>
                        <div v-else-if="isTc1000Model" class="tc1000-bezel-top" aria-hidden="true">
                          <div class="tc1000-brand-left">
                            <span class="tc1000-brand-cn">文曲星</span>
                            <span class="tc1000-brand-model">TC1000S</span>
                          </div>
                          <span class="tc1000-brand-voice">全真人发音</span>
                        </div>

                        <div class="tc800-bezel-mid" :class="{ 'tc1000-bezel-mid': isTc1000Model }">
                          <div v-if="isTc800Model" class="tc800-side-labels" aria-hidden="true">
                            <span>同反义</span>
                            <span>相关</span>
                            <span>辨析</span>
                            <span>例句</span>
                          </div>

                          <div class="lcd-cavity" :style="{ '--lcd-cavity-bg': activeLcdPreset.cavityBg }">
                            <canvas ref="canvasRef" class="emscripten" oncontextmenu="event.preventDefault()"
                              tabindex="-1" width="972" height="435"></canvas>

                            <!-- 屏幕内加载进度 HUD（首次启动 / 切换未缓存 ROM 时显示） -->
                            <div v-if="loadState.active" class="lcd-loading-overlay">
                              <div class="lcd-loading-card">
                                <div class="lcd-load-header">
                                  <div class="lcd-load-title-wrap">
                                    <span v-if="loadState.phase !== 'error'" class="lcd-spinner"></span>
                                    <span v-else class="lcd-error-badge">!</span>
                                    <div>
                                      <div class="lcd-load-title">{{ loadState.title }}</div>
                                      <div class="lcd-load-sub">{{ loadState.detail }}</div>
                                    </div>
                                  </div>
                                  <span v-if="loadState.phase !== 'error'" class="lcd-load-pct">
                                    {{ loadState.phase === 'wasm' ? '...' : `${loadState.percent}%` }}
                                  </span>
                                </div>

                                <div v-if="loadState.phase !== 'error'" class="lcd-progress-track">
                                  <div class="lcd-progress-fill"
                                    :class="{ indeterminate: loadState.phase === 'wasm' || loadState.phase === 'decompressing' || loadState.phase === 'writing' }"
                                    :style="{ width: `${loadState.phase === 'wasm' ? 32 : loadState.percent}%` }"></div>
                                </div>

                                <div v-if="loadState.phase !== 'error'" class="lcd-telemetry">
                                  <span>{{ formattedProgressBytes || '准备连接...' }}</span>
                                  <span class="lcd-telemetry-right">
                                    <span v-if="formattedDownloadSpeed" class="lcd-speed">{{ formattedDownloadSpeed
                                      }}</span>
                                    <span v-if="loadState.currentFile" class="lcd-file">{{ loadState.currentFile
                                      }}</span>
                                  </span>
                                </div>
                                <div v-else class="lcd-error-msg">{{ loadState.error }}</div>

                                <div class="lcd-netdisk-banner">
                                  <span>在线 ROM 体积较大（约 10~42 MB），若当前网络下载较慢，建议前往网盘下载完整 ROM 包到本地，直接拖入页面即可离线加载。</span>
                                </div>

                                <div class="lcd-load-actions">
                                  <button type="button" class="lcd-action-btn primary" @click="openLocalRomUploader">
                                    改用本地上传 ROM
                                  </button>
                                  <button v-if="loadState.phase === 'error'" type="button" class="lcd-action-btn"
                                    @click="applyRomChange">
                                    重试在线下载
                                  </button>
                                  <button v-if="loadState.canCancel && loadState.phase !== 'error'" type="button"
                                    class="lcd-action-btn" @click="cancelActiveDownload">
                                    取消下载
                                  </button>
                                </div>

                                <div class="lcd-copyright">
                                  版权声明：ROM 收集于网络，版权归 GGV 所有，仅供个人学习研究，请勿用于商业用途。
                                </div>
                              </div>
                            </div>
                          </div>

                          <div v-if="isTc1000Model" class="tc1000-side-labels" aria-hidden="true">
                            <div class="tc1000-side-row"><span>同反义</span><strong>F1</strong></div>
                            <div class="tc1000-side-row"><span>相关字</span><strong>F2</strong></div>
                            <div class="tc1000-side-row"><span>辨析</span><strong>F3</strong></div>
                            <div class="tc1000-side-row"><span>例句</span><strong>F4</strong></div>
                          </div>
                        </div>

                        <div v-if="isTc800Model" class="tc800-bezel-bottom" aria-hidden="true">
                          <div class="tc800-screen-nums">
                            <span v-for="n in [1, 2, 3, 4, 5, 6, 7, 8, 9, 0]" :key="n" class="tc800-num-badge">{{ n
                              }}</span>
                          </div>
                          <div class="tc800-logo-mark">
                            <span class="tc-red">TC</span><span class="tc-silver">800</span>
                          </div>
                        </div>
                        <div v-else-if="isTc1000Model" class="tc1000-bezel-bottom" aria-hidden="true">
                          <div class="tc1000-screen-nums">
                            <span v-for="n in [1, 2, 3, 4, 5, 6, 7, 8, 9]" :key="n" class="tc1000-num-dot">{{ n
                            }}</span>
                          </div>
                          <div class="tc1000-bezel-banner">
                            <div class="tc1000-cambridge-group">
                              <span class="tc1000-builtin-txt">完整内置</span>
                              <div class="tc1000-cambridge-sticker">
                                <svg class="cambridge-book-svg" viewBox="0 0 46 34" width="44" height="32" fill="none"
                                  xmlns="http://www.w3.org/2000/svg">
                                  <polygon points="4,12 24,5 42,14 22,22" fill="#e53935" stroke="#ffffff"
                                    stroke-width="1" />
                                  <polygon points="4,12 22,22 22,29 4,19" fill="#f8fafc" stroke="#cbd5e1"
                                    stroke-width="0.8" />
                                  <polygon points="22,22 42,14 42,21 22,29" fill="#16a34a" stroke="#15803d"
                                    stroke-width="0.8" />
                                  <line x1="7" y1="15.5" x2="20" y2="23" stroke="#94a3b8" stroke-width="0.8" />
                                  <line x1="7" y1="17.8" x2="20" y2="25.3" stroke="#94a3b8" stroke-width="0.8" />
                                </svg>
                                <div class="cambridge-text-col">
                                  <span class="cambridge-title">剑桥</span>
                                  <span class="cambridge-sub">国际英语辞典</span>
                                </div>
                              </div>
                            </div>

                            <div class="tc1000-bezel-chunyw">
                              <span class="bezel-chuny-line"></span>
                              <span class="bezel-chuny-char">纯</span>
                              <svg class="bezel-chuny-yin" viewBox="0 0 46 46" width="38" height="38" fill="none"
                                xmlns="http://www.w3.org/2000/svg">
                                <circle cx="23" cy="25" r="17.5" stroke="#d95360" stroke-width="2" />
                                <circle cx="23" cy="25" r="12.5" stroke="#e46b77" stroke-width="1.3" opacity="0.75" />
                                <path d="M15.5 10 C19 7 27 7 30.5 10" stroke="#e46b77" stroke-width="2"
                                  stroke-linecap="round" />
                                <path d="M18.5 6 C20.8 4.5 25.2 4.5 27.5 6" stroke="#d95360" stroke-width="1.6"
                                  stroke-linecap="round" />
                                <text x="23" y="31" text-anchor="middle" fill="#e86f7b" font-size="18" font-weight="700"
                                  font-family="'Songti SC', 'STSong', 'SimSun', serif">音</text>
                              </svg>
                              <span class="bezel-chuny-char">王</span>
                              <span class="bezel-chuny-line"></span>
                            </div>
                          </div>
                        </div>
                        <div v-else class="screen_num" aria-hidden="true">
                          <span v-for="n in [1, 2, 3, 4, 5, 6, 7, 8, 9]" :key="n">{{ n }}</span>
                        </div>
                      </div>

                      <!-- TC1000S 上翻盖底沿域名条 -->
                      <div v-if="isTc1000Model" class="tc1000-lid-url-bar" aria-hidden="true">
                        <!-- <span>www.ggv.com.cn</span> -->
                      </div>

                      <!-- 上盖底部银色硬件按键区（仅 NC 系列；TC800 / TC1000S 将开/关与 F1~F4 集成在下机身） -->
                      <VirtualKeyboard v-if="!isTc800Model && !isTc1000Model" :wasmInstance="wasmInstance"
                        :model="activeRomModel" section="lid" />
                    </div>

                    <!-- 合盖翻转时的自然内屏环境遮光层 -->
                    <div ref="lidShadeRef" class="lid-inner-shade" aria-hidden="true"></div>
                  </div>

                  <!-- 3D 翻盖实体厚度边（翻转掠过 90° 视角时呈现真实香槟金外壳厚度） -->
                  <div class="wqx-lid-edge wqx-lid-edge-top" aria-hidden="true">
                    <span class="lid-edge-clasp"></span>
                  </div>
                  <div class="wqx-lid-edge wqx-lid-edge-left" aria-hidden="true"></div>
                  <div class="wqx-lid-edge wqx-lid-edge-right" aria-hidden="true"></div>

                  <!-- 上翻盖背面：文曲星闭合状态拉丝银灰 + 香槟金外壳 -->
                  <div class="wqx-lid-back">
                    <LidOuterCover :model="activeRomModel" :model-tag="currentRomTag" :folded="isFolded"
                      :animating="isAnimatingFold" :open-hint-text="outerCoverHintText" :hide-hint="isFoldableOuter"
                      @open="setFolded(false)" />
                  </div>
                </div>

                <!-- 翻盖转轴：左右香槟金圆筒铰链 + 珍珠白端帽 + 中央衔接桥 -->
                <div class="wqx-hinge" aria-hidden="true">
                  <span ref="hingeSpineRef" class="hinge-spine-plate"></span>
                  <span ref="hingeEarLeftRef" class="hinge-ear left">
                    <span class="hinge-cap"></span>
                    <span class="hinge-knuckle"></span>
                  </span>
                  <span ref="hingeBridgeRef" class="hinge-bridge"></span>
                  <span ref="hingeEarRightRef" class="hinge-ear right">
                    <span class="hinge-knuckle"></span>
                    <span class="hinge-cap"></span>
                  </span>
                </div>

                <!-- 下机身：珍珠白外壳（TC800 银灰 / TC1000S 炭黑金属） + 键盘区 + 底部卡扣槽 -->
                <div class="wqx-deck">
                  <div v-if="!isTc800Model && !isTc1000Model" class="deck-speaker-panel" aria-hidden="true">
                    <div class="speaker-matrix">
                      <span v-for="dot in 108" :key="dot" class="speaker-hole"></span>
                    </div>
                    <div class="deck-brand-plate">
                      <span class="plate-url">WQXSIM · WEB EMULATOR</span>
                      <div class="plate-model-row">
                        <span class="plate-series">文曲星模拟器</span>
                        <span class="plate-model">{{ currentRomTag }}</span>
                        <span class="power-led" :class="{ on: isRunning, booting: showSpinner }" title="运行指示灯"></span>
                      </div>
                    </div>
                  </div>

                  <VirtualKeyboard :wasmInstance="wasmInstance" :model="activeRomModel" section="deck" />

                  <!-- 下机身底部中央翻盖卡扣槽（与上盖顶部卡扣精确对齐） -->
                  <div class="deck-bottom-chin" aria-hidden="true">
                    <div class="deck-latch-slot">
                      <span class="deck-latch-recess"></span>
                    </div>
                  </div>

                  <!-- 合盖过程中投射在键盘面上的柔和动态落影 -->
                  <div ref="deckShadowRef" class="deck-fold-shadow" aria-hidden="true"></div>
                </div>
              </div>
            </div>
          </div>
        </div>

        <!-- 折叠屏外屏合盖提示条 / 模拟模式浮动提示（原生 1x 清晰度，不随设备缩放模糊） -->
        <div v-if="(isFoldableOuter && isFolded && !isAnimatingFold) || foldableOverride !== 'auto'"
          class="foldable-stage-banner">
          <span class="foldable-banner-dot" :class="{ inner: isFoldableInner }"></span>
          <span class="foldable-banner-text">
            <template v-if="isFoldableOuter && isFolded">
              {{ foldableState.deviceName }} · 展开内屏进入上下屏
            </template>
            <template v-else-if="foldableOverride === 'inner'">
              已启用内屏上下屏预览（上屏 LCD / 下屏键盘）
            </template>
            <template v-else>
              {{ foldableStatusLabel }}
            </template>
          </span>
          <button v-if="isFoldableOuter && isFolded" type="button" class="foldable-banner-action"
            @click="setFolded(false)">
            仍要开盖
          </button>
          <button v-if="foldableOverride !== 'auto'" type="button" class="foldable-banner-action muted"
            @click="setFoldableOverride('auto')">
            退出模拟
          </button>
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
  visibility: hidden;
  pointer-events: none;
  box-shadow: none;
  border-right-color: transparent;
  transition:
    transform 0.24s cubic-bezier(0.22, 1, 0.36, 1),
    box-shadow 0.24s ease,
    border-right-color 0.24s ease,
    visibility 0s linear 0.24s;

  &.open {
    transform: translateX(0);
    visibility: visible;
    pointer-events: auto;
    border-right-color: var(--border-hairline);
    box-shadow: 8px 0 28px rgba(15, 23, 42, 0.16);
    transition:
      transform 0.24s cubic-bezier(0.22, 1, 0.36, 1),
      box-shadow 0.24s ease,
      border-right-color 0.24s ease,
      visibility 0s linear 0s;
  }
}

.sidebar-inner {
  width: var(--sidebar-width);
  max-width: 100%;
  height: 100%;
  min-height: 0;
  display: flex;
  flex-direction: column;
}

.sidebar-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: max(14px, env(safe-area-inset-top)) 16px 14px;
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
  min-height: 0;
  overflow-y: auto;
  overflow-x: hidden;
  -webkit-overflow-scrolling: touch;
  overscroll-behavior: contain;
  padding: 12px 12px 24px;
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.sidebar-footer {
  flex-shrink: 0;
  padding: 10px 14px max(10px, env(safe-area-inset-bottom));
  border-top: 1px solid var(--border-hairline);
  background: var(--bg-surface);
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.sidebar-pwa-btn {
  width: 100%;
  height: 34px;
  padding: 0 12px;
  border-radius: var(--radius-sm);
  border: 1px solid #b7cceb;
  background: var(--accent-soft);
  color: var(--accent);
  font-size: 12px;
  font-weight: 600;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  cursor: pointer;
  transition: background-color 0.15s ease, color 0.15s ease;

  &:hover {
    background: var(--accent);
    color: #fff;
  }
}

.copyright-notice {
  margin: 0;
  font-size: 11px;
  line-height: 1.5;
  color: var(--ink-muted);

  strong {
    color: var(--ink-secondary);
    font-weight: 600;
  }
}

/* ==================== 折叠分组手风琴 ==================== */
.menu-group {
  flex-shrink: 0;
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

  &.danger-subtle {
    padding: 0 9px;
    background: #fdecec;
    color: var(--danger);
    border-color: #f5c2c0;

    &:hover:not(:disabled) {
      background: var(--danger);
      color: #fff;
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

.inline-progress-card {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding: 8px 10px;
  border-radius: var(--radius-sm);
  background: var(--accent-soft);
  border: 1px solid #c3d5f0;
}

.inline-progress-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  font-size: 12px;
}

.inline-progress-title {
  font-weight: 600;
  color: var(--accent);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.inline-progress-pct {
  font-family: var(--font-mono);
  font-weight: 700;
  color: var(--accent);
  flex-shrink: 0;
}

.inline-progress-track {
  width: 100%;
  height: 6px;
  border-radius: 999px;
  background: rgba(27, 70, 140, 0.16);
  overflow: hidden;
}

.inline-progress-fill {
  height: 100%;
  border-radius: 999px;
  background: linear-gradient(90deg, #1b468c, #2f6bd0);
  transition: width 0.12s linear;

  &.indeterminate {
    animation: indeterminate-slide 1.3s ease-in-out infinite;
  }
}

.inline-progress-meta {
  display: flex;
  justify-content: space-between;
  gap: 8px;
  font-family: var(--font-mono);
  font-size: 11px;
  color: var(--ink-secondary);
}

.netdisk-tip {
  display: flex;
  flex-direction: column;
  gap: 3px;
  padding: 8px 10px;
  border-radius: var(--radius-sm);
  background: #fbf8f0;
  border: 1px solid #e6dcc3;
  font-size: 11.5px;
  line-height: 1.45;
  color: #6b5832;

  strong {
    font-size: 12px;
    color: #4f3f1f;
  }
}

@keyframes indeterminate-slide {
  0% {
    transform: translateX(-60%);
  }

  50% {
    transform: translateX(120%);
  }

  100% {
    transform: translateX(260%);
  }
}

.zoom-panel {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.lcd-config-section {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.lcd-preset-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 6px;
}

.lcd-preset-btn {
  height: 32px;
  padding: 0 8px;
  border-radius: var(--radius-sm);
  border: 1px solid var(--border-hairline);
  background: var(--bg-sidebar);
  color: var(--ink-secondary);
  font-size: 12px;
  font-weight: 500;
  display: inline-flex;
  align-items: center;
  gap: 7px;
  cursor: pointer;
  transition: border-color 0.15s ease, background-color 0.15s ease, color 0.15s ease, box-shadow 0.15s ease;

  &:hover:not(.active) {
    border-color: var(--border-strong);
    color: var(--ink-primary);
  }

  &.active {
    border-color: var(--accent);
    background: var(--accent-soft);
    color: var(--accent);
    font-weight: 600;
    box-shadow: 0 0 0 1px rgba(27, 70, 140, 0.15);
  }
}

.lcd-preset-swatch {
  width: 14px;
  height: 14px;
  border-radius: 3px;
  border: 1px solid rgba(15, 23, 42, 0.24);
  flex-shrink: 0;
  position: relative;

  &::after {
    content: '';
    position: absolute;
    inset: 3px;
    border-radius: 1px;
    background: var(--swatch-ink, #111);
    opacity: 0.72;
  }
}

.lcd-contrast-block,
.lcd-latency-block {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding-top: 6px;
  border-top: 1px dashed var(--border-hairline);
}

.lcd-latency-presets {
  display: grid;
  grid-template-columns: repeat(4, 1fr);
  gap: 3px;
  padding: 2px;
  border-radius: var(--radius-sm);
  background: var(--bg-subtle);
  border: 1px solid var(--border-hairline);

  .seg-btn {
    height: 24px;
    border: none;
    border-radius: 4px;
    background: transparent;
    color: var(--ink-secondary);
    font-size: 11px;
    font-weight: 600;
    cursor: pointer;
    transition: background-color 0.15s ease, color 0.15s ease, box-shadow 0.15s ease;

    &:hover:not(.active) {
      color: var(--ink-primary);
    }

    &.active {
      background: var(--bg-surface);
      color: var(--accent);
      box-shadow: 0 1px 2px rgba(15, 23, 42, 0.08);
    }
  }
}

.lcd-config-hint {
  font-size: 11px;
  line-height: 1.4;
  color: var(--ink-muted);
}

.lcd-contrast-scale {
  display: flex;
  justify-content: space-between;
  font-size: 10.5px;
  color: var(--ink-muted);
  margin-top: -3px;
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

.foldable-section {
  display: flex;
  flex-direction: column;
  gap: 8px;
  padding-top: 10px;
  margin-top: 2px;
  border-top: 1px solid var(--border-hairline);
}

.foldable-section-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.foldable-badge {
  font-size: 11px;
  font-family: var(--font-mono);
  padding: 2px 6px;
  border-radius: 4px;
  background: var(--bg-subtle);
  color: var(--ink-muted);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
  max-width: 170px;

  &.active {
    background: var(--accent-soft);
    color: var(--accent);
    font-weight: 600;
  }
}

.foldable-segmented {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 3px;
  padding: 3px;
  border-radius: var(--radius-sm);
  background: var(--bg-subtle);
  border: 1px solid var(--border-hairline);

  .seg-btn {
    height: 28px;
    border: none;
    border-radius: 4px;
    background: transparent;
    color: var(--ink-secondary);
    font-size: 11.5px;
    font-weight: 600;
    cursor: pointer;
    transition: background-color 0.15s ease, color 0.15s ease, box-shadow 0.15s ease;

    &:hover:not(.active) {
      color: var(--ink-primary);
    }

    &.active {
      background: var(--bg-surface);
      color: var(--accent);
      box-shadow: 0 1px 2px rgba(15, 23, 42, 0.08);
    }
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
  min-height: calc(48px + env(safe-area-inset-top));
  padding: env(safe-area-inset-top) 14px 0;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  border-bottom: 1px solid rgba(24, 26, 31, 0.08);
  background: rgba(247, 246, 242, 0.96);
  flex-shrink: 0;
  overflow: hidden;
}

.topbar-left,
.topbar-right {
  display: flex;
  align-items: center;
  gap: 8px;
  min-width: 0;
}

.topbar-left {
  flex: 1 1 auto;
}

.topbar-right {
  flex: 0 0 auto;
}

.label-mobile,
.chip-name-mobile {
  display: none;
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
  white-space: nowrap;
  touch-action: manipulation;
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
  height: 30px;
  padding: 0 10px;
  border-radius: 999px;
  background: rgba(255, 255, 255, 0.78);
  border: 1px solid var(--border-hairline);
  font-size: 12px;
  color: var(--ink-secondary);
  min-width: 0;
  max-width: 100%;
  cursor: pointer;
  touch-action: manipulation;
  transition: background-color 0.15s ease, border-color 0.15s ease, color 0.15s ease;

  &:hover {
    background: var(--bg-surface);
    border-color: var(--border-strong);
    color: var(--ink-primary);
  }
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

.topbar-save-btn {
  height: 30px;
  padding: 0 10px;
  border-radius: var(--radius-sm);
  border: 1px solid #a8d8be;
  background: #edf7f1;
  color: var(--success);
  font-size: 12px;
  font-weight: 600;
  display: inline-flex;
  align-items: center;
  gap: 5px;
  cursor: pointer;
  white-space: nowrap;
  flex-shrink: 0;
  touch-action: manipulation;
  transition: background-color 0.15s ease, color 0.15s ease;

  &:hover:not(:disabled) {
    background: var(--success);
    color: #fff;
  }

  &:disabled {
    opacity: 0.5;
    cursor: not-allowed;
  }
}

.pwa-install-btn {
  height: 30px;
  padding: 0 10px;
  border-radius: var(--radius-sm);
  border: 1px solid #b7cceb;
  background: var(--accent-soft);
  color: var(--accent);
  font-size: 12px;
  font-weight: 600;
  display: inline-flex;
  align-items: center;
  gap: 5px;
  cursor: pointer;
  white-space: nowrap;
  flex-shrink: 0;
  touch-action: manipulation;
  transition: background-color 0.15s ease, color 0.15s ease;

  &:hover {
    background: var(--accent);
    color: #fff;
  }
}

.topbar-fold-btn {
  height: 30px;
  padding: 0 11px;
  border-radius: var(--radius-sm);
  border: 1px solid #c9b79c;
  background: linear-gradient(180deg, #faf7f2 0%, #efe8dc 100%);
  color: #5c4932;
  font-size: 12px;
  font-weight: 600;
  display: inline-flex;
  align-items: center;
  gap: 5px;
  cursor: pointer;
  white-space: nowrap;
  flex-shrink: 0;
  touch-action: manipulation;
  box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.85);
  transition: background-color 0.18s ease, border-color 0.18s ease, color 0.18s ease, box-shadow 0.18s ease;

  &:hover {
    background: linear-gradient(180deg, #fffdf9 0%, #e7dccb 100%);
    border-color: #b19874;
    color: #3f301e;
  }

  &.folded {
    background: linear-gradient(180deg, #3264b5 0%, #1b468c 100%);
    border-color: #163b76;
    color: #fff;
    box-shadow:
      inset 0 1px 0 rgba(255, 255, 255, 0.25),
      0 2px 6px rgba(27, 70, 140, 0.25);

    &:hover {
      background: linear-gradient(180deg, #3b71c9 0%, #2152a3 100%);
    }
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
  position: relative;
  flex: 1;
  min-height: 0;
  overflow: auto;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 16px;
  -webkit-overflow-scrolling: touch;

  &.is-fit-mode {
    overflow: hidden;
  }

  /* 折叠屏竖屏外屏合盖态：为底部提示条预留安全间距，让 90° 竖排机身视觉居中 */
  &.is-foldable-outer-vertical {
    padding: 12px 12px calc(62px + env(safe-area-inset-bottom));
  }

  /* 折叠屏内屏上下分屏氛围：上屏区清透亮面 + 中央转轴折痕光影 + 下屏键盘暖灰桌面 */
  &.is-foldable-inner {
    background:
      linear-gradient(180deg,
        rgba(255, 255, 255, 0.36) 0%,
        rgba(243, 241, 235, 0.22) 48.8%,
        rgba(24, 26, 31, 0.06) 50%,
        rgba(232, 230, 223, 0.42) 51.2%,
        rgba(222, 219, 210, 0.56) 100%);
  }
}

.zoom-sizer {
  position: relative;
  flex-shrink: 0;
  transition: transform 0.24s cubic-bezier(0.22, 1, 0.36, 1);
}

.foldable-stage-banner {
  position: absolute;
  left: 50%;
  bottom: max(12px, calc(8px + env(safe-area-inset-bottom)));
  transform: translateX(-50%);
  z-index: 15;
  display: inline-flex;
  align-items: center;
  gap: 8px;
  max-width: calc(100% - 20px);
  padding: 6px 12px;
  border-radius: 999px;
  background: rgba(247, 246, 242, 0.92);
  border: 1px solid var(--border-strong);
  box-shadow: 0 6px 18px rgba(15, 23, 42, 0.1);
  backdrop-filter: blur(8px);
  font-size: 12px;
  color: var(--ink-secondary);
  white-space: nowrap;
}

.foldable-banner-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: #b89c7c;
  flex-shrink: 0;

  &.inner {
    background: var(--accent);
  }
}

.foldable-banner-text {
  overflow: hidden;
  text-overflow: ellipsis;
}

.foldable-banner-action {
  height: 24px;
  padding: 0 9px;
  border-radius: 999px;
  border: 1px solid #b7cceb;
  background: var(--accent-soft);
  color: var(--accent);
  font-size: 11.5px;
  font-weight: 600;
  cursor: pointer;
  flex-shrink: 0;
  touch-action: manipulation;
  transition: background-color 0.15s ease, color 0.15s ease;

  &:hover {
    background: var(--accent);
    color: #fff;
  }

  &.muted {
    border-color: var(--border-strong);
    background: var(--bg-surface);
    color: var(--ink-secondary);

    &:hover {
      background: var(--bg-subtle);
      color: var(--ink-primary);
    }
  }
}

/* ==================== 拟物化 NC2600C 风格完整翻盖机身（支持 3D 流畅折叠/展开） ==================== */
.wqx-device {
  position: absolute;
  top: 0;
  left: 0;
  /* 972px 画布 + 24px LCD 玻璃左右留白 + 24px 银灰屏框 + 16px 外框 = 1036px */
  width: 1036px;
  transform-origin: top left;
  user-select: none;
}

.wqx-stage-3d {
  width: 100%;
  perspective: 2400px;
  perspective-origin: 50% 52%;
  --fold-angle: 0deg;
  --fold-shift-y: 0px;
  --lid-shade: 0;
  --deck-shadow-opacity: 0;
  --deck-shadow-scale: 0.12;
  --cover-sheen-x: -56%;
  --cover-sheen-opacity: 0;
  --hinge-fold-t: 0;
}

.wqx-clamshell {
  position: relative;
  display: flex;
  flex-direction: column;
  transform-style: preserve-3d;
  transform: translate3d(0, var(--fold-shift-y, 0px), 0);
  will-change: transform;
}

/* 3D 翻盖旋转容器：以正下方转轴中线 (100% + 15px, z = 8px) 为真实物理铰链轴心；自身透传点击事件，交由正/背面显式响应 */
.wqx-lid-flipper {
  position: relative;
  z-index: 12;
  transform-style: preserve-3d;
  transform-origin: 50% calc(100% + 15px) 8px;
  transform: rotateX(var(--fold-angle, 0deg));
  will-change: transform;
  pointer-events: none;
}

/* 闭合静止状态下，桌面端悬停机身给予轻柔的磁吸微掀反馈 */
@media (hover: hover) {
  .wqx-lid-flipper.is-folded:not(.is-animating) {
    transition: transform 0.28s cubic-bezier(0.22, 1, 0.36, 1);

    &:hover {
      transform: rotateX(-172deg);
    }
  }
}

/* 上翻盖正面：暖香槟金阳极金属外框 + 珍珠银内衬 + 银灰拉丝屏框 */
.wqx-lid {
  background: linear-gradient(180deg, #dfd0bc 0%, #cdb598 48%, #ba9e7e 100%);
  border-radius: 16px 16px 6px 6px;
  padding: 7px 6px 5px;
  border: 1px solid #967c5e;
  border-bottom: none;
  box-shadow:
    inset 0 2px 1px rgba(255, 250, 240, 0.85),
    inset 0 -2px 4px rgba(54, 42, 28, 0.18),
    inset 1px 0 0 rgba(255, 248, 236, 0.55),
    inset -1px 0 0 rgba(255, 248, 236, 0.45),
    0 18px 36px rgba(24, 28, 38, 0.18),
    0 4px 10px rgba(24, 28, 38, 0.1);
  position: relative;
  overflow: hidden;
}

.wqx-lid-front {
  transform: translateZ(14px);
  backface-visibility: hidden;
  -webkit-backface-visibility: hidden;
  pointer-events: auto;

  .wqx-lid-flipper.is-folded & {
    pointer-events: none;
  }
}

/* 合盖过程中内屏表面随角度实时加深的环境遮光，增强真实立体景深 */
.lid-inner-shade {
  position: absolute;
  inset: 0;
  border-radius: inherit;
  background: linear-gradient(180deg, rgba(16, 20, 28, 0.88) 0%, rgba(16, 20, 28, 0.42) 100%);
  opacity: var(--lid-shade, 0);
  pointer-events: none;
  z-index: 8;
}

/* 上翻盖背面：文曲星闭合态拉丝银灰 + 香槟金外壳（相对正面退后 12px 形成真实壳体厚度，合盖后位于 z = 14px） */
.wqx-lid-back {
  position: absolute;
  inset: 0;
  transform: translateZ(2px) rotateX(180deg);
  backface-visibility: hidden;
  -webkit-backface-visibility: hidden;
  pointer-events: none;

  .wqx-lid-flipper.is-folded & {
    pointer-events: auto;
  }
}

/* 3D 实体外壳侧边厚度（在翻转掠过 -90° 迎面视角时呈现真实香槟金铝壳厚度） */
.wqx-lid-edge {
  position: absolute;
  pointer-events: none;
  backface-visibility: hidden;
  -webkit-backface-visibility: hidden;
}

.wqx-lid-edge-top {
  top: 0;
  left: 16px;
  right: 16px;
  height: 12px;
  border-radius: 3px;
  transform-origin: top center;
  transform: translateZ(2px) rotateX(90deg);
  background: linear-gradient(90deg,
      #8c7256 0%,
      #d6c0a4 6%,
      #e5e2e6 10%,
      #eceaed 50%,
      #e5e2e6 90%,
      #d6c0a4 94%,
      #8c7256 100%);
  box-shadow:
    inset 0 1px 1px rgba(255, 255, 255, 0.78),
    inset 0 -1px 2px rgba(48, 38, 28, 0.4);
  display: flex;
  align-items: center;
  justify-content: center;
}

.lid-edge-clasp {
  width: 96px;
  height: 6px;
  border-radius: 2px;
  background: linear-gradient(180deg, #b8b5ba 0%, #f4f3f6 55%, #9d99a1 100%);
  box-shadow: inset 0 1px 1px rgba(0, 0, 0, 0.35);
}

.wqx-lid-edge-left {
  top: 16px;
  bottom: 8px;
  left: 0;
  width: 12px;
  transform-origin: left center;
  transform: translateZ(2px) rotateY(-90deg);
  background: linear-gradient(180deg, #b99e7e 0%, #dfc9ae 46%, #997e5f 100%);
}

.wqx-lid-edge-right {
  top: 16px;
  bottom: 8px;
  right: 0;
  width: 12px;
  transform-origin: right center;
  transform: translateZ(2px) rotateY(90deg);
  background: linear-gradient(180deg, #b99e7e 0%, #dfc9ae 46%, #997e5f 100%);
}

/* 上盖顶部中央翻盖卡扣（香槟金框槽 + 左侧象牙白弹扣舌 + 右侧深凹槽，支持点击快速合盖） */
.lid-latch {
  position: absolute;
  top: 0;
  left: 50%;
  transform: translateX(-50%);
  width: 92px;
  height: 18px;
  padding: 2px 4px 3px;
  border-radius: 0 0 6px 6px;
  background: linear-gradient(180deg, #b89c7c 0%, #decbb3 38%, #c3a787 82%, #9a7f61 100%);
  border: 1px solid #8d7255;
  border-top: none;
  box-shadow:
    inset 0 -1px 1px rgba(255, 249, 238, 0.65),
    0 2px 4px rgba(34, 28, 20, 0.34);
  display: flex;
  align-items: center;
  gap: 4px;
  z-index: 3;
  cursor: pointer;
  transition: filter 0.16s ease, box-shadow 0.16s ease;

  &:hover {
    filter: brightness(1.06);
    box-shadow:
      inset 0 -1px 1px rgba(255, 252, 244, 0.88),
      0 2px 8px rgba(34, 28, 20, 0.42);
  }

  &:active {
    filter: brightness(0.97);
  }
}

.lid-latch-hook {
  flex: 1.15;
  height: 9px;
  border-radius: 2px;
  background: linear-gradient(180deg, #fbfaf7 0%, #eae6de 55%, #cfc9be 100%);
  border: 1px solid #8f887d;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.95),
    0 1px 1px rgba(0, 0, 0, 0.28);
}

.lid-latch-cavity {
  flex: 0.85;
  height: 9px;
  border-radius: 2px;
  background: linear-gradient(180deg, #2d2a26 0%, #4b463f 65%, #666057 100%);
  box-shadow:
    inset 0 2px 3px rgba(0, 0, 0, 0.65),
    0 1px 0 rgba(255, 250, 240, 0.45);
}

.wqx-lid-inner {
  border-radius: 10px 10px 4px 4px;
  border: 1px solid #b5b2ac;
  background: #d8dade;
  overflow: hidden;
  box-shadow:
    0 0 0 1px rgba(255, 255, 255, 0.45),
    inset 0 1px 0 rgba(255, 255, 255, 0.72);
}

/* 哑光银灰拉丝内屏框（还原 NC2600C 银灰面板质感，左右留出舒适边框宽度） */
.wqx-lens {
  background:
    repeating-linear-gradient(90deg,
      rgba(255, 255, 255, 0.04) 0px,
      rgba(255, 255, 255, 0.04) 1px,
      rgba(0, 0, 0, 0.02) 1px,
      rgba(0, 0, 0, 0.02) 3px),
    linear-gradient(180deg, #aaafb6 0%, #9b9fa7 55%, #8f939b 100%);
  padding: 16px 11px 10px;
  border-bottom: 1px solid #7f848d;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.48),
    inset 0 -1px 0 rgba(40, 44, 52, 0.2);
}

/* LCD 玻璃凹槽：底色随 JS 层屏幕配色动态同步并在左右增加 12px 呼吸留白，避免左侧进度条紧贴边框 */
.lcd-cavity {
  position: relative;
  padding: 0 12px;
  border-radius: 4px;
  overflow: hidden;
  background: var(--lcd-cavity-bg, #ebf0e6);
  transition: background-color 0.15s ease;
  border: 1px solid #6f747d;
  box-shadow:
    0 1px 0 rgba(255, 255, 255, 0.42),
    0 -1px 1px rgba(34, 38, 46, 0.35);
  line-height: 0;
  /* 独立绘制边界，防止 60fps Canvas 刷新波及周围机身与键盘 DOM 重绘 */
  contain: layout paint;

  &::after {
    content: '';
    position: absolute;
    inset: 0;
    border-radius: inherit;
    pointer-events: none;
    z-index: 2;
    box-shadow:
      inset 0 3px 6px rgba(24, 30, 26, 0.22),
      inset 2px 0 4px rgba(24, 30, 26, 0.14),
      inset -2px 0 4px rgba(24, 30, 26, 0.14);
  }
}

/* 屏幕内加载进度 HUD */
.lcd-loading-overlay {
  position: absolute;
  inset: 0;
  z-index: 5;
  background: rgba(18, 24, 32, 0.84);
  backdrop-filter: blur(5px);
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 28px;
  line-height: 1.4;
}

.lcd-loading-card {
  width: 100%;
  max-width: 680px;
  background: linear-gradient(180deg, rgba(32, 39, 50, 0.96) 0%, rgba(23, 29, 38, 0.98) 100%);
  border: 1px solid rgba(255, 255, 255, 0.14);
  border-radius: 14px;
  padding: 24px 28px;
  color: #f1f5f9;
  box-shadow: 0 18px 42px rgba(0, 0, 0, 0.48);
  display: flex;
  flex-direction: column;
  gap: 14px;
}

.lcd-load-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
}

.lcd-load-title-wrap {
  display: flex;
  align-items: center;
  gap: 14px;
  min-width: 0;
}

.lcd-spinner {
  width: 24px;
  height: 24px;
  border-radius: 50%;
  border: 3px solid rgba(148, 163, 184, 0.25);
  border-top-color: #60a5fa;
  animation: spin 0.85s linear infinite;
  flex-shrink: 0;
}

.lcd-error-badge {
  width: 26px;
  height: 26px;
  border-radius: 50%;
  background: rgba(239, 68, 68, 0.22);
  border: 1px solid rgba(248, 113, 113, 0.55);
  color: #fca5a5;
  font-weight: 800;
  font-size: 15px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
}

.lcd-load-title {
  font-size: 20px;
  font-weight: 700;
  color: #f8fafc;
  line-height: 1.25;
}

.lcd-load-sub {
  font-size: 13px;
  color: #94a3b8;
  margin-top: 3px;
}

.lcd-load-pct {
  font-family: var(--font-mono);
  font-size: 26px;
  font-weight: 700;
  color: #93c5fd;
  flex-shrink: 0;
}

.lcd-progress-track {
  width: 100%;
  height: 12px;
  border-radius: 999px;
  background: rgba(255, 255, 255, 0.12);
  overflow: hidden;
  box-shadow: inset 0 1px 3px rgba(0, 0, 0, 0.45);
}

.lcd-progress-fill {
  height: 100%;
  border-radius: 999px;
  background: linear-gradient(90deg, #3b82f6 0%, #38bdf8 60%, #34d399 100%);
  transition: width 0.12s linear;

  &.indeterminate {
    animation: indeterminate-slide 1.3s ease-in-out infinite;
  }
}

.lcd-telemetry {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  font-family: var(--font-mono);
  font-size: 14px;
  color: #cbd5e1;
}

.lcd-telemetry-right {
  display: inline-flex;
  align-items: center;
  gap: 12px;
}

.lcd-speed {
  color: #6ee7b7;
  font-weight: 600;
}

.lcd-file {
  color: #94a3b8;
}

.lcd-error-msg {
  font-family: var(--font-mono);
  font-size: 13px;
  color: #fca5a5;
  background: rgba(239, 68, 68, 0.14);
  border: 1px solid rgba(248, 113, 113, 0.3);
  border-radius: 8px;
  padding: 10px 12px;
}

.lcd-netdisk-banner {
  font-size: 13.5px;
  line-height: 1.55;
  color: #fde68a;
  background: rgba(217, 119, 6, 0.14);
  border: 1px solid rgba(251, 191, 36, 0.28);
  border-radius: 8px;
  padding: 10px 14px;
}

.lcd-load-actions {
  display: flex;
  align-items: center;
  gap: 10px;
  margin-top: 2px;
}

.lcd-action-btn {
  height: 38px;
  padding: 0 18px;
  border-radius: 8px;
  border: 1px solid rgba(255, 255, 255, 0.2);
  background: rgba(255, 255, 255, 0.08);
  color: #e2e8f0;
  font-size: 14px;
  font-weight: 600;
  cursor: pointer;
  transition: background-color 0.15s ease, transform 0.1s ease;

  &:hover {
    background: rgba(255, 255, 255, 0.16);
  }

  &.primary {
    background: #2563eb;
    border-color: #3b82f6;
    color: #fff;

    &:hover {
      background: #1d4ed8;
    }
  }

  &:active {
    transform: translateY(1px);
  }
}

.lcd-copyright {
  font-size: 12px;
  color: #94a3b8;
  border-top: 1px solid rgba(255, 255, 255, 0.08);
  padding-top: 10px;
  line-height: 1.4;
}

canvas.emscripten {
  display: block;
  border: none;
  background-color: #111;
  width: 972px;
  height: 435px;
  transform: translateZ(0);
}

/* 屏幕下方 1~9 丝印编号，保持精确对齐 LCD 底部图标（含 .lcd-cavity 左侧 12px 玻璃留白 + 1px 边框） */
.screen_num {
  padding-left: 231px;
  padding-top: 9px;
  padding-bottom: 2px;
  display: flex;
  justify-content: flex-start;
  gap: 72px;
  font-family: var(--font-mono);
  font-size: 13px;
  font-weight: 700;
  color: #252932;
  letter-spacing: 0.02em;
  line-height: 1;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.45);
}

/* 翻盖转轴：左右珍珠白端帽 + 香槟金圆筒铰链 + 中央珍珠白衔接桥 */
.wqx-hinge {
  position: relative;
  z-index: 6;
  height: 30px;
  display: flex;
  align-items: center;
  padding: 0 12px;
  transform: translateZ(8px);
}

/* 转轴承托底板：合盖后半段随 --hinge-fold-t 平滑淡出，仅留顶部左右对称双铰链耳 */
.hinge-spine-plate {
  position: absolute;
  inset: 0;
  background: linear-gradient(180deg, #cbc6bc 0%, #ebe9e2 44%, #f4f3ee 66%, #dbd8d0 100%);
  border-left: 1px solid #bdb7ab;
  border-right: 1px solid #bdb7ab;
  box-shadow:
    inset 0 3px 4px rgba(32, 28, 24, 0.22),
    inset 0 -2px 3px rgba(32, 28, 24, 0.12);
  opacity: calc(1 - var(--hinge-fold-t, 0));
  pointer-events: none;
  z-index: 0;
}

.hinge-ear {
  position: relative;
  z-index: 1;
  display: inline-flex;
  align-items: center;
  height: 24px;
  border-radius: 12px 12px 4px 4px;
  overflow: hidden;
  box-shadow: 0 2px 5px rgba(24, 20, 14, 0.24);
  transform: translateY(calc(5px * var(--hinge-fold-t, 0)));
}

.hinge-cap {
  width: 66px;
  height: 24px;
  background: linear-gradient(180deg,
      #dcd9d3 0%,
      #f9f8f5 32%,
      #ffffff 52%,
      #e5e2dc 80%,
      #beb9b0 100%);
  border-top: 1px solid #c5c0b7;
  border-bottom: 1px solid #aba69d;
  box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.92);

  .hinge-ear.left & {
    border-left: 1px solid #beb9b0;
    border-radius: 12px 0 0 4px;
  }

  .hinge-ear.right & {
    border-right: 1px solid #beb9b0;
    border-radius: 0 12px 4px 0;
  }
}

.hinge-knuckle {
  width: 112px;
  height: 24px;
  background: linear-gradient(180deg,
      #8e7356 0%,
      #cfb596 26%,
      #f2e5d5 48%,
      #bb9f7e 76%,
      #7c6348 100%);
  border: 1px solid #8a7054;
  box-shadow:
    inset 2px 0 3px rgba(255, 248, 236, 0.55),
    inset -2px 0 3px rgba(42, 32, 20, 0.3);

  .hinge-ear.left & {
    border-radius: 0 11px 4px 0;
  }

  .hinge-ear.right & {
    border-radius: 11px 0 0 4px;
  }
}

.hinge-bridge {
  position: relative;
  z-index: 1;
  flex: 1;
  height: 13px;
  margin: 0 22px;
  border-radius: 6px;
  background: linear-gradient(180deg, #d7d4cc 0%, #efeee9 55%, #faf9f6 100%);
  box-shadow:
    inset 0 2px 3px rgba(30, 34, 42, 0.2),
    0 1px 0 rgba(255, 255, 255, 0.7);
  opacity: calc(1 - var(--hinge-fold-t, 0));
}

/* 下机身：珍珠白主体 + 顶部拉丝银扬声器面板 + 舒展键盘区 + 底部卡扣槽 */
.wqx-deck {
  background: linear-gradient(180deg, #f7f6f2 0%, #efeee9 62%, #e6e4dd 90%, #dad7cf 100%);
  border-radius: 6px 6px 22px 22px;
  padding: 12px 10px 0;
  border: 1px solid #bfb9ae;
  border-top: none;
  box-shadow:
    inset 0 2px 2px rgba(255, 255, 255, 0.9),
    inset 0 -6px 10px rgba(32, 34, 40, 0.14),
    0 22px 42px rgba(24, 28, 38, 0.22),
    0 6px 14px rgba(24, 28, 38, 0.12);
  position: relative;
  z-index: 2;
  transform: translateZ(2px);
  overflow: hidden;

  .wqx-stage-3d.is-folded & {
    pointer-events: none;
  }
}

/* 合盖过程中投射在下机身键盘面的逐帧动态落影（随上盖前倾从转轴处向下覆盖键盘） */
.deck-fold-shadow {
  position: absolute;
  inset: 0;
  border-radius: inherit;
  background: linear-gradient(180deg,
      rgba(16, 20, 28, 0.62) 0%,
      rgba(16, 20, 28, 0.42) 55%,
      rgba(16, 20, 28, 0.18) 86%,
      rgba(16, 20, 28, 0) 100%);
  transform-origin: top center;
  transform: scaleY(var(--deck-shadow-scale, 0.12));
  opacity: var(--deck-shadow-opacity, 0);
  pointer-events: none;
  z-index: 6;
}

/* 扬声器拉丝银饰板（左侧密集发声孔矩阵 + 右侧哑光蚀刻铭文与指示灯） */
.deck-speaker-panel {
  margin: 0 8px 12px;
  height: 92px;
  padding: 0 32px;
  border-radius: 8px;
  background:
    repeating-linear-gradient(90deg,
      rgba(255, 255, 255, 0.08) 0px,
      rgba(255, 255, 255, 0.08) 1px,
      rgba(0, 0, 0, 0.015) 1px,
      rgba(0, 0, 0, 0.015) 3px),
    linear-gradient(180deg, #e7eaef 0%, #d7dbe2 52%, #c9ced7 100%);
  border: 1px solid #adb3be;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.88),
    inset 0 -2px 3px rgba(28, 34, 44, 0.14),
    0 1px 0 rgba(255, 255, 255, 0.85);
  display: flex;
  align-items: center;
  justify-content: space-between;
}

.speaker-matrix {
  display: grid;
  grid-template-columns: repeat(18, 4px);
  grid-template-rows: repeat(6, 4px);
  gap: 5px 10px;
}

.speaker-hole {
  width: 4px;
  height: 4px;
  border-radius: 50%;
  background: radial-gradient(circle at 40% 35%, #555c68 0%, #232730 78%);
  box-shadow: 0 1px 0 rgba(255, 255, 255, 0.65);
}

.deck-brand-plate {
  display: flex;
  flex-direction: column;
  align-items: flex-end;
  justify-content: center;
  gap: 8px;
}

.plate-url {
  font-family: var(--font-mono);
  font-size: 11px;
  font-weight: 600;
  letter-spacing: 0.14em;
  color: rgba(74, 82, 96, 0.62);
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.7);
}

.plate-model-row {
  display: flex;
  align-items: center;
  gap: 12px;
}

.plate-series {
  font-size: 18px;
  font-weight: 700;
  letter-spacing: 0.16em;
  color: rgba(70, 78, 92, 0.56);
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.72);
}

.plate-model {
  font-family: var(--font-mono);
  font-size: 16px;
  font-weight: 700;
  letter-spacing: 0.08em;
  color: rgba(64, 72, 86, 0.68);
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.72);
}

.power-led {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: #6c727e;
  box-shadow:
    inset 0 1px 2px rgba(0, 0, 0, 0.55),
    0 1px 0 rgba(255, 255, 255, 0.7);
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

/* 下机身底部前唇 + 中央翻盖卡扣插槽（与上盖顶部 .lid-latch 92px 精确上下对称） */
.deck-bottom-chin {
  height: 32px;
  margin: 2px -10px 0;
  padding-bottom: 6px;
  border-radius: 0 0 21px 21px;
  background: linear-gradient(180deg, rgba(232, 230, 223, 0) 0%, rgba(214, 210, 202, 0.75) 68%, #c7c2b8 100%);
  border-top: 1px solid rgba(255, 255, 255, 0.55);
  box-shadow:
    inset 0 -3px 5px rgba(32, 34, 40, 0.16),
    inset 0 1px 0 rgba(255, 255, 255, 0.65);
  display: flex;
  align-items: center;
  justify-content: center;
  position: relative;
}

.deck-latch-slot {
  width: 92px;
  height: 12px;
  padding: 2px 3px;
  border-radius: 4px;
  background: linear-gradient(180deg, #b5b1a8 0%, #d4d1c9 45%, #efede7 100%);
  border: 1px solid #a9a49a;
  box-shadow:
    inset 0 1px 2px rgba(32, 30, 26, 0.35),
    0 1px 0 rgba(255, 255, 255, 0.82);
  display: flex;
  align-items: center;
  justify-content: center;
}

.deck-latch-recess {
  width: 100%;
  height: 100%;
  border-radius: 2px;
  background: linear-gradient(180deg, #272a30 0%, #3d4149 58%, #585d66 100%);
  box-shadow:
    inset 0 2px 3px rgba(0, 0, 0, 0.72),
    inset 0 -1px 0 rgba(255, 255, 255, 0.18);
}

/* ==================== TC800 实机银灰机身 + 米黄条纹屏框外观 ==================== */
.wqx-device.is-tc800 {
  /* 972px 画布 + 24px 玻璃留白 + 54px 左侧丝印栏 + 38px 屏框/银边 = 1088px */
  width: 1088px;

  .wqx-lid {
    background: linear-gradient(180deg, #dde1e7 0%, #c6cbd3 50%, #afb5bf 100%);
    border-color: #7d8490;
    border-radius: 22px 22px 6px 6px;
    padding: 8px 8px 6px;
  }

  .wqx-lid-edge-left,
  .wqx-lid-edge-right {
    background: linear-gradient(180deg, #adb3bd 0%, #d9dde4 48%, #8f96a1 100%);
  }

  .lid-latch {
    width: 72px;
    height: 15px;
    background: linear-gradient(180deg, #aeb4be 0%, #d4d8df 48%, #9aa0aa 100%);
    border-color: #757c87;
  }

  .wqx-lid-inner {
    border-radius: 14px 14px 4px 4px;
    border: 1px solid #9fa5af;
    background: #e9e3bd;
  }

  .tc800-lens {
    padding: 10px 18px 10px 12px;
    border-bottom: none;
    background:
      repeating-linear-gradient(90deg,
        rgba(255, 255, 255, 0.24) 0px,
        rgba(255, 255, 255, 0.24) 4px,
        rgba(202, 188, 128, 0.18) 4px,
        rgba(202, 188, 128, 0.18) 8px),
      linear-gradient(180deg, #f3eec9 0%, #ebe3b6 54%, #e5dca9 100%);
    box-shadow:
      inset 0 2px 3px rgba(255, 255, 255, 0.72),
      inset 0 -2px 4px rgba(132, 122, 82, 0.2);
  }

  .tc800-bezel-top {
    display: flex;
    align-items: baseline;
    gap: 18px;
    padding: 2px 0 8px 64px;
  }

  .tc800-brand-cn {
    font-family:
      'Xingkai SC',
      'STXingkai',
      'Kaiti SC',
      'STKaiti',
      'KaiTi',
      serif;
    font-size: 32px;
    font-weight: 800;
    font-style: italic;
    color: #cc3a25;
    letter-spacing: 0.06em;
    line-height: 1;
    text-shadow: 0 1px 0 rgba(255, 255, 255, 0.65);
  }

  .tc800-brand-url {
    font-family: var(--font-mono);
    font-size: 13px;
    font-weight: 700;
    letter-spacing: 0.08em;
    color: #363c46;
  }

  .tc800-bezel-mid {
    display: flex;
    align-items: stretch;
    gap: 8px;
  }

  .tc800-side-labels {
    width: 44px;
    flex-shrink: 0;
    display: flex;
    flex-direction: column;
    justify-content: flex-start;
    gap: 20px;
    padding-top: 78px;
    font-size: 12.5px;
    font-weight: 700;
    color: #464b54;
    letter-spacing: 0.04em;
    text-align: center;
    line-height: 1.15;
    text-shadow: 0 1px 0 rgba(255, 255, 255, 0.55);
  }

  .lcd-cavity {
    flex: 1;
    border: 4px solid #dce0e6;
    border-radius: 6px;
    box-shadow:
      0 0 0 1px #9da4af,
      0 2px 5px rgba(42, 46, 54, 0.22),
      inset 0 2px 4px rgba(24, 30, 26, 0.18);
  }

  .tc800-bezel-bottom {
    position: relative;
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 12px 110px 4px 52px;
  }

  .tc800-screen-nums {
    width: 100%;
    max-width: 780px;
    display: flex;
    align-items: center;
    justify-content: space-between;
  }

  .tc800-num-badge {
    width: 22px;
    height: 22px;
    border-radius: 6px;
    background: linear-gradient(180deg, #5d626c 0%, #3a3f48 100%);
    color: #f3f5f8;
    font-family: var(--font-mono);
    font-size: 12.5px;
    font-weight: 700;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    box-shadow:
      inset 0 1px 0 rgba(255, 255, 255, 0.28),
      0 1px 1px rgba(255, 255, 255, 0.5);
  }

  .tc800-logo-mark {
    position: absolute;
    right: 6px;
    bottom: 2px;
    display: inline-flex;
    align-items: baseline;
    gap: 2px;
    font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif;
    font-style: italic;
    font-weight: 800;
    line-height: 1;
    text-shadow: 0 1px 0 rgba(255, 255, 255, 0.65);

    .tc-red {
      font-size: 24px;
      color: #c83724;
      letter-spacing: -0.04em;
    }

    .tc-silver {
      font-size: 20px;
      color: #6b717c;
      letter-spacing: 0.02em;
    }
  }

  /* 银灰金属圆柱翻盖转轴 */
  .hinge-spine-plate {
    background: linear-gradient(180deg, #989fa9 0%, #d3d7de 44%, #e5e8ee 66%, #aeb4be 100%);
    border-color: #8b929d;
  }

  .hinge-cap {
    background: linear-gradient(180deg, #b8bec7 0%, #eceff4 36%, #ffffff 52%, #cfd4dc 80%, #9ca2ac 100%);
    border-color: #8f96a1;
  }

  .hinge-knuckle {
    background: linear-gradient(180deg, #8b919c 0%, #cdd2da 28%, #f1f3f7 50%, #b4bac4 76%, #7d838e 100%);
    border-color: #7c828d;
  }

  .hinge-bridge {
    height: 22px;
    margin: 0 8px;
    border-radius: 10px;
    background: linear-gradient(180deg, #8f95a0 0%, #d5d9e0 30%, #f1f3f7 52%, #b6bcc6 78%, #838994 100%);
    border: 1px solid #828894;
  }

  /* 金属银灰阳极氧化下机身 */
  .wqx-deck {
    background: linear-gradient(180deg, #c2c7cf 0%, #b4bac3 48%, #a5acb6 88%, #969da8 100%);
    border-color: #7b828e;
    border-radius: 8px 8px 28px 28px;
    padding: 8px 8px 0;
    box-shadow:
      inset 0 2px 2px rgba(255, 255, 255, 0.72),
      inset 0 -6px 12px rgba(24, 28, 36, 0.24),
      0 22px 42px rgba(24, 28, 38, 0.24),
      0 6px 14px rgba(24, 28, 38, 0.14);
  }

  .deck-bottom-chin {
    height: 30px;
    margin: 2px -8px 0;
    background: linear-gradient(180deg, rgba(164, 170, 180, 0) 0%, rgba(140, 146, 156, 0.78) 70%, #878e99 100%);
    border-top-color: rgba(255, 255, 255, 0.35);
    border-radius: 0 0 26px 26px;
  }

  .deck-latch-slot {
    width: 72px;
    height: 14px;
    background: linear-gradient(180deg, #8b919c 0%, #bcc2ca 50%, #dde1e7 100%);
    border-color: #767d88;
  }
}

/* ==================== TC1000S 实机炭黑银边纯音王机身外观 ==================== */
.wqx-device.is-tc1000 {
  /* 972px 画布 + 26px 玻璃留白边框 + 6px 间距 + 72px 右侧 F1-F4 丝印栏 + 26px 屏框内距 + 24px 银边外框 = 1126px */
  width: 1126px;

  .wqx-lid {
    position: relative;
    background: linear-gradient(180deg, #2b2d31 0%, #1d1f23 55%, #16181b 100%);
    border-color: #121417;
    border-radius: 12px 12px 4px 4px;
    padding: 6px 10px 4px;
    box-shadow:
      inset 0 2px 2px rgba(255, 255, 255, 0.16),
      inset 0 -2px 5px rgba(0, 0, 0, 0.65),
      0 18px 34px rgba(14, 16, 20, 0.32);

    /* 左右实机标志性拉丝银色金属包边导轨 */
    &::before,
    &::after {
      content: '';
      position: absolute;
      top: 10px;
      bottom: 4px;
      width: 10px;
      pointer-events: none;
      z-index: 2;
    }

    &::before {
      left: 0;
      border-radius: 4px 0 0 4px;
      background: linear-gradient(90deg, #a4a49e 0%, #ebeae3 45%, #d6d5ce 78%, #6d6d68 100%);
      box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.85);
    }

    &::after {
      right: 0;
      border-radius: 0 4px 4px 0;
      background: linear-gradient(90deg, #6d6d68 0%, #d6d5ce 22%, #ebeae3 55%, #a4a49e 100%);
      box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.85);
    }
  }

  .wqx-lid-edge-left,
  .wqx-lid-edge-right {
    background: linear-gradient(180deg, #b5b4ad 0%, #e5e4dc 48%, #9a9992 100%);
  }

  .wqx-lid-edge-top {
    background: linear-gradient(90deg, #2c2e32 0%, #3d4046 50%, #2c2e32 100%);
  }

  .lid-latch {
    width: 68px;
    height: 14px;
    background: linear-gradient(180deg, #eef0f2 0%, #d6d8dc 52%, #a6a9b0 100%);
    border-color: #6b6f77;
    border-radius: 5px;
    padding: 2px 6px;

    .lid-latch-hook {
      height: 5px;
      background: linear-gradient(180deg, #ffffff 0%, #d8dadf 100%);
    }

    .lid-latch-cavity {
      display: none;
    }
  }

  .wqx-lid-inner {
    border-radius: 8px 8px 3px 3px;
    border: 1px solid #3c3f46;
    background: #1c1e22;
    box-shadow:
      inset 0 1px 0 rgba(255, 255, 255, 0.14),
      0 1px 2px rgba(0, 0, 0, 0.5);
  }

  .tc1000-lens {
    padding: 10px 10px 8px 16px;
    border-bottom: 1px solid #3c3f45;
    background:
      linear-gradient(180deg, rgba(255, 255, 255, 0.06) 0%, rgba(255, 255, 255, 0) 24%),
      linear-gradient(180deg, #2d2f34 0%, #222428 56%, #1b1d21 100%);
    box-shadow:
      inset 0 1px 0 rgba(255, 255, 255, 0.14),
      inset 0 -2px 4px rgba(0, 0, 0, 0.45);
  }

  .tc1000-bezel-top {
    display: flex;
    align-items: baseline;
    justify-content: space-between;
    padding: 2px 76px 8px 8px;
  }

  .tc1000-brand-left {
    display: inline-flex;
    align-items: baseline;
    gap: 14px;
  }

  .tc1000-brand-cn {
    font-family: 'Xingkai SC', 'STXingkai', 'Kaiti SC', 'STKaiti', 'KaiTi', serif;
    font-size: 32px;
    font-weight: 800;
    color: #f3f4f6;
    letter-spacing: 0.06em;
    line-height: 1;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.72);
  }

  .tc1000-brand-model {
    font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif;
    font-size: 21px;
    font-style: italic;
    font-weight: 900;
    letter-spacing: 0.06em;
    color: #e6e8ec;
    line-height: 1;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.7);
  }

  .tc1000-brand-voice {
    font-size: 16px;
    font-weight: 700;
    letter-spacing: 0.2em;
    color: #e2e4e8;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.65);
  }

  .tc1000-bezel-mid {
    display: flex;
    align-items: stretch;
    gap: 6px;
  }

  .lcd-cavity {
    flex: 0 0 auto;
    border: 1px solid #484b52;
    border-radius: 3px;
    box-shadow:
      0 0 0 1px #101215,
      inset 0 2px 5px rgba(14, 18, 16, 0.25);
  }

  .tc1000-side-labels {
    width: 72px;
    flex-shrink: 0;
    display: flex;
    flex-direction: column;
    justify-content: flex-start;
    gap: 36px;
    padding: 20px 2px 0 4px;
  }

  .tc1000-side-row {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 4px;
    line-height: 1.1;

    span {
      font-size: 11px;
      font-weight: 600;
      color: #a6abb4;
      letter-spacing: 0.02em;
      white-space: nowrap;
    }

    strong {
      font-family: var(--font-mono);
      font-size: 13px;
      font-weight: 800;
      color: #f1f3f6;
      letter-spacing: 0.02em;
      text-shadow: 0 1px 2px rgba(0, 0, 0, 0.6);
    }
  }

  .tc1000-bezel-bottom {
    display: flex;
    flex-direction: column;
    gap: 6px;
    padding-top: 8px;
  }

  /* 9 颗圆白底深色数字编号，与 LCD 底部 1~9 指示条精确垂直对齐 */
  .tc1000-screen-nums {
    padding-left: 222px;
    display: flex;
    align-items: center;
    gap: 58px;
  }

  .tc1000-num-dot {
    width: 22px;
    height: 22px;
    border-radius: 50%;
    background: linear-gradient(180deg, #f8fafc 0%, #e2e6ec 100%);
    color: #1f232a;
    font-family: var(--font-mono);
    font-size: 12.5px;
    font-weight: 800;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    box-shadow:
      0 1px 2px rgba(0, 0, 0, 0.65),
      inset 0 1px 0 rgba(255, 255, 255, 0.95);
  }

  /* 屏底横向细纹装饰带 + 剑桥辞典贴纸 + 纯音王红圈标志 */
  .tc1000-bezel-banner {
    position: relative;
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 8px 46px 6px 26px;
    margin-top: 2px;
    border-radius: 4px;
    background:
      repeating-linear-gradient(180deg,
        rgba(255, 255, 255, 0.07) 0px,
        rgba(255, 255, 255, 0.07) 1px,
        transparent 1px,
        transparent 6px);
  }

  .tc1000-cambridge-group {
    display: inline-flex;
    align-items: center;
    gap: 12px;
  }

  .tc1000-builtin-txt {
    font-size: 14px;
    font-weight: 700;
    letter-spacing: 0.12em;
    color: #e4e7ec;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.7);
  }

  .tc1000-cambridge-sticker {
    display: inline-flex;
    align-items: center;
    gap: 8px;
    padding: 3px 14px 3px 8px;
    border-radius: 14px;
    background: linear-gradient(95deg, #f8fafc 0%, #e0f2fe 36%, #fbcfe8 72%, #f472b6 100%);
    border: 2px solid #f8fafc;
    box-shadow:
      0 2px 6px rgba(0, 0, 0, 0.5),
      inset 0 1px 0 rgba(255, 255, 255, 0.9);
  }

  .cambridge-book-svg {
    flex-shrink: 0;
    filter: drop-shadow(0 1px 1px rgba(0, 0, 0, 0.25));
  }

  .cambridge-text-col {
    display: flex;
    flex-direction: column;
    align-items: center;
    line-height: 1.1;
  }

  .cambridge-title {
    font-size: 15px;
    font-weight: 900;
    letter-spacing: 0.18em;
    color: #1d4ed8;
    text-shadow: 0 1px 0 rgba(255, 255, 255, 0.85);
  }

  .cambridge-sub {
    font-size: 10.5px;
    font-weight: 800;
    letter-spacing: 0.04em;
    color: #831843;
  }

  .tc1000-bezel-chunyw {
    display: inline-flex;
    align-items: center;
    gap: 8px;
  }

  .bezel-chuny-line {
    width: 44px;
    height: 1.8px;
    border-radius: 2px;
    background: linear-gradient(90deg, rgba(226, 228, 234, 0.25) 0%, #dfe2e8 50%, rgba(226, 228, 234, 0.25) 100%);
  }

  .bezel-chuny-char {
    font-family: 'Xingkai SC', 'STXingkai', 'Kaiti SC', 'STKaiti', 'KaiTi', serif;
    font-size: 24px;
    font-weight: 700;
    color: #e4e7ec;
    line-height: 1;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.7);
  }

  .bezel-chuny-yin {
    margin: -4px -2px;
    filter: drop-shadow(0 0 5px rgba(220, 82, 96, 0.3));
  }

  .tc1000-lid-url-bar {
    height: 30px;
    display: flex;
    align-items: center;
    justify-content: center;
    background: linear-gradient(180deg, #25272b 0%, #1c1e22 55%, #15171a 100%);
    border-top: 1px solid rgba(255, 255, 255, 0.08);
    font-family: var(--font-mono);
    font-size: 15px;
    font-weight: 700;
    letter-spacing: 0.06em;
    color: #eef0f3;
    text-shadow: 0 1px 2px rgba(0, 0, 0, 0.75);
  }

  /* 左右银色金属圆柱转轴 + 炭黑中央衔接桥 */
  .hinge-spine-plate {
    background: linear-gradient(180deg, #1b1d21 0%, #2c2f35 45%, #23252a 75%, #16181b 100%);
    border-color: #101215;
  }

  .hinge-cap {
    background: linear-gradient(180deg, #1f2125 0%, #34373e 50%, #181a1e 100%);
    border-color: #121417;
  }

  .hinge-knuckle {
    background: linear-gradient(180deg, #989892 0%, #e5e4dc 28%, #f8f7f2 52%, #c2c1b9 78%, #83837d 100%);
    border-color: #6b6b66;
  }

  .hinge-bridge {
    height: 22px;
    margin: 0 8px;
    border-radius: 6px;
    background: linear-gradient(180deg, #232529 0%, #383b41 36%, #2b2d32 68%, #181a1d 100%);
    border: 1px solid #121417;
    box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.14);
  }

  /* 哑光深炭灰磨砂下机身 */
  .wqx-deck {
    background:
      radial-gradient(circle at 50% 18%, rgba(255, 255, 255, 0.06) 0%, transparent 62%),
      linear-gradient(180deg, #4b4b4e 0%, #3f3f42 46%, #343437 86%, #2a2a2d 100%);
    border-color: #1e1e21;
    border-radius: 6px 6px 18px 18px;
    padding: 8px 10px 0;
    box-shadow:
      inset 0 2px 2px rgba(255, 255, 255, 0.14),
      inset 0 -6px 12px rgba(0, 0, 0, 0.48),
      0 22px 42px rgba(12, 14, 18, 0.34),
      0 6px 14px rgba(12, 14, 18, 0.22);
  }

  .deck-bottom-chin {
    height: 30px;
    margin: 2px -10px 0;
    background: linear-gradient(180deg, rgba(46, 46, 50, 0) 0%, rgba(36, 36, 40, 0.85) 68%, #242428 100%);
    border-top-color: rgba(255, 255, 255, 0.08);
    border-radius: 0 0 16px 16px;
  }

  .deck-latch-slot {
    width: 72px;
    height: 13px;
    background: linear-gradient(180deg, #1b1c1f 0%, #34363c 55%, #4a4d54 100%);
    border-color: #141518;
    box-shadow:
      inset 0 1px 2px rgba(0, 0, 0, 0.8),
      0 1px 0 rgba(255, 255, 255, 0.16);
  }

  .deck-latch-recess {
    background: linear-gradient(180deg, #d7d6cf 0%, #f1f0ea 55%, #b5b4ad 100%);
    box-shadow: inset 0 1px 1px rgba(255, 255, 255, 0.85);
  }
}

/* ==================== 平板与移动端细节适配 ==================== */
@media (max-width: 900px) {
  .chip-name {
    max-width: 140px;
  }
}

@media (max-width: 767px) {
  .stage-topbar {
    min-height: calc(44px + env(safe-area-inset-top));
    padding: env(safe-area-inset-top) 10px 0;
    gap: 6px;
  }

  .topbar-left,
  .topbar-right {
    gap: 6px;
  }

  .label-desktop,
  .chip-name-desktop {
    display: none;
  }

  .label-mobile,
  .chip-name-mobile {
    display: inline;
  }

  .sidebar-trigger {
    height: 30px;
    padding: 0 8px;
    gap: 5px;
    font-size: 12px;
  }

  .active-rom-chip {
    height: 30px;
    padding: 0 8px;
    gap: 5px;
    font-family: var(--font-mono);
    font-size: 11.5px;
    font-weight: 600;
  }

  .chip-name {
    max-width: 84px;
  }

  .boot-status {
    min-width: 0;
    overflow: hidden;
    font-size: 11.5px;
  }

  .boot-status-text {
    max-width: 86px;
    overflow: hidden;
    text-overflow: ellipsis;
  }

  .topbar-save-btn,
  .topbar-fold-btn {
    height: 30px;
    padding: 0 8px;
    gap: 4px;
    font-size: 12px;
  }

  .pwa-install-btn {
    width: 30px;
    height: 30px;
    padding: 0;
    justify-content: center;
  }

  .quick-zoom-bar {
    display: none;
  }

  .stage-viewport {
    padding: 6px 4px calc(6px + env(safe-area-inset-bottom));
  }
}

@media (max-width: 359px) {
  .stage-topbar {
    padding-left: 8px;
    padding-right: 8px;
    gap: 4px;
  }

  .topbar-left,
  .topbar-right {
    gap: 4px;
  }

  .sidebar-trigger {
    width: 30px;
    padding: 0;
    justify-content: center;

    .label-mobile {
      display: none;
    }
  }
}
</style>
