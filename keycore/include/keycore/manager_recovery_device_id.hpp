#pragma once
#include <keycore/recovery_device_id.hpp>
#include <keycore/manager_owner_session.hpp>
#include <keycore/manager_http_peer.hpp>
namespace keycore {
// 認証済み台帳取得専用。HTTP要求本文からIDを受け取らず、信頼済みStoreを読み取る。
// permitは同じUSB/TLS接続と保護保存の読取り排他を検査する。応答配送・永続化前の再検査は呼出し側の責務。
template<class Store,class Clock,class Permit> bool readRecoveryDeviceIdForInventory(RecoveryDeviceId& out,ManagerAccess& access,ManagerOwnerSession& owner,ManagerHttpPeer peer,Store& store,Clock now,Permit permit){
	out={};
	auto eligible=[&](){ return owner.usesAccess(access) && peer.connection && peer.channel && peer.usbManagement && peer.transport==ManagerTransport::VerifiedHttps && permit(peer) && access.mode()==ManagerMode::Secure && peer.generation==access.generation(); };
	if(!eligible() || !owner.admit(peer.channel,ManagerOperation::ReadPasskeys,0,false,now())){ return false; }
	const auto session=owner.sessionId(peer.channel,now());
	if(!session){ return false; }
	return loadRecoveryDeviceId(out,store,[&](){ return eligible() && owner.sessionId(peer.channel,now())==session; });
}
}
