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


class SaveDevice:
	def __init__(self):
		self.calls = []
		self.initial = 'pending'
		self.result = 'saved'

	def request(self, board, token, target):
		self.calls.append(('request', board, token, target))
		if self.initial == 'lost':
			raise OSError('lost response')
		return self.initial

	def status(self):
		self.calls.append(('status',))
		if self.result == 'lost':
			raise OSError('lost status')
		return self.result


class AdoptionTest(unittest.TestCase):
	def setUp(self):
		TrialTest.setUp(self)
		self.save = SaveDevice()
		self.now = 0

	def adopt(self):
		return self.t.adopt(self.save, 1, clock=lambda: self.now)

	def finish(self):
		self.now = 1
		return self.t.poll_adoption()

	def test_adopt_success(self):
		self.t.start()
		self.assertEqual(self.adopt(), 'saving')
		self.assertEqual(self.h.active, 1)
		for operation in (self.t.cancel, self.t.inspect, self.adopt):
			with self.assertRaises(TrialError):
				operation()
		self.assertEqual(self.finish(), 'adopted')
		self.assertEqual(self.h.active, self.rev)
		self.assertEqual(self.save.calls, [('request', 7, 1, image(8)), ('status',)])
		self.assertEqual(self.t.poll_adoption(), 'adopted')

	def test_adopt_unchanged(self):
		self.t.start()
		self.adopt()
		self.save.result = 'unchanged'
		self.assertEqual(self.finish(), 'adopted')
		self.assertEqual(self.h.active, self.rev)

	def test_adopt_denied(self):
		self.t.start()
		self.adopt()
		self.save.result = 'denied'
		self.assertEqual(self.finish(), 'trial')
		self.assertEqual(self.t.adoption_detail, 'denied')
		with self.assertRaises(TrialError):
			self.adopt()
		self.t.cancel()
		self.assertEqual(self.h.active, 1)

	def test_adopt_lost(self):
		self.t.start()
		self.save.initial = 'lost'
		self.assertEqual(self.adopt(), 'save-uncertain')
		for operation in (self.t.cancel, self.t.inspect, self.adopt):
			with self.assertRaises(TrialError):
				operation()
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(self.h.active, 1)
		self.assertEqual(len(self.save.calls), 1)

	def test_adopt_session_lost(self):
		self.t.start()
		self.adopt()
		self.session = False
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(len(self.save.calls), 1)
		self.assertEqual(self.h.active, 1)

	def test_adopt_preflight_conflict(self):
		self.t.start()
		self.device.image = image(9)
		with self.assertRaises(TrialError):
			self.adopt()
		self.assertEqual(self.save.calls, [])
		self.assertEqual(self.h.active, 1)

	def test_adopt_after_save_conflict(self):
		self.t.start()
		self.adopt()
		self.device.image = image(9)
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(self.h.active, 1)

	def test_adopt_history_conflict(self):
		self.t.start()
		self.adopt()
		self.h.protect(1, True)
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(self.h.active, 1)

	def test_adopt_stopped(self):
		self.t.start()
		self.adopt()
		self.assertEqual(self.t.stop_adoption(), 'save-uncertain')
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(len(self.save.calls), 1)
		self.assertEqual(self.h.active, 1)

	def test_adopt_timeout(self):
		self.t.start()
		self.adopt()
		self.now = 30
		self.assertEqual(self.t.poll_adoption(), 'save-uncertain')
		self.assertEqual(len(self.save.calls), 1)
		self.assertEqual(self.h.active, 1)

	def test_adopt_lost_status(self):
		self.t.start()
		self.adopt()
		self.save.result = 'lost'
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(self.finish(), 'save-uncertain')
		self.assertEqual(len(self.save.calls), 2)
		self.assertEqual(self.h.active, 1)

	def test_adopt_storage_error(self):
		self.t.start()
		self.adopt()
		self.save.result = 'storage-error'
		self.assertEqual(self.finish(), 'save-uncertain')
		with self.assertRaises(TrialError):
			self.t.cancel()
		self.assertEqual(self.h.active, 1)

	def test_adopt_history_preflight(self):
		self.t.start()
		self.h.protect(1, True)
		with self.assertRaises(TrialError):
			self.adopt()
		self.assertEqual(self.save.calls, [])
		self.assertEqual(self.h.active, 1)


if __name__ == '__main__':
	unittest.main()
