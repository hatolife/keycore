# sss44 / RP2350SS FG16

**配置・配線に進むための回路図と配置案。製造用PCBではありません。**

[PCB配置案](sss44.kicad_pcb) · [全層SVG](sss44-direct-layers.svg) · [高解像度PNG](sss44-direct-layers.png)

RP2350SSと同じ横並びで、Top Assembly → F.Cu → B.Cu。sss44は2層なので内層パネルはありません。旧SS44の外形と22キー座標を保持し、モジュールとTRRSを干渉検討用に仮置きしました。画像の銅箔は旧SS44由来のマトリクス部分のみです。モジュール・TRRSへの引き回し、電源/GND、ベタはこれからです。垂直実装は未確定で、図は平行配置の検討案です。

画像は `/usr/bin/python3 render-direct-layers.py --png` で同じSVG・PNG名に更新します。PNGはSVGから幅7200 pxで生成。配置案は `/usr/bin/python3 make_placement.py <旧SS44のPCB> sss44.kicad_pcb` で再生成できます。生成物は発注に使わないでください。

- [回路図](sss44.kicad_sch)・[KiCadプロジェクト](sss44.kicad_pro)・[32端子表](interface.csv)。
- 既存SS44の[回路図](https://github.com/xcd0/ss44/blob/61bdc9b3fd239002eb4dedea45d7afe25db5b413/ss44_pcb/ss44/ss44.kicad_sch)（blob `53aae60`）をベースに、U1を[FG 16 mm全長版](../rp2350ss/16mm/)（PCB blob `20870f1`）へ置換。スイッチ22個、COL2ROW、TRRS、電源・GNDジャンパーと信号ネットを継承。旧SSS44の編集可能な初版はリポジトリにないため、画像から配線を復元していない。
- [平行挿しの参考フットプリント](SSS44.pretty/RP2350SS_FG16_ParallelReference.kicad_mod)は**モジュールを部品面から見た**実穴位置。USB側がY=0、行ピッチ2.54 mm、左右列間14.00 mm。LnnはモジュールJ2、RnnはJ3を示す。裏側からは左右が反転する。旧SS44のRP2040-Zero用配線・フットプリントへの直挿し不可。垂直実装側の接点・固定・逃げは別途治具で確定する。
- 既存キー位置・輪郭・M2穴を引き継ぐときは、元の[SS44 PCB](https://github.com/xcd0/ss44/blob/61bdc9b3fd239002eb4dedea45d7afe25db5b413/ss44_pcb/ss44/ss44.kicad_pcb)（blob `3647d10`）を参照。**今回の回路図を既存SS44 PCBに直接「回路図から更新」しない。** 新規キャリアで配置・配線する。

## 左右基板と電源の注意

- 1線半二重はGP29（J3.2）。TRRSのR2はNC。Tip／Sleeveは従来ジャンパー選択式のため、左右とも実装方向に応じて無通電で実端子の導通を確認し、Tip=5V_SYS、Sleeve=GNDとなる組だけ使用。通電中の抜き差しは禁止。
- 初回は両側のUSB給電を同時につながない。1系統だけで試し、逆給電やVBUS検出、左右電流・電圧を実測してから常用を決める。5V_SYS経路の許容電流は未確定。LED・外部負荷の追加や3V3の外部給電を前提としない。
- 旧SS44の行列GPIOを保持するが、これは物理ピン割当の互換性。RP2350用生成、VBUS検出、片側起動と左右同一ファームウェアは別途実機検証する。

## 再生成・検証

KiCad 10のpcbnew Python環境で、正本のSS44回路図とRP2350SS FG16基板を引数に渡す。

```sh
/usr/bin/python3 update_interface.py <ss44.kicad_sch> <rp2350ss-fg-16mm-slim3-fit.kicad_pcb> <output-dir>
kicad-cli sch erc --format json -o erc.json sss44.kicad_sch
```

旧／新のKiCadネットリストを差分照合し、U1の端子番号以外の結線を保持。ERCエラー0（旧データは5 V出力とPWR_FLAGの競合1件）。旧SS44由来のライブラリ・ラベル関連警告112件を引き継いでいる。旧部品の編集には元リポジトリのライブラリを使う。配置案のDRCでは未接続22件、旧TRRSフットプリント周辺に短絡・開口の指摘が残っています。製造用の配線、実装・筐体検証は未完了です。
