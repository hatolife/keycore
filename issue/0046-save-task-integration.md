# 0046 予約版Picoの保存HIDと外側タスクの接続 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 作業中
進捗: 実USB接続の前に外側タスクと保存要求の連携・模擬ストア試験を実装予定

- [ ] SaveFeatureのPending要求番号を信頼できるボード側へ通知し、応答の実転送完了と対応付ける。
- [ ] 認証の物理承認待ち等からも再入するexecute_tasksではなく、core0_loopの外側に保存実行場所を分離する。
- [ ] 保存実行前にUSB世代・設定許可・キーマップ変更・トランザクション・キー状態・USB IN転送・認証の状態を再確認する。
- [ ] 模擬ストアでUSB完了前・切断・許可取消・認証競合・再入時に実行されないことを確認する。
- [ ] 実Flash接続時のTOCTOUと共有排他・IRQの境界を別途検証する。物理書込みは未有効化。

固定版main.c (blob 7a910acfda4c69a1533cdca4f3f08657d8b0821f) のcore0_loopはexecute_tasks、hwrng_task、flash_task、button_taskを呼ぶ。button_waitからもexecute_tasksに再入するため、ここに書込みを置かない。USB完了証拠を消費した直後に新しいUSBイベントが来る競合を考慮し、実Flash有効化前に排他取得後の最終判定を検討する。既存SaveFeatureのop9/op10を維持する。模擬ストアでは成功を実機保存成功と表示する製品ファームウェアを生成しない。
