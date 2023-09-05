
const LOADING = Symbol("loading");
const DONE = Symbol("done");
const ERROR = Symbol("error");

const JUST_QUERY = "just-query";
const JUST_VIZ = "just-viz";
const BOTH = "both";
const LIGHT = "light";
const DARK = "dark";

const RESTORE = "restore";
const MAJOR = "major";
const MINOR = "minor";

const STARTED = "started";
const ENDED = "ended";
const ERRORED = "error";

function isError(o) {
  return o.status === ERROR;
}

function isDone(o) {
  return o.status === DONE;
}

function isLoading(o) {
  return o.status === LOADING;
}

function makeLoading() {
  return {status: LOADING};
}

function makeDone(data) {
  return {status: DONE, data};
}

function makeError(error) {
  return {status: ERROR, error};
}

function doneOr(r, otherwise) {
  if (isDone(r)) {
    return r.data;
  } else {
    return otherwise;
  }
}

function sleep(ms) {
  return new Promise((resolve, _) => {
    setTimeout(resolve, ms);
  });
}

//get size() {
//  if (this._size) {
//    return makeDone(this._size);
//  }
//  if (this._pending_size) {
//    return makeLoading();
//  }
//  this._pending_size = getSize();
//  this._pending_size.then((result) => {
//    this._size = result;
//  }).finally(() => {
//    this._pending_size = undefined;
//    m.redraw();
//  });
//  return makeLoading();
//}

// TODO:
// - mask
// - C++ backend
// - errors
// - syntax highlighting
// - magic table
// - pause/resume query
// - dispose cache items
// - history after xms inactivity
// - link idx to trace uuid
// - progressive filter
// - fancy query controls
// - fancy aggregations
// - roll over overview
// - roll over timeline
// - magic $trace object

class Result {
  constructor(sql) {
    this.sql = sql;
    this.data = [];
    this._columns = ["$idx"];
    this._traces = new Map();
    this._complete = false;
    this._pending_completes = [];
  }

  get traceCount() {
    return this._traces.size;
  }

  async run() {
    this.data = [];
    const seen = new Set();

    let token = undefined;

    do {
      const r = await m.request({
        url: "/query",
        method: "POST",
        params: {
          q: this.sql,
          token,
        },
      });

      token = r.token;

      for (const row of r.rows) {
        const idx = row["$idx"];
        switch (row["$meta"]) {
          case "START":
            this.traces.set(idx, {
              status: STARTED,
            });
            break;
          case "END":
            this.traces.get(idx).status = ENDED;
            break;
          case "ERROR":
            this.traces.get(idx).status = ERRORED;
            break;
          default:
            if (!seen.has(idx)) {
              seen.add(idx);
              for (const key of Object.keys(row)) {
                if (!this._columns.includes(key)) {
                  this._columns.push(key);
                }
              }
            }
            this.data.push(row)
            break;
        }
      }
    } while (token);

    this._complete = true;
    for (const f of this._pending_completes) {
      f();
    }
    this._pending_completes = [];
  }

  complete() {
    if (this._complete) {
      return Promise.resolve();
    }
    const p = new Promise((resolve, _) => {
      this._pending_completes.push(resolve);
    });
    return p;
  }

  get columns() {
    return this._columns;
  }

  get traces() {
    return this._traces;
  }

}

class Jobs {
  constructor() {
    this.jobs = new Set();
    this._succeeded = 0;
    this._total = 0;
    this._failed = 0;
    this._finished = 0;
  }

  track(job) {
    this._total += 1;
    this.jobs.add(job);
    job.then(() => {
      this._succeeded += 1;
    }).catch((err) => {
      console.error(err);
      this._failed += 1;
    }).finally(() => {
      this.jobs.delete(job);
      this._finished += 1;
      m.redraw();
    });
  }

  get inProgress() {
    return this.jobs.size;
  }

  get succeeded() {
    return this._succeeded;
  }

  get failed() {
    return this._failed;
  }

  get finished() {
    return this._finished;
  }

  get total() {
    return this._total;
  }
}

const jobs = new Jobs();

class Connection {
  constructor() {
    this._cache = new Map();
  }

  query(text) {
    const cacheKey = `====${text}`;
    const cached = this._cache.get(cacheKey);
    if (cached !== undefined) {
      return cached;
    }
    const result = new Result(text);
    this._cache.set(cacheKey, result);
    jobs.track(result.run());
    return result;
  }
}

const NumberWidget = {
  view({attrs}) {
    const result = attrs.result;
    if (isLoading(result)) {
      return m("span", "...");
    }
    if (isError(result)) {
      return m("span", result.error);
    }
    if (isDone(result)) {
      return m("span", result.data);
    }
  }
}

function * iter(n) {
  for (let i = 0; i<n; ++i) {
    yield i;
  }
}

const HEX = ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "a", "b", "c", "d", "e", "f"];

const Overview = {
  view({attrs}) {
    const {model} = attrs;
    const traces = model.traces;
    const sz = model.size;

    const per_row = 100;
    const per_letter = 15;
    const row_count = Math.ceil(sz / (per_row * per_letter));
    const letters = [];

    let done = false;
    for (let i = 0; i < row_count; ++i) {
      for (let j = 0; j < per_row && !done; ++j) {
        let count = 0;
        let errored = 0;
        for (let k = 0; k < per_letter; ++k) {
          const n = i * per_row * per_letter + j * per_letter + k;
          if (n >= sz) {
            done = true;
            break;
          }
          const trace = traces.get(i);
          count += 1;
          if (trace !== undefined && trace.status === ERRORED) {
            errored += 1;
          }
        }
        const clas = errored > 0 ? "error" : "";
        const l = HEX[count];
        letters.push(m("span", {class: clas}, l));
      }
      letters.push(m("span", "\n"));
    }


    return m(".overview.pane",
      m("pre", letters),
    );
  },
};


const Chevron = {
  view() {
    return m("svg.chevron", {
        width: "16",
        height: "16",
        viewBox: "0 0 16 16",
        fill: "none",
        xmlns:"http://www.w3.org/2000/svg"
      },
      m("path", {
        d: "M5 1L10.6869 7.16086C10.8637 7.35239 10.8637 7.64761 10.6869 7.83914L5 14",
        stroke: "currentColor",
        "stroke-width": "2",
        "stroke-linecap": "round",
      }),
    );
  }
};

const Filter = {
  view({attrs, children}) {
    const {onclick} = attrs;
    return m("a[href=#]", {onclick}, children);
  }
};

class Scaletto {
  static async create() {
    const conn = new Connection();
    const r = conn.query("select 1");
    await r.complete();
    const size = r.traceCount;
    return new Scaletto(conn, size);
  }

  constructor(conn, traceCount) {
    this.conn = conn;
    this._filters = [];
    this._traceCount = traceCount;
    this._query = localStorage.query || "";
    this._pending_query = this._query;
    this._viz = localStorage.viz || "";;
    this._pending_viz = this._viz;
    this._history = [];
    this.generation = 0;
    this.commitQuery();
    this.commitViz();
  }

  get history() {
    return this._history;
  }

  set filters(newFilters) {
    this._filters = newFilters;
  }

  get filters() {
    return this._filters;
  }

  get size() {
    return this._traceCount;
  }

  set query(newQuery) {
    this._pending_query = newQuery;
    this.checkpoint(MINOR);
  }

  get query() {
    return this._query;
  }

  commitQuery() {
    this._query = this._pending_query;
    this._result = this.conn.query(this.query, this._traceCount);
    localStorage.query = this._query;
    this.checkpoint(MAJOR);
  }

  get rows() {
    if (this._result === undefined) {
      return [];
    }
    return this._result.data;
  }

  get columns() {
    if (this._result === undefined) {
      return [];
    }
    return this._result.columns;
  }

  get traces() {
    if (this._result === undefined) {
      return [];
    }
    return this._result.traces;
  }

  set viz(newViz) {
    this._pending_viz = newViz;
    this.checkpoint(MINOR);
  }

  get viz() {
    return this._viz;
  }

  commitViz() {
    this._viz = this._pending_viz;
    localStorage.viz = this._viz;
    this.checkpoint(MAJOR);
  }

  checkpoint(kind) {
    const last = this._history[this._history.length-1];
    if (last !== undefined) {
      const vizSame = last.viz === this._pending_viz;
      const querySame = last.query === this._pending_query;
      if (vizSame && querySame) {
        return;
      }
    }
    if (kind === "RESTORE") {
      this.doCheckpoint(kind);
    }
    if (this._pending_checkpoint !== undefined) {
      return;
    }
    this._pending_checkpoint = setTimeout(() => {
      this.doCheckpoint(kind);
      this._pending_checkpoint = undefined;
    }, 1000);
  }

  doCheckpoint(kind) {
    this._history.push({
      model: this,
      query: this._pending_query,
      viz: this._pending_viz,
      kind,
      restore,
    });
  }

  restore(checkpointData) {
    this._pending_viz = checkpointData.viz;
    this._pending_query = checkpointData.query;
    this.checkpoint(RESTORE);
    this.commitQuery();
    this.commitViz();
    this.generation += 1;
  }

}

function restore() {
  this.model.restore(this);
}

class Bitmap {
  constructor(n) {
    this.size = n;
    this._data = Array.from(iter(n)).map(() => false);
  }

  set(i, value) {
    this._data[i] = value;
  }

  get(i) {
    return this._data[i];
  }
}

const ProgressiveFilter = {
  view({attrs}) {
    const {model} = attrs;

    return m(".progressive-filter.center.pane",
      m(Filter, {onclick: () => model.filters = []}, "∀", m(Chevron)),
      model.filters.map((f, i) => {
        return m(Filter, {onclick: () => model.filters = model.filters.slice(0, i) }, i, m(Chevron));
      }),
      m(Filter, {onclick: () => model.filters = model.filters.concat("mine") }, "+"),
    );
  }
};


class Settings {
  constructor() {
  }

  get liveViz() {
    return localStorage.liveViz === "true";
  }

  set liveViz(value) {
    localStorage.liveViz = value;
  }

  get liveQuery() {
    return localStorage.liveQuery === "true";
  }

  set liveQuery(value) {
    localStorage.liveQuery = value;
  }

  get layout() {
    return localStorage.layout;
  }

  set layout(value) {
    localStorage.layout = value;
  }

  get theme() {
    return localStorage.theme;
  }

  set theme(value) {
    localStorage.theme = value;
  }
}

const settings = new Settings();

const Checkbox = {
  view({attrs, children}) {
    const {rw} = attrs;
    return m("label",
      children,
      m("input[type=checkbox]", {
        checked: rw(),
        onchange: (e) => {
          rw(!rw());
        },
      }),
    );
  },
};

function toRw(o, key) {
  return (maybeNewValue) => {
    if (maybeNewValue === undefined) {
      return o[key];
    } else {
      o[key] = maybeNewValue;
    }
  };
}

const MetaControls = {
  view() {
    return m(".meta-controls.center.pane",
      m('',
        m(Checkbox, {rw: toRw(settings, "liveQuery")}, "Live query"),
        m(Checkbox, {rw: toRw(settings, "liveViz")}, "Live viz"),
      ),


      m('',
        m("button", {onclick: () => settings.theme = LIGHT}, "🌔"),
        m("button", {onclick: () => settings.theme = DARK}, "🌘"),

        m("span", "|"),

        m("button", {onclick: () => settings.layout = JUST_QUERY}, "✍️"),
        m("button", {onclick: () => settings.layout = BOTH}, "✍️📈"),
        m("button", {onclick: () => settings.layout = JUST_VIZ}, "📈"),
      ),

    );
  }
};

const HistoryItem = {
  view({attrs}) {
    const {checkpoint} = attrs;
    return m("span.history-item", {
      class: getHistoryClass(checkpoint),
      onclick: () => {
        checkpoint.restore();
      },
    });
  }
};

const History = {
  view({attrs}) {
    const {model} = attrs;
    return m(".history.center",
      model.history.map((checkpoint) => {
        return m(HistoryItem, {
          checkpoint,
        });
      }),
    );
  }
};


const QueryEditor = {
  view({attrs}) {
    const {model} = attrs;
    return m(".query-editor.pane",
      m(ed.Editor,
        {
          key: model.generation,
          initialText: model.query,

          onUpdate: (text) => {
            model.query = text;
            if (settings.liveQuery) {
              model.commitQuery();
              m.redraw();
            }
          },

          onExecute: (text) => {
            model.query = text;
            model.commitQuery();
            m.redraw();
          },
        }
      ),
    );
  }
};

const QueryResult = {
  view({attrs}) {
    const {model} = attrs;
    const columns = model.columns;
    const rows = model.rows;

    return m(".query-result.pane",
      m("table.query-result-content",
          m("thead", columns.map(col => {
            return m("th", col);
          })),
          rows.map(row => {
            return m("tr",
              columns.map(col => {
                return m("td", row[col]);
              }),
            );
          }),
      ),
    );
  }
};

const VizEditor = {
  view({attrs}) {
    const {model} = attrs;
    return m(".viz-editor.pane",
      m(ed.Editor, {
        key: model.generation,
        initialText: localStorage.viz || "",

        onUpdate: (text) => {
          model.viz = text;
          if (settings.liveViz) {
            model.commitViz();
            m.redraw();
          }
        },

        onExecute: (text) => {
          model.viz = text;
          model.commitViz();
          m.redraw();
        },

      }),
    );
  }
};

const VizResult = {

  oninit({attrs}) {
    const {model} = attrs;
    this.spec = model.viz;
    this.generation = 0;
  },

  onupdate({attrs}) {
    const {model} = attrs;
    if (this.spec !== model.viz) {
      this.generation += 1;
      this.spec = model.viz;
      m.redraw();
    }
  },

  view({attrs}) {
    const {model} = attrs;
    const data = model.rows;
    return m(".viz-result.pane",
      m(Vega, {key: this.generation, data, spec: this.spec}),
    );
  }

};

function getHistoryClass(checkpoint) {
  switch (checkpoint.kind) {
    case MAJOR:
      return "history-major";
    case RESTORE:
      return "history-restore";
    default:
      return "";
  }
}

function getLayoutClass() {
  switch (settings.layout) {
    case JUST_QUERY:
      return "home-just-query";
    case JUST_VIZ:
      return "home-just-viz";
    case BOTH:
      return "";
  }
}

function getThemeClass() {
  switch (settings.theme) {
    case DARK:
      return "home-dark";
    case LIGHT:
      return "";
  }
}



const Home = {
  oninit() {

    Scaletto.create().then((result) => {
      this.model = result;
    });
  },

  view(attrs) {
    const model = this.model;
    if (model === undefined) {
      return m('', 'Loading...');
    }
    const conn = this.conn;
    const traces = [];

    return m(".home",
      {
        class: getLayoutClass() + " " + getThemeClass(),
      },
      m("ul.status",
        m("li", "Loaded traces #", m(NumberWidget, {result: makeDone(model.size)})),
        m("li", "Pending jobs #", m(NumberWidget, {result: makeDone(jobs.inProgress)})),
      ),
      m(Overview, {model}),
      m(ProgressiveFilter, {model}),
      m(MetaControls, {model}),
      m(QueryEditor, {model}),
      m(QueryResult, {model}),
      m(VizEditor, {model}),
      m(VizResult, {model}),
      m(History, {model}),
    );
  },
};

const Vega = {

  oninit({attrs}) {
    this.data = attrs.data;
  },

  oncreate({attrs, dom}) {
    const {spec} = attrs;
    let j = {};
    try {
      j = JSON.parse(spec);
    } catch (e) {
      return;
    }
    vegaEmbed(dom, j).then(result => {
      this.viz = result.view;
      window.viz = this.viz;
      this.viz.data("query", this.data);
      this.viz.resize();
      this.viz.runAsync();
      m.redraw();
    }).catch(console.error);
  },

  onupdate({attrs}) {
    const {data} = attrs;
    if (this.viz && this.data !== data) {
      this.data = data;
      this.viz.data("query", this.data);
    }
    if (this.viz) {
      this.viz.resize();
      this.viz.runAsync();
    }
  },

  view() {
    return m("");
  },
};

function main() {
  const e = document.querySelector("main");
  m.route(e, "/", {
    "/": Home,
  });
}

main();
