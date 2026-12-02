# 0020 オンライン設定ツール (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: PCクライアント・WebHID GUIモック試験済み

- [x] Pythonの設定HIDクライアント、list/info/get/set/dump。
- [x] 要求ID・応答アドレス・長さ・ステータス・アクション検査、書き込み後の読み戻し。
- [x] モックによるunittest 2/2 PASS。拒否・異常応答・設定ファイルCRC・FIDOインターフェース除外を確認。
- [ ] HIDAPI実ライブラリとWindowsのFeature Report相互運用、ボードID取得、バルク適用の原子性。
- [ ] 実機接続試験。

試作プロトコルv1はファームウェアからボードIDを返さないので、dumpのボードIDは利用者指定（未検証）。HIDAPIのPythonモジュールhidはローカル未導入。オンライン試験はモックのみ。失敗したSetの自動再送はしない。書き込みはRAMのみ。

- [x] WebHIDオンラインGUI (configurator/online.html)。設定用Usageを明示選択し、全設定読み出し、1キー変更、書き込み前の比較と後の読み戻し、KCKM保存、切断処理を追加。
- [x] Chromium/Playwrightのモック試験2/2 PASS。物理ゲート拒否、他クライアントによる設定変更、要求ID不一致、切断、CRCを検査。

実USB/WebHIDは未確認。比較と書き込みは原子的CASではないため他の設定クライアントとの同時使用は禁止。v1のBoard IDは手動指定。書き込み失敗時は再読込を要求する。SS44はまだ読み取り専用。
