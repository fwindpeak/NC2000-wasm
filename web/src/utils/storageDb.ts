/**
 * IndexedDB 持久化存储层：
 * 1. saves      - 模拟器闪存与即时存档（支持按 16KB 块做 NAND 稀疏增量，避免每个槽位重复存 33~66MB）
 * 2. vfsFiles   - 用户可管理的 VFS 目录（/files、/transfer）持久化
 * 3. customRoms - 用户本地上传的自定义 ROM 持久化
 */

export const STORAGE_DB_NAME = 'wqxsim-storage';
export const STORAGE_DB_VERSION = 1;

export const NAND_DIFF_CHUNK_SIZE = 16384; // 16 KB
export const PERSISTENT_VFS_ROOTS = ['/files', '/transfer'] as const;

export interface NandChunkPatch {
  /** 16KB 块索引 */
  index: number;
  /** 修改后的块内容 */
  data: Uint8Array;
}

export type SaveSlotKind = 'auto' | 'manual' | 'flash';

export interface SaveSlotRecord {
  /** 唯一标识：auto:<romKey> 或 slot:<romKey>:<timestamp> */
  id: string;
  /** 对应的 ROM key（如 nc2000 / nc2600c_fc42 / nc1020 / custom_...） */
  romKey: string;
  /** 显示名称 */
  name: string;
  /** 存档类型 */
  kind: SaveSlotKind;
  /** 是否包含 .state 即时内存/CPU 状态（save_all 为 true，仅 save_flash 为 false） */
  hasState: boolean;
  /** 最后保存时间（ms） */
  updatedAt: number;
  /** 实际占用字节数（用于 UI 展示） */
  storedBytes: number;
  /** NOR 闪存完整镜像（512KB / 1MB / TC800 2.4MB） */
  nor: Uint8Array;
  /** NAND0 完整镜像（33KB，仅 NC2000/NC3000 系列） */
  nand0?: Uint8Array;
  /** TC800 Page12 闪存镜像（128KB，仅 TC800） */
  page12?: Uint8Array;
  /** NAND 稀疏增量块（相对原始干净 ROM） */
  nandDiff?: NandChunkPatch[];
  /** 完整 NAND 总长度（字节） */
  nandTotalSize?: number;
  /** 分块大小（默认 16384） */
  nandChunkSize?: number;
  /** 原始基准 NAND 指纹，避免跨版本误打补丁 */
  nandBaseFingerprint?: string;
  /** 兜底全量 NAND（当基准不可用或变更比例极高时使用） */
  nandFull?: Uint8Array;
  /** 即时运行状态 .state（约 115KB） */
  state?: Uint8Array;
}

export type SaveSlotSummary = Omit<
  SaveSlotRecord,
  'nor' | 'nand0' | 'page12' | 'nandDiff' | 'nandFull' | 'state'
> & {
  diffBlockCount: number;
};

export interface VfsFileRecord {
  /** 完整 VFS 路径，例如 /files/GAME.lav 或 /transfer/TEST.bas */
  path: string;
  /** 是否为目录 */
  isDir: boolean;
  /** 文件二进制内容（目录为空） */
  data?: Uint8Array;
  /** 最后更新时间 */
  updatedAt: number;
}

export type PersistedRomModel = 'nc2000' | 'nc3000' | 'tc1000' | 'nc1020' | 'nc1020tw' | 'pc1000' | 'tc800';

export interface CustomRomRecord {
  key: string;
  name: string;
  model: PersistedRomModel;
  sizeLabel: string;
  createdAt: number;
  nor: Uint8Array;
  nand?: Uint8Array;
  nand0?: Uint8Array;
  page12?: Uint8Array;
  rom?: Uint8Array;
}

export interface RomBaseFingerprint {
  nandTotalSize?: number;
  nandChunkSize: number;
  /** 每块 2 个 uint32（64 位双哈希），33MB NAND 仅占约 16KB 内存 */
  nandChunkHashes?: Uint32Array;
  nandFingerprint?: string;
  baseNor: Uint8Array;
  baseNand0?: Uint8Array;
  basePage12?: Uint8Array;
}

let dbPromise: Promise<IDBDatabase> | null = null;

function isIndexedDbAvailable(): boolean {
  return typeof indexedDB !== 'undefined';
}

export function openStorageDb(): Promise<IDBDatabase> {
  if (!isIndexedDbAvailable()) {
    return Promise.reject(new Error('当前浏览器不支持 IndexedDB'));
  }
  if (dbPromise) return dbPromise;

  dbPromise = new Promise<IDBDatabase>((resolve, reject) => {
    const req = indexedDB.open(STORAGE_DB_NAME, STORAGE_DB_VERSION);

    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains('saves')) {
        const savesStore = db.createObjectStore('saves', { keyPath: 'id' });
        savesStore.createIndex('by_romKey', 'romKey', { unique: false });
        savesStore.createIndex('by_updatedAt', 'updatedAt', { unique: false });
      }
      if (!db.objectStoreNames.contains('vfsFiles')) {
        db.createObjectStore('vfsFiles', { keyPath: 'path' });
      }
      if (!db.objectStoreNames.contains('customRoms')) {
        db.createObjectStore('customRoms', { keyPath: 'key' });
      }
    };

    req.onsuccess = () => {
      const db = req.result;
      db.onversionchange = () => {
        db.close();
        dbPromise = null;
      };
      resolve(db);
    };

    req.onerror = () => {
      dbPromise = null;
      reject(req.error || new Error('打开 IndexedDB 失败'));
    };
  });

  return dbPromise;
}

function requestToPromise<T>(req: IDBRequest<T>): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error || new Error('IndexedDB 请求失败'));
  });
}

function transactionDone(tx: IDBTransaction): Promise<void> {
  return new Promise<void>((resolve, reject) => {
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error || new Error('IndexedDB 事务失败'));
    tx.onabort = () => reject(tx.error || new Error('IndexedDB 事务中止'));
  });
}

/** 将 Uint8Array 复制为独立 ArrayBuffer 视图，避免 Emscripten WASM HEAPU8 共享内存失效 */
export function cloneBytes(src: Uint8Array): Uint8Array {
  const copy = new Uint8Array(src.byteLength);
  copy.set(src);
  return copy;
}

/** 计算单个块的 64 位双哈希（FNV-1a + DJB2 混合），低碰撞且极快 */
function hashChunk64(data: Uint8Array, start: number, end: number): [number, number] {
  let h1 = 0x811c9dc5;
  let h2 = 5381;
  for (let i = start; i < end; i++) {
    const b = data[i]!;
    h1 ^= b;
    h1 = Math.imul(h1, 0x01000193);
    h2 = (Math.imul(h2, 33) ^ b) >>> 0;
  }
  return [h1 >>> 0, h2 >>> 0];
}

/** 为原始基准 NAND 计算按块双哈希与整体指纹（66MB NAND 仅占 ~32KB 内存） */
export function computeNandBaseHashes(
  nand: Uint8Array,
  chunkSize = NAND_DIFF_CHUNK_SIZE
): { hashes: Uint32Array; fingerprint: string } {
  const chunkCount = Math.ceil(nand.byteLength / chunkSize);
  const hashes = new Uint32Array(chunkCount * 2);

  let fp1 = 0x811c9dc5;
  let fp2 = 0x9e3779b9;

  for (let idx = 0; idx < chunkCount; idx++) {
    const start = idx * chunkSize;
    const end = Math.min(start + chunkSize, nand.byteLength);
    const [h1, h2] = hashChunk64(nand, start, end);
    hashes[idx * 2] = h1;
    hashes[idx * 2 + 1] = h2;

    fp1 = Math.imul(fp1 ^ h1, 0x01000193) >>> 0;
    fp2 = Math.imul(fp2 ^ h2, 0x85ebca6b) >>> 0;
  }

  const fingerprint = `${nand.byteLength}:${chunkSize}:${fp1.toString(16)}:${fp2.toString(16)}`;
  return { hashes, fingerprint };
}

/** 计算当前 NAND 相对基准哈希表的稀疏增量块 */
export function computeNandSparseDiff(
  currentNand: Uint8Array,
  baseHashes: Uint32Array,
  chunkSize = NAND_DIFF_CHUNK_SIZE
): NandChunkPatch[] {
  const patches: NandChunkPatch[] = [];
  const chunkCount = Math.ceil(currentNand.byteLength / chunkSize);

  for (let idx = 0; idx < chunkCount; idx++) {
    const start = idx * chunkSize;
    const end = Math.min(start + chunkSize, currentNand.byteLength);
    const [h1, h2] = hashChunk64(currentNand, start, end);
    const baseIdx = idx * 2;
    if (baseIdx + 1 >= baseHashes.length || baseHashes[baseIdx] !== h1 || baseHashes[baseIdx + 1] !== h2) {
      patches.push({
        index: idx,
        data: cloneBytes(currentNand.subarray(start, end)),
      });
    }
  }
  return patches;
}

/** 将稀疏增量补丁应用到基准 NAND 缓冲区（就地修改 target） */
export function applyNandSparseDiff(
  targetNand: Uint8Array,
  patches: NandChunkPatch[],
  chunkSize = NAND_DIFF_CHUNK_SIZE
): Uint8Array {
  for (const patch of patches) {
    const offset = patch.index * chunkSize;
    if (offset >= targetNand.byteLength) continue;
    const maxLen = targetNand.byteLength - offset;
    if (patch.data.byteLength <= maxLen) {
      targetNand.set(patch.data, offset);
    } else {
      targetNand.set(patch.data.subarray(0, maxLen), offset);
    }
  }
  return targetNand;
}

export function calculateSaveRecordBytes(record: Omit<SaveSlotRecord, 'storedBytes'>): number {
  let total = record.nor.byteLength;
  if (record.nand0) total += record.nand0.byteLength;
  if (record.page12) total += record.page12.byteLength;
  if (record.state) total += record.state.byteLength;
  if (record.nandFull) total += record.nandFull.byteLength;
  if (record.nandDiff) {
    for (const p of record.nandDiff) {
      total += p.data.byteLength;
    }
  }
  return total;
}

export function toSaveSlotSummary(record: SaveSlotRecord): SaveSlotSummary {
  return {
    id: record.id,
    romKey: record.romKey,
    name: record.name,
    kind: record.kind,
    hasState: record.hasState,
    updatedAt: record.updatedAt,
    storedBytes: record.storedBytes,
    nandTotalSize: record.nandTotalSize,
    nandChunkSize: record.nandChunkSize,
    nandBaseFingerprint: record.nandBaseFingerprint,
    diffBlockCount: record.nandDiff ? record.nandDiff.length : 0,
  };
}

// ==================== 存档 CRUD ====================

export function getAutoSaveId(romKey: string): string {
  return `auto:${romKey}`;
}

export async function putSaveSlot(record: SaveSlotRecord): Promise<void> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readwrite');
  tx.objectStore('saves').put(record);
  await transactionDone(tx);
}

export async function getSaveSlot(id: string): Promise<SaveSlotRecord | undefined> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readonly');
  return requestToPromise(tx.objectStore('saves').get(id));
}

export async function deleteSaveSlot(id: string): Promise<void> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readwrite');
  tx.objectStore('saves').delete(id);
  await transactionDone(tx);
}

export async function listSaveSlotsForRom(romKey: string): Promise<SaveSlotSummary[]> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readonly');
  const index = tx.objectStore('saves').index('by_romKey');
  const records = (await requestToPromise(index.getAll(romKey))) as SaveSlotRecord[];
  return records
    .map(toSaveSlotSummary)
    .sort((a, b) => {
      // 自动存档置顶，其余按更新时间倒序
      if (a.kind === 'auto' && b.kind !== 'auto') return -1;
      if (b.kind === 'auto' && a.kind !== 'auto') return 1;
      return b.updatedAt - a.updatedAt;
    });
}

export async function listAllSaveSummaries(): Promise<SaveSlotSummary[]> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readonly');
  const records = (await requestToPromise(tx.objectStore('saves').getAll())) as SaveSlotRecord[];
  return records.map(toSaveSlotSummary);
}

export async function deleteAllSavesForRom(romKey: string): Promise<void> {
  const db = await openStorageDb();
  const tx = db.transaction('saves', 'readwrite');
  const store = tx.objectStore('saves');
  const index = store.index('by_romKey');
  const keys = await requestToPromise(index.getAllKeys(romKey));
  for (const key of keys) {
    store.delete(key);
  }
  await transactionDone(tx);
}

// ==================== 存档导出 / 导入（.wqxsave 二进制包） ====================

const WQX_SAVE_MAGIC = new Uint8Array([0x57, 0x51, 0x53, 0x31]); // "WQS1"

interface SerializedSaveHeader {
  version: 1;
  romKey: string;
  name: string;
  kind: SaveSlotKind;
  hasState: boolean;
  updatedAt: number;
  norLen: number;
  nand0Len: number;
  page12Len?: number;
  stateLen: number;
  nandFullLen: number;
  nandTotalSize?: number;
  nandChunkSize?: number;
  nandBaseFingerprint?: string;
  diffMeta: Array<{ index: number; len: number }>;
}

export function serializeSaveSlot(record: SaveSlotRecord): Uint8Array {
  const diffMeta = (record.nandDiff || []).map((p) => ({
    index: p.index,
    len: p.data.byteLength,
  }));

  const header: SerializedSaveHeader = {
    version: 1,
    romKey: record.romKey,
    name: record.name,
    kind: record.kind,
    hasState: record.hasState,
    updatedAt: record.updatedAt,
    norLen: record.nor.byteLength,
    nand0Len: record.nand0?.byteLength || 0,
    page12Len: record.page12?.byteLength || 0,
    stateLen: record.state?.byteLength || 0,
    nandFullLen: record.nandFull?.byteLength || 0,
    nandTotalSize: record.nandTotalSize,
    nandChunkSize: record.nandChunkSize,
    nandBaseFingerprint: record.nandBaseFingerprint,
    diffMeta,
  };

  const headerBytes = new TextEncoder().encode(JSON.stringify(header));
  let payloadLen =
    header.norLen +
    header.nand0Len +
    (header.page12Len || 0) +
    header.stateLen +
    header.nandFullLen;
  for (const m of diffMeta) payloadLen += m.len;

  const totalLen = 4 + 4 + headerBytes.byteLength + payloadLen;
  const out = new Uint8Array(totalLen);
  const view = new DataView(out.buffer);

  out.set(WQX_SAVE_MAGIC, 0);
  view.setUint32(4, headerBytes.byteLength, true);
  out.set(headerBytes, 8);

  let offset = 8 + headerBytes.byteLength;
  out.set(record.nor, offset);
  offset += record.nor.byteLength;

  if (record.nand0) {
    out.set(record.nand0, offset);
    offset += record.nand0.byteLength;
  }
  if (record.page12) {
    out.set(record.page12, offset);
    offset += record.page12.byteLength;
  }
  if (record.state) {
    out.set(record.state, offset);
    offset += record.state.byteLength;
  }
  if (record.nandFull) {
    out.set(record.nandFull, offset);
    offset += record.nandFull.byteLength;
  }
  if (record.nandDiff) {
    for (const p of record.nandDiff) {
      out.set(p.data, offset);
      offset += p.data.byteLength;
    }
  }

  return out;
}

export function deserializeSaveSlot(bytes: Uint8Array, targetRomKey?: string): SaveSlotRecord {
  if (bytes.byteLength < 12) {
    throw new Error('存档文件损坏或格式无效');
  }
  for (let i = 0; i < 4; i++) {
    if (bytes[i] !== WQX_SAVE_MAGIC[i]) {
      throw new Error('不支持的存档文件格式（需要 .wqxsave 文件）');
    }
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const headerLen = view.getUint32(4, true);
  if (8 + headerLen > bytes.byteLength) {
    throw new Error('存档文件头长度异常');
  }

  const headerText = new TextDecoder().decode(bytes.subarray(8, 8 + headerLen));
  const header = JSON.parse(headerText) as SerializedSaveHeader;
  if (header.version !== 1 || !header.norLen) {
    throw new Error('不支持的存档版本或缺少 NOR 数据');
  }

  let offset = 8 + headerLen;
  const readSlice = (len: number): Uint8Array => {
    if (offset + len > bytes.byteLength) {
      throw new Error('存档文件数据截断');
    }
    const slice = cloneBytes(bytes.subarray(offset, offset + len));
    offset += len;
    return slice;
  };

  const nor = readSlice(header.norLen);
  const nand0 = header.nand0Len > 0 ? readSlice(header.nand0Len) : undefined;
  const page12 = header.page12Len && header.page12Len > 0 ? readSlice(header.page12Len) : undefined;
  const state = header.stateLen > 0 ? readSlice(header.stateLen) : undefined;
  const nandFull = header.nandFullLen > 0 ? readSlice(header.nandFullLen) : undefined;

  const nandDiff: NandChunkPatch[] | undefined =
    header.diffMeta && header.diffMeta.length > 0
      ? header.diffMeta.map((m) => ({
          index: m.index,
          data: readSlice(m.len),
        }))
      : header.nandTotalSize
        ? []
        : undefined;

  const romKey = targetRomKey || header.romKey;
  const baseRecord: Omit<SaveSlotRecord, 'storedBytes'> = {
    id: `slot:${romKey}:${Date.now()}`,
    romKey,
    name: header.name || '导入的存档',
    kind: header.hasState ? 'manual' : 'flash',
    hasState: Boolean(header.hasState && state),
    updatedAt: header.updatedAt || Date.now(),
    nor,
    nand0,
    page12,
    state,
    nandFull,
    nandDiff,
    nandTotalSize: header.nandTotalSize,
    nandChunkSize: header.nandChunkSize,
    nandBaseFingerprint: header.nandBaseFingerprint,
  };

  return {
    ...baseRecord,
    storedBytes: calculateSaveRecordBytes(baseRecord),
  };
}

// ==================== VFS 用户文件持久化 (/files, /transfer) ====================

export function isPersistentVfsPath(path: string): boolean {
  return PERSISTENT_VFS_ROOTS.some((root) => path === root || path.startsWith(`${root}/`));
}

export async function putVfsRecord(record: VfsFileRecord): Promise<void> {
  if (!isPersistentVfsPath(record.path)) return;
  const db = await openStorageDb();
  const tx = db.transaction('vfsFiles', 'readwrite');
  tx.objectStore('vfsFiles').put(record);
  await transactionDone(tx);
}

export async function deleteVfsPathPrefix(targetPath: string): Promise<void> {
  if (!isPersistentVfsPath(targetPath)) return;
  const db = await openStorageDb();
  const tx = db.transaction('vfsFiles', 'readwrite');
  const store = tx.objectStore('vfsFiles');
  const keys = (await requestToPromise(store.getAllKeys())) as string[];
  const prefix = `${targetPath}/`;
  for (const key of keys) {
    if (key === targetPath || key.startsWith(prefix)) {
      store.delete(key);
    }
  }
  await transactionDone(tx);
}

export async function listAllVfsRecords(): Promise<VfsFileRecord[]> {
  const db = await openStorageDb();
  const tx = db.transaction('vfsFiles', 'readonly');
  return (await requestToPromise(tx.objectStore('vfsFiles').getAll())) as VfsFileRecord[];
}

/** 将 Emscripten FS 中某个受管路径（文件或目录子树）同步到 IndexedDB */
export async function syncVfsSubtreeToDb(FS: any, targetPath: string): Promise<void> {
  if (!isPersistentVfsPath(targetPath)) return;

  const records: VfsFileRecord[] = [];
  const walk = (p: string) => {
    let stat: any;
    try {
      stat = FS.stat(p);
    } catch {
      return;
    }
    if (FS.isDir(stat.mode)) {
      records.push({ path: p, isDir: true, updatedAt: Date.now() });
      const entries: string[] = FS.readdir(p);
      for (const entry of entries) {
        if (entry === '.' || entry === '..') continue;
        walk(`${p}/${entry}`);
      }
    } else if (FS.isFile(stat.mode)) {
      const raw = FS.readFile(p) as Uint8Array;
      records.push({
        path: p,
        isDir: false,
        data: cloneBytes(raw),
        updatedAt: Date.now(),
      });
    }
  };

  walk(targetPath);

  const db = await openStorageDb();
  const tx = db.transaction('vfsFiles', 'readwrite');
  const store = tx.objectStore('vfsFiles');
  // 清理旧子树中已不存在的条目
  const existingKeys = (await requestToPromise(store.getAllKeys())) as string[];
  const prefix = `${targetPath}/`;
  const newPathSet = new Set(records.map((r) => r.path));
  for (const key of existingKeys) {
    if ((key === targetPath || key.startsWith(prefix)) && !newPathSet.has(key)) {
      store.delete(key);
    }
  }
  for (const rec of records) {
    store.put(rec);
  }
  await transactionDone(tx);
}

/** 启动时将 IndexedDB 中保存的 /files 与 /transfer 恢复到 Emscripten VFS */
export async function hydrateVfsFromDb(FS: any): Promise<number> {
  for (const root of PERSISTENT_VFS_ROOTS) {
    FS.mkdirTree(root);
  }

  let records: VfsFileRecord[] = [];
  try {
    records = await listAllVfsRecords();
  } catch (err) {
    console.warn('读取持久化 VFS 文件失败:', err);
    return 0;
  }

  // 先建目录，再写文件
  const dirs = records.filter((r) => r.isDir).sort((a, b) => a.path.length - b.path.length);
  const files = records.filter((r) => !r.isDir);

  for (const dir of dirs) {
    try {
      FS.mkdirTree(dir.path);
    } catch {
      // ignore
    }
  }

  let restoredFiles = 0;
  for (const file of files) {
    if (!file.data) continue;
    try {
      const lastSlash = file.path.lastIndexOf('/');
      if (lastSlash > 0) {
        FS.mkdirTree(file.path.slice(0, lastSlash));
      }
      FS.writeFile(file.path, file.data);
      restoredFiles++;
    } catch (err) {
      console.warn(`恢复 VFS 文件失败 (${file.path}):`, err);
    }
  }

  return restoredFiles;
}

// ==================== 自定义上传 ROM 持久化 ====================

export async function putCustomRom(record: CustomRomRecord): Promise<void> {
  const db = await openStorageDb();
  const tx = db.transaction('customRoms', 'readwrite');
  tx.objectStore('customRoms').put(record);
  await transactionDone(tx);
}

export async function getCustomRom(key: string): Promise<CustomRomRecord | undefined> {
  const db = await openStorageDb();
  const tx = db.transaction('customRoms', 'readonly');
  return requestToPromise(tx.objectStore('customRoms').get(key));
}

export async function listCustomRoms(): Promise<Array<Omit<CustomRomRecord, 'nor' | 'nand' | 'nand0' | 'page12' | 'rom'>>> {
  const db = await openStorageDb();
  const tx = db.transaction('customRoms', 'readonly');
  const all = (await requestToPromise(tx.objectStore('customRoms').getAll())) as CustomRomRecord[];
  return all
    .map(({ key, name, model, sizeLabel, createdAt }) => ({
      key,
      name,
      model,
      sizeLabel,
      createdAt,
    }))
    .sort((a, b) => b.createdAt - a.createdAt);
}

export async function deleteCustomRom(key: string): Promise<void> {
  const db = await openStorageDb();
  const tx = db.transaction('customRoms', 'readwrite');
  tx.objectStore('customRoms').delete(key);
  await transactionDone(tx);
  await deleteAllSavesForRom(key);
}

// ==================== 存储用量统计 ====================

export interface StorageUsageStats {
  savesCount: number;
  savesBytes: number;
  vfsFileCount: number;
  vfsBytes: number;
  quotaBytes?: number;
  usageBytes?: number;
}

export async function getStorageUsageStats(): Promise<StorageUsageStats> {
  const [saves, vfs] = await Promise.all([listAllSaveSummaries(), listAllVfsRecords()]);
  const savesBytes = saves.reduce((sum, s) => sum + (s.storedBytes || 0), 0);
  const vfsFilesOnly = vfs.filter((r) => !r.isDir);
  const vfsBytes = vfsFilesOnly.reduce((sum, r) => sum + (r.data?.byteLength || 0), 0);

  let quotaBytes: number | undefined;
  let usageBytes: number | undefined;
  if (typeof navigator !== 'undefined' && navigator.storage?.estimate) {
    try {
      const est = await navigator.storage.estimate();
      quotaBytes = est.quota;
      usageBytes = est.usage;
    } catch {
      // ignore
    }
  }

  return {
    savesCount: saves.length,
    savesBytes,
    vfsFileCount: vfsFilesOnly.length,
    vfsBytes,
    quotaBytes,
    usageBytes,
  };
}
