import type { PersistedRomModel } from './storageDb';

export interface ParsedLavadevice {
  model: PersistedRomModel;
  name: string;
  nor: Uint8Array;
  nand?: Uint8Array;
  nand0?: Uint8Array;
  page12?: Uint8Array;
  rom?: Uint8Array;
}

interface ZipCentralEntry {
  name: string;
  compressionMethod: number;
  compressedSize: number;
  uncompressedSize: number;
  localHeaderOffset: number;
}

const SIG_LOCAL_FILE_HEADER = 0x04034b50;
const SIG_CENTRAL_DIR_HEADER = 0x02014b50;
const SIG_EOCD = 0x06054b50;

function findEocdOffset(view: DataView): number {
  const minOffset = Math.max(0, view.byteLength - 22 - 65535);
  for (let offset = view.byteLength - 22; offset >= minOffset; offset--) {
    if (view.getUint32(offset, true) === SIG_EOCD) {
      const commentLen = view.getUint16(offset + 20, true);
      if (offset + 22 + commentLen === view.byteLength) {
        return offset;
      }
    }
  }
  return -1;
}

function parseZipDirectory(bytes: Uint8Array): ZipCentralEntry[] {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const eocdOffset = findEocdOffset(view);
  if (eocdOffset < 0) {
    throw new Error('无效的 .lavadevice 文件（缺少 ZIP 目录尾）');
  }

  const entryCount = view.getUint16(eocdOffset + 10, true);
  const centralDirSize = view.getUint32(eocdOffset + 12, true);
  const centralDirOffset = view.getUint32(eocdOffset + 16, true);
  const centralDirEnd = centralDirOffset + centralDirSize;

  if (centralDirEnd > bytes.byteLength) {
    throw new Error('无效的 .lavadevice 文件（ZIP 中央目录越界）');
  }

  const decoder = new TextDecoder('utf-8');
  const entries: ZipCentralEntry[] = [];
  let offset = centralDirOffset;

  for (let i = 0; i < entryCount && offset + 46 <= centralDirEnd; i++) {
    if (view.getUint32(offset, true) !== SIG_CENTRAL_DIR_HEADER) {
      throw new Error('无效的 .lavadevice 文件（ZIP 目录项签名错误）');
    }
    const compressionMethod = view.getUint16(offset + 10, true);
    const compressedSize = view.getUint32(offset + 20, true);
    const uncompressedSize = view.getUint32(offset + 24, true);
    const nameLen = view.getUint16(offset + 28, true);
    const extraLen = view.getUint16(offset + 30, true);
    const commentLen = view.getUint16(offset + 32, true);
    const localHeaderOffset = view.getUint32(offset + 42, true);

    const name = decoder.decode(bytes.subarray(offset + 46, offset + 46 + nameLen));
    entries.push({
      name,
      compressionMethod,
      compressedSize,
      uncompressedSize,
      localHeaderOffset,
    });

    offset += 46 + nameLen + extraLen + commentLen;
  }

  return entries;
}

async function inflateRaw(compressed: Uint8Array): Promise<Uint8Array> {
  if (typeof DecompressionStream === 'undefined') {
    throw new Error('当前浏览器不支持原生 deflate-raw 解压，无法解析压缩的 .lavadevice 文件');
  }
  const copy = new Uint8Array(compressed.byteLength);
  copy.set(compressed);
  const stream = new Blob([copy]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
  const ab = await new Response(stream).arrayBuffer();
  return new Uint8Array(ab);
}

async function readZipEntry(bytes: Uint8Array, entry: ZipCentralEntry): Promise<Uint8Array> {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const lh = entry.localHeaderOffset;
  if (lh + 30 > bytes.byteLength || view.getUint32(lh, true) !== SIG_LOCAL_FILE_HEADER) {
    throw new Error(`ZIP 条目损坏: ${entry.name}`);
  }
  const nameLen = view.getUint16(lh + 26, true);
  const extraLen = view.getUint16(lh + 28, true);
  const dataStart = lh + 30 + nameLen + extraLen;
  const dataEnd = dataStart + entry.compressedSize;
  if (dataEnd > bytes.byteLength) {
    throw new Error(`ZIP 条目数据截断: ${entry.name}`);
  }

  const rawSlice = bytes.subarray(dataStart, dataEnd);
  if (entry.compressionMethod === 0) {
    const out = new Uint8Array(rawSlice.byteLength);
    out.set(rawSlice);
    return out;
  }
  if (entry.compressionMethod === 8) {
    return inflateRaw(rawSlice);
  }
  throw new Error(`不支持的 ZIP 压缩方式 (${entry.compressionMethod}): ${entry.name}`);
}

function extractPlistString(xml: string, key: string): string | undefined {
  const escaped = key.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
  const re = new RegExp(`<key>${escaped}</key>\\s*<string>([^<]*)</string>`, 'i');
  const m = xml.match(re);
  return m?.[1]?.trim() || undefined;
}

function normalizeModel(rawModel?: string, hasPage12?: boolean, hasNand0?: boolean, hasRom?: boolean): PersistedRomModel {
  const lower = (rawModel || '').toLowerCase();
  if (lower.includes('tc800') || hasPage12) return 'tc800';
  if (lower.includes('tc1000')) return 'tc1000';
  if (lower.includes('nc3000') || lower.includes('nc3k')) return 'nc3000';
  if (lower.includes('pc1000')) return 'pc1000';
  if (lower.includes('1020tw')) return 'nc1020tw';
  if (lower.includes('nc1020') || (!hasNand0 && hasRom)) return 'nc1020';
  return 'nc2000';
}

export async function parseLavadeviceArchive(
  data: ArrayBuffer | Uint8Array,
  fallbackName = 'TC800'
): Promise<ParsedLavadevice> {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  const entries = parseZipDirectory(bytes);

  const findEntry = (pred: (lowerPath: string) => boolean): ZipCentralEntry | undefined =>
    entries.find((e) => !e.name.endsWith('/') && pred(e.name.toLowerCase()));

  const plistEntry = findEntry((p) => p === 'info.plist' || p.endsWith('/info.plist'));
  const fwJsonEntry = findEntry((p) => p.endsWith('/firmware.json') || p === 'firmware.json');

  let plistName: string | undefined;
  let detectedModelRaw: string | undefined;

  if (plistEntry) {
    const plistText = new TextDecoder('utf-8').decode(await readZipEntry(bytes, plistEntry));
    plistName = extractPlistString(plistText, 'name');
    detectedModelRaw = extractPlistString(plistText, 'model') || extractPlistString(plistText, 'family');
  }

  if (fwJsonEntry) {
    try {
      const fwText = new TextDecoder('utf-8').decode(await readZipEntry(bytes, fwJsonEntry));
      const fwObj = JSON.parse(fwText) as { model?: string; name?: string };
      if (fwObj.model) detectedModelRaw = fwObj.model;
      if (!plistName && fwObj.name) plistName = fwObj.name;
    } catch {
      // ignore malformed firmware.json
    }
  }

  const norEntry =
    findEntry((p) => p.endsWith('/nor.bin') || p === 'nor.bin') ||
    findEntry((p) => p.endsWith('.nor'));

  // 优先读取用户态 NAND（保留用户的电子词典/程序/存档），其次回退到固件默认 NAND
  const nandEntry =
    findEntry((p) => p.includes('user') && p.endsWith('.nand')) ||
    findEntry((p) => p.endsWith('/nand.bin') || p === 'nand.bin') ||
    findEntry((p) => p.endsWith('.nand'));

  const page12Entry =
    findEntry((p) => p.endsWith('.tc800-page12')) ||
    findEntry((p) => p.endsWith('.page12') || p.endsWith('/page12.bin') || p === 'page12.bin');

  const nand0Entry =
    findEntry((p) => p.endsWith('/nand0.bin') || p === 'nand0.bin') ||
    findEntry((p) => p.endsWith('.nand0'));

  const romEntry =
    findEntry((p) => p.endsWith('/rom.bin') || p === 'rom.bin') ||
    findEntry((p) => p.endsWith('.rom'));

  if (!norEntry) {
    throw new Error('.lavadevice 包中缺少 NOR 闪存文件 (nor.bin / *.nor)');
  }

  const model = normalizeModel(detectedModelRaw, Boolean(page12Entry), Boolean(nand0Entry), Boolean(romEntry));

  const nor = await readZipEntry(bytes, norEntry);
  const nand = nandEntry ? await readZipEntry(bytes, nandEntry) : undefined;
  const nand0 = nand0Entry ? await readZipEntry(bytes, nand0Entry) : undefined;
  const rom = romEntry ? await readZipEntry(bytes, romEntry) : undefined;
  let page12 = page12Entry ? await readZipEntry(bytes, page12Entry) : undefined;

  if (model === 'tc800') {
    if (!nand) {
      throw new Error('TC800 .lavadevice 包中缺少 NAND 闪存文件');
    }
    if (!page12) {
      page12 = new Uint8Array(131072);
      page12.fill(0xff);
    }
  }

  return {
    model,
    name: plistName || fallbackName,
    nor,
    nand,
    nand0,
    page12,
    rom,
  };
}
