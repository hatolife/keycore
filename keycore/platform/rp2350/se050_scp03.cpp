#include "se050_scp03.hpp"
#include <new>
extern "C" {
#include "nxp/scp03_crypto.h"
#include <nxScp03_Apis.h>
#include <se05x_tlv.h>
#include <fsl_sss_se05x_scp03.h>
}

#if !SSS_HAVE_APPLET_SE05X_C || !SSS_HAVE_SE05X_VER_03_XX || !SSS_HAVE_SE05X_AUTH_AESKEY || !SSS_HAVE_SCP_SCP03_SSS
#error NXP C1 evaluation profile only
#endif

namespace keycore {
namespace {
using Byte=std::uint8_t;
bool nonempty(const Byte* bytes,std::size_t n){
	Byte bits=0;
	for(std::size_t i=0;i<n;++i){ bits|=bytes[i]; }
	return bits!=0;
}
}

struct Se050AesSession::State {
	kc_scp_host host{};
	Se05xSession_t app{};
	NXSCP03_DynCtx_t dyn{};
	Se050AesSession& owner;
	unsigned phase=0,commands=0;
	explicit State(Se050AesSession& session):owner(session){}

	// TAG_SESSION_IDと内側のAPDUはNXPの変換結果を使う。短い1フレームだけを許可する。
	bool process(const tlvHeader_t& header,Byte* data,std::size_t length,Byte* out,std::size_t cap,std::size_t& n){
		SecretBuffer<128> request;
		auto* tx=request.data();
		tlvHeader_t outer{};
		std::size_t used=request.size()-6;
		if(!data || length>43 || !app.hasSession){ return false; }
		const bool secure=phase==2;
		const auto transform=secure?se05x_Transform_scp:se05x_Transform;
		if(transform(&app,&header,data,length,&outer,tx+5,&used,0)!=SM_OK ||
			used<17 || used>request.size()-6 || outer.hdr[0]!=0x80 || outer.hdr[1]!=5 || outer.hdr[2] || outer.hdr[3] ||
			tx[5]!=0x10 || tx[6]!=8 || !std::equal(app.value,app.value+8,tx+7) ||
			tx[15]!=0x41 || tx[16]!=used-12 || (secure && tx[17]!=0x84)){ return false; }
		std::copy_n(outer.hdr,4,tx);
		tx[4]=static_cast<Byte>(used);
		tx[5+used]=0;
		return owner.send(tx,6+used,out,cap,n);
	}
	// ここを通せるのはNXPの認証開始と相互認証の2要求だけ。再送・順序の飛越しは認めない。
	static smStatus_t handshake(Se05xSession_t* session,const tlvHeader_t* hdr,Byte* data,std::size_t length,
		Byte* out,std::size_t* n,Byte hasLe){
		auto& s=*static_cast<State*>(session->conn_ctx);
		if(&s.app!=session || !hdr || !out || !n || hasLe || s.phase>1 || hdr->hdr[3]){ return SM_NOT_OK; }
		const auto& h=hdr->hdr;
		const auto cap=*n;
		if(!s.phase){
			if(h[0]!=0x80 || h[1]!=0x50 || h[2]!=0 || length!=8 ||
				!s.process(*hdr,data,length,out,cap,*n) || *n!=31 || out[10]!=0 || out[11]!=3 ||
				out[12]!=0x60 || !nonempty(out+13,8)){ return SM_NOT_OK; }
		}else{
			if(h[0]!=0x84 || h[1]!=0x82 || h[2]!=0x33 || length!=16 ||
				!s.process(*hdr,data,length,out,cap,*n) || *n!=2){ return SM_NOT_OK; }
		}
		++s.phase;
		return SM_OK;
	}

	bool authenticate(const Byte* secret,const Byte* challenge){
		const auto id=owner.profile_.identity.principal;
		Byte create[]={0x80,4,0,0x1b,6,0x41,4,0,0,0,0,12};
		for(unsigned i=0;i<4;++i){ create[7+i]=static_cast<Byte>(id>>(24-i*8)); }
		SecretBuffer<12> reply;
		std::size_t n=0;
		if(!owner.send(create,sizeof(create),reply.data(),reply.size(),n) || n!=12 ||
			reply.data()[0]!=0x41 || reply.data()[1]!=8 || !nonempty(reply.data()+2,8)){ return false; }
		std::copy_n(reply.data()+2,8,app.value);
		app.hasSession=1; app.authType=kSSS_AuthType_AESKey; app.auth_id=id;
		app.conn_ctx=this; app.fp_TXn=handshake;
		kc_scp_init(&host,challenge);
		NXSCP03_StaticCtx_t fixed{};
		fixed.key_len=16;
		// AN12413 3.6.3.2。認証オブジェクトは1個。チップ全体のPlatform SCP鍵とは独立。
		kc_scp_key(&host,&fixed.Enc,secret);
		kc_scp_key(&host,&fixed.Mac,secret);
		kc_scp_key(&host,&dyn.Enc,nullptr);
		kc_scp_key(&host,&dyn.Mac,nullptr);
		kc_scp_key(&host,&dyn.Rmac,nullptr);
		NXSCP03_AuthCtx_t auth{&fixed,&dyn};
		const auto rc=nxScp03_AuthenticateChannel(&app,&auth);
		mbedtls_platform_zeroize(&fixed,sizeof(fixed));
		app.fp_TXn=nullptr;
		if(rc!=kStatus_SSS_Success || phase!=2 || host.fresh || dyn.SecurityLevel!=0x33){ return false; }
		dyn.authType=kSSS_AuthType_AESKey; app.pdynScp03Ctx=&dyn;
		return true;
	}

	bool protectedCommand(const Byte* cmd,std::size_t len,Byte* out,std::size_t cap,std::size_t& n){
		if(phase!=2 || dyn.SecurityLevel!=0x33 || !cmd || len<5 || len>49 || cmd[0]!=0x80 ||
			!out || cap<2 || commands>=64){ return false; }
		const std::size_t bytes=len==5?0:cmd[4];
		if(bytes>43 || (len!=5 && (!bytes || (len!=5+bytes && len!=6+bytes)))){ return false; }
		// 上流は平文の末尾にパディングを書く。呼出し元から切り離した領域に限定する。
		SecretBuffer<64> plain;
		std::copy_n(cmd+5,bytes,plain.data());
		tlvHeader_t header{{cmd[0],cmd[1],cmd[2],cmd[3]}};
		SecretBuffer<90> reply;
		std::size_t got=0;
		++commands;
		if(!process(header,plain.data(),bytes,reply.data(),reply.size(),got) || got<10 || (got-10)%16 ||
			se05x_DeCrypt(&app,bytes,reply.data(),&got,0)!=SM_OK || got<2 || got>cap ||
			reply.data()[got-2]!=0x90 || reply.data()[got-1]!=0 || !owner.current()){ return false; }
		std::copy_n(reply.data(),got,out);
		n=got;
		return true;
	}
};

bool Se050AesSession::current() const{
	return !stopped_ && port_ && current_(port_) && active_(keys_,profile_) && !stopped_;
}

bool Se050AesSession::send(const Byte* tx,std::size_t len,Byte* rx,std::size_t cap,std::size_t& received){
	received=0;
	return current() && transfer_(port_,tx,len,rx,cap,received) && current() &&
		received>=2 && received<=cap && rx[received-2]==0x90 && !rx[received-1];
}

bool Se050AesSession::begin(){
	static_assert(sizeof(State)<=sizeof(storage_) && alignof(State)<=alignof(std::max_align_t),"SCP03 workspace");
	if(!profile_.identity.valid() || (profile_.identity.principal>>16)!=0x4b41 ||
		!(profile_.identity.principal&0xffffu) || profile_.version[0]!=3 || !(profile_.version[4]&2) ||
		profile_.session==decltype(profile_.session){} || !current()){ return false; }
	state_=new(storage_) State(*this);
	{
		SecretBuffer<16> key;
		SecretBuffer<8> challenge;
		if(!acquire_(keys_,profile_,key,challenge) || !current() || !nonempty(key.data(),key.size()) ||
			!nonempty(challenge.data(),challenge.size()) || !state_->authenticate(key.data(),challenge.data())){ return false; }
	}
	// 認証後の保護されたReadObjectで個体を照合する。セッションIDや平文の版だけでは許可しない。
	const Byte uid[]={0x80,2,0,0,6,0x41,4,0x7f,0xff,2,6,0};
	SecretBuffer<22> reply;
	std::size_t n=0;
	return state_->protectedCommand(uid,sizeof(uid),reply.data(),reply.size(),n) && n==22 &&
		reply.data()[0]==0x41 && reply.data()[1]==18 &&
		std::equal(profile_.identity.chip.begin(),profile_.identity.chip.end(),reply.data()+2);
}

bool Se050AesSession::open(){
	if(attempted_ || busy_ || stopped_){ return false; }
	attempted_=true; busy_=true;
	const bool ok=begin();
	busy_=false;
	if(!ok || stopped_){ close(); return false; }
	ready_=true;
	return true;
}

bool Se050AesSession::authenticated(const ElementIdentity& id,const std::array<Byte,16>& session){
	if(!ready_ || busy_ || !(profile_.identity==id) || profile_.session!=session){ return false; }
	busy_=true;
	const bool ok=current();
	busy_=false;
	if(!ok || stopped_){ close(); return false; }
	return true;
}

bool Se050AesSession::exchange(const Byte* cmd,std::size_t len,Byte* out,std::size_t cap,std::size_t& n){
	n=0;
	if(busy_ || !ready_ || stopped_){ return false; }
	busy_=true;
	const bool ok=current() && state_->protectedCommand(cmd,len,out,cap,n);
	busy_=false;
	if(!ok || stopped_){ close(); return false; }
	return true;
}

void Se050AesSession::close(){
	stopped_=true; ready_=false;
	if(busy_){ return; }
	if(state_){ state_->~State(); state_=nullptr; }
	mbedtls_platform_zeroize(storage_,sizeof(storage_));
	void* p=port_;
	port_=nullptr;
	if(p){ release_(p); }
}
}
