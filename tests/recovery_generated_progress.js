// 生成された単体HTMLの実スクリプトと固定暗号ライブラリをNodeで検証する。
// ブラウザーのCSP強制、DOM操作、file://ダウンロードは対象外。
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const { spawnSync } = require('node:child_process');
const path = require('node:path');
const vm = require('node:vm');

async function main() {
	const packagePath = process.env.KEYCORE_OPENPGP_PACKAGE;
	if (!packagePath) {
		throw Error('Set KEYCORE_OPENPGP_PACKAGE to the pinned OpenPGP.js package.');
	}
	const generate = [
		'import sys', 'from pathlib import Path', 'sys.path.insert(0, "scripts")',
		'from build_recovery_html import build', 'sys.stdout.buffer.write(build(Path(sys.argv[1])))',
	].join('\n');
	const built = spawnSync('python3', ['-B', '-c', generate, path.resolve(packagePath)], {
		cwd: path.resolve(__dirname, '..'), encoding: 'utf8', maxBuffer: 8 * 1024 * 1024,
	});
	if (built.error) {
		throw built.error;
	}
	assert.equal(built.status, 0, 'Recovery HTML generation failed: ' + built.stderr);
	const html = built.stdout;
	const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(match => match[1]);
	assert.equal(scripts.length, 9);
	for (const script of scripts) {
		const hash = createHash('sha256').update(script).digest('base64');
		assert.ok(html.includes("&#x27;sha256-" + hash + "&#x27;"), 'Missing script CSP hash');
	}
	// DOMの自動起動は停止し、暗号処理にはNodeのWeb Cryptoを使う。
	globalThis.isSecureContext = false;
	for (const [index, script] of scripts.entries()) {
		vm.runInThisContext(script, { filename: 'generated-recovery-script-' + index + '.js' });
	}
	const id = '1'.repeat(32);
	const times = Object.fromEntries(['created_at', 'registered_at', 'first_seen_at', 'last_verified_at',
		'replaced_at', 'deleted_at', 'last_used_at'].map(key => [key, null]));
	const item = { id, kind: 'u2f', device: 'lost', service: 'example.invalid', rp_id: 'example.invalid',
		account: 'same', comment: '', source: 'user', presence: 'unknown', pin_configured: null,
		recovery: 'pending', times, display_label: '' };
	let inventory = { version: 3, items: [item], replacements: {} };
	let crypto = RecoveryCrypto, codec = RecoveryBackup;
	if (process.argv[2] === '--native') {
		const fixture = spawnSync(process.argv[3], ['--synthetic-inventory'], { encoding: 'utf8', maxBuffer: 4096 });
		assert.equal(fixture.status, 0, 'Native inventory service test failed');
		inventory = JSON.parse(fixture.stdout);
		assert.deepEqual(Object.keys(inventory).sort(), ['device_ids', 'items', 'replacements', 'version']);
		assert.equal(inventory.version, 4);
		assert.equal(inventory.items.length, 1);
		assert.equal(inventory.items[0].id, id);
		assert.equal(inventory.device_ids[id], 'kc1-00112233445566778899aabbccddeeff');
		crypto = RecoveryCrypto.offline;
		codec = RecoveryBackup.offline;
	}
	const sections = { inventory };
	const passphrase = 'KeyCore-test-only-progress-password';
	const plain = new TextEncoder().encode(JSON.stringify({ version: 1, sections }));
	const buffers = [plain];
	try {
		if (inventory.version === 4) {
			assert.throws(() => RecoveryBackup.decode(plain));
			await assert.rejects(RecoveryCrypto.encrypt(plain, [], passphrase));
		}
		const backup = await crypto.encrypt(plain, [], passphrase);
		buffers.push(backup);
		const decoded = await crypto.decrypt(backup, 'passphrase', passphrase);
		buffers.push(decoded);
		const savedInventory = codec.decode(decoded).sections.inventory;
		assert.deepEqual(JSON.parse(JSON.stringify(savedInventory)), inventory);
		const states = new Map([[id, 'checking']]);
		const progress = await RecoveryRevocationProgress.encode(savedInventory, states);
		buffers.push(progress);
		const ciphertext = await RecoveryCrypto.encryptProgress(progress, passphrase);
		buffers.push(ciphertext);
		await assert.rejects(RecoveryCrypto.decryptProgress(ciphertext, 'wrong-password'));
		const tampered = ciphertext.slice();
		buffers.push(tampered);
		tampered[tampered.length - 1] ^= 1;
		await assert.rejects(RecoveryCrypto.decryptProgress(tampered, passphrase));
		const restored = await RecoveryCrypto.decryptProgress(ciphertext, passphrase);
		buffers.push(restored);
		assert.deepEqual(await RecoveryRevocationProgress.restore(savedInventory, restored), states);
		const different = { ...inventory, items: [{ ...inventory.items[0], device: 'other' }] };
		await assert.rejects(RecoveryRevocationProgress.restore(different, restored));
	} finally {
		for (const buffer of buffers) {
			buffer.fill(0);
		}
	}
	console.log('Generated recovery HTML OpenPGP progress PASS (Node Web Crypto; no DOM/file://)');
}

main().catch(error => {
	console.error(error);
	process.exitCode = 1;
});
