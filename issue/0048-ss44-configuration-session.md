# 0048 SS44設定HIDの接続世代管理と永続化準備 (D/E)

親: [0019 SS44外部プロジェクト導入](0019-ss44-consumer.md)
状態: 完了
進捗: ホスト検証・修正版ARM生成成功、実機は0069

- [x] USBリセット、切断、サスペンドによる保留中設定応答の失効を接続世代で管理する。
- [x] 模擬接続で世代変更・再接続・古い応答拒否を試験する。
- [x] 左側物理設定許可と認証物理承認を分離し、GPIOとキー処理の競合を整理する。
- [x] 左右生入力・デバウンス・Tap/Hold・通信断・未送信レポートの停止条件を設計する。

SS44 keycore-preview b21af9a6e84fa575ce68bdad0063e8764c45c104 を基準とする。GP5は既存列GPIO、GP29は左右通信。Pico専用の設定許可・予約ポートをそのまま有効化しない。既存main/Vial/PCBに変更を加えず、読み取り専用動作を維持して接続世代を先行する。実Flash接続はこのチケットの対象外。

SS44 keycore-preview [b2666f6](https://github.com/hatolife/ss44/commit/b2666f6407ebff3f5527b9a98aeff3a305645b21): ConfigSessionを追加しmaster.cppの通常タスク・設定HIDコールバックへ接続。世代変更時の保留応答破棄・通常タスクでの再接続確定を実装。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan単体試験各PASS、追加2ソースのblob SHAを照合。master.cppの実ARM生成・全体回帰は未確認。既存main/Vial/PCBに変更なし。

## 右側の状態鮮度

SplitMaster/Port/BusにremoteReleased(now)を追加。最新の要求一致済み応答が全キー解放を示し、有効期限内かつ通信中でない場合だけtrueを返す。タイムアウト・不正応答・不明バイト・送受信リセットで失効する。通常のキーボードイベント処理・通信形式は変更しない。新規C++14試験をGCC/Clang ASan/UBSanで各PASS、元依存ヘッダーと変更後4ファイルのSHAを照合。これは右側のデバウンス済み状態の鮮度であり、生入力や暗号学的な認証ではない。SS44保存許可への接続は未実施。

SS44読み取り専用版ARM生成要求: [run 46998327186](https://github.com/hatolife/keycore/actions/runs/46998327186)、artifact-build `43afa7c0c72cce84c1fbbf77ef5a4221a024abfe`、KeyCore `3b7012e6d4751f21488cdab0cc938182a45237cc`。本API追加前の版で生成中を確認。

## ARM生成結果・入力停止準備

run 46998327186は成功。master通常/予約版ともFlash span 474880 B、RAM割当96864 B、予約版1855 UF2ブロック全て許可範囲。slave 14848 B/1908 B。SS44 ce9c265で左側生入力候補・安定状態・走査鮮度・Tap/Hold・HID未送信を検査するinputsReleasedを追加。実runtimeをGCC/Clang C++14厳格警告+ASan/UBSan各PASS。右側解放の証拠は別途必要。回路図GP8は未接続候補だがLED GPIOの上流動的設定との競合を排除するまで使用しない。認証BOOTSELと分離する方針。

## 任意の左右通信v2

既定v1のワイヤ長・形式・キー処理を維持。明示v2 Pollに対しv2 Stateの種別byte上位bitで生入力安定解放の証拠を返せるようにする。v1からは証拠を受け付けない。キー押下と矛盾する証拠、版不一致、未知bit、期限切れ、不正応答、通信リセットを拒否。証拠の鮮度はPoll開始時からも制限する。CRCは認証ではない。右側生入力の実ボード取得とSS44へのv2接続は未実施。新規試験と既存split_remote_releaseをGCC/Clang ASan/UBSanで各2/2 PASS（計4実行）。ローカルコンテナで実行し変更4ファイルのblob照合。全体回帰と実機は未実施。

## SS44左右生入力証拠の接続

SS44 df9cc2dとb7170dcでScanQuietを左右共通化。右側の生入力・安定状態・連続走査からv2証拠を生成し、masterは明示KEYCORE_SPLIT_RAW_EVIDENCE構成でのみv2を要求する。通常v1と新slaveの互換性を保持。v2 masterは対応slaveを必要とする。設定Infoのidleには左右状態・HID IN完了・認証busyを反映するが、writeAllowed=falseは維持する。SS44実runtimeとSplitMasterPort/SlavePortを使う新規試験および左側停止試験をGCC/Clang C++14厳格警告+ASan/UBSanで各2/2 PASS。変更4ファイルのblob照合済み。新しいビルド指定と別出力先を追加しARM生成を要求する。右側証拠は時点観測であり、消去中に期限切れとなり得る。書込み前の判定と消去中の安全境界は永続化接続の残課題。物理設定許可は未有効化。

## 物理設定許可の状態管理

SS44 [d600b51](https://github.com/hatolife/ss44/commit/d600b5119de0d8c2e4114b21f43eaf24ac7afe41) でConfigPermissionを実装。既存SettingGateを使用し、接続世代変更・認証処理中・GPIO所有喪失・サンプル間隔5ms超で許可を破棄。再許可にはローカルGPIOの20ms安定解放・安定押下を要求する。遠隔・設定HID・キーマップを物理設定許可の入力源にしない。GCC/Clang C++14厳格警告+ASan/UBSan各PASS。既存3依存ヘッダーと新規2ソースのblob SHA一致を確認。GP8はU1 (229.87,80.01) のpin相対 (12.7,-10.16)、回路図のno_connect (242.57,90.17) と一致する候補。固定SDKのWS2812既定GP16、I2C既定GP6/7、SPI既定GP10–13を確認。上流led_driver_init_ws2812はphy_data.led_gpio_present/led_gpioで上書きするため、実GPIOを有効化するにはphy_init/led_init後の所有・設定検査が必要。現時点でスイッチを接続・GPIO初期化するコードは未実装。BOOTSELと共用しない。実機走査間隔・Flash中の鮮度維持は未確認。

## ARM生成と追加回帰

[run 47001535414](https://github.com/hatolife/keycore/actions/runs/47001535414) 成功。artifact-build `3b1dd5ca059e5fbf54d977e1c3f07f344be465ae`、KeyCore `04743fd68a968a0f9beb73091ad14736e3dedd11`、SS44 `b7170dc7015ba361059152c42697d245ffae9e85`（ConfigPermissionはこの生成後の別変更）。通常/予約/v2予約masterはいずれもFlash span 476160 B、RAM割当96888 B。両予約版1860 UF2ブロックはすべて許可範囲。slave 15104 B/1908 B。v2予約master SHA256 `eb59d7c91667af15b810a85cf2d0af078f5d92bab94bfb0b9ffbfc4e2980b703`、slave `7e4b7b2017cfe645fc58e8dfb8d0f1d951b8b2bf16c553f1d76e9453d38c2ad3`。追加の既存split_protocol/transport/busは3ファイルのblob SHA一致後、GCC/Clang ASan/UBSan各3/3 PASS。今回の対象8試験（KeyCore split 5、SS44 3）各コンパイラで成功。全体CMake/全体回帰、チケット一覧スクリプトの全件照合は未実施。書込みなし、実機未試験。次は専用GPIOの明示実験構成、上流LED設定競合検査とRAM設定許可、予約領域の外部ボード接続。現時点で物理保存を有効にしない。

SS44 f5d2c99でConfigGpioを追加。初期競合・所有喪失時は再取得せず、再起動まで拒否する。GCC/Clang C++14 ASan/UBSan模擬試験各PASS、追加ソースのblob照合済み。固定TinyUSBのSET_REPORT受信完了の検証が必要と判明したため、[0049](0049-usb-set-completion.md) を先行し、実験RAM設定許可への接続はその後に行う。

SS44 c041732でRP2040 ConfigGpioPortを追加し、実SDK固定版のio_bank0/pads_bank0レジスタ・ビット定義を確認。模擬レジスタ試験GCC/Clang ASan/UBSan各PASS。初期割当、方向、pull、入力有効、LED互換を検査し、所有喪失後は再取得しない。KeyCore stage-ss44-ram.pyは固定LEDソースのblob検査後に、実験構成のみGP16 WS2812を許可し、それ以外ではdummy LEDを選ぶ。Pimoroni等の隣接GPIO出力も拒否する。永続LED設定を書き換えない。Pythonステージング模擬4/4 PASS。ARM・実機未確認。

SS44 5e58291でGP8/ConfigPermission/SET実転送証拠を実ボードのRAM単一設定へ接続し、模擬統合試験各PASS。KEYCORE_EXTERNAL_RAM_CONFIG=1を予約版外部RP2040-Zero/v2に限定し、固定TinyUSBステージとLED競合対策を適用。通常版・既存v2読取版は維持。Flash・一括適用は未接続。GPIO配線とLED競合検査は実機未確認。ARM生成を要求する。

ARM生成 [run 47003966036](https://github.com/hatolife/keycore/actions/runs/47003966036) は固定LEDソースに追加したC関数の事前プロトタイプ不足 (-Werror=missing-prototypes) で失敗。定義直前に宣言を追加し、Pythonステージング試験4/4 PASS。再生成が必要。

修正版再生成 [run 47004607991](https://github.com/hatolife/keycore/actions/runs/47004607991)、artifact-build `73b30fc9b34eb588171c84f9dff681d42b7d2ebb`、KeyCore `2563d087517454f0db7dd4d08d1366cd76b754a6`、SS44 `5e5829116b78734698ccb1a41c78143eaec07e7c`。確認時点で生成中、実機は未実施。
LEDの150通りのdriver/pin組合せを模擬Cで検証。既定GP16 WS2812だけ実ドライバー、他はdummy、元のphy値は不変。GCC/Clang C11厳格警告・ASan/UBSan各PASS。C模擬をPython回帰へ追加し5/5 PASS。

## 生成結果・実機検証分離（2026-12-03）

[run 47004607991](https://github.com/hatolife/keycore/actions/runs/47004607991) のbuildジョブとSS44 guarded RAM configuration master UF2生成ステップの成功を確認した。明示RAM版の実装・ホスト試験・ARM生成を完了とする。実機・実USBは [0069](0069-configuration-hardware.md)。SS44一括設定・Flash永続化は0019/0015、全体回帰は0022。 通常版は読取専用を維持する。

## 0058決定後の引継ぎ（2026-12-03）

本チケットの完了範囲は既存GP8実験構成のホスト検証・ARM生成まで。0058で製品向け物理許可のモジュール化・Secureの一般設定での無効化・RAM/Flash承認分離・FIDOとの排他が決定した。新規実装は0019/0025、Flash安全性は0015、FIDOの物理承認は0063、実機は0069等で追跡する。本チケットの既存実験は維持し、新規製品要件を完了扱いしない。
