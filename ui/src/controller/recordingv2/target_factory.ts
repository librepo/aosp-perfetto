import {AdbRecordingTarget, RecordingTarget} from '../../common/state';

import {AndroidOverWebsocketTarget} from './adb_over_websocket_target';
import {AndroidOverWebusbTarget} from './android_over_webusb_target';
import {Target} from './target';

export class TargetFactory {
  private targets: Map<RecordingTarget, Target> =
      new Map<RecordingTarget, Target>();

  registerAndroidWebusbTarget(
      adbRecordingTarget: AdbRecordingTarget, usbDevice: USBDevice) {
    this.targets.set(
        adbRecordingTarget, new AndroidOverWebusbTarget(usbDevice));
  }

  registerAndroidWebsocketTarget(
      adbRecordingTarget: AdbRecordingTarget, usbDevice: USBDevice) {
    this.targets.set(
        adbRecordingTarget, new AndroidOverWebsocketTarget(usbDevice));
  }

  initAndroidTargets() {}

  matchTarget(recordingTarget: RecordingTarget): Target|undefined {
    return this.targets.get(recordingTarget);
  }
}
