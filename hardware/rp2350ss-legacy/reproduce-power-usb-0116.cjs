// 0116: 電源・USB接続の比較試験を再現する。現行PCBを上書きしない。
const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
const key=process.argv[2]||"power",names={power:"0116-020-power-link-priority-trial",usb:"0116-053-usb-inner-priority-trial",bridge:"0116-056-usb-power-bridge-trial"};
if(!Object.hasOwn(names,key))throw Error("expected power/usb/bridge");
const C=read(names[key]+".json"),options=C.options||{protectCrystal:true,wideEndpoints:true,wideLocalOnly:true,clockLocalOrder:C.clockOrder,earlyPowerLinks:C.links};
const R=routeModel(C.model,null,0,read("routing-priority.json"),true,options);
for(const k of ["tracks","vias","connectionGroups"])if(JSON.stringify(R[k])!==JSON.stringify(C.route[k]))throw Error("reproduction mismatch "+k);
fs.writeFileSync(path.join(p,names[key]+".reproduced.json"),JSON.stringify({model:C.model,options,route:R})+"\n");
