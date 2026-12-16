# 0021 TOTP/HOTP拡張 (G)

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 作業中
進捗: M4評価分はブラウザ登録・同期、直接割当と専用層、USB配送、失効、12構成のARMコンパイルまで合格。実機は0113、製品有効化は0114。

- [x] 固定版Pico Fido v8.0 src/fido/oath.c を確認。
- [x] 上流はOATHの秘密管理・HMAC計算・HOTPカウンター更新を持つ。既存の暗号を利用する。
- [x] 単独Calculate経路にPROP_TOUCHの物理承認チェックが見当たらず、Calculate Allではtouch_requiredを別扱いする。Verify HOTP側にはcheck_user_presenceがある。既存の動作をそのまま安全と判断しない。
- [ ] OATHを明示選択する追加ビルド。初期minimal/integratedはOATH/OTP無効のまま。
- [ ] 管理とコード取得の許可、全計算経路の物理承認ポリシー、バルク取得制限を決定し試験。
- [ ] RFCテストベクトル、HOTP成功時のカウンター永続化・電源断、拒否時不変、TOTP時刻の扱いを試験。
- [ ] 物理承認・実機の永続化の最終確認。

TOTPはPC側から時刻ステップを与える既存OATH方式を初期候補とし、RTC/キーボード自動入力は後続。通常キーマップやマクロから物理承認を生成しない。秘密のログ出力・平文設定ファイルへの混入を禁止。認証用BOOTSELと設定用操作を分離する。実装・有効化はまだ行っていない。

参照: https://github.com/polhenarejos/pico-fido/blob/6ffcb81191c7f4e44337e0eaecc788ba6db03b75/src/fido/oath.c

将来のTOTP/HOTPシードの暗号化移行・保存保護は [0031](0031-encrypted-backup.md) と連携して検討する。通常の設定エクスポートにシードを含めない。移行可否は0057の確定方針に従う。

TOTP/HOTPのissuer・アカウント名・方式等の非秘密情報は [0032 認証情報台帳](0032-credential-inventory.md) の対象とし、シード移行とは区別する。使用中のシード・一時情報のRAM寿命と消去は0033と連携する。

## コード生成共通処理

`auth/oath/otp.hpp` にMbed TLSの既存HMACを利用するHOTP/TOTP計算を追加。SHA-1/256/512、6/8桁、64bitカウンター、TOTPの基準時刻と周期を扱う。HMAC中間値は0033のSecretBufferを使用。不正パラメータとHMAC失敗時は出力を変更しない。初期の128バイトシード上限は共通処理の制限であり推奨鍵長ではない。呼び出し元が鍵長ポリシー、所有者認証、物理承認、試行制限、時刻信頼性を強制すること。HOTPカウンターを更新せず、秘密の読み出し・出力経路も持たない純粋な計算モジュール。数値コードのゼロ埋め表示は上位で行う。

固定版Mbed TLSの実ソースを使う専用ホスト試験を追加。RFC 4226 Appendix Dの10ベクトル、RFC 6238 Appendix Bの18ベクトル、および境界/不正入力8検査をGCC/Clang C++14 ASan/UBSanで各1実行PASS。`MBEDTLS_DIR=/path/to/pinned/mbedtls sh scripts/test-oath-host.sh`。ホスト限定の最小暗号設定を利用し、製品側の設定は変更しない。OATHモジュールの有効化、権限ポリシー、HOTPの電源断耐性、Manager接続、実機・ARM生成は未実施。

参考: https://www.rfc-editor.org/rfc/rfc4226.html
参考: https://www.rfc-editor.org/rfc/rfc6238.html

## 実機検証の分離（2026-12-03）

実機での合否確認は [0070](0070-oath-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。有効版の生成・実装を継続する。

## 0057の確定方針反映（2026-12-03）

[0057](0057-oath-choice.md) の全7問を決定済み。以下を従来の候補案より優先する。実装・ホスト/実機試験は残る。

- [x] TOTP/HOTPを個別にビルド選択可能とし、両方・片方・無効の構成を検証する。TOTPを先行し、HOTPの原子的カウンター更新・電源断・応答消失・再試行時の再利用防止が成立するまでHOTPを無効とする。コードは永続化成功前に外部へ出さない。
- [ ] 共通保存庫・権限基盤を利用し、初期はシード読出し・バックアップ禁止。将来の登録時の移行保護レベルと強化のみの変更は0053/0055の明示変更・安全性検証まで有効化しない。
- [ ] Managerの個別表示・コピー・物理HID出力を優先し、ManagerからのHID要求は初期候補。外部アプリ・ブラウザ拡張は後続。項目/方式別認証、用途限定解除、新規物理承認、全計算経路の権限検査、回数制限、一括取得禁止、誤フォーカス・Enter既定無効を検証する。
- [ ] Managerによる時刻同期と単調タイマーの時刻源を実装し、外部RTCを追加可能にする。未同期・期限超過・電源断・時計ずれ・巻戻し・任意時刻指定の対策を検証する。
- [ ] Base32、otpauth URI、QR画像ファイル・クリップボード画像のローカル解析と明示登録を先行。カメラと既存アプリ移行形式は後続。入力上限・未対応形式・重複・カウンター・部分失敗・秘密非残留を検証する。
- [ ] Manager選択、固定IDのキー割当、専用レイヤー、物理承認を維持した組合せ/Tap Dance連携。削除済みIDの再利用・誤割当、無効参照・ロック時の出力拒否、共有用出力での匿名化と明示再割当を検証する。

0053〜0056の通信・認証・保存庫・秘密消去条件を維持する。RP2040で条件が成立しない機密機能は延期。0070の実機評価は未実施。

## 時刻管理・HOTP保存順序の共通処理（2026-12-03）

- [x] `keycore/auth/oath/clock.hpp`: UTC同期と64bit単調ミリ秒時計を分離し、未同期・逆行・期限超過・推定誤差超過時は拒否する。同期は毎回、内部認証層による対象拘束付き再認証を要求する。暫定上限は24時間、誤差5秒、発振器誤差100ppm。誤差条件で先に失効することがある。PC時刻の正当性は保証しない。
- [x] `keycore/auth/oath/hotp_counter.hpp`: 固定ID・旧カウンター値の比較付き永続化成功後のみコードを返す。コミット前失敗、コミット済み応答消失、競合、読出し/計算失敗、最大値を模擬。応答消失後は次のカウンターを使用する。
- [x] `tests/oath_clock.cpp` と `tests/hotp_counter.cpp` をGCC/ClangのC++14、-Wall -Wextra -Werror -pedantic、ASan/UBSanで各々直接コンパイル・実行し4/4 PASS。CMake/CTest登録済み。GitHub取得時のblob SHAとローカル試験対象のSHAが4ファイルとも一致。
- [ ] 同期・再同期の実Manager操作、操作対象拘束の再認証、任意時刻指定抑止、実タイマーと実測誤差の検証。HOTPの共通処理はストアの原子的永続化・確定不明時の再読込・ID/秘密との拘束・登録削除との排他を前提とする。模擬Storeは実Flash電源断の保証ではない。
- [ ] 0053〜0057のSecure通信、保存庫、権限、回数制限、物理承認、秘密寿命、登録解析・GUI・固定ID割当・各出力経路、ビルド組合せとARM生成を接続する。通常版OATH/OTPを無効のまま維持し、HOTPを有効にしない。

ローカルにリポジトリ全体を取得できないため、今回の試験は新規共通処理と専用テストに限定した。全体回帰と実機試験は未実施。0070は実機試験の追跡先であり、製品統合の未完了事項は0021に残す。

## OATH権限・登録解析・個別選択の拡張（2026-12-03）

- [x] `auth/oath/access.hpp`: 個別出力の入場判定と全項目共通5秒間隔の取得制限（項目別制限も満たす保守的な暫定値）。ロック、方式別の所有者/物理承認、追加再認証、並行/再入、途中切断の再確認を要求する。Pairedは初期無効。取得証拠の一回限り消費・固定ID/操作/接続世代への拘束・保存庫生存確認は信頼済み呼出し元の責務。再起動を越える取得制限は未実装。
- [x] `configurator/oath-import.js`: ローカルBase32/otpauth URI解析。重複/未知パラメータ、不正なBase32末尾・桁数・方式・カウンター・issuer不一致を拒否。暫定シード16〜128B、周期15〜120秒、入力4096文字。QRデコード・明示登録UI・重複項目の確認・実保存は未接続。返却Uint8Arrayの消去は呼出し側、JS文字列の物理消去は保証しない。
- [x] `auth/oath/selection.hpp` と `keycore/CMakeLists.txt`: oath_totp/oath_hotpを独立した明示選択のINTERFACEターゲットとして追加。既定選択は変更しない。両方、片方、無効の4組合せを外部CMakeプロジェクトから実際にリンク・コンパイル・実行した。これは共通部の選択であり製品UF2の有効化とは異なる。上流OATH/OTPの製品無効化は維持。
- [x] `auth/oath/format.hpp`: 6/8桁のゼロ埋め、数字キーHID usageへの変換（Enter/修飾キーなし）。実送信の排他、配列/フォーカス確認、送信完了・中断と秘密バッファ寿命は未接続。
- [x] ManagerAccessにSynchronizeOtpTime、ReadOtpCodeFresh、RequestOtpHid、RequestOtpHidFresh、RegisterOtp、DeleteOtp、ChangeOtpPolicyを追加。既存ManagerOwnerSessionで操作と対象に拘束した一回限り再認証、物理承認不足、期限切れ、切断時拒否を試験。表示/コピーの対象・方式の拘束、時刻同期の提案内容拘束、実物理証拠発行、実通信は上位統合に残る。
- [x] 新規ホスト試験: oath_access/oath_format/oath_managerのGCC・Clang C++14 -Wall -Wextra -Werror -pedantic ASan/UBSan各PASS（計6実行）。oath_selectionはGCC/Clang各4組合せ（8実行）と実CMake外部構成4組合せPASS。Node.jsのoath_import試験PASS。直接取得した関連ファイルのblob SHAと試験対象のSHA一致。CTestおよびローカル回帰への登録済み。全体回帰・実機・製品ARM生成は未実施。

コミット: 26f77ae / bc03506 / 9225da8 / 548a0e8 / 5ef213a / f52bcc9 / 46eb9db / 6c68d08 / 3d3866c / 178f09b / 52fe65a / c0c897a / a175f33 / 0a23f4c / 463841b / dd8c260。

### 製品統合の残作業と依存

0025の実Secure/TLS通信・権限境界、0028の実所有者認証、0031の保存庫世代管理・物理Flash/秘密保持、0033の秘密経路を利用する。これらの未接続部分を仮の許可や平文保存で代替しない。OATH側の暗号化レコード形式・固定IDと削除済みID管理、実保存とカウンターの確定不明時処理、Manager登録/時刻同期/出力UI、QRファイル/クリップボード画像、キー割当・物理入力・HID送信、全計算経路の統合、ARM生成と全体回帰が残る。0070は実機検証のみを追跡し、製品未実装項目は0021に残す。初期RP2040でSecureまたは容量条件が成立しない場合は0057の延期方針に従うが、現時点で成立不能とは断定しない。

## 2026-12-06 OATH登録形式の共通化

5c7bfc1: KCOA v1の672B登録候補をJSから生成しC++14で検証する。方式・HMAC種類・桁数・周期/カウンター、16〜128Bシード、issuer/account各256B以内の正規UTF-8・制御文字禁止、未使用領域ゼロを検査する。C++は借用ビューのみ、JSは呼出し元が候補を消去する。秘密の平文永続保存・外部APIは追加しない。GCC/Clang ASan/UBSan、Node→C++相互運用試験成功。製品固定ID・保護保存・Secure登録・出力処理は未接続。

## 2026-12-07 OATH保存レコードの一覧とカウンター境界

6030cfc: KCOAの登録候補と保存済みレコードを区別し、HOTPの最終カウンターから枯渇状態への遷移を許容する。枯渇値での新規登録・コード取得用カウンター更新は禁止する。シード・内部カウンターを含めない一覧用メタデータへの投影、旧値比較付きの一時画像更新を追加。GCC/Clang C++14 ASan/UBSan、JS登録形式相互運用を確認。暗号化保存の原子性・認証・世代拘束は既存保存庫/取得処理が担当し、単独の画像更新を永続化成功と扱わない。製品APIは追加していない。

## 2026-12-07 OATH取得処理の共通結合

000eb9a: OathRecordOutputを追加し、認証済み固定IDの借用レコード、出力権限・5秒間隔・生存検査とHMAC計算コールバックを結合。HOTPは同じ保存世代と旧カウンターを照合し原子的な保存が確定した場合だけ出力可能。保存不明時は出力せずカウンターを巻き戻さない。TOTPは推定ミリ秒時刻の誤差区間がステップ境界を跨ぐ場合に拒否する暫定安全側方針。桁数範囲、不正形式、未選択方式、カウンター枯渇、保存中の権限失効を検査する。GCC/Clang C++14 ASan/UBSanの局所試験合格。計算・認証済み保存庫は模擬であり、実HMAC/AEAD/永続CASおよび製品HTTP/HID入口は未接続。既存OTP計算・保存庫を再利用する接続が次工程。

## 2026-12-07 OATH実暗号化保存庫との接続

75c1912/c676316: KCOAアルゴリズム番号を固定Mbed TLSの既存HMAC実装に接続。OathVaultRecordStoreは解除済みDEKと許可を借用し、認証済みスナップショットから対象固定IDだけを選ぶ。HOTPは同一借用内で一度だけ旧値・保存世代を照合し、既存VaultAnchoredSnapshotStoreの比較交換で確定後に出力する。失敗/結果不明なら出力しない。固定上流アーカイブ15977154501のSHA256SUMS照合・内側upstream-lock一致。Mbed TLS 3.6.7をソースから生成。RFC HMAC/TOTP 3種とHOTPをGCC/Clang C++14 ASan/UBSanで合格。暗号化スナップショット結合では実AES-256-GCM/HKDF/HMACを使用し、模擬Flash・アンカーで書込み中断、旧値拒否、結果不明後の停止、再起動後の確定カウンター、旧Flash画像拒否、他レコード保持、シード平文非収録を確認。乱数・Flash・独立アンカーは試験用。全体のアンカー巻戻し耐性や実行時RAM、HOTP毎回保存のFlash寿命は未保証。製品登録管理・Secure/HID/時刻同期・実ストア結合は未完成。

## 2026-12-08 OATH論理IDの管理形式

KCOI v1を追加。固定スロットと64bit論理IDを分離し、発行上限を保存することで削除後のスロット再利用でも旧キー割当を復活させない。既存4KiBスナップショットに合わせた暫定1〜5スロット。GCC/Clang C++14 ASan/UBSanで不正画像・重複ID・削除後再登録・再起動相当の復元・ID枯渇の局所試験PASS。CTest登録。認証済み保存庫内でのKCOAとKCOIの原子的更新、権限・重複登録・製品接続は次工程。KCOI単独は巻戻し保護を提供しない。

KCOI/KCOAを同一スナップショット候補として検査・更新するOathRegistryRecordsを追加。方式・issuer・account完全一致の重複登録、空き不足、不正レコード、論理IDと実データの不一致を拒否。削除はスロットを空けるが発行上限を維持する。GCC/Clang C++14 ASan/UBSan局所試験PASS、既存record/selectionと新規2ファイルのblob照合。候補生成のみであり、保存確定・権限・製品出力接続は未実施。

## 2026-12-08 OATH登録台帳と保存庫の共通接続

OathRegistryVaultを追加。空台帳の真正な初回保存、世代比較付き登録・削除、シード/内部カウンターを含まない一覧、論理IDによる取得とHOTP旧値比較更新を既存Store契約へ接続。登録IDは保存確定後のみ返し、再入・結果不明・権限失効を拒否する。既存KCVS Codecと模擬Store、ローカルMbed TLS 3.6.5のzeroize（宣言のみの補助ヘッダー）を用いたGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS。依存6ファイルのblob照合済み。固定版Mbed TLSの専用試験スクリプトへ登録したが同スクリプト全体は未実行。実AEAD/アンカーとの新アダプターの結合、製品認可・HTTP/HID・時刻同期・RAM/Flash寿命・ARMは未検証。製品の有効化は行わない。

## 2026-12-08 QR画像入力の共通部

PNG/JPEG/WebPファイルとpasteイベントの単一画像を受け取るローカルQR入力アダプターを追加。8MiB入力・4096px/12Mi画素のデコード後寸法上限、単一QR、otpauth URIの既存検査、取消時の結果破棄、bitmap解放を実装。標準BarcodeDetector対応ブラウザ用であり、非対応ブラウザの同梱デコーダー・実画像によるブラウザ試験・Manager画面接続は未実施。画像展開前の寸法保証ではない。Nodeの模擬認識器と実URI解析の局所試験PASS、ローカル回帰スクリプト登録。外部CDN/通信を追加しない。

## 2026-12-08 Manager操作予約と共通Coordinator

登録・削除・時刻同期・個別コード取得・Manager HID要求を共有Coordinatorに追加。既存enum値を維持し、Secure HTTPS・所有者再認証・同一解除世代・FIDO世代・30秒予約に拘束。登録内容はSecretBufferへ固定し、他の操作も予約時の対象と値を変更不可とする。取消・期限・切断・実行完了で消去し、Manager HIDは既存物理承認も必須。現段階では全取得に再認証を要求する内部経路のみ（項目別ポリシーは後続）。実Coordinator/Owner/Accessと模擬解除世代を使ったGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS。ローカルMbed TLS共有ライブラリのzeroize使用、固定版試験スクリプトに登録（全体未実行）。HTTP・実Lifecycle/保存庫・コード/HID送信・製品有効化は未接続。

## 2026-12-08 Manager内部サービス結合

OathManagerServiceで共有予約・ManagerSecretLifecycleの解除済みDEK借用・登録台帳・保存庫・時刻・個別コード取得を結合。独立したReadOtpMetadataをSecure所有者に限定し、共有読取り排他で一覧を取得。再認証中の時刻経過を単調時計で補正し100ppm誤差を加算。HOTP保存確定前はコードを返さず、全項目共通5秒取得間隔を維持。数値コードと固定長応答は消去付き作業領域を利用する。実Lifecycle/Coordinator/Owner/Access/KCVS Codecと模擬Store/計算でGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS（Mbed TLS 3.6.5共有ライブラリのzeroizeのみ、固定依存試験全体は未実行）。登録・削除・一覧、未解除、未同期、HOTP更新、取得間隔、時刻同期遅延、削除済みID、旧世代、解除失効を検証。実HMACと保護Storeの結合、初回製品保存、応答配送時の再検証、HTTP/GUI、項目別ポリシー、共通取得制限を維持したHID接続は残る。製品APIは未公開、ARM/実機未検証。

## 2026-12-08 OATH専用HTTPSルート

ManagerHttpRouter登録用の5ルートを追加（oath-list/prepare/auth-begin/commit/cancel）。KCOL v1一覧は論理ID・方式・非秘密メタデータのみ。予約本文は固定長・操作番号を分離、commitは予約IDのみ。応答は同一TCP要求・所有者・解除・FIDO世代と5秒期限に拘束し、TOTPは配送時にも同一ステップを再確認する。未配送予約は取消、HOTP応答消失時はカウンターを巻き戻さない。応答容量不足ならcommit前に拒否。実HTTPルーター・Lifecycle・Coordinator・KCVS Codecと模擬Store/計算のGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS。Mbed TLS 3.6.5のzeroizeのみ。Basic・未解除・不正長・未再認証・容量不足・HOTP応答消失・TOTP期限切れ・解除失効を検証。固定依存全体試験、製品登録・CSRF/TLS実通信・GUI・実HMAC/保護Store・HIDは未接続。HTTP失敗時は書込み結果不明の場合があるため再送禁止。

## 2026-12-08 Managerブラウザ通信クライアント

KCOL v1一覧の厳密検査、BigInt論理ID、登録・削除・時刻同期・個別表示/コピーの予約→再認証→確定を実装。HTTPS同一origin・CSRF・no-store・redirect拒否・固定パスと応答サイズ検査、機密バイト列消去、結果不明時の再送禁止を維持。PC時刻同期の暫定通信誤差1秒とprepare往復時間検査を追加（PC時計の正当性は保証しない）。Node.js模擬HTTP試験PASS、ローカル回帰に登録。実ブラウザ、DOM、C++ルートとの相互運用、製品ページ登録、QRデコーダー互換性、HIDは未完了。

## 2026-12-08 OATH管理画面の共通UI

mountOathManagerを追加。Base32/otpauth URI/QRファイル/paste画像の登録候補確認、一覧選択・削除確認、PC時刻同期、個別表示/コピーを通信クライアントへ接続できる。候補30秒・コード5秒の暫定表示/保持期限、シード非表示、専用コピー操作、解除/画面終了時のreset/clear契約、結果不明の再送禁止。JS文字列/クリップボード履歴の物理消去は保証しない。Node模擬DOM/ClientとQR認識器の試験PASS、回帰スクリプト登録。実Secureページへの条件付き配信、所有者パネルとの状態連携、実ブラウザ/QR互換性、HID、ARM/実機は未完了。

- 選択式Secureページを追加。ManagerHttpOathUiを明示選択し、5本のOATH経路を供給した場合だけ配信する。通常ページではOATH経路を登録しない。保存庫解除応答後にUIを構成し、所有者操作開始・ページ離脱時に破棄する。GCC/Clang C++14 ASan/UBSanによるページ・経路試験、生成HTML Node.js模擬DOM試験、生成ファイル一致検査PASS。製品側の有効化、実ブラウザ・実機、HID出力、個別ポリシー、独立した巻戻し防止アンカーは未完了。

## 2026-12-08 OATH HID転送状態機械

OathHidSenderを追加。6/8桁の数字のみ、無修飾・Enterなし、押下/全解放の各USB転送完了を照合して逐次送信する。再入、権限失効、接続変更、時計逆行、5秒期限、送信失敗を拒否し、再送しない。送信終了時に保持usageを消去。GCC/Clang C++14 -Wall -Wextra -Werror -pedantic ASan/UBSanで模擬Port試験2/2 PASS、試験対象のblob SHAを照合。CTest登録。Portによる通常キー排他、USB転送番号照合、取消時の全解放と接続分離、共通取得ゲート・物理入力への接続は未実装。実機/全体回帰未実施。

## 2026-12-08 OATH物理キー割当基盤

既存4Bキーマップとは独立したレイヤー・物理キー・64bit論理ID割当と、デバウンス済みローカル走査用のOathPhysicalTriggerを追加。新規単独押下・全解放で一度だけ選択を返し、接続・解除・割当世代・レイヤー変更、複数キー、走査途絶、5秒以上の押下を取消す。共有キーマップの変更なし。GCC/Clang C++14 ASan/UBSan局所試験2/2 PASS、blob SHA照合、CTest登録。割当認可・対象ID照合・永続化・Manager操作・実走査経路での通常アクション抑止・用途限定解除世代・共通取得ゲートとの接続は未完了。組合せ/Tap Dance連携は未実装。

## 2026-12-08 OATHキーボード送信ポート

OathKeyboardPortを追加。6KRO/Bootの8BとNKRO Reportの29Bの無修飾レポートを生成し、通常入力の空き・接続世代・プロトコルと転送ticketを検査する。中断時に通常キー排他を維持し、残存転送後に同じ接続へ全解放を送り、完了後に排他解除する。異なるUSB接続への再送なし。GCC/Clang C++14 ASan/UBSan局所試験2/2 PASS、blob SHA照合、CTest登録。Backendの実TinyUSB完了通知・通常キューの排他・物理入力経路は未接続。解放完了が得られない間は排他を維持する設計（接続変更時解除）。全体回帰・ARM・実機未実施。

## 2026-12-08 OATH HID配送世代

OathHidDeliveryを追加。物理/Manager出力元、論理ID・USB接続・解除・FIDO・割当・所有者世代を固定し、周期tickの各転送前に信頼済み内部状態とTOTP生成ステップを再照合する。失効時は中断し、Portの解放処理を継続する。実OathHidSenderと模擬PortによるGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS。依存headerと試験対象blob照合済み。共通取得サービスからの呼出し、実状態照合とTinyUSB接続、全体回帰・ARM・実機は未完了。

## 2026-12-08 OATH共通取得ゲートとHID配送の接続

queueOathHidを追加。既存OathRecordOutputの同じインスタンスを借用し、表示・コピーと共通の取得制限・保存確定・TOTP時刻を維持する。物理証拠を必須、Manager HIDでは再認証も必須とし、保存済みコードのみHID配送へ渡す。数値・数字列の作業バッファを消去。実OathRecordOutput/OathClock/OathHidDeliveryと模擬Store/Port/計算でGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS、依存・試験対象blob照合済み。実Manager/物理走査からの共通インスタンス呼出し、実DEK/共有排他/送信中状態照合、TinyUSB接続、全体回帰・ARM・実機は未完了。

## 2026-12-08 OATH HID共有排他の引継ぎ

OathHidSessionを追加。共有書込み排他内で配送を予約し、書込み終了後の同一同期処理で読取り排他を取得するまで数字を送信しない。引継ぎ失敗・認可失効・送信完了・取消で配送と排他を終了する。模擬Coordinator/Portと実配送処理を用いたGCC/Clang C++14 ASan/UBSan局所試験2/2 PASS、blob照合済み。実ManagerWriteCoordinatorとの結合、実物理承認・解除鍵・TinyUSB接続、全体回帰・ARM・実機は未完了。

## 2026-12-08 M4〜M6の能力別再編

TOTP/HOTP計算・台帳・Secure API/UI・物理キー割当/HID・共通保存更新・原子的HOTPカウンター更新はM4に残す。PC時刻同期を維持し外部RTCは0094。独立した高頻度巻戻し防止は0092 (M6)、RP2040外部アンカー候補は0098 (M4)、RP2350固有保護は0093 (M5)。実独立アンカー等の既存製品前提が未成立の場合は機密機能を無効のまま保持する。M4分類は製品HOTPの有効化承認ではない。実機は0070。

## 2026-12-08 完了範囲・残作業の整理

0014の初期対応範囲の先行管理完了に伴い、本チケットの親を0089へ変更する。既存の未実装・未検証項目と進捗を維持し、初期構成に残る受入条件も引き続き追跡する。

### 2026-12-08 ManagerからHID配送への共通接続

- [work/0089-oath-hid](https://github.com/hatolife/keycore/tree/work/0089-oath-hid) の [51ff420](https://github.com/hatolife/keycore/commit/51ff420bdef9e70fe94067da386bc0f113ac9730) の変更をmainに統合。表示・コピーと同じ取得ゲート、所有者再認証、物理承認、USB接続世代、HOTP保存確定、書込みから読取り排他への引継ぎを結ぶ内部経路。既存HTTPではHID要求を引き続き拒否し、製品機能を有効化しない。
- 配送セッションと実ManagerWriteCoordinatorを結ぶ追加試験をGCC/Clang C++14、警告エラー化、ASan/UBSan付きで局所実行し両方PASS。再認証・物理承認後の排他引継ぎ、FIDO競合拒否、チャネル切断による配送中止・排他解放を確認。試験ソースblob 71cb26307bd145fd38e1663bdabb02346d755e7fを照合。
- Managerサービス結合試験も同条件で両方PASS。模擬Store/USB/計算処理を使用し、HOTP保存確定後の送信、表示・コピー・HID共通取得間隔、認証・物理承認、USB世代変更拒否、TOTP配送中止、再実行拒否を確認。試験ソースblob f9fb60da133b78653b5a23b0f498936efd5e4ea5を照合。Mbed TLSの消去関数はホスト既設3.6.5を使用し、固定依存ソース試験とは区別する。
- 未完了: 全体CMake/固定依存ホスト回帰、製品USB・物理キー・保護Store接続、ARM生成、実機受入。共通接続の局所検証完了と製品有効化を区別する。

## 2026-12-08 物理OTP出力の用途限定解除世代

[b341a4f](https://github.com/hatolife/keycore/commit/b341a4f045f423d92dd0074a251c1981f9d66c89) でManagerSecretLifecycleに用途限定解除ごとの64bit識別番号を追加。ロック・期限切れ・設定変更・接続失効では解除番号を無効化し、再解除で旧番号を復活させない。旧番号指定での鍵借用は現在の解除を破棄せず拒否。番号の確認だけでは無操作期限を延長しない。既存の別用途鍵分離・切断時ロック設定を維持する。新規manager_feature_lease試験を固定依存用スクリプトに登録。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic のASan/UBSanおよびRelease各PASS、既存OATH Managerサービス結合試験も両コンパイラASan/UBSan PASS。ホスト既設libmbedcrypto.so.16の消去関数と宣言用ヘッダーを使用。変更ヘッダーと新規試験のblobをローカル試験対象と照合済み。固定依存スクリプト全体・ARM・実機は未実施。物理選択から共有Flash排他・同一解除世代・HID配送への製品接続は残る。製品Secure/OATHは有効化しない。

## 2026-12-08 物理キーから共通OTP取得・HID配送への接続

- [0a78dd3](https://github.com/hatolife/keycore/commit/0a78dd3e4feed123425d75606de6fdefad326912): 共有Coordinatorに信頼済みローカルOTP専用の同期排他を追加。Secure限定、一般Manager予約を消費せず、FIDO・読取り・書込みと排他。実行中の最終Flash許可にも同じ内部ガードを使用し、失効後の再許可を拒否。CTestにphysical_otp_fenceを登録。
- [cd0e822](https://github.com/hatolife/keycore/commit/cd0e822acaa3d39f2bb0b5c5a103eb78960baab8): OathManagerServiceの同じOathRecordOutput/OathClockから物理HIDを取得。単独押下・全解放の内部証拠、USB/用途限定解除/FIDO/割当/アクセス世代とレイヤーに拘束。用途限定鍵借用・HOTP保存確定・読取り排他引継ぎ後に配送。Managerと物理キーは同じ5秒取得制限を維持。旧Manager専用tickは物理配送を許可せず、物理対応構成は両出力元の共通tickを使用する。
- 実ManagerAccess/Owner/Coordinator/Lifecycle/KCVS Codec、模擬Store/HMAC/USBの局所試験。GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanでoath_manager_service（物理追加と既存Manager）、oath_hid_session、manager_feature_lease、physical_otp_fence 各PASS（8/8）。既設Mbed TLS 3.6.5共有ライブラリのzeroizeと宣言ヘッダー使用。変更した共通ヘッダー・試験ソースのGit blob照合済み。固定依存全体・ARM・実機は未実施。
- 製品側はOATH専用台帳の同じDEKを用途別の許可済み鍵提供経路から借用できることが必要。一般Manager保存庫の鍵流用・別台帳のHOTPカウンター分岐は不可。実暗号化Store/鍵提供、デバウンス済みローカル走査の専用捕捉・通常アクション抑止、割当認可と永続化、TinyUSB転送通知、全体回帰・ARMが残る。製品でSecure/OATHを有効化しない。

## 2026-12-08 TinyUSBキーボード転送番号の照合

[11cd2c8](https://github.com/hatolife/keycore/commit/11cd2c8ac231a074e81fd65023dbbb6fcf016022) でOathTinyUsbKeyboardとOathUsbTransferを追加し、固定版TinyUSBの隔離ステージへ選択式転送番号を接続。送信受付・IRQ/イベントキュー投入時の番号・タスク側の同一番号/endpoint/成功/転送長を照合。別endpoint、重複、失効前にキュー投入された旧番号を拒否。短い転送、失敗、受付結果不明では配送を完了扱いせず、既存OathKeyboardPortの全解放処理を維持する。IRQ側ではレポート内容を保持しない。KEYCORE_OATH_HIDを全関連翻訳単位で明示選択したときだけ追跡状態・キューの追加フィールドを持つ。現行製品構成には同定義を追加しない。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanのoath_tinyusb_keyboard（実Port/Backend/フックと模擬TinyUSB）各PASS、既存usb_save_hooksをKEYCORE_OATH_HID=0/1で両コンパイラ各PASS、stage-tinyusb-saveの模擬上流5/5 PASS、C11ヘッダー構文検査PASS。変更8ファイルのGit blobを照合済み。固定版86ad6e5のdcd.h/usbd.cのblobと全置換アンカーの一意性も照合。実固定依存を用いたARMコンパイル、IRQ/DCDと実ホスト間の配送、TinyUSB内部/HWバッファの秘密残留は未検証。

残り: SS44/Picoの実記述子からinterface/endpointを供給し、通常レポート・物理キー走査を排他、USBタスクから周期配送/排出を接続。用途別鍵提供とOATH専用の共通暗号化台帳・独立アンカー成立条件、割当認可/保存、製品HTTP入口、全体ホスト回帰・ARM生成・実機を追跡する。実機での合格や製品有効化を宣言しない。

## 2026-12-08 SS44の物理キー捕捉・通常入力との競合制御

- [0e5c127](https://github.com/hatolife/keycore/commit/0e5c1274268bf5756a498f1bada7ce5f53cca6a2): OathLocalCapture/OathScanを追加。既存捕捉器を共有し承認を優先、所有権切替時に旧押下・解放を再利用しない。左側の現用レイヤー割当を対象とし、設定開始/承認・呼出し元指定の予約キーと重複した場合はレイヤー全体を拒否する。右側割当も拒否。生入力と安定状態の競合・走査鮮度・割当世代を検査し、全解放後のみ選択を確定。通常HID送信前に配送・排出を処理して排他を維持する内部入口を追加。
- [95daa62](https://github.com/hatolife/keycore/commit/95daa62ae5cc812ad2f24b128afb3b89bcd74f6b)、[1cf57d0](https://github.com/hatolife/keycore/commit/1cf57d06e7eee0b8ff3de0db2b9565800a6973e4): SS44 Masterの選択式SS44_OATH_HID_PREVIEWで実捕捉器を共有。通常承認とOTPで実走査サンプルを単回かつ別経路消費する。FIDO条件付き承認は入力待ちを含む要求全期間でOTP捕捉を拒否する。未選択のMasterに追加状態を持たせない。評価用コンパイル定義はホスト試験だけに設定し、製品を有効化しない。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan局所試験: ss44_oath_scan（実デバウンス/捕捉器/物理選択、模擬Master/サービス）2/2、oath_manager_service（実共通サービス、模擬Store/USB/HMAC、既設libmbedcrypto.so.16のzeroize）2/2、ss44_oath_master（実Master/Matrix/TapHold/LayerMap/ReportQueue、模擬サービス・右側解放・USB配送）6/6（6KRO、6KRO+FIDO、NKRO+FIDOを各2）、既存SS44ホスト通常入力6/6（未選択、通常捕捉選択、OTP捕捉選択を各2）。計16/16 PASS。取得依存・変更ソース・試験のblob照合済み。CTestへ新規試験登録済み。全CMake、固定依存、ARM生成、実機は未実施。
- 製品前提: master.cppの実周期呼出し・通常HID送信経路・実USB記述子接続、OATH専用保護Store/用途別鍵提供、割当認可と永続化、実行時RAM、全体回帰。左右通信では応答待ち中にremoteRawReleasedがfalseになるため、現状の厳密な解放条件では選択・配送が頻繁に中断され得る。応答待ちと明示非解放/通信失効を区別し、未知時は取得・新規OTP転送を行わず待機する設計と検証が必要。物理出力は左側単独押下、論理入力停止を満たすレイヤーに限定（保持中のレイヤーキーとの組合せ等は未対応）。実製品有効化・実機合格とは区別する。

## 2026-12-08 左右通信の応答待ちとOTP取得・配送の保留

- [9087852](https://github.com/hatolife/keycore/commit/9087852025ea683e7bcb3781511262c87bb2d99c): 共通HID配送に新規数字押下の一時保留を追加。待機中も認可・接続・TOTP時刻窓・5秒期限を検査し、保留中の押下済みキーは解放する。取得やHOTP保存を再実行せず、共有読取り排他を維持。物理/Manager両出力元に共通入力生存条件を適用する。
- [e903ff4](https://github.com/hatolife/keycore/commit/e903ff4ecdbab853c962691b88ef55d853e64714): SplitReleaseStateにUnavailable/Waiting/Releasedを追加。従来の厳密なremoteRawReleased/remoteRawActive判定と通信形式は維持する。正常な直前の全解放証拠と送受信期限内の未完了要求が揃う場合だけWaitingとし、新規数字の許可には使わない。破損/異常バイト、期限切れ、別応答、非解放、初回未確認ではUnavailable。異常を観測した要求は後から正常応答を受けても新APIでは復活させず、次の正常な要求から復帰する。
- [6451403](https://github.com/hatolife/keycore/commit/6451403dc610a32eaf0504069c199f75ac02847c): SS44のOathScanとOathPhysicalTrigger/Serviceで物理押下・全解放後の確定を保留。待機中の再押下、別キー、解除/割当等の世代変更や通信失効で破棄。最新全解放確認と生存検査を揃えた場合だけ取得/保存へ進む。
- [1559e5e](https://github.com/hatolife/keycore/commit/1559e5e5f7479aa6bd5c9e0057931fd262dc187d): 送信期限切れをtick前にも拒否。実SS44 Master/Matrix/キー処理・SplitBusMaster/Slave・OathScan/Triggerを模擬半二重ポートで周期接続し、連続ポーリングでの取得成立、待機時の新規数字停止、通信断時の中止を確認。USBとサービスはこの周期試験では模擬。実共通OathManagerService/Coordinator/Lifecycleの別結合試験では待機中のHOTP世代不変・配送排他・再開を確認。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan: oath_manager_service 2/2、oath_hid_session 2/2、split_raw_state 2/2、ss44_oath_scan 2/2、ss44_oath_master 6/6（6KRO、6KRO+FIDO、NKRO+FIDO）、既存split_protocol/transport/bus/remote_release/raw_release/oath_key_binding 12/12、計26/26 PASS。取得元・変更ソースのGit blob照合済み。サービス試験は既設Mbed TLS 3.6.5のzeroizeのみ。固定版全体試験・ARM・実機は未実施。
- 残り: master.cpp実周期と通常HIDの配線、OATH専用の鍵提供/保護Store、Manager Secure入口、割当認可・永続化、全体回帰・ARM・実機。右側の証拠は入力競合防止に限定し物理承認として使用しない。分割通信自体を暗号認証された経路とはみなさない。追加状態の実ARM RAM費用は未測定。製品有効化は行わない。

## 2026-12-08 個体専用OATHキー割当画像

[9aa0a73](https://github.com/hatolife/keycore/commit/9aa0a7369bb600d8a36732b7a796d3bf9593fb43) でKCOB v1を追加。16Bヘッダー（版、ボードID、キー/レイヤー数、件数/容量）と容量ごとの10Bエントリ（レイヤー/物理キー/64bit論理ID）を正規順で固定長保存する。未使用領域はゼロ、重複位置・不正範囲・予約/未許可キー・未登録または削除済み論理IDを拒否。真正性と永続世代は外側の保護Storeが保証する契約。共有キーマップ・平文エクスポートには追加しない。認証済み画像の一括反映では期待RAM世代と許可を前後で照合し、同一画像でも新しい世代に進め旧物理選択を失効させる。失敗時は現用割当を変更しない。容量はテンプレートで与え、製品の割当数/Flash配置は未確定。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanのoath_binding_image各PASS、既存oath_key_binding回帰も各PASS。新規2/2、既存再試験2/2。64bit精度（2^53超とUINT64_MAX）、正規順往復、全ヘッダーバイト改変、全未使用領域、切詰め/過長、予約キー/右側、重複・不正ID、期待世代、許可失効、実OathRegistryIndexの削除/再登録時の旧ID拒否を確認。変更ソースと既存Indexのblob照合済み。CTest登録済み。

保護スナップショットへの収録、登録削除時の割当同時更新、Secure Manager操作予約と設定認可、実Flashコミット確定後のみRAM反映する製品経路は未接続。KCOBのデコード成功だけで永続化・認証・巻戻し耐性を保証しない。製品への有効化はまだ行わない。

## 2026-12-08 OATH登録・割当の保護スナップショット統合

- [5829042](https://github.com/hatolife/keycore/commit/5829042dcdf69722c3aca1fc5374526b0b36d7e1): OathBoundRegistryRecordsを選択式で追加。KCOI、KCOA各スロット、末尾KCOBを同一のVaultSnapshotとして検証・比較交換する。登録削除と関連する全物理割当の解除を一回の保存候補に含める。登録・HOTP更新は割当を維持。削除済み論理IDの復活を拒否。現用RAMは保存候補編集では変更せず、認証済み保存画像の再読込で一括更新する。既存ホスト評価用の割当なし台帳形式も維持し、相互の暗黙変換は行わない。
- [d07573e](https://github.com/hatolife/keycore/commit/d07573eb842a893fd20952d41287ae003bb4112d): OathManagerServiceを選択式の台帳ポリシーに接続。SetOtpBindingの予約・操作別再認証・新規物理承認・世代比較交換をSecureの共有Coordinatorに接続する。未選択台帳では予約を拒否。永続割当ありの場合は、OTP取得直前の同一認証済みスナップショットで物理位置と論理IDを照合し、古いRAM割当による別登録のHOTP/TOTP取得を防止する。旧評価用台帳は永続照合を持たないため製品に使用しない。HTTPワイヤー/UIへの登録は未実施。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan局所試験、oath_bound_registry、oath_bound_manager、既存oath_manager_service各2/2、計6/6 PASS（既設libmbedcrypto 3.6.5のzeroizeのみ、暗号・アンカー・Flashは模擬）。未認証/未承認、再利用、旧永続世代、予約・右側キー、削除と再登録、HOTP更新の割当維持、失敗/結果不明、保存後失効、正規外側画像中の不正割当、RAM旧割当の拒否を確認。固定版用scripts/test-oath-host.shへ新規2試験を登録。固定版全体試験・ARM・実機は未実施。
- 残り: 実保護Store/鍵提供、解除状態に拘束したRAM割当の読み込みと変更/失効時の捕捉禁止、Secure HTTP/UI、製品周期、全体回帰・ARM・実機。結果不明時は出力を停止し、真正な保存状態の復元まで再試行しない。実製品有効化は行っていない。並行更新があったため、変更対象の旧blob一致を確認して最新mainへ積み直した。

### 2026-12-08 割当の解除連動・管理画面

- 64a7365: 保存済み割当のRAM同期を解除世代・アクセス世代に拘束。変更・失効時は旧割当を無効化し、再読込失敗時は機能鍵をロック。GCC/Clang C++14 ASan/UBSanの対象5試験×2で10/10合格。
- 7ecf9d8: Secure専用の割当一覧と変更予約を追加。保存世代照合、所有者認証・新規物理承認を既存の操作確定経路で要求。対象3試験×2で6/6合格（実HTTP Router・模擬Store/USB）。
- 7d81da4: ブラウザで許可物理位置への割当・解除、登録一覧と割当一覧の世代照合、64bit IDのBigInt保持、結果不明時の再送禁止を実装。Node.js新規試験1/1、対象JS構文検査合格。生成HTMLの対象ソース置換とCSPハッシュ再計算・取得内容照合済み。既存UI全試験と生成Python --checkは未実施。
- 製品の走査周期からの同期呼出し、個体専用鍵・独立アンカー付きStore、Secure/HID製品配線、固定依存での全回帰・ARM・実機は未完了。模擬Storeは巻戻し耐性の実機証明ではない。通常構成で機密機能を有効化しない。独立アンカーの成立性は0098/0092で追跡する。

### 2026-12-08 SS44周期制御・USB送信境界

- [2baf4b7](https://github.com/hatolife/keycore/commit/2baf4b72cfd94b9def578541a477cca4c63bc927): OathCycleを追加。長寿命のMaster/Service/HidSessionを共有し、走査前に保存済み割当同期、走査後に単回選択、通常送信前に配送/排他検査を行う。生押下から安定押下までにUSB/解除/FIDO/アクセス/割当/レイヤー世代が変わった場合、捕捉を解除し旧選択を破棄する。実Master/Matrix・実OathManagerService/Coordinator/Lifecycle・実OathKeyboardPortを模擬Store/USBへ接続し、6KRO・NKRO+FIDOでGCC/Clang C++14 ASan/UBSan 4/4、既存oath_bound_manager/oath_manager_service 4/4、計8/8 PASS。固定版向け試験スクリプトへ登録した。
- [fe220ae](https://github.com/hatolife/keycore/commit/fe220aeeea6fb18564188f0e68dccfcd5a4e816d): OathKeyboardPortから期待USB世代・プロトコルをBackendへ渡し、RP2040 TinyUSBアダプタで再照合・転送番号登録・同期送信を同一短時間割込み禁止区間に置く。未処理USBイベントがある場合は新規受付を拒否する。固定TinyUSB 86ad6e56のtud_hid_n_report/usbd_edpt_claim/usbd_edpt_xfer/dcd_edpt_xferの経路を確認。OSなし/core 0前提。模擬IRQ・USBで世代/プロトコル不一致と未処理イベントの拒否、既存配送/失敗/遅延完了を検証。oath_keyboard_port/oath_tinyusb_keyboard各2/2、SS44周期回帰4/4、計8/8 PASS。実IRQの競合タイミングや実転送の保証は未検証。
- [9f2f746](https://github.com/hatolife/keycore/commit/9f2f746d70673d99936ac147b83c79f91082912c): 隔離ステージの実キーボード記述子と同じ列挙値からINエンドポイントを取得する関数を追加。固定pico-keys-sdk 7c5f4d9bのusb_descriptors.c（blob 42822957）の列挙・記述子アンカーを確認。OATH無効時には関数を生成せず、HIDなしでは0を返す。integrated生成とローカル試験に登録。模擬C記述子の有効/無効・HIDなし/あり/CCID+LWIP組合せをGCC/Clang C11で12/12実行、重複ステージ/不一致/上流checkout拒否のPython試験2/2 PASS。変更ソースのblob照合済み。
- 実master.cppは現状Secure非対応のManagerAccessを生成しており、真正な製品用鍵提供・独立アンカー付き保護Storeも存在しない。OathCycleの実インスタンス生成とmaster.cppの承認/走査/通常送信への接続は未実施。USB切断/サスペンド復帰時の通常レポート再同期（全解放優先）、GET_REPORTと通常/OTPの整合、実IRQ・実行時RAM/スタック・固定依存全体回帰・ARM生成・実機は未検証。既存のBasic製品版を機密対応に変更せず、通常版のOATH無効を維持した。0098/0092の未成立条件を緩めずに継続する。

### 2026-12-08 USB復帰と接続世代の失効処理

- [9b49bd5](https://github.com/hatolife/keycore/commit/9b49bd57ac5ab8f380ed51ba9407de3e5062c820): OTP送信中にUSB世代が変化した場合は残りの数字を破棄する。未確定の押下が残り得る場合は接続不能中も排他を維持し、利用可能な次の世代・現用プロトコルで全解放レポートだけを送り、その転送完了後に通常送信を再開する。復帰処理中の再切断・旧ticket・新規OTP開始を検査。OathCycleのGET_REPORT入口は排他中の要求を拒否し、解放後のみ通常画像取得を呼ぶ。GET_REPORTはIN転送の完了通知を代替しない。GCC/Clang C++14 ASan/UBSanでkeyboard port、TinyUSB模擬、SS44 6KRO/NKRO+FIDO結合を各2回、8/8 PASS。
- [fd89bb3](https://github.com/hatolife/keycore/commit/fd89bb36c22ff61833c8c94ab3d2b3636a52cd34): OATH専用の64bit USB世代と転送追跡を同じ短時間割込み排他で失効させる。DCDイベント、mount/unmount/suspend/resume通知、設定側明示失効を接続し、上限では0に固定して再利用を禁止する。旧32bit設定用世代のABIは変更しない。TinyUSB模擬/既存save hooks GCC/Clang 4/4 PASS、無効構成のコンパイルとOATH参照シンボルなしを2/2確認。CMake試験対象を更新した。
- 局所追加回帰はManager service、bound Manager、bound registry、HID session、key binding、binding image、split raw state、split busをGCC/Clang C++14 ASan/UBSanで16/16 PASS。GCC -O2、Clang -O2または-O1（実行枠上限のため分割再実行）。変更ソースのblob照合済み。暗号・Flash/USB物理層は模擬または既設ライブラリ。固定依存全体試験・ARM/実機は未実施。
- 残りはOATH専用世代取得・OathCycle/GET_REPORT入口を実master.cppへ接続する製品構成、Secure Managerと製品鍵・独立アンカー付き保護Store、実USB復帰・IRQ競合・実行時資源検証。通常版はOATH無効のまま。製品保護条件は0098/0092で追跡し、未成立のまま有効化しない。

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

### 2026-12-08 保護保存ログの作業領域削減

- [7bcda4d](https://github.com/hatolife/keycore/commit/7bcda4d3a35230d223f0f99fffb035bcd6dbde1a): ManagerOwnerAnchoredLogのヘッダー検査用一時領域を8Bに縮小し、全ページの書込み読戻しを元画像と比較後、同一画像のMACを再検証する。旧画像の一時領域の生存期間も短縮。アンカー比較交換・許可検査・保存形式は変更しない。
- GCC/Clang C++14 -O1 ASan/UBSan（実OpenSSL HMAC-SHA256、模擬Flash/アンカー）で既存/変更後試験各2/2 PASS。非現用512Bフレームの全512バイト個別不一致と全2ページ読戻し失敗時の旧確定状態維持を追加確認。GCC -Os -fstack-usageの512Bフレーム例でappend 1424→912B、valid 592→96B、scan 560→576B。個別関数のホスト値でありARMや全コールチェーンの最大値ではない。試験対象のblob一致を確認。
- 0098の成立性評価は完了したが採用部品はなく、独立アンカーの実装・採用判断は0092へ移管された。製品の保護条件を緩和せず、通常構成のOATH無効を維持。実Secure通信・製品用保護Store/master配線、追加作業領域削減、固定依存全体回帰・ARM生成が未完了。実機は0070で追跡する。

### 2026-12-08 保護ペアログの期待画像複製削減

- [afadded](https://github.com/hatolife/keycore/commit/afaddedb12abeb74cab8209aed538ace99e235cc): ManagerOwnerAnchoredLogの認証済みフレーム走査を共有し、期待画像との比較ではPayloadを複製しない。ManagerPairedLogのappendは両領域の認証/一致確認後に期待画像を借用し、同じアンカーCASで確定する。保存形式・権限検査・非再入前提は維持。
- GCC/Clang C++14 ASan/UBSanで変更前後manager_paired_log各2/2 PASS（既設libmbedcrypto.so.16、SHA256の局所ABI宣言、固定版ソースの全試験ではない）、変更後manager_owner_anchored_log 2/2 PASS（OpenSSL HMAC-SHA256）。初回/更新全書込み境界、片側の期待値不一致、同一画像の書込み抑止、片側破損時の故障停止、確定不明・権限失効を確認。GCC -Os -fstack-usage、Owner252B/Data93Bの試験構成でManagerPairedLog::append 1520→1200B。ARM/製品容量・全コールチェーンの値ではない。試験対象の3変更blob一致を確認。
- 製品用独立アンカー（0092）、実Secure/master配線、資源評価、固定依存全回帰・ARM生成は未完了。実機は0070。機密機能の有効化条件は緩和しない。

### 2026-12-08 鍵交換時のペア画像複製削減

- [131d282](https://github.com/hatolife/keycore/commit/131d28285504bae0a930374e25e77bfa35b031aa): ManagerPairedLogにloadOwner/appendPartsを追加。所有者だけを取り出す場合にも両領域の真正性を検査し、初回の片側だけの期待値指定を拒否する。OathPairedRekeyStoreは旧/新ペア画像を複製せず、借用した所有者/データ画像を従来のペアCASへ接続する。形式・保護条件・非再入契約は変更しない。
- GCC/Clang C++14 -O1 ASan/UBSanでmanager_paired_log 2/2、manager_owner_anchored_log 2/2 PASS（実HMAC、既設libmbedcrypto.so.16の局所ABI宣言/OpenSSL、模擬Flash/アンカー）。片側初回指定、未登録時出力維持、データ認証失敗時の所有者非公開、初回/更新全書込み境界、確定不明を検証。変更したログ・試験のblob一致を確認。RekeyStoreのクラス定義を抽出して実ペアLog＋模擬OwnerStore/Codecで局所試験2/2 PASS（不正期待値、権限失効、途中書込み、正常更新・再確定拒否）。実資格情報・暗号Codecを含むoath_anchored_registry全体と固定依存の回帰は未実施。
- 製品用独立アンカー0092、Secure通信/master配線、資源/ARM・実機0070は未完了。通常構成のOATH無効は維持する。

### 2026-12-08 固定依存回帰・画像借用・項目別追加認可

- 131d282の後、固定版Mbed TLSを公開ソースアーカイブから実ビルド。アーカイブのSHA256SUMS・固定ソースツリーを照合。KeyCore 4c5ac292 + 131d282の3変更blobにてOATH専用22/22、Manager資格情報/保存庫42/42 PASS（GCC/Clang C++14 ASan/UBSan）。アーカイブに.gitがないためManager試験の版検査だけを局所コピーで同一固定ツリー検査に置換した。
- [7bfd23c](https://github.com/hatolife/keycore/commit/7bfd23c832b989355faeace5e98f386e16503025): 初回登録・OATHペア保存更新の画像複製を削減。正しい構造だが異なる旧暗号文による鍵交換を拒否し、アンカー・Flash不変を確認。固定版Mbed TLS実暗号・模擬Flash/アンカーでoath_anchored_registryとmanager_paired_enrollmentを各GCC/Clang 4/4 PASS。
- [5b1fd78](https://github.com/hatolife/keycore/commit/5b1fd78a0826f33e7d4407ef6ef34bf523d5412b): KCOA v2に画面表示・コピー・物理HID・Manager HID別の出力許可/追加再認証/追加物理承認マスクを追加。v1互換、未知ビット・予約領域・許可外の追加条件を拒否。従来の最低認可条件を緩和せず、認証済みレコード借用内で単一の消費済み証拠を再検査してからHMAC/HOTP更新を実行する。外部アプリ連携は拒否を維持。640組合せ/コンパイラの1,280組合せ・レコード形式をGCC/Clang ASan/UBSan 4/4 PASS。登録/一覧UI、追加証拠の各操作経路、既存項目の条件変更は未接続。
- 新しいソースアーカイブfa21218（.ciを除く各ルートツリー照合済み）+7bfd23cの3変更blobにてtest-local.sh host成功（CTest 137+36+6=179/179。オプション試験は別）。さらに5b1fd78の5変更blobを照合・適用後、固定依存test-oath-host.sh 22/22、oath_vault_record/oath_anchored_registry 4/4 PASS。GCC/Clang C++14 ASan/UBSan。実機電断/独立アンカーの耐性を証明するものではない。
- 新しいfa21218 + 7bfd23cのManager全回帰はmanager_cm_backend.cpp:63のpasskeys-openで失敗。変更していないfa21218のアーカイブでもGCC・同じ暗号ライブラリで同じ失敗を再現した。先行42/42の結果は最新mainの全合格を意味しない。このパスキー回帰は0024/0026等の関連作業と切り分ける。
- 未完了: 製品独立アンカー0092（採用判断・実装）、Secure/master配線0101、項目別認可UI/追加承認経路、資源/ARM・実機0070。通常構成のOATH無効および必須保護条件は維持する。

### 2026-12-08 項目別出力許可の登録・一覧接続

- [bf32b75](https://github.com/hatolife/keycore/commit/bf32b750ced60d1f2ef1d25b62d352e33bee8482): KCOA v2登録候補のJS生成とKCOL v2一覧（21B固定部、追加認可マスク3B）を接続。追加制限のない登録・一覧はv1を維持。4方式の出力許可を新規登録時に選び、確認候補に表示する。設定変更で候補を破棄し、一覧では追加制限を表示。表示/コピー/物理キー割当は未対応の追加証拠要求を含め利用不可時にUI/clientで拒否する。本体側認可は独立して維持。追加再認証/物理承認の設定UI・既存レコード編集・新規証拠取得経路は未実装。
- 固定依存とac6d96daのソースアーカイブ上で変更10blobを試験。Node.js登録/クライアント/UI/QR/割当/解除/生成OATHページ7/7、test-oath-host.sh GCC/Clang C++14 ASan/UBSan 22/22 PASS。旧v1/混在v2一覧、無効マスク、禁止操作の事前拒否・実HTTPルートでのコピー拒否/保存世代不変を検証。正式生成スクリプトと--checkは同ソースで成功。並行追加された台帳付きページについては現行生成物の元JS一致と旧CSP SHA256を確認し、同じ置換規則で3種類のOATH生成物を更新・新CSP SHA256を再計算した。最新統合ページ全体での正式生成--check/実行回帰は未実施。
- 0092製品独立アンカー、0101実Secure/master配線、0070実機、ARM資源評価は未完了。従来の機密機能有効化条件は緩和しない。

### 2026-12-08 追加認可の取得・変更経路

- 444dd903: 固定ID/保存世代に拘束した既存項目の認可変更、表示・コピーの追加物理承認を共通予約/再認証/保存ゲートに接続。シード・HOTPカウンター・割当を維持し、旧世代・不正マスク・未確認・別対象の物理承認を拒否する。
- 14e4e7ed: 登録/編集UIに追加認可を接続。追加物理承認付き取得は準備/明示確定に分離し、期限超過・取消・予約種別取り違え・応答消失時の自動再送を拒否。
- b25e4bcb: 物理HID用の追加再認証を固定ID・所有者セッション・Manager/機能解除世代・FIDO世代に拘束した一回限りの許可として実装。HTTP応答配送確認前は使用不可、準備開始から30秒以内の新規押下/解放で消費し、コードはHTTPへ返さない。未承認・異なるID・未配送・期限切れ・再利用・Managerロック時の取得/配送を拒否。
- 243eef7d: 物理HID再認証操作をManager UIへ接続。対象選択・再認証・解除状態確認後に許可を発行し、自動入力は行わない。
- 固定版Mbed TLSによるtest-oath-host.sh GCC/Clang C++14 ASan/UBSan 22/22 PASS。物理キー試験の拒否後は製品周期と同様に割当キャッシュを再同期し、5秒の共通取得間隔を維持。Node.js Manager client/UI・feature client/UI・binding client/UI 4/4 PASS。正式Managerページ生成および--check成功。変更blobを照合してmainへ反映。
- 0092独立アンカー、0101実Secure/master・Manager HIDの製品入口、ARM資源/実機0070は未完了。ホスト上の模擬Flash/アンカーによる試験であり、製品有効化条件は緩和しない。

## 2026-12-08 M4/M6の完了境界

[0089の担当区分](0089-expansion.md)に従い、0092に直接依存する製品有効化・実保護Store接続・当該製品実機受入のみ[0114](0114-anchored-product-activation.md)へ移管する。本票の非依存実装・評価・必要ARM/実機試験は継続する。既存保護条件を緩和せず、評価構成を製品合格と扱わない。移管は本票の完了を意味しない。

## 2026-12-09 基準予約修正後の固定依存回帰

main 305d3b6相当のsource artifact 16289371739と固定Mbed TLS 068ff080のlibmbedcryptoを使用し、test-oath-host.sh GCC/Clang C++14 ASan/UBSan 22/22 PASS。独立アンカー依存の製品有効化・HID実配線・0070実機は未受入。通常製品の機密機能有効化条件は変更しない。

## 2026-12-10 秘密寿命改善後の固定依存OATH回帰

7adbfaa/b1646ac/8e2cf53/7d6b81cの画面・クライアント変更後に、固定Mbed TLS tree 3a13c7bc778b6cb79a839bab2dfe5b01883f32caを照合し、scripts/test-oath-host.shをローカルで実行（GCC/Clang C++14厳格警告・ASan/UBSan）。各11/11、計22/22 PASS。OTP・レコードHMAC・Registry Vault・予約・Managerサービス・認証付きRegistry/Manager・HTTP・Paired codec・SS44 OATH周期6KRO/NKRO+FIDOを含む。source artifact 16346019554を基準とした作業コピーへ今回の変更を適用。現行mainとの差分に並行の通常設定JS/生成ヘッダーと履歴試験2ファイルがあるため、main全体の一致・全回帰とはしない。OATH関連ソースの差分と試験入力のblobを照合した。画面のNode6件・Chromium模擬通信2構成・C++配信2件の検証は0033参照。issue索引生成・--check（34f8cce）合格。実USB/HTTPS、ARM再生成、Secure有効化・実保護Store・実機の受入は未完了。状態・完了条件は維持する。

## 2026-12-10 OATH HIDステージのホスト再試験

Debian署名付きパッケージのClang 19.1.7を隔離展開し、GCCと合わせて `tests/test_stage_oath_keyboard_endpoint.py` 2/2合格。HID評価構成・既定無効構成のステージを比較した。実機HID、製品の保護Store、通常構成への有効化は未検証。状態と保護条件は維持する。

## 2026-12-10 製品向けSecureルーターのOATH受付ガード

製品向けSecureページでは全OATH経路（割当・状態・明示停止を含む）とPortのOATH用保護基盤準備を要求する。評価専用の旧経路構成へ暗黙に落とさない。応答送信中の失効は配送確定を拒否する。選択していない構成の回復操作とUIは維持し、通常版のOATHは有効化しない。

試験用Portで経路欠落・保護未準備・個体信頼喪失・配送中失効を検証。実HTTPS／USB、個体鍵／保護Storeの供給とRP2040上の有効化は未実施。独立アンカー依存の有効化は0114のまま。

製品向け受付ガードを、本体と共通のOATH HTTPサービス・専用鍵導出・割当/解除ライフサイクルへ試験構成で結合。保護基盤の準備前は状態要求を拒否し、配送中に準備条件が失われた応答は条件が戻っても再利用しない。固定Mbed TLS 068ff080、GCC -Wall -Wextra -Werror・ASan/UBSanで `oath_bound_manager` 合格（LSanなし）。保護保存・時計・USBは模擬。

## 2026-12-10 実TLSの製品向け経路とOATHサービスを結合

保護ストアから復元した実個体TLS鍵で、製品向けRuntimeとSecureページを介して実 `OathManagerHttpRoute` / `OathManagerService` を試験した。所有者未認証時と保存庫ロック中は保存庫を読まず拒否し、認証と用途別鍵の解除後にだけ合成TOTPの一覧を読めることを確認。キー割当の予約応答が未配送の時点で登録を失効させ、物理承認予約・所有者セッション・鍵リースを解除し、旧登録の接続再開を拒否した。保存世代は変化しない。

固定Mbed TLS 068ff080を用い、GCC/Clang C++14厳格警告・ASan/UBSanで合格（LSanなし）。TOTP定義はこの試験バイナリに限る。TLSと製品HTTPSソフトウェアは実実装、TCP・Flash・独立アンカーは模擬。実機、製品鍵・証明書・保護ストアへの配備と通常版の有効化は未完了。

## 2026-12-16 SS44 の物理走査と HID 配送

- 明示的なローカル捕捉・HID追跡構成用 `OathUsbRuntime` に Master / OathCycle / OathManagerService / OathHidSession / TinyUSB Port を接続。管理予約と物理出力は同じ Owner・Access・Coordinator・秘密寿命に拘束。USBの世代/転送完了、通常HIDとGET_REPORTの排他を共有し、信頼喪失後は数字を再送せず全解放を待つ。記述子の一時参照を拒否。
- `scripts/test-oath-host.sh` 固定 Mbed TLS、GCC/Clang ASan/UBSan 各19ケース合格（LSanなし）。6KRO と NKRO+FIDO で各々両無効/TOTPのみ/HOTPのみ/両有効を試験。TOTPは未同期拒否、用途別解除と対象再認証を経て時刻同期後に配送。HOTPはカウンター確定後の配送、転送中の信頼喪失・全解放、ロック中の再出力拒否。無効方式の登録は保存世代を進めない。
- 同じ8構成を Cortex-M0+ GCC 14 でコンパイル。合成データ、メモリー保存器、模擬USBドライバーであり、実機・UF2リンク・電源断合格とはしない。通常版の OATH/OTP は引き続き無効。実キー/Tap Dance配線、実タイマー評価、暗号化Storeを含むファームウェア構成は未受入。

## 2026-12-16 Manager からの登録・同期・計算

- Chromiumの実画面・HTTPクライアントから同一生成元の要求を隔離パイプで C++ Router、OATHサービスと登録庫に配送。合成TOTP/HOTPを個別に登録し、PC時刻同期、TOTP、連続するHOTP 2件の全6操作で対象別再認証と入力欄消去を確認。公開RFC用シードと固定時刻で Mbed TLS の計算結果・保存世代を照合。更新時に前のコードを残さない。
- `KEYCORE_CHROMIUM` 指定の `scripts/test-oath-host.sh` でGCC/Clang各20ケース合格（ASan/UBSan、LSanなし）。別途、Manager画面とNode 6件も合格。この試験の認証器・保存暗号・時計・USBは実機ではない。

## 2026-12-16 専用レイヤーの実走査と新規承認

- `OathLayerMaster` は明示選択式。専用キーの組合せ又は二度押しで層を選択するだけで、通常の論理Actionやマクロからは選択も承認もさせない。全解放後3秒未満の別キーの新規押下・全解放を1回だけ既存の固定ID・権限・時刻・USB世代検査へ渡す。直接割当と構成を分ける。予約重複、選択だけ、混押、走査中断、右側待ち、期限切れ、信頼喪失では拒否。
- `scripts/test-oath-host.sh` は Chromium を含め GCC/Clang 各24ケース合格（ASan/UBSan・LSanなし）。直接割当8構成と専用層4構成をCortex-M0+ GCC 14でもコンパイル。別途 Manager 画面と Node 6件合格。0089のM4共通・UI/HID評価・ARMの範囲。実USB、電源断、実測精度は0113、保護Storeを伴う製品有効化は0114。実機用OATHのUF2を配布・有効化していない。
