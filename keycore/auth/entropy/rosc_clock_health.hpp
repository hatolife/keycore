#pragma once
namespace keycore {
// RP2040の評価構成ではREFをXOSC、SYSをREFまたは内部PLL/XOSCに限定する。
// CTRLとSELECTEDが不一致の切替中、外部クロック、ROSC駆動、異常な選択値を拒否する。
// この検査はクロック構成の制約であり、エントロピー量を保証しない。
inline bool roscClockUsable(bool enabled,bool stable,bool badWrite,unsigned refSource,unsigned refSelected,unsigned sysSource,unsigned sysAux,unsigned sysSelected){
	if(!enabled || !stable || badWrite || refSource!=2 || refSelected!=4){ return false; }
	if(sysSource==0){ return sysSelected==1; }
	if(sysSource!=1 || sysSelected!=2){ return false; }
	return sysAux==0 || sysAux==1 || sysAux==3;
}
}
