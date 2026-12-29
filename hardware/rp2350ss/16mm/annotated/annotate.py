from pathlib import Path
import uuid,json,sys
src=Path(sys.argv[1]);out=Path(sys.argv[2]);s=src.read_text()
assert s.count('(paper "A2")')==1
s=s.replace('(paper "A2")','(paper "User" 790 420)')
s=s.replace('DESIGN REVIEW     /     2026-12-13','ANNOTATED COPY   /   FG 16')
s=s.replace('ELECTRICAL REVIEW    •    16 mm    •    PROTOTYPE','ANNOTATED COPY    /    16.0 x 40.78 mm    /    CONNECTIONS UNCHANGED')
notes=[
 ('01','USB-C・ESD',[
 'J1のD+／D−をU5で保護し、R3/R4（各27 Ω）を通してU1へ。',
 'CC1とCC2はそれぞれ5.1 kΩでGNDへ。試作時は両向きで確認する。']),
 ('02','5 V入力・3.3 V・USB給電検出',[
 'D1を通ったUSB_VBUSが5V_SYSとなり、U4が3V3を生成。',
 'GP25はR9/R10の分圧で検出。VBUS 5.0 V時に約2.96 V。',
 'J3の5V_SYS枝は許容電流未確認。外部負荷の給電用には未承認。']),
 ('03','内部用GPIOの割り当て',[
 'GP16：SE050C1 ENA、GP17：RGB LED（試作ではD2未実装）。',
 'GP20：SE_SDA、GP21：SE_SCL、GP25：USB VBUS検出。',
 'SSS44はGP10で左右通信。GP29はキー行列の列線（COL4）。']),
 ('04','QSPI Flash・BOOTSEL',[
 'U2は16 MiB。R11（10 kΩ）でQSPI_SSをプルアップ。',
 'SW1を押すとR7（1 kΩ）経由でQSPI_SSがLow。起動時にBOOTSEL。']),
 ('05','RP2350の1.1 Vコア電源',[
 'U1内蔵の降圧回路で3V3から1V1を作る。L1は3.3 µH。',
 'L1のマークは1V1側（パッド1／USB側）。LX直下の内層は銅箔禁止。',
 'R5/C6はVREG_AVDDのフィルタ。C6のGNDビアは独立。']),
 ('06','モジュールヘッダ J2／J3',[
 '全長40.78 mm。左右各16穴、2.54 mmピッチ、列間14.00 mm。',
 '33.13 mm短縮モデルでは各13穴、計26穴・GPIO 21本が残る。',
 '短縮で失うGPIOはGP11・GP12・GP13・GP14。']),
 ('07','SE050C1とDeep Power-Down',[
 'VINに3V3、VOUTとVCCは直結。GP16でENAを制御。',
 'C19は実装。C20/C21は未実装（AN12514 図13）。',
 '初回はI²C通信とDeep Power-Downからの復帰を確認。']),
 ('08','12 MHz水晶・ステータスLED',[
 'X1はABM8-272-T3。R14は1 kΩ、C22/C23は各15 pF（C0G）。',
 'RGB LEDのD2は3V3の電圧余裕が未確認のため、試作では未実装。']),
 ('09','切断候補・リセット・デバッグ',[
 'SW2はRUNをLowにしてリセット。TP1はSWCLK、TP2はSWDIO。',
 '短縮でSW1/SW2とテストパッドは失われる。初回は全長版で検証。',
 '短縮モデルは手加工の公差や、切断面の短絡安全性を保証しない。']),
]
def lit(x):
 return json.dumps(x,ensure_ascii=False)
def uid(x):
 return uuid.uuid5(uuid.NAMESPACE_URL,'rp2350ss-A2-FG16-schematic-annotation-'+x)
def text(key,x,y,sz,words,bold=False,cjk=True):
 return f' (text {lit(words)} (at {x:.3f} {y:.3f} 0) (effects (font '+('(face "Noto Sans CJK JP") ' if cjk else '')+ f'(size {sz} {sz})'+(' (bold yes)' if bold else '')+f') (justify left)) (uuid "{uid(key)}"))'
def sep(key,x,y,x2,y2,th=.18):
 return f' (polyline (pts (xy {x:.3f} {y:.3f}) (xy {x2:.3f} {y2:.3f})) (stroke (width {th}) (type default)) (fill (type none)) (uuid "{uid(key)}"))'
a=[sep('sidebar',585,30,585,395,.27),
 text('sideheading',598,19.05,3.55,'回路の注釈  /  FG 16 mm',True),
 text('sidesub',598,28,2.3,'左の01〜09と対応  /  結線・部品定数は変更していません。'),
 sep('sideline',598,33,776,33)]
for i,(num,title,lines) in enumerate(notes):
 y=43+37*i
 a.append(text('heading-'+num,598,y,3.2,f'{num}   {title}',True))
 for j,l in enumerate(lines):a.append(text(num+'-'+str(j),602,y+8+6*j,2.8,'• '+l))
 a.append(sep('line-'+num,598,y+26,776,y+26))
a.append(text('status',598,371,2.0,'初回試作の説明用  /  CAM承認・実機動作は未確認'))
i=s.rfind(')')
out.write_text(s[:i]+'\n'+'\n'.join(a)+'\n'+s[i:])
