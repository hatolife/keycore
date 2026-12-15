# sss44 / RP2350SS FG16 33.13 mm

[KiCad](sss44.kicad_pro) · [回路図](sss44.kicad_sch) / [回路図SVG](schematic/sss44.svg) · [PCB](sss44.kicad_pcb) · [全層SVG](sss44-direct-layers.svg) / [高解像度PNG](sss44-direct-layers.png)

**16 × 33.13 mmに短縮したRP2350SSを平行に載せる2層キャリア。** 片側22キー、既存SS44のキー位置・130 × 80 mm外形・M2穴を保持。マトリクス、TRRS、電源、GNDを配線し、F.Cu/B.CuともGNDベタを保存済み。KiCad 10でDRC・未接続・回路図との不一致・ERCはいずれも0件。実物の取り付けと電源試験は未実施。

## 切断済みモジュールの接続

- [26端子表](interface.csv)。先端をUSB側とし、J2/J3各1〜13、列間14.00 mm、ピッチ2.54 mm。切断位置33.13 mmに対し最後の使用穴中心は31.86 mm。GPIOはキャリアの配線が短く交差しない順に再割当。旧SS44用ファームウェアはそのまま流用しない。
- 行GP23/22/18/15、列GP24/4/3/2/29/0、左右通信GP10、GND、5V_SYSの13接続。切断で失うGP11〜14とテール側GND/3V3にはキャリアを接続しない。モジュール側のBOOTSEL/RESETスイッチと外部SWD端子も失うため、書き込みと起動を確認してから切断する。
- フットプリントは平行載せ用。垂直実装や旧RP2040-Zeroへの直挿し用ではない。USBプラグ、隣接MXスイッチ、ソケット樹脂、はんだを実測。モジュール端と14 mm想定MX本体の横方向余裕は公称0.30 mm。2.54 mm幅のヘッダ樹脂では約0.03 mmしかなく、一般的な樹脂付きソケットを無条件には使わない。左右で表裏を変える場合は、ピン対応、部品面の逃げ、USBの向きを実物で照合する。

## TRRSと初回通電

- J1は **MJ-4PP-9スルーホールジャック**。差し込み口を左右とも旧SS44と同じ基準位置に揃え、同じPCBを表裏で使用する。取付基準はジャック胴の肩で X34.881 / Y75.316786 mm。表裏で入れ替わるTipとSleeveを両方GNDにし、めっき長穴を共用。位置決め穴は表裏共通。左右各1個を対応する面に実装する。参考：[AVVICON現ロット図面](https://akizukidenshi.com/goodsaffix/MJ-4PP-9%20(NEW)_20210122.pdf) / [旧ロット図面](https://akizukidenshi.com/goodsaffix/MJ-4PP-9.pdf)。
- 先端から **Tip=GND、Ring 1=DATA（GP10）、Ring 2=VCC（5V_SYS）、Sleeve=GND**。3ネットを使い、ジャンパーと抵抗は不要。前版SSS44や旧SS44とは非互換。旧版のTip給電がGNDに短絡するため接続しない。両側とも今回の回路か確認し、ストレート結線の4極ケーブルのみ使用する。
- 最初は無通電でジャックを仮挿しし、表裏の穴・ケース開口とプラグ各極の導通、VCC/GNDの絶縁を確認する。左USBの片側給電のみ。TRRSの通電中の挿抜は禁止。両側USBは未検証。左右負荷と電圧降下は実測する。
- USB通信を見て親機・子機を選ぶ方式では物理的な左右そのものは分からない。左USB固定なら左右識別ジャンパーは不要。どちらのUSBを挿しても同じ左右配置にするには、別途初期設定でL/Rを記憶する等の仕組みが必要。今回の割り当ての親機・子機共通ファームウェアは未検証。
- KiCadの配線確認と、モジュールの切断公差、USBの逃げ、ジャックの実装と給電、RP2350の実機確認は別。量産や発注の承認ではない。

## 更新

旧SS44は [xcd0/ss44 の固定版](https://github.com/xcd0/ss44/tree/61bdc9b3fd239002eb4dedea45d7afe25db5b413/ss44_pcb/ss44)（PCB blob 3647d10 / 回路図 blob 53aae60）。モジュールの基準は [FG16](../rp2350ss/16mm/) の PCB blob 20870f1。マトリクス銅箔とスイッチ・ダイオード・M2穴は元PCBから継承。コネクタ近傍の接続は route_waypoints.py に記した手配線。キャリア全体のビアは12→0個。

    /usr/bin/python3 update_interface.py <旧SS44.kicad_sch> <FG16全長PCB> .
    /usr/bin/python3 make_layout.py <旧SS44.kicad_pcb> sss44.kicad_pcb
    kicad-cli pcb drc --refill-zones --save-board --schematic-parity --exit-code-violations -o /tmp/sss44-drc.rpt sss44.kicad_pcb
    kicad-cli sch erc --exit-code-violations -o /tmp/sss44-erc.rpt sss44.kicad_sch
    kicad-cli sch export svg -o schematic/ sss44.kicad_sch
    /usr/bin/python3 render-direct-layers.py --png

PCB画像はこのSVGとその幅7200 px PNGだけを同名で更新。Top Assembly・F.Cu・B.Cuに、部品、パッド、配線、保存済みベタを表示。
