<template>
  <div
    class="wqx-outer-cover"
    :class="{ 'is-folded': folded, 'is-animating': animating }"
    role="button"
    :tabindex="folded ? 0 : -1"
    :aria-label="folded ? '点击翻开文曲星机身' : undefined"
    @click="handleCoverClick"
    @keydown.enter.prevent="handleCoverClick"
    @keydown.space.prevent="handleCoverClick"
  >
    <!-- 左侧香槟金阳极金属护边 -->
    <div class="cover-trim cover-trim-left" aria-hidden="true">
      <span class="trim-chrome-seam"></span>
    </div>

    <!-- 中央拉丝银灰铝合金顶盖主板 -->
    <div class="cover-main-plate">
      <!-- 动态金属高光扫光层（翻折经过顶灯时自然扫过） -->
      <div class="cover-sheen" aria-hidden="true"></div>

      <!-- 顶部与底部微弧高光倒角 -->
      <div class="cover-top-bevel" aria-hidden="true"></div>
      <div class="cover-bottom-bevel" aria-hidden="true"></div>

      <!-- 右上角蚀刻机型标识（还原 NC2600C 经典斜体徽标与流线符号） -->
      <div class="cover-model-mark" aria-hidden="true">
        <svg class="model-swoosh" viewBox="0 0 48 28" fill="none" xmlns="http://www.w3.org/2000/svg">
          <path
            d="M4 18.5C9.5 10.5 19.5 6.5 29.5 8.2C20.5 9.8 14 13.8 10.8 20.5"
            stroke="currentColor"
            stroke-width="2.4"
            stroke-linecap="round"
          />
          <path
            d="M15.5 22C21.5 14.5 31 11.5 43.5 13.5C34.5 15.2 26.8 18.5 21.5 24"
            stroke="currentColor"
            stroke-width="2.1"
            stroke-linecap="round"
          />
          <circle cx="34.5" cy="7.5" r="2.2" fill="currentColor" />
        </svg>
        <span class="model-code">{{ displayModel }}</span>
      </div>

      <!-- 左中经典圆形“文曲星”镀铬徽章 + 9 颗环形金属凹点 -->
      <div class="cover-medallion-zone" aria-hidden="true">
        <span
          v-for="dot in ringDots"
          :key="dot.angle"
          class="medallion-ring-dot"
          :class="{ dark: dot.dark }"
          :style="dot.style"
        ></span>

        <div class="medallion-bevel">
          <div class="medallion-disc">
            <!-- 还原文曲星经典行楷毛笔徽标 -->
            <svg
              class="wqx-calligraphy"
              viewBox="0 0 220 90"
              xmlns="http://www.w3.org/2000/svg"
              aria-hidden="true"
            >
              <defs>
                <linearGradient id="wqxInkGrad" x1="0%" y1="0%" x2="100%" y2="100%">
                  <stop offset="0%" stop-color="#3e4249" />
                  <stop offset="48%" stop-color="#25282e" />
                  <stop offset="100%" stop-color="#4e535c" />
                </linearGradient>
              </defs>
              <text
                x="110"
                y="62"
                text-anchor="middle"
                fill="url(#wqxInkGrad)"
                class="wqx-logo-text"
              >
                文曲星
              </text>
            </svg>
          </div>
        </div>
      </div>

      <!-- 中部右侧流线型渐细金属雕刻槽 -->
      <div class="cover-accent-groove" aria-hidden="true"></div>

      <!-- 折叠态轻量提示（悬停时柔和显现） -->
      <div v-if="folded && !animating && !hideHint" class="cover-open-hint">
        <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
          <polyline points="18 15 12 9 6 15" />
        </svg>
        <span>{{ openHintText }}</span>
      </div>
    </div>

    <!-- 右侧香槟金阳极金属护边（含右上角银色卡钮与 3 颗竖排防滑凹点） -->
    <div class="cover-trim cover-trim-right" aria-hidden="true">
      <span class="trim-chrome-seam"></span>

      <div class="right-top-button">
        <span class="right-top-button-core"></span>
      </div>

      <div class="right-trim-dots">
        <span class="trim-dot"></span>
        <span class="trim-dot"></span>
        <span class="trim-dot"></span>
      </div>
    </div>

    <!-- 底部中央外露翻盖滑扣舌片（对应实机闭合状态底部凸出卡扣） -->
    <div class="cover-bottom-clasp" aria-hidden="true">
      <span class="clasp-rib"></span>
      <span class="clasp-rib"></span>
      <span class="clasp-rib"></span>
      <span class="clasp-rib"></span>
    </div>
  </div>
</template>

<script setup lang="ts">
import { computed } from 'vue';

const props = withDefaults(
  defineProps<{
    modelTag?: string;
    folded?: boolean;
    animating?: boolean;
    openHintText?: string;
    hideHint?: boolean;
  }>(),
  {
    modelTag: 'NC2600C',
    folded: false,
    animating: false,
    openHintText: '点击翻开机身',
    hideHint: false,
  }
);

const emit = defineEmits<{
  (e: 'open'): void;
}>();

const displayModel = computed(() => {
  const tag = (props.modelTag || 'NC2600C').trim();
  return tag || 'NC2600C';
});

// 围绕圆形徽章均匀排布的 9 颗环形微凹金属点（3 点钟方向 0° 留给横向雕刻槽）
const ringDots = computed(() => {
  const angles = [36, 72, 108, 144, 180, 216, 252, 288, 324];
  const radius = 139;
  return angles.map((angle) => {
    const rad = (angle * Math.PI) / 180;
    const x = Math.cos(rad) * radius;
    const y = Math.sin(rad) * radius;
    const dark = angle === 108 || angle === 144 || angle === 216 || angle === 252;
    return {
      angle,
      dark,
      style: {
        transform: `translate(${x.toFixed(1)}px, ${y.toFixed(1)}px)`,
      },
    };
  });
});

function handleCoverClick() {
  if (props.folded) {
    emit('open');
  }
}
</script>

<style scoped lang="less">
.wqx-outer-cover {
  position: relative;
  width: 100%;
  height: 100%;
  border-radius: 8px 8px 20px 20px;
  display: flex;
  align-items: stretch;
  background: #c7b194;
  border: 1px solid #8c7356;
  box-shadow:
    inset 0 2px 2px rgba(255, 252, 245, 0.85),
    inset 0 -3px 6px rgba(48, 36, 24, 0.28),
    0 24px 48px rgba(20, 24, 34, 0.28),
    0 8px 18px rgba(20, 24, 34, 0.16);
  user-select: none;
  cursor: default;
  outline: none;

  &.is-folded {
    cursor: pointer;

    &:focus-visible {
      box-shadow:
        0 0 0 3px rgba(37, 99, 235, 0.55),
        0 24px 48px rgba(20, 24, 34, 0.28);
    }
  }
}

/* ==================== 左右香槟金阳极金属护边 ==================== */
.cover-trim {
  position: relative;
  flex-shrink: 0;
  overflow: hidden;
  z-index: 2;
}

.cover-trim-left {
  width: 56px;
  border-radius: 7px 0 0 19px;
  background: linear-gradient(
    90deg,
    #7f664a 0%,
    #b79c7b 16%,
    #e2d2bc 42%,
    #cfb89b 68%,
    #9f8465 92%,
    #776046 100%
  );
  box-shadow:
    inset 0 3px 5px rgba(255, 251, 242, 0.55),
    inset 0 -10px 16px rgba(56, 42, 26, 0.34);

  .trim-chrome-seam {
    position: absolute;
    top: 0;
    bottom: 0;
    right: 0;
    width: 8px;
    background: linear-gradient(
      90deg,
      rgba(96, 80, 62, 0.65) 0%,
      #f8f7f5 42%,
      #ffffff 65%,
      #c6c4c2 100%
    );
  }
}

.cover-trim-right {
  width: 72px;
  border-radius: 0 7px 19px 0;
  background: linear-gradient(
    90deg,
    #7a6248 0%,
    #a88d6e 12%,
    #d6c1a6 38%,
    #e5d6c1 64%,
    #b89d7c 88%,
    #7d654a 100%
  );
  box-shadow:
    inset 0 3px 5px rgba(255, 251, 242, 0.55),
    inset 0 -10px 16px rgba(56, 42, 26, 0.36);
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: space-between;
  padding: 26px 0 112px 6px;

  .trim-chrome-seam {
    position: absolute;
    top: 0;
    bottom: 0;
    left: 0;
    width: 8px;
    background: linear-gradient(
      90deg,
      #c6c4c2 0%,
      #ffffff 38%,
      #f5f4f2 62%,
      rgba(96, 80, 62, 0.65) 100%
    );
  }
}

/* 右上角嵌银小钮/挂绳扣细节 */
.right-top-button {
  width: 34px;
  height: 30px;
  border-radius: 8px;
  padding: 4px;
  background: linear-gradient(180deg, #3c3329 0%, #6b5b49 55%, #8a7761 100%);
  border: 1px solid rgba(58, 46, 34, 0.85);
  box-shadow:
    inset 0 2px 3px rgba(0, 0, 0, 0.68),
    0 1px 0 rgba(255, 250, 240, 0.72);
  display: flex;
  align-items: center;
  justify-content: center;
}

.right-top-button-core {
  width: 100%;
  height: 100%;
  border-radius: 4px;
  background: linear-gradient(180deg, #ffffff 0%, #dcdde2 48%, #a6a9b2 78%, #eff0f3 100%);
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.95),
    inset 0 -2px 2px rgba(42, 46, 56, 0.45);
  position: relative;

  &::after {
    content: '';
    position: absolute;
    left: 4px;
    right: 4px;
    top: 50%;
    height: 3px;
    transform: translateY(-50%);
    border-radius: 1.5px;
    background: linear-gradient(180deg, #525763 0%, #8b909c 100%);
  }
}

/* 右侧金边 3 颗竖排防滑凹点 */
.right-trim-dots {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 38px;
  margin-top: 86px;
}

.trim-dot {
  width: 9px;
  height: 9px;
  border-radius: 50%;
  background: radial-gradient(circle at 35% 30%, #f4e6d2 0%, #8f7454 55%, #55422d 100%);
  box-shadow:
    inset 0 1px 1.5px rgba(32, 22, 12, 0.68),
    0 1px 0 rgba(255, 248, 236, 0.72);
}

/* ==================== 中央拉丝银铝顶盖主板 ==================== */
.cover-main-plate {
  position: relative;
  flex: 1;
  overflow: hidden;
  background:
    /* 细腻横向拉丝纹理 */
    repeating-linear-gradient(
      0deg,
      rgba(255, 255, 255, 0.08) 0px,
      rgba(255, 255, 255, 0.08) 1px,
      rgba(74, 72, 76, 0.024) 1px,
      rgba(74, 72, 76, 0.024) 3px
    ),
    /* 右上柔光珠光银曲面反射 */
    radial-gradient(
      ellipse 78% 68% at 72% 40%,
      rgba(255, 255, 255, 0.62) 0%,
      rgba(246, 244, 246, 0.25) 48%,
      rgba(190, 185, 190, 0) 76%
    ),
    /* 顶部与底部微弧立体底色 */
    linear-gradient(
      180deg,
      #e6e3e6 0%,
      #eceaed 14%,
      #e2dfe3 54%,
      #d6d2d7 86%,
      #bab4ba 96%,
      #a9a3a9 100%
    );
  box-shadow:
    inset 6px 0 12px rgba(90, 82, 86, 0.14),
    inset -6px 0 12px rgba(90, 82, 86, 0.14);
}

.cover-top-bevel {
  position: absolute;
  top: 0;
  left: 0;
  right: 0;
  height: 16px;
  background: linear-gradient(
    180deg,
    rgba(255, 255, 255, 0.85) 0%,
    rgba(255, 255, 255, 0.28) 45%,
    rgba(255, 255, 255, 0) 100%
  );
  pointer-events: none;
}

.cover-bottom-bevel {
  position: absolute;
  bottom: 0;
  left: 0;
  right: 0;
  height: 28px;
  background: linear-gradient(
    180deg,
    rgba(110, 102, 108, 0) 0%,
    rgba(104, 96, 102, 0.16) 58%,
    rgba(72, 65, 70, 0.34) 100%
  );
  pointer-events: none;
}

/* 翻折经过顶灯时的自然金属扫光（由父级 3D 翻盖角度逐帧实时驱动） */
.cover-sheen {
  position: absolute;
  inset: -40%;
  background: linear-gradient(
    118deg,
    rgba(255, 255, 255, 0) 30%,
    rgba(255, 255, 255, 0.48) 47%,
    rgba(255, 255, 255, 0.14) 55%,
    rgba(255, 255, 255, 0) 70%
  );
  transform: translate3d(var(--cover-sheen-x, -55%), 0, 0);
  opacity: var(--cover-sheen-opacity, 0);
  pointer-events: none;
  z-index: 3;
}

/* ==================== 右上角蚀刻机型标识 ==================== */
.cover-model-mark {
  position: absolute;
  top: 76px;
  right: 92px;
  display: inline-flex;
  align-items: center;
  gap: 8px;
  color: #6a6d75;
  opacity: 0.88;
  filter: drop-shadow(0 1px 0 rgba(255, 255, 255, 0.85));
  pointer-events: none;
}

.model-swoosh {
  width: 42px;
  height: 24px;
  color: #686b73;
}

.model-code {
  font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif;
  font-size: 24px;
  font-weight: 700;
  font-style: italic;
  letter-spacing: 0.1em;
  color: transparent;
  background: linear-gradient(180deg, #52565f 0%, #878c96 55%, #5b5f68 100%);
  -webkit-background-clip: text;
  background-clip: text;
  text-shadow: 0 1px 0 rgba(255, 255, 255, 0.45);
}

/* ==================== 左中圆形“文曲星”镀铬徽章 + 9 颗环形凹点 ==================== */
.cover-medallion-zone {
  position: absolute;
  left: 196px;
  top: 54%;
  width: 0;
  height: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  pointer-events: none;
}

.medallion-ring-dot {
  position: absolute;
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: radial-gradient(circle at 38% 34%, #b5b2b6 0%, #6d6a70 68%, #47454a 100%);
  box-shadow:
    inset 0 1px 1.5px rgba(0, 0, 0, 0.45),
    0 1px 0 rgba(255, 255, 255, 0.88);
  opacity: 0.72;

  &.dark {
    background: radial-gradient(circle at 38% 34%, #7a777d 0%, #3d3b40 70%, #232226 100%);
    opacity: 0.9;
  }
}

.medallion-bevel {
  position: relative;
  width: 214px;
  height: 214px;
  flex-shrink: 0;
  border-radius: 50%;
  padding: 9px;
  background: linear-gradient(
    145deg,
    #8d8a90 0%,
    #cfccd2 22%,
    #ffffff 46%,
    #a8a5ac 70%,
    #6d6b72 86%,
    #ebe9ee 100%
  );
  box-shadow:
    inset 0 2px 4px rgba(45, 42, 48, 0.35),
    0 2px 5px rgba(255, 255, 255, 0.75),
    0 -1px 3px rgba(64, 60, 68, 0.25);
  display: flex;
  align-items: center;
  justify-content: center;
}

.medallion-disc {
  width: 100%;
  height: 100%;
  border-radius: 50%;
  background:
    radial-gradient(
      circle at 38% 32%,
      #ffffff 0%,
      #fbfbfc 54%,
      #edecef 84%,
      #dedce2 100%
    );
  box-shadow:
    inset 0 3px 6px rgba(58, 56, 64, 0.16),
    inset 0 -2px 4px rgba(255, 255, 255, 0.9);
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 0 8px;
}

.wqx-calligraphy {
  width: 100%;
  height: auto;
  overflow: visible;
}

.wqx-logo-text {
  font-family:
    'Xingkai SC',
    'STXingkai',
    'Kaiti SC',
    'STKaiti',
    'KaiTi',
    'FangSong',
    'Songti SC',
    serif;
  font-size: 68px;
  font-weight: 700;
  letter-spacing: 0.02em;
  font-style: italic;
  filter: drop-shadow(0 1px 0 rgba(255, 255, 255, 0.85));
}

/* ==================== 右侧横向流线型渐细金属雕刻槽 ==================== */
.cover-accent-groove {
  position: absolute;
  left: 330px;
  right: 10px;
  top: 54%;
  height: 14px;
  transform: translateY(-50%);
  /* 还原左侧针尖起笔、向右平缓展开的金属凹槽轮廓 */
  clip-path: polygon(0% 50%, 11% 8%, 100% 34%, 100% 66%, 11% 92%);
  background: linear-gradient(
    180deg,
    #4e4c53 0%,
    #7f7d85 28%,
    #d8d6dc 56%,
    #ffffff 84%,
    #ecebef 100%
  );
  opacity: 0.96;
  pointer-events: none;
}

/* ==================== 折叠态悬停展开提示 ==================== */
.cover-open-hint {
  position: absolute;
  bottom: 28px;
  right: 36px;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 6px 14px;
  border-radius: 999px;
  background: rgba(30, 34, 42, 0.08);
  border: 1px solid rgba(48, 52, 62, 0.14);
  color: #4b505c;
  font-size: 13px;
  font-weight: 600;
  letter-spacing: 0.04em;
  backdrop-filter: blur(4px);
  opacity: 0.58;
  transform: translateY(0);
  transition: opacity 0.25s ease, background-color 0.25s ease, transform 0.25s ease;
  pointer-events: none;
  z-index: 4;

  .wqx-outer-cover:hover & {
    opacity: 0.96;
    background: rgba(255, 255, 255, 0.72);
    transform: translateY(-2px);
  }
}

/* ==================== 底部中央外露翻盖滑扣舌片 ==================== */
.cover-bottom-clasp {
  position: absolute;
  bottom: -14px;
  left: 50%;
  transform: translateX(-50%);
  width: 146px;
  height: 15px;
  border-radius: 0 0 9px 9px;
  background: linear-gradient(180deg, #b8b5ba 0%, #e5e3e7 38%, #d2cfd5 76%, #9d99a1 100%);
  border: 1px solid #8c8890;
  border-top: none;
  box-shadow:
    inset 0 1px 1px rgba(255, 255, 255, 0.85),
    0 3px 6px rgba(24, 24, 30, 0.25);
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 12px;
  padding: 0 22px;
  pointer-events: none;
  z-index: 1;
}

.clasp-rib {
  width: 10px;
  height: 7px;
  border-radius: 2px;
  background: linear-gradient(180deg, #98949c 0%, #f4f3f6 52%, #b5b1b9 100%);
  box-shadow:
    inset 0 1px 1px rgba(0, 0, 0, 0.26),
    0 1px 0 rgba(255, 255, 255, 0.75);
}
</style>
