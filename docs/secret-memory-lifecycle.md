# 秘密情報のRAM寿命・消去方針

関連: [0033](../issue/0033-secret-memory-lifecycle.md)、[0056](../issue/0056-local-storage-choice.md)、[0074](../issue/0074-secret-memory-hardware.md)。

## 所有者と寿命

| 秘密・経路 | 所有者・寿命 | 現状と残作業 |
|---|---|---|
| CTAP PIN復号・ECDH共有秘密・PINハッシュ | Pico Fidoの処理中だけ | 固定版cbor_client_pin.cの14個の局所配列にスコープ終了時の消去を追加。既存の明示消去も維持。 |
| CTAP認証トークン・session_pin・ECDH状態 | 上流認証セッション | Managerとは独立。上流の失効条件を維持する。Flashに保存されるトークン、起動時一時配列、session_pinの全失効経路は追加監査対象。 |
| FIDO資格情報の秘密鍵・暗号処理 | 上流のcredential、assertion、object_crypto_provider等 | 既存のzeroize、コンテキストfree、秘密鍵解放時消去を確認。全異常経路・Vaultの監査は残る。 |
| DRBG状態・乱数プール | RNG実装 | 有効な生成器の内部状態を毎回消去しない。0030と整合させる。上流random_bytes_getの静的返却配列に残る旧乱数は別途監査し、独自コードでは呼出し側所有のバッファを優先する。 |
| Managerパスフレーズ・KDF中間値・ラッピング鍵 | 呼出し元と認証処理のSecretBuffer | 既存のRAII消去を維持。入力・返却バッファの所有者も終了時に消去する。製品TLS/UI接続時に実際の全経路を検証する。 |
| Manager復号鍵・機密キー機能の鍵 | ManagerSecretLifecycle内の独立したSecretLease | 明示解除、個別期限、全体ロック、USB接続変更、権限変更で消去。共通処理実装済み。実際の鍵取得プロバイダー・製品イベント接続は未完。 |
| 復旧トークン・バックアップ平文・DEK | 登録・復旧・暗号化操作の呼出し元 | 既存RAII、登録取消・期限による失効を維持。製品の復号ストリームと一時コピーは追加監査する。Python OpenPGP試作は安全な消去を保証しない。 |
| OTPシード・生成コード | OTP処理・出力先 | 現行OTP計算のダイジェストはSecretBuffer。シード・戻り値は呼出し元所有。必要時のみ復号し、出力終了・取消・異常・ロックで消去する製品統合が残る。上流HID静的出力配列、TinyUSB送信待ちバッファ、QR/URI解析も対象。 |

上流の調査対象はPico Fido 6ffcb81191c7f4e44337e0eaecc788ba6db03b75、pico-keys-sdk 7c5f4d9b95d5c17531a45c74c673822242d4d376、Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5。Pico Fidoのcbor_client_pin.c、fido.c、files.c、credential.c、cbor_make_credential.c、cbor_get_assertion.c、cmd_authenticate.c、oath.c、vault.c、SDKのsrc/fs/object_crypto_provider.c、src/crypto_utils.c、src/rng/random.c、src/usb/hid/hid.cを参照した。上流全経路の監査完了を意味しない。

## 解除状態の管理

Manager認証と機密キー機能は独立。共通実装ではManager鍵の無操作期限5分・最大30分、機密キー機能は既定無効、明示解除後の無操作期限15分・最大30分を暫定値とする。機密キー機能の期限は設定可能（最大30分以内）。既定では対応するTLSチャネル終了で機密キー機能もロックするが、独立運用を選べる。通常キー入力では期限を延長しない。全体ロック、USB接続変更、失効した権限世代で秘密を消去する。製品の確定設定値ではない。

Manager鍵はチャネルだけでなくログイン毎の内部IDに束縛する。同じチャネルの再ログインでも旧鍵を使用できない。内部IDは外部に出す認証トークンではない。期限は本体時計で監視し、ブラウザの終了通知に依存しない。時刻の逆行・最大期限超過は拒否する。

SecretLeaseは使用前後に期限・許可を確認し、取得失敗・処理失敗・例外時に秘密を消去する。呼出し側は非再入・直列実行と定期pollを保証する。コールバックで秘密参照を保持しない。用途別の取得元と鍵分離、信頼済みの操作許可は製品のプロバイダーが保証する。事後検査は既に実行した副作用を巻き戻せないため、送信・保存などは許可を確認して確定する。割込みや別コアから直接操作しない。

## 消去API

C++14のSecretBufferとSecretLeaseは固定長・コピー禁止のRAIIを採用。C側はGCC/Clangのcleanup属性でスコープ終了（return/gotoを含む）を統一し、mbedtls_platform_zeroizeを呼ぶ。通常のmemset、free、delete、clearだけでは最適化後の消去を保証しない。

固定版Mbed TLSのplatform_util.cは環境に応じexplicit_bzero、SecureZeroMemory、memset_s、volatile関数ポインタ等を用いる。新しいGCC/Clangではコンパイラバリアも用いる。代替実装設定やLTOによる差を考慮し、生成されたバイナリで確認する。Windowsネイティブ実装でもSecureZeroMemoryを候補とし、現時点では別実装を追加しない。

## Manager・媒体の限界

秘密処理は本体または信頼済みネイティブ処理に限定する。秘密鍵・DEK・OTPシードを通常のブラウザUIへ渡さず、必要な入力・明示出力だけに限定する。TLSと権限分離が成立しない場合、機密機能を有効にしない。JavaScript文字列、GC、FetchやDOM、ブラウザ/暗号ライブラリ内部コピーは完全消去できない。可変Uint8Arrayのfillは管理する範囲のベストエフォートにすぎない。操作後に入力欄を消去し、機密応答にはCache-Control: no-store、localStorage・IndexedDB・Service Workerキャッシュ・恒久保存を禁止する。明示コピーはOSクリップボード履歴に残り得る。

Python試作もbytes/str、subprocessの入出力、例外などの複製を確実には消去できない。backup_openpgp.pyは診断をログに出さない方針だが、本体の実装の代用として秘密消去を保証しない。ログ、デバッグ出力、平文一時ファイル、キャッシュを避け、ネイティブOSでは利用可能ならページロック・ダンプ抑制を追加対策とする。ブラウザで同じ保護は保証できない。

RAM消去とFlash/SSD削除は別。ウェアレベリング、旧世代、スワップ、クラッシュダンプ等に残り得る。媒体上の平文を避け、暗号化・鍵の管理を優先する。電源断・強制停止で終了処理は実行されず、レジスタ、スタックの複製、DMA、ライブラリ内部、OS侵害、物理読出しには完全消去を保証しない。

## 検証

- GCC/Clang x86-64: secret_lease、manager_secret_lifecycle、pin_secret_cleanupの各3件をASan/UBSan + O2およびO2単独で実行、計12件PASS。システムMbed TLS 3.6.5と最小ABI宣言を使用。ライブラリ自体はサニタイザー未適用。固定版3.6.7のホスト試験とは区別する。
- C側試験は通常終了・return・gotoを確認。消去関数をラップし、対象配列の寿命内で消去後のバイトを確認する。
- Clang Cortex-M0+/M33のO2オブジェクトに32バイト消去呼出しのrelocationを確認。リンク済みRP2350製品やLTOの検証ではない。
- 固定版上流の宣言一致数を確認。prepare-firmwareの全Python試験と変更後のCTAP全回帰は未実施。
- [Pico 1 UF2生成 #47050803484](https://github.com/hatolife/keycore/actions/runs/47050803484) は成功。対象artifact-build 0923f20408e0e73ff33cf5061bed9a3de79c49c5。baseline/minimal/integratedおよびsplitの生成に成功。minimal/integratedの製品ELFでcbor_client_pinからmbedtls_platform_zeroizeへの直接呼出しを確認。全経路の消去、LTO構成、RP2350製品、容量差分は未確認。
- 再現用: scripts/test-secret-lifecycle-host.sh、scripts/test-manager-credential-host.sh。固定版ヘッダと同じ版のlibmbedcryptoを用意する。build-auth.shはPIN処理の逆アセンブルを保存する。

## 再開地点

0024/0025/0028/0031の製品Manager認証・TLS・復号処理、0021のOTP登録・出力の統合時に、所有権と失効の全イベントを実配線し、復号後バッファの消去と権限失効を結合試験する。上流の残る秘密経路・LTO・CTAP回帰・0029容量確認を済ませてから0033を完了する。物理実機でのみ確認できる内容は0074で追跡する。

## 第3段階: OTPの数値一時秘密消去（2026-12-03）

[3a8a84d](https://github.com/hatolife/keycore/commit/3a8a84d69d53c5fbc7896171626aeecba0d39a6d) でOathCodeCleanupを追加。OathOutputGateの候補コード、consumeHotpの永続化前後のコード、HMACの動的切り詰め中間値、formatOathCodeの値渡し引数をスコープ終了時に消去する。出力引数・認証判定・カウンター永続化順序は変更しない。暗号依存のない既存ホストターゲットを維持するため、32ビット数値に限定したvolatileストアを使用し、暗号バッファは従来のMbed TLS zeroizeを継続する。戻り値・呼出し元の出力バッファ・レジスタ・ライブラリ内部のコピーは対象外。

ローカルの再現プローブ（同一消去ガード）をGCC/Clangの-O2と-O2 ASan/UBSanで各1件、計4件PASS。最適化済みx86-64の両コンパイラで4バイトのゼロ書込みを逆アセンブル確認。取得した共通処理を手元で再構成した統合プローブも同4構成PASS（出力成功、計算失敗、失効、例外、HOTP永続化失敗、書式変換）。リポジトリ全体のCMake試験、固定版Mbed TLSによるOTP RFC試験、製品ARM/LTOは未実行。OTPシードの取得・復号・送信先の消去、Manager製品統合、上流監査、全体回帰は残る。

## 第4段階: FIDO資格情報・派生鍵の局所消去（2026-12-03）

[df9b397](https://github.com/hatolife/keycore/commit/df9b397a0b358b24aa74163a8637c63d82f67544) で固定版Pico Fidoのminimal/integrated準備処理を拡張。makeCredential/getAssertionのHMAC拡張のECDH共有秘密・復号salt・資格情報派生鍵・平文HMAC出力、largeBlobKeyの局所コピー、attestationの秘密鍵、fido.cのverify_keyの秘密鍵・derive_keyの中間鍵・証明書初期生成の秘密鍵、計14配列にcleanupを適用。largeBlobKeyはCBORエラーのgotoより前に宣言し、初期エラー時の未初期化スコープ進入を避ける。既存明示消去とプロトコルのレスポンス・セッション状態は維持する。baselineは変更しない。

固定コミットから取得した上流3ファイルで置換対象の一意性を確認。ローカルで同じcleanup属性・配列宣言・goto/return構造を再現し、システムlibmbedcrypto.so.16にリンクしたGCC/Clangの-O2および-O2 ASan/UBSan、計4構成PASS。32/64/67バイト消去後の全バイトと呼出し回数をラッパーで検証。両コンパイラの最適化済みx86-64逆アセンブルで消去ラッパーへの呼出しを確認。再現プローブの結果であり、追加したリポジトリの試験自体、上流ファイル全体のコンパイル、固定版Mbed TLS・ARM製品・LTOの試験はまだ実行していない。試験フィクスチャとホスト消去試験を拡張し、次の製品生成ではcredential-secret-disassembly.txtに対象5関数を保存する。

残りは起動トークン一時コピー（file_put_dataの所有権確認）、PIN残経路、CTAP応答・継続認証状態の寿命、上流Vault等、製品Manager/OTP統合、製品全回帰。全RAMの完全消去を保証しない。

## 第5段階: PIN・Vault・所有ヒープ・用途別期限（2026-12-03）

- [PR #7](https://github.com/hatolife/keycore/pull/7): PIN検証HMAC、一時秘密鍵、起動認証トークン、Vault一時復号鍵の計7局所配列を消去。初期CBORエラーが宣言を飛び越えないよう配置を調整。
- [PR #10](https://github.com/hatolife/keycore/pull/10): 所有するaut_data、継続要求datax、credBlobの解放前消去、サイズオーバーフローと割当失敗の検査、assertionのext配列の消去。借用credBlobは消去しない。KEEPALIVEは独立したゼロ初期化フレームに変更し、送信時の古い応答混入を防止。固定版TinyUSBが送信データを同期コピーすることを確認。
- [PR #12](https://github.com/hatolife/keycore/pull/12): 所有者セッションとManager鍵の無操作/最大期限を同じ設定値で更新し、設定変更で旧セッション・鍵を失効。上限30分・従来初期値を維持する暫定実装。機密キー機能の逐次出力前ガードと失敗後の鍵消去を追加。設定の認可と製品イベント接続は上位側の責務。

ローカルx86-64: PIN/Vaultと所有ヒープの再現プローブ各6構成、リポジトリのManager寿命試験6構成（GCC/Clang、O2・ASan/UBSan・LTO）PASS。システムlibmbedcrypto.so.16と最小ABI宣言を使用。Manager試験・依存ヘッダーはPR #12のblob SHA一致。上流製品全体のコンパイルではない。ソースアーカイブ7ed3768のSHA256確認後、prepare-firmware実ファイルと試験フィクスチャで試験を実行。並行追加のBOOTSEL変換に必要なフィクスチャを補正し1/1 PASS。全体test-local.sh hostはMbed TLS開発ヘッダー不足によりCMakeのmanager_inventory_documentで停止し、全回帰未完了。

### 残存経路と所有権

| 経路 | 監査結果・次の作業 |
|---|---|
| 起動時認証トークン | file_put_dataからflash_program_blockへの同期コピー後に、二つの局所元配列をKEYCORE_PIN_WIPEで片付ける。Flashキャッシュは永続化完了まで保持が必要。 |
| Flashキャッシュの借用 | file_get_data/flash_readの戻り値をpaut.data/ppaut.dataが参照する。借用参照が生きている間はキャッシュ全体をゼロ化しない。所有権と失効を上流認証処理と整合させる。 |
| CTAP応答・要求 | 最後の要求履歴にはCIDだけを保持する。USBタスクが受信フレームと組立済み本文を片付け、処理コアに貸した場合は完了通知を待つ。応答は最終送信完了かつGET RESPONSE保留なしの場合だけ消去する。取消・切断時に未返却の借用領域をIRQから強制消去しない。 |
| 継続認証状態 | getNextAssertion の credsx・datax は有効期間中のみ所有スレッドが保持。RP2040 と Linux 評価環境は保持中のみ最大1 ms単位で待機し、上流の有効期間満了・処理終了時に解放する。IRQ や転送側から解放しない。 |
| Manager の CM・台帳 | 画面所有のPIN/再認証配列は送出直後または失効時に消去。受信配列は変換直後、取込みの一時指紋は処理完了・取消・失効時に破棄。Fetch/JSエンジン内部のコピーは保証対象外。 |
| Manager/OTP | 0021の出力、0026/0027の認可済み照合、0031/0035の暗号化転送は評価構成で期限・失効・異常時を検証。独立アンカーによる製品鍵の寿命は0114。 |
| 検証 | 固定版Mbed TLS/上流のホスト回帰、minimal/integrated生成とリンク済みELFでの検査は[0033](../issue/0033-secret-memory-lifecycle.md)参照。実機は0113。 |

試験は寿命境界と選んだ経路の消去を対象とし、全RAMやストレージの完全消去を保証しない。
