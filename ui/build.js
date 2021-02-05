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
const pjoin = path.join;

const ROOT_DIR = path.dirname(__dirname);  // The repo root.

const cfg = {
  watch: false,
  verbose: false,
  debug: false,
  startHttpServer: false,
  wasmModules: ['trace_processor', 'trace_to_text'],
  // These will be changed by the main after cmdline parsing.
  outDir: pjoin(ROOT_DIR, 'out/ui'),
  outDistDir: '',  // The final output directory.
  outTscDir: '',   // The intermediate dir where typescript transpiled JS go.
  outGenDir: '',   // The intermediate dir where generated js (e.g., protos) go.
};

const RULES = [
  {r: /ui\/src\/assets\/(index.html)/, f: copyIntoDist},
  {r: /ui\/src\/assets\/((.*)[.]png)/, f: copyAssets},
  {r: /buildtools\/typefaces\/(.+[.]woff2)/, f: copyAssets},
  {r: /buildtools\/catapult_trace_viewer\/(.+(js|html))/, f: copyAssets},
  {r: /ui\/src\/assets\/.+[.]scss/, f: compileScss},
  {r: /protos\/.*[.]proto/, f: compileProtos},
  {r: /.*\/map\/(\w+_bundle.*)/, f: copyIntoDist},
  {r: /ui\/src\/.+[.]ts/, f: () => {}},
  {r: /.+[.](stamp|gitignore)/, f: () => {}},
];

let tasks = [];
let tasksTot = 0, tasksRan = 0;
let serverStarted = false;

function main() {
  const parser = new argparse.ArgumentParser();
  parser.addArgument('--out', {help: 'Output directory'});
  parser.addArgument(['--watch', '-w'], {action: 'storeTrue'});
  parser.addArgument(['--serve', '-s'], {action: 'storeTrue'});
  parser.addArgument(['--verbose', '-v'], {action: 'storeTrue'});
  parser.addArgument(['--no-clean', '-n'], {action: 'storeTrue'});
  parser.addArgument(['--no-wasm', '-W'], {action: 'storeTrue'});

  const args = parser.parseArgs();
  const clean = !args.no_clean;
  cfg.outDir = ensureDir(args.out || cfg.outDir);
  cfg.outUiDir = ensureDir(pjoin(cfg.outDir, 'ui'), clean);
  cfg.outDistDir = ensureDir(pjoin(cfg.outUiDir, 'dist'));
  cfg.outTscDir = ensureDir(pjoin(cfg.outUiDir, 'tsc'));
  cfg.outGenDir = ensureDir(pjoin(cfg.outUiDir, 'tsc/gen'));
  cfg.watch = !!args.watch;
  cfg.verbose = !!args.verbose;
  cfg.startHttpServer = args.serve;

  // Check that deps are current before starting.
  const installBuildDeps = pjoin(ROOT_DIR, 'tools/install-build-deps');
  const depsArgs = ['--check-only', pjoin(cfg.outDir, '.check_deps'), '--ui'];
  exec(installBuildDeps, depsArgs, /*sync=*/ true);

  console.log('Entering', cfg.outDir);
  process.chdir(cfg.outDir);

  if (!args.no_wasm) buildWasm();

  updateSymilnks();
  processDir('ui/src/assets');
  processDir('buildtools/typefaces');
  processDir('buildtools/catapult_trace_viewer');
  compileProtos();
  genVersion();
  compileTs('ui', cfg.watch);
  bundleJs('rollup.config.js', cfg.watch);

  if (!cfg.watch) {
    // Maintaining the service worker in watch mode is too convoluted as it
    // needs to be constantly updated on every source change.
    addTask(genServiceWorkerMap);
    compileTs('ui/src/service_worker');
    bundleJs('rollup-serviceworker.config.js');
  }
}

// -----------
// Build rules
// -----------

function copyIntoDist(src, dst) {
  addTask(cp, [src, pjoin(cfg.outDistDir, dst)]);
}

function copyAssets(src, dst) {
  addTask(cp, [src, pjoin(cfg.outDistDir, 'assets', dst)]);
}

function compileScss() {
  const src = pjoin(ROOT_DIR, 'ui/src/assets/perfetto.scss');
  const dst = pjoin(cfg.outDistDir, 'perfetto.css');
  addTask(execNode, ['node-sass', ['--quiet', src, dst]]);
}

function compileProtos() {
  const inputs = [
    'protos/perfetto/trace_processor/trace_processor.proto',
    'protos/perfetto/common/trace_stats.proto',
    'protos/perfetto/common/tracing_service_capabilities.proto',
    'protos/perfetto/config/perfetto_config.proto',
    'protos/perfetto/ipc/consumer_port.proto',
    'protos/perfetto/ipc/wire_protocol.proto',
    'protos/perfetto/metrics/metrics.proto',
  ];
  const dstJs = pjoin(cfg.outGenDir, 'protos.js');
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

  const dstTs = pjoin(cfg.outGenDir, 'protos.d.ts');
  const pbtsArgs = ['-p', ROOT_DIR, '-o', dstTs, dstJs];
  addTask(execNode, ['pbts', pbtsArgs]);
}

function genVersion() {
  const cmd = 'python3';
  const args = [
    pjoin(ROOT_DIR, 'tools/write_version_header.py'),
    '--changelog',
    pjoin(ROOT_DIR, 'CHANGELOG'),
    '--ts_out',
    pjoin(cfg.outGenDir, 'perfetto_version.ts')
  ]
  addTask(exec, [cmd, args, /*sync=*/ true]);
}

function updateSymilnks() {
  mkSymlinkSync(cfg.outUiDir, pjoin(ROOT_DIR, 'ui/out'));
  mkSymlinkSync(
      pjoin(ROOT_DIR, 'ui/node_modules'), pjoin(cfg.outTscDir, 'node_modules'))
}

function buildWasm() {
  const gnArgs = ['gen', `--args=is_debug=${cfg.debug}`, cfg.outDir];
  addTask(exec, [pjoin(ROOT_DIR, 'tools/gn'), gnArgs, /*sync=*/ true]);

  const ninjaArgs = ['-C', cfg.outDir]
  ninjaArgs.push(...cfg.wasmModules.map(x => `${x}_wasm`));
  addTask(exec, [pjoin(ROOT_DIR, 'tools/ninja'), ninjaArgs, /*sync=*/ true]);

  const wasmOutDir = pjoin(cfg.outDir, 'wasm');
  for (const wasmMod of cfg.wasmModules) {
    // The .wasm file goes directly into the dist dir (also .map in debug)
    for (const ext of ['.wasm'].concat(cfg.debug ? ['.map'] : [])) {
      const src = `${wasmOutDir}/${wasmMod}${ext}`;
      addTask(cp, [src, pjoin(cfg.outDistDir, wasmMod + ext)]);
    }
    // The .js / .ts go into intermediates, they will be bundled by rollup.
    for (const ext of ['.js', '.d.ts']) {
      const fname = `${wasmMod}${ext}`;
      addTask(cp, [pjoin(wasmOutDir, fname), pjoin(cfg.outGenDir, fname)]);
    }
  }
}

function compileTs(project, watch) {
  const args = [
    '--project',
    pjoin(ROOT_DIR, project),
    '--outDir',
    cfg.outTscDir,
  ];
  if (watch) {
    args.push('--watch', '--preserveWatchOutput');
    addTask(execNode, ['tsc', args, /*sync=*/ false]);
  } else {
    addTask(execNode, ['tsc', args]);
  }
}

function bundleJs(cfgName, watch) {
  const rcfg = pjoin(ROOT_DIR, 'ui/config', cfgName)
  const args = ['-c', rcfg].concat(cfg.verbose ? [] : ['--silent']);

  if (watch) {
    args.push('--watch', '--waitForBundleInput', '--no-watch.clearScreen');
    addTask(execNode, ['rollup', args, /*sync=*/ false]);
  } else {
    addTask(execNode, ['rollup', args]);
  }
}

function genServiceWorkerMap() {
  const distFiles = [];
  walk(cfg.outDistDir, f => distFiles.push(f));
  const dst = pjoin(cfg.outGenDir, 'dist_file_map.ts');
  const cmd = 'python3';
  const args = [
    pjoin(ROOT_DIR, 'gn/standalone/write_ui_dist_file_map.py'),
    '--out',
    dst,
    '--strip',
    cfg.outDistDir,
  ].concat(distFiles);
  exec(cmd, args, /*sync=*/ true);
}

function startServer() {
  liveServer.start({
    port: 10000,
    host: '127.0.0.1',
    root: cfg.outDistDir,
    open: false,  // When false, it won't load your browser by default.
    mount: [],
    logLevel: 2,  // 0 = errors only, 1 = some, 2 = lots
  });
}


// -----------------------
// Task chaining functions
// -----------------------

function addTask(func, args) {
  const task = new Task(func, args);
  for (const t of tasks) {
    if (t.identity === task.identity) {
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
    const ts = `[${(new Date()).toLocaleTimeString()}]`;
    console.log(`${ts} [${++tasksRan}/${tasksTot}] ${task.description}`);
    task.func.apply(/*this=*/ undefined, task.args);
  }
  // Start the web server once reaching quiescence.
  if (tasks.length === 0 && !serverStarted && cfg.startHttpServer) {
    serverStarted = true;
    startServer();
  }
}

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
  if (cfg.verbose) console.log('No match for', normPath);
}

function processDir(dir, regex) {
  const filterFn = regex ? absPath => regex.test(absPath) : () => true;
  const absDir = path.isAbsolute(dir) ? dir : pjoin(ROOT_DIR, dir);
  // Add a fs watch if in watch mode.
  if (cfg.watch) {
    fs.watch(absDir, {recursive: true}, (_eventType, fileName) => {
      const filePath = pjoin(absDir, fileName);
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

// ------------------------------------------
// File system & subprocess utility functions
// ------------------------------------------

class Task {
  constructor(func, args) {
    this.func = func;
    this.args = args || [];
    // |identity| is used to dedupe identical tasks in the queue.
    this.identity = JSON.stringify([this.func.name, this.args]);
  }

  get description() {
    let ret = this.func.name;
    const flattenedArgs = [].concat.apply([], this.args);
    if (this.func.name.startsWith('exec') && flattenedArgs.length > 0) {
      ret = `${flattenedArgs[0]}`;
    }
    for (const arg of flattenedArgs) {
      if (`${arg}`.startsWith(cfg.outDir)) {
        ret += ' ' + path.relative(cfg.outDir, arg);
      }
    }
    return ret;
  }
}

function walk(dir, callback) {
  for (const child of fs.readdirSync(dir)) {
    const childPath = pjoin(dir, child);
    if (fs.lstatSync(childPath).isDirectory()) {
      walk(childPath, callback);
    } else {
      callback(childPath);
    }
  }
}

function ensureDir(dirPath, clean) {
  const exists = fs.existsSync(dirPath);
  if (exists && clean) {
    console.log('rm', dirPath);
    fs.rmSync(dirPath, {recursive: true});
  }
  if (!exists || clean) fs.mkdirSync(dirPath, {recursive: true});
  return dirPath;
}

function cp(src, dst) {
  ensureDir(path.dirname(dst));
  if (cfg.verbose) {
    console.log(
        'cp', path.relative(ROOT_DIR, src), '->', path.relative(ROOT_DIR, dst));
  }
  fs.copyFileSync(src, dst);
}

function mkSymlinkSync(src, dst) {
  try {
    fs.unlinkSync(dst);
  } catch {
  }
  fs.symlinkSync(src, dst);
}

function exec(cmd, args, sync) {
  if (cfg.verbose) console.log(`${cmd} ${args.join(' ')}\n`);
  const opts = {cwd: cfg.outDir, stdio: ['ignore', 'inherit', 'inherit']};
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
  const modPath = pjoin(ROOT_DIR, 'ui/node_modules/.bin', module);
  const nodeBin = pjoin(ROOT_DIR, 'tools/node');
  args = [modPath].concat(args || []);
  const argsJson = JSON.stringify(args);
  return exec(nodeBin, args, sync);
}

main();
