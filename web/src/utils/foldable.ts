export type FoldablePosture = 'none' | 'outer' | 'inner' | 'tabletop';
export type FoldableOverrideMode = 'auto' | 'outer' | 'inner';
export type FoldableDetectionSource =
  | 'none'
  | 'override'
  | 'posture-api'
  | 'viewport-segments'
  | 'device-profile'
  | 'screen-transition';

export interface ViewportSegmentSplit {
  orientation: 'vertical' | 'horizontal';
  topHeight: number;
  creaseTop: number;
  creaseHeight: number;
  bottomHeight: number;
}

export interface FoldableState {
  isFoldable: boolean;
  posture: FoldablePosture;
  deviceName: string;
  source: FoldableDetectionSource;
  physicalWidth: number;
  physicalHeight: number;
  cssWidth: number;
  cssHeight: number;
  dpr: number;
  split: ViewportSegmentSplit | null;
}

interface ScreenDimensionSpec {
  short: number;
  long: number;
  tolerance: number;
  /** 典型逻辑像素倍率（例如 Retina @3x），用于在部分浏览器上报不同 DPR 时通过逻辑尺寸辅助识别 */
  dprHint?: number;
}

interface FoldableProfile {
  name: string;
  /** 仅填写不会与常规直板手机冲突的独特外屏物理分辨率 */
  outer?: ScreenDimensionSpec[];
  /** 独特内屏物理分辨率 */
  inner: ScreenDimensionSpec[];
  /** 允许在桌面 DevTools 模拟器中无需 coarse pointer 也能匹配的机型 */
  allowDevtoolsMatch?: boolean;
}

interface LearnedScreenSignature {
  short: number;
  long: number;
  area: number;
}

interface LearnedFoldableRecord {
  outer: LearnedScreenSignature;
  inner: LearnedScreenSignature;
  updatedAt: number;
}

interface DevicePostureLike extends EventTarget {
  readonly type: 'continuous' | 'folded';
}

interface ViewportWithSegments {
  readonly segments?: readonly DOMRect[] | null;
}

const PREF_LEARNED_FOLDABLE = 'wqxsim:learnedFoldableScreens';
const PREF_LAST_SCREEN_SIG = 'wqxsim:lastTouchScreenSig';

/**
 * 常见折叠屏物理分辨率指纹表（短边 × 长边，旋转无关）
 * - iPhone Duo：外屏 5.4" 1398 × 2034 (460 ppi, @3x -> 466 × 678)，内屏 7.6" 1878 × 2670 (430 ppi, @3x -> 626 × 890)
 * - 其他常见大折/小折设备：仅收录与直板机不重叠的独特分辨率；与直板机重叠的外屏由运行时切屏学习 + W3C API 自动识别
 */
const FOLDABLE_PROFILES: FoldableProfile[] = [
  {
    name: 'iPhone Duo',
    outer: [{ short: 1398, long: 2034, tolerance: 24, dprHint: 3 }],
    inner: [{ short: 1878, long: 2670, tolerance: 28, dprHint: 3 }],
    allowDevtoolsMatch: true,
  },
  {
    name: 'Galaxy Z Fold 6',
    outer: [{ short: 968, long: 2376, tolerance: 20 }],
    inner: [{ short: 1856, long: 2160, tolerance: 24 }],
    allowDevtoolsMatch: true,
  },
  {
    name: 'Galaxy Z Fold 4/5',
    outer: [{ short: 904, long: 2316, tolerance: 20 }],
    inner: [{ short: 1812, long: 2176, tolerance: 24 }],
    allowDevtoolsMatch: true,
  },
  {
    name: 'Galaxy Z Flip 外屏',
    outer: [{ short: 720, long: 748, tolerance: 24 }],
    inner: [],
    allowDevtoolsMatch: true,
  },
  {
    name: 'Pixel Fold',
    outer: [{ short: 1080, long: 2092, tolerance: 18 }],
    inner: [{ short: 1840, long: 2208, tolerance: 24 }],
    allowDevtoolsMatch: true,
  },
  {
    name: 'Pixel 9 Pro Fold',
    inner: [{ short: 2076, long: 2152, tolerance: 24 }],
  },
  {
    name: 'Huawei Mate X',
    inner: [
      { short: 2224, long: 2496, tolerance: 28 },
      { short: 2240, long: 2440, tolerance: 28 },
    ],
  },
  {
    name: 'OPPO Find N3 / OnePlus Open',
    inner: [{ short: 2268, long: 2440, tolerance: 24 }],
  },
  {
    name: 'Honor Magic V',
    inner: [{ short: 2156, long: 2344, tolerance: 24 }],
  },
  {
    name: 'Xiaomi Mix Fold',
    inner: [
      { short: 1916, long: 2160, tolerance: 24 },
      { short: 2224, long: 2488, tolerance: 24 },
    ],
  },
];

function matchDimensionSpec(short: number, long: number, spec: ScreenDimensionSpec): boolean {
  return Math.abs(short - spec.short) <= spec.tolerance && Math.abs(long - spec.long) <= spec.tolerance;
}

function isTouchCapableEnvironment(): boolean {
  if (typeof window === 'undefined') return false;
  const coarse = window.matchMedia?.('(pointer: coarse)').matches ?? false;
  const hasTouch = (typeof navigator !== 'undefined' && navigator.maxTouchPoints > 0) || 'ontouchstart' in window;
  return coarse || hasTouch;
}

function getDevicePostureApi(): DevicePostureLike | null {
  if (typeof navigator === 'undefined') return null;
  const nav = navigator as Navigator & { devicePosture?: DevicePostureLike };
  if (nav.devicePosture && typeof nav.devicePosture.type === 'string') {
    return nav.devicePosture;
  }
  return null;
}

function readViewportSegments(): ViewportSegmentSplit | null {
  if (typeof window === 'undefined') return null;

  const winWithViewport = window as Window & {
    viewport?: ViewportWithSegments;
    visualViewport?: (VisualViewport & ViewportWithSegments) | null;
  };
  const segments = winWithViewport.viewport?.segments ?? winWithViewport.visualViewport?.segments;

  if (segments && segments.length >= 2) {
    const sortedByTop = Array.from(segments).sort((a, b) => a.top - b.top);
    const first = sortedByTop[0]!;
    const second = sortedByTop[1]!;

    // 上下双分屏（物理折痕水平横贯，最契合文曲星上屏 + 下键盘形态）
    if (second.top >= first.bottom - 2) {
      return {
        orientation: 'vertical',
        topHeight: first.height,
        creaseTop: first.bottom,
        creaseHeight: Math.max(0, second.top - first.bottom),
        bottomHeight: second.height,
      };
    }

    // 左右双分屏（书本式横向展开）
    const sortedByLeft = Array.from(segments).sort((a, b) => a.left - b.left);
    if (sortedByLeft[1]!.left >= sortedByLeft[0]!.right - 2) {
      return {
        orientation: 'horizontal',
        topHeight: 0,
        creaseTop: 0,
        creaseHeight: Math.max(0, sortedByLeft[1]!.left - sortedByLeft[0]!.right),
        bottomHeight: 0,
      };
    }
  }

  // 回退检查 CSS 媒体查询（部分浏览器仅暴露 MQ 而不暴露 JS segments）
  if (window.matchMedia?.('(vertical-viewport-segments: 2)').matches) {
    const half = Math.round(window.innerHeight / 2);
    return {
      orientation: 'vertical',
      topHeight: half,
      creaseTop: half,
      creaseHeight: 0,
      bottomHeight: window.innerHeight - half,
    };
  }
  if (window.matchMedia?.('(horizontal-viewport-segments: 2)').matches) {
    return {
      orientation: 'horizontal',
      topHeight: 0,
      creaseTop: 0,
      creaseHeight: 0,
      bottomHeight: 0,
    };
  }

  return null;
}

function readJsonStorage<T>(key: string): T | null {
  try {
    const raw = localStorage.getItem(key);
    if (!raw) return null;
    return JSON.parse(raw) as T;
  } catch {
    return null;
  }
}

function writeJsonStorage(key: string, value: unknown) {
  try {
    localStorage.setItem(key, JSON.stringify(value));
  } catch {
    // ignore storage quota / private mode
  }
}

function isSameSignature(a: LearnedScreenSignature, b: LearnedScreenSignature): boolean {
  const shortTol = Math.max(24, Math.round(Math.min(a.short, b.short) * 0.06));
  const longTol = Math.max(24, Math.round(Math.min(a.long, b.long) * 0.06));
  return Math.abs(a.short - b.short) <= shortTol && Math.abs(a.long - b.long) <= longTol;
}

function isDistinctFoldableScreenPair(a: LearnedScreenSignature, b: LearnedScreenSignature): boolean {
  const smallerShort = Math.min(a.short, b.short);
  const largerShort = Math.max(a.short, b.short);
  const smallerArea = Math.min(a.area, b.area);
  const largerArea = Math.max(a.area, b.area);
  if (smallerShort <= 0 || smallerArea <= 0) return false;
  // 直板手机旋转横竖屏时 min(w,h) 不变；折叠屏切内外屏时物理短边与面积都会明显跳变
  const shortRatio = largerShort / smallerShort;
  const areaRatio = largerArea / smallerArea;
  return shortRatio >= 1.18 && areaRatio >= 1.25;
}

function updateAndMatchLearnedFoldable(
  physShort: number,
  physLong: number
): { posture: 'outer' | 'inner'; deviceName: string } | null {
  if (!isTouchCapableEnvironment()) return null;
  if (physShort < 400 || physLong < 400) return null;

  const currentSig: LearnedScreenSignature = {
    short: physShort,
    long: physLong,
    area: physShort * physLong,
  };

  const learned = readJsonStorage<LearnedFoldableRecord>(PREF_LEARNED_FOLDABLE);
  if (learned && learned.outer && learned.inner) {
    if (isSameSignature(currentSig, learned.outer)) {
      return { posture: 'outer', deviceName: '折叠屏设备' };
    }
    if (isSameSignature(currentSig, learned.inner)) {
      return { posture: 'inner', deviceName: '折叠屏设备' };
    }
  }

  // 与上次记录的物理屏幕尺寸对比：若短边与面积均发生大幅变化，说明该触控设备具备内外双屏
  const prevSig = readJsonStorage<LearnedScreenSignature>(PREF_LAST_SCREEN_SIG);
  writeJsonStorage(PREF_LAST_SCREEN_SIG, currentSig);

  if (prevSig && isDistinctFoldableScreenPair(prevSig, currentSig)) {
    const outer = prevSig.area < currentSig.area ? prevSig : currentSig;
    const inner = prevSig.area < currentSig.area ? currentSig : prevSig;
    writeJsonStorage(PREF_LEARNED_FOLDABLE, {
      outer,
      inner,
      updatedAt: Date.now(),
    } satisfies LearnedFoldableRecord);

    return {
      posture: currentSig === outer ? 'outer' : 'inner',
      deviceName: '折叠屏设备',
    };
  }

  return null;
}

function matchKnownFoldableProfile(
  physShort: number,
  physLong: number,
  cssShort: number,
  cssLong: number,
  dpr: number
): { posture: 'outer' | 'inner'; deviceName: string } | null {
  const isTouch = isTouchCapableEnvironment();

  for (const profile of FOLDABLE_PROFILES) {
    if (!isTouch && !profile.allowDevtoolsMatch) continue;

    if (profile.outer) {
      for (const spec of profile.outer) {
        if (matchDimensionSpec(physShort, physLong, spec)) {
          return { posture: 'outer', deviceName: profile.name };
        }
        if (
          spec.dprHint &&
          dpr >= 2 &&
          matchDimensionSpec(Math.round(cssShort * spec.dprHint), Math.round(cssLong * spec.dprHint), spec)
        ) {
          return { posture: 'outer', deviceName: profile.name };
        }
      }
    }

    for (const spec of profile.inner) {
      if (matchDimensionSpec(physShort, physLong, spec)) {
        return { posture: 'inner', deviceName: profile.name };
      }
      if (
        spec.dprHint &&
        dpr >= 2 &&
        matchDimensionSpec(Math.round(cssShort * spec.dprHint), Math.round(cssLong * spec.dprHint), spec)
      ) {
        return { posture: 'inner', deviceName: profile.name };
      }
    }
  }

  return null;
}

/**
 * 综合检测当前设备是否为折叠屏及其内外屏/悬停姿态
 */
export function detectFoldableState(overrideMode: FoldableOverrideMode = 'auto'): FoldableState {
  if (typeof window === 'undefined') {
    return {
      isFoldable: false,
      posture: 'none',
      deviceName: '',
      source: 'none',
      physicalWidth: 0,
      physicalHeight: 0,
      cssWidth: 0,
      cssHeight: 0,
      dpr: 1,
      split: null,
    };
  }

  const dpr = window.devicePixelRatio || 1;
  const screenW = window.screen?.width || window.innerWidth;
  const screenH = window.screen?.height || window.innerHeight;
  const cssShort = Math.min(screenW, screenH);
  const cssLong = Math.max(screenW, screenH);
  const physShort = Math.round(cssShort * dpr);
  const physLong = Math.round(cssLong * dpr);
  const split = readViewportSegments();

  const baseInfo = {
    physicalWidth: Math.round(screenW * dpr),
    physicalHeight: Math.round(screenH * dpr),
    cssWidth: screenW,
    cssHeight: screenH,
    dpr,
    split,
  };

  // 手动模拟/强制模式（便于在任意设备上预览或手动覆盖）
  if (overrideMode === 'outer') {
    return {
      ...baseInfo,
      isFoldable: true,
      posture: 'outer',
      deviceName: '模拟外屏',
      source: 'override',
      split: null,
    };
  }
  if (overrideMode === 'inner') {
    return {
      ...baseInfo,
      isFoldable: true,
      posture: 'inner',
      deviceName: '模拟内屏',
      source: 'override',
    };
  }

  // 第 1 层：标准 W3C Viewport Segments / Device Posture API（支持真机悬停/物理折痕上下分屏）
  const postureApi = getDevicePostureApi();
  const isPostureFolded =
    postureApi?.type === 'folded' || (window.matchMedia?.('(device-posture: folded)').matches ?? false);

  if (split?.orientation === 'vertical') {
    const profileHit = matchKnownFoldableProfile(physShort, physLong, cssShort, cssLong, dpr);
    return {
      ...baseInfo,
      isFoldable: true,
      posture: 'tabletop',
      deviceName: profileHit?.deviceName || '折叠屏设备',
      source: 'viewport-segments',
    };
  }

  if (isPostureFolded) {
    const profileHit = matchKnownFoldableProfile(physShort, physLong, cssShort, cssLong, dpr);
    // 处于半折悬停态（桌面笔记本式）：若横屏或高宽比接近，视为上下分屏悬停态
    const isLandscapeOrSquare = window.innerWidth >= window.innerHeight * 0.85;
    return {
      ...baseInfo,
      isFoldable: true,
      posture: isLandscapeOrSquare ? 'tabletop' : 'inner',
      deviceName: profileHit?.deviceName || '折叠屏设备',
      source: 'posture-api',
    };
  }

  // 第 2 层：已知折叠屏机型物理分辨率指纹（如 iPhone Duo 外屏 1398×2034 / 内屏 1878×2670）
  const profileHit = matchKnownFoldableProfile(physShort, physLong, cssShort, cssLong, dpr);
  if (profileHit) {
    return {
      ...baseInfo,
      isFoldable: true,
      posture: profileHit.posture,
      deviceName: profileHit.deviceName,
      source: 'device-profile',
    };
  }

  // 水平双分屏（书本展开态）
  if (split?.orientation === 'horizontal') {
    return {
      ...baseInfo,
      isFoldable: true,
      posture: 'inner',
      deviceName: '折叠屏设备',
      source: 'viewport-segments',
    };
  }

  // 第 3 层：运行时内外屏切换动态学习（覆盖任意未列名折叠屏手机）
  const learnedHit = updateAndMatchLearnedFoldable(physShort, physLong);
  if (learnedHit) {
    return {
      ...baseInfo,
      isFoldable: true,
      posture: learnedHit.posture,
      deviceName: learnedHit.deviceName,
      source: 'screen-transition',
    };
  }

  return {
    ...baseInfo,
    isFoldable: false,
    posture: 'none',
    deviceName: '',
    source: 'none',
  };
}

/**
 * 订阅折叠屏姿态、屏幕方向与分屏片段变化事件
 */
export function subscribeFoldableChanges(onChange: () => void): () => void {
  if (typeof window === 'undefined') return () => {};

  const cleanups: Array<() => void> = [];

  const postureApi = getDevicePostureApi();
  if (postureApi) {
    postureApi.addEventListener('change', onChange);
    cleanups.push(() => postureApi.removeEventListener('change', onChange));
  }

  if (window.screen?.orientation) {
    window.screen.orientation.addEventListener('change', onChange);
    cleanups.push(() => window.screen.orientation.removeEventListener('change', onChange));
  }

  window.addEventListener('orientationchange', onChange);
  cleanups.push(() => window.removeEventListener('orientationchange', onChange));

  const queries = [
    '(device-posture: folded)',
    '(vertical-viewport-segments: 2)',
    '(horizontal-viewport-segments: 2)',
  ];
  for (const q of queries) {
    try {
      const mql = window.matchMedia(q);
      if (typeof mql.addEventListener === 'function') {
        mql.addEventListener('change', onChange);
        cleanups.push(() => mql.removeEventListener('change', onChange));
      }
    } catch {
      // ignore unsupported media query syntax
    }
  }

  return () => {
    for (const fn of cleanups) {
      fn();
    }
  };
}
