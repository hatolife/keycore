from test_keymap_history import image, DATE, History
from keymap_trial import Trial, TrialError
import unittest


class Device:
	def __init__(self):
		self.image = image(4)
		self.calls = 0
		self.online = True
		self.fail = False

	def dump(self, board):
		if not self.online:
			raise OSError('disconnected')
		return self.image

	def apply(self, target):
		self.calls += 1
		self.image = target
		if self.fail:
			raise OSError('lost commit response')


class TrialTest(unittest.TestCase):
	def setUp(self):
		self.h = History(image(4), saved_at=DATE)
		self.rev = self.h.save(image(8), 'Trial', saved_at=DATE)
		self.device = Device()
		self.session = True
		self.t = Trial(self.device, self.h, self.rev, lambda: self.session)

	def test_cancel(self):
		self.t.start()
		self.assertEqual(self.device.image, image(8))
		self.assertEqual(self.h.active, 1)
		self.t.cancel()
		self.assertEqual(self.device.image, image(4))
		self.assertEqual(self.t.state, 'restored')
		self.assertEqual(self.device.calls, 2)

	def test_unknown_commit(self):
		self.device.fail = True
		with self.assertRaises(TrialError):
			self.t.start()
		self.assertEqual(self.t.state,'uncertain')
		with self.assertRaises(TrialError):
			self.t.cancel()
		self.assertEqual(self.device.calls,1)
		self.assertEqual(self.t.inspect(),'trial')
		self.device.fail = False
		self.t.cancel()
		self.assertEqual(self.device.image,image(4))

	def test_conflict(self):
		self.device.image = image(9)
		with self.assertRaises(TrialError):
			self.t.start()
		self.assertEqual(self.t.inspect(),'conflict')
		self.assertEqual(self.device.calls,0)
		self.assertEqual(self.t.recovery_image(),image(4))

	def test_session_and_rollback_conflict(self):
		self.t.start()
		self.session = False
		with self.assertRaises(TrialError):
			self.t.cancel()
		self.assertEqual(self.device.calls,1)
		with self.assertRaises(TrialError):
			self.t.inspect()
		self.assertEqual(self.t.state,'uncertain')

	def test_changed_during_trial(self):
		self.t.start()
		self.device.image = image(9)
		with self.assertRaises(TrialError):
			self.t.cancel()
		self.assertEqual(self.t.inspect(),'conflict')
		self.assertEqual(self.device.calls,1)


if __name__ == '__main__':
	unittest.main()
