<template>
  <div class="save-manager">
    <!-- 说明提示 -->
    <div class="save-tip">
      对应原版 <code>save_all</code> / <code>save_flash</code>，自动以增量方式持久化到浏览器 <strong>IndexedDB</strong>，刷新或切换机型不丢进度。
    </div>

    <!-- 快捷 2x2 操作区 -->
    <div class="quick-grid">
      <button
        type="button"
        class="quick-btn primary"
        :disabled="!isReady || isBusy"
        title="保存闪存 + RAM/CPU 即时状态 (save_all)，宠物猫/游戏进度不丢失"
        @click="$emit('quick-save-all')"
      >
        <span class="btn-title">即时存档</span>
        <span class="btn-sub">save_all</span>
      </button>
      <button
        type="button"
        class="quick-btn"
        :disabled="!isReady || isBusy || !hasAnySave"
        title="恢复最近一次即时存档继续运行 (reload_state)"
        @click="$emit('quick-load-latest')"
      >
        <span class="btn-title">读取存档</span>
        <span class="btn-sub">reload_state</span>
      </button>
      <button
        type="button"
        class="quick-btn"
        :disabled="!isReady || isBusy"
        title="仅保存 NOR/NAND 闪存文件，不保存 RAM 状态 (save_flash)"
        @click="$emit('quick-save-flash')"
      >
        <span class="btn-title">仅存闪存</span>
        <span class="btn-sub">save_flash</span>
      </button>
      <button
        type="button"
        class="quick-btn"
        :disabled="!isReady || isBusy"
        title="忽略即时存档冷重启，但保留已保存的闪存文件 (reload)"
        @click="$emit('cold-reload')"
      >
        <span class="btn-title">重开机</span>
        <span class="btn-sub">reload</span>
      </button>
    </div>

    <!-- 自动策略开关 -->
    <div class="auto-options">
      <label class="option-row">
        <input
          type="checkbox"
          :checked="autoSaveEnabled"
          @change="$emit('update:autoSaveEnabled', ($event.target as HTMLInputElement).checked)"
        />
        <span>自动即时存档（每 60 秒 / 切后台 / 切 ROM 前）</span>
      </label>
      <label class="option-row">
        <input
          type="checkbox"
          :checked="autoLoadState"
          @change="$emit('update:autoLoadState', ($event.target as HTMLInputElement).checked)"
        />
        <span>启动与切换 ROM 时自动恢复即时存档</span>
      </label>
    </div>

    <!-- 反馈状态条 -->
    <div v-if="statusMessage" class="status-banner" :class="statusType">
      {{ statusMessage }}
    </div>

    <!-- 新建命名存档槽 -->
    <div class="slot-create-section">
      <div class="section-head">
        <span class="section-title">存档槽位（{{ currentRomName }}）</span>
        <span class="section-count">{{ slots.length }} 个</span>
      </div>
      <div class="slot-create-row">
        <input
          v-model="newSlotName"
          type="text"
          class="slot-input"
          placeholder="槽位名（留空按时间命名）"
          :disabled="!isReady || isBusy"
          @keyup.enter="handleCreateSlot"
        />
        <button
          type="button"
          class="slot-create-btn"
          :disabled="!isReady || isBusy"
          @click="handleCreateSlot"
        >
          新建槽位
        </button>
      </div>
    </div>

    <!-- 存档槽位列表 -->
    <div v-if="slots.length > 0" class="slot-list">
      <div
        v-for="slot in slots"
        :key="slot.id"
        class="slot-card"
        :class="{ 'is-auto': slot.kind === 'auto' }"
      >
        <div class="slot-card-top">
          <div class="slot-name-wrap">
            <span class="slot-name" :title="slot.name">{{ slot.name }}</span>
            <span class="slot-badge" :class="badgeClass(slot)">
              {{ badgeLabel(slot) }}
            </span>
          </div>
          <span class="slot-size">{{ formatBytes(slot.storedBytes) }}</span>
        </div>

        <div class="slot-meta">
          <span>{{ formatTime(slot.updatedAt) }}</span>
          <span v-if="slot.diffBlockCount > 0">· 变更 {{ slot.diffBlockCount }} 块</span>
        </div>

        <div class="slot-actions">
          <button
            type="button"
            class="mini-action primary"
            :disabled="!isReady || isBusy"
            @click="$emit('load-slot', slot.id)"
          >
            {{ slot.hasState ? '读档' : '加载闪存' }}
          </button>
          <button
            type="button"
            class="mini-action"
            :disabled="!isReady || isBusy"
            title="用当前模拟器状态覆盖此槽位"
            @click="confirmOverwrite(slot)"
          >
            覆盖
          </button>
          <button
            type="button"
            class="mini-action"
            :disabled="isBusy"
            title="导出为 .wqxsave 备份文件"
            @click="$emit('export-slot', slot.id)"
          >
            导出
          </button>
          <button
            type="button"
            class="mini-action danger"
            :disabled="isBusy"
            title="删除此存档槽位"
            @click="confirmDelete(slot)"
          >
            删除
          </button>
        </div>
      </div>
    </div>
    <div v-else class="empty-slots">
      当前机型暂无持久化存档，点击上方「即时存档」或「新建槽位」保存进度。
    </div>

    <!-- 底部导入与恢复出厂 -->
    <div class="footer-actions">
      <button
        type="button"
        class="footer-btn"
        :disabled="!isReady || isBusy"
        @click="triggerImport"
      >
        导入 .wqxsave
      </button>
      <input
        ref="importInputRef"
        type="file"
        accept=".wqxsave"
        style="display: none;"
        @change="handleImportFile"
      />
      <button
        type="button"
        class="footer-btn danger"
        :disabled="!isReady || isBusy"
        title="清除当前 ROM 的自动存档并恢复为原始干净镜像"
        @click="confirmFactoryReset"
      >
        恢复出厂 ROM
      </button>
    </div>

    <!-- 存储用量摘要 -->
    <div v-if="storageHint" class="storage-summary">
      {{ storageHint }}
    </div>
  </div>
</template>

<script setup lang="ts">
import { ref, computed } from 'vue';
import type { SaveSlotSummary } from '@/utils/storageDb';
import { formatBytes } from '@/utils/romLoader';

const props = defineProps<{
  isReady: boolean;
  isBusy: boolean;
  currentRomName: string;
  slots: SaveSlotSummary[];
  autoSaveEnabled: boolean;
  autoLoadState: boolean;
  statusMessage: string;
  statusType: 'info' | 'success' | 'error';
  storageHint?: string;
}>();

const emit = defineEmits<{
  (e: 'quick-save-all'): void;
  (e: 'quick-save-flash'): void;
  (e: 'quick-load-latest'): void;
  (e: 'cold-reload'): void;
  (e: 'create-slot', name: string): void;
  (e: 'load-slot', slotId: string): void;
  (e: 'overwrite-slot', slotId: string): void;
  (e: 'export-slot', slotId: string): void;
  (e: 'delete-slot', slotId: string): void;
  (e: 'import-slot', file: File): void;
  (e: 'factory-reset'): void;
  (e: 'update:autoSaveEnabled', value: boolean): void;
  (e: 'update:autoLoadState', value: boolean): void;
}>();

const newSlotName = ref('');
const importInputRef = ref<HTMLInputElement | null>(null);

const hasAnySave = computed(() => props.slots.length > 0);

function badgeLabel(slot: SaveSlotSummary): string {
  if (slot.kind === 'auto') return slot.hasState ? '自动存档' : '自动闪存';
  return slot.hasState ? '即时存档' : '仅闪存';
}

function badgeClass(slot: SaveSlotSummary): string {
  if (slot.kind === 'auto') return 'badge-auto';
  return slot.hasState ? 'badge-state' : 'badge-flash';
}

function formatTime(ts: number): string {
  const d = new Date(ts);
  const pad = (n: number) => String(n).padStart(2, '0');
  const now = new Date();
  const sameDay =
    d.getFullYear() === now.getFullYear() &&
    d.getMonth() === now.getMonth() &&
    d.getDate() === now.getDate();
  if (sameDay) {
    return `今天 ${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
  }
  return `${pad(d.getMonth() + 1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}`;
}

function handleCreateSlot() {
  const raw = newSlotName.value.trim();
  const now = new Date();
  const pad = (n: number) => String(n).padStart(2, '0');
  const name = raw || `存档 ${pad(now.getMonth() + 1)}-${pad(now.getDate())} ${pad(now.getHours())}:${pad(now.getMinutes())}`;
  emit('create-slot', name);
  newSlotName.value = '';
}

function confirmOverwrite(slot: SaveSlotSummary) {
  if (slot.kind !== 'auto' && !confirm(`确定用当前进度覆盖槽位「${slot.name}」吗？`)) {
    return;
  }
  emit('overwrite-slot', slot.id);
}

function confirmDelete(slot: SaveSlotSummary) {
  if (!confirm(`确定删除存档「${slot.name}」吗？此操作无法撤销。`)) {
    return;
  }
  emit('delete-slot', slot.id);
}

function confirmFactoryReset() {
  if (!confirm(`确定将「${props.currentRomName}」恢复为出厂原始 ROM 吗？\n（将清除当前运行状态与自动存档，已手动建立的其他存档槽位会保留）`)) {
    return;
  }
  emit('factory-reset');
}

function triggerImport() {
  importInputRef.value?.click();
}

function handleImportFile(event: Event) {
  const input = event.target as HTMLInputElement;
  const file = input.files?.[0];
  if (file) {
    emit('import-slot', file);
  }
  input.value = '';
}
</script>

<style scoped lang="less">
.save-manager {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.save-tip {
  font-size: 11.5px;
  line-height: 1.5;
  color: var(--ink-secondary, #535865);

  code {
    font-family: var(--font-mono, monospace);
    font-size: 11px;
    background: var(--bg-subtle, #efede6);
    padding: 1px 4px;
    border-radius: 3px;
    color: var(--ink-primary, #181a1f);
  }
}

.quick-grid {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 6px;
}

.quick-btn {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 1px;
  padding: 7px 9px;
  border-radius: 6px;
  border: 1px solid var(--border-hairline, #dfdcd3);
  background: var(--bg-sidebar, #f7f6f2);
  color: var(--ink-primary, #181a1f);
  cursor: pointer;
  transition: background-color 0.15s ease, border-color 0.15s ease, transform 0.1s ease;

  &:hover:not(:disabled) {
    background: var(--accent-soft, #e8effa);
    border-color: #b7cceb;
    color: var(--accent, #1b468c);
  }

  &.primary {
    background: var(--accent, #1b468c);
    border-color: var(--accent, #1b468c);
    color: #fff;

    .btn-sub {
      color: rgba(255, 255, 255, 0.78);
    }

    &:hover:not(:disabled) {
      background: var(--accent-hover, #14366e);
      border-color: var(--accent-hover, #14366e);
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

.btn-title {
  font-size: 12px;
  font-weight: 600;
  line-height: 1.3;
}

.btn-sub {
  font-size: 10.5px;
  font-family: var(--font-mono, monospace);
  color: var(--ink-muted, #7c818e);
  line-height: 1.2;
}

.auto-options {
  display: flex;
  flex-direction: column;
  gap: 5px;
  padding: 8px 9px;
  border-radius: 6px;
  background: var(--bg-sidebar, #f7f6f2);
  border: 1px solid var(--border-hairline, #dfdcd3);
}

.option-row {
  display: flex;
  align-items: center;
  gap: 7px;
  font-size: 11.5px;
  color: var(--ink-secondary, #535865);
  cursor: pointer;
  line-height: 1.35;

  input {
    accent-color: var(--accent, #1b468c);
    margin: 0;
    flex-shrink: 0;
  }
}

.status-banner {
  padding: 7px 9px;
  border-radius: 6px;
  font-size: 11.5px;
  line-height: 1.4;
  word-break: break-word;

  &.info {
    background: var(--accent-soft, #e8effa);
    color: var(--accent, #1b468c);
  }

  &.success {
    background: #edf7f1;
    color: var(--success, #1f7a4c);
  }

  &.error {
    background: #fdecec;
    color: var(--danger, #c0392b);
  }
}

.slot-create-section {
  display: flex;
  flex-direction: column;
  gap: 6px;
  padding-top: 6px;
  border-top: 1px solid var(--border-hairline, #dfdcd3);
}

.section-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
}

.section-title {
  font-size: 12px;
  font-weight: 600;
  color: var(--ink-primary, #181a1f);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.section-count {
  font-size: 11px;
  font-family: var(--font-mono, monospace);
  color: var(--ink-muted, #7c818e);
  flex-shrink: 0;
}

.slot-create-row {
  display: flex;
  gap: 6px;
}

.slot-input {
  flex: 1;
  min-width: 0;
  height: 32px;
  padding: 0 8px;
  font-size: 12px;
  color: var(--ink-primary, #181a1f);
  background: var(--bg-surface, #fff);
  border: 1px solid var(--border-strong, #c8c4b8);
  border-radius: 6px;

  &:focus {
    outline: none;
    border-color: var(--accent, #1b468c);
  }
}

.slot-create-btn {
  height: 32px;
  padding: 0 10px;
  border: none;
  border-radius: 6px;
  background: var(--success, #1f7a4c);
  color: #fff;
  font-size: 12px;
  font-weight: 600;
  cursor: pointer;
  flex-shrink: 0;

  &:hover:not(:disabled) {
    background: #17623c;
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.slot-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
  max-height: 260px;
  overflow-y: auto;
}

.slot-card {
  padding: 8px 9px;
  border-radius: 6px;
  background: var(--bg-sidebar, #f7f6f2);
  border: 1px solid var(--border-hairline, #dfdcd3);
  display: flex;
  flex-direction: column;
  gap: 5px;

  &.is-auto {
    background: #f3f7fd;
    border-color: #cdddf5;
  }
}

.slot-card-top {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
}

.slot-name-wrap {
  display: flex;
  align-items: center;
  gap: 5px;
  min-width: 0;
}

.slot-name {
  font-size: 12px;
  font-weight: 600;
  color: var(--ink-primary, #181a1f);
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.slot-badge {
  font-size: 10px;
  padding: 1px 5px;
  border-radius: 4px;
  font-weight: 600;
  flex-shrink: 0;

  &.badge-auto {
    background: #dbe8fb;
    color: var(--accent, #1b468c);
  }

  &.badge-state {
    background: #dff3e8;
    color: var(--success, #1f7a4c);
  }

  &.badge-flash {
    background: #f5ebd6;
    color: #8a6116;
  }
}

.slot-size {
  font-size: 11px;
  font-family: var(--font-mono, monospace);
  color: var(--ink-muted, #7c818e);
  flex-shrink: 0;
}

.slot-meta {
  display: flex;
  align-items: center;
  gap: 5px;
  font-size: 11px;
  color: var(--ink-muted, #7c818e);
}

.slot-actions {
  display: flex;
  gap: 4px;
  flex-wrap: wrap;
}

.mini-action {
  padding: 3px 7px;
  font-size: 11px;
  font-weight: 500;
  border-radius: 4px;
  border: 1px solid var(--border-hairline, #dfdcd3);
  background: var(--bg-surface, #fff);
  color: var(--ink-primary, #181a1f);
  cursor: pointer;

  &:hover:not(:disabled) {
    background: var(--bg-subtle, #efede6);
  }

  &.primary {
    background: var(--accent-soft, #e8effa);
    border-color: #b7cceb;
    color: var(--accent, #1b468c);
    font-weight: 600;

    &:hover:not(:disabled) {
      background: var(--accent, #1b468c);
      border-color: var(--accent, #1b468c);
      color: #fff;
    }
  }

  &.danger {
    color: var(--danger, #c0392b);

    &:hover:not(:disabled) {
      background: #fdecec;
      border-color: #f0b8b2;
    }
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.empty-slots {
  padding: 12px 10px;
  border-radius: 6px;
  border: 1px dashed var(--border-strong, #c8c4b8);
  background: var(--bg-sidebar, #f7f6f2);
  font-size: 11.5px;
  color: var(--ink-muted, #7c818e);
  text-align: center;
  line-height: 1.45;
}

.footer-actions {
  display: flex;
  gap: 6px;
  padding-top: 4px;
  border-top: 1px solid var(--border-hairline, #dfdcd3);
}

.footer-btn {
  flex: 1;
  height: 30px;
  padding: 0 8px;
  font-size: 11.5px;
  font-weight: 500;
  border-radius: 6px;
  border: 1px solid var(--border-hairline, #dfdcd3);
  background: var(--bg-sidebar, #f7f6f2);
  color: var(--ink-secondary, #535865);
  cursor: pointer;

  &:hover:not(:disabled) {
    background: var(--bg-subtle, #efede6);
    color: var(--ink-primary, #181a1f);
  }

  &.danger {
    color: var(--danger, #c0392b);

    &:hover:not(:disabled) {
      background: #fdecec;
      border-color: #f0b8b2;
    }
  }

  &:disabled {
    opacity: 0.45;
    cursor: not-allowed;
  }
}

.storage-summary {
  font-size: 11px;
  color: var(--ink-muted, #7c818e);
  font-family: var(--font-mono, monospace);
  text-align: center;
}
</style>
