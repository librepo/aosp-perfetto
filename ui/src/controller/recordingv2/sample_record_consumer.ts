import {Actions} from '../../common/actions';
import {TraceConfig} from '../../common/protos';
import {globals} from '../globals';

import {Target} from './target';
import {TraceSession} from './trace_session';
import {assertExists} from "../../base/logging";

export class SampleRecordConsumer implements RecordConsumer {
  private currentSession?: TraceSession;

  //@ts-ignore
  // markProgress(data: ConsumerPortResponse): void {}

  /*  displayRecordingOptions() {
      const targetFriendlyNames = [];
      const categories = [];
      for(let target in globals.targetFactory.getTargets()) {
          targetFriendlyNames.append(target.getFriendlyName())
          categories.addAll(target.getCategories());
      }
      return {targetFriendlyNames, categories};
    }*/

  onClickStartTracing(target: Target, traceConfig: TraceConfig) {
    // the tracingTarget state was set by a button push in the UI
    console.log('XXX in onClickStartTracing, having a consumer');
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
    console.error('Error in record controller: ', message);
    globals.dispatch(
        Actions.setLastRecordingError({error: message.substr(0, 150)}));
    globals.dispatch(Actions.stopRecording({}));
  }

  onStatus(message: string): void {
    globals.dispatch(Actions.setRecordingStatus({status: message}));
  }
}
