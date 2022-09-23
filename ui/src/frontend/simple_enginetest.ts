import {Engine} from '../common/engine';
import {HttpRpcEngine} from '../common/http_rpc_engine';
import {NUM} from '../common/query_result';

function initEngine(): Engine {
  const engine = new HttpRpcEngine('test');
  engine.errorHandler = (err) => {
    throw err;
  };
  return engine;
}

test('engine works', async () => {
  const engine = initEngine();

  const result = await engine.query('SELECT COUNT() as count FROM SLICE');
  const response = result.firstRow({
    'count': NUM,
  });

  expect(response.count).toEqual(10);
}, 10000);
