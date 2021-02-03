// Copyright (C) 2021 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

'use strict';

const child_process= require('child_process');
const path = require('path');
var fs = require("fs");
const { isAwaitExpression } = require('typescript');
const { exception } = require('console');

const UI_DIR = __dirname;
const ROOT_DIR = path.dirname(UI_DIR);
const OUT_DIR = path.join(ROOT_DIR, 'out', 'ui');
const OUT_TSC_DIR = path.join(OUT_DIR, 'intermediates');
const OUT_GEN_DIR = path.join(OUT_DIR, 'intermediates', 'gen');

const WASM_MODULES = [ 'trace_processor', 'trace_to_text']
const JS_BUNDLES = ['frontend', 'controller', 'engine'];

const rules = [
  {r: /ui\/src\/assets\/((.*)[.]png)/, f: copyAssets},
  {r: /buildtools\/typefaces\/(.+[.]woff2)/, f: copyAssets},
  {r: /buildtools\/catapult_trace_viewer\/(.+(js|html))/, f: copyAssets},
  {r: /ui\/src\/assets\/.+[.]scss/, f: compileScss},
  {r: /protos\/.*[.]proto/, f: compileProtos},
  {r: /ui\/src\/.+[.]ts/, f: () => {}},
  {r: /.+[.]stamp/, f: () => {}},
];

function ensureDir(dirPath) {
  if (!fs.existsSync(dirPath))
    fs.mkdirSync(dirPath, {recursive: true});
  return dirPath;
}

let lastArgs = '';

function runNodeBin(module, args) {
  const modPath = path.join(UI_DIR, 'node_modules', '.bin', module);
  const nodeBin = path.join(ROOT_DIR, 'tools', 'node');
  args = [modPath].concat(args || []);
  const argsJson = JSON.stringify(args);
  if (lastArgs === argsJson) {
    return;  // TODO doesn't work for watch mode, dns.
  }
  lastArgs = argsJson;
  console.debug(nodeBin, args.join(' '));
  const proc = child_process.spawn(nodeBin, args, {cwd: OUT_DIR, stdio: ['ignore', 'inherit', 'inherit']});
  return new Promise((resolve, reject) => {
    proc.on('exit',  () =>  {
      if (proc.exitCode === 0) {
        resolve();
      } else {
        console.error(`${args.join(' ')} failed with code ${proc.exitCode}`);
        process.exit(1);
      }
    });
  });
}

function walk(dir, callback) {
  for (const child of fs.readdirSync(dir)) {
    const childPath = path.join(dir, child);
    if (fs.lstatSync(childPath).isDirectory()) {
      walk(childPath, callback);
    } else {
      callback(childPath);
    }
  }
}


function copyAssets(src, groups) {
  copySync(src, path.join(OUT_DIR, 'assets', groups[1]));
}

// TODO get rid of awaits and use sync for everything.
async function compileScss() {
  // We don't care which sub .scss was touched, always recompile the root.
  const src = path.join(ROOT_DIR, 'ui/src/assets/perfetto.scss');
  const dst = path.join(OUT_DIR, 'assets/perfetto.scss');
  await runNodeBin('node-sass', ['--quiet', src, dst]);
}

async function compileProtos() {
  // We don't care which sub .proto was touched, always recompile the root.
  const inputs = [
    'protos/perfetto/trace_processor/trace_processor.proto',
    'protos/perfetto/common/trace_stats.proto',
    'protos/perfetto/common/tracing_service_capabilities.proto',
    'protos/perfetto/config/perfetto_config.proto',
    'protos/perfetto/ipc/consumer_port.proto',
    'protos/perfetto/ipc/wire_protocol.proto',
    'protos/perfetto/metrics/metrics.proto',
  ]
  ensureDir(OUT_GEN_DIR);
  const dstJs = path.join(OUT_GEN_DIR, 'protos.js');
  const args = ['--force-number', '-t', 'static-module', '-w', 'commonjs',
    '-p', ROOT_DIR, '-o', dstJs].concat(inputs);
  await runNodeBin('pbjs', args);

  const dstTs = path.join(OUT_GEN_DIR, 'protos.d.ts')
  await runNodeBin('pbts', ['-p', ROOT_DIR, '-o', dstTs, dstJs]);
}

async function compileTypescript() {
  const args = ['--project', UI_DIR, '--outDir', ensureDir(OUT_TSC_DIR), '--preserveWatchOutput']
  await runNodeBin('tsc', args);
}


async function compileServiceWorkerTs() {
  const args = ['--project', path.join(UI_DIR, 'src/service_worker'), '--outDir', ensureDir(OUT_TSC_DIR), '--preserveWatchOutput']
  await runNodeBin('tsc', args);
}

// path is always relative to the //ui src folder.
function processFile(absPath) {
  console.assert(fs.existsSync(absPath));
  console.assert(path.isAbsolute(absPath));
  const normPath = path.relative(ROOT_DIR, absPath);
  for (const rule of rules) {
    const match = rule.r.exec(normPath);
    if (!match || match[0] !== normPath)
      continue;
    rule.f(absPath, match);
    return;
  }
  console.debug('No match for', normPath);
}

function processDir(dir) {
  const absDir = path.isAbsolute(dir) ? dir : path.join(ROOT_DIR, dir);
  // Add a fs watch if in watch mode.
  if (false) {
    fs.watch(absDir, {recursive: true}, (_eventType, filePath) => {
      if (fs.existsSync(filePath))
        processFile(filePath);
    });
  }
  // Scan all files.
  walk(absDir, processFile);
}

function runSync(cmd, args) {
  console.debug(cmd, args.join(' '));
  const p = child_process.spawnSync(cmd, args, {stdio: 'inherit'});
  if (p.status !== 0) {
    console.error(`${cmd} ${args.join(' ')} failed with code ${p.status}`);
    process.exit(1);
  }
}

function genVersion() {
  const cmd = path.join(ROOT_DIR, 'tools/write_version_header.py');
  const args = [
    '--changelog',
    path.join(ROOT_DIR, 'CHANGELOG'),
    '--ts_out',
    path.join(OUT_GEN_DIR, 'perfetto_version.ts')
  ]
  runSync(cmd, args)
}

function mkSymlinkSync(src, dst) {
  try {
    fs.unlinkSync(dst);
  } catch {};
  fs.symlinkSync(src, dst);
}

function updateSymilnks() {
  mkSymlinkSync(OUT_DIR, path.join(UI_DIR, 'dist'));
  mkSymlinkSync(OUT_GEN_DIR, path.join(UI_DIR, 'src/gen'));

  // const tscGen = ensureDir(path.join(OUT_TSC_DIR, 'gen'));
  // mkSymlinkSync(OUT_GEN_DIR, tscGen);
}

function copySync(src, dst) {
  ensureDir(path.dirname(dst));
  console.debug(path.relative(ROOT_DIR, src), '->', path.relative(ROOT_DIR, dst));
  fs.copyFileSync(src, dst);
}

function buildWasm() {
  // TODO ninja
  const buildDir = path.join(ROOT_DIR, 'out', 'mac_release');  // TODO
  for (const wasmMod of WASM_MODULES) {
    let wasmOutDir = path.join(buildDir, 'wasm');
    for (const ext of ['.wasm', '.map']) {
      const src = `${wasmOutDir}/${wasmMod}${ext}`;
      if (ext === '.map' && !fs.existsSync(src)) continue;
      copySync(src, path.join(OUT_DIR, wasmMod + ext));
    }
    for (const ext of ['.js', '.d.ts']) {
      copySync(`${wasmOutDir}/${wasmMod}${ext}`,
               path.join(OUT_GEN_DIR, wasmMod + ext));
    }
  }
}

async function bundleJs(bundle) {
  const src = path.join(OUT_TSC_DIR, bundle, 'index.js');
  const dst = path.join(OUT_DIR, `${bundle}_bundle.js`);
  const cfg = path.join(UI_DIR, 'rollup.config.js')
  const args = ['-c', cfg, src, '-o', dst, '-f', 'iife', '-m', '--silent']
  await runNodeBin('rollup', args);
  await runNodeBin('sorcery', ['-i', dst]);
}

function genServiceWorkerMap() {
  // TODO exclude stale SW files.
  // TODO make exlplicit dist dir.
  const distFiles = [];
  walk(OUT_DIR, f => {
    if (f.startsWith(OUT_TSC_DIR)) return;
    distFiles.push(f);
  });
  const dst = path.join(OUT_TSC_DIR, 'dist_file_map.ts');
  const cmd = 'python3';
  const args = [
    path.join(ROOT_DIR, 'gn/standalone/write_ui_dist_file_map.py'),
    '--out',
    dst,
    '--strip',
    OUT_DIR,
  ].concat(distFiles);
  runSync(cmd, args);
}

async function main() {
  ensureDir(OUT_DIR);
  process.chdir(OUT_DIR);
  updateSymilnks();

  processDir('ui/src/assets');
  processDir('buildtools/typefaces');
  processDir('buildtools/catapult_trace_viewer');
  await compileProtos();
  await genVersion();
  await buildWasm();
  await compileTypescript();

  for (const bundle of JS_BUNDLES)
    await bundleJs(bundle);

  await genServiceWorkerMap();
  compileServiceWorkerTs();
  // await bundleJs('service_worker');


  // TODO dist map.

  // runNodeBin('tsc', ['--aaaa']);
  // processFile('src/assets/logo-3d.png');
  // fs.watch(UI_DIR, {recursive: true}, (eventType, filePath) => {
  //   if (fs.existsSync(filePath))
  //     processFile(filePath);
  // });
}

main();