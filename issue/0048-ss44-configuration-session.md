# 0048 SS44設定HIDの接続世代管理と永続化準備 (D/E)

親: [0019 SS44外部プロジェクト導入](0019-ss44-consumer.md)
状態: 作業中
進捗: 左右入力停止・生入力証拠のSS44接続とホスト試験済み、v2 ARM生成・物理許可残り

- [x] USBリセット、切断、サスペンドによる保留中設定応答の失効を接続世代で管理する。
- [x] 模擬接続で世代変更・再接続・古い応答拒否を試験する。
- [ ] 左側物理設定許可と認証物理承認を分離し、GPIOとキー処理の競合を整理する。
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
