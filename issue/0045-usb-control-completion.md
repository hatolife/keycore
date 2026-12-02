# 0045 設定HIDのUSB制御転送完了の検出 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 作業中
進捗: 固定版TinyUSBの完了経路調査済み、安全なEP0完了通知の実装・試験残り

- [x] 固定版TinyUSBのGET_REPORT/SET_REPORTとEP0完了経路を調査する。
- [ ] 成功した設定HIDのGET_REPORT Feature応答のデータ長・ステータス段階・接続世代・要求の一致を検証する共通処理を実装する。
- [ ] 新SETUP、短い転送、転送失敗、バスリセット・切断・サスペンド等で古い実行許可を無効化する。
- [ ] 模擬USBイベントで正常・中断・重複・異なるHID・世代交代を検証する。
- [ ] 固定版ソースへの限定的な接続を検討し、通常版・FIDOの制御転送に影響させない。

## 固定版調査

TinyUSB gitlink 86ad6e56c1700e85f1c5678607a762cfe3aa2f47 を取得して確認。

- [hid_device.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/class/hid/hid_device.c#L292-L334): GET_REPORTはCONTROL_STAGE_SETUPでアプリから応答を取得する。SET_REPORTはCONTROL_STAGE_ACKでアプリに渡す。tud_hid_report_complete_cbは割込みIN用であり、制御転送のGET_REPORT完了には使えない。
- [usbd_control.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/device/usbd_control.c#L149-L168): usbd_control_xfer_cbはresultを使用せず、方向と長さからステータス完了を判定しACKを通知する。このACK単独では転送成功の根拠にしない。
- [usbd.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/device/usbd.c#L612-L659): 新SETUPとEP0転送イベントが処理され、転送結果はusbd_control_xfer_cbへ渡される。処理前の新SETUPも考慮する。

SaveFeature::getが応答をバッファへコピーした時点では実行許可を出さない。成功した対象制御転送の終了だけを証拠とし、認証・入力停止・物理許可・接続世代を外側タスクで再確認する。証拠が不足する場合は実行しない。新たなFlash書込み接続はこのチケットの対象外とし、通常版は従来動作を維持する。

上流のTinyUSBソースは直接変更・転載しない。固定版に対するステージング方法とテストを先に確立する。
