# KeyCore Configurator (offline)

index.html をローカルのブラウザで開き、KCKM v1 ファイルを選択して編集する。外部サーバー、インストール、USB接続は不要。編集済みファイルを別名保存する。

キーはボードのキーID順または対応する物理配置で表示する。キー名称選択にも対応する。既存Vial設定は [Vialオフライン移行](vial-import.html) または tools/import_vial.py で変換する。ブラウザ版は事前検査・明示確認後にKCKM v1を出力する。Tap Dance等の未対応参照は拒否する。

ローカルUI試験: Python Playwright、/usr/bin/chromium がある環境で python3 tests/test_configurator.py。製品の実行には不要。

## オンライン試作

`online.html` は設定専用WebHIDを直接利用する。Chromium系ブラウザの安全なコンテキスト（例: `python3 -m http.server 8000 --bind 127.0.0.1 --directory configurator` で http://127.0.0.1:8000/online.html）で開く。外部サービスは不要。ユーザーが明示選択した1台のみ接続し、1キーずつRAMを編集する。認証HIDには接続しない。Pico/SS44通常版は読取のみ、SET_REPORT実転送完了証拠を検査する明示実験版は設定書込みに対応する。Board IDは対応ファームウェアから取得し、保存したKCKMはオフライン版で開ける。同時に複数の設定ツールを使用しない。実USBは未試験。

Board ID取得op=4対応ファームウェアではIDを自動取得する。旧版のUnsupported応答の場合のみ手動入力する。

一括適用試作: KCKMファイル選択後に変更件数を確認し、物理設定許可を維持して明示的に適用する。Board ID対応かつop5〜8対応ファームウェアが必要。全設定をRAMへ適用し、読み戻しを行う。未対応ファームウェアへの個別Setによる代替は行わない。実USB未確認。

## 共通KCKM Codec

`kckm.js` を編集後、リポジトリルートで `python3 scripts/sync_configurator_codec.py` を実行する。3つの単一HTMLに共通処理を埋め込むため、外部スクリプト読み込みやCSPの緩和は不要。`--check` で同期状態を検査する。

## 任意のキーボードの物理配置

SS44は内蔵配置を使用する。独自ボードは設定読込み後、表示専用のJSONをオフライン・オンライン画面の「物理配置JSON（任意）」で選択する。設定画像・HIDアドレスには影響せず、外部通信・永続保存を行わない。オンラインの旧ファームウェア（実Board IDなし）には適用しない。設定再読込み・切断時には配置を解除する。

例（Board ID 7、3キー、2レイヤー）:

```json
{"version":1,"board":7,"keys":3,"layers":2,"positions":[{"id":2,"x":0,"y":0,"w":1.5},{"id":0,"x":1.5,"y":0},{"id":1,"x":0.25,"y":1}]}
```

全キーIDを0からkeys-1まで各1回記載する。座標x/yは左上基準、幅w/高さhは省略時1、すべて1/4キー単位。領域64×32キー単位以内、最大256キー、ファイル64KiB以下。機種ID（数値）・キー数・レイヤー数が設定と一致する必要がある。重なり、未知フィールド、不正値を拒否する。回転形状は未対応。配置はファームウェアから取得したものではなく、利用者が正しい対応を確認する。共通JSを変更した場合は既存同期スクリプトを実行する。

## 本体への確定保存（実験版）

新規予約専用フラグ（op9のbyte12–15=1）に対応するop9/10実験ファームウェアのみ。旧版や受付番号の衝突では安全停止し、従来予約への照会や旧形式へのフォールバックは行わない。RAM設定を確認し、物理設定許可・キー解放の状態でチェックボックスを選択して「保存を予約」を押す。必要に応じて本体の追加承認を実施し、「保存結果を照会」を押す。KCKMファイル出力とは別操作。保存待ち/結果不明時はRAM変更も停止する。結果不明の場合は同じページで再接続しても解除せず、実機の保存状態を別途確認する。ページ再読込み・他の設定ツールとの排他は保証しないため、確認せずに再送しない。通常版でのFlash保存・実機は未検証。

WebHIDの接続開始・終了・送信・受信それぞれ5秒で時間切れとなった場合は、そのページの設定HID通信を全面停止する。未完了の転送は遅れて完了する可能性があるため、保存や一括適用を自動再送せず、実機の状態を確認する。ページの停止は本体処理の取消ではない。5秒は暫定値であり、実機の応答時間は未評価。

## 設定HID CLI（実験版）

`tools/config_client.py` はPython 3とHIDAPIのPythonモジュール `hid` を使用する。リポジトリルートから `python tools/config_client.py list` で設定専用Usageの一覧を取得し、表示されたpath_hexを明示指定する。

```sh
python tools/config_client.py --path-hex PATH info
python tools/config_client.py --path-hex PATH dump --output keymap.kckm
python tools/config_client.py --path-hex PATH apply keymap.kckm
```

applyは書込み対応の実験ファームウェア・物理設定許可・キー解放が前提。通常版では読取のみ。RAMの変更であってFlash保存ではない。同時に他のツールを起動しない。応答消失・不正な要求番号・予約バイト・未知状態・書込み結果不一致を検出した場合、同じClientインスタンスからの通常設定要求を停止する。明示的な一括チャンク拒否に限ってAbortを一度試み、通信結果不明時はAbort/commit/再送を行わない。装置の状態と許可を確認せず別プロセスから再試行しない。同期HIDAPI呼出し自体の時間上限・実USB/Windows互換・プロセス間排他は未検証であり、本体提供型Managerの代替としない。

ローカルCLI試験: `python -m unittest discover -s tests -p 'test_*client.py'`。実装ごとの模擬通信試験であり実USB試験ではない。

## 独立オフライン復旧HTML（開発・検証用）

OpenPGP.js 6.3.3 の公式npm配布物を固定し、アーカイブと実行JSのSHA-256を検証して単体HTMLを生成する。リポジトリルートで実行する。

```sh
npm pack openpgp@6.3.3 --ignore-scripts
python3 scripts/build_recovery_html.py openpgp-6.3.3.tgz recovery.html
```

生成時以外にネットワークは不要。生成されたファイルを信頼済みのローカルブラウザーで直接開く。Secure ContextとWebCryptoが利用できない場合は無効状態を維持する。暗号ライブラリをCDNから取得しない。既存ファイルへの上書きは拒否する。

対応はバイナリOpenPGP（RFC4880互換、AES256/MDC、iterated salted S2K）の単一メッセージで、公開鍵・パスフレーズ・両者併用。公開鍵は本人確認済みの完全なv4フィンガープリント最大8件。復号手段はOR条件とし、生成する鍵はパスフレーズ保護されたv4 ECC鍵。新規パスフレーズの暫定下限16文字・上限UTF-8 256byteは強度の保証ではない。v6/AEAD・署名付き入力・ASCII armorのメッセージ形式には対応しない（鍵ファイルのarmorは対応）。復元候補の閲覧・選択範囲の暗号化ダウンロードのみで、実機への書込みや鍵登録は行わない。FIDO秘密鍵/PIN/OTPシードの復元は対象外。鍵失効は既存バックアップに遡及しない。

試験用の配布JSをアーカイブから展開し、次の試験を実行する。Python Playwright・GnuPG・Node.js 22以降が必要。file://試験はChromiumの通常のローカルファイルアクセスが許可された環境で実行する。必要に応じてKEYCORE_CHROMIUMにブラウザー実行ファイルのパスを指定する。

```sh
tar -xf openpgp-6.3.3.tgz
KEYCORE_OPENPGP_JS="$PWD/package/dist/openpgp.min.js" node tests/recovery_crypto.js
KEYCORE_OPENPGP_PACKAGE="$PWD/openpgp-6.3.3.tgz" python3 tests/test_recovery_page.py
KEYCORE_OPENPGP_PACKAGE="$PWD/openpgp-6.3.3.tgz" python3 tests/test_recovery_file.py
# GnuPGのない環境で、実ブラウザー内の暗号処理と入出力だけを検証する場合:
KEYCORE_OPENPGP_PACKAGE="$PWD/openpgp-6.3.3.tgz" python3 tests/test_recovery_file.py --browser-only
```

固定版のブラウザー用JSとGnuPGの相互運用は引数なしの試験で確認する。GnuPGの公開鍵・パスフレーズ・併用の出力を復旧HTMLで開き、併用時は同じファイルの両経路で誤入力拒否と復号を確認する。逆方向はGnuPGのパスフレーズ復号で確認し、秘密鍵をGnuPGに取り込む別試験は含まない。Chromiumの画面/CSP試験は模擬暗号、file://試験は固定OpenPGP.jsによる実暗号を使う。`--browser-only` はLinux Chromiumで、ダウンロード、秘密鍵での再読込み、通信なしまで検証済み。GnuPG相互運用の代わりにはしない。正式配布前にWindowsでの実行と、LGPL-3.0-or-laterの対応ソース提供・差替え可能性などの配布要件を確認する。KeyCore MIT・OpenPGP.js LGPL・GPLv3のライセンス本文は生成HTML内に収録する。

Linuxの全体回帰に実ブラウザーとGnuPGの往復を含める場合は `KEYCORE_REQUIRE_GPG_BROWSER=1` と `KEYCORE_OPENPGP_PACKAGE` を設定して `sh scripts/test-local.sh all` を実行する。無指定ではブラウザー内だけを検証し、GnuPG相互運用をSKIPと表示する。限定試験を再実行する場合は上記の `test_recovery_file.py` をオプションなしで実行する。試験用の使い捨て鍵リングを使用する。

gpg-agentを起動できないLinuxでも、GnuPGで試験公開鍵宛てに暗号化し、復旧HTMLで開く片方向だけは確認できる。

```sh
KEYCORE_OPENPGP_PACKAGE="$PWD/openpgp-6.3.3.tgz" python3 tests/test_recovery_file.py --gpg-public-encrypt-only --report ./recovery-gpg-public.json
```

報告値 `PUBLIC_ENCRYPT_ONLY_PASS` は公開鍵暗号化のGnuPG → Chromiumだけを示す。GnuPG側の復号・パスフレーズ暗号化や `KEYCORE_REQUIRE_GPG_BROWSER=1` の代替にはならない。

Windowsネイティブの実行確認（PowerShell、リポジトリ直下、固定パッケージを配置してから）:

```powershell
py -m pip install playwright
py -m playwright install chromium
$env:KEYCORE_OPENPGP_PACKAGE = (Resolve-Path .\openpgp-6.3.3.tgz).Path
py .\tests\test_recovery_file.py --browser-only --require-windows --report .\recovery-windows.json
```

このWindows手順はブラウザー内の試験。Linux/WSLからは実行を拒否し、全項目合格時のみOS・Chromium版・復旧HTMLのSHA-256・GnuPG試験範囲をJSONへ記録する。報告には試験鍵・パスフレーズ・ユーザーのファイルパスを含めない。GnuPGとの往復は別に記録する。ブラウザーポリシーが `file://` を禁止する場合は未確認とし、回避しない。

## PCパスワード生成（評価版）

`password-generator.html` は単体のオフライン画面。信頼済みのローカルブラウザーで開き、8〜256文字・文字種・紛らわしい文字除外を選択する。Web Cryptoの利用を必須とし、外部通信・本体接続・永続保存・自動コピーは行わない。生成値は明示表示のみ、60秒経過・条件変更・フォーカス喪失・画面非表示・終了で参照とDOMを破棄する。ブラウザー/OS内部の完全消去、手動コピー、画面キャプチャの消去は保証しない。保管庫機能ではない。試験は `node tests/password_generator_page.js`。実file://起動の受入は未実施。
