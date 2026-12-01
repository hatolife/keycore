# 0004 上流認証エミュレーション試験

状態: 単体試験完了、CTAPプロトコル試験残り
対象: A05

- [x] 上流の固定版ソースをGitHub連携経由の生成アーカイブで取得 (0012)。
- [x] 上流の実CコードをCMakeで構成し、5つの単体試験をローカルでビルド/実行。
- [x] scripts/test-auth-host.sh unit: 5/5 PASS。
- [x] scripts/test-auth-host.sh sanitized (GCC ASan/UBSan): 5/5 PASS。
- [ ] 完全なエミュレーターをビルドし、CTAP/PIN/登録/認証/永続化のエンドツーエンド試験を行う。
- [ ] KeyCoreで変更した物理承認経路全体の試験。

成功した上流のテスト: fido_object_provider_test, fido_object_authorization_test, fido_resident_container_test, fido_oath_container_test, fido_otp_container_test。OATH/OTPのテストは上流の共通ストレージ等の回帰確認であり、KeyCore最小構成に機能を追加したわけではない。

完全なエミュレーターはLinux TPMバックエンドの tss2/tss2_esys.h 不足でコンパイル失敗。Python fido2 等も未導入。依存を確保して再開する。セキュリティ試験を代替の弱いTPMバックエンドで成功扱いしない。Actionsではテストを実行しない。

## 追加結果 (0018)

依存アーカイブを取得し完全エミュレーターのローカルビルドと基本CTAP2 E2Eが成功。詳細は0018とdocs/ctap-host.md。上流標準構成の試験であり、物理承認・KeyCore最小構成・U2F等は未検証。
