# 0012 ローカル認証試験用の公開上流ソースアーカイブ

状態: 完了
進捗: 公開ソース取得と上流単体試験完了

- [x] 固定版公開上流ソースを圧縮するworkflow。ライセンス保持、.git除外、1日保存。
- [x] YAML、bash構文、.git除外のローカル試験。
- [x] [run 46598311747](https://github.com/hatolife/keycore/actions/runs/46598311747) 成功、artifact ID 15461498797 をGitHub連携経由で取得。
- [x] ZIP SHA256 0ed6da7270c9c24942c12940aac4cbabf8afceb00812b15cacdd4db0fe738d70、内側tar.gz SHA256 2e0ff2a4ddee698821e44ae6a7f26cbde7854a8731de85a1ed2ac3c174fe01e5 を確認。tarの安全な展開と主要3ファイルのblob SHA照合成功。
- [x] 固定版の上流 CTest 5/5 PASS、GCC ASan/UBSanでも5/5 PASS。
- [x] 実上流ソースを用いたminimal/integratedのステージング処理ローカル成功。

完全なエミュレーターとCTAPプロトコル試験は0004の残作業。tss2/tss2_esys.h 不足で本体ビルド失敗。上流テストが実行できたのは個別5ターゲット。Actionsでは試験を実施していない。
