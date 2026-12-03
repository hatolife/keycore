# Vial キーマップ移行 (オフライン)

Python 3 の標準ライブラリのみ使用する。

```sh
python3 tools/import_vial.py layout.vil --board-id 0x53533434 --output layout.kckm --drop-mouse --drop-boot > migration-report.json
python3 tests/test_import_vial.py
```

上記ボードIDはSS44の試験例で、現在のSS44実装のBoard IDは0x53533434、44キー・5層（keyboards/ss44/board.hpp）。実機との一致は0065で確認する。キーIDは既定で行優先（-1のセルを除外）。個別ボードの順序を指定する場合は --matrix-order に全物理セルの [row,col] 配列を与える。SS44のBoard IDでは44キー・5層を要求する。CLIの出力先に原本・順序表を指定することは禁止する。

マウスとQK_BOOTはそれぞれ明示指定した場合だけKC_NOへ変換。未対応キーがあれば全体の変換を失敗させる。マクロ・Tap Dance・Combo・Key Override・Alt Repeat・エンコーダーが使用されていれば既定拒否、--allow-advanced で明示的に除外する。

Vial settings と layout_options はレポートに残すがKCKMへ反映しない。キーマップのオフライン変換でありUSB/Flashへの書き込みはしない。実機へ送るにはボード定義と設定通信の完成が必要。

## ブラウザでのオフライン移行

`configurator/vial-import.html` をローカルで開く。Vial原本・Board ID・必要に応じてキーID順序表を選択し、事前検査後にレポートを確認する。除外・未移行設定を確認した場合のみKCKM v1を保存できる。未対応のキー参照（TD等）は除外指定でも拒否する。元ファイルは別途保管すること。生成KCKMはオフラインエディターで開ける。レポートは機密情報を含む可能性があるためローカル専用とする。ブラウザ版とCLIの同等性は `python3 tests/test_vial_browser.py` で検査する。Tap Danceの製品設定形式と追加設定の移行は未対応。
