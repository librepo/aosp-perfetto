import * as m from 'mithril';

import {DetailsBlock, renderDetails} from './details';
import {Panel, PanelAttrs, PanelSize} from './panel';

interface Attrs extends PanelAttrs {
  title?: string;
  leftPanel?: LoadingValue<DetailsBlock>;
  rightPanel?: LoadingValue<DetailsBlock>;
}

export class LoadingValue<T> {
  promise?: Promise<T>;
  value: T|null = null;

  constructor(args: {kind: 'PROMISE', promise: Promise<T>}|
              {kind: 'VALUE', value: T}) {
    switch (args.kind) {
      case 'PROMISE':
        this.promise = args.promise;
        this.promise.then((value: T) => {
          this.value = value;
        });
        // this.promise.then(globals.rafScheduler.scheduleRedraw);
        break;
      case 'VALUE':
        this.value = args.value;
    }
  }
}

export function fromValue<T>(value: T) {
  return new LoadingValue<T>({kind: 'VALUE', value});
}

export function fromPromise<T>(promise: Promise<T>) {
  return new LoadingValue<T>({kind: 'PROMISE', promise});
}

function renderLoadingDetails(details: LoadingValue<DetailsBlock>) {
  if (details.value) {
    return renderDetails(details.value, '.half-width-panel');
  } else {
    return m('h3', 'Loading...');
  }
}

export class GenericDetailsPanel extends Panel<Attrs> {
  view({attrs}: m.CVnode<Attrs>) {
    return m(
        'div.details-panel',
        attrs.title ? m('div.details-panel-heading', m('h2', attrs.title)) :
                      null,
        m('div.details-table-multicolumn',
          attrs.leftPanel ? renderLoadingDetails(attrs.leftPanel) : null,
          attrs.rightPanel ? renderLoadingDetails(attrs.rightPanel) : null));
  }

  renderCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize): void {}
}
