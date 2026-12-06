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

`configurator/vial-import.html` をローカルで開く。Vial原本・Board ID・必要に応じてキーID順序表を選択し、事前検査後にレポートを確認する。除外・未移行設定を確認した場合のみKCKM v1を保存できる。未対応のキー参照（TD等）は除外指定でも拒否する。元ファイルは別途保管すること。生成KCKMはオフラインエディターで開ける。レポートは機密情報を含む可能性があるためローカル専用とする。ブラウザ版とCLIの同等性は `python3 tests/test_vial_browser.py` で検査する。Tap Dance付きSS44 KCHI出力は後述の限定移行に対応。一般追加設定は未対応。

## SS44のTap Dance付きKCHI移行（限定CLI・ブラウザ）

```sh
python3 tools/import_vial_history.py layout.vil --inspect
python3 tools/import_vial_history.py layout.vil --output layout.kchi --accept-dance-differences
python3 tests/test_import_vial_history.py
```

44キー×5層、最大32のTap Dance割当を対象に、KCKMとKCTDを1952バイトのKCHI v1として出力する。通常のKCKM変換は変更しない。元ファイル・既存出力を上書きしない。未対応の暗黙連打、未定義スロット、非対応Action、容量超過は変換を中止する。2回タップ確定、3回以上の連打、割込み等はVialと挙動が異なるため、事前検査でレポートを確認してから明示的に承認する。未参照スロットはレポートと原本に保持する。一般設定のTap/Hold時間・デバウンス設定はまだ移行しない。移行ツール自体はUSBやFlashに直接書き込まない。対応するSS44 48KiB履歴実験構成では configurator/online.html の一括適用でKCHIを選択し、Tap Dance全置換を確認して物理許可の下でRAMに適用する。両画像を読み戻し、Flash保存は別途明示操作する。未対応ファームウェアへの分割適用は行わない。ローカルHTTP Managerへの接続と実機検証は別途必要。

KCHIの `--inspect` は変換可能なら終了コード0、阻害項目があれば1を返す。正常なVial構造では変換不可の場合もJSONの `unsupported_keys` にレイヤー・行・列・キー・理由をまとめ、`blocked_advanced` に未対応追加機能を記載する。構造不正等では標準エラーに診断を出す。検査のみではKCHIファイルを生成しない。レポートを保存する場合は `--inspect > migration-report.json` とし、終了コードと `convertible` の双方を確認する。一般タイミング設定は引き続き `unconverted_settings` に残る。

ブラウザでは同じ移行ページでBoard ID 0x53533434と「SS44用KCHI」を指定し、事前検査後に挙動差を確認して保存する。通常のKCKM出力は既定のまま。PythonとブラウザのKCHI・成功レポート一致を `python3 tests/test_vial_browser.py` で検証する。

## ローカルHTTP Manager用の共通API（試験段階）

検証済み論理チャネル上のPOST `/api/v1/configuration`（本文なし、KCHI読取り）、`configuration-prepare`（KCHI全体、8Bの内部対象番号を返す）、`configuration-auth-begin`（対象番号、4Bの認証試行番号）、`configuration-commit` / `configuration-cancel`（同じ8B番号）。いずれも既存のHost/Origin/CSRF検査と権限・共有書込み排他を経由する。確定時に物理許可・必要な再認証・入力停止・現在画像の一致を検査し、RAMに一体適用する。Flash保存は別操作。HTTP本文の値から物理許可や本人認証を発行しない。実製品のルーティング・GUI接続は未完了。

## SS44本体Managerへの移行

変換済み1952B KCHIを本体の編集画面で現用設定の読込み後に選択し、「KCHIを編集候補に読み込む」を実行する。Board ID、寸法、KCKM/KCTD CRC・形式を検査し、通常キーとTap Danceの差分を表示する。読み込みだけでは本体への通信や書込みを行わない。変更を予約し、別の新規物理承認後にRAM適用・全画像読戻しを行う。Flash保存は別操作。一般タイミング設定と未対応のVial機能はレポートに残し、移行したとは扱わない。実機検証は後日。
