#pragma once
#include <cstdint>
namespace keycore {
enum class ManagerMode : std::uint8_t { Restricted, Basic, Secure, Paired };
enum class ManagerTransport : std::uint8_t { Http, ConfigHid, VerifiedHttps, PairedEncrypted };
enum class ManagerOperation : std::uint8_t {
	PublicInfo, ReadKeymap, ApplyKeymap, SaveKeymap, OwnerAuthenticate,
	ReadPasskeys, EditPasskeyMetadata, DeletePasskey, ReadOtpCode, EditOtp,
	ExportBackup, ImportBackup, ChangeOwnerAuthentication, FactoryReset,
	RegisterClient, RevokeClient, ReadPassword, EditPassword,
	ExportFidoKey, ReadOtpSeed, RawCtap,
	SynchronizeOtpTime, ReadOtpCodeFresh, RequestOtpHid, RequestOtpHidFresh,
	RegisterOtp, DeleteOtp, ChangeOtpPolicy, SupplementEntropy, CaptureEntropy, ChangeProtectedSetting, UnlockVault, ReadOtpMetadata, SetOtpBinding, UnlockOtpFeature,
	AssociateRecoveryDevice, ImportPasskeyMetadata, RecheckPasskeyMetadata, ExportHistoryBackup
};
enum class ManagerSettingApproval : std::uint8_t { Session, Physical, Reauthenticate, Both };
// 保護設定から読み込む固定ポリシー。未検証の要求本文を使用しない。
struct ManagerSettingPolicy {
	bool physicalEnabled=true;
	ManagerSettingApproval apply=ManagerSettingApproval::Physical, save=ManagerSettingApproval::Physical;
};
// Basicの通信経路はビルド側で一つだけ選択する。製品の既定はHTTPとする。
struct ManagerCapabilities { bool basic=false, secure=false, paired=false; ManagerTransport basicTransport=ManagerTransport::Http; };
// 内部の通信・認証・物理入力処理が生成する証拠。HTTP本文やHID要求を直接変換してはならない。
struct ManagerEvidence {
	ManagerTransport transport=ManagerTransport::Http;
	bool owner=false, freshOperationAuth=false, physicalApproval=false, pairedScope=false;
	std::uint32_t generation=0;
};
// 通信・本人確認・操作の実行から独立した入場判定。セッション・再認証の対象拘束と消費は呼出し側の責務とする。
class ManagerAccess {
	const ManagerCapabilities caps_;
	const ManagerSettingPolicy settings_;
	ManagerMode mode_=ManagerMode::Restricted;
	std::uint32_t generation_=1;
	void invalidate(){ if(generation_){ ++generation_; } }
	bool supported(ManagerMode mode) const{
		switch(mode){
		case ManagerMode::Restricted: return true;
		case ManagerMode::Basic: return caps_.basic && (caps_.basicTransport==ManagerTransport::Http || caps_.basicTransport==ManagerTransport::ConfigHid);
		case ManagerMode::Secure: return caps_.secure;
		case ManagerMode::Paired: return caps_.paired;
		}
		return false;
	}
	bool settingWrite(ManagerOperation op,const ManagerEvidence& e) const{
		auto approval=settings_.save;
		if(op==ManagerOperation::ApplyKeymap){ approval=settings_.apply; }
		switch(approval){
		case ManagerSettingApproval::Session:
		case ManagerSettingApproval::Physical:
		case ManagerSettingApproval::Reauthenticate:
		case ManagerSettingApproval::Both: break;
		default: return false;
		}
		if(mode_==ManagerMode::Basic){
			return settings_.physicalEnabled && e.physicalApproval && (approval==ManagerSettingApproval::Session || approval==ManagerSettingApproval::Physical);
		}
		if(!e.owner){ return false; }
		if(settings_.physicalEnabled && !e.physicalApproval){ return false; }
		switch(approval){
		case ManagerSettingApproval::Session: return true;
		case ManagerSettingApproval::Physical: return settings_.physicalEnabled && e.physicalApproval;
		case ManagerSettingApproval::Reauthenticate: return e.freshOperationAuth;
		case ManagerSettingApproval::Both: return settings_.physicalEnabled && e.physicalApproval && e.freshOperationAuth;
		}
		return false;
	}
public:
	explicit ManagerAccess(ManagerCapabilities caps,ManagerSettingPolicy settings={}):caps_(caps),settings_(settings){}
	ManagerMode mode() const{ return mode_; }
	std::uint32_t generation() const{ return generation_; }
	void stop(){ mode_=ManagerMode::Restricted; invalidate(); }
	void connectionChanged(){ stop(); }
	// モード選択は信頼された物理操作経路からだけ呼ぶ。停止は常に許可する。
	bool select(ManagerMode mode,bool physical){
		if(mode==ManagerMode::Restricted){ stop(); return true; }
		if(!physical || !generation_ || !supported(mode)){ return false; }
		invalidate(); if(!generation_){ mode_=ManagerMode::Restricted; return false; }
		mode_=mode; return true;
	}
	bool admit(ManagerOperation op,const ManagerEvidence& e) const{
		if(!generation_ || e.generation!=generation_){ return false; }
		switch(mode_){
		case ManagerMode::Restricted: return false;
		case ManagerMode::Basic:
			if(e.transport!=caps_.basicTransport){ return false; }
			switch(op){
			case ManagerOperation::PublicInfo:
			case ManagerOperation::ReadKeymap: return true;
			case ManagerOperation::SupplementEntropy: return e.transport==ManagerTransport::Http;
			case ManagerOperation::ApplyKeymap:
			case ManagerOperation::SaveKeymap: return settingWrite(op,e);
			default: return false;
			}
		case ManagerMode::Secure:
			if(e.transport!=ManagerTransport::VerifiedHttps){ return false; }
			switch(op){
			case ManagerOperation::PublicInfo:
			case ManagerOperation::ReadKeymap:
			case ManagerOperation::OwnerAuthenticate:
			case ManagerOperation::SupplementEntropy: return true;
			case ManagerOperation::ApplyKeymap:
			case ManagerOperation::SaveKeymap: return settingWrite(op,e);
			case ManagerOperation::ReadPasskeys:
			case ManagerOperation::EditPasskeyMetadata:
			case ManagerOperation::ReadOtpMetadata:
			case ManagerOperation::ReadOtpCode: return e.owner;
			case ManagerOperation::RequestOtpHid: return e.owner && e.physicalApproval;
			case ManagerOperation::SetOtpBinding:
			case ManagerOperation::UnlockOtpFeature:
			case ManagerOperation::RequestOtpHidFresh: return e.owner && e.freshOperationAuth && e.physicalApproval;
			case ManagerOperation::ReadPassword:
			case ManagerOperation::EditOtp:
			case ManagerOperation::SynchronizeOtpTime:
			case ManagerOperation::ReadOtpCodeFresh:
			case ManagerOperation::RegisterOtp:
			case ManagerOperation::DeleteOtp:
			case ManagerOperation::ChangeOtpPolicy:
			case ManagerOperation::EditPassword:
			case ManagerOperation::ExportBackup:
			case ManagerOperation::ExportHistoryBackup:
			case ManagerOperation::ChangeProtectedSetting:
			case ManagerOperation::UnlockVault:
			case ManagerOperation::ChangeOwnerAuthentication:
			case ManagerOperation::RegisterClient:
			case ManagerOperation::RevokeClient: return e.owner && e.freshOperationAuth;
			case ManagerOperation::RecheckPasskeyMetadata:
			case ManagerOperation::ImportPasskeyMetadata:
			case ManagerOperation::AssociateRecoveryDevice:
			case ManagerOperation::DeletePasskey:
			case ManagerOperation::ImportBackup:
			case ManagerOperation::FactoryReset: return e.owner && e.freshOperationAuth && e.physicalApproval;
			default: return false;
			}
		case ManagerMode::Paired:
			if(e.transport!=ManagerTransport::PairedEncrypted || !e.pairedScope){ return false; }
			return op==ManagerOperation::ReadOtpCode || op==ManagerOperation::ReadPassword;
		}
		return false;
	}
};
}
