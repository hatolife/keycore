import importlib.util
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location('stack', Path(__file__).resolve().parents[1] / 'scripts/reserve-runtime-stack.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)

SOURCE = '''MEMORY
{
    FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xf4000
    RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 256k
    SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k
}
__StackOneBottom __StackOneTop __StackBottom __StackTop __HeapLimit __end__ __scratch_x_end__ __scratch_y_end__
'''


class StackReservationTest(unittest.TestCase):
	def test_reserve(self):
		result=MODULE.reserve(SOURCE)
		self.assertIn('FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xf4000',result)
		self.assertIn('RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 240k',result)
		self.assertIn('SCRATCH_X(rwx) : ORIGIN = 0x2003c000, LENGTH = 16k',result)
		self.assertIn('SCRATCH_Y(rwx) : ORIGIN = 0x20040000, LENGTH = 8k',result)
		self.assertIn('ASSERT(__StackOneBottom == 0x2003c000',result)
		self.assertIn('ASSERT(__StackBottom == 0x20040000',result)
		self.assertIn('ASSERT(__scratch_x_end__ <= __StackOneBottom',result)

	def test_reject(self):
		for text in (SOURCE.replace('256k','255k'),SOURCE+SOURCE,SOURCE.replace('__StackBottom','other'),MODULE.reserve(SOURCE)):
			with self.assertRaises(ValueError):
				MODULE.reserve(text)


if __name__=='__main__':
	unittest.main()
