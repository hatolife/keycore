"""0117。端子名だけの破損、誤った同時更新、J1のランド順などをメモリ上で試す。"""
import contextlib
import io
from pathlib import Path
import sys
import unittest
import xml.etree.ElementTree as ET

import pcbnew as k

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import check_fg16_pins as pins

path = Path(sys.argv.pop(1)).resolve()
folder = path.parent
drawing = path.stem=='fg16-33-usb'


class Contacts(unittest.TestCase):
	def setUp(self):
		self.xml = ET.parse(folder/'nets.xml')
		self.expected = pins.pins(True)
		self.board = k.LoadBoard(str(path))
		self.checked = pins.schematic(self.xml,self.expected,drawing=drawing)
		self.j = self.board.FindFootprintByReference('J1')

	def pad(self,r,n):
		return self.board.FindFootprintByReference(r).FindPadByNumber(n)

	def test_name_only(self):
		self.xml.find('./libparts/libpart[@part="RP2350A"]/pins/pin[@num="51"]').set('name','USB_DP')
		with self.assertRaisesRegex(ValueError,'Pin names U1'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_function_only(self):
		self.xml.find('./nets/net/node[@ref="U3"][@pin="15"]').set('pinfunction','VCC_15')
		with self.assertRaisesRegex(ValueError,'Pin function U3.15'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_nc_flag(self):
		self.xml.find('./nets/net/node[@ref="U3"][@pin="2"]').set('pintype','passive')
		with self.assertRaisesRegex(ValueError,'NC flag U3.2'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_shared_nc(self):
		a = self.xml.find('./nets/net[@name="unconnected-(J1-SBU1-PadA8)"]')
		ET.SubElement(a,'node',ref='TP90',pin='1')
		with self.assertRaisesRegex(ValueError,'Pin network J1.A8'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_together(self):
		name = 'USB_D_P'
		net = self.xml.find(f'./nets/net[@name="{name}"]')
		net.set('name','D_M')
		self.board.FindNet(name).SetNetname('D_M')
		self.assertEqual(self.pad('J1','A6').GetNetname(),'D_M')
		with self.assertRaisesRegex(ValueError,'Pin network J1.A6'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_missing(self):
		a = self.xml.find('./nets/net[@name="GND"]')
		a.remove(a.find('node[@ref="U2"][@pin="9"]'))
		with self.assertRaisesRegex(ValueError,'Missing pin U2.9'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_extra_branch(self):
		net = self.xml.find('./nets/net[@name="USB_DM"]')
		ET.SubElement(net,'node',ref='TP90',pin='1')
		with self.assertRaisesRegex(ValueError,'USB path USB_DM'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_resistance(self):
		self.xml.find('./components/comp[@ref="R2"]/value').text='510'
		with self.assertRaisesRegex(ValueError,'Resistance R2'):
			pins.schematic(self.xml,self.expected,drawing=drawing)

	def test_net(self):
		self.pad('D1','1').SetNet(self.board.FindNet('USB_VBUS'))
		with self.assertRaisesRegex(ValueError,'Pad net D1.1'):
			pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)

	def test_move(self):
		self.pad('U3','1').SetPosition(self.pad('U3','2').GetPosition())
		with self.assertRaisesRegex(ValueError,'Land position U3.1'):
			pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)

	def test_slot(self):
		self.pad('J1','SH3').SetDrillSize(k.VECTOR2I(600000,1400000))
		with self.assertRaisesRegex(ValueError,'J1 slot SH3'):
			pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)

	def test_shift(self):
		p = self.pad('J1','B8')
		p.SetPosition(p.GetPosition()+k.VECTOR2I(30000,0))
		with self.assertRaisesRegex(ValueError,'J1 land B8'):
			pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)

	def test_board_only(self):
		p,q = self.pad('J1','A6'),self.pad('J1','B7')
		a,b = p.GetPosition(),q.GetPosition()
		p.SetPosition(b)
		q.SetPosition(a)
		with self.assertRaisesRegex(ValueError,'Footprint and board disagree J1'):
			pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)

	def test_result(self):
		order = pins.pcb(self.board,folder,self.expected,self.checked,drawing=drawing)
		self.assertEqual(order,pins.DRAWING if drawing else pins.ORIGINAL)
		with contextlib.redirect_stdout(io.StringIO()):
			pins.report(pins.ORIGINAL,True)
			with self.assertRaisesRegex(ValueError,'J1 disagrees'):
				pins.report(pins.ORIGINAL,False)
			pins.report(pins.DRAWING,False)
			with self.assertRaisesRegex(ValueError,'not reproduced'):
				pins.report(pins.DRAWING,True)


if __name__=='__main__':
	unittest.main()
