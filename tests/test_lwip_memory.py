import copy
import importlib.util
import json
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location('lwip_memory',Path(__file__).resolve().parents[1]/'scripts/lwip-memory.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
DIGEST = 'a'*64


def fixture():
	values = {'sizeof(memp_pools) / sizeof(memp_pools[0])':9, 'sizeof(lwip_stats.memp) / sizeof(lwip_stats.memp[0])':9, 'sizeof(lwip_stats.mem.err)':2, 'sizeof(lwip_stats.mem.illegal)':2, 'sizeof(lwip_stats.mem)':10}
	static = {'status':'available','objects':[{'name':'ram_heap','bytes':1619}]}
	for i,name in enumerate(MODULE.POOLS):
		desc = 'memp_'+name
		values.update({f'memp_pools[{i}]':0x10001000+16*i,'&'+desc:0x10001000+16*i,desc+'.stats':0x20001000+12*i,f'lwip_stats.memp[{i}]':0x20001000+12*i,desc+'.num':4,desc+'.size':16})
		for field,value in zip(MODULE.FIELDS,(4,1,2,0,0)):
			values[f'(*lwip_stats.memp[{i}]).{field}'] = value
		static['objects'].append({'name':'memp_memory_'+name+'_base','bytes':83})
	for field,value in zip(MODULE.FIELDS,(1600,20,100,0,0)):
		values['lwip_stats.mem.'+field] = value
	return values,static


class LwipMemoryTest(unittest.TestCase):
	def test_observed(self):
		values,static = fixture()
		snapshot = MODULE.capture(values.__getitem__,DIGEST)
		result = MODULE.validate(snapshot,static,DIGEST)
		self.assertEqual(result['status'],'observed_zero_counters')
		self.assertEqual(result['pools']['PBUF_POOL']['max'],2)
		self.assertNotIn('address',json.dumps(snapshot))
		self.assertNotIn('ptr',json.dumps(snapshot))

	def test_capture_rejects(self):
		for key,value in [('sizeof(memp_pools) / sizeof(memp_pools[0])',8),('sizeof(lwip_stats.memp) / sizeof(lwip_stats.memp[0])',10),('sizeof(lwip_stats.mem.err)',1),('sizeof(lwip_stats.mem.illegal)',4),('memp_pools[0]',1),('memp_UDP_PCB.stats',0),('lwip_stats.memp[0]',0),('memp_UDP_PCB.stats',0x20041fff)]:
			with self.subTest(key=key,value=value):
				values,_ = fixture(); values[key] = value
				with self.assertRaises(ValueError): MODULE.capture(values.__getitem__,DIGEST)
		values,_ = fixture(); values['memp_TCP_PCB.stats'] = values['memp_UDP_PCB.stats']; values['lwip_stats.memp[1]'] = values['lwip_stats.memp[0]']
		with self.assertRaises(ValueError): MODULE.capture(values.__getitem__,DIGEST)

	def test_error_and_missing(self):
		values,static = fixture(); snapshot = MODULE.capture(values.__getitem__,DIGEST)
		for key,value in [('err',1),('illegal',65535),('used',3),('max',5),('avail',3),('count',5),('element_bytes',30)]:
			with self.subTest(key=key):
				s = copy.deepcopy(snapshot); s['pools']['PBUF'][key] = value
				self.assertEqual(MODULE.validate(s,static,DIGEST)['status'],'observed_error')
		s = copy.deepcopy(snapshot); s['heap'].update(avail=0,used=0,max=0)
		self.assertEqual(MODULE.validate(s,static,DIGEST)['status'],'incomplete')
		s['pools']['PBUF']['err'] = 1
		self.assertEqual(MODULE.validate(s,static,DIGEST)['status'],'observed_error')

	def test_invalid(self):
		values,static = fixture(); snapshot = MODULE.capture(values.__getitem__,DIGEST)
		for key,value in [('version',True),('elf_sha256','b'*64),('counter_bits',16.0),('counter_bits',8),('pools',{}),('heap',[])]:
			with self.subTest(key=key), self.assertRaises(ValueError):
				MODULE.validate(dict(snapshot,**{key:value}),static,DIGEST)
		for value in (True,-1,65536,'1'):
			with self.subTest(value=value), self.assertRaises(ValueError):
				s = copy.deepcopy(snapshot); s['heap']['err'] = value
				MODULE.validate(s,static,DIGEST)
		with self.assertRaises(ValueError): MODULE.validate(snapshot,dict(static,status='not_found'),DIGEST)
		with self.assertRaises(ValueError): MODULE.validate(snapshot,dict(static,objects=static['objects'][:-1]),DIGEST)


if __name__ == '__main__':
	unittest.main()
