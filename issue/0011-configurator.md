# 0011 Configurator のオフライン編集

状態: 作業中
進捗: オフライン試作完了、USB接続・物理配置等残り

- [x] KCKM v1の検証・読み書き、可変キー数/レイヤーのGUI編集。
- [x] 通常キー/修飾、無効、透過、MO、Mod-Tap、Layer-Tapの編集。
- [x] 単一HTML、ランタイム依存なし。CSPで外部通信を禁止。
- [x] Chromium/Playwright 1/1 PASS: 読み込み、Mod-Tap編集、レイヤー切替、ダウンロード、CRC破損拒否。
- [ ] USB接続、物理配置、使いやすいキー名称選択、デバイス保存。

試験環境でfile://のナビゲーションは管理ポリシーにより禁止されるため、HTMLをPlaywrightのset_contentで読み込み検証した。保存出力のバイト列とCRCをPythonで照合。C++形式との互換性は同じフォーマットの既存C++・Python試験で確認済み。実機接続は未実施。
