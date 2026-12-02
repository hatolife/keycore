# 0045 設定HIDのUSB制御転送完了の検出 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 完了
進捗: USB完了検出・ホスト試験・予約版ARM生成完了

- [x] 固定版TinyUSBのGET_REPORT/SET_REPORTとEP0完了経路を調査する。
- [x] 成功した設定HIDのGET_REPORT Feature応答のデータ長・ステータス段階・接続世代・要求の一致を検証する共通処理を実装する。
- [x] 新SETUP、短い転送、転送失敗、バスリセット・切断・サスペンド等で古い実行許可を無効化する。
- [x] 模擬USBイベントで正常・中断・重複・異なるHID・世代交代を検証する。
- [x] 固定版ソースへの限定的な接続を検討し、通常版・FIDOの制御転送に影響させない。

## 固定版調査

TinyUSB gitlink 86ad6e56c1700e85f1c5678607a762cfe3aa2f47 を取得して確認。

- [hid_device.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/class/hid/hid_device.c#L292-L334): GET_REPORTはCONTROL_STAGE_SETUPでアプリから応答を取得する。SET_REPORTはCONTROL_STAGE_ACKでアプリに渡す。tud_hid_report_complete_cbは割込みIN用であり、制御転送のGET_REPORT完了には使えない。
- [usbd_control.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/device/usbd_control.c#L149-L168): usbd_control_xfer_cbはresultを使用せず、方向と長さからステータス完了を判定しACKを通知する。このACK単独では転送成功の根拠にしない。
- [usbd.c](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/src/device/usbd.c#L612-L659): 新SETUPとEP0転送イベントが処理され、転送結果はusbd_control_xfer_cbへ渡される。処理前の新SETUPも考慮する。

SaveFeature::getが応答をバッファへコピーした時点では実行許可を出さない。成功した対象制御転送の終了だけを証拠とし、認証・入力停止・物理許可・接続世代を外側タスクで再確認する。証拠が不足する場合は実行しない。新たなFlash書込み接続はこのチケットの対象外とし、通常版は従来動作を維持する。

上流のTinyUSBソースは直接変更・転載しない。固定版に対するステージング方法とテストを先に確立する。

## 共通処理の実装

UsbSaveCompletionを追加。EP0 64バイト構成に限定し、設定IF・Feature GET_REPORT・16バイト・保存予約/照会のPending応答・board/token・処理SETUPと最新SETUPの一致を確認する。IN 16バイトとOUT ZLPの成功を順番に観測し、同じ世代・SETUP・board/tokenで一度だけ許可を消費する。新SETUP/世代変更は呼出し側のepochで検出する。GCC C++14 -Wall -Wextra -Werror、Clang同条件+ASan/UBSanの単独試験各PASS。CTest登録済み。固定版TinyUSBのイベントとの対応付け・実際のUSB/Flashへの接続・全体回帰は未実施。

main 93495d2afcbf21df0a01e81a4e61f5c220479cca のUsbSaveCompletionとtests/usb_save_completion.cppのblob SHAを照合し、GCC/Clang双方でC++14 -Wall -Wextra -Werror ASan/UBSanの実コード試験を追加確認、各1/1 PASS。既存の保存op9/op10を維持し、ホスト確認用の新しいopは追加しない。固定TinyUSBの実イベント関連付けと外側タスク接続は残る。

## キュー投入時の世代付与

UsbSaveEventsを追加。SETUP/切断等がキューに投入される時点で世代を更新し、イベントにその時点の世代を保持する。SETUP処理前に新SETUPが届いた場合、旧応答を追跡しない。遅れて取り出された旧EP0完了通知も新しい要求に関連付けない。全操作を同じ短い割込み排他に置くことがボード側の責務。GCC C++14厳格警告、Clang同条件ASan/UBSan各PASS。固定TinyUSBのキューへの接続は未実施。

## TinyUSB接続用のステージング

固定TinyUSBのdcd.h・usbd.c・usbd_control.c・RP2040 DCDの4 blob SHAを検査し、別ディレクトリに複製するステージングスクリプトを追加。キュー投入前のスタンプ、SETUP処理、実EP0転送結果通知を追加する。既存TinyUSBソースや制御転送の判断は変更しない。固定版実ソースの挿入アンカーが各1箇所であることをGitHub連携取得で確認。C ABIフックは短い割込み禁止区間だけを使用し、Flashには触れない。GCC/Clang C++14厳格警告（Clang ASan/UBSan）各PASS、C11ヘッダー構文PASS、Python模擬ステージング4/4 PASS。元作業ツリー保持・改変拒否・既存出力拒否を確認。実TinyUSB一式でのARMビルドと実HID応答接続は未実施。

## 予約版ARM生成構成

KEYCORE_EXPERIMENTAL_USB_COMPLETION=1を予約版Picoポートに限定し、TinyUSBのHEAD・追跡ファイル・対象blobを検査してから複製を使用する。CMakeでステージングの有無を検査しC ABIフックをリンクする。出力先はpico-integrated-reserved-port-usb。通常版にはこの変更を適用しない。ローカルでsh構文検査と不正オプション拒否3/3 PASS。ARM生成専用workflowを追加したが、実HID応答との接続と物理Flash書込みは未実施。

ARM生成要求: [run 46993437797](https://github.com/hatolife/keycore/actions/runs/46993437797)、artifact-build `44ab661a71a0042e74d2702edc8db6fe1a800a52`、KeyCore `c3f0ef2e2964b5333b4fc1ae38fcc15894fb6ca7`。生成中を確認。Actionsは生成のみ。外側タスクと実HID応答接続を [0046](0046-save-task-integration.md) で追跡する。


[run 46993437797](https://github.com/hatolife/keycore/actions/runs/46993437797) の生成成功とログを確認。予約版UF2の全1791ブロックがファームウェア領域内。Flash span 458496 B、RAM割当セクション 91680 B（実行時最大値ではない）。前回の読取り専用版から+512 B/+320 B。SHA256 `b7a3889daf4bfef4cb8d6fb9b90c68256d5bf9446e27256d2bd420e8ab7b1002`。生成のみで実機・FIDO通信回帰・物理書込みは未確認。実HID応答と外側タスクへの接続は0046で継続する。

GCC ASan/UBSanをUSB完了・イベント世代管理・C ABIに対して追加実行し各PASS。Clang ASan/UBSanも各PASS。ステージング模擬試験4/4再確認。
