# 0044 予約Flashと設定保存ストアの接続 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 完了
進捗: 保存ストア接続・DeferredSave統合・ローカル模擬Flash試験完了

- [x] ReservedFlashとKeymapStoreを接続し、1回の保存処理全体で共有排他を保持する。
- [x] DeferredSaveから利用できる保存結果の変換を実装する。排他解除失敗を成功扱いしない。
- [x] ローカルで許可拒否・排他競合・無変更・保存失敗・旧世代保持を検証する。

USB転送完了と外側タスクへの実機接続は親0015の残作業とする。

ReservedKeymapStoreを追加し、許可拒否・非アイドル時は排他取得せず、保存全体を単一のReservedFlash::runに置く。BusyはBusy、I/O異常・排他解除失敗はStorageErrorへ変換する。解除失敗後は同一インスタンスで再書込みしない。解除失敗は書込み自体の未実行を保証しない。

GCC/Clang C++14の模擬インターフェース試験で結果変換を確認。既存reserved_flashテストに実ジャーナル・DeferredSaveとの統合ケースを追加。GitHubから取得した依存11ヘッダーと試験ソースをローカルに再構成し、全12ファイルのGit blob SHAがコミット667e936と一致することを確認。GCC/Clang C++14 -Wall -Wextra -Werror、Clang ASan/UBSanで全ケースPASS。実機書込みは有効化していない。
