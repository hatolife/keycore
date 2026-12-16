# 0025 管理ツールの名称・ローカルアクセス制御 (D)

親: [0024 ローカル統合管理ツール](0024-local-management.md)
状態: 作業中
進捗: 個体署名・PCピン・SecureとPairedの時刻失効・通信遮断をホストとM0+リンクで検証。実信頼根/時計は0114・実機は0113。

## 0024共通結合境界への移行（2026-12-03）

[0024の共通結合境界](0024-local-management.md#002500280031の共通結合境界2026-12-03) を責任分担・結合完了条件の正本とする。0025の独立作業は通信境界・信頼済みチャネル・モードと操作権限・対象予約・共通排他・旧HID迂回防止の実装および単独ホスト試験。認証照合や保存庫形式を重複実装しない。0028の認証・0031の保存は内部契約のテストダブルで接続試験可能とし、相手チケットの完了は着手条件にしない。実型を組み合わせる製品全経路の結合と総合試験は0024 I1〜I6で追跡する。既存の製品通信アダプター実装・拒否試験は引き続き本チケットの責任とし、未実装のSecureを有効化しない。

- [x] KeyCore Manager / KeyCore Control Center / KeyCore Studio / KeyCore Consoleを比較し、名称・画面構成・ファイル名と移行経路を決定する。
- [x] キーマップ編集、パスキー管理、将来のTOTP/HOTP等のモジュール別画面を設計する。ファイル編集と有線USB接続を区別する。
- [x] クラウド・外部API・LAN公開・遠隔変更を既定で不要とする。WebHID直結またはローカルネイティブバックエンドを比較する。ローカルWebサーバーが必要ならloopback限定、Host/Origin検証、CSRF対策、短命セッション、外部通信なしを設計する。
- [x] 所有者のPIN/UV、必要な新規物理操作、短時間の権限有効期間、切断/再起動/期限切れ時の権限失効を設計する。通常キー・マクロ・遠隔側キーフレームから承認を生成しない。認証用承認と設定許可は別目的として扱う。
- [x] USBインターフェースの選択・複数台・機器取り違え・悪意あるWebページ/他のローカルプロセス・再接続を脅威モデルに含める。Board IDは機種識別であり個体識別や所有者証明ではない。
- [x] モック/ローカル試験で拒否条件・セッション失効・同時操作・異常入力を検証する。実機は最終段階。

有線接続だけでは本人以外の操作を防げない。デバイス側で権限を強制し、ホストUIのみの制限に依存しない。RP2040で保証できる物理耐性には限界があることも明記する。

Manager自体への利用者認証（起動時認証・ロック・再認証・方式比較・復旧）は [0028](0028-manager-authentication.md) で追跡する。本チケットではローカル接続・アクセス制御とデバイス側権限の設計を扱い、0028と整合させる。

## 先行実装範囲

Managerのローカルバックエンド内部で使用する操作別権限モデルを先行する。WebHID試作は変更せず、ネイティブバックエンドを優先候補とする。通信方式・OS認証方式の最終選定前でも試験できるよう独立させる。Board IDを個体認証に使用しない。

## セッション権限モデル

`tools/manager_access.py` を追加。未認証を拒否し、信頼済み内部プロバイダーの明示成功のみを採用する。単調時計で絶対期限300秒、認証応答期限120秒、重要操作は操作・対象限定で30秒以内かつ一度限りとする暫定値。ロック・接続変更・期限切れで権限を失効し、処理中の古い認証応答も採用しない。Python 9/9 PASS。試験ソースと実装ソースのblob SHAを照合済み。これはバックエンド内部の入場判定であり、実I/Oの取消し、OS認証、個体照合、利用者登録、デバイス側PIN/UV・物理承認を実装したものではない。プロバイダー・対象ID・接続通知は信頼された内部層で管理する必要がある。実APIと排他・認証方式・復旧・実機は残る。

## 認証付きRAM台帳API

`tools/manager_inventory.py` を追加。閲覧・スナップショット・コメント/ラベル編集をManagerAccessの同一排他区間で実行する。選択情報との照合と置換を分離せず、同時編集時は古い選択を拒否。返すレコードの変更が台帳に反映されないことも確認。新規統合試験5/5、権限モデル9/9、台帳5/5、付加情報9/9、計28/28 PASS。実装と試験のblob SHAを照合済み。既存付加情報試験のバックアップ往復で用いるconfig_clientのvalidate_actionは同内容の部分実装を使用。全体回帰・Windows・実機は未実施。RAM内処理専用で、認証後の長時間I/Oの排他や取消しは扱わない。ロック後もRAMや既に取得されたスナップショットは消去されない。GUI側の表示消去、OS認証、バックエンドの通信境界、暗号化永続保存、実機との個体照合は別途必要。

## 実機検証の分離（2026-12-03）

実機との連携・実機での合否確認は [0072](0072-manager-hardware.md) で追跡する。0053/0054の判断と0028の実装に連携する。実機未試験。

## 0053決定後の実装範囲（2026-12-03）

[0053](0053-manager-platform.md) が優先仕様。PC側loopbackサーバーではなく本体USBネットワークを主経路とする。Restrictedを既定とし物理操作でモードを選択、モード変更・切断で権限失効。Basicから機密API・設定権限昇格・ペアリングに到達できないこと、他の設定HIDでも同等の制限を強制することを試験する。個体別HTTPSの初回信頼確立、Host/Origin/CSRF/DNS rebinding対策、ネットワーク隔離、厳格なパーサー/同時接続/資源制限、異常入力・Fuzzing、通常HID/FIDOとの競合を検証する。所有者認証の具体方式は0054に残し、PCのOS認証だけに依存しない。0072で実機確認する。

## 本体側モード権限判定（2026-12-03）

C++14のkeycore/include/keycore/manager_access.hppを追加。初期Restricted、信頼された物理経路と実装済みcapabilityによるモード選択、モード変更/接続変更/停止による証拠世代失効、操作と通信経路のallowlistを実装。Basic/ConfigHidから機密操作を拒否。SecureはVerifiedHttps経路のみ、機密閲覧は所有者認証、重要操作は操作別再認証、初期化はさらに物理承認が必要。Secure時の旧ConfigHid経路は暫定で全拒否し、HTTPへの降格を認めない。Pairedは実装済みcapabilityがある場合だけ選択でき、個別OTP/パスワード取得のみを限定権限付きで判定する。標準FIDOはこの管理用判定を通さない。秘密鍵/OTPシード/汎用CTAP中継は全モードで拒否。

GCC/Clang C++14 ASan/UBSan各PASS。4モード、全256操作値、経路不一致、物理操作なし、未実装capability、古い証拠、重要操作再認証、接続変更を試験。実装/試験のblob SHA一致。実装 3e543592b66cdba7f7bf0502c1420ccb849b3b63、試験 78315c35cd564faf89fc3859c70e6ebe44eb6c3a、CTest登録 53900d00b0b7aa68d3bd355000fffa8493de0007。

これは内部の入場判定のみ。HTTP/HID本文から証拠を作成しないこと。実TLS・所有者登録・セッション・操作対象に拘束した一度限り再認証・物理承認・実API・資源制限は未接続。旧ファームウェアの設定HID試作も未変更であり、本体の製品権限強制を完了扱いしない。

## 0058の確定方針反映（2026-12-03）

設定変更許可の共通本体権限に0058を反映する。Secureの一般設定では追加物理許可を無効化可能だが、所有者認証と操作別権限は必須。Basicでは物理許可を必須とし、無効/未搭載の場合は書込み拒否。Restricted/Pairedを拡大せず、旧HIDを含む別経路による迂回を禁止する。物理許可方式・期間・キー・通知・RAM/Flash承認条件は保護設定とし、変更にはSecureの操作限定再認証と明示確認を要求する。承認は接続世代・用途・対象設定・期限に拘束し、差替え・再利用を拒否。Managerには本体の状態と残り時間を表示する。FIDOと設定書込みを状態に応じて排他し、閲覧のみでは標準FIDOを妨げない。0019/0063と連携。製品実装・試験は残る。

## 0059の確定方針反映（2026-12-03）

ManagerのWeb Crypto APIによるPC由来補助乱数を共通本体受付APIへ供給する。初期セットアップ・接続時・定期・手動供給および接続中の本体要求への応答を候補とし、0030の安全な混合へ接続する。入力は未信頼、保証エントロピー0。長さ・頻度・処理時間・キュー上限、モード別権限、Host/Origin等の既存境界を維持し、Restrictedで管理経路を新規開放しない。Basicは非機密補助入力のみ、Secureの認証境界を迂回しない。補助入力の受付で他の権限を付与せず、状態・鍵・生データの出力/ログ記録を禁止する。Manager未接続での通常FIDOを維持する。異常時は暗号処理をfail-closedとし、Secureの自動降格を禁止する。専用USB/外部ツール経路は将来候補。実装・試験は残る。

## 0063の承認方式変更権限（2026-12-03）

認証承認方式の変更は安全性に関わる設定として扱い、既存の認証・設定許可・排他に統合する。未認証変更、通常モードからの暗黙の実験モード移行、失敗時のフォールバックを禁止する。実験モードへの変更は明示的な操作と警告を要求する。詳細な権限・保存・適用時点は0007/0024と整合させる。

## 名称・画面構成（2026-12-03）

採用案: **KeyCore Manager**。機器の設定と認証情報管理の両方を表し、GUIの有無を限定しない。Control Centerは常時稼働・統合制御の印象が強く、Studioは編集中心、ConsoleはCLI中心の印象が強いため採用しない。名称決定は実装上の裁量による暫定決定であり変更可能。

製品版の本体内Web UIは / を入口、APIは /api/v1/ とする。画面は接続・状態、キーマップ/モジュール、パスキー、TOTP/HOTP、履歴/バックアップ、所有者/保護設定に分け、非搭載機能は表示しない。ファイル編集と実機操作を明示的に区別し、ファイル編集だけではUSB操作を実行しない。RAM試験適用と確定保存は別操作。既存 configurator/index.html と online.html は移行・試験用に維持し、現時点でファイル名変更や旧経路削除をしない。製品HTMLの配置は0024で実装する。

## 通信境界・脅威モデル（2026-12-03）

0053の本体USBネットワーク方式を優先し、PC側loopbackサーバーやWebHIDを製品必須経路としない。以下は実装・検証条件であり実装済みの主張ではない。

| 脅威 | 必須対策 |
|---|---|
| 悪意あるWebページ・DNS rebinding | USB管理インターフェースのみで受付、設定済みの正規HostとOriginを厳密照合、状態変更はPOST等の明示操作とセッション拘束CSRF検証、CORSを開放しない。Origin欠落を状態変更で許さない。 |
| 他のローカルプロセス・侵害済みPC | IP/MAC/Host/Originだけで所有者と判断しない。デバイス側認証・物理承認・操作対象拘束を強制し、PC侵害時の完全な保護は保証しない。 |
| 複数台・誤個体・再接続 | Board IDは機種識別のみ。Secureは別経路で確認された個体別証明書と接続世代に拘束。Basicは個体認証を保証しない旨を表示し、接続変化で保留操作・承認を破棄する。 |
| TLS不成立・旧HID迂回 | Secureの機密機能は利用不可、HTTPへ自動降格しない。旧HIDは同じ本体権限判定を通しSecure中は拒否。 |
| 巨大/曖昧な要求・多重操作 | HTTPパーサーで長さ・期限・同時接続・メモリ上限を設け、曖昧なフレーミングを拒否。設定書込みは単一所有者の不可分な実行境界とし、FIDO競合時に新規書込みを開始しない。 |

外部CDN・外部API・LAN公開・転送を不要とし、管理機能未搭載時はRestrictedを維持する。物理攻撃やホスト侵害へのRP2040の耐性に限界がある。

## 0058の書込み権限実装（2026-12-03）

ManagerSettingPolicyを導入し、SecureのRAM適用・Flash保存に所有者認証を必須化した。物理許可の有効/無効、適用/保存の個別承認種別（Session/Physical/Reauthenticate/Both）を判定。Basicでは物理許可必須、無効時および本人再認証を要求する設定では書込み拒否。未知の承認値を拒否する。既存の安全側既定（双方に物理許可）を保持した。現段階では信頼済み固定ポリシーをコンストラクタで受け取るのみで、動的な保護設定変更・保存は未実装。物理証拠は呼出し側が必要なセッション/追加承認条件を検証済みである必要がある。入場判定だけで追加物理操作の独立性・対象拘束・消費・実I/O排他を保証するものではない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan 各PASS。既存4モード・全256操作値の検証に加え、2モード×物理許可有無×承認種別（不正値含む）×証拠8通りの160組を試験（各RAM適用・Flash保存）。ローカルソースのGit blob SHAが実装 7e2ab4d83f07de84ed65281046a5e766e5bf65d2、試験 bc3d7b947f5c4c91bcf27322fe99a5e9865ac4d5 と一致。実装コミット 97fc9ed7a643c7145c048e132d01e4f7c5e2e2c6、試験 bb1159c7208ce04a1b08a9ec254c227c6e42e7ff。全体回帰・製品ビルド・実機は未実施。

残り: 本体HTTP/TLS受信層・Host/Origin/CSRF検証・USBネットワーク隔離・実通信の資源制限・本体全経路への権限統合・物理承認の対象拘束と消費・保護設定変更・FIDO/書込み排他・補助乱数受付・異常入力試験。実機だけが残った状態ではないため作業中を維持する。

## HTTP受付・設定書込みの共通境界（2026-12-03）

### 実装

- `keycore/include/keycore/manager_http.hpp`: HTTP/1.1のGET /とPOST /api/v1/配下の厳密な受付。Host/Originは信頼済み設定と完全一致、POSTは32桁hexのCSRF値・application/octet-stream・明示Content-Lengthを要求。ヘッダー4KiB、1行1024byte、32ヘッダー、本文最大16KiB（上位設定で縮小）に制限する。重複する主要ヘッダー、曖昧な長さ、Transfer-Encoding、折返し、URLエンコード/クエリ、余剰データを拒否。未知APIへの実行許可を与えるものではない。
- `manager_http_slot.hpp`: 固定長単一受信枠（既定5120byte）、接続番号・管理世代・5秒の絶対受信期限に拘束。断片入力を増分受付し、ヘッダーの反復解析を抑える。一要求一回取得、別接続・余剰データ・古い世代を拒否し、終了/取消時に使用済み受信領域をvolatile書込みで消去する。他層のTLS/USBコピーの消去は別途必要。
- `manager_write_fence.hpp`、`manager_write_coordinator.hpp`: 本体発行の単調予約番号、管理世代、接続番号、操作種別、所有者ログイン世代に拘束する。予約から30秒、物理イベントの単調番号、承認の一度限り消費、FIDOと書込みの単一排他を実装。FIDO開始で保留予約を取消し、書込み中はFIDOをbusy相当で拒否するための判定を提供。失効後は新しい不可逆処理を開始せず、既に開始した処理の安全終了までは排他を維持する。物理許可不要設定でも事前予約を要求。Secureの再認証は既存ManagerOwnerSessionを使用し、別チャネル・再ログイン・誤対象を拒否する。保護設定変更はまだ未実装。
- `keycore/modules/configuration/manager_http_keymap.hpp`: 上記の受付後に、管理専用USB経路、モード、世代、接続を検査し、既存KCKM形式の読み出し・RAM試験適用を実装。準備でKCKM全体（版・Board ID・サイズ・CRC・全Action）を検証、内部予約を発行し、変更前設定と候補をRAMに固定。確定時に同一接続・対象・必要な物理承認・所有者/操作別認証・最新の入力停止・排他・元設定の不変を検査する。既存`loadKeymap`の検査を`validateKeymapImage`として分離した。未接続のFlash保存、秘密鍵、汎用CTAP中継等はUnsupported。応答消失時の自動再送は許可しない。

### 暫定API（本体に未接続）

すべて同一オリジンのPOST、Content-Type application/octet-stream。受信枠・CSRF検査・信頼済みpeerからのみ呼ぶ。

| パス | 本文 | 成功時の本文 |
|---|---|---|
| /api/v1/keymap | 空 | KCKM |
| /api/v1/apply-prepare | KCKM | 本体発行の予約番号uint64 LE |
| /api/v1/apply-commit | 予約番号uint64 LE | 空 |
| /api/v1/apply-cancel | 予約番号uint64 LE | 空 |

予約番号は認証トークンではない。準備時と確定時に同じ接続を要求し、再認証は同じ予約へ内部APIで関連付ける。Basicは物理許可必須、Secureは所有者認証と設定済みの追加条件を必須。現在のRAM適用経路は物理許可を要求する場合、対象別新規承認を毎回要求する安全側の試作であり、0058の押下中・時間制限付き複数操作等の選択を完成させたものではない。5秒の受信期限、30秒の予約期限、受信枠の容量、API名は試作用の暫定値。既存の実験HID経路は未変更。製品ではHTTP/TLSチャネルとブラウザー接続多重化の設計、CSRFの暗号乱数生成・配送・失効、正規Host/Originの個体別設定、応答ヘッダー/CSP、キャッシュ制御、エラー応答、切断時の取消通知を実装する必要がある。

### ローカル検証

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan、各8/8 PASS。新規5試験（manager_http、manager_http_slot、manager_write_fence、manager_write_coordinator、manager_http_keymap）と既存3試験（manager_access、manager_owner_session、keymap_transaction）をまとめて再実行。HTTP異常入力、全切断位置、NUL挿入、決定的な1万回の変異入力、全分割位置、受信上限・期限・時計周回、単回取得・バッファ消去、予約・承認の再利用、別接続、モード/所有者世代変更、FIDO排他、入力停止不足、CRC不正、承認後の受信データ差替え、元設定変更、Basic/Secureの認証要件を検査した。CTest登録済み。試験はローカルに取得内容を再構成し、Git blob SHAを照合したソースに対する個別コンパイル・実行。リポジトリ全体CTest・実機・ARM生成・実ブラウザー・実TLSは未実施。

主要実装コミット: 585d455 / 7058535（HTTP受信）、1422a4f / 715ac7b / 90efe35（承認排他と統合）、83b86f6 / cbc4fb9（KCKM検査とRAM適用）。試験・CTest登録: 00c2831 / b4dca84 / e02d7b3 / d4bf365 / a267d18 / 865cba6 / 844ae33。

### 製品統合の残り

- 固定版Pico SDK/TinyUSB CDC-NCM/lwIP・Mbed TLSを用いたUSBネットワーク、DHCP/アドレス、個体別HTTPS証明書と初回信頼確立、実ブラウザーの接続管理、CSRFトークン生成・失効、HTTP応答・UI接続。ローカル環境にはARMコンパイラ・lwIP開発環境・固定版Mbed TLS開発環境がない。未検証Secureを有効にしない。
- 既存Pico/SS44実験設定HIDと新管理APIの共通排他/権限統合、実FIDOタスクと信頼済み物理入力源の接続（0019/0007）、0058の全許可方式・保護設定変更、Flash確定保存の安全な外側タスク（0015）、0030補助乱数受付、0028本人認証/保存庫の実通信接続。機密機能をBasicへ降格しない。
- USB通信・TLS・ファームウェア生成後のホスト/ARM検証、実機検証0072。実機だけが残る状態ではないため、状態は作業中を維持する。

## 0030乱数補強との実通信接続

0030で実DRBG接続と物理収集の管理サービスを実装済み。USBネットワーク/TLSの実ディスパッチャーでは、検証済みManagerHttpSlotからManagerEntropyCapture::dispatchを呼ぶ。PC補助入力はBasic HTTP/Secure HTTPSの64バイトのみ。物理収集開始・終了・取消は暫定的に認証済みSecureの所有者ログイン世代・管理世代・TLSチャネルに拘束する。UIは搭載時のみ操作を表示し、補助入力の自動供給を実際の接続ライフサイクルに連動する。poll/channelClosedを接続管理に接続し、収集を取消して通常入力復帰をボードに任せる。現在のConnection: closeの読取り専用UIを所有者セッションとして流用しない。TLSチャネル維持または同等の信頼済みセッション拘束を設計・検証してから機能を有効化する。未評価ROSCを通常配布に有効化しない。0030と連携して実通信ホスト/ARM検証を行う。

## 保護通知設定の接続口（2026-12-03、0019連携）

[bca8a0e](https://github.com/hatolife/keycore/commit/bca8a0e) でManagerOperation::ChangeProtectedSettingをSecure所有者＋対象別再認証のみに許可し、既存ManagerWriteKind::ProtectedSettingを共有Coordinatorへ接続した。ManagerConfigNoticeは同一接続・予約に拘束したConfigNoticePolicy候補をRAMに固定し、明示確認と入力停止・排他を確認して適用する。Basic/旧HID/Pairedへ開放しない。実HTTP/TLSの認証付きディスパッチャー、GUI、原子的な保護設定保存/復元、既存許可の失効と保護設定全体の統合は0025で実装する。SS44はconfigNoticeSettings()を提供する。未ビルド・未試験。

## HTTP論理チャネル・CSRFの受信境界（2026-12-03）

実装 [c6fdb92](https://github.com/hatolife/keycore/commit/c6fdb92e2810bb0727876b9b98087c13b369727c)（PR #6）。`manager_http_channel.hpp` は既存ManagerAccess/ManagerHttpSlotを再利用し、通信層が単調発行するTCP接続番号と本体発行の論理チャネルを分離する。単一管理リンク・単一受信枠。Host/Origin/CSRFは既存パーサーで検査する。初回GETのみに信頼済み乱数源から生成した128bitのCSRF値を配送し、別GETで既存値を再発行しない。別TCPでのPOSTは同値を照合して同一論理チャネルへ拘束する。SecureはVerifiedHttpsのみ、BasicはHTTPのみ、Restricted/Paired/旧HID/管理USB以外を拒否する。CSRF値は所有者認証の代用ではない。ManagerHttpPeerを独立ヘッダーへ移動し、既存キーマップAPIと共用する。

通信チャネルは無操作5分・最大30分（0053の暫定値）、受信枠は既存5秒。USB世代変更・モード変更・時計異常・明示close・初回応答配送失敗で失効し、受信枠/トークンを消去、閉鎖通知を一度だけ発行する。通常のHTTP応答後のTCP切断で論理チャネルを失効させない。GET配送失敗や未完了GETの切断で新規チャネルを失効する。単一実行文脈の契約であり、通信アダプターは応答送信前もpollし、物理切断・TLS信頼喪失を通知しなければならない。CSRF値をログや恒久キャッシュへ出さない。単一ブラウザー枠のため再GET/別タブは拒否される（明示closeまたは期限で解放）。ローカルの悪意あるプロセスによる占有・同一オリジン侵害・Basic盗聴への完全な耐性はない。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan 各PASS。実装/共通peer/試験および依存する既存ManagerAccess/ManagerHttp/ManagerHttpSlotのGit blob SHAを照合した。別TCP・同時接続拒否・古い接続番号・旧CSRF・別Origin・未登録POST・再GET・乱数失敗/全ゼロ・初回配送失敗・受信期限・無操作/絶対期限・時計周回/逆行・物理リンク世代変更・TLS降格拒否・通知一回性を検査。CTest登録済み（全体CTest・既存キーマップ試験の再実行は未実施）。乱数/TLS/USBはテストダブルであり実通信は未検証。

担当境界: 0025は通信チャネル、CSRFと受信制限、信頼済み通信証拠の生成。0028は所有者認証・対象別再認証、0031は暗号化/永続化、0033は秘密リース。0024-I1/I2で閉鎖通知を既存認証・書込み予約・乱数収集・秘密寿命管理に一元配送し、実サービスを組み合わせる。製品でのUSBネットワーク/TLS/証明書信頼確立、HTTP応答、旧HID共通排他、保護設定保存、実DRBG接続、容量・ARM/全体回帰は引き続き未完了。Secureを有効化したわけではない。

## SS44時間制限型承認設定の内部接続（2026-12-03、0019）

[749f41f](https://github.com/hatolife/keycore/commit/749f41f)、[0720f5f](https://github.com/hatolife/keycore/commit/0720f5f)、[e674aa2](https://github.com/hatolife/keycore/commit/e674aa2): ConfigApprovalSettings/ManagerConfigApprovalでローカルジェスチャー・待機/セッション/保存期限を対象別再認証付き保護設定のRAM候補として固定し、同一ManagerAccess/Coordinatorで適用する。適用直前にSS44側の入力停止、USB世代、core0、FIDO/保存/取引排他を再検査し、既存承認・モード世代を失効する。旧HIDには変更入口を追加しない。現行Basic専用構成では変更不可。0024共通結合境界によるSecure実通信、単一Coordinatorと全経路の接続、保護ストアへの確定保存、他許可方式/入力源/RAM・Flash権限設定は残る。今回未試験。

## HTTP共通応答・交換境界（2026-12-03）

- [9fa4d50](https://github.com/hatolife/keycore/commit/9fa4d50fc2d940ef9d5e7a0b8d9e4469ade696be): `manager_http_response.hpp` に固定HTTPステータス/長さ/セキュリティヘッダーを共通化。成功のみ最大16KiB本文を許可、失敗は空本文。外部文字列をヘッダーへ反映しない。HTMLの静的CSPハッシュは44文字のBase64形式を検査する。no-store、nosniff、フレーム拒否、no-referrer、CSP、Connection: closeを付与。CORS、リダイレクト、Cookie発行なし。
- [7213d7b](https://github.com/hatolife/keycore/commit/7213d7bd3297592e4186e8d375d190fc3f98d896): 0024の既存ManagerHttpUiの応答生成を共通処理へ置換。HTML/JS/CSPハッシュ/公開API/権限条件は変更せず、生成HTTP応答全体のバイト一致を確認。
- [109046a](https://github.com/hatolife/keycore/commit/109046aeba396843dd1d10c29664b698c90be72a): `ManagerHttpExchange` で既存ManagerHttpChannel・受信枠を再利用。検証済み要求を一度だけ取得し、GETレンダラーまたはPOST APIコールバックへ渡す。HTTP交換は既定5120byteの受信枠＋5120byteの応答枠（暫定値、製品RAM評価前）。POSTの本文容量は応答枠から512byteのヘッダー予約を除いた量。異常ステータス/過大出力は本文を消去し固定エラーへ変換、切断/期限/世代変更/送信失敗/送信許可拒否で応答を破棄し消去する。送信直前のviewでチャネルと上位の用途別許可を再検査し、単一実行文脈で即時送信する。既存5秒の要求期限を応答配送にも適用する。API処理中の不可逆操作のガード、応答配送失敗時の操作結果の照会、TLS/USB送信キューに残るコピーの消去は別責務。要求の自動再送はしない。

試験: GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各3/3 PASS（manager_http_response、manager_http_ui、manager_http_exchange）。新規2試験をCTest登録。既存UIソース・依存ManagerAccess/ManagerHttp/ManagerHttpSlot/ManagerHttpPeer、変更後の全実装・新規試験のGit blob SHAをローカル再構成ソースと照合。UIの改修前後の応答をcmpで完全一致確認。固定ステータス全8種、長さ境界、出力不足、CSP文字列改変、エラー本文拒否、未登録POST、単回ディスパッチ、別TCP、未知経路、過大出力、未定義ステータス、送信権限失効、切断、期限、世代変更、初回GET配送失敗、処理中期限切れ、応答消去を検証。実ブラウザー再試験、全体CTest、ARM、実TLS/USBは未実施。

担当: 0025は受信/応答交換と送信前の通信境界。0024-I1/I2が実際のルート・サービスの選択と機能別送信許可を注入し、0028の認証、0031の保存、0033の鍵寿命、0030の乱数、0026のパスキー処理を接続する。今回のAPIは試験ダブルであり、Secureの機密APIを新規公開していない。未検証の機能は有効化しない。次は旧HIDの共通アクセス・排他の接続口、USB/TLSアダプターを進める。

## 管理経路の排他・予約取消・USBストリーム境界（2026-12-03）

- [29d910f](https://github.com/hatolife/keycore/commit/29d910f46b11f9064c4f476022822818c1a76b54)（PR #8）: Basicの通信経路をビルド構成でHTTPまたはConfigHidの一方に固定する。既定HTTP、SS44既存承認保存試作は明示的にConfigHidを選択。その他の経路指定は不正としてBasicを開始しない。同じ管理世代の別経路による迂回を拒否する。Secure/Pairedの既存条件は維持する。
- [42a81b3](https://github.com/hatolife/keycore/commit/42a81b3387099235d8cc957803e408606ceba5cb)（PR #9）: ManagerWriteCoordinatorの予約取消・期限切れ・FIDO開始・確定失敗/成功で対象別再認証を取消す。0028の既存cancelReauthを再利用し、別対象の再認証や所有者ログインは不用意に取消さない。確定時は再認証消費後に予約を解放する。
- [7f581f0](https://github.com/hatolife/keycore/commit/7f581f0ecb885291ddeae91fd06480386219483a)（PR #11）: manager_usb_http.hppにUSBネットワーク/TCP・TLSのストリーム境界を追加。既存ManagerHttpChannel/Exchange/Accessを再利用する。管理netifとUSB世代を検査し、切断・suspend・信頼喪失で失効/Restricted化する。単調接続番号、単一接続、断片受信、要求一回実行、最大512byte（既定）の部分送信、再試行、配送完了待ちを実装。送信中/配送待ちも用途別許可を再検査する。ポート側は拒否時の接続終了・送信キュー破棄とTLSの再試行契約を守る。実netif/TCP/TLSのコールバックはまだ接続していない。

試験: GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各7/7 PASS（manager_basic_route、manager_write_coordinator、manager_http_channel、manager_http_exchange、manager_http_response、manager_http_ui、manager_usb_http）。新規2試験はCTest登録済み。実装/試験のGit blob SHAをローカル再構成ソースと照合。Basic経路と操作値256通り・証拠の組合せ、予約取消7条件×再認証保留/確認済み、別対象保持、再予約、旧HID専用判定、別netif/USB世代、部分受信/送信、送信待ち失効、配送失敗、単一実行を検証。更新した既存manager_access試験の再実行、全体CTest、SS44/ARMビルド・実通信・実機試験は未実施。

固定版Pico Keys SDKにはCDC-NCM/lwIP/REST/TLSが存在することを確認した。ただし上流のlwip_itf_initはREST_CONN_ALLとDNSサービスを起動し、独自セッション処理を持つため、そのままManagerとして公開しない。0025の管理専用netif・共通アクセス境界を通すポートのみ使用する。0024-I1/I2と接続し、0028/0031/0033/0030の既存機能を流用する。残りは実USB/TCP/TLSポートと証明書信頼確立、実FIDO/物理操作・全設定経路接続、保護設定永続化、製品ビルド/容量評価/全体回帰。未検証Secureは引き続き無効とする。

## 0030受付のHTTP交換枠接続・Basic用lwIPポート（2026-12-03）

- [2d8a718](https://github.com/hatolife/keycore/commit/2d8a718fa605d57ca71140f01691b7c55c1e9ad3)（PR #14）: 既存ManagerEntropyCaptureにManagerHttpExchangeで取得済みの要求を渡すhandleを追加し、旧dispatchも同処理へ委譲。受信枠の二重取得や認可ロジックの複製を避ける。認証済みSecureの物理収集、Basic/Secureの64byte補助入力、切断時取消を従来どおり強制する。0030の乱数源・認証処理は変更しない。GCC/Clang C++14 ASan/UBSanのmanager_entropy_capture_dispatch試験PASS、既存受信枠経路と共通HTTP交換経路を検証。実装・試験・依存ソースのblob SHA照合済み。並行更新されたManagerOwnerSession（10f46ad）でも同試験およびmanager_write_coordinatorを各PASS。模擬乱数・認証・USB/TLSであり製品DRBG接続の試験ではない。
- [b64459f](https://github.com/hatolife/keycore/commit/b64459f6f2d5cc24906929e001a2756280909425): `keycore/platform/rp2040/manager_lwip_basic.hpp` に固定版lwIP raw TCP APIのBasic専用ポートを追加。管理netifとそのIPv4アドレス・80番へbindし、accept/receive時の実入力netifを確認。単一TCP接続、pbuf断片受信、余剰入力拒否、外側pollでサービスを一度処理、send bufferに応じた部分送信、ERR_MEM再試行、ACK全量確認後に配送完了、リンク/USB世代/アドレス変化・期限・送信エラーで中止する。既存ManagerUsbHttp/Exchange/Channelを再利用し、Secureへの昇格や上流RESTの起動は行わない。模擬lwIPのmanager_lwip_basic試験をGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各PASS。実装・試験・模擬ヘッダーのblob SHA一致、CTest登録済み。固定版lwIP 0a0452bの公開APIとコールバック契約を確認したが、実ライブラリとのコンパイル・実通信は未実施。外側のnetif生成、NCM/USB同期、DHCP、送信キュー管理、実サービス合成とTLSは未接続。単一実行文脈と同期順序を守る必要がある。ポートのホスト試験のみでネットワーク隔離やTLSの製品安全性を保証しない。

残り: CDC-NCMディスクリプタ/ネットワークタスクとDHCP等の実装・上流REST/DNS非公開の確認、固定版TLSの実ポート/個体証明書と信頼確立、製品での旧HID/物理承認/FIDO排他・設定保存・保護設定接続、0024-I1/I2の実型統合、ARM生成・容量評価・全体回帰。実機検証だけが残る段階ではない。ローカル環境にARMコンパイラと固定版SDK/lwIP/Mbed TLSの実ライブラリがない。未検証Secureは無効のまま。

## Pico 1 CDC-NCM読取り専用評価構成（2026-12-03）

- [3f97406](https://github.com/hatolife/keycore/commit/3f97406e4dd55a423d27e2e8f10320936a4fdc81): 1514byteの有界Ethernet受信枠と単一PC用DHCP応答。固定192.168.7.1/30（PC .2）、DNS/ゲートウェイ/経路を配布しない。異常ヘッダー・オプション・重複を拒否。
- [b4a5c62](https://github.com/hatolife/keycore/commit/b4a5c62a2cd619e7618d7105709c2faed65aa0f6): 専用lwIP netif・DHCP受信とBasic TCPポートの接続。IPv6・転送禁止、入力netif照合、有界受信・非ブロッキング送信。
- [bf02239](https://github.com/hatolife/keycore/commit/bf022395b4b55b52b31e808e891153b2830bd544)（PR #15）: NCM alternate setting、USB世代、suspendの失効連携と一回限りの送信許可。停止後の再開は安全側に倒しドライバーresetを必要とする。
- [0904d2e](https://github.com/hatolife/keycore/commit/0904d2e14ca67fd7127eb40f6c18f4d357279627)（PR #16）: 固定版TinyUSB NCMソースのblob/アンカーを照合し、別ディレクトリへのコピーにだけreset/alternate通知を追加。
- [b6afcf8](https://github.com/hatolife/keycore/commit/b6afcf8a3b044d89797145ea655ef9c7923d0d92)（PR #17）: Pico 1評価用ソース合成。GP5長押し3秒でBasic開始/停止、絶対期限5分。既存評価用DRBG・HTTP応答/UI・既存KCKM読出しを接続し、GET /と空本文POST /api/v1/keymapのみ提供。旧設定HIDを除外し、上流REST/TLSをリンクしない独立構成。書込み、機密操作、Secureは無効。通常ビルドでは有効にしない。
- [a7e3966](https://github.com/hatolife/keycore/commit/a7e396625f5a07fe01875c4a02a59545bdb649cf): Restricted/Secure時のBasic HTTP待受PCBを閉じる修正と回帰試験更新。この最後の変更後のlwIP Basic回帰試験は未実行。

ローカル検証: GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各4/4 PASS（manager_ncm_frame、manager_usb_dhcp、manager_ncm_netif、manager_tinyusb_ncm）。Pythonステージ試験各2/2 PASS（test_stage_tinyusb_ncm、test_stage_manager_basic、合計4件）。対応実装/試験のGit blob SHA照合済み。lwIP/TinyUSBは模擬、ステージ試験はfixture、実固定版TinyUSBの対象blobと変更アンカーは別途確認。全体CTest・実SDKリンク・実機は未実行。

評価用生成コマンド（未実行）: `KEYCORE_MANAGER_NCM_PREVIEW=1 KEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1 sh scripts/build-auth.sh integrated`。Pico 1専用、出力名にmanager-ncm-previewを追加する。未評価ROSCを利用するため、実資格情報を登録する通常配布用ではない。暫定固定IP/単一PC構成であり、複数台同時接続・個体別信頼・OS互換性は未解決。

次の作業: 固定版SDK/ARM環境でのコンパイルとUF2生成・容量評価、更新したlwIP Basic回帰、NCMキュー/停止・再接続・Windowsブラウザー実通信の確認、TLS実ポート/個体証明書と信頼確立、SS44物理操作/設定権限/FIDO排他/保存の製品接続、0024 I1〜I6での実型結合。ローカルにARMコンパイラ・固定版SDK/lwIP/Mbed TLSライブラリがない。実機だけが残る状態ではないため0025は作業中を維持する。

## Pico 1評価UF2生成・固定版TLSホスト検証（2026-12-03）

- [1dfecfe](https://github.com/hatolife/keycore/commit/1dfecfe289f84d1b80ae5a39102a03bc60aed57): 固定版Pico Keys SDKのUSBデバイス記述子の実際の値にステージ置換条件を修正。fixture試験2/2 PASS、上流実ソースの対象アンカー各1件を照合。
- [4dc13af](https://github.com/hatolife/keycore/commit/4dc13afe1d0b77ca57cd370c301594746d5ff573): 明示要求でのみ生成する評価UF2用ワークフローを追加。生成要求 [9d9cdcf](https://github.com/hatolife/keycore/commit/9d9cdcf6831e6989b611ccd4e7d3679e774117e8)、[Actions run 47103523242](https://github.com/hatolife/keycore/actions/runs/47103523242) SUCCESS、artifact 15716498937を取得しUF2のSHA256SUMS一致を確認。固定SDK/ARMでリンク済み。Flash load image 558336/1048576 byte (53.247%)、静的RAM section 123652/270336 byte (未割当146684 byte)。実行時ピークRAMやTLS込み容量ではない。compile_commands.jsonの283翻訳単位で上流REST/TLSサーバー・dhserver.c/dnserver.c/上流lwip.cの非コンパイルを確認。ELF mapでNCM reset/alternate/受信・lwip_itf_init・KCKM読出しの実リンクを確認。実USB/Windows/ブラウザー動作は未試験。未評価ROSC利用の隔離評価版であり通常配布は禁止。
- [f97979b](https://github.com/hatolife/keycore/commit/f97979bc0d4898781813b3f70ece38dfde3df0f4): `keycore/auth/transport/manager_tls_mbedtls.hpp` に実Mbed TLS非ブロッキングサーバーを追加。TLS 1.2 / ECDHE-ECDSA-AES128-GCM-SHA256、P-256の一時ECDHE群、証明書/秘密鍵一致検査、1ステップのハンドシェイク、短いBIO送受信、WANT時の同じ書込み範囲への再試行、close_notify、失敗時コンテキスト破棄。固定版068ff08をホスト標準設定でビルドして実ライブラリ使用。独立生成した試験証明書の検証クライアントとの双方向通信、誤ホスト名/未信頼証明書/不一致鍵/平文/EOF拒否、WANT後の別バッファ拒否をGCC・Clang C++14 ASan/UBSanで各PASS（試験とアダプターを計装、ライブラリ本体は標準ビルド）。試験用秘密鍵は保存しない。実USB/TCP・論理HTTPチャネルには未接続。TLS成立はクライアント側の証明書信頼や本人認証の証拠ではない。個体証明書の生成・永続化・信頼登録、実BIO、期限・世代失効、暗号文送信キューとACK、製品暗号設定・容量を別途検証するまでVerifiedHttps/Secureを有効にしない。

ローカル回帰: 以前未実行だったa7e3966の待受停止を含むmanager_lwip_basic、manager_usb_http、manager_http_exchange、manager_http_channel、manager_http_response、manager_http_ui、manager_accessのGCC/Clang C++14 ASan/UBSan各7/7 PASS。ローカルに取得したアーカイブを元に修正3ファイルをmainとblob SHA一致させて試験した。全体は[ソース生成149235e](https://github.com/hatolife/keycore/commit/149235e0936bfb5d1df990420f2f6302e7d0b3db)（main f97979bと同じ追跡ソース）に対し`scripts/test-local.sh host`を実行。最初に0035のバックアップ試験2ファイルでtoolsのimport検索パス不足を発見し、[70db0b2](https://github.com/hatolife/keycore/commit/70db0b2d4015aae25c0dbe78d73507bc78fa34a0)で試験側だけ修正。再実行は終了コード0、KeyCore CTest 97/97、SS44 CTest 26/26、Python 49実行単位・290試験、Node/shell・一覧整合性検査PASS。全体sanitized/all、固定上流ステージ一式のローカル試験、OpenPGP.js相互運用、ブラウザーUI、FIDOエミュレーション、実機は未実施。製品コードの変更を0035に加えていない。

残り: 実TLS/TCP BIOとUSB世代・信頼登録に拘束した論理HTTPセッションの接続、TLS込みARM生成・容量評価、SS44の製品共通サービス/物理許可・FIDO排他・設定保存と0024 I1〜I6の実型結合、必要な全体sanitized/ブラウザー回帰、0072実機確認。Basic読取り評価版のARM生成阻害は解消したが、実機以外の残作業があるため作業中を維持する。

## 固定版TLSホスト試験の再実行手順（2026-12-04）

[2a283d9](https://github.com/hatolife/keycore/commit/2a283d9d8124ed25ad6f5268ec675245c4f09fc6) で既存 `scripts/test-manager-tls-host.sh` を拡張。固定版Gitチェックアウト（変更・サブモジュール検査含む）または既存の公開上流アーカイブ検証を利用し、`PICO_FIDO_DIR` または既存 `MBEDTLS_DIR` から上流標準ホスト設定の静的ライブラリを一時ビルドする。既存 `MBEDTLS_LIB_DIR` 指定も維持するが、指定済みライブラリの由来は検証しない旨を明示する。試験用証明書・秘密鍵は一時生成し終了時に削除する。コマンドは `PICO_FIDO_DIR=/path/to/pico-fido sh scripts/test-manager-tls-host.sh`。アーカイブの場合は隣接pico-sdk/picotoolまたはPICO_SDK_PATH/PICOTOOL_DIRを使用する。

今回のローカル検証はPOSIX sh構文・ソース欠落拒否・OpenSSL一時証明書生成と正しい名前/信頼の検証・誤名/異なる証明書の拒否。スクリプトのGit blob SHAは5f225f110c838d21a46323797a5f0a08f948cd18で一致。固定版ライブラリのソースが現環境にないため、自動ビルド経路と実Mbed TLS通信試験の再実行は未実施。前回の通信試験成功と区別する。製品コード・Secure有効化は変更なし。次は実TLS/TCP BIOとUSB世代、論理管理チャネルの接続。

## lwIP暗号文BIO境界（2026-12-04）

[137fef3](https://github.com/hatolife/keycore/commit/137fef3c5c87ce0073cdd40b53b948cc72385274) で `keycore/platform/rp2040/manager_lwip_tls_bio.hpp` を追加。[aac5131](https://github.com/hatolife/keycore/commit/aac51310e1422fe3fa813579bd6567cd62c40b81) で局所試験、[594e936](https://github.com/hatolife/keycore/commit/594e936b8a7271f03519245665a4395ae2dcf51b) でCTest登録。受信容量4096B（暫定、テンプレートで変更可能）、pbuf全鎖検査、容量不足時の無変更ERR_MEM、BIO消費時のみtcp_recved、部分送信とWANT_WRITE、コピー済み暗号文のACK計数、異常時のsticky failure、detach時のバッファ消去を実装した。PCBのabort・pbuf解放・tcp_output・USB世代/接続期限・TLS破棄は外側の責務。TCP受信窓に対して容量不足となる構成は製品接続前に検査する。TLSライブラリのエラー値をテンプレートで受けるためホスト試験に実ライブラリは不要。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各1/1 PASS。受信分割・リング周回・容量不足再配送・受信窓更新・不正鎖/超過/EOF拒否・送信ERR_MEM/短い書込み・部分ACK/超過ACK・異常後の再接続を検証。実装blob 72fa24cc79566ff7a1f6adca7282b9c59c0ceb89、試験blob 2d7232c532280a741cb3854b1d88c86b6ecc9e82、模擬lwIP blob b635589e9b71d5aa2a5f4e0f7726cf8aef をGitHubと照合済み。全体CTest、固定版実lwIP/Mbed TLSの結合、製品ARM・実機は未実施。次は実TCPの所有・TLSハンドシェイク期限・USB世代とHTTP交換への接続。信頼登録なしのTLS成立をVerifiedHttpsに変換しない。Secureは引き続き無効。

## TLS接続世代・ハンドシェイク期限（2026-12-04）

[c3d4d34](https://github.com/hatolife/keycore/commit/c3d4d34c426e61f3edc0501e2c029dfb091f3549) で `keycore/auth/transport/manager_tls_link.hpp` を追加。[db0dfa6](https://github.com/hatolife/keycore/commit/db0dfa631d226f19c68448d53439998f34ebddd9) 局所試験、[7aaa818](https://github.com/hatolife/keycore/commit/7aaa81802cc0bdc6240b6f21200699a90fe7fa4f) CTest登録。既存TLSアダプターを参照し、内部のUSB/管理モード/個体信頼登録世代を拘束する。非ゼロの信頼世代は信頼済み登録処理から供給する前提であり、TLS成立をクライアントの信頼証拠にしない。暫定5秒のハンドシェイク絶対期限、時計逆行、USB/モード/信頼世代変化、TLS失敗・不整合でTLSを破棄する。既存HTTP交換の期限は維持する。外側がPCB破棄と論理チャネル失効通知を担当する。

GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各PASS、TLS模擬型でゼロ世代、二重開始、未成立/異常成立、各世代の失効、タイムアウト境界、時計周回・逆行、起動失敗・切断を検証。実装blob a8c298a45708e128e0c30276f4912613905479c3、試験blob 7eccf115e8edaacfbbc34efc69964d614a11e077 をGitHubと照合済み。実TLS/BIO/HTTP合成、実個体信頼登録、全体CTest、製品ARM、実機は未実施。Secure有効化なし。次はTLSリンクと暗号文BIO・HTTP交換を単一TCP所有者で合成する。

## TLS/TCP単一接続所有の回帰試験（2026-12-04）

[a33a9b9](https://github.com/hatolife/keycore/commit/a33a9b9e) の `ManagerLwipTlsConnection` を対象に、既存BIO・世代境界を組み合わせた試験を追加。[d7a1ebf](https://github.com/hatolife/keycore/commit/d7a1ebf66a0f38a7ce814a768ed713ca3a57f629) で成立済みTLSの状態喪失を `authorized()` が発見した場合に即時TCP破棄・失効通知を行うよう修正した。修正前の回帰試験は失敗、修正後はGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各PASS。受信容量不足と同一pbuf再配送、受信窓更新、部分送信、close_notifyを模した送信のACK待ち、接続重複・別netif拒否、ハンドシェイク/終了期限、信頼世代失効、TLS状態喪失、リンク断、TCPエラー、close失敗、単一終了通知を確認。実装・試験・依存ヘッダーのblob SHAを照合済み。CTest登録済みだが今回の実行は個別コンパイル。TLSとlwIPは模擬型を使用し、固定版実Mbed TLS/lwIPとの結合・HTTP交換・個体信頼登録・USB/SS44製品・ARM/全体CTest/実機は未検証。Secureは有効化しない。次は実TLSとHTTP交換の接続、製品サービス統合。

## HTTPS待受・HTTP交換の結合（2026-12-04）

[7f4dc81](https://github.com/hatolife/keycore/commit/7f4dc81ba19d63e97dfb9018a849d38e33164cc0) で `ManagerLwipHttps` を追加。管理専用IPv4/netifの443番のみ待受し、既存ManagerLwipTlsConnection/BIO/ManagerUsbHttp/HTTP交換を再利用する。信頼済み個体登録の非ゼロ世代・USB世代・Secure管理世代の一致とTLS成立後にだけVerifiedHttpsとして既存HTTP受信枠を開く。信頼登録変更は待受・論理チャネルごと失効しRestrictedへ戻す。平文HTTPへの降格なし。WANT再試行は既存送信枠を再利用し、応答・close_notifyの暗号文ACKとTCP close成功後に、最新の送信許可を再確認して単回の応答完了通知を外側タスクに渡す。失敗・期限・世代失効時は成功通知しない。平文受信作業領域を毎回消去する。Serviceが信頼済みtrustGeneration/startTls/responseCompleteを提供し、BasicとHTTPSが同じPortを同時駆動しない契約とした。現段階はHTTPS単独アダプターであり、両モードの製品切替・証明書登録・サービス配送先は未接続。

ローカルGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanでmanager_lwip_https、manager_usb_http、manager_lwip_basic、manager_lwip_tls_connection各4/4 PASS。実HTTPチャネル/パーサー/交換を模擬lwIP/TLSと結合し、信頼登録なし・Basic・別netif・重複接続拒否、信頼世代変更、ハンドシェイク前の非処理、GET/CSRF付きPOST、分割受信/部分送信とWANT、ACK待ち、応答許可喪失、TCP close失敗、USB切断・期限切れ・単回通知を検証。変更前依存18ファイルと変更後3ファイルのblob SHAを照合。CTest登録済み（今回の試験は個別コンパイル）。固定版実lwIP/Mbed TLSとの合成・個体証明書の信頼登録・Basicとの切替・サービス実型/応答配送先・USB/SS44製品・最新ARM/全体回帰・実機は未検証。Secureの製品有効化なし。次は実型結合および共通モード切替/配送通知の接続。

## 固定版Mbed TLSによるHTTPS結合試験（2026-12-04）

[3861080](https://github.com/hatolife/keycore/commit/3861080e3f68ac441d412e4cd4b4c55364ffa2f7) で既存TLS試験スクリプトに `manager_lwip_https_mbedtls.cpp` を登録。公開上流アーカイブartifact 15703291719をGitHub連携から取得し、SHA256・固定コミット068ff080b369adfac81509f9b57b2afabaf82dc5・追跡ファイル・再帰サブモジュールを検証した。標準ホスト設定で静的Mbed TLSを自動生成する `MBEDTLS_DIR=/path/to/mbedtls sh scripts/test-manager-tls-host.sh` を実行。既存TLS単体と新規HTTPS結合をGCC/Clang C++14 ASan/UBSan付きで各2/2 PASS。試験とアダプターを計装、ライブラリは標準設定。試験鍵は一時生成。

実Mbed TLSクライアントによる証明書/ホスト名検証、実サーバー・既存BIO・HTTP交換、有限の模擬TCP送受信窓（WANT・分割）、GET応答から取得したCSRFで別TLS接続のPOST、close_notifyとACK後の単回完了、誤信頼アンカー/ホスト名拒否、応答ACK保留中の信頼喪失とRestricted化を確認。既存依存18ファイルと追加/更新2ファイルのGit blob SHAを照合。実lwIP/USB、製品証明書登録、Basic/Secure切替とサービス配送先、ARM・全体回帰・実機は未検証。Secure有効化なし。

## Basic/Secureの共通通信所有と配送完了（2026-12-04）

[9b2df5d](https://github.com/hatolife/keycore/commit/9b2df5dccf49e189eddade976032b6afd74d57b5) で `ManagerLwipTransport` を追加。単一ManagerUsbHttp/HTTP交換を共有し、物理モード選択に応じて80番または443番の片方だけを駆動する。既存ポートの単独利用を維持し、共通切替時はTCPのみ停止するdeactivateを提供。モード世代変更、USB世代/アドレス変更、個体信頼世代変更で旧待受・接続・論理チャネルを失効。信頼喪失時のBasic自動降格なし。Basic側も全ACK・TCP close成功・最新送信許可の確認後にだけ成功を通知するよう修正。オプション完了通知は外側タスクで単回処理し、既存Basicサービスのコンストラクターは互換。両経路のresponseCompleteは共通Serviceへ配送するが、製品の操作予約/永続化への接続は0024の責務。

ローカルGCC/Clang C++14 ASan/UBSanでmanager_lwip_transport、manager_lwip_basic、manager_lwip_https、manager_usb_http、manager_lwip_tls_connection各5/5 PASS。単一待受、Basic→Secure→Basic、送信途中切替、旧CSRF拒否、接続番号の単調性、TCP close失敗、異常終了の遅延通知、信頼/USB/IP失効・物理再選択を検証。固定版実Mbed TLSスクリプトも自動ビルドから各2/2 PASS（実TLS＋模擬lwIP）。変更前依存20ファイルと変更後4ファイルのGit blob SHAを照合。CTest登録済み、全体CTest・実lwIP/USB・製品信頼登録とサービス結合・ARM・実機は未検証。Secure製品有効化なし。次は実型・製品ネットワークポートの結合と応答通知の実サービス配送。

## 固定版実lwIP/TLSループバック（2026-12-04）

Pico SDKの固定gitlink `0a0452b2c39bdd91e252aef045c115f88f6ca773` のlwIPソースを生成専用Actions run 47251607348、artifact 15803320506から取得し、SHA256とGit revision・追跡ソース状態を確認した。実lwIPのNO_SYSループバックによりTIME_WAITによる80番再待受失敗を再現し、SO_REUSEによる再待受とTLS受信容量のTCP_WND以上への制約を [7fe0828](https://github.com/hatolife/keycore/commit/7fe0828) で追加。Pico Basic評価用ステージのSO_REUSEも有効化した。実ライブラリ試験は [4578c6b](https://github.com/hatolife/keycore/commit/4578c6b) に登録。ローカルGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで既存TLS単体・模擬TCP結合・実lwIP/TLS結合各1/1、計6/6 PASS。lwIP Cコードも計装、Mbed TLSは固定版通常ホストビルド済みライブラリを指定した。BasicステージPython 2/2 PASS。実TCP経由のBasic/HTTPS/CSRF POST、誤証明書・誤ホスト名、信頼失効、80/443再切替を確認。USB物理通信、個体信頼登録、Secure製品有効化、サービス配送先統合、更新後ARMは未検証。

### 2026-12-04 評価ARM生成
- TIME_WAIT修正後のd7a1ca2のPico Basic NCM評価生成（run 47253837657）はFlash 559616 B、静的RAM 123676 B。生成時の実lwIP tcp.cにSO_REUSE=1を確認。
- 共通ルーター接続後の64252b9（run 47254782993）はFlash 560128 B、静的RAM 123764 B。UF2 SHA256と対象コミットを照合。実USB、Secure製品と個体信頼登録、実行時最大RAMは未検証。

## 2026-12-04 実TLSでの所有者認証・保存庫接続

固定版Mbed TLSをReleaseでローカルビルドし、`manager_lwip_https_mbedtls.cpp` に認証・解除ルートを結合（7eb5224、試験include登録da6ba13）。一時証明書を用いた実TLSの複数接続・同一論理チャネル上で、未認証解除拒否・誤パスフレーズ・ログイン・明示解除/ロック・信頼失効時の所有者/鍵失効を確認。GCC/Clang C++14 ASan/UBSan各PASS。TCP/lwIP受信と永続ストアは模擬。実USB・個体信頼の登録・実Flashアンカー・製品配線は残る。

## 2026-12-04 NCM・保存フックの複合ステージ生成

stage-tinyusb-save.pyに明示的な--with-ncmを追加。既存の固定版NCMパッチを再利用し、非重複の変更対象と両方の元blobを検査してから単一作業ツリーへ適用する。元ツリーと従来単独ステージの挙動を維持。模擬ソースで保存ステージ5/5、NCMステージ2/2 PASS、変更2ファイルのGit blob SHA一致（8c9241c、8bb031b）。実固定上流での複合生成、SS44製品NCMとHID排他、乱数源・USB配線、ARM・実機は未確認。build-auth.shの未対応構成拒否は維持し、Secure製品有効化なし。作業中。

## 2026-12-07 Secure初回登録・認証排他の結合

- f5d008a: 真正なVirginを信頼済み内部ストアが検証した場合に限り、VerifiedHttps/Secureで初回登録専用予約を生成。一般書込み/再認証とは区別し、新規物理承認・FIDO/読取り/書込み排他を要求。
- 03ee9c7: 初回登録HTTPルート。準備応答配送、新規物理承認、パスフレーズ入力、復旧キー一回配送、再入力照合、別の物理承認、確定要求の配送を要求する。HTTP内で初回保存せず、外側の信頼済み書込み実行区間へ渡す。接続/FIDO世代/期限/応答配送失敗で破棄、結果不明時は再試行しない。登録成功でログイン権限を発行しない。
- 60acf56: 実PBKDF2/HKDF/AES-GCM/HMACと既存ペア保存を用い、登録、再起動、誤入力の試行数保存、ログイン、独立の保存庫解除、復号、ロック、配送失敗/切断による失効を結合。保存庫破損時の所有者画像読取り拒否も確認。
- 06dd3fa: ログイン/解除の試行消費・資格情報照合を共有Coordinatorの認証専用即時排他に拘束。物理承認・一般書込み権限は発行しない。既存試行ID/論理チャネル/世代と一致する内部操作のみ許可し、FIDO/書込み予約等との競合を拒否。認証プロバイダーは同一Coordinatorを必須とする。
- 検証: GCC/Clang C++14 ASan/UBSanでmanager_write_coordinator、manager_http_enrollment、manager_paired_enrollment、manager_owner_store合格。固定Mbed TLSコミット068ff080b369adfac81509f9b57b2afabaf82dc5（取得artifact 16040513334、ZIP SHA256 9a20f10c43320d04a73f6828146d52721d6dae3019c53f2538c521fa0448bf41）からローカルRelease生成。manager_tls_mbedtls/manager_lwip_https_mbedtlsもGCC/Clangで合格。ライブラリ自体はサニタイザー未計装。新登録ルートの通信/Flash/アンカーは模擬、既存ログイン/解除は実TLSと模擬TCPで回帰。実lwIP、製品ARM、全体回帰、実機は今回未実施。
- 残り: 個体証明書の別経路信頼登録、独立した耐巻戻しペアアンカーと真正な初期状態の根拠、製品Flash排他/乱数源、SS44物理承認・TLS実配線、登録/復旧UI、操作別予約と再認証の統合、RP2040 KDF時間とRAMピーク。通常ログイン/解除の即時排他は既存書込み予約を保持した操作別再認証の代替ではない。製品Secureは有効化せずBasicへ機密操作を降格しない。

## Secure所有者UI・個体照合・操作別再認証の結合

- 4dd1c3e: Secure限定の初回登録、復旧キー表示/再入力確認、二段物理承認、確定結果照会/取消、ログイン/ログアウト、保存庫解除/ロック画面。既存CSP/CSRF/同一オリジン/配送検査を利用し、Secureページは登録・認証・解除の11経路だけを登録する。失敗時の自動再送なし、秘密入力/所有するバイト配列の消去、画面失効時に操作を停止。ブラウザやOS側の全コピー消去・本体の即時失効を保証しない。明示ログアウトと本体期限/切断を使用する。
- b3e5ea9: HTTPSの静的HTML分割配送を既存Exchangeへ接続。5,120B応答枠を維持し、実Mbed TLS・模擬TCPで全HTML/CSRFを配送後、同一論理チャネルのログイン・解除・ロックを確認。従来の分割非対応Serviceも維持。
- bb4f96f: 別経路で確認された個体ID・証明書DERのSHA256・登録改訂と実ECDSA鍵ペアを照合するManagerTlsIdentityGate。誤個体/証明書/鍵、旧改訂、未確認を拒否。再接続時も証明書指紋を照合し、不一致・TLS開始失敗で失効する。外部の登録根拠・永続改訂の真正性/巻戻し拒否と証明書/鍵の所有・不変性は呼出し側の責務。OS/ブラウザへの信頼登録を証明するものではない。
- 3c476fe: 元の書込み予約に一致した操作別再認証の間だけ、予約・元の期限・物理承認を維持した共通排他を取得。別接続/用途/対象・FIDO/同時処理を拒否。実KDF/試行数保存と接続し、誤認証や許可失効で元の予約も破棄。成功時も実操作は別の単回許可を消費する。一般操作の再認証用HTTP/UIの発行経路は未接続。
- 3920814: Secure Context外では秘密入力欄も無効化。既存の配信側Secure/VerifiedHttps強制は維持。

検証: GCC/Clang C++14 ASan/UBSanで所有者ページ/共通Coordinator/所有者ストア/初回登録HTTP/ペア保存/実TLS単体/HTTPS結合を各合格。固定版Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5（前回取得16040513334）使用、ライブラリ本体はサニタイザー未計装。Clang共通CTest113/113、SS44既定30/30、拡張5/5、Node生成画面・CSP同期合格。変更blobを試験済みローカルと照合。新UIはNode模擬DOM、TLSは実ライブラリ/模擬TCP、保存は模擬Flash/アンカー。全体Python/ブラウザ/実lwIP/実機は今回未実施。追加ストア試験では従来の16枠模擬ログが満杯になったため、新規シナリオを独立した模擬ログで再試験。製品保存容量変更なし。既存SS44評価版のARM回帰生成 [47852718412](https://github.com/hatolife/keycore/actions/runs/47852718412) を要求（3920814相当、artifact-build 4247bfd）。生成時点で成否未確定。

残り: 独立復旧キーを用いた認証再設定のHTTP/画面（試行数永続化を含む）、操作別再認証の製品操作発行、別経路の個体信頼登録・失効/更新、耐巻戻しペアアンカー・個体鍵/証明書の製造/保護、実Flash許可/乱数/SS44モードとTLS配線、KDF時間/RAMピーク、実USB/ブラウザ/実機。新Secureページ/個体ゲートは製品に未登録。Basicへの機密操作降格は禁止する。

## Secure独立復旧キーによる認証再設定・個体証明書RAM生成

- d2b3596: 登録済み最新所有者ストアを前提とする復旧専用予約とHTTP経路。二度の新規物理承認、論理チャネル・接続/FIDO世代・期限・配送を拘束する。復旧試行数消費と最終確定はいずれもHTTP応答配送後の外側writeReady/writePermitted区間で実施する。復旧開始時に所有者とManager/機密機能鍵リースを失効し、復旧処理の間はログインを停止する。試行数は復旧専用で通常の所有者試行数から独立。新復旧キーは一度だけ配送し再入力を照合する。保存結果不明時は同じ実行中の復旧を停止する。
- c0db855: Secure所有者画面に復旧準備、旧復旧キーと新パスフレーズ、試行結果照会、新復旧キー取得/再入力、二度目の物理承認と保存結果照会を追加。復旧専用7経路を限定ルート表に登録。全ルート未接続のページは配信しない。自動再送なし。旧復旧キーは保存完了まで保管するよう案内。正常復旧で自動ログインしない。
- f0f396d: 復旧開始時の両鍵リース消去、Flash許可拒否、期限切れ、別チャネル、復旧キー配送失敗と再配送拒否を実Mbed TLS暗号・模擬ペアFlashとアンカーで確認。
- fe8fc23: 実Mbed TLSと模擬TCP/所有者RAM比較交換ストアを使い、複数のTCP交換にまたがる復旧、二段物理承認、試行数、再ログインと保存庫解除を確認。実Flash試験と区別する。
- f1f2807: 個体別P-256鍵、非CA自己署名証明書、SHA256署名、IP SAN、digitalSignature/serverAuth、乱数シリアルをMbed TLSでRAM内生成する候補。明示許可・信頼済み乱数・有効期間を要求し、失敗後の候補消去、生成済み候補の差替え拒否、公開証明書と指紋だけの取得、個体照合Gateを介する接続を実装。SS44管理IP 192.168.7.1での実TLS、誤IPの検証失敗、異なる個体の証明書指紋、乱数異常をホスト検証。試験有効期間は製品既定値ではない。独立信頼登録や永続鍵保護、OSへの証明書登録は未実装。

検証: GCC/Clang C++14 ASan/UBSanでmanager_paired_enrollment（復旧HTTP/追加負試験含む）、manager_http_owner_ui、manager_lwip_https_mbedtls、manager_tls_mbedtls各PASS。固定版Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5、ライブラリ本体未計装。Clang共通113/113、SS44既定30/30、入力拡張5/5、Node模擬画面と生成CSP同期PASS。追加ペア試験を一度実行時間上限で分割し、GCC/Clang両方の成功を確認。変更blobをローカル試験結果と照合。前回ARM回帰生成 [47852718412](https://github.com/hatolife/keycore/actions/runs/47852718412) 成功（3920814相当、artifact 16076196541、ZIP SHA256 dcb24d975f71c80277f3d247d1cb6bda076d01b07664b05e3551ee5516dc3a63、Flash 753920/999424B、静的RAM222892/270336B、境界2945ブロック・UF2チェックサムPASS）。新規復旧・証明書生成は未選択の製品経路なのでSecure ARM成功を意味しない。

残り: 独立した個体証明書確認・信頼登録/失効、永続鍵保存と信頼済み有効期間の供給、耐巻戻しペアアンカー（通常RP2040 Flashのみでは代替しない）、実Flash/乱数/USB/TLS配線、操作別再認証の発行経路、製品ARM・実行時RAM/KDF時間・実ブラウザ/実lwIP/実機。認証再設定は同じDEKの再ラッピングで最新の認証済み画像に対する旧資格情報を拒否するもので、物理的な旧Flashコピーや漏洩済みDEKを失効させるものではない。全データ再暗号化は独立操作として残る。製品Secureを有効化しない。

## 2026-12-08 個体TLS鍵の暗号化初回保存と独立登録署名の評価

- 67eb27a: ManagerTlsIdentityStoreは既存ManagerOwnerAnchoredLogとVaultDataのHKDF/AES-256-GCMを再利用する。専用保護鍵・MAC鍵・独立アンカーを外部契約とし、個体ID/登録改訂/証明書指紋/独立登録確認/真正なVirgin/物理承認を含む許可に拘束する。KCTI v1平文1336B、KCVD外側1397B、256Bページの認証付きログ1536B/領域。秘密鍵DERはSecretBuffer内部のみ、公開鍵取得APIに秘密鍵を追加しない。初回保存のみで更新/失効は未実装。復元は空の候補に限定し、認証暗号・個体/改訂/指紋・鍵ペアを再照合する。結果不明では同一インスタンスを停止し、再起動後も独立アンカーで確定した画像だけを採用する。
- 494785d: 独立登録局P-256公開鍵によるKCTR v1（52B、個体ID/登録改訂/証明書DER SHA256）のECDSA署名検証と、公開証明書指紋を独立確認値と照合して署名対象を作るオフラインCLI。真正性と最新性を分離し、現用登録情報は独立した信頼済み経路から渡す。参照実装であり、登録局方式を製品必須とする決定ではない。CLIは証明書構文/PC信頼ストアを検証・変更せず、原本/出力を上書きしない。
- 89d53ea: 保存途中の許可/登録記録失効を全確認境界で拒否し、復元後の最終確認で失効した候補を破棄する試験。既存test-local.shのファイルモードを元に戻した。

検証: 固定Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5を使用し、GCC/Clang C++14 ASan/UBSanでmanager_tls_mbedtls各PASS。実ECDSA署名を保存/復元確認に接続し、誤登録局・誤個体/改訂/指紋/保護鍵、初回許可拒否、8書込み中断位置、許可/登録記録の全確認境界、復元失効、結果不明（旧/新アンカー両方）、認証済み画像破損/空Flashへの物理巻戻しを検査した。独立アンカーが現用のままの場合の拒否であり、アンカー自体の巻戻し耐性は模擬に依存する。再起動復元鍵による実TLS/IP SAN検証PASS。Python CLI 3/3、Clang共通113/113、SS44既定30/30、SS44拡張構成35/35 PASS。暗号ライブラリ本体は未計装、Flash/アンカー/TCPは模擬。変更blobを照合。前回ARM回帰生成 [47856557967](https://github.com/hatolife/keycore/actions/runs/47856557967) 成功（e40f3ad相当、artifact 16076703191、ZIP SHA256 6e0cb0c6192663eb31342957929f7ee7739b3ca8df9fe0f05c995a0de54cbfd4、UF2 SHA256 c1111e230ba75d8e94ae9a1c63687a6c412c7d0a9e75ee8c00c65eb7c3010551、境界2945ブロックPASS、Flash753920/999424B、静的RAM222892/270336B）。今回の未選択Secureヘッダーは製品ARM未検証。

残り: 信頼済み個体指紋の取得/PCへの登録経路とその失効、登録局鍵を使う場合の真正な初回固定と最新改訂管理、TLS専用保護鍵/用途別MAC鍵の実機保護、真正なVirginと耐巻戻しアンカーの実装、実Flash割当/排他/乱数、証明書有効期間/更新、操作別再認証発行、SS44 Secure製品接続とARM/実行時スタック・RAM評価/実機。現行RP2040通常Flashだけを独立アンカーとして代用しない。追加ハードウェア等の選択は未決定で、機密機能の有効化条件を緩和しない。独立して進められる負試験・乱数・RAM評価は並行可能。

## 2026-12-08 M4〜M6の能力別再編

RP2040で成立する共通実装、認証・通信・保存の結合と評価はM4に残す。独立したデータ最新性・長寿命巻戻し防止は0092 (M6)、RP2040外部アンカー候補の成立性は0098 (M4)、RP2350固有のSecure Boot/TrustZone/OTP鍵保護は0093 (M5) で追跡する。対象チケットの実装・検証を継続し、未成立条件の代用やBasicへの降格は行わない。既存条件を満たさない製品有効化は未達として記録する。

## 2026-12-08 M4/M6の完了境界

[0089の担当区分](0089-expansion.md)に従い、0092に直接依存する製品有効化・実保護Store接続・当該製品実機受入のみ[0114](0114-anchored-product-activation.md)へ移管する。本票の非依存実装・評価・必要ARM/実機試験は継続する。既存保護条件を緩和せず、評価構成を製品合格と扱わない。移管は本票の完了を意味しない。

## 2026-12-10 保護ストア内の個体鍵をHTTPS接続層へ接続

保護ストアから復元した鍵と証明書を、既存HTTPSサービスが使う専用TLSインスタンスへ接続するアダプターを追加。外側の保護鍵使用許可と独立経路の現用登録照合を要求する。他のTLSオブジェクト、異なる登録世代を拒否。信頼喪失を観測したら世代を無効にし、旧通信を閉じてから鍵を解放する。同一登録世代を再利用しない。

固定Mbed TLS 068ff080のGCC/Clang厳格警告・ASan/UBSanで、署名付き登録の検査、暗号化された試験ストアからの鍵復元と実TLSハンドシェイク、失効を検証。TLS関連回帰は各5件、計10件合格。Flash・独立アンカーは試験用。基板側への配置、製品の鍵／証明書配備と独立アンカーの実装、OATH／復元の通常版有効化は未完了。既定は変更しない。

## 2026-12-10 製品向けHTTPS通信の合成と終了順序

明示選択の製品用Secureページ、共通HTTPチャネル、保護ストア側が所有するTLS、NCM側の通信を合成するランタイムを追加。評価用ページの誤選択はコンパイル時に拒否する。信頼失効時は旧チャネルの終了処理を先に届けて鍵を解放し、復元の遅延書込みを続けない。Basicへは暗黙遷移しない。OATHのチャネル終了は既存ルーターへ伝達し、セッションの片付けを重複実装しない。

GCC/Clang C++14厳格警告・ASan/UBSanで通信切替試験が各合格。拒否構成のコンパイル検査と共通HTTPS/OATHページを含むCTest 3件も合格。模擬lwIP/信頼での合成試験であり、前項の実Mbed TLS試験と区別する。実ハードの保護基盤、署名付き登録の物理供給、製品ポートの基板配線・通常有効化は未実施。既定は変更しない。

## 2026-12-10 保護ストアから製品HTTPSランタイムまでの一括テスト

署名付き現用登録で暗号化保護ストアからTLS個体鍵を復元し、製品向けRuntimeとSecureページを通して、ホスト名を検証する実Mbed TLSクライアントでHTTP GET/POSTを実行した。応答送信中に登録を失効させ、TCP配送確認前の要求は成功通知せず失敗を1回だけ通知すること、旧ページの終了通知、TLSと待受の閉鎖、Restrictedへの復帰、同一登録世代の再利用拒否を検証した。

固定Mbed TLS 068ff080のライブラリをローカル生成し、GCC/Clangの厳格警告・ASan/UBSanでTLS関連回帰各5件（計10件）合格。Flash・独立アンカー・TCPドライバと所有者APIの操作内容は試験用。実Mbed TLS・登録署名・保護Store・製品ランタイムを接続したホスト試験であり、実lwIPドライバ／USB／基板上の接続や製品への鍵配備ではない。通常版は有効化しない。

## 2026-12-16 個体証明書とPC側の失効・更新

- 固定版Mbed TLSで毎回新規生成した自己署名証明書、別鍵のKCTR署名と公開情報だけをPCへ渡し、実装間の52 B一致・署名・用途・有効性を照合。公開登録局鍵を証明書自身から推定しない。
- [PC側の登録と検査](../docs/external-client-feasibility.md)を追加。二つの独立ピン、現用改訂、正確なIPv4と用途、時刻巻戻し・有効期間・解除済み借用を検査。通信中の失効で応答を利用側に渡さない。専用クライアントCAと個体ピンによる実TLSループバックで確認した。
- GCC/Clang・固定Mbed TLS・lwIPのテストとPython 8件合格。実個体での独立照合・信頼済み時計、権限の製品永続化と信頼根の永続保護は未判定。

## 2026-12-16 Secure保存個体の時刻失効

- 固定Mbed TLSの証明書時刻・登録改訂・独立時刻世代のすべてを復元時、TLS確立前後、通信中に確認。時刻失効時は許可を先に落とし、TCP/論理チャネル・所有者・予約を閉じてから候補鍵を解放する。未同期、期限外、TLS応答ACK待ちの失効、同期復帰でも旧登録が復活しないことを検証した。
- scripts/test-manager-tls-host.sh（GCC/Clang、ASan/UBSan、実Mbed TLS・lwIPループバック、模擬Flash/独立時計・個別試験の模擬TCP）とPC登録・クライアント試験が合格。通常SDK設定のM0+用Secure時刻検査とPaired開始は各4 Bの常時拒否、Mbed TLS未解決参照なし。分離評価用のPairedリンク専用ELFはtext 71,660、data 1,368、bss 376 B。実機の時刻信頼、実鍵運用、製品到達性を示すものではない。
