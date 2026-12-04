export type LcdColorPresetId = 'classic-green' | 'crisp-bw' | 'warm-paper' | 'retro-green';

export interface LcdColorPreset {
  id: LcdColorPresetId;
  label: string;
  shortLabel: string;
  description: string;
  rgbScale: [number, number, number];
  cavityBg: string;
  swatchBg: string;
  swatchInk: string;
}

export interface LcdDisplayConfig {
  colorPreset: LcdColorPresetId;
  pixelGap: boolean;
  followSystemBrightness: boolean;
  contrastOffset: number; // [-1.0, +1.0], 0 = 默认
  lcdLatencyLevel: number; // [0, 100], 0 = 关闭, 50 = 标准(45ms), 70 = 柔和(75ms), 85 = 16灰(110ms)
}

export interface LcdLatencyPreset {
  label: string;
  level: number;
  title: string;
}

export const LCD_LATENCY_PRESETS: readonly LcdLatencyPreset[] = [
  { label: '关闭', level: 0, title: '关闭残影，画面零拖影' },
  { label: '标准', level: 50, title: '真机日常手感，快速平移也清晰自然' },
  { label: '柔和', level: 70, title: '兼顾日常阅读与灰度抗抖动' },
  { label: '16灰', level: 85, title: '1000Hz 三阶平滑，专看 16 级软件模拟灰度图' },
] as const;

export interface WqxSystemBrightnessInfo {
  level: number; // 1..max, 0 表示当前机型不支持系统软件亮度
  max: number;   // 16 / 8 / 0
}

export interface WasmLcdBridge {
  setPixelGap: (enabled: boolean) => void;
  setRgbScale: (r: number, g: number, b: number) => void;
  setContrastConfig: (followSystem: boolean, manualOffset: number) => void;
  setLatencyLevel: (level: number) => void;
  getSystemBrightness: () => WqxSystemBrightnessInfo;
  applyConfig: (config: LcdDisplayConfig) => void;
}

export const PREF_LCD_DISPLAY_CONFIG = 'wqxsim:lcdDisplayConfig';

export const LCD_COLOR_PRESETS: readonly LcdColorPreset[] = [
  {
    id: 'classic-green',
    label: '经典墨绿',
    shortLabel: '墨绿',
    description: '还原真机灰绿反光液晶质感',
    rgbScale: [0.92, 0.94, 0.90],
    cavityBg: '#ebf0e6',
    swatchBg: '#dde5d6',
    swatchInk: '#1c241b',
  },
  {
    id: 'crisp-bw',
    label: '纯净黑白',
    shortLabel: '黑白',
    description: '高对比度清晰纯白底黑字',
    rgbScale: [1.0, 1.0, 1.0],
    cavityBg: '#ffffff',
    swatchBg: '#ffffff',
    swatchInk: '#111111',
  },
  {
    id: 'warm-paper',
    label: '护眼暖白',
    shortLabel: '暖白',
    description: '柔和类纸米白底色，久看不刺眼',
    rgbScale: [0.97, 0.95, 0.89],
    cavityBg: '#f7f2e3',
    swatchBg: '#f4ecd8',
    swatchInk: '#262118',
  },
  {
    id: 'retro-green',
    label: '怀旧黄绿',
    shortLabel: '怀旧绿',
    description: '复古掌机式浓郁黄绿液晶',
    rgbScale: [0.81, 0.89, 0.72],
    cavityBg: '#cfe3b8',
    swatchBg: '#c4dcab',
    swatchInk: '#1a2a14',
  },
] as const;

export const DEFAULT_LCD_DISPLAY_CONFIG: LcdDisplayConfig = {
  colorPreset: 'classic-green',
  pixelGap: true,
  followSystemBrightness: true,
  contrastOffset: 0,
  lcdLatencyLevel: 50,
};

const VALID_PRESET_IDS = new Set<string>(LCD_COLOR_PRESETS.map((p) => p.id));

export function getLcdColorPreset(id: LcdColorPresetId): LcdColorPreset {
  return LCD_COLOR_PRESETS.find((p) => p.id === id) ?? LCD_COLOR_PRESETS[0]!;
}

export function clampContrastOffset(val: number): number {
  if (!Number.isFinite(val)) return 0;
  return Math.max(-1, Math.min(1, Math.round(val * 100) / 100));
}

export function clampLatencyLevel(val: number): number {
  if (!Number.isFinite(val)) return DEFAULT_LCD_DISPLAY_CONFIG.lcdLatencyLevel;
  return Math.max(0, Math.min(100, Math.round(val)));
}

/**
 * 将 JS 层的残影程度 (0..100) 映射为 1000Hz 三阶临界阻尼液晶物理时间常数 tau (ms)。
 * - 0: 关闭残影
 * - 50: 45ms（日常真机手感，step t90 ≈ 78ms，快速平移无明显拖影）
 * - 70: 75ms（兼顾日常与灰度）
 * - 85: 110ms（16 级软件模拟灰度稳定显示，波纹 < 2~3%）
 * - 100: 162ms（极强抗闪烁）
 */
export function computeLcdLatencyTau(level: number): {
  enabled: boolean;
  tauMs: number;
} {
  const clamped = clampLatencyLevel(level);
  if (clamped <= 0) {
    return { enabled: false, tauMs: 0 };
  }
  const s = (clamped - 50) / 50; // [-1, +1]
  const tauMs = Math.max(8, Math.min(200, 45 * Math.pow(3.6, s)));
  return { enabled: true, tauMs };
}

export function loadLcdDisplayConfig(): LcdDisplayConfig {
  try {
    const raw = localStorage.getItem(PREF_LCD_DISPLAY_CONFIG);
    if (!raw) return { ...DEFAULT_LCD_DISPLAY_CONFIG };
    const parsed = JSON.parse(raw) as Partial<LcdDisplayConfig> & { lcdLatency?: boolean };
    const colorPreset: LcdColorPresetId =
      typeof parsed.colorPreset === 'string' && VALID_PRESET_IDS.has(parsed.colorPreset)
        ? (parsed.colorPreset as LcdColorPresetId)
        : DEFAULT_LCD_DISPLAY_CONFIG.colorPreset;
    let lcdLatencyLevel = DEFAULT_LCD_DISPLAY_CONFIG.lcdLatencyLevel;
    if (typeof parsed.lcdLatencyLevel === 'number') {
      lcdLatencyLevel = clampLatencyLevel(parsed.lcdLatencyLevel);
    } else if (typeof parsed.lcdLatency === 'boolean') {
      lcdLatencyLevel = parsed.lcdLatency ? 50 : 0;
    }
    return {
      colorPreset,
      pixelGap: typeof parsed.pixelGap === 'boolean' ? parsed.pixelGap : DEFAULT_LCD_DISPLAY_CONFIG.pixelGap,
      followSystemBrightness:
        typeof parsed.followSystemBrightness === 'boolean'
          ? parsed.followSystemBrightness
          : DEFAULT_LCD_DISPLAY_CONFIG.followSystemBrightness,
      contrastOffset:
        typeof parsed.contrastOffset === 'number'
          ? clampContrastOffset(parsed.contrastOffset)
          : DEFAULT_LCD_DISPLAY_CONFIG.contrastOffset,
      lcdLatencyLevel,
    };
  } catch {
    return { ...DEFAULT_LCD_DISPLAY_CONFIG };
  }
}

export function saveLcdDisplayConfig(config: LcdDisplayConfig): void {
  try {
    localStorage.setItem(PREF_LCD_DISPLAY_CONFIG, JSON.stringify(config));
  } catch {
    // ignore storage quota / private mode errors
  }
}

export function createWasmLcdBridge(instance: any): WasmLcdBridge | null {
  if (!instance || typeof instance.cwrap !== 'function') return null;
  try {
    const setPixelGapRaw = instance.cwrap('set_lcd_pixel_gap', null, ['number']) as (enabled: number) => void;
    const setRgbScaleRaw = instance.cwrap('set_lcd_rgb_scale', null, ['number', 'number', 'number']) as (
      r: number,
      g: number,
      b: number
    ) => void;
    const setContrastConfigRaw = instance.cwrap('set_lcd_contrast_config', null, ['number', 'number']) as (
      followSystem: number,
      manualOffset: number
    ) => void;
    const setLatencyTauRaw = instance.cwrap('set_lcd_latency_tau', null, ['number', 'number']) as (
      enabled: number,
      tauMs: number
    ) => void;
    const getSysBrightRaw = instance.cwrap('get_wqx_system_brightness', 'number', []) as () => number;
    const getSysBrightMaxRaw = instance.cwrap('get_wqx_system_brightness_max', 'number', []) as () => number;

    const bridge: WasmLcdBridge = {
      setPixelGap(enabled: boolean) {
        setPixelGapRaw(enabled ? 1 : 0);
      },
      setRgbScale(r: number, g: number, b: number) {
        setRgbScaleRaw(r, g, b);
      },
      setContrastConfig(followSystem: boolean, manualOffset: number) {
        setContrastConfigRaw(followSystem ? 1 : 0, clampContrastOffset(manualOffset));
      },
      setLatencyLevel(level: number) {
        const { enabled, tauMs } = computeLcdLatencyTau(level);
        setLatencyTauRaw(enabled ? 1 : 0, tauMs);
      },
      getSystemBrightness(): WqxSystemBrightnessInfo {
        return {
          level: getSysBrightRaw(),
          max: getSysBrightMaxRaw(),
        };
      },
      applyConfig(config: LcdDisplayConfig) {
        const preset = getLcdColorPreset(config.colorPreset);
        bridge.setPixelGap(config.pixelGap);
        bridge.setRgbScale(preset.rgbScale[0], preset.rgbScale[1], preset.rgbScale[2]);
        bridge.setContrastConfig(config.followSystemBrightness, config.contrastOffset);
        bridge.setLatencyLevel(config.lcdLatencyLevel);
      },
    };
    return bridge;
  } catch (err) {
    console.warn('[LCD] 绑定 WASM 屏幕配置接口失败:', err);
    return null;
  }
}
