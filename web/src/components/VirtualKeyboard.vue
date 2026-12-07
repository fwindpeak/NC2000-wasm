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

  <!-- 下机身主键盘区：TC800 独立实体还原布局 -->
  <div v-else-if="isTc800" class="virtual-keyboard tc800-deck-kb">
    <!-- 顶部控制区：左右对称条形扬声器 + 粉红开/关 + 网络/目录 + 4x2功能/F键 + 橙色发音 -->
    <div class="tc800-top-band">
      <div class="tc800-speaker-grille left" aria-hidden="true">
        <span v-for="i in 8" :key="i" class="tc800-speaker-slot"></span>
      </div>

      <div class="tc800-power-col">
        <button
          type="button"
          class="tc800-key tc800-pink-key"
          :class="{ pressed: pressedKeys.has('tc-power') }"
          aria-label="开/关"
          @pointerdown.prevent="handlePointerDown(tc800PowerKey, 'tc-power')"
          @pointerup.prevent="handlePointerUp(tc800PowerKey, 'tc-power')"
          @pointercancel="handlePointerUp(tc800PowerKey, 'tc-power')"
          @pointerleave="handlePointerUp(tc800PowerKey, 'tc-power')"
        >
          <span>开/关</span>
        </button>
      </div>

      <div class="tc800-net-col">
        <button
          v-for="(key, idx) in tc800LeftStackKeys"
          :key="`tc-lstack-${idx}`"
          type="button"
          class="tc800-key tc800-pearl-pill"
          :class="{ pressed: pressedKeys.has(`tc-lstack-${idx}`) }"
          @pointerdown.prevent="handlePointerDown(key, `tc-lstack-${idx}`)"
          @pointerup.prevent="handlePointerUp(key, `tc-lstack-${idx}`)"
          @pointercancel="handlePointerUp(key, `tc-lstack-${idx}`)"
          @pointerleave="handlePointerUp(key, `tc-lstack-${idx}`)"
        >
          <span>{{ key.label }}</span>
        </button>
      </div>

      <div class="tc800-center-pills">
        <div class="tc800-pill-row">
          <div v-for="(key, idx) in tc800DarkFuncKeys" :key="`tc-dark-${idx}`" class="tc800-pill-cell">
            <span class="tc800-sup dark-sup">{{ key.superscript }}</span>
            <button
              type="button"
              class="tc800-key tc800-dark-pill"
              :class="{ pressed: pressedKeys.has(`tc-dark-${idx}`) }"
              @pointerdown.prevent="handlePointerDown(key, `tc-dark-${idx}`)"
              @pointerup.prevent="handlePointerUp(key, `tc-dark-${idx}`)"
              @pointercancel="handlePointerUp(key, `tc-dark-${idx}`)"
              @pointerleave="handlePointerUp(key, `tc-dark-${idx}`)"
            >
              <span>{{ key.label }}</span>
            </button>
          </div>
        </div>

        <div class="tc800-pill-row">
          <div v-for="(key, idx) in tc800FKeys" :key="`tc-f-${idx}`" class="tc800-pill-cell">
            <span class="tc800-sup">{{ key.superscript }}</span>
            <button
              type="button"
              class="tc800-key tc800-pearl-pill"
              :class="{ pressed: pressedKeys.has(`tc-f-${idx}`) }"
              @pointerdown.prevent="handlePointerDown(key, `tc-f-${idx}`)"
              @pointerup.prevent="handlePointerUp(key, `tc-f-${idx}`)"
              @pointercancel="handlePointerUp(key, `tc-f-${idx}`)"
              @pointerleave="handlePointerUp(key, `tc-f-${idx}`)"
            >
              <span>{{ key.label }}</span>
            </button>
          </div>
        </div>
      </div>

      <div class="tc800-pronounce-col">
        <button
          type="button"
          class="tc800-key tc800-orange-pill"
          :class="{ pressed: pressedKeys.has('tc-pronounce') }"
          aria-label="发音"
          @pointerdown.prevent="handlePointerDown(tc800PronounceKey, 'tc-pronounce')"
          @pointerup.prevent="handlePointerUp(tc800PronounceKey, 'tc-pronounce')"
          @pointercancel="handlePointerUp(tc800PronounceKey, 'tc-pronounce')"
          @pointerleave="handlePointerUp(tc800PronounceKey, 'tc-pronounce')"
        >
          <span>发音</span>
        </button>
      </div>

      <div class="tc800-speaker-grille right" aria-hidden="true">
        <span v-for="i in 8" :key="i" class="tc800-speaker-slot"></span>
      </div>
    </div>

    <!-- 天蓝色椭圆数字键排（1 ~ 0） -->
    <div class="tc800-blue-num-row">
      <button
        v-for="(key, idx) in tc800NumRow"
        :key="`tcnum-${idx}`"
        type="button"
        class="tc800-key tc800-blue-pill"
        :class="{ pressed: pressedKeys.has(`tcnum-${idx}`) }"
        @pointerdown.prevent="handlePointerDown(key, `tcnum-${idx}`)"
        @pointerup.prevent="handlePointerUp(key, `tcnum-${idx}`)"
        @pointercancel="handlePointerUp(key, `tcnum-${idx}`)"
        @pointerleave="handlePointerUp(key, `tcnum-${idx}`)"
      >
        <span>{{ key.label }}</span>
      </button>
    </div>

    <!-- 主字母区第 1 行：Q ~ P + 帮助（11 键） -->
    <div class="tc800-alpha-row">
      <div v-for="(key, idx) in tc800RowQ" :key="`tcq-${idx}`" class="tc800-key-cell">
        <span class="tc800-sup">{{ key.superscript || '\u00A0' }}</span>
        <button
          type="button"
          class="tc800-key tc800-ivory-key"
          :class="[...(key.classes || []), { pressed: pressedKeys.has(`tcq-${idx}`) }]"
          @pointerdown.prevent="handlePointerDown(key, `tcq-${idx}`)"
          @pointerup.prevent="handlePointerUp(key, `tcq-${idx}`)"
          @pointercancel="handlePointerUp(key, `tcq-${idx}`)"
          @pointerleave="handlePointerUp(key, `tcq-${idx}`)"
        >
          <span class="tc-main-lbl">{{ key.label }}</span>
          <span v-if="key.subscript" class="tc-sub-lbl">{{ key.subscript }}</span>
        </button>
      </div>
    </div>

    <!-- 主字母区第 2 行：A ~ L + . + 上翻页（11 键） -->
    <div class="tc800-alpha-row">
      <div v-for="(key, idx) in tc800RowA" :key="`tca-${idx}`" class="tc800-key-cell">
        <span class="tc800-sup">{{ key.superscript || '\u00A0' }}</span>
        <button
          type="button"
          class="tc800-key"
          :class="[
            key.classes?.includes('tc-blue-nav') ? 'tc800-blue-nav' : 'tc800-ivory-key',
            ...(key.classes || []),
            { pressed: pressedKeys.has(`tca-${idx}`) }
          ]"
          :aria-label="key.label"
          @pointerdown.prevent="handlePointerDown(key, `tca-${idx}`)"
          @pointerup.prevent="handlePointerUp(key, `tca-${idx}`)"
          @pointercancel="handlePointerUp(key, `tca-${idx}`)"
          @pointerleave="handlePointerUp(key, `tca-${idx}`)"
        >
          <template v-if="key.icon === 'pgup'">
            <svg viewBox="0 0 18 18" width="18" height="18" fill="currentColor" aria-hidden="true">
              <polygon points="9,2.5 15.5,8.5 2.5,8.5" />
              <polygon points="9,9.5 15.5,15.5 2.5,15.5" />
            </svg>
          </template>
          <template v-else>
            <span class="tc-main-lbl">{{ key.label }}</span>
            <span v-if="key.subscript" class="tc-sub-lbl">{{ key.subscript }}</span>
          </template>
        </button>
      </div>
    </div>

    <!-- 底部两行 + 右下角 RESET / 下翻页 / 十字方向键 -->
    <div class="tc800-lower-zone">
      <div class="tc800-lower-left">
        <!-- 第 3 行：Z ~ M + -（8 键） -->
        <div class="tc800-row-z">
          <div v-for="(key, idx) in tc800RowZ" :key="`tcz-${idx}`" class="tc800-key-cell">
            <span class="tc800-sup">{{ key.superscript || '\u00A0' }}</span>
            <button
              type="button"
              class="tc800-key tc800-ivory-key"
              :class="[...(key.classes || []), { pressed: pressedKeys.has(`tcz-${idx}`) }]"
              @pointerdown.prevent="handlePointerDown(key, `tcz-${idx}`)"
              @pointerup.prevent="handlePointerUp(key, `tcz-${idx}`)"
              @pointercancel="handlePointerUp(key, `tcz-${idx}`)"
              @pointerleave="handlePointerUp(key, `tcz-${idx}`)"
            >
              <span class="tc-main-lbl">{{ key.label }}</span>
              <span v-if="key.subscript" class="tc-sub-lbl">{{ key.subscript }}</span>
            </button>
          </div>
        </div>

        <!-- 第 4 行：橙色功能键排（Shift 符号 输入法 中/英 返回 空格 输入） -->
        <div class="tc800-row-bottom">
          <div
            v-for="(key, idx) in tc800RowBottom"
            :key="`tcbot-${idx}`"
            class="tc800-key-cell"
            :class="{ 'is-enter': key.classes?.includes('tc-enter') }"
          >
            <span class="tc800-sup">{{ key.superscript || '\u00A0' }}</span>
            <button
              type="button"
              class="tc800-key tc800-orange-key"
              :class="[...(key.classes || []), { pressed: pressedKeys.has(`tcbot-${idx}`) }]"
              @pointerdown.prevent="handlePointerDown(key, `tcbot-${idx}`)"
              @pointerup.prevent="handlePointerUp(key, `tcbot-${idx}`)"
              @pointercancel="handlePointerUp(key, `tcbot-${idx}`)"
              @pointerleave="handlePointerUp(key, `tcbot-${idx}`)"
            >
              <span class="tc-main-lbl">{{ key.label }}</span>
            </button>
          </div>
        </div>
      </div>

      <!-- 右下角：RESET 孔 + 蓝色下翻页 + 蓝色四向菱形方向键 -->
      <div class="tc800-nav-cluster">
        <div class="tc800-nav-top-strip">
          <div class="tc800-reset-pin" aria-hidden="true">
            <span class="tc800-reset-dot"></span>
            <span class="tc800-reset-text">RESET</span>
          </div>
          <button
            type="button"
            class="tc800-key tc800-blue-nav tc800-pgdn-btn"
            :class="{ pressed: pressedKeys.has('tc-pgdn') }"
            aria-label="下翻页"
            @pointerdown.prevent="handlePointerDown(tc800PgDnKey, 'tc-pgdn')"
            @pointerup.prevent="handlePointerUp(tc800PgDnKey, 'tc-pgdn')"
            @pointercancel="handlePointerUp(tc800PgDnKey, 'tc-pgdn')"
            @pointerleave="handlePointerUp(tc800PgDnKey, 'tc-pgdn')"
          >
            <svg viewBox="0 0 18 18" width="18" height="18" fill="currentColor" aria-hidden="true">
              <polygon points="2.5,2.5 15.5,2.5 9,8.5" />
              <polygon points="2.5,9.5 15.5,9.5 9,15.5" />
            </svg>
          </button>
        </div>

        <div class="tc800-dpad">
          <button
            type="button"
            class="tc800-key tc800-blue-nav dpad-btn dpad-up"
            :class="{ pressed: pressedKeys.has('tc-up') }"
            aria-label="上"
            @pointerdown.prevent="handlePointerDown(tc800DirKeys.up, 'tc-up')"
            @pointerup.prevent="handlePointerUp(tc800DirKeys.up, 'tc-up')"
            @pointercancel="handlePointerUp(tc800DirKeys.up, 'tc-up')"
            @pointerleave="handlePointerUp(tc800DirKeys.up, 'tc-up')"
          >
            <svg viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
              <polygon points="8,3 14,13 2,13" />
            </svg>
          </button>
          <button
            type="button"
            class="tc800-key tc800-blue-nav dpad-btn dpad-left"
            :class="{ pressed: pressedKeys.has('tc-left') }"
            aria-label="左"
            @pointerdown.prevent="handlePointerDown(tc800DirKeys.left, 'tc-left')"
            @pointerup.prevent="handlePointerUp(tc800DirKeys.left, 'tc-left')"
            @pointercancel="handlePointerUp(tc800DirKeys.left, 'tc-left')"
            @pointerleave="handlePointerUp(tc800DirKeys.left, 'tc-left')"
          >
            <svg viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
              <polygon points="3,8 13,2 13,14" />
            </svg>
          </button>
          <button
            type="button"
            class="tc800-key tc800-blue-nav dpad-btn dpad-right"
            :class="{ pressed: pressedKeys.has('tc-right') }"
            aria-label="右"
            @pointerdown.prevent="handlePointerDown(tc800DirKeys.right, 'tc-right')"
            @pointerup.prevent="handlePointerUp(tc800DirKeys.right, 'tc-right')"
            @pointercancel="handlePointerUp(tc800DirKeys.right, 'tc-right')"
            @pointerleave="handlePointerUp(tc800DirKeys.right, 'tc-right')"
          >
            <svg viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
              <polygon points="13,8 3,2 3,14" />
            </svg>
          </button>
          <button
            type="button"
            class="tc800-key tc800-blue-nav dpad-btn dpad-down"
            :class="{ pressed: pressedKeys.has('tc-down') }"
            aria-label="下"
            @pointerdown.prevent="handlePointerDown(tc800DirKeys.down, 'tc-down')"
            @pointerup.prevent="handlePointerUp(tc800DirKeys.down, 'tc-down')"
            @pointercancel="handlePointerUp(tc800DirKeys.down, 'tc-down')"
            @pointerleave="handlePointerUp(tc800DirKeys.down, 'tc-down')"
          >
            <svg viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
              <polygon points="2,3 14,3 8,13" />
            </svg>
          </button>
        </div>
      </div>
    </div>
  </div>

  <!-- 下机身主键盘区：TC1000S 纯音王独立实体还原布局 -->
  <div v-else-if="isTc1000" class="virtual-keyboard tc1k-deck-kb">
    <!-- 顶排功能区：左电源闪电标 + 左倒梯形扬声器孔 + 6颗天蓝椭圆快捷键 + 右倒梯形扬声器孔 + 右耳机标 -->
    <div class="tc1k-top-band">
      <div class="tc1k-side-ornament left" aria-hidden="true">
        <svg class="tc1k-side-icon" viewBox="0 0 18 18" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">
          <polyline points="11,2 5.5,9.5 10.5,9.5 7,16" />
        </svg>
        <div class="tc1k-speaker-wedge left">
          <div class="spk-row"><span v-for="n in 7" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 6" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 4" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 2" :key="n"></span></div>
        </div>
      </div>

      <div class="tc1k-shortcut-row">
        <div v-for="(key, idx) in tc1000ShortcutRow" :key="`tc1k-sc-${idx}`" class="tc1k-pill-cell">
          <span class="tc1k-sup tc1k-sup-top">{{ key.superscript }}</span>
          <button
            type="button"
            class="tc1k-key tc1k-blue-oval"
            :class="{ pressed: pressedKeys.has(`tc1k-sc-${idx}`) }"
            @pointerdown.prevent="handlePointerDown(key, `tc1k-sc-${idx}`)"
            @pointerup.prevent="handlePointerUp(key, `tc1k-sc-${idx}`)"
            @pointercancel="handlePointerUp(key, `tc1k-sc-${idx}`)"
            @pointerleave="handlePointerUp(key, `tc1k-sc-${idx}`)"
          >
            <span>{{ key.label }}</span>
          </button>
        </div>
      </div>

      <div class="tc1k-side-ornament right" aria-hidden="true">
        <div class="tc1k-speaker-wedge right">
          <div class="spk-row"><span v-for="n in 7" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 6" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 4" :key="n"></span></div>
          <div class="spk-row"><span v-for="n in 2" :key="n"></span></div>
        </div>
        <svg class="tc1k-side-icon" viewBox="0 0 18 18" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">
          <path d="M3.5 11.5v-2a5.5 5.5 0 0 1 11 0v2" />
          <rect x="2.5" y="10.5" width="2.6" height="4.4" rx="1.2" />
          <rect x="12.9" y="10.5" width="2.6" height="4.4" rx="1.2" />
        </svg>
      </div>
    </div>

    <!-- 第二排控制键：粉红 ON/OFF + 白色 F1~F4 + 天蓝 复读 / 网络(视听教材) / 发音 -->
    <div class="tc1k-ctrl-row">
      <div
        v-for="(key, idx) in tc1000CtrlRow"
        :key="`tc1k-ctrl-${idx}`"
        class="tc1k-pill-cell"
        :class="{ 'is-power-cell': key.classes?.includes('tc1k-power-oval') }"
      >
        <span class="tc1k-sup tc1k-sup-ctrl">{{ key.superscript || '\u00A0' }}</span>
        <button
          type="button"
          class="tc1k-key"
          :class="[...(key.classes || []), { pressed: pressedKeys.has(`tc1k-ctrl-${idx}`) }]"
          :aria-label="key.label"
          @pointerdown.prevent="handlePointerDown(key, `tc1k-ctrl-${idx}`)"
          @pointerup.prevent="handlePointerUp(key, `tc1k-ctrl-${idx}`)"
          @pointercancel="handlePointerUp(key, `tc1k-ctrl-${idx}`)"
          @pointerleave="handlePointerUp(key, `tc1k-ctrl-${idx}`)"
        >
          <template v-if="key.classes?.includes('tc1k-power-oval')">
            <span class="tc1k-power-txt">ON/<br />OFF</span>
          </template>
          <template v-else>
            <span>{{ key.label }}</span>
          </template>
        </button>
      </div>
    </div>

    <!-- 主字母 / 蓝标数字 / 粉红输入 / 导航键区（4 × 10） -->
    <div v-for="(row, rowIndex) in tc1000MainRows" :key="`tc1k-r-${rowIndex}`" class="tc1k-main-row">
      <div
        v-for="(key, colIndex) in row"
        :key="`tc1k-${rowIndex}-${colIndex}`"
        class="tc1k-key-cell"
      >
        <span class="tc1k-sup tc1k-sup-main">{{ key.superscript || '\u00A0' }}</span>
        <button
          type="button"
          class="tc1k-key tc1k-pillow-key"
          :class="[...(key.classes || []), { pressed: pressedKeys.has(`tc1k-${rowIndex}-${colIndex}`) }]"
          :aria-label="key.label"
          @pointerdown.prevent="handlePointerDown(key, `tc1k-${rowIndex}-${colIndex}`)"
          @pointerup.prevent="handlePointerUp(key, `tc1k-${rowIndex}-${colIndex}`)"
          @pointercancel="handlePointerUp(key, `tc1k-${rowIndex}-${colIndex}`)"
          @pointerleave="handlePointerUp(key, `tc1k-${rowIndex}-${colIndex}`)"
        >
          <template v-if="key.classes?.includes('tc1k-num-key')">
            <span class="tc1k-main-lbl" :class="{ 'tc1k-stack-lbl': key.classes?.includes('tc1k-sym-0') }">
              <template v-if="key.classes?.includes('tc1k-sym-0')">符<br />号</template>
              <template v-else>{{ key.label }}</template>
            </span>
            <span class="tc1k-num-badge">{{ key.subscript }}</span>
          </template>
          <template v-else-if="key.classes?.includes('tc1k-esc-key')">
            <span class="tc1k-stack-pair">
              <span class="tc1k-stack-top">{{ key.label }}</span>
              <span class="tc1k-stack-bot">{{ key.subscript }}</span>
            </span>
          </template>
          <template v-else-if="key.classes?.includes('tc1k-space-key')">
            <span class="tc1k-stack-pair">
              <span class="tc1k-stack-top">{{ key.label }}</span>
              <span class="tc1k-stack-bot tc1k-blue-txt">{{ key.subscript }}</span>
            </span>
          </template>
          <template v-else-if="key.icon">
            <span class="tc1k-nav-icon" :aria-label="key.label">
              <svg v-if="key.icon === 'pgup'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                <polygon points="8,1.5 14,7 2,7" />
                <polygon points="8,8.5 14,14 2,14" />
              </svg>
              <svg v-else-if="key.icon === 'pgdn'" viewBox="0 0 16 16" width="15" height="15" fill="currentColor" aria-hidden="true">
                <polygon points="2,2 14,2 8,7.5" />
                <polygon points="2,9 14,9 8,14.5" />
              </svg>
              <svg v-else-if="key.icon === 'up'" viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
                <polygon points="8,3 14,13 2,13" />
              </svg>
              <svg v-else-if="key.icon === 'down'" viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
                <polygon points="2,3 14,3 8,13" />
              </svg>
              <svg v-else-if="key.icon === 'left'" viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
                <rect x="2" y="3" width="2" height="10" rx="0.5" />
                <polygon points="13.5,2.5 5.5,8 13.5,13.5" />
              </svg>
              <svg v-else-if="key.icon === 'right'" viewBox="0 0 16 16" width="14" height="14" fill="currentColor" aria-hidden="true">
                <polygon points="2.5,2.5 10.5,8 2.5,13.5" />
                <rect x="12" y="3" width="2" height="10" rx="0.5" />
              </svg>
            </span>
            <span v-if="key.subscript" class="tc1k-nav-sub">{{ key.subscript }}</span>
          </template>
          <template v-else>
            <span class="tc1k-main-lbl">{{ key.label }}</span>
            <span v-if="key.subscript" class="tc1k-sub-lbl">{{ key.subscript }}</span>
          </template>
        </button>
      </div>
    </div>
  </div>

  <!-- 下机身主键盘区（NC2000 / NC1020 / NC3000 经典布局） -->
  <div v-else class="virtual-keyboard">
    <!-- 顶排功能小键（发音/报时 + RESET孔 + 英汉~网络） -->
    <div class="keyboard-row fun-row">
      <div
        v-for="(key, colIndex) in funRow"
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

    <!-- 主字母、数字与导航键区（4 行） -->
    <div v-for="(row, rowIndex) in mainRows" :key="rowIndex" class="keyboard-row main-row">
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
const isTc1000 = computed(() => props.model === 'tc1000');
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
  SDLK_CAPSLOCK: 0x40000039,
  SDLK_LSHIFT: 0x400000E1,
  SDLK_RSHIFT: 0x400000E5,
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
const defaultFunRow: KeyData[] = [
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

// NC3000 顶排快捷键映射（与 items3000_special F5~F11 一一对应）
const nc3kFunRow: KeyData[] = [
  { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'], classes: ['fun-key', 'fun-sky'] },
  { label: '报时', subscript: '', superscript: '', sdlKeys: ['SDLK_QUOTE'], classes: ['fun-key', 'fun-sky'] },
  emptyKey,
  { label: '英汉', subscript: '', superscript: '汉英', sdlKeys: ['SDLK_F5'], classes: ['fun-key', 'fun-sage'] },
  { label: 'AHD', subscript: '', superscript: '词库', sdlKeys: ['SDLK_F6'], classes: ['fun-key', 'fun-sage'] },
  { label: '剑桥', subscript: '', superscript: '学习', sdlKeys: ['SDLK_F7'], classes: ['fun-key', 'fun-sage'] },
  { label: 'PDA', subscript: '', superscript: '游戏', sdlKeys: ['SDLK_F8'], classes: ['fun-key', 'fun-sage'] },
  { label: '计算', subscript: '', superscript: '换算', sdlKeys: ['SDLK_F9'], classes: ['fun-key', 'fun-sage'] },
  { label: '时间', subscript: '', superscript: '系统', sdlKeys: ['SDLK_F10'], classes: ['fun-key', 'fun-sage'] },
  { label: '网络', subscript: '', superscript: '', sdlKeys: ['SDLK_F11'], classes: ['fun-key', 'fun-sage'] },
];

const funRow = computed<KeyData[]>(() => {
  if (props.model === 'nc3000') return nc3kFunRow;
  return defaultFunRow;
});

// ==================== TC1000S 纯音王实体键盘完整定义（严格 1:1 还原实机布局与 BIOS 矩阵） ====================
const tc1000ShortcutRow: KeyData[] = [
  { label: '英汉', subscript: '', superscript: '汉英', sdlKeys: ['SDLK_F5'] },
  { label: '剑桥', subscript: '', superscript: '学习', sdlKeys: ['SDLK_F7'] },
  { label: '计算', subscript: '', superscript: '换算', sdlKeys: ['SDLK_F9'] },
  { label: '时间', subscript: '', superscript: '系统', sdlKeys: ['SDLK_F10'] },
  { label: '资讯', subscript: '', superscript: '百科', sdlKeys: ['SDLK_F8'] },
  { label: '新华', subscript: '', superscript: '词库', sdlKeys: ['SDLK_F6'] },
];

const tc1000CtrlRow: KeyData[] = [
  { label: 'ON/OFF', subscript: '', superscript: '', sdlKeys: ['SDLK_F12'], classes: ['tc1k-power-oval'] },
  { label: 'F1', subscript: '', superscript: '插入', sdlKeys: ['SDLK_F1'], classes: ['tc1k-white-oval'] },
  { label: 'F2', subscript: '', superscript: '删除', sdlKeys: ['SDLK_F2'], classes: ['tc1k-white-oval'] },
  { label: 'F3', subscript: '', superscript: '查找', sdlKeys: ['SDLK_F3'], classes: ['tc1k-white-oval'] },
  { label: 'F4', subscript: '', superscript: '修改', sdlKeys: ['SDLK_F4'], classes: ['tc1k-white-oval'] },
  { label: '复读', subscript: '', superscript: '', sdlKeys: ['SDLK_QUOTE'], classes: ['tc1k-blue-oval'] },
  { label: '网络', subscript: '', superscript: '视听教材', sdlKeys: ['SDLK_F11'], classes: ['tc1k-blue-oval'] },
  { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'], classes: ['tc1k-blue-oval'] },
];

const tc1000MainRows: KeyData[][] = [
  // Row Q
  [
    { label: 'Q', subscript: 'sin', superscript: 'sin⁻¹', sdlKeys: ['SDLK_q'] },
    { label: 'W', subscript: 'cos', superscript: 'cos⁻¹', sdlKeys: ['SDLK_w'] },
    { label: 'E', subscript: 'tan', superscript: 'tan⁻¹', sdlKeys: ['SDLK_e'] },
    { label: 'R', subscript: '1/x', superscript: 'hyp', sdlKeys: ['SDLK_r'] },
    { label: 'T', subscript: '7', superscript: '', sdlKeys: ['SDLK_t', 'SDLK_7'], classes: ['tc1k-num-key'] },
    { label: 'Y', subscript: '8', superscript: '', sdlKeys: ['SDLK_y', 'SDLK_8'], classes: ['tc1k-num-key'] },
    { label: 'U', subscript: '9', superscript: '', sdlKeys: ['SDLK_u', 'SDLK_9'], classes: ['tc1k-num-key'] },
    { label: 'I', subscript: '%', superscript: '', sdlKeys: ['SDLK_i'], classes: ['tc1k-blue-sub'] },
    { label: 'O', subscript: '÷', superscript: '#', sdlKeys: ['SDLK_o'], classes: ['tc1k-blue-sub'] },
    { label: 'P', subscript: 'MC', superscript: '☎', sdlKeys: ['SDLK_p'], classes: ['tc1k-blue-sub'] },
  ],
  // Row A
  [
    { label: 'A', subscript: 'log', superscript: '10ˣ', sdlKeys: ['SDLK_a'] },
    { label: 'S', subscript: 'ln', superscript: 'eˣ', sdlKeys: ['SDLK_s'] },
    { label: 'D', subscript: 'xʸ', superscript: 'ʸ√x', sdlKeys: ['SDLK_d'] },
    { label: 'F', subscript: '√', superscript: 'x²', sdlKeys: ['SDLK_f'] },
    { label: 'G', subscript: '4', superscript: '', sdlKeys: ['SDLK_g', 'SDLK_4'], classes: ['tc1k-num-key'] },
    { label: 'H', subscript: '5', superscript: '', sdlKeys: ['SDLK_h', 'SDLK_5'], classes: ['tc1k-num-key'] },
    { label: 'J', subscript: '6', superscript: '', sdlKeys: ['SDLK_j', 'SDLK_6'], classes: ['tc1k-num-key'] },
    { label: 'K', subscript: '±', superscript: '?', sdlKeys: ['SDLK_k'], classes: ['tc1k-blue-sub'] },
    { label: 'L', subscript: '×', superscript: '*', sdlKeys: ['SDLK_l'], classes: ['tc1k-blue-sub'] },
    { label: '输入', subscript: '', superscript: 'MR', sdlKeys: ['SDLK_RETURN'], classes: ['tc1k-pink-enter'] },
  ],
  // Row Z
  [
    { label: 'Z', subscript: '(', superscript: ')', sdlKeys: ['SDLK_z'] },
    { label: 'X', subscript: 'π', superscript: 'X!', sdlKeys: ['SDLK_x'] },
    { label: 'C', subscript: 'EXP', superscript: '。\'\"', sdlKeys: ['SDLK_c'] },
    { label: 'V', subscript: 'C', superscript: '', sdlKeys: ['SDLK_v'], classes: ['tc1k-rose-sub'] },
    { label: 'B', subscript: '1', superscript: '', sdlKeys: ['SDLK_b', 'SDLK_1'], classes: ['tc1k-num-key'] },
    { label: 'N', subscript: '2', superscript: '', sdlKeys: ['SDLK_n', 'SDLK_2'], classes: ['tc1k-num-key'] },
    { label: 'M', subscript: '3', superscript: '', sdlKeys: ['SDLK_m', 'SDLK_3'], classes: ['tc1k-num-key'] },
    { label: '上翻页', subscript: '税', superscript: '', sdlKeys: ['SDLK_COMMA'], classes: ['tc1k-nav-key', 'tc1k-nav-tax'], icon: 'pgup' },
    { label: '上', subscript: '−', superscript: '', sdlKeys: ['SDLK_UP'], classes: ['tc1k-nav-key'], icon: 'up' },
    { label: '下翻页', subscript: 'M-', superscript: '', sdlKeys: ['SDLK_SLASH'], classes: ['tc1k-nav-key'], icon: 'pgdn' },
  ],
  // Row Bottom
  [
    { label: '求助', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFTBRACKET'], classes: ['tc1k-help-key'] },
    { label: '中英数', subscript: '', superscript: 'SHIFT', sdlKeys: ['SDLK_RIGHTBRACKET'], classes: ['tc1k-mod-key'] },
    { label: '输入法', subscript: '', superscript: '反查 CAPS', sdlKeys: ['SDLK_BACKSLASH'], classes: ['tc1k-mod-key'] },
    { label: '跳出', subscript: 'AC', superscript: '', sdlKeys: ['SDLK_ESCAPE'], classes: ['tc1k-esc-key'] },
    { label: '符号', subscript: '0', superscript: '续查', sdlKeys: ['SDLK_0'], classes: ['tc1k-num-key', 'tc1k-sym-0'] },
    { label: '.', subscript: '•', superscript: '—', sdlKeys: ['SDLK_PERIOD'], classes: ['tc1k-num-key', 'tc1k-sym-dot'] },
    { label: '空格', subscript: '=', superscript: '✓', sdlKeys: ['SDLK_EQUALS', 'SDLK_SPACE'], classes: ['tc1k-space-key'] },
    { label: '左', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFT'], classes: ['tc1k-nav-key'], icon: 'left' },
    { label: '下', subscript: '+', superscript: '', sdlKeys: ['SDLK_DOWN'], classes: ['tc1k-nav-key'], icon: 'down' },
    { label: '右', subscript: 'M+', superscript: '', sdlKeys: ['SDLK_RIGHT'], classes: ['tc1k-nav-key'], icon: 'right' },
  ],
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

// ==================== TC800 实体键盘完整定义（严格 1:1 还原实机布局） ====================
const tc800PowerKey: KeyData = { label: '开/关', subscript: '', superscript: '', sdlKeys: ['SDLK_F12'] };
const tc800PronounceKey: KeyData = { label: '发音', subscript: '', superscript: '', sdlKeys: ['SDLK_SEMICOLON'] };

const tc800LeftStackKeys: KeyData[] = [
  { label: '网络', subscript: '', superscript: '', sdlKeys: ['SDLK_F11'] },
  { label: '目录', subscript: '', superscript: '', sdlKeys: ['SDLK_F8'] },
];

const tc800DarkFuncKeys: KeyData[] = [
  { label: '英汉', subscript: '', superscript: '汉英', sdlKeys: ['SDLK_F5'] },
  { label: '剑桥', subscript: '', superscript: '学习', sdlKeys: ['SDLK_F6'] },
  { label: '新华', subscript: '', superscript: '词库', sdlKeys: ['SDLK_F7'] },
  { label: '时间', subscript: '', superscript: '娱乐', sdlKeys: ['SDLK_F10'] },
];

const tc800FKeys: KeyData[] = [
  { label: 'F1', subscript: '', superscript: '插入', sdlKeys: ['SDLK_F1'] },
  { label: 'F2', subscript: '', superscript: '删除', sdlKeys: ['SDLK_F2'] },
  { label: 'F3', subscript: '', superscript: '查找', sdlKeys: ['SDLK_F3'] },
  { label: 'F4', subscript: '', superscript: '修改', sdlKeys: ['SDLK_F4'] },
];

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

const tc800RowQ: KeyData[] = [
  { label: 'Q', subscript: 'sin', superscript: 'sin⁻¹', sdlKeys: ['SDLK_q'] },
  { label: 'W', subscript: 'cos', superscript: 'cos⁻¹', sdlKeys: ['SDLK_w'] },
  { label: 'E', subscript: 'tan', superscript: 'tan⁻¹', sdlKeys: ['SDLK_e'] },
  { label: 'R', subscript: '1/x', superscript: 'hyp', sdlKeys: ['SDLK_r'] },
  { label: 'T', subscript: '+', superscript: '', sdlKeys: ['SDLK_t'] },
  { label: 'Y', subscript: '-', superscript: '', sdlKeys: ['SDLK_y'] },
  { label: 'U', subscript: '×', superscript: '', sdlKeys: ['SDLK_u'] },
  { label: 'I', subscript: '÷', superscript: '', sdlKeys: ['SDLK_i'] },
  { label: 'O', subscript: '±', superscript: '', sdlKeys: ['SDLK_o'] },
  { label: 'P', subscript: '%', superscript: '', sdlKeys: ['SDLK_p'] },
  { label: '帮助', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFTBRACKET'], classes: ['tc-help'] },
];

const tc800RowA: KeyData[] = [
  { label: 'A', subscript: 'log', superscript: '10ˣ', sdlKeys: ['SDLK_a'] },
  { label: 'S', subscript: 'ln', superscript: 'eˣ', sdlKeys: ['SDLK_s'] },
  { label: 'D', subscript: 'xʸ', superscript: 'ʸ√x', sdlKeys: ['SDLK_d'] },
  { label: 'F', subscript: '√', superscript: 'x²', sdlKeys: ['SDLK_f'] },
  { label: 'G', subscript: 'M+', superscript: '', sdlKeys: ['SDLK_g'] },
  { label: 'H', subscript: 'M-', superscript: '', sdlKeys: ['SDLK_h'] },
  { label: 'J', subscript: 'MR', superscript: '', sdlKeys: ['SDLK_j'] },
  { label: 'K', subscript: 'MC', superscript: '?', sdlKeys: ['SDLK_k'] },
  { label: 'L', subscript: '', superscript: '*', sdlKeys: ['SDLK_l'] },
  { label: '•', subscript: '', superscript: '', sdlKeys: ['SDLK_PERIOD'], classes: ['tc-dot'] },
  { label: '上翻页', subscript: '', superscript: '', sdlKeys: ['SDLK_COMMA'], classes: ['tc-blue-nav'], icon: 'pgup' },
];

const tc800RowZ: KeyData[] = [
  { label: 'Z', subscript: '(', superscript: ')', sdlKeys: ['SDLK_z'] },
  { label: 'X', subscript: 'π', superscript: 'x!', sdlKeys: ['SDLK_x'] },
  { label: 'C', subscript: 'exp', superscript: '角度', sdlKeys: ['SDLK_c'] },
  { label: 'V', subscript: '', superscript: '', sdlKeys: ['SDLK_v'] },
  { label: 'B', subscript: '', superscript: '', sdlKeys: ['SDLK_b'] },
  { label: 'N', subscript: 'AC', superscript: '', sdlKeys: ['SDLK_n'] },
  { label: 'M', subscript: 'C', superscript: '', sdlKeys: ['SDLK_m'] },
  { label: '—', subscript: '', superscript: '', sdlKeys: ['SDLK_MINUS'], classes: ['tc-minus'] },
];

const tc800RowBottom: KeyData[] = [
  { label: 'Shift', subscript: '', superscript: 'Caps', sdlKeys: ['SDLK_LSHIFT'] },
  { label: '符号', subscript: '', superscript: '续查', sdlKeys: ['SDLK_EQUALS'] },
  { label: '输入法', subscript: '', superscript: '反查', sdlKeys: ['SDLK_BACKSLASH'] },
  { label: '中/英', subscript: '', superscript: '', sdlKeys: ['SDLK_RIGHTBRACKET'] },
  { label: '返回', subscript: '', superscript: '', sdlKeys: ['SDLK_ESCAPE'] },
  { label: '空格', subscript: '', superscript: '', sdlKeys: ['SDLK_SPACE'] },
  { label: '输入', subscript: '', superscript: '=', sdlKeys: ['SDLK_RETURN'], classes: ['tc-enter'] },
];

const tc800PgDnKey: KeyData = { label: '下翻页', subscript: '', superscript: '', sdlKeys: ['SDLK_SLASH'], icon: 'pgdn' };
const tc800DirKeys = {
  up: { label: '上', subscript: '', superscript: '', sdlKeys: ['SDLK_UP'] } as KeyData,
  down: { label: '下', subscript: '', superscript: '', sdlKeys: ['SDLK_DOWN'] } as KeyData,
  left: { label: '左', subscript: '', superscript: '', sdlKeys: ['SDLK_LEFT'] } as KeyData,
  right: { label: '右', subscript: '', superscript: '', sdlKeys: ['SDLK_RIGHT'] } as KeyData,
};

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
}

/* ==================== TC800 实体银灰金属下机身与彩色立体按键 ==================== */
.tc800-deck-kb {
  gap: 8px;
  padding: 12px 20px 10px;
}

.tc800-top-band {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 14px;
  padding: 2px 6px 8px;
}

/* 左右对称双排斜切条形扬声器格栅 */
.tc800-speaker-grille {
  display: grid;
  grid-template-columns: repeat(4, 7px);
  grid-template-rows: repeat(2, 24px);
  gap: 7px 9px;
  padding: 4px 6px;
  flex-shrink: 0;

  &.left {
    transform: skewX(-10deg);
  }

  &.right {
    transform: skewX(10deg);
  }
}

.tc800-speaker-slot {
  width: 7px;
  height: 24px;
  border-radius: 999px;
  background: linear-gradient(180deg, #101318 0%, #242933 65%, #373d49 100%);
  box-shadow:
    inset 0 2px 3px rgba(0, 0, 0, 0.85),
    0 1px 0 rgba(255, 255, 255, 0.45);
}

.tc800-power-col,
.tc800-pronounce-col {
  display: flex;
  align-items: center;
  justify-content: center;
  flex-shrink: 0;
}

.tc800-net-col {
  display: flex;
  flex-direction: column;
  gap: 11px;
  width: 76px;
  flex-shrink: 0;
}

.tc800-center-pills {
  flex: 1;
  display: flex;
  flex-direction: column;
  gap: 5px;
  max-width: 470px;
}

.tc800-pill-row {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 14px;
}

.tc800-pill-cell {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2px;
}

.tc800-sup {
  font-size: 12px;
  font-weight: 700;
  color: #2c313a;
  line-height: 1.1;
  height: 15px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  white-space: nowrap;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.45);

  &.dark-sup {
    color: #232730;
  }
}

/* TC800 通用立体键帽基类 */
.tc800-key {
  border: 1px solid #59606c;
  cursor: pointer;
  user-select: none;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 4px;
  font-family: var(--font-sans);
  font-weight: 700;
  transition: transform 0.06s ease, filter 0.08s ease, box-shadow 0.06s ease;
  box-shadow:
    0 2px 3px rgba(18, 22, 30, 0.46),
    inset 0 -3px 0 rgba(0, 0, 0, 0.22),
    inset 0 1.5px 1px rgba(255, 255, 255, 0.62);

  &:hover {
    filter: brightness(1.04);
  }

  &:active,
  &.pressed {
    transform: translateY(1.5px);
    box-shadow:
      0 0.5px 1px rgba(18, 22, 30, 0.42),
      inset 0 -1px 0 rgba(0, 0, 0, 0.2),
      inset 0 1.5px 2px rgba(0, 0, 0, 0.18);
  }
}

/* 粉红 开/关 键 */
.tc800-pink-key {
  width: 78px;
  height: 36px;
  border-radius: 12px;
  border-color: #9e4f82;
  background: linear-gradient(180deg, #f3a5d2 0%, #e17fb8 54%, #cb65a2 100%);
  color: #361228;
  font-size: 16px;
  letter-spacing: 0.03em;
}

/* 橙色 发音 椭圆键 */
.tc800-orange-pill {
  width: 82px;
  height: 36px;
  border-radius: 14px;
  border-color: #a8490b;
  background: linear-gradient(180deg, #ff9d44 0%, #f07b1e 55%, #d6610c 100%);
  color: #fffaf4;
  font-size: 16px;
  letter-spacing: 0.06em;
  text-shadow: 0 1px 1px rgba(112, 42, 4, 0.45);
}

/* 银白珍珠椭圆键（网络/目录/F1-F4） */
.tc800-pearl-pill {
  width: 100%;
  height: 29px;
  border-radius: 14px;
  border-color: #7c828d;
  background: linear-gradient(180deg, #f7f8fa 0%, #e1e5eb 55%, #cbd0d9 100%);
  color: #20252f;
  font-size: 14px;
}

/* 深炭灰金属椭圆键（英汉/剑桥/新华/时间） */
.tc800-dark-pill {
  width: 100%;
  height: 29px;
  border-radius: 14px;
  border-color: #2d323b;
  background: linear-gradient(180deg, #68707d 0%, #4b525e 52%, #363c46 100%);
  color: #f3f5f8;
  font-size: 14px;
  letter-spacing: 0.04em;
  box-shadow:
    0 2px 3px rgba(14, 18, 24, 0.55),
    inset 0 -3px 0 rgba(10, 12, 16, 0.45),
    inset 0 1.5px 1px rgba(255, 255, 255, 0.34);
}

/* 天蓝色椭圆数字键排（1 ~ 0） */
.tc800-blue-num-row {
  display: grid;
  grid-template-columns: repeat(10, minmax(0, 1fr));
  gap: 14px;
  padding: 0 26px 4px;
}

.tc800-blue-pill {
  width: 100%;
  height: 30px;
  border-radius: 999px;
  border-color: #3f71b2;
  background: linear-gradient(180deg, #8cc0f8 0%, #64a1eb 54%, #4c89d9 100%);
  color: #ffffff;
  font-size: 16px;
  text-shadow: 0 1px 1px rgba(24, 52, 98, 0.45);
}

/* 主字母 11 列排（Q~P+帮助、A~L+.+上翻页） */
.tc800-alpha-row {
  display: grid;
  grid-template-columns: repeat(11, minmax(0, 1fr));
  gap: 10px;
  align-items: end;
}

.tc800-key-cell {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2px;
  min-width: 0;
}

/* 半透明奶白/米银水晶键帽（Q~Z 字母与 . / - / 帮助） */
.tc800-ivory-key {
  width: 100%;
  height: 49px;
  padding: 2px 6px 5px;
  border-radius: 13px;
  border-color: #7c807c;
  background: linear-gradient(180deg, #f3f1e8 0%, #e4e1d4 54%, #d0ccc0 100%);
  color: #1c2028;

  .tc-main-lbl {
    font-size: 22px;
    font-weight: 700;
    line-height: 1;
  }

  .tc-sub-lbl {
    font-size: 12px;
    font-weight: 700;
    color: #37404e;
    align-self: flex-end;
    margin-bottom: 3px;
    line-height: 1;
  }

  &.tc-help .tc-main-lbl {
    font-size: 16px;
  }

  &.tc-dot .tc-main-lbl {
    font-size: 24px;
  }

  &.tc-minus .tc-main-lbl {
    font-size: 19px;
  }
}

/* 天蓝色导航 / 翻页键 */
.tc800-blue-nav {
  width: 100%;
  height: 49px;
  border-radius: 14px;
  border-color: #3b6cae;
  background: linear-gradient(180deg, #88bdf8 0%, #5e9ce8 54%, #4683d4 100%);
  color: #152b4f;
  padding-bottom: 3px;
}

/* 底部两行 + 右下角四向方向键区 */
.tc800-lower-zone {
  display: grid;
  grid-template-columns: 8fr 3fr;
  gap: 10px;
  align-items: stretch;
}

.tc800-lower-left {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.tc800-row-z {
  display: grid;
  grid-template-columns: repeat(8, minmax(0, 1fr));
  gap: 10px;
  align-items: end;
}

.tc800-row-bottom {
  display: grid;
  grid-template-columns: 1fr 1fr 1.05fr 1fr 1fr 1fr 1.48fr;
  gap: 10px;
  align-items: end;
}

/* 底部醒目橙色功能键（Shift / 符号 / 输入法 / 中/英 / 返回 / 空格 / 输入） */
.tc800-orange-key {
  width: 100%;
  height: 47px;
  padding: 2px 6px 5px;
  border-radius: 14px;
  border-color: #a8490b;
  background: linear-gradient(180deg, #ff9d44 0%, #ee7a1d 54%, #d6600a 100%);
  color: #fffaf4;
  text-shadow: 0 1px 1px rgba(108, 40, 4, 0.45);

  .tc-main-lbl {
    font-size: 16px;
    font-weight: 700;
    letter-spacing: 0.02em;
    line-height: 1;
  }

  &.tc-enter .tc-main-lbl {
    font-size: 17px;
    letter-spacing: 0.08em;
  }
}

/* 右下角 RESET + 下翻页 + 四向菱形方向键 */
.tc800-nav-cluster {
  position: relative;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  padding-left: 4px;
}

.tc800-nav-top-strip {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  padding-top: 17px;
}

.tc800-reset-pin {
  display: inline-flex;
  align-items: center;
  gap: 8px;
  padding: 0 0 12px 10px;
}

.tc800-reset-dot {
  width: 12px;
  height: 12px;
  border-radius: 50%;
  background: radial-gradient(circle at 38% 35%, #555c68 0%, #1c2028 75%);
  box-shadow:
    inset 0 1px 2px rgba(0, 0, 0, 0.85),
    0 1px 0 rgba(255, 255, 255, 0.65);
}

.tc800-reset-text {
  font-family: var(--font-mono);
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.06em;
  color: #eef1f5;
  text-shadow: 0 1px 1px rgba(32, 36, 44, 0.55);
}

.tc800-pgdn-btn {
  width: 78px;
  height: 49px;
}

.tc800-dpad {
  position: relative;
  width: 186px;
  height: 102px;
  margin: -18px auto 0 10px;
}

.dpad-btn {
  position: absolute;
  padding: 0;
  border-radius: 12px;
}

.dpad-up {
  top: 0;
  left: 50%;
  transform: translateX(-50%);
  width: 58px;
  height: 34px;
  border-radius: 10px 10px 14px 14px;

  &:active,
  &.pressed {
    transform: translateX(-50%) translateY(1.5px);
  }
}

.dpad-down {
  bottom: 0;
  left: 50%;
  transform: translateX(-50%);
  width: 58px;
  height: 34px;
  border-radius: 14px 14px 10px 10px;

  &:active,
  &.pressed {
    transform: translateX(-50%) translateY(1.5px);
  }
}

.dpad-left {
  left: 2px;
  top: 50%;
  transform: translateY(-50%);
  width: 44px;
  height: 46px;
  border-radius: 12px 14px 14px 12px;

  &:active,
  &.pressed {
    transform: translateY(calc(-50% + 1.5px));
  }
}

.dpad-right {
  right: 2px;
  top: 50%;
  transform: translateY(-50%);
  width: 44px;
  height: 46px;
  border-radius: 14px 12px 12px 14px;

  &:active,
  &.pressed {
    transform: translateY(calc(-50% + 1.5px));
  }
}

/* ==================== TC1000S 纯音王哑光炭黑键盘 + 天蓝/粉红/珍珠水晶键帽 ==================== */
.tc1k-deck-kb {
  gap: 10px;
  padding: 16px 26px 14px;
}

.tc1k-top-band {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 18px;
  padding: 4px 2px 6px;
}

.tc1k-side-ornament {
  display: flex;
  align-items: flex-start;
  gap: 14px;
  padding-bottom: 6px;
  flex-shrink: 0;
}

.tc1k-side-icon {
  color: rgba(218, 222, 228, 0.72);
  margin-top: 2px;
}

/* 实机左右对称倒梯形扬声器点阵孔 */
.tc1k-speaker-wedge {
  display: flex;
  flex-direction: column;
  gap: 5px;
  padding-top: 2px;

  .spk-row {
    display: flex;
    gap: 6px;
    justify-content: center;

    span {
      width: 5px;
      height: 5px;
      border-radius: 50%;
      background: radial-gradient(circle at 40% 35%, #26272a 0%, #0d0e10 75%);
      box-shadow:
        inset 0 1px 1.5px rgba(0, 0, 0, 0.9),
        0 0.8px 0 rgba(255, 255, 255, 0.14);
    }
  }
}

.tc1k-shortcut-row {
  flex: 1;
  display: grid;
  grid-template-columns: repeat(6, minmax(0, 1fr));
  gap: 18px;
  max-width: 688px;
}

.tc1k-ctrl-row {
  display: grid;
  grid-template-columns: 0.92fr 0.2fr 1fr 1fr 1fr 1fr 0.12fr 1fr 1fr 1fr;
  gap: 14px;
  align-items: end;
  padding: 0 28px 6px 18px;

  /* 利用隐式定位精准还原左偏 ON/OFF 与中右 F1~F4、复读/网络/发音的分组呼吸感 */
  > .tc1k-pill-cell:nth-child(1) { grid-column: 1; }
  > .tc1k-pill-cell:nth-child(2) { grid-column: 3; }
  > .tc1k-pill-cell:nth-child(3) { grid-column: 4; }
  > .tc1k-pill-cell:nth-child(4) { grid-column: 5; }
  > .tc1k-pill-cell:nth-child(5) { grid-column: 6; }
  > .tc1k-pill-cell:nth-child(6) { grid-column: 8; }
  > .tc1k-pill-cell:nth-child(7) { grid-column: 9; }
  > .tc1k-pill-cell:nth-child(8) { grid-column: 10; }
}

.tc1k-pill-cell {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 3px;
  min-width: 0;

  &.is-power-cell {
    transform: translateY(-6px);
  }
}

.tc1k-sup {
  font-size: 12px;
  font-weight: 700;
  color: #dcdfe5;
  line-height: 1.1;
  height: 15px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  white-space: nowrap;
  letter-spacing: 0.04em;
  text-shadow: 0 1px 2px rgba(0, 0, 0, 0.75);
}

.tc1k-sup-top {
  font-size: 12.5px;
  letter-spacing: 0.1em;
}

.tc1k-sup-ctrl {
  font-size: 12px;
}

.tc1k-sup-main {
  width: 100%;
  justify-content: flex-end;
  padding-right: 4px;
  font-size: 11.5px;
  color: #cfd3da;
  letter-spacing: 0.02em;
}

/* TC1000S 通用立体键帽基类 */
.tc1k-key {
  border: 1px solid #222428;
  cursor: pointer;
  user-select: none;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  font-family: var(--font-sans);
  font-weight: 700;
  transition: transform 0.06s ease, filter 0.08s ease, box-shadow 0.06s ease;
  box-shadow:
    0 3px 4px rgba(0, 0, 0, 0.55),
    inset 0 -3px 0 rgba(0, 0, 0, 0.24),
    inset 0 1.5px 1px rgba(255, 255, 255, 0.72);

  &:hover {
    filter: brightness(1.05);
  }

  &:active,
  &.pressed {
    transform: translateY(1.8px);
    box-shadow:
      0 1px 1.5px rgba(0, 0, 0, 0.55),
      inset 0 -1px 0 rgba(0, 0, 0, 0.22),
      inset 0 1.5px 2px rgba(0, 0, 0, 0.2);
  }
}

/* 天蓝色椭圆功能键（英汉~新华 / 复读 / 网络 / 发音） */
.tc1k-blue-oval {
  width: 100%;
  height: 31px;
  border-radius: 999px;
  border-color: #2c6da8;
  background: linear-gradient(180deg, #88d0fb 0%, #60b4f2 52%, #4798de 100%);
  color: #ffffff;
  font-size: 15px;
  letter-spacing: 0.08em;
  text-shadow: 0 1px 1px rgba(18, 56, 98, 0.48);
}

/* 白色椭圆 F1~F4 键 */
.tc1k-white-oval {
  width: 100%;
  height: 30px;
  border-radius: 999px;
  border-color: #82868e;
  background: linear-gradient(180deg, #ffffff 0%, #eff1f4 54%, #d8dce2 100%);
  color: #2a2e36;
  font-family: var(--font-mono);
  font-size: 15px;
  font-weight: 800;
  letter-spacing: 0.04em;
}

/* 玫瑰粉红椭圆 ON/OFF 电源键 */
.tc1k-power-oval {
  width: 72px;
  height: 34px;
  border-radius: 999px;
  border-color: #a6467e;
  background: linear-gradient(180deg, #fab3d9 0%, #eb84bc 54%, #d667a4 100%);
  color: #ffffff;
  text-shadow: 0 1px 1px rgba(112, 24, 72, 0.45);
}

.tc1k-power-txt {
  font-family: var(--font-mono);
  font-size: 11px;
  font-weight: 800;
  line-height: 1.05;
  letter-spacing: 0.03em;
}

/* 主键盘 4 × 10 矩阵 */
.tc1k-main-row {
  display: grid;
  grid-template-columns: repeat(10, minmax(0, 1fr));
  gap: 13px;
  align-items: end;
}

.tc1k-key-cell {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2px;
  min-width: 0;
}

/* 珍珠奶白圆角水晶枕形键帽 */
.tc1k-pillow-key {
  width: 100%;
  height: 54px;
  padding: 4px 8px 6px;
  border-radius: 13px;
  border-color: #7c7e82;
  background: linear-gradient(180deg, #f6f6f2 0%, #e7e7e2 56%, #d3d3cd 100%);
  color: #242830;
  justify-content: space-between;
  position: relative;

  .tc1k-main-lbl {
    font-size: 21px;
    font-weight: 700;
    line-height: 1;
    color: #232730;
  }

  .tc1k-sub-lbl {
    font-size: 12px;
    font-weight: 700;
    color: #555c68;
    line-height: 1;
    align-self: flex-end;
    margin-bottom: 1px;
  }

  /* 蓝色副标符号（% ÷ MC ± ×） */
  &.tc1k-blue-sub .tc1k-sub-lbl {
    color: #2d87d6;
    font-size: 14px;
    font-weight: 800;
  }

  /* 粉红副标（V 键的 C） */
  &.tc1k-rose-sub .tc1k-sub-lbl {
    color: #d65a96;
    font-size: 14px;
    font-weight: 800;
  }

  /* 标志性右半侧天蓝竖块数字键（7 8 9 / 4 5 6 / 1 2 3 / 0 •） */
  &.tc1k-num-key {
    padding: 3px 5px 6px 8px;
    gap: 4px;

    .tc1k-stack-lbl {
      font-size: 12px;
      line-height: 1.05;
      color: #2f3540;
    }

    &.tc1k-sym-dot .tc1k-main-lbl {
      font-size: 26px;
      transform: translateY(-2px);
    }
  }

  /* 粉红 输入 键 */
  &.tc1k-pink-enter {
    justify-content: center;
    border-color: #a6467e;
    background: linear-gradient(180deg, #fab3d9 0%, #eb84bc 54%, #d667a4 100%);

    .tc1k-main-lbl {
      font-size: 18px;
      letter-spacing: 0.14em;
      color: #ffffff;
      text-shadow: 0 1px 1px rgba(112, 24, 72, 0.45);
    }
  }

  /* 求助键（暖粉字珍珠键） */
  &.tc1k-help-key {
    justify-content: center;
    background: linear-gradient(180deg, #f8f0f3 0%, #ece2e6 56%, #d9cdd2 100%);

    .tc1k-main-lbl {
      font-size: 16px;
      color: #cb6392;
      letter-spacing: 0.08em;
    }
  }

  /* 中英数 / 输入法 功能键 */
  &.tc1k-mod-key {
    justify-content: center;

    .tc1k-main-lbl {
      font-size: 15px;
      color: #2f343e;
    }
  }

  /* 跳出 / AC 与 空格 / = 双行堆叠键 */
  &.tc1k-esc-key,
  &.tc1k-space-key {
    justify-content: center;
  }

  /* 白色紫标导航键（翻页 / 上下左右） */
  &.tc1k-nav-key {
    justify-content: center;
    gap: 7px;
    background: linear-gradient(180deg, #ffffff 0%, #f1f2f5 56%, #dcdfe5 100%);
    border-color: #848892;

    .tc1k-nav-icon {
      display: inline-flex;
      align-items: center;
      justify-content: center;
      color: #8b56b8;
    }

    .tc1k-nav-sub {
      font-size: 14px;
      font-weight: 800;
      color: #2d87d6;
      line-height: 1;
    }

    &.tc1k-nav-tax .tc1k-nav-sub {
      color: #6b4b8a;
      font-size: 13.5px;
    }
  }
}

.tc1k-num-badge {
  width: 34px;
  height: 34px;
  border-radius: 7px;
  flex-shrink: 0;
  background: linear-gradient(180deg, #6dc4f8 0%, #4ba4e6 58%, #398ed2 100%);
  color: #ffffff;
  font-family: var(--font-mono);
  font-size: 20px;
  font-weight: 800;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.45),
    0 1px 1px rgba(24, 62, 108, 0.25);
  text-shadow: 0 1px 1px rgba(18, 56, 98, 0.4);
}

.tc1k-stack-pair {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 2px;
  line-height: 1;
}

.tc1k-stack-top {
  font-size: 14px;
  font-weight: 700;
  color: #2d323c;
}

.tc1k-stack-bot {
  font-size: 12.5px;
  font-weight: 800;
  color: #d65a96;

  &.tc1k-blue-txt {
    color: #2d87d6;
    font-size: 15px;
  }
}
</style>
