import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from save_workflow import SaveWorkflow


class Client:
	def __init__(self):
		self.calls = []
		self.initial = 'pending'
		self.result = 'saved'
		self.fail_request = False
		self.fail_status = False

	def request(self, board, token, image):
		self.calls.append(('request', board, token, image))
		if self.fail_request:
			raise OSError('lost response')
		return self.initial

	def status(self):
		self.calls.append(('status',))
		if self.fail_status:
			raise RuntimeError('session lost')
		return self.result


class WorkflowTest(unittest.TestCase):
	def setUp(self):
		self.c = Client()
		self.now = 0
		self.w = SaveWorkflow(self.c, timeout=2, interval=0.25, clock=lambda:self.now)

	def start(self):
		return self.w.start(7, 1, b'image')

	def test_success(self):
		self.assertEqual(self.start(), 'pending')
		self.assertEqual(self.w.poll(), 'pending')
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'saved')
		self.assertEqual(self.w.poll(), 'saved')
		with self.assertRaises(RuntimeError): self.start()
		self.assertEqual(self.c.calls, [('request',7,1,b'image'),('status',)])

	def test_deadline(self):
		self.start()
		self.now = 2
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 1)

	def test_request_lost(self):
		self.c.fail_request = True
		self.assertEqual(self.start(), 'uncertain')
		self.now = 1
		self.assertEqual(self.w.poll(), 'uncertain')
		with self.assertRaises(RuntimeError): self.start()
		self.assertEqual(len(self.c.calls), 1)

	def test_status_lost(self):
		self.start()
		self.c.fail_status = True
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'uncertain')
		self.now = 1
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 2)

	def test_result(self):
		for result in ('unchanged','denied','busy','expired','conflict','invalid','idle','storage-error','commit-uncertain','unexpected'):
			with self.subTest(result=result):
				self.setUp()
				self.start()
				self.c.result = result
				self.now = 0.25
				expected = result if result not in ('idle','storage-error','commit-uncertain','unexpected') else 'uncertain'
				self.assertEqual(self.w.poll(), expected)
				self.assertEqual(self.w.detail, result)
				self.assertEqual(len(self.c.calls), 2)

	def test_stop(self):
		self.start()
		self.assertEqual(self.w.stop(), 'uncertain')
		self.now = 1
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 1)

	def test_initial_success_rejected(self):
		self.c.initial = 'saved'
		self.assertEqual(self.start(), 'uncertain')

	def test_interval(self):
		self.start()
		self.c.result = 'pending'
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'pending')
		self.now = 0.49
		self.assertEqual(self.w.poll(), 'pending')
		self.assertEqual(len(self.c.calls), 2)
		self.now = 0.5
		self.c.result = 'unchanged'
		self.assertEqual(self.w.poll(), 'unchanged')
		self.assertEqual(len(self.c.calls), 3)

	def test_invalid_config(self):
		for timeout, interval in ((0,0.1),(31,1),(1,2),(1,0),(float('nan'),1),(1,float('inf'))):
			with self.subTest(timeout=timeout, interval=interval):
				with self.assertRaises(ValueError): SaveWorkflow(self.c,timeout=timeout,interval=interval)

	def test_invalid_clock_before_request(self):
		for value in (float('nan'), float('inf'), 'bad', True, 1e100):
			with self.subTest(value=value):
				self.setUp()
				self.now = value
				self.assertEqual(self.start(), 'uncertain')
				self.assertEqual(self.c.calls, [])
				with self.assertRaises(RuntimeError): self.start()

	def test_clock_rollback_before_poll(self):
		self.now = 1
		self.start()
		self.now = 0
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 1)

	def test_request_crosses_deadline(self):
		request = self.c.request
		def slow(*args):
			result = request(*args)
			self.now = 2
			return result
		self.c.request = slow
		self.assertEqual(self.start(), 'uncertain')
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 1)

	def test_status_crosses_deadline(self):
		self.start()
		status = self.c.status
		def slow():
			result = status()
			self.now = 2
			return result
		self.c.status = slow
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 2)

	def test_clock_invalid_after_status(self):
		self.start()
		status = self.c.status
		def fail():
			result = status()
			self.now = float('nan')
			return result
		self.c.status = fail
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 2)

	def test_stop_during_request(self):
		request = self.c.request
		def stop(*args):
			result = request(*args)
			self.assertEqual(self.w.stop(), 'uncertain')
			return result
		self.c.request = stop
		self.assertEqual(self.start(), 'uncertain')
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 1)

	def test_stop_during_status(self):
		self.start()
		status = self.c.status
		def stop():
			result = status()
			self.assertEqual(self.w.stop(), 'uncertain')
			return result
		self.c.status = stop
		self.now = 0.25
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(self.w.poll(), 'uncertain')
		self.assertEqual(len(self.c.calls), 2)


if __name__ == '__main__':
	unittest.main()
