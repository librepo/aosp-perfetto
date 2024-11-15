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

import {defer, Deferred} from '../../../base/deferred';
import {assertExists, assertFalse, assertTrue} from '../../../base/logging';
import {isString} from '../../../base/object_utils';
import {hexEncode, utf8Decode, utf8Encode} from '../../../base/string_utils';
import {exists} from '../../../base/utils';
import {ByteStream} from '../byte_stream';
import {AdbTransport} from './adb_connection';
import {AdbKeyManager} from './adb_key_manager';
import {encodeAdbMsg, encodeAdbData, parseAdbMsgHdr} from './adb_msg';

const ADB_MSG_SIZE = 6 * 4; // 6 * int32.
const DEFAULT_MAX_PAYLOAD_BYTES = 256 * 1024;
const VERSION_WITH_CHECKSUM = 0x01000000;
const VERSION_NO_CHECKSUM = 0x01000001;

export async function connectTransport(
  usbdev: USBDevice,
): Promise<AdbWebusbTransport> {
  // TODO checkDeviceValidity
  // `findInterfaceAndEndpoint` will always return a non-null value because
  // we check for this in 'android_webusb_target_factory'. If no interface and
  // endpoints are found, we do not create a target, so we can not connect to
  // it, so we will never reach this logic.
  const usbIface = assertExists(findUsbInterface(usbdev));
  await usbdev.open();
  await usbdev.selectConfiguration(usbIface.configurationValue);
  await usbdev.claimInterface(usbIface.usbInterfaceNumber);
  return new AdbWebusbTransport(usbIface);
}

interface TxQueueEntry {
  stream: AdbWebusbStream;
  data: Uint8Array;
  promise?: Deferred<void>;
}

interface PendingStream {
  promise: Deferred<AdbWebusbStream>;
  localId: number;
  svc: string; // The service being requested, e.g. 'shell:whoami'.
}

export class AdbWebusbTransport implements AdbTransport {
  private lastStreamId = 0;
  private state:
    | 'AUTH_STARTED'
    | 'AUTH_PENDING'
    | 'CONNECTED'
    | 'DISCONNECTED' = 'AUTH_STARTED';
  private rxLoopRunning = false;
  private maxPayload = DEFAULT_MAX_PAYLOAD_BYTES;
  private streams = new Map<number, AdbWebusbStream>();
  private pendingStreams = new Map<number, PendingStream>();
  private usb: UsbInterface;
  private keyManager = new AdbKeyManager();
  private txQueue = new Array<TxQueueEntry>();
  private txPending = false;

  // Devices after Dec 2017 don't use checksum. This will be auto-detected
  // during the connection.
  private useChecksum = false;

  constructor(usbIface: UsbInterface) {
    this.usb = usbIface;
    // Deliberately not awaited, the rx looop will loop forever in the
    // background until we disconnect.
    this.usbRxLoop();
    this.send('CNXN', VERSION_NO_CHECKSUM, this.maxPayload, 'host:1:UsbADB');
  }

  async createStream(svc: string): Promise<AdbWebusbStream> {
    const ps: PendingStream = {
      promise: defer<AdbWebusbStream>(),
      localId: ++this.lastStreamId,
      svc,
    };
    this.pendingStreams.set(ps.localId, ps);
    if (this.state === 'CONNECTED') {
      // If we are still connecting this will be done later upon connection.
      this.send('OPEN', ps.localId, 0, svc);
    }
    return ps.promise;
  }

  streamWrite(
    stream: AdbWebusbStream,
    data: string | Uint8Array,
  ): Promise<void> {
    const promise = defer<void>();
    const raw = isString(data) ? utf8Encode(data) : data;
    console.log('streamWrite', raw, raw.length, raw.byteLength);  // DNS
    let sent = 0;
    while (sent < raw.byteLength) {
      const chunkLen = Math.min(this.maxPayload, raw.byteLength - sent);
      const chunk = raw.subarray(sent, sent + chunkLen);
      sent += chunkLen;
      const tx: TxQueueEntry = {
        stream,
        data: chunk,
        // This is the last chunk. Attach the promise only to the last chunk.
        promise: sent === raw.byteLength ? promise : undefined,
      };
      this.txQueue.push(tx);
      if (!this.txPending) {
        assertTrue(this.txQueue.length === 1);
        this.streamWriteFromQueue(tx);
      }
    }
    return promise;
  }

  streamClose(stream: AdbWebusbStream): void {
    // Remove any pending entry from the tx queue.
    this.txQueue = this.txQueue.filter((tx) => tx.stream !== stream);
    this.send('CLSE', stream.localId, stream.remoteId);
    this.streams.delete(stream.localId);
    stream.notifyClose();
  }

  private streamWriteFromQueue(tx: TxQueueEntry) {
    assertFalse(this.txPending);
    assertTrue(this.txQueue.includes(tx)); // TODO remove
    this.txPending = true;
    this.send('WRTE', tx.stream.localId, tx.stream.remoteId, tx.data);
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
    const hdrData = await this.recv(ADB_MSG_SIZE);
    if (hdrData.byteLength !== ADB_MSG_SIZE) {
      const arr = new Uint8Array(hdrData.buffer);
      console.error('RX spurious', hexEncode(arr), utf8Decode(arr));
      return;
    }
    const hdr = parseAdbMsgHdr(hdrData);
    let payload = new Uint8Array();
    console.log('RX', hdr.cmd, hdr.arg0, hdr.arg1, hdr.dataLen); // DNS
    if (hdr.dataLen > 0) {
      const payloadData = await this.recv(hdr.dataLen);
      payload = new Uint8Array(
        payloadData.buffer,
        payloadData.byteOffset,
        payloadData.byteLength,
      ).slice();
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

    if (hdr.cmd === 'CNXN') {
      assertTrue(this.state === 'AUTH_PENDING'); // TODO soften
      this.state = 'CONNECTED';
      this.maxPayload = hdr.arg1;
      const ver = hdr.arg0;
      if (ver !== VERSION_WITH_CHECKSUM && ver !== VERSION_NO_CHECKSUM) {
        throw new Error(`ADB version ${ver} not supported`);
      }
      this.useChecksum = ver === VERSION_WITH_CHECKSUM;
      this.pendingStreams.forEach((ps) =>
        this.send('OPEN', ps.localId, 0, ps.svc),
      );
      return;
    }

    if (hdr.cmd === 'OKAY') {
      // There are two cases here:
      // 1) This is an ACK to an OPEN (new stream).
      // 2) This is an ACK to a WRTE on an existing stream.
      const remoteStreamId = hdr.arg0;
      const localStreamId = hdr.arg1;
      const pendingStream = this.pendingStreams.get(localStreamId);
      if (pendingStream !== undefined) {
        // Case 1.
        this.pendingStreams.delete(localStreamId);
        const stream = new AdbWebusbStream(this, localStreamId, remoteStreamId);
        this.streams.set(localStreamId, stream);
        pendingStream.promise.resolve(stream);
      } else {
        // Case 2.
        assertTrue(this.txPending); // TODO soften
        this.txPending = false;
        const queuedEntry = this.popFromTxQueue(localStreamId, remoteStreamId);
        queuedEntry.promise?.resolve();
        const next = this.txQueue[0]; // TODO next for the same stream?
        next !== undefined && this.streamWriteFromQueue(next);
      }
      return;
    }

    if (hdr.cmd === 'WRTE') {
      const localStreamId = hdr.arg1;
      const stream = assertExists(this.streams.get(localStreamId));
      await this.send('OKAY', stream.localId, stream.remoteId);
      stream.onData(payload);
      return;
    }

    if (hdr.cmd === 'CLSE') {
      // Close a stream.
      const localStreamId = hdr.arg1;

      // If the stream has not been opened yet, this is a failure while opening.
      const ps = this.pendingStreams.get(localStreamId);
      if (ps !== undefined) {
        this.pendingStreams.delete(localStreamId);
        ps.promise.reject(`Stream ${ps.svc} failed`);
        return;
      }

      const stream = this.streams.get(localStreamId);
      this.streams.delete(localStreamId);
      // If we initiate the closure, the stream entry is already removed.
      if (stream !== undefined) {
        stream.notifyClose();
      }
      return;
    }

    console.error(`Unexpected ADB cmd ${hdr.cmd} ${hdr.arg0} ${hdr.arg1}`);
  }

  private popFromTxQueue(
    localStreamId: number,
    remoteStreamId: number,
  ): TxQueueEntry {
    for (let i = 0; i < this.txQueue.length; i++) {
      const tx = this.txQueue[i];
      if (tx.stream.localId !== localStreamId) continue;
      if (tx.stream.remoteId !== remoteStreamId) continue;
      return this.txQueue.splice(i, 1)[0];
    }
    throw new Error(
      `Could not find ADB queue entry L=${localStreamId}, ` +
        `R=${remoteStreamId}, TxLen=${this.txQueue.length}`,
    );
  }

  private async recv(len: number): Promise<DataView> {
    const res = await this.usb.dev.transferIn(this.usb.rx, len);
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
    console.log('TX', cmd, arg0, arg1, data?.length); // DNS
    const payload = encodeAdbData(data);
    const header = encodeAdbMsg(cmd, arg0, arg1, payload, this.useChecksum);
    assertTrue(
      header.length <= this.maxPayload && payload.length <= this.maxPayload,
    );

    // The header and the message data must be sent consecutively. In order to
    // avoid interleaving ([hdr1] [hdr2] [data1] [data2]), we chain promises.
    const sendPromises = [this.usb.dev.transferOut(this.usb.tx, header.buffer)];
    if (payload.length > 0) {
      sendPromises.push(this.usb.dev.transferOut(this.usb.tx, payload.buffer));

      // TODO
      // if the number of bytes transferred fits exactly into packets then
      // we need an extra zero length packet at the end.
      // if (payload.length % this.usb.
    }
    await Promise.all(sendPromises);
    console.log('   TX done');  // DNS
  }
}

class AdbWebusbStream extends ByteStream {
  private _connected = true;
  private state: 'CONNECTED' | 'CLOSING' | 'CLOSED' = 'CONNECTED';

  constructor(
    private transport: AdbWebusbTransport,
    readonly localId: number,
    readonly remoteId: number,
  ) {
    super();
  }

  get connected(): boolean {
    return this._connected;
  }

  write(data: string | Uint8Array): Promise<void> {
    this.transport.streamWrite(this, data);
  }

  // This is invoked by the user to request closure. This is the case when the
  // closure is initiated by the caller (e.g. terminating a shell process).
  close(): void {
    if (this.state !== 'CONNECTED') return;
    this.state = 'CLOSING';
    this.transport.streamClose(this);
  }

  // Called by AdbWebusbTransport in two cases:
  // 1. To ACK a closure request, if we are in state = 'CLOSING'.
  // 2. To inform us about device-side closure (e.g. the process terminated)
  //    if we are in state 'CONNECTED'.
  notifyClose() {
    if (this.state === 'CLOSED') return;
    this.state = 'CLOSED';
    this.onClose();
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
  readonly dev: USBDevice;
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
          console.log('USB Packet size', txEndpoint.packetSize);  // DNS
          return {
            dev: device,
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
