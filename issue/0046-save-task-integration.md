# 0046 予約版Picoの保存HIDと外側タスクの接続 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 作業中
進捗: Pico外側タスク・HIDの書込みなし試作とホスト試験完了、ARM生成・実Flash境界残り

- [x] SaveFeatureのPending要求番号を信頼できるボード側へ通知し、応答の実転送完了と対応付ける。
- [x] 認証の物理承認待ち等からも再入するexecute_tasksではなく、core0_loopの外側に保存実行場所を分離する。
- [ ] 保存実行前にUSB世代・設定許可・キーマップ変更・トランザクション・キー状態・USB IN転送・認証の状態を再確認する。
- [x] 模擬ストアでUSB完了前・切断・許可取消・認証競合・再入時に実行されないことを確認する。
- [ ] 実Flash接続時のTOCTOUと共有排他・IRQの境界を別途検証する。物理書込みは未有効化。

固定版main.c (blob 7a910acfda4c69a1533cdca4f3f08657d8b0821f) のcore0_loopはexecute_tasks、hwrng_task、flash_task、button_taskを呼ぶ。button_waitからもexecute_tasksに再入するため、ここに書込みを置かない。USB完了証拠を消費した直後に新しいUSBイベントが来る競合を考慮し、実Flash有効化前に排他取得後の最終判定を検討する。既存SaveFeatureのop9/op10を維持する。模擬ストアでは成功を実機保存成功と表示する製品ファームウェアを生成しない。

## 保存要求と完了証拠の関連付け

SaveFeature::pendingReceipt(session)を追加し、未返却の応答がない現接続の保存予約だけを取得可能にした。SaveHidCompletionでSET/GET、通常poll、外側タスクの完了証拠消費を分離する。保存op9/op10の応答・接続・receiptを照合し、証拠を取得しても物理書込みは行わない。GCC C++14厳格警告、Clang C++14厳格警告+ASan/UBSanで実SaveFeature/DeferredSave/UsbSaveEventsと模擬ストアの統合試験各PASS。未完了・USB送信待ち・切断・物理許可失効・非idle・新SETUP・異IF・キーマップ変更・期限・resetを検証。基礎ヘッダー10ファイルのblob SHAを既取得のGitHub側値と照合。Picoの外側タスク・認証再入・物理Flash排他後の最終確認は残る。

GCC ASan/UBSanの統合試験も追加実行しPASS。0045のARM生成成功は確認済みだが、その生成物には0046のHID連携や保存実行は入っていない。

## 共有排他取得後の再判定

ReservedKeymapStore::saveCheckedを追加。従来saveのAPIと動作は維持。共有mutex・core1停止・配置検査が成功した後、ストアの読取り前に呼出し側の許可を再検査する。拒否時は読取り・消去・プログラムを行わず、旧世代を保持する。解除失敗はStorageErrorを優先。既存reserved_flash.cppの統合試験にケースを追加し、GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan各PASS。試験対象と既存依存のblob SHAを照合。IRQと消去・プログラム間の原子性、実ポート接続は未実施。

## Pico外側タスクの書込みなし試作

KEYCORE_EXPERIMENTAL_USB_COMPLETIONの実験構成だけでKEYCORE_USB_SAVE_PREVIEWを定義し、実HIDコールバックとSaveHidCompletionを接続。上流core0_loopのbutton_task直後から外側タスクを呼ぶ。再入拒否、USB IN完了待ち、認証peer状態、許可・入力・世代の再確認を追加。PreviewStoreは必ずStorageErrorを返し、Flashにはアクセスせず保存成功を報告しない。実ボードコードと模擬GPIO/USB/CフックのGCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan試験各PASS。転送前・通常タスクのみ・peer競合・IN未完了・再入・許可取消・認証busy・新SETUP・バスリセットを確認。上流ステージングの実ARM生成・物理書込みの原子的判定は未実施。
