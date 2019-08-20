import {Adb, AdbMsg, AdbStream, CmdType} from './adb_interfaces';

const testEncoder = new TextEncoder();
const textDecoder = new TextDecoder();

const VERSION_CHECKSUM = 0x01000000;
const VERSION_NO_CHECKSUM = 0x01000001;
const DEFAULT_MAX_PAYLOAD = 256 * 1024;

export class AdbImpl implements Adb {
  private onConnected = () => {};
  private filter = {classCode: 255, subclassCode: 66, protocolCode: 1};
  private state: AdbState = AdbState.DISCONNECTED;
  streams = new Map<number, AdbStream>();
  private lastStreamId = 0;
  private dev!: USBDevice;
  private devProps = '';
  private key?: CryptoKeyPair;
  private usbReadEp = -1;
  private usbWriteEp = -1;
  private maxPayload = DEFAULT_MAX_PAYLOAD;

  // Devices after Dec 2017 don't use checksum. This will be auto-detected
  // during the connection.
  private useChecksum = false;

  async findDevice() {
    return navigator.usb.requestDevice({filters: [this.filter]});
  }

  async findAndConnect() {
    this.connect(await this.findDevice());
  }

  async connect(device: USBDevice): Promise<void> {
    this.dev = device;
    await this.dev.open();
    this.key = await AdbImpl.initKey();

    const {cfgValue, usbIfaceNumber} = this.findInterfaceAndEndpoint();

    console.assert(usbIfaceNumber >= 0);
    console.assert(this.usbReadEp >= 0 && this.usbWriteEp >= 0);

    await this.dev.selectConfiguration(cfgValue);
    await this.dev.claimInterface(usbIfaceNumber);

    // USB Connected, now let's authenticate.

    const VERSION = this.useChecksum ? VERSION_CHECKSUM : VERSION_NO_CHECKSUM;
    this.state = AdbState.AUTH_STEP1;
    await this.send('CNXN', VERSION, DEFAULT_MAX_PAYLOAD, 'host:1:UsbADB');

    this.receiveOtherMessages();

    // The promise will be resolved after the handshake.
    return new Promise<void>((resolve, _) => this.onConnected = resolve);
  }

  findInterfaceAndEndpoint() {
    let cfgValue = -1;
    let usbIfaceNumber = -1;
    let endpoints = undefined;

    for (const cfg of this.dev.configurations) {
      for (const ifc of cfg.interfaces) {
        for (const alt of ifc.alternates) {
          if (alt.interfaceClass === this.filter.classCode &&
              alt.interfaceSubclass === this.filter.subclassCode &&
              alt.interfaceProtocol === this.filter.protocolCode) {
            cfgValue = cfg.configurationValue;
            usbIfaceNumber = ifc.interfaceNumber;
            endpoints = alt.endpoints;
            break;
          }  // if (alternate)
        }    // for (interface.alternates)
      }      // for (configuration.interfaces)
    }        // for (configurations)


    this.usbReadEp = this.findEndpointNumber(endpoints!, 'in');
    this.usbWriteEp = this.findEndpointNumber(endpoints!, 'out');

    return {cfgValue, usbIfaceNumber};
  }

  findEndpointNumber(
      endpoints: USBEndpoint[], direction: 'out'|'in', type = 'bulk') {
    const ep =
        endpoints.find((ep) => ep.type === type && ep.direction === direction);

    if (ep === undefined) {
      console.error(`Cannot find ${direction} endpoint`);
      return -1;
    }
    return ep.endpointNumber;
  }

  receiveOtherMessages() {
    // TODO(nicomazz): find the best way to stop this.
    try {
      this.recv().then(msg => {
        this.onMessage(msg);
        this.receiveOtherMessages();
      });
    } catch (e) {
      console.log('exception on recv: ', e);
    }
  }

  async onMessage(msg: AdbMsg) {
    if (!this.key) throw Error('ADB key not initialized');

    if (msg.cmd === 'AUTH' && msg.arg0 === AuthCmd.TOKEN) {
      this.handleHandshake(msg);
    } else if (msg.cmd === 'CNXN') {
      this.state = AdbState.CONNECTED;
      this.handleConnectedMessage(msg);
    } else if (this.state === AdbState.CONNECTED && [
                 'OKAY',
                 'WRTE',
                 'CLSE'
               ].indexOf(msg.cmd) >= 0) {
      const stream = this.streams.get(msg.arg1);
      if (!stream) {
        console.warn(`Received message ${msg} for unknown stream ${msg.arg1}`);
        return;
      }
      stream.onMessage(msg);
    } else {
      console.error(
          `Unexpected message ${msg.toString()} in state ${this.state}}`);
    }
  }

  async handleHandshake(msg: AdbMsg) {
    if (!this.key) throw Error('ADB key not initialized');

    console.assert(msg.cmd === 'AUTH' && msg.arg0 === AuthCmd.TOKEN);
    const authToken = msg.data;


    if (this.state === AdbState.AUTH_STEP1) {
      // During this step, we send back the token received signed with our
      // private
      // key. If The device has previously received our public key, the dialog
      // will not be displayed. Otherwise we will receive another message ending
      // up in AUTH_STEP2.
      this.state = AdbState.AUTH_STEP2;
      // TODO(primiano): This is wrong and will always fail. Unfortunately
      // crypto.subtle.sign assumes the input data needs hashing, which is not
      // the case for ADB, where the 20 bytes should be treated as already
      // hashed. Here we need to wrap the token witha PKCS1 padding and then do
      // a doPrivate() operation on the private key to sign.
      const signedToken = await crypto.subtle.sign(
          'RSASSA-PKCS1-v1_5', this.key.privateKey, authToken);
      await this.send(
          'AUTH', AuthCmd.SIGNATURE, 0, new Uint8Array(signedToken));
    }

    else if (this.state === AdbState.AUTH_STEP2) {
      // During this step, we send our public key. The dialog will appear, and
      // if the user allows to remember the device the public key, IT will be
      // saved, so that the next time we will only pass through AUTH_STEP1.
      this.state = AdbState.AUTH_STEP3;
      const encodedPubKey = await encodePubKey(this.key.publicKey);
      await this.send('AUTH', AuthCmd.RSAPUBLICKEY, 0, encodedPubKey);
    }
  }

  // TODO(nicomazz): write unit test. (Mock the on connected callback and check
  // if it has been called)
  private handleConnectedMessage(msg: AdbMsg) {
    console.assert(msg.cmd === 'CNXN');
    this.maxPayload = msg.arg1;
    console.log(
        this.maxPayload);  // TODO (nicomazz): add check for max payload.
    this.devProps = textDecoder.decode(msg.data);
    console.debug('Device authenticated: ', this.devProps);

    const deviceVersion = msg.arg0;

    if (![VERSION_CHECKSUM, VERSION_NO_CHECKSUM].includes(deviceVersion)) {
      console.error('Version ', msg.arg0, ' not supported!');
    }
    this.useChecksum = deviceVersion === VERSION_CHECKSUM;

    this.state = AdbState.CONNECTED;
    this.onConnected();  // external callback.
  }

  async shell(cmd: string): Promise<AdbStream> {
    return this.openStream('shell:' + cmd);
  }

  async openStream(svc: string): Promise<AdbStream> {
    const stream = new AdbStreamImpl(this, ++this.lastStreamId);
    this.streams.set(stream.localStreamId, stream);
    console.debug(`Starting stream ${stream.localStreamId} for ${svc}`);
    this.send('OPEN', stream.localStreamId, 0, svc);

    // When the acknowledge message for having opened a stream will be received,
    // it will be forwarded to the stream created, that will then resolve this
    // promise.
    return new Promise<AdbStream>((resolve, _) => {
      stream.onConnect = () => resolve(stream);
    });
  }

  // TODO(nicomazz): write unit test.
  async send(
      cmd: CmdType, arg0: number, arg1: number, data?: Uint8Array|string) {
    const raw: Uint8Array = this.encodeData(data);
    const buf = this.generateMessageBuffer(cmd, arg0, arg1, raw);
    await this.sendRaw(buf);
    if (raw.byteLength > 0) await this.sendRaw(raw);
  }

  encodeData(data?: Uint8Array|string): Uint8Array {
    if (typeof data === 'undefined') return new Uint8Array([]);
    if (typeof data === 'string') return testEncoder.encode(data + '\0');
    return data;
  }

  // TODO(nicomazz): write unit test for this.
  generateMessageBuffer(
      cmd: CmdType, arg0: number, arg1: number,
      rawMsg: Uint8Array): Uint8Array {
    const buf = new Uint8Array(ADB_MSG_SIZE);
    const dv = new DataView(buf.buffer);
    const cmdBytes: Uint8Array = testEncoder.encode(cmd);
    const checksum = this.useChecksum ? AdbImpl.checksum(rawMsg) : 0;
    for (let i = 0; i < 4; i++) {
      dv.setUint8(i, cmdBytes[i]);
    }
    dv.setUint32(4, arg0, true);
    dv.setUint32(8, arg1, true);
    dv.setUint32(12, rawMsg.byteLength, true);
    dv.setUint32(16, checksum, true);
    dv.setUint32(20, dv.getUint32(0, true) ^ 0xFFFFFFFF, true);
    return buf;
  }

  async recv(): Promise<AdbMsgImpl> {
    const res = await this.recvRaw(ADB_MSG_SIZE);
    console.assert(res.status === 'ok');
    const msg = AdbMsgImpl.FromDataView(res.data!);

    let bytesLeft = msg.dataLen;
    let bytesReceived = 0;
    while (bytesLeft > 0) {
      const resp = await this.recvRaw(bytesLeft);
      for (let i = 0; i < resp.data!.byteLength; i++) {
        msg.data[bytesReceived++] = resp.data!.getUint8(i);
      }
      bytesLeft -= resp.data!.byteLength;
    }
    // TODO(nicomazz): Check this.
    // console.assert(Adb.checksum(msg.data) === msg.dataChecksum);
    return msg;
  }

  static async initKey(): Promise<CryptoKeyPair> {
    const KEY_SIZE = 2048;

    const keySpec = {
      name: 'RSASSA-PKCS1-v1_5',
      modulusLength: KEY_SIZE,
      publicExponent: new Uint8Array([0x01, 0x00, 0x01]),
      hash: {name: 'SHA-1'},
    };

    const key = await crypto.subtle.generateKey(
        keySpec, /*extractable=*/ true, ['sign', 'verify']);

    return key;
  }

  static checksum(data: Uint8Array): number {
    let res = 0;
    for (let i = 0; i < data.byteLength; i++) res += data[i];
    return res & 0xFFFFFFFF;
  }

  async sendRaw(buf: Uint8Array) {
    return this.dev.transferOut(this.usbWriteEp, buf.buffer);
  }

  async recvRaw(dataLen: number): Promise<USBInTransferResult> {
    return this.dev.transferIn(this.usbReadEp, dataLen);
  }
}

export class AdbStreamImpl implements AdbStream {
  private adb: AdbImpl;
  localStreamId: number;
  private remoteStreamId = -1;
  private state: AdbStreamState = AdbStreamState.WAITING_OKAY;
  private writeQueue: Uint8Array[] = [];

  onData: AdbStreamReadCallback = (_, __) => {};
  onConnect = () => {};
  onClose = () => {};

  constructor(adb: AdbImpl, localStreamId: number) {
    this.adb = adb;
    this.localStreamId = localStreamId;
  }

  close() {
    console.assert(this.state === AdbStreamState.CONNECTED);
    this.adb.send('CLSE', this.localStreamId, this.remoteStreamId);
    this.doClose();
  }

  async write(msg: string|Uint8Array) {
    const raw = (typeof msg === 'string') ? testEncoder.encode(msg) : msg;
    if (this.state === AdbStreamState.WRITING) {
      console.debug('queueing');
      this.writeQueue.push(raw);
      return;
    }
    console.assert(this.state === AdbStreamState.CONNECTED);
    await this.adb.send('WRTE', this.localStreamId, this.remoteStreamId, raw);
    this.state = AdbStreamState.WRITING;
  }


  private doClose() {
    this.state = AdbStreamState.CLOSED;
    this.adb.streams.delete(this.localStreamId);
    this.onClose();
  }

  onMessage(msg: AdbMsgImpl) {
    console.assert(msg.arg1 === this.localStreamId);
    if (this.state === AdbStreamState.WAITING_OKAY && msg.cmd === 'OKAY') {
      this.remoteStreamId = msg.arg0;
      this.state = AdbStreamState.CONNECTED;
      this.onConnect();
    } else if (this.state === AdbStreamState.CONNECTED && msg.cmd === 'WRTE') {
      console.debug('RX', msg.toString());
      this.adb.send('OKAY', this.localStreamId, this.remoteStreamId);
      this.onData(msg.dataStr, msg.data);
    } else if (this.state === AdbStreamState.WRITING && msg.cmd === 'OKAY') {
      this.state = AdbStreamState.CONNECTED;
      const queuedMsg = this.writeQueue.shift();
      console.debug('Q?', !!queuedMsg);
      if (queuedMsg !== undefined) this.write(queuedMsg);
    } else if (msg.cmd === 'CLSE') {
      console.debug(`Closing stream ${this.localStreamId}`);
      this.doClose();
    } else {
      console.error(
          `Unexpected stream msg ${msg.toString()} in state ${this.state}`);
    }
  }
}

interface AdbStreamReadCallback {
  (str: string, raw: Uint8Array): void;
}

const ADB_MSG_SIZE = 6 * 4;  // 6 * int32.

enum AuthCmd {
  TOKEN = 1,
  SIGNATURE = 2,
  RSAPUBLICKEY = 3,
}

enum AdbStreamState {
  WAITING_OKAY = 0,
  CONNECTED = 1,
  WRITING = 2,
  CLOSED = 3
}

enum AdbState {
  DISCONNECTED = 0,
  AUTH_STEP1 = 1,
  AUTH_STEP2 = 2,
  AUTH_STEP3 = 3,
  CONNECTED = 2,
}

class AdbMsgImpl implements AdbMsg {
  constructor(
      cmd: CmdType, arg0: number, arg1: number, dataLen: number,
      dataChecksum: number) {
    console.assert(cmd.length === 4);
    this.cmd = cmd;
    this.arg0 = arg0;
    this.arg1 = arg1;
    this.dataLen = dataLen;
    this.data = new Uint8Array(dataLen);
    this.dataChecksum = dataChecksum;
  }

  get dataStr() {
    return textDecoder.decode(this.data);
  }

  toString() {
    return `${this.cmd} [${this.arg0},${this.arg1}] ${this.dataStr}`;
  }

  static FromDataView(dv: DataView): AdbMsgImpl {
    console.assert(dv.byteLength === ADB_MSG_SIZE);
    const cmd = textDecoder.decode(dv.buffer.slice(0, 4)) as CmdType;
    const cmdNum = dv.getUint32(0, true);
    const arg0 = dv.getUint32(4, true);
    const arg1 = dv.getUint32(8, true);
    const dataLen = dv.getUint32(12, true);
    const dataChecksum = dv.getUint32(16, true);
    const cmdChecksum = dv.getUint32(20, true);
    console.assert(cmdNum === (cmdChecksum ^ 0xFFFFFFFF));
    return new AdbMsgImpl(cmd, arg0, arg1, dataLen, dataChecksum);
  }

  cmd: CmdType;
  arg0: number;
  arg1: number;
  data: Uint8Array;
  dataLen: number;
  dataChecksum: number;
}

function base64StringToArray(s: string) {
  const decoded = atob(s.replace(/-/g, '+').replace(/_/g, '/'));
  return [...decoded].map(char => char.charCodeAt(0));
}

// RSA Public keys are encoded in a rather unique way. It's a base64 encoded
// struct of 524 bytes in total as follows (see
// libcrypto_utils/android_pubkey.c): typedef struct RSAPublicKey {
//   // Modulus length. This must be ANDROID_PUBKEY_MODULUS_SIZE.
//   uint32_t modulus_size_words;
//
//   // Precomputed montgomery parameter: -1 / n[0] mod 2^32
//   uint32_t n0inv;
//
//   // RSA modulus as a little-endian array.
//   uint8_t modulus[ANDROID_PUBKEY_MODULUS_SIZE];
//
//   // Montgomery parameter R^2 as a little-endian array of little-endian
//   words. uint8_t rr[ANDROID_PUBKEY_MODULUS_SIZE];
//
//   // RSA modulus: 3 or 65537
//   uint32_t exponent;
// } RSAPublicKey;
//
// However, the Montgomery params (n0inv and rr) are not really used, see
// comment in android_pubkey_decode() ("Note that we don't extract the
// montgomery parameters...")
async function encodePubKey(key: CryptoKey) {
  const ANDROID_PUBKEY_MODULUS_SIZE = 2048;
  const MODULUS_SIZE_BYTES = ANDROID_PUBKEY_MODULUS_SIZE / 8;
  const expPubKey = await crypto.subtle.exportKey('jwk', key);
  const nArr = base64StringToArray(expPubKey.n as string).reverse();
  const eArr = base64StringToArray(expPubKey.e as string).reverse();
  console.log(nArr, eArr);

  const arr = new Uint8Array(3 * 4 + 2 * MODULUS_SIZE_BYTES);
  const dv = new DataView(arr.buffer);
  dv.setUint32(0, MODULUS_SIZE_BYTES / 4, true);
  dv.setUint32(4, 0 /*n0inv*/, true);
  for (let i = 0; i < MODULUS_SIZE_BYTES; i++) {
    dv.setUint8(8 + i, nArr[i]);
  }
  for (let i = 0; i < MODULUS_SIZE_BYTES; i++) {
    dv.setUint8(8 + MODULUS_SIZE_BYTES + i, 0 /*rr*/);
  }
  for (let i = 0; i < 4; i++) {
    dv.setUint8(8 + (2 * MODULUS_SIZE_BYTES) + i, eArr[i]);
  }
  return btoa(String.fromCharCode(...new Uint8Array(dv.buffer))) +
      ' perfetto@webusb';
}