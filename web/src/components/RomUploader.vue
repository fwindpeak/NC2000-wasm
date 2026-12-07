<template>
  <div class="rom-uploader">
    <div class="model-selector">
      <label class="meta-label" for="custom-rom-model">目标机型:</label>
      <select
        id="custom-rom-model"
        v-model="selectedModel"
        class="model-select"
        :disabled="isLoading"
      >
        <option v-for="item in modelOptions" :key="item.value" :value="item.value">
          {{ item.label }}
        </option>
      </select>
    </div>

    <div
      class="drop-zone"
      :class="{ 'is-dragging': isDragging, 'is-ready': isReady }"
      @click="triggerFileSelect"
      @dragenter.prevent="handleDragEnter"
      @dragover.prevent="handleDragOver"
      @dragleave.prevent="handleDragLeave"
      @drop.prevent.stop="handleDrop"
    >
      <input
        ref="fileInputRef"
        type="file"
        multiple
        :accept="acceptExtensions"
        style="display: none;"
        @change="handleFileInputChange"
      >
      <div class="drop-icon">{{ isDragging ? '📂' : '⬆️' }}</div>
      <div class="drop-title">
        {{ isDragging ? '松开鼠标添加 ROM 文件' : '拖拽 ROM 文件到此处，或点击选择' }}
      </div>
      <div class="drop-hint">
        <template v-if="selectedModel === 'tc800'">
          支持直接拖入单个 .lavadevice 设备包，或 .nor / .nand（.page12 可选）
        </template>
        <template v-else-if="selectedModel === 'tc1000'">
          支持一次拖入或分次补齐 .nor / .nand 文件（.nand0 可选，未提供将自动合成）
        </template>
        <template v-else>
          支持一次拖入或分次补齐 {{ requiredExtText }} 共 {{ activeSlotDefs.length }} 个文件（也支持 .lavadevice）
        </template>
      </div>
    </div>

    <div class="file-slots">
      <div
        v-if="selectedLavadevice"
        class="file-slot filled"
      >
        <span class="slot-badge">.lavadevice</span>
        <span class="slot-name" :title="selectedLavadevice.name">
          {{ selectedLavadevice.name }}
          <small class="slot-size">({{ formatSize(selectedLavadevice.size) }})</small>
        </span>
        <button
          type="button"
          class="slot-clear"
          title="移除此文件"
          @click.stop="clearLavadevice"
        >
          ×
        </button>
      </div>
      <template v-else>
        <div
          v-for="slot in activeSlotDefs"
          :key="slot.ext"
          class="file-slot"
          :class="{ filled: Boolean(selectedFiles[slot.key]) }"
        >
          <span class="slot-badge">.{{ slot.ext }}</span>
          <span class="slot-name" :title="selectedFiles[slot.key]?.name">
            <template v-if="selectedFiles[slot.key]">
              {{ selectedFiles[slot.key]!.name }}
              <small class="slot-size">({{ formatSize(selectedFiles[slot.key]!.size) }})</small>
            </template>
            <template v-else>{{ slot.optional ? '未选择（可选）' : '未选择' }}</template>
          </span>
          <button
            v-if="selectedFiles[slot.key]"
            type="button"
            class="slot-clear"
            title="移除此文件"
            @click.stop="clearSlot(slot.key)"
          >
            ×
          </button>
        </div>
      </template>
    </div>

    <div v-if="hasAnyFile" class="rom-meta">
      <label class="meta-label" for="custom-rom-name">ROM 名称:</label>
      <input
        id="custom-rom-name"
        v-model="romName"
        type="text"
        class="meta-input"
        :placeholder="`例如：自定义 ${selectedModel.toUpperCase()}`"
      >
    </div>

    <div v-if="feedbackMessage" class="feedback" :class="feedbackType">
      {{ feedbackMessage }}
    </div>

    <div class="actions">
      <button
        type="button"
        class="primary-button"
        :disabled="!isReady || isLoading || !wasmReady"
        @click="handleLoadRom"
      >
        {{ isLoading ? '正在加载 ROM...' : '加载并切换到此 ROM' }}
      </button>
      <button
        v-if="hasAnyFile"
        type="button"
        class="clear-button"
        :disabled="isLoading"
        @click="resetAll"
      >
        清空
      </button>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, watch } from 'vue';

export type RomModel = 'nc2000' | 'nc3000' | 'tc1000' | 'nc1020' | 'nc1020tw' | 'pc1000' | 'tc800';

export interface CustomRomPayload {
  name: string;
  model: RomModel;
  lavadevice?: File;
  nor?: File;
  nand?: File;
  nand0?: File;
  page12?: File;
  rom?: File;
}

type RomSlotKey = 'nor' | 'nand' | 'nand0' | 'page12' | 'rom';

const props = defineProps<{
  wasmReady: boolean;
}>();

const emit = defineEmits<{
  (e: 'load-rom', payload: CustomRomPayload): void;
}>();

const modelOptions: Array<{ value: RomModel; label: string; slots: RomSlotKey[] }> = [
  { value: 'tc1000', label: 'TC1000 (.nor/.nand，.nand0 可选)', slots: ['nor', 'nand', 'nand0'] },
  { value: 'tc800', label: 'TC800 (.lavadevice 或 .nor/.nand/.page12)', slots: ['nor', 'nand', 'page12'] },
  { value: 'nc2000', label: 'NC2000 / NC2600 (.nor/.nand/.nand0)', slots: ['nor', 'nand', 'nand0'] },
  { value: 'nc3000', label: 'NC3000 (.nor/.nand/.nand0)', slots: ['nor', 'nand', 'nand0'] },
  { value: 'nc1020', label: 'NC1020 (.nor/.rom)', slots: ['nor', 'rom'] },
  { value: 'nc1020tw', label: '哈电族 NC1020 TW (.nor/.rom)', slots: ['nor', 'rom'] },
  { value: 'pc1000', label: 'PC1000 (.nor/.rom)', slots: ['nor', 'rom'] },
];

const allSlotDefs: Record<RomSlotKey, { key: RomSlotKey; ext: string; optional?: boolean }> = {
  nor: { key: 'nor', ext: 'nor' },
  nand: { key: 'nand', ext: 'nand' },
  nand0: { key: 'nand0', ext: 'nand0' },
  page12: { key: 'page12', ext: 'page12', optional: true },
  rom: { key: 'rom', ext: 'rom' },
};

const selectedModel = ref<RomModel>('nc2000');
const fileInputRef = ref<HTMLInputElement | null>(null);
const isDragging = ref(false);
const isLoading = ref(false);
const romName = ref('');
const feedbackMessage = ref('');
const feedbackType = ref<'info' | 'error' | 'success'>('info');
let dragCounter = 0;

const selectedLavadevice = ref<File | null>(null);
const selectedFiles = ref<Record<RomSlotKey, File | null>>({
  nor: null,
  nand: null,
  nand0: null,
  page12: null,
  rom: null,
});

const activeSlotKeys = computed<RomSlotKey[]>(() => {
  const found = modelOptions.find((m) => m.value === selectedModel.value);
  return found ? found.slots : ['nor', 'nand', 'nand0'];
});

const activeSlotDefs = computed(() =>
  activeSlotKeys.value.map((key) => {
    const def = allSlotDefs[key];
    if (key === 'nand0' && selectedModel.value === 'tc1000') {
      return { ...def, optional: true };
    }
    return def;
  })
);

const acceptExtensions = computed(() => {
  const exts = activeSlotDefs.value.map((s) => `.${s.ext}`);
  exts.push('.lavadevice');
  return exts.join(',');
});

const requiredExtText = computed(() =>
  activeSlotDefs.value.filter((s) => !s.optional).map((s) => `.${s.ext}`).join(' / ')
);

const hasAnyFile = computed(() =>
  Boolean(selectedLavadevice.value) ||
  activeSlotKeys.value.some((key) => Boolean(selectedFiles.value[key]))
);

const isReady = computed(() => {
  if (selectedLavadevice.value) return true;
  return activeSlotDefs.value
    .filter((s) => !s.optional)
    .every((s) => Boolean(selectedFiles.value[s.key]));
});

watch(selectedModel, () => {
  if (!hasAnyFile.value) {
    feedbackMessage.value = '';
    return;
  }
  updateStatusFeedback();
});

function getFileSlotKey(fileName: string): RomSlotKey | null {
  const lower = fileName.toLowerCase();
  if (lower.endsWith('.nand0')) return 'nand0';
  if (lower.endsWith('.nand')) return 'nand';
  if (lower.endsWith('.page12') || lower.endsWith('.tc800-page12')) return 'page12';
  if (lower.endsWith('.nor')) return 'nor';
  if (lower.endsWith('.rom')) return 'rom';
  return null;
}

function getBaseName(fileName: string): string {
  const idx = fileName.lastIndexOf('.');
  return idx > 0 ? fileName.slice(0, idx) : fileName;
}

function maybeInferModel(files: File[]) {
  const lowerNames = files.map((f) => f.name.toLowerCase());
  const hasLavadevice = lowerNames.some((n) => n.endsWith('.lavadevice'));
  const hasPage12 = lowerNames.some((n) => n.endsWith('.page12') || n.endsWith('.tc800-page12'));
  const hasRom = lowerNames.some((n) => n.endsWith('.rom'));
  const hasNand0 = lowerNames.some((n) => n.endsWith('.nand0'));
  const hasNand = lowerNames.some((n) => n.endsWith('.nand') || n.endsWith('.nand0'));
  const joined = lowerNames.join(' ');

  if (hasLavadevice || hasPage12 || joined.includes('tc800')) {
    selectedModel.value = 'tc800';
  } else if (hasRom && !hasNand) {
    if (joined.includes('pc1000')) {
      selectedModel.value = 'pc1000';
    } else if (joined.includes('1020tw')) {
      selectedModel.value = 'nc1020tw';
    } else if (selectedModel.value === 'nc2000' || selectedModel.value === 'nc3000' || selectedModel.value === 'tc1000' || selectedModel.value === 'tc800') {
      selectedModel.value = 'nc1020';
    }
  } else if (hasNand && !hasRom) {
    if (joined.includes('tc1000')) {
      selectedModel.value = 'tc1000';
    } else if (joined.includes('3000') || joined.includes('nc3k')) {
      selectedModel.value = 'nc3000';
    } else if (hasNand0 && selectedModel.value !== 'nc2000' && selectedModel.value !== 'nc3000' && selectedModel.value !== 'tc1000') {
      selectedModel.value = 'nc2000';
    } else if (!hasNand0 && selectedModel.value !== 'nc2000' && selectedModel.value !== 'nc3000' && selectedModel.value !== 'tc1000' && selectedModel.value !== 'tc800') {
      selectedModel.value = 'tc1000';
    }
  }
}

function inferRomName() {
  const candidates = activeSlotKeys.value
    .map((key) => selectedFiles.value[key]?.name)
    .filter((n): n is string => Boolean(n))
    .map(getBaseName);

  if (candidates.length === 0) return;

  // 优先取公共前缀；若公共前缀太短则直接用第一个文件名
  let prefix = candidates[0] || '';
  for (let i = 1; i < candidates.length; i++) {
    const curr = candidates[i] || '';
    let j = 0;
    while (j < prefix.length && j < curr.length && prefix[j] === curr[j]) {
      j++;
    }
    prefix = prefix.slice(0, j);
  }
  prefix = prefix.replace(/[_\-.]+$/, '');
  romName.value = prefix.length >= 2 ? prefix : (candidates[0] || 'custom');
}

function updateStatusFeedback(ignored: string[] = []) {
  if (ignored.length > 0) {
    feedbackType.value = 'error';
    feedbackMessage.value = `已忽略不支持的文件: ${ignored.join(', ')}（支持 .lavadevice 或 ${requiredExtText.value}）`;
  } else if (selectedLavadevice.value) {
    feedbackType.value = 'success';
    feedbackMessage.value = '.lavadevice 设备包已就绪，点击下方按钮将自动解包并启动';
  } else if (isReady.value) {
    feedbackType.value = 'success';
    const filledCount = activeSlotKeys.value.filter((k) => Boolean(selectedFiles.value[k])).length;
    feedbackMessage.value = `${filledCount} 个 ROM 文件已就绪，点击下方按钮即可加载`;
  } else {
    const missing = activeSlotDefs.value
      .filter((s) => !s.optional && !selectedFiles.value[s.key])
      .map((s) => `.${s.ext}`);
    feedbackType.value = 'info';
    feedbackMessage.value = `还缺少 ${missing.join('、')} 文件，可继续拖入补充`;
  }
}

function processFiles(fileList: FileList | File[]) {
  const files = Array.from(fileList);
  if (files.length === 0) return;

  maybeInferModel(files);

  const lavadeviceFile = files.find((f) => f.name.toLowerCase().endsWith('.lavadevice'));
  if (lavadeviceFile) {
    selectedLavadevice.value = lavadeviceFile;
    if (!romName.value.trim()) {
      romName.value = getBaseName(lavadeviceFile.name);
    }
    updateStatusFeedback();
    return;
  }

  selectedLavadevice.value = null;

  const ignored: string[] = [];
  let acceptedCount = 0;

  for (const file of files) {
    const slotKey = getFileSlotKey(file.name);
    if (!slotKey || !activeSlotKeys.value.includes(slotKey)) {
      ignored.push(file.name);
      continue;
    }
    selectedFiles.value[slotKey] = file;
    acceptedCount++;
  }

  if (acceptedCount > 0 && !romName.value.trim()) {
    inferRomName();
  }

  updateStatusFeedback(ignored);
}

function triggerFileSelect() {
  fileInputRef.value?.click();
}

function handleFileInputChange(event: Event) {
  const input = event.target as HTMLInputElement;
  if (input.files && input.files.length > 0) {
    processFiles(input.files);
    input.value = '';
  }
}

function handleDragEnter() {
  dragCounter++;
  isDragging.value = true;
}

function handleDragOver() {
  isDragging.value = true;
}

function handleDragLeave() {
  dragCounter = Math.max(0, dragCounter - 1);
  if (dragCounter === 0) {
    isDragging.value = false;
  }
}

function handleDrop(event: DragEvent) {
  dragCounter = 0;
  isDragging.value = false;
  const files = event.dataTransfer?.files;
  if (files && files.length > 0) {
    processFiles(files);
  }
}

function clearLavadevice() {
  selectedLavadevice.value = null;
  if (!hasAnyFile.value) {
    romName.value = '';
    feedbackMessage.value = '';
  } else {
    updateStatusFeedback();
  }
}

function clearSlot(key: RomSlotKey) {
  selectedFiles.value[key] = null;
  if (!hasAnyFile.value) {
    romName.value = '';
    feedbackMessage.value = '';
  } else {
    updateStatusFeedback();
  }
}

function resetAll() {
  selectedLavadevice.value = null;
  selectedFiles.value = { nor: null, nand: null, nand0: null, page12: null, rom: null };
  romName.value = '';
  feedbackMessage.value = '';
}

function formatSize(bytes: number): string {
  if (bytes === 0) return '0 B';
  const k = 1024;
  const units = ['B', 'KB', 'MB', 'GB'];
  const i = Math.min(units.length - 1, Math.floor(Math.log(bytes) / Math.log(k)));
  return `${parseFloat((bytes / Math.pow(k, i)).toFixed(1))} ${units[i]}`;
}

function handleLoadRom() {
  if (!isReady.value || !props.wasmReady) return;
  const model = selectedModel.value;

  if (selectedLavadevice.value) {
    const lavaFile = selectedLavadevice.value;
    const finalName = romName.value.trim() || getBaseName(lavaFile.name) || 'TC800';
    isLoading.value = true;
    feedbackType.value = 'info';
    feedbackMessage.value = '正在解包 .lavadevice 并写入虚拟文件系统...';

    emit('load-rom', {
      name: finalName,
      model,
      lavadevice: lavaFile,
    });

    setTimeout(() => {
      isLoading.value = false;
      resetAll();
    }, 300);
    return;
  }

  const { nor, nand, nand0, page12, rom } = selectedFiles.value;
  if (!nor) return;

  const isTc800 = model === 'tc800';
  const needsNand0 = model === 'nc2000' || model === 'nc3000';
  if (isTc800 && !nand) return;
  if (needsNand0 && (!nand || !nand0)) return;
  if (!isTc800 && !needsNand0 && !rom) return;

  const fallbackName = getBaseName((isTc800 || needsNand0 ? nand : rom)?.name || nor.name);
  const finalName = romName.value.trim() || fallbackName || '自定义 ROM';
  isLoading.value = true;
  feedbackType.value = 'info';
  feedbackMessage.value = '正在写入虚拟文件系统...';

  emit('load-rom', {
    name: finalName,
    model,
    nor,
    ...(isTc800
      ? { nand: nand!, ...(page12 ? { page12 } : {}) }
      : needsNand0
        ? { nand: nand!, nand0: nand0! }
        : { rom: rom! }),
  });

  // 加载完成后由父组件更新状态，短暂恢复按钮
  setTimeout(() => {
    isLoading.value = false;
    resetAll();
  }, 300);
}

defineExpose({
  addFiles: processFiles,
});
</script>

<style scoped lang="less">
.rom-uploader {
  margin-top: 4px;
  padding-top: 10px;
  border-top: 1px dashed var(--border-strong, #c8c4b8);
}

.model-selector {
  margin-bottom: 10px;

  .meta-label {
    display: block;
    font-size: 12px;
    font-weight: 500;
    color: var(--ink-secondary, #535865);
    margin-bottom: 5px;
  }

  .model-select {
    width: 100%;
    box-sizing: border-box;
    height: 34px;
    padding: 0 10px;
    font-size: 13px;
    color: var(--ink-primary, #181a1f);
    border: 1px solid var(--border-strong, #c8c4b8);
    border-radius: 6px;
    background-color: #fff;
    margin-bottom: 0;

    &:focus {
      outline: none;
      border-color: var(--accent, #1b468c);
    }
  }
}

.drop-zone {
  border: 1.5px dashed var(--border-strong, #c8c4b8);
  border-radius: 8px;
  padding: 12px 10px;
  text-align: center;
  cursor: pointer;
  background-color: var(--bg-sidebar, #f7f6f2);
  transition: border-color 0.18s ease, background-color 0.18s ease;

  &:hover {
    border-color: var(--accent, #1b468c);
    background-color: var(--accent-soft, #e8effa);
  }

  &.is-dragging {
    border-color: var(--accent, #1b468c);
    background-color: var(--accent-soft, #e8effa);
  }

  &.is-ready {
    border-color: var(--success, #1f7a4c);
    background-color: #edf7f1;
  }

  .drop-icon {
    font-size: 18px;
    margin-bottom: 4px;
  }

  .drop-title {
    font-size: 12px;
    font-weight: 600;
    color: var(--ink-primary, #181a1f);
    margin-bottom: 3px;
  }

  .drop-hint {
    font-size: 11px;
    color: var(--ink-muted, #7c818e);
    line-height: 1.4;
  }
}

.file-slots {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-top: 8px;
}

.file-slot {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 5px 8px;
  border-radius: 6px;
  background-color: var(--bg-sidebar, #f7f6f2);
  border: 1px solid var(--border-hairline, #dfdcd3);
  font-size: 12px;

  &.filled {
    background-color: #edf7f1;
    border-color: #a8d8be;
  }

  .slot-badge {
    font-family: var(--font-mono, monospace);
    font-weight: 700;
    color: var(--ink-primary, #181a1f);
    min-width: 48px;
  }

  .slot-name {
    flex: 1;
    color: var(--ink-muted, #7c818e);
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;

    .slot-size {
      color: var(--ink-muted, #7c818e);
      margin-left: 4px;
    }
  }

  &.filled .slot-name {
    color: var(--success, #1f7a4c);
    font-weight: 500;
  }

  .slot-clear {
    background: none;
    border: none;
    color: var(--ink-muted, #7c818e);
    cursor: pointer;
    font-size: 16px;
    line-height: 1;
    padding: 0 4px;

    &:hover {
      color: var(--danger, #c0392b);
    }
  }
}

.rom-meta {
  margin-top: 8px;

  .meta-label {
    display: block;
    font-size: 12px;
    color: var(--ink-secondary, #535865);
    margin-bottom: 4px;
  }

  .meta-input {
    width: 100%;
    box-sizing: border-box;
    height: 34px;
    padding: 0 10px;
    font-size: 13px;
    border: 1px solid var(--border-strong, #c8c4b8);
    border-radius: 6px;
  }
}

.feedback {
  margin-top: 8px;
  font-size: 12px;
  line-height: 1.4;

  &.info {
    color: var(--ink-secondary, #535865);
  }

  &.success {
    color: var(--success, #1f7a4c);
  }

  &.error {
    color: var(--danger, #c0392b);
  }
}

.actions {
  display: flex;
  gap: 6px;
  margin-top: 10px;

  .primary-button {
    flex: 1;
    height: 34px;
    padding: 0 12px;
    background-color: var(--accent, #1b468c);
    color: #fff;
    border: none;
    border-radius: 6px;
    cursor: pointer;
    font-size: 12px;
    font-weight: 600;
    transition: background-color 0.15s ease;

    &:hover:not(:disabled) {
      background-color: var(--accent-hover, #14366e);
    }

    &:disabled {
      opacity: 0.45;
      cursor: not-allowed;
    }
  }

  .clear-button {
    height: 34px;
    padding: 0 12px;
    background-color: var(--bg-subtle, #efede6);
    color: var(--ink-primary, #181a1f);
    border: 1px solid var(--border-hairline, #dfdcd3);
    border-radius: 6px;
    cursor: pointer;
    font-size: 12px;
    font-weight: 600;

    &:hover:not(:disabled) {
      background-color: #e4e1d8;
    }
  }
}
</style>
