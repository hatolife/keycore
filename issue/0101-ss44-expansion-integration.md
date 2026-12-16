# 0101 SS44追加機能の製品統合

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 作業中
進捗: M4入力・設定・通信の評価、両SS44の再生成・照合を完了。実機は0113に保留。既定切替は0082、独立保護方針保存は0114。

目的: 0019の初期共通UF2完了後に残るボード側の製品配線を担当する。既存初期構成の回帰を維持する。

## 完了条件

- [ ] 0024/0025/0028/0031とSecure実通信、所有者認証、共有Coordinator・追加保護設定・実保存を接続する。Secureの有効化条件を緩和しない。
- [x] 0058/0063の追加設定許可・FIDO方針・保存操作を0100と連携し、物理承認・保存・認証・USB世代の排他を統合する。
- [x] 0082のKCH/KCHI v2・履歴・プロファイル、0099の追加移行、追加入力モジュールのボード側配線・左右同期・保存互換を統合する。共通実装を重複作成しない。
- [x] 0022の追加製品回帰・必要なARM/領域検査を実施する。実機は[0113](0113-m4-hardware-acceptance.md)に集約。

0019の初期構成の結果・未完了履歴を継承する。実機・追加機能は未完了。

### 2026-12-08 Secureページ・OATH専用鍵・明示解除の統合

- 9c5b580: Secure所有者ページのOATHルート許可リストが新しい割当一覧を拒否していた不具合を修正。必須5経路を維持し、実ルートが割当一覧を提供する場合だけ第6経路を登録。通常所有者ページ・旧評価構成・未知のOATH API・未信頼接続は拒否。実Secureページ/Router/OathManagerHttpRoute/Service（保存庫・その他所有者ルートは模擬、UI描画は別試験）でGCC/Clang C++14 ASan/UBSan 2/2 PASS。
- e15f733: OathVaultKeyを追加。暗号乱数由来の32B所有者ルート鍵をHKDF-SHA256のPRKとして、固定ラベルKeyCore/OATH/v1/vault-key（NULなし）・保存庫ID16B・物理レコードID LE32をinfoに使用し32BのOATH用鍵を導出。ルート鍵の露出・同一用途での直接流用を避ける。ルート鍵侵害に対する独立性を保証するものではない。既存評価用の直接鍵モードは自動移行しない。実Mbed TLS 3.6.5既設共有ライブラリ（固定版宣言に合わせた局所ABIヘッダー）でPython独立HMAC期待値照合・個体/レコード変更・誤鍵・Managerと物理キーの同一保存庫利用、既存サービス回帰を各GCC/Clangで4/4 PASS。固定版スクリプトへHKDFを追加したが全実行は未実施。
- ca48f29: oath-prepare op7（1Bのみ）による用途限定解除を追加。明示構成済み・専用鍵ポリシー・永続割当Registry・Secure所有者ログイン・Manager解除・操作別再認証・新規物理承認が必須。最新の認証済み保存庫全体を検証し、OATH鍵だけを機能リースに保持。解除応答未配送中の物理取得を禁止し、配送失敗・5秒期限・ログイン/解除/FIDO/アクセス世代失効・チャネル終了時は未確定鍵を破棄する。鍵/解除世代はHTTP本文へ出さない。破損時は旧解除も破棄。GCC/Clang C++14 ASan/UBSanで実Secureページと模擬Storeを用いた試験2/2、manager service/bound registry/feature lease/physical OTP fence回帰8/8、計10/10 PASS。全変更ソースのblob照合済み。
- 未完了: ブラウザの明示解除・手動機能ロック・状態表示、実所有者認証/鍵ラップと専用保存庫の初回登録・再暗号化/復旧設計、個体信頼済みTLS・実保護Store・master.cpp/USB配線・実行資源・固定依存全体回帰/ARM/実機。暗号計算と局所認可合格を製品の独立アンカー成立とはみなさない。0056の機能解除既定無効を維持。0098/0092の採用・保証は未決定。通常版でOATHを有効化しない。

### 2026-12-08 用途限定解除・状態取得・手動ロックUI

- 7a19164: Secure所有者認証済みの `/api/v1/oath-feature-status` と `/api/v1/oath-feature-lock` を追加。専用鍵/割当対応サービスに限定。状態は1B（0:無効、1:ロック中、2:解除済み）、未確定解除はロック中として返す。Manager鍵解除なしでも所有者が手動停止可能。解除予約/未配送鍵/割当キャッシュを破棄し、機能鍵をロックする。状態確認で鍵の期限を延長しない。状態変更後の旧応答を拒否し、ロック応答消失時にも解除を復活させない。実Secureページ/Router/Service＋模擬StoreでGCC/Clang C++14 ASan/UBSan 2/2 PASS、変更4ファイルのblob照合済み。
- 23ebb6b: ブラウザの物理OTP解除を再認証準備と新規物理承認後の明示確定に分離。30秒の予約期限、取消、期限切れ・単調時計異常、応答消失時の再送禁止、状態再取得、手動ロック、パスフレーズ/応答バイト消去を接続。状態は最終取得時点と明記。新規oath_feature_ui.jsと既存oath_binding_ui.jsのNode.js試験2/2 PASS、JS構文検査2/2 PASS。組み込みHTMLの対象ソース置換・CSP SHA256再計算・取得内容照合済み。test-local.shに追加。正式生成スクリプト--check・全体回帰・実ブラウザは未実施。
- 現行SecureページはManager保存庫ロック時にOATHパネルを閉じる。ロック済みManagerから直接停止可能なAPIは完成したが、パネル外の停止ボタンは未接続。解除準備中の画面終了では確定せず、本体の予約期限/チャネル失効に従う。製品用鍵登録・独立アンカー付きStore・実Secure通信/master.cpp配線・実行資源・固定依存回帰/ARM/実機は未完了。通常版のOATH無効と既定機能解除無効を維持する。

### 2026-12-08 所有者画面の機能停止・認証付きOATH保存試験

- 0026f56: OATH選択ページの所有者画面に、Manager保存庫がロック中でも認証済み所有者が利用できる物理OTP状態取得・停止を追加。保存庫解除中は従来のOATHパネルを使用し、未対応サービスや通信失敗でも所有者操作を維持する。状態は取得時点と明記し、結果不明で自動再送しない。OATH非選択ページにはボタンを追加しない。生成ページ/解除UI/割当UI Node.js試験3/3 PASS。元ソース5件・生成スクリプト・旧生成ファイルのblob照合後、正式Python生成スクリプト実行・--check 2ファイル成功。変更5ファイルのテスト済みblob照合後push。
- f1e5381: tests/oath_anchored_registry.cppで実OathVaultKey/OathRegistryVault/OathBoundRegistryRecords/VaultAnchoredSnapshotStore/ManagerOwnerAnchoredLog/OathRecordOutputを接続。GCC/Clang C++14 ASan/UBSan 2/2 PASS（OpenSSL AES-256-GCM/HMAC-SHA256、既設Mbed TLS 3.6.5 HKDF、固定版宣言に合わせた局所ABIヘッダー）。1,792Bフレームの全書込み中断位置0〜1792を各コンパイラで検査し、確定前のコード非公開と再起動時の旧/新カウンター・割当整合を確認。アンカー確定応答消失の確定あり/なし、誤鍵・無許可初回登録・Flash巻戻し拒否・削除時の割当消去も確認。OTP計算・Flash・アンカー・乱数・許可は試験用実装/模擬であり実機耐性の証明ではない。固定版Mbed TLS用test-manager-credential-host.shに登録したが同構成の実行は未実施。
- 並行実装のManagerPairedEnrollmentStore/ManagerPairedInitialPolicy/ManagerPairedLog/VaultPairedSnapshotStoreは所有者情報と一般データの一括確定を提供する。OATH専用DEKと領域を含む初回登録・DEK変更/復旧の整合保証は未実装。既存の一括確定処理を重複作成せず、同じ保護条件を維持して接続する。実独立アンカー(0098/0092)・製品鍵/実Secure通信・master.cpp配線・全体回帰・ARM・実機は未成立。通常版は機密機能を無効のまま維持する。

### 2026-12-08 所有者・一般保存庫・OATH保存庫の一括確定

- 7afd0fc: OathPairedData/OathPairedDataView/OathPairedSnapshotStoreを追加。KCOD v1固定長画像に独立暗号化した一般/OATHのKCVD画像を格納し、既存ManagerPairedLogのデータ側CASを共有する。片側更新は他方と所有者画像を保持し、保存庫ID/レコードID/次世代を検査する。初回暗号文生成・ルート鍵交換時の両保存庫再暗号化を追加。自動移行しない。試験2/2 PASS（実AES-GCM/HMAC/HKDF、模擬Flash/アンカー/OTP計算）。初回途中の電断、両方向の独立更新、旧世代、確定応答消失の旧/新復元を確認した。所有者画像はこの段階の試験では固定テスト画像。
- 76caee3: OathPairedInitialPolicyを実ManagerEnrollment/ManagerPairedEnrollmentStoreへ接続。既存の所有者資格情報・復旧キースロット生成と物理承認・復旧キー確認を再利用する。平文ルート鍵を候補へ保持しない。実ManagerRecoveryによる通常復旧はルート鍵を維持し、一般/OATH暗号文を変更しない。誤復旧キー確認・物理承認拒否・初回一括確定・旧/新復旧キー・新所有者パスフレーズによる解除・OATH割当維持を試験2/2 PASS。
- b21e58c: OathPairedTransitionImages/prepareOathPairedRekeyImages/OathPairedRekeyStoreを追加。実所有者資格情報と既存ラッピングを使用して新ルート鍵・新復旧キー・両暗号文の候補を生成し、ManagerOwnerStore::commitChangeの資格情報検証と全画像CASを共有する。保存世代不一致・無許可・途中書込み失敗後の旧画像維持・重複確定拒否・旧鍵拒否・新復旧キー・HOTPカウンター1と割当の維持を試験2/2 PASS。ルート鍵交換の候補生成と内部確定までであり、再認証/復旧キー確認/物理承認/排他/全リース失効を担う製品操作状態機械とHTTPは未接続。通常復旧と区別する。
- 試験は各変更時にGCC/Clang C++14 -O1 ASan/UBSan、OpenSSL AES-256-GCM/HMAC-SHA256、既設Mbed TLS 3.6.5 HKDF/PBKDF2（固定版API宣言に合わせた局所ABIヘッダー）で実施し、変更blobを照合後mainへpush。既存test-manager-credential-host.shのoath_anchored_registry試験を拡張した。固定依存の同スクリプト全実行は未実施。
- 資源上の注意: 試験構成の一般平文64B/OATH平文1536B、各暗号文61B増・KCODヘッダー8Bで複合データ画像1730B、Logのデータフレーム1792B。ホストGCC -Os -fstack-usage（非sanitizer、実テンプレート展開）でAnchoredStore::replace 16416B、OathPairedRekeyStore::commitChange 15712B、ManagerPairedLog::append 7696Bの個別関数スタックが報告された。コールチェーン合計でもARM測定値でもない。製品の一般保存庫を64Bに制限する意味ではなく、現構成を製品採用可能とは判定しない。大きな画像コピーと再帰しない固定作業領域への移動を検討し、ARMで最大スタック・RAM・Flash/消去寿命・通常入力への影響を評価する。利用可能なローカルARMコンパイラなし。実独立アンカー(0098/0092)、製品Secure通信、鍵/解除リース失効の配線、master.cpp・USB製品統合、固定依存全回帰/ARM/実機は未完了。通常版は機密機能を無効のままとする。

### 2026-12-08 USB世代と解除失効の周期接続

- OathCycleの走査前・走査後・通常送信直前・GET_REPORTで信頼済みUSB接続世代を検査し、切断と直接の世代変更で捕捉・配送予約・割当・共有認証・両解除鍵を失効させる。GET_REPORTは接続世代を明示的に受け取る。再接続時はSecure再開前に周期側で世代を観測する。残存押下は既存の全解放配送で処理し、通常送信を先行させない。
- OathCycleの変更本体を模擬Scan/Service/SessionでGCC/Clang C++14 ASan/UBSanの2構成で局所検証（切断、直接世代変更、走査途中、GET_REPORT先行、排他中、初回オフライン）。既存test_oath_cycle.cppの実Service/Lifecycle回帰に両解除失効・再接続・直接世代変更を追加したが、依存ソースを揃えた実試験は未実施。
- 0101の状態・親・所属は維持。0101/0089のメタデータを使った局所一覧生成/--checkと対象行の照合を実施。全チケットを含む正式なローカル--checkは未実施。
- 実独立アンカー、Secure通信・保護Store、master.cpp/USB実配線、資源調整、固定依存回帰・ARM・実機は未完了。機密機能の製品有効化条件を変更しない。

### 2026-12-08 複合暗号化画像のスタック削減

- OathPairedDataの構造検査を暗号化画像の書込み前に行い、複合画像の一時配列を除去。OathPairedRekeyStoreの世代・個体・レコード検査を直接参照に変更し、4配列の復号前コピーを除去。形式不正時の出力維持、次世代、個体、レコード、巻戻し・世代上限の拒否を維持。暗号形式・CAS・認可・真正性検証は変更しない。
- 新規oath_paired_data_codec.cppをtest-oath-host.shへ登録。変更した実Codec（依存先の型と非ゼロ検査のみ再現した局所ヘッダー）をGCC/Clang C++14 ASan/UBSanで2/2 PASS。一般64B/OATH1536BのGCC -Os -fstack-usage局所計測では旧encode関数1776B、新encode呼出し側64B、旧4配列を使う世代検査関数3520B、新呼出し側32B。インライン化や別関数のスタックは含まれず、総スタック・ARM・製品の実測値ではない。実RekeyStore全体の回帰、前回の実OathCycle回帰、固定依存スクリプト、ARMは未実施。
- チケット一覧は対象行を最新mainに合わせて更新し、局所メタデータで生成検査を実施。全件の正式--checkは未実施。製品用保護Store、Secure通信、master.cpp配線、その他の大容量一時領域、全体回帰・ARM・実機は未完了。

### 2026-12-08 平文スナップショットの生成スタック削減

- VaultSnapshot::encodeDisjointを追加。全レコードの許可リスト・長さ・非重複を検査してから出力を消去・直接構築する。失敗時は既存出力を維持する。出力内参照を利用する既存encodeは従来どおり別候補を使用する。AnchoredStoreの初回・更新およびOATH複合保存庫の初回暗号文生成で独立した出力へ直接構築する。暗号形式、許可、アンカーCASは変更しない。
- 実VaultSnapshot/SecretBufferヘッダー（元blob一致、既設Mbed TLS 3.6.5共有ライブラリのzeroizeを使用、宣言ヘッダーのみ補完）でGCC/Clang C++14 ASan/UBSan 2/2 PASS。形式一致、出力内参照、重複拒否、異常ID/長さ/NULL、空レコード、未使用領域消去、失敗時出力維持を検証。vault_snapshot_disjoint.cppをtest-manager-credential-host.shに登録。GCC -Os -fstack-usageで1536B構成のencode 1616B、encodeDisjoint 48B（関数単体、呼出し先を除く）。実保存庫統合試験、固定依存回帰、ARMは未実施。
- 状態・進捗・親・所属のメタデータ変更なし。局所2チケットの一覧生成/--checkと0101行照合を実施。全件の正式--checkは未実施。Secure通信・実保護Store・master.cpp配線・全体資源評価・ARM・実機は未完了。

### 2026-12-08 固定依存回帰・復号一時領域削減

- 64dca22: vault_data_detail::openScratchを追加。非公開の独立一時領域に直接AEAD復号し、認証失敗時には途中平文を消去する。公開openVaultDataは認証完了後のみ出力へコピーする契約を維持。AnchoredStoreの内部候補・OATH複合保存庫の鍵交換平文に適用し、Nバイトの追加復号候補を省略。
- 固定ソース8953b26（生成物16138520354）と固定Mbed TLS 068ff080（生成物16040513334）のSHA256を確認。test-oath-host.shのGCC/Clang計22/22 PASS（USB世代失効を含む）。固定版libmbedcrypto.aと差分を使用したmanager_vault_data/vault_snapshot_disjoint/manager_vault_anchored_snapshot/oath_anchored_registryの8/8 PASS、並行のペアLog変更反映後のoath_anchored_registry 2/2 PASS。全資格情報回帰は時間上限で中断したため全件合格とはしない。

### 2026-12-08 NCM世代と物理承認の製品統合準備

- efa91a0: ManagerNcmSyncedEpochをSS44のManagerNcm::Portへ接続。外側pollで同期したリンク世代に走査・承認・保存ガードを拘束し、resetとalternate再開がpoll間に完了しても旧許可を拒否する。同期時に共有Coordinator・所有者セッション・管理モードを失効させる。実TinyUSBリンク層と共有Coordinatorの回帰GCC/Clang C++14 ASan/UBSan 2/2 PASS（USB・ネットワークポートは模擬）。実NCMボード構成のARMは未実施。
- 0cf303e: ManagerPhysicalScopeを追加。従来のSettingsOnlyを既定として維持し、明示した評価構成のみ共通Coordinatorが物理承認を要求した対象を捕捉する。実Master走査/Coordinatorで所有者初回登録・復旧、削除、OTP機能解除/割当/出力、バックアップ取込みの承認を検証。再認証不足・承認不足・FIDO割込み・再利用・Basic/既定構成を拒否。GCC/Clang C++14 ASan/UBSan 2/2 PASS。製品のSecure有効化や保護Store接続は未実施。
- ソースfa21218（生成物16138573789、SHA256一致）のSS44追加機能構成で厳格警告・ASan/UBSanを用いたGCC/ClangのCTest各42件、計84/84 PASS。NKRO・Combo/Macro・One Shot/Key Override・履歴/プロファイル・一般Tap/Hold時間・FIDO物理承認・旧初期版の保存/復元を含む。最新main全体と変更後の実NCM/ARMの合格ではない。物理承認追加試験は並行変更されたAccess/Coordinator/Fenceの実blobを照合して実行。
- 0098は成立性評価完了、実独立アンカーの採用・実装は0092へ移管済み。0092に依存しない通常設定統合・Secure/共有認証の条件付き評価配線・資源削減・ホスト/ARM回帰を継続し、機密機能を有効化しない。0092依存の実保護Store/製品有効化と0113の実機は別途追跡する。0101は実通信・追加製品統合・資源/ARM回帰が残るため作業中を維持する。

### 2026-12-08 M4統合ARM・固定依存通信回帰

- artifact-build fea07b0（main 22bc5dfを基準）の生成専用run 47997698191が成功。ソース生成物16139132731とUF2生成物16139574722を取得し、SHA256・ソースリビジョン・変更4blobを照合。GCC/Clang C++14厳格警告・ASan/UBSanによるSS44追加機能CTestは各43件、計86/86 PASS（前回84件を更新）。履歴復元・電断境界を含む。
- 同一ソースのtest-manager-tls-host.shで固定Mbed TLS 068ff080をローカルビルドし、実TLSサーバーと模擬TCP上のlwIP HTTPS接続のGCC/Clang計4/4 PASS。実lwIPループバックは固定ソース未取得のためSKIP。製品TLS・USB実機は未試験。
- ARM GCC 13.2.1、NKRO/Combo/Macro/One Shot/Key Override/compact history/16KiB・8KiB stack構成。UF2実ペイロード762880B、Flash予算999424B、余裕236544B（76.332%使用）。SHA256SUMS一致、正式verify-history48-update --compact-historyで2980ブロック境界検証合格。RAM割当セクション237596B/270336B、リンク上のヒープアドレス範囲24544B、core0/1スタック予約8192/16384B。2748関数のスタック報告で無制限動的フレーム0、最大個別フレーム6792B。コールチェーン・実行時high-water・Secure追加時の資源保証ではない。
- M4通常構成であり、Secure/OATH機密機能の製品有効化を行っていない。0092と実機を待たず継続できる実通信評価配線・追加機能の最終統合・全資格情報回帰・資源計測が残る。現在のmainは試験対象より先行しており、最新main全体合格とはしない。

### 2026-12-08 共通通信枠・固定版実lwIP回帰

- 03415e1: ManagerLwipPageServiceでBasic/Secureページを単一Access・HTTPチャネル・ManagerLwipTransportに接続するための境界を追加。GETで論理チャネル/モード/信頼世代を拘束し、API・応答許可・完了通知・失効を同じページへ配送する。旧信頼世代・旧要求・旧チャネルの再許可/誤配送を拒否する。ManagerLwipIdentityServiceは既存ManagerTlsIdentityGateと乱数源を参照しTLS開始を登録済み信頼世代に拘束する。既存BasicとSecureページ、共通認可の実装を複製しない。
- ソース生成物16140705996（e60cd9e、SHA256一致）で変更前blobを照合し、追加後のmanager_lwip_transport実Router・共通チャネル・模擬TCP/Trustの切替試験をGCC/Clang C++14 ASan/UBSan 2/2 PASS。実Mbed TLSのHTTPS回帰でも既存の個体信頼Gateを経由する試験に変更した。実製品のページ/所有者ストレージ・master.cppへ配線する前の接続層検証であり、Secure製品有効化ではない。
- 固定Mbed TLS 068ff080のローカルビルド済みlibmbedcrypto.aを使用し、test-manager-credential-host.shに列挙された23試験を各GCC/Clangで個別実行（OATHマクロは全試験に指定、C++14・厳格警告・ASan/UBSan）46/46 PASS。前回時間上限で中断した資格情報回帰を補完した。ソース生成物を基準とし、最新main全体とは区別する。
- bb80e20: 公開固定lwIPチェックアウトの生成専用workflowを追加。YAMLとsh構文検査合格。artifact-build 049c80dのrun 48000153414成功、生成物16140877884のSHA256・HEAD 0a0452b2・tree f0a99ea8一致、追跡ファイルの変更なしを検査。CIはソース生成のみ、試験はローカルで実施。
- 上記ソースと今回差分、固定版lwIP・Mbed TLSで正式test-manager-tls-host.shを実行。GCC/Clangの実TLSサーバー・模擬TCP上HTTPS・実lwIP/Mbed TLSループバック計6/6 PASS。lwIP本体もASan/UBSan計装。Mbed TLSは前回固定ソースから生成済みの静的ライブラリを再利用した。証明書は試験時に生成し、製品鍵を使用していない。実USB・製品用TLS設定・新規ARM生成は未実施。
- 0099は完了・実機0113へ移管済み。0101の0092非依存範囲は引き続きSS44製品評価用通信/認証/共有物理承認配線、通常設定最終統合、資源評価・最新ARM/回帰が残る。0092依存の独立アンカー・機密機能製品有効化条件は変更しない。全件のissue一覧をソース生成物と変更メタデータから正式生成し、現行READMEのblob照合後に0101進捗を変更して--checkを実施。

## 2026-12-08 M4/M6の完了境界

[0089の担当区分](0089-expansion.md)に従い、0092に直接依存する製品有効化・実保護Store接続・当該製品実機受入のみ[0114](0114-anchored-product-activation.md)へ移管する。本票の非依存実装・評価・必要ARM/実機試験は継続する。既存保護条件を緩和せず、評価構成を製品合格と扱わない。移管は本票の完了を意味しない。

## 2026-12-08 Tap Holdの選択式割込み方針

実機の高速入力で意図しないHoldが生じる指摘に対し、通常Dualキー用のTapOnPressを共通TapHold/DancePipelineに追加。既定HoldOnPressは変更しない。判定時間未満の別キー押下でTapを先に一度だけ配送し、先行キー解放まで新たなHold/Tapを確定させない。判定時間以上の長押し、既存取消、レイヤー解決、Tap Dance独自の判定を維持する。設定変更はidle時だけ。素早い修飾/レイヤーの組合せでもTapになるトレードオフがあるため任意選択の候補とする。QMK同等のバッファ付き判定は未実装。

共通keyboard/tap_dance CTest各GCC/Clang C++14 ASan/UBSan 2/2 PASS。閾値境界、文字順序、Layer Tap、時間周回、重複割込み、取消、idle時の設定変更、Tap Dance独立判定を確認。まだSS44/KCIX/Managerの設定・永続化は未接続であり、実際のキーボードで選択できる機能の完成ではない。既定のSS44製品挙動・物理承認・保護条件は変更しない。ARM・実機は未実施。状態は作業中。

## 2026-12-08 Tap優先のSS44設定・履歴統合

TapOnPressをKCIX v5として選択式に接続。offset7の上位bit=1でTap優先、下位7bitは従来の通常デバウンス0〜100ms。旧版1〜4はHoldOnPress、Tap優先無効時は従来の正規形を維持する。最大1112B、KCHI v2/KCH v2の容量は不変。C++/JS/Python検証を同じ条件に更新し、Masterの適用・読戻し・履歴候補・再起動復元に接続。KCIXなしの旧履歴では既定方針に戻る。Vial変換は推定で有効化しない。ManagerにHold優先/Tap優先の選択を追加し、既存の物理承認付きRAM適用と明示Flash保存を共用する。旧FWはv5拒否のため、復帰時はv5を含まない対応バックアップが必要。物理承認・Tap Danceの判定は変更しない。

GCC/Clang C++14 ASan/UBSanでSS44複合入力・可変長履歴各2/2、KCIXの単体/JS相互運用各合格。KCH/KCEのPython/C++相互運用は旧形式と新Tap優先形式を各合格。Node画面4/4・Codec合格、Python履歴文書6/6、Vial移行12/13合格（native decoder未指定で1 skip）。GCCの設定/履歴HTTPページ2/2合格。KCIX試験はSS44全拡張CMake/test-local.shにも登録。生成同期・issue一覧再生成/--check合格。ARM再生成、実WSL、実ブラウザ、実機入力感は未確認。高速修飾のトレードオフを明記し、通常版の既定は変更せず状態は作業中。

## 2026-12-09 Tap優先・Manager更新のM4計測版

main 221e36e35d0cfa7df3d7b0bde5e474ce3e59dcd8 の公開ソース1034ファイル（artifact 16227800977に今回の3コミットを適用）をGit blobパス集約値FNV-1a 64bit 788613b61f16b212でGit treeと照合し一致。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各12/12（共通keyboard/tap_dance/HTTP応答/Basic・History・Owner・OATH UI 7件、SS44全拡張のKCIX・複合入力・compact履歴・設定/履歴HTTPページ5件）。KCIX C++/JS、KCH/KCE Python/C++相互運用も両コンパイラ合格。0024のNode画面、実DOM・CSS/CSP試験も参照。全体回帰ではなく変更関連の回帰である。

生成専用[run 48184610603](https://github.com/hatolife/keycore/actions/runs/48184610603) のsource/buildジョブ成功。生成コミット3f278ea6a25080a5b2fe762ea360b541b09c69b9、main 221e36e相当。無関係な生成要求を維持し、対象ワークフロー1件のみ起動。artifact 16229465482、ZIP SHA256 257978f4b622a164cc80cceabdbb2097eaf149bbf4aec42b26d4894d0bed67e1、UF2 SHA256 d36ff5dceb7665e41715b4cf4e8f89fbc7d3578d7e730ba258a0a5287d46b002、ELF SHA256 28339954129569262703a8ad87033d2c2675f47a34096068d8dd509e0952870e。ローカルでZIP/UF2ハッシュ、KCH v2更新境界2973ブロック、ELF再解析/添付レポート一致・8/16KiB予約を確認。Flash 761088/999424B（76.153%）、ALLOC RAM 244440/270336B、ヒープアドレス範囲17700B。個別フレーム2758件、無制限動的0、最大6792B。前回計測版よりFlash13056B増加、静的RAM配置・ヒープ範囲は同じ。ランタイム安全予算・実機操作感は未確認。通常版の既定・独立アンカー依存機能の保護条件は変更しない。0073に評価候補を記録し、通常製品統合は作業中。

## 2026-12-09 選択式編集・区分切替を含むM4計測版

main 2bf4ac3ea86f437ab4278ecfccfe0ea300ed42c8 のソースartifact 16229958363（生成37e4e18599c8933d1b17cfbdf82c9db48f207d26、ZIP SHA256 4d8077b99da54dc443fca2fe564bbc7bea61a5aeddbd489e1a7b624d53ed6144、内部SHA256合格）を取得し、1034ファイルのGit blobパス集約値FNV-1a 64bit ef6ad18e9ea9c65eでGit treeと一致。GCC/Clang C++14 ASan/UBSanのSS44設定/履歴HTTPページ各2/2合格。Node関連画面/Codec 9スクリプト、Chromium実DOM・32表示条件、生成同期2件・issue索引検査合格。全体回帰・実HTTP/実機受入ではない。

生成専用[run 48190268677](https://github.com/hatolife/keycore/actions/runs/48190268677) 成功。artifact 16230627539、ZIP SHA256 b0ef1534e5c3bb024b654821c27b2c105354451206136c49f18a41dacc2be562、UF2 SHA256 9c34f3cd64727bef72dcabcd436222a1e592d5344e65219357188be23056af42、ELF SHA256 433771b85ccdef2b6f7faa518efd23eaf0dfbeeed3d1e548a694e8bd4bb8c846。ローカルでZIP/UF2ハッシュ、KCH v2更新境界3016ブロック、ELF再解析と添付レポート一致、8/16KiB予約を確認。Flash 772096/999424B（77.254%、前回比11008B増）、ALLOC RAM 244440/270336B、ヒープアドレス範囲17700B（両者変化なし）。個別フレーム2758件、最大6792B、無制限動的0。実機RAM予算・操作感・通常製品受入は未確定。0073の隔離評価候補を更新し、独立アンカー依存機能を有効化せず、状態は作業中。

## 2026-12-09 全入力拡張の回帰範囲拡大

- 7e7721e: test-local.shの全入力拡張構成を7件の限定実行から全CTestへ変更。履歴HTTP応答・OATHレコードの相互運用試験は一時ファイル経由とし、POSIX shで前段/後段の失敗を個別に検出する。正常系と各段の失敗・一時領域の削除を5ケースで確認。sh構文検査合格。変更済みスクリプトのローカルとmainのblob一致を確認。
- source artifact 16229958363（main 2bf4ac3相当、外側・内側SHA256一致）でGCC 14.2、厳格警告の共通139/139・既定SS44 42/42・全入力拡張49/49 PASS。KCH/KCE、KCIXの相互運用、履歴HTTP/OATHレコード相互運用およびChromium設定画面試験も合格。一括host実行は実行枠上限で既定SS44のCTest途中までだったため、既定SS44全件を別途再実行した。固定ソースの一覧生成・--checkと現行README blob一致を確認。独立アンカー依存機能・通常製品既定値の変更なし。全体完走、Clang/サニタイザ全件、ARM再生成、実機は未実施。

- 追加検証: Clang ASan/UBSan・厳格警告の全入力拡張49/49 PASS。一括host実行ログを再確認し、全3 CTest構成と相互運用、Node 21スクリプト完了を確認。残りの独立59コマンドを個別実行し58件合格。GnuPG 2.4.7のtest_history_backup_crypto.pyで混合方式の秘密鍵復号が一度失敗し、単独再実行6/6合格。原因未確定のため初回失敗を残し、全体完走とは扱わない。ブラウザ全件の追加試行は実行枠上限で結果未取得。固定上流、OpenPGP.js、全サニタイザ構成、ARM・実機の受入は未完了。

## 2026-12-09 サニタイザ全構成・ブラウザ回帰の補完

source artifact 16229958363（main 2bf4ac3相当）のC++ソースでGCC 14.2/Clang 17の厳格警告・ASan/UBSan付きCTestを全3構成で実施。共通139/139、既定SS44 42/42、全入力拡張49/49が両コンパイラで合格（計460/460、Clang全入力拡張は前回結果）。Vial履歴変換7/7、旧/可変長KCH/KCE、生成Manager履歴画面、OATHレコード、KCIX JS/C++相互運用も両コンパイラで合格。個別実行の集計でありtest-local.sh allの一括完走とは区別する。

Chromium/PlaywrightのConfigurator、キー配置、Vial、オンライン設定、台帳・設定・履歴・パスキー・復旧関連13スクリプトが合格。HTTP画面は模擬fetch 7/7合格、実Origin試験はhttp://keycore.test/へのナビゲーションがERR_BLOCKED_BY_ADMINISTRATORで停止し未完了。管理者ポリシーは変更しない。固定OpenPGP.jsが必要な独立復旧HTML・暗号相互運用、固定上流依存試験、ARM・実機は未実施。0031の混合暗号化間欠障害は鍵パスフレーズ未指定経路を修正し履歴往復60/60合格、明示鍵パスフレーズ経路は残課題。通常製品の保護条件・有効化状態は変更しない。状態は作業中。

## 2026-12-09 M4構成の独立スタック必須化

0050で既知のCTAPスタック不足リスク（個別6792Bに対して旧core1予約2048B）を踏まえ、可変長履歴を選択する直接ビルドで独立16/8KiBスタック指定を必須とした。CMakeでも生成リンカーの存在とヒープ・両コアの境界ASSERTを要求し、既定リンカーの誤選択を防ぐ。これは構成時の誤指定防止であり、実ELFの境界検査・実機高水位評価を代替しない。既存M4専用入口、旧初期版の既定、Flash予約・承認条件は維持する。READMEの旧生成例をM4専用入口に更新。

固定source artifact 16229958363の関連4ファイルの基準blobをmain d8f1b2fと照合。POSIX sh構文、test_runtime_stack_reservation.py 4/4、test_build_wsl.py 5/5、issue一覧再生成/--check PASS。未指定/無効スタック指定、CMakeのリンカー未指定・不存在・既定リンカー拒否、生成器の出力および旧構成を検査した。依存確認前の拒否と模擬ビルドの試験であり、新規ARM生成・実機試験は未実施。状態は作業中。


## 2026-12-09 最新M4入力拡張構成の回帰・再生成

main ec21b25001cd91b0019071b25f54d3c7dabb4313 相当（生成専用commit d4283a8adf9f134a918a7684f5d5d75a967d62db、[run 48242474622](https://github.com/hatolife/keycore/actions/runs/48242474622)）のsource artifact 16254806835を取得し、内側SHA256を検査。試験に使用したkeycore/・keyboards/は展開した最新ソースとdiff -qrで一致した。GCC/Clang C++14厳格警告・ASan/UBSan付きSS44全入力拡張構成CTest各49/49合格（98/98）。最新ソースでスタック予約4/4、WSL模擬5/5、Node設定画面2件、生成HTML・チケット一覧同期も再確認した。

同runはM4全入力拡張・KCH v2・独立16/8KiBスタック・実行時RAM計測版の生成のみを要求。他の.ci要求ファイルを維持し、差分を確認してpush。記録時点でソース生成成功、ARM生成進行中。通常版の既定化、実機RAM高水位、実通信、独立アンカー依存の保護要件は未変更・未受入。

## 2026-12-09 M4計測版の生成成果物確認

run 48242474622はソース・ARM生成とも成功。artifact 16255886105のUF2 SHA256 d2a3654b9842cce388edf1bad38b617f1635dbd8b05eaf132cd22e1c32b1f1e0 を照合。履歴48KiB予約領域検査3018ブロック合格。ELF・UF2資源集計は生成時JSONと一致。Flash 772608/999424B、ALLOC RAM 244440/270336B、ヒープアドレス範囲17700B、core0/core1スタック8192/16384B。独立スタック境界検査合格。実機高水位・通常製品有効化・実通信は未受入。この成果物はf4dd550のManager変更前。

## 2026-12-09 Manager修正後のM4計測版

[run 48249448119](https://github.com/hatolife/keycore/actions/runs/48249448119) はソース・ARM生成とも成功。生成コミットa49449ac8a7c45050bd3b2e271134e2c12ac3b1d（main 59644a1相当）、artifact 16259890094、UF2 SHA256 5d0a11342be77ffc5d254a257a63d4f39d3be6f7dbbcfacbf42cea9538bf12d4。48KiB更新境界3020ブロック合格、Flash使用量・ELF資源報告を再生成し一致。Flash 773120/999424B、ALLOC RAM 244440/270336B、ヒープ範囲17700B、core0/core1スタック8192/16384B。実機高水位・通常製品有効化は未受入。

## 2026-12-09 M4非計測版の再生成・全入力拡張回帰

[run 48256487490](https://github.com/hatolife/keycore/actions/runs/48256487490) は生成成功。main 2ae27cf相当の生成コミット0b54046aa15545255a60b01aa6afc586217ff087、artifact 16260774941、UF2 SHA256 7e3f4d25b28c5e507c4de0cfc09d80b0bea0f6690065eaf6c8c4abee5cf1591a。48KiB更新境界3083ブロック合格、UF2から再生成したsize.json一致。生成ELF報告はFlash 789248/999424B、ALLOC RAM 237636/270336B、ヒープ範囲24504B、core0/core1予約8192/16384B。非計測版のELF自体はartifactに未収録のためローカル再解析は未実施。

計測版/非計測版のsource artifact 16256964391/16260004291の内部SHA256を照合し、keycore/・keyboards/・configurator/が一致。Clang C++14 ASan/UBSan・厳格警告でSS44全入力拡張CTest 49/49、KCH/KCE・KCIX相互運用合格。今回のManager予約失敗時保護の変更前の全拡張結果であり、変更後は関連2試験のみ実施した。実機高水位・製品既定化・実通信は未受入。


## 2026-12-09 非計測版ELF再検査とホスト回帰

[run 48258746895](https://github.com/hatolife/keycore/actions/runs/48258746895) 成功。生成コミット333e070c6150981f60455e2e9840ba30e0ebad50、artifact 16261527874。外側ZIP SHA256 8cc3a443fd4ac7aac5adcd878e1cb6ea4df9e9a5c6ced89776ccc3810e22e0c4、UF2 SHA256 9475110872c42bb05a5af1d38a26669005b8ab2a65f98db431ba6557e16a8057、ELF SHA256 17d303ec285d7f7eb43519aa8023923c2f4768f640c1963fccbb0379670f0e97 を照合。履歴48KiB更新境界3087ブロック合格。UF2・ELF資源JSONを独立再生成し一致。Flash 790272/999424B、ALLOC RAM 237636/270336B、ヒープアドレス範囲24504B、core0/core1予約8192/16384B。非計測版の実行時高水位を示す値ではない。

同runのsource artifact 16261318748（外側・内側SHA256合格）へ直接生成修正・回帰登録を反映してGCC C++14厳格警告ホスト回帰を実行。共通139/139、SS44既定42/42、全入力拡張49/49合格。スタック予約事前検査の退行を修正後、直接生成10ケースと残りのホスト試験を再実行して合格。分割実行結果であり、最新main全体の一括回帰ではない。OpenPGP.js固定依存・上流FIDO製品試験・実通信・実機・修正後ARM生成は未実施。通常版既定化および保護要件は変更せず、作業中を維持する。

## 2026-12-09 履歴編集/RAM試験の通信断復旧

28a3060/a01230a/bf7916bで予約応答不明時の再操作停止、RAM試験の予約/取消/確定不明の区別、終了配送時のみの旧予約失効を実装・回帰検証。詳細は[0082](0082-history-capacity.md)。生成UI同期、Node2スクリプト、Chromium DOM（模擬API）、GCC共通HTTP3/3、SS44既定ASan/UBSan 2/2合格。実HTTP/ARM/実機および製品既定化は未完了。機密経路・承認・Flash配置を変更しない。

## 2026-12-09 履歴通信断復旧のM4非計測版再生成

[run 48279543251](https://github.com/hatolife/keycore/actions/runs/48279543251) 成功。main 53578bb1a4183168c1684011bbe4a4542f5ab0af、生成commit 7be6968f08f5e2f34964cc525aea1dc9c9d98022、artifact 16270228771、ZIP SHA256 22f0117f967df9154ed151baa439a6ccc3126e6da3ecd0b550f1eb3035908f43、UF2 SHA256 a549f37802d658f57a0ef2c45581e45e3695cea60ac0afa37b41674decf41bab、ELF SHA256 bfbacaa5b48ad99c552bed5d1631835b38b8757ce447a50e42469757d81bbf8a。48KiB更新境界3089ブロック合格。UF2/ELF資源JSONを再生成して一致。Flash 790784/999424B、ALLOC RAM 237636/270336B、ヒープアドレス範囲24504B、core0/core1予約8192/16384B。実行時高水位ではない。

全入力拡張SS44 GCC ASan/UBSan・厳格警告CTestを分割実行し32+17=49/49 PASS。source artifact 16271028406の外側/内側SHA256を照合し、試験時のkeycore/・keyboards/ss44/・configurator/と生成元が一致。tests/の差はtest_build_ss44_initial.pyの追加のみ。生成UI・issue一覧同期検査合格。通常版への既定化、実機高水位・実通信・電断等は未受入。計測版は別生成物を使用する。

## 2026-12-09 基準予約復旧修正後のM4非計測版

[run 48312552727](https://github.com/hatolife/keycore/actions/runs/48312552727) 成功。main 305d3b630bc6e4df25123d96179c93dc824985f9、生成commit 1f848b5dbb048c5dc295318f58f22705f525943e、artifact 16288862727。ZIP SHA256 f1961b2dbc74db662c443e73bfea3aa48311536937daf993366b10251b2dd300、UF2 SHA256 69f2b14e20d2c9b9c6ae2cf941da76d7c025eaf6de15621cab2165ef0a2024de、ELF SHA256 bd1ad2e43dc0de986c527650960e8e00eaa665739fcef8332b34e454dac3a46d。48KiB更新境界3088ブロック、UF2/ELF資源JSON再生成・照合、独立スタック必須検査合格。Flash 790528/999424B、ALLOC RAM 237636/270336B、ヒープアドレス範囲24504B、core0/core1予約8192/16384B。スタック報告2750件、非有界動的0件、最大単独フレーム6792B。実行時高水位ではない。

source artifact 16289371739、ZIP SHA256 0704f78c47b77bca0a9b59c26580913e8fba3a171058525b6d513f0781cb222c、内部SHA256および収録ルート16件のGit blob/treeをmainと照合。GCC C++14 ASan/UBSan・厳格警告で共通139/139、SS44全入力拡張49/49 PASS。Node設定画面・履歴3スクリプト、KCH/KCE・KCIX相互運用、直接生成12ケース、WSL模擬7件、Paired PC試験、生成UIとissue一覧同期検査合格。通常製品の既定化・Secure実配線・実機受入は未完了。0073高水位測定は別の計測版を使う。

## 2026-12-09 RAM適用・取消の通信断復旧修正後のM4非計測版

[run 48315756266](https://github.com/hatolife/keycore/actions/runs/48315756266) 成功。main 5c68a42687db31a45e3133cf226f4039b6b06893、生成commit 439fc015a10f2dcd79f122a0950db6f13c69dd03、artifact 16292281156。ZIP SHA256 9307ebb7901ad04f09a3fb0780361e37046b4d982f5119c5900eb44d4d2dd6ab、UF2 SHA256 d75e8360b8c7b6f0edcb6a277a6e64c205c5bb039f6502b8c8c8ceaf4c58501c、ELF SHA256 bb6f8c70f8bfbc79ac372e04da048b25240f799019e18883dcbfb8ea635ae676。48KiB更新境界3091ブロック、UF2/ELF資源JSON再生成一致、8/16KiB独立スタック必須検査合格。Flash 791296/999424B、ALLOC RAM 237636/270336B、ヒープアドレス範囲24504B。スタック報告2750件、無制限動的0、最大個別フレーム6792B。0050の新しいELF静的プール監査でlwIPの9プール8367B＋独立ヒープ1619Bを確認（ALLOCに含まれる）。実行時高水位ではない。

source artifact 16291633694、ZIP SHA256 fdfb810d7818f1762d4ee6fe0a5c6259d71fd3d766d7324594c309fe626062fd、内部SHA256、収録16ルートのGit tree/blob一致を検査。試験作業コピーのkeycore/・keyboards/・configurator/は生成元と一致。GCC C++14 ASan/UBSan・厳格警告でSS44全入力拡張49/49、共通139/139 PASS。Node設定・履歴3スクリプト、Chromiumの実DOM/CSS/CSP、生成HTMLとissue索引の同期検査合格。実HTTP/USB・実機・高水位・通常版既定化は未受入。計測版は別成果物。今回は非計測版だけを生成し、保護条件を変更しない。

## 2026-12-10 共通Newlib内部排他のARM生成・回帰

対象main 826c3b543237aafb9404475a3c5516accc537448。両構成ともARM生成成功。生成ブランチの他の.ci要求は維持し、Actionsは生成だけに使用。

| 構成 | 非計測（通常入力評価） | 計測（故障・高水位評価専用） |
|---|---|---|
| run | [48341339149](https://github.com/hatolife/keycore/actions/runs/48341339149) | [48341393104](https://github.com/hatolife/keycore/actions/runs/48341393104) |
| artifact | 16303862896 | 16301589837 |
| 生成commit | 170df45e27ef108b5e9a868c874b108db2e81362 | 681d4ee1298dca7647802509fb0d2956e26b332a |
| ZIP SHA256 | 149748e6b347a3d0fd9fde719f2a1717c17a551bf0b07a2f0457db8c02671f63 | 832928fbaed2c9b4f2e82447ffcd88ba5d165568426738429586f73fbfc14367 |
| UF2 SHA256 | 7a34446d4597a26f5573633ce45a04be783c2072daa6f477c9f58e9cac4ef7b8 | b47531c398f4de8bff141ca8426e0e7b98bf3404d21478b2e421cf9cfb445cf8 |
| ELF SHA256 | 60c870e5fcaba57c6731d6b463c85ca1edc4130c211ddb279b51bece30854c98 | 7fcbab9f7161930531be8cf066826a220c679aa26a73cc1cdfcd93be365ca89e |
| Flash予約境界 | 3092ブロック合格 | 3027ブロック合格 |
| Flash / 999424B | 791552B | 774912B |
| ALLOC RAM / 270336B | 237788B | 244440B |
| ヒープアドレス範囲 | 24352B | 17700B |
| core0/core1予約 | 8192/16384B | 8192/16384B |
| スタック報告（無制限dynamic/最大個別フレーム） | 2752（0/6792B） | 2758（0/6792B） |

両UF2 SHA256SUMS・48KiB更新境界・ELF独立スタック必須検査・資源JSON再生成照合合格。allocator-calls.pyにより両ELFで_malloc_rから__wrap___malloc_lock（2箇所）とunlock（6箇所）を確認。非計測版のlock/unlock計5/14箇所、計測版10/23箇所。計測版のみ__wrap__sbrk 1箇所・keycore_runtime_try_calloc 10箇所/6元を確認。非計測版には計測構造体・限定calloc・sbrk計測ラッパーをリンクしない。前回非計測版との静的差はFlash +256B、ALLOC RAM +152B（ソース差を含み、mutex単体の大きさではない）。

source artifact 16303931998、ZIP SHA256 21e04d4a436123f51eafd009eb2db579f6d7c4113bfb16d28eb06aa7f9097ec1、内部SHA256および対象mainの収録16ルートのGit tree/blob一致を確認。GCC C++14 -Wall -Wextra -Werror ASan/UBSan 共通139/139、SS44全入力拡張49/49合格。同ソースで内部排他模擬1/1、静的割当監査2/2、lwIPカウンタ4/4、計測ステージ2/2、prepare1/1、Node生成画面・issue一覧同期合格。実RP2040両コア/IRQのロック順序・割当失敗回復・高水位・通常製品既定化は未受入。空の試験個体で、対象構成を分けて評価する。

2026-12-10: TinyCBOR文字列複製の割当回復を追加した計測候補を[run 48429279069](https://github.com/hatolife/keycore/actions/runs/48429279069) に更新。UF2 SHA256 ede9521d4491f0b59d4918e7e4f33d0f4fa530d00c8838e681f72498c98376fd。ARM・Flash予約境界・ELFリンク検査合格。固定TinyCBORの正常/異常11ケースをGCC/Clang ASan/UBSanで合格。詳細は0050と実機受入手順を参照。非計測版は前回候補を維持し、実機高水位・割当故障回復は未実施。

## 2026-12-10 ヒープ拡張整合性修正後のM4計測版

対象main 51a54a72efb2d71809f97323db0e407a85c41682、生成commit 038ff2d78094e463220ccee0dd3c071423387183、[run 48431231963](https://github.com/hatolife/keycore/actions/runs/48431231963) 成功。artifact 16345534208、ZIP SHA256 f25c9053886e2c8495d8a1a25541024c29ea6abe6c52e2b40d16bc74f750f9ca、UF2 SHA256 7c972defff8921ebfa66f3352cc3d88c0ff9a292bc636b4f1dd15a0cd2a71a4e、ELF SHA256 2b8824ae3d49498b514af6ae3937103c5c59f923ef7b50704d7b890f22454c11。UF2チェックサム・48KiB更新境界3028ブロック・独立スタック必須検査・UF2/ELF資源JSONの再生成照合合格。Flash 775168/999424B（前回計測版+256B）、ALLOC RAM 244440/270336B（変化なし）、ヒープアドレス範囲17700B、core0/core1予約8192/16384B、スタック報告2758件（無制限dynamic 0）。実ELFの限定calloc 11箇所・_sbrkラッパー1箇所を再確認。非計測版は前回候補を維持する。

source artifact 16346019554（ZIP SHA256 bf05ec2f1205fd3f790cfd2f725d69b291909d5f0eee7f65e1e4ebdacea896c0）の内部SHA256と対象mainの16ルートGit tree/blobを未変更の展開コピーで照合。GCC C++14 ASan/UBSan・厳格警告で共通139/139、SS44全入力拡張49/49 PASS。生成元のheap budget GCC/Clang各1/1、実行時診断報告7/7、issue索引再生成/--check合格。SS44ビルドは実行時間制限で分割再開して完走。並行作業のCTAP結合と今回追加のMbed TLS故障注入はそれぞれ別記録とし、この生成元に混同しない。実RP2040両コア/IRQ・実割当失敗・高水位・電断・通常製品既定化は未受入。評価構成と保護条件を維持する。

## 2026-12-10 保存予約通信断復旧の回帰・非計測評価版生成要求

[0082](0082-history-capacity.md)の保存予約通信断復旧 0f46395 とC++結合回帰 250f134 を実施。source artifact 16345658199（内部SHA256合格）に今回の検証済み変更を反映したローカル作業コピーでGCC C++14・-Wall -Wextra -Werror・ASan/UBSanの共通139/139、SS44既定42/42、SS44全入力拡張49/49合格。Node KCHI v1/v2・Chromium DOM/CSP・生成HTML検査合格。現行main全体の完全一致は未確認。実機・実通信・固定上流製品試験・通常製品既定化は未受入。

対象main 250f13451373d84da73a68ddc558529760f04458、生成commit 6ade097bb33b5bf47cb8cb416ebc469334ef4c2f、[run 48434113300](https://github.com/hatolife/keycore/actions/runs/48434113300)。全入力拡張・KCH v2・独立16/8KiBスタックの非計測評価UF2生成を要求。他の.ci要求ファイルを変更していないこと、対象ソースとの差が.ciのみであることを検査済み。記録時のrun状態: in_progress。生成物のチェックサム・資源・更新境界の再検証は未実施。実機受入や通常版既定化と区別する。チケット一覧は正式再生成・--checkで対象索引blob c3f6bacと一致、状態と進捗メタデータを変更しない。

## 2026-12-10 秘密寿命改善後の固定依存OATH回帰

7adbfaa/b1646ac/8e2cf53/7d6b81cの画面・クライアント変更後に、固定Mbed TLS tree 3a13c7bc778b6cb79a839bab2dfe5b01883f32caを照合し、scripts/test-oath-host.shをローカルで実行（GCC/Clang C++14厳格警告・ASan/UBSan）。各11/11、計22/22 PASS。OTP・レコードHMAC・Registry Vault・予約・Managerサービス・認証付きRegistry/Manager・HTTP・Paired codec・SS44 OATH周期6KRO/NKRO+FIDOを含む。source artifact 16346019554を基準とした作業コピーへ今回の変更を適用。現行mainとの差分に並行の通常設定JS/生成ヘッダーと履歴試験2ファイルがあるため、main全体の一致・全回帰とはしない。OATH関連ソースの差分と試験入力のblobを照合した。画面のNode6件・Chromium模擬通信2構成・C++配信2件の検証は0033参照。issue索引生成・--check（34f8cce）合格。実USB/HTTPS、ARM再生成、Secure有効化・実保護Store・実機の受入は未完了。状態・完了条件は維持する。

## 2026-12-10 非計測SS44評価UF2の独立照合

[run 48434113300](https://github.com/hatolife/keycore/actions/runs/48434113300) のartifact 16349208261とソースartifact 16347632739を取得し、両ZIPのSHA-256・内部マニフェスト・ソースtarのSHA-256を照合。生成コミット `6ade097bb33b5bf47cb8cb416ebc469334ef4c2f` の要求はソース `250f134`。Manager・master・境界検査等の対象5ファイルを要求元、生成コミット、アーカイブで照合した。最新mainの再生成ではない。

UF2 SHA-256 `5302b40bf9d5ea748957e782ea3c382ab92deecf434a9694b72453f06e4bcfc0`、ELF SHA-256 `fdbc7a0958cb48ef7a9bbd271d8b16ed7f4e5cd971fb393d730d6c359eabf839`。同梱ソースの検査で48KiB境界3,093ブロック、独立8/16KiBスタック必須条件、UF2/ELF資源JSONの同梱値との一致を確認。Flash 791,808/999,424 B、ALLOC RAM 237,788/270,336 B、ヒープ範囲24,352 B。計測版の高水位・通常製品の既定有効化や実機合格ではない。

## 2026-12-10 Manager更新後の非計測SS44評価版

対象main `172d0f4b6c575d257d667b99ce8fcbf3472dbc91`、生成 `2ede23e400798be78d3da365eebef439d5c2ff21`、[run 48441068499](https://github.com/hatolife/keycore/actions/runs/48441068499) の[評価ZIP](https://github.com/hatolife/keycore/actions/runs/48441068499/artifacts/16350904191) を生成・照合した。ZIP SHA-256 `84fb201e4d5d60bde1374961970f2d516608e2b047f287e0967ef420f8780c3f`、UF2 `cb24493b0ad391a101c922621e92a0ebeda21437fb51241867476e9251100307`、ELF `10f5da2065563f6c9731731f677faec3d5e9e72ae746f2c2e42e7414f2b02e0b`。

UF2の48KiB境界3,095ブロック、独立8/16KiBスタック、UF2/ELF資源JSONの同梱値との一致を確認。Flash 792,320/999,424 B、ALLOC RAM 237,788/270,336 B。局所生成画面・SS44ホスト試験は別記録。通常製品の既定有効化、実ブラウザーや実機受入は未完了。

## 2026-12-10 RAM予約・取消の通信断復旧を含む非計測SS44評価版

対象main `6a0ff3bd63d7182bff8dda0762b001ec16cba4a9` と生成コミット `40108e9cdccb7008bf2d63bebd70d5b2a8dd3393` のルートGit treeは `.ci` 以外一致。[run 48443934873](https://github.com/hatolife/keycore/actions/runs/48443934873) の [評価ZIP（artifact 16352078895）](https://github.com/hatolife/keycore/actions/runs/48443934873/artifacts/16352078895) とソースZIP（16353910236）のGitHub掲載SHA-256、内包UF2とソースtarの同梱SHA-256を照合。評価ZIP SHA-256 `f6a8cfdb1ebb27fe3a6c9e737625676743e7848c7b3c18696d49a4d4e2b4833d`、UF2 `8515017317cc6c0114b045d32449e8f5986ab3dbf19384fb877ea7e58597e72f`、ELF `96286e1aceda3f7afe039b83cd1c2d177a05c33c1990115e8be68b266f8fe536`。

KCH v2・履歴48KiBの更新境界3,099ブロック、独立8/16KiBスタック、およびUF2/ELF資源JSONの再生成一致を確認。Flash 793,344/999,424 B（前回評価版+1,024 B）、ALLOC RAM 237,788/270,336 B（同値）、ヒープアドレス範囲24,352 B。非計測評価版であり、実機の高水位、通信断・電断の受入、通常製品での既定有効化は未確認。実機受入は0113に残す。

## 2026-12-10 通常Managerキーマップ応答制限後の非計測SS44評価版

対象main `e6f5c8ef228c850c0f04017610affcbf5dfc86ef`、生成 `5d14ad484b269aff43fb952467b23cc296973383`、[run 48449605347](https://github.com/hatolife/keycore/actions/runs/48449605347) の[評価ZIP](https://github.com/hatolife/keycore/actions/runs/48449605347/artifacts/16355784932) とソースZIP（16356435161）のGitHub掲載SHA-256・内部チェックサムを照合。評価ZIP SHA-256 `5fa0a768ed88d3c1fd730fef363a98a484b116053119f8c27853adf4294b39c2`、UF2 `99423159da88b2062f3122588ab05bde40d572d2d66a9a261882a48f05d52f5d`、ELF `05c2a960a52cbd6e058474fbd3d00f651609f39baa99fb94d3d12d143aaedec9`。

履歴48KiB更新境界3,100ブロック、独立8/16KiBスタック、UF2/ELF資源値の再計算一致。Flash 793,600/999,424 B、ALLOC RAM 237,788/270,336 B。新しいオフライン一括検査を実成果物で確認。これは通常製品での既定有効化や実機受入ではない。

### 2026-12-10 M4生成・WSL集約時のUF2とELF本体照合

通常製品へ移す前の生成ゲートとして、KCH v2評価構成の生成時とWSL集約時に、UF2のFlashページを同一ビルドELFの物理ロードデータに照合する。Flash上のRAM初期値とページ内のゼロ埋めを含み、異なるペイロード・欠落・余分なページを拒否する。照合失敗時はWSLの `latest` を更新しない。オフライン評価ZIPでも同じ検査を行う。

非計測評価run 48449605347の実UF2/ELFで合格。ELFのロードデータを1バイトだけ変え、Flash/RAM資源JSONが同一のままでも異なるUF2/ELFを拒否することを確認。オフラインZIP10件、ELF9件、WSL模擬7件（取り違え時の `latest` 保持を含む）、直接生成入口の回帰とissue索引整合も確認。通常製品の既定・保存形式・機密機能の公開条件は変更していない。実機受入は0113に残る。

生成ゲート追加後の[run 48453351644](https://github.com/hatolife/keycore/actions/runs/48453351644)は成功。対象main `381bc0dcdb24d126b82df941f4beea8338551090`、生成 `b1fde8dd83a35540db50f26bc7034090ed85ee7f`、[評価ZIP](https://github.com/hatolife/keycore/actions/runs/48453351644/artifacts/16358126472)。ZIP SHA-256 `d005f8b4c36bf7df70d99ac755395632480f0066dbb9e48ad8d79f3a527be462`、UF2 `1e6b0856c288d85502a7807a75b91226ba810ad27042da5fd888df891df72f89`、ELF `f775589509aa640b4fd51bbbeee3fe76487b03b6eea2fb0db503aff5e9769d64`。実生成物のロード内容一致、48KiB境界3,100ブロック、独立8/16KiBスタック、資源再計算に合格。Flash 793,600/999,424 B、ALLOC RAM 237,788/270,336 B。非計測評価版であり実機未試験。

応答長検査後の[run 48459524173](https://github.com/hatolife/keycore/actions/runs/48459524173)は成功。対象main `4d09ea0c3d2b5d6c9d95714efa7986184177b649`、生成 `842fb1b83c7c6114d7e64f180921954e6da21baf`、評価ZIP artifact 16358979795。ZIP SHA-256 `c90393326c9eff3502c5cdb9d53352e133d816eab3b69a4429c36f229e669ceb`、UF2 `5e0f6b4d2bf2c6117bf1337c52aa471b5c860b02ba85391dbec35627c8b9a9ae`、ELF `59dc62d394a89b99a8fc7c3bff382e61acaf265288c17dc5049aa79b3f2dd7ee`。UF2/ELF実ロード内容一致、48KiB境界3,103ブロック、独立8/16KiBスタック・資源値を照合。Flash 794,368/999,424 B、ALLOC RAM 237,788/270,336 B。非計測評価版であり通常製品版・実機合格ではない。

結果コード検証後の[run 48466755609](https://github.com/hatolife/keycore/actions/runs/48466755609)は成功。対象main `f17417eeaa638c9bf76d059c1cbdd563592f92d9`、生成 `92a888913c736622f7cb3dedd3bb9628a35d4c01`、評価ZIP artifact 16364106607。ZIP SHA-256 `0252dcb47106ca535fe001256549051848fcb90471034915dfb48539bcb0ee6d`、UF2 `59fd059810e9d6cda832be8346e1a6e7955fa48080ab16b2a3fe6a8c89266189`、ELF `a1698790d0b47d1f78cc83acaeeee2c1ce3398dfc55824d24b9baf5f56d477ab`。UF2/ELF実ロード内容、48KiB境界3,105ブロック、8/16KiB独立スタック・資源値を照合。Flash 794,880/999,424 B、ALLOC RAM 237,788/270,336 B。非計測評価版。書込み・実機試験は未実施。

KCHIファイル読取り変更後の[run 48467892616](https://github.com/hatolife/keycore/actions/runs/48467892616)は成功。対象main `ddd3b09a60e533b6b8027f9826ba51b5e265d153`、生成 `1d38cc378e9284609c2e0e322374536f54b09233`、評価ZIP artifact 16364881652。ZIP SHA-256 `485da090e9065ac030711e85835d272b247166650cb2f15f1c4ac7efe44d68b2`、UF2 `f89fd43c2a18784a9bc44a75b00b8755f30a03c46fbedce12111f19027db5585`、ELF `b812eaf12135a74034077b171a6034bcb866461fa680dfdfd8f629b0cdda848f`。UF2/ELF実ロード内容、48KiB境界3108ブロック、8/16KiBスタック、Flash 795648/999424 B・ALLOC RAM 237788/270336 Bを照合。非計測版で、書込み・実機受入は未実施。

## 2026-12-10 固定依存・ホスト統合の再確認

main 34dc2dfを基点として復旧画面とSS44生成手順を更新した作業ツリーで、GCC厳格警告の共通139件、SS44既定42件、全入力拡張49件（計230件）が合格。ホスト一括スクリプトはGnuPGの試験鍵生成で停止し、後続の独立検査を別実行して合格（既存の条件付きskipあり）。一括試験全体の合格ではない。

固定Mbed TLS 068ff080（tree 3a13c7bc778b6cb79a839bab2dfe5b01883f32ca）のソースとローカル生成libmbedcryptoで、GCC/ClangのASan/UBSan（LSanなし）によりManager資格情報・保護ストア・復元転送等を各24件、OATH専用を各11件検証し合格。転送のNode Web Crypto相互運用は各1件合格。試験用データと模擬Flash等を使用した。通常製品のSecure/バックアップ/OATH配線、実USB/HTTPS、0113の実機受入は未完了。独立アンカー依存の製品有効化は0114。

## 2026-12-10 実ChromiumとBasic ManagerをHTTPで結合

公開済みの設定ページを、Linux ChromiumからループバックHTTPで実際に送受信する回帰を追加した。C++のBasicページ、実HTTPチャネル・ルーター・設定サービス、SS44 Masterを使用。Flashと物理承認・配送完了の通知のみを試験用ポートで模擬する。Browserのfetchを置換しない。

KCH v1の一覧から移行を予約し、物理承認なしではFlash書込みがないことを確認。新しい承認でKCH v2へ移行し、プロファイル「Travel」を複製・切替。模擬再起動後に現用名・KCHI v2全3072Bを比較し、再起動・読取りによる追加書込みがないことを確認した。GCC厳格警告で新規回帰、既存compact history port、KCH/KCE相互運用が合格。通常版の既定化、実Flash/USB・電断・左右入力の受入とは区別する。

通常版の既定を変更せず、製品向けSecureページのOATH／復元受付ガードを追加した回帰ツリーで共通139・SS44既定42・全入力拡張49（計230）件が合格。後続の復元実サービス結合はcompact history portを再実行し合格。新Secureガードを実機用Portに接続した結果ではない。Linuxの履歴・復元試験と、未実施のWindowsおよびGnuPG相互運用は区別する。

## 2026-12-16 SS44 M4のARM再生成

[0113の記録](0113-m4-hardware-acceptance.md)に生成元・対象設定・全ハッシュ・実測待ちの項目を集約。c3c9e7cベースの評価候補のUF2/ELF・Flash予約・静的RAMをローカルで照合。GCC/Clangの共通・SS44既定・拡張テストは各229件合格。既定切替・実機受入の合格ではない。

## 2026-12-16 共有 Coordinator と保護設定

[0100](0100-presence-expansion.md) の実 HTTPS 結合で、認証と方針保存を共有 Coordinator に束縛した。SS44 の起動復元・保存・拒否時停止も同じ保護設定器を使用する。通常版の実保護基盤は0114を待ち、実機未確認の既定変更はしない。

## 2026-12-16 履歴と保護設定の移行時排他

[0100](0100-presence-expansion.md)と同じCoordinator、履歴予約、入力停止の境界を検証。既存の全履歴を保持できる場合に限って予約集合を拡大し、移行中に通常保存を開始させない。実保護鍵は0114、実機は0113。

## 2026-12-16 SS44の設定用物理承認とSecure

[0100](0100-presence-expansion.md)の評価構成で、現用の個体信頼・所有者と同じCoordinatorに専用キーの実走査を結合。通常版Basicの権限は拡大しない。KCH v2・左右同期の確認前に保存形式を既定変更しない。

## 2026-12-16 プロファイル復帰後の左右結合

- 通常Managerの履歴APIで作成・保存・往復切替したプロファイルを再起動後に読込み、実Master・Slave・SplitBusMaster/Slaveを模擬半二重配線でつないだ。通常入力の5ms設定をSlaveに反映するまでと右生入力が残る間の変更拒否、右の割当、未送信レポート、通信断で全右キーを1回ずつ取消、初期状態のSlaveへの再接続・再同期を検査。保存済みKCHIと改訂、Flash書込み回数は不変。
- GCC／Clang ASan・UBSanで共通140＋SS44既定41＋拡張48を各合格。Mbed TLSを含むSS44の追加ホスト試験、実Chromiumからの単一／全履歴復元、Cortex-M0+向け拡張試験のオブジェクト生成も合格。テスト用配線を共通化し、既存のSplitBus単体も両コンパイラで合格。
- PIO、実線、USB、実Flashの電断やピークRAMは模擬して合格扱いにしない。0113に集約済み。

## 2026-12-16 同一ソースでの通常版・評価版比較

- [通常KCH1](https://github.com/hatolife/keycore/actions/runs/49709987734) と [入力拡張KCH2](https://github.com/hatolife/keycore/actions/runs/49709308719) を対象main `60e1a8b` から別々に生成し、ソース、固定上流、manifest、UF2、容量を再照合。評価版では実ELFのロード対象とUF2を照合。通常版に対してKCH2指定での受入を拒否。各値と実機保留は[0113](0113-m4-hardware-acceptance.md)を参照。
- M4の通常設定・左右・通信評価とARM回帰の範囲を確認。実機項目は旧個別票でなく0113のみ。Secureの実配備・保護方針保存は0114に従う。未承認の通常版切替や製品Secure有効化を行わない。
