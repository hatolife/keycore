"""Offline Chromium → one-use grant → SS44 restore service → simulated Flash."""
import base64
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

from playwright.sync_api import expect, sync_playwright
from test_history_backup_document import compact_fixture, export_device_history, extract_entry
from test_recovery_page import Document, build, ROOT


def exercise(executable):
    document = Document()
    document.feed(build(Path(os.environ['KEYCORE_OPENPGP_PACKAGE'])).decode())
    assert len(document.scripts) == 9
    whole, _ = compact_fixture(True)
    # Choose the ordinary active profile as the source. Entry 20 is required for recovery
    # and must not be offered as an independent import.
    selected = extract_entry(whole, 10)
    incoming = json.loads(export_device_history('keyboard', whole))
    pw = 'synthetic restore passphrase for test only'
    with subprocess.Popen([executable, '--restore-fixture'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
        commands = []

        def transact(cmd, payload=b''):
            commands.append(cmd)
            child.stdin.write(f'{cmd} {len(payload)}\n'.encode() + payload)
            child.stdin.flush()
            size = int(child.stdout.readline(8))
            assert 0 <= size <= 20272
            result = child.stdout.read(size)
            assert len(result) == size
            return result

        def bridge(cmd, data):
            payload = base64.b64decode(data, validate=True)
            return base64.b64encode(transact(cmd, payload)).decode()

        try:
            generation, session = struct.unpack('<II', transact('session'))
            original = json.loads(export_device_history('keyboard', transact('snapshot')))
            with sync_playwright() as playwright:
                browser = playwright.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'), args=['--no-sandbox'])
                page = browser.new_page()
                # No HTTP server or actual authentication data. Playwright provides a secure-origin document locally.
                page.route('**/*', lambda route: route.fulfill(content_type='text/html', body='<main></main>')
                           if route.request.url == 'https://keycore.invalid/' else route.abort())
                page.goto('https://keycore.invalid/')
                page.expose_function('fixture', bridge)
                for script in document.scripts[:-1]:
                    page.add_script_tag(content=script)
                for name in ['manager-history-transfer.js', 'manager-history-restore.js']:
                    page.add_script_tag(path=str(ROOT / 'configurator' / name))
                incoming_file, previous = page.evaluate('''async ([generation,session,original,incoming,pw])=>{
                    const encode=b=>btoa(String.fromCharCode(...b));
                    const bytes=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));
                    const request=async(op,b=[])=>bytes(await fixture(op,encode(b)));
                    const encrypt=async doc=>{
                        const raw=new TextEncoder().encode(JSON.stringify(doc));
                        try{return await RecoveryCrypto.encrypt(raw,[],pw);}finally{raw.fill(0);}
                    };
                    const proof=await encrypt(original),cipher=await encrypt(incoming);
                    const rows=RecoveryBackup.deviceHistory(original.sections.keyboard,false).items
                        .map(x=>({id:x.id,name:x.name,flags:+x.profile+2*x.active+4*x.protected+8*x.recovery_required}));
                    const grants=[];
                    function transfer(revision,whole){
                        const context={device:0x123456789abcdef0n,channel:1n,generation,session,revision,destination:0,whole};
                        return createHistoryTransferClient({context,isCurrent:s=>s.revision===revision&&s.whole===whole,
                            requestGrant:async(scope,purpose,n)=>{
                                if(purpose===3)await request('prior');
                                const grant=await historyTransferGrantRequest(async(path,body)=>{
                                    if(path!=='/api/v1/history-restore-grant')throw Error('Unexpected grant path');
                                    return request('grant',body);
                                })(scope,purpose,n);
                                grants.push(grant);return grant;
                            }});
                    }
                    const complete=async(cipher,revision,encryptEntry)=>RecoveryCrypto.prepareHistoryRestoreTransfer({
                        cipher,method:'passphrase',passphrase:pw,revision,destination:0,whole:true,
                        isCurrent:(r,d)=>r===revision&&d===0,encryptEntry});
                    const add=transfer(1,false);
                    const wrong=await complete(cipher,1,add.encryptPrevious);
                    await request('reject',wrong);wrong.fill(0);
                    for(const options of [{whole:true,entryId:10,destination:0},{whole:true,destination:2},{whole:1,destination:0}]){
                        let issued=false,failed=false;
                        try{
                            await RecoveryCrypto.prepareHistoryRestoreTransfer({...options,cipher,method:'passphrase',
                                passphrase:pw,revision:1,isCurrent:()=>true,encryptEntry:()=>{issued=true;}});
                        }catch(_){failed=true;}
                        if(!failed||issued)throw Error('ambiguous source accepted');
                    }
                    const proofFor=source=>({encryptPrevious:source.encryptPrevious,
                        verify:async b=>{await request('prove',b);return true;}});
                    const client=createHistoryRestoreClient(request,async attempt=>{
                        const b=new Uint8Array(4);new DataView(b.buffer).setUint32(0,attempt,true);
                        await request('authenticate',b);b.fill(0);return true;
                    });
                    const ui=mountHistoryRestoreFromBackup(document.querySelector('main'),client,1,rows,{
                        cryptoAdapter:RecoveryCrypto,isCurrent:(r,d)=>r===1&&d===0,
                        encryptEntry:add.encryptEntry,backupProof:proofFor(add)},()=>add.clear());
                    window.doWhole=async current=>{
                        ui.clear();add.clear();
                        const all=transfer(2,true),backup=await encrypt(current);
                        const replacement=createHistoryRestoreClient(request,async attempt=>{
                            const b=new Uint8Array(4);new DataView(b.buffer).setUint32(0,attempt,true);
                            await request('authenticate',b);b.fill(0);return true;
                        });
                        const active=RecoveryBackup.deviceHistory(current.sections.keyboard,false).items
                            .map(x=>({id:x.id,name:x.name,flags:+x.profile+2*x.active+4*x.protected+8*x.recovery_required}));
                        const page=mountHistoryRestoreFromBackup(document.querySelector('main'),replacement,2,active,{
                            cryptoAdapter:RecoveryCrypto,isCurrent:(r,d)=>r===2&&d===0,
                            whole:true,encryptEntry:all.encryptEntry,backupProof:proofFor(all)},()=>all.clear());
                        window.finishWhole=()=>{
                            page.clear();all.clear();backup.fill(0);proof.fill(0);cipher.fill(0);
                            return grants.length===5&&grants.every(g=>g.every(v=>v===0));
                        };
                        return [encode(proof),encode(backup)];
                    };
                    return [encode(cipher),encode(proof)];
                }''', [generation, session, original, incoming, pw])
                page.get_by_label('バックアップファイル').set_input_files(dict(
                    name='selection.pgp', mimeType='application/octet-stream', buffer=base64.b64decode(incoming_file)))
                page.get_by_label('復号用パスフレーズ').fill(pw)
                page.get_by_label('復元元の世代ID').fill('10')
                page.get_by_label('復元先', exact=True).select_option('0')
                button = lambda name: page.get_by_role('button', name=name, exact=True)
                def prove(image):
                    expect(button('復元候補を取得')).to_be_disabled()
                    page.get_by_label('復帰用の暗号化ファイル').set_input_files(dict(
                        name='prior.pgp', mimeType='application/octet-stream', buffer=base64.b64decode(image)))
                    page.get_by_label('復帰用パスフレーズ').fill(pw)
                    button('復元候補を取得').click()
                    expect(page.get_by_label('復帰用パスフレーズ')).to_have_value('')
                    expect(page.get_by_label('復帰用の暗号化ファイル')).to_have_value('')
                prove(previous)
                expect(page.get_by_role('status')).to_contain_text('差分を確認')
                expect(page.get_by_label('復号用パスフレーズ')).to_have_value('')
                expect(page.get_by_label('バックアップファイル')).to_have_value('')
                expect(button('再認証')).to_be_disabled()
                page.get_by_role('checkbox').check()
                button('再認証').click()
                expect(button('物理承認後に確定')).to_be_enabled()
                transact('physical')
                button('物理承認後に確定').click()
                button('結果確認').click()
                expect(page.get_by_role('status')).to_contain_text('保存完了')
                restored = transact('readback')
                assert len(restored) == len(selected) and restored[80:] == selected[80:]
                assert commands.count('commit') == 1
                current = json.loads(export_device_history('keyboard', transact('snapshot')))
                source, previous = page.evaluate('v=>doWhole(v)', current)
                expect(page.get_by_label('復元元の世代ID')).to_have_count(0)
                page.get_by_label('バックアップファイル').set_input_files(dict(
                    name='whole.pgp', mimeType='application/octet-stream', buffer=base64.b64decode(source)))
                page.get_by_label('復号用パスフレーズ').fill(pw)
                expect(button('復元候補を取得')).to_be_disabled()
                page.get_by_label('復元先', exact=True).select_option('all')
                prove(previous)
                expect(page.get_by_role('status')).to_contain_text('差分を確認')
                expect(page.get_by_label('復号用パスフレーズ')).to_have_value('')
                expect(page.get_by_label('バックアップファイル')).to_have_value('')
                expect(page.get_by_role('list')).to_contain_text('削除：')
                expect(button('再認証')).to_be_disabled()
                page.get_by_role('checkbox').check()
                button('再認証').click()
                expect(button('物理承認後に確定')).to_be_enabled()
                transact('physical')
                button('物理承認後に確定').click()
                button('結果確認').click()
                expect(page.get_by_role('status')).to_contain_text('保存完了')
                assert commands.count('whole') == 3 and commands.count('commit') == 2
                assert page.evaluate('finishWhole()')
                transact('whole-result')
                browser.close()
                assert child.wait(timeout=15) == 0
        finally:
            if child.poll() is None:
                child.terminate()
    print('SS44 OpenPGP → Web Crypto → Mbed TLS → selective and whole restore PASS')


if __name__ == '__main__':
    exercise(sys.argv[1])
