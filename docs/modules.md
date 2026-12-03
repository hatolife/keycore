# モジュールの使用方法

C++14 のヘッダーのみのモジュールを CMake INTERFACE target として提供する。KeyCore 自体は外部キーボードの配線やキー数を知らない。

外部プロジェクト例:

```cmake
set(KEYCORE_MODULES "debounce;keyboard_hid;layer;tap_hold;mod_tap;layer_tap;matrix;split;dynamic_keymap" CACHE STRING "")
add_subdirectory(third_party/keycore)
target_link_libraries(my_keyboard PRIVATE keycore::matrix keycore::keyboard_hid keycore::mod_tap keycore::layer_tap)
```

不要なモジュールは KEYCORE_MODULES から除く。依存先を除いた場合は構成エラー。外部追加は keycore_add_module(custom "${CMAKE_CURRENT_SOURCE_DIR}/custom" keyboard_hid) のように登録する。現在は依存順に登録する。ネイティブコードの動的ロードは不要。

- debounce: 物理状態の安定判定。
- matrix: 行列走査と物理キーIDへの変換。GPIOやダイオード方向はボード側。
- keyboard_hid: 修飾キー参照カウント、6KRO、32レポートの送信待ち行列。
- layer: 最大32レイヤー、透過、Momentary Layer。
- tap_hold: 短押し・長押し、押下時の割当保持、通信断キャンセル。
- mod_tap/layer_tap: Tap/Holdの利用アクション。
- split: 検証済み遠隔キー状態の同期とタイムアウト。実際のシリアルフレーム・CRC・PIOはSS44対応で実装。
- dynamic_keymap: メモリ上のキーマップ編集。設定通信と保存はDで実装。

外部プロジェクトによるコンパイル試験済み。GUI、Vialインポート、Tap Dance、マクロ、マウス、スクロールはこの試作に含めない。

追加モジュール: storage_journal (configurationに依存、2スロット共通保存処理)、tap_dance (1〜3タップ・Holdの独立処理)。split/protocol.hppは全キー状態のフレーム・CRC・要求番号・再同期を提供する。Flash/PIOドライバー、Tap Danceの設定通信は未接続。

## 入力処理段階と取消境界（0023）

ビルド依存と実行順序を区別する。Tap DanceはTap/Holdにビルド依存するが、処理は先に行う。入力源（matrix・split）から、ボードが物理承認・設定許可の信頼経路を分岐した後、通常入力をTap Dance（選択時）、Tap/Hold、論理出力処理、HIDレポートへ渡す。layer、mod_tap、layer_tap等は補助モジュールであり単独の入力段階ではない。

外部追加は `keycore_add_input_module(custom "${CMAKE_CURRENT_SOURCE_DIR}/custom" post_interpret tap_hold)` のように登録する。ボード側は `keycore_validate_input_pipeline(matrix split tap_dance tap_hold custom keyboard_hid)` のように実際に使用する順序を構成時に検査できる。存在しないモジュール、重複、逆順、同一段階の競合（複数入力源を除く）を拒否する。依存先は先に登録し、不足・自己依存・循環を構成時に拒否する。処理段階を自動実行するものではなく、将来の複数モジュールが同段階を必要とする場合は順序仕様を追加する。既存の補助モジュール登録APIは維持する。

通常エンジンとDancePipelineは `idle()`、`cancelRange(first,count,now)`、`cancelAll(now)` を提供する。取消はタイマーを進めず、保留中の短押しを確定せず、確定済みの押下だけを解放する。遠隔通信断では遠隔キー範囲を、全体取消時は全範囲を対象とする。設定適用は物理状態・通信鮮度・エンジンidle・HID出力完了の確認後とし、取消後も物理的に押されたキーを再入力するか抑止するかはボード側が決める。USB切断後のキュー再同期は既存のボード側処理で行う。具体的な製品接続は0017/0019/0020に属する。

追加モジュールの出力型Actionはキー/修飾/レイヤーの論理出力のみで、物理承認の信頼経路へ渡さない。ローカル物理サンプルの生成・利用はボードの信頼済み走査と承認制御に限定する。C++の任意コードを隔離するサンドボックスではないため、外部モジュールは信頼済みソースとしてレビューする。後続5機能の実装は0077〜0081で扱う。
