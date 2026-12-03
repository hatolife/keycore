# 0049 設定HID SET_REPORTの実転送完了検査 (D)

親: [0048 SS44設定HIDの接続世代管理と永続化準備](0048-ss44-configuration-session.md)
状態: 完了
進捗: ホスト検証・修正版ARM生成成功、実機は0069

- [x] 固定版TinyUSBのSET_REPORTに対し、正しいSETUP・OUT 16byte・IN status 0byteの成功を同じ接続世代で確認する。
- [x] 新SETUP・切断・失敗・短い受信・別IF・重複で証拠を失効させる。
- [x] 既存のGET_REPORT保存完了証拠と併存させ、ホスト試験を行う。
- [x] SS44の明示RAM設定実験版に接続する。通常版は読み取り専用、Flash書込みは対象外。

固定版TinyUSB usbd_control.c (c9700fd9dbd379d43e8a7b3e870aa9338d6b7932) は転送resultを無視し、hid_device.c (eedcba984c6d9c75e7db36b2140ae2b96173aca2) はACKで要求長からSET_REPORTコールバックを生成する。したがってコールバックのサイズだけでは正しい受信を証明できない。既存のキュー採番・転送結果フックを使用し、設定専用IFにのみ適用する。既存Picoの挙動は別途追跡する。

UsbSetCompletionを追加し、既存UsbSaveEventsの同じ世代/SETUP採番を共有する。0x21/9/0x0300/16、設定IF、OUT成功16/IN成功0、単回消費を照合し、失敗消費も失効する。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで新規試験各PASS。既存GET成功証拠との共存を同試験内で確認。変更3ファイルと既存UsbSaveCompletionヘッダーのblob SHA一致確認。C ABIを追加したが実ボード接続・ARM生成は未確認。

SS44 5e58291でSET完了証拠を消費してから、IRQ停止区間内で物理許可・認証状態・左右入力停止・USB保留状態を検査して単一キーRAM変更を許可する明示実験版を接続。実master.cpp、実usb_save_hooks.cpp、模擬GPIO/PIO/USBのGCC/Clang C++14 ASan/UBSan各PASS。短い受信・証拠なし・認証承認中・新SETUP保留・USBキュー保留・右側証拠なし・世代変更・LED競合による拒否と正常変更を確認。既存Picoの設定SETコールバックはまだ変更していない。実機・実USB未確認。専用ビルド指定と生成workflowを追加した。

ARM生成 [run 47003966036](https://github.com/hatolife/keycore/actions/runs/47003966036) は固定LEDソースに追加したC関数の事前プロトタイプ不足 (-Werror=missing-prototypes) で失敗。定義直前に宣言を追加し、Pythonステージング試験4/4 PASS。再生成が必要。
既存UsbSaveCompletion/Events/C ABIの3試験をGCC/Clang C++14 ASan/UBSanで各3/3 PASS。通常・v2読み取り専用masterの構文検査も各PASS。全49チケットのメタデータを取得し一覧生成スクリプトで再生成・--check成功、変更前一覧とblob SHA一致を確認。全体回帰は未実施。

修正版再生成 [run 47004607991](https://github.com/hatolife/keycore/actions/runs/47004607991)、artifact-build `73b30fc9b34eb588171c84f9dff681d42b7d2ebb`、KeyCore `2563d087517454f0db7dd4d08d1366cd76b754a6`、SS44 `5e5829116b78734698ccb1a41c78143eaec07e7c`。確認時点で生成中、実機は未実施。

## 生成結果・実機検証分離（2026-12-03）

[run 47004607991](https://github.com/hatolife/keycore/actions/runs/47004607991) のbuildジョブとSS44 guarded RAM configuration master UF2生成ステップの成功を確認した。明示RAM版の実装・ホスト試験・ARM生成を完了とする。実機・実USBは [0069](0069-configuration-hardware.md)。SS44一括設定・Flash永続化は0019/0015、全体回帰は0022。既存Pico側のSET完了証拠接続は0010で追跡する。 通常版は読取専用を維持する。
