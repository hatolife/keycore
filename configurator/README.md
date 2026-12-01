# KeyCore Configurator (offline)

index.html をローカルのブラウザで開き、KCKM v1 ファイルを選択して編集する。外部サーバー、インストール、USB接続は不要。編集済みファイルを別名保存する。

キーはボードのキーID順で表示する。物理形状、キー名辞書、オンライン設定は今後対応する。既存Vial設定は tools/import_vial.py で変換する。

ローカルUI試験: Python Playwright、/usr/bin/chromium がある環境で python3 tests/test_configurator.py。製品の実行には不要。
