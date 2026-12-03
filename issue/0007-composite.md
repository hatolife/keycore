# 0007 認証・キーボード統合 (C)

状態: 作業中
進捗: 製品最小CTAP・物理承認模擬・ホスト回帰済み、複合版最終検証残り

- [x] 固定版 Pico Keys SDK の main.c、usb.c、hid.c、usb_descriptors.c、button.c を確認。
- [x] FIDO HID と Keyboard HID の別インターフェースを利用。execute_tasks の tud_task 後に処理（物理承認待ち中も呼ばれる）。
- [x] Pico 1 GPIO 2/3/4 の3キー試験ボードと送信キューを実装。
- [x] 物理承認省略分岐を除去し、解放→押下→解放を要求。20ms安定判定。
- [x] GCC/Clang C++14、ASan/UBSan、CTest 各3/3 PASS。presence.h のC11コンパイル PASS。
- [x] ステージング処理の合成fixture試験 PASS。実上流コードの置換アンカー10箇所が各1件であることをGitHub連携で確認。
- [x] 統合版UF2生成手順。Actionsは生成のみ、手動起動。
- [x] 固定版全ソースのARMビルド ([run 46595154279](https://github.com/hatolife/keycore/actions/runs/46595154279))。
- [ ] CTAPプロトコル試験、実機試験。

BOOTSEL検出は上流を維持し、通常キーと認証承認を分離。上流の認証全経路、乱数、Flash安全性、物理承認キャッシュは未監査。試験専用。実アカウントへの登録不可。実機確認は最後に0005で行う。

実上流ソースを取得し、minimal/integrated のステージングをローカルで再実行して成功 (0012)。上流単体試験も5/5 PASS。CTAP通信試験と物理承認経路の実機試験は残る。

## 実機検証の分離（2026-12-03）

実機での合否確認は [0066](0066-composite-hardware.md) で追跡する。本チケットは実機以外の残作業を継続する。製品パッチ版CTAPの未実施項目は0018と連携する。

## 製品パッチ試験（2026-12-03）

0018の製品最小構成エミュレーターCTAP/U2F 13/13、上流単体5/5、実button_wait模擬GCC/Clang各5/5成功。複合構成のホスト回帰を含む共通CTestは通常・GCC・Clang各30/30成功。最小構成のエミュレーターは実際の複合USB・物理操作を再現していない。複合版の最終検証と実機0066は残る。
