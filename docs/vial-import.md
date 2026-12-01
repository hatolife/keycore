# Vial キーマップ移行 (オフライン)

Python 3 の標準ライブラリのみ使用する。

```sh
python3 tools/import_vial.py layout.vil --board-id 0x53533434 --output layout.kckm --drop-mouse --drop-boot > migration-report.json
python3 tests/test_import_vial.py
```

上記ボードIDはSS44の試験例で、実機用定義は未確定。キーIDは既定で行優先（-1のセルを除外）。個別ボードの順序を指定する場合は --matrix-order に全物理セルの [row,col] 配列を与える。

マウスとQK_BOOTはそれぞれ明示指定した場合だけKC_NOへ変換。未対応キーがあれば全体の変換を失敗させる。マクロ・Tap Dance・Combo・Key Override・Alt Repeat・エンコーダーが使用されていれば既定拒否、--allow-advanced で明示的に除外する。

Vial settings と layout_options はレポートに残すがKCKMへ反映しない。キーマップのオフライン変換でありUSB/Flashへの書き込みはしない。実機へ送るにはボード定義と設定通信の完成が必要。
