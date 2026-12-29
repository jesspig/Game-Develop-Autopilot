import fs from "node:fs";
import path from "node:path";
import { deflateRawSync } from "node:zlib";

import { describe, expect, test } from "bun:test";
import { addonFixture } from "./addon-fixture";
import { readZip, writeZip } from "./zip";

const { makeTempDir } = addonFixture();

function validArchive(name: string, data: Buffer): { archive: string; centralOffset: number; localOffset: number } {
  const archive = path.join(makeTempDir("gda-zip-"), name);
  writeZip(archive, [{ name: "payload.bin", data, mtime: new Date(2026, 0, 1) }]);
  const buffer = fs.readFileSync(archive);
  let eocd = -1;
  for (let offset = buffer.length - 22; offset >= 0; offset -= 1) {
    if (buffer.readUInt32LE(offset) === 0x06054b50) { eocd = offset; break; }
  }
  if (eocd < 0) throw new Error("EOCD not found");
  const centralOffset = buffer.readUInt32LE(eocd + 16);
  return { archive, centralOffset, localOffset: buffer.readUInt32LE(centralOffset + 42) };
}

describe("readZip bounds and decompression limits", () => {
  test("rejects an out-of-range local header offset with a zip-format error", () => {
    const { archive, centralOffset } = validArchive("bad-offset.zip", Buffer.from("payload"));
    const buffer = fs.readFileSync(archive);
    buffer.writeUInt32LE(buffer.length + 100, centralOffset + 42);
    fs.writeFileSync(archive, buffer);
    expect(() => readZip(archive)).toThrow(/broken local header/);
  });

  test("rejects a compressed size beyond the buffer end", () => {
    const { archive, centralOffset } = validArchive("truncated.zip", Buffer.from("payload"));
    const buffer = fs.readFileSync(archive);
    buffer.writeUInt32LE(buffer.length + 100, centralOffset + 20);
    fs.writeFileSync(archive, buffer);
    expect(() => readZip(archive)).toThrow(/truncated payload/);
  });

  test("rejects a central directory entry whose name length exceeds the directory", () => {
    const { archive, centralOffset } = validArchive("bad-name.zip", Buffer.from("payload"));
    const buffer = fs.readFileSync(archive);
    buffer.writeUInt16LE(0xffff, centralOffset + 28);
    fs.writeFileSync(archive, buffer);
    expect(() => readZip(archive)).toThrow(/broken central directory/);
  });

  test("rejects an oversized uncompressed size before inflating", () => {
    const payload = deflateRawSync(Buffer.alloc(4096, 65));
    const { archive, centralOffset } = validArchive("oversized.zip", Buffer.alloc(0));
    const buffer = fs.readFileSync(archive);
    buffer.writeUInt32LE(8, centralOffset + 20);
    buffer.writeUInt32LE(512 * 1024 * 1024, centralOffset + 24);
    fs.writeFileSync(archive, buffer);
    expect(payload.length).toBeLessThan(4096);
    expect(() => readZip(archive)).toThrow(/entry too large/);
  });

  test("limits inflation output to the declared uncompressed size", () => {
    const data = Buffer.alloc(256 * 1024, 65);
    const { archive, centralOffset, localOffset } = validArchive("bomb.zip", data);
    const buffer = fs.readFileSync(archive);
    buffer.writeUInt32LE(1024, centralOffset + 24);
    buffer.writeUInt32LE(1024, localOffset + 22);
    fs.writeFileSync(archive, buffer);
    expect(() => readZip(archive)).toThrow(/Cannot create a Buffer larger|maxOutputLength/);
  });
});
