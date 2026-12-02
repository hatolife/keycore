# 0020 オンライン設定ツール (D)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: WebHID GUI・Board ID・一括適用共通処理試験済み

- [x] Pythonの設定HIDクライアント、list/info/get/set/dump。
- [x] 要求ID・応答アドレス・長さ・ステータス・アクション検査、書き込み後の読み戻し。
- [x] モックによるunittest 2/2 PASS。拒否・異常応答・設定ファイルCRC・FIDOインターフェース除外を確認。
- [ ] HIDAPI実ライブラリとWindowsのFeature Report相互運用、バルク適用の原子性。
- [ ] 実機接続試験。

試作プロトコルv1はファームウェアからボードIDを返さないので、dumpのボードIDは利用者指定（未検証）。HIDAPIのPythonモジュールhidはローカル未導入。オンライン試験はモックのみ。失敗したSetの自動再送はしない。書き込みはRAMのみ。

- [x] WebHIDオンラインGUI (configurator/online.html)。設定用Usageを明示選択し、全設定読み出し、1キー変更、書き込み前の比較と後の読み戻し、KCKM保存、切断処理を追加。
- [x] Chromium/Playwrightのモック試験2/2 PASS。物理ゲート拒否、他クライアントによる設定変更、要求ID不一致、切断、CRCを検査。

実USB/WebHIDは未確認。比較と書き込みは原子的CASではないため他の設定クライアントとの同時使用は禁止。v1のBoard IDは手動指定。書き込み失敗時は再読込を要求する。SS44はまだ読み取り専用。

## Board ID

- [x] 設定プロトコルv1に読取専用op=4を追加。要求の4〜15バイトは0。応答8〜11バイトに32bit LEのボードID。未割当はUnsupported。従来のInfo/Get/Setは変更しない。
- [x] Pico試作に0x5049434fを割当。WebHIDは実IDを使用し、旧版がUnsupportedを返す場合のみ手動指定。書き込み前もID一致を確認する。
- [x] GCC/Clang C++14 ASan/UBSan新規試験各1/1、Chromium GUI 3/3 PASS。SS44への割当、CLI更新、ARM/実USBは別途。

- [x] CLIのBoard ID自動取得、旧版への明示ID指定、指定と実IDの不一致拒否。新規Python試験2/2 PASS。

## 後続の統合管理ツール

- [ ] [0024 KeyCoreのローカル統合管理ツール](0024-local-management.md) — 名称・所有者限定のアクセス制御、パスキー一覧/削除、コメント等。今回は起票のみ。既存オンライン試作の残作業とは区別して追跡する。

## 一括適用共通処理

- [x] KCKMを全量ステージングし、権限、接続世代、期限、入力停止、Board ID、CRC、全キー値、開始時からの設定競合を検査してからRAMへ一括適用するKeymapTransactionを実装。
- [x] GCC/Clang C++14 ASan/UBSan新規試験各1/1 PASS。受信途中の終了、重複/過大チャンク、権限失効、接続変更、入力再開、期限の周回、破損、競合時に旧設定を維持することを確認。
- [ ] 既存HIDへの接続、セッション世代/物理許可の実装、GUI/CLI接続、永続化と実機確認。

単一実行文脈で使用する。接続世代や権限は信頼できるボード側から渡し、ホスト指定値で代用しない。現在は共通処理のみで、USBコマンドの追加は行っていない。
