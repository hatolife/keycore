# 0116: 生成ルール（間隔0.1・配線0.09・via0.45/0.2）に合わせてKiCadのDRCを実行し、指摘を分類する。
import pcbnew,sys,re,collections,os
src,out=sys.argv[1],sys.argv[2]
b=pcbnew.LoadBoard(src)
ds=b.GetDesignSettings()
nc=ds.m_NetSettings.m_DefaultNetClass
nc.SetClearance(pcbnew.FromMM(.1));nc.SetTrackWidth(pcbnew.FromMM(.09));nc.SetViaDiameter(pcbnew.FromMM(.45));nc.SetViaDrill(pcbnew.FromMM(.2))
ds.m_MinClearance=pcbnew.FromMM(.1);ds.m_TrackMinWidth=pcbnew.FromMM(.09);ds.m_ViasMinSize=pcbnew.FromMM(.45);ds.m_MinThroughDrill=pcbnew.FromMM(.2);ds.m_HoleClearance=pcbnew.FromMM(.2);ds.m_HoleToHoleMin=pcbnew.FromMM(.2);ds.m_ViasMinAnnularWidth=pcbnew.FromMM(.1)
if os.environ.get("FILL"):pcbnew.ZONE_FILLER(b).Fill(b.Zones());b.BuildConnectivity()	# FILL=1でGNDゾーンを塗りつぶしてから検査する（GNDの接続確認用）。
pcbnew.WriteDRCReport(b,out,pcbnew.EDA_UNITS_MILLIMETRES,True)
txt=open(out).read()
c=collections.Counter(re.findall(r"^\[(\w+)\]",txt,re.M));print(dict(c))
