# 0019 SS44外部プロジェクト導入 (E)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 外部プロジェクトのホスト試作完了

- [x] 既存SS44 keyboard.json、AGENTS、キーマップを確認。左右各22キー、4x6、COL2ROW、GP29通信。
- [x] SS44の独立ブランチ [keycore-preview](https://github.com/hatolife/ss44/tree/keycore-preview/firmware/keycore) にボード定義、マスター・スレーブのホスト実装、外部CMake利用と試験を追加。
- [x] GCC C++14 ASan/UBSan CTest 1/1 PASS。Vial行優先キー順、Layer-Tapの左右連動、通信断、欠損セルを検証。
- [ ] RP2040 GPIO/PIO、実機向けマスター・スレーブビルド、認証/設定経路、実機試験。

SS44側コミット ac2f23517388a1c956cb021071dba2289124de56。従来のmain・Vialファームウェア・基板は変更なし。実際の個人設定はコミットしていない。GP5は既存マトリクス列でありPico試作版の設定許可スイッチを流用不可。ボードIDと物理設定許可方式は暫定/未確定。
