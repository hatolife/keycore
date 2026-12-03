# 0020 オンライン設定ツール (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 作業中
進捗: Pico/SS44一括RAM設定ARM成功、保存GUI・SS44永続化残り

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
