# 0015 設定の二重スロット永続化 (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 完了
進捗: 48KiB通常保存・旧形式移行・起動復元・中断試験・ARM/領域検査完了。履歴v2/製品拡張0082、実機0067/0069/0072。

- [x] 独立した2スロット、世代番号、CRC、別ページのコミットマーカー、書き戻し検証。
- [x] 書き込み中断の161境界、破損、読み出し失敗、世代周回のホスト試験。GCC C++14 ASan/UBSan CTest 5/5 PASS。
- [x] Pico/SS44明示実験構成のFlash領域予約、認証領域との非重複検査、マルチコア排他接続、通常保存コマンド接続（ホスト・ARM生成確認済み、実機0067/0069）。
- [ ] 実際の電源断・Flash特性の試験（実機段階）。

バックエンドは独立した消去単位とページ書き込みを保証すること。現在のモデルは逐次バイト境界の中断を仮定しており実Flashの故障を完全には再現しない。物理アドレスにはまだ一切書き込まない。

## Flash配置調査

固定版SDKの低レベルFlash実装はRP2040でJEDEC容量を読み、後半を認証ファイルシステムへ割り当てる。Pico 1の2MiBなら認証領域はoffset 0x100000〜0x1fffff。候補は前半の末尾2セクター (0xfe000, 0xff000)。ただしリンカーで予約し、物理設定マーカー等の全セクションとの非重複を確認してから使う。現時点ではアドレス定数や書き込み処理を製品に追加していない。上流のマルチコアロックとFlash処理を競合させないこと。

## Flash境界検査

`flash_region.hpp` に許可領域限定のバックエンドを追加。実容量一致、セクター/ページ整列、ファームウェア・認証領域・物理マーカー・両スロットとの非重複、加算前の範囲検査を実施。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで新規試験各1/1 PASS。実機ドライバーと排他は未接続。

固定版上流ソースの low_flash.c を再確認した結果、RP2040 の物理マーカーは XIP 0x10100000 (offset 0x100000) に固定され、認証領域の先頭と重なる。候補の2セクターはその手前。上流はcore 0のlow_flash_taskとmtx_flash、core 1 lockoutを利用する。実機バックエンドは同じ排他規則に接続する必要があり、別個の無条件flash_range_*呼び出しは禁止する。リンク時予約と実容量確認が残る。

## 設定保存・復元の共通処理

作業バッファをStorageJournalのインスタンスへ移し、ページ単位で読み戻してスタック使用量を抑制。KeymapStoreを追加し、ボードID付きKCKMの保存と復元、設定許可/入力停止の拒否、変更なしの場合の再消去回避を実装した。SS44の44キー×5層は1スロット1280バイト。静的に確保し単一実行文脈で使う。GCC/Clang C++14 ASan/UBSanで既存journalと新規keymap_store各2/2 PASS（161中断境界も再試験）。物理Flashはまだ接続しない。

## Flash予約・UF2検査

固定版Pico SDKの既定リンカースクリプトのFlash定義だけを置換し、0x10000000〜0x100fdfffに制限する。物理容量の定義は変更しない。KEYCORE_RESERVE_KEYMAP_FLASH=1を明示指定したintegratedのみ、Pico/SS44の2MiB RP2040向けで有効化。生成物は別出力先(-reserved)へ保存。UF2の全ブロックを検査して予約領域・認証領域・RAMへの書込みや不正形式を拒否する。Python単体2/2 PASS、ホストGNU ldで0xfe000バイトのリンク成功、1バイト超過で拒否を確認。実ARMビルドと実機容量確認、排他制御と書込みの接続は未実施。通常生成は従来通りで書込み機能はまだ有効にならない。

SS44生成用workflowで通常master/slaveに加えて予約版masterを生成する構成を追加。Board ID対応済みのSS44版を固定参照する。生成用CIはテストを実行しない。

## 予約版の実ARM生成

[run 46959016966](https://github.com/hatolife/keycore/actions/runs/46959016966) 正常終了。KeyCore 8f554a2af245e321443662c8be2967e8eaf83f90 と SS44 b21af9a6e84fa575ce68bdad0063e8764c45c104 の組み合わせ。予約版masterの1853 UF2ブロックがすべて許可範囲に収まることを生成時に確認した。

- ss44-master-reserved.uf2 SHA256: `3a573a40e9f583b41557a469132623f7853fd59f3bf739fe4a111faa26c4fd58`
- ss44-master.uf2 SHA256: `83263f1df92e2c7ee22c39a4679a22da275d3eb6a8eda532d33658a63385a7fc`
- ss44-slave.uf2 SHA256: `b259143729999d02d23822acdf83205090a5d8eb2fd155491fcac36d4d6988bd`

バイナリ保存なし。予約版もFlash書込みバックエンドを未接続であり、既存認証データの保持を実機で検証したわけではない。次は実容量・予約リンカーシンボルと上流排他規則に従うドライバー、および保存要求の実行文脈を設計・接続する。

## 保存要求の遅延実行

DeferredSaveを追加。USBコールバックからは保存を予約するだけとし、安全な実行文脈からstepで保存する。予約時の全キーマップを比較し、許可・入力停止・接続世代・一括適用との排他・期限を実行前に再確認。USB応答やFlash排他待ちの間は実行しない。重複要求、無変更時の消去省略、失敗時の自動再試行禁止を確認。GCC/Clang C++14 ASan/UBSanの模擬Flash試験各1/1 PASS。USB opと物理ドライバーはまだ未接続。

上流low_flash.cのキャッシュ経由の書込みはセクター全体を消去・再プログラムするため、コミットページを別に最後に書くジャーナルには直接利用しない。上流のmtx_flashとcore1 lockout規則を共有した専用ページ書込み経路が必要。core1は認証コマンド時に起動するため、初回認証前のlockout未初期化とcard_exit後のライフサイクルも考慮する。認証データ領域の変更は行わない。

二重スロットは電源断対策の内部機構であり、利用者向けの設定履歴とは別とする。[0034](0034-keymap-history.md) で最大5世代程度の履歴をManager側保存優先で検討する。試験適用はRAMのみとし、採用時の明示保存までFlashを変更しない。予約領域は現時点で拡大しない。

保存要求と結果確認のHID拡張を [0038](0038-save-feature.md) で追跡する。

0038の保存予約/結果照会HID共通処理を実装し、模擬Flashで検証済み。次は実容量・共有排他・USB転送完了を保証するボード接続。

0038: PC側SaveClientの明示予約・結果照会と模擬試験を追加。実Flash・CLI/GUI接続は残る。

予約領域のリンク時・実行時検査は [0039](0039-reserved-layout.md) で追跡する。

0039: 予約版リンカーの絶対境界シンボル・ASSERT、RP2040 2MiB固定の実行時配置検査を追加。ボード側の実容量・シンボル・上流境界取得、共有排他、実Flash接続とARM生成は残る。

生成要求: artifact-build `7b65ed88113e8d610c238593ce9dee6b50350f12`（KeyCore `fbc19a4367f0ccc152f53c93a6c63237cdfcfea7`）。Pico 5構成とSS44 3構成のUF2/ELFサイズ出力を要求。Actionsは生成専用。要求push時点の生成結果は未確認。物理Flash保存は未接続のまま。

予約Flashドライバーの共通排他実行基盤を [0040](0040-reserved-flash-driver.md) で追跡する。

予約シンボル・ASSERT追加後のSS44予約版ARM生成は46974551169で成功。1854ブロック全て予約領域より手前。実Flash書込み未接続。

0040: 排他区間内でのみ予約セクターを操作するReservedFlashを実装。消去/ページ書込みの読み戻しと故障時の停止を模擬検証。上流の実Port接続は残る。

上流共有mutexを使う実Portの試作を [0041](0041-rp2040-flash-port.md) で追跡する。

0041: 上流共有mutexに接続する予約版専用Cポートとステージング試作を追加。認証キャッシュ・core1停止・境界検査と異常時panicを模擬検証。既定では未接続。ARM、起動時復元、USB応答完了、保存タスク接続、実機は残る。

予約版Picoの起動時読み取り専用復元は [0042](0042-startup-restore.md) で追跡する。

0042: 予約版Picoのみ起動時読取り専用復元を接続。明示的な実験生成オプションを追加。実行時保存とSS44は未接続。

ARM生成要求: [run 46979534393](https://github.com/hatolife/keycore/actions/runs/46979534393)、artifact-build `9e7189fe5224546078b2ef82731d5c669270a781`、KeyCore `0f7e11c634383d6b08d49eefbbce86ded9fec4b7`。予約版Picoの起動時読取り専用復元、UF2/ELFサイズを対象とする。確認時点で生成中、成功・失敗は未確定。Actionsで試験やバイナリ公開は行わない。

予約Flashと設定保存ストアの接続は [0044](0044-reserved-store.md) で追跡する。


修正版の [run 46990909484](https://github.com/hatolife/keycore/actions/runs/46990909484) は成功。UF2 1789ブロックのファームウェア領域内配置を生成ログで確認。Flash span 457984 B、RAM割当セクション 91360 B（実行時最大値ではない）。UF2 SHA256 `acd8504bc7475471f854b605e746f1e885f7472d0a47739fb01f5446d7a5af39`。生成専用でartifactは保存されていない。実機未実施。

0044: 予約Flashと保存ストアの接続・実コード統合の模擬Flash試験完了。次は [0045](0045-usb-control-completion.md) のUSB制御転送完了検出。物理Flash書込みは未接続。

0045: EP0完了判定・イベント世代付与・C ABI・固定版TinyUSBの別ステージングを実装し、予約版ARM生成を要求した。実HID応答と外側タスクの接続は [0046](0046-save-task-integration.md) で追跡する。

0045: 固定版TinyUSBのイベント世代管理とEP0完了フックを接続した実験版ARM生成成功（run 46993437797、1791ブロック）。0046: 保存HIDとUSB完了証拠の関連付けのホスト統合試験完了。外側保存タスクと実Flashの最終安全判定・実機は残る。

0046: Pico外側保存タスク、共有排他後の再判定、IRQ停止中の物理操作ガード、USB完了証拠の失効・保留レジスタ検査、明示実験版の実ストア接続を実装。GCC/Clangの模擬Flash統合試験成功。通常版・書込みなし試作では書込み無効。実験書込み版ARM生成run 46996671470は確認時点で生成中。SS44・実機・FIDO回帰は残る。

0046: 実験書込み版ARM生成成功（run 46996671470）。PC側保存操作は [0047](0047-save-workflow.md) で追跡する。

0047: PC側の一回限りの明示保存操作と結果照会を実装。既存Clientを含むローカル24試験PASS。実HIDを排他的に所有するManagerと接続する段階は残る。

0048: SS44の入力停止条件と右側v2証拠・物理設定許可状態管理を準備。読み取り専用v2予約版ARM生成成功（run 47001535414）。物理GPIO許可と外部ボードのFlash接続は未実装。

## 実機検証の分離（2026-12-03）

実機での合否確認は [0067](0067-flash-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。0046/0047のARM生成・共通保存操作は完了。実Manager接続、SS44のFlash実装、FIDO回帰は未完了。

## SS44起動時復元（2026-12-03）

一括RAM版のARM生成 [47014270937](https://github.com/hatolife/keycore/actions/runs/47014270937) 成功。明示オプション KEYCORE_EXTERNAL_FLASH_RESTORE=1 を既存の予約/v2/実験RAM版かつ移管済みSS44に限定して追加。起動時だけ共通StartupRestoreで全220アクションを復元する。未保存・異機種・容量不一致・core1・初期化後を拒否、正常復元、Flash変更なしを通常/GCC/Clang ASan・UBSan CTest各10/10で確認。通常版と従来RAM版を維持。ARM生成・固定版ステージング試験は残る。

SS44の物理許可は5ms以内の継続サンプル、左右入力停止証拠も鮮度制限がある。Flash消去中の停止による証拠失効を無視して書込みを許可してはならない。消去後の安全な再検査・実行分割の設計/模擬検証は残るため書込み経路は未接続。実機は0067。

## ARM生成結果（2026-12-03）

Pico実験書込み版のSET証拠検査追加後の生成 [47014519030](https://github.com/hatolife/keycore/actions/runs/47014519030) と、SS44起動時読取り専用復元 [47014980012](https://github.com/hatolife/keycore/actions/runs/47014980012) は成功。SS44実行時の書込みは未実装。Flash消去中に物理許可の5msサンプル・左右の入力証拠が失効するため、消去・書込みを区切った再検証と中断時の旧設定維持を設計・試験してから接続する。許可条件を緩和しない。

## 分割保存ジャーナル（2026-12-03）

共通StorageJournalにbeginSave/advanceSave/abortSaveを追加。既存KCJ形式を維持し、1ステップの変更は消去または1ページの書込みに限定。各ステップ前・コミットマーカー直前に呼出し側の許可を再確認する。保存中の同一インスタンスによるload/重複保存を拒否し、中断後に自動再開しない。マーカー書込み開始後の異常はCommitUncertainとして区別する。バックエンドの単独所有・毎回の物理許可・入力停止・USB世代・Flash排他は呼出し側が保証する必要がある。

既存journal試験の161中断境界と追加の6許可失効境界・コミット直前失効・破損・結果不確定・明示中断・正常完了を、GCC/Clang C++14 ASan/UBSanで各PASS。ローカルでは実ヘッダーのCRC/整数変換関数のみを再現した限定試験であり、全リポジトリ回帰は未実施。実装・試験のblob SHAはローカルとGitHubで一致。コミット b423417bd100cb6a69c2a6dcbcaa52e8c5cf3ca1 / 3c14cec0ef047017bf00a2ead512da1f170621c0。

次はKeymapStore/DeferredSaveと分割保存を接続し、SS44の外側タスクで各Flash排他を取り直す。コミット後の結果不確定をManagerへ伝達すること、消去中の入力証拠失効を検出して安全に中断すること、ARM再生成・実機検証は残る。製品SS44のFlash書込みは未有効化。

### KeymapStore接続

KeymapStoreにも分割保存APIを追加し、各ステップとコミット直前に予約時の全KCKMイメージと現在のRAM設定を比較する。変更時はConflict、許可失効時はAborted、コミット結果不確定はCommitUncertainとして区別する。同一設定なら消去なし。従来の同期APIは維持。SS44実サイズ220アクションで、重複予約・同期保存との排他、設定変更・許可失効・明示中断、読み戻し失敗、正常完了を追加試験。GCC/Clang C++14 ASan/UBSanでjournal/keymap_store各2/2 PASS。今回は依存4ヘッダーのblob SHAもGitHubと一致し、実コードで限定試験した。実装 78b8a5bab81b6113c9d75db882e5858956bc7ac4、試験 c4f60aa9cab31631f1336eb6fcb767466fc742d2。

残り: ReservedKeymapStoreの分割排他、DeferredSave/USB完了証拠の寿命・結果不確定の通信表現、SS44外側タスク接続、ARM・全回帰・実機検証。実機Flashはまだ書込み不可。

### 予約Flashの分割排他

ReservedKeymapStoreにbeginStagedSave/advanceStagedSave/abortStagedSaveを追加。各ステップごとに上流共有排他を取得・解除し、実容量・境界を再検査する。排他を再取得できない場合は安全側に中断し、同じ予約を自動再開しない。コミット済みの可能性がある状態で排他解除に失敗した場合はCommitUncertainを維持する。SS44相当の220アクションで排他取得・解除回数、1ページ限定書込み、認証キャッシュ使用時の中断、配置失効、コミット直前の許可失効、正常保存、解除失敗を検証。GCC/Clang C++14 ASan/UBSan各PASS、使用ヘッダーのblob SHA一致。実装 c5a79276f1bae2810a23905f1f044a3e7f4a6b91、試験 b8fe4fdd6506a8f28bf74f55d59546e307000d12、CTest登録 fa91ebc557d7b9a7fdb0f04f94d7fafe27c624f3。CTest全体・ARM未実施。

次はDeferredSave/USB完了証拠とボードの実行文脈の分割接続。物理許可の鮮度制限を超える消去では安全に失効するため、そのままでは保存を完遂できない可能性がある。物理操作直前の実Portガード、再承認/証拠取得方式を検証してからSS44実行時Flash書込みを有効にする。

### 分割保存の予約・HID・PC側結果管理（2026-12-03）

StagedDeferredSaveを追加し、既存DeferredSaveの予約条件検査を共有。通常poll・HIDコールバックは実行せず、外側タスクから最新ガード付きのstepCheckedだけを許す。切断・期限・入力再開・設定変更・明示リセット時は下位予約も破棄する。SaveFeatureの同期版は既定のまま維持。SaveHidCompletionのexecuteCheckedはPending応答の完全な転送証拠を一回消費し、各段階の完了時に失効させる。op10のPending応答も次の1段階を進める契機になる。HIDの状態10 CommitUncertainをPC側で結果不確定として扱い、再保存要求を拒否する。通信仕様はdocs/configuration.mdに記載。

SS44相当220アクション、模擬予約Flash、実UsbSaveEvents/SaveFeature/SaveHidCompletionで、GCC/Clang C++14 ASan/UBSan各PASS。完了前・新通信後・同一証拠再利用拒否、コミット前失効、旧設定復元、正常保存、排他解除異常の結果不確定を確認。PCのbulk/save client unittest 10/10 PASS。ローカル使用ソースとGitHub blob SHA一致。新規CTest登録済み。全体回帰、追加したWorkflow試験、ARM生成は未実施。実装 96412c2a5a8e14afe5d9c1224d6535fddc3461a9 / 3fb37e51c4abf453e05823d8fdbc8e98a789085a / 2f0aa3ee0f0f8d6930941ba540876df8e3fa0614 / addc7f2bc68b5349f16431fb49cba5d60a929a8b、統合試験 5e6b49c0fe16d9e9a39f1dcc63175e07ff778055。

SS44実Portへの接続はまだ行わない。消去中に5ms連続物理サンプルや生入力証拠が失効すると現在の設計は予約を中断する。許可を継続扱いする変更は0058の判断を待つ。再承認方式、実PortのIRQ停止中の最終ガード、生成・回帰・実機が残る。

### SS44書込み直前の許可検査と分割Port接続（2026-12-03）

StagedDeferredSaveで自身が開始した下位予約を明示的に追跡し、途中で下位予約が消失しても同じ上位要求で再開始しない。下位がSaved/CommitUncertainなら結果不確定とし、他の下位予約が既にある場合はBusyで拒否して中断しない。単一実行文脈とStoreの排他所有は引き続き必要。外部中断後に再開始されて置き換わった予約の識別までは保証しない。

SS44のConfigPermission::checkとConfigGpio::readOwnedを追加。既存のGPIO・通常サンプル処理を維持し、直前検査ではGPIOの初期化や物理許可の発行・期限更新を行わない。接続、USB世代、認証非処理、物理押下、最終サンプルから5ms以内、GPIO所有を検査し、失効時には新たな通常サンプルによる許可取得を要求する。0058の未決定の操作方式を変更しない。

StagedRp2040FlashPortを追加。ReservedKeymapStoreの各分割ステップの共有排他中、消去またはページ書込み直前に既存Cポートのkeycore_flash_arm_writeを一度登録する。CポートのIRQ停止中の最終ガードを使用し、読取り段階では書込みガードを登録しない。登録失敗や同一排他区間の二回目の物理操作は拒否する。コミットページ操作の失敗は保守的にCommitUncertainとなる。

ローカルGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各5/5 PASS（staged_deferred_save、SS44 config_permission/config_gpio/save_permission、staged_flash_port）。下位予約消失・既存予約への非介入・旧設定復元、期限境界・時計周回・世代・切断・認証開始・GPIO競合/所有喪失・許可を更新しない検査、分割Portの1操作1登録、最終ガード失効、登録失敗、コミット結果不確定を確認。変更ソースのローカルとGitHubのblob SHA一致。Cポートの試験は既存C ABIの模擬実装（IRQは模擬フラグ）。実PortのARMビルド・実ハードウェア・全体CTestは未実施。新規2試験はCTest登録済み。

実装 b5a81791775a1526ab94d03e1ff5a86a8f49d685 / 8d38b6ef326f18ecb09cf2a6d73ae388ef92535d / 5c3251776b0cc8aec46314329aadcb0f395c089d / 0d311411dc0ced6df5f7f9623422e23995d1467d / 76c6ae762667b03d39c2fb60e408b141318341b7、試験 79045c4914c7896e8c8a7d12771b10fdf84b300e / 98e344cbed2f31e9fab46f06cf2f93e2838c11c4 / 6e5d72e5b472962b61e62cb706e3c92e7235db49。

残り: 0058の物理許可方式・Flash消去後の許可再取得の決定、SS44外側タスク・USB完了証拠・左右入力停止・認証状態・予約期限とIRQガードの実ボード統合、ARM生成と最終回帰。現行の鮮度制限では消去後に安全側に中断し得るため、実SS44のFlash書込みは未有効化のまま。実機は0067/0069。

## 0058の確定方針反映（2026-12-03）

RAM試験適用とFlash確定保存の承認条件を独立設定可能とする。Flash確定は明示操作とし、既定候補は追加物理承認。Secure一般設定のみ追加物理許可の無効化が可能だが、Basicの物理許可・本人認証が必要な操作の権限・入力停止・接続世代・転送完了・認証排他・整合性検査・電源断耐性は緩和しない。承認は用途・対象設定・世代・期限に拘束し、再利用・差替えを拒否する。FIDOとの競合時は不可分処理の安全な境界まで進め、失効後に新たな不可逆処理を開始しない。各保存段階の安全な取消・旧確定データ維持・再承認を0019/0025と連携して検証する。製品接続・実機評価は残る。

### 0058決定後の物理許可（2026-12-03）

0058は完了。時間制限付きセッションと対象拘束された追加保存承認の共通処理・左ローカル走査の取得試験は0019に記録した。既存のGP8押下中方式の5ms鮮度制限は維持する。新方式では承認済み同一保存予約の期限を維持しつつ、各ステップ前に新しい入力停止証拠を取得できる構成を目標とする。走査途絶が入力停止の証拠になるわけではない。現在のStagedDeferredSaveは入力停止失効時に中断するため、承認・設定スナップショットの永続性と一時的な安全条件待ちを分離する設計/試験、実HID状態の表現、外側タスクへの接続が必要。製品Flash未有効化。詳細は0019。

## 0061の確定方針反映（2026-12-03）

初期版から本体に履歴3件（現在を除く）・名前付きプロファイル3件（現用を含む）を既定として独立保存し、利用者が各上限を変更可能とする。数え方は初期設計上の解釈。従来の8KiB二重スロットは電源断対策であり利用者向け履歴ではない。既存の予約領域で収容可能とは仮定しない。

- [ ] 設定画像・管理情報・コミット・アラインメント・電源断対策の余裕を含む容量算定を設計し、Managerへ現在/変更後の概算・上限・残量を提供する。実容量や安全な領域を超える要求を拒否する。
- [ ] リンカー予約、UF2境界、認証領域との非重複、移行時の旧確定データ維持、書込み寿命・消去回数、縮小時の明示確認を検証する。領域の拡大・配置は検証前に確定しない。
- [ ] 可変上限・プロファイル切替・履歴復元・電源断・容量超過のホスト試験を追加する。実機は0067/0072。0056/0058の条件を維持する。

詳細は0034/0061。既存実験版のFlash配置・コードは未変更。

0061に伴う本体履歴・プロファイル容量算定と保存設計は [0082](0082-history-capacity.md) で追跡する。二重バンクの比較用概算を実装・個別ホスト試験済み。既存8KiBは変更していない。

### 追加承認付き分割保存（2026-12-03）

ApprovedStagedSaveを追加し、ConfigPhysicalControllerと既存StagedDeferredSaveを接続した。要求時に全KCKM設定を固定し、内部の単調増加64bit予約IDへ追加物理承認を拘束する。追加承認前はFlash操作を行わず、承認済み・最新証拠Readyの場合だけ承認を消費して同一予約の分割保存を実行する。Waitingは一時的な入力停止証拠の不足（追加承認操作後の解放待ちや消去後の走査再取得等）に限定し、確実な通常入力再開や競合はCancelに分類する。待機中も設定一致・接続/モード世代・適格状態・期限・競合を検査する。WaitingをReadyとみなさず、証拠再検査が失敗した場合は中断する。コミット結果不確定はreset後も同一インスタンス内で保持して再保存を拒否する。通常のStagedDeferredSave・GP8実験構成は変更しない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各1/1 PASS。実ConfigPhysicalController、DeferredSave/StagedDeferredSave、KeymapStore、StorageJournalとSS44相当220アクションを使用。模擬Store/Flashで承認前の書込み拒否、消去後100msの証拠待ち、旧設定復元、設定差替え・USB/モード世代変更・認証適格性失効・期限切れ・取引競合・Cancel、ガード再検査失敗、旧予約ID拒否、正常完了、コミット書込み後の結果不明と再要求拒否を検証。新規実装・試験および取得した既存依存10ヘッダーのblob SHA照合済み。CTest登録済み（全体CMake/CTestは未実行）。実装 ea9a3471cd3b5c4c291dc38ff93b938d24de53f0、試験 0dd59108ddab88621a28567df59cfd6a256e6f90、登録 4e16e958bf5a0d6fed3ba1e97a2cf36e1920a3d9。

上位の単一実行文脈、controller/storeの排他所有、すべての設定変更経路の予約中排他、内部証拠生成と対象拘束、最新USB完了証拠の単回消費は呼出し側の責務。requestのReadyは予約可能な安全条件、stepのReadyはこれに実転送完了・最新入力停止等を加えた実行可能条件とする。実ReservedKeymapStore/IRQ中の最終ガード・処理時間・ARM生成・実機は未検証。物理操作がないことを走査途絶から推定しない。次はMasterの承認待ち制御、実HID応答状態と証拠待ち/取消しの分類、外側タスク・実Port統合。製品Flash書込み未有効化。

### USB転送完了証拠の共通化（2026-12-03）

SaveTransferGateを追加し、USB完了証拠の記録・単回消費・段階終了時の失効を既存SaveHidCompletionから分離した。保存予約/接続の変更・SET/GET/reset時に既存許可を失効し、外側タスクは一時的な入力停止証拠不足では消費しない。物理書込み直前のガード前後で対象receiptとUSB許可を再検査する。同期版PicoのUsbCompletionにもpermitted/revokeを追加した。新しい承認フローで既存の同期版pollによる一時的な証拠不足時の中断を避け、保存段階の実行とUSB証拠を独立接続するための基盤であり、製品Flash書込みは変更していない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各1/1 PASS（実UsbSaveEvents/UsbSaveCompletion/UsbSetCompletion、設定処理・物理書込みは模擬）。転送完了前、証拠待ち、段階ごとの再取得、旧世代/新SETUP/対象差替え、ガード中の失効、単回性、resetと既存HIDアダプターへの委譲を検証。既存3依存ヘッダー、新規ヘッダー、変更HIDヘッダー、試験のblob SHA照合済み。CTest登録済み。実SaveFeatureの既存回帰・全体CMake/CTest・Pico/SS44 ARM生成・実機は未実施。実装 d0b0ec6e0c56f071585f2e52b9125878b225ebc7 / 270ea79c1a568b3892f569f3c47b1da1b4b5864e / 1eb0ed6d3b42f4ccc083a7c85f765b2e46974552、試験 a2031386309f7a8a2cf057f62329635213cc1f55、登録 2ca6aa78bd069e61328542aebde27ac58e3f31b3。

次: ConfigApprovalFlowと保存HIDの予約/結果照会・証拠待ち状態を接続し、SaveTransferGateで実外側タスクを実行する。SS44の実Master、権限・IRQガード・物理Port・ARM生成と回帰は残る。

### 追加承認付き保存HIDの共通接続（2026-12-03）

ApprovedSaveAdapter/ApprovedSaveHidを追加。既存SaveFeature（設定HID v1 op9/10）とConfigApprovalFlowを接続し、編集用のallowed/idleと保存のWaiting/Ready/Cancelを区別した。初回承認待ちは信頼済み本体制御からだけbeginSessionを呼ぶ。追加承認待ち・入力停止証拠不足ではUSB完了証拠を消費せず、通常pollは予約の検査だけとする。保存段階実行時は接続世代、一括取引状態、実行時証拠、USB完了許可、呼出し側ガードを再取得し、失効時は安全側に中断する。予約/結果照会の既存ワイヤー形式を維持し、即時拒否の結果も同一receiptで照会可能。CommitUncertainをreset・接続変更後も保持し、編集と再保存を拒否する。SET_REPORT完了、信頼済み初回待機開始、実入力停止証拠の分類、IRQ最終ガードは上位ボード制御の責務。製品Flash書込みは未有効化。

新規ss44_approved_save_hid試験と既存save_hid_completionをGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで各2/2 PASS。実ConfigApprovalFlow、LocalCapture/LocalPhysicalInput/Debounce、SaveFeature/TransactionFeature、UsbSaveEvents、KeymapStore/StorageJournalを使い、Master/実走査・Flash・SET受信は模擬。SS44サイズ220アクションで初回/追加承認前の拒否、編集/一括取引の排他、GETのデータ/ステータス両転送完了、段階ごとの単回性、消去後100msの証拠待ち、時計が進む場合、正常完了、旧世代の復元、USBガード失効・権限/入力/対象変更、中断、コミット結果不確定の保持と再要求禁止を検証。取得済みの依存ヘッダーおよび既存試験のblob SHA一致。新規実装・試験のblob SHA一致、CTest登録済み。全体CMake/CTest・Pico/SS44 ARM・実機は未実施。実装 77200382d48fb2fd731973a92e8cd920f23ce64c、試験 b5b0212a90b1919844544afc85557166e71969a4、登録 8389fe5733b31dc708bd18356060064512b4b26f。

次は実SS44 Master/USBコールバックと外側タスクへの接続、入力停止証拠のReady/Waiting/Cancel分類、実ReservedKeymapStore/IRQ最終ガードとの統合、ARM生成と全体回帰。履歴・プロファイルの実保存統合は0082/0034と連携する。

### 並行実装との整合（2026-12-03）

SS44側の並行作業でSS44_APPROVAL_SAVE_PREVIEWの実Master外側タスク・ApprovalFeature・StagedRp2040FlashPort接続がmainに追加されたことを確認した。ボード専用ApprovalFeatureは今回の共通SaveTransferGateを使用する。ApprovedSaveHidの個別試験成功はこのボード専用経路の試験成功を意味しない。ボード側の並行変更は上書きせず、実Masterの最新構成・ARM・全体回帰の確認を残す。履歴の領域拡大は0084の利用者判断後に0082と連携する。既定の物理Flash配置・書込み有効化は今回変更しない。

### SS44固有ApprovalFeatureの検証（2026-12-03）

既存ss44_approved_save_hid試験に実ボードで使うApprovalFeature経路を追加。初回HID要求で新規物理承認を消す問題を再現したが、並行実装で修正されていたためその変更を維持した。今回resetでflow_.reset前に確定結果を保持し、未完了の予約をDeniedとして記録するよう修正した。同一接続の照会はSaved/Denied等の確定結果を保持し、新接続では旧receiptを無効化する。CommitUncertainは従来通り再保存を拒否する。

実ConfigApprovalFlow/ApprovalFeature/TransactionFeature/UsbSaveEvents/KeymapStore、220アクションの模擬Flashで新旧両経路をGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各1/1 PASS。初回物理承認後の最初のHID要求、追加承認、GET転送完了、各段階の単回性、消去後100ms待機、旧設定保持/正常保存、明示ロック、USB許可失効、接続変更、reset時の確定結果/取消結果保持、GET時の読取権限失効、Pending応答後の取消、CommitUncertain再要求拒否を検証。変更2ファイルのblob SHAはローカルとGitHubで一致（63c45025f38a40a86c38f0f8ce03c436ad08d28c / 5d79df01f49d5c9301b1fe3eb80f81a22a0bc352）。修正 e17c16ce6d38e466c6ae575df1f0d013dcada874、試験 5aa648e43153e5cf52c4a893e3b079b4b5be2bd3。既存CTest対象を拡張した。実Master.cpp・物理Port・SET_REPORT実受信・全体回帰・ARM・実機は今回未検証。0084の予約容量および製品書込みの既定は変更しない。

### 実SS44 Master承認保存版のホスト統合検証（2026-12-03）

専用のtest_approval_save_master.cppとCTest ss44_approval_save_masterを追加した。実master.cpp、Master/MatrixGpio、ConfigApprovalFlow、ApprovalFeature、実USB SET/GET完了フック、ReservedKeymapStore、StagedRp2040FlashPortを接続し、模擬GPIO・PIO・USB・物理Flash・共有排他・IRQで動作を検証。実験版の既存定義SS44_APPROVAL_SAVE_PREVIEW/KEYCORE_RESERVED_FLASH_PORT等でコンパイルした。初回Basic選択→編集承認→RAM編集→追加保存承認の3段階、Restrictedでの拒否、承認キーの捕捉、完全GET転送完了前の拒否、peer不在/非core0時の拒否、1段階1証拠、消去後100msの鮮度失効・再走査後の再開、旧設定保持・新設定保存、物理操作直前のUSB証拠失効による拒否、明示ロック、USB世代変更を検査した。起動時復元の異ボード/不正配置/非core0拒否も検査した。初回試験では承認待ち後の解放走査を省略したため捕捉試験が失敗したが、仕様どおり解放走査を挟む試験に修正し、製品コードは変更していない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで新規試験各1/1 PASS、既存ss44_approved_save_hid各1/1 PASS。固定取得基準 aced46a94bcfcd837c37d78d819f0f58917c79dc、実Masterのblob 121abc8212c4ba0aa06ad7d3730d19f7ba6d728f、修正後試験blob a1916928aa91645ccc099218caf108c2fb361ef4。依存ファイルは同基準のGit treeと照合し、変更試験blobはmainと一致した。試験追加 e9463ba578ac9648cfc78bec9f802ce6e67f2745、CTest登録 aced46a94bcfcd837c37d78d819f0f58917c79dc、試験修正 478cfd1904cf2b66cae79c9f351ab6218ffb8d93。直接clone/ARMツールチェーンは利用できず、取得したソースを個別に展開して直接コンパイルした。全体CMake/CTest、Tap Dance同時構成、実C FlashポートとTinyUSB/SDKのARMリンク・UF2検査、実機は未検証。Flash予約容量は変更せず0084の判断待ち、0082/0034の履歴統合は残る。

### 実Master追加回帰・承認保存版ARM生成要求（2026-12-03）

新規予約専用フラグの旧receipt再利用拒否、op10不正フラグ拒否、追加物理承認後の変更なし保存（Unchanged・物理書込み0回）、承認後の左再押下・右非解放による取消しを実Master試験に追加した。左右通信の応答待ちによるBusyを再現し、診断応答で入力停止を確認してから予約する試験に調整した。製品の判定は緩和していない。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで実Masterと既存保存HID各2/2 PASS。通知LED追加後のMaster（blob a92243f5f0fb30d17c5b17c08dd3fed245750fca）・Flow（4adccf825f3483dd2f212003699e3c2859d1a333）・通知（e38ecf0968e3022c8f31cc21841fd25b4d84a8ef）もSHA照合し、RGB構成の実Masterを両コンパイラで再試験PASS。試験blob 7c53fbfedddfbf670097b0a3f8eed48863fe0af0、コミット 9039da11307170087727922f40e29a25496e6e3c、CTest通知定義修正 2a862f38ecd97e1ede212687cf8f3f4ad84186ff。

承認保存版専用ARM生成workflowを追加（b142aafd70f5f709a0812df160216695d22ae9e3）。既存artifact-build履歴と10件の生成要求を保持した非force更新で生成要求 680879656348e04639c99def7a3ca16fc6f803dc を作成。[run 47061771562](https://github.com/hatolife/keycore/actions/runs/47061771562) は確認時点で実行中、成功未確認。Actionsは生成のみ。既定設定・旧8KiB領域は変更なし。全体CMake/CTest、Tap Dance同時構成、実機通知/Flash検証、0084判断・0082履歴統合は残る。

## 0084の仕様決定（2026-12-03）

利用者回答Bにより初期履歴用48KiB（20KiB×2＋旧8KiB）を採用する。詳細配置・検証・移行条件は0082/0084に従う。旧領域と認証領域を維持し、実製品への適用はリンカー/UF2・容量・権限・安全な移行・旧版更新経路の検証後に行う。過去の0084判断待ちは解消したが、現行の物理Flash配置・書込み有効化・試験結果は変更していない。

### 0020からの引継ぎ（2026-12-03）

承認保存版ARM生成 [47061771562](https://github.com/hatolife/keycore/actions/runs/47061771562) は失敗（job 144098765266、Generate SS44 approved save master UF2）。0020側のPico通常版・保護付き書込み版の生成は成功済み。SS44固有の生成失敗原因の調査・修正・再生成、実Master/Flash/履歴統合の検証は0015/0019で継続する。今回ログ詳細・原因・修正は未確認。実機は0067/0069。

### ARM生成失敗の修正とTap Dance併用確認（2026-12-03）

旧run 47061771562の失敗はLEDステージング内の関数内externと重複宣言（-Werror=nested-externs/redundant-decls）。固定Pico Keys SDKの実led.c blob 145cafb84ed902c18e217b0d91cf882d153caef0を確認し、ファイルスコープの一度だけの宣言へ修正（ea10774808c5969c0d45cc62edc8c10ee187b6e3）。tests/test_stage_ss44_ram.pyの通知なし/ありを含む模擬C11試験5/5 PASS、GCC/Clang各2構成に-Wmissing-prototypes -Wnested-externs -Wredundant-decls -Werrorを追加。試験修正 3e590958e0a33b7ecde21499484b3674875c0d61。両ファイルのGitHub blob SHAとローカルの一致を確認。上流警告の抑止なし。

再生成 [run 47062672304](https://github.com/hatolife/keycore/actions/runs/47062672304) SUCCESS。生成基準main 29278261a3484e606131baf314f56fb2123cdd5e、artifact-build 7d958acae8eab0587a1bd5ed8f0ed32c3fe3bdb4、SS44 tree e7d65ebc5aaa96a4212d6b5b5d0b05cae6be9918。旧8KiB予約・Tap Dance非併用承認保存版: UF2 1029632B、2011ブロック、Flash 514816/1040384B（49.483%、余裕525568B、最高アドレス0x1007daff、警告なし）、RAM ELF割当106388/270336B（未割当163948B、実行時ピークではない）。UF2 SHA256 f995258510065f4e1e3fe37e771c8c280be596bdc1c380825c1cad98f6a38fa2。生成・境界検査・リンクのみ、実機試験なし。ログ確認済み、UF2自体をActions artifactとして保存する設定は当該runにはない。

Tap Dance併用Master回帰にKCTD転送中の保存拒否・KCTD読戻しの全バイト一致・非空割当の保存拒否・空割当適用後の保存再開・保存中のKCTD転送拒否を追加。旧KCKM確定画像を維持し、物理Flash操作の増加がないことを確認。試験 1da987dcd8263e2267944e408b145ba7ed681d01（blob 835361980bd06327d8275c4a4a75f71c2238e1b3）、CTest登録 baa85d37c5203241fd7933427b1ed07e4087af24。GCC/Clang C++14 ASan/UBSan -Wall -Wextra -Werrorで併用/非併用各2/2 PASS。Masterは前回取得済みのblob a92243f5f0fb30d17c5b17c08dd3fed245750fca、ApprovalFeature cc51d6a4de84fe0acc3bfe8eb32786ebea142544、Flow 4adccf825f3483dd2f212003699e3c2859d1a333。新規試験とTap Dance関連6ヘッダーのblob SHAを照合。並行変更後の最新Master/CMake全体/併用ARM生成は未検証。48KiB採用決定を確認済みであり、現行8KiB試作の動作は変更せず0082/0017/0034との統合を残す。

### 最新の生成基準によるTap Dance併用ARM確認（2026-12-03）

workflow 2519e2b4431bec826f51a01bf0a5f46147bb3821 で既定OFFのTap Dance併用構成を追加生成対象にした。生成要求 31eb5b78975491c8dc618a9212017d1050523702、[run 47063726925](https://github.com/hatolife/keycore/actions/runs/47063726925) SUCCESS。基準main 2519e2b4431bec826f51a01bf0a5f46147bb3821、SS44 tree f8265fe1fd1d50152ee1b25b52564872124c75a2。実生成ログ:

| 構成 | Flash使用量/余裕 (B) | RAM ELF割当/未割当 (B) | UF2 (B) |
|---|---:|---:|---:|
| 承認保存 | 514816 / 525568 | 106396 / 163940 | 1029632 |
| 承認保存+Tap Dance | 529152 / 511232 | 112096 / 158240 | 1058304 |

旧8KiB予約（ファームウェア上限1040384B）、双方境界検査PASS・警告なし。併用増分Flash 14336B、RAM 5700B。併用版最高アドレス0x100812ff、UF2 SHA256 edab2ccbe5e1d8ead9fb6092f152f040e3dacc0a3a05094e459fae6945318a7b。非併用版 98253f69420785960f7ad17f531c2717e14b34a579dccf23254a4635bbd90b16。48KiB採用後の上限0xf4000に対する併用版の単純差は470272Bだが、履歴統合後の生成/実行時RAM評価が別途必要。生成物自体のartifact保存なし、正式配布・実機未実施。

並行追加された承認ジェスチャーポリシー、通知設定、ローカルFIDO承認の条件付きソースを含む同じ生成基準の実Master (blob 6e53adac235debbfbd800333b086b4faadeb0696) と依存ファイルを取得し直し、-MMの実依存と基準treeのblob SHAを照合。新規試験835361980bd06327d8275c4a4a75f71c2238e1b3をGCC/Clang C++14 ASan/UBSan -Wall -Wextra -WerrorでTap Dance有無各2/2 PASS（計4実行）。FIDOローカル承認有効構成は0007担当、今回選択なし。全体CMake/CTestや最新全構成回帰ではない。0015の現行KCKM保存試験経路の非実機単独検証は一区切り。48KiB履歴・統合画像の製品接続、旧版移行・ダウングレード保護、実機0067/0069、最終回帰を残す。


### KCHI保存承認拘束・起動復元の統合（2026-12-03）

StagedDeferredSaveに追加対象を予約時に固定する任意Targetを追加し、ApprovedStagedSave/ConfigApprovalFlowへ伝播。既定は追加拘束なしで従来KCKM経路を維持する。DanceSaveTargetはKCTDの全内容を固定し、機種・寸法・CRC・割当上限を検査する。予約後と実行ガード取得後の内容差替えを拒否する。DanceTableは検証済み予約画像に対しヘッダーと各32Bレコードを比較し、全画像の再生成バッファを必要としない。実装 bd7f930023da33a863f729128d495dba2fac8f6f、試験 de668afac8b3f56d05b17491d35429bd1f2e300c、CTest登録 42f3bce8a1f37ed8ef3e180bbf135062191b71c6。SS44実割当の照合API 164c7fab93305abf5667516575704a29a2ecc82c、試験 d40e7360be2650899e33640fc69c9c6a2c3569fa。

HistoryRuntimeAdapterはKCHI生成時にKCTDを出力画像末尾へ直接生成し、復元時は両画像を検証して入力開始前に一括適用する。成功後・走査・tick・入力イベント後の再復元を拒否する。静的割当構成は拒否。実装と試験 aa062d02f459a14a608a399931f5822cbf7c0f5d、並行追加の起動復元と統合 88507703f6530f38647780ae156978eb662c24f6 / eb378c93b5d12db2d357cef142640368da5762fd。並行追加されたHistoryApprovalStoreの診断キャッシュを保持し、同Adapterを再利用して重複KCTDバッファ1040Bを除去（6cbc56bab2321030bbff47547c4b2ab5c7b32d4a）。互換メソッドは同じ起動時ガードへ委譲する。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanでdance_save_target、SS44実割当、history_runtime（48KiBマクロ構成含む）各PASS。0/1/32割当、破損・異機種、予約中変更、重複予約、ガード取得時変更、全バイト往復、復元後の実キー出力、部分反映拒否、起動後再復元拒否を検証。統合後runtime/header/testのblob SHAは3a72bde87d2084995803feac33d8123b8aec82e9 / d42e39f1e527f4d3c9449c6bf7ac6214179ea01d / b9902c509ed7bf7240d6128438aa377b7c83d620で照合し両コンパイラPASS。旧8KiB承認保存実MasterのTap Dance有無および既存保存HIDも両コンパイラで回帰成功（実Masterは前回生成基準のblob 6e53adac235debbfbd800333b086b4faadeb0696、今回の全main回帰ではない）。

0082並行実装の48KiBポート・HistoryApprovalStore・製品Master接続に合わせたが、統合後HistoryApprovalStoreを含む全48KiB実Masterホスト試験・ARMリンク・実行時RAM/時間評価は未完了。保存ストアの新規原子的移行試験、履歴管理コマンド/GUI、旧版ダウングレード保護、最終回帰、実機0067/0069を残す。既定8KiBビルドは変更していない。並行更新のため非force ref更新が一時失敗したが最新mainを再取得し差分だけpushした。

48KiB構成の専用UF2生成workflowを追加（746c15b6c3e178fe7f3d0e555a8b324fedb8006f）。既存11件の生成要求・履歴を保持した非force更新で生成要求269310223d8dc425818a137afb232a20ae2ca4fcをpush。[run 47067962362](https://github.com/hatolife/keycore/actions/runs/47067962362) は確認時点で実行中、リンク・UF2容量検査成功は未確認。Actionsでは生成のみ行い、ホスト/実機試験は実行しない。

0019の追加接続: [c0abf00](https://github.com/hatolife/keycore/commit/c0abf00)、[4246bed](https://github.com/hatolife/keycore/commit/4246bed)、[3aae625](https://github.com/hatolife/keycore/commit/3aae625) で48KiB実Masterの明示保存と起動復元、読取り専用準備段階、1KiB以下のコミット前比較段階を接続。旧8KiBには書き込まない。設定期限の保護更新は [749f41f](https://github.com/hatolife/keycore/commit/749f41f)、[0720f5f](https://github.com/hatolife/keycore/commit/0720f5f) で既存予約なし・結果不明なしの条件に限定。最新差分の試験/ARM結果は0015側の専用検証と区別する。詳細は0019/0082。


## 48KiB通常保存の結合・更新検査（2026-12-03）

明示48KiB構成をARM生成。run [47067962362](https://github.com/hatolife/keycore/actions/runs/47067962362) 成功。さらに固定main 1005e8b07215714d122cdb0f8163c864379372ee を基準とする生成用commit 7ed3768855e902088fd3e55397e7a2788f041ff3、run [47073338812](https://github.com/hatolife/keycore/actions/runs/47073338812) 成功。UF2 1,100,288B、2149ブロック、Flash使用550,144/999,424B、余裕449,280B、ELF RAM割当194,128/270,336B、未割当76,208B。SHA256 5eb63f72592e68814fae8567cbc2458d2dd13d03f07303971165055a2f9d7002。予約領域との非重複検査成功。実行時ピークRAM・走査停止時間・実機寿命は未測定。

- 実SS44 Master、HID転送完了、物理承認、Flashポート・共有排他の48KiBホスト結合試験を追加。旧8KiBからの保存、Tap Dance単独変更、変更なし書込み省略、USB失効による中断、履歴満杯時拒否、確定世代診断、旧領域保持、1ステップ最大1物理操作を確認（754544dc56ea5d9b14484e8ba632f69be015ef95、f01d761b1305d287b8359a79ffbdddb1ec8fe251）。
- 通常現用設定の更新を全106中断境界（105ステップ、85物理操作）で再起動照合。旧/新KCHI画像・前確定履歴が混在しないこと、最終許可失効、マーカー前後の結果不明、再試行拒否、新形式破損時の旧8KiB自動復帰拒否を確認。GCC/Clang各PASS、CTest登録、試験blob 9dcc972517f6d812f5cdf1de7313b0b12f44803f（e42827317ce06fc32775a701a4572d008cb6fa29、8f79cf6dbc088456b4e70dcc0bfc7ebb4916bf2e）。
- 更新は信頼済み48KiB生成物と同時生成manifestの組合せを使用。verify-history48-updateでUF2範囲・形式識別・予約境界・SHA256を照合し、旧版の単純な小サイズUF2を拒否する運用を文書化。manifestは署名でなく信頼済み生成元が前提。任意BOOTSEL書込みを物理的に阻止する機能ではない（ac7a8d0e5c65741b8894cdd77604bd0c5a92d869、85380b68fe14682dc82ff1628cfe33ec7784c960、f6ddfd80a9dca64841f206c0f02bb88de22fec0b、9b1a7d3fa9283c68aa88e48097b3e2faeebaa222、a83f4fcca6fe7110f3a9d4cbf7f7a0b23b391564）。UF2/manifest/サイズ報告artifact 15701439810を取得し、ローカルでも検査成功。既定8KiB構成は変更しない。
- 固定ソースアーカイブをGitHub連携で取得してローカルでC++14 ASan/UBSan実行。505b5b22a88b24668acf8ea3633f2ce5fca6d62d基準の共通CTestはGCC/Clang各84/85（manager_owner_authの1件失敗）。1005e8b07215714d122cdb0f8163c864379372ee基準のSS44 CTest各24/24、保存関連選択7/7および上記追加通常保存1/1、Cポート3構成各PASS、Flash予約8/8、UF2サイズ3/3、ELFサイズ3/3、履歴診断18/18。SS44 RAM模擬通知の色定義不足を試験側のみ修正し5/5（aeb3f939cff5194d3706dfdcb80631a7473ea982）。後者の全共通ビルドは新Manager試験のMbed TLS開発ヘッダー不足で停止。全main回帰成功とは扱わない。

0015自身の通常保存・移行・復元・領域検証は明示実験構成でホスト/ARM確認済み。0082/0034/0019の個別履歴管理操作の物理承認・製品通信/GUI結合、0022の全体回帰が残るため親は作業中を維持する。実機の電源断、最大処理時間、ピークRAM、書込み寿命、認証領域保持は0067/0069/0072にて検証する。実機への書込みは行っていない。

## 2026-12-08 完了範囲・残作業の整理

二重スロットの通常保存基盤を完了する。明示48KiB構成におけるKCKM/KCTD一体保存、旧8KiBからの明示移行、起動復元、USB失効/履歴満杯時拒否、全106中断境界の再起動照合、GCC/Clang試験、run 47073338812のUF2/領域照合を根拠とする。過去の共通回帰失敗・依存不足記録は維持する。

- [ ] 可変長KCH/KCHI v2の製品既定化、個別履歴管理・容量変更・Manager保存/復元/移行・最新ARM生成は[0082](0082-history-capacity.md)を主担当とする。保護設定・Secureの製品配線は0019/0024/0031。
- [ ] 統合版の全回帰・未実行試験は0022。
- [ ] 実Flash電断・最大処理時間・書込み寿命・認証領域保持は0067、物理許可は0069、実Manager保存は0072、ピークRAMは0073（未実施部分を維持）。

通常保存評価版の保証範囲に限る。KCH v2未達や物理巻戻し防止を完了とはしない。
