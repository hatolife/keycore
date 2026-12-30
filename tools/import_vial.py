#!/usr/bin/env python3
import argparse
import json
from pathlib import Path
import re
import struct
import sys
import zlib


KEYS = {f'KC_{chr(65+i)}': 4+i for i in range(26)}
KEYS.update({f'KC_{n}': 30+i for i, n in enumerate('1234567890')})
KEYS.update({f'KC_F{i}': 57+i for i in range(1, 13)})
KEYS.update(dict(zip(('KC_ENTER','KC_ESCAPE','KC_BSPACE','KC_TAB','KC_SPACE','KC_MINUS','KC_EQUAL','KC_LBRACKET','KC_RBRACKET','KC_BSLASH','KC_NONUS_HASH','KC_SCOLON','KC_QUOTE','KC_GRAVE','KC_COMMA','KC_DOT','KC_SLASH','KC_CAPSLOCK'), range(40, 58))))
KEYS.update(dict(zip(('KC_PSCREEN','KC_SCROLLLOCK','KC_PAUSE','KC_INSERT','KC_HOME','KC_PGUP','KC_DELETE','KC_END','KC_PGDOWN','KC_RIGHT','KC_LEFT','KC_DOWN','KC_UP'), range(70, 83))))
KEYS.update({'KC_RO': 0x87, 'KC_HENK': 0x8a, 'KC_MHEN': 0x8b, 'KC_JYEN': 0x89})
KEYS.update({f'KC_{name}': 83+i for i, name in enumerate('NUMLOCK KP_SLASH KP_ASTERISK KP_MINUS KP_PLUS KP_ENTER KP_1 KP_2 KP_3 KP_4 KP_5 KP_6 KP_7 KP_8 KP_9 KP_0 KP_DOT NONUS_BSLASH APPLICATION'.split())})
KEYS.update({f'KC_{name}': 103+i for i, name in enumerate('KP_EQUAL F13 F14 F15 F16 F17 F18 F19 F20 F21 F22 F23 F24 EXEC HELP'.split())})
KEYS.update({f'KC_{name}': 119+i for i, name in enumerate('SLCT STOP AGIN UNDO CUT COPY PSTE FIND'.split())})
KEYS.update({f'KC_{name}': 133+i for i, name in enumerate('KP_COMMA'.split())})
KEYS.update({f'KC_{name}': 136+i for i, name in enumerate('KANA'.split())})
KEYS.update({f'KC_{name}': 144+i for i, name in enumerate('LANG1 LANG2'.split())})
ALIASES = {"KC_ENT":"KC_ENTER","KC_ESC":"KC_ESCAPE","KC_BSPC":"KC_BSPACE","KC_SPC":"KC_SPACE","KC_MINS":"KC_MINUS","KC_EQL":"KC_EQUAL","KC_LBRC":"KC_LBRACKET","KC_RBRC":"KC_RBRACKET","KC_BSLS":"KC_BSLASH","KC_NUHS":"KC_NONUS_HASH","KC_SCLN":"KC_SCOLON","KC_QUOT":"KC_QUOTE","KC_GRV":"KC_GRAVE","KC_ZKHK":"KC_GRAVE","KC_COMM":"KC_COMMA","KC_SLSH":"KC_SLASH","KC_CLCK":"KC_CAPSLOCK","KC_CAPS":"KC_CAPSLOCK","KC_PSCR":"KC_PSCREEN","KC_SLCK":"KC_SCROLLLOCK","KC_BRMD":"KC_SCROLLLOCK","KC_PAUS":"KC_PAUSE","KC_BRK":"KC_PAUSE","KC_BRMU":"KC_PAUSE","KC_INS":"KC_INSERT","KC_DEL":"KC_DELETE","KC_PGDN":"KC_PGDOWN","KC_RGHT":"KC_RIGHT","KC_NLCK":"KC_NUMLOCK","KC_PSLS":"KC_KP_SLASH","KC_PAST":"KC_KP_ASTERISK","KC_PMNS":"KC_KP_MINUS","KC_PPLS":"KC_KP_PLUS","KC_PENT":"KC_KP_ENTER","KC_PDOT":"KC_KP_DOT","KC_NUBS":"KC_NONUS_BSLASH","KC_APP":"KC_APPLICATION","KC_PEQL":"KC_KP_EQUAL","KC_PCMM":"KC_KP_COMMA","KC_EXECUTE":"KC_EXEC","KC_SELECT":"KC_SLCT","KC_AGAIN":"KC_AGIN","KC_PASTE":"KC_PSTE","KC_INT1":"KC_RO","KC_INT2":"KC_KANA","KC_INT3":"KC_JYEN","KC_INT4":"KC_HENK","KC_INT5":"KC_MHEN","KC_HAEN":"KC_LANG1","KC_HANJ":"KC_LANG2","KC_TRANSPARENT":"KC_TRNS","KC_LCTRL":"KC_LCTL","KC_RCTRL":"KC_RCTL","KC_LSHIFT":"KC_LSFT","KC_RSHIFT":"KC_RSFT","KC_LOPT":"KC_LALT","KC_ROPT":"KC_RALT","KC_ALGR":"KC_RALT","KC_LCMD":"KC_LGUI","KC_LWIN":"KC_LGUI","KC_RCMD":"KC_RGUI","KC_RWIN":"KC_RGUI","KC_P0":"KC_KP_0","KC_P1":"KC_KP_1","KC_P2":"KC_KP_2","KC_P3":"KC_KP_3","KC_P4":"KC_KP_4","KC_P5":"KC_KP_5","KC_P6":"KC_KP_6","KC_P7":"KC_KP_7","KC_P8":"KC_KP_8","KC_P9":"KC_KP_9"}
SHIFTED = {"KC_EXLM":30,"KC_AT":31,"KC_HASH":32,"KC_DLR":33,"KC_PERC":34,"KC_CIRC":35,"KC_AMPR":36,"KC_ASTR":37,"KC_LPRN":38,"KC_RPRN":39,"KC_UNDS":45,"KC_PLUS":46,"KC_LCBR":47,"KC_RCBR":48,"KC_PIPE":49,"KC_COLN":51,"KC_DQUO":52,"KC_TILD":53,"KC_LT":54,"KC_GT":55,"KC_QUES":56}
MODS = {'LCTL':1,'LSFT':2,'LALT':4,'LGUI':8,'RCTL':16,'RSFT':32,'RALT':64,'RGUI':128,'SGUI':10}

# Vialの複合修飾名を通常キーと分離する。
WRAPPERS = {**MODS, **{"C_S":3,"LCS":3,"LCA":5,"LCG":9,"LSA":6,"LAG":12,"LSG":10,"LCAG":13,"RCG":144,"MEH":7,"HYPR":15}}
HOLD_WRAPPERS = {k:v for k,v in WRAPPERS.items() if k != 'HYPR'}
HOLD_WRAPPERS.update({'RCAG':208,'ALL':15})

def canonical(value):
    return ALIASES.get(value, value) if isinstance(value, str) else value


def action(value, layers):
    value = canonical(value)
    if value == 'KC_NO':
        return (0,0,0,0)
    if value == 'KC_TRNS':
        return (0,0,0,2)
    if value in KEYS:
        return (KEYS[value],0,0,0)
    if value in SHIFTED:
        return (SHIFTED[value],2,0,0)
    if value.startswith('KC_') and value[3:] in MODS and value[3:] != 'SGUI':
        return (0,MODS[value[3:]],0,0)
    match = re.fullmatch(r'MO\((\d+)\)', value)
    if match:
        layer = int(match[1])
        if 0 < layer < layers:
            return (0,0,layer,0)
    match = re.fullmatch(r'LT(?:(\d+)\((KC_\w+)\)|\((\d+),\s*(KC_\w+)\))', value)
    if match:
        layer, key = (match[1],match[2]) if match[1] else (match[3],match[4])
        key = canonical(key)
        if 0 < int(layer) < layers and key in KEYS:
            return (KEYS[key],0,int(layer),1)
    match = re.fullmatch(r'(\w+?)(_T)?\((KC_\w+)\)', value)
    if match:
        wrappers = HOLD_WRAPPERS if match[2] else WRAPPERS
        key = canonical(match[3])
        if match[1] in wrappers and key in KEYS:
            return (KEYS[key],wrappers[match[1]],0,1 if match[2] else 0)
    raise ValueError(f'unsupported action: {value}')


def coordinates(layout):
    # 全レイヤーで物理キーの位置が一致することを確認する。
    if not isinstance(layout,list) or not 1 <= len(layout) <= 32:
        raise ValueError('invalid layer count')
    base = layout[0]
    if not isinstance(base,list) or not base or any(not isinstance(row,list) for row in base):
        raise ValueError('invalid matrix')
    shape = [len(row) for row in base]
    cells = [(r,c) for r,row in enumerate(base) for c,v in enumerate(row) if v != -1]
    if not 1 <= len(cells) <= 65535:
        raise ValueError('invalid key count')
    for layer in layout:
        if not isinstance(layer,list) or any(not isinstance(row,list) for row in layer) or [len(row) for row in layer] != shape:
            raise ValueError('inconsistent matrix shape')
        if [(r,c) for r,row in enumerate(layer) for c,v in enumerate(row) if v != -1] != cells:
            raise ValueError('inconsistent physical key positions')
    return cells


def advanced_features(data):
    # キーマップ以外の有効な機能を見落とさない。
    active = []
    for name in ('macro','encoder_layout'):
        if any(data.get(name,[])):
            active.append(name)
    if any(any(v != 'KC_NO' for v in row[:4]) for row in data.get('tap_dance',[])):
        active.append('tap_dance')
    if any(any(v != 'KC_NO' for v in row) for row in data.get('combo',[])):
        active.append('combo')
    if any(row.get('trigger') != 'KC_NO' or row.get('replacement') != 'KC_NO' for row in data.get('key_override',[])):
        active.append('key_override')
    if any(row.get('keycode') != 'KC_NO' or row.get('alt_keycode') != 'KC_NO' for row in data.get('alt_repeat_key',[])):
        active.append('alt_repeat_key')
    return active


def _inspect(data, board_id, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
    if type(data.get('version')) is not int or data['version'] != 1 or type(board_id) is not int or not 0 < board_id <= 0xffffffff:
        raise ValueError('unsupported Vial version or board ID')
    layout = data['layout']
    cells = coordinates(layout)
    if order is None:
        order = cells
    else:
        if any(not isinstance(p,(list,tuple)) or len(p)!=2 or any(type(v) is not int for v in p) for p in order):
            raise ValueError('invalid matrix mapping')
        order = [tuple(p) for p in order]
        if sorted(order) != sorted(cells):
            raise ValueError('mapping must contain every physical key exactly once')
    # SS44の現行製品定義と不一致のイメージを拒否する。
    if board_id == 0x53533434 and (len(order) != 44 or len(layout) != 5):
        raise ValueError('SS44 requires 44 keys and 5 layers')
    # SSS44の0127だけがRAM変更に対応する。1層の0126は読取り専用。
    if board_id == 0x46473136 and (len(order) != 44 or len(layout) != 5):
        raise ValueError('SSS44 FG16 RAM requires 44 keys and 5 layers')
    active = advanced_features(data)
    dance_slots = data.get('tap_dance',[])
    dance_references = []
    payload = bytearray()
    dropped = []
    errors = []
    for layer, rows in enumerate(layout):
        for r,c in order:
            value = rows[r][c]
            if not isinstance(value,str):
                errors.append({'layer':layer,'row':r,'col':c,'key':value,'reason':'non-string key'})
                continue
            match = re.fullmatch(r'TD\((\d+)\)',value)
            if match:
                slot = int(match[1])
                dance_references.append({'layer':layer,'row':r,'col':c,'slot':slot,'defined':slot<len(dance_slots)})
            if (drop_mouse and re.fullmatch(r'KC_(MS_[LRUD]|WH_[LRUD]|BTN[1-8])',value)) or (drop_boot and value == 'QK_BOOT'):
                dropped.append({'layer':layer,'row':r,'col':c,'key':value})
                value = 'KC_NO'
            try:
                payload.extend(action(value,len(layout)))
            except ValueError as e:
                errors.append({'layer':layer,'row':r,'col':c,'key':value,'reason':str(e)})
    blocked = [] if allow_advanced else active
    report = {'keys':len(order),'layers':len(layout),'board_id':board_id,'matrix_order':order,'dropped':dropped,'ignored_advanced':active if allow_advanced else [],'unconverted_settings':data.get('settings',{}),'unconverted_layout_options':data.get('layout_options'),'unconverted_tap_dance':dance_slots,'tap_dance_references':dance_references,'blocked_advanced':blocked,'unsupported_keys':errors,'convertible':not (blocked or errors)}
    return payload,report


def inspect(data, board_id, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
    # GUIとCLIで同じ検査結果を利用する。変換不可でも位置付きの情報を返す。
    return _inspect(data,board_id,order,drop_mouse,drop_boot,allow_advanced)[1]


def convert(data, board_id, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
    payload,report = _inspect(data,board_id,order,drop_mouse,drop_boot,allow_advanced)
    if report['blocked_advanced']:
        raise ValueError('unsupported active features: '+', '.join(report['blocked_advanced']))
    if report['unsupported_keys']:
        raise ValueError('\n'.join(f"{e['layer']}:{e['row']}:{e['col']}: {e['reason']}" for e in report['unsupported_keys']))
    image = struct.pack('<4sBBHI',b'KCKM',1,report['layers'],report['keys'],board_id)+payload
    image += struct.pack('<I',zlib.crc32(image))
    return image,report


def main():
    p = argparse.ArgumentParser(description='Convert Vial keymap to KeyCore KCKM v1 (offline only)')
    p.add_argument('input',type=Path)
    p.add_argument('--board-id',required=True,type=lambda s:int(s,0))
    p.add_argument('--matrix-order',type=Path)
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--output',type=Path)
    mode.add_argument('--inspect',action='store_true',help='report migration blockers without writing a file')
    p.add_argument('--drop-mouse',action='store_true')
    p.add_argument('--drop-boot',action='store_true')
    p.add_argument('--allow-advanced',action='store_true')
    args=p.parse_args()
    try:
        order=json.loads(args.matrix_order.read_text()) if args.matrix_order else None
        data=json.loads(args.input.read_text())
        if args.inspect:
            report=inspect(data,args.board_id,order,args.drop_mouse,args.drop_boot,args.allow_advanced)
            print(json.dumps(report,ensure_ascii=False,indent=2))
            return 0 if report['convertible'] else 1
        image,report=convert(data,args.board_id,order,args.drop_mouse,args.drop_boot,args.allow_advanced)
        # 原本やキーID順序表を出力先として上書きしない。
        for source in (args.input,args.matrix_order):
            if source is not None and (args.output.resolve() == source.resolve() or (args.output.exists() and args.output.samefile(source))):
                raise ValueError('output must not overwrite an input file')
        args.output.write_bytes(image)
        print(json.dumps(report,ensure_ascii=False,indent=2))
    except (ValueError,KeyError,TypeError,OSError) as e:
        print(str(e),file=sys.stderr)
        return 1
    return 0


if __name__=='__main__':
    sys.exit(main())
