"""FG16の製造データと端子表の取り違えを検出する。KiCad本体の照合は別途実行する。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import check_rp2350ss_fg16 as fg


class Fg16(unittest.TestCase):
	def setUp(self):
		self.bom = fg.rows(fg.CAM/'BOM.csv')
		self.cpl = fg.rows(fg.CAM/'CPL.csv')
		self.parts = {'J1':'FG-C51911911','R1':'5.1k','R2':'5.1k','R3':'27R','R4':'27R',
			'U1':'RP2350A-A4','U2':'W25Q128JVPIQ','U3':'SE050C1HQ1/Z01SCZ','R12':'3.3k','R13':'3.3k',
			'R17':'10k','C19':'100n','C2':'10u / 6.3V','C25':'100n / 10V'}
		self.positions = {r['Designator']:dict(PosX=r['Mid X'],PosY=r['Mid Y'],Rot=r['Rotation'],Side='top',
			Val=self.parts.get(r['Designator'],'')) for r in fg.rows(fg.CAM/'led-fitted/CPL.csv')}
		self.positions.update(C20={},C21={})
		self.positions['J1']['PosY'] = '-50'

	def check(self,led=False):
		fg.check_parts(self.parts,self.positions,self.bom,self.cpl,led)

	def test_sets(self):
		self.check()
		with self.assertRaises(ValueError): self.check(True)
		self.bom = fg.rows(fg.CAM/'led-fitted/BOM.csv')
		self.cpl = fg.rows(fg.CAM/'led-fitted/CPL.csv')
		self.check(True)
		with self.assertRaises(ValueError): self.check()

	def test_required_parts(self):
		for ref in tuple(self.parts):
			value = self.parts.pop(ref)
			with self.subTest(missing=ref),self.assertRaisesRegex(ValueError,'^Review part '+ref+'$'):
				self.check()
			self.parts[ref] = value
			placed = self.positions[ref].pop('Val')
			with self.subTest(placement=ref),self.assertRaisesRegex(ValueError,'^Review part '+ref+'$'):
				self.check()
			self.positions[ref]['Val'] = placed
		for ref,wrong in [('J1','USB-C'),('R1','27R'),('R2','27R'),('R3','5.1k'),('R4','5.1k')]:
			saved = self.parts[ref]
			self.parts[ref] = self.positions[ref]['Val'] = wrong
			with self.subTest(usb=ref),self.assertRaisesRegex(ValueError,'^Review part '+ref+'$'):
				self.check()
			self.parts[ref] = self.positions[ref]['Val'] = saved
		self.check()

	def test_discrepancy(self):
		for ref,field,value in [('J1','Mid Y','-50'),('U3','Rotation','90'),('R13','Layer','Bottom'),
				('U3','Mid X','60.16'),('C19','Designator','C20')]:
			original = deepcopy(self.cpl)
			next(r for r in self.cpl if r['Designator']==ref)[field] = value
			with self.subTest(ref=ref),self.assertRaises(ValueError): self.check()
			self.cpl = original
		for ref in self.parts:
			row = next(r for r in self.bom if ref in r['Designator'].split(','))
			old = row['LCSC Part #']
			row['LCSC Part #'] = 'C0'
			with self.subTest(ref=ref),self.assertRaises(ValueError): self.check()
			row['LCSC Part #'] = old
		self.bom.append(self.bom[0])
		with self.assertRaises(ValueError): self.check()

	def test_wrong_interface(self):
		rows = fg.rows(fg.CARRIER/'interface.csv')
		module,carrier = {},{}
		for row in rows:
			net,usage,pad = (row[k] for k in ('Module net','SSS44 reference use','Carrier pad'))
			module.setdefault(net,set()).add(row['Module header']+'.'+row['Module pin'])
			name = {'Reserved / NC':'unconnected-'+pad,'SPLIT_DATA':'data','GND':'GND',
				'5V_SYS: single-source prototype only':'VCC'}.get(usage)
			if not name:
				name = usage[:3].lower()+'_'+str(1+int(usage[3]))
			carrier.setdefault(name,set()).add('U1.'+pad)
		for i in range(1,23):
			carrier['col_%d'%((i-1)%6+1)].add('SW%d.1'%i)
			carrier['row_%d'%((i-1)//6+1)].add('D%d.1'%i)
			carrier['Net-(D%d-A)'%i] = {'D%d.2'%i,'SW%d.2'%i}
		module.update(SE_ENA={'R17.2','U1.27','U3.11'},SE_SDA={'R12.2','U1.32','U3.9'},
			SE_SCL={'R13.2','U1.33','U3.10'},SE_VCC={'C20.1','C21.1','U3.15','U3.18'},
			VBUS_SENSE={'C26.1','R10.1','R9.2','U1.37'})
		module['3V3'].update(('U3.12','C19.1','R12.1','R13.1','R17.1'))
		module['GND'].update(('U3.14','U3.1','U3.17','U3.19','U3.21','C19.2'))
		fg.check_interface(module,carrier,rows)
		for table,net,pin in [(module,'SE_ENA','U3.11'),(module,'SE_SDA','U3.9'),(module,'SE_VCC','U3.15'),
				(module,'3V3','R12.1'),(module,'GP10','J2.13'),(carrier,'row_4','D22.1'),
				(carrier,'col_5','SW5.1'),(carrier,'Net-(D1-A)','D1.2')]:
			table[net].remove(pin)
			with self.subTest(net=net),self.assertRaises(ValueError): fg.check_interface(module,carrier,rows)
			table[net].add(pin)
		wrong = deepcopy(rows)
		for r in wrong:
			if r['Module net'] in ('GP10','GP29'):
				r['SSS44 reference use'] = 'COL4' if r['Module net']=='GP10' else 'SPLIT_DATA'
		with self.assertRaises(ValueError): fg.check_interface(module,carrier,wrong)


if __name__=='__main__':
	unittest.main()
