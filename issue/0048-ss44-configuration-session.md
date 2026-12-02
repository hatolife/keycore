# 0048 SS44設定HIDの接続世代管理と永続化準備 (D/E)

親: [0019 SS44外部プロジェクト導入](0019-ss44-consumer.md)
状態: 作業中
進捗: 接続世代管理・右側状態鮮度APIを実装、ARM生成・物理許可設計残り

- [x] USBリセット、切断、サスペンドによる保留中設定応答の失効を接続世代で管理する。
- [x] 模擬接続で世代変更・再接続・古い応答拒否を試験する。
- [ ] 左側物理設定許可と認証物理承認を分離し、GPIOとキー処理の競合を整理する。
- [ ] 左右生入力・デバウンス・Tap/Hold・通信断・未送信レポートの停止条件を設計する。

SS44 keycore-preview b21af9a6e84fa575ce68bdad0063e8764c45c104 を基準とする。GP5は既存列GPIO、GP29は左右通信。Pico専用の設定許可・予約ポートをそのまま有効化しない。既存main/Vial/PCBに変更を加えず、読み取り専用動作を維持して接続世代を先行する。実Flash接続はこのチケットの対象外。

SS44 keycore-preview [b2666f6](https://github.com/hatolife/ss44/commit/b2666f6407ebff3f5527b9a98aeff3a305645b21): ConfigSessionを追加しmaster.cppの通常タスク・設定HIDコールバックへ接続。世代変更時の保留応答破棄・通常タスクでの再接続確定を実装。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan単体試験各PASS、追加2ソースのblob SHAを照合。master.cppの実ARM生成・全体回帰は未確認。既存main/Vial/PCBに変更なし。

## 右側の状態鮮度

SplitMaster/Port/BusにremoteReleased(now)を追加。最新の要求一致済み応答が全キー解放を示し、有効期限内かつ通信中でない場合だけtrueを返す。タイムアウト・不正応答・不明バイト・送受信リセットで失効する。通常のキーボードイベント処理・通信形式は変更しない。新規C++14試験をGCC/Clang ASan/UBSanで各PASS、元依存ヘッダーと変更後4ファイルのSHAを照合。これは右側のデバウンス済み状態の鮮度であり、生入力や暗号学的な認証ではない。SS44保存許可への接続は未実施。

SS44読み取り専用版ARM生成要求: [run 46998327186](https://github.com/hatolife/keycore/actions/runs/46998327186)、artifact-build `43afa7c0c72cce84c1fbbf77ef5a4221a024abfe`、KeyCore `3b7012e6d4751f21488cdab0cc938182a45237cc`。本API追加前の版で生成中を確認。
