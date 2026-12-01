# 0020 オンライン設定ツール (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: PCクライアント・モック試験済み

- [x] Pythonの設定HIDクライアント、list/info/get/set/dump。
- [x] 要求ID・応答アドレス・長さ・ステータス・アクション検査、書き込み後の読み戻し。
- [x] モックによるunittest 2/2 PASS。拒否・異常応答・設定ファイルCRC・FIDOインターフェース除外を確認。
- [ ] HIDAPI実ライブラリとWindowsのFeature Report相互運用、GUI接続、ボードID取得、バルク適用の原子性。
- [ ] 実機接続試験。

試作プロトコルv1はファームウェアからボードIDを返さないので、dumpのボードIDは利用者指定（未検証）。HIDAPIのPythonモジュールhidはローカル未導入。オンライン試験はモックのみ。失敗したSetの自動再送はしない。書き込みはRAMのみ。
