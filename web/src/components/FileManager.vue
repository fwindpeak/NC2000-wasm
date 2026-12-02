<template>
    <div class="file-manager">
        <!-- 受管工作区切换（隐藏 /dev /home /proc /tmp /resource 等系统目录） -->
        <div class="workspace-tabs">
            <button
                v-for="ws in WORKSPACES"
                :key="ws.root"
                type="button"
                class="ws-tab"
                :class="{ active: activeRoot === ws.root }"
                @click="switchWorkspace(ws.root)"
            >
                <span>{{ ws.label }}</span>
                <span v-if="ws.persistent" class="ws-dot" title="已持久化到 IndexedDB"></span>
            </button>
        </div>

        <div class="workspace-hint">
            <span class="ws-badge" :class="currentWorkspace.persistent ? 'persistent' : 'readonly'">
                {{ currentWorkspace.persistent ? 'IndexedDB 持久化' : '仅查看/下载' }}
            </span>
            <span class="ws-desc">{{ currentWorkspace.description }}</span>
        </div>

        <!-- 路径导航（限定在当前工作区内） -->
        <div class="path-navigator">
            <button @click="navigateTo(activeRoot)" class="path-item home">{{ currentWorkspace.rootLabel }}</button>
            <template v-for="(segment, index) in relativePathSegments" :key="index">
                <span class="path-separator">/</span>
                <button
                    @click="navigateTo(buildRelativePath(relativePathSegments, index + 1))"
                    class="path-item"
                >
                    {{ segment }}
                </button>
            </template>
        </div>

        <!-- 工具栏 -->
        <div class="toolbar">
            <button @click="refreshCurrentDirectory" class="toolbar-button" title="刷新">
                🔄 刷新
            </button>
            <template v-if="currentWorkspace.editable">
                <button @click="createNewDirectory" class="toolbar-button" title="新建目录">
                    📁 新建目录
                </button>
                <button @click="triggerFileUpload" class="toolbar-button primary" title="上传文件（自动存入 IndexedDB）">
                    📤 上传文件
                </button>
            </template>
            <input
                type="file"
                ref="fileInput"
                style="display: none;"
                multiple
                accept="*/*"
                @change="handleFileUpload"
            >
        </div>

        <!-- 文件列表 -->
        <div class="file-list-container">
            <table class="file-list">
                <thead>
                    <tr>
                        <th>名称</th>
                        <th>大小</th>
                        <th>操作</th>
                    </tr>
                </thead>
                <tbody>
                    <!-- 返回上一级目录（不超过当前工作区根） -->
                    <tr v-if="currentPath !== activeRoot">
                        <td colspan="3">
                            <button @click="navigateUp" class="nav-item">
                                📁 ..
                            </button>
                        </td>
                    </tr>

                    <!-- 目录列表 -->
                    <tr v-for="dir in directories" :key="dir.path" class="dir-item">
                        <td>
                            <button @click="navigateTo(dir.path)" class="nav-item">
                                📁 {{ dir.name }}
                            </button>
                        </td>
                        <td>-</td>
                        <td>
                            <template v-if="currentWorkspace.editable">
                                <button @click="renameItem(dir)" class="action-button" title="重命名">
                                    重命名
                                </button>
                                <button @click="deleteDirectory(dir.path)" class="action-button delete" title="删除">
                                    删除
                                </button>
                            </template>
                            <span v-else class="muted-cell">-</span>
                        </td>
                    </tr>

                    <!-- 文件列表 -->
                    <tr v-for="file in files" :key="file.path" class="file-item">
                        <td class="file-name-cell" :title="file.name">{{ file.name }}</td>
                        <td class="file-size-cell">{{ formatFileSize(file.size || 0) }}</td>
                        <td>
                            <button
                                v-if="sendCommand && currentWorkspace.editable"
                                @click="putFileToWqx(file)"
                                class="action-button primary-action"
                                title="发送到文曲星当前目录 (put)"
                            >
                                传到文曲星
                            </button>
                            <button @click="downloadFile(file)" class="action-button" title="下载到本地">
                                下载
                            </button>
                            <template v-if="currentWorkspace.editable">
                                <button @click="renameItem(file)" class="action-button" title="重命名">
                                    重命名
                                </button>
                                <button @click="moveItem(file)" class="action-button" title="移动">
                                    移动
                                </button>
                                <button @click="deleteFile(file.path)" class="action-button delete" title="删除">
                                    删除
                                </button>
                            </template>
                        </td>
                    </tr>
                </tbody>
            </table>

            <div v-if="directories.length === 0 && files.length === 0" class="empty-message">
                {{ currentWorkspace.emptyHint }}
            </div>
        </div>

        <!-- 状态信息 -->
        <div class="status-text" v-if="statusMessage">{{ statusMessage }}</div>

        <!-- 重命名对话框 -->
        <div v-if="showRenameDialog" class="modal-overlay" @click="closeRenameDialog">
            <div class="modal-content" @click.stop>
                <h4>重命名 {{ renamingItem?.name }}</h4>
                <input
                    v-model="newName"
                    type="text"
                    class="rename-input"
                    @keyup.enter="confirmRename"
                    ref="renameInput"
                >
                <div class="modal-buttons">
                    <button @click="closeRenameDialog" class="modal-button secondary">取消</button>
                    <button @click="confirmRename" class="modal-button primary">确认</button>
                </div>
            </div>
        </div>

        <!-- 新建目录对话框 -->
        <div v-if="showCreateDirDialog" class="modal-overlay" @click="closeCreateDirDialog">
            <div class="modal-content" @click.stop>
                <h4>新建目录</h4>
                <input
                    v-model="newDirName"
                    type="text"
                    class="rename-input"
                    @keyup.enter="confirmCreateDir"
                    ref="newDirInput"
                    placeholder="输入目录名称"
                >
                <div class="modal-buttons">
                    <button @click="closeCreateDirDialog" class="modal-button secondary">取消</button>
                    <button @click="confirmCreateDir" class="modal-button primary">确认</button>
                </div>
            </div>
        </div>

        <!-- 移动对话框（仅限受管持久化目录 /files 与 /transfer） -->
        <div v-if="showMoveDialog" class="modal-overlay" @click="closeMoveDialog">
            <div class="modal-content move-modal" @click.stop>
                <h4>移动 {{ movingItem?.name }}</h4>
                <div class="move-dialog-content">
                    <div class="move-root-switcher">
                        <button
                            type="button"
                            class="ws-tab"
                            :class="{ active: movePath.startsWith('/files') }"
                            @click="navigateMoveTo('/files')"
                        >
                            我的文件 (/files)
                        </button>
                        <button
                            type="button"
                            class="ws-tab"
                            :class="{ active: movePath.startsWith('/transfer') }"
                            @click="navigateMoveTo('/transfer')"
                        >
                            传输中转 (/transfer)
                        </button>
                    </div>

                    <div class="path-navigator">
                        <button @click="navigateMoveTo(moveRoot)" class="path-item home">{{ moveRoot }}</button>
                        <template v-for="(segment, index) in moveRelativeSegments" :key="index">
                            <span class="path-separator">/</span>
                            <button
                                @click="navigateMoveTo(buildMoveRelativePath(moveRelativeSegments, index + 1))"
                                class="path-item"
                            >
                                {{ segment }}
                            </button>
                        </template>
                    </div>

                    <div class="move-directories">
                        <button v-if="movePath !== moveRoot" @click="navigateMoveUp" class="nav-item">
                            📁 ..
                        </button>

                        <button
                            v-for="dir in moveDirectories"
                            :key="dir.path"
                            @click="navigateMoveTo(dir.path)"
                            class="nav-item"
                        >
                            📁 {{ dir.name }}
                        </button>

                        <div v-if="moveDirectories.length === 0 && movePath === moveRoot" class="empty-sub">
                            无子目录，可直接移动到当前目录
                        </div>
                    </div>

                    <div class="modal-buttons">
                        <button @click="closeMoveDialog" class="modal-button secondary">取消</button>
                        <button @click="confirmMove" class="modal-button primary">移动到此处</button>
                    </div>
                </div>
            </div>
        </div>
    </div>
</template>

<script setup lang="ts">
import { ref, computed, nextTick, watch } from 'vue';
import {
    cloneBytes,
    deleteVfsPathPrefix,
    isPersistentVfsPath,
    putVfsRecord,
    syncVfsSubtreeToDb,
} from '@/utils/storageDb';

interface FileSystemItem {
    path: string;
    name: string;
    size?: number;
    isDirectory?: boolean;
}

interface WorkspaceSpec {
    root: '/files' | '/transfer' | '/roms';
    label: string;
    rootLabel: string;
    persistent: boolean;
    editable: boolean;
    description: string;
    emptyHint: string;
}

const WORKSPACES: WorkspaceSpec[] = [
    {
        root: '/files',
        label: '我的文件',
        rootLabel: '/files',
        persistent: true,
        editable: true,
        description: '上传的程序与文档自动保存，刷新页面不丢失',
        emptyHint: '暂无文件，点击上方「上传文件」保存常用 .lav / .bas / .bin',
    },
    {
        root: '/transfer',
        label: '传输中转',
        rootLabel: '/transfer',
        persistent: true,
        editable: true,
        description: 'put / get 中转文件自动持久化保存',
        emptyHint: '暂无中转文件，使用「文曲星文件传输」后会出现在此处',
    },
    {
        root: '/roms',
        label: 'ROM 镜像',
        rootLabel: '/roms',
        persistent: false,
        editable: false,
        description: '当前已载入的 .nor / .nand / .state，支持下载给桌面版使用',
        emptyHint: '尚未加载 ROM 文件',
    },
];

const props = defineProps<{
    wasmInstance: any;
    sendCommand?: (cmd: string) => boolean;
}>();

const emit = defineEmits<{
    (e: 'storage-changed'): void;
}>();

const activeRoot = ref<WorkspaceSpec['root']>('/files');
const currentPath = ref<string>('/files');
const files = ref<FileSystemItem[]>([]);
const directories = ref<FileSystemItem[]>([]);
const statusMessage = ref('');

// 对话框状态
const showRenameDialog = ref(false);
const showCreateDirDialog = ref(false);
const showMoveDialog = ref(false);
const renamingItem = ref<FileSystemItem | null>(null);
const movingItem = ref<FileSystemItem | null>(null);
const newName = ref('');
const newDirName = ref('');

// 移动对话框相关
const movePath = ref('/files');
const moveDirectories = ref<FileSystemItem[]>([]);

// 引用
const fileInput = ref<HTMLInputElement | null>(null);
const renameInput = ref<HTMLInputElement | null>(null);
const newDirInput = ref<HTMLInputElement | null>(null);

const currentWorkspace = computed<WorkspaceSpec>(() => {
    return WORKSPACES.find((w) => w.root === activeRoot.value) || WORKSPACES[0]!;
});

const relativePathSegments = computed(() => {
    const root = activeRoot.value;
    if (currentPath.value === root) return [];
    const sub = currentPath.value.startsWith(`${root}/`)
        ? currentPath.value.slice(root.length + 1)
        : '';
    return sub.split('/').filter(Boolean);
});

const moveRoot = computed(() => (movePath.value.startsWith('/transfer') ? '/transfer' : '/files'));

const moveRelativeSegments = computed(() => {
    const root = moveRoot.value;
    if (movePath.value === root) return [];
    const sub = movePath.value.startsWith(`${root}/`)
        ? movePath.value.slice(root.length + 1)
        : '';
    return sub.split('/').filter(Boolean);
});

function buildRelativePath(segments: string[], length: number): string {
    if (length === 0) return activeRoot.value;
    return `${activeRoot.value}/${segments.slice(0, length).join('/')}`;
}

function buildMoveRelativePath(segments: string[], length: number): string {
    if (length === 0) return moveRoot.value;
    return `${moveRoot.value}/${segments.slice(0, length).join('/')}`;
}

function isAllowedPath(path: string): boolean {
    return WORKSPACES.some((ws) => path === ws.root || path.startsWith(`${ws.root}/`));
}

function ensureManagedRoots(FS: any) {
    try {
        FS.mkdirTree('/files');
        FS.mkdirTree('/transfer');
        FS.mkdirTree('/roms');
    } catch {
        // ignore
    }
}

function switchWorkspace(root: WorkspaceSpec['root']) {
    activeRoot.value = root;
    currentPath.value = root;
    loadCurrentDirectory();
}

function showTransientStatus(msg: string, durationMs = 3000) {
    statusMessage.value = msg;
    if (durationMs > 0) {
        setTimeout(() => {
            if (statusMessage.value === msg) {
                statusMessage.value = '';
            }
        }, durationMs);
    }
}

// 递归删除目录（Emscripten FS.rmdir 不支持 recursive 选项）
function removeDirRecursive(FS: any, dirPath: string) {
    const entries: string[] = FS.readdir(dirPath);
    for (const entry of entries) {
        if (entry === '.' || entry === '..') continue;
        const childPath = `${dirPath}/${entry}`;
        const stat = FS.stat(childPath);
        if (FS.isDir(stat.mode)) {
            removeDirRecursive(FS, childPath);
        } else {
            FS.unlink(childPath);
        }
    }
    FS.rmdir(dirPath);
}

// 加载当前目录内容
function loadCurrentDirectory() {
    if (!props.wasmInstance) {
        statusMessage.value = 'WASM 实例未初始化，无法访问文件系统';
        return;
    }

    const FS = props.wasmInstance.FS;
    ensureManagedRoots(FS);

    if (!isAllowedPath(currentPath.value)) {
        currentPath.value = activeRoot.value;
    }

    files.value = [];
    directories.value = [];

    try {
        try {
            const stat = FS.stat(currentPath.value);
            if (!FS.isDir(stat.mode)) {
                currentPath.value = activeRoot.value;
            }
        } catch {
            // 目录不存在时回到当前工作区根
            currentPath.value = activeRoot.value;
        }

        const entries: string[] = FS.readdir(currentPath.value);
        for (const entry of entries) {
            if (entry === '.' || entry === '..') continue;
            const fullPath = `${currentPath.value}/${entry}`;
            try {
                const stat = FS.stat(fullPath);
                if (FS.isFile(stat.mode)) {
                    files.value.push({
                        path: fullPath,
                        name: entry,
                        size: stat.size,
                        isDirectory: false,
                    });
                } else if (FS.isDir(stat.mode)) {
                    directories.value.push({
                        path: fullPath,
                        name: entry,
                        isDirectory: true,
                    });
                }
            } catch (e) {
                if ((e as any).errno !== 63 && (e as any).errno !== 44) {
                    console.warn(`无法访问 ${fullPath}:`, e);
                }
            }
        }

        directories.value.sort((a, b) => a.name.localeCompare(b.name));
        files.value.sort((a, b) => a.name.localeCompare(b.name));
    } catch (e) {
        console.error('加载目录内容时出错:', e);
        statusMessage.value = `加载目录失败: ${(e as Error).message}`;
    }
}

function refreshCurrentDirectory() {
    loadCurrentDirectory();
}

function navigateTo(path: string) {
    if (!isAllowedPath(path)) {
        showTransientStatus('仅允许访问用户文件与 ROM 目录');
        return;
    }
    currentPath.value = path;
    loadCurrentDirectory();
}

function navigateUp() {
    if (currentPath.value === activeRoot.value) return;
    const parentPath = currentPath.value.split('/').slice(0, -1).join('/') || activeRoot.value;
    navigateTo(isAllowedPath(parentPath) ? parentPath : activeRoot.value);
}

function formatFileSize(bytes: number): string {
    if (bytes === 0) return '0 B';
    const k = 1024;
    const sizes = ['B', 'KB', 'MB', 'GB'];
    const i = Math.min(sizes.length - 1, Math.floor(Math.log(bytes) / Math.log(k)));
    return parseFloat((bytes / Math.pow(k, i)).toFixed(1)) + ' ' + sizes[i];
}

// 下载文件到本地
function downloadFile(file: FileSystemItem) {
    if (!props.wasmInstance) {
        showTransientStatus('WASM 实例未初始化，请稍后再试');
        return;
    }

    try {
        const FS = props.wasmInstance.FS;
        const data = cloneBytes(FS.readFile(file.path) as Uint8Array);
        const blob = new Blob([data.buffer as ArrayBuffer], { type: 'application/octet-stream' });
        const url = URL.createObjectURL(blob);

        const a = document.createElement('a');
        a.href = url;
        a.download = file.name;
        document.body.appendChild(a);
        a.click();

        setTimeout(() => {
            document.body.removeChild(a);
            URL.revokeObjectURL(url);
        }, 120);

        showTransientStatus(`已下载文件: ${file.name}`);
    } catch (e) {
        console.error('下载文件时出错:', e);
        statusMessage.value = `下载文件失败: ${(e as Error).message}`;
    }
}

function triggerFileUpload() {
    fileInput.value?.click();
}

async function handleFileUpload(event: Event) {
    const target = event.target as HTMLInputElement;
    if (target.files && target.files.length > 0) {
        await uploadFilesToCurrentDirectory(target.files);
        target.value = '';
    }
}

async function uploadFilesToCurrentDirectory(filesToUpload: FileList) {
    if (!props.wasmInstance || !currentWorkspace.value.editable) {
        showTransientStatus('当前目录不可写入');
        return;
    }

    const FS = props.wasmInstance.FS;
    let uploadedCount = 0;
    let failedCount = 0;

    statusMessage.value = '正在写入并持久化到 IndexedDB...';

    for (let i = 0; i < filesToUpload.length; i++) {
        const file = filesToUpload[i] as File;
        try {
            const arrayBuffer = await file.arrayBuffer();
            const uint8Array = new Uint8Array(arrayBuffer);
            const targetPath = `${currentPath.value}/${file.name}`;

            FS.writeFile(targetPath, uint8Array);
            if (isPersistentVfsPath(targetPath)) {
                await putVfsRecord({
                    path: targetPath,
                    isDir: false,
                    data: uint8Array,
                    updatedAt: Date.now(),
                });
            }
            uploadedCount++;
            statusMessage.value = `上传进度: ${uploadedCount}/${filesToUpload.length}`;
        } catch (error) {
            console.error(`上传文件 ${file.name} 失败:`, error);
            failedCount++;
        }
    }

    loadCurrentDirectory();
    emit('storage-changed');

    if (failedCount === 0) {
        showTransientStatus(`已上传并保存 ${uploadedCount} 个文件到 IndexedDB`);
    } else {
        showTransientStatus(`上传完成: ${uploadedCount} 成功, ${failedCount} 失败`, 4000);
    }
}

// 重命名
function renameItem(item: FileSystemItem) {
    if (!currentWorkspace.value.editable) return;
    renamingItem.value = item;
    newName.value = item.name;
    showRenameDialog.value = true;
    nextTick(() => {
        renameInput.value?.select();
        renameInput.value?.focus();
    });
}

function closeRenameDialog() {
    showRenameDialog.value = false;
    renamingItem.value = null;
    newName.value = '';
}

async function confirmRename() {
    const trimmed = newName.value.trim();
    if (!renamingItem.value || !trimmed) {
        statusMessage.value = '名称不能为空';
        return;
    }
    if (trimmed.includes('/')) {
        statusMessage.value = '名称不能包含斜杠 /';
        return;
    }
    if (!props.wasmInstance) {
        closeRenameDialog();
        return;
    }

    try {
        const FS = props.wasmInstance.FS;
        const oldPath = renamingItem.value.path;
        const parentPath = oldPath.substring(0, oldPath.lastIndexOf('/'));
        const newPath = `${parentPath}/${trimmed}`;

        try {
            FS.stat(newPath);
            statusMessage.value = '该名称已存在';
            return;
        } catch {
            // ok
        }

        FS.rename(oldPath, newPath);
        if (isPersistentVfsPath(oldPath)) {
            await deleteVfsPathPrefix(oldPath);
        }
        if (isPersistentVfsPath(newPath)) {
            await syncVfsSubtreeToDb(FS, newPath);
        }

        closeRenameDialog();
        loadCurrentDirectory();
        emit('storage-changed');
        showTransientStatus(`已重命名为: ${trimmed}`);
    } catch (e) {
        console.error('重命名失败:', e);
        statusMessage.value = `重命名失败: ${(e as Error).message}`;
    }
}

// 删除文件
async function deleteFile(filePath: string) {
    if (!currentWorkspace.value.editable) return;
    if (!confirm('确定要删除这个文件吗？此操作无法撤销。')) {
        return;
    }
    if (!props.wasmInstance) return;

    try {
        const FS = props.wasmInstance.FS;
        FS.unlink(filePath);
        if (isPersistentVfsPath(filePath)) {
            await deleteVfsPathPrefix(filePath);
        }
        loadCurrentDirectory();
        emit('storage-changed');
        showTransientStatus('文件已删除');
    } catch (e) {
        console.error('删除文件失败:', e);
        statusMessage.value = `删除文件失败: ${(e as Error).message}`;
    }
}

// 删除目录
async function deleteDirectory(dirPath: string) {
    if (!currentWorkspace.value.editable) return;
    if (!confirm('确定要删除这个目录吗？此操作无法撤销。')) {
        return;
    }
    if (!props.wasmInstance) return;

    try {
        const FS = props.wasmInstance.FS;
        const entries: string[] = FS.readdir(dirPath);
        if (entries.length > 2) {
            if (!confirm('目录不为空，确定要递归删除所有内容吗？')) {
                return;
            }
            removeDirRecursive(FS, dirPath);
        } else {
            FS.rmdir(dirPath);
        }

        if (isPersistentVfsPath(dirPath)) {
            await deleteVfsPathPrefix(dirPath);
        }
        loadCurrentDirectory();
        emit('storage-changed');
        showTransientStatus('目录已删除');
    } catch (e) {
        console.error('删除目录失败:', e);
        statusMessage.value = `删除目录失败: ${(e as Error).message}`;
    }
}

// 新建目录
function createNewDirectory() {
    if (!currentWorkspace.value.editable) return;
    newDirName.value = '';
    showCreateDirDialog.value = true;
    nextTick(() => {
        newDirInput.value?.focus();
    });
}

function closeCreateDirDialog() {
    showCreateDirDialog.value = false;
    newDirName.value = '';
}

async function confirmCreateDir() {
    const trimmed = newDirName.value.trim();
    if (!trimmed) {
        statusMessage.value = '目录名称不能为空';
        return;
    }
    if (trimmed.includes('/')) {
        statusMessage.value = '目录名称不能包含斜杠 /';
        return;
    }
    if (!props.wasmInstance) {
        closeCreateDirDialog();
        return;
    }

    try {
        const FS = props.wasmInstance.FS;
        const dirPath = `${currentPath.value}/${trimmed}`;

        try {
            FS.stat(dirPath);
            statusMessage.value = '该目录已存在';
            return;
        } catch {
            // ok
        }

        FS.mkdir(dirPath);
        if (isPersistentVfsPath(dirPath)) {
            await putVfsRecord({
                path: dirPath,
                isDir: true,
                updatedAt: Date.now(),
            });
        }

        closeCreateDirDialog();
        loadCurrentDirectory();
        emit('storage-changed');
        showTransientStatus(`已创建目录: ${trimmed}`);
    } catch (e) {
        console.error('创建目录失败:', e);
        statusMessage.value = `创建目录失败: ${(e as Error).message}`;
    }
}

// 移动对话框
function moveItem(item: FileSystemItem) {
    if (!currentWorkspace.value.editable) return;
    movingItem.value = item;
    movePath.value = activeRoot.value === '/transfer' ? '/transfer' : '/files';
    loadMoveDirectories();
    showMoveDialog.value = true;
}

function closeMoveDialog() {
    showMoveDialog.value = false;
    movingItem.value = null;
}

function loadMoveDirectories() {
    if (!props.wasmInstance) return;
    const FS = props.wasmInstance.FS;
    moveDirectories.value = [];

    try {
        const entries: string[] = FS.readdir(movePath.value);
        for (const entry of entries) {
            if (entry === '.' || entry === '..') continue;
            const fullPath = `${movePath.value}/${entry}`;
            try {
                const stat = FS.stat(fullPath);
                if (FS.isDir(stat.mode) && fullPath !== movingItem.value?.path) {
                    moveDirectories.value.push({
                        path: fullPath,
                        name: entry,
                        isDirectory: true,
                    });
                }
            } catch {
                // ignore
            }
        }
        moveDirectories.value.sort((a, b) => a.name.localeCompare(b.name));
    } catch (e) {
        console.error('加载目录列表时出错:', e);
    }
}

function navigateMoveTo(path: string) {
    if (!isPersistentVfsPath(path)) return;
    movePath.value = path;
    loadMoveDirectories();
}

function navigateMoveUp() {
    if (movePath.value === moveRoot.value) return;
    const parentPath = movePath.value.split('/').slice(0, -1).join('/') || moveRoot.value;
    navigateMoveTo(isPersistentVfsPath(parentPath) ? parentPath : moveRoot.value);
}

async function confirmMove() {
    if (!movingItem.value || !props.wasmInstance) {
        closeMoveDialog();
        return;
    }

    try {
        const FS = props.wasmInstance.FS;
        const oldPath = movingItem.value.path;
        const newPath = `${movePath.value}/${movingItem.value.name}`;

        if (oldPath === newPath) {
            closeMoveDialog();
            return;
        }

        try {
            FS.stat(newPath);
            statusMessage.value = '目标位置已存在同名项目';
            return;
        } catch {
            // ok
        }

        FS.rename(oldPath, newPath);
        if (isPersistentVfsPath(oldPath)) {
            await deleteVfsPathPrefix(oldPath);
        }
        if (isPersistentVfsPath(newPath)) {
            await syncVfsSubtreeToDb(FS, newPath);
        }

        closeMoveDialog();
        loadCurrentDirectory();
        emit('storage-changed');
        showTransientStatus(`已移动到: ${movePath.value}`);
    } catch (e) {
        console.error('移动失败:', e);
        statusMessage.value = `移动失败: ${(e as Error).message}`;
    }
}

// 将 VFS 中的文件通过 put 发送到文曲星当前目录
function putFileToWqx(file: FileSystemItem) {
    if (!props.sendCommand) return;
    if (/\s/.test(file.path)) {
        statusMessage.value = '路径包含空格，无法通过 put 命令发送，请先重命名';
        return;
    }
    const ok = props.sendCommand(`put ${file.path} ${file.name}`);
    showTransientStatus(
        ok ? `已发送指令: put ${file.path} ${file.name}` : '模拟器尚未就绪，发送失败'
    );
}

watch(
    () => props.wasmInstance,
    (instance) => {
        if (instance) {
            loadCurrentDirectory();
        }
    },
    { immediate: true }
);

defineExpose({
    refreshCurrentDirectory,
});
</script>

<style scoped lang="less">
.file-manager {
    max-width: 100%;
    margin: 0;
    padding: 0;
}

.workspace-tabs,
.move-root-switcher {
    display: flex;
    gap: 5px;
    margin-bottom: 8px;
}

.ws-tab {
    flex: 1;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    gap: 5px;
    padding: 6px 6px;
    font-size: 11.5px;
    font-weight: 500;
    border-radius: 6px;
    border: 1px solid var(--border-hairline, #dfdcd3);
    background-color: var(--bg-sidebar, #f7f6f2);
    color: var(--ink-secondary, #535865);
    cursor: pointer;
    transition: all 0.15s ease;

    &:hover:not(.active) {
        background-color: var(--bg-subtle, #efede6);
        color: var(--ink-primary, #181a1f);
    }

    &.active {
        background-color: var(--accent, #1b468c);
        border-color: var(--accent, #1b468c);
        color: #fff;
        font-weight: 600;

        .ws-dot {
            background-color: #7ee2b8;
        }
    }
}

.ws-dot {
    width: 6px;
    height: 6px;
    border-radius: 50%;
    background-color: var(--success, #1f7a4c);
    flex-shrink: 0;
}

.workspace-hint {
    display: flex;
    align-items: center;
    gap: 6px;
    margin-bottom: 8px;
    font-size: 11px;
    color: var(--ink-muted, #7c818e);
    line-height: 1.35;
}

.ws-badge {
    padding: 1px 6px;
    border-radius: 4px;
    font-size: 10px;
    font-weight: 600;
    flex-shrink: 0;

    &.persistent {
        background-color: #edf7f1;
        color: var(--success, #1f7a4c);
    }

    &.readonly {
        background-color: var(--bg-subtle, #efede6);
        color: var(--ink-secondary, #535865);
    }
}

.ws-desc {
    overflow: hidden;
    text-overflow: ellipsis;
}

.path-navigator {
    display: flex;
    align-items: center;
    margin-bottom: 8px;
    padding: 5px 8px;
    background-color: var(--bg-sidebar, #f7f6f2);
    border: 1px solid var(--border-hairline, #dfdcd3);
    border-radius: 6px;
    flex-wrap: wrap;
}

.path-item {
    background: none;
    border: none;
    color: var(--ink-primary, #181a1f);
    cursor: pointer;
    padding: 2px 5px;
    border-radius: 4px;
    font-size: 11.5px;
    font-family: var(--font-mono, monospace);
    transition: background-color 0.15s ease;

    &:hover {
        background-color: var(--accent-soft, #e8effa);
        color: var(--accent, #1b468c);
    }

    &.home {
        font-weight: 700;
    }
}

.path-separator {
    color: var(--ink-muted, #7c818e);
    margin: 0 2px;
}

.toolbar {
    display: flex;
    gap: 6px;
    margin-bottom: 8px;
    flex-wrap: wrap;
}

.toolbar-button {
    flex: 1;
    min-width: 78px;
    padding: 6px 8px;
    background-color: var(--bg-sidebar, #f7f6f2);
    border: 1px solid var(--border-hairline, #dfdcd3);
    border-radius: 6px;
    color: var(--ink-primary, #181a1f);
    cursor: pointer;
    font-size: 11.5px;
    font-weight: 500;
    transition: background-color 0.15s ease, border-color 0.15s ease;

    &:hover {
        background-color: var(--bg-subtle, #efede6);
    }

    &.primary {
        background-color: var(--accent, #1b468c);
        color: #fff;
        border-color: var(--accent, #1b468c);

        &:hover {
            background-color: var(--accent-hover, #14366e);
        }
    }
}

.file-list-container {
    background-color: #fff;
    border: 1px solid var(--border-hairline, #dfdcd3);
    border-radius: 6px;
    overflow: auto;
    margin-bottom: 8px;
    max-height: 290px;
}

.file-list {
    width: 100%;
    border-collapse: collapse;
    font-size: 11.5px;
}

.file-list th,
.file-list td {
    padding: 6px 7px;
    text-align: left;
    border-bottom: 1px solid var(--border-hairline, #dfdcd3);
    vertical-align: middle;
}

.file-list th {
    background-color: var(--bg-sidebar, #f7f6f2);
    font-weight: 600;
    color: var(--ink-secondary, #535865);
    position: sticky;
    top: 0;
    z-index: 1;
}

.file-list tr:hover {
    background-color: #faf9f6;
}

.file-name-cell {
    max-width: 115px;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
}

.file-size-cell {
    white-space: nowrap;
    font-family: var(--font-mono, monospace);
    color: var(--ink-muted, #7c818e);
    font-size: 11px;
}

.muted-cell {
    color: var(--ink-muted, #7c818e);
}

.nav-item {
    background: none;
    border: none;
    cursor: pointer;
    padding: 2px 4px;
    text-align: left;
    width: 100%;
    font-size: 12px;
    color: var(--ink-primary, #181a1f);
    border-radius: 4px;
    transition: background-color 0.15s ease;

    &:hover {
        background-color: var(--accent-soft, #e8effa);
        color: var(--accent, #1b468c);
    }
}

.action-button {
    padding: 2.5px 6px;
    margin: 2px 3px 2px 0;
    font-size: 11px;
    background-color: var(--bg-sidebar, #f7f6f2);
    border: 1px solid var(--border-hairline, #dfdcd3);
    border-radius: 4px;
    color: var(--ink-primary, #181a1f);
    cursor: pointer;
    transition: background-color 0.15s ease;

    &:hover {
        background-color: var(--bg-subtle, #efede6);
    }

    &.primary-action {
        background-color: var(--accent-soft, #e8effa);
        border-color: #b7cceb;
        color: var(--accent, #1b468c);
        font-weight: 600;
    }

    &.delete {
        background-color: #fdecec;
        color: var(--danger, #c0392b);
        border-color: #f5c2c0;

        &:hover {
            background-color: var(--danger, #c0392b);
            color: #fff;
        }
    }
}

.empty-message,
.empty-sub {
    padding: 16px 12px;
    text-align: center;
    color: var(--ink-muted, #7c818e);
    font-size: 11.5px;
    line-height: 1.45;
}

.status-text {
    padding: 7px 9px;
    background-color: var(--accent-soft, #e8effa);
    border-left: 3px solid var(--accent, #1b468c);
    border-radius: 4px;
    margin-top: 6px;
    font-size: 11.5px;
    color: var(--ink-primary, #181a1f);
}

/* 模态框样式 */
.modal-overlay {
    position: fixed;
    inset: 0;
    background-color: rgba(15, 23, 42, 0.45);
    backdrop-filter: blur(2px);
    display: flex;
    align-items: center;
    justify-content: center;
    z-index: 1200;
}

.modal-content {
    background-color: #fff;
    border-radius: 10px;
    padding: 18px;
    width: 90%;
    max-width: 400px;
    box-shadow: 0 16px 40px rgba(15, 23, 42, 0.22);
}

.move-modal {
    max-width: 460px;
}

.move-dialog-content {
    max-height: 320px;
    overflow-y: auto;
}

.move-directories {
    margin: 10px 0;
    padding: 8px;
    background-color: var(--bg-sidebar, #f7f6f2);
    border-radius: 6px;
    max-height: 180px;
    overflow-y: auto;
}

.modal-content h4 {
    margin-top: 0;
    margin-bottom: 12px;
    color: var(--ink-primary, #181a1f);
    font-size: 14px;
}

.rename-input {
    width: 100%;
    padding: 8px 10px;
    border: 1px solid var(--border-strong, #c8c4b8);
    border-radius: 6px;
    margin-bottom: 14px;
    font-size: 13px;
    box-sizing: border-box;
}

.modal-buttons {
    display: flex;
    justify-content: flex-end;
    gap: 8px;
}

.modal-button {
    padding: 7px 14px;
    border: none;
    border-radius: 6px;
    cursor: pointer;
    font-size: 13px;
    font-weight: 600;
    transition: background-color 0.15s ease;

    &.primary {
        background-color: var(--accent, #1b468c);
        color: #fff;

        &:hover {
            background-color: var(--accent-hover, #14366e);
        }
    }

    &.secondary {
        background-color: var(--bg-subtle, #efede6);
        color: var(--ink-primary, #181a1f);

        &:hover {
            background-color: #e4e1d8;
        }
    }
}
</style>
