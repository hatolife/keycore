# 0053 Managerの実装方式

親: [0052 仕様検討事項](0052-spec-decisions.md)
状態: 未着手
進捗: 比較・推奨案を記載済み、利用者判断待ち

関連: [0024](0024-local-management.md)、[0025](0025-manager-access.md)、[0026](0026-passkey-management.md)

## 背景・現状
Windowsを主対象に有線USB・オフラインでキーマップ、パスキー、TOTP、履歴・バックアップを管理する。HTML/WebHIDとPython CLIの試作があり、Pythonで権限・台帳・履歴も試験済み。ChromiumのWebHIDではFIDO HIDが保護され、設定HIDだけで全機能を実現できない。標準CTAPの管理経路を別に扱う必要がある。

## 選択肢

| ID | 方式 | 長所 | 短所 |
|---|---|---|---|
| A | Goのローカルバックエンド＋既存HTMLをブラウザで表示 | GUI資産を再利用、CLI/USB/OS連携を分離、配布しやすい | loopbackのHost/Origin/CSRF対策、Windows CTAP/Hello連携は調査必要 |
| B | Go＋埋め込みWebView | 専用ウィンドウ、ブラウザを手動起動不要 | WebViewランタイム・IPC境界・配布の負担 |
| C | Python＋ローカルWeb UI | 現在の試作資産の再利用が最大 | 実行環境・依存パッケージ・配布サイズ |
| D | C++ネイティブGUI | Windows APIとの直接連携 | GUI再実装、他OS対応や開発コスト |
| E | WebHIDだけ | 手軽、バックエンド不要 | FIDO管理・OS認証・鍵管理の制約が大きく統合要件を満たさない |

## 推奨
Aを先行し、Bは必要なら後で検討する。Pythonのテスト・内部形式を参照して移植し、全移植を先に強制しない。loopbackのみ、外部配信資産なし、ランダムな接続トークンと短命セッション、厳格なHost/Origin検査、USBの排他所有。OSのCTAP制限やHello APIは実機前に調査し、保護回避のための独自CTAP中継を作らない。単一exe配布は目標であって依存ライブラリゼロを保証しない。

## 判断してほしいこと
- 実装方式: A/B/C/D/E。
- GUI: ブラウザ起動でよいか、専用ウィンドウ必須か。
- 対応OS: Windows先行でよいか、Linux同時対応が必須か。
- 名称: KeyCore Manager / Control Center / Studio / Console。

回答: 未決定。

採用後: 0024/0025に構成とプロセス境界を反映し、模擬USB・標準CTAP管理・OS認証・配布の小規模検証から進める。
