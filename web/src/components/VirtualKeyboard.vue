<template>
  <!-- 上翻盖下沿：ON/OFF 与 F1-F4 银色硬件条形按键 -->
  <div v-if="section === 'lid'" class="lid-control-bar">
    <div class="lid-trim-line top-line"></div>
    <div class="lid-channel-band" aria-hidden="true"></div>
    <div class="lid-keys-grid">
      <div class="lid-key-slot lid-power-slot">
        <span class="lid-key-caption">ON/OFF</span>
        <button
          type="button"
          class="lid-hw-btn lid-power-btn"
          :class="{ pressed: pressedKeys.has('lid-0') }"
          aria-label="ON/OFF"
          @pointerdown.prevent="handlePointerDown(lidKeys[0]!, 'lid-0')"
          @pointerup.prevent="handlePointerUp(lidKeys[0]!, 'lid-0')"
          @pointercancel="handlePointerUp(lidKeys[0]!, 'lid-0')"
          @pointerleave="handlePointerUp(lidKeys[0]!, 'lid-0')"
        >
          <span class="hw-btn-pill"><span class="hw-btn-slit"></span></span>
        </button>
      </div>

      <div class="lid-spacer" aria-hidden="true"></div>

      <div
        v-for="(key, idx) in lidKeys.slice(1)"
        :key="key.label"
        class="lid-key-slot"
      >
        <span class="lid-key-caption">
          <strong>{{ key.label }}</strong>
          <span v-if="key.superscript" class="lid-key-sub">{{ key.superscript }}</span>
        </span>
        <button
          type="button"
          class="lid-hw-btn"
          :class="{ pressed: pressedKeys.has(`lid-${idx + 1}`) }"
          :aria-label="`${key.label} ${key.superscript}`"
          @pointerdown.prevent="handlePointerDown(key, `lid-${idx + 1}`)"
          @pointerup.prevent="handlePointerUp(key, `lid-${idx + 1}`)"
          @pointercancel="handlePointerUp(key, `lid-${idx + 1}`)"
          @pointerleave="handlePointerUp(key, `lid-${idx + 1}`)"
        >
          <span class="hw-btn-pill"><span class="hw-btn-slit"></span></span>
        </button>
      </div>
    </div>
  </div>

  <!-- 下机身主键盘区 -->
  <div v-else class="virtual-keyboard" :class="{ 'is-tc800': isTc800 }">
    <!-- 顶排功能小键（发音/报时 + RESET孔 + 机型快捷键） -->
    <div class="keyboard-row fun-row">
      <div
        v-for="(key, colIndex) in activeFunRow"
        :key="`fun-${colIndex}`"
        class="key-cell fun-cell"
      >
        <template v-if="key.label">
          <span class="deck-sup fun-sup">{{ key.superscript || '\u00A0' }}</span>
          <div class="key-well fun-well">
            <button
              type="button"
              class="virtual-key"
              :class="[...(key.classes || []), { pressed: pressedKeys.has(`fun-${colIndex}`) }]"
              @pointerdown.prevent="handlePointerDown(key, `fun-${colIndex}`)"
              @pointerup.prevent="handlePointerUp(key, `fun-${colIndex}`)"
              @pointercancel="handlePointerUp(key, `fun-${colIndex}`)"
              @pointerleave="handlePointerUp(key, `fun-${colIndex}`)"
            >
              <span class="key-label">{{ key.label }}</span>
            </button>
          </div>
        </template>
        <div v-else class="reset-pinhole-cell" aria-hidden="true">
          <span class="reset-caption">RESET</span>
          <span class="reset-hole"></span>
        </div>
      </div>
    </div>

    <!-- TC800 独立数字键排（1~0） -->
    <div v-if="isTc800" class="keyboard-row tc800-num-row">
      <div
        v-for="(key, colIndex) in tc800NumRow"
        :key="`tcnum-${colIndex}`"
        class="key-cell"
      >
        <div class="key-well fun-well">
          <button
            type="button"
            class="virtual-key tc800-digit-key"
            :class="{ pressed: pressedKeys.has(`tcnum-${colIndex}`) }"
            @pointerdown.prevent="handlePointerDown(key, `tcnum-${colIndex}`)"
            @pointerup.prevent="handlePointerUp(key, `tcnum-${colIndex}`)"
            @pointercancel="handlePointerUp(key, `tcnum-${colIndex}`)"
            @pointerleave="handlePointerUp(key, `tcnum-${colIndex}`)"
          >
            <span class="key-label">{{ key.label }}</span>
          </button>
        </div>
      </div>
    </div>

    <!-- 主字母、数字与导航键区（4 行） -->
    <div v-for="(row, rowIndex) in activeMainRows" :key="rowIndex" class="keyboard-row main-row">
      <div
        v-for="(key, colIndex) in row"
        :key="`${rowIndex}-${colIndex}`"
        class="key-cell"
      >
        <span class="deck-sup">{{ key.superscript || '\u00A0' }}</span>
        <div class="key-well">
          <button
            type="button"
            class="virtual-key"
            :class="[...(key.classes || []), { pressed: pressedKeys.has(`${rowIndex}-${colIndex}`) }]"
            @pointerdown.prevent="handlePointerDown(key, `${rowIndex}-${colIndex}`)"
            @pointerup.prevent="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
            @pointercancel="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
            @pointerleave="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
          >
            <template v-if="key.classes?.includes('num-key')">
              <span class="key-label">{{ key.label }}</span>
              <span class="num-badge">{{ key.subscript }}</span>
            </template>
            <template v-else-if="key.icon">
              <span class="key-icon" :aria-label="key.label">
                <svg v-if="key.icon === 'pgup'" viewBox="0 0 16 16" width="16" height="16" fill="currentColor" aria-hidden="true">
                  <polygon points="8,1.5 14,7 2,7" />
                  <polygon points="8,8.5 14,14 2,14" />
                </svg>
                <svg v-else-if="key.icon === 'pgdn'" viewBox="0 0 16 16" width="16" height="16" fill="currentColor" aria-hidden="true">
                  <polygon points="2,2 14,2 8,7.5" />
                  <polygon points="2,9 14,9 8,14.5" />
                </svg>
                <svg v-else-if="key.icon === 'up'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                  <polygon points="8,3 14,13 2,13" />
                </svg>
                <svg v-else-if="key.icon === 'down'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                  <polygon points="2,3 14,3 8,13" />
                </svg>
                <svg v-else-if="key.icon === 'left'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                  <rect x="2" y="3" width="2" height="10" rx="0.5" />
                  <polygon points="13.5,2.5 5.5,8 13.5,13.5" />
                </svg>
                <svg v-else-if="key.icon === 'right'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                  <polygon points="2.5,2.5 10.5,8 2.5,13.5" />
                  <rect x="12" y="3" width="2" height="10" rx="0.5" />
                </svg>
              </span>
              <span v-if="key.subscript" class="key-subscript">{{ key.subscript }}</span>
            </template>
            <template v-else>
              <span class="key-label">{{ key.label }}</span>
              <span v-if="key.subscript" class="key-subscript">{{ key.subscript }}</span>
            </template>
          </button>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed, reactive } from 'vue';

const props = withDefaults(
  defineProps<{
    wasmInstance?: Record<string, any> | null;
    section?: 'lid' | 'deck';
    model?: string;
  }>(),
  {
    wasmInstance: null,
    section: 'deck',
    model: 'nc2000',
  }
);

const isTc800 = computed(() => props.model === 'tc800');
const pressedKeys = reactive(new Set<string>());

type NavIcon = 'pgup' | 'pgdn' | 'up' | 'down' | 'left' | 'right';

interface KeyData {
  label: string;
  subscript: string;
  superscript: string;
  sdlKeys: string[];
  classes?: string[];
  icon?: NavIcon;
}

// SDL 键码映射
const SDLKeycodes: Record<string, number> = {
  SDLK_F1: 0x4000003A,
  SDLK_F2: 0x4000003B,
  SDLK_F3: 0x4000003C,
  SDLK_F4: 0x4000003D,
  SDLK_F5: 0x4000003E,
  SDLK_F6: 0x4000003F,
  SDLK_F7: 0x40000040,
  SDLK_F8: 0x40000041,
  SDLK_F9: 0x40000042,
  SDLK_F10: 0x40000043,
  SDLK_F11: 0x40000044,
  SDLK_F12: 0x40000045,
  SDLK_ESCAPE: 0x0000001B,
  SDLK_1: 0x00000031,
  SDLK_2: 0x00000032,
  SDLK_3: 0x00000033,
  SDLK_4: 0x00000034,
  SDLK_5: 0x00000035,
  SDLK_6: 0x00000036,
  SDLK_7: 0x00000037,
  SDLK_8: 0x00000038,
  SDLK_9: 0x00000039,
  SDLK_0: 0x00000030,
  SDLK_MINUS: 0x0000002D,
  SDLK_EQUALS: 0x0000003D,
  SDLK_BACKSPACE: 0x00000008,
  SDLK_TAB: 0x00000009,
  SDLK_q: 0x00000071,
  SDLK_w: 0x00000077,
  SDLK_e: 0x00000065,
  SDLK_r: 0x00000072,
  SDLK_t: 0x00000074,
  SDLK_y: 0x00000079,
  SDLK_u: 0x00000075,
  SDLK_i: 0x00000069,
  SDLK_o: 0x0000006F,
  SDLK_p: 0x00000070,
  SDLK_LEFTBRACKET: 0x0000005B,
  SDLK_RIGHTBRACKET: 0x0000005D,
  SDLK_RETURN: 0x0000000D,
  SDLK_a: 0x00000061,
  SDLK_s: 0x00000073,
  SDLK_d: 0x00000064,
  SDLK_f: 0x00000066,
  SDLK_g: 0x00000067,
  SDLK_h: 0x00000068,
  SDLK_j: 0x0000006A,
  SDLK_k: 0x0000006B,
  SDLK_l: 0x0000006C,
  SDLK_SEMICOLON: 0x0000003B,
  SDLK_QUOTE: 0x00000027,
  SDLK_BACKSLASH: 0x0000005C,
  SDLK_z: 0x0000007A,
  SDLK_x: 0x00000078,
  SDLK_c: 0x00000063,
  SDLK_v: 0x00000076,
  SDLK_b: 0x00000062,
  SDLK_n: 0x0000006E,
  SDLK_m: 0x0000006D,
  SDLK_COMMA: 0x0000002C,
  SDLK_PERIOD: 0x0000002E,
  SDLK_SLASH: 0x0000002F,
  SDLK_SPACE: 0x00000020,
  SDLK_UP: 0x40000052,
  SDLK_DOWN: 0x40000051,
  SDLK_LEFT: 0x40000050,
  SDLK_RIGHT: 0x4000004F,
  SDLK_LSHIFT: 0x00000100,
  SDLK_RSHIFT: 0x00000101,
};

// 上翻盖下沿按键
const lidKeys: KeyData[] = [
  { label: 'ON/OFF', subscript: '', superscript: '', sdlKeys: ['SDLK_F12'] },
  { label: 'F1', subscript: '', superscript: '插入', sdlKeys: ['SDLK_F1'] },
  { label: 'F2', subscript: '', superscript: '删除', sdlKeys: ['SDLK_F2'] },
  { label: 'F3', subscript: '', superscript: '查找', sdlKeys: ['SDLK_F3'] },
  { label: 'F4', subscript: '', superscript: '修改', sdlKeys: ['SDLK_F4'] },
];

const emptyKey: KeyData = { label: '', subscript: '', superscript: '', sdlKeys: [] };

// 下机身第一排功能键（冰蓝发音键 + RESET + 淡绿功能键）
const funRow: KeyData[] = [
  { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'], classes: ['fun-key', 'fun-sky'] },
  { label: '报时', subscript: '', superscript: '', sdlKeys: ['SDLK_QUOTE'], classes: ['fun-key', 'fun-sky'] },
  emptyKey,
  { label: '英汉', subscript: '', superscript: '汉英', sdlKeys: ['SDLK_F5'], classes: ['fun-key', 'fun-sage'] },
  { label: '名片', subscript: '', superscript: '通讯', sdlKeys: ['SDLK_F6'], classes: ['fun-key', 'fun-sage'] },
  { label: '计算', subscript: '', superscript: '换算', sdlKeys: ['SDLK_F7'], classes: ['fun-key', 'fun-sage'] },
  { label: '行程', subscript: '', superscript: '记事', sdlKeys: ['SDLK_F8'], classes: ['fun-key', 'fun-sage'] },
  { label: '资料', subscript: '', superscript: '游戏', sdlKeys: ['SDLK_F9'], classes: ['fun-key', 'fun-sage'] },
  { label: '时间', subscript: '', superscript: '其他', sdlKeys: ['SDLK_F10'], classes: ['fun-key', 'fun-sage'] },
  { label: '网络', subscript: '', superscript: '', sdlKeys: ['SDLK_F11'], classes: ['fun-key', 'fun-sage'] },
];

// 主键盘 4 行矩阵
const mainRows: KeyData[][] = [
  // Q row
  [
    { label: 'Q', subscript: 'sin', superscript: 'sin⁻¹', sdlKeys: ['SDLK_q'] },
    { label: 'W', subscript: 'cos', superscript: 'cos⁻¹', sdlKeys: ['SDLK_w'] },
    { label: 'E', subscript: 'tan', superscript: 'tan⁻¹', sdlKeys: ['SDLK_e'] },
    { label: 'R', subscript: '1/X', superscript: 'hyp', sdlKeys: ['SDLK_r'] },
    { label: 'T', subscript: '7', superscript: '', sdlKeys: ['SDLK_t', 'SDLK_7'], classes: ['num-key'] },
    { label: 'Y', subscript: '8', superscript: '', sdlKeys: ['SDLK_y', 'SDLK_8'], classes: ['num-key'] },
    { label: 'U', subscript: '9', superscript: '', sdlKeys: ['SDLK_u', 'SDLK_9'], classes: ['num-key'] },
    { label: 'I', subscript: '%', superscript: '', sdlKeys: ['SDLK_i'] },
    { label: 'O', subscript: '÷', superscript: '#', sdlKeys: ['SDLK_o'] },
    { label: 'P', subscript: 'MC', superscript: '☎', sdlKeys: ['SDLK_p'] },
  ],
  // A row
  [
    { label: 'A', subscript: 'log', superscript: '10ˣ', sdlKeys: ['SDLK_a'] },
    { label: 'S', subscript: 'ln', superscript: 'eˣ', sdlKeys: ['SDLK_s'] },
    { label: 'D', subscript: 'Xʸ', superscript: 'ʸ√x', sdlKeys: ['SDLK_d'] },
    { label: 'F', subscript: '√', superscript: 'X²', sdlKeys: ['SDLK_f'] },
    { label: 'G', subscript: '4', superscript: '', sdlKeys: ['SDLK_g', 'SDLK_4'], classes: ['num-key'] },
    { label: 'H', subscript: '5', superscript: '', sdlKeys: ['SDLK_h', 'SDLK_5'], classes: ['num-key'] },
    { label: 'J', subscript: '6', superscript: '', sdlKeys: ['SDLK_j', 'SDLK_6'], classes: ['num-key'] },
    { label: 'K', subscript: '±', superscript: '', sdlKeys: ['SDLK_k'] },
    { label: 'L', subscript: '×', superscript: '*', sdlKeys: ['SDLK_l'] },
    { label: '输入', subscript: 'MR', superscript: '', sdlKeys: ['SDLK_RETURN'], classes: ['enter-key'] },
  ],
  // Z row
  [
    { label: 'Z', subscript: '(', superscript: ')', sdlKeys: ['SDLK_z'] },
    { label: 'X', subscript: 'π', superscript: 'X!', sdlKeys: ['SDLK_x'] },
    { label: 'C', subscript: 'EXP', superscript: '。\'"', sdlKeys: ['SDLK_c'] },
    { label: 'V', subscript: 'C', superscript: '', sdlKeys: ['SDLK_v'] },
    { label: 'B', subscript: '1', superscript: '', sdlKeys: ['SDLK_b', 'SDLK_1'], classes: ['num-key'] },
    { label: 'N', subscript: '2', superscript: '', sdlKeys: ['SDLK_n', 'SDLK_2'], classes: ['num-key'] },
    { label: 'M', subscript: '3', superscript: '', sdlKeys: ['SDLK_m', 'SDLK_3'], classes: ['num-key'] },
    { label: '上翻页', subscript: '税', superscript: '', sdlKeys: ['SDLK_COMMA'], classes: ['nav-key'], icon: 'pgup' },
    { label: '上', subscript: '-', superscript: '', sdlKeys: ['SDLK_UP'], classes: ['nav-key'], icon: 'up' },
    { label: '下翻页', subscript: 'M-', superscript: '', sdlKeys: ['SDLK_SLASH'], classes: ['nav-key'], icon: 'pgdn' },
  ],
  // Bottom row
  [
    { label: '求助', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFTBRACKET'], classes: ['help-key'] },
    { label: '中英数', subscript: '', superscript: 'SHIFT', sdlKeys: ['SDLK_RIGHTBRACKET'], classes: ['mod-key'] },
    { label: '输入法', subscript: '', superscript: '反查 CAPS', sdlKeys: ['SDLK_BACKSLASH'], classes: ['mod-key'] },
    { label: '跳出', subscript: 'AC', superscript: '', sdlKeys: ['SDLK_ESCAPE'], classes: ['esc-key'] },
    { label: '符号', subscript: '0', superscript: '继续', sdlKeys: ['SDLK_0'], classes: ['num-key', 'num-key-0'] },
    { label: '.', subscript: '•', superscript: '-', sdlKeys: ['SDLK_PERIOD'], classes: ['num-key', 'num-key-dot'] },
    { label: '空格', subscript: '=', superscript: '✓', sdlKeys: ['SDLK_EQUALS', 'SDLK_SPACE'], classes: ['mod-key'] },
    { label: '左', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFT'], classes: ['nav-key'], icon: 'left' },
    { label: '下', subscript: '+', superscript: '', sdlKeys: ['SDLK_DOWN'], classes: ['nav-key'], icon: 'down' },
    { label: '右', subscript: 'M+', superscript: '', sdlKeys: ['SDLK_RIGHT'], classes: ['nav-key'], icon: 'right' },
  ],
];

// TC800 顶排快捷键（严格对应 TC800 col 0 快捷键与 `-` 独立键）
const tc800FunRow: KeyData[] = [
  { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'], classes: ['fun-key', 'fun-sky'] },
  { label: '报时', subscript: '', superscript: '', sdlKeys: ['SDLK_QUOTE'], classes: ['fun-key', 'fun-sky'] },
  emptyKey,
  { label: '英汉', subscript: '', superscript: '辞典', sdlKeys: ['SDLK_F5'], classes: ['fun-key', 'fun-sage'] },
  { label: '剑桥', subscript: '', superscript: '英英', sdlKeys: ['SDLK_F6'], classes: ['fun-key', 'fun-sage'] },
  { label: '新华', subscript: '', superscript: '词典', sdlKeys: ['SDLK_F7'], classes: ['fun-key', 'fun-sage'] },
  { label: '词库', subscript: '', superscript: '目录', sdlKeys: ['SDLK_F8'], classes: ['fun-key', 'fun-sage'] },
  { label: '时间', subscript: '', superscript: '闹钟', sdlKeys: ['SDLK_F10'], classes: ['fun-key', 'fun-sage'] },
  { label: '网络', subscript: '', superscript: '程序', sdlKeys: ['SDLK_F11'], classes: ['fun-key', 'fun-sage'] },
  { label: '-', subscript: '', superscript: '减号', sdlKeys: ['SDLK_MINUS'], classes: ['fun-key', 'fun-sky'] },
];

// TC800 独立数字键排（与字母键矩阵相互独立，避免双键鬼影）
const tc800NumRow: KeyData[] = [
  { label: '1', subscript: '', superscript: '', sdlKeys: ['SDLK_1'] },
  { label: '2', subscript: '', superscript: '', sdlKeys: ['SDLK_2'] },
  { label: '3', subscript: '', superscript: '', sdlKeys: ['SDLK_3'] },
  { label: '4', subscript: '', superscript: '', sdlKeys: ['SDLK_4'] },
  { label: '5', subscript: '', superscript: '', sdlKeys: ['SDLK_5'] },
  { label: '6', subscript: '', superscript: '', sdlKeys: ['SDLK_6'] },
  { label: '7', subscript: '', superscript: '', sdlKeys: ['SDLK_7'] },
  { label: '8', subscript: '', superscript: '', sdlKeys: ['SDLK_8'] },
  { label: '9', subscript: '', superscript: '', sdlKeys: ['SDLK_9'] },
  { label: '0', subscript: '', superscript: '', sdlKeys: ['SDLK_0'] },
];

// TC800 主键盘 4 行（字母与数字严格解耦，符号=SDLK_EQUALS，空格=SDLK_SPACE）
const tc800MainRows: KeyData[][] = [
  [
    { label: 'Q', subscript: '', superscript: '', sdlKeys: ['SDLK_q'] },
    { label: 'W', subscript: '', superscript: '', sdlKeys: ['SDLK_w'] },
    { label: 'E', subscript: '', superscript: '', sdlKeys: ['SDLK_e'] },
    { label: 'R', subscript: '', superscript: '', sdlKeys: ['SDLK_r'] },
    { label: 'T', subscript: '', superscript: '', sdlKeys: ['SDLK_t'] },
    { label: 'Y', subscript: '', superscript: '', sdlKeys: ['SDLK_y'] },
    { label: 'U', subscript: '', superscript: '', sdlKeys: ['SDLK_u'] },
    { label: 'I', subscript: '', superscript: '', sdlKeys: ['SDLK_i'] },
    { label: 'O', subscript: '', superscript: '', sdlKeys: ['SDLK_o'] },
    { label: 'P', subscript: '', superscript: '', sdlKeys: ['SDLK_p'] },
  ],
  [
    { label: 'A', subscript: '', superscript: '', sdlKeys: ['SDLK_a'] },
    { label: 'S', subscript: '', superscript: '', sdlKeys: ['SDLK_s'] },
    { label: 'D', subscript: '', superscript: '', sdlKeys: ['SDLK_d'] },
    { label: 'F', subscript: '', superscript: '', sdlKeys: ['SDLK_f'] },
    { label: 'G', subscript: '', superscript: '', sdlKeys: ['SDLK_g'] },
    { label: 'H', subscript: '', superscript: '', sdlKeys: ['SDLK_h'] },
    { label: 'J', subscript: '', superscript: '', sdlKeys: ['SDLK_j'] },
    { label: 'K', subscript: '', superscript: '', sdlKeys: ['SDLK_k'] },
    { label: 'L', subscript: '', superscript: '', sdlKeys: ['SDLK_l'] },
    { label: '输入', subscript: '', superscript: '', sdlKeys: ['SDLK_RETURN'], classes: ['enter-key'] },
  ],
  [
    { label: 'Z', subscript: '', superscript: '', sdlKeys: ['SDLK_z'] },
    { label: 'X', subscript: '', superscript: '', sdlKeys: ['SDLK_x'] },
    { label: 'C', subscript: '', superscript: '', sdlKeys: ['SDLK_c'] },
    { label: 'V', subscript: '', superscript: '', sdlKeys: ['SDLK_v'] },
    { label: 'B', subscript: '', superscript: '', sdlKeys: ['SDLK_b'] },
    { label: 'N', subscript: '', superscript: '', sdlKeys: ['SDLK_n'] },
    { label: 'M', subscript: '', superscript: '', sdlKeys: ['SDLK_m'] },
    { label: '上翻页', subscript: '', superscript: '', sdlKeys: ['SDLK_COMMA'], classes: ['nav-key'], icon: 'pgup' },
    { label: '上', subscript: '', superscript: '', sdlKeys: ['SDLK_UP'], classes: ['nav-key'], icon: 'up' },
    { label: '下翻页', subscript: '', superscript: '', sdlKeys: ['SDLK_SLASH'], classes: ['nav-key'], icon: 'pgdn' },
  ],
  [
    { label: '求助', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFTBRACKET'], classes: ['help-key'] },
    { label: '中英数', subscript: '', superscript: 'SHIFT', sdlKeys: ['SDLK_RIGHTBRACKET'], classes: ['mod-key'] },
    { label: '输入法', subscript: '', superscript: 'CAPS', sdlKeys: ['SDLK_BACKSLASH'], classes: ['mod-key'] },
    { label: '跳出', subscript: '', superscript: '', sdlKeys: ['SDLK_ESCAPE'], classes: ['esc-key'] },
    { label: '符号', subscript: '', superscript: '', sdlKeys: ['SDLK_EQUALS'], classes: ['mod-key'] },
    { label: '.', subscript: '', superscript: '', sdlKeys: ['SDLK_PERIOD'], classes: ['mod-key'] },
    { label: '空格', subscript: '', superscript: '', sdlKeys: ['SDLK_SPACE'], classes: ['mod-key'] },
    { label: '左', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFT'], classes: ['nav-key'], icon: 'left' },
    { label: '下', subscript: '', superscript: '', sdlKeys: ['SDLK_DOWN'], classes: ['nav-key'], icon: 'down' },
    { label: '右', subscript: '', superscript: '', sdlKeys: ['SDLK_RIGHT'], classes: ['nav-key'], icon: 'right' },
  ],
];

const activeFunRow = computed(() => (isTc800.value ? tc800FunRow : funRow));
const activeMainRows = computed(() => (isTc800.value ? tc800MainRows : mainRows));

function handlePointerDown(key: KeyData, keyId: string) {
  if (pressedKeys.has(keyId)) return;
  pressedKeys.add(keyId);
  simulateSDLKeyEvent(key.sdlKeys, true);
}

function handlePointerUp(key: KeyData, keyId: string) {
  if (!pressedKeys.has(keyId)) return;
  pressedKeys.delete(keyId);
  simulateSDLKeyEvent(key.sdlKeys, false);
}

function simulateSDLKeyEvent(sdlKeyNames: string[], keyDown: boolean) {
  if (!props.wasmInstance) {
    return;
  }

  let injectKeyFunction: ((key: number, down: number) => void) | null = null;
  try {
    injectKeyFunction = props.wasmInstance.cwrap('injectVirtualKeyEvent', null, ['number', 'number']);
  } catch {
    if (typeof props.wasmInstance._injectVirtualKeyEvent === 'function') {
      injectKeyFunction = (key, down) => props.wasmInstance!._injectVirtualKeyEvent(key, down);
    }
  }

  if (!injectKeyFunction) {
    return;
  }

  sdlKeyNames.forEach((keyName) => {
    const sdlKeyCode = SDLKeycodes[keyName];
    if (sdlKeyCode !== undefined) {
      injectKeyFunction!(sdlKeyCode, keyDown ? 1 : 0);
    }
  });
}
</script>

<style scoped lang="less">
/* ==================== 上翻盖下沿银色功能键条 ==================== */
.lid-control-bar {
  background: linear-gradient(180deg, #eceef1 0%, #e1e4e9 52%, #d4d8df 100%);
  border-top: 1px solid #b8bdc6;
  padding: 6px 34px 10px;
  position: relative;
  user-select: none;
  touch-action: manipulation;
}

.lid-trim-line {
  position: absolute;
  left: 0;
  right: 0;
  top: 23px;
  height: 1px;
  background: linear-gradient(90deg, rgba(84, 90, 102, 0.2), rgba(74, 80, 92, 0.5) 50%, rgba(84, 90, 102, 0.2));
  box-shadow: 0 1px 0 rgba(255, 255, 255, 0.72);
  pointer-events: none;
}

/* 还原实机按键背后的横向哑光金属凹槽条 */
.lid-channel-band {
  position: absolute;
  left: 0;
  right: 0;
  top: 30px;
  height: 16px;
  background: linear-gradient(180deg, #7f858f 0%, #8f959f 55%, #797f89 100%);
  box-shadow:
    inset 0 1px 2px rgba(24, 28, 36, 0.4),
    0 1px 0 rgba(255, 255, 255, 0.72);
  pointer-events: none;
}

.lid-keys-grid {
  display: grid;
  grid-template-columns: 96px 1fr repeat(4, 88px);
  gap: 14px;
  align-items: end;
  position: relative;
  z-index: 1;
}

.lid-key-slot {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 6px;
}

.lid-key-caption {
  font-size: 12px;
  font-weight: 600;
  color: #363c48;
  letter-spacing: 0.03em;
  line-height: 1;
  display: inline-flex;
  align-items: baseline;
  gap: 4px;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.8);

  strong {
    font-family: var(--font-mono);
    font-weight: 700;
    color: #20252f;
  }

  .lid-key-sub {
    font-weight: 500;
    color: #424957;
  }
}

.lid-hw-btn {
  width: 72px;
  height: 24px;
  padding: 2px;
  border-radius: 6px;
  border: 1px solid #4e5460;
  background: linear-gradient(180deg, #3c424d 0%, #5b6270 100%);
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  box-shadow:
    inset 0 1px 2px rgba(0, 0, 0, 0.55),
    0 1px 0 rgba(255, 255, 255, 0.75);

  &.lid-power-btn {
    width: 58px;
  }

  .hw-btn-pill {
    width: 100%;
    height: 100%;
    border-radius: 4px;
    padding: 0 7px;
    background: linear-gradient(180deg, #ffffff 0%, #e4e7ed 46%, #c6cbd5 82%, #e8ebf0 100%);
    box-shadow:
      inset 0 1px 0 rgba(255, 255, 255, 0.98),
      inset 0 -1px 1px rgba(48, 54, 66, 0.35),
      0 1px 2px rgba(0, 0, 0, 0.42);
    display: flex;
    align-items: center;
    justify-content: center;
    transition: transform 0.06s ease, filter 0.08s ease;
  }

  .hw-btn-slit {
    width: 100%;
    height: 6px;
    border-radius: 2px;
    background: linear-gradient(180deg, #363c46 0%, #616875 65%, #848b99 100%);
    box-shadow:
      inset 0 1px 2px rgba(0, 0, 0, 0.65),
      0 1px 0 rgba(255, 255, 255, 0.78);
  }

  &:hover .hw-btn-pill {
    filter: brightness(1.04);
  }

  &:active .hw-btn-pill,
  &.pressed .hw-btn-pill {
    transform: translateY(1px) scaleY(0.92);
    background: linear-gradient(180deg, #cfd4dd 0%, #e3e7ee 100%);
    box-shadow: inset 0 1px 2px rgba(0, 0, 0, 0.35);
  }
}

/* ==================== 下机身珍珠白面板键盘 ==================== */
.virtual-keyboard {
  display: flex;
  flex-direction: column;
  gap: 11px;
  padding: 12px 14px 14px;
  width: 100%;
  touch-action: manipulation;
  user-select: none;

  .keyboard-row {
    display: grid;
    grid-template-columns: repeat(10, minmax(0, 1fr));
    gap: 10px;
    align-items: end;
  }

  .fun-row {
    margin-bottom: 4px;
  }

  .key-cell {
    display: flex;
    flex-direction: column;
    align-items: center;
    gap: 3px;
    min-width: 0;
  }

  /* 面板开孔凹槽（真实按键四周均匀 2px 暗缝隙 + 白色面板切口高光倒角） */
  .key-well {
    width: 100%;
    padding: 2px 2px 2.5px;
    border-radius: 11px;
    background: linear-gradient(180deg, #32363f 0%, #484d58 52%, #5d626e 100%);
    box-shadow:
      inset 0 2px 3px rgba(10, 13, 18, 0.72),
      inset 0 -1px 1px rgba(255, 255, 255, 0.14),
      0 1px 0 rgba(255, 255, 255, 0.94),
      0 -1px 0 rgba(126, 122, 114, 0.36);
    display: flex;
    align-items: stretch;
  }

  .fun-well {
    border-radius: 12px;
    padding: 2px 2px 2.5px;
  }

  .deck-sup {
    font-size: 12px;
    font-weight: 600;
    color: #5b6d8f;
    line-height: 1.1;
    height: 14px;
    display: flex;
    align-items: center;
    justify-content: center;
    white-space: nowrap;
    letter-spacing: 0.01em;
  }

  .fun-sup {
    font-size: 13px;
    font-weight: 600;
    color: #52739e;
    height: 16px;
  }

  /* RESET 隐藏小孔 */
  .reset-pinhole-cell {
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    gap: 6px;
    height: 50px;
  }

  .reset-caption {
    font-family: var(--font-mono);
    font-size: 10px;
    font-weight: 700;
    letter-spacing: 0.08em;
    color: #6b7280;
  }

  .reset-hole {
    width: 10px;
    height: 10px;
    border-radius: 50%;
    background: radial-gradient(circle at 40% 35%, #555c68 0%, #1c2028 75%);
    box-shadow:
      inset 0 1px 2px rgba(0, 0, 0, 0.8),
      0 1px 0 rgba(255, 255, 255, 0.85);
  }

  /* 标准珍珠银灰立体键帽（通过 CSS 变量统一驱动各色键帽的 3D 下裙边与落影，保证与双色数字键等高对齐） */
  .virtual-key {
    --cap-top: #eef0f4;
    --cap-mid: #dbdfe6;
    --cap-bot: #c6cbd5;
    --cap-border: #969da9;
    --cap-skirt: #838a97;
    --cap-shadow: rgba(14, 18, 26, 0.55);
    --cap-highlight: rgba(255, 255, 255, 0.92);
    --cap-rim-bot: rgba(255, 255, 255, 0.25);

    width: 100%;
    height: 48px;
    padding: 3px 8px 6px;
    background: linear-gradient(180deg, var(--cap-top) 0%, var(--cap-mid) 54%, var(--cap-bot) 100%);
    border: 1px solid var(--cap-border);
    border-radius: 9px;
    color: #202530;
    display: flex;
    flex-direction: row;
    justify-content: center;
    align-items: center;
    gap: 4px;
    font-family: var(--font-sans);
    font-size: 20px;
    cursor: pointer;
    user-select: none;
    position: relative;
    transition: transform 0.06s ease, box-shadow 0.06s ease, filter 0.08s ease;
    box-shadow:
      0 1.5px 2px var(--cap-shadow),
      inset 0 -3.5px 0 var(--cap-skirt),
      inset 0 -4.5px 1px var(--cap-rim-bot),
      inset 0 1.5px 1px var(--cap-highlight),
      inset 1px 0 0 rgba(255, 255, 255, 0.38),
      inset -1px 0 0 rgba(255, 255, 255, 0.24);

    &:hover {
      filter: brightness(1.03);
    }

    &:active,
    &.pressed {
      transform: translateY(1.5px);
      padding-top: 5px;
      padding-bottom: 4px;
      box-shadow:
        0 0.5px 1px var(--cap-shadow),
        inset 0 -1px 0 var(--cap-skirt),
        inset 0 1.5px 2px rgba(0, 0, 0, 0.16);
    }
  }

  /* 顶部细长椭圆功能键 */
  .fun-key {
    height: 35px;
    border-radius: 10px;
    font-size: 16px;
    padding: 1px 6px 4px;

    &:active,
    &.pressed {
      padding-top: 3px;
      padding-bottom: 2px;
    }

    .key-label {
      font-weight: 700;
      letter-spacing: 0.04em;
    }
  }

  /* 发音 / 报时：柔和冰蓝色 */
  .fun-sky {
    --cap-top: #a7d8f0;
    --cap-mid: #7dc0e3;
    --cap-bot: #65acd4;
    --cap-border: #4b8db6;
    --cap-skirt: #3c79a0;
    --cap-shadow: rgba(18, 46, 68, 0.45);
    --cap-highlight: rgba(255, 255, 255, 0.72);
    color: #163650;
  }

  /* 英汉~网络：柔和鼠尾草绿 */
  .fun-sage {
    --cap-top: #c2d9af;
    --cap-mid: #a4c18d;
    --cap-bot: #8ead76;
    --cap-border: #6d8c56;
    --cap-skirt: #597644;
    --cap-shadow: rgba(26, 46, 18, 0.42);
    --cap-highlight: rgba(255, 255, 255, 0.68);
    color: #1f3317;
  }

  /* 嵌入式数字双色键帽（左银灰 + 右薰衣草靛蓝，左右各自独立匹配的 3D 底部厚度与倒角） */
  .num-key {
    padding: 0;
    overflow: hidden;
    gap: 0;
    border-color: #7d819e;
    box-shadow:
      0 1.5px 2px rgba(14, 16, 30, 0.56),
      inset 0 1px 0 rgba(255, 255, 255, 0.55);

    .key-label {
      flex: 1;
      height: 100%;
      padding-bottom: 3.5px;
      font-size: 21px;
      display: inline-flex;
      align-items: center;
      justify-content: center;
      color: #202530;
      background: linear-gradient(180deg, #eef0f4 0%, #dbdfe6 54%, #c6cbd5 100%);
      box-shadow:
        inset 0 -3.5px 0 #838a97,
        inset 0 1.5px 1px rgba(255, 255, 255, 0.9),
        inset 1px 0 0 rgba(255, 255, 255, 0.42);
    }

    .num-badge {
      flex: 1;
      height: 100%;
      padding-bottom: 3.5px;
      font-size: 21px;
      font-weight: 700;
      display: inline-flex;
      align-items: center;
      justify-content: center;
      background: linear-gradient(180deg, #8b8cd9 0%, #6d6ec4 56%, #595aad 100%);
      color: #ffffff;
      box-shadow:
        inset 0 -3.5px 0 #40418a,
        inset 1px 0 0 rgba(255, 255, 255, 0.24),
        inset 0 1.5px 1px rgba(255, 255, 255, 0.36);
    }

    &:active,
    &.pressed {
      transform: translateY(1.5px);
      padding: 0;
      box-shadow:
        0 0.5px 1px rgba(14, 16, 30, 0.46),
        inset 0 1px 2px rgba(0, 0, 0, 0.16);

      .key-label {
        padding-top: 2px;
        padding-bottom: 1px;
        box-shadow:
          inset 0 -1px 0 #838a97,
          inset 0 1.5px 2px rgba(0, 0, 0, 0.14);
      }

      .num-badge {
        padding-top: 2px;
        padding-bottom: 1px;
        box-shadow:
          inset 0 -1px 0 #40418a,
          inset 0 1.5px 2px rgba(0, 0, 0, 0.18);
      }
    }
  }

  .num-key-0 {
    .key-label {
      font-size: 15px;
    }
  }

  .num-key-dot {
    .key-label {
      font-size: 24px;
      padding-bottom: 8px;
    }

    .num-badge {
      font-size: 16px;
    }
  }

  /* 输入（Enter）键：NC2600C 经典青蓝强调色 */
  .enter-key {
    --cap-top: #a2dcf2;
    --cap-mid: #77c3e4;
    --cap-bot: #5eb0d5;
    --cap-border: #438bb0;
    --cap-skirt: #347496;
    --cap-shadow: rgba(16, 48, 70, 0.48);
    --cap-highlight: rgba(255, 255, 255, 0.76);
    color: #13364a;
    font-size: 16px;

    .key-subscript {
      color: #1d4e6b;
    }
  }

  /* 求助键：柔和蓝灰（匹配同色系蓝灰 3D 裙边与落影） */
  .help-key {
    --cap-top: #c2d3ee;
    --cap-mid: #a0b7de;
    --cap-bot: #8ba4ce;
    --cap-border: #6981ac;
    --cap-skirt: #546c96;
    --cap-shadow: rgba(22, 38, 68, 0.45);
    --cap-highlight: rgba(255, 255, 255, 0.72);
    color: #1b2f52;
    font-size: 16px;
  }

  /* 跳出键：柔和暖粉（匹配同色系玫瑰粉 3D 裙边与暖粉落影） */
  .esc-key {
    --cap-top: #f7e2df;
    --cap-mid: #e9c9c3;
    --cap-bot: #d9b1aa;
    --cap-border: #b4867e;
    --cap-skirt: #9f6f67;
    --cap-shadow: rgba(96, 38, 32, 0.44);
    --cap-highlight: rgba(255, 248, 246, 0.82);
    color: #6b2920;
    font-size: 16px;

    .key-subscript {
      color: #7d3a31;
    }
  }

  .mod-key {
    font-size: 15px;
  }

  .nav-key {
    color: #c86d2d;
    gap: 6px;

    .key-icon {
      display: inline-flex;
      align-items: center;
      justify-content: center;
      line-height: 0;
    }

    .key-subscript {
      color: #2f3a4d;
      font-size: 13px;
      font-weight: 700;
      align-self: center;
      margin-bottom: 0;
    }
  }

  .key-label {
    font-weight: 700;
    line-height: 1;
  }

  .key-subscript {
    font-size: 11px;
    font-weight: 600;
    color: #465775;
    line-height: 1;
    align-self: flex-end;
    margin-bottom: 4px;
  }

  &.is-tc800 {
    gap: 7px;
    padding: 10px 14px 12px;

    .fun-row {
      margin-bottom: 2px;
    }

    .main-row .deck-sup {
      height: 10px;
      font-size: 11px;
    }

    .main-row .virtual-key {
      height: 44px;
    }

    .tc800-num-row {
      margin-bottom: 2px;
    }

    .tc800-digit-key {
      --cap-top: #8b8cd9;
      --cap-mid: #6d6ec4;
      --cap-bot: #595aad;
      --cap-border: #4a4b96;
      --cap-skirt: #40418a;
      --cap-shadow: rgba(18, 20, 56, 0.45);
      --cap-highlight: rgba(255, 255, 255, 0.36);
      height: 31px;
      border-radius: 9px;
      color: #ffffff;
      font-size: 17px;
      padding: 1px 6px 4px;

      &:active,
      &.pressed {
        padding-top: 3px;
        padding-bottom: 2px;
      }
    }
  }
}
</style>
