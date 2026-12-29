"""0116。評価案の導通と治具位置の取り違えを、保存前のメモリ上で試す。"""
from pathlib import Path
import sys
import unittest

import pcbnew as k

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import check_fg16_short as short

folder = Path(sys.argv.pop(1)).resolve()


class Short(unittest.TestCase):
	def setUp(self):
		self.board = k.LoadBoard(str(folder/(short.NAME+'.kicad_pcb')))
		self.parts,self.nets = short.netlist(folder/'nets.xml',short.SHORT_NETS,(54,74,236))

	def test_open(self):
		for net in ('SE_VCC','USB_BOOT','RUN','SWCLK','SWDIO'):
			with self.subTest(net):
				board = k.LoadBoard(str(folder/(short.NAME+'.kicad_pcb')))
				for track in list(board.GetTracks()):
					if track.GetNetname()==net:
						board.Delete(track)
				with self.assertRaisesRegex(ValueError,'Continuity'):
					short.inspect(board,self.parts,self.nets)

	def test_fixture(self):
		pad = next(f for f in self.board.GetFootprints() if f.GetReference()=='TP8')
		pad.SetPosition(short.point(54.43,77.87))
		with self.assertRaisesRegex(ValueError,'Back pad'):
			short.inspect(self.board,self.parts,self.nets)

	def test_resistor(self):
		self.parts['R7']='0'
		with self.assertRaisesRegex(ValueError,'resistance'):
			short.inspect(self.board,self.parts,self.nets)


if __name__=='__main__':
	unittest.main()
