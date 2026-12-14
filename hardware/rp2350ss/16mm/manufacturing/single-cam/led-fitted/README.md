# RP2350SS FG16 単品：J1・D2実装の評価版
基板 20870f177cb1ab19147fe62f43749e72c4f1f77c。捨て板・充填・銅キャップなし。標準の単品セットから変えたのは、D2の調達・位置・ペースト開口のみ。回路図・基板でのDNPは標準版の指定として保持し、このフォルダの3ファイルで評価実装を指定する。

1. JLCPCBには `RP2350SS-FG16-single-J1-fitted-D2-fitted-Gerber.zip`、同じフォルダの `BOM.csv` と `CPL.csv` を組で使用する。トップ片面の51配置。裸5枚／PCBA5枚ならD2も5個。C20/C21とピンヘッダーは未実装のまま。
2. D2は **Worldsemi WS2812B-2020-V6、C52917434**。ピン1はDOUT（未接続）、2はGND、3はDIN、4は3V3。部品位置はTop、X52.620、Y−81.420 mm、KiCad 90°。ライブラリ側の回転規則が違う場合があるため、工場の配置図でTop Assembly図の黄色の1番ピンと照合する。Top Pasteの4開口はD2用。
3. [Worldsemiのデータシート](https://www.tme.com/Document/f57342b0dc3e7d573aa1f8b6b5942fcf/WS2812B-2020-V6_V1.2_EN.pdf#page=3)の電源範囲下限は3.3 V。既存3.3 V電源では公差・降下を含め常に3.3 V以上と保証できない。先行5枚の点灯・色・再起動時の挙動を評価する用途。LEDの動作保証や工場承認ではない。
4. 発注前のJ1嵌合、U1のA4、テントの可否などは [単品セットの注意事項](../README.md) のとおり。

再生成: `python3 single.py source-20870f1.zip led-fitted --fit-d2`（親ディレクトリから実行）。
