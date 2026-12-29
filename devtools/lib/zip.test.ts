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

describe("zip metadata and entry-name safety", () => {
  test("accepts an archive comment containing the EOCD signature bytes", () => {
    const { archive } = validArchive("comment.zip", Buffer.from("payload"));
    const buffer = fs.readFileSync(archive);
    const eocd = buffer.length - 22;
    const comment = Buffer.concat([Buffer.from("note "), Buffer.from([0x50, 0x4b, 0x05, 0x06]), Buffer.alloc(18)]);
    comment.writeUInt16LE(0x7fff, 5 + 20);
    buffer.writeUInt16LE(comment.length, eocd + 20);
    const patched = Buffer.concat([buffer, comment]);
    fs.writeFileSync(archive, patched);
    expect(readZip(archive).map((entry) => entry.name)).toEqual(["payload.bin"]);
  });

  test("central-directory recovery ignores a forged chain and verifies centralSize", () => {
    const { archive } = validArchive("forged-cd.zip", Buffer.alloc(256, 65));
    const buffer = fs.readFileSync(archive);
    const eocd = buffer.length - 22;
    const centralOffset = buffer.readUInt32LE(eocd + 16);
    const centralSize = buffer.readUInt32LE(eocd + 12);
    const forged = Buffer.alloc(46);
    forged.writeUInt32LE(0x02014b50, 0);
    forged.writeUInt16LE(20, 6);
    const patched = Buffer.concat([buffer.subarray(0, centralOffset), forged, buffer.subarray(centralOffset)]);
    const newEocd = patched.length - 22;
    patched.writeUInt32LE(centralSize, newEocd + 12);
    patched.writeUInt32LE(0x123456, newEocd + 16);
    fs.writeFileSync(archive, patched);
    expect(readZip(archive).map((entry) => entry.name)).toEqual(["payload.bin"]);
  });

  test("clamps DOS timestamps and tolerates an invalid Date", () => {
    const dir = makeTempDir("gda-zip-time-");
    const future = path.join(dir, "future.zip");
    expect(() => writeZip(future, [{ name: "a.bin", data: Buffer.from("a"), mtime: new Date("2200-01-01T00:00:00Z") }])).not.toThrow();
    const invalid = path.join(dir, "invalid.zip");
    expect(() => writeZip(invalid, [{ name: "a.bin", data: Buffer.from("a"), mtime: new Date(NaN) }])).not.toThrow();
    expect(readZip(invalid)).toHaveLength(1);
  });

  test("rejects ZIP64 sentinels and ZIP64 extra fields", () => {
    const { archive, centralOffset } = validArchive("zip64.zip", Buffer.from("payload"));
    const buffer = fs.readFileSync(archive);
    const eocd = buffer.length - 22;
    buffer.writeUInt16LE(0xffff, eocd + 8);
    buffer.writeUInt16LE(0xffff, eocd + 10);
    fs.writeFileSync(archive, buffer);
    expect(() => readZip(archive)).toThrow(/zip64/);

    const { archive: archive2, centralOffset: cd2 } = validArchive("zip64-size.zip", Buffer.from("payload"));
    const buffer2 = fs.readFileSync(archive2);
    buffer2.writeUInt32LE(0xffffffff, buffer2.length - 22 + 12);
    fs.writeFileSync(archive2, buffer2);
    expect(() => readZip(archive2)).toThrow(/zip64/);

    const { archive: archive3, centralOffset: cd3 } = validArchive("zip64-extra.zip", Buffer.from("payload"));
    const buffer3 = fs.readFileSync(archive3);
    const nameEnd = cd3 + 46 + "payload.bin".length;
    const extra = Buffer.from([0x01, 0x00, 0x00, 0x00]);
    const patched3 = Buffer.concat([buffer3.subarray(0, nameEnd), extra, buffer3.subarray(nameEnd)]);
    patched3.writeUInt16LE(4, cd3 + 30);
    const eocd3 = patched3.length - 22;
    patched3.writeUInt32LE(patched3.readUInt32LE(eocd3 + 12) + extra.length, eocd3 + 12);
    fs.writeFileSync(archive3, patched3);
    expect(() => readZip(archive3)).toThrow(/zip64/);
    expect(cd2).toBeGreaterThan(0);
  });

  test("writeZip rejects unsafe and duplicate entry names", () => {
    const dir = makeTempDir("gda-zip-names-");
    const target = path.join(dir, "unsafe.zip");
    for (const name of ["../evil.bin", "/abs.bin", "C:\\evil.bin", "dir\\file.bin"]) {
      expect(() => writeZip(target, [{ name, data: Buffer.from("x"), mtime: new Date() }])).toThrow(/unsafe/);
    }
    expect(() => writeZip(target, [
      { name: "a.bin", data: Buffer.from("x"), mtime: new Date() },
      { name: "a.bin", data: Buffer.from("y"), mtime: new Date() },
    ])).toThrow(/duplicate/);
  });
});
