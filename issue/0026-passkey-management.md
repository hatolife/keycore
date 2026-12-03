# 0026 パスキー管理 (D/G)

親: [0024 ローカル統合管理ツール](0024-local-management.md)
状態: 作業中
進捗: 標準CTAP列挙・個別削除対象の再照合試験済み、認証付き実接続・削除残り

- [ ] 接続中のKeyCoreに保存されたdiscoverable credentialの一覧を取得し、サービス/RP ID、アカウント名・表示名、件数・空き容量を表示する。検索・サービス別絞り込みにも対応する。
- [ ] 個別削除は対象を明示して確認し、所有者確認と必要な物理操作を要求する。削除は復元できないこと、登録先サービス側の登録情報までは削除されないことを表示し、成功後に再取得する。初期版では一括削除を設けない。
- [ ] 標準CTAP Credential Management、PIN/UVとcm権限を優先して利用する。登録は通常のWebAuthnフローを維持する。非discoverable credentialや他デバイス/クラウド上のパスキーを一覧化できるとは扱わない。
- [ ] Chromium WebHIDではFIDO HIDが保護されるため、ネイティブCTAPクライアント/OSの制約を調査する。設定用HIDに汎用CTAP中継、秘密鍵読出し、権限回避の経路を追加しない。必要ならローカルバックエンドを0025と合わせて設計する。
- [ ] PIN変更・認証情報ストレージ容量/デバイス情報表示を追加候補とする。全初期化は別の明示チケットとし、通常の個別削除に含めない。
- [ ] 模擬認証器と固定版上流エミュレーターで、一覧/空状態/複数RP/削除/再起動後の不在/誤PIN/権限不足/切断/誤デバイス操作を検証する。実機は最終段階。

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
