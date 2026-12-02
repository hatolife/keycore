# 0001 初期化とローカルビルド準備

状態: 完了
進捗: 初期化・ローカルビルド準備完了

2026-12-01

## 実施

- 空のリポジトリに AGENTS.md、README、設計方針、ロードマップを追加。
- 過去の計画資料にあった認証単体ビルドスクリプトを採用。
- GitHub Actions は未作成。

## ローカル試験

ChatGPT の Linux 実行環境で確認。CMake 3.31.6、Ninja 1.12.1、GCC 14.2.0、Clang、Python 3 が利用可能。

- sh -n scripts/build-auth.sh: PASS
- 不正モードの拒否: PASS
- PICO_FIDO_DIR 未指定の拒否: PASS
- PICO_SDK_PATH 未指定の拒否: PASS
- ARM GCC 未導入の検出: PASS

いずれもスクリプトの事前検査であり、ファームウェアの試験ではない。

## 残課題・再開地点

ローカルの GitHub DNS 解決が失敗し、arm-none-eabi-gcc が存在しない。上流チェックアウト取得、クロスコンパイラ準備、採用版の固定とライセンス調査を先行する。UF2 は未生成。認証機能・実機動作は未確認。
