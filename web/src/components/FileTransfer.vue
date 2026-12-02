<template>
  <div class="file-transfer">
    <div class="transfer-tip">
      文曲星端目录取决于你在模拟器<strong>资源管理器</strong>中当前所在的目录。
    </div>

    <!-- 快捷操作 -->
    <div class="quick-actions">
      <button
        type="button"
        class="action-btn"
        :disabled="!wasmReady"
        @click="openWqxFileManager"
        title="在文曲星中打开资源管理器"
      >
        📂 打开资源管理器
      </button>
      <button
        type="button"
        class="action-btn"
        :disabled="!wasmReady"
        @click="showMkdirBox = !showMkdirBox"
        title="在文曲星当前目录新建文件夹"
      >
        📁 新建文件夹
      </button>
    </div>

    <!-- 文曲星新建目录 -->
    <div v-if="showMkdirBox" class="mkdir-box">
      <input
        v-model="newFolderName"
        type="text"
        placeholder="输入文曲星目录名（不含空格）"
        class="text-input"
        @keyup.enter="createWqxFolder"
      />
      <button
        type="button"
        class="mini-btn primary"
        :disabled="!wasmReady || !newFolderName.trim()"
        @click="createWqxFolder"
      >
        创建
      </button>
    </div>

    <!-- 模式切换 Tab -->
    <div class="transfer-tabs">
      <button
        type="button"
        class="tab-btn"
        :class="{ active: activeTab === 'put' }"
        @click="activeTab = 'put'"
      >
        📤 发送到文曲星 (put)
      </button>
      <button
        type="button"
        class="tab-btn"
        :class="{ active: activeTab === 'get' }"
        @click="activeTab = 'get'"
      >
        📥 从文曲星导出 (get)
      </button>
    </div>

    <label class="checkbox-row boost-option">
      <input v-model="autoBoost" type="checkbox" :disabled="isBusy" />
      <span>传输期间自动注入 <code>speed {{ BOOST_SPEED }}</code> 加速，完成后自动恢复 <code>speed 1</code></span>
    </label>

    <!-- 发送到文曲星 (put / putx) -->
    <div v-if="activeTab === 'put'" class="tab-panel">
      <div
        class="drop-zone"
        :class="{ dragging: isDragging }"
        @click="triggerFilePicker"
        @dragover.prevent="isDragging = true"
        @dragleave.prevent="isDragging = false"
        @drop.prevent="handleFileDrop"
      >
        <input
          ref="putFileInputRef"
          type="file"
          class="hidden-input"
          @change="handleFileSelect"
        />
        <template v-if="selectedFile">
          <div class="selected-file-name">{{ selectedFile.name }}</div>
          <div class="selected-file-meta">
            {{ formatSize(selectedFile.size) }} · 点击或拖拽可更换文件
          </div>
        </template>
        <template v-else>
          <div class="drop-title">点击选择或拖拽本地文件</div>
          <div class="drop-hint">支持 .bas / .bin / .txt / .lav / .pac 等文件</div>
        </template>
      </div>

      <div class="field-group">
        <label class="field-label">文曲星内保存文件名</label>
        <input
          v-model="putTargetName"
          type="text"
          class="text-input"
          placeholder="例如: GAME.bin 或 TEST.bas（勿含空格）"
          @keyup.enter="executePut"
        />
      </div>

      <label v-if="supportsPutx" class="checkbox-row">
        <input v-model="usePutx" type="checkbox" />
        <span>
          使用 <code>putx</code> 自动转换（{{ putxHint }}）
        </span>
      </label>

      <button
        type="button"
        class="submit-btn"
        :disabled="!wasmReady || !selectedFile || !putTargetName.trim() || isBusy"
        @click="executePut"
      >
        {{ isBusy ? '传输中...' : '发送到文曲星' }}
      </button>
    </div>

    <!-- 从文曲星导出 (get) -->
    <div v-else class="tab-panel">
      <div class="field-group">
        <label class="field-label">文曲星当前目录中的文件名</label>
        <input
          v-model="getSourceName"
          type="text"
          class="text-input"
          placeholder="例如: TEST.bas（区分大小写/不含空格）"
          @keyup.enter="executeGet"
        />
      </div>

      <div class="field-group">
        <label class="field-label">导出到本地的文件名（可选）</label>
        <input
          v-model="getDownloadName"
          type="text"
          class="text-input"
          placeholder="留空则与文曲星内文件名一致"
          @keyup.enter="executeGet"
        />
      </div>

      <button
        type="button"
        class="submit-btn"
        :disabled="!wasmReady || !getSourceName.trim() || isBusy"
        @click="executeGet"
      >
        {{ isBusy ? '等待文曲星导出...' : '从文曲星导出并下载' }}
      </button>
    </div>

    <!-- 状态反馈 -->
    <div v-if="statusText" class="transfer-status" :class="statusType">
      {{ statusText }}
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed, watch } from 'vue';
import { encodeGbk } from '@/utils/gbk';
import { cloneBytes, putVfsRecord } from '@/utils/storageDb';

const props = defineProps<{
  wasmInstance: any;
  wasmReady: boolean;
  sendCommand: (cmd: string) => boolean;
  onOutput?: (listener: (line: string) => void) => () => void;
}>();

const emit = defineEmits<{
  (e: 'vfs-changed'): void;
  (e: 'busy-change', busy: boolean): void;
  (e: 'put-completed', targetName: string): void;
}>();

const TRANSFER_DIR = '/transfer';
const BOOST_SPEED = 10;
const CMD_GAP_MS = 180;

const activeTab = ref<'put' | 'get'>('put');
const autoBoost = ref(true);
const isDragging = ref(false);
const isBusy = ref(false);
const statusText = ref('');
const statusType = ref<'info' | 'success' | 'error'>('info');

watch(isBusy, (busy) => {
  emit('busy-change', busy);
});

// 新建目录
const showMkdirBox = ref(false);
const newFolderName = ref('');

// put 状态
const putFileInputRef = ref<HTMLInputElement | null>(null);
const selectedFile = ref<File | null>(null);
const putTargetName = ref('');
const usePutx = ref(false);

// get 状态
const getSourceName = ref('');
const getDownloadName = ref('');

const selectedExt = computed(() => {
  const name = selectedFile.value?.name || '';
  const idx = name.lastIndexOf('.');
  return idx >= 0 ? name.slice(idx + 1).toLowerCase() : '';
});

const supportsPutx = computed(() => selectedExt.value === 'bin' || selectedExt.value === 'txt');

const putxHint = computed(() => {
  if (selectedExt.value === 'bin') return '自动解密加密 .bin';
  if (selectedExt.value === 'txt') return '自动添加文曲星文本头';
  return '';
});

function setStatus(text: string, type: 'info' | 'success' | 'error' = 'info') {
  statusText.value = text;
  statusType.value = type;
}

function formatSize(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

function sanitizeFileName(name: string): string {
  // 先做 NFC 规范化，兼容 macOS NFD 中文/重音文件名
  return name.normalize('NFC').trim().replace(/\s+/g, '_').replace(/[\\/]/g, '_');
}

function buildAsciiStagePath(prefix: string, ext = ''): string {
  const cleanExt = ext.replace(/[^a-zA-Z0-9]/g, '').toLowerCase();
  return `${TRANSFER_DIR}/${prefix}_${Date.now()}${cleanExt ? `.${cleanExt}` : '.dat'}`;
}

function triggerFilePicker() {
  putFileInputRef.value?.click();
}

function applySelectedFile(file: File) {
  selectedFile.value = file;
  putTargetName.value = sanitizeFileName(file.name);
  const ext = file.name.split('.').pop()?.toLowerCase() || '';
  // 对 .bin / .txt 默认勾选 putx（用户可手动取消）
  usePutx.value = ext === 'bin' || ext === 'txt';
  setStatus(`已选择文件: ${file.name} (${formatSize(file.size)})`, 'info');
}

function handleFileSelect(event: Event) {
  const input = event.target as HTMLInputElement;
  const file = input.files?.[0];
  if (file) {
    applySelectedFile(file);
  }
  input.value = '';
}

function handleFileDrop(event: DragEvent) {
  isDragging.value = false;
  const file = event.dataTransfer?.files?.[0];
  if (file) {
    applySelectedFile(file);
  }
}

function openWqxFileManager() {
  if (!props.sendCommand('file_manager')) {
    setStatus('模拟器尚未就绪，无法发送指令', 'error');
    return;
  }
  setStatus('已发送打开资源管理器指令（请查看文曲星屏幕）', 'success');
}

function createWqxFolder() {
  const folder = newFolderName.value.normalize('NFC').trim();
  if (!folder) return;
  if (/\s/.test(folder)) {
    setStatus('目录名不能包含空格', 'error');
    return;
  }
  try {
    encodeGbk(folder);
  } catch (err) {
    setStatus((err as Error).message, 'error');
    return;
  }
  if (!props.sendCommand(`create_folder ${folder}`)) {
    setStatus('模拟器尚未就绪，无法创建目录', 'error');
    return;
  }
  setStatus(`已发送新建目录指令: ${folder}`, 'success');
  newFolderName.value = '';
  showMkdirBox.value = false;
}

function sleep(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

async function enableTransferBoostIfNeeded(): Promise<boolean> {
  if (!autoBoost.value) return false;
  if (!props.sendCommand(`speed ${BOOST_SPEED}`)) return false;
  // 等待模拟器消费完 speed 命令，避免 cmd.cpp 中 udp_msgs.clear() 清掉下一条指令
  await sleep(CMD_GAP_MS);
  return true;
}

async function restoreNormalSpeed(boosted: boolean) {
  if (!boosted) return;
  await sleep(CMD_GAP_MS);
  props.sendCommand('speed 1');
}

function waitForPutResult(timeoutMs = 60000): Promise<{ ok: boolean; message: string }> {
  if (!props.onOutput) {
    return Promise.resolve({ ok: true, message: '指令已发送，请在文曲星资源管理器中查看' });
  }
  return new Promise((resolve) => {
    let settled = false;
    let unsubscribe: (() => void) | null = null;
    const timer = window.setTimeout(() => {
      finish({ ok: false, message: '等待传输完成超时，请查看输出日志确认结果' });
    }, timeoutMs);

    const finish = (result: { ok: boolean; message: string }) => {
      if (settled) return;
      settled = true;
      window.clearTimeout(timer);
      unsubscribe?.();
      resolve(result);
    };

    unsubscribe = props.onOutput!((line: string) => {
      const progressMatch = line.match(/\[put\]\s+sent\s+(\d+)\s+bytes/i);
      if (progressMatch) {
        setStatus(`正在写入文曲星... 已发送 ${formatSize(Number(progressMatch[1]))}`, 'info');
        return;
      }
      const doneMatch = line.match(/\[put\]\s+done,\s+total size=(\d+)/i);
      if (doneMatch) {
        finish({ ok: true, message: `写入完成（${formatSize(Number(doneMatch[1]))}）` });
        return;
      }
      if (
        line.includes('open file') && line.includes('fail!') ||
        line.includes('binary decode failed') ||
        line.includes('adding text header failed') ||
        line.includes('unsupported file suffix for putx')
      ) {
        finish({ ok: false, message: `传输失败: ${line}` });
      }
    });
  });
}

async function executePut() {
  if (!props.wasmInstance || !selectedFile.value) return;

  const targetName = putTargetName.value.normalize('NFC').trim();
  if (!targetName || /\s/.test(targetName)) {
    setStatus('文曲星内文件名不能为空且不能包含空格', 'error');
    return;
  }

  try {
    encodeGbk(targetName);
  } catch (err) {
    setStatus((err as Error).message, 'error');
    return;
  }

  isBusy.value = true;
  let boosted = false;
  try {
    const FS = props.wasmInstance.FS;
    FS.mkdirTree(TRANSFER_DIR);

    // VFS 中转文件统一用纯 ASCII 路径（保留扩展名供 putx 识别），文曲星目标名会自动转为 GBK
    const stagePath = buildAsciiStagePath('put', selectedExt.value);
    const buffer = await selectedFile.value.arrayBuffer();
    const bytes = new Uint8Array(buffer);
    FS.writeFile(stagePath, bytes);
    putVfsRecord({
      path: stagePath,
      isDir: false,
      data: bytes,
      updatedAt: Date.now(),
    }).catch((err) => console.warn('持久化传输中转文件失败:', err));

    setStatus(`正在发送「${targetName}」到文曲星...`, 'info');
    boosted = await enableTransferBoostIfNeeded();

    const waitPromise = waitForPutResult(60000);
    const cmdName = supportsPutx.value && usePutx.value ? 'putx' : 'put';
    const cmd = `${cmdName} ${stagePath} ${targetName}`;

    if (!props.sendCommand(cmd)) {
      setStatus('发送命令失败，模拟器尚未就绪', 'error');
      return;
    }

    emit('vfs-changed');
    const result = await waitPromise;
    if (result.ok) {
      setStatus(
        `${result.message}：「${targetName}」已写入文曲星当前目录。`,
        'success'
      );
      emit('put-completed', targetName);
    } else {
      setStatus(result.message, 'error');
    }
  } catch (err) {
    console.error('put 文件失败:', err);
    setStatus(`发送失败: ${(err as Error).message}`, 'error');
  } finally {
    await restoreNormalSpeed(boosted);
    isBusy.value = false;
  }
}

function triggerBrowserDownload(data: Uint8Array, fileName: string) {
  const bytes = new Uint8Array(data.byteLength);
  bytes.set(data);
  const blob = new Blob([bytes], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = fileName;
  document.body.appendChild(a);
  a.click();
  setTimeout(() => {
    document.body.removeChild(a);
    URL.revokeObjectURL(url);
  }, 150);
}

async function waitForVfsFile(FS: any, path: string, timeoutMs = 60000): Promise<Uint8Array> {
  const start = Date.now();
  while (Date.now() - start < timeoutMs) {
    try {
      const stat = FS.stat(path);
      if (FS.isFile(stat.mode)) {
        return FS.readFile(path) as Uint8Array;
      }
    } catch {
      // 文件尚未生成，继续等待
    }
    await sleep(200);
  }
  throw new Error('等待超时：未检测到导出文件，请确认文曲星处于资源管理器对应目录且文件名正确');
}

async function executeGet() {
  if (!props.wasmInstance) return;

  const srcName = getSourceName.value.normalize('NFC').trim();
  if (!srcName || /\s/.test(srcName)) {
    setStatus('文曲星文件名不能为空且不能包含空格', 'error');
    return;
  }

  try {
    encodeGbk(srcName);
  } catch (err) {
    setStatus((err as Error).message, 'error');
    return;
  }

  // 下载到本地浏览器使用 UTF-8/Unicode 中文名；VFS 中转文件使用纯 ASCII 路径避免编码冲突
  const downloadName = sanitizeFileName(getDownloadName.value.trim() || srcName.split('/').pop() || srcName);
  const stagePath = buildAsciiStagePath('get');

  isBusy.value = true;
  let boosted = false;
  let unsubscribeProgress: (() => void) | null = null;
  setStatus(`正在从文曲星导出「${srcName}」...`, 'info');

  try {
    const FS = props.wasmInstance.FS;
    FS.mkdirTree(TRANSFER_DIR);

    // 清理同名旧文件，避免误读缓存
    try {
      FS.unlink(stagePath);
    } catch {
      // ignore if not exists
    }

    if (props.onOutput) {
      unsubscribeProgress = props.onOutput((line: string) => {
        const progressMatch = line.match(/\[get\]\s+got\s+(\d+)\s+bytes/i);
        if (progressMatch) {
          setStatus(`正在从文曲星导出「${srcName}」... 已读取 ${formatSize(Number(progressMatch[1]))}`, 'info');
        }
      });
    }

    boosted = await enableTransferBoostIfNeeded();

    const cmd = `get ${srcName} ${stagePath}`;
    if (!props.sendCommand(cmd)) {
      setStatus('发送命令失败，模拟器尚未就绪', 'error');
      return;
    }

    const data = await waitForVfsFile(FS, stagePath, 60000);
    putVfsRecord({
      path: stagePath,
      isDir: false,
      data: cloneBytes(data),
      updatedAt: Date.now(),
    }).catch((err) => console.warn('持久化导出中转文件失败:', err));
    emit('vfs-changed');

    if (data.byteLength === 0) {
      setStatus(`导出的文件「${srcName}」大小为 0 字节，请确认文曲星当前目录下存在该文件`, 'error');
      return;
    }

    triggerBrowserDownload(data, downloadName);
    setStatus(`导出成功：已下载「${downloadName}」(${formatSize(data.byteLength)})`, 'success');
  } catch (err) {
    console.error('get 文件失败:', err);
    setStatus((err as Error).message, 'error');
  } finally {
    unsubscribeProgress?.();
    await restoreNormalSpeed(boosted);
    isBusy.value = false;
  }
}
</script>

<style scoped lang="less">
.file-transfer {
  margin: 0;
  padding: 0;
}

.transfer-tip {
  font-size: 12px;
  color: var(--ink-secondary, #535865);
  line-height: 1.5;
  margin-bottom: 10px;
}

.quick-actions {
  display: flex;
  gap: 6px;
  margin-bottom: 10px;
}

.action-btn {
  flex: 1;
  padding: 7px 8px;
  font-size: 12px;
  font-weight: 500;
  border: 1px solid var(--border-hairline, #dfdcd3);
  border-radius: 6px;
  background-color: var(--bg-sidebar, #f7f6f2);
  color: var(--ink-primary, #181a1f);
  cursor: pointer;
  transition: background-color 0.15s ease, border-color 0.15s ease;

  &:hover:not(:disabled) {
    background-color: var(--accent-soft, #e8effa);
    border-color: #b7cceb;
    color: var(--accent, #1b468c);
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.mkdir-box {
  display: flex;
  gap: 6px;
  margin-bottom: 10px;

  .text-input {
    flex: 1;
  }
}

.mini-btn {
  padding: 0 10px;
  height: 34px;
  font-size: 12px;
  font-weight: 600;
  border: none;
  border-radius: 6px;
  cursor: pointer;

  &.primary {
    background-color: var(--accent, #1b468c);
    color: #fff;

    &:hover:not(:disabled) {
      background-color: var(--accent-hover, #14366e);
    }

    &:disabled {
      opacity: 0.45;
      cursor: not-allowed;
    }
  }
}

.transfer-tabs {
  display: flex;
  gap: 6px;
  margin-bottom: 10px;
}

.tab-btn {
  flex: 1;
  padding: 7px 6px;
  font-size: 12px;
  border: 1px solid var(--border-hairline, #dfdcd3);
  border-radius: 6px;
  background-color: var(--bg-sidebar, #f7f6f2);
  color: var(--ink-secondary, #535865);
  cursor: pointer;
  transition: all 0.15s ease;

  &.active {
    background-color: var(--accent, #1b468c);
    border-color: var(--accent, #1b468c);
    color: #fff;
    font-weight: 600;
  }
}

.boost-option {
  margin-bottom: 10px;
  font-size: 11px;
  color: var(--ink-secondary, #535865);
  line-height: 1.4;
}

.tab-panel {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.drop-zone {
  border: 1.5px dashed var(--border-strong, #c8c4b8);
  border-radius: 8px;
  padding: 12px 10px;
  text-align: center;
  background-color: var(--bg-sidebar, #f7f6f2);
  cursor: pointer;
  transition: border-color 0.18s ease, background-color 0.18s ease;

  &:hover,
  &.dragging {
    border-color: var(--accent, #1b468c);
    background-color: var(--accent-soft, #e8effa);
  }
}

.hidden-input {
  display: none;
}

.drop-title {
  font-size: 12px;
  font-weight: 600;
  color: var(--ink-primary, #181a1f);
}

.drop-hint,
.selected-file-meta {
  font-size: 11px;
  color: var(--ink-muted, #7c818e);
  margin-top: 4px;
}

.selected-file-name {
  font-size: 13px;
  font-weight: 600;
  color: var(--ink-primary, #181a1f);
  word-break: break-all;
}

.field-group {
  display: flex;
  flex-direction: column;
  gap: 4px;
}

.field-label {
  font-size: 12px;
  color: var(--ink-secondary, #535865);
}

.text-input {
  width: 100%;
  box-sizing: border-box;
  height: 34px;
  padding: 0 10px;
  border: 1px solid var(--border-strong, #c8c4b8);
  border-radius: 6px;
  font-size: 12px;
  font-family: var(--font-mono, monospace);
  background-color: #fff;

  &:focus {
    outline: none;
    border-color: var(--accent, #1b468c);
  }
}

.checkbox-row {
  display: flex;
  align-items: center;
  gap: 6px;
  font-size: 12px;
  color: var(--ink-secondary, #535865);
  cursor: pointer;

  input {
    accent-color: var(--accent, #1b468c);
  }

  code {
    background: var(--bg-subtle, #efede6);
    padding: 1px 4px;
    border-radius: 3px;
  }
}

.submit-btn {
  width: 100%;
  height: 34px;
  padding: 0 12px;
  background-color: var(--success, #1f7a4c);
  color: #fff;
  border: none;
  border-radius: 6px;
  font-size: 12px;
  font-weight: 600;
  cursor: pointer;
  transition: background-color 0.15s ease;

  &:hover:not(:disabled) {
    background-color: #17623c;
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.transfer-status {
  margin-top: 10px;
  padding: 8px;
  border-radius: 6px;
  font-size: 12px;
  line-height: 1.4;
  word-break: break-word;

  &.info {
    background-color: var(--accent-soft, #e8effa);
    color: var(--accent, #1b468c);
  }

  &.success {
    background-color: #edf7f1;
    color: var(--success, #1f7a4c);
  }

  &.error {
    background-color: #fdecec;
    color: var(--danger, #c0392b);
  }
}
</style>
