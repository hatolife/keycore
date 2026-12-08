#pragma once
#include "oath_scan.hpp"
namespace ss44 {
// 保護StoreとSecure Managerの成立後に使用する周期制御。依存先は同じ長寿命のインスタンスを共有する。
// 本体の単一実行文脈で、承認要求後の走査前・全入力処理後・通常HID送信前の順に呼ぶ。
template<std::size_t Capacity,class Master,class Service,class Session> class OathCycle {
	Master& master_;
	Service& service_;
	Session& session_;
	keycore::OathKeyBindings<Capacity> bindings_;
	OathScan scan_;
	keycore::OathPhysicalContext context_{};
	std::uint64_t usbGeneration_=0;
	bool prepared_=false,usbKnown_=false;
	void cancelCapture(){ prepared_=false; master_.requestOathCapture(0); service_.cancelPhysicalInput(); scan_=OathScan{}; context_={}; }
	// 切断を経ず世代が変化する場合も、以前の認証・解除を復活させない。
	bool observeUsb(std::uint64_t generation){
		if(usbKnown_ && generation==usbGeneration_){ return generation!=0; }
		if(usbKnown_ || !generation){ reset(); usbKnown_=true; usbGeneration_=generation; return false; }
		usbKnown_=true; usbGeneration_=generation; return true;
	}
public:
	OathCycle(Master& master,Service& service,Session& session):master_(master),service_(service),session_(session){}
	OathCycle(const OathCycle&)=delete;
	OathCycle& operator=(const OathCycle&)=delete;
	// USB世代変更・本体停止時は共有認証と両解除鍵も失効させる。USB再接続はSecure再開前に観測する。
	// 全解放の配送が済むまで通常出力を再開しない。
	void reset(){ cancelCapture(); session_.cancel(); service_.connectionChanged(); bindings_.clear(); usbKnown_=false; }
	bool blocked() const{ return session_.blocked(); }
	// GET_REPORTは配送や全解放を代替しない。信頼済みUSB世代を毎回確認して通常画像だけを公開する。
	template<class ReadNormal> std::uint16_t getReport(std::uint64_t usb,std::uint8_t* out,std::uint16_t capacity,ReadNormal readNormal){
		if(!observeUsb(usb) || blocked() || !out || !capacity){ return 0; }
		return readNormal(out,capacity);
	}
	// 同期は全入力解放時だけ行う。既存の有効割当の確認では保存庫を再読込しない。
	template<class Clock,class UsbNow,class Eligible,class Remote> void beforeScan(std::uint32_t now,std::uint32_t reserved,Clock clock,UsbNow usbNow,Eligible eligible,Remote remote){
		if(prepared_){ cancelCapture(); }
		if(!observeUsb(usbNow())){ cancelCapture(); return; }
		service_.poll();
		const auto idle=[&](){ return eligible() && usbNow() && !session_.blocked() && remote()==keycore::SplitReleaseState::Released && master_.inputsReleased(clock(),true); };
		const bool synced=service_.syncPhysicalBindings(bindings_,idle);
		const auto context=service_.physicalCaptureContext(usbNow(),bindings_.generation(),master_.oathLayer());
		if(!(context_==context)){ cancelCapture(); context_=context; }
		const bool live=synced && eligible() && context.connection && context.lease && context.fido && context.generation && remote()!=keycore::SplitReleaseState::Unavailable;
		scan_.beforeScan(master_,service_,bindings_,session_,now,reserved,live); prepared_=true;
	}
	// 同じ走査の後だけ取得する。世代変更があればデバウンス途中の押下も破棄する。
	template<class Clock,class UsbNow,class Eligible,class Remote> bool afterScan(Clock clock,UsbNow usbNow,Eligible eligible,Remote remote){
		if(!observeUsb(usbNow()) || !prepared_){ cancelCapture(); return false; }
		prepared_=false;
		const auto live=[&](){ return eligible() && context_==service_.physicalCaptureContext(usbNow(),bindings_.generation(),master_.oathLayer()); };
		if(!live()){ cancelCapture(); return false; }
		return scan_.afterScan(master_,service_,bindings_,session_,clock,usbNow,live,remote);
	}
	// 利用不能な周期でも呼び、残存HID転送を解放する。通常送信とマクロ送信の直前に検査する。
	template<class Clock,class UsbNow,class Eligible,class Remote> bool allowNormalReport(Clock clock,UsbNow usbNow,Eligible eligible,Remote remote){
		if(prepared_){ cancelCapture(); }
		const bool online=observeUsb(usbNow());
		const bool ready=scan_.allowNormalReport(master_,service_,bindings_,session_,clock,usbNow,eligible,remote);
		return online && ready;
	}
};
}
