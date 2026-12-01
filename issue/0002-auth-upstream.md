# 0002 上流認証実装の調査と版固定

状態: 一部完了
対象: A02

## 完了条件
- [x] Pico Fido の公開版を選定し、コミット・SDK・サブモジュールを確認する。
- [x] Pico 1 向けビルド条件、上流 LICENSE、不要機能の無効化条件を記録する。
- [x] 採用版の取得スクリプトを用意する。
- [ ] 実際に取得して全依存のライセンス・再現性を検証する。

## 結果

v8.0 を候補として固定。docs/upstream.md と scripts/upstream-lock.sh を参照。ローカルの GitHub DNS 解決不可のため取得自体は未実行。シェル構文検査 PASS。次は 0003 の生成物ビルドで取得を検証する。

依存ライセンスのトップレベル確認を追加 (docs/upstream.md)。Pico SDK、picotool、Mbed TLS、TinyCBOR、TinyUSB。固定版 TinyUSB の実際の HID API 宣言も確認しモックと一致した。実ソース取得と全ファイル監査は残る。
