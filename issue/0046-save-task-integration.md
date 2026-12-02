# 0046 予約版Picoの保存HIDと外側タスクの接続 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 完了
進捗: 明示実験書込み版の実装・ARM生成確認済み、実機は親チケット

- [x] SaveFeatureのPending要求番号を信頼できるボード側へ通知し、応答の実転送完了と対応付ける。
- [x] 認証の物理承認待ち等からも再入するexecute_tasksではなく、core0_loopの外側に保存実行場所を分離する。
- [x] 保存実行前にUSB世代・設定許可・キーマップ変更・トランザクション・キー状態・USB IN転送・認証の状態を再確認する。
- [x] 模擬ストアでUSB完了前・切断・許可取消・認証競合・再入時に実行されないことを確認する。
- [x] 実Flash接続時のTOCTOUと共有排他・IRQの境界を検証し、明示実験構成のARM生成を確認する。実機は親0015の残作業。

固定版main.c (blob 7a910acfda4c69a1533cdca4f3f08657d8b0821f) のcore0_loopはexecute_tasks、hwrng_task、flash_task、button_taskを呼ぶ。button_waitからもexecute_tasksに再入するため、ここに書込みを置かない。USB完了証拠を消費した直後に新しいUSBイベントが来る競合を考慮し、実Flash有効化前に排他取得後の最終判定を検討する。既存SaveFeatureのop9/op10を維持する。模擬ストアでは成功を実機保存成功と表示する製品ファームウェアを生成しない。

## 保存要求と完了証拠の関連付け

SaveFeature::pendingReceipt(session)を追加し、未返却の応答がない現接続の保存予約だけを取得可能にした。SaveHidCompletionでSET/GET、通常poll、外側タスクの完了証拠消費を分離する。保存op9/op10の応答・接続・receiptを照合し、証拠を取得しても物理書込みは行わない。GCC C++14厳格警告、Clang C++14厳格警告+ASan/UBSanで実SaveFeature/DeferredSave/UsbSaveEventsと模擬ストアの統合試験各PASS。未完了・USB送信待ち・切断・物理許可失効・非idle・新SETUP・異IF・キーマップ変更・期限・resetを検証。基礎ヘッダー10ファイルのblob SHAを既取得のGitHub側値と照合。Picoの外側タスク・認証再入・物理Flash排他後の最終確認は残る。

GCC ASan/UBSanの統合試験も追加実行しPASS。0045のARM生成成功は確認済みだが、その生成物には0046のHID連携や保存実行は入っていない。

## 共有排他取得後の再判定

ReservedKeymapStore::saveCheckedを追加。従来saveのAPIと動作は維持。共有mutex・core1停止・配置検査が成功した後、ストアの読取り前に呼出し側の許可を再検査する。拒否時は読取り・消去・プログラムを行わず、旧世代を保持する。解除失敗はStorageErrorを優先。既存reserved_flash.cppの統合試験にケースを追加し、GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各PASS。試験対象と既存依存のblob SHAを照合。IRQと消去・プログラム間の原子性、実ポート接続は未実施。

## Pico外側タスクの書込みなし試作

KEYCORE_EXPERIMENTAL_USB_COMPLETIONの実験構成だけでKEYCORE_USB_SAVE_PREVIEWを定義し、実HIDコールバックとSaveHidCompletionを接続。上流core0_loopのbutton_task直後から外側タスクを呼ぶ。再入拒否、USB IN完了待ち、認証peer状態、許可・入力・世代の再確認を追加。PreviewStoreは必ずStorageErrorを返し、Flashにはアクセスせず保存成功を報告しない。実ボードコードと模擬GPIO/USB/CフックのGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan試験各PASS。転送前・通常タスクのみ・peer競合・IN未完了・再入・許可取消・認証busy・新SETUP・バスリセットを確認。上流ステージングの実ARM生成・物理書込みの原子的判定は未実施。

## 物理操作直前のガード

Cポートにkeycore_flash_arm_writeを追加。共有排他取得中に一度だけ判定関数を登録し、erase/programのIRQ停止直後・SDK呼出し直前に確認する。未登録・拒否は書込み不可、同じ排他区間内の再許可も禁止。leaveで登録破棄。起動復元には登録不可。GCC/Clang C11 -O2 -Wall -Wextra -Werror ASan/UBSanの固定アドレス模擬試験各3実行PASS（通常・START/ENDタイムアウト）。旧領域保持、消去後の失効、再許可拒否、IRQ復帰を確認。実ポートのガードにはまだボード側USB/GPIO/期限の判定を登録していないため、物理保存は有効化していない。IRQ停止中の未処理ハードウェアイベントの確認は残る。

外側タスク書込みなし試作版ARM生成要求: [run 46995184709](https://github.com/hatolife/keycore/actions/runs/46995184709)、artifact-build `fcc86c70a03c6925626f739691c4f6867f04a597`、KeyCore `4b6396bb0aae22632d165a9938bac584b1120e96`。本ガード追加前のソースで生成中を確認。

## 完了証拠の消費後の失効

UsbSaveEventsにboard/tokenで照合する短命な許可を追加。SETUP・接続世代変更・EP0転送・別エンドポイントの通信で失効し、外側タスク終了時に明示破棄する。別エンドポイントの転送完了はキュー投入時に未消費の証拠も破棄する。SOFのみでは失効させない。外側タスクは固定TinyUSBのtud_task_event_readyで未処理イベントを拒否する。GCC/Clang C++14 ASan/UBSanでUsbSaveEvents、C ABI、Pico試作の各3/3実行PASS、Pythonステージング模擬試験4/4 PASS。固定版TinyUSB osal_pico.hのosal_queue_emptyがロックを取得しないことを確認。IRQ停止中にハードウェアへ新しいイベントが到着する場合のrawレジスタ確認と、実ストアのガード登録は残る。

書込みなし試作ARM生成run 46995184709は成功（消費後失効・物理操作ガード追加前）。後続変更のARM生成は別途必要。

## 実書込み経路の実験構成

KEYCORE_USB_SAVE_WRITEを明示定義した場合だけ実ReservedKeymapStore/Rp2040FlashPortに接続する（現時点ではファームウェアの生成指定は未追加）。DeferredSave::validateで期限・予約時設定・接続・物理許可を副作用なく再検査。共有排他取得後にガードを登録し、各物理操作前に同じboard/token、接続世代、設定許可、rawキー、認証busy、HID IN状態、未処理USBキュー、期限、USBコントローラのINTS/SIE_STATUS/BUFF_STATUSを検査。SOF単独は許容。処理開始後の物理消去・programは途中で中止できず、次の操作前の判定で停止する。中途失敗はStorageErrorで報告し、旧世代を消去しない。GCC/Clang C++14 ASan/UBSan実ボードコード＋模擬ポート統合各PASS。初回保存、無変更、排他取得中の新SETUP・期限切れ、消去後のUSB割込み保留と旧設定の復元、再保存成功を確認。書込みなし構成の再試験と通常版構文検査も各PASS。実機・電源断・実USB・認証データ保持は未確認。実験生成の指定とARM検証は残る。

## 実験書込み版のビルド指定

KEYCORE_EXPERIMENTAL_SAVE_WRITE=1を独立指定した場合のみ書込みを有効にする。予約領域、予約ポート、USB完了検出の明示指定がすべて必要。出力先はpico-integrated-reserved-port-usb-write。通常版と書込みなし試作版は従来動作を維持する。sh構文検査と不正オプション拒否4/4 PASS。生成専用workflowを追加し、実機への書込み・artifact配布は行わない。

実験書込み版生成要求: [run 46996671470](https://github.com/hatolife/keycore/actions/runs/46996671470)、artifact-build `646550f072818229c635a0be13ec1da0bf3d9986`、KeyCore `80df1ed470507271017ba139c3ad1697e0406a32`。生成中を確認。書込みなし試作のrun 46995184709は生成成功・全1813 UF2ブロックが許可範囲、Flash span 464128 B、RAM割当セクション 91816 B、SHA256 `6b08a0a5ed75402d0e72e18dd47d21b998bdf9a9bc18b21c7b32529e4294d5ba`。実機未実施。

残る実機固有の制約: 最初の認証前・card_exit後などcore1の共有排他条件が成立しない場合は保存を拒否する。USBハードウェアが物理操作の開始直後に受信したイベントは次の操作前に検出するが、開始済みFlash操作は中断できない。VBUS強制検出構成では物理切断の通知が遅れることがある。実機での電源断、FIDOとの競合、ロックアウトとIRQ遅延、認証データ保持、保存成功時の復元を検証する。通常版に書込みは有効化しない。

## ARM生成結果

[run 46996671470](https://github.com/hatolife/keycore/actions/runs/46996671470) 正常終了を確認。1827 UF2ブロックが許可領域内、Flash span 467712 B、RAM割当セクション 93024 B、SHA256 `7a10157c63700c3ec2eb27bcf2ce31c0557fdab1ec8f8fe7ad840670be1cf8d2`。生成のみで実機・電源断・FIDO相互運用は未確認。既存ホスト試験記録は今回独立に再実行していない。親0015で継続する。
