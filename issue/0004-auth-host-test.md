# 0004 上流認証エミュレーション試験

状態: 完了
進捗: 製品最小パッチCTAP・実button_wait模擬試験完了、実機0066
対象: A05

- [x] 上流の固定版ソースをGitHub連携経由の生成アーカイブで取得 (0012)。
- [x] 上流の実CコードをCMakeで構成し、5つの単体試験をローカルでビルド/実行。
- [x] scripts/test-auth-host.sh unit: 5/5 PASS。
- [x] scripts/test-auth-host.sh sanitized (GCC ASan/UBSan): 5/5 PASS。
- [x] 完全なエミュレーターをビルドし、CTAP/PIN/登録/認証/永続化のエンドツーエンド試験を行う (0018)。
- [x] KeyCoreで変更した物理承認関数のホスト試験。実機全体は0066。

成功した上流のテスト: fido_object_provider_test, fido_object_authorization_test, fido_resident_container_test, fido_oath_container_test, fido_otp_container_test。OATH/OTPのテストは上流の共通ストレージ等の回帰確認であり、KeyCore最小構成に機能を追加したわけではない。

完全なエミュレーターはLinux TPMバックエンドの tss2/tss2_esys.h 不足でコンパイル失敗。Python fido2 等も未導入。依存を確保して再開する。セキュリティ試験を代替の弱いTPMバックエンドで成功扱いしない。Actionsではテストを実行しない。

## 追加結果 (0018)

依存アーカイブを取得し完全エミュレーターのローカルビルドと基本CTAP2 E2Eが成功。詳細は0018とdocs/ctap-host.md。上流標準構成の試験であり、物理承認・KeyCore最小構成・U2F等は未検証。

追加: 上流標準・OATH/OTP無効構成の各13検査、後者の上流単体5/5が成功。製品版の物理承認・USB経路は未検証 (0018)。

## 実機検証の分離（2026-12-03）

実機での合否確認は [0066](0066-composite-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。製品パッチ版の試験は0018と連携する。

## 製品最小構成のローカル検証（2026-12-03）

- 公開ソース [47014790332](https://github.com/hatolife/keycore/actions/runs/47014790332) artifact 15676118885 ZIP SHA256 `37f0fdac458fdacb09df0a1b8457255c411617841bc75818377886380cb34945`、依存 [47014790513](https://github.com/hatolife/keycore/actions/runs/47014790513) artifact 15674594155 ZIP SHA256 `6a375e5f72459b63d9484b0320e6349e6299473e6eb3641103a8f33b6bb19aab`、内側SHA256も照合。TPM関連依存のみ隔離展開。
- prepare-firmware.py minimalで製品パッチ後、prepare-host-emulator.py --minimalでループバック限定ホストコピーを作成。FORCE_BUTTON_WAIT=ON、OATH/OTP/EdDSA/PQC=OFF、固定上流依存。全136生成ステップ成功、上流CTest 5/5、CTAP/U2F 13/13 PASS（TPM fallbackなし）。実アカウントなし。
- 実際の製品パッチ済みbutton_wait関数本体を抽出し、周辺GPIO・時刻・LED・タスク・シグナルだけを模擬。GCC/Clang C11 ASan・UBSan各5シナリオPASS。新規押下・起動時押下のみの拒否・時刻周回・キャンセル・短い押下拒否、待機中再入拒否とLED復元を確認。tests/test_product_presence.pyとして再現可能にした。固定上流ステージング5/5（SS44起動復元を含む）。
- Linuxエミュレーションでは実機物理承認・TinyUSB・Keyboard HID・Flashは経由しない。物理承認の実機検証は0066、製品USB統合回帰は0007/0022で追跡。CTAP全適合性試験の実施とは区別する。
