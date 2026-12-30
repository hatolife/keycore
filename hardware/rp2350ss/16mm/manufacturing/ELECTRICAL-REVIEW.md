# RP2350ss FG 16 mm 電気設計レビュー

**FG16は発注停止。** [J1の部品図と実装位置の不一致](../../../../docs/fg16-j1.md)により、図面どおりの部品ではUSBのD+とD−が同じ配線に入ります。単体の導通確認と設計の照合まで、以下のデータで発注・実装・通電しないでください。

最新の手配線・線幅調整は [4層レビュー](../ROUTING-REVIEW.md) を参照。USB差動/ESD、QSPI、水晶およびLX配線・線幅は維持。

対象は 16.00 × 40.78 mm の全長基板。14.8 mm 版の BOM・座標データは流用しない。ここでの照合は端子、回路定数、レイアウトが対象であり、電源品質・USB信号品質・実装精度の実測結果ではない。

**2026-12-30 再検査**　[現行全長版は切断不可](../../../../docs/fg16-checks.md)。[電源の比較図と検査](../../../../docs/fg16-regulator.md)で、C5とC6はビアを分けても表層のGNDベタで結合し、LXランド端では下3層とわずかに重なることを確認した。以下は全長版の記録。電源を再配置した短縮案はL1の向きも異なる。

## 改版で直した点

- 旧版では L1 とスイッチングノード直下に内層銅箔と GP29 があった。L1 の両パッドおよび VREG_LX 配線下に In1・In2・B の配線、ビア、パッド、銅箔ゾーン禁止領域を追加。GP29 を In1 で右側へ迂回した。R5（33 Ω）を通った VREG_AVDD の C6（4.7 µF）は C5 と GND ビアを共用せず、専用ビアで戻す。参照：[RP2350 Datasheet](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf) の “External Components and PCB layout requirements”。基準配置そのものの複製ではない。PGND 経路と出力リップルは実測対象。
- **L1 はマークを USB 側、1番ランド（1V1、X60.25 Y65.69 mm）に合わせる。** 反対側は VREG_LX。実装面を上、USB を上に見て照合する。KiCad 配置角は 270°（−90°）。実装業者の部品原点によって角度の解釈が変わるため、角度値だけで承認しない。F.Fab と回路図に注記を追加。[Hardware design with RP2350、図4](https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008280-DS-2-hardware-design-with-rp2350.pdf#page=8) / [Abracon 指定インダクタ](https://abracon.com/datasheets/AOTA-B201610S3R3-101-T.pdf)。
- 回路図の旧外形、未配線表示、ヘッダ切断位置を訂正。切断位置は USB 端から 33.13 mm、1–13 行を残す構想（GPIO 21 本）。切断可否は全長基板の合否と区別する。
- **U3 はSE050C1HQ1/Z01SCZ（C2650415）**。[NXP AN13014 §2.1](https://www.nxp.com/docs/en/application-note/AN13014.pdf#page=4) に基づき、ランド、配線、向きは維持。C19（VIN、100 nF）は実装し、C20/C21 は両版とも未実装とする。

## 照合結果と試作条件

|部位|確認内容と条件|
|---|---|
|U1|RP2350A-A4 QFN60、中央61は GND。IOVDD、ADC_AVDD、USB_OTP_VDD、QSPI_IOVDD と VREG_VIN は 3V3、DVDD は 1V1。VREG_FB は 1V1、LX とは別。C4/C5/C6 は各 4.7 µF。実装時は DC バイアス後の実効容量を確認。[A4 改訂情報](https://www.raspberrypi.com/news/rp2350-a4-rp2354-and-a-new-hacking-challenge/)に基づき初期シリコンを無断代替しない。|
|U3|[NXP SE050](https://www.nxp.com/docs/en/data-sheet/SE050.pdf?pspll=1#page=11) C1HQ1/Z01SCZ。VIN 12 = 3V3、VOUT 15 → VCC 18、RST_N 14 と未使用アンテナ 1/17 は GND。GP16 = ENA、GP20/21 = SDA/SCL、各 3.3 kΩ プルアップ。DPD で VOUT は停止する。[AN12514 図13](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/secure-authentication/1757/1/AN12514.pdf#page=27) に従い VOUT–VCC 間の共通ネットに容量を追加しない。初回通電時の I²C 応答と ENA 制御による DPD 復帰は実機で確認する。|
|USB|[FG C51911911](https://atta.szlcsc.com/upload/public/pdf/source/20250912/7AB85CC5988E74CC2BF1003D4641949C.pdf) の**信号名のみの記録。実際のランド位置は上記の不一致あり。** A6/B6 = D+、A7/B7 = D−、CC1/CC2 は独立 5.1 kΩ。[USBLC6-2SC6](https://www.st.com/resource/en/datasheet/usblc6-2.pdf) の 6→1、4→3、5 = VBUS、2 = GND。R3/R4 各 27 Ω を通り U1 52/51。実機でプラグ両向きの列挙を確認。|
|電源|[D1 PMEG2010ER](https://assets.nexperia.com/documents/data-sheet/PMEG2010ER.pdf#page=2) の帯は 1 番 K = 5V_SYS、2 番 A = USB_VBUS。[U4 AP2112K-3.3](https://www.diodes.com/datasheet/download/AP2112.pdf) IN/EN は 5V_SYS、5 番出力が 3V3。外部給電時は同時給電を避け、3V3 は出力扱い。LDO 定格電流をそのまま外部負荷許容値にしない。J3.1への枝はIn2.Cu、0.11–0.18 mm。実負荷で温度上昇・降下を測る。GP25 は 47 kΩ / 68 kΩ 分圧で 5 V 時約 2.96 V。内部プルダウンを解除し C26 の公称時定数 2.78 ms を考慮する。|
|QSPI・起動|U2 は [W25Q128JVPIQ](https://www.lcsc.com/product-detail/C190862.html) WSON8、16 MiB。U1 の 55–60 は SD3/CLK/SD0/SD2/SD1/SS。R11 = 10 kΩ プルアップ、SW1 から R7 = 1 kΩ 経由で SS を Low。切断前に BOOTSEL・RUN・通常起動を確認。|
|X1|[ABM8-272-T3](https://jlcpcb.com/partdetail/AbraconLLC-ABM8_272T3/C20625731) は 12 MHz、CL 10 pF、ESR 50 Ω。R14 = 1 kΩ、C22/C23 = 各 15 pF。合成負荷は 7.5 pF + 寄生容量なので公称 2.5 pF の寄生を想定。発振開始と周波数を確認。|
|D2|[WS2812B-2020-V6](https://www.tme.com/Document/f57342b0dc3e7d573aa1f8b6b5942fcf/WS2812B-2020-V6_V1.2_EN.pdf#page=3) の 1/2/3/4 は DO/GND/DI/VDD。GP17 → R16 → DI。3.3 V 対応の表記はあるが、絶対最大定格の下端が 3.3 V、電気特性条件は 5 V。AP2112 の ±1.5% だけでも下限約 3.25 V。初回は未実装または評価専用とし、全電圧範囲で点灯を保証しない。別版 2020 へ無断代替しない。|
