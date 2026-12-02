import unittest
from test_save_client import Device, BOARD, image
from config_client import Client
from save_client import SaveClient
from save_workflow import SaveWorkflow


class IntegrationTest(unittest.TestCase):
	def setUp(self):
		self.device = Device()
		self.connected = True
		self.now = 0
		self.client = Client(self.device)
		self.save = SaveClient(self.client, lambda:self.connected)
		self.workflow = SaveWorkflow(self.save, clock=lambda:self.now)

	def start(self, expected=None):
		if expected is None:
			expected = self.device.live
		return self.workflow.start(BOARD, 1, expected)

	def poll(self):
		self.now += 0.25
		return self.workflow.poll()

	def test_apply_then_explicit_save(self):
		self.client.apply(image())
		self.assertNotIn(9, self.device.ops)
		self.assertEqual(self.start(image()), 'pending')
		self.assertEqual(self.poll(), 'pending')
		self.device.state = 2
		self.assertEqual(self.poll(), 'saved')
		self.assertEqual([op for op in self.device.ops if op >= 9], [9,10,10])

	def test_mismatch(self):
		self.assertEqual(self.start(image()), 'uncertain')
		self.assertNotIn(9, self.device.ops)

	def test_lost_response(self):
		self.device.lost = True
		self.assertEqual(self.start(), 'uncertain')
		self.assertEqual(self.poll(), 'uncertain')
		self.assertEqual([op for op in self.device.ops if op >= 9], [9])

	def test_disconnect(self):
		self.assertEqual(self.start(), 'pending')
		self.connected = False
		self.assertEqual(self.poll(), 'uncertain')
		self.assertNotIn(10, self.device.ops)

	def test_wrong_receipt(self):
		self.assertEqual(self.start(), 'pending')
		self.device.bad = True
		self.assertEqual(self.poll(), 'uncertain')
		self.assertEqual(self.poll(), 'uncertain')
		self.assertEqual([op for op in self.device.ops if op >= 9], [9,10])

	def test_unsupported(self):
		self.device.unsupported = True
		self.assertEqual(self.start(), 'uncertain')
		self.assertEqual(self.poll(), 'uncertain')
		self.assertEqual([op for op in self.device.ops if op >= 9], [9])

	def test_storage_error(self):
		self.assertEqual(self.start(), 'pending')
		self.device.state = 9
		self.assertEqual(self.poll(), 'uncertain')
		self.assertEqual(self.workflow.detail, 'storage-error')
		self.assertEqual(self.poll(), 'uncertain')


if __name__ == '__main__':
	unittest.main()
