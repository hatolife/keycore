# KeyCore Configurator (offline)

index.html をローカルのブラウザで開き、KCKM v1 ファイルを選択して編集する。外部サーバー、インストール、USB接続は不要。編集済みファイルを別名保存する。

キーはボードのキーID順で表示する。物理形状、キー名辞書、オンライン設定は今後対応する。既存Vial設定は [Vialオフライン移行](vial-import.html) または tools/import_vial.py で変換する。ブラウザ版は事前検査・明示確認後にKCKM v1を出力する。Tap Dance等の未対応参照は拒否する。

ローカルUI試験: Python Playwright、/usr/bin/chromium がある環境で python3 tests/test_configurator.py。製品の実行には不要。

## オンライン試作

`online.html` は設定専用WebHIDを直接利用する。Chromium系ブラウザの安全なコンテキスト（例: `python3 -m http.server 8000 --bind 127.0.0.1 --directory configurator` で http://127.0.0.1:8000/online.html）で開く。外部サービスは不要。ユーザーが明示選択した1台のみ接続し、1キーずつRAMを編集する。認証HIDには接続しない。現行のSS44では読取のみ。Board IDは手動指定し、保存したKCKMはオフライン版で開ける。同時に複数の設定ツールを使用しない。実USBは未試験。

Board ID取得op=4対応ファームウェアではIDを自動取得する。旧版のUnsupported応答の場合のみ手動入力する。

一括適用試作: KCKMファイル選択後に変更件数を確認し、物理設定許可を維持して明示的に適用する。Board ID対応かつop5〜8対応ファームウェアが必要。全設定をRAMへ適用し、読み戻しを行う。未対応ファームウェアへの個別Setによる代替は行わない。実USB未確認。

## 共通KCKM Codec

`kckm.js` を編集後、リポジトリルートで `python3 scripts/sync_configurator_codec.py` を実行する。3つの単一HTMLに共通処理を埋め込むため、外部スクリプト読み込みやCSPの緩和は不要。`--check` で同期状態を検査する。
