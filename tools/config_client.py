#!/usr/bin/env python3
import argparse
import json
import struct
import sys
import zlib
from pathlib import Path


PAGE = 0xff44
USAGE = 1
SIZE = 16
STATUS = {1:'version', 2:'invalid', 3:'unsupported', 4:'denied', 5:'busy', 6:'expired', 7:'conflict', 8:'inactive'}


class ProtocolError(RuntimeError):
    pass


class DeviceStatusError(ProtocolError):
    def __init__(self, status):
        self.status = status
        super().__init__('device status: '+STATUS.get(status,str(status)))


def validate_action(a, layers):
    if len(a) != 4 or any(type(v) is not int or not 0 <= v <= 255 for v in a):
        return False
    u, m, l, f = a
    return (l < layers and f in (0,1,2) and not (f == 2 and (u or m or l))
            and (u == 0 or 4 <= u < 224) and not (l and (m or (u and f != 1)))
            and not (f == 1 and (not u or not (m or l))))


class Client:
    def __init__(self, exchange):
        self.exchange = exchange
        self.sequence = 0
        self.faulted = False

    def exchange_checked(self, packet, transaction=False):
        # 通信結果不明後は同じクライアントから追加要求を送らない。
        if self.faulted:
            raise ProtocolError('communication stopped; verify device state before reconnecting')
        try:
            response = self.exchange(bytes(packet))
            if len(response) != SIZE or response[:3] != packet[:3]:
                raise ProtocolError('invalid response or request ID mismatch')
            if transaction:
                if any(response[4:]):
                    raise ProtocolError('invalid transaction response')
            else:
                if response[7] or any(response[12:]):
                    raise ProtocolError('invalid response reserved bytes')
                if not response[3] and packet[1] != 1 and response[4:7] != packet[4:7]:
                    raise ProtocolError('response address mismatch')
            if response[3] and response[3] not in STATUS:
                raise ProtocolError('unknown device status')
        except (OSError, RuntimeError) as e:
            self.faulted = True
            raise ProtocolError('communication uncertain; verify device state before reconnecting: '+str(e)) from e
        if response[3]:
            raise DeviceStatusError(response[3])
        return response

    def request(self, op, key=0, layer=0, action=(0,0,0,0)):
        self.sequence = (self.sequence+1) & 255
        packet = bytearray(SIZE)
        packet[:3] = bytes((1,op,self.sequence))
        struct.pack_into('<H',packet,4,key)
        packet[6] = layer
        packet[8:12] = bytes(action)
        return self.exchange_checked(packet)

    def transaction_request(self, op, payload=bytes(12)):
        if op not in (5,6,7,8) or len(payload) != 12:
            raise ProtocolError('invalid transaction request')
        self.sequence = (self.sequence+1) & 255
        packet = bytes((1,op,self.sequence,0))+payload
        self.exchange_checked(packet,transaction=True)

    def info(self):
        res = self.request(1)
        keys, layers = struct.unpack_from('<HB',res,4)
        if not keys or not 1 <= layers <= 32 or res[8] > 1 or res[9] > 1 or res[10] or res[11]:
            raise ProtocolError('invalid device capabilities')
        return {'keys':keys,'layers':layers,'write_allowed':bool(res[8]),'idle':bool(res[9])}

    def board_id(self):
        try:
            board, = struct.unpack_from('<I',self.request(4),8)
        except DeviceStatusError as e:
            if e.status == 3:
                return None
            raise
        if not board:
            raise ProtocolError('invalid board ID from device')
        return board

    def get(self, key, layer, info=None):
        info = self.info() if info is None else info
        self.check_address(info,key,layer)
        a = tuple(self.request(2,key,layer)[8:12])
        if not validate_action(a,info['layers']):
            raise ProtocolError('invalid action from device')
        return a

    @staticmethod
    def check_address(info, key, layer):
        if not 0 <= key < info['keys'] or not 0 <= layer < info['layers']:
            raise ProtocolError('key or layer out of range')

    def set(self, key, layer, action):
        info = self.info()
        self.check_address(info,key,layer)
        if not validate_action(action,info['layers']):
            raise ProtocolError('invalid requested action')
        if not info['write_allowed'] or not info['idle']:
            raise ProtocolError('device not ready for write; release keys and use physical setting gate')
        # 失敗した書き込みは自動再送しない。結果が不明なら読み出して確認する。
        try:
            result = tuple(self.request(3,key,layer,action)[8:12])
        except DeviceStatusError:
            raise
        except (OSError, RuntimeError) as e:
            self.faulted = True
            raise ProtocolError('write uncertain; verify device state before reconnecting: '+str(e)) from e
        try:
            if result != tuple(action) or self.get(key,layer,info) != result:
                raise ProtocolError('write readback mismatch')
        except (OSError, RuntimeError) as e:
            self.faulted = True
            raise ProtocolError('write readback uncertain; verify device state before reconnecting: '+str(e)) from e
        return result

    def apply(self, image):
        # 全イメージを検証し、旧版や機種の不一致時は書き込みを開始しない。
        image = bytes(image)
        if len(image) < 20:
            raise ProtocolError('invalid keymap size')
        magic, version, layers, keys, board = struct.unpack_from('<4sBBHI',image)
        if magic != b'KCKM' or version != 1 or not 1 <= layers <= 32 or not keys or not board or len(image) != 16+4*keys*layers:
            raise ProtocolError('invalid keymap header')
        if zlib.crc32(image[:-4]) != struct.unpack_from('<I',image,len(image)-4)[0]:
            raise ProtocolError('keymap CRC mismatch')
        if any(not validate_action(tuple(image[i:i+4]),layers) for i in range(12,len(image)-4,4)):
            raise ProtocolError('invalid keymap action')
        if self.board_id() != board:
            raise ProtocolError('board ID mismatch or unsupported firmware')
        info = self.info()
        if info['keys'] != keys or info['layers'] != layers:
            raise ProtocolError('keymap geometry mismatch')
        if not info['write_allowed'] or not info['idle']:
            raise ProtocolError('device not ready for write')
        self.transaction_request(5,struct.pack('<III',board,len(image),0))
        try:
            for offset in range(0,len(image),8):
                self.transaction_request(6,struct.pack('<I',offset)+image[offset:offset+8].ljust(8,b'\x00'))
        except DeviceStatusError:
            # 正常な拒否応答を確認できた場合だけ破棄を試みる。
            try:
                self.transaction_request(8)
            except (OSError,RuntimeError):
                self.faulted = True
            raise
        except (OSError,RuntimeError):
            # 転送結果不明時は追加要求を送らず、本体の期限切れを待つ。
            self.faulted = True
            raise
        # commit応答が失われた場合は再送やabortを行わず、状態不明として扱う。
        try:
            self.transaction_request(7)
            if self.dump(board) != image:
                raise ProtocolError('bulk readback mismatch')
        except (OSError,RuntimeError) as e:
            self.faulted = True
            raise ProtocolError('commit or readback uncertain; read device before retrying: '+str(e)) from e

    def dump(self, board=None):
        actual = self.board_id()
        if actual is not None:
            if board is not None and board != actual:
                raise ProtocolError('board ID mismatch')
            board = actual
        if board is None or not 0 <= board <= 0xffffffff:
            raise ProtocolError('legacy device requires an explicit board ID')
        info = self.info()
        image = bytearray(struct.pack('<4sBBHI',b'KCKM',1,info['layers'],info['keys'],board))
        for layer in range(info['layers']):
            for key in range(info['keys']):
                image.extend(self.get(key,layer,info))
        image.extend(struct.pack('<I',zlib.crc32(image)))
        return image


def devices(hid):
    # VID/PIDだけでは識別しない。設定専用Usageのパスを明示的に選択する。
    return [d for d in hid.enumerate() if d.get('usage_page') == PAGE and d.get('usage') == USAGE]


class HidTransport:
    def __init__(self, device):
        self.device = device

    def __call__(self, packet):
        report = bytes((0,))+packet
        if self.device.send_feature_report(report) != len(report):
            raise ProtocolError('SET_FEATURE incomplete')
        response = bytes(self.device.get_feature_report(0,SIZE+1))
        if len(response) != SIZE+1 or response[0] != 0:
            raise ProtocolError('GET_FEATURE invalid length or report ID')
        return response[1:]


def main():
    p = argparse.ArgumentParser(description='KeyCore configuration HID client (RAM settings only)')
    p.add_argument('--path-hex',help='exact HID path from list')
    sub = p.add_subparsers(dest='command',required=True)
    sub.add_parser('list')
    sub.add_parser('info')
    for name in ('get','set'):
        q=sub.add_parser(name)
        q.add_argument('layer',type=int)
        q.add_argument('key',type=int)
        if name=='set':
            q.add_argument('action',nargs=4,type=lambda x:int(x,0),metavar='BYTE')
    q=sub.add_parser('dump')
    q.add_argument('--board-id',type=lambda x:int(x,0),help='required for legacy firmware; otherwise verified against device')
    q.add_argument('--output',required=True,type=Path)
    q=sub.add_parser('apply',help='atomically apply a KCKM file to RAM (compatible firmware required)')
    q.add_argument('input',type=Path)
    args=p.parse_args()
    try:
        import hid
        found=devices(hid)
        if args.command=='list':
            print(json.dumps([{'path_hex':d['path'].hex(),'vid':d['vendor_id'],'pid':d['product_id'],'product':d.get('product_string')} for d in found],ensure_ascii=False,indent=2))
            return 0
        if not args.path_hex:
            raise ProtocolError('select an explicit --path-hex from list')
        path=bytes.fromhex(args.path_hex)
        if sum(d['path']==path for d in found)!=1:
            raise ProtocolError('configuration HID path not found or ambiguous')
        dev=hid.device()
        try:
            dev.open_path(path)
            client=Client(HidTransport(dev))
            if args.command=='info': print(json.dumps(dict(client.info(),board_id=client.board_id()),indent=2))
            elif args.command=='get': print(json.dumps(client.get(args.key,args.layer)))
            elif args.command=='set': print(json.dumps(client.set(args.key,args.layer,args.action)))
            elif args.command=='apply':
                client.apply(args.input.read_bytes())
                print('Applied and verified RAM keymap.')
            else:
                image=client.dump(args.board_id)
                with args.output.open('xb') as out: out.write(image)
                print('Saved RAM keymap.')
        finally:
            dev.close()
    except (ImportError,ValueError,OSError,RuntimeError) as e:
        print(str(e),file=sys.stderr)
        return 1
    return 0


if __name__=='__main__':
    sys.exit(main())
