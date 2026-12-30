# 専用チップの署名要求を照合する

[0129](../issue/0129-assertion-authority.md)の隔離評価。[SE050C1の試験](se050.md)と同じく実サービス、実際の本人確認、製品のUSB認証処理、チップへの鍵投入から分離します。S5・S6は未達です。

## 保護側が受け取る情報

1. 保護側の受信処理が、個体・鍵ID、世代、USB接続世代、割当て済みのCTAPHIDチャネル、単調な操作番号、開始時刻、受信した要求全体のSHA-256、UV必須方針を保持します。Non-secure側が組み立てた記録を信頼しません。署名経路はこの記録と、保護側で保持した変更不能な要求を照合します。
2. [AssertionCommand](../keycore/auth/element/assertion_command.hpp)が固定版TinyCBORでCTAP2のコマンドバイトとCBOR本体を読みます。正規順、長さが確定した最短表現、末尾までの一致を必要とします。認証器データ、資格情報IDのハッシュ、署名対象のダイジェストをホストから受け取って信用しません。
3. [AssertionVerification](../keycore/platform/rp2350/assertion_verification.hpp)は保護側の検証元が今回の要求に割り当てた情報に限り使用します。プロトコル2で `HMAC-SHA-256(pinUvAuthToken, clientDataHash)` の全32 BをMbed TLSで照合します。検証済み、署名権限だけ（0x02）、同じRP、同じ操作、発行と受信からの期限を確認します。長さ32 Bの非ゼロトークンは成否を問わず消去し、再使用を拒否します。権限やUV必須方針をホストから受け取りません。

### 評価する要求

[CTAP 2.1](https://fidoalliance.org/specs/fido-v2.1-ps-20210615/fido-client-to-authenticator-protocol-v2.1-ps-20210615.html) の `authenticatorGetAssertion`（0x02）とPIN/UV Auth Protocol Twoに基づく限定範囲です。本体とコマンドを合わせて最大1,384 Bで、CTAPHIDのフレームヘッダーを含みません。

| 項目 | 評価範囲 |
|---|---|
| 1 rpId | 小文字ASCII、2ラベル以上、全体4〜253 B、各1〜63 Bの英数字とハイフン。ラベル両端のハイフン、3・4文字目の連続ハイフンを拒否。最後は英字のみ2文字以上 |
| 2 clientDataHash | 32 B。未設定との区別のため全0を拒否 |
| 3 allowList | 公開鍵の記述子1件。idは16〜1,023 B、typeはpublic-key。データそのものからIDのSHA-256を計算 |
| 5 options | 省略、空、up=true。PIN証明なしのときのみuv=falseも許可。物理承認を省略しない |
| 6・7 pinUvAuthParam・pinUvAuthProtocol | 両方省略または32 Bと2の組。検証失敗からUVなしへ移行しない |

登録時のID発行、利用者の選択、複数候補、拡張、内蔵UV、無操作の認証、PIN取得と試行管理はこの評価の範囲外です。PIN証明自体が覆う範囲はclientDataHashです。RPへの拘束はトークンの利用権限と鍵台帳で、対象のIDは受信した要求の照合と鍵台帳で維持します。本人確認と物理承認は別です。ブラウザーのオリジン判定、公開接尾辞、チャレンジの新鮮さや応答の照合はクライアント・RP側の責務を含みます。この評価でホストやRPの正当性、ユーザーが表示内容を確認したことは保証しません。

## ホスト検査

`MBEDTLS_DIR` と `MBEDCRYPTO_LIB` は [個体鍵の試験](../scripts/test-device-keys.sh)と共通です。TinyCBORは同じ上流の隣接ディレクトリまたは `TINYCBOR_DIR` を指定し、[固定版](../scripts/upstream-lock.sh)と一致することを検査します。Python-FIDO2 2.2.1、GCCとClang、ASan・UBSanで確認しています。

```sh
sh scripts/test-assertion-host.sh
```

Python-FIDO2の要求生成とプロトコル2の照合値を使い、280件の正規入力、105,725通りの途中切断、95件の形式・範囲違反、64件の証明またはハッシュ不一致を確認します。保護側の発行情報は試験専用です。期限内と時刻カウンターの折返し、28件の拒否、消去と再使用拒否も検査します。[署名回数の試算と長期試験](independent-anchor.md#fido署名回数の確定)は別に記載しています。
