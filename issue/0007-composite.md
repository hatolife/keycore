# 0007 認証・キーボード統合 (C)

状態: 試作実装済み・実機向けビルド未確認

- [x] 固定版 Pico Keys SDK の main.c、usb.c、hid.c、usb_descriptors.c、button.c を確認。
- [x] 既存 FIDO HID と Keyboard HID の別インターフェースを利用。execute_tasks の tud_task 後にキーボード処理を呼ぶ（物理承認待ち中も呼ばれる）。
- [x] Pico 1 GPIO 2/3/4 の3キー試験ボード、デバウンスとHIDレポートキューを実装。
- [x] 物理承認の省略分岐を除去するステージング処理と、解放→押下→解放の状態機械を実装。20ms安定判定。
- [x] GCC/Clang C++14、ASan/UBSan でモックUSBのホスト試験。CTest 各2/2 PASS。presence.h の C11 コンパイルも PASS。
- [ ] 固定版全ソースでの ARM ビルド、CTAP プロトコル試験、実機試験。

試作では上流の BOOTSEL 検出を維持し、通常キーと認証承認を分離する。元のチェックアウトを改変せず作業用コピーに厳格な文字列置換を行う。上流の物理承認キャッシュ、乱数、Flashの安全性、認証経路全体は未監査。実用アカウントに登録しないこと。
