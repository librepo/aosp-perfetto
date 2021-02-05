#!/bin/sh
':'  //; # The line below is both JS and sh valid syntax. It ensures that when
':'  //; # running directly build.js, it gets run with our copy of node.
':'  //; "exec" "`dirname $0`/../tools/node" "$0" "$@"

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

const child_process = require('child_process');
const path = require('path');
const fs = require('fs');
const liveServer = require('live-server');
const argparse = require('argparse');

const ROOT_DIR = path.dirname(__dirname);  // The repo root.
let OUT_DIR;
let OUT_INT_DIR;
let OUT_TSC_DIR;
let OUT_GEN_DIR;
let OUT_BUNDLE_DIR;
let OUT_MAP_DIR;
let WATCH = false;

const WASM_MODULES = ['trace_processor', 'trace_to_text'];
const JS_BUNDLES = ['frontend', 'controller', 'engine'];

const RULES = [
  {r: /ui\/src\/assets\/(index.html)/, f: copyIntoRoot},
  {r: /ui\/src\/assets\/((.*)[.]png)/, f: copyAssets},
  {r: /buildtools\/typefaces\/(.+[.]woff2)/, f: copyAssets},
  {r: /buildtools\/catapult_trace_viewer\/(.+(js|html))/, f: copyAssets},
  {r: /ui\/src\/assets\/.+[.]scss/, f: compileScss},
  {r: /protos\/.*[.]proto/, f: compileProtos},
  {r: /.*\/bundles\/\w+_bundle[.]js/, f: sorcery},
  {r: /.*\/map\/(\w+_bundle.*)/, f: copyIntoRoot},
  {r: /ui\/src\/.+[.]ts/, f: () => {}},
  {r: /.+[.](stamp|gitignore)/, f: () => {}},
];

let tasks = [];
let tasksTot = 0, tasksRan = 0;
let serverStarted = false;

function ensureDir(dirPath) {
  if (!fs.existsSync(dirPath)) fs.mkdirSync(dirPath, {recursive: true});
  return dirPath;
}

class Task {
  constructor(func, args) {
    this.func = func;
    this.args = args || [];
    this.hash = JSON.stringify([this.func.name].concat(this.args));
  }
  run() {
    this.func.apply(/*this=*/ undefined, this.args);
  }
}

function exec(cmd, args, sync) {
  console.debug(cmd, args.join(' '));
  const opts = {cwd: OUT_DIR, stdio: ['ignore', 'inherit', 'inherit']};
  const checkExitCode = code => {
    if (code !== 0) {
      console.error(`${cmd} ${args.join(' ')} failed with code ${code}`);
      process.exit(1);
    }
  };
  if (sync) {
    checkExitCode(child_process.spawnSync(cmd, args, opts).status);
  } else {
    const proc = child_process.spawn(cmd, args, opts);
    return new Promise((resolve, _reject) => {
      proc.on('exit', () => {
        checkExitCode(proc.exitCode);
        resolve();
      });
    });
  }
}

function execNode(module, args, sync) {
  sync = sync === undefined ? true : sync;
  const modPath = path.join(ROOT_DIR, 'ui/node_modules/.bin', module);
  const nodeBin = path.join(ROOT_DIR, 'tools/node');
  args = [modPath].concat(args || []);
  const argsJson = JSON.stringify(args);
  return exec(nodeBin, args, sync);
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


function copyIntoRoot(src, dst) {
  addTask(copySync, [src, path.join(OUT_DIR, dst)]);
}

function copyAssets(src, dst) {
  addTask(copySync, [src, path.join(OUT_DIR, 'assets', dst)]);
}

function compileScss() {
  // We don't care which sub .scss was touched, always recompile the root.
  const src = path.join(ROOT_DIR, 'ui/src/assets/perfetto.scss');
  const dst = path.join(OUT_DIR, 'perfetto.css');
  addTask(execNode, ['node-sass', ['--quiet', src, dst]]);
}

function compileProtos() {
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
  const pbjsArgs = [
    '--force-number',
    '-t',
    'static-module',
    '-w',
    'commonjs',
    '-p',
    ROOT_DIR,
    '-o',
    dstJs
  ].concat(inputs);
  addTask(execNode, ['pbjs', pbjsArgs]);

  const dstTs = path.join(OUT_GEN_DIR, 'protos.d.ts');
  const pbtsArgs = ['-p', ROOT_DIR, '-o', dstTs, dstJs];
  addTask(execNode, ['pbts', pbtsArgs]);
}

function addTask(func, args) {
  const task = new Task(func, args);
  for (const t of tasks) {
    if (t.hash === task.hash) {
      return;
    }
  }
  tasks.push(task);
  setTimeout(runTasks, 0);
}

function runTasks() {
  const snapTasks = tasks.splice(0);  // snap = std::move(tasks).
  tasksTot += snapTasks.length;
  for (const task of snapTasks) {
    console.log(`[${++tasksRan}/${tasksTot}]: ${task.hash.substr(0, 50)}`);
    task.run();
  }
  // Start the web server once reaching quiescence.
  if (tasks.length === 0 && !serverStarted) {
    serverStarted = true;
    startServer();
  }
}

// path is always relative to the //ui src folder.
function processFile(absPath) {
  console.assert(fs.existsSync(absPath));
  console.assert(path.isAbsolute(absPath));
  const normPath = path.relative(ROOT_DIR, absPath);
  for (const rule of RULES) {
    const match = rule.r.exec(normPath);
    if (!match || match[0] !== normPath) continue;
    const captureGroup = match.length > 1 ? match[1] : undefined;
    rule.f(absPath, captureGroup);
    return;
  }
  console.debug('No match for', normPath);
}

function processDir(dir, regex) {
  const filterFn = regex ? absPath => regex.test(absPath) : () => true;
  const absDir = path.isAbsolute(dir) ? dir : path.join(ROOT_DIR, dir);
  // Add a fs watch if in watch mode.
  if (WATCH) {
    fs.watch(absDir, {recursive: true}, (_eventType, fileName) => {
      const filePath = path.join(absDir, fileName);
      if (!filterFn(filePath)) return;
      console.log('File change detected', _eventType, filePath);  // DNS
      if (fs.existsSync(filePath)) processFile(filePath, filterFn);
    });
  }
  // Scan all files.
  walk(absDir, f => {
    if (filterFn(f)) processFile(f);
  });
}

function genVersion() {
  const cmd = 'python3';
  const args = [
    path.join(ROOT_DIR, 'tools/write_version_header.py'),
    '--changelog',
    path.join(ROOT_DIR, 'CHANGELOG'),
    '--ts_out',
    path.join(OUT_GEN_DIR, 'perfetto_version.ts')
  ]
  addTask(exec, [cmd, args, /*sync=*/ true]);
}

function mkSymlinkSync(src, dst) {
  try {
    fs.unlinkSync(dst);
  } catch {
  }
  fs.symlinkSync(src, dst);
}

function updateSymilnks() {
  mkSymlinkSync(OUT_DIR, path.join(ROOT_DIR, 'ui/dist'));
  mkSymlinkSync(OUT_GEN_DIR, path.join(ROOT_DIR, 'ui/src/gen'));

  ensureDir(OUT_TSC_DIR);
  mkSymlinkSync(
      path.join(ROOT_DIR, 'ui/node_modules'),
      path.join(OUT_TSC_DIR, 'node_modules'))
}

function copySync(src, dst) {
  ensureDir(path.dirname(dst));
  console.debug(
      path.relative(ROOT_DIR, src), '->', path.relative(ROOT_DIR, dst));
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
      addTask(copySync, [src, path.join(OUT_DIR, wasmMod + ext)]);
    }
    for (const ext of ['.js', '.d.ts']) {
      const args = [
        `${wasmOutDir}/${wasmMod}${ext}`,
        path.join(OUT_GEN_DIR, wasmMod + ext)
      ];
      addTask(copySync, args);
    }
  }
}

function compileTs(project, watch) {
  const args = [
    '--project',
    path.join(ROOT_DIR, project),
    '--outDir',
    ensureDir(OUT_TSC_DIR),
  ];
  if (watch) {
    args.push('--watch', '--preserveWatchOutput');
    addTask(execNode, ['tsc', args, /*sync=*/ false]);
  } else {
    addTask(execNode, ['tsc', args]);
  }
}

function bundleJs(bundle, jsEntryPoint, bundledJsOut, watch) {
  ensureDir(OUT_BUNDLE_DIR);
  const src = path.join(OUT_TSC_DIR, bundle, jsEntryPoint);
  const dst = path.join(OUT_BUNDLE_DIR, bundledJsOut);
  const cfg = path.join(ROOT_DIR, 'ui/rollup.config.js')
  const args = ['-c', cfg, src, '-o', dst, '-f', 'iife', '-m', '--silent'];

  if (watch) {
    args.push('--watch', '--no-watch.clearScreen', '--watch.include', src);
    addTask(execNode, ['rollup', args, /*sync=*/ false]);
  } else {
    addTask(execNode, ['rollup', args]);
    addTask(sorcery, [dst]);
  }
}

function execSorcery(src) {
  // Sorcery mangles the .js.map file but, as a side-effect, touches the
  // timestamp of the .js file as well (even if it doesn't change its contents).
  // That would cause a feedback loop in the fs watcher. We break the loop by
  // asking sorcery to emit the new .js and .js.map in an intermediate directory
  // and copy over onyl the .map file.
  ensureDir(OUT_MAP_DIR);
  const baseName = path.basename(src);
  const tmpFile = path.join(OUT_MAP_DIR, baseName);
  execNode('sorcery', ['-i', src, '-o', tmpFile]);
  copySync(tmpFile + '.map', path.join(OUT_DIR, baseName + '.map'));
  console.error('-------');  // DNS
}

function sorcery(src) {
  addTask(execSorcery, [src]);
}

function genServiceWorkerMap() {
  // TODO exclude stale SW files.
  // TODO make exlplicit dist dir.
  const distFiles = [];
  walk(OUT_DIR, f => {
    if (f.startsWith(OUT_TSC_DIR)) return;
    distFiles.push(f);
  });
  const dst = path.join(OUT_GEN_DIR, 'dist_file_map.ts');
  const cmd = 'python3';
  const args = [
    path.join(ROOT_DIR, 'gn/standalone/write_ui_dist_file_map.py'),
    '--out',
    dst,
    '--strip',
    OUT_DIR,
  ].concat(distFiles);
  addTask(exec, [cmd, args, /*sync=*/ true]);
}

function startServer() {
  liveServer.start({
    port: 10000,
    host: '127.0.0.1',
    root: OUT_DIR,
    ignore: OUT_INT_DIR,
    open: false,  // When false, it won't load your browser by default.
    mount: [],
    logLevel: 2,  // 0 = errors only, 1 = some, 2 = lots
  });
}

function main() {
  const parser = new argparse.ArgumentParser();
  parser.addArgument('--out', {help: 'Output directory'});
  parser.addArgument('--watch', {action: 'storeTrue'});
  const args = parser.parseArgs();
  OUT_DIR = args.out || path.join(ROOT_DIR, 'out/ui');
  OUT_INT_DIR = path.join(OUT_DIR, 'intermediates');
  OUT_TSC_DIR = path.join(OUT_INT_DIR, 'tsc');
  OUT_GEN_DIR = path.join(OUT_INT_DIR, 'tsc', 'gen');
  OUT_BUNDLE_DIR = path.join(OUT_INT_DIR, 'bundles');
  OUT_MAP_DIR = path.join(OUT_INT_DIR, 'map');

  WATCH = !!args.watch;

  console.log('Entering', OUT_DIR);
  process.chdir(ensureDir(OUT_DIR));

  updateSymilnks();

  processDir('ui/src/assets');
  processDir('buildtools/typefaces');
  processDir('buildtools/catapult_trace_viewer');
  compileProtos();
  genVersion();
  buildWasm();
  compileTs('ui');
  for (const bundle of JS_BUNDLES)
    bundleJs(bundle, 'index.js', `${bundle}_bundle.js`, args.watch);
  processDir(ensureDir(OUT_BUNDLE_DIR));  // For sorcery
  processDir(ensureDir(OUT_MAP_DIR));     // For final dist

  if (args.watch) {
    compileTs('ui', args.watch);
  } else {
    // genServiceWorkerMap();
    // compileTs('ui/src/service_worker');
    // bundleJs('service_worker', 'service_worker.js', 'service_worker.js');
  }
}

main();
