#pragma once
#include "slave.hpp"
#include <layer_tap.hpp>
#include <keyboard_hid.hpp>
#ifdef SS44_NKRO_PREVIEW
#include <nkro.hpp>
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
#include "interpret_extensions.hpp"
#if !defined(SS44_TAP_DANCE_PREVIEW) || defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
#error One Shot/Override preview requires Tap Dance cancellation and non-entropy input
#endif
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
#include <combo.hpp>
#include <macro.hpp>
#if !defined(SS44_TAP_DANCE_PREVIEW) || defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
#error Combo/Macro preview requires Tap Dance cancellation and non-entropy input
#endif
#endif
#if defined(SS44_COMBO_MACRO_PREVIEW) && defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW)
#include <keycore/input_extensions_image.hpp>
#endif
#if defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC) && (defined(SS44_LOCAL_CAPTURE_PREVIEW) || defined(SS44_RAM_CONFIG_PREVIEW))
#error Entropy evaluation must not share experimental approval or writable configuration
#endif
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
#include "local_capture.hpp"
#ifdef SS44_OATH_HID_PREVIEW
#include "oath_local_capture.hpp"
#endif
#endif
#if defined(SS44_OATH_HID_PREVIEW) && !defined(SS44_LOCAL_CAPTURE_PREVIEW)
#error OATH HID preview requires local capture
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
#include "conditional_presence_capture.hpp"
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
#include <dance_pipeline.hpp>
#include <dance_table.hpp>
#endif
namespace ss44 {
#ifdef SS44_TAP_DANCE_PREVIEW
constexpr std::size_t DanceCapacity=32;
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
struct InputExtensionDefaults {
	const keycore::ComboRule* combos=nullptr;
	std::size_t comboCount=0;
	std::uint32_t comboTerm=30;
	std::size_t macroKey=KeyCount;
	const keycore::MacroStep* steps=nullptr;
	std::size_t stepCount=0;
};
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
struct InterpretExtensionDefaults {
	const OneShotTrigger* triggers=nullptr;
	std::size_t triggerCount=0;
	const keycore::KeyOverrideRule* rules=nullptr;
	std::size_t ruleCount=0;
};
#endif
class Master {
	struct Resolve { Master* self; keycore::Action operator()(std::size_t i) const{ return self->resolveNormal(i); } };
	struct Emit {
		Master* self;
		void operator()(keycore::Action a,bool down) const{ self->layers_.hold(a.layer,down); self->hid_.apply(a,down); self->queueReport(); }
		void operator()(std::size_t slot,keycore::Action a,bool down) const{ self->emitFromSlot(slot,a,down); }
	};
#ifdef SS44_COMBO_MACRO_PREVIEW
	struct ComboEmit { Master* self; void operator()(keycore::Action a,bool down) const{ self->emitFromSlot(KeyCount,a,down); } };
	struct MacroEmit { Master* self; void operator()(std::size_t slot,keycore::Action a,bool down) const{ self->emitFromSlot(KeyCount+1+slot,a,down); } };
#endif
	std::array<keycore::Debounce,KeysPerSide> debounce_{},physicalDebounce_{};
	std::uint32_t physicalRoutes_=0;
	std::uint8_t inputDebounceMs_=0;
	keycore::Matrix matrix_{MatrixMap.data(),debounce_.data(),Rows,Cols,KeysPerSide};
	std::array<keycore::TapState,KeyCount> states_{};
	keycore::LayerMap layers_;
	keycore::Hid hid_;
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
	InterpretExtensions interpretation_;
#endif
	void emitFromSlot(std::size_t slot,keycore::Action a,bool down){
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		interpretation_.emit(slot,a,down,layers_.activeLayer(),Emit{this});
#else
		(void)slot; Emit{this}(a,down);
#endif
	}
	keycore::Action resolveNormal(std::size_t key){
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		return interpretation_.resolve(layers_,key,[this](std::size_t i){ return rawDance(i).valid(); });
#else
		return layers_.resolve(key);
#endif
	}
#ifdef SS44_NKRO_PREVIEW
	using KeyboardQueue=keycore::NkroReportQueue;
#else
	using KeyboardQueue=keycore::ReportQueue;
#endif
	KeyboardQueue reports_;
	void queueReport(){
#ifdef SS44_NKRO_PREVIEW
		reports_.push(nkroSnapshot());
#else
		reports_.push(report());
#endif
	}
#ifdef SS44_TAP_DANCE_PREVIEW
	const keycore::DanceBinding* bindings_;
	keycore::DanceTable<DanceCapacity> danceTable_;
	bool dynamicDance_=false,bootRestoreOpen_=true;
	keycore::DanceBinding rawDance(std::size_t i) const{ if(dynamicDance_){ return danceTable_.resolve(layers_,i); } if(bindings_){ return bindings_[i]; } return {}; }
	struct ResolveDance { Master* self; keycore::DanceBinding operator()(std::size_t i) const{ const auto result=self->rawDance(i);
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(result.valid()){ self->interpretation_.resolved(i,self->layers_.activeLayer()); }
#endif
		return result; } };
	std::array<keycore::DanceState,KeyCount> dancing_{};
	keycore::DancePipeline<Resolve,ResolveDance,Emit> engine_;
#else
	keycore::TapHold<Resolve,Emit> engine_;
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
	keycore::Combo combo_;
	keycore::MacroPlayer macro_;
	std::array<keycore::MacroStep,64> macroSteps_{};
	std::array<keycore::MacroBinding,8> macroBindings_{};
	std::size_t macroCount_=0,macroBindingCount_=0,macroKey_=KeyCount;
	std::uint64_t comboKeys_=0,macroKeys_=0,macroDown_=0;
	bool macroOnline_=false;
	bool installCombo(const keycore::ComboRule* rules,std::size_t count,std::uint32_t term){
		if(count>16 || (count && !rules)){ return false; }
		std::uint64_t keys=0;
		for(std::size_t i=0;i<count;++i){ if((rules[i].keys>>KeyCount) || (rules[i].layers>>Layers)){ return false; } keys|=rules[i].keys; }
		if(keys&macroKeys_){ return false; }
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(keys&interpretation_.triggerMask()){ return false; }
#endif
		if(!combo_.configure(rules,count,term)){ return false; } comboKeys_=keys; return true;
	}
	bool installMacros(const keycore::MacroBinding* bindings,std::size_t slots,const keycore::MacroStep* steps,std::size_t count){
		auto used=comboKeys_;
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		used|=interpretation_.triggerMask();
#endif
		const auto before=used;
		if(!keycore::validateMacroBindings(bindings,slots,steps,count,KeyCount,used)){ return false; }
		for(std::size_t i=0;i<count;++i){ macroSteps_[i]=steps[i]; }
		for(std::size_t i=0;i<slots;++i){ macroBindings_[i]=bindings[i]; }
		macroCount_=count; macroBindingCount_=slots; macroKeys_=used&~before; macroKey_=KeyCount; return true;
	}
	bool installMacro(std::size_t physical,const keycore::MacroStep* steps,std::size_t count){
		if(!count){ return installMacros(nullptr,0,nullptr,0); }
		if(physical>=KeyCount || count>64){ return false; }
		const keycore::MacroBinding binding{static_cast<std::uint8_t>(physical),static_cast<std::uint8_t>(count)};
		if(!installMacros(&binding,1,steps,count)){ return false; } macroKey_=physical; return true;
	}
	void startMacro(std::size_t physical,std::uint32_t now){
		std::size_t offset=0; for(std::size_t i=0;i<macroBindingCount_;++i){ const auto& b=macroBindings_[i]; if(b.key==physical){ macro_.start(macroSteps_.data()+offset,b.count,now); return; } offset+=b.count; }
	}
	// コンストラクターからのみ実行し、不正な既定値では両機能を無効にする。
	void installDefaults(const InputExtensionDefaults* defaults){
		if(!defaults){ return; }
		if(!installCombo(defaults->combos,defaults->comboCount,defaults->comboTerm) || !installMacro(defaults->macroKey,defaults->steps,defaults->stepCount)){
			installMacro(KeyCount,nullptr,0); installCombo(nullptr,0,30);
		}
	}
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
	std::uint64_t interpretationUsedKeys() const{
		std::uint64_t used=0;
#ifdef SS44_COMBO_MACRO_PREVIEW
		used=comboKeys_|macroKeys_;
#endif
		return used;
	}
	// 起動時の固定評価割当だけを設定し、不正な組合せでは両機能を無効にする。
	void installInterpretDefaults(const InterpretExtensionDefaults* defaults){
		if(!defaults){ return; }
		if(!interpretation_.configureOneShot(defaults->triggers,defaults->triggerCount,interpretationUsedKeys()) || !interpretation_.configureOverride(defaults->rules,defaults->ruleCount)){
			interpretation_.configureOneShot(nullptr,0,0); interpretation_.configureOverride(nullptr,0);
		}
	}
#endif
#if defined(SS44_COMBO_MACRO_PREVIEW) && defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW)
	// 全入力停止と候補の全検証を済ませた同一実行文脈からだけ呼ぶ。
	bool installInputExtensions(const keycore::InputExtensionsConfig& c){
		// 旧割当を先に除去することで、旧Macroと新Comboなどの交換も許容する。
		interpretation_.configureOneShot(nullptr,0,0); installMacro(KeyCount,nullptr,0); installCombo(nullptr,0,30);
		// idleと全入力範囲を検証済み。入力処理を挟まなければ下記の設定条件はすべて成立する。
		if(!(installCombo(c.combos.data(),c.comboCount,c.comboTerm) && (c.macroCount ? installMacros(c.macros.data(),c.macroCount,c.steps.data(),c.stepCount) : installMacro(c.macroKey,c.steps.data(),c.stepCount)) && interpretation_.configureOneShot(c.triggers.data(),c.triggerCount,interpretationUsedKeys()) && interpretation_.configureOverride(c.overrides.data(),c.overrideCount) && engine_.configureTerm(c.tappingTerm) && engine_.configureInterruptPolicy(c.tapOnPress?keycore::TapHoldInterruptPolicy::TapOnPress:keycore::TapHoldInterruptPolicy::HoldOnPress))){ return false; }
		inputDebounceMs_=static_cast<std::uint8_t>(c.debounceMs); return true;
	}
#endif
	bool logicalIdle() const{
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(!interpretation_.idle()){ return false; }
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
		if(!combo_.idle() || macro_.active() || macroDown_){ return false; }
#endif
		return engine_.idle();
	}
	void logicalEvent(keycore::Event e){
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(e.cancel){ interpretation_.cancelPending(); }else{ interpretation_.advance(e.ms); }
		if(interpretation_.trigger(e.key)){
			if(e.cancel){
#ifdef SS44_COMBO_MACRO_PREVIEW
				macro_.cancel(MacroEmit{this});
#endif
				engine_.event(e);
			}else if(e.down && !interpretation_.triggerDown(e.key)){
				engine_.tick(e.ms);
#ifdef SS44_COMBO_MACRO_PREVIEW
				combo_.tick(e.ms,32,[this](keycore::Event event){ engine_.event(event); });
#endif
				engine_.interrupt();
			}
			interpretation_.triggerEvent(e); return;
		}
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
		// 左右通信断でマクロを停止し、物理入力とは別の論理押下だけを解放する。
		const auto bit=std::uint64_t{1}<<e.key;
		if(e.cancel){ macro_.cancel(MacroEmit{this}); }
		else{
			engine_.tick(e.ms);
			bool pressed=combo_.pressed(e.key); if(macroKeys_&bit){ pressed=(macroDown_&bit)!=0; }
			if(e.down && !pressed){ engine_.interrupt(); }
		}
		if(macroKeys_&bit){
			if(e.cancel){ macroDown_&=~bit; engine_.event(e); return; }
			if(e.down && !(macroDown_&bit)){
				// マクロ起動キーも無関係な物理押下として保留Comboを確定する。
				combo_.tick(e.ms,32,[this](keycore::Event event){ engine_.event(event); }); engine_.interrupt();
				if(macroOnline_){ startMacro(e.key,e.ms); }
			}
			if(e.down){ macroDown_|=bit; }else{ macroDown_&=~bit; } return;
		}
		bool forwarded=false;
		combo_.event(e,layers_.activeLayer(),[this,&forwarded](keycore::Event event){ forwarded=true; engine_.event(event); },ComboEmit{this});
		// 解放済みキーの保留中Danceも切断時に破棄する。
		if(e.cancel && !forwarded){ engine_.event(e); }
#else
		engine_.event(e);
#endif
	}
	keycore::SplitMaster<KeysPerSide> link_;
	ScanQuiet quiet_;
#ifdef SS44_APPROVAL_SAVE_PREVIEW
	LocalPhysicalInput<KeysPerSide> entryPhysical_;
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	bool entropyBlocked_=false;
	void (*entropyEdge_)()=nullptr;
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
	ConditionalPresenceCapture conditionalPresence_;
#endif
	void inputEvent(keycore::Event e,bool local){
#ifdef SS44_TAP_DANCE_PREVIEW
		bootRestoreOpen_=false;
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
		if(entropyBlocked_){ if(local && entropyEdge_){ entropyEdge_(); } return; }
#else
		(void)local;
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
		if(!conditionalPresence_.forward(e,local,logicalIdle() && !reports_.front() && hid_.report()==keycore::Report{},[this](keycore::Event event){ logicalEvent(event); })){ return; }
#endif
		logicalEvent(e);
	}
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
#ifdef SS44_OATH_HID_PREVIEW
	OathLocalCapture<KeysPerSide> capture_;
#else
	LocalCapture<KeysPerSide> capture_;
#endif
	LocalPhysicalInput<KeysPerSide> physical_;
#endif
public:
#ifdef SS44_TAP_DANCE_PREVIEW
	Master(const std::array<keycore::Action,KeyCount*Layers>& map,std::uint32_t tappingTerm,std::uint32_t replyTimeout,std::uint32_t linkTimeout,const keycore::DanceBinding* bindings=nullptr,std::uint32_t danceTerm=175
#ifdef SS44_COMBO_MACRO_PREVIEW
		,const InputExtensionDefaults* extensions=nullptr
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		,const InterpretExtensionDefaults* interpretationDefaults=nullptr
#endif
	):layers_(map.data(),KeyCount,Layers),bindings_(bindings),engine_(states_.data(),dancing_.data(),KeyCount,tappingTerm,danceTerm,Resolve{this},ResolveDance{this},Emit{this}),link_(KeysPerSide,replyTimeout,linkTimeout,0,false,true){
#ifdef SS44_COMBO_MACRO_PREVIEW
		installDefaults(extensions);
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		installInterpretDefaults(interpretationDefaults);
#endif
	}
#else
	Master(const std::array<keycore::Action,KeyCount*Layers>& map,std::uint32_t tappingTerm,std::uint32_t replyTimeout,std::uint32_t linkTimeout):layers_(map.data(),KeyCount,Layers),engine_(states_.data(),KeyCount,tappingTerm,Resolve{this},Emit{this}),link_(KeysPerSide,replyTimeout,linkTimeout){}
#endif
	Master(const Master&)=delete;
	Master& operator=(const Master&)=delete;
#if defined(SS44_COMBO_MACRO_PREVIEW) && defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW)
	// 内部処理専用。呼出し側の候補領域に設定だけを取得し、実行状態は含めない。
	void captureInputExtensions(keycore::InputExtensionsConfig& c) const{
		c.comboCount=combo_.ruleCount(); c.comboTerm=combo_.term(); c.stepCount=macroCount_; c.macroKey=64; c.macroCount=0;
		if(macroCount_ && macroKey_<KeyCount){ c.macroKey=macroKey_; }else if(macroCount_){ c.macroCount=macroBindingCount_; for(std::size_t i=0;i<c.macroCount;++i){ c.macros[i]=macroBindings_[i]; } }
		c.triggerCount=interpretation_.triggerCount(); c.overrideCount=interpretation_.ruleCount(); c.tappingTerm=engine_.configuredTerm(); c.debounceMs=inputDebounceMs_; c.tapOnPress=engine_.interruptPolicy()==keycore::TapHoldInterruptPolicy::TapOnPress;
		for(std::size_t i=0;i<c.comboCount;++i){ c.combos[i]=combo_.rules()[i]; }
		for(std::size_t i=0;i<c.stepCount;++i){ c.steps[i]=macroSteps_[i]; }
		for(std::size_t i=0;i<c.triggerCount;++i){ c.triggers[i]=interpretation_.triggers()[i]; }
		for(std::size_t i=0;i<c.overrideCount;++i){ c.overrides[i]=interpretation_.rules()[i]; }
	}
	// 呼出し側が現行承認キー・世代・排他を保証する。同一実行文脈で全候補を検査後に一括反映する。
	bool applyInputExtensions(const keycore::InputExtensionsConfig& c,std::uint64_t reserved,std::uint32_t now,bool allowed,bool remoteReleased){
		reserved|=ConfigEntryKeys|ConfigApprovalKeys;
		if(!allowed || !inputsReleased(now,remoteReleased) || !keycore::validateInputExtensions(c,KeyCount,Layers,reserved)){ return false; }
		return installInputExtensions(c);
	}
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
	bool configureOneShot(const OneShotTrigger* triggers,std::size_t count,std::uint32_t now,bool allowed,bool remoteReleased){
		if(!allowed || !inputsReleased(now,remoteReleased)){ return false; }
		return interpretation_.configureOneShot(triggers,count,interpretationUsedKeys());
	}
	bool configureOverride(const keycore::KeyOverrideRule* rules,std::size_t count,std::uint32_t now,bool allowed,bool remoteReleased){ return allowed && inputsReleased(now,remoteReleased) && interpretation_.configureOverride(rules,count); }
	void cancelOneShot(){ interpretation_.cancelPending(); }
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
	// 評価用の信頼済み設定入口。物理承認済みかつ全入力停止時だけ変更する。
	bool configureCombo(const keycore::ComboRule* rules,std::size_t count,std::uint32_t term,std::uint32_t now,bool allowed,bool remoteReleased){ return allowed && inputsReleased(now,remoteReleased) && installCombo(rules,count,term); }
	bool configureMacro(std::size_t physical,const keycore::MacroStep* steps,std::size_t count,std::uint32_t now,bool allowed,bool remoteReleased){ return allowed && inputsReleased(now,remoteReleased) && installMacro(physical,steps,count); }
	// USB世代失効・切断時は次の再接続までマクロの開始を禁止する。
	void macroConnection(bool online){ macroOnline_=online; if(!online){ macro_.cancel(MacroEmit{this}); } }
	void tickMacro(std::uint32_t now,bool ready){
		if(!macroOnline_){ return; }
#ifdef SS44_FIDO_LOCAL_PRESENCE
		if(conditionalPresence_.pending()){ return; }
#endif
		macro_.tick(now,ready && !reports_.front(),MacroEmit{this});
	}
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
	// 信頼済みの設定処理からのみ呼び出し、許可・入力停止を同時に検査する。
	std::size_t danceCount() const{ return danceTable_.count(); }
	bool exportDanceImage(const keycore::DynamicKeymap& map,std::uint8_t* image,std::size_t size) const{
		if(map.keys()!=KeyCount || map.layers()!=Layers || (bindings_ && !dynamicDance_)){ return false; }
		return danceTable_.save(map,BoardId,image,size);
	}
	// 保存予約で全検証済みのKCTDと現在の割当を比較する。
	bool matchesDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* image,std::size_t size) const{
		return map.keys()==KeyCount && map.layers()==Layers && (!bindings_ || dynamicDance_) && danceTable_.matchesCaptured(map,BoardId,image,size);
	}
	// 起動時の信頼済み復元専用。走査・入力開始後は通常の設定許可を必要とする。
	bool restoreConfigurationAtBoot(keycore::DynamicKeymap& map,const std::uint8_t* keymap,std::size_t keymapSize,const std::uint8_t* dance,std::size_t danceSize){
		if(!bootRestoreOpen_ || bindings_ || map.keys()!=KeyCount || map.layers()!=Layers || !keycore::validateKeymapImage(map,BoardId,keymap,keymapSize)){ return false; }
		std::size_t count=0;
		if(!keycore::validateDanceImage(map,BoardId,dance,danceSize,DanceCapacity,count)){ return false; }
		// 同一実行文脈の不変画像を両方検証済み。入力処理を挟まずに反映する。
		if(!danceTable_.apply(map,BoardId,dance,danceSize,true,true) || !keycore::loadKeymap(map,BoardId,keymap,keymapSize)){ return false; }
		dynamicDance_=true; bootRestoreOpen_=false; return true;
	}
	// 稼働中は新鮮な入力停止証拠と信頼済み設定許可を要求し、KCKM/KCTDを検証して一括反映する。
	bool applyConfigurationImage(keycore::DynamicKeymap& map,const std::uint8_t* keys,std::size_t keySize,const std::uint8_t* dance,std::size_t danceSize,std::uint32_t now,bool allowed,bool remoteReleased){
		if(!allowed || bindings_ || map.keys()!=KeyCount || map.layers()!=Layers || !inputsReleased(now,remoteReleased) || !keycore::validateKeymapImage(map,BoardId,keys,keySize)){ return false; }
		std::size_t count=0;
		if(!keycore::validateDanceImage(map,BoardId,dance,danceSize,DanceCapacity,count)){ return false; }
		// 同一実行文脈の不変画像を使い、二つの反映の間に入力処理を挟まない。
		if(!danceTable_.apply(map,BoardId,dance,danceSize,true,true) || !keycore::loadKeymap(map,BoardId,keys,keySize)){ return false; }
		dynamicDance_=true; bootRestoreOpen_=false; return true;
	}
#if defined(SS44_COMBO_MACRO_PREVIEW) && defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW)
	// 起動時と稼働中ともに全3種類の設定を検査し、途中で入力処理を挟まずに反映する。
	bool restoreCompactConfigurationAtBoot(keycore::DynamicKeymap& map,const std::uint8_t* keys,std::size_t keySize,const std::uint8_t* dance,std::size_t danceSize,const keycore::InputExtensionsConfig& c,std::uint64_t reserved){
		if(!logicalIdle() || !keycore::validateInputExtensions(c,KeyCount,Layers,reserved|ConfigEntryKeys|ConfigApprovalKeys)){ return false; }
		return restoreConfigurationAtBoot(map,keys,keySize,dance,danceSize) && installInputExtensions(c);
	}
	bool applyCompactConfigurationImage(keycore::DynamicKeymap& map,const std::uint8_t* keys,std::size_t keySize,const std::uint8_t* dance,std::size_t danceSize,const keycore::InputExtensionsConfig& c,std::uint64_t reserved,std::uint32_t now,bool allowed,bool remoteReleased){
		if(!allowed || !keycore::validateInputExtensions(c,KeyCount,Layers,reserved|ConfigEntryKeys|ConfigApprovalKeys)){ return false; }
		return applyConfigurationImage(map,keys,keySize,dance,danceSize,now,allowed,remoteReleased) && installInputExtensions(c);
	}
#endif
	bool restoreConfigurationBeforeInput(keycore::DynamicKeymap& map,const std::uint8_t* keys,std::size_t keySize,const std::uint8_t* dance,std::size_t danceSize){ return restoreConfigurationAtBoot(map,keys,keySize,dance,danceSize); }
	bool applyDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* image,std::size_t size,std::uint32_t now,bool allowed,bool remoteReleased){
		if(map.keys()!=KeyCount || map.layers()!=Layers || !danceTable_.apply(map,BoardId,image,size,allowed,inputsReleased(now,remoteReleased))){ return false; }
		dynamicDance_=true; return true;
	}
#endif
	// 物理側の時間は信頼済みボード走査から指定する。通常側の設定とは分離する。
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,std::uint32_t physicalDelay,Select select,Read read,End end){
		// 捕捉の開始・終了を挟んでも、一つの物理押下の判定時間を途中で変更しない。
		bool fixed=false;
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
		fixed=capture_.requested();
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
		fixed=fixed || conditionalPresence_.active();
#endif
		auto policy=[&](std::size_t key,bool raw,std::uint32_t t){
			physicalDebounce_[key].update(raw,t,physicalDelay);
			const auto bit=std::uint32_t{1}<<key; const auto& normal=debounce_[key];
			if(raw && !normal.candidate && !normal.stable){ if(fixed){ physicalRoutes_|=bit; }else{ physicalRoutes_&=~bit; } }
			if(physicalRoutes_&bit){ return physicalDelay; } return delay;
		};
#ifdef SS44_TAP_DANCE_PREVIEW
		bootRestoreOpen_=false;
		link_.tick(now,[&](keycore::Event e){ inputEvent(e,false); });
#endif
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
		capture_.begin(now);
		matrix_.scanWithPolicy(now,select,read,end,policy,[&](keycore::Event e){ if(capture_.forward(e)){ inputEvent(e,true); } });
		physical_.capture(now,physicalDebounce_);
		LocalPhysicalSample sample;
		if(!physical_.take(sample)){ physical_.reset(); }else{
			// 通常出力が未解放の間は新しい捕捉を開始しない。承認には物理側の値だけを公開する。
			for(std::size_t i=0;i<debounce_.size();++i){ if(debounce_[i].stable){ sample.stable|=std::uint32_t{1}<<i; } }
			if(!capture_.finish(sample)){ physical_.reset(); }else{ physical_.capture(now,physicalDebounce_); }
		}
#else
		matrix_.scanWithPolicy(now,select,read,end,policy,[&](keycore::Event e){ inputEvent(e,true); });
#endif
		quiet_.sample(now,physicalDelay,physicalDebounce_);
#ifdef SS44_APPROVAL_SAVE_PREVIEW
		entryPhysical_.capture(now,physicalDebounce_);
#endif
	}
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end){ scan(now,inputDebounceMs_?inputDebounceMs_:delay,delay,select,read,end); }
	std::uint8_t inputDebounceMs() const{ return inputDebounceMs_; }
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
	// 信頼済みの承認待ち制御からのみ指定する。0は新規捕捉の停止とし、捕捉済みキーの解放は継続して消費する。
	void requestLocalCapture(std::uint32_t mask){
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(mask){ cancelOneShot(); }
#endif
		physical_.reset(); capture_.request(mask);
	}
	// 左側の実走査が完了した直後にだけ取得し、承認処理へ渡す。
	bool takeLocalPhysical(std::uint32_t now,LocalPhysicalSample& out){
		out={}; LocalPhysicalSample candidate;
#ifdef SS44_OATH_HID_PREVIEW
		if(capture_.oathMask()){ return false; }
#endif
		if(!physical_.take(candidate) || now-candidate.now>5u){ return false; }
		out=candidate; return true;
	}
#ifdef SS44_OATH_HID_PREVIEW
	// OTP捕捉は通常承認のサンプルと分離し、同じ走査を両方に渡さない。
	bool requestOathCapture(std::uint32_t mask){
#ifdef SS44_FIDO_LOCAL_PRESENCE
		if(conditionalPresence_.active()){ mask=0; }
#endif
		physical_.reset();
		return capture_.requestOath(mask);
	}
	bool oathCaptureActive(std::uint32_t mask) const{ return mask && capture_.oathMask()==mask; }
	bool takeOathPhysical(std::uint32_t now,LocalPhysicalSample& out){
		out={}; LocalPhysicalSample sample;
		if(!capture_.oathMask() || !physical_.take(sample) || now-sample.now>5u){ return false; }
		out=sample; return true;
	}
	unsigned oathLayer() const{ return layers_.activeLayer(); }
	bool oathLogicalIdle() const{ return logicalIdle() && !reports_.front() && report()==keycore::Report{}; }
#endif
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
	void beginConditionalPresence(std::uint32_t mask){
#ifdef SS44_OATH_HID_PREVIEW
		requestOathCapture(0);
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		if(mask){ cancelOneShot(); }
#endif
		conditionalPresence_.begin(mask);
	}
	void phaseConditionalPresence(bool armed,bool complete){ conditionalPresence_.phase(armed,complete); }
	bool conditionalPresenceFailed() const{ return conditionalPresence_.failed(); }
	std::uint32_t conditionalPresenceSeen() const{ return conditionalPresence_.seen(); }
	void endConditionalPresence(bool accepted,bool replaySafe){ conditionalPresence_.end(accepted,replaySafe,[this](keycore::Event event){ logicalEvent(event); }); }
	// 現在の左側実走査の証拠だけを返す。右側・論理入力を含めない。
	bool localPresenceSample(std::uint32_t now,LocalPhysicalSample& out) const{
		out={}; if(!quiet_.fresh(now)){ return false; }
		for(std::size_t i=0;i<physicalDebounce_.size();++i){ const auto bit=std::uint32_t{1}<<i; if(physicalDebounce_[i].candidate){ out.raw|=bit; } if(physicalDebounce_[i].stable){ out.stable|=bit; } }
		out.now=quiet_.sampleTime(); return true;
	}
#endif
#ifdef SS44_APPROVAL_SAVE_PREVIEW
	bool takeEntryPhysical(std::uint32_t now,LocalPhysicalSample& out){ out={}; LocalPhysicalSample s; if(!entryPhysical_.take(s) || now-s.now>5u){ return false; } out=s; return true; }
	bool localRawMask(std::uint32_t now,std::uint32_t& mask) const{
		mask=0; if(!quiet_.fresh(now)){ return false; }
		for(std::size_t i=0;i<physicalDebounce_.size();++i){ if(physicalDebounce_[i].candidate){ mask|=std::uint32_t{1}<<i; } }
		return true;
	}
#endif
	bool poll(std::uint32_t now,Frame& request){ return link_.poll(now,request); }
	bool receive(const Frame& frame,std::uint32_t now){ return link_.receive(frame,now,[&](keycore::Event e){ inputEvent(e,false); }); }
	void remote(keycore::Event e){ if(e.key>=KeysPerSide && e.key<KeyCount){ inputEvent(e,false); } }
	void tick(std::uint32_t now){
#ifdef SS44_TAP_DANCE_PREVIEW
		bootRestoreOpen_=false;
#endif
		link_.tick(now,[&](keycore::Event e){ inputEvent(e,false); });
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
		if(entropyBlocked_){ return; }
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
		if(conditionalPresence_.pending()){ return; }
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		interpretation_.advance(now);
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
		combo_.tick(now,layers_.activeLayer(),[this](keycore::Event event){ engine_.event(event); });
#endif
		engine_.tick(now);
	}
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	// 通常入力と承認処理から独立した信頼済み専用モードだけが呼ぶ。
	bool beginEntropyInput(std::uint32_t now,bool remoteReleased,void (*edge)()){
		if(entropyBlocked_ || !edge || !inputsReleased(now,remoteReleased)){ return false; }
		entropyBlocked_=true; entropyEdge_=edge; return true;
	}
	bool entropyBlocked() const{ return entropyBlocked_; }
	bool localEntropyReleased(std::uint32_t now) const{ return quiet_.released(now); }
	// 右側の解放証拠は入力復帰にだけ使い、乱数源には使用しない。
	bool finishEntropyInput(std::uint32_t now,bool remoteReleased){
		if(!entropyBlocked_ || !inputsReleased(now,remoteReleased)){ return false; }
		entropyEdge_=nullptr; entropyBlocked_=false; return true;
	}
#endif
	// 左側の生入力・デバウンス・両側のキー処理・未送信レポートを検査する。
	// 右側の状態鮮度とUSB IN完了は呼出し側が保証する。設定許可そのものではない。
	bool inputsReleased(std::uint32_t now,bool remoteReleased) const{
		if(!quiet_.released(now) || !remoteReleased || reports_.front() || !(hid_.report()==keycore::Report{})){ return false; }
		if(!logicalIdle()){ return false; }
		for(const auto& state:debounce_){ if(state.candidate || state.stable){ return false; } }
		for(const auto& state:states_){ if(state.down || state.held){ return false; } }
		return true;
	}
	keycore::Report report() const{ auto r=hid_.report();
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		r.mods=interpretation_.reportMods(r.mods);
#endif
		return r;
	}
#ifdef SS44_NKRO_PREVIEW
	keycore::NkroReport nkroSnapshot() const{ auto r=keycore::nkroReport(hid_);
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
		r[0]=interpretation_.reportMods(r[0]);
#endif
		return r;
	}
#endif
	KeyboardQueue& reports(){ return reports_; }
};
}
