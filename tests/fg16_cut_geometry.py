"""0116。切断・層間接続・穴の検査器の単体試験。KiCad 10付属のPythonで実行する。"""
from pathlib import Path
import sys
import unittest

import pcbnew as k

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import check_fg16_cut as cut


def box(x1,y1,x2,y2):
	p = k.SHAPE_POLY_SET()
	p.NewOutline()
	for x,y in ((x1,y1),(x1,y2),(x2,y2),(x2,y1)):
		p.Append(x,y)
	return p


class Geometry(unittest.TestCase):
	def test_window(self):
		p = box(0,0,100,20)
		p.BooleanSubtract(box(20,5,60,15))
		self.assertEqual(cut.intervals(p,10),[(0,20),(60,100)])
		self.assertEqual(cut.intervals(p,15),[(0,100)])
		self.assertEqual(cut.intervals(p,20),[])

	def test_bridge(self):
		x = cut.LEFT+10
		a,b = k.F_Cu,k.B_Cu
		top = cut.union([box(x,1,x+20,100),box(x+80,1,x+100,100),box(x,70,x+100,100)])
		shapes = {(a,'V'):top,(b,'V'):box(x,1,x+100,30)}
		p = [('A',k.VECTOR2I(x+10,10),[a]),('B',k.VECTOR2I(x+90,10),[a])]
		self.assertFalse(cut.connectivity(shapes,{'V':p},110)[1])
		self.assertTrue(cut.connectivity(shapes,{'V':p},60)[1])
		p.append(('',k.VECTOR2I(x+10,20),[a,b]))
		self.assertTrue(cut.connectivity(shapes,{'V':p},60)[1])
		p.append(('',k.VECTOR2I(x+90,20),[a,b]))
		self.assertFalse(cut.connectivity(shapes,{'V':p},60)[1])
		p.append(('C',k.VECTOR2I(x+50,20),[a]))
		with self.assertRaisesRegex(ValueError,'centre'):
			cut.connectivity(shapes,{'V':p},60)


if __name__=='__main__':
	unittest.main()
