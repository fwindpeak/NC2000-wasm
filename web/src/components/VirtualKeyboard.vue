<template>
  <div class="virtual-keyboard">
    <div v-for="(row, rowIndex) in keyMatrix" :key="rowIndex" class="keyboard-row">
      <template v-for="(key, colIndex) in row" :key="`${rowIndex}-${colIndex}`">
        <!-- 第一行中间空位：文曲星经典扬声器开孔与装饰铭牌 -->
        <div
          v-if="rowIndex === 0 && colIndex === 1"
          class="deck-speaker-plate"
          aria-hidden="true"
        >
          <div class="speaker-grille">
            <span v-for="dot in 24" :key="dot" class="speaker-dot"></span>
          </div>
          <div class="speaker-label">DIGITAL VOICE · HIGH CONTRAST LCD</div>
        </div>
        <template v-else-if="rowIndex === 0 && colIndex > 1 && colIndex <= 5"></template>

        <button
          v-else-if="key.label"
          type="button"
          class="virtual-key"
          :class="[...(key.classes || []), { pressed: pressedKeys.has(`${rowIndex}-${colIndex}`) }]"
          @pointerdown.prevent="handlePointerDown(key, `${rowIndex}-${colIndex}`)"
          @pointerup.prevent="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
          @pointercancel="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
          @pointerleave="handlePointerUp(key, `${rowIndex}-${colIndex}`)"
        >
          <span v-if="key.subscript" class="key-subscript">{{ key.subscript }}</span>
          <span v-if="key.superscript" class="key-superscript">{{ key.superscript }}</span>
          <span class="key-label">{{ key.label }}</span>
        </button>

        <div v-else class="empty-key" aria-hidden="true"></div>
      </template>
    </div>
  </div>
</template>

<script setup lang="ts">
import { reactive } from 'vue';

const props = defineProps({
  wasmInstance: {
    type: Object,
    default: () => ({}),
  },
});

const pressedKeys = reactive(new Set<string>());

interface KeyData {
  label: string;
  subscript: string;
  superscript: string;
  sdlKeys: string[];
  classes?: string[];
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

const emptyKey: KeyData = { label: '', subscript: '', superscript: '', sdlKeys: [], classes: ['empty-key'] };

// 键盘矩阵
const keyMatrix: KeyData[][] = [
  // Row 1
  [
    { label: 'ON/OFF', subscript: '', superscript: '', sdlKeys: ['SDLK_F12'], classes: ['power-key'] },
    emptyKey, emptyKey, emptyKey, emptyKey, emptyKey,
    { label: 'F1', subscript: '', superscript: '插入', sdlKeys: ['SDLK_F1'], classes: ['fn-small'] },
    { label: 'F2', subscript: '', superscript: '删除', sdlKeys: ['SDLK_F2'], classes: ['fn-small'] },
    { label: 'F3', subscript: '', superscript: '查找', sdlKeys: ['SDLK_F3'], classes: ['fn-small'] },
    { label: 'F4', subscript: '', superscript: '修改', sdlKeys: ['SDLK_F4'], classes: ['fn-small'] },
  ],
  // Row 2
  [
    { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'], classes: ['fun-key'] },
    { label: '报时', subscript: '', superscript: '', sdlKeys: ['SDLK_QUOTE'], classes: ['fun-key'] },
    emptyKey,
    { label: '英汉', subscript: '', superscript: '汉英', sdlKeys: ['SDLK_F5'], classes: ['fun-key'] },
    { label: '名片', subscript: '', superscript: '通讯', sdlKeys: ['SDLK_F6'], classes: ['fun-key'] },
    { label: '计算', subscript: '', superscript: '换算', sdlKeys: ['SDLK_F7'], classes: ['fun-key'] },
    { label: '行程', subscript: '', superscript: '记事', sdlKeys: ['SDLK_F8'], classes: ['fun-key'] },
    { label: '资料', subscript: '', superscript: '游戏', sdlKeys: ['SDLK_F9'], classes: ['fun-key'] },
    { label: '时间', subscript: '', superscript: '其他', sdlKeys: ['SDLK_F10'], classes: ['fun-key'] },
    { label: '网络', subscript: '', superscript: '', sdlKeys: ['SDLK_F11'], classes: ['fun-key'] },
  ],
  // Row 3 - Q row
  [
    { label: 'Q', subscript: 'sin', superscript: 'sin-1', sdlKeys: ['SDLK_q'] },
    { label: 'W', subscript: 'cos', superscript: 'cos-1', sdlKeys: ['SDLK_w'] },
    { label: 'E', subscript: 'tan', superscript: 'tan-1', sdlKeys: ['SDLK_e'] },
    { label: 'R', subscript: '1/X', superscript: 'hyp', sdlKeys: ['SDLK_r'] },
    { label: 'T', subscript: '7', superscript: '', sdlKeys: ['SDLK_t', 'SDLK_7'], classes: ['num-key'] },
    { label: 'Y', subscript: '8', superscript: '', sdlKeys: ['SDLK_y', 'SDLK_8'], classes: ['num-key'] },
    { label: 'U', subscript: '9', superscript: '', sdlKeys: ['SDLK_u', 'SDLK_9'], classes: ['num-key'] },
    { label: 'I', subscript: '%', superscript: '', sdlKeys: ['SDLK_i'] },
    { label: 'O', subscript: '÷', superscript: '#', sdlKeys: ['SDLK_o'] },
    { label: 'P', subscript: 'MC', superscript: '☎', sdlKeys: ['SDLK_p'] },
  ],
  // Row 4 - A row
  [
    { label: 'A', subscript: 'log', superscript: '10x', sdlKeys: ['SDLK_a'] },
    { label: 'S', subscript: 'ln', superscript: 'ex', sdlKeys: ['SDLK_s'] },
    { label: 'D', subscript: 'Xʸ', superscript: 'y√x', sdlKeys: ['SDLK_d'] },
    { label: 'F', subscript: '√', superscript: 'X²', sdlKeys: ['SDLK_f'] },
    { label: 'G', subscript: '4', superscript: '', sdlKeys: ['SDLK_g', 'SDLK_4'], classes: ['num-key'] },
    { label: 'H', subscript: '5', superscript: '', sdlKeys: ['SDLK_h', 'SDLK_5'], classes: ['num-key'] },
    { label: 'J', subscript: '6', superscript: '', sdlKeys: ['SDLK_j', 'SDLK_6'], classes: ['num-key'] },
    { label: 'K', subscript: '±', superscript: '', sdlKeys: ['SDLK_k'] },
    { label: 'L', subscript: 'x', superscript: '*', sdlKeys: ['SDLK_l'] },
    { label: '输入', subscript: 'MR', superscript: '', sdlKeys: ['SDLK_RETURN'], classes: ['enter-key'] },
  ],
  // Row 5 - Z row
  [
    { label: 'Z', subscript: '(', superscript: ')', sdlKeys: ['SDLK_z'] },
    { label: 'X', subscript: 'π', superscript: 'X!', sdlKeys: ['SDLK_x'] },
    { label: 'C', subscript: 'EXP', superscript: '。\'"', sdlKeys: ['SDLK_c'] },
    { label: 'V', subscript: 'C', superscript: '', sdlKeys: ['SDLK_v'] },
    { label: 'B', subscript: '1', superscript: '', sdlKeys: ['SDLK_b', 'SDLK_1'], classes: ['num-key'] },
    { label: 'N', subscript: '2', superscript: '', sdlKeys: ['SDLK_n', 'SDLK_2'], classes: ['num-key'] },
    { label: 'M', subscript: '3', superscript: '', sdlKeys: ['SDLK_m', 'SDLK_3'], classes: ['num-key'] },
    { label: '↟', subscript: '税', superscript: '', sdlKeys: ['SDLK_COMMA'], classes: ['nav-key'] },
    { label: '▲', subscript: '-', superscript: '', sdlKeys: ['SDLK_UP'], classes: ['nav-key'] },
    { label: '↡', subscript: 'M-', superscript: '', sdlKeys: ['SDLK_SLASH'], classes: ['nav-key'] },
  ],
  // Row 6 - Bottom row
  [
    { label: '求助', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFTBRACKET'], classes: ['fun-key'] },
    { label: '中英数', subscript: '', superscript: 'SHIFT', sdlKeys: ['SDLK_RIGHTBRACKET'], classes: ['mod-key'] },
    { label: '输入法', subscript: '', superscript: '反查 CAPS', sdlKeys: ['SDLK_BACKSLASH'], classes: ['mod-key'] },
    { label: '跳出', subscript: 'AC', superscript: '', sdlKeys: ['SDLK_ESCAPE'], classes: ['esc-key'] },
    { label: '符号', subscript: '0', superscript: '继续', sdlKeys: ['SDLK_0'], classes: ['num-key', 'num-key-0'] },
    { label: '.', subscript: '.', superscript: '-', sdlKeys: ['SDLK_PERIOD'] },
    { label: '空格', subscript: '=', superscript: '✓', sdlKeys: ['SDLK_EQUALS', 'SDLK_SPACE'], classes: ['mod-key'] },
    { label: '◀', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFT'], classes: ['nav-key'] },
    { label: '▼', subscript: '+', superscript: '', sdlKeys: ['SDLK_DOWN'], classes: ['nav-key'] },
    { label: '▶', subscript: 'M+', superscript: '', sdlKeys: ['SDLK_RIGHT'], classes: ['nav-key'] },
  ],
];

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

// 模拟SDL按键事件
function simulateSDLKeyEvent(sdlKeyNames: string[], keyDown: boolean) {
  if (!props.wasmInstance) {
    return;
  }

  let injectKeyFunction: ((key: number, down: number) => void) | null = null;
  try {
    injectKeyFunction = props.wasmInstance.cwrap('injectVirtualKeyEvent', null, ['number', 'number']);
  } catch (e) {
    if (typeof props.wasmInstance._injectVirtualKeyEvent === 'function') {
      injectKeyFunction = (key, down) => props.wasmInstance._injectVirtualKeyEvent(key, down);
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
.virtual-keyboard {
  display: flex;
  flex-direction: column;
  gap: 8px;
  padding: 12px 12px 14px;
  background: linear-gradient(180deg, #9ca2ad 0%, #adb3bd 18%, #a2a8b2 100%);
  border-radius: 12px;
  width: 100%;
  box-shadow:
    inset 0 2px 5px rgba(24, 28, 36, 0.34),
    inset 0 -1px 0 rgba(255, 255, 255, 0.55);
  touch-action: manipulation;
  user-select: none;

  .keyboard-row {
    display: grid;
    grid-template-columns: repeat(10, minmax(0, 1fr));
    gap: 8px;
    align-items: stretch;
  }

  .deck-speaker-plate {
    grid-column: span 5;
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 0 18px;
    border-radius: 8px;
    background: linear-gradient(180deg, rgba(30, 35, 44, 0.08) 0%, rgba(255, 255, 255, 0.14) 100%);
    border: 1px solid rgba(28, 34, 44, 0.12);
    box-shadow: inset 0 1px 2px rgba(20, 24, 32, 0.12);
  }

  .speaker-grille {
    display: grid;
    grid-template-columns: repeat(8, 5px);
    grid-template-rows: repeat(3, 5px);
    gap: 4px;
  }

  .speaker-dot {
    width: 4px;
    height: 4px;
    border-radius: 50%;
    background: #353b46;
    box-shadow: 0 1px 0 rgba(255, 255, 255, 0.45);
  }

  .speaker-label {
    font-family: var(--font-mono);
    font-size: 10px;
    font-weight: 700;
    letter-spacing: 0.14em;
    color: #424957;
    text-shadow: 0 1px 0 rgba(255, 255, 255, 0.55);
  }

  .empty-key {
    height: 54px;
    pointer-events: none;
  }

  .virtual-key {
    height: 54px;
    padding: 4px 6px;
    background: linear-gradient(180deg, #fafbfc 0%, #edeff3 65%, #e2e5eb 100%);
    border: 1px solid #8a909b;
    border-radius: 8px;
    color: #1f242d;
    display: flex;
    flex-direction: column;
    justify-content: center;
    align-items: center;
    font-family: var(--font-sans);
    font-size: 19px;
    cursor: pointer;
    user-select: none;
    position: relative;
    transition: transform 0.06s ease, box-shadow 0.06s ease, filter 0.1s ease;
    box-shadow:
      0 3px 0 #7b818c,
      0 4px 6px rgba(18, 22, 30, 0.24),
      inset 0 1px 0 rgba(255, 255, 255, 0.95);

    &:hover {
      filter: brightness(1.03);
    }

    &:active,
    &.pressed {
      transform: translateY(2px);
      box-shadow:
        0 1px 0 #7b818c,
        0 1px 2px rgba(18, 22, 30, 0.25),
        inset 0 1px 2px rgba(0, 0, 0, 0.08);
    }
  }

  /* 电源键 */
  .power-key {
    background: linear-gradient(180deg, #3c4352 0%, #2a303c 100%);
    border-color: #1c2029;
    color: #f8fafc;
    font-size: 13px;
    letter-spacing: 0.04em;
    box-shadow:
      0 3px 0 #191d26,
      0 4px 6px rgba(18, 22, 30, 0.3),
      inset 0 1px 0 rgba(255, 255, 255, 0.22);

    &:active,
    &.pressed {
      box-shadow:
        0 1px 0 #191d26,
        0 1px 2px rgba(18, 22, 30, 0.3);
    }
  }

  /* F1-F4 顶部功能键 */
  .fn-small {
    background: linear-gradient(180deg, #eef0f4 0%, #dcdfe6 100%);
    font-size: 16px;
  }

  /* 蓝底功能键（文曲星标志性钴蓝） */
  .fun-key {
    background: linear-gradient(180deg, #2559ad 0%, #19448d 65%, #143875 100%);
    border-color: #0f2b5c;
    color: #ffffff;
    font-size: 16px;
    flex-direction: column-reverse;
    gap: 1px;
    box-shadow:
      0 3px 0 #0e2854,
      0 4px 6px rgba(14, 24, 44, 0.3),
      inset 0 1px 0 rgba(255, 255, 255, 0.28);

    &:active,
    &.pressed {
      box-shadow:
        0 1px 0 #0e2854,
        0 1px 2px rgba(14, 24, 44, 0.3);
    }

    .key-label {
      width: 100%;
      display: flex;
      justify-content: center;
      align-items: center;
      line-height: 1.15;
    }

    .key-superscript {
      position: static;
      font-size: 12px;
      font-weight: 500;
      color: #bfd6ff;
      line-height: 1.1;
    }
  }

  /* 嵌入式数字区按键 */
  .num-key {
    flex-direction: row-reverse;
    padding: 4px 5px;
    gap: 4px;

    .key-label {
      font-size: 21px;
      flex: 1;
      height: 100%;
      display: inline-flex;
      justify-content: center;
      align-items: center;
    }

    .key-subscript {
      position: static;
      flex: 1;
      height: 82%;
      font-size: 20px;
      font-weight: 700;
      display: flex;
      justify-content: center;
      align-items: center;
      background: linear-gradient(180deg, #2355a6 0%, #173e80 100%);
      border-radius: 5px;
      color: #ffffff;
      box-shadow: inset 0 1px 0 rgba(255, 255, 255, 0.25);
    }

    .key-superscript {
      top: 3px;
      left: 6px;
      right: auto;
      font-size: 10px;
      color: #b45309;
    }
  }

  .num-key-0 {
    .key-label {
      font-size: 14px;
      align-items: flex-end;
      padding-bottom: 5px;
    }
  }

  /* 输入 / Enter 键 */
  .enter-key {
    background: linear-gradient(180deg, #f3a67b 0%, #e48957 68%, #d67846 100%);
    border-color: #a8562b;
    color: #2b1408;
    font-size: 17px;
    box-shadow:
      0 3px 0 #964b23,
      0 4px 6px rgba(32, 16, 8, 0.26),
      inset 0 1px 0 rgba(255, 240, 228, 0.65);

    .key-subscript {
      color: #5c270c;
    }

    &:active,
    &.pressed {
      box-shadow:
        0 1px 0 #964b23,
        0 1px 2px rgba(32, 16, 8, 0.26);
    }
  }

  /* 跳出键 */
  .esc-key {
    background: linear-gradient(180deg, #f5eceb 0%, #ead8d5 100%);
    color: #7c241c;
    font-size: 16px;
  }

  /* 修饰键 & 方向键 */
  .mod-key {
    font-size: 15px;
  }

  .nav-key {
    background: linear-gradient(180deg, #eef1f7 0%, #dce2ec 100%);
    color: #1b3664;
    font-size: 18px;
  }

  .key-label {
    font-weight: 700;
    line-height: 1;
    margin-top: 8px;
  }

  .power-key .key-label,
  .fun-key .key-label,
  .num-key .key-label {
    margin-top: 0;
  }

  .key-subscript {
    font-size: 11px;
    font-weight: 600;
    color: #2c5ca8;
    position: absolute;
    top: 3px;
    left: 5px;
    line-height: 1;
  }

  .key-superscript {
    font-size: 11px;
    font-weight: 600;
    color: #b45309;
    position: absolute;
    top: 3px;
    right: 5px;
    line-height: 1;
  }
}
</style>
