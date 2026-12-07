# 0009 Vial設定移行ツール (D/E)

状態: 作業中
進捗: 対応キー/Tap Dance/入力拡張の限定KCHI v2変換CLI・実ブラウザ合格。一般設定・未対応割当・実ブラウザHTTP/実機残り。

- [x] 基本キー、JIS、修飾、MO、Mod-Tap、Layer-TapをKCKM v1に変換。
- [x] マウス・スクロールおよびQK_BOOTの除外は明示指定。その他の未対応キーは位置を示して変換を中止。
- [x] レイヤー間の物理キー位置一致、キーID順序表、重複・欠落の検査。
- [x] Python unittest 2/2 PASS。44キー×5層の現行設定をローカルで変換し、生成した896バイトをC++側のloadKeymapで受理。入力設定はリポジトリに含めない。
- [x] SS44実装のBoard ID・44キー・5層を確認し、CLI/ブラウザに寸法検査を追加。キーID順は利用者の順序表または行優先。実機一致は0065。
- [x] KCKM v1のオフラインブラウザ事前検査・明示出力。
- [x] 対応範囲のTap Dance製品設定形式への実変換、CLI/ブラウザ相互検証、実Masterの設定HID・物理承認・RAM一括適用・明示Flash保存のホスト検証。
- [x] Manager HTTP共通API・共有排他のホスト検証、SS44 48KiB版ARM生成と更新前検証。
- [ ] 一般Tap/Hold・デバウンス設定移行、製品HTTPディスパッチ/USB/TLS/GUI接続、全体回帰。

現在の既存キーマップはマウス/スクロール9箇所、QK_BOOT 1箇所を明示除外することで変換できる。設定値とレイアウトオプションは移行レポートへ記録するが反映はしない。Vialの操作感との完全一致は未検証。

## 実機検証の分離（2026-12-03）

実機での合否確認は [0065](0065-keyboard-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。実機の操作感比較と、実機不要の追加設定移行・GUI連携を区別する。

## 変換前の事前検査

- [x] `tools/import_vial.py --inspect` を追加。出力ファイルを指定せず、変換可否・未対応キーの座標と理由・明示除外・未対応追加機能・未移行設定をJSONで確認する。変換可能なら終了コード0、阻害項目があれば1。通常変換と検査処理を共通化し、GUIから利用できるinspect APIを追加。
- [x] Board ID 0・非整数・範囲外を拒否し、既存KCKMクライアントと整合させる。
- [x] LinuxローカルのPython試験5/5 PASS（既存2、新規3）。変換結果との一致、複数阻害項目、明示除外、書込みなし、CLI引数排他を検査。実装の取得時blob SHAはローカル再現値と不一致だったため、全144行の内容チェックサム一致を確認した上で変更した。全体回帰・GUI・実機は未実施。

例: `python3 tools/import_vial.py layout.vil --board-id 0x53533434 --inspect`。実際の機種IDを指定すること。利用者のVial設定や機密データは追加しない。Tap/Hold・デバウンス値の実際の移行とGUI接続は残る。

## Tap Dance事前検査（2026-12-03）

未移行のTap Dance設定をそのままレポートに保持し、TD(n)参照のレイヤー・行・列・スロット・定義有無を通知する。未対応参照はallow-advancedでも変換拒否。Python試験6/6 PASS。KCKM v1を変更せず、追加設定形式決定後に実変換を行う。

## 0060の確定方針（2026-12-03）

初期版はTap Danceの実変換・動的設定を含める。対応可能な設定を変換し、未対応項目・位置・理由・挙動差・明示除外を報告する。未対応参照の黙示削除・置換を禁止し、解決または明示確認なしに本体へ適用しない。原本または再移行用データをPC側の明示的なローカルファイルで保持し、未対応データを本体に保持することは要求しない。秘密を含み得るマクロ等はブラウザ永続キャッシュ・外部送信・共有設定への自動混入を禁止し、0056の非機密共有ポリシーを維持する。0077〜0081の後続機能は初期版対象外。後続実装後に再移行できることを検証する。

## オフラインブラウザ移行と原本保護（2026-12-03）

- `configurator/vial-import.html` を追加。ローカルのVial原本と任意のキーID順序表を選び、Board ID・未対応割当・明示除外・未移行設定を確認してKCKM v1を出力する。確認前の出力禁止、入力変更時の再検査、未対応TD参照拒否、レポートの明示保存を備える。外部通信・USB書込み・ブラウザ永続保存なし。共通KCKM Codecの同期対象に追加。
- SS44の実装上のBoard IDは0x53533434、44キー・5層（`keyboards/ss44/board.hpp`）。CLIとブラウザで寸法を検証し、CLIが原本・キーID順序表を上書きする出力指定を拒否する。
- JavaScript変換コアの合成データ7ケース、反映済みHTMLの模擬DOMイベント・Codec試験9ケース、SS44寸法2ケースがPASS。取得したCLI実装・試験・HTML・ブラウザ試験をローカルに再構成し、blob SHA一致を確認。Python CLI試験8/8 PASS、Chromium/Playwright 2/2 PASS（Python CLIとのレポート・バイナリ一致、出力前確認、原本保持、入力変更時失効、TD拒否）。試験環境ではfile://直接遷移が管理ポリシーで拒否されたため既存試験と同じset_content方式で実施。全体回帰・実機・file://直接遷移は未検証。
- 0017の動的製品設定形式は未確定。Tap Danceやタイミング設定の実変換を独自形式で済ませず、KCKM v1の未対応参照拒否を維持する。製品形式が確定したらCLI/ブラウザ両方の変換・挙動差報告・Manager連携を実装する。0065は実機検証のみ。

## SS44 KCHIへの限定Tap Dance移行（2026-12-03）

- 既存KCKM変換を再利用し、`tools/import_vial_history.py` でKCTD v1（最大32割当）とKCHI v1（1952バイト）を一体生成する。Vialの明示ダブルタップ・単押し・Hold・2回目Hold・個別判定時間を対応範囲とする。
- Vial上流の `quantum/vial.c` の動作を確認。暗黙の単押し2回出力は現在のKCTDで表現できないため拒否する。未定義・不正動作・容量超過も拒否し、未使用スロットは報告する。3回以上・割込み等の挙動差は確認を要求。原本と既存出力を上書きしない。
- ローカルPython単体試験3/3 PASS（取得した既存import_vial.pyのblob SHA一致、再構成した追加ファイルで実行）。C++実デコーダーとの突合、CLI追加試験、ブラウザ移行、一般タイミング設定、Manager接続、全体回帰は未完了。実機未実施。

### CLIと製品Codecの相互検証（2026-12-03）

- CLI事前検査・明示確認・原本/順序表/既存出力保護の試験を追加。Python出力を実際のC++ HistoryConfigurationImage<896,32>・loadKeymap・loadDanceImageで復号し、割当・判定時間と再エンコード一致・非ゼロパディング拒否を検証。
- 取得した実装と依存ヘッダー7件をローカルに再構成しblob SHA一致を確認。GCC/Clang C++14、-Wall -Wextra -Werror、ASan/UBSanの各構成でPython/CLI/実Codec試験5/5 PASS。CMakeターゲット・test-local.shへ追加。全体CMake/回帰・実機は未実行。
- 残り: ブラウザ移行、一般Tap/Hold・デバウンス設定移行、Manager適用、全体回帰。

### ブラウザKCHI移行（2026-12-03）

- 既存オフライン移行ページにSS44用KCHI選択を追加。通常KCKM経路は維持し、KCHIでは位置付き未対応理由・未使用スロット・挙動差を確認した場合だけ出力する。入力や出力方式の変更で承認を失効させる。
- Python CLIとブラウザの成功レポート・KCHIバイナリが一致。Chromium/Playwright 4/4 PASS（旧2件、新2件）。未定義・暗黙連打・容量超過・不正判定時間・他Board IDの拒否、原本不変、明示確認・失効を検証。
- 一般Tap/Hold・デバウンス設定移行、Manager適用、全体回帰・実機は残る。

### KCHIの一体RAM適用に向けた受信トランザクション（2026-12-03）

- 既存のKCKM/KCTD個別適用を連続実行する方法は採用しない。片方だけ反映された状態を防ぐため、HistoryRuntimeの一体反映へ接続するHistoryConfigurationTransactionを追加。全画像受信、基準画像の完全一致、接続世代、期限、入力停止、許可、全画像検証を確認し、確定は一度限り。Flashには触れない。
- SS44 HistoryRuntimeAdapterに承認前の製品Codec検証を追加。共通トランザクションは基準/候補各1952Bを保持し、896Bのcapture作業領域は呼出し側で再利用する。実製品のRAM増分は未測定。
- ローカルLinuxで再構成した依存ヘッダーを使い、模擬RuntimeのC++14単体試験5群がGCC/Clangの-Wall -Wextra -Werror・ASan/UBSanで各PASS。依存のdynamic_keymap.hppは取得時blob SHAとの一致未確認（他4ヘッダーは一致）。新規ヘッダー・試験ソースのblob SHAを照合。CMake/CTestへ登録したが全体ビルド、実Master接続、HID/操作単位承認、Manager/ブラウザ適用、ARM、実機は未検証。
- 一般タイミング設定は現SS44のMaster構築時300ms、左右走査の固定値を使用しており、KCHI v1には格納欄がない。保存互換性と左右同期を別途設計し、未移行値を黙って反映しない。

### KCHI設定HID共通層（2026-12-03）

- 16B設定専用HIDにop30（開始）/31（連続受信）/32（一体RAM反映）/33（取消）を割り当てるHistoryConfigurationFeatureを追加。旧KCKM/KCTDの受信・編集と同時実行を拒否し、操作単位承認用prepareCommit/verifyCommit、接続世代変更・応答未回収時の取消を備える。最終8B未満のパケットは末尾ゼロを要求。
- 模擬Runtimeと既存TransactionFeatureを使用する独立試験5群をローカルGCC/Clang C++14、-Wall -Wextra -Werror・ASan/UBSanで各PASS。既存設定操作への委譲、排他、順序/長さ異常、競合、再送、取消を検査。新規ソースと既存transaction_feature.hppのblob SHA照合。実Master・実DanceFeature・物理承認・製品通信・全CTestは未検証。

- 48KiB実験構成のMasterにKCHI一体転送を接続し、操作単位承認でop32直接確定を禁止、op23〜26で単回承認する。実Masterによる正常・不正画像・競合・入力停止不足・取消の試験を追加（未実行）。既存構成は変更しない。ARM生成・RAM測定は未実施。

- オンライン設定GUIにKCHIの検証・変更確認・一体RAM適用・両画像の読戻しを追加。通信失敗時の取消・確定結果不明時の追加通信停止を実装。JavaScript模擬クライアントで正常・承認・破損・競合・取消・読戻し不一致を検査。ブラウザ実機通信・全体回帰は未実施。

### HTTP Manager共通API（2026-12-03）

- `ManagerHttpConfiguration` にKCHI読取り・準備・対象指定再認証・確定・取消を追加。既存のHistoryConfigurationTransaction/ManagerWriteCoordinatorを利用し、KCKM操作・FIDOとの共有排他、論理チャネル・モード世代・期限・物理承認・再認証の対象拘束を維持。読取りには未予約時の基準画像領域を再利用し、追加1952Bを確保しない。Flashへの書込みは行わない。
- 既存HTTP受信枠を通した模擬Runtime試験を追加しCTestへ登録。試験は未実行。0024/0025の実製品HTTPディスパッチ・USB/TLS接続・GUIへの配線は別途必要。

### KCHI実Master/HTTP検証（2026-12-03）

- ソース生成専用run [47090504907](https://github.com/hatolife/keycore/actions/runs/47090504907) の固定アーカイブ（main 3f97406、artifact-build cdf053c）をGitHub連携から取得。SHA256と対象10ファイルのGit blob SHAを照合。ローカルGCC/Clang C++14、-Wall -Wextra -Werror、ASan/UBSanでHTTP KCKM/KCHI・共通トランザクション・HIDのCTest各4/4、SS44対象CTest各5/5、実Codecを用いたVial Python試験各5/5 PASS。Node.js KCHIブラウザ転送試験PASS。
- 既存の実Master/模擬物理入力・USB・Flashを利用する48KiB時間制限付き構成と操作単位承認構成を追加検証。KCHIをHIDから投入し、Restricted拒否、保存・KCTD転送との排他、取消・不正画像時の全設定保持、操作単位承認前の直接確定/受付確定拒否、単回確定・全220 ActionとKCTDの読戻し、RAM変更時Flash不変、別物理承認による保存を検査。試験コード6dbe598、CMake登録c2e28ca。実行済みソースのblob SHA一致。
- Chromium/PlaywrightでVial移行4/4、オンライン設定23/23 PASS。旧模擬HIDの未対応opをStatus 3で応答するよう修正し、KCHI不正パディング拒否・確認前未書込み・全220 Action/KCTD読戻し・Flash保存要求なしをDOM試験へ追加（df7f805）。実行済みblob SHA一致。
- ARM生成専用run [47090505282](https://github.com/hatolife/keycore/actions/runs/47090505282) 成功（同じ固定ソース）。Flash 584192/999424B（58.453%、警告なし）、UF2 1168384B、RAM配置済みセクション199248/270336B、未配置71088B。RAMは静的配置計測であり実行時最大使用量ではない。以前の生成版との差には並行変更も含まれ、KCHI単独の増分ではない。ローカルの更新前検証も2282ブロックで成功。
- 残り: 一般タイミング設定の製品形式・永続化・左右同期と移行、0024/0025との実製品HTTP接続、最新mainの全体回帰。実機確認は0065。保存互換性未確定のタイミング値をKCHI v1予約領域に独自追加しない。

## KCHI CLI事前検査の診断改善（2026-12-04）

- `inspect_history()` と `--inspect` を追加・分離し、未定義TD、未対応TD動作、容量超過、通常キーの未対応割当、未対応追加機能を位置付きJSONに集約。検査結果が変換不可の場合は終了コード1を返す。検査時はKCHI生成・ファイル書込みを行わず、変換時も阻害項目があれば出力を拒否する。正常なKCHI形式、既存の明示確認、原本保護を維持する。
- GitHubから再構成した実装2ファイルと試験1ファイルのblob SHA一致を確認。ローカルPythonの7試験中6 PASS、実C++デコーダー試験1 SKIP（未構成）。複数阻害項目、逆順キーID対応、CLI終了コード/JSON、明示許可でも未対応キーを出力しないこと、原本不変、正常時の変換報告一致と既存バイナリ検査を確認。全体回帰・実Codec再試験・ブラウザ比較・ARM・実機は未実施。
- 実装 07dfd1d8891a9232a20b8c3d0a9aa8bc6525a99c、試験 0282294e2530880222cdfd2138838a4ea26ee569。一般タイミング設定・製品HTTP接続・最終回帰が残るため作業中を維持する。

## KCHI HTTP準備・再認証の配送確認（2026-12-04）

- 既存のManagerWriteCoordinatorを再利用し、準備・再認証開始の応答が失われた場合は内部要求番号に一致する予約と再認証を取り消す。古い/重複通知で新しい予約を失効させず、共通HTTPルーター経由では送信直前の期限・権限・予約失効を再検査する。KCHIのRAM一体適用とFlash保存の分離は維持。実装 e522c1b / 253d8f50、試験 d3f28bb / d52c10f。
- ソース生成専用アーカイブ15718935415のSHA256を照合し、関連差分を補ったローカルGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanのmanager_http_configuration試験が各1/1 PASS。直接APIでBasic/Secureの配送失敗、再認証失効・再予約、共通ルーターで配送失敗・期限後送信拒否・旧通知拒否・正常再適用を確認。変更後の試験と実装のblob SHAはGitHubと一致。認証結果・Runtimeは模擬、実USB/TLS・製品SS44のルート登録・GUI・一般タイミング設定・全体回帰・ARM・実機は未実施。状態は作業中を維持する。

## 2026-12-06 本体ManagerのKCHI取込み

変換済みKCHIを本体Web編集画面のローカルファイル選択から読み込む。既存Codecで検証し、比較表示・予約・独立物理承認・RAM適用・全画像読戻しを共用する。無効ファイルは既存候補を保持する。一般タイミング設定の移行は未対応。生成同期・模擬JS試験を更新し、実機は0065/0072で次回確認する。

KCHIファイル取込み追加の生成JS試験シナリオはV8模擬環境でPASS。正常候補はHTTP送信せず比較表示し、CRC不正候補は旧候補を維持、明示予約・物理承認後に全画像を読戻す。実Node・実ブラウザー・ARM・SS44実機は未確認。一般タイミング値と未対応機能は従来どおりレポートに残る。

固定ソース93de89fのローカル回帰（実C++ Codec、Node.jsのManager候補取込み・予約・承認・全画像読戻し）成功、Vial変換実ブラウザ4/4成功。Managerの実ブラウザHTTP試験は実行環境のURL制限により未実施。一般Tap/Hold・デバウンス設定は未移行レポートへ明示し、現初期版はキー割当と対応Tap Danceの移行に限定した評価構成とする。

初期統合ARM生成成功（0088）。実ブラウザVial変換4/4、Node.js実行とC++統合試験を合格とする。実機の適用、Manager実ブラウザHTTP、一般タイミング設定は未完了。

## 2026-12-07 Vial入力拡張の限定移行

753313b/ef9354a: SS44専用KCHI v2限定変換をCLIとオフラインHTMLに追加。旧CLI・KCHI v1出力は維持。対応範囲は [移行手順](../docs/vial-import.md) を参照。実機への直接送信はしない。

GCC/Clang C++14 ASan/UBSanの実Codec相互運用、Python/JSバイト一致、Chromiumオフライン移行試験合格。実USB・実機は未検証。
