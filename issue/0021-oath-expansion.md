# 0021 TOTP/HOTP拡張 (G)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 作業中
進捗: HOTP/TOTP計算試験済み、仕様0057・認証/保存接続残り

- [x] 固定版Pico Fido v8.0 src/fido/oath.c を確認。
- [x] 上流はOATHの秘密管理・HMAC計算・HOTPカウンター更新を持つ。既存の暗号を利用する。
- [x] 単独Calculate経路にPROP_TOUCHの物理承認チェックが見当たらず、Calculate Allではtouch_requiredを別扱いする。Verify HOTP側にはcheck_user_presenceがある。既存の動作をそのまま安全と判断しない。
- [ ] OATHを明示選択する追加ビルド。初期minimal/integratedはOATH/OTP無効のまま。
- [ ] 管理とコード取得の許可、全計算経路の物理承認ポリシー、バルク取得制限を決定し試験。
- [ ] RFCテストベクトル、HOTP成功時のカウンター永続化・電源断、拒否時不変、TOTP時刻の扱いを試験。
- [ ] 物理承認・実機の永続化の最終確認。

TOTPはPC側から時刻ステップを与える既存OATH方式を初期候補とし、RTC/キーボード自動入力は後続。通常キーマップやマクロから物理承認を生成しない。秘密のログ出力・平文設定ファイルへの混入を禁止。認証用BOOTSELと設定用操作を分離する。実装・有効化はまだ行っていない。

参照: https://github.com/polhenarejos/pico-fido/blob/6ffcb81191c7f4e44337e0eaecc788ba6db03b75/src/fido/oath.c

将来のTOTP/HOTPシードの暗号化移行・保存保護は [0031](0031-encrypted-backup.md) と連携して検討する。通常の設定エクスポートにシードを含めない。移行可否は未決定。

TOTP/HOTPのissuer・アカウント名・方式等の非秘密情報は [0032 認証情報台帳](0032-credential-inventory.md) の対象とし、シード移行とは区別する。使用中のシード・一時情報のRAM寿命と消去は0033と連携する。

## コード生成共通処理

`auth/oath/otp.hpp` にMbed TLSの既存HMACを利用するHOTP/TOTP計算を追加。SHA-1/256/512、6/8桁、64bitカウンター、TOTPの基準時刻と周期を扱う。HMAC中間値は0033のSecretBufferを使用。不正パラメータとHMAC失敗時は出力を変更しない。初期の128バイトシード上限は共通処理の制限であり推奨鍵長ではない。呼び出し元が鍵長ポリシー、所有者認証、物理承認、試行制限、時刻信頼性を強制すること。HOTPカウンターを更新せず、秘密の読み出し・出力経路も持たない純粋な計算モジュール。数値コードのゼロ埋め表示は上位で行う。

固定版Mbed TLSの実ソースを使う専用ホスト試験を追加。RFC 4226 Appendix Dの10ベクトル、RFC 6238 Appendix Bの18ベクトル、および境界/不正入力8検査をGCC/Clang C++14 ASan/UBSanで各1実行PASS。`MBEDTLS_DIR=/path/to/pinned/mbedtls sh scripts/test-oath-host.sh`。ホスト限定の最小暗号設定を利用し、製品側の設定は変更しない。OATHモジュールの有効化、権限ポリシー、HOTPの電源断耐性、Manager接続、実機・ARM生成は未実施。

参考: https://www.rfc-editor.org/rfc/rfc4226.html
参考: https://www.rfc-editor.org/rfc/rfc6238.html

## 実機検証の分離（2026-12-03）

実機での合否確認は [0070](0070-oath-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。有効版の生成・実装を継続する。
