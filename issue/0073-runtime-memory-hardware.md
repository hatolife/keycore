# 0073 初期構成の実行時RAM・安定性評価

親: [0064 実機検証](0064-hardware-validation.md)
状態: 作業中
進捗: Pico NCM非診断版のUF2識別・Flash/RAM静的基準値を取得。スタック/ヒープ高水位、長時間・厳密な同時負荷、SS44は未評価。

関連: [0029](0029-firmware-size.md)、[0022](0022-pre-hardware-validation.md)、[0050](0050-runtime-memory.md)

## 前提

初期構成の生成・静的RAMレポート取得後。0050の割当管理は前提としない。

## 完了条件

- [ ] 可能な方法でスタック高水位・ヒープ最大使用量・失敗を評価。測定不能な箇所は明記。
- [ ] 認証・入力・設定・左右通信の同時負荷と長時間動作を評価。
- [ ] 安全余裕不足時は修正起票。動的割当予算管理は0050。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

実機未試験。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 2026-12-06 Pico NCM非診断版の静的基準値

- 対象: Pico 1 NCM非診断読取り専用評価版 `build/pico-integrated-entropy-evaluation-manager-ncm-preview/pico_fido.uf2`（直前の8項目合格構成として利用者から報告）。
- SHA256: `92d304843ca39ae838ce438de1108111112419ac6864d959e48b0e6a92ccbecc`。
- UF2: 1138688 bytes、Flash payload/span: 569344 bytes、最高アドレス `0x1008afff`、gap 0、auth予算1048576 bytes、余裕479232 bytes、使用率54.297%、warning none。
- ELF RAM: 容量270336 bytes、配置済み123832 bytes、未配置146504 bytes。内訳 `.ram_vector_table` 192、`.uninitialized_data` 32、`.data` 11468、`.bss` 110092、`.stack1_dummy` 2048 bytes。Flash mapped sections 557640 bytes、その他配置セクションなし。
- ELFのVMA集計は実行時スタック/ヒープ高水位ではない。動的余裕・長時間安定性・厳密な同時負荷は未評価。ビルド時のKeyCoreコミットと実機Flashの独立照合は未採取。UF2ハッシュは報告されたファイルの値として記録する。

[0072](0072-manager-hardware.md) の基本複合動作8項目は利用者報告で合格。ただし本チケットの実行時測定は未実施であり、完了条件は維持する。
