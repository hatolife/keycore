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
