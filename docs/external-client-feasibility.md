# 外部認証器と限定クライアントのRP2040成立性評価

関連: 0095、0053、0054、0028、0036、0098、0096、0093。2026-12-08。

## 外部認証器

| 経路 | MCU側の責務 | 評価 |
|---|---|---|
| ブラウザ＋外部FIDO2 USB/NFCキー | WebAuthn RPの登録・署名検証・保存 | PC側が認証器を扱う。RP2040のUSBホストは不要。 |
| ブラウザ＋スマートフォン | 同上 | hybrid transportはOS/ブラウザとスマートフォンの対応次第。MCUにBLE実装を要求しない。 |
| Windows Hello等、対応パスキープロバイダー | 同上 | 対応ブラウザ・OS・プロバイダーごとに確認。 |
| 任意PCクライアント | 個体信頼済み暗号化通信、登録鍵の所持証明、対象別認可 | 専用exeを必須とせず、ブラウザ拡張も任意。 |

WebAuthnには安全なコンテキストと有効なRP IDが必要。USBネットワークのIPアドレスに対するHTTPSだけで利用可能とは仮定しない。個体の信頼確立、安定した名前とRP ID、証明書の名前検証を含む実ブラウザ試験が必要。警告無視、HTTP降格、外部CDN依存は禁止。登録・認証時にはchallenge、origin、RP ID hash、type、UP/UV、資格情報ID、許可アルゴリズム、署名を検証し、再利用を拒否する。同期パスキーの署名カウンターだけを再生防止の根拠にしない。既存の専用PIN/パスフレーズと独立復旧を維持し、外部パスキーを解除鍵や所有者認証に自動変換しない。

## PC登録とWebAuthn評価（2026-12-16）

- `tools/manager_device_trust.py` に別経路で固定した登録局のP-256公開鍵とSHA-256、個体ID・IPv4、独立確認済みの現用改訂・UTC供給元を渡す。登録ごとに個体証明書の指紋とKCTR署名、個体CN・単一IP SAN、サーバー用途・有効期間を検証する。登録局鍵と個体鍵は共用しない。
- `paired_client.read_registered` は1個体の公開証明書だけを専用TLSコンテキストに読み込み、送信直前・受信後にも借用を再検査する。失効/改訂変化/時刻取消後は既存借用を復活させない。再起動後の最新性やPCへの真正な初回指紋配送は別の信頼境界。OSのルートを変更しない。
- Python `cryptography` を使い、`python3 tests/test_manager_device_trust.py` と `scripts/test-manager-tls-host.sh` でテスト用個体証明書・KCTR相互運用と独立ループバックを検査。既存の専用CA版 `read_one` は比較用。
- `python3 tests/test_webauthn_local_rp.py` はPlaywright/Chromium・python-fido2 2.2.1で隔離した仮想USB認証器をその都度生成。localhostの試験RPで登録・別challengeの本人確認必須署名を照合する。[Secure Contexts](https://www.w3.org/TR/secure-contexts/)のローカル開発環境だけが対象。証明書例外やCORS緩和を使わない。USBネットワークのIPをそのまま製品RPに採用できる根拠ではなく、実キー・スマートフォン・拡張は未判定。

## Pairedの限定契約

- 登録・失効・権限変更はSecureの所有者認証と対象別再認証を必要とする。鍵を所有者認証とは独立させ、秘密鍵の本体転送を必須としない。クライアント識別子と登録世代は再利用しない。
- 登録鍵所持証明は個体信頼済み暗号化チャネルと新規challengeに拘束する。再生・切断・モード変更・失効時は要求と応答を無効にする。登録状態は既存保護保存の独立アンカー条件を満たす必要がある。
- 許可候補は登録クライアントごとの個別OTPコードまたは個別パスワード取得。対象は内部の安定IDと用途に拘束する。未登録、対象違い、旧登録世代、旧接続、旧アクセス世代は拒否する。記録IDを別の秘密に再利用しない。
- クライアントの登録鍵と保存庫の解除を分離する。許可判定を解除鍵として使わない。HOTPの状態更新は既存の排他・原子確定が必要。応答送信直前にも失効と解除を再検査する。ブラウザ拡張は入力先の明示確認を要求し、自動一括取得を設けない。
- 一般設定、認証情報の一覧、登録・失効、秘密一括出力、OTPシード、FIDO秘密鍵、汎用CTAP中継は禁止。Basic/Restrictedへ降格しない。

## 現行実装と今回の差分

既存 ManagerAccess はPairedEncryptedとpairedScopeを要求し、ReadOtpCode/ReadPassword以外を拒否する。一方、ManagerHttpChannel/ManagerHttpRouterはHTTP/VerifiedHttpsのみを扱い、OathManagerServiceはSecureの所有者セッション・解除リースを要求する。manager_paired_log等のpairedは所有者画像とデータ画像の一括確定を表し、外部クライアント登録の実装ではない。

今回、内部で検証済みの登録情報と要求のclient、record、registration、用途、channel、access世代を一致させる共通判定を追加した。登録が存在しない場合は空の登録情報を渡し拒否する。これは署名検証、challenge消費、登録保存、セッション確立、解除鍵管理を実装するものではない。現行のPaired経路は有効化しない。

局所ホスト試験: GCC C++14（警告をエラー化、ASan/UBSan）、Clang C++14（警告をエラー化）で対象/用途/世代/接続の不一致、空登録・不明用途、正常OTP/Passwordを検証し合格。追加テストをCTestに登録。全体CTest、ARM生成・実機試験は未実施。

## 資源・採用条件

RP2040のSRAMは264KB。PC/OS側で認証器選択を行えばUSBホストやhybrid通信の資源は不要だが、RP側の署名検証、厳格なCBOR/JSON解析、登録鍵の保存、既存TLSとの共存が必要。対象別認可の固定長構造体だけから製品の成立性を判断しない。

試験構成は単一接続・固定上限・既存TLS/暗号実装再利用を候補とし、製品と同じ固定依存でFlash/静的RAM、両コアのスタック高水位、ヒープピーク、登録/認証/個別取得の最大処理時間、キーボードと標準FIDO応答遅延を測定する。0050/0073の予算管理・実機評価に整合させる。0024/0028/0098のSecure信頼登録・保護Store/乱数条件が未成立のため、現段階では機密機能を製品公開しない。

高容量・複数同時接続・高負荷暗号構成はRP2040の実測で不成立なら0096へ、Secure Boot/TrustZoneによるハードウェア分離は0093へ。外部アンカーの保証は0098/0092で評価する。実測がないためRP2040での不成立を断定しない。

## 相互TLSのホスト成立性評価

独自の署名・暗号化通信プロトコルを追加する前に、既存TLS 1.2 ECDHE-ECDSA/P-256/AES-128-GCM構成を再利用した相互TLS（mTLS）を比較候補とする。標準TLSハンドシェイクで鍵の所持を検証し、その結果と個別登録情報を結合する。既存ManagerTlsMbedTlsはクライアント証明書検証を無効にしているため、現在のVerifiedHttpsをPairedEncryptedへ読み替えてはならない。採用時にはPaired専用の設定・信頼境界を追加し、認証済みチャネルごとに失効、要求の再利用防止、対象別権限、解除リースを検査する。証明書期限の検証には信頼できる時刻等の設計も必要となる。

`python3 tests/test_manager_paired_tls_candidate.py -v` をローカル実行し合格。Python標準ssl/OpenSSLのループバックで毎回一時CA/証明書を生成し、登録済みクライアントの成功、同一CA発行でも未登録の拒否、登録解除後の拒否、別CA・証明書なし・サーバー名違いの拒否を確認した。試験は証明書のSHA-256 fingerprintを登録対象とし、証明書更新時は再登録が必要となる方式を模擬する。試験で秘密データの出力は行わない。証明書の発行/更新・信頼配布・保護保存、接続中の即時失効と要求ごとの再検査、WebAuthnによる所有者認証、ブラウザ拡張のクライアント証明書選択は未検証。既存固定版Mbed TLSの実装・ARM資源計測ではなく、標準プロトコル候補の成立性評価に限定する。正式採用は未決定。

## 2026-12-08 共通実装と固定版Mbed TLSによる検証

- `ManagerClientRegistry`: 1〜16登録、8+48N byteの固定長画像。1登録は1証明書指紋・1用途・1記録IDに限定し、登録ID/世代を再利用しない。登録変更はCAS、確定結果不明は停止し、空領域を自動初期化しない。
- `ManagerClientOwnerReservation`: 既存の所有者認証・対象別再認証・解除世代・FIDO世代・書込み排他を登録/失効へ適用する。別の独自認証機構は追加しない。
- `ManagerClientGate`: 個体信頼済み相互TLS接続、登録世代、対象、操作、要求番号、用途別解除世代を拘束し、実行前/配送前に検査する。無操作5分/最大30分は評価値。実秘密取得・HOTP確定とHTTP/USB接続の統合は未完了。
- `ManagerTlsMbedTls::startPaired` と `ManagerTlsIdentityGate::startPaired`: TLS 1.2の既存暗号スイートを利用し、専用CAによるクライアント証明書の検証を必須とする。信頼済み時刻、証明書保持・期限検査が成立しない場合は開始を拒否する。通常HTTPSではクライアント指紋を取得できない。CAの真正性・保護保存、時刻源、信頼世代の実接続と失効、接続中の証明書期限条件を製品側で確定する必要がある。
- 固定版Mbed TLSの実ライブラリと有限BIOで登録証明書、同一CAの未登録証明書、別CA、証明書なし、旧個体信頼世代、未登録個体、接続中の失効、通常HTTPSの分離をGCC/Clang C++14 ASan/UBSanで検証済み。秘密の取得は模擬。ソースsnapshot fa21218a + 本票差分のホストCTestは139/139 PASS。実USB/ARM/実機の合格ではない。
- RP2040向け固定Mbed TLS設定は `MBEDTLS_HAVE_TIME_DATE` と `MBEDTLS_SSL_KEEP_PEER_CERTIFICATE` が未定義。変更後のヘッダーはこの設定でも構文検査合格、相互TLSは無効のまま。0050のSS44全入力拡張評価ではヒープ範囲約24KBの例があり、相互TLS追加構成のピークをここから推定して採用しない。ARM生成と実時間/RAM計測は未実施。
- WebAuthn実ブラウザ試験は環境管理ポリシーで独立CA使用のHTTPSページ遷移を拒否され未完了。0098から独立アンカーの実装・採用判断は0092へ引継済み。Secure、時刻、乱数、保護Store、個別解除が成立するまで製品Pairedを有効化しない。

### 製品HTTP・解除ライフサイクル接続の評価

`ManagerHttpChannel::allowed` と `ManagerHttpRouter::allowed` はHttp/VerifiedHttpsとPublicInfo権限を要求するためPairedを拒否する。また `ManagerSecretLifecycle` のfeature鍵利用はSecureモードとaccess世代に拘束され、Paired移行時に失効する。Pairedの成立にこれらの拒否条件を緩和しない。専用の限定要求経路、接続/要求に拘束したCSRF・Origin検査、個別の用途別解除リースと保護鍵取得、応答消去・配送失効、HOTPの原子的確定を製品側で結合する必要がある。登録クライアントの証明書だけで秘密の解除や所有者権限を発行しない。現在のゲートはこれらを要求する内部契約まで実装した段階であり、ブラウザ拡張またはPCクライアントの製品APIを公開したわけではない。

## 2026-12-08 Paired専用HTTP・解除・実TCPとPC参照実装

通常HTTP/HTTPS経路を変更せず、`ManagerClientExchange`、`ManagerClientUnlock`、`ManagerLwipPaired` を追加した。既存のTLS、lwIP、秘密バッファ、保護ログを再利用する。製品のPaired capabilityは未有効化。

- 評価プロトコルは1 TLS接続につき1個別要求。POST /api/v1/paired-otp または /api/v1/paired-password のみ、本文はlittle-endian u64の要求番号と記録ID（16 byte）、応答上限256 byte。厳格なHTTP構文、Host、HTTPS Origin、非ゼロの32桁小文字16進CSRFを検査する。登録済み証明書でも用途違い・対象違い・失効・期限切れを拒否する。
- CSRFの生成・承認済み接続への受渡しは製品Serviceの責務。ホスト試験の固定トークンは製品へ使用しない。応答はno-store、配送前と配送中に再認可し、秘密バッファを消去する。WANT時は同一ポインタと長さを維持する。失効時に未配送バッファを破棄するが、既に送信済みのデータを取り消せるわけではない。
- 独立解除リースは明示承認と登録・接続・用途・対象・世代に拘束する。評価上限は5分。Secureの秘密鍵リースをPairedへ移さない。物理操作のみを所有者認証や実鍵解除の根拠としない。実データ鍵の取得・HOTP確定は別途製品接続が必要。
- lwIP専用アダプターは管理netifと単一接続に限定し、通常ManagerLwipTransportと同時駆動しない。信頼・USB・アドレス変更時に停止し、受信待機中にも登録失効を検査する。固定lwIP/Mbed TLSを用いたGCC/Clang ASan/UBSan試験で正常個別取得、未登録・証明書なし、期限切れ、即時登録失効、信頼世代変更、既存Basic/Secure回帰に合格した。
- 実HMAC・既存アンカー付きログと模擬Flash/アンカーで失効時の電断257位置、巻戻し拒否、再登録、確定結果不明からの再起動を検証した。実独立アンカーの保証ではない。
- `tools/paired_client.py` はPython標準ライブラリによる任意PC参照実装。専用CA、個体証明書指紋、サーバー名、クライアント証明書を検証する。単一取得、応答長制限、no-store、リダイレクト拒否、再試行なし、応答bytearrayの消去を実装した。Python/OpenSSL内部の全メモリ消去までは保証しない。製品からのCSRF発行・受渡し、実秘密取得、ブラウザ拡張は未実装。
- d87aa3cのソースartifact 16140902730と本票関連差分のローカルCTest 139/139 PASS。固定lwIPはartifact 16140877884をupstream-lockと照合した。固定依存の追加試験はホストで実施した。ARM製品生成、RAM/Flash/処理時間、実USB・実機は未検証。

次の製品判断は0024/0028/0030/0092/0101の保護条件成立後に行う。個別解除方式・CSRF発行の重要な選択を既成事実化せず、必要な仕様判断は0052の個別票へ分離する。ブラウザ拡張は対象サイトとユーザー承認を拘束し、任意Originへの許可やCORSの全面緩和を行わない。WebAuthnは独立CAを利用する実ブラウザ試験が環境管理ポリシーで未成立のまま。評価プロトコルのホスト成功を製品での有効化とみなさない。

### Pairedの短期時刻（M4評価）

- 検証済みUTC、単調ミリ秒、時刻世代を `ManagerClientTime` へ渡す。証明書検証と同じUTCが整合しない場合、世代変更・巻戻り・固定期限（最大300秒）には失効。受付再開には新規の時刻世代とモード再選択が必要。ホスト試験の時計は実機の信頼根にならない。
- 相互TLSの読書き前にも個体・専用CA・相手の証明書期間を確認。PC参照クライアントは単調時計で5秒に達した応答を利用側へ渡さない。この期限はコールバックへの配送条件で、OSの名前解決や通信自体を必ず5秒以内に中断する保証ではない。
- [0095](../issue/0095-external-clients.md)にARMの通常拒否・分離評価値と実機待ちの範囲を記載。

## 参考

- W3C WebAuthn Level 3: https://www.w3.org/TR/webauthn-3/
- MDN Web Authentication API: https://developer.mozilla.org/en-US/docs/Web/API/Web_Authentication_API
- MDN PublicKeyCredentialRequestOptions: https://developer.mozilla.org/en-US/docs/Web/API/PublicKeyCredentialRequestOptions
- Raspberry Pi MCU: https://www.raspberrypi.com/documentation/microcontrollers/microcontroller-chips.html
