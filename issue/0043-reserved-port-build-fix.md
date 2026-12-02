# 0043 予約版PicoのCプロトタイプ警告修正 (D)

親: [0042 予約版Picoの起動時読み取り専用復元](0042-startup-restore.md)
状態: 完了
進捗: 共有ヘッダー修正・ローカル試験・ARM再生成完了

- [x] run 46979534393 の missing-prototypes を警告無効化なしで修正する。
- [x] 固定版上流ソースでステージングと追加関数の厳格なC構文試験を行う。
- [x] 修正版のARM生成を要求する。

保存の物理書込みは未接続のままとする。

共有reserved_port.hに関数宣言を追加し、ステージングしたusb.cから参照する。low_flash.c側の重複externを削除。警告無効化なし。固定版公開ソースアーカイブのlow_flash.c blobを照合し、ステージング試験4/4 PASS。追加関数の実コードを抽出しGCC/Clang C11 -Wmissing-prototypes -Werrorの構文検査を行った。上流全体のARM再生成・実機未確認。

ARM再生成要求: artifact-build `2661920a1f1bd7f7f70c20f4c1f52e653dbe8929`。生成結果は別途確認する。


修正版の [run 46990909484](https://github.com/hatolife/keycore/actions/runs/46990909484) は成功。UF2 1789ブロックのファームウェア領域内配置を生成ログで確認。Flash span 457984 B、RAM割当セクション 91360 B（実行時最大値ではない）。UF2 SHA256 `acd8504bc7475471f854b605e746f1e885f7472d0a47739fb01f5446d7a5af39`。生成専用でartifactは保存されていない。実機未実施。
