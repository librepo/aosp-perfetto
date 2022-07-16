import { Engine } from "./engine";
import { NUM_NULL } from "./query_result";

export async function getArgsSetIdFromSliceId(engine: Engine, tableName: string, sliceId: number): Promise<number | null> {
  const query = await engine.query(`
  select
    arg_set_id as argSetId
  from ${tableName}
  where id=${sliceId}
  `);

  const it = query.iter({
    argSetId: NUM_NULL,
  });

  if (it.valid()) {
    return it.argSetId;
  }
  return null;
}
