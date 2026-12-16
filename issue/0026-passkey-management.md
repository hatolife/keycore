# 0026 パスキー管理 (D/G)

親: [0024 ローカル統合管理ツール](0024-local-management.md)
状態: 作業中
進捗: 独立CM、Secureでの個別削除と非対象全行照合、固定版上流の再起動後検証に合格。実ネイティブの原子的更新と旧RP受入は未完了。

- [x] 接続中のKeyCoreに保存されたdiscoverable credentialの一覧を取得し、サービス/RP ID、アカウント名・表示名、件数・空き容量を表示する。検索・サービス別絞り込みにも対応する。
- [x] 個別削除は対象を明示して確認し、所有者確認と必要な物理操作を要求する。削除は復元できないこと、登録先サービス側の登録情報までは削除されないことを表示し、成功後に再取得する。初期版では一括削除を設けない。
- [x] 標準CTAP Credential Management、PIN/UVとcm権限を優先して利用する。登録は通常のWebAuthnフローを維持する。非discoverable credentialや他デバイス/クラウド上のパスキーを一覧化できるとは扱わない。
- [x] Chromium WebHIDではFIDO HIDが保護されるため、ネイティブCTAPクライアント/OSの制約を調査する。設定用HIDに汎用CTAP中継、秘密鍵読出し、権限回避の経路を追加しない。必要ならローカルバックエンドを0025と合わせて設計する。
- [ ] PIN変更・認証情報ストレージ容量/デバイス情報表示を追加候補とする。全初期化は別の明示チケットとし、通常の個別削除に含めない。
- [x] 模擬認証器と固定版上流エミュレーターで、一覧/空状態/複数RP/削除/再起動後の不在/誤PIN/権限不足/切断/誤デバイス操作を検証する。実機は最終段階。

既存0018で標準CTAPの列挙・削除・再起動後拒否をローカル検証済み。その試験基盤を再利用する。秘密鍵のエクスポート、実アカウントの操作は対象外。

参考: https://fidoalliance.org/specs/fido-v2.1-ps-20210615/fido-client-to-authenticator-protocol-v2.1-ps-20210615.html
参考: https://developer.chrome.com/docs/capabilities/hid

取得した登録先・アカウント・認証方式等は [0032 認証情報台帳](0032-credential-inventory.md) と連携して暗号化バックアップに含める。非discoverable/U2Fの列挙制約を維持し、手動補足・再登録チェックリストで対応する。秘密鍵は対象外。

## 先行実装

固定版上流試験と同じCredentialManagementのAPI境界で、件数・RP・認証情報の整合検査と表示用情報の分離を実装する。PIN取得、OS接続、削除実行、永続化、Manager方式の選定は含めない。入力は信頼された内部CTAPクライアントから取得する。

## 第1段階: 読み取り専用カタログ

`tools/credential_catalog.py` を追加。既存CTAP試験と同じget_metadata / enumerate_rps / enumerate_credsの境界で、取得済みcm権限を前提に一覧を構築する。RP IDとSHA-256の一致、RP・credential IDの重複、user handle・型・文字列・件数上限を検証する。列挙前後の件数と空き件数が変化した場合や途中失敗では部分結果を返さない。同じ件数での入替えは検出できないため、排他的な接続所有が別途必要。表示用情報にcredential ID/user handle/公開鍵を含めず、内部モデルのreprにも内容を出さない。暫定上限1024件、credential ID 4096 B。LinuxローカルPython 8/8 PASS、実装・試験のblob SHA照合済み。fido2が今回のローカル環境にないため実ライブラリ・固定版エミュレーター・実機との接続は未検証。PIN取得・削除・台帳との照合・GUI・全体回帰も未実施。RP IDなどの表示文字列は未信頼データでありGUIでエスケープが必要。

## 第2段階: 削除対象選択

`tools/credential_selection.py` を追加。GUI向け一覧に接続・一覧世代限定の乱数ハンドルを付け、内部credential ID・user handleを公開しない。明示選択・確認後、Manager再認証の対象となる一度限りの削除意図を生成。再取得したカタログのcredential ID・RP・user handle・表示情報が一致する場合だけ内部対象を返す。接続切替・更新・取消・別意図・再利用・対象変更では拒否し、消費時は失敗を含め一覧を失効させる。列挙8/8・選択6/6のLinuxローカルPython計14/14 PASS。実装・試験のblob SHA照合済み。信頼された内部の接続世代オブジェクトと検証済みカタログを受け取る準備層であり、実際のManagerAccess接続、CTAP削除命令、PIN/UV・cm権限、必要な物理承認、排他的USB所有と結果不明時の再取得は未実装。切断・ロック通知時に呼出し側からinvalidateする必要がある。実機・実ユーザーの認証情報は変更しない。

## 実機検証の分離（2026-12-03）

実機との連携・実機での合否確認は [0072](0072-manager-hardware.md) で追跡する。CTAP実ライブラリ・認証付き接続・個別削除のローカル試験は本チケットに残す。実機未試験。

## Managerモードとの関係（2026-12-03）

[0053](0053-manager-platform.md) により標準FIDO HIDでの登録・認証・PIN管理・標準Credential Managementは全モードで利用可能（標準権限と実装条件を満たす場合）。Manager独自の一覧・削除はSecureのみ。組み込み管理サービスの内部権限境界を検証するまで未有効とし、汎用CTAP中継や秘密鍵読出しを追加しない。

## 第3段階: 認証付き個別削除のローカル試験境界（2026-12-03）

`tools/credential_management_service.py` を追加。ManagerAccessの認証・接続世代、CredentialSelection、同一接続のcm権限付きCredentialManagementを統合する。再列挙による対象照合、新規物理承認、送信直前の対象別再認証の消費、個別削除後の対象消失・他レコード不変・件数確認を実装。結果不明時は自動再送せず一覧を失効し、再取得を要求する。識別子を表示用情報へ出さない。

LinuxローカルPython: カタログ8/8、新規統合13/13、計21/21 PASS。6ファイルのGit blob SHA照合済み（実装 db7dbfd17770a03bb47ea4ab725621da7dd8e5ae、試験 0ea7883f123ff978db96b06d4da3ee986eddc59f）。再認証不足・誤対象・期限切れ、物理承認不足、接続変更、対象変更、cm取得拒否、ロック、応答消失、削除不成立を確認。scripts/test-local.shに登録。tests/ctap_smoke.pyの既存削除シナリオをサービス経由に変更し、固定版fido2 ClientPinでcmトークンを取得するよう接続した。

PC側ローカル参照試験であり製品APIではない。単一実行文脈・排他的な同一接続・信頼済みcm取得・対象拘束された物理承認を前提とする。実USB排他、非同期ロックと送信の競合、PINトークンのメモリ消去、本体Secure権限強制は未保証。物理承認は安全側の暫定仕様として毎回必須。fido2と固定版エミュレーターがないため変更後の実CTAP試験は未実行。実ユーザーの認証情報への操作なし。

残り: 固定版CTAP再試験・誤PIN/権限不足の実プロトコル試験、本体専用列挙・削除サービスと0025のSecure/本人認証/排他/物理承認接続、GUI検索・確認・結果不明時の再取得、台帳連携、全体回帰。汎用CTAP中継は追加しない。実機は0072。作業中を維持する。


## 第4段階: 本体サービスと画面の独立実装（2026-12-03）

- `manager_passkeys.hpp`: C++14の固定長・1件ずつの列挙。最大1024件、一覧60秒、管理世代・論理チャネル・ログイン世代・保存領域の単調変更世代に拘束。表示用文字列のUTF-8と長さを検査し、内部指紋・credential ID・user handle・公開鍵・秘密鍵をHTTPへ返さない。直前表示の1件のみ予約し、対象別再認証・新規物理承認・共通排他下で削除直前の再照合を要求。削除後に件数・対象不在・世代更新を確認。送信後失敗は結果不明、再送禁止。取消・切断・期限・世代変更で選択と対応する再認証を失効。
- `ManagerAccess`・`ManagerWriteCoordinator`・`ManagerWriteFence`: DeletePasskeyを既存共通予約へ追加。Secure所有者＋対象別再認証＋新規物理承認を毎回要求する暫定安全側ポリシー。読み取り排他は別の操作予約を取り消さない。FIDOとの同時実行を拒否。標準CTAPの認証条件は変更しない。
- `manager_http_passkeys.hpp`: 検証済みHTTP要求と共通ManagerHttpPeerを受け取る専用アダプター。既存ManagerHttpStatusに変換し、結果不明を成功にしない。0025の共通HTTP交換へ接続可能な内部口で、製品ルーティングには未登録。
- `configurator/manager-passkeys.js`: 通信・再認証・物理承認を注入するブラウザーUI。一覧・件数・空き容量・検索・RP ID絞り込み・対象表示・削除の不可逆性/サービス側登録が残る旨の確認・成功後の再取得。部分一覧を公開せず、結果不明では手動更新を要求。通信失効・画面離脱で表示と遅延応答を破棄。未信頼文字列をtextContentで描画。製品UIと実通信は未接続。空き件数はCTAPの推定可能残数であって容量保証ではない。

暫定バイナリAPIは0025のPOST application/octet-stream・Host/Origin/CSRF検査後の論理チャネルのみ。数値はLE。応答前にも同一管理世代・ログイン世代・必要なCM権限を確認する。IDは認証トークンではない。

| パス（/api/v1/passkeys- 以下） | 要求本文 | 成功応答 |
|---|---|---|
| open | 空 | view u64 / existing u32 / remaining u32 |
| read | view u64 / index u32 | RP ID・サービス・アカウント・表示名の各u16長＋UTF-8 |
| delete-prepare | view u64 / index u32 / 確認1byte=1 | 予約u64 |
| delete-auth-begin | 予約u64 | 認証試行u32（認証成功ではない） |
| delete-commit | 予約u64 | 空 |
| delete-cancel | 予約u64 | 空 |

局所検証: GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各5/5（manager_access、manager_write_fence、manager_write_coordinator、manager_owner_session、manager_passkeys）。共通peer/HTTP status対応後のmanager_passkeysも両コンパイラで再実行PASS。Node.js通信モック1/1、Chromium/Playwright画面1/1、Pythonカタログ/削除統合21/21。CTestおよびローカル試験ランナーに登録。使用ソースはGit blob SHA一致。製品実装・全体CTest・ARM・実TLS/USBは未試験。

主なコミット: b17a0c0 / b9d4a4d（本体サービス・試験）、521800b / ac5006f（再認証取消）、6ae8742 / 3227c0e（HTTP・試験）、3cc468a / df6e3c9 / b6db27c（UI・試験）、c1c18c4（試験登録）、a9f278f / 6ce028e / 9e94007（共通HTTP型・結果変換）。

## 第5段階: 固定版実CTAPローカル試験（2026-12-03）

0018の生成済み上流・依存アーカイブを取得できたため、前段の実CTAP試験未実施を解消。artifact ID 15676118885 / 15674594155、ZIP SHA256 37f0fdac458fdacb09df0a1b8457255c411617841bc75818377886380cb34945 / 6a375e5f72459b63d9484b0320e6349e6299473e6eb3641103a8f33b6bb19aab、内側SHA256SUMSも全件一致。Debian 13にTPM2-TSS関連ライブラリとfido2 2.2.1を隔離展開（システム変更なし）。固定Pico Fido 6ffcb81191c7f4e44337e0eaecc788ba6db03b75を既存prepare-host-emulator.pyでloopback/CCID条件だけ修正しOATH/OTP無効の上流ホスト構成を136/136ステップで生成。上流CTest 5/5、既存CTAP 18/18成功（空一覧・削除後再起動含む）。

[1408c8d](https://github.com/hatolife/keycore/commit/1408c8d18d2a85fce19cc63ed0631c26e7b2b914) でCTAP試験を複数RPへ拡張。CM取得時の誤PIN拒否、GetAssertion権限トークンによるCM列挙/削除拒否、両RPのIDの照合、個別削除、再起動後の対象不在と残存認証情報の実ES256署名、残存RP一覧を確認。拡張版22/22 PASS。実行したtests/ctap_smoke.pyのblob SHA 887c794f6e12249246e9d399d848b431f2e33f3c 一致。試験は専用一時領域/loopbackソフトTPMで完結。Manager所有者認証・物理承認は模擬、製品パッチ全部入りの最新構成ではない。実機や実アカウントに接続していない。

## 製品CMバックエンドの接続条件と未完了項目

固定上流の `src/fido/cbor_cred_mgmt.c` を確認。列挙・削除はpinUvAuthParamの検証、cm権限、RP拘束を含む。標準CTAP側のpaut/ppautと列挙カーソルは共用状態であり、Managerから直接流用しない。削除はresident containerの処理、旧RP件数更新、dev_state_update、flash_commitを含む。credential_load_residentは秘密鍵情報を含む構造体を扱い得る。生のcredential_resident_deleteやFlashファイル削除をManagerへ直接接続すること、グローバルpautを所有者認証済みとして使うこと、汎用CTAP中継を公開することは不可。

- [ ] 0026: 固定版上流への実CMアダプター。独立したPIN/UV・cm権限の取得/失効を同一論理チャネル・所有者セッションに拘束し、標準FIDOのトークンや列挙状態を共有しない。内部専用のinfo/read/contains/erase実装、credential ID/RP/user handleに拘束した指紋、すべての標準CTAP変更・初期化を含む単調ストレージ世代、対象1件削除の原子的確定、旧RP形式と電源断/結果不明時の整合を検証する。実CM権限を検証できない場合は機能を無効化する。
- [ ] 0025/0028/0024: 実USB/TLS・信頼確立、所有者認証/対象別再認証、閉鎖通知、機密応答送信前の許可、全経路共通FIDO/Flash排他・物理承認、UIの製品配信を結合。Secureが成立しない場合は機能を公開しない。
- [x] 0032: 台帳への明示的なメタデータ取込みと削除後の照合。サービス側登録削除済みと誤記録せず、非discoverable/U2Fは手動補足。PIN変更GUIは標準CTAP条件と独立の仕様確定後に追加候補。
- [ ] 製品パッチ最新構成の固定版CTAP試験、全体回帰、ARM/RAM/Flash評価、実機は0072。

製品の独立CM権限と全FIDO経路の実排他が未完成のため、現状の信頼済みBackend契約を直接上流保存関数へ接続して権限検査を省略しない。0026は作業中を維持する。

## 第6段階: 独立CM認証とC++ HTTP/実CTAP結合（2026-12-03）

- `manager_cm_session.hpp` / `manager_cm_backend.hpp`: 独立CM認証を所有者ログイン・論理チャネル・管理世代に拘束。期限120秒、切断・再認証・権限喪失で失効。認証・列挙・削除を共通排他下で処理する。Providerは実際のCM権限を検証する契約で、Manager認証のみでCM権限を生成しない。
- `manager_cm_identity.hpp`: 固定版Mbed TLSのSHA-256でドメインと長さを含むRP/credential ID/user handleの照合指紋を生成。削除直前に対象・ストレージ世代・最新時刻・権限を再検査する。内部識別子と指紋はHTTPへ返さない。永続台帳の鍵付き照合とは別用途。
- `manager_http_passkey_route.hpp`: 既存共通HTTP交換に独立CM認証・閲覧・削除を結合。成功応答の送信直前にも所有者/CMリース/FIDO世代を検査。専用POST /api/v1/passkeys-cm-authenticate は検証済みHTTPSと所有者セッションを前提にCTAP PINを受け取り、成功時の応答本文は空。汎用CTAP中継は設けない。
- 標準FIDOが共通Coordinator経由で開始された場合、変更の有無を推測せず毎回一覧・選択・保留応答を失効。全製品FIDO入口の接続は未完了。
- `inspectSelected`: 台帳（0032）の内部取込み・照合用に、現在の同一選択を再検証した借用行のみを共通読取り排他下でコールバックに渡す。識別子をHTTP公開せず、コールバック中の権限喪失では結果を破棄する。実保存・安定個体識別・台帳のトランザクション結合は別途必要。
- ブラウザーは同一オリジンHTTPSのみ、CSRF付き専用POST、5秒タイムアウト、再送/リダイレクト/キャッシュ禁止。別個のCTAP PIN入力を消去し、CM認証前の列挙を禁止。画面上の期限は安全側115秒とし、失効時に表示・選択・遅延応答を破棄する。ブラウザー内部のPINコピー完全消去を保証するものではない。

検証: GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各6/6（既存5試験＋manager_cm_backend）。共通書込み処理の並行更新を取り込んで再実行成功。Node.js通信モック・Chromium/PlaywrightもPASS。固定版Mbed TLS静的ライブラリはホスト構成のものを使用（ライブラリ自体はサニタイザー非計装）。`scripts/test-manager-credential-host.sh` に登録済み。

`tests/manager_cm_ctap_bridge.cpp` と `tests/ctap_cm_bridge.py` により、実際のC++ ManagerHttpChannel/Exchange、ルート、CMセッション、バックエンド、個別削除を固定版fido2 ClientPin/CredentialManagementへ接続。誤PIN拒否・正しいcm権限取得・個別削除・再送拒否・再起動後の削除対象拒否と残存鍵ES256署名を確認。前段22件を含む24/24 PASS、共通処理更新後も再実行成功。`sh scripts/test-manager-cm-ctap.sh` で再現可能。隔離ホスト・ソフトTPM専用の試験で、所有者認証と物理承認、TLS/USB境界、乱数、ストレージ変更世代は試験用。ProviderはPythonの標準CMクライアントであり、製品ネイティブCMではない。実アカウントに接続せず、製品用機密情報は使用していない。

主なコミット: c73a7de / 30b2765 / 0c9723a（HTTP）、7224065 / 8200303 / 68df8e9（CM境界）、3558f2c / 9512c44 / fcad38a（実CTAP結合）、2fa6cc8 / ae195a5（GUI）、29c0e7b / b609deb / b0008e3（FIDO世代）、d26361a / 68ee443 / e7d2a2e / c34a396（台帳内部照合）、a0b1770（試験ランナー）。

### 現在の残作業

- [ ] 製品ネイティブProvider: 標準CTAPと独立したCM認証・PIN試行制限/失効・列挙、対象のみの確定削除、旧RP形式/永続化/電源断整合。上流のグローバルpaut/ppaut等を流用して権限検査を省略しない。
- [ ] 0025/0028/0024との製品統合: 実Secure TLS・USB、所有者/再認証、全FIDO経路の排他・物理承認、配信ページと切断/送信前通知。
- [ ] 0032との明示取込み・実台帳更新、安定した個体識別と保存整合。
- [ ] 最新製品パッチ構成のCTAP/全体回帰、ARM/RAM/Flash確認。実機は0072。

製品として動作する状態ではなく、0026は作業中を維持する。CM認証を検証できない構成では機密経路を公開しない。

## 第7段階: ネイティブPIN検証・現用認証情報読取り（2026-12-03）

- `manager_cm_pin.inc` / `prepare-manager-cm.py`: 上流の標準PIN変更とトークン取得における試行消費・照合を共通化。Manager側の検証は同一の永続試行回数と一時ロックを使用する。正しいPINから既存ラッピング用鍵を別バッファへ導出し、現用ラッピングの認証付き復号を確認する。成功時に標準FIDOのsession_pin/解除状態/トークンを設定しない（異なる暗号鍵を導出するという意味ではない）。誤PINは標準同様のトークン失効と試行制限を適用する。
- `manager_cm_native.h` / `manager_cm_native_{root,decode,read}.inc`: 明示的なラッピング鍵から現用rootを復号し、ローカルcrypto providerで認証済みmanifestの同一世代のレコードを読む。RPハッシュ、client ID、状態、credential envelopeのみを参照し、秘密鍵オブジェクトを読まない。RPハッシュ照合と文字列長制限、失敗出力消去、局所鍵消去を行う。個別レコードの旧世代フォールバックを禁止する。
- 対応は現用PIN形式・v3ラッピング・現用nativeのactiveかつ期限なしの認証情報に限定。旧形式・移行中・インポート鍵・期限付き・破損manifestは拒否。これらの安全な扱いと全件列挙方針は未確定。
- `KEYCORE_NATIVE_CM_EXPERIMENT` は明示的な `--native` を付けたエミュレーター用ステージのpico_fidoターゲットだけに定義し、非エミュレーターでビルドを拒否。通常の製品ステージへは未適用。生の読取り関数は権限確認・全経路排他を前提とした内部試験境界であり、Manager Providerとして未接続。製品USB/HTTP入口は増やしていない。

固定版上流6ffcb81191c7f4e44337e0eaecc788ba6db03b75と同一アーカイブ、隔離ソフトTPM、fido2 2.2.1。上流CTest 5/5 PASS。ネイティブPIN試験6/6から、2件の異なるRPの現用レコード読取りを加えて7/7 PASS。共有試行数、交互の誤PINによる3回ロック、再起動による一時ロック解除、PIN変更、正しい登録情報/ID一致、空スロット、誤ラッピング鍵拒否と全出力ゼロ、成功時の標準FIDO状態不変、再起動後の標準CM件数を検査した。実行した追加C実装とPython試験はblob SHA一致。既存ctap_smoke.pyは試験起動/接続/エラー検査の必要部分を再構成、ホスト準備スクリプトは同等の最小パッチで再構成。全体回帰、最新製品パッチ構成、ARM、電源断耐性は未実施。固定PINは隔離試験データのみ。

主なコミット: bc8a362 / 78790d7（PIN共通化）、170a486 / 5a5f52c / a106a75（PIN試験）、34ae559 / f725401 / 356682c / e038e63（ネイティブ読取り）、bf54021 / c3492ba / 760d23a / 53bb6ab（登録後試験・ステージ準備）。

残り: 独立CMリースに現用鍵とストレージ変更世代を拘束し、標準FIDO開始/再設定/切断で失効・消去。info/read/containsの製品Provider接続、選択対象と現用manifest世代の再照合による原子的削除・RP件数更新・再起動/電源断検証、旧形式/インポート鍵の対応、0025/0028/0024の実Secure統合、0032連携、全体回帰・ARM/RAM/Flash評価。製品として有効化せず作業中を維持する。

## 2026-12-07 独立CMリースのFIDO世代拘束

2c967ed: CM認証成功時の標準FIDO世代を保持し、別のFIDO開始以降は同じ所有者セッションでもgrant/leaseを利用不能とする。借用中のstillAuthorizedは破壊的な消去をせず拒否し、poll/lease/grantForでProviderをinvalidateする。再CM認証を要求し、FIDO競合中は再認証も拒否する。GCC/Clang C++14 ASan/UBSanで独立単体試験合格。共通CTestに登録。既存Mbed TLS依存のCM backend試験の期待値を修正したが、固定版依存がローカルにないため同試験・実CTAP再試験は未実行。製品Provider・全FIDO入口の結合と実鍵消去は未完成。実ユーザーの認証情報には触れていない。

## 2026-12-07 CMバックエンド再試験

2c967edの変更ファイルblob一致を確認し、固定上流アーカイブ15977154501のMbed TLS 3.6.7をローカル生成。実暗号ライブラリを用いたmanager_cm_backend.cppはGCC/Clang C++14 ASan/UBSanともPASS。Provider/CTAP接続は既存の模擬契約のまま。実CTAPと製品Secure通信の再試験は未実施。

## 2026-12-08 M4/M6の完了境界

[0089の担当区分](0089-expansion.md)に従い、0092に直接依存する製品有効化・実保護Store接続・当該製品実機受入のみ[0114](0114-anchored-product-activation.md)へ移管する。本票の非依存実装・評価・必要ARM/実機試験は継続する。既存保護条件を緩和せず、評価構成を製品合格と扱わない。移管は本票の完了を意味しない。

## 2026-12-16 独立 CM と対象削除の結合

- CM の Access/Owner/Coordinator と Provider の同一性を検査。別の Provider が同じ番号の権限を返しても利用不可。削除では選択行の内部照合に加えて、同一 credential ID の重複を RP/ユーザーをまたいでも拒否し、全件確認後の世代・件数・CM権限を再確認する。比較用指紋は一時領域で消去。
- 製品向けSecureページはパスキーを選択したときに限り専用の準備条件を追加。実 Mbed TLS の試験で所有者だけの閲覧を拒否し、別 CM 認証後の一覧/個別取得、対象再認証と物理承認後の一件のみの削除、残存行の再取得、再送拒否、物理承認なし・保護失効時の拒否を確認（合成Provider、模擬TCP/Flash）。
- 固定上流 6ffcb811 / SDK 7c5f4d9b / fido2 2.2.1、ループバック限定ソフトTPM。製品minimalパッチとネイティブ試験構成各CTest 5/5、標準CTAP/U2F 22/22、ネイティブCM試験 7/7、C++ HTTP/CM→標準CMブリッジ 24/24（再起動後の対象不在・残存署名を含む）。GCC/Clang CM関連4件ずつ、Cortex-M0+ の CM バックエンド試験オブジェクトも合格。
- 標準CMブリッジとネイティブ読取りは別試験。旧RPを含む実ネイティブ保存の原子的削除・電源断整合、台帳の削除後照合、製品配備の受入とは区別。実機は0113。

## 2026-12-16 選択と台帳の世代一致

[0032](0032-credential-inventory.md) へ、選択済みCM行と同じ読取り排他で確認した一覧世代を渡す。保護台帳に明示的に取り込んだ後、同一機器に見当たらなくなった項目を「未確認」に戻し、サービス側登録は変更しない。依存先との統合は評価段階。

## 2026-12-16 台帳操作と個別削除後の照合

- [0032](0032-credential-inventory.md) のChromium結合で、合成Providerの同じ1件を取り込み、実パスキー画面から選択・対象再認証・物理承認後に削除。再取得で空の一覧になり、台帳側では明示再照合後に限り不明に更新。標準CTAP実装での検証とは分離した試験であり、旧形式を含む本番Flashの電源断保証にはしない。

## 2026-12-16 個別削除後の全行照合

- 上段の一覧・個別削除・権限制約・模擬試験は0089のM4評価範囲で確認。検索、RP絞込み、表示項目、1件確認と警告、再取得、別接続・期限切れ・誤PIN・権限不足の拒否を含む。WebHIDや汎用中継は使わない。
- ManagerCmBackend は、対象以外の投影全行（RP・サービス・アカウント・表示名・内部ID・利用者ハンドル）を長さ付きで順にSHA-256へ入力し、前後の同一性と対象IDの全RPからの消失を確認する。タグは保存・送信しない。読み損ね、順序変更、値変更、時限・認可失効、世代不整合は成功扱いせず再削除しない。これは削除後検査であり記録の原子性の保証ではない。
- 固定上流6ffcb811・SDK 7c5f4d9b・python-fido2 2.2.1の隔離エミュレーターで新規ビルド後にCTest 5/5、CTAP/U2F 22/22、C++ HTTP/CMブリッジ24/24（再起動後の残存署名・対象不在を含む）。別途、実Mbed TLS・lwIP・模擬Provider、GCC/Clang ASan/UBSan、Cortex-M0+向け試験オブジェクトも合格。
- 上流ブリッジと実TLSの試験は別。ネイティブ直結・旧形式移行・実Flashの原子性は本票で引き続き未完了。未成立構成は無効なまま。実機は0113、アンカー依存の製品配備のみ0114。
