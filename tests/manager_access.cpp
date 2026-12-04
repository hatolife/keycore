#include <keycore/manager_access.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using M=ManagerMode; using T=ManagerTransport; using O=ManagerOperation;
void testModes(){
	ManagerAccess disabled({}); ManagerAccess access({true,true,true});
	auto evidence=[&](T t,bool owner,bool fresh,bool physical,bool paired){ return ManagerEvidence{t,owner,fresh,physical,paired,access.generation()}; };
	auto all=[&](){ return evidence(T::VerifiedHttps,true,true,true,true); };
	CHECK(disabled.mode()==M::Restricted && !disabled.select(M::Basic,true) && !disabled.select(M::Secure,true) && !disabled.select(M::Paired,true));
	CHECK(access.mode()==M::Restricted && !access.select(M::Basic,false));
	CHECK(!access.select(static_cast<M>(255),true));
	for(unsigned i=0;i<256;++i){ CHECK(!access.admit(static_cast<O>(i),all())); }
	CHECK(access.select(M::Basic,true));
	for(unsigned i=0;i<256;++i){
		const auto op=static_cast<O>(i); const bool read=op==O::PublicInfo || op==O::ReadKeymap; const bool write=op==O::ApplyKeymap || op==O::SaveKeymap;
		CHECK(access.admit(op,evidence(T::Http,false,false,false,false))==(read || op==O::SupplementEntropy));
		CHECK(!access.admit(op,evidence(T::ConfigHid,true,true,true,true)));
		CHECK(access.admit(op,evidence(T::Http,true,true,true,true))==(read || write || op==O::SupplementEntropy));
		CHECK(!access.admit(op,all()));
	}
	CHECK(!access.select(M::Secure,false) && access.mode()==M::Basic);
	const auto stale=all(); CHECK(access.select(M::Secure,true)); CHECK(!access.admit(O::PublicInfo,stale));
	for(unsigned i=0;i<256;++i){
		const auto op=static_cast<O>(i); CHECK(!access.admit(op,evidence(T::Http,true,true,true,true))); CHECK(!access.admit(op,evidence(T::ConfigHid,true,true,true,true)));
		const bool publicOp=op==O::PublicInfo || op==O::ReadKeymap || op==O::OwnerAuthenticate || op==O::SupplementEntropy;
		CHECK(access.admit(op,evidence(T::VerifiedHttps,false,false,false,false))==publicOp);
	}
	CHECK(access.admit(O::ReadPasskeys,evidence(T::VerifiedHttps,true,false,false,false)));
	CHECK(!access.admit(O::UnlockVault,evidence(T::VerifiedHttps,true,false,false,false)) && !access.admit(O::UnlockVault,evidence(T::VerifiedHttps,false,true,false,false)) && access.admit(O::UnlockVault,evidence(T::VerifiedHttps,true,true,false,false)));
	CHECK(!access.admit(O::DeletePasskey,evidence(T::VerifiedHttps,true,false,true,false)));
	CHECK(!access.admit(O::DeletePasskey,evidence(T::VerifiedHttps,false,true,true,false)));
	CHECK(!access.admit(O::DeletePasskey,evidence(T::VerifiedHttps,true,true,false,false)));
	CHECK(access.admit(O::DeletePasskey,all()));
	CHECK(!access.admit(O::FactoryReset,evidence(T::VerifiedHttps,true,true,false,false)) && access.admit(O::FactoryReset,all()));
	CHECK(!access.admit(O::ExportFidoKey,all()) && !access.admit(O::ReadOtpSeed,all()) && !access.admit(O::RawCtap,all()));
	CHECK(access.select(M::Paired,true));
	for(unsigned i=0;i<256;++i){
		const auto op=static_cast<O>(i); CHECK(!access.admit(op,evidence(T::PairedEncrypted,true,true,true,false)));
		CHECK(access.admit(op,evidence(T::PairedEncrypted,false,false,false,true))==(op==O::ReadOtpCode || op==O::ReadPassword));
		CHECK(!access.admit(op,all()));
	}
	const auto paired=all(); access.connectionChanged(); CHECK(access.mode()==M::Restricted && !access.admit(O::PublicInfo,paired));
	CHECK(access.select(M::Secure,true)); CHECK(!access.admit(O::ReadPasskeys,paired));
	CHECK(!access.admit(O::ReadPassword,evidence(T::VerifiedHttps,true,false,false,false)) && access.admit(O::ReadPassword,all()));
	CHECK(access.select(M::Restricted,false) && !access.admit(O::PublicInfo,all()));
}
void testSettingPolicy(){
	using A=ManagerSettingApproval;
	for(unsigned enabled=0;enabled<2;++enabled){
		for(unsigned value=0;value<5;++value){
			const auto approval=static_cast<A>(value);
			ManagerAccess access({true,true,false},{enabled!=0,approval,A::Both});
			for(auto mode:{M::Basic,M::Secure}){
				CHECK(access.select(mode,true));
				auto transport=T::Http;
				if(mode==M::Secure){ transport=T::VerifiedHttps; }
				for(unsigned bits=0;bits<8;++bits){
					const bool owner=bits&1, fresh=bits&2, physical=bits&4;
					const ManagerEvidence e{transport,owner,fresh,physical,false,access.generation()};
					bool expected=false;
					if(mode==M::Basic){ expected=enabled && physical && value<2; }
					else if(owner && (!enabled || physical)){
						switch(approval){
						case A::Session: expected=true; break;
						case A::Physical: expected=enabled && physical; break;
						case A::Reauthenticate: expected=fresh; break;
						case A::Both: expected=enabled && physical && fresh; break;
						}
					}
					CHECK(access.admit(O::ApplyKeymap,e)==expected);
					CHECK(access.admit(O::SaveKeymap,e)==(mode==M::Secure && enabled && owner && fresh && physical));
				}
			}
		}
	}
}
int main(){ testModes(); testSettingPolicy(); std::cout<<"manager access tests PASS\n"; }
