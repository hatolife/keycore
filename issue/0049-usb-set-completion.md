# 0049 設定HID SET_REPORTの実転送完了検査 (D)

親: [0048 SS44設定HIDの接続世代管理と永続化準備](0048-ss44-configuration-session.md)
状態: 作業中
進捗: 固定版TinyUSBのSET_REPORT実転送完了証拠を実装予定

- [ ] 固定版TinyUSBのSET_REPORTに対し、正しいSETUP・OUT 16byte・IN status 0byteの成功を同じ接続世代で確認する。
- [ ] 新SETUP・切断・失敗・短い受信・別IF・重複で証拠を失効させる。
- [ ] 既存のGET_REPORT保存完了証拠と併存させ、ホスト試験を行う。
- [ ] SS44の明示RAM設定実験版に接続する。通常版は読み取り専用、Flash書込みは対象外。

固定版TinyUSB usbd_control.c (c9700fd9dbd379d43e8a7b3e870aa9338d6b7932) は転送resultを無視し、hid_device.c (eedcba984c6d9c75e7db36b2140ae2b96173aca2) はACKで要求長からSET_REPORTコールバックを生成する。したがってコールバックのサイズだけでは正しい受信を証明できない。既存のキュー採番・転送結果フックを使用し、設定専用IFにのみ適用する。既存Picoの挙動は別途追跡する。
