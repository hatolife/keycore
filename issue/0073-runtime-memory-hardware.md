# 0073 初期構成の実行時RAM・安定性評価

親: [0113](0113-m4-hardware-acceptance.md)
状態: 作業中
進捗: version 3 SS44評価UF2/ELF・測定手順あり。実機高水位・割当故障/並行負荷・長時間試験未実施。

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

2026-12-08: 0050でSS44を含む4構成のGCC関数フレーム/静的RAMを計測し、core1スタック予約2048Bに対しCTAPフレーム最大6792Bの不足リスクを発見。16/8KiBの隔離評価構成を実装、修正版ARM生成は要求済み。実機高水位・ヒープ・同時負荷は未測定。旧UF2を実資格情報で使用しない。

追記: 修正版のARM生成は4構成すべて成功し、SHA256・新リンカー境界（core0=8192B/core1=16384B）・SS44のFlash予約境界を照合済み。詳細は[0050](0050-runtime-memory.md)。SS44のヒープアドレス範囲24912B。実機評価・製品既定化は未完了。

2026-12-08: 0050の計測版UF2/ELF生成・境界・_sbrkフック実リンク合格。両コアを停止しkeycore_runtime_memoryの数値のみを取得する。実機の高水位/ヒープ/長時間負荷は未計測。

2026-12-08: 旧0064の管理上の完了に伴い、実機検証の親を[0104](0104-hardware-acceptance.md)へ移管した。既存の状態・完了条件・試験結果は変更しない。

2026-12-08: M3初期実機受入とM4追加評価の管理を分離し、親を[0113](0113-m4-hardware-acceptance.md)へ移管する。試験条件・状態・既存結果は維持する。実機作業日程は0104と調整する。


## 2026-12-08 version 3 計測評価の受入手順

0050の[SS44評価生成48000045577](https://github.com/hatolife/keycore/actions/runs/48000045577)（artifact 16139724237）を候補とする。対象UF2のSHA256は403d6319b0d5e7b27dc3f1d9c6122cf55f8a74f5da0eaf44f7c719b00f35098d。対応ELF・コミット・基板版を記録し、実資格情報を持たない隔離評価機だけで使う。書込み・実機試験は未実施。

- 初回起動・アイドル・USB再接続・認証登録/署名/PIN/複数資格情報・入力連打/左右通信・Manager設定/保存・これらの並行動作・長時間反復後を測定点とする。負荷の内容、継続時間、反復数、異常時の直前操作を記録する。実秘密や入力文字列は記録しない。
- SWDデバッガーで両コアを停止し、ELFシンボル`keycore_runtime_memory`の数値フィールドのみを取得する。version=3を確認。stack[0/1]のcapacity/painted_words/peak/samples/launches/invalid/bottom_touched、heapのcapacity/current/peak/requests/failed/invalid/budget/budget_rejected/arena/allocated/allocated_peak/free_bytes/free_blocks/allocation_samples/allocation_invalid/try_requests/try_failedを記録する。生RAM・秘密・ポインタの取得や公開を行わない。MPUで計測拒否された場合は保護を解除せず測定不能と記録する。
- 通常負荷で境界違反・invalid・bottom_touched・意図しない割当失敗がないこと、入力固着・応答停止・意図しない再起動がないことを確認する。サンプルが取得できない場合やピークが予約に接近した場合は合格にしない。スタックマーカーは過小計測の可能性があり安全の証明ではない。計測追加による応答時間への影響も記録する。
- 実効予算を絞った別の評価版では、限定callocの失敗回数の増加、エラー応答、既存PIN/設定/資格情報維持、予算内での再試行と通常入力維持を確認する。未監査の経路にはSDKのpanicが残るため全割当失敗からの回復を保証しない。リセットを伴う失敗・ロック残留も記録する。通常版・実アカウントには適用しない。
- ヒープの現在/ピーク・mallinfoのarena/allocated/free_bytes/free_blocksを繰返し比較し、累積増加や断片化の兆候を記録する。最大連続空きはこの計測だけでは特定できない。lwIP等の独立プールは別途評価する。物理上限の17700Bを安全予算とはみなさず、観測値・最悪経路・未計測領域を踏まえて0050で構成別予算を決定する。

実機結果は未取得。上記の評価版生成とホスト故障注入合格を実機合格に読み替えない。
