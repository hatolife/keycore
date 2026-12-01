# 0019 SS44外部プロジェクト導入 (E)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 左右実機向け試作・GPIOホスト試験済み

- [x] 既存SS44 keyboard.json、AGENTS、キーマップを確認。左右各22キー、4x6、COL2ROW、GP29通信。
- [x] SS44の独立ブランチ [keycore-preview](https://github.com/hatolife/ss44/tree/keycore-preview/firmware/keycore) にボード定義、マスター・スレーブのホスト実装、外部CMake利用と試験を追加。
- [x] GCC C++14 ASan/UBSan CTest 1/1 PASS。Vial行優先キー順、Layer-Tapの左右連動、通信断、欠損セルを検証。
- [x] RP2040 GPIO/PIOと実機向けmaster/slaveソース、外部ボードCMake接続を追加。
- [x] GPIO・公開既定配列のGCC/Clang C++14 ASan/UBSanモック各1/1 PASS。
- [ ] 実ARM生成確認、設定許可/永続化、実機試験。

SS44側コミット ac2f23517388a1c956cb021071dba2289124de56。従来のmain・Vialファームウェア・基板は変更なし。実際の個人設定はコミットしていない。GP5は既存マトリクス列でありPico試作版の設定許可スイッチを流用不可。ボードIDと物理設定許可方式は暫定/未確定。

SS44 keycore-preview 311a95f376caab25d0e0b8c65944f08978874744。左masterはFIDO/Keyboard/Config HID（設定読み取り専用）、右slaveは走査・単線通信のみ。RP2040-Zeroの既存GP29を使用、LEDと競合しないPIO1。UART/CDC標準出力は無効化。公開既定配列を変換し、マウス・QK_BOOTは無効化。個人設定は含まない。KeyCoreに外部ボード接続機能を追加し、生成専用workflowを作成した。実機は未試験。
