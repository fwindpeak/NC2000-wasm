<template>
  <div class="rom-uploader">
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
        accept=".nor,.nand,.nand0"
        style="display: none;"
        @change="handleFileInputChange"
      >
      <div class="drop-icon">{{ isDragging ? '📂' : '⬆️' }}</div>
      <div class="drop-title">
        {{ isDragging ? '松开鼠标添加 ROM 文件' : '拖拽 ROM 文件到此处，或点击选择' }}
      </div>
      <div class="drop-hint">
        支持一次拖入或分次补齐 .nor / .nand / .nand0 三个文件
      </div>
    </div>

    <div class="file-slots">
      <div
        v-for="slot in slotDefs"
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
          <template v-else>未选择</template>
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
    </div>

    <div v-if="hasAnyFile" class="rom-meta">
      <label class="meta-label" for="custom-rom-name">ROM 名称:</label>
      <input
        id="custom-rom-name"
        v-model="romName"
        type="text"
        class="meta-input"
        placeholder="例如：自定义 NC2000"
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
import { ref, computed } from 'vue';

export interface CustomRomPayload {
  name: string;
  nor: File;
  nand: File;
  nand0: File;
}

type RomSlotKey = 'nor' | 'nand' | 'nand0';

const props = defineProps<{
  wasmReady: boolean;
}>();

const emit = defineEmits<{
  (e: 'load-rom', payload: CustomRomPayload): void;
}>();

const slotDefs: Array<{ key: RomSlotKey; ext: string }> = [
  { key: 'nor', ext: 'nor' },
  { key: 'nand', ext: 'nand' },
  { key: 'nand0', ext: 'nand0' },
];

const fileInputRef = ref<HTMLInputElement | null>(null);
const isDragging = ref(false);
const isLoading = ref(false);
const romName = ref('');
const feedbackMessage = ref('');
const feedbackType = ref<'info' | 'error' | 'success'>('info');
let dragCounter = 0;

const selectedFiles = ref<Record<RomSlotKey, File | null>>({
  nor: null,
  nand: null,
  nand0: null,
});

const hasAnyFile = computed(() =>
  Boolean(selectedFiles.value.nor || selectedFiles.value.nand || selectedFiles.value.nand0)
);

const isReady = computed(() =>
  Boolean(selectedFiles.value.nor && selectedFiles.value.nand && selectedFiles.value.nand0)
);

function getFileSlotKey(fileName: string): RomSlotKey | null {
  const lower = fileName.toLowerCase();
  if (lower.endsWith('.nand0')) return 'nand0';
  if (lower.endsWith('.nand')) return 'nand';
  if (lower.endsWith('.nor')) return 'nor';
  return null;
}

function getBaseName(fileName: string): string {
  const idx = fileName.lastIndexOf('.');
  return idx > 0 ? fileName.slice(0, idx) : fileName;
}

function inferRomName() {
  const candidates = [
    selectedFiles.value.nand?.name,
    selectedFiles.value.nor?.name,
    selectedFiles.value.nand0?.name,
  ]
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

function processFiles(fileList: FileList | File[]) {
  const files = Array.from(fileList);
  if (files.length === 0) return;

  const ignored: string[] = [];
  let acceptedCount = 0;

  for (const file of files) {
    const slotKey = getFileSlotKey(file.name);
    if (!slotKey) {
      ignored.push(file.name);
      continue;
    }
    selectedFiles.value[slotKey] = file;
    acceptedCount++;
  }

  if (acceptedCount > 0 && !romName.value.trim()) {
    inferRomName();
  }

  if (ignored.length > 0) {
    feedbackType.value = 'error';
    feedbackMessage.value = `已忽略不支持的文件: ${ignored.join(', ')}（仅支持 .nor / .nand / .nand0）`;
  } else if (isReady.value) {
    feedbackType.value = 'success';
    feedbackMessage.value = '3 个 ROM 文件已就绪，点击下方按钮即可加载';
  } else {
    const missing = slotDefs
      .filter((s) => !selectedFiles.value[s.key])
      .map((s) => `.${s.ext}`);
    feedbackType.value = 'info';
    feedbackMessage.value = `还缺少 ${missing.join('、')} 文件，可继续拖入补充`;
  }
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

function clearSlot(key: RomSlotKey) {
  selectedFiles.value[key] = null;
  if (!hasAnyFile.value) {
    romName.value = '';
    feedbackMessage.value = '';
  } else {
    const missing = slotDefs
      .filter((s) => !selectedFiles.value[s.key])
      .map((s) => `.${s.ext}`);
    feedbackType.value = 'info';
    feedbackMessage.value = `还缺少 ${missing.join('、')} 文件`;
  }
}

function resetAll() {
  selectedFiles.value = { nor: null, nand: null, nand0: null };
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
  const { nor, nand, nand0 } = selectedFiles.value;
  if (!nor || !nand || !nand0) return;

  const finalName = romName.value.trim() || getBaseName(nand.name) || '自定义 ROM';
  isLoading.value = true;
  feedbackType.value = 'info';
  feedbackMessage.value = '正在写入虚拟文件系统...';

  emit('load-rom', {
    name: finalName,
    nor,
    nand,
    nand0,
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
  margin-top: 12px;
  padding-top: 12px;
  border-top: 1px dashed #ddd;
}

.drop-zone {
  border: 2px dashed #bdc3c7;
  border-radius: 6px;
  padding: 14px 10px;
  text-align: center;
  cursor: pointer;
  background-color: #fafafa;
  transition: all 0.2s ease;

  &:hover {
    border-color: #3498db;
    background-color: #f0f8ff;
  }

  &.is-dragging {
    border-color: #2980b9;
    background-color: #e3f2fd;
    transform: scale(1.01);
  }

  &.is-ready {
    border-color: #27ae60;
    background-color: #f0fbf4;
  }

  .drop-icon {
    font-size: 20px;
    margin-bottom: 4px;
  }

  .drop-title {
    font-size: 13px;
    font-weight: 600;
    color: #2c3e50;
    margin-bottom: 4px;
  }

  .drop-hint {
    font-size: 11px;
    color: #7f8c8d;
    line-height: 1.4;
  }
}

.file-slots {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-top: 10px;
}

.file-slot {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 5px 8px;
  border-radius: 4px;
  background-color: #f4f5f7;
  border: 1px solid #e5e7eb;
  font-size: 12px;

  &.filled {
    background-color: #eef9f1;
    border-color: #a8e0ba;
  }

  .slot-badge {
    font-family: monospace;
    font-weight: 700;
    color: #34495e;
    min-width: 48px;
  }

  .slot-name {
    flex: 1;
    color: #666;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;

    .slot-size {
      color: #888;
      margin-left: 4px;
    }
  }

  &.filled .slot-name {
    color: #1e7e34;
    font-weight: 500;
  }

  .slot-clear {
    background: none;
    border: none;
    color: #999;
    cursor: pointer;
    font-size: 16px;
    line-height: 1;
    padding: 0 4px;

    &:hover {
      color: #e74c3c;
    }
  }
}

.rom-meta {
  margin-top: 10px;

  .meta-label {
    display: block;
    font-size: 12px;
    color: #555;
    margin-bottom: 4px;
  }

  .meta-input {
    width: 100%;
    box-sizing: border-box;
    padding: 6px 8px;
    font-size: 13px;
    border: 1px solid #ccc;
    border-radius: 4px;
  }
}

.feedback {
  margin-top: 8px;
  font-size: 12px;
  line-height: 1.4;

  &.info {
    color: #555;
  }

  &.success {
    color: #27ae60;
  }

  &.error {
    color: #e74c3c;
  }
}

.actions {
  display: flex;
  gap: 8px;
  margin-top: 10px;

  .primary-button {
    flex: 1;
    padding: 8px;
    background-color: #3498db;
    color: #fff;
    border: none;
    border-radius: 4px;
    cursor: pointer;
    font-size: 13px;

    &:hover:not(:disabled) {
      background-color: #2980b9;
    }

    &:disabled {
      background-color: #bdc3c7;
      cursor: not-allowed;
    }
  }

  .clear-button {
    padding: 8px 12px;
    background-color: #ecf0f1;
    color: #333;
    border: none;
    border-radius: 4px;
    cursor: pointer;
    font-size: 13px;

    &:hover:not(:disabled) {
      background-color: #dce1e4;
    }
  }
}
</style>
