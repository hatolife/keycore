"""模擬EP0でPythonの設定保存と履歴クライアントをFG16に接続する。"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from config_client import Client
from history_diagnostic import FG16, HistoryDiagnosticClient
from manager_access import ManagerAccess
from save_client import SaveClient


def check(condition):
	if not condition:
		raise AssertionError('SSS44 history interoperability check failed')


def run(binary):
	with subprocess.Popen([binary, '--webhid'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as sim:
		def exchange(packet):
			check(len(packet) == 16)
			sim.stdin.write(b'H' + packet)
			sim.stdin.flush()
			return sim.stdout.read(16)

		def connected():
			return sim.poll() is None

		client = Client(exchange)
		access = ManagerAccess(lambda action, target: True)
		access.connection_changed(True)
		access.unlock()
		history = HistoryDiagnosticClient(client, access, connected, board=FG16)
		check(history.read().source == 'empty')
		writer = SaveClient(client, connected)
		for token, usage in enumerate((60, 61, 62), 1):
			client.set(43, 4, (usage, 0, 0, 0))
			check(writer.request(FG16, token, client.dump(FG16)) == 'pending')
			check(writer.status() == 'pending')
			sim.stdin.write(b'P')
			for _ in range(110):
				state = writer.status()
				if state != 'pending':
					break
			check(state == 'saved')
		before = history.read_entries()
		check(before.diagnostic.revision == 3 and len(before.entries) == 3)
		check([e.id for e in before.entries] == [1, 2, 3])
		check(before.entries[0].active and before.entries[1].removable)
		sim.stdin.write(b'R')
		access.connection_changed(False)
		access.connection_changed(True)
		access.unlock()
		client = Client(exchange)
		again = HistoryDiagnosticClient(client, access, connected, board=FG16)
		check(again.read_entries() == before and client.get(43, 4) == (62, 0, 0, 0))
		sim.stdin.close()
		check(sim.wait(timeout=10) == 0)
	print('FG16 Python configuration, 3 saves and history readback PASS')


if __name__ == '__main__':
	run(sys.argv[1])
