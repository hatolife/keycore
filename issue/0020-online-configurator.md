# 0020 オンライン設定ツール (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 完了
進捗: 実験CLI/WebHID・安全停止・対象Pico ARM生成確認完了、製品統合/実機は関連チケット

- [x] Pythonの設定HIDクライアント、list/info/get/set/dump。
- [x] 要求ID・応答アドレス・長さ・ステータス・アクション検査、書き込み後の読み戻し。
- [x] モックによるunittest 2/2 PASS。拒否・異常応答・設定ファイルCRC・FIDOインターフェース除外を確認。
- [ ] HIDAPI実ライブラリとWindowsのFeature Report相互運用、バルク適用の原子性。
- [ ] 実機接続試験。

試作プロトコルv1はファームウェアからボードIDを返さないので、dumpのボードIDは利用者指定（未検証）。HIDAPIのPythonモジュールhidはローカル未導入。オンライン試験はモックのみ。失敗したSetの自動再送はしない。書き込みはRAMのみ。

- [x] WebHIDオンラインGUI (configurator/online.html)。設定用Usageを明示選択し、全設定読み出し、1キー変更、書き込み前の比較と後の読み戻し、KCKM保存、切断処理を追加。
- [x] Chromium/Playwrightのモック試験2/2 PASS。物理ゲート拒否、他クライアントによる設定変更、要求ID不一致、切断、CRCを検査。

実USB/WebHIDは未確認。比較と書き込みは原子的CASではないため他の設定クライアントとの同時使用は禁止。v1のBoard IDは手動指定。書き込み失敗時は再読込を要求する。SS44はまだ読み取り専用。

## Board ID

- [x] 設定プロトコルv1に読取専用op=4を追加。要求の4〜15バイトは0。応答8〜11バイトに32bit LEのボードID。未割当はUnsupported。従来のInfo/Get/Setは変更しない。
- [x] Pico試作に0x5049434fを割当。WebHIDは実IDを使用し、旧版がUnsupportedを返す場合のみ手動指定。書き込み前もID一致を確認する。
- [x] GCC/Clang C++14 ASan/UBSan新規試験各1/1、Chromium GUI 3/3 PASS。SS44への割当、CLI更新、ARM/実USBは別途。

- [x] CLIのBoard ID自動取得、旧版への明示ID指定、指定と実IDの不一致拒否。新規Python試験2/2 PASS。

## 後続の統合管理ツール

- [ ] [0024 KeyCoreのローカル統合管理ツール](0024-local-management.md) — 名称・所有者限定のアクセス制御、パスキー一覧/削除、コメント等。今回は起票のみ。既存オンライン試作の残作業とは区別して追跡する。

## 一括適用共通処理

- [x] KCKMを全量ステージングし、権限、接続世代、期限、入力停止、Board ID、CRC、全キー値、開始時からの設定競合を検査してからRAMへ一括適用するKeymapTransactionを実装。
- [x] GCC/Clang C++14 ASan/UBSan新規試験各1/1 PASS。受信途中の終了、重複/過大チャンク、権限失効、接続変更、入力再開、期限の周回、破損、競合時に旧設定を維持することを確認。
- [ ] 既存HIDへの接続、セッション世代/物理許可の実装、GUI/CLI接続、永続化と実機確認。

単一実行文脈で使用する。接続世代や権限は信頼できるボード側から渡し、ホスト指定値で代用しない。現在は共通処理のみで、USBコマンドの追加は行っていない。

## 一括適用HIDプロトコルの試作

- [x] TransactionFeatureで16バイト設定HIDを拡張。op5: 4〜7=Board ID、8〜11=画像長。op6: 4〜7=オフセット、8〜15=データ最大8バイト、末尾不足分は0。op7: commit、op8: abort（4〜15は0）。整数はLE。応答は通常の版/op/要求ID/status、残り0。追加status 6=期限切れ、7=競合、8=未開始。従来op1〜4を維持する。
- [x] 未回収応答のある一括要求、重複データ、不正パディング、途中commit、切断/許可失効、セッション違い、並行単一キーSetの拒否。GCC/Clang C++14 ASan/UBSan新規試験各1/1 PASS。
- [ ] Picoタスク/USBへの実接続、USB接続世代と許可失効の確実な検出、GUI/CLI接続。現在の製品はこのプロトコルをまだ公開しない。

この方式は単一ホストクライアントが前提であり、USB接続世代はPC上の個々のプロセスの識別子ではない。所有者確認・他プロセス対策は0025で設計する。

- [x] CLI apply: KCKMヘッダー・全アクション・CRC・実Board ID・構成・物理許可を事前検査。8バイト単位の全量転送と一括commit、全キー読み戻し。commit応答が不明なときは再送せず状態確認を要求する。旧版への個別Setフォールバックなし。
- [x] Pythonモック3/3 PASS、Board ID既存2/2 PASS。現行ファームウェアはまだop5–8未公開のため実機では利用不可。

- [x] SS44へのBoard ID接続とARM生成成功 (0019, run 46959016966)。USB実機相互運用は未試験。一括適用のop5〜8はこの生成版には未接続。

## GUI一括適用

- [x] KCKMファイルのサイズ・CRC・機種ID・全アクション検査、変更件数の事前表示、明示操作でのop5〜7一括適用、全キー読み戻し。
- [x] Chromium/Playwright 6/6 PASS（既存3件、新規3件）。機種違い、未対応版、途中拒否、commit応答消失を確認。個別Setへの自動フォールバックとcommit自動再送はしない。
- [ ] Picoの実タスク接続・実USB検証。現時点ではRAMへの一括適用のGUI試作。所有者確認や永続化は別作業。

## Pico統合

- [x] Pico 1試作の設定HIDにTransactionFeatureを接続。接続世代、GP5許可、入力停止、認証busy、30秒の期限をタスクおよびHID要求時に検査する。
- [x] GCC/Clang C++14 ASan/UBSanのcomposite試験各1/1 PASS。既存単一キー変更、許可解除・認証busy・切断での一括適用中断、再接続時の新規許可要求、適用後の実キー出力をモックで確認。
- [ ] ARM再生成、実USB、USB reset/mount通知による世代管理の強化。現状はmounted/suspendedの観測に依存し、観測間の瞬間的な再接続や別プロセスを識別する保証はない。SS44は読み取り専用を維持。Flash書込み未接続。

## USB接続世代の強化

固定SDK TinyUSB 86ad6e56c1700e85f1c5678607a762cfe3aa2f47 のevent hookとmount/unmount/suspend/resumeを利用。IRQ内ではcore 0の世代番号だけ更新し、タスクと設定HIDコールバックで状態を失効させる。mountedがtrueのままのバスリセット・構成再選択・suspend/resumeも検出する。GCC/Clang C++14 ASan/UBSanのPico統合モック各1/1 PASS。SOFでは失効しないことも確認。IRQ発生とRAM変更の全ての競合を原子的に排除する保証やホストプロセスの識別ではない。SS44読取専用側の接続と実ARM/実USBは未検証。Flash保存は未接続。

Pico一括適用を含むARM生成はrun 46963893106で成功。後続USB世代管理を含む最新コードのARM生成は未実施。

利用者向けの最大5世代程度のキーボード設定履歴、試験適用と復元は [0034](0034-keymap-history.md) で追跡する。既存の原子的RAM一括適用を利用し、試験適用と永続化を区別する。

0038: PC側保存要求・結果照会の共通クライアントを追加し、模擬通信5/5 PASS。GUI/CLIと実Flashは未接続。未対応版へ自動フォールバックしない。

生成要求: artifact-build `7b65ed88113e8d610c238593ce9dee6b50350f12`（KeyCore `fbc19a4367f0ccc152f53c93a6c63237cdfcfea7`）。Pico 5構成とSS44 3構成のUF2/ELFサイズ出力を要求。Actionsは生成専用。要求push時点の生成結果は未確認。物理Flash保存は未接続のまま。

最新USB世代管理を含むPico/SS44のARM生成は46974551204/46974551169で成功。実USB・実機は未試験。

## 実機検証の分離（2026-12-03）

実機での合否確認は [0069](0069-configuration-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。SS44一括適用は0019、保存GUI・排他的Manager接続は0015/0024と連携する。

## SS44一括RAM設定接続（2026-12-03）

0051完了後、実験RAM版にPico共通のKeymapTransaction/TransactionFeatureを接続。全220アクション896 bytesのKCKMを使用し、正常commit、CRC不一致、Board ID違い、SET完了証拠なし、物理許可・右側生入力解放証拠・USB世代失効、並行Setを模擬検証した。通常/GCC ASan・UBSan/Clang ASan・UBSanでSS44 CTest各9/9成功。通常版は読み取り専用。Flash未接続、ARM再生成・実機時の割込み停止時間評価は残り。

## ARM生成・GUI共通処理（2026-12-03）

SS44一括RAM版 [47014270937](https://github.com/hatolife/keycore/actions/runs/47014270937)、起動時復元版 [47014980012](https://github.com/hatolife/keycore/actions/runs/47014980012) ともに生成成功。設定GUIのKCKM Codec共通化・オンラインGUI6/6 PASS。Flash書込みと保存GUIは残る。

## 0010の完了と製品構成への引継ぎ（2026-12-03）

既存WebHID GUIの基本操作・一括RAM適用は試験済み。0010で実験保存版PicoのSET_REPORT実転送完了証拠の接続・ホスト試験・ARM生成を完了とする。旧通常integrated版は従来通信経路を維持しており、同証拠の検査を行わない。製品として書込みを許可する全構成は、実転送完了と本体側の許可・入力停止・USB世代の検査を通ることを要求する。旧通常版を製品用の安全な書込み経路とみなさない。

- [ ] 製品用の設定HID経路を確定し、書込み可能な各構成でSET完了証拠を強制する。未対応構成は読取り専用または明示的な試験専用とし、短い受信・異常転送・証拠欠落・重複・USB世代変更の拒否を回帰試験する。
- [ ] 保存GUI・排他的Manager接続は0015/0024/0025と連携し、最新の全構成生成・回帰は0022、実USBは0069で確認する。

## 明示保存GUI（2026-12-03）

既存op9/10に実験用WebHID保存GUIを接続。実Board ID・全KCKM・許可・入力停止を保存要求前に再検査し、明示確認後に単調増加受付番号で予約を一度だけ送る。保存予約と結果照会を別操作とし、応答の版/op/sequence/長さ/Board ID/受付番号/予約バイト/状態を検査する。通信上の成功だけで保存成功と判定しない。初回の保存済み応答、応答消失、不正応答、切断、StorageError/CommitUncertain/Idleは結果不明として扱い、同じページ内では再接続後も新規保存・単一Set・一括適用を禁止する。保存待ちも追加書込みを禁止する。照会は正常受付後に同一Client・受付番号で利用者が明示実行する。自動再送・自動照会・旧版へのフォールバックは行わない。保存済み/変更なし応答は再起動後の復元の証明ではない。

ローカル実HTML Chromium/Playwright、模擬WebHID 12/12 PASS（既存7、新規5）。予約成功・保留照会・保存済み・受付番号増加・事前設定競合・未対応版・旧Board IDなし・要求応答消失・再接続後の書込み禁止・照会受付番号不一致・切断を検証。試験済みHTMLとPython試験のGit blob SHA一致（31f1819167a326d37b08efd8dcc9504ece32af91 / 1e6f9c90aaa749b6c2119722c57d6ad31aa15466）。コミット c637278700da4af7aa60dd62b0876115dc694d66。

単一ページ内のみの排他であり、別タブ/プロセス、ページ再読込み、USB世代変更をまたぐ受付番号の保証、保存前比較と予約の原子的CASは提供しない。結果不明時は実機の保存状態を別途確認する。通信Promise自体のタイムアウト・取消は未実装。製品Manager側の所有権・排他・物理承認/通知・保存状態復旧、SS44実Flash接続、全体回帰、ARM/実USB/実機は残る。通常ファームウェアの書込み権限は変更しない。状態は作業中を維持する。

## WebHID転送時間切れ時の安全停止（2026-12-03）

送信・受信それぞれに暫定5秒のホスト側タイムアウトを追加。WebHIDの進行中Promiseを取消できる保証がないため、時間切れ時はそのページの全設定HID通信を不可逆に停止し、表示中の設定を破棄する。送信が遅れて完了してもGETを続行せず、受信が遅れて完了しても結果を採用しない。時間切れ後の一括適用Abort・保存再送・照会・再読込み・再接続・明示closeは行わない。保存保留中なら結果不明を維持し、切断イベントでも通信停止を解除しない。通常の通信エラー処理は変更しない。時間切れは実機側操作の取消やFlash未変更を保証しない。

実HTMLのローカルChromium/Playwright模擬WebHID 16/16 PASS（既存12、新規4、14.561秒）。保存SET/GET・照会GET・一括チャンクGETの時間切れ、遅延完了後の追加通信禁止、切断後の停止維持を仮想時計で検証。HTML/試験blob SHA一致（c9d8881c1563b5473c12b343bb5c9c1dc5daeba3 / e7e0340617a38c18a5e3346e27999acee698c01f）。コミット af17717ce7812bd11d5380161aa6a72e74abbec5。5秒は暫定値で実機応答時間は未評価。ブラウザのバックグラウンドタイマー遅延、open/close・利用者のデバイス選択の待機、ページをまたぐ排他/保存結果復旧は別課題。全体回帰・実USB・実機は未実施。状態は作業中を維持する。

## 0020完了に向けた設定HIDの安全化（2026-12-03）

- [x] WebHIDのopen/closeを含む5秒の期限判定、接続途中の切断、遅延タイマーによる期限超過完了の拒否。通常の端末選択待ちは対象外。コミット 9980613c9fb32b4457e1e895b26d457f312f183b。
- [x] 通常Pico integrated（SET_REPORT実転送完了証拠を検査しない構成）を読取専用に変更。物理スイッチを押しても単一Set・一括開始を許可しない。通常キー入力とInfo/Get/Board IDは維持。書込みは明示KEYCORE_USB_SAVE_PREVIEW構成でのみ許可。コミット ffc3f9a48f945ec74e604ad99ce03548182f1580。
- [x] 保護付きPicoで単一Set・全6アクションの一括変更・証拠なし再送、短い転送、ACK欠落、別インターフェース、重複コールバック、USB世代変更時の中断を実ソースのホスト試験で検証。コミット 6f6f5df401d4aed16826f47c751f1f48f85989a5。
- [x] 保存番号衝突対策をファームウェア側の新規予約専用フラグ（op9のbyte12–15=LE32の1）に変更。従来の0は互換維持。旧番号以下はstatus2・応答ペイロード0で拒否し、Pending応答/保存実行証拠を発行しない。op10事前照会案は分割保存を進める可能性があるため撤回。新GUIは1のみ使用し、非対応旧ファームウェアや番号衝突を検出した場合は書込みを停止し、旧方式へのフォールバックや自動再送を行わない。コミット 7acdf057c7ebaf57875ecaa8685d5bd894979a68、d52351c5bf8c9d69d4ea5eb5f43841caf2123b10。
- [x] ローカルChromium/Playwright 22/22 PASS（並行追加の承認状態・明示ロックUIを保持した最終HTML、19.417秒）。通常Pico統合・保護付きPico保存/一括変更・共通SaveFeatureはGCC/Clang C++14 ASan/UBSan各PASS。SS44 ApprovalFeatureは実ヘッダーと実USB完了追跡、模擬Flowの局所試験でGCC/Clang各PASS（実Master/実Flash接続の全試験ではない）。試験済み更新ファイルはblob SHAを照合した。Actionsは生成のみ使用。
- [x] 読取専用化後のPico通常版・保護付き書込み版のARM生成成功（47058926619 / 47058926587）。新規予約専用フラグを含む再生成はartifact-build 694a06b674b24c2d3b056535496ae6884c844013（main d52351c5bf8c9d69d4ea5eb5f43841caf2123b10）、run 47060154575 / 47060154510、要求時点で未完了。
- [ ] 最新生成結果の確認、SS44承認保存の実Master/ARM回帰（0015/0019）、製品の排他的Manager接続・認証/保護設定・保存結果復旧（0024/0025）、全構成最終回帰（0022）。実機検証は0069、永続化は0067。

本GUIは明示的な試験用単一クライアント。受付番号の衝突対策は同一装置側の保存予約に対するもので、ページをまたぐ排他・設定CAS・物理承認を代替しない。CLIの保存部品を自動実行する実Flash書込みCLIは、排他的接続世代を実証できるまで公開しない。実USB/HIDAPI/Windows互換、物理キー、電源断・再起動は未検証。現時点では製品統合および最新生成が残るため作業中を維持する。

## 0020固有範囲の完了（2026-12-03）

- [x] 対象Pico最新生成の確認。artifact-build 694a06b674b24c2d3b056535496ae6884c844013、main d52351c5bf8c9d69d4ea5eb5f43841caf2123b10 を対象とした通常版 [47060154575](https://github.com/hatolife/keycore/actions/runs/47060154575) と保護付き書込み版 [47060154510](https://github.com/hatolife/keycore/actions/runs/47060154510) はいずれもcompleted/success。Actionsは生成専用。これらは現在の全機能入りmainの再生成ではない。
- [x] CLIの通信結果不明後の追加要求を停止。正常なDeviceStatusErrorと送受信異常・不正応答を分離し、未知status、予約バイト異常、要求ID不一致を拒否。同じClientで通常/一括要求を再実行しない。一括チャンクの明示拒否時だけAbortを一度試み、結果不明時はAbort/commit/再送を行わない。単一Setの応答消失・エコー不一致・読戻し不一致、bulk commit/読戻し異常では結果不明を通知して停止する。同期HIDAPI呼出し自体のタイムアウト/取消を実装したものではなく、Clientインスタンスをまたぐ保証もない。別モジュールSaveClientの直接通信経路は変更せず、実Flash書込みCLIは非公開のまま。
- [x] ローカル Python unittest 10/10 PASS（test_config_client 3、test_bulk_client 5、test_board_id_client 2）。開始/チャンク/commitの応答消失、要求ID/予約バイト/未知statusの改変、Setエコー/読戻し不一致、停止後の追加通信なし、正常な拒否からのAbort、従来の正常系・Board ID互換を確認。実行した4ファイルのGit blob SHA一致: 1dff02a916e427a91242ad67adad64473c5678d4 / 1ab7293edaa874e5e0955adf436a685fea2b6d76 / 87b1536512aeca33b85414568f790b9627ac6a79 / bd220bffc578fb9ba901eec87232ef5c41602931。実装 8f0002af9ea0949c706270f88791d8e325aa5534、試験 87f2b81af5c013e38deaa8539b32222ee37ae5a2 / b8ab0254b27ecc62affe3ea93303cc10ff3a3191、利用手順 52b40d80f96cb07196bf330adfc715341341fc81。今回のGUI全体再実行、HIDAPI実装・Windows・実USB、関連SaveClient統合試験・全体回帰は未実施。

現行のオンライン設定試作（単一クライアントの読取・RAM単一/一括編集・明示保存GUI・異常時停止）を0020の完了範囲とする。本体提供型製品Manager、SS44固有の追加機能、最終回帰・実機検証を重複した完了条件としない。過去の未チェック項目は以下の担当で引き続き追跡し、実装済み・検証済みという意味でチェックしない。

| 残作業 | 担当 |
| --- | --- |
| SS44承認保存版実Master/Flash・最新ARM生成、op19ボード別物理操作定義GUIの検証 | [0015](0015-keymap-journal.md) / [0019](0019-ss44-consumer.md) |
| 本体提供型Manager設定GUI、保存結果復旧、実Flash保存CLI公開の判断 | [0024](0024-local-management.md) |
| 排他的接続世代、ページ/プロセス間排他、CAS、物理承認、全書込み経路の権限/SET完了証拠統合 | [0025](0025-manager-access.md) / 0019 |
| 最終全構成回帰・最新ARM生成 | [0022](0022-pre-hardware-validation.md) |
| 実Flash/電源断・再起動 | [0067](0067-flash-hardware.md) |
| 実USB/HIDAPI/Windows互換、時間切れ、物理設定許可・書込み禁止構成 | [0069](0069-configuration-hardware.md) |

SS44承認保存版 [47061771562](https://github.com/hatolife/keycore/actions/runs/47061771562) はcompleted/failure（Generate SS44 approved save master UF2）。原因調査・修正・再生成は0015/0019へ記録済み。0019のop19追加後の最新GUIを今回再検証したわけではない。0020の22/22は過去の試験済み版の結果。製品設定書込みの既定・権限・Flash配置は変更せず、実験GUI/CLIを製品Managerとして有効化しない。0020固有の実装と対象生成確認を完了とし、関連チケットは完了扱いにしない。
