"""Hand-selected copper waypoints in board millimetres."""
# Local switch-row escapes, separate faces at crossings.
u=lambda n:u2(n)
w=lambda n:u2(n,rear=True)
# Columns toward the first switch bank.
wire('col_6',F,u('L01'),(55,37.78),(56.27,39.05),(63.1,39.05),(65.25,41.2),(72.065685,41.2),width=.20)
wire('col_5',F,u('R02'),(63.02,40.32),(63.08,40.38),width=.20)
wire('col_4',F,w('L03'),(58.55,43.29),(58.55,42.54),(59.5,41.59),(62.918629,41.59),(63.048629,41.72),(63.688628,41.72),(63.968628,42.0),width=.20)
wire('col_3',F,w('L04'),(58.55,45.83),(58.55,45.08),(59.5,44.13),(62.404314,44.13),(64.134314,42.4),width=.20)
wire('col_2',F,w('L05'),(58.55,48.37),(58.55,47.62),(59.5,46.67),(61.535725,46.67),(65.405725,42.8),width=.20)
wire('col_1',F,u('R06'),(61.50,49.23),(63.09,49.23),(63.29,49.43),width=.20)
# Row contacts adjacent to their existing trunks; no layer-change vias.
wire('row_1',B,u('R07'),(61.30,53.02),(62.17,53.89),(62.17,55.4492),(63.5,56.7792),width=.20)
wire('row_2',F,u('R09'),(61.45,58.10),(62.15,58.80),(62.15,70.552),(64.198,72.6),(69.638,72.6),width=.20)
wire('row_3',F,u('R11'),(58.65,64.78),(58.65,68.85),(61.2,71.4),(61.2,90.637),(63.738,93.175),(65.538,93.175),width=.20)
wire('row_4',B,u('R13'),(60.25,86.75),(60,87),width=.20)
# Connect identical GPIOs at the two staggered module placements.
# L01 is already on the col_6 track at rear x57.71 / y39.05.
wire('col_5',B,w('R02'),(48.0,41.59),(49.27,40.32),u('R02'),width=.20)
wire('col_4',B,u('L03'),(52.5,42.86),(53.77,44.13),w('L03'),width=.20)
wire('col_3',B,u('L04'),(52.5,45.4),(53.77,46.67),w('L04'),width=.20)
wire('col_2',B,u('L05'),(52.5,47.94),(53.77,49.21),w('L05'),width=.20)
wire('col_1',F,w('R06'),(51.0,51.75),(52.27,50.48),u('R06'),width=.20)
wire('row_1',F,w('R07'),(51.0,54.29),(52.27,53.02),u('R07'),width=.20)
wire('row_2',F,w('R09'),(51.0,59.37),(52.27,58.1),u('R09'),width=.20)
wire('row_3',F,w('R11'),(51.0,64.45),(52.27,63.18),u('R11'),width=.20)
wire('row_4',B,w('R13'),(51.0,69.53),(52.27,68.26),u('R13'),width=.20)
wire('data',F,u('L13'),(53.0,68.26),(54.27,69.53),w('L13'),width=.28)
# J1: T/S common slots are physically isolated and retain their legacy
# orientation-dependent jumper_tip/jumper_sleeve nets. Populate one face.
wire('data',F,u('L13'),(46.25,69.8),(44.40,71.65),(42.597786,71.65),(41.131,73.116786),(41.131,77.516786),width=.28)
# Keep both ring-2 lands isolated as one explicit NC net (never power).
wire('unconnected-(J1-PadR2)',F,(38.131,73.116786),(38.131,77.516786),width=.20)
# Short mirrored connections from each slot to the populated-face bridges.
for slot,net,refs in (((45.806,73.116786),'jumper_tip',('JP1','JP4')),
                      ((45.806,77.516786),'jumper_sleeve',('JP2','JP3'))):
    for ref in refs:
        pt=pin(ref,'1')
        l=F if ref in ('JP1','JP2') else B
        wire(net,l,slot,(slot[0],pt[1]),pt,width=.42)
# Supply approaches the bridge bank around its outboard edge. Its single
# via is to the alternative front-side bridge; it does not bridge JP pads.
vjoin=(51.55,71.45)
p1=pin('JP1','2')
p3=pin('JP3','2')
via('VCC',vjoin)
wire('VCC',B,u('R01'),(48.40,37.78),(47.13,39.05),w('R01'),(42.90,39.05),(42.30,39.65),
     (42.30,70.20),(43.55,71.45),vjoin,(51.55,76.341786),p3,width=.42)
wire('VCC',F,vjoin,(51.55,71.941786),p1,width=.42)
# Ground copper on both faces. Copper is clipped to the carrier profile by KiCad.
for lay in (F,B):
 z=k.ZONE(b);z.SetLayer(lay);z.SetNet(nets['GND'])
 z.SetLocalClearance(k.FromMM(.25));z.SetMinThickness(k.FromMM(.20))
 z.SetPadConnection(k.ZONE_CONNECTION_FULL)
 path=z.Outline();path.NewOutline()
 for x,y in ((34,35),(166,35),(166,117),(34,117)):
    path.Append(round(x*1e6),round(y*1e6))
 b.Add(z)
