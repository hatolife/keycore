# 専用チップを使うFIDO資格情報の登録評価

[0132](../issue/0132-credential-creation.md) の対象は、サービスが資格情報IDを指定して [認証](assertion-authority.md) する非発見可能なES256鍵です。試験用入力のみを使います。製品への接続、認定、実サービスでの動作は未確認です。

## 受け入れる登録要求

[CTAP 2.1 §6.1、§6.5、§12.1](https://fidoalliance.org/specs/fido-v2.1-ps-20210615/fido-client-to-authenticator-protocol-v2.1-ps-20210615.html) の一部を [CredentialCommand](../keycore/auth/element/credential_command.hpp) で読みます。固定したTinyCBORを使い、コマンドを含めて1,024 Bまでとします。確定長、最短表現、指定順のフィールドだけを受けます。

- `clientDataHash` は全0を除く32 Bです。RP IDは [認証時の制限](assertion-authority.md) と同じ小文字のASCIIドメインです。利用者IDは1〜64 Bのバイト列です。任意の名前・表示名は各64 B、アイコンは256 BまでのNULを含まないUTF-8に限定します。表示名は利用者だけに認めます。文字列は検査後に保持せず、アイコンを取得しません。
- 公開鍵の指定は `public-key`、アルゴリズム −7 の1件です。除外リストは0〜4件、各IDは16〜1,023 Bで全体の上限も守ります。重複、別の型、追加の項目を拒否します。拡張は任意の `credProtect=3`、オプションは任意の `rk=false` と `up=true` のみです。
- 本人確認を必須とします。プロトコル2で32 Bの照合値を検証し、[CtapVerification](../keycore/platform/rp2350/ctap_verification.hpp) で登録権限（mc）だけを持つ1回分の記録を消費します。認証権限（ga）と区別し、失敗時もトークンを消去します。個体、鍵ID、世代、USB、チャネル、受付番号、開始時刻、要求全体のハッシュ、UV方針、RPと有効期限を保護側で照合します。
- トークンによる照合対象は `clientDataHash` です。要求全体のハッシュは保護側で受け付けた後の差替えを検出します。侵害されたPCが送る要求の意図や発信元を保証しません。PINの取得、試行制限、トークン発行、配線・走査や実際のUSB受信を含む製品側の検証は別に必要です。

## 要求の試験

`sh scripts/test-assertion-host.sh` を使います。Python-FIDO2 2.2.1、GCC 14とClang 19、ASan・UBSanで登録要求259件、90,487通りの途中切断、91件の形式・範囲違反、64件の照合値またはハッシュの不一致を検査します。日本語の利用者名、UTF-8の不正な並び、要求全体の上限を含みます。登録と認証のそれぞれで、検証記録の期限内と時計の折返し、28件の拒否、消去と再使用拒否を確認します。認証側の280件の正常入力、105,725通りの途中切断も同じ手順で回帰検査します。
