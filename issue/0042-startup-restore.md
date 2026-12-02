# 0042 予約版Picoの起動時読み取り専用復元 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 完了
進捗: 起動時復元接続・ホスト試験・予約版ARM生成完了

- [x] 固定版上流のlow_flash_init直後、USB起動前に読み取り専用の一回限りの復元を接続する。
- [x] 有効なKCKMだけを復元し、不正データ・異機種・境界不一致では既定設定を維持する。
- [x] 通常版を変更せず、予約版Picoの実験生成を明示オプションに限定し、ホスト検証とARM生成を行う。

保存要求の物理書込み、USB応答完了、SS44と実機試験は親0015の残作業。起動時にFlashを消去・プログラムしない。

## 実装結果

StartupRestoreは読取り専用バックエンドのみを使用し、予約境界、コミット済みジャーナル、KCKM CRC・機種・全アクションを検査してから設定を置換する。Cポートに共有mutexを利用する一回限りの起動時読取り区間を追加し、区間内でのerase/program/実行時排他取得を拒否する。固定版mainのlow_flash_init直後、USB起動前にPico試作の設定復元へ接続。無効・未保存時は既定設定を維持する。上流自身の起動処理（phymarker等）は変更しない。実行時の設定保存はまだ未接続。

KEYCORE_EXPERIMENTAL_RESERVED_PORT=1 と KEYCORE_RESERVE_KEYMAP_FLASH=1 を同時に指定したPico integratedのみ有効。別出力先pico-integrated-reserved-port。通常版/SS44へ混入しない。専用UF2生成workflow（生成のみ、アップロードなし）を追加。

GCC/Clang C++14 ASan/UBSan起動復元各1/1、C11模擬ポート通常/タイムアウト各3、C++14アダプター構文各1、通常/試作Pico構文各2、ステージング3/3、シェル構文と不正オプション4/4を確認。ARMコンパイラはローカルにないため実ARMは専用生成で確認する。実機・物理Flash保存は未実施。起動時読取りも実機未確認。

ARM生成要求: [run 46979534393](https://github.com/hatolife/keycore/actions/runs/46979534393)、artifact-build `9e7189fe5224546078b2ef82731d5c669270a781`、KeyCore `0f7e11c634383d6b08d49eefbbce86ded9fec4b7`。予約版Picoの起動時読取り専用復元、UF2/ELFサイズを対象とする。確認時点で生成中、成功・失敗は未確定。Actionsで試験やバイナリ公開は行わない。

初回ARM生成は失敗（run 46979534393、追加C関数keycore_flash_peer_availableのmissing-prototypes）。修正は [0043](0043-reserved-port-build-fix.md) で追跡する。

0043: 共有ヘッダーの宣言不足を修正し、固定版ソースでステージング4/4 PASS。再生成結果待ち。


修正版の [run 46990909484](https://github.com/hatolife/keycore/actions/runs/46990909484) は成功。UF2 1789ブロックのファームウェア領域内配置を生成ログで確認。Flash span 457984 B、RAM割当セクション 91360 B（実行時最大値ではない）。UF2 SHA256 `acd8504bc7475471f854b605e746f1e885f7472d0a47739fb01f5446d7a5af39`。生成専用でartifactは保存されていない。実機未実施。
