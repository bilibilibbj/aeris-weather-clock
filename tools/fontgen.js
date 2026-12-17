#!/usr/bin/env node
/*
 * UTF-8 safe wrapper around lv_font_conv.
 *
 * Passing Chinese text through Python -> CreateProcess -> Node on Windows
 * corrupts the argument encoding, so this wrapper reads the glyph set from
 * a UTF-8 file and calls lv_font_conv's internal API directly.
 *
 * Usage:
 *   node fontgen.js <size> <font-path> <symbols.txt> <out.c> <font-name> [ascii-only]
 */
'use strict';

const fs = require('fs');
const path = require('path');

const pkgDir = path.join(__dirname, 'font', 'node_modules', 'lv_font_conv');
const convert = require(path.join(pkgDir, 'lib', 'convert'));

async function main() {
  const [sizeArg, fontPath, symbolsPath, outPath, fontName, asciiOnly] = process.argv.slice(2);
  if (!outPath) {
    console.error('usage: fontgen.js size font symbols.txt out.c name [ascii]');
    process.exit(2);
  }

  const size = parseInt(sizeArg, 10);
  const symbols = fs.readFileSync(symbolsPath, 'utf8').replace(/\r/g, '');
  const source_bin = fs.readFileSync(fontPath);

  const ranges = [{ symbols }];
  if (asciiOnly === 'ascii') ranges.unshift({ range: [32, 126, 32] });

  const args = {
    size,
    bpp: 4,
    format: 'lvgl',
    output: outPath,
    lv_font_name: fontName,
    lv_include: 'lvgl.h',
    no_compress: true,
    no_prefilter: true,
    no_kerning: true,
    font: [{ source_path: fontPath, source_bin, ranges }],
    opts_string: `size=${size} bpp=4 symbols=${symbols.length} ascii=${asciiOnly === 'ascii'}`,
  };

  const files = await convert(args);
  for (const [filename, data] of Object.entries(files)) {
    fs.mkdirSync(path.dirname(filename), { recursive: true });
    fs.writeFileSync(filename, data);
    console.log(`wrote ${filename} (${data.length} bytes)`);
  }
}

main().catch((err) => {
  console.error(err && err.stack ? err.stack : err);
  process.exit(1);
});
