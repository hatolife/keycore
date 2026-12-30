import sys
import json
import subprocess
import tempfile
from pathlib import Path
import unittest
import struct
import zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from import_vial import convert, action, inspect


class ImportTest(unittest.TestCase):
    def test_actions(self):
        self.assertEqual(action('KC_JYEN',5),(0x89,0,0,0))
        self.assertEqual(action('KC_HENK',5),(0x8a,0,0,0))
        self.assertEqual(action('KC_MHEN',5),(0x8b,0,0,0))
        self.assertEqual(action('LCTL_T(KC_C)',5),(6,1,0,1))
        self.assertEqual(action('LT3(KC_Q)',5),(20,0,3,1))
        self.assertEqual(action('LSFT(KC_1)',5),(30,2,0,0))
        self.assertEqual(action('SGUI(KC_S)',5),(22,10,0,0))
        self.assertEqual(action('MO(1)',5),(0,0,1,0))
        with self.assertRaises(ValueError): action('LT5(KC_Q)',5)

    def test_combined_modifiers(self):
        for name, mods in [('C_S',3),('LCS',3),('LCA',5),('LCG',9),('LSA',6),('LAG',12),('LSG',10),('LCAG',13),('RCG',144),('MEH',7)]:
            self.assertEqual(action(name+'(KC_ENT)',5),(40,mods,0,0))
            self.assertEqual(action(name+'_T(KC_ENT)',5),(40,mods,0,1))
        self.assertEqual(action('HYPR(KC_A)',5),(4,15,0,0))
        self.assertEqual(action('ALL_T(KC_A)',5),(4,15,0,1))
        self.assertEqual(action('RCAG_T(KC_A)',5),(4,208,0,1))
        with self.assertRaises(ValueError): action('KC_MEH',5)
        with self.assertRaises(ValueError): action('HYPR_T(KC_A)',5)

    def test_shifted_symbols(self):
        for name, usage in zip('EXLM AT HASH DLR PERC CIRC AMPR ASTR LPRN RPRN UNDS PLUS LCBR RCBR PIPE COLN DQUO TILD LT GT QUES'.split(), [30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 47, 48, 49, 51, 52, 53, 54, 55, 56]):
            self.assertEqual(action('KC_'+name,5),(usage,2,0,0))
        with self.assertRaises(ValueError): action('LT(1, KC_EXLM)',5)

    def test_sss44_fg16(self):
        for keys,layers in [(43,5),(45,5),(44,4),(44,1),(44,6)]:
            with self.assertRaisesRegex(ValueError,'SSS44 FG16'):
                convert({'version':1,'layout':[[['KC_A']*keys]]*layers},0x46473136)
        image,report=convert({'version':1,'layout':[[['KC_A']*44]]*5},0x46473136)
        self.assertEqual(report['keys'],44)
        self.assertEqual(image[:12],struct.pack('<4sBBHI',b'KCKM',1,5,44,0x46473136))
        self.assertEqual(len(image),896)

    def test_conversion(self):
        data={'version':1,'layout':[[['KC_A','KC_MS_L',-1]],[['KC_TRNS','QK_BOOT',-1]]]}
        with self.assertRaises(ValueError): convert(data,7)
        image,report=convert(data,7,[(0,1),(0,0)],True,True)
        self.assertEqual(struct.unpack('<4sBBHI',image[:12]),(b'KCKM',1,2,2,7))
        self.assertEqual(image[12:-4],bytes((0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,2)))
        self.assertEqual(struct.unpack('<I',image[-4:])[0],zlib.crc32(image[:-4]))
        self.assertEqual(len(report['dropped']),2)
        with self.assertRaises(ValueError): convert(data,7,[(0,0),(0,0)],True,True)
        data['macro']=[[1]]
        with self.assertRaises(ValueError): convert(data,7,drop_mouse=True,drop_boot=True)
        self.assertEqual(convert(data,7,drop_mouse=True,drop_boot=True,allow_advanced=True)[1]['ignored_advanced'],['macro'])
        data['layout'][1][0][2]='KC_A'
        with self.assertRaises(ValueError): convert(data,7,drop_mouse=True,drop_boot=True,allow_advanced=True)

    def test_inspection(self):
        data={'version':1,'layout':[[['KC_A','KC_MS_L','QK_BOOT','UNKNOWN',42]]],'macro':[[1]],'settings':{'example':175},'layout_options':3}
        report=inspect(data,7,drop_mouse=True)
        self.assertFalse(report['convertible'])
        self.assertEqual(report['blocked_advanced'],['macro'])
        self.assertEqual(report['ignored_advanced'],[])
        self.assertEqual([e['col'] for e in report['unsupported_keys']],[2,3,4])
        self.assertEqual(report['dropped'],[{'layer':0,'row':0,'col':1,'key':'KC_MS_L'}])
        self.assertEqual(report['unconverted_settings'],{'example':175})
        self.assertEqual(report['unconverted_layout_options'],3)
        with self.assertRaises(ValueError): convert(data,7,drop_mouse=True)
        data['layout'][0][0][3:] = ['KC_B','KC_C']
        opts={'drop_mouse':True,'drop_boot':True,'allow_advanced':True}
        report=inspect(data,7,**opts)
        self.assertTrue(report['convertible'])
        self.assertEqual(report['ignored_advanced'],['macro'])
        self.assertEqual(convert(data,7,**opts)[1],report)

    def test_tap_dance_report(self):
        data={'version':1,'layout':[[['TD(0)','TD(2)','KC_A']]],'tap_dance':[['KC_A','KC_B','KC_C','KC_NO',175]]}
        report=inspect(data,7,allow_advanced=True)
        self.assertFalse(report['convertible'])
        self.assertEqual(report['unconverted_tap_dance'],data['tap_dance'])
        self.assertEqual(report['tap_dance_references'],[{'layer':0,'row':0,'col':0,'slot':0,'defined':True},{'layer':0,'row':0,'col':1,'slot':2,'defined':False}])
        with self.assertRaises(ValueError): convert(data,7,allow_advanced=True)

    def test_invalid_board(self):
        data={'version':1,'layout':[[['KC_A']]]}
        for board in (0,-1,True,1.0,0x100000000):
            with self.subTest(board=board), self.assertRaises(ValueError): inspect(data,board)
        self.assertTrue(inspect(data,0xffffffff)['convertible'])

    def test_ss44_dimensions(self):
        board=0x53533434
        with self.assertRaises(ValueError): inspect({'version':1,'layout':[[['KC_A']]]},board)
        layout=[[['KC_A']*44] for _ in range(5)]
        image,report=convert({'version':1,'layout':layout},board)
        self.assertEqual(len(image),896)
        self.assertEqual(report['keys'],44)

    def test_input_not_overwritten(self):
        script=Path(__file__).resolve().parents[1]/'tools'/'import_vial.py'
        with tempfile.TemporaryDirectory() as root:
            src=Path(root)/'layout.vil'
            mapping=Path(root)/'mapping.json'
            src.write_text(json.dumps({'version':1,'layout':[[['KC_A']]]}))
            mapping.write_text('[[0,0]]')
            before=src.read_bytes(),mapping.read_bytes()
            cmd=[sys.executable,str(script),str(src),'--board-id','7','--matrix-order',str(mapping),'--output']
            for output in (src,mapping):
                result=subprocess.run(cmd+[str(output)],capture_output=True,text=True)
                self.assertEqual(result.returncode,1)
                self.assertIn('overwrite',result.stderr)
                self.assertEqual((src.read_bytes(),mapping.read_bytes()),before)

    def test_inspect_cli(self):
        script=Path(__file__).resolve().parents[1]/'tools'/'import_vial.py'
        with tempfile.TemporaryDirectory() as root:
            src=Path(root)/'layout.vil'
            src.write_text(json.dumps({'version':1,'layout':[[['QK_BOOT']]]}))
            before=src.read_bytes()
            cmd=[sys.executable,str(script),str(src),'--board-id','7','--inspect']
            result=subprocess.run(cmd,capture_output=True,text=True)
            self.assertEqual(result.returncode,1)
            self.assertFalse(json.loads(result.stdout)['convertible'])
            result=subprocess.run(cmd+['--drop-boot'],capture_output=True,text=True)
            self.assertEqual(result.returncode,0)
            self.assertTrue(json.loads(result.stdout)['convertible'])
            self.assertEqual(list(Path(root).iterdir()),[src])
            self.assertEqual(src.read_bytes(),before)
            result=subprocess.run(cmd+['--output',str(src)],capture_output=True,text=True)
            self.assertEqual(result.returncode,2)
            self.assertEqual(src.read_bytes(),before)

if __name__=='__main__':
    unittest.main()
