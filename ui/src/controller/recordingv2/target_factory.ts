import {AdbRecordingTarget, RecordingTarget} from '../../common/state';

import {AndroidOverWebsocketTarget} from './adb_over_websocket_target';
import {AndroidOverWebusbTarget} from './android_over_webusb_target';
import {Target} from './target';

export class TargetFactory {
  private targets: Map<RecordingTarget, Target> =
      new Map<RecordingTarget, Target>();

  // init() {
  //   // will add 'registerAndroidTarget' as a listener to 'Add ADB Device'
  //   await initAndroidTargets();
  //   // will create the Chrome target
  //   await initChromeTargets();
  // }

  registerAndroidWebusbTarget(
      adbRecordingTarget: AdbRecordingTarget, usbDevice: USBDevice) {
    console.log(
        'registering Android target with dsn:' + usbDevice.serialNumber);
    this.targets.set(
        adbRecordingTarget, new AndroidOverWebusbTarget(usbDevice));
  }

  registerAndroidWebsocketTarget(
      adbRecordingTarget: AdbRecordingTarget, usbDevice: USBDevice) {
    console.log(
        'registering Android target with dsn:' + usbDevice.serialNumber);
    this.targets.set(
        adbRecordingTarget, new AndroidOverWebsocketTarget(usbDevice));
  }

  initAndroidTargets() {}

  matchTarget(recordingTarget: RecordingTarget): Target|undefined {
    return this.targets.get(recordingTarget);
  }
}
