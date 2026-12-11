# 0073 初期構成の実行時RAM・安定性評価

親: [0113](0113-m4-hardware-acceptance.md)
状態: 完了
進捗: 詳細容量評価を凍結。基本安定性・既知リスクは0113へ集約。RP2350評価は0050。実機未検証。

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

## 2026-12-08 数値スナップショット取得・検査補助

- 生成済みのSS44 M4 RAM計測版artifact 16141855618（artifact-build 325badd4e9a4e59e71be80a8d9cbc6c483a3321b）を取得。ZIP SHA256 2552d9244604d04974b8756461b9ed1a1ceb6a7c4dc08b85eed1f3331215db4b、UF2 SHA256 e3f985509afb7da1e4b50396d2d1ff429f92592540f49507cddc17166d879dab、ELF SHA256 af6fac895ecf3a9446f953ec274e9074b9136106b3302d08b7d614cb6bfc3fd5。添付SHA256SUMSのUF2一致、KCH v2更新境界2897ブロックPASS。elf-size.py再計算結果も添付報告と一致。
- Flash payload 741632/999424B、ALLOC RAM 244240/270336B、core0/core1予約8192/16384B、ヒープアドレス範囲17900B。通常版と区別した隔離評価用。実機安全余裕・現在mainの最新ARM生成とはみなさない。

GDBで対象ELFを読み、両コアを停止済みの状態で以下を実行する。接続・書込み・停止は自動実行しない。

```text
source scripts/runtime-memory-capture.gdb
keycore-memory-json
```

表示された1行のJSONのみをsnapshot.jsonとして保存し、対応する生成物のelf-size.jsonと比較する。

```sh
python3 scripts/runtime-memory-report.py snapshot.json elf-size.json
```

終了コード0は観測した数値に異常なし（実機受入合格ではない）、1は計測異常・割当失敗・境界不整合等あり、2はサンプル不足、3は入力不正。意図的な割当失敗試験の1は観測した事象として扱い、復帰・維持の合否は別途判断する。対象UF2/ELFの一致、負荷内容、未観測期間、独立プール、MPUによる測定拒否は従来通り記録する。実秘密・生RAM・ポインタは採取しない。

ホストの合成スナップショットによる6試験PASS（構造体全数値フィールドとGDB固定書式の一致、境界/失敗/未観測、JSON型/重複、CLI終了コード）。実ARMのelf-size.jsonと合成数値でCLIも確認。test-local.sh登録・sh構文・issue一覧生成/--check合格。GDB本体・実機接続での実行は未実施。実機高水位、並行負荷、長時間評価は引き続き未実施。

## 2026-12-08 WSL計測版の診断資料集約

`sh scripts/build-wsl.sh m4-memory` ではUF2・履歴manifestだけでなくsize/elf-size/stack-usage JSON、固定上流版記録、runtime-memory.elf、runtime-memory-sbrk.txtを同じ生成元から集約する。通常M4版は計測ELFとリンク確認テキストを除いた5資料を集約する。コピー後の計測ELFを予約境界検査付きで再解析し、添付elf-size.jsonとの完全一致を検査する。全資料とUF2のSHA256・元パスを保存する。欠落/空ファイル/不一致時は一時集約先だけを削除し、既存latestを維持する。basic/allのUF2構成を変更しない。

WSL模擬試験5/5（両M4モードの資料とSHA256/元パス、欠落ELF、不一致レポート、不正manifest、失敗時latest維持）とPOSIX sh構文・issue一覧再生成/--check合格。実ARM/WSLの新規集約・実機接続は未実施。計測の実施は従来通り、隔離評価機と両コア停止・対応ELF確認を前提とする。実行時の安全余裕・実機合格は証明しない。

## 2026-12-08 最新の隔離M4計測候補

0050の[run 48067412670](https://github.com/hatolife/keycore/actions/runs/48067412670)、artifact 16170389968（生成ee294a0、main 052b152相当）を受入候補に追加。UF2 SHA256 073c22c57b0c1edf50fb1205b6b27a50ef93d2d0841a928f28f15d410fb027ed、ELF SHA256 0892b93f9704237f785a58577b563bb74aa5bf7fce2f4bf685057f0dc0c25db7。ローカルでZIP/UF2・ELF再解析一致・KCH v2更新境界・8/16KiB予約を確認。Flash 748032B、ALLOC RAM 244440B、ヒープアドレス範囲17700B。詳しい識別値は0050と[実機受入手順](../docs/m4-hardware-acceptance.md)に記載。古いversion 1の手順をversion 3の数値JSON取得/検査に更新し、M4/M6の実機受入境界と初回不完全コミットの復旧注意を合わせた。実機書込み・高水位測定・割当故障復帰・長時間評価は未実施。状態は作業中。

## 2026-12-09 最新UI・Tap優先を含む隔離評価候補

0101の[run 48184610603](https://github.com/hatolife/keycore/actions/runs/48184610603)、artifact 16229465482（生成3f278ea、main 221e36e相当）を追加。UF2 SHA256 d36ff5dceb7665e41715b4cf4e8f89fbc7d3578d7e730ba258a0a5287d46b002、ELF SHA256 28339954129569262703a8ad87033d2c2675f47a34096068d8dd509e0952870e。Flash 761088B、ALLOC RAM 244440B、ヒープ範囲17700B、core0/core1予約8192/16384B。実ELF再解析・KCH v2更新境界2973ブロック・UF2ハッシュ合格。[実機受入手順](../docs/m4-hardware-acceptance.md)の候補を更新。実機書込み・高水位・故障復帰・長時間評価は未実施。実行時予算を確定せず、通常利用向けとは扱わない。状態は作業中。

## 2026-12-09 選択式編集を含む隔離評価候補

0101の[run 48190268677](https://github.com/hatolife/keycore/actions/runs/48190268677)、artifact 16230627539（生成37e4e18、main 2bf4ac3相当）を追加。UF2 SHA256 9c34f3cd64727bef72dcabcd436222a1e592d5344e65219357188be23056af42、ELF SHA256 433771b85ccdef2b6f7faa518efd23eaf0dfbeeed3d1e548a694e8bd4bb8c846。Flash 772096B、ALLOC RAM 244440B、ヒープ範囲17700B、core0/core1予約8192/16384B。ローカルでELF再解析・KCH v2更新境界3016ブロック・UF2ハッシュ合格。実機受入手順の識別値を更新した。実機書込み・高水位・割当故障復帰・長時間負荷は未実施であり通常利用向けとは扱わない。状態は作業中。

## 2026-12-09 独立スタック必須化・Manager修正後の隔離評価候補

0101の[run 48249448119](https://github.com/hatolife/keycore/actions/runs/48249448119)、artifact 16259890094（生成a49449ac8a7c45050bd3b2e271134e2c12ac3b1d、main 59644a1相当）を取得。ZIP SHA256 f261391abab8e60bcf0fafb79c1dc8e28d9ab65b90aab1e42323915d468f1e68、UF2 SHA256 5d0a11342be77ffc5d254a257a63d4f39d3be6f7dbbcfacbf42cea9538bf12d4、ELF SHA256 3c9e3762628b1e171449ab2a4dd3291dd5fab5dffb859c55fce0ef6add1da362。UF2の添付ハッシュ・3020ブロックの更新境界、ELFおよびUF2資源報告の再生成一致を確認。Flash 773120/999424B、ALLOC RAM 244440/270336B、ヒープ範囲17700B、core0/core1予約8192/16384B。個別フレーム2758件・最大6792B・無制限動的0。実機受入手順の候補を更新する。実機書込み・高水位・故障復帰・長時間試験は未実施。通常製品への既定化や安全予算の確定とは区別する。

### lwIP独立ヒープ・固定プールの追加観測（2026-12-09）

同じ停止状態・同じ対象ELFを使用し、GDBのPython機能で以下を実行する。試験用個体のみを対象にする。両コア停止・書込UF2との一致を事前に確認する。未停止・初期化前・未対応構成の結果を合格扱いしない。

```text
source scripts/lwip-memory.py
keycore-lwip-memory-json
```

表示されたJSONをlwip-snapshot.jsonへ保存し、同じ生成元のELFで検査する。

```sh
python3 scripts/lwip-memory.py lwip-snapshot.json runtime-memory.elf
```

終了0は観測時のエラーカウンタが0かつ境界整合、1はエラーまたは不整合、2は初期化不足、3は入力不正。16bitカウンタは周回可能で、0は失敗なしを証明しない。短い観測区間ごとに負荷・リセット・停止の影響を記録する。availは容量、used/maxは現用/最大で、ヒープはB、プールは要素数。既存静的RAMに再加算しない。最大連続空きや全割当経路を保証しない。GDB本体での取得と実機負荷試験は未実施。

2026-12-10: 共通Newlib内部排他後の評価候補を非計測run [48341339149](https://github.com/hatolife/keycore/actions/runs/48341339149)（UF2 SHA256 7a34446d4597a26f5573633ce45a04be783c2072daa6f477c9f58e9cac4ef7b8）、計測run [48341393104](https://github.com/hatolife/keycore/actions/runs/48341393104)（UF2 SHA256 b47531c398f4de8bff141ca8426e0e7b98bf3404d21478b2e421cf9cfb445cf8）に更新。両ARM・実ELF内部排他リンク・Flash境界・資源照合合格。対象mainの共通139/139・SS44全入力拡張49/49合格。詳細は0050および0101の記録。実機受入・高水位・IRQ/両コア並行性は未実施。完了条件を変更しない。

2026-12-10: TinyCBOR文字列複製の割当回復を追加した計測候補を[run 48429279069](https://github.com/hatolife/keycore/actions/runs/48429279069) に更新。UF2 SHA256 ede9521d4491f0b59d4918e7e4f33d0f4fa530d00c8838e681f72498c98376fd。ARM・Flash予約境界・ELFリンク検査合格。固定TinyCBORの正常/異常11ケースをGCC/Clang ASan/UBSanで合格。詳細は0050と実機受入手順を参照。非計測版は前回候補を維持し、実機高水位・割当故障回復は未実施。

2026-12-10: ヒープ拡張整合性修正後の計測評価候補を[run 48431231963](https://github.com/hatolife/keycore/actions/runs/48431231963)（UF2 SHA256 7c972defff8921ebfa66f3352cc3d88c0ff9a292bc636b4f1dd15a0cd2a71a4e）に更新。ARM・UF2/ELF境界/資源照合、共通139/139・SS44全入力拡張49/49合格。詳細は0050・0101。非計測版は変更しない。実機・高水位は未実施。

## 2026-12-11 管理上の完了

詳細容量評価を凍結。基本安定性・既知リスクは0113へ集約。RP2350評価は0050。実機未検証。 旧本文・試験結果は履歴。実機合格を意味しない。移管先のみで結果を管理する。
