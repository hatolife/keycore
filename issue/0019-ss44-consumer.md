# 0019 SS44サンプルキーボードへの製品機能統合 (E)

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 完了
進捗: SS44初期統合・共通UF2・ホスト/ARM/領域検査完了。追加製品統合0101、実機0065/0066/0068/0069/0072。

- [x] 既存SS44 keyboard.json、AGENTS、キーマップを確認。左右各22キー、4x6、COL2ROW、GP29通信。
- [x] SS44の独立ブランチ [keycore-preview](https://github.com/hatolife/ss44/tree/keycore-preview/firmware/keycore) にボード定義、マスター・スレーブのホスト実装、外部CMake利用と試験を追加。
- [x] GCC C++14 ASan/UBSan CTest 1/1 PASS。Vial行優先キー順、Layer-Tapの左右連動、通信断、欠損セルを検証。
- [x] RP2040 GPIO/PIOと実機向けmaster/slaveソース、外部ボードCMake接続を追加。
- [x] GPIO・公開既定配列のGCC/Clang C++14 ASan/UBSanモック各1/1 PASS。
- [x] 固定版Pico SDKによるRP2040-Zero左右ARMビルドとUF2生成。
- [ ] 製品設定許可・永続化・実Master/USB/Flash接続とホスト試験・必要ARM生成。実機検証は0064配下へ分離。

SS44側コミット ac2f23517388a1c956cb021071dba2289124de56。従来のmain・Vialファームウェア・基板は変更なし。実際の個人設定はコミットしていない。GP5は既存マトリクス列でありPico試作版の設定許可スイッチを流用不可。ボードIDと物理設定許可方式は暫定/未確定。

SS44 keycore-preview 311a95f376caab25d0e0b8c65944f08978874744。左masterはFIDO/Keyboard/Config HID（設定読み取り専用）、右slaveは走査・単線通信のみ。RP2040-Zeroの既存GP29を使用、LEDと競合しないPIO1。UART/CDC標準出力は無効化。公開既定配列を変換し、マウス・QK_BOOTは無効化。個人設定は含まない。KeyCoreに外部ボード接続機能を追加し、生成専用workflowを作成した。実機は未試験。

[run 46710025169](https://github.com/hatolife/keycore/actions/runs/46710025169): KeyCore bb2ae6f760235b92d3e17d8d152ec928dc754533 と SS44 311a95f376caab25d0e0b8c65944f08978874744 の組み合わせで両UF2生成成功。

- ss44-master.uf2 SHA256: `c0a0c8c45458113e0fca8b625105190463449130bcc939416f5018401f634a39`
- ss44-slave.uf2 SHA256: `e4a0f88ad81ba6f057099c06aa365b2d69423faac50ad4c80e5a35a3181a6e05`

生成確認専用。バイナリ保存・公開配布・実機書き込み・Actions上のテストは行っていない。

Board ID対応版 b21af9a6e84fa575ce68bdad0063e8764c45c104 で通常master/slaveおよびFlash予約版masterの再生成成功 (run 46959016966)。設定HIDは引き続き読み取り専用。0015にハッシュを記録した。

設定HIDの接続世代管理・物理許可/左右停止条件の整理を [0048](0048-ss44-configuration-session.md) で追跡する。従来版は読み取り専用を維持する。

0048: 左右の生入力安定解放証拠を任意v2で交換する機能を接続し、既定v1を維持。run 47001535414で通常/予約/v2予約masterとslaveの生成成功。物理設定許可の状態管理はホスト試験済み。GP8候補の所有・LED競合検証、RAM設定許可、Flash永続化・実機は残る。

0048/0049: GP8専用スイッチ・LED競合防止・実SET完了証拠を使う単一キーRAM設定を明示実験版に接続。ホスト統合試験成功、通常版は読取り専用。ARM初回はCプロトタイプ不足で失敗し修正・再生成要求済み。一括設定、Flash永続化、実機は残る。

## 移管方針（移管前の履歴）

[0051](0051-repository-layout.md) に従い、今後SS44のKeyCore版はKeyCoreリポジトリの `keyboards/ss44/` で管理する。次回のSS44固有実装前に移管を優先する。既存の試作ブランチと生成記録は移管元として維持する。専用認証ボタンは必須としない（設定許可用スイッチとは別の話）。既存のBOOTSEL承認は当面維持する。

## 残作業の整理（2026-12-03）

run 47004607991修正版SS44明示RAM版生成成功。0048/0049完了。0051移管・一括設定・Flash永続化を継続する。実機は [0065](0065-keyboard-hardware.md)、[0067](0067-flash-hardware.md)、[0068](0068-split-hardware.md)、[0069](0069-configuration-hardware.md)。

## SS44一括RAM設定接続（2026-12-03）

0051完了後、実験RAM版にPico共通のKeymapTransaction/TransactionFeatureを接続。全220アクション896 bytesのKCKMを使用し、正常commit、CRC不一致、Board ID違い、SET完了証拠なし、物理許可・右側生入力解放証拠・USB世代失効、並行Setを模擬検証した。通常/GCC ASan・UBSan/Clang ASan・UBSanでSS44 CTest各9/9成功。通常版は読み取り専用。Flash未接続、ARM再生成・実機時の割込み停止時間評価は残り。

## SS44起動時復元（2026-12-03）

一括RAM版のARM生成 [47014270937](https://github.com/hatolife/keycore/actions/runs/47014270937) 成功。明示オプション KEYCORE_EXTERNAL_FLASH_RESTORE=1 を既存の予約/v2/実験RAM版かつ移管済みSS44に限定して追加。起動時だけ共通StartupRestoreで全220アクションを復元する。未保存・異機種・容量不一致・core1・初期化後を拒否、正常復元、Flash変更なしを通常/GCC/Clang ASan・UBSan CTest各10/10で確認。通常版と従来RAM版を維持。ARM生成・固定版ステージング試験は残る。

SS44の物理許可は5ms以内の継続サンプル、左右入力停止証拠も鮮度制限がある。Flash消去中の停止による証拠失効を無視して書込みを許可してはならない。消去後の安全な再検査・実行分割の設計/模擬検証は残るため書込み経路は未接続。実機は0067。

## 起動時復元ARM生成結果（2026-12-03）

[47014980012](https://github.com/hatolife/keycore/actions/runs/47014980012) 成功。予約Flash・v2・RAM実験構成の読取り専用復元のみ。SS44の実行時Flash書込み、製品用Tap Dance追加設定、実機は未完了。

## 0058の確定方針反映（2026-12-03）

[0058](0058-ss44-permission-choice.md) の7問を決定済み。製品向け共通物理許可モジュールを実装し、SS44は左側ローカル生物理キー組合せを既定候補とする。専用GPIO/BOOTSELを選択可能とし、既存GP8実験構成を維持する。許可期間・操作単位・物理キー・長押し・同時押し・通知・RAM/Flash承認条件を設定可能とし、保護設定を通常キーマップと分離する。0025の共通権限・Secure再認証を適用し、Secure一般設定のみ追加物理許可を無効化可能、Basicは物理許可必須。未認証右側入力・合成イベント・起動時押下・古い承認からの許可生成を拒否する。FIDO認証と書込みを安全な境界で排他し、Flash中の証拠失効・電源断でも旧確定データを維持する。0015・0063と連携し、0069/0067等で実機検証する。製品実装・ホスト/ARM/実機試験は残る。

## 製品向け物理許可の共通処理（2026-12-03）

0058決定を受け、keycore/include/keycore/config_gesture.hpp、config_timed_permission.hpp、config_physical_controller.hppを追加。単一キー長押し・複数同時押し・複数同時長押しの検出、ボード許可キー集合の検査、20ms安定解放後の新規操作、5ms以内の連続走査、押下途中の解放・対象外キー・接続世代変化・認証競合での拒否を実装した。暫定範囲は長押し100〜10000ms、同時押し窓50〜500ms、既定候補3000ms/150ms。実ボード既定キー位置は未設定。操作通知は一回のみ。論理キーや未認証遠隔入力を渡さない。

時間制限付き許可（暫定5分、範囲1〜300秒）と追加保存承認（暫定30秒、範囲1〜30秒、セッション以下）を別管理。接続・モード世代・適格状態に拘束し、競合・切断・期限・時計逆行で失効。新規保存予約時にジェスチャーをリセットするため、要求前からの押し続けを追加承認に流用しない。同じ操作でセッションと追加保存承認を同時発行せず、承認を内部の単調増加する予約IDに拘束、一度限り開始し、同じ予約内だけ再検査可能。通常の検査・操作で期限を延長しない。再起動までIDを再使用しない。予約IDと不変キーマップの関連付け、FIDO競合通知・単一実行文脈での呼出しは上位処理の責務。物理操作後の許可状態と入力停止証拠は別であり、Flash消去中の走査停止後にも最新の左右生入力証拠・HID応答完了・認証非処理・排他・設定不変を必ず再確認する。押下中方式/操作単位方式、Secure再認証・物理許可無効化、通知、保護設定の永続化は未接続。

keyboards/ss44/local_physical.hppではローカルDebounceのcandidate/stableを別の32bitマスクに変換し、走査時刻を付け、一度取得したサンプルを再利用しない。実SS44の22キー/4×6 MatrixMap、実Matrix/Debounceを使うホスト統合試験を追加。試験キー0/21は試験専用で製品既定値ではない。Masterの実走査・USB状態・保存HID/外側タスクへの接続は未実施。既存GP8試作・通常版は変更しない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan 各4/4 PASS（config_gesture、config_timed_permission、config_physical_controller、ss44_local_physical）。起動時押下、走査途絶、世代・競合・期限、途中解放、同時押し窓、時刻周回、誤対象/二重消費、要求前押下の拒否、走査停止後の承認済み予約維持と新規操作拒否、実MatrixMapの無効セル除外、サンプル単回取得を検証。変更8ファイルと既存board.hpp/matrix.hpp/debounce.hpp/event.hppのblob SHA一致。CTest登録済み、全体CMake/CTest・ARM・実機は未実施。

実装 b03ba08753faa13a45a7e348d736ca2ac925cdea / cfba5011a980f0738aa4fc8d90f309bf110a6ea2 / 82762179e95ef5b867bd8dc2252443a0943b1346 / 86f9b4bdd631e316e1e25194a6db68d643a12b27、試験 bb99b716fc0a2fd7c41e06a9790d39e4a81dd412 / bc0c3ff47c376ef96d9ee717737628535c87649a / 653c6403885ec16fe3af0a60ea0a50b37ef17331 / dff41b45fc36a9bc88c3afaf85493a3f7cb96cd8。

残り: Master走査と物理許可、Manager共通権限（0025）、FIDOとの排他、追加保存予約と全KCKMイメージ、物理操作時の通常キー出力抑止、Flash外側タスクと直前検査（0015）、明示実験版生成・回帰。実機書込みは未有効化。0067/0069で実機検証する。

### Masterのローカル承認キー捕捉（2026-12-03）

keyboards/ss44/local_capture.hppとruntime.hppのSS44_LOCAL_CAPTURE_PREVIEWを追加。信頼済み内部処理が承認待ちに入ると、指定された左側の物理キーだけを新規押下から解放まで捕捉する。捕捉開始時は新しい走査で全ローカルキーの生入力・安定状態が解放されるまで待つ。既に通常HIDへ渡した押下の解放は奪わず、捕捉した押下は途中の承認取消し・対象変更・走査途絶後も解放まで通常処理へ流さない。無効マスクでは新規捕捉を停止。対象外ローカルキー・右側入力は通常処理を維持する。捕捉した操作が不成立でも通常HIDへの遡及送信は行わないため、承認待ちに入る際の明示的な表示・時間制限が必要。上位からの捕捉要求は内部の信頼済み承認待ち制御に限定し、ホスト入力のみで捕捉を始めない。

実MasterのMatrix/Debounce走査を使用し、TapHold/LayerMap/Hidへ渡すローカルイベントを分離する。捕捉中の物理状態は通常HIDに送らなくてもScanQuietで検査されるため、押下中にFlash用入力停止条件を満たさない。takeLocalPhysicalは5ms以内の同一走査の証拠を一度だけ返し、無効・古いサンプルでは出力を空にする。右側イベントは捕捉経路を通らない。通常構成では追加メンバーと捕捉処理をビルドしない。SS44_LOCAL_CAPTURE_PREVIEWは現時点でホスト試験ターゲットだけに定義し、master.cpp/ARM生成・製品動作は変更しない。

ローカルGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各3/3 PASS（新規test_local_capture、既存test.cppの通常構成、同試験の捕捉対応構成）。既存通常押下からの解放、ModTapの保持と解放、捕捉中のHID/レイヤー処理への非送信、対象変更・取消し・走査途絶、右側通常入力、5ms鮮度と単回取得、物理解放後の入力停止条件、実ConfigPhysicalControllerでの承認成立を検証。新規2ヘッダー/試験および使用した既存ヘッダー/既存試験のblob SHAを照合した。新規CTest登録済み。全体CTest・Tap Dance同時構成・ARM・実機は未試験。

実装 bbc9085298f07c8a841a17a16bea89076de2818f / 7354d6e0ade09a2ade0d18611778fff817ee4e5e、試験 055e8c02d15d6fc59f2870345c448d6e48462708、登録 e98a33a72ee3318114cdc694b15c578b6bc4ead2。

次: 承認待ち制御からrequestLocalCapture/takeLocalPhysicalとConfigPhysicalControllerを接続し、切断・モード変更・FIDO要求で保留を取り消す。実Managerモード選択・保護設定・通知・具体キー選択との接続、承認済み保存予約の一時的な走査証拠待ちと失効の区別、実外側保存タスクは未完了。通常版/GP8実験版・製品Flash書込みの既定は変更しない。

### 承認待ちのライフサイクル（2026-12-03）

ConfigApprovalFlowを追加。ConfigPhysicalControllerとApprovedStagedSaveを内部所有し、MasterのrequestLocalCapture/takeLocalPhysicalインターフェースに接続する。信頼済み本体制御による初回承認待ち開始（暫定30秒、1〜30秒）、初回の物理操作後の通常入力復帰、設定変更セッション中の保存要求に対する追加承認待ち、承認後の捕捉停止、保存実行・結果管理を分離する。保存予約中・コミット不確定時はmayEditを拒否する。既存一括RAM編集の継続は許可するが並行保存を拒否。mayEditは権限判定のみであり入力停止・通信完了・一括取引排他を代替しない。初回待機を直接ホスト要求から開始してはならず、通知・信頼済み開始経路は未接続。

beforeScanで古いサンプルを破棄し、afterScanでは当該走査時刻と一致し5ms以内の単回取得証拠だけを採用する。欠落・重複・鮮度失効時は未完成ジェスチャーだけをリセットする。切断・モード世代・適格性失効・期限・保存対象変更によって待機/予約と捕捉を解除する。捕捉済みキーの解放までの消費はLocalCaptureが引き続き管理する。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各2/2 PASS（新規test_config_approval_flow、既存approved_staged_save）。新規試験は実LocalCapture<22>/LocalPhysicalInput/Debounce、ConfigPhysicalController/ApprovedStagedSave、4アクションの実KeymapStore/StorageJournalと模擬Master/Flashを使用。初回待機前の通常キー、押下中の待機開始、新規操作後の通常復帰、一括取引との排他、追加承認・消去後待機・旧設定復元・保存完了、切断/モード/競合/期限/設定差替え、走査遅延と欠落・重複を検証した。既存220アクション保存試験も再実行。変更3ソースのblob SHA一致。新規CTest登録済み。実Masterによる今回のFlowの試験、全体CMake/CTest、ARM、実機未実施。

実装 e01ce580bb2acc0a7a9f3308240ac66d7daba9bb / 941caaf0b73d495848ff712962de2631bd0543af、試験 83ca609c3bc83008f6af420dd68c73925e761c9c、登録 2b0680812a5bfc1f66a6681fc86a40fbf7d52e2f。

残り: master.cppへの接続、信頼済み初回待機開始/通知、実Managerモード・FIDO競合の証拠、保存要求とUSB完了証拠/Ready分類/IRQガードの統合。通常版・GP8実験版・Flash書込みの有効化は変更しない。

## 現在の範囲（棚卸し）

0051/0075は完了済み。SS44は `keyboards/ss44/` のサンプルとして管理する。本チケットは製品向け物理許可・Master/USB接続の主担当、共通Flash保存・外側タスクは [0015](0015-keymap-journal.md) と連携する。0058/0063は決定済み。実機試験は0065/0067/0068/0069へ分離し、実装・ローカル検証・必要ARM生成が残るため作業中を維持する。


### 実Masterへの承認RAM試験経路（2026-12-03）

コミット [7950e10](https://github.com/hatolife/keycore/commit/7950e10fc1327c1e894419912b7d5916c6ad2f79) で master.cpp の走査前後・実設定HID・USB世代管理にConfigApprovalFlowを接続するホスト専用SS44_APPROVAL_HOST_PREVIEWを追加した。信頼済み開始の模擬入口だけで承認待ちを開始し、設定HIDからは直接開始しない。固定Basic世代、試験キー0/1・100ms長押しは試験専用であり、製品既定値ではない。保存実行ポートを持たず、通常版・GP8実験版・ARM構成を変更しない。

ss44_approval_master CTestを登録し、実MatrixGpio/Master/ConfigApprovalFlow/TransactionFeatureとUSB SET完了フックを使う模擬試験を追加。通常キー出力、待機開始前からの押下拒否、捕捉中のHID出力抑止、新規物理承認後のRAM編集、USB完了証拠欠落・認証競合・USB世代変更・走査途絶の拒否、右側入力停止との分離を検査する。**今回の新規試験は未実行**。GitHub連携で取得・更新したが、ローカルに完全なソースツリーを展開できていない。Actionsに試験を移していない。

次: 新規CTestをローカルGCC/Clangで実行し、不具合を修正する。信頼済み製品開始経路・通知・Managerモード/保護設定・追加保存要求・USB完了証拠・Ready分類・IRQガード/外側Flashタスクを接続し、ARM生成と回帰を実施する。実機は0065/0067/0068/0069へ分離済み。

### 明示Basic承認保存版の実ファームウェア接続（2026-12-03）

試験以外の実装を先行する指示に従い、次をmainへ反映した。

- [e29af9a](https://github.com/hatolife/keycore/commit/e29af9a1c5262f801a9db17e20b7a165ed4b0d2d): SS44専用ApprovalFeatureで通常/保存/承認状態HIDを多重化し、共通SaveTransferGateと承認フローを接続。
- [6def0dc](https://github.com/hatolife/keycore/commit/6def0dc126127e1fddbb2b48c0520471c1337878)、[833d38e](https://github.com/hatolife/keycore/commit/833d38eecf75344765c67a8f40bfc210aaa86bfe): 実Masterのローカル走査・ManagerAccess Basic選択・予約済みFlash保存ポート・外側タスク・IRQ内最終ガードを接続。
- [c15b640](https://github.com/hatolife/keycore/commit/c15b640ee1c615b412e78f37d29d581a614d1414): 明示ビルド構成と出力区別を追加。既定通常版・GP8実験版は維持。
- [1ac9c78](https://github.com/hatolife/keycore/commit/1ac9c789644de6324dd0b09902438435db7d287c)、[e6a0b98](https://github.com/hatolife/keycore/commit/e6a0b98a283830897881a6c24e62d9571812f35d)、[31982fd](https://github.com/hatolife/keycore/commit/31982fd5678abd7cf89a280bd9ad302c975b1e50): 読取り権限・期限・解放過程・単調予約番号・明示ロック・初回要求の承認維持を統合。
- [b3b06b0](https://github.com/hatolife/keycore/commit/b3b06b07e571cfae47c79011fddc1d5c4da64766)、[497a6767](https://github.com/hatolife/keycore/commit/497a67670e6201634c9acb51d79b64cd0f688324): オンラインConfiguratorに状態照会・残り時間・明示ロックを接続。

暫定既定値は左親指行両端ID18/21、3秒同時長押し、同時押し窓150ms、編集5分、保存30秒。初回Basic選択操作は通常入力としても出力され得る。捕捉は信頼済み開始後の新規承認操作だけに限定する。FIDOのbusy/保留と共有排他を検査する。通知はGUI照会でありLED通知は未接続。既存8KiB KCKM構成のみを対象とし、Tap Dance割当が存在する場合は保存拒否。Tap Dance RAM取引と保存は排他する。

非試験の残り: 0025のSecure実認証・保護設定・入力源/許可方式選択との統合、0007の製品物理認証承認との最終連携、0017/0082の統合保存形式・容量確定（0084は判断待ち）、選択可能な本体通知。これらを未実装のまま許可することはしない。0019は作業中のまま。

今回追加経路についてホスト試験・ARMビルド・UF2生成・実機試験は一切実行していない。コンパイル成功や安全性の検証完了は主張しない。試験は既存のローカル方針に従う。実機は0065/0067/0068/0069。

追加修正 [3e856d8](https://github.com/hatolife/keycore/commit/3e856d8ae65fede1393ec447d99d55cdc5b53a99): HID SET/GET境界でもBasicの期限・競合による失効を反映し、不正な要求でフローをリセットした場合はRestrictedへ戻す。未検証。

### 本体通知とボード別承認定義（2026-12-03）

- [c2ea92e](https://github.com/hatolife/keycore/commit/c2ea92e)、[e1c24c0](https://github.com/hatolife/keycore/commit/e1c24c0): 共通ConfigNoticeを追加し、固定版上流LEDタスクにSS44通知を接続。既存GP16 WS2812に限定し、FIDO/USB/上流明示点滅を優先。RGB/単色表示/なしをビルド時選択可能。単色は同じWS2812の白色を使用する。通知は参照専用で権限・予約状態を書き換えない。LED互換性がなければ既存表示処理に譲る。追加GPIO/PIOは使用しない。
- [40a9608](https://github.com/hatolife/keycore/commit/40a9608): Basic開始と設定承認のキー・ジェスチャー・期限をボード定義へ分離。既定値は維持。単一長押し・複数同時押し・複数同時長押しを編集/保存承認で選択可能。static_assertで物理キー範囲・期限・ジェスチャーを検査する。Basic開始は意図的な複数キー長押しに限定。op19で操作定義を読取り可能とする。ホスト試験構成では通知を既定OFFとして従来の依存を維持。
- [0a2fa8d](https://github.com/hatolife/keycore/commit/0a2fa8d): GUIの固定操作説明を本体の実際の操作定義の表示へ変更。

今回の非試験残り: Secure認証・保護設定のManager経由変更・押下中/操作単位/時間制限の切替と入力源切替（0025連携）、FIDO物理承認との製品統合（0007）、Tap Danceを含む新しい設定保存（0017/0082、容量判断0084）、通知の保護設定による動的選択と物理単色LEDドライバー。RGB既存ハードウェアへの通知接続とビルド時選択は実装済み。上流との競合や遅延、実表示、ビルドは未検証。試験・ARM生成・実機書込みは実行していない。mainの同時更新は変更パス非重複を確認して再適用し、強制更新していない。

### 保護通知設定と責任範囲の分離（2026-12-03）

[bca8a0e](https://github.com/hatolife/keycore/commit/bca8a0e) でConfigNoticePolicy（通知方式・輝度・状態別色・点滅周期倍率）とSS44のRAM設定オブジェクトを追加。ManagerConfigNoticeは共有ManagerWriteCoordinatorのProtectedSetting予約・Secure所有者の対象別再認証・明示確認・入力停止・排他を要求する。旧HID/Basicへの変更入口は作らない。LED表示はRAM設定を参照する。実TLSディスパッチャー・GUI・保護設定永続化は未接続であり、現SS44のBasic実験版では変更できない。既定値は維持。未ビルド・未試験。

単色専用GPIOの汎用ドライバーは [0085](0085-mono-led-notification.md) に分離し、SS44初期版の完了条件から除外する。SS44の既存WS2812によるRGB/白色/なしは引き続き対象。

現在の非試験完了条件（過去の作業記録より優先）:
- [x] SS44の既定Basic承認、RAM設定、USB証拠付き分割KCKM保存、ボード別ジェスチャー、既存WS2812通知の接続コード。
- [x] 通知の動的RAM設定の参照・保護設定サービスとの内部接続口。
- [ ] 0025のSecure本人認証・保護設定の実通信/永続化とSS44の接続。押下中・操作単位・時間制限、GPIO/BOOTSEL選択、RAM/Flash承認の切替を統合する。共通機能の実装は0025を主担当とし、SS44のボード固有入力と安全条件の接続は0019。
- [ ] 0007のFIDO物理承認の実入力・排他へのSS44接続。共通認証器側は0007。
- [ ] 0017/0082/0015の製品統合保存形式（Tap Dance・履歴・プロファイル）へのSS44保存/復元接続。容量決定は0084。
- [ ] 0019最新変更のホスト/ARM/回帰検証（今回は実行しない）。実機は0065/0067/0068/0069。

他チケットの共通機能はここで重複実装しないが、実接続前に完了扱いにはしない。

### 0020からの引継ぎ（2026-12-03）

承認保存版ARM生成 [47061771562](https://github.com/hatolife/keycore/actions/runs/47061771562) の専用UF2生成ステップが失敗。0015と連携して原因調査・修正・再生成を行う。op19のボード別物理操作定義表示を含む最新online.html（blob fb797635c4ea7f5f3bd32534a3fdc677524ec25b）の新規機能に対するホストGUI回帰も0019の追加実装の検証対象とする。0020の既存GUI 22/22 PASSはこの追加変更以前の結果であり、最新op19の検証成功を意味しない。製品固有統合および実機0069は未完了。

### SS44のFIDOローカル物理承認接続（2026-12-03）

- [477e5c7](https://github.com/hatolife/keycore/commit/477e5c7)、[f136710](https://github.com/hatolife/keycore/commit/f136710): `KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1` の明示構成で、実Masterの左側ローカル物理走査を0007の共通PresenceBoardへ接続した。既定候補は左物理ID20の1秒長押しと解放、通常入力抑止あり。ボード定義で任意/指定/長押し/同時押し、通常入力許可/抑止を選べる。通常版はBOOTSELを維持し、未設定・異常時に自動承認やBOOTSELへ暗黙移行しない。
- 新規FIDO待機の開始後に既存設定の保留予約・許可・捕捉を失効させ、認証待機中は設定用走査フローと捕捉を同時実行しない。Flash実行中のFIDOローカル承認は拒否。既存HIDガードと上流のbusy/承認待機を維持する。抑止構成では開始時にローカルキー押下中なら要求を拒否し、新しい要求を必要とする。走査途絶、USB世代変更、捕捉不成立も拒否。実行時入力源は左側の生入力とデバウンス状態だけ。捕捉済み解放を通常入力へ漏らさない。
- 明示版は通常読取り専用構成または明示承認保存構成と併用可能。GP8実験版・ROSC評価版との併用を禁止する。設定側の承認キーとの重複は指定系ジェスチャーでコンパイル時拒否（任意キー方式は実行時排他を使用）。
- 成立時だけ通常入力を抑止する方式、Managerの保護設定からの変更、汎用Pico側接続、認証通知の拡張は0007/0025を主担当とする。SS44との実統合は引き続き必要。現時点は局所実装であり、準拠性・安全性・ビルド成功を保証しない。

今回の試験・ARM生成は未実行。最新0019の残りは0025の保護設定/許可方式/本人認証接続、0007の残機能との最終統合、0015/0017/0082/0084の製品保存形式/容量接続、全体回帰。0085は将来拡張。

### FIDO成立時の入力抑止と認証承認通知（2026-12-03）

- [055a403](https://github.com/hatolife/keycore/commit/055a403): SS44のFidoInputPolicyをForward/Suppress/SuppressOnSuccessに分離し、既定Suppressを維持。条件付き抑止は長押しまたは最大2キー同時押しの明示構成のみ。候補イベントを最大4件保留し、論理処理が空いている時だけ開始する。成立時は消費、短押し・他入力・安全な取消時は元時刻順で通常入力へ復帰し、同要求を再利用しない。保留中は論理エンジンの時刻更新を停止する。他のキーを保留しない。入力再生の遅延を伴い、Mod Tap/Tap Danceを含む整合性は未検証。
- [ab633f7](https://github.com/hatolife/keycore/commit/ab633f7)、[263baaf](https://github.com/hatolife/keycore/commit/263baaf): 走査途絶・USB世代失効・古い走査証拠で保留入力を破棄し、押下済みの解放を漏らさない。共通ブリッジに物理承認待機/成立/取消/期限切れ/失敗の通知参照を追加。SS44明示版のGP16 WS2812でRGB/白色/追加通知なしを選択する。上流の明示点滅・USB状態・処理中表示を優先し、結果表示は最大1500ms。緑は物理承認成立のみで認証全体の成功やUVを表さない。ローカル承認中のBOOTSEL読取りを除去し、通常構成は従来の経路を維持する。RP2040-Zero以外の明示版を拒否する。
- 0084は48KiB採用決定済み（完了）。0082の新形式・0015/0017との製品保存/復元接続が残る。
- 0019の残りは0025の実Secure・保護設定・物理許可方式/入力源の接続、0007の共通製品統合（Managerによる変更を含む）、新保存形式の統合、ホスト/ARM/全体回帰。今回追加したコードのビルド・試験は未実施であり、製品安全性や規格適合を保証しない。0085は将来拡張。

## 48KiB統合保存と保護設定接続（2026-12-03）

- [c0abf00](https://github.com/hatolife/keycore/commit/c0abf00)、[4246bed](https://github.com/hatolife/keycore/commit/4246bed): 明示48KiB構成でKCHI（KCKM＋KCTD）を保存対象に固定し、起動時の一体復元と旧KCKMからの移行を接続。新バンクA/B各20KiB、旧8KiBは読取り専用。新形式のコミット痕跡がある破損時に旧設定へ暗黙に戻さない。移行は追加物理承認付き明示保存時のみ。現用プロファイル変更前の確定画像を履歴へ追加し、満杯・保護・復帰必須時は無断削除せず拒否する。初期履歴3・プロファイル3、合計上限10。
- [3aae625](https://github.com/hatolife/keycore/commit/3aae625): 大容量画像の準備・コミット前全ページ比較を読取り専用段階に分離。消去/書込みは各段階で新しいUSB完了証拠・入力停止・期限・物理許可・共有Flash排他を要求し、最後のマーカー後も読戻す。最大85物理操作に準備1段階・コミット前比較20段階が加わる。30秒以内の実時間・RAM/スタックは未評価。
- [6df2ce2](https://github.com/hatolife/keycore/commit/6df2ce2)、[32e8d66](https://github.com/hatolife/keycore/commit/32e8d66): op20で確定済み履歴の状態・件数・上限・改訂・48KiB予約を照会（Basic読取り権限必須）。オンラインGUIのKCTD内容表示と保存直前比較、同一受付番号の明示連続照会（100ms間隔、最大35秒、停止可能）を追加。新規予約の自動再送なし。履歴一覧・名称・削除・容量変更・プロファイル選択/復元の製品操作は未接続。
- [749f41f](https://github.com/hatolife/keycore/commit/749f41f)、[0720f5f](https://github.com/hatolife/keycore/commit/0720f5f)、[e674aa2](https://github.com/hatolife/keycore/commit/e674aa2): 時間制限型ローカル設定承認のキー定義・初回待機/セッション/追加保存期限を検証し一体更新する内部RAMサービスを追加。ManagerConfigApprovalは同じManagerAccessを持つCoordinator、検証済みSecure接続、対象別所有者再認証、明示確認・入力停止を要求する。更新時に旧承認・予約・モード/認証世代を失効し、使用済み対象番号を再利用しない。指定型FIDO物理キーとの重複を拒否、任意キー方式は従来の実行時排他。旧HIDは診断のみ。SS44の現行ManagerAccessはBasic専用であり、このSecureサービスの実通信・共有Coordinator・保護ストアの接続は未完了。押下中/操作単位方式、専用GPIO/BOOTSEL入力源、RAM/Flash権限の選択は残る。

0015側の並行作業で共通HistoryRuntimeAdapterと専用UF2生成経路が追加されている。今回の変更についてホスト試験・ARM生成・実機試験は実施していない。個別の別チケット試験結果をこの差分の検証成功として扱わない。残りは0024/0025/0028/0031との製品Secure/保護設定・共通排他、0007との認証最終統合、0058の他許可方式と入力源、0034/0082の履歴管理操作/GUI、容量/時間/電源断を含む回帰・実機検証。状態は作業中。

追加: [36b09f1](https://github.com/hatolife/keycore/commit/36b09f1) で未確定/異常時の履歴件数・改訂の表示を停止し、確定診断に基づく最小必要容量をGUIに追加。固定予約48KiBと概算を区別する。別作業の [48KiB UF2生成run 47067962362](https://github.com/hatolife/keycore/actions/runs/47067962362) はhead 269310223d8dc425818a137afb232a20ae2ca4fcでsuccessを確認したが、後続の保護設定変更・GUI変更の検証ではない。今回の新規試験実行なし。

## 物理許可方式・履歴管理の明示版接続（2026-12-03）

- 8e0c578 / cf62535 / 03eab4a / 80b0715 / dd0bb2f / c9860ce / 9a75784: matrix・GP8・BOOTSELの3入力源と時間制限・押下中・操作単位の3方式を実Masterへ接続。押下中はGP8のみ、BOOTSELはFIDOローカル物理承認版のみ。BOOTSEL専用構成では上流従来buttonコールバックを停止する。操作単位方式は候補固定、予約後の別物理操作、一度限りのRAM確定と取消を実装し、従来の即時Set/commitを拒否する。
- 505b5b2 / 1d765c6 / e0f87dc / de61789: op21/22で確定履歴一覧・名前の改訂付き読取り、op23–26のRAM操作承認GUI、KCTD編集・差分確認・一括RAM適用と読戻しを接続。最大32割当/3回タップの既存上限を維持。
- 662e1c0 / 2320391 / 48fae78 / 228e5cd: 0015/0034/0082のHistoryApprovalStoreと省RAM編集サービスを既存の物理承認付き保存経路に接続。op27–29とop9新規フラグ2で全候補を固定、同一受付番号で物理承認後に外側タスクから準備・再確認・分割書込みを進める。通常保存への候補流用禁止。名前変更/保護/複製/切替/復元/削除/容量変更をGUIに接続し、削除は明示ID指定、未採用RAM変更は拒否。切替/復元後のRAM適用失敗は結果不明として保存停止。
- 既定の読取り専用版・通常のFIDO BOOTSEL版を変更しない。新しい明示構成のホスト/ARM/実機検証、処理時間/ピークRAM評価は今回実行していない。以前の0015の生成・通常保存試験を今回の変更の成功とは扱わない。

残り: 0024/0025の製品USBネットワーク・Secure実通信・共有Coordinator、0028/0031の本人認証・保護設定永続化（一般設定の物理承認無効化とRAM/Flash承認条件の選択を含む）、0007のFIDO保護設定からの動的変更と最終排他、0009/0017のVial移行、最新構成の統合検証。Basic明示版で先行実装しSecure未接続を迂回しない。状態は作業中。

## 物理許可・FIDO保護設定の追加接続（2026-12-03）

- 75652e3: SS44ホストのdefault_keymap.hppを使用する5ターゲットにmod_tap依存宣言を追加。0031のホストビルド中断原因に対応した。修正後のビルドは未実施。
- b6be308 / cd77bbf: 履歴編集候補の分割受信を管理モード世代・30秒期限・接続・入力停止へ拘束。無効要求や別操作で破棄する。追加承認待ちを含む保存/操作予約中は対象外ローカルキーの生押下でも失効させる。
- eb29219 / 3dee063 / b7e4e21: SS44ローカルFIDO構成の実Masterと物理承認ブリッジの方針を共通Coordinatorによる保護設定変更へ接続。任意/指定/長押し/同時押し、通常入力許可/抑止/成立時抑止、RGB/単色/追加通知なしを検証し、旧捕捉・設定許可・管理世代を失効させる。対象限定再認証と明示確認を必須とする。BOOTSELへの動的切替・自動承認は対象外、通常版は維持。
- 2cb9bf0 / 741c521: 物理設定許可の保護設定予約時および適用直前に、現在のFIDOキー割当と押下中方式の入力源適合性を再検査。既定のFIDOキーから変更した場合にも実際の割当で判定する。

今回の作業では試験・ARM生成・実機書込みを行っていない。Secure実通信・所有者認証・共有保護ストアが未接続で、現行Basic明示版から保護設定変更は利用できない。FIDOの設定変更はRAM内部サービスの段階であり、永続化・実通信の完了とはしない。0009によるKCHI一体移行の明示HID/GUI・HTTP共通APIは接続済み、一般タイミング設定移行・製品HTTP接続・統合検証は同チケットと連携する。引き続き0024/0025/0028/0031に依存する製品統合を残す。

## 2026-12-04 Manager Basic読取りページ接続試験

0024の共通設定サービスを実SS44 Master・履歴ストア・HTTP交換に結合したホスト試験を登録（5764ef1、ed1a37c）。GCC/Clang ASan/UBSan各PASS、模擬Flashとリンクを使用。KCHI現用RAM・確定履歴を読み分け、書込み/旧経路拒否、切断失効、追加Flash操作0回を確認。実ボードへのUSB/NCM・共有Coordinator接続、Secure認証・編集/保存操作、最新ARM・全体回帰・実機は未完。0024/0025と連携し作業中を維持。

## 条件付き認証入力の通信断時取消（2026-12-06）

- 遠隔入力の取消イベントで保留中のローカル認証候補を通常入力として再生する問題を局所再現した。通信断等では候補を破棄し、捕捉済み押下の実解放まで通常入力に戻さない。取消イベント自体は通常エンジンに伝播する。
- 正常な他キー入力での再生は維持する。追加取消を実解放と誤認しない。
- tests相当のSS44局所回帰を追加・CTest登録。取得したヘッダー2件のblob一致を確認した再構成で修正前の失敗、修正後のGCC/Clang C++14・NDEBUG・ASan/UBSan合格を確認。全体・ARM・実機検証は未実施。

## 2026-12-06 編集評価画面の実SS44 Master結合

8f2ca3a/627d2a5で実Master、HistoryRuntime、HistoryApprovalStore、HTTP交換/ルーターを模擬リンク・模擬Flashへ接続し、キーマップとTap DanceのRAM編集、物理承認前拒否、承認後適用/読戻し、古い基準拒否、取消、Flash操作増加0を検証。GCC C++14 -Wall -Wextra -WerrorおよびClang ASan/UBSanで成功。製品SS44のNCM・共有権限/Flash配線・実機は未完。

## 左右共通UF2

[0088](0088-ss44-unified-firmware.md) を初期実装の追加子チケットとする。既存SS44 Vial-QMKのMASTER_LEFT運用に合わせ、USB通信の有無で起動時に役割を選ぶ。左USB固定、片側USBのみ、実行中役割不変。従来の固定役割版は維持する。

初期統合版ARM生成 [run 47640856096](https://github.com/hatolife/KeyCore/actions/runs/47640856096) 成功。生成専用ブランチコミット `996e98e0c8bcecdce3ca49c3a28533dc12ac9f11`（mainの実装コミット `f5964de7137a6aad12a6e007d915af55b536580a`）。[artifact 15984265904](https://github.com/hatolife/KeyCore/actions/runs/47640856096/artifacts/15984265904)。取得ZIP SHA256 `ab5d822ff41cd6f5a5f20dc5d2cd31aee7374b4a672bf4203950accecbcbe734`、UF2 SHA256 `c9a7e3cdc4d86e552256d4ac820b00abe4be63a7201b59a7ccc9ad8629a317a7`。両者照合、48KiB予約領域検査2619ブロックPASS。Flash 670464/999424B、静的RAM 236996/270336B（未配置33340B）。実行時RAM余裕・実機USB検出・入力・認証・管理操作は未測定・未試験。

## 2026-12-08 完了範囲・残作業の整理

0006/0008/0015の共通基盤・通常保存実装の完了に伴い、次の未完了項目を製品統合側で追跡する。

- [ ] SS44の追加保護設定・共有Coordinator・物理設定許可/FIDO方針のSecure接続、全設定の製品保存とManager接続（0024/0025/0028/0031連携）。
- [ ] KCH/KCHI v2製品標準化・移行・履歴管理は0082を主担当とし、ボード配線の変更は0019が担当する。
- [ ] Pico/SS44の最終統合回帰0022、実機0065/0066/0067/0068/0069/0072/0073。

初期統合UF2は生成済み。残る製品追加統合を完了扱いしない。

## 2026-12-08 完了範囲・残作業の整理

0014の初期対応範囲の先行管理完了に伴い、本チケットの親を0089へ変更する。既存の未実装・未検証項目と進捗を維持し、初期構成に残る受入条件も引き続き追跡する。

## 2026-12-08 初期対応範囲完了・後続分離

SS44初期統合の左右共通UF2、Basic設定・RAM編集、Tap Dance、対応範囲のVial移行、認証複合構成は実装・ホスト・ARM確認済み。最終固定ソースの共通129/129、SS44標準30/30、run 47960861047で生成・UF2照合・予約領域2912ブロック検査PASS（詳細0022）。USBは左固定・片側のみの既存制約を維持する。実USB/入力/物理承認/Manager実機通信は0065/0066/0068/0069/0072で未完了。実ブラウザHTTP Origin試験は0022で追跡する。

追加Secure/保護設定/全設定保存、追加履歴・入力モジュールの製品配線、追加機能の最終統合を[0101](0101-ss44-expansion-integration.md)（M4）へ移管する。過去の未完了チェックを消去せず、未実装・未検証を合格と扱わない。
