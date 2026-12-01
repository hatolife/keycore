import sys
from pathlib import Path
import unittest
import struct
import zlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from import_vial import convert, action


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

if __name__=='__main__':
    unittest.main()
