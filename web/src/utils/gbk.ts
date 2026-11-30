// 浏览器端 GBK <-> UTF-8 / Unicode 编解码工具（零外部依赖）
// 利用浏览器内置 TextDecoder('gbk') 在首次使用时惰性构建完整 GBK 编码表

let gbkEncodeMap: Map<string, number> | null = null;
const utf8Encoder = new TextEncoder();

function buildGbkEncodeMap(): Map<string, number> {
  if (gbkEncodeMap) return gbkEncodeMap;

  const decoder = new TextDecoder('gbk');
  const totalSlots = 126 * 190; // hi: 0x81..0xFE (126), lo: 0x40..0xFE excluding 0x7F (190)
  const bytes = new Uint8Array(totalSlots * 2);
  const codes = new Uint16Array(totalSlots);

  let slot = 0;
  for (let hi = 0x81; hi <= 0xfe; hi++) {
    for (let lo = 0x40; lo <= 0xfe; lo++) {
      if (lo === 0x7f) continue;
      bytes[slot * 2] = hi;
      bytes[slot * 2 + 1] = lo;
      codes[slot] = (hi << 8) | lo;
      slot++;
    }
  }

  const map = new Map<string, number>();
  const decodedChars = Array.from(decoder.decode(bytes));

  if (decodedChars.length === totalSlots) {
    for (let i = 0; i < totalSlots; i++) {
      const ch = decodedChars[i]!;
      if (ch !== '\uFFFD' && !map.has(ch)) {
        map.set(ch, codes[i]!);
      }
    }
  } else {
    // 兜底：若某些运行时的批量解码长度不一致，逐对解码确保映射 100% 准确
    const pair = new Uint8Array(2);
    for (let i = 0; i < totalSlots; i++) {
      const code = codes[i]!;
      pair[0] = code >> 8;
      pair[1] = code & 0xff;
      const ch = decoder.decode(pair);
      if (ch.length === 1 && ch !== '\uFFFD' && !map.has(ch)) {
        map.set(ch, code);
      }
    }
  }

  gbkEncodeMap = map;
  return map;
}

/**
 * 将 JS 字符串（Unicode）编码为 GBK 字节序列。
 * 会自动执行 NFC 规范化，兼容 macOS 下文件名可能为 NFD 组合字符的情况。
 */
export function encodeGbk(input: string): Uint8Array {
  const normalized = input.normalize('NFC');
  const map = buildGbkEncodeMap();
  const out: number[] = [];

  for (const ch of normalized) {
    const cp = ch.codePointAt(0)!;
    if (cp < 0x80) {
      out.push(cp);
    } else {
      const code = map.get(ch);
      if (code === undefined) {
        throw new Error(`字符「${ch}」无法转换为文曲星 GBK 编码，请修改文件名`);
      }
      out.push(code >> 8, code & 0xff);
    }
  }

  return new Uint8Array(out);
}

/**
 * 将 GBK 字节序列解码为 UTF-8 / JS 字符串。
 */
export function decodeGbk(bytes: Uint8Array): string {
  return new TextDecoder('gbk').decode(bytes);
}

/**
 * 将发往模拟器的命令编码为以 '\0' 结尾的字节数组（供 Emscripten cwrap('array') 直接传入）。
 * 会自动将涉及文曲星内部文件名/目录名的参数转为 GBK 编码，而 VFS 路径与命令名保持 UTF-8/ASCII：
 * - create_folder / create_dir <wqx目录名(GBK)>
 * - get <wqx源文件名(GBK)> [vfs目标路径(UTF-8)]
 * - put / putx <vfs源路径(UTF-8)> [wqx目标文件名(GBK)]
 */
export function encodeCommandForWqx(command: string): Uint8Array {
  const tokens = command.trim().split(/\s+/).filter(Boolean);
  if (tokens.length === 0) {
    return new Uint8Array([0]);
  }

  const cmd = tokens[0]!;
  const encodedTokens: Uint8Array[] = tokens.map((token, idx) => {
    if (idx === 0) {
      return utf8Encoder.encode(token);
    }
    if ((cmd === 'create_folder' || cmd === 'create_dir') && idx === 1) {
      return encodeGbk(token);
    }
    if (cmd === 'get' && idx === 1) {
      return encodeGbk(token);
    }
    if ((cmd === 'put' || cmd === 'putx') && idx === 2) {
      return encodeGbk(token);
    }
    return utf8Encoder.encode(token);
  });

  // 用 ASCII 空格 0x20 拼接，并在末尾补 C 字符串结束符 0x00
  let totalLen = 1; // trailing NUL
  for (let i = 0; i < encodedTokens.length; i++) {
    totalLen += encodedTokens[i]!.length + (i > 0 ? 1 : 0);
  }

  const result = new Uint8Array(totalLen);
  let offset = 0;
  for (let i = 0; i < encodedTokens.length; i++) {
    if (i > 0) {
      result[offset++] = 0x20;
    }
    const part = encodedTokens[i]!;
    result.set(part, offset);
    offset += part.length;
  }
  result[offset] = 0;
  return result;
}
