"""Hand-selected copper waypoints in board millimetres."""
# Local switch-row escapes, separate faces at crossings.
u=lambda n:pin('U1',n)
# Columns toward the first switch bank.
wire('col_6',F,u('L01'),(55,37.78),(56.27,39.05),(63.1,39.05),(65.25,41.2),(72.065685,41.2),width=.20)
wire('col_5',F,u('R02'),(63.02,40.32),(63.08,40.38),width=.20)
wire('col_4',F,u('L03'),(51.0,42.86),(52.27,41.59),(62.918629,41.59),(63.048629,41.72),(63.688628,41.72),(63.968628,42.0),width=.20)
wire('col_3',F,u('L04'),(54.0,45.4),(55.27,44.13),(62.404314,44.13),(64.134314,42.4),width=.20)
wire('col_2',F,u('L05'),(56.0,47.94),(57.27,46.67),(61.535725,46.67),(65.405725,42.8),width=.20)
wire('col_1',F,u('R06'),(61.50,49.23),(63.09,49.23),(63.29,49.43),width=.20)
# Row contacts adjacent to their existing trunks; no layer-change vias.
wire('row_1',B,u('R07'),(61.30,53.02),(62.17,53.89),(62.17,55.4492),(63.5,56.7792),width=.20)
wire('row_2',F,u('R09'),(61.45,58.10),(62.15,58.80),(62.15,70.552),(64.198,72.6),(69.638,72.6),width=.20)
wire('row_3',F,u('R11'),(58.5,64.93),(58.5,68.7),(61.2,71.4),(61.2,90.637),(63.738,93.175),(65.538,93.175),width=.20)
wire('row_4',B,u('R13'),(60.25,86.75),(60,87),width=.20)
# Both TRRS mounting sites wire straight to the same contact roles. R2 has
# no connection outside its optional alternative land.
wire('data',F,u('L13'),(43.2,71.31),(43.2,74.85),(41.25,76.8),(41.25,88.7),width=.28)
nc='unconnected-(J1-PadR2)'
wire(nc,F,(38.25,76.8),(38.25,88.7))
wire('VCC',B,u('R01'),(48.40,37.78),(47.13,39.05),(45.20,39.05),(44.35,39.90),(44.35,76.8),(44.82,77.27),(44.82,88.27),(45.25,88.7),width=.42)
wire('VCC',B,(44.35,76.8),(45.25,76.8),width=.42)
# Ground copper on both faces. Copper is clipped to the carrier profile by KiCad.
for lay in (F,B):
 z=k.ZONE(b);z.SetLayer(lay);z.SetNet(nets['GND'])
 z.SetLocalClearance(k.FromMM(.25));z.SetMinThickness(k.FromMM(.20))
 z.SetPadConnection(k.ZONE_CONNECTION_FULL)
 path=z.Outline();path.NewOutline()
 for x,y in ((34,35),(166,35),(166,117),(34,117)):
    path.Append(round(x*1e6),round(y*1e6))
 b.Add(z)
