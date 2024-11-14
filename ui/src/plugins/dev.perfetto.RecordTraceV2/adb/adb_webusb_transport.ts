// Copyright (C) 2024 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {assertExists, assertFalse, assertTrue} from '../../../base/logging';
import {exists} from '../../../base/utils';
import {ByteStream} from '../byte_stream';
import {AdbTransport} from './adb_connection';
import {AdbKeyManager} from './adb_key_manager';
import {encodeAdbMsg, encodeAdbData, parseAdbMsgHdr} from './adb_msg';

const ADB_MSG_SIZE = 6 * 4; // 6 * int32.
const DEFAULT_MAX_PAYLOAD_BYTES = 256 * 1024;
const VERSION_WITH_CHECKSUM = 0x01000000;
const VERSION_NO_CHECKSUM = 0x01000001;


export async function testConnect() {
  const usbdev = await navigator.usb.requestDevice({filters: [ADB_DEVICE_FILTER]});
  // TODO checkDeviceValidity
  const transp = new AdbWebusbTransport(usbdev, new AdbKeyManager());
  transp.connect();
}


export class AdbWebusbTransport implements AdbTransport {
  // private lastStreamId = 0;
  private state:
    | 'DISCONNECTED'
    | 'AUTH_STARTED'
    | 'AUTH_PENDING'
    | 'CONNECTED' = 'DISCONNECTED';
  private rxLoopRunning = false;
  private maxPayload = DEFAULT_MAX_PAYLOAD_BYTES;
  private streams = new Map<number, ByteStream>();
  private usbIface ?: UsbInterface;

  // Devices after Dec 2017 don't use checksum. This will be auto-detected
  // during the connection.
  private useChecksum = false;

  constructor(
    private usbdev: USBDevice,
    private keyManager: AdbKeyManager,
  ) {}

  createStream(_svc: string): ByteStream {
    // const streamId = ++this.lastStreamId;
    throw new Error('not implemented');
  }

  async connect() {
    await this.setupUsbInterface();
    this.state = 'AUTH_STARTED';
    this.usbRxLoop(); // Deliberately not awaited.
    await this.send(
      'CNXN',
      VERSION_NO_CHECKSUM,
      this.maxPayload,
      'host:1:UsbADB',
    );
  }

  private async setupUsbInterface(): Promise<void> {
    // `findInterfaceAndEndpoint` will always return a non-null value because
    // we check for this in 'android_webusb_target_factory'. If no interface and
    // endpoints are found, we do not create a target, so we can not connect to
    // it, so we will never reach this logic.
    this.usbIface = assertExists(findUsbInterface(this.usbdev));
    await this.usbdev.open();
    await this.usbdev.selectConfiguration(this.usbIface.configurationValue);
    await this.usbdev.claimInterface(this.usbIface.usbInterfaceNumber);
  }

  private async usbRxLoop(): Promise<void> {
    assertFalse(this.rxLoopRunning);
    this.rxLoopRunning = true;
    try {
      while (this.state !== 'DISCONNECTED') {
        await this.usbRxLoopInner();
      }
    } finally {
      this.rxLoopRunning = false;
      this.state = 'DISCONNECTED';
    }
  }

  private async usbRxLoopInner(): Promise<void> {
    const hdrData = await this.transferIn(ADB_MSG_SIZE);
    const hdr = parseAdbMsgHdr(hdrData);
    let payload = new Uint8Array();
    if (hdr.dataLen > 0) {
      const payloadData = await this.transferIn(hdr.dataLen);
      payload = new Uint8Array(
        payloadData.buffer,
        payloadData.byteOffset,
        payloadData.byteLength,
      );
    }
    // TODO checksum?

    console.log('RX', hdr.cmd, hdr);
    if (hdr.cmd === 'CLSE') {
      // Close a stream.
      const stream = this.streams.get(hdr.arg1);
      if (stream !== undefined) {
        stream.close();
      }
      return;
    }

    if (hdr.cmd === 'AUTH') {
      if (hdr.arg0 === AuthCmd.TOKEN) {
        const key = await this.keyManager.getKey();
        if (this.state === 'AUTH_STARTED') {
          // During this step, we send back the token received signed with our
          // private key. If the device has previously received our public key,
          // the dialog asking for user confirmation will not be displayed on
          // the device.
          this.state = 'AUTH_PENDING';
          const signedNonce = key.sign(payload);
          await this.send('AUTH', AuthCmd.SIGNATURE, 0, signedNonce);
        } else {
          // If our signature with the private key is not accepted by the
          // device, send our public key. This will prompt the ADB dialog.
          // this.state = AdbState.AUTH_WITH_PUBLIC;
          const pubkey = key.getPublicKey() + '\0';
          await this.send('AUTH', AuthCmd.RSAPUBLICKEY, 0, pubkey);
          // this.onStatus(ALLOW_USB_DEBUGGING);
          // await maybeStoreKey(key);
        }
      }
      return;
    }

    if (hdr.cmd == 'CNXN') {
      assertTrue(this.state === 'AUTH_PENDING');
      this.state = 'CONNECTED';
      this.maxPayload = hdr.arg1;
      const ver = hdr.arg0;
      if (ver !== VERSION_WITH_CHECKSUM && ver !== VERSION_NO_CHECKSUM) {
        throw new Error(`ADB version ${ver} not supported`);
      }
      this.useChecksum = ver === VERSION_WITH_CHECKSUM;
      // TODO pending comm promises
    }
  }

  private async transferIn(len: number): Promise<DataView> {
    const res = await this.usbdev.transferIn(this.usbIface!.rx, len);
    if (!exists(res.data) || res.status !== 'ok') {
      throw new WebusbTransportError(`res: ${res.status}, data: ${!!res.data}`);
    }
    return res.data;
  }

  private async send(
    cmd: string,
    arg0: number,
    arg1: number,
    data?: Uint8Array | string,
  ): Promise<void> {
    const payload = encodeAdbData(data);
    const header = encodeAdbMsg(cmd, arg0, arg1, payload, this.useChecksum);
    assertTrue(
      header.length <= this.maxPayload && payload.length <= this.maxPayload,
    );

    // The header and the message data must be sent consecutively. In order to
    // avoid interleaving ([hdr1] [hdr2] [data1] [data2]), we chain promises.
    const sendPromises = [
      this.usbdev.transferOut(this.usbIface!.tx, header.buffer),
    ];
    if (payload.length > 0) {
      sendPromises.push(
        this.usbdev.transferOut(this.usbIface!.tx, payload.buffer),
      );
    }
    await Promise.all(sendPromises);
  }
}

class WebusbTransportError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'WebusbTransportError';
  }
}

enum AuthCmd {
  TOKEN = 1,
  SIGNATURE = 2,
  RSAPUBLICKEY = 3,
}

// A brief description of the message can be found here:
// https://android.googlesource.com/platform/system/core/+/main/adb/protocol.txt
//
// struct amessage {
//     uint32_t command;    // command identifier constant
//     uint32_t arg0;       // first argument
//     uint32_t arg1;       // second argument
//     uint32_t data_length;// length of payload (0 is allowed)
//     uint32_t data_check; // checksum of data payload
//     uint32_t magic;      // command ^ 0xffffffff
// };
// function decodeHeader(dv: DataView): AdbMsg {
//   assertTrue(dv.byteLength === ADB_MSG_SIZE);
//   const cmd = utf8Decode(dv.buffer.slice(0, 4)) as CmdType;
//   const cmdNum = dv.getUint32(0, true);
//   const arg0 = dv.getUint32(4, true);
//   const arg1 = dv.getUint32(8, true);
//   const dataLen = dv.getUint32(12, true);
//   const dataChecksum = dv.getUint32(16, true);
//   const cmdChecksum = dv.getUint32(20, true);
//   assertTrue(cmdNum === (cmdChecksum ^ 0xffffffff));
//   return new AdbMsg(cmd, arg0, arg1, dataLen, dataChecksum);
// }

interface UsbInterface {
  readonly configurationValue: number;
  readonly usbInterfaceNumber: number;
  readonly rx: number;
  readonly tx: number;
}

const ADB_DEVICE_FILTER = {
  classCode: 255, // USB vendor specific code
  subclassCode: 66, // Android vendor specific subclass
  protocolCode: 1, // Adb protocol
};

function findUsbInterface(device: USBDevice): UsbInterface | undefined {
  const adbDeviceFilter = ADB_DEVICE_FILTER;
  for (const config of device.configurations) {
    for (const iface of config.interfaces) {
      for (const alt of iface.alternates) {
        if (
          alt.interfaceClass === adbDeviceFilter.classCode &&
          alt.interfaceSubclass === adbDeviceFilter.subclassCode &&
          alt.interfaceProtocol === adbDeviceFilter.protocolCode
        ) {
          const rxEndpoint = alt.endpoints.find(
            (e) => e.type === 'bulk' && e.direction === 'in',
          );
          const txEndpoint = alt.endpoints.find(
            (e) => e.type === 'bulk' && e.direction === 'out',
          );
          if (rxEndpoint === undefined || txEndpoint === undefined) continue;
          return {
            configurationValue: config.configurationValue,
            usbInterfaceNumber: iface.interfaceNumber,
            rx: rxEndpoint.endpointNumber,
            tx: txEndpoint.endpointNumber,
          };
        } // if (alternate)
      } // for (interface.alternates)
    } // for (configuration.interfaces)
  } // for (configurations)

  return undefined;
}
