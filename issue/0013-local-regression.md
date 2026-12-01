# 0013 ローカル回帰試験の一括実行

状態: 完了

- [x] scripts/test-local.sh に host/sanitized/all を実装。
- [x] all 実行成功。GCC CTest 4/4、Clang CTest 4/4、Pythonステージング1/1、Vial変換2/2、ブラウザUI1/1。計12試験成功（C++の同一試験を2構成で実行）。
- [x] ASan/UBSan・警告エラー化。未実施試験を明示。
- [x] Actionsでのテスト実行なし。

上流FIDOエミュレーション、実機、ARMビルドは別工程。
