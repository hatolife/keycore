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

## SS44入力拡張付きKCHI v2移行

```sh
python3 tools/import_vial_complete.py layout.vil --inspect
python3 tools/import_vial_complete.py layout.vil --output layout.kchi --accept-behavior-differences
```

44キー×5層のSS44可変長履歴評価構成向け3072B KCHI v2を出力する。オフラインHTMLの「SS44用KCHI v2」でも同じ変換を利用できる。通常のKCKM/KCHI v1出力は従来どおり。原本・既存出力を上書きしない。行優先または明示した全物理キー順序表を使用する（実機と一致するか確認すること）。

| 機能 | 対応範囲 |
|---|---|
| Combo | 2〜4通常キー、単一出力、物理位置が一意な組合せ。5層の全16有効集合を照合し、最高層ごとの物理集合が定まらない場合は拒否。最大16規則。settings 2の1〜100msが必要。 |
| Macro | 全層で同じ物理トリガーを最大8スロットに割当（各Vialスロットに1個、全スロット合計64命令）。tap/down/up/delay、US配列の印字可能ASCII text、平衡したキー操作（8同時保持、待機1〜5000ms・スロット合計20000ms）。settings 18は指定時に反映。Unicode、未割当の非空スロット、容量超過は拒否。通常Tap/Hold時間が未指定の場合は単一スロットKCIX v1、複数KCIX v2。時間指定時はKCIX v3。 |
| One Shot | 全層で同じOSM/OSLトリガー最大8個。settings 6の明示タイムアウト1〜60000msが必要。無期限・混合左右修飾・レイヤー依存割当は拒否。連続押下によるロックは移行せず、レポートの `one_shot_behavior_differences` に明示する。 |
| Key Override | 有効・押下時のみ・再登録なし・別キーで解除なしのoptions=0xb1/0xb9に限定。OR条件と左右いずれかのAND条件は既存のAND規則へ展開する。抑制マスクを全展開規則で表現できない場合は拒否。通常usage・修飾付き置換、展開後最大32規則。 |
| Tap Dance | 既存の限定変換を維持。 |

文字列はUS配列のHIDキー列であり、日本語配列、IME、Caps Lock、実行時の修飾キー・Override等による文字の違いを補正しない。機密情報の入力には使用しない。設定トリガー用の予約キー・割当競合・容量超過を拒否する。マウス・QK_BOOTの除外は従来どおり明示指定のみ可能。入力拡張モードでは未対応の追加機能を一括除外するオプションを提供しない。VialとKeyCoreの処理順・タイミング・ロック等には挙動差があるため、変換可能でも動作一致を保証しない。CLIは挙動差の明示承認を要求する。事前検査の変換失敗は終了コード1、標準エラーの診断を返す（全阻害項目の一括JSON出力は未対応）。一般設定はレポートに残る。

本体Managerの編集画面でKCHI v2を候補として読み込み、差分を確認し、既存の予約・物理承認・RAM適用・読戻し・Flash保存の順に進める。KCHI v2は空のKCIXも含めて入力拡張全体を置換する。KCHI v1は現用KCIXを保持する。旧ファームウェア向けにはv1を使用する。変換ツールは本体へ通信しない。

**KCHI v2、Vial原本、変換レポートはローカルで管理する。** マクロに機密性のあるキー列が含まれる可能性があり、生成画像は暗号化されていない。入力に含まれるMacroの文字列を診断へ転記しない。実機および実ブラウザHTTPでの移行受入は未実施。

参照: Vial GUIの `src/main/python/macro/macro_action.py`、`protocol/key_override.py`、`keycodes/keycodes.py`、`src/main/resources/base/qmk_settings.json`（vial-kb/vial-gui）。変換は保存形式と対応する意味を照合した独立実装。

## 一般Tap/Hold時間の移行（0099）

KCHI v2の入力拡張モードではVial QMK SettingsのID 7（Tapping Term）1〜10000msをKCIX v3に変換する。0はKeyCoreで同じ挙動を保証できないため未移行設定に残す。ID 8、22〜27等の割込み・Quick Tap等の挙動は移行しない。KeyCoreは他の物理キー押下でHoldを確定するため時間の一致だけでVialと同じ操作感になるとは限らない。Tap Dance個別時間は変更しない。Managerの入力拡張JSONのtappingTermで編集でき、0または省略はボード既定値。KCIX v3対応ファームウェアが必要であり、旧版向けには時間未設定の画像を使用する。

## 通常入力のデバウンス指定（0099）

標準Vial GUIのQMK Settings定義にはデバウンス値の設定IDがないため、推定による変換は行わない。KCHI v2変換時にCLI `--debounce-ms 5`、またはオフラインHTMLの通常デバウンス欄で1〜100msを明示指定できる。0はボード既定値（SS44は50ms）。指定値はKCIX v4へ格納し、レポートの `configured_debounce_ms` に記録する。Vial原本の未知設定は引き続き未移行として残す。Managerの入力拡張JSONの `debounceMs` で変更できる。左右の対応FWを更新する必要があり、物理承認時間には影響しない。

## 追加の通常キー割当（0099）

QMK/Vialのシフト付き記号名は左ShiftとKeyboard Usageの組合せに変換する。ホスト配列による実際の文字の違いは補正しない。Combo入力やOverrideトリガーの通常Usage制約、Macroの明示修飾制約は緩和しない。

Vial上流で定義される複合修飾（C_S/LCS、LCA、LCG、LSA、LAG、LSG/SGUI、LCAG、RCG、MEH、HYPR）および対応するMod-Tap（RCAG_T、ALL_Tを含む）を既存の修飾マスクで移行する。定義されない組合せを推定しない。

KCHI v2の未移行設定は `unconverted_settings` に原値、`unconverted_setting_reasons` に設定ID別の理由を記録する。QMKのTap/Holdポリシー、Auto Shift、One Shotロック、Magic、マウス等の異なる処理を近似値で有効化しない。未知IDも推定しない。

テンキー、F13〜F24、Application、Execute等の通常Keyboard Usage、Non-US BSLASH、JISかな、LANG1/2、Vial上流の対応する別名をCLIとオフラインHTMLで共通対応する。Comboは別名を正規化して物理位置の一意性を判定し、同じUsageの別名を用いた重複入力も拒否する。System/Consumer、マウス、Vial固有の動的挙動は通常Keyboard Usageに置換しない。KCHI v2 CLIは未移行設定・レイアウトオプション・明示除外がある場合も `--accept-behavior-differences` を要求する。一般Tap/Hold時間と通常デバウンスは上記の限定範囲で対応する。

## SSS44のRAM編集版

[0127](sss44-ram.md)はBoard ID `0x46473136`、44キー・5層の通常のKCKMを使う。ブラウザー版とCLIの両方で寸法を照合する。左のSW1〜22、右のSW1〜22の順で原本の物理セルを割り当てる。左はキー面の右から左へ各行を読む。Vial原本の行優先順と異なる場合は全44位置の座標表を指定する。行列の配線順や、Vial独自のTap Danceの挙動は自動推定しない。

```sh
python3 tools/import_vial.py example.vil --board-id 0x46473136 --matrix-order order.json --inspect
```

変換前に対応キーと未移行項目を確認する。SS44のKCHI、入力拡張、履歴とFlash保存は非対応。0126の1層版は読み取り専用。KeyCoreでのTap Danceはオンライン設定画面で別に確認・編集する。
