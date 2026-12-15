# sss44 / RP2350SS FG16 33.13 mm

[KiCad](sss44.kicad_pro) · [回路図](sss44.kicad_sch) / [回路図SVG](schematic/sss44.svg) · [PCB](sss44.kicad_pcb) · [全層SVG](sss44-direct-layers.svg) / [高解像度PNG](sss44-direct-layers.png)

**16 × 33.13 mmに短縮したRP2350SSを平行に載せる2層キャリア。** 片側22キー、既存SS44のキー位置・130 × 80 mm外形・M2穴を保持。マトリクス、TRRS、電源、GNDを配線し、F.Cu/B.CuともGNDベタを保存済み。KiCad 10でDRC・未接続・回路図との不一致・ERCはいずれも0件。実物の取り付けと電源試験は未実施。

## 切断済みモジュールの接続

- [26端子表](interface.csv)。先端をUSB側とし、J2/J3各1〜13、列間14.00 mm、ピッチ2.54 mm。切断位置33.13 mmに対し最後の使用穴中心は31.86 mm。SS44の既存GPIO割り当ては変えない。
- 行GP28/27/26/15、列GP5/4/3/2/1/0、左右通信GP29、GND、5V_SYSの13接続。切断で失うGP11〜14とテール側GND/3V3にはキャリアを接続しない。モジュール側のBOOTSEL/RESETスイッチと外部SWD端子も失うため、書き込みと起動を確認してから切断する。
- フットプリントは平行載せ用。垂直実装や旧RP2040-Zeroへの直挿し用ではない。USBプラグ、隣接MXスイッチ、ソケット樹脂、はんだを実測。モジュール端と14 mm想定MX本体の横方向余裕は公称0.30 mm。2.54 mm幅のヘッダ樹脂では約0.03 mmしかなく、一般的な樹脂付きソケットを無条件には使わない。左右で表裏を変える場合は、ピン対応、部品面の逃げ、USBの向きを実物で照合する。

## TRRSと初回通電

- J1はKiCad標準 Jack_3.5mm_PJ320D_Horizontal の穴・ランドを利用した表裏選択式のWQP-PJ320Dフットプリント。表か裏の片面だけに取り付ける。旧MJ-4PP-9系と互換とみなさない。発注前に現物の外形・位置決めピン・端子割り当て・接点定格を確認する。
- 無通電でTip=5V_SYS、Ring1=GP29、Ring2=未接続、Sleeve=GNDを確認し、該当するジャンパー二つだけを閉じる。5V_SYS/GNDが短絡していないことを確認後、USBは片側一系統のみ。通電挿抜・両側USBは未検証。左右負荷と電圧降下は実測する。
- キャリアのCAD確認とモジュールの切断公差、USBプラグの逃げ、TRRS給電、RP2350用ファームウェアの実機確認は別。量産や発注の承認ではない。

## 更新

旧SS44は [xcd0/ss44 の固定版](https://github.com/xcd0/ss44/tree/61bdc9b3fd239002eb4dedea45d7afe25db5b413/ss44_pcb/ss44)（PCB blob 3647d10 / 回路図 blob 53aae60）。モジュールの基準は [FG16](../rp2350ss/16mm/) の PCB blob 20870f1。マトリクス銅箔とスイッチ・ダイオード・M2穴は元PCBから継承。コネクタ近傍の接続は route_waypoints.py に記した手配線。

    /usr/bin/python3 update_interface.py <旧SS44.kicad_sch> <FG16全長PCB> .
    /usr/bin/python3 make_layout.py <旧SS44.kicad_pcb> sss44.kicad_pcb
    kicad-cli pcb drc --refill-zones --save-board --schematic-parity --exit-code-violations -o /tmp/sss44-drc.rpt sss44.kicad_pcb
    kicad-cli sch erc --exit-code-violations -o /tmp/sss44-erc.rpt sss44.kicad_sch
    kicad-cli sch export svg -o schematic/ sss44.kicad_sch
    /usr/bin/python3 render-direct-layers.py --png

PCB画像はこのSVGとその幅7200 px PNGだけを同名で更新。Top Assembly・F.Cu・B.Cuに、部品、パッド、配線、保存済みベタを表示。
