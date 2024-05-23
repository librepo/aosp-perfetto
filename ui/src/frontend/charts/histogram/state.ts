import {raf} from '../../../core/raf_scheduler';
import {Engine} from '../../../public';
import {Row} from '../../../trace_processor/query_result';

interface ChartConfig {
  binAxisType?: 'nominal' | 'quantitative';
  binAxis: 'x' | 'y';
  countAxis: 'x' | 'y';
  sort: string;
  isBinned: boolean;
}

export class HistogramState {
  private readonly columnExpr: string;
  private readonly engine: Engine;
  private readonly query: string;

  data?: Row[];
  chartConfig: ChartConfig;

  get isLoading() {
    return this.data === undefined;
  }

  constructor(engine: Engine, query: string, column: string) {
    this.engine = engine;
    this.query = query;
    this.columnExpr = column;

    this.chartConfig = {
      binAxis: 'x',
      countAxis: 'y',
      sort: 'false',
      isBinned: true,
    };

    this.getData();
  }

  async getData() {
    const res = await this.engine.query(this.query);

    const rows: Row[] = [];

    for (const it = res.iter({}); it.valid(); it.next()) {
      const rowVal = it.get(this.columnExpr);

      if (this.chartConfig.binAxisType === undefined) {
        this.chartConfig.binAxisType =
          typeof rowVal === 'bigint' ? 'quantitative' : 'nominal';
      }

      rows.push({
        [this.columnExpr]: rowVal,
      });
    }

    this.data = rows;

    if (this.chartConfig.binAxisType === 'nominal') {
      this.chartConfig.binAxis = 'y';
      this.chartConfig.countAxis = 'x';
      this.chartConfig.sort = `{
          "op": "count",
          "order": "descending"
        }`;
      this.chartConfig.isBinned = false;
    }

    raf.scheduleFullRedraw();
  }
}
