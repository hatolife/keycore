# SS44 KeyCore

KeyCoreリポジトリ内のSS44専用ホスト・実機向け実装。従来のVial-QMKソース・UF2・基板は変更しない。新しいmaster/slaveはまだ実機未試験。

SS44はKeyCoreの利用方法を示すサンプルキーボード・参照実装とする。利用者はForkしたリポジトリの `keyboards/` 以下に独自のキーボードを定義する。本家に個別機種を集約しない方針については [0075](../../issue/0075-keyboard-repository-policy.md) を参照。

移管元: hatolife/ss44 の keycore-preview `5e5829116b78734698ccb1a41c78143eaec07e7c`。以後は同一コミットの共通実装を既定で利用する。KEYCORE_ROOTの既定値は同一リポジトリの `keycore/`。明示指定による外部利用も維持する（新リポジトリのルート指定も解決する）。以下のコマンドはKeyCoreリポジトリのルートで実行する。

```sh
cmake -S keyboards/ss44 -B build/ss44-host -G Ninja
cmake --build build/ss44-host
ctest --test-dir build/ss44-host --output-on-failure
```

左はキーID0–21、右は22–43。各4行6列、親指行col4/5は不在。Vialの8行行優先インポート順と一致する。GPIOは既存keyboard.jsonに基づく。ボードID 0x53533434 を設定HIDの読取コマンドで返す。物理GPIO走査、GP29半二重PIO1、左/右別ファームウェアを試作。

Pico試作のGP5設定許可はSS44では列GPIOと衝突するため流用しない。認証承認候補は左の物理BOOTSEL。設定許可はローカル物理入力で別途設計する。現時点では設定HIDを読み取り専用にする。遠隔キーから認証操作を生成しない。TRRSの通電中挿抜は禁止。

ホスト試験: GCC C++14、ASan/UBSan、CTest 1/1 PASS。右キーが左のLayer-Tapを確定、レイヤー解放後もキー解放先保持、通信断で解除、欠損セル除外を検証。試験用キーマップのみ使用し、個人のVial設定はコミットしない。

KeyCore側チケット: https://github.com/hatolife/keycore/blob/main/issue/0019-ss44-consumer.md

## RP2040-Zero向け生成

KeyCore側で固定上流を取得した上で、次の構成で生成する。左 masterは認証・キーボード・設定HID、右 slaveは走査と左右通信だけ。UART標準出力はGP0/1のマトリクスとの競合を避けるため無効化。GPIO行の待ち30us、デバウンス50ms、Tap/Hold 300ms、単線38400baudは暫定。公開既定配列を変換し、マウスとQK_BOOTは無効化する。個人設定は含まない。

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero sh scripts/build-auth.sh integrated
cmake -S keyboards/ss44/slave -B build/ss44-slave -G Ninja -DPICO_BOARD=waveshare_rp2040_zero
cmake --build build/ss44-slave
```

新規GPIO/既定配列モック試験: GCC/Clang C++14 ASan/UBSan各1/1 PASS。行のHi-Z、欠損セル、JIS割当、遠隔キーID境界を検証。前版の実ARM生成は成功（KeyCore run 46710025169）。今回のBoard ID変更後は再生成待ち。最終実機試験は未実施。

## 設定HIDの接続世代管理

KeyCoreのkeycore_usb_generationを使用し、USBリセット・切断・サスペンド等で保留応答を失効させる。再接続は通常タスクで確定し、HIDコールバックからは復旧しない。読み取り専用を維持する。新規ConfigSession単体試験はGCC/Clang C++14 ASan/UBSan各PASS。master.cppへの統合ARM生成・実USBは未確認。物理設定許可・左右入力停止・Flash書込みは未実装。従来のVial/PCB/mainは変更しない。

## 設定変更に必要な入力停止判定（準備）

Master::inputsReleasedを追加。走査未実施・5ms超の走査空白・生入力/安定押下・安定解放時間不足・左右Tap/Hold残留・未送信レポート・非空HID状態・右側解放証拠不足を拒否する。右側生入力の証拠、USB IN完了、認証busyと物理許可は別途必要であり、まだHIDの書込み許可に接続しない。GCC/Clang C++14厳格警告、ASan/UBSanで実runtime.hppの新規単体試験各PASS。5msは暫定の保守的上限で、実機走査間隔は未評価。

回路図U1 GP8は未接続候補。GP6/7はSDK既定I2C、GP10–13は既定SPI、GP16はWS2812、GP0–5/15/26–29はマトリクス/左右通信に使用。GP8は候補に留め、動的LED GPIO設定との競合や実機の配線を検証するまで有効化しない。認証用BOOTSELを設定許可に流用しない。通常版は読み取り専用のまま。

## 右側生入力の安定解放証拠（任意v2）

ScanQuietを左右で共用し、右側の走査鮮度・デバウンス前の押下・安定解放時間を確認する。slaveはv1/v2双方のPollに対応し、v2だけに生入力解放証拠を返す。masterは既定v1、KEYCORE_SPLIT_RAW_EVIDENCEの明示CMake指定でのみv2を要求する。v2 masterは新slaveとの組み合わせが必要。Infoのidleは右側生入力証拠、左側入力停止、HID IN完了と認証busyを確認するが、writeAllowedは常にfalse。Flash・物理許可は未接続。右側証拠は過去の観測であり、物理Flash消去中の即時状態を保証しない。GCC/Clang C++14 ASan/UBSanで入力停止・右側証拠統合各2/2 PASS（計4実行）。master/slave実ARM生成は未確認。

## 物理設定許可の状態管理（準備）

ConfigPermissionは既存SettingGateを利用し、接続世代変更・認証busy・GPIO所有喪失・走査間隔5ms超で許可を破棄。再度20ms以上の安定解放→安定押下を要求する。ConfigPinStateはローカル専用GPIOの所有確認済み実測値のみとし、USB要求や左右フレームで生成しない。GP8候補をまだ初期化せず、HID書込みは常に拒否する。GCC/Clang C++14厳格警告+ASan/UBSan各PASS、既存SettingGateを含む依存3ヘッダーのblob照合済み。

GPIO接続時は上流phy_init/led_init後に、回路図・実配線・phy_data.led_gpio_present/led_gpio・現在のGPIO機能・方向・pull状態の検査を行い、競合時はGPIOに触れずUnavailableを返す。上流の認証物理承認（QSPI BOOTSEL）やマトリクス、遠隔キーとは独立させる。認証状態を監視して失効を見落とさないこと。5msは保守的な試作値で、実機応答性の確認が必要。

ConfigGpioはGPIO所有を抽象化し、競合・初期所有不可・初期化失敗・所有喪失時に起動中の再取得を禁止する。模擬Port+実ConfigPermissionを用いたGCC/Clang C++14 ASan/UBSan試験各PASS。実GP8接続は後続。

RP2040用ConfigGpioPortを追加。GP8の機能選択・SIO方向・入力有効・pull状態・LED互換判定を検査する。所有不能時はGPIOを変更しない。実SDKの固定ヘッダーに存在するレジスタ/APIと一致を確認し、模擬レジスタ上でGCC/Clang ASan/UBSan各PASS。ARMへの接続は未実施。

## 実験RAM設定版

KEYCORE_EXTERNAL_RAM_CONFIG=1とKEYCORE_SPLIT_RAW_EVIDENCE=1、予約領域指定を組み合わせた版だけ、GP8専用入力と単一キーRAM設定を有効にする。実際のSET_REPORT受信完了証拠を一度だけ消費し、IRQ停止区間内で物理許可・入力停止・USB保留イベント・認証状態を確認する。通常版は読み取り専用、一括設定/Flash保存は未接続。実ボードmaster.cppとKeyCore USBフックを模擬GPIO/PIO/USBに接続したGCC/Clang C++14 ASan/UBSan試験各PASS。実配線・実機・ARM生成は未確認。専用スイッチの配線を行う前に基板実装とLED設定を確認すること。

## 移管後の検証状況

上記の試験記録は移管元の履歴であり、同一リポジトリ構成への移行後の再試験・ARM再生成は未実施。[0051](../../issue/0051-repository-layout.md) で追跡する。

## 明示承認保存版（未検証）

通常版・従来GP8実験版とは別構成。予約領域と起動時復元、左右v2を必須とし、既存8KiB KCKM領域を使用する。次の生成経路を追加したが、ビルドと動作は未検証であり、実機への書込みを推奨しない。

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_SPLIT_RAW_EVIDENCE=1 \
KEYCORE_EXTERNAL_RAM_CONFIG=1 KEYCORE_EXTERNAL_FLASH_RESTORE=1 \
KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 sh scripts/build-auth.sh integrated
```

左親指行の両端（物理ID18・21）の3秒同時長押しでBasic選択を試みる。初回操作は通常キー入力も発生し得る。その後全キー解放から再度の物理操作で編集セッションを開始する。保存要求後は別の新規操作で30秒以内の追加保存承認を行い、全キーを解放して結果照会を繰り返す。編集セッションは最長5分。GUIの承認状態・残り時間の照会と明示ロックを利用できる。設定HIDからBasic開始や承認生成はできない。FIDO認証承認とは別経路。

Tap Dance RAM併用は `KEYCORE_SS44_TAP_DANCE_PREVIEW=1` の任意構成。Tap Dance割当を含むKCKM保存は拒否する。Secure/保護設定、他の承認ポリシー選択、製品統合保存形式は未接続。通常版の既定権限は変更しない。

### 承認操作と本体通知の選択（未検証）

ボード定義の `board.hpp` と `config_approval_policy.hpp` でBasic開始・編集/保存承認の物理キーを別々に指定する。編集/保存の承認はSingleHold、Chord、ChordHoldから選択可能。保持時間、同時押し判定窓、初回待機・編集・保存期限もビルド時に指定できる。不正なキー集合、成立しないジェスチャー、期限範囲をstatic_assertで拒否する。Basic開始は1秒以上の複数同時長押しとする。既定値は従来どおり。保護設定のManager経由変更は0025と連携するまで公開しない。

`KEYCORE_SS44_CONFIG_NOTICE=rgb|mono|none`（既定rgb）で承認保存版の本体表示を選択する。rgbはシアン（設定）・マゼンタ（保存）・赤（結果不明）、monoは同じWS2812を白色点滅で使用、noneは設定専用通知なし。待機/許可中/保存処理を点滅周期で区別する。既存GP16のLEDドライバーが適合する場合だけ駆動する。FIDO、USB状態、上流の明示点滅を優先し、通知は権限判定から独立させる。追加GPIOや別PIOは使用しない。単色専用GPIOの物理ドライバー、動的な色/周期変更は未接続。GUIはop19から本体の実際の物理操作定義を取得する。

通知設定はRAM上のConfigNoticePolicyを参照する構成へ変更した。通知方式・輝度・状態別色・周期倍率はManagerConfigNotice経由のSecure再認証付き操作で変更する内部サービスを追加済み。ただし実TLS・GUI・永続化は未接続で、現Basic版からは変更できない。既存WS2812の白色点滅は維持し、物理単色LEDドライバーは [0085](../../issue/0085-mono-led-notification.md) の将来拡張とする。

### FIDOローカルキー承認の明示構成

`KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1` を指定すると左側の物理入力をFIDO承認に使用する。通常版はBOOTSELを維持する。初期統合生成スクリプトは従来どおり物理ID20の1秒長押し後の解放・通常入力抑止・RGB通知に固定する。追加構成は `scripts/build-auth.sh integrated` で明示選択する。

| 環境変数（CMakeキャッシュ変数も同名） | 値 | 既定 |
|---|---|---|
| `KEYCORE_SS44_FIDO_PRESENCE_MODE` | `any`, `key`, `hold`, `chord` | `hold` |
| `KEYCORE_SS44_FIDO_PRESENCE_KEYS` | 左物理IDのビット集合（十進数） | `1048576`（ID20） |
| `KEYCORE_SS44_FIDO_PRESENCE_HOLD_MS` | 長押し時間ms。長押し以外は0 | `1000` |
| `KEYCORE_SS44_FIDO_INPUT_POLICY` | `forward`, `suppress`, `conditional` | `suppress` |
| `KEYCORE_SS44_FIDO_NOTICE_STYLE` | `none`, `rgb`, `mono` | `rgb` |

任意キーは集合0、指定キー/長押しは1ビット、同時押しは2ビット以上を指定する。指定キー等は設定承認用の物理ID18/21と重複不可。`conditional` は長押しまたは2キー同時押しに限定する。例（既存の上流取得・ARMビルド環境が必要）:

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1 \
KEYCORE_SS44_FIDO_PRESENCE_MODE=chord KEYCORE_SS44_FIDO_PRESENCE_KEYS=3 \
KEYCORE_SS44_FIDO_PRESENCE_HOLD_MS=0 KEYCORE_SS44_FIDO_INPUT_POLICY=conditional \
KEYCORE_SS44_FIDO_NOTICE_STYLE=rgb sh scripts/build-auth.sh integrated
```

上記は左物理ID0/1の同時押し評価構成。出力ディレクトリの `-local-presence-policy-chord-3-0-conditional-rgb` によって既定方針と区別する。未知の方式、範囲外の値、承認キー競合は拒否し、BOOTSELや自動承認に移行しない。GP8実験版とROSC評価版とは併用しない。

### 成立時抑止とFIDO物理承認通知

設定許可操作は独立し、認証待ちでは保留設定を失効させる。抑止構成は承認開始時の事前押下を拒否する。成立時抑止は空き状態で開始し、候補キーだけを保留する。成立前の短押しや他入力では承認要求を拒否して通常入力に戻す。切断や走査失効時は保留入力を破棄する。

通知は待機が黄、物理承認成立が緑、取消が青、期限切れ/失敗が赤。結果は最大1.5秒。緑はFIDO認証全体の成功を保証しない。Monoは同じWS2812の白色であり、単色LEDハードウェアの追加を意味しない。Noneでも上流の既存承認待ち通知は維持する。上流の明示点滅、USB状態、認証処理中表示を優先する。

2026-12-08: 実Masterの模擬GPIO/USB試験で既定、任意キー抑止、指定キー許可、長押し成立時抑止、同時押し成立時抑止の5構成が合格。個々の追加方針のARM生成、実機動作は未検証。保護Storeを用いるManager変更・起動時復元はホスト結合試験済みだが、独立アンカー・実TLS・製品ポートは未接続。履歴予約範囲を越える動的変更には別途履歴移行が必要。通常製品からの自動承認切替は提供しない。

### 48KiB履歴・Tap Dance一体保存（明示構成、未検証）

既存の8KiB承認保存構成を維持する。48KiB版は承認保存・Tap Dance・split v2・RAM設定・起動復元をすべて必要とする。RP2040-Zero専用。リポジトリルートで、既存の上流取得・環境準備後に次のように生成する。

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero \\
KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_EXTERNAL_FLASH_RESTORE=1 \\
KEYCORE_SPLIT_RAW_EVIDENCE=1 KEYCORE_EXTERNAL_RAM_CONFIG=1 \\
KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 KEYCORE_SS44_TAP_DANCE_PREVIEW=1 \\
KEYCORE_SS44_HISTORY48_PREVIEW=1 ./scripts/build-auth.sh integrated
```

新20KiBバンク2個＋旧8KiB読取り専用。旧KCKMの起動復元は読取りのみで、追加承認付き明示保存時にKCHIへ移行する。新形式の破損を検出した場合は旧形式へ暗黙に戻さず、保存不可にする。現用プロファイルの変更前画像を履歴化し、履歴満杯時は保存を拒否する。既定履歴3件・プロファイル3件、合計上限10。オンラインGUIはop20・KCTD読取で保存内容と状態を表示し、同じ保存受付番号の連続照会を明示開始できる。照会停止は取消ではなく、通信異常/結果不明では新規予約を自動再送しない。個別履歴管理・プロファイル操作は未接続。

時間制限型のローカル承認キー/期限はManagerConfigApprovalの内部RAMサービスから更新可能な構造にした。更新時は既存承認を失効する。現行のBasic専用版からは変更できない。Secure通信・保護ストア・他許可方式は未接続。最新構成のビルド/動作/時間/RAM評価前に実アカウントへ使用しない。

### 入力源・許可方式の選択と履歴編集（明示構成、未検証）

承認保存版の上記生成コマンドに `KEYCORE_SS44_CONFIG_APPROVAL_SOURCE=matrix|gpio|bootsel` と `KEYCORE_SS44_CONFIG_APPROVAL_STYLE=timed|held|operation` を追加できる（値は一つ選択）。既定matrix/timed。Basic開始は従来の左側キー操作のまま。専用入力源は通常キーや遠隔イベントと分離する。GP8は実際の配線・GPIO所有・LED競合を要確認。BOOTSELは `KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1` 必須、固定上流button_taskのコア間ロックアウト付き読取りを使い、この構成に限り上流の従来buttonコールバックを停止する。通常のFIDO BOOTSEL版とは併用しない。

heldはGP8限定。RAM適用時は実ピン押下、保存は一旦解放して新規承認後に保持を継続する。通常キーは全解放が必要。operationは初回の物理セッションに加えて、単一キー/KCKM/KCTD候補を固定した後、操作ごとに新規物理承認と単回適用を要求する。Flash保存は別の追加承認を維持する。

48KiB版のオンラインGUIでは確定履歴一覧、名前変更、保護、プロファイル複製・切替、復元、削除、容量変更を操作できる。削除対象は明示選択、未採用RAM変更がある場合は拒否する。Tap Dance編集はJSON候補を検査・比較表示してからRAM適用し全件読戻す。Flash保存は別操作。詳しい通信形式は[設定プロトコル](../../docs/configuration.md)。これらはBasic明示版の実装であり、Secure実通信・保護ストア・全製品統合の代わりではない。今回の変更は未試験/未ARM生成。

### FIDOローカル承認の保護設定（内部RAMサービス）

`KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1` かつ承認保存明示版では `FidoPresenceSettings` と `ManagerFidoPresence` により、ローカル物理キー・承認方式・通常入力の処理・通知の変更候補をSecureの対象別再認証へ拘束する。設定用の現行キー割当との重複を予約時と適用時に検査する。旧捕捉・設定許可・管理世代は変更時に失効する。自動承認やBOOTSELへの切替はこのサービスの対象外。Basic/旧HIDからは変更できない。現段階ではSecure実通信および保護設定の永続化は未接続で、今回の実装のビルド・動作検証は未実施。

## 本体配信Web Manager・NCM評価版（2026-12-06）

SS44の通常キー入力、FIDOローカル承認、KCHIの読取り・編集・RAM適用・明示Flash保存をUSB NCM経由のBasic Managerに接続する。旧設定HIDと上流RESTはこの構成では無効。Secure、機密台帳、認証情報管理、暗号化保存庫、個別履歴編集・復元のWeb UIは未接続。通常ビルドの既定は変更しない。実機未検証であり、実アカウントや保存データがあるデバイスに書き込まない。

固定上流・Pico SDK・picotool・ARMツールチェーンの準備後、リポジトリルートで実行する。

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_EXTERNAL_FLASH_RESTORE=1 \
KEYCORE_SPLIT_RAW_EVIDENCE=1 KEYCORE_EXTERNAL_RAM_CONFIG=1 \
KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 KEYCORE_SS44_TAP_DANCE_PREVIEW=1 \
KEYCORE_SS44_HISTORY48_PREVIEW=1 KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1 \
KEYCORE_SS44_CONFIG_APPROVAL_STYLE=operation KEYCORE_SS44_MANAGER_NCM_PREVIEW=1 sh scripts/build-auth.sh integrated

out=build/external-waveshare_rp2040_zero-integrated-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm
python3 scripts/reserve-keymap-flash.py verify-history48-update "$out/pico_fido.uf2" "$out/history48-manifest.json"
```

評価専用の左masterと対応する左右v2 slaveを使用する。48KiB予約領域の検査に成功しても、異なる既存領域配置との互換性や認証データの保持を保証しない。TRRSは電源切断時にのみ挿抜する。

1. USB接続後、NCMアダプターが接続されることを確認する。デバイスは192.168.7.1/30、DHCPでホストに192.168.7.2を配布する。デフォルトゲートウェイ・DNSは配布しない。同一アドレスのネットワークと競合する場合は評価を中止する。
2. 左親指行の両端（物理ID18・21）を150ms以内に同時押下し、3秒保持して解放する。RestrictedからBasicへ移行する。入場時は通常キー入力が発生し得るため、入力しても問題ない画面で行う。
3. ブラウザーで http://192.168.7.1/ を開き、設定を読んでからキーマップやTap Dance候補を編集する。このページは平文HTTPの非機密設定専用であり、パスワード等を入力しない。
4. RAM適用を予約した後、30秒以内に別の新規同時長押し・全キー解放を行い、画面から確定する。読戻し結果を確認する。
5. 永続化する場合はFlash保存を別途予約し、新規物理承認・全キー解放・確定を行う。保存の完了を結果照会で確認する。結果不明時に新しい保存要求を自動再送しない。
6. 電源再投入後、同じ設定が読めることを検証する。5分でBasicが失効する。入場操作の再実施、USB接続失効、FIDO認証待ちによっても保留設定を失効させる。
7. FIDO物理承認は左物理ID20の1秒長押し後の解放で行う。設定用の同時長押しとは別操作であり、FIDO要求待ちにのみ承認する。

最初のNCM ARM生成は [run 47628866904](https://github.com/hatolife/keycore/actions/runs/47628866904) で成功。予約領域検査PASS。静的RAM使用量247444/270336Bのため実行時余裕が小さく、d10dc2dで旧HID設定トランザクションをこの構成から除外した。実USB列挙、ブラウザー実通信、物理承認、実Flash保存・復元、FIDOとの競合時の挙動、実行時RAM最大使用量は実機での検証が必要。Secureの巻戻し耐性アンカーや個体鍵を通常Flashで代用しない。

RAM削減後の再生成も成功（[NCM版](https://github.com/hatolife/keycore/actions/runs/47629521384)、[従来48KiB版](https://github.com/hatolife/keycore/actions/runs/47629521329)）。NCM版Flash 662784/999424B、静的RAM236972/270336B、未割当33364B。両版の取得ZIP SHA256と48KiB予約領域境界をローカルで再検査済み。実機検証は未実施。

## 左右共通UF2（0088、初期実装）

従来Vial-QMKのMASTER_LEFTと同様に、USBを物理左側のみに接続する。TRRS給電は両側に届くので電源の有無で判定せず、起動時のUSBバスリセットと異なるSOFフレームを観測する。2秒以内にホスト通信を検出した側のみ認証・Flash・USB・Masterを初期化し、他方は既存Slave走査ループに入る。試験用USBプルアップは解除し、Masterは100msの切断を挟んで通常TinyUSBで再列挙する。稼働中の役割変更なし。USBを右へ接続したり左右両方へ接続したりしない。役割は永続保存しない。起動時にホストが応答しない場合は電源を切ってやり直す。

```
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero KEYCORE_SS44_UNIFIED=1 sh scripts/build-auth.sh integrated
```

出力は `build/external-waveshare_rp2040_zero-integrated-unified/pico_fido.uf2`。左右に同じファイルを使用する。NCM/編集等の既存構成にもKEYCORE_SS44_UNIFIEDを明示追加できる。固定master/slaveの生成を比較・復旧用に残す。現段階ではARM・実USB未検証。TRRSは必ず電源切断状態で接続する。

## 初期実装統合版の生成

固定上流・ARMツール・picotool/pioasmが準備済みの環境で `sh scripts/build-ss44-initial.sh` を実行する。左右共通UF2、FIDOローカル承認、左右v2、Basic Webキーマップ/Tap Dance編集・KCHI移行を一つの構成にまとめる。既存の48KiB予約・明示保存機能はそのまま使用するが、永続化の追加検証は初期実装後。実機試験は別途行う。

2026-12-06: 初期統合版ARM生成 [run 47640856096](https://github.com/hatolife/KeyCore/actions/runs/47640856096) 成功。生成専用ブランチコミット `996e98e0c8bcecdce3ca49c3a28533dc12ac9f11`（mainの実装コミット `f5964de7137a6aad12a6e007d915af55b536580a`）。[artifact 15984265904](https://github.com/hatolife/KeyCore/actions/runs/47640856096/artifacts/15984265904)。取得ZIP SHA256 `ab5d822ff41cd6f5a5f20dc5d2cd31aee7374b4a672bf4203950accecbcbe734`、UF2 SHA256 `c9a7e3cdc4d86e552256d4ac820b00abe4be63a7201b59a7ccc9ad8629a317a7`。両者照合、48KiB予約領域検査2619ブロックPASS。Flash 670464/999424B、静的RAM 236996/270336B（未配置33340B）。実行時RAM余裕・実機USB検出・入力・認証・管理操作は未測定・未試験。

## Milestone 4 履歴管理

Basicモードで設定編集ページの「履歴・プロファイル」から専用ページへ移る。未保存編集・操作予約がある場合は先に解消する。画面を切り替える際は既存セッションを終了して新規CSRFトークンを取得する。確定設定の一覧を読込み、対象・操作・必要な名称/削除対象を指定し、表示された内容と容量を確認する。「操作を予約」の後、既存の設定物理承認を行い「物理承認後に確定」を押す。「結果確認」で完了を確認し、一覧を再読込みする。通信失敗時は確定を再送せず結果確認する。履歴からの復元はFlash確定操作であり、RAMだけの試験復元とは異なる。画面切替に失敗した場合はManagerへ再入場する。実機・実ブラウザ通信は未試験。

## 2026-12-06 静的Flash分割送信

68c9ed0: SS44 Basic Managerの静的本文をFlashから借用し、ヘッダーとCSRFをRAMに構築して順次送信する。静的本文上限は256KiB（暫定、Flash予算・通信期限は別制約）。応答RAM枠16896→5120B。動的APIは従来の16KiB論理上限と実バッファ上限を維持し、SS44の実効本文容量は4608B。既存Pico/TLS連続応答、CSRF/CSP・送信直前許可・ACK/配送完了・失効時消去を維持。個別CSS/JS配信は未追加。模擬TCPで32768Bの静的送信と途中失効・ACK待ちを確認。ARM生成 [47645277845](https://github.com/hatolife/KeyCore/actions/runs/47645277845) 成功（実装68c9ed0、生成e6891e6）。比較対象の履歴管理ARM [47644260569](https://github.com/hatolife/KeyCore/actions/runs/47644260569) も成功。両ZIP SHA256、内側UF2 SHA256、48KiB予約境界を照合。Flash payload 700928→701952B、静的RAM 237020→225252B（11768B削減）、未配置領域45084B。実行時ピークと実USB/ブラウザは未測定。

### 履歴のRAM試験適用（2026-12-07）

履歴専用画面で対象を選び「RAM試験候補を取得」。差分確認後「RAM操作を予約」、新規物理承認後にRAM適用する。戻す場合は「元の設定への復帰を選択」から同じ手順で戻す。結果不明時は確定を再送せずRAM状態を確認する。試験中の確定履歴操作は禁止。試験設定を維持する場合は専用ボタンで編集画面に戻り、必要なら別途明示保存する。画面を離れると元のRAM画像は失われる。実機未試験。

### NKRO評価版

`KEYCORE_SS44_NKRO_PREVIEW=1 sh scripts/build-ss44-initial.sh` で既定の6KRO版とは別に生成する。出力は `build/external-waveshare_rp2040_zero-integrated-unified-nkro-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm/pico_fido.uf2`。左右同一UF2。ARM/実USB合格前は試験専用。通常版の選択条件や書込み領域は変更しない。

2026-12-07 NKRO評価版の固定依存ARM生成・UF2予約境界照合成功（run 47729806405）。既定6KRO維持。実USB/OS/BIOS等の受入は未試験。Combo/Macro/One Shot/Key Overrideの追加状況は次節を参照する。

### Combo/Macro/NKRO統合評価版

`KEYCORE_SS44_NKRO_PREVIEW=1 KEYCORE_SS44_COMBO_MACRO_PREVIEW=1 sh scripts/build-ss44-initial.sh` で独立評価版を生成する。物理キーID1と22の30ms以内の組合せ（Layer 0）でF13、ID23でF14を20ms押下するマクロを試す。通常版の割当と書込み境界は変更しない。設定画像には評価割当を保存しない。実機未試験。

Combo/Macro/NKRO評価ARM生成 [47774861994](https://github.com/hatolife/KeyCore/actions/runs/47774861994) 成功。生成専用commit abb314686801345ed8e367f46d875c9520a20471（main ca3a41a相当）、artifact 16039927476、ZIP SHA256 9b9f058d7305b75a888108658fe3a42b8e71001227e57db682303dca6aee78b2、UF2 SHA256 413188ded7da071354d5af6740cab908f988c9103a895c4408f54de8ca7f5599、48KiB予約境界2810ブロックPASS。Flash 719360/999424B、静的RAM 227348/270336B（未配置42988B）。One Shot/Override統合後の生成ではない。実機・遅延・実行時RAMピーク未確認。

One Shot/Key Overrideは1c8e0a8で選択式SS44ホスト入力経路まで接続。物理承認と論理出力を分離し、全5モジュール併用をホスト試験済み。起動割当/ARM有効化、動的設定/永続化、Vial移行は未接続。

### One Shot/Key Override評価版

`KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1 sh scripts/build-ss44-initial.sh` で独立した評価版を生成できる構成を追加。右物理ID30をOne Shot Shift（1000ms）、基本レイヤーでShift+HをF15に置換する固定評価割当とする。ID29のHで確認できる。ID30はこの評価版で通常入力に使わない。Combo/Macro/NKROと併用可能。保存画像・既定構成・物理承認は変更しない。今回のコードはホスト/ARM未検証、実機書込み前に生成・回帰試験が必要。

## 2026-12-07 全5入力拡張の評価ビルド

5046394: One Shot/Key Overrideの明示選択CMake・起動割当・生成スクリプトを追加。右ID30はOne Shot Shift（1000ms）、基本レイヤーのShift+H（ID29）をF15へ置換する。評価割当のみで通常版・保存画像・物理承認経路は変更しない。f1dd0ac: USB世代失効/FIDO承認開始でOne Shot予約を破棄し、押下中の重複イベントで再予約しない試験を追加。

固定ソース07436b6のZIP SHA256と内側チェックサム、9変更blob/モードを照合。Clang C++14厳格警告・ASan/UBSan SS44 CTest 34/34成功。追加修正後は変更2blob一致、Clang対象2/2・GCC対象4/4合格。シェル構文検査合格。実機未確認。

全5機能評価版の固定依存ARM生成 [47778463071](https://github.com/hatolife/keycore/actions/runs/47778463071) 成功。生成専用commit 07436b66ed50418fafcd3789e10bc9e06a357f07（main 5046394相当）、artifact 16041782452。ZIP SHA256 6e9e826c21ad504d90afd8d9e906aba3d6843c05f077a6f2b93371ef6b835da1、UF2 SHA256 81e55fb97875e0bbcfb26830250802c021b23c5f76620fd6e8a9b66922c5ba88 を照合。48KiB予約境界2831ブロックPASS。Flash payload 724736/999424B、静的RAM 228428/270336B（未配置41908B）。実行時ピーク、実USB・入力遅延、物理承認との同時動作は未評価。世代失効修正後の再生成 [47779058593](https://github.com/hatolife/keycore/actions/runs/47779058593) は要求済み、記録時点で成否未確定。Manager動的設定・設定画像・Vial移行は未接続。

## 入力拡張設定の基盤（2026-12-07）

世代失効修正版の全5機能評価ARM生成 [47779058593](https://github.com/hatolife/keycore/actions/runs/47779058593) 成功。Flash 724224/999424B、静的RAM 228428/270336B、48KiB予約境界検査PASS。今回のKCIX設定一括RAM反映/読戻し・ブラウザCodec・可変長KCH v2候補はホスト試験済み、製品のHTTP/Flash入口には未接続。詳しい仕様と残りは [0089](../../issue/0089-expansion.md)。

### 入力拡張設定基盤追加後のARM・回帰確認

[47784074364](https://github.com/hatolife/keycore/actions/runs/47784074364) 成功。生成専用commit 092c2ba64816dfd7ac2059f4bdd260fa05f20e09（main 489950a相当）、artifact 16044420225、ZIP SHA256 8cde267e6eb585724562c7d21bb89aef0f9112f0fd1ddecc6ef511db86624022、UF2 SHA256 b3b2881033d8742e24f0dbfd9fce2ad9e79ca3a427eb03f74c25263fb42f5e3b を照合。48KiB予約境界2827ブロックPASS。Flash 723712/999424B、静的RAM 228428/270336B（未配置41908B）。同runの固定ソースartifact 16044141794のZIP SHA256 911008a8cd5b73d7fea07bd54131fe4da9790185bd3ccf70ee98278834656872、内側チェックサムを照合し、12変更実装/試験ファイルがローカル試験ソースとバイト一致することを確認。Clang C++14 ASan/UBSan 共通CTest 112/112、SS44 34/34、モジュール選択8/8、チケット一覧再生成blob一致。KCIX内部適用・KCH v2候補は製品入口から未使用であり、統合後のRAMピーク/Flash保存/実機動作を保証しない。

## 2026-12-07 可変長履歴の保存・復元基盤

- 5c7060a: KCH v1借用ビュー、同一Payload内の明示移行、既存二重バンクへの段階保存、改訂照合、履歴保持。容量超過や履歴満杯で自動削除しない。最新の外側有効画像が意味的に不正な場合は旧画像へ黙って戻さない。
- 623829c: SS44実MasterのKCKM/KCTD/KCIX一括復元・適用・比較。旧形式の拡張なしでは固定評価割当も解除する。稼働中は入力停止と上位承認が必要。
- 75fd842: 履歴編集規則を共通化し、v2の名称/保護/複製/切替/復元/削除/容量変更を実装。実バイト超過拒否、明示削除、KCIX保持を確認。
- a8c70da: 既存HistoryBankFlash・共有Flash排他と接続。実SS44旧保存コードで作成したv1を移行し、KCIXを保存、再起動相当の復元と入力出力を確認。コミット後の排他解除失敗はCommitUncertainとして再起動まで書込みを停止する。
- 22071f9: 全履歴のKCIX長が0の場合だけ明示承認と改訂照合によるv1復帰を許可する。拡張データを削除して戻す操作は提供しない。10枠の往復で改訂以外の旧画像バイト一致、旧SS44保存コードで復帰後の読み書き、v2のまま旧保存コードを使った際の書込み拒否を確認。

検証: GCC/Clang C++14 ASan/UBSan対象試験合格。Clang共通CTest 112/112、SS44 35/35、モジュール選択8/8。既存106中断条件試験も維持。各実装commitの変更blobはローカル試験ソースと一致。ARM回帰生成はartifact-build 97d95eca17321e60d7a15fa3948261e67aa5c645（main 22071f9相当）に要求。

未完了: 現行製品のmaster.cppは旧HistoryApprovalStoreを使用している。新サービスは模擬Flashでの結合試験段階であり、空Flash・旧8KiBのみの導入、製品起動/共有承認Coordinator/Manager接続、保存後のRAM切替、バックアップ/Vial、実行時RAM・実Flash/電断は残る。v2の実機保存や更新を許可したものではない。

## 2026-12-07 初期化・全設定承認とManager接続基盤

- fc202f3: ジャーナルの正常/未確定/異常を区別。空Flashと旧8KiBからの明示初期化、初回保存中断後の再試行、破損/I/O異常時の拒否、旧領域保持を確認。
- e1381cd: SS44可変長履歴の保存制御を追加。RAM設定拘束、確定画像の全読戻し、履歴切替後RAM反映、CommitUncertain時の再起動までの禁止を試験。
- d28deab: KCHI v2承認画像(SS44 3072B)と通常保存予約。KCIXだけの変更でも再承認が必要。旧版への暗黙フォールバックなし。
- 2a16303: 全設定RAMトランザクション。基準画像/接続世代/候補画像の検証、実Masterの入力出力をホストで確認。
- 1ed9fb2: KCHI v2のHTTP準備を基準3072Bと候補3080Bに分割。4096B上限維持。候補全体の受信と検証、同一チャネル/世代/FIDO世代、基準応答配送、期限の検査後だけ物理承認を予約。従来画像の経路は維持。
- d308515: 確定履歴の診断情報、ManagerHistoryWriteとの編集/容量変更接続。確認番号と全確定画像/編集内容/改訂を拘束し、再使用やRAM変更を拒否。別の全履歴バッファは追加しない。

検証: Clang C++14 ASan/UBSan 共通112/112、SS44 35/35、モジュール選択8/8、GCC/Clang対象結合試験PASS。旧8KiB/空Flash/移行/復元は模擬Flash。前回のARM回帰生成 [47791620118](https://github.com/hatolife/keycore/actions/runs/47791620118) は成功。今回の実装はまだ製品master.cppから選択しない。実際のHTTP通信/USB/Flash/電断、RAMピーク、新形式の画面/明示移行操作、履歴画像の読出し、Vial/バックアップは未完了。旧製品ストアの通常動作を変更しない。

## 2026-12-07 SS44可変長履歴評価構成とManager UI

- 4646328/a960aed: 個体ID拘束、確定履歴KCHI v2読出し、SS44 master/NCMに明示評価構成を接続。通常構成は維持する。
- 6f7e1d4/63adcc5/f41c852: KCHI v1/v2編集と分割HTTP、KCIX JSON編集、物理承認付き移行・復帰、実使用容量表示。v1のVial変換画像を読み込む際は現用KCIXを保持する。Vial拡張の直接変換は未実装。
- b0ed12a/1793751: 拡張HTMLの全応答ホスト試験容量を16384Bへ更新し、5120B分割配信を検証。実機の応答作業領域は拡張しない。

検証: Clang C++14 ASan/UBSan 共通112/112・SS44 35/35、モジュール選択8/8、生成UI整合性と新旧Node模擬画面試験PASS。最初の統合ARM生成 [47814878543](https://github.com/hatolife/keycore/actions/runs/47814878543) 成功、Flash 724736/999424B、静的RAM 222892/270336B、予約領域境界2831ブロックPASS。画面・移行追加後のARM生成は要求済み（artifact-build c3ca9d2）。実際のUSB通信・Flash電断・実行時RAMピークは未検証。通常版への既定化、Vial拡張直接変換、バックアップ、機密経路は残る。

評価構成の生成例（実機未検証）:

```sh
KEYCORE_SS44_NKRO_PREVIEW=1 KEYCORE_SS44_COMBO_MACRO_PREVIEW=1 KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1 KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=1 sh scripts/build-ss44-initial.sh
```

## 2026-12-08 スタック予約不足のリスク・隔離評価構成

**従来生成版を実資格情報で使用しない。** 0050のGCC計測でCTAP GetAssertion単体6792Bに対してcore1予約2048Bという不足リスクを発見した。実機での破壊観測は未実施。修正版の評価生成例（通常版とは区別、実機未検証）:

```sh
KEYCORE_RUNTIME_STACK_EVALUATION=1 KEYCORE_STACK_USAGE_REPORT=1 KEYCORE_SS44_NKRO_PREVIEW=1 KEYCORE_SS44_COMBO_MACRO_PREVIEW=1 KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1 KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=1 sh scripts/build-ss44-initial.sh
```

core1 16KiB/core0 8KiBをリンカーで独立予約する評価案。Flash48KiB境界を維持し、ヒープを縮小する。最新生成 [47872436591](https://github.com/hatolife/keycore/actions/runs/47872436591) は要求済み。スタックレポートは関数単体の静的計測で、実行時RAMピークではない。実機の高水位・ヒープ・負荷試験に合格するまで通常版への既定化を行わない。Secure製品条件は変更しない。

追記: 修正版のARM生成は4構成すべて成功し、SHA256・新リンカー境界（core0=8192B/core1=16384B）・SS44のFlash予約境界を照合済み。詳細は[0050](../../issue/0050-runtime-memory.md)。SS44のヒープアドレス範囲24912B。実機評価・製品既定化は未完了。

### 実行時RAM計測版（隔離評価専用）

通常構成と区別するため、既存16/8KiB拡張スタック評価に `KEYCORE_RUNTIME_MEMORY_EVALUATION=1` を追加する。全入力拡張の生成例:

```sh
KEYCORE_RUNTIME_STACK_EVALUATION=1 KEYCORE_RUNTIME_MEMORY_EVALUATION=1 KEYCORE_STACK_USAGE_REPORT=1 KEYCORE_SS44_NKRO_PREVIEW=1 KEYCORE_SS44_COMBO_MACRO_PREVIEW=1 KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1 KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=1 sh scripts/build-ss44-initial.sh
```

[生成物47878452323](https://github.com/hatolife/keycore/actions/runs/47878452323) はUF2/ELF/リンカー境界/関数スタックレポート/_sbrk_r逆アセンブルを含む。デバッガーを接続し両コア停止後、対応ELFのシンボルで `p keycore_runtime_memory` を確認する。生RAMのダンプや秘密を出力しない。stack[0/1] のpeak/capacity/samples/launches/invalid/bottom_touchedとheapのcurrent/peak/capacity/requests/failed/invalidを観測する。MPUが有効なら保護を維持しスタック計測を拒否する。実行時の値は未取得。ヒープ範囲24828Bを実行時空き容量とみなさない。実資格情報を使わない。通常版への既定化は保留。
