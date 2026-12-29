"""0115。ネット名だけの検査では見逃す電源経路の退行を検出する。"""
from pathlib import Path
import sys
import unittest

import pcbnew as k

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from check_fg16_power import F, audit, box, copper, point, xy
from fg16_regulator import NAME

folder = Path(sys.argv.pop(1)).resolve()


class Regulator(unittest.TestCase):
	def setUp(self):
		self.board = k.LoadBoard(str(folder/(NAME+'.kicad_pcb')))

	def check(self,message):
		with self.assertRaisesRegex(ValueError,message):
			audit(self.board,*copper(self.board),regulator=True)

	def test_filter(self):
		self.board.FindFootprintByReference('R5').SetValue('0R')
		self.check('component R5')

	def test_via(self):
		t, = [t for t in self.board.GetTracks()
			if isinstance(t,k.PCB_VIA) and xy(t.GetStart())==(60.43,68.08)]
		self.board.Delete(t)
		self.check('ground island')

	def test_shared(self):
		link = k.PCB_TRACK(self.board)
		link.SetStart(point(60.43,68.08))
		link.SetEnd(point(61.13,67.94))
		link.SetNet(self.board.FindNet('GND'))
		link.SetLayer(F)
		link.SetWidth(200000)
		self.board.Add(link)
		self.check('ground island')

	def test_fb(self):
		t, = [t for t in self.board.GetTracks() if t.GetNetname()=='1V1' and
			xy(t.GetStart())==(58.415,68.42)]
		self.board.Delete(t)
		self.check('FB path')

	def test_lx(self):
		for layer in (k.In1_Cu,k.In2_Cu,k.B_Cu):
			with self.subTest(layer):
				shapes,centres = copper(self.board)
				shapes[layer,'GND'].BooleanAdd(box(59.36,68.1,59.44,68.2))
				with self.assertRaisesRegex(ValueError,'below LX'):
					audit(self.board,shapes,centres,regulator=True)

	def test_below_inductor(self):
		shapes,centres = copper(self.board)
		shapes[k.In2_Cu,'3V3'].BooleanAdd(box(60.41,66.5,60.47,66.55))
		with self.assertRaisesRegex(ValueError,'below L1'):
			audit(self.board,shapes,centres,regulator=True)

	def test_ground_neck(self):
		shapes,centres = copper(self.board)
		shapes[k.In1_Cu,'GND'].BooleanSubtract(box(57,70.8,61.5,71))
		with self.assertRaisesRegex(ValueError,'In1 return'):
			audit(self.board,shapes,centres,regulator=True)

	def test_polarity(self):
		f = self.board.FindFootprintByReference('L1')
		dot, = [g for g in f.GraphicalItems() if g.GetLayer()==k.F_Fab and g.GetShape()==k.SHAPE_T_CIRCLE]
		dot.Move(point(1.4,0))
		self.check('orientation')


if __name__=='__main__':
	unittest.main()
