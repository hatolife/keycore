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

## One Shot（0079）

`keycore::one_shot` は `keycore::layer` に依存する選択式の補助モジュール。SS44では `KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1` の評価構成で接続する。未選択時は従来の入力処理を使用する。通常版への既定化は行わない。

- 物理トリガーは最大8個、期限は1〜60000ms。全レイヤー共通の割当で、Combo/Macroとの物理ID重複を拒否する。KCIX v1のレコードは8B、KCHI v2に含める。
- 修飾はOR合成、レイヤーは最後の非ゼロ指定、期限は最後のトリガーの押下時刻から数える。同じトリガーの連続押下は期限を更新するだけでロックしない。
- 通常の非Dualキーを解決する時だけ消費する。一時レイヤーは既存の有効レイヤー優先順位と透過規則に従う。確定したActionを押下・解放で共有し、修飾だけのキー、Tap/Hold、Tap Dance、Combo/Macroの論理出力は予約を消費しない。Key Overrideはその後の論理出力段階で適用する。
- 期限切れ、通信断・USB世代失効、承認開始で未消費の予約を破棄する。予約中・押下中は設定適用を拒否し、全入力停止と上位の許可を必要とする。予約は保存せず、論理出力はFIDO/設定許可用の物理証拠に戻さない。
- VialのOSM/OSLは限定変換に対応する。ロックを含む挙動差は変換レポートで確認する。実機の入力遅延・資源・認証共存評価は[0113](../issue/0113-m4-hardware-acceptance.md)で追跡する。

## Combo（0077）

`keycore::combo` は選択式の入力前段モジュール。SS44では `KEYCORE_SS44_COMBO_MACRO_PREVIEW=1` または `sh scripts/build-ss44-m4.sh` で選択する。信頼済み物理承認の捕捉後、Tap Dance/Tap-Holdの前に配置する。

- 最大64物理キーID、16規則、各2〜4キー、共通期限1〜100ms。左右共通IDと最高有効レイヤーに対するビットマスクを使用する。同じレイヤーでキーを共有する規則を拒否する。
- 全キーが期限未満で押下された場合に単一の通常キーusageと修飾を出力し、最初の解放で出力を解除する。期限到達・別キー・レイヤー変更・途中解放では保留入力を通常経路へ転送する。転送時刻が下流の押下時刻となるため、Tap/Hold開始が遅れる場合がある。
- 取消は期限判定に優先し、未確定入力を破棄する。確定後の抑止キーが残る間は別Comboを開始しない。同時複数組合せ・長押し専用条件・他モジュール直接起動は非採用。論理出力は物理承認を生成しない。
- KCIX/KCHI v2以降の設定・Vialの物理位置が一意な限定移行に対応する。非互換条件は移行レポートで確認する。実機の遅延・資源・共存評価は[0113](../issue/0113-m4-hardware-acceptance.md)で追跡する。

## Tap Holdの割込み方針（0101）

共通TapHold/DancePipelineで、従来のHoldOnPressに加えTapOnPressを選択できる。変更はidle時に限る。HoldOnPressは既定値のまま。TapOnPressは通常Dualキーが判定時間未満で保留されている間に別キー押下の割込みが発生すると、Tapを先に一度だけ送信して後続キーを解決する。先行キーを解放するまで物理的な押下中として扱い、期限経過・重複割込みでHoldに変化させない。期限以上なら通常のHoldを優先する。取消時には未確定Tapを送らず、既に送ったTapも再送しない。Tap Danceの個別判定・物理承認経路は変更しない。

この方針は高速な文字入力の順序を保つための選択肢であり、QMKのPermissive HoldやChordal Holdと同じではない。素早い修飾/レイヤーキーの組合せではTapが先に出るため、Holdを意図する場合は設定時間以上押す必要がある。SS44全拡張評価構成はKCIX v5のTapOnPress設定を取り込み、Managerの入力時間設定から選択・明示保存できる。旧版はHoldOnPressとする。ホスト試験済み、ARM/実機は未確認。
