import {Engine} from '../common/engine';
import {NUM} from '../common/query_result';
import {
  initWasm,
  resetEngineWorker,
  WasmEngineProxy,
} from '../common/wasm_engine_proxy';

beforeAll(() => {
  const workerThreads = require('worker_threads');
  window.MessageChannel = workerThreads.MessageChannel;
  window.Worker = workerThreads.Worker;
  initWasm('./ui/dist_version/');
});

function initEngine(): Engine {
  const port = resetEngineWorker();
  return new WasmEngineProxy('test', port);
}

test('engine works', async () => {
  const engine = initEngine();
  const result = await engine.query('SELECT COUNT() as count FROM SLICE');
  const response = result.firstRow({
    'count': NUM,
  });

  expect(response.count).toEqual(10);
});
