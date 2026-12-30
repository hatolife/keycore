# sss44 / RP2350SS FG16 33.13 mm

**FG16は発注停止。** [J1の部品図と実装位置の不一致](../../docs/fg16-j1.md)により、図面どおりの部品ではUSBのD+とD−が同じ配線に入ります。単体の導通確認と設計の照合まで、以下のデータで発注・実装・通電しないでください。

**現行FG16（8f55f6b）を33.13 mmで切断しないでください。** [単品Gerberの検査](../../docs/fg16-checks.md#全長版を切断したときの断線)でGNDと3V3の分断を確認しました。標準・LED付きの両方が対象です。

[33.13 mmの別製造案と裏面の復旧用接点](../../docs/fg16-short.md)は設計評価専用です。

[KiCad](sss44.kicad_pro) · [回路図](sss44.kicad_sch) / [回路図SVG](schematic/sss44.svg) · [PCB](sss44.kicad_pcb) · [全層SVG](sss44-direct-layers.svg) / [高解像度PNG](sss44-direct-layers.png)

**16 × 33.13 mmに短縮したRP2350SSを、表・裏のどちらにも平行実装できる2層キャリア。** 片側22キー、既存SS44のキー位置・130 × 80 mm外形・M2穴を保持。マトリクス、TRRS、電源、GNDを配線し、F.Cu/B.CuともGNDベタを保存済み。KiCad 10でDRC・未接続・回路図との不一致・ERCはいずれも0件。実物の取り付けと電源試験は未実施。

[現行FG16との接続・CAM照合と再検査](../../docs/fg16-checks.md)

## 切断済みモジュールの接続

- [表裏26穴の端子・座標表](interface.csv)。先端をUSB側とし、J2/J3各1〜13、列間14.00 mm、ピッチ2.54 mm。切断位置33.13 mmに対し最後の使用穴中心は31.86 mm。GPIOはキャリアの配線が短く交差しない順に再割当。旧SS44用ファームウェアはそのまま流用しない。
- 行GP23/22/18/15、列GP24/4/3/2/29/0、左右通信GP10、GND、5V_SYSの13接続。切断で失うGP11〜14とテール側GND/3V3にはキャリアを接続しない。モジュール側のBOOTSEL/RESETスイッチと外部SWD端子も失うため、短縮版の復旧方法も再設計が必要。
- [Helixの表裏フットプリント](https://github.com/MakotoKurauchi/helix/blob/master/PCB/beta/helix.kicad_pcb)を参考に、裏面の穴列は表面に対し左右を反転し、MXから離す方向へ2.54 mm、USBから離す方向へ1.27 mmずらす。両面の同じ番号・同じ機能の13端子を基板内で接続。裏面側の未使用位置は非めっき穴。1枚にはRP2350SSを片面に1個だけ載せる。USBは両面とも同じ基板端を向く。
- 表用・裏用のUSB開口はモジュール中心の差を含めて設計する。実際のUSBプラグの逃げ、ソケットの樹脂・端子長、MXスイッチやケースとの干渉は仮挿しで確認。垂直実装やRP2040-Zeroへの直挿し用ではない。

## TRRSと初回通電

- J1は **MJ-4PP-9スルーホールジャック**。差し込み口は左右とも旧SS44と同じ位置。基準はジャック胴の肩 X34.881 / Y75.316786 mm。足が鏡像になるため、位置決め穴と電源接点の共用めっき長穴を使い、実装面側のはんだブリッジだけで2本の接点を電源・GNDに割り当てる。
- 極順は旧SS44と同じ **Tip=VCC（5V_SYS）、Ring 1=DATA（GP10）、Ring 2=NC、Sleeve=GND**。Helixの極順をそのまま流用しない。ひとつ前のSSS44（Tip/SleeveともGNDの版）には接続しない。
### 机側のジャンパーを2か所だけ閉じる

| 使う手 | 指が触る側（キーの面） | 机側（J1・RP2350SSの実装面） | 机側で閉じる |
| --- | --- | --- | --- |
| 左手 | Rear / B | Front / F | **JP1 ＋ JP2** |
| 右手 | Front / F | Rear / B | **JP3 ＋ JP4** |

机側のシルクに LEFT / RIGHT、閉じる組、各パッドのJP番号を印刷。反対面は開放する。これはJ1の電源接点切り替えで、左右識別ではない。**両面を閉じると電源を短絡させる。** 挿入したケーブルで導通とVCC/GND間の絶縁を無通電で照合し、片側USBから試す。通電中の挿抜は禁止。

- USB通信を見て親機・子機を選ぶ方式では物理的な左右そのものは分からない。左USB固定なら左右識別ジャンパーは不要。どちらのUSBを挿しても同じ左右配置にするには、別途初期設定でL/Rを記憶する等の仕組みが必要。今回の割り当ての親機・子機共通ファームウェアは未検証。
- KiCadの配線確認と、モジュールの切断公差、USBの逃げ、ジャックの実装と給電、RP2350の実機確認は別。量産や発注の承認ではない。

## 左右を接続した状態の確認

[左右を1回路にした導通図](schematic/sss44-pair-check.svg)は、基板の実パッドとMJ-4PP-9の表裏の端子位置を読み、左右にストレート結線の4極ケーブルをつないだモデル。左はFront机側のJP1/JP2、右はRear机側のJP3/JP4だけ閉じる。

| ケーブル | 左右でつながるRP2350SS端子 |
| --- | --- |
| Tip | J3.1（5V_SYS）同士、左JP1 / 右JP3経由 |
| Ring 1 | J2.13（GP10 / DATA）同士 |
| Ring 2 | 両側とも回路から独立 |
| Sleeve | J2.7（GND）同士、左JP2 / 右JP4経由 |

左右それぞれ13/13端子の装着位置・ネットと、4極間に短絡がないことを確認。片側だけ反対面の組を閉じると、その組み合わせでは電源とGNDが左右で逆になる。片側の両面を閉じるとVCCとGNDが短絡する。初回はモジュール・USBを外し、左右基板を実ケーブルで結んで表の3組が導通し、互いには短絡していないことを確認する。導通モデルは実部品のはまり、負荷時電圧、通信や起動を保証しない。旧SS44ファームはGP29をDATAにするため、GP10に対応したSSS44用ファームを使う。

    /usr/bin/python3 verify_pair.py --svg /tmp/sss44-pair-check.svg

## 更新

旧SS44は [xcd0/ss44 の固定版](https://github.com/xcd0/ss44/tree/61bdc9b3fd239002eb4dedea45d7afe25db5b413/ss44_pcb/ss44)（PCB blob 3647d10 / 回路図 blob 53aae60）。モジュールの基準は [FG16](../rp2350ss/16mm/) の PCB blob 20870f1。マトリクス銅箔とスイッチ・ダイオード・M2穴は元PCBから継承。コネクタ近傍の接続は route_waypoints.py に記した手配線。

    /usr/bin/python3 update_interface.py <旧SS44.kicad_sch> <FG16全長PCB> .
    /usr/bin/python3 make_layout.py <旧SS44.kicad_pcb> sss44.kicad_pcb
    kicad-cli pcb drc --refill-zones --save-board --schematic-parity --exit-code-violations -o /tmp/sss44-drc.rpt sss44.kicad_pcb
    kicad-cli sch erc --exit-code-violations -o /tmp/sss44-erc.rpt sss44.kicad_sch
    kicad-cli sch export svg -o schematic/ sss44.kicad_sch
    /usr/bin/python3 render-direct-layers.py --png

PCB画像はこのSVGとその幅9600 px PNGだけを同名で更新。表面実装・裏面実装（表面投影）・F.Cu・B.Cuに、部品、パッド、配線、保存済みベタを表示。

[FG16入力専用の左右別試験版](../../docs/sss44-input.md)。左USB固定で生成・ホスト検証済み。実機動作、認証統合、左右共通画像は未検証。
