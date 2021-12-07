import {assertExists} from '../../base/logging';
import {Actions} from '../../common/actions';
import {TraceConfig} from '../../common/protos';
import {globals} from '../globals';

import {Target} from './target';
import {TraceSession} from './trace_session';

export class SampleRecordConsumer implements RecordConsumer {
  private currentSession?: TraceSession;

  //@ts-ignore
  // markProgress(data: ConsumerPortResponse): void {}

  onClickStartTracing(target: Target, traceConfig: TraceConfig) {
    // the tracingTarget state was set by a button push in the UI
    this.currentSession = target.startTracing(traceConfig, this);
  }

  onClickStopTracing() {
    assertExists(this.currentSession).stopTracing();
  }

  onClickCancelTracing() {
    // assertExists(this.currentSession).cancelTracing();
  }

  onError(message: string): void {
    // TODO(octaviant): b/204998302
    globals.dispatch(
        Actions.setLastRecordingError({error: message.substr(0, 150)}));
    globals.dispatch(Actions.stopRecording({}));
  }

  onStatus(message: string): void {
    globals.dispatch(Actions.setRecordingStatus({status: message}));
  }
}
