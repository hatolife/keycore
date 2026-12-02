# 0018 認証通信のローカル検証 (A/C)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: CTAP2/U2F・PIN変更・管理試験成功

- [x] 依存アーカイブ生成 [run 46601921836](https://github.com/hatolife/keycore/actions/runs/46601921836)、artifact 15464097792。ZIP SHA256 541376af4a0b7bd21aa69b20030014a39cf594bd0cf763e9a80a602ae7cbd1cb、内側全ファイルSHA256照合。
- [x] Debian 13のTPM2-TSS/swtpm関連パッケージのみを隔離展開。fido2 2.2.1を隔離展開。システムへのパッケージインストールなし。
- [x] 固定版上流の全ホストターゲットをローカルでコンパイル・リンク成功。
- [x] 試験専用swtpmとPico FidoでGetInfo、PIN設定、誤PIN拒否、MakeCredential、再起動後GetAssertionのES256署名検証。新しい一時領域で再実行成功。
- [x] 起動時のTPM fallback警告がないことを確認。初回の失敗起動は除外した。
- [x] PIN変更と旧PIN拒否、認証情報列挙・削除・再起動後の拒否、U2F登録・認証署名・誤アプリ拒否。
- [x] 標準・OATH/OTP無効のホスト構成で各13検査PASS。後者の上流単体試験も5/5 PASS。
- [ ] 全CTAP回帰、KeyCore製品パッチ済み最小構成とのE2E。
- [ ] 物理承認・USB実機試験。

上流エミュレーターのHID待ち受けをINADDR_ANYからINADDR_LOOPBACKへ変更したローカル試験用バイナリを使用。初回は上流のソフトウェアpeer鍵生成失敗でfallbackしたため、標準cryptographyで生成した試験専用P-256 peer鍵を一時ファイルで渡した。実製品や上流リポジトリは変更しない。試験コードは tests/ctap_smoke.py。実機認証の安全性や実機Flashの永続化を保証する結果ではない。

## 追加試験

固定版の公開ソースと依存ZIPのSHA256・内側チェックサムを再確認。CCIDを無効にしたLinuxエミュレーターで上流のコンパイル条件不備が発生したため、scripts/prepare-host-emulator.py を追加。loopback限定とCCID関連のコンパイル条件だけを試験用コピーで修正し、実上流ソースからの生成結果が試験済みコピーと一致することを確認した。システムヘッダー・ライブラリを混ぜずTPM関連だけ隔離展開する手順へ修正。swtpmの一時領域に対するローカルE2Eのみで、実機・本番秘密は使用していない。

## 乱数生成の強化

- [ ] [0030 RP2040の乱数生成強化・物理キー入力による追加エントロピー](0030-entropy.md)。上流乱数経路の監査、追加エントロピー収集、暗号学的生成器の検討、ローカル試験を別チケットで追跡する。
