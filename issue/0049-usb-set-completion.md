# 0049 設定HID SET_REPORTの実転送完了検査 (D)

親: [0048 SS44設定HIDの接続世代管理と永続化準備](0048-ss44-configuration-session.md)
状態: 作業中
進捗: SET_REPORT完了証拠とGET共存をホスト検証済み、外部RAM版接続残り

- [x] 固定版TinyUSBのSET_REPORTに対し、正しいSETUP・OUT 16byte・IN status 0byteの成功を同じ接続世代で確認する。
- [x] 新SETUP・切断・失敗・短い受信・別IF・重複で証拠を失効させる。
- [x] 既存のGET_REPORT保存完了証拠と併存させ、ホスト試験を行う。
- [ ] SS44の明示RAM設定実験版に接続する。通常版は読み取り専用、Flash書込みは対象外。

固定版TinyUSB usbd_control.c (c9700fd9dbd379d43e8a7b3e870aa9338d6b7932) は転送resultを無視し、hid_device.c (eedcba984c6d9c75e7db36b2140ae2b96173aca2) はACKで要求長からSET_REPORTコールバックを生成する。したがってコールバックのサイズだけでは正しい受信を証明できない。既存のキュー採番・転送結果フックを使用し、設定専用IFにのみ適用する。既存Picoの挙動は別途追跡する。

UsbSetCompletionを追加し、既存UsbSaveEventsの同じ世代/SETUP採番を共有する。0x21/9/0x0300/16、設定IF、OUT成功16/IN成功0、単回消費を照合し、失敗消費も失効する。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで新規試験各PASS。既存GET成功証拠との共存を同試験内で確認。変更3ファイルと既存UsbSaveCompletionヘッダーのblob SHA一致確認。C ABIを追加したが実ボード接続・ARM生成は未確認。
