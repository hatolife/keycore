# 0018 認証通信のローカル検証 (A/C)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 基本CTAP2 E2E成功、追加試験残り

- [x] 依存アーカイブ生成 [run 46601921836](https://github.com/hatolife/keycore/actions/runs/46601921836)、artifact 15464097792。ZIP SHA256 541376af4a0b7bd21aa69b20030014a39cf594bd0cf763e9a80a602ae7cbd1cb、内側全ファイルSHA256照合。
- [x] Debian 13のTPM2-TSS/swtpm関連パッケージのみを隔離展開。fido2 2.2.1を隔離展開。システムへのパッケージインストールなし。
- [x] 固定版上流の全ホストターゲットをローカルでコンパイル・リンク成功。
- [x] 試験専用swtpmとPico FidoでGetInfo、PIN設定、誤PIN拒否、MakeCredential、再起動後GetAssertionのES256署名検証。新しい一時領域で再実行成功。
- [x] 起動時のTPM fallback警告がないことを確認。初回の失敗起動は除外した。
- [ ] PIN変更、認証情報管理、U2F、全CTAP回帰、KeyCore変更済み最小構成とのE2E。
- [ ] 物理承認・USB実機試験。

上流エミュレーターのHID待ち受けをINADDR_ANYからINADDR_LOOPBACKへ変更したローカル試験用バイナリを使用。初回は上流のソフトウェアpeer鍵生成失敗でfallbackしたため、標準cryptographyで生成した試験専用P-256 peer鍵を一時ファイルで渡した。実製品や上流リポジトリは変更しない。試験コードは tests/ctap_smoke.py。実機認証の安全性や実機Flashの永続化を保証する結果ではない。
