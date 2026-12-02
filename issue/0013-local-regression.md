# 0013 ローカル回帰試験の一括実行

状態: 完了
進捗: ローカル回帰試験の一括実行を実装・検証済み

- [x] scripts/test-local.sh に host/sanitized/all を実装。
- [x] all 実行成功。GCC CTest 4/4、Clang CTest 4/4、Pythonステージング1/1、Vial変換2/2、ブラウザUI1/1。計12試験成功（C++の同一試験を2構成で実行）。
- [x] ASan/UBSan・警告エラー化。未実施試験を明示。
- [x] Actionsでのテスト実行なし。

上流FIDOエミュレーション、実機、ARMビルドは別工程。

0014で試験対象が増えた際、CMake cacheの古いKEYCORE_MODULESにより新規ターゲットを発見できない問題を確認。test-local.shでキャッシュ項目を初期化して全モジュールを試験し、PCクライアント試験を追加。GCC/Clang各7/7、Python/GUI計6/6成功 (0022)。
