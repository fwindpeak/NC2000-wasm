export interface AssetFileSpec {
  url: string;
  vfsPath: string;
  /** 已知的文件下载字节数（用于 Content-Length 缺失时的精确进度兜底） */
  size?: number;
}

export type LoadPhase = 'idle' | 'wasm' | 'downloading' | 'decompressing' | 'writing' | 'ready' | 'error';

export interface DownloadProgressSnapshot {
  phase: LoadPhase;
  loadedBytes: number;
  totalBytes: number;
  percent: number;
  speedBytesPerSec: number;
  currentFile: string;
  completedFiles: number;
  totalFiles: number;
}

export function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 B';
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatSpeed(bytesPerSec: number): string {
  if (!Number.isFinite(bytesPerSec) || bytesPerSec <= 0) return '';
  if (bytesPerSec < 1024 * 1024) return `${(bytesPerSec / 1024).toFixed(0)} KB/s`;
  return `${(bytesPerSec / (1024 * 1024)).toFixed(2)} MB/s`;
}

function getFileName(path: string): string {
  const idx = path.lastIndexOf('/');
  return idx >= 0 ? path.slice(idx + 1) : path;
}

function isGzipBuffer(data: Uint8Array): boolean {
  return data.byteLength >= 2 && data[0] === 0x1f && data[1] === 0x8b;
}

async function gunzipBuffer(compressed: Uint8Array): Promise<Uint8Array> {
  if (typeof DecompressionStream === 'undefined') {
    throw new Error('当前浏览器不支持原生 gzip 解压，请升级浏览器或从网盘下载未压缩 ROM 本地上传');
  }
  // 将 Uint8Array 复制到标准 ArrayBuffer，兼容严格 TypeScript BlobPart 类型
  const copy = new Uint8Array(compressed.byteLength);
  copy.set(compressed);
  const stream = new Blob([copy]).stream().pipeThrough(new DecompressionStream('gzip'));
  const ab = await new Response(stream).arrayBuffer();
  return new Uint8Array(ab);
}

async function fetchFileStreaming(
  file: AssetFileSpec,
  onChunk: (loaded: number, total: number) => void,
  signal?: AbortSignal
): Promise<Uint8Array> {
  const response = await fetch(file.url, { signal });
  if (!response.ok) {
    throw new Error(`下载失败 (${response.status}): ${file.url}`);
  }

  const headerLen = Number(response.headers.get('content-length') || 0);
  const total = headerLen > 0 ? headerLen : (file.size || 0);

  if (!response.body) {
    const ab = await response.arrayBuffer();
    const bytes = new Uint8Array(ab);
    onChunk(bytes.byteLength, Math.max(total, bytes.byteLength));
    return bytes;
  }

  const reader = response.body.getReader();
  const chunks: Uint8Array[] = [];
  let loaded = 0;

  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    if (value) {
      chunks.push(value);
      loaded += value.byteLength;
      onChunk(loaded, Math.max(total, loaded));
    }
  }

  const result = new Uint8Array(loaded);
  let offset = 0;
  for (const chunk of chunks) {
    result.set(chunk, offset);
    offset += chunk.byteLength;
  }
  onChunk(loaded, Math.max(total, loaded));
  return result;
}

export async function downloadAssetsWithProgress(
  files: AssetFileSpec[],
  options: {
    onProgress?: (snapshot: DownloadProgressSnapshot) => void;
    signal?: AbortSignal;
  } = {}
): Promise<Array<{ path: string; data: Uint8Array }>> {
  const { onProgress, signal } = options;
  const loadedPerFile = new Array<number>(files.length).fill(0);
  const totalPerFile = files.map((f) => f.size || 0);
  let completedFiles = 0;
  let currentFile = files[0] ? getFileName(files[0].url) : '';

  const startTime = performance.now();
  let lastReportTime = 0;
  let lastSampleTime = startTime;
  let lastSampleBytes = 0;
  let smoothedSpeed = 0;

  const emitProgress = (phase: LoadPhase, force = false) => {
    if (!onProgress) return;
    const now = performance.now();
    if (!force && now - lastReportTime < 60) return;
    lastReportTime = now;

    const loadedBytes = loadedPerFile.reduce((a, b) => a + b, 0);
    const totalBytes = totalPerFile.reduce((a, b) => a + b, 0);

    const dt = (now - lastSampleTime) / 1000;
    if (dt >= 0.25) {
      const instantSpeed = Math.max(0, (loadedBytes - lastSampleBytes) / dt);
      smoothedSpeed = smoothedSpeed > 0 ? smoothedSpeed * 0.65 + instantSpeed * 0.35 : instantSpeed;
      lastSampleTime = now;
      lastSampleBytes = loadedBytes;
    }

    const percent = totalBytes > 0
      ? Math.min(100, Math.round((loadedBytes / totalBytes) * 100))
      : 0;

    onProgress({
      phase,
      loadedBytes,
      totalBytes,
      percent,
      speedBytesPerSec: smoothedSpeed,
      currentFile,
      completedFiles,
      totalFiles: files.length,
    });
  };

  emitProgress('downloading', true);

  // 下载所有文件并实时汇总字节进度
  const rawResults = await Promise.all(
    files.map(async (file, idx) => {
      const name = getFileName(file.url);
      const data = await fetchFileStreaming(
        file,
        (loaded, total) => {
          loadedPerFile[idx] = loaded;
          totalPerFile[idx] = total;
          // 优先显示正在传输的大文件名
          if (total >= 1024 * 1024 || !currentFile) {
            currentFile = name;
          }
          emitProgress('downloading');
        },
        signal
      );
      completedFiles++;
      emitProgress('downloading', true);
      return { file, data };
    })
  );

  // 若包含 .gz 压缩文件，自动透明解压（自动校验 gzip 魔数避免重复解压）
  const hasCompressed = rawResults.some(({ file, data }) => file.url.endsWith('.gz') && isGzipBuffer(data));
  if (hasCompressed) {
    emitProgress('decompressing', true);
  }

  const finalResults: Array<{ path: string; data: Uint8Array }> = [];
  for (const { file, data } of rawResults) {
    if (file.url.endsWith('.gz') && isGzipBuffer(data)) {
      currentFile = getFileName(file.vfsPath);
      emitProgress('decompressing', true);
      const decompressed = await gunzipBuffer(data);
      finalResults.push({ path: file.vfsPath, data: decompressed });
    } else {
      finalResults.push({ path: file.vfsPath, data });
    }
  }

  emitProgress('writing', true);
  return finalResults;
}
