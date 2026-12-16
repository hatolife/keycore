#include <manager_history_transfer.hpp>
#include <manager_http_history_grant.hpp>
#include <manager_vault_mbedtls.hpp>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <vector>
#include <cstring>
#include <stdexcept>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Purpose=HistoryTransferPurpose;
struct Fixture {
	ManagerAccess access{ManagerCapabilities{true,true,false}};
	ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	static constexpr std::uint64_t Device=0x123456789abcdef0ull;
	ManagerHistoryTransfer transfer{access,owner,coordinator,Device};
	ManagerHttpPeer peer{1,0,ManagerTransport::VerifiedHttps,true,123};
	ManagerHistoryRestoreContext context{};
	std::uint32_t now=5; bool trusted=true; unsigned random=1,grants=0;
	std::array<std::uint8_t,96> grant{};
	Fixture(){ CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); const auto a=owner.beginLogin(peer.channel,peer.transport,now); CHECK(a && owner.complete(peer.channel,a,true,now)); context={Device,peer.channel,peer.generation,owner.sessionId(peer.channel,now),7,2}; }
	auto clock(){ return [this](){return now;}; }
	auto permit(){ return [this](const ManagerHistoryRestoreContext& c){return trusted && c==context;}; }
	auto rng(){ return [this](std::uint8_t* b,std::size_t n){for(std::size_t i=0;i<n;++i){b[i]=static_cast<std::uint8_t>(random++);}return true;}; }
	auto deliver(){ return [this](const ManagerHistoryTransfer::Header& h,const SecretBuffer<32>& key){++grants; std::copy(h.begin(),h.end(),grant.begin()); std::copy_n(key.data(),32,grant.data()+64); return true;}; }
	std::uint64_t issue(std::size_t n=2032,Purpose purpose=Purpose::Incoming){ return transfer.issue(peer,context,purpose,n,clock(),permit(),rng(),deliver()); }
	bool ack(std::uint64_t id,bool ok=true){ return transfer.delivered(id,peer,ok,clock(),permit()); }
	~Fixture(){ mbedtls_platform_zeroize(grant.data(),grant.size()); }
};
template<std::size_t N> std::array<std::uint8_t,N> plain(){std::array<std::uint8_t,N> b{}; for(std::size_t i=0;i<N;++i){b[i]=static_cast<std::uint8_t>(i%251);}return b;}
template<std::size_t N> std::array<std::uint8_t,N+80> seal(Fixture& f){
	VaultMbedTlsAead aead; const auto b=plain<N>(); std::array<std::uint8_t,N+80> image{}; std::copy_n(f.grant.begin(),64,image.begin());
	CHECK(aead.seal(f.grant.data()+64,f.grant.data()+52,image.data(),64,b.data(),N,image.data()+64,image.data()+64+N)); return image;
}
template<std::size_t N> bool open(Fixture& f,const std::array<std::uint8_t,N+80>& image,unsigned& calls,Purpose purpose=Purpose::Incoming){
	VaultMbedTlsAead aead; std::array<std::uint8_t,N> scratch{}; scratch.fill(0xff);
	const bool ok=f.transfer.open(f.context,purpose,image.data(),image.size(),scratch,f.clock(),f.permit(),aead,[&](const auto& b){++calls; CHECK(b==plain<N>()); return true;});
	CHECK(std::all_of(scratch.begin(),scratch.end(),[](std::uint8_t b){return !b;})); return ok;
}
void testGrantRoute(){
	Fixture f; unsigned calls=0;
	struct Port {
		Fixture& f;
		bool approved(const ManagerHttpPeer& peer,Purpose purpose,std::size_t n,ManagerHistoryRestoreContext& out){
			out=f.context; return f.trusted && peer.channel==f.context.channel && purpose==Purpose::Incoming && n==3152;
		}
		bool random(std::uint8_t* out,std::size_t n){ return f.rng()(out,n); }
		std::uint32_t clock(){ return f.now; }
	} port{f};
	ManagerHttpHistoryGrant<Port> grant(f.transfer,port);
	const ManagerHttpRoute routes[]={grant.route()}; ManagerHttpRouter<1> router(f.access,routes);
	constexpr char path[]="/api/v1/history-restore-grant";
	std::array<char,16> body{{1,0,0,0,7,0,0,0,2,0,0,0,80,12,0,0}};
	auto request=[&](bool accept,std::size_t n=16){
		f.grant.fill(0xee); std::size_t written=0; ++f.peer.connection;
		const auto status=router.dispatch({true,{path,sizeof(path)-1},{body.data(),n}},f.peer,f.now,f.grant.data(),f.grant.size(),written);
		if(accept){ CHECK(status==ManagerHttpStatus::Ok && written==96 && router.permit(f.peer,f.now)); }
		else{
			CHECK(status!=ManagerHttpStatus::Ok && !written && std::all_of(f.grant.begin(),f.grant.end(),[](auto b){return !b;}));
			router.responseComplete(f.peer.connection,false,f.now);
		}
	};
	auto finish=[&](bool ok){ return router.responseComplete(f.peer.connection,ok,f.now); };
	for(unsigned pos:{0u,1u,2u,3u,4u,8u,12u}){
		body[pos]^=1; request(false); body[pos]^=1;
	}
	request(false,15); f.trusted=false; request(false); f.trusted=true;
	request(true); const auto first=seal<3152>(f);
	CHECK(!open<3152>(f,first,calls) && !router.responseComplete(f.peer.connection+1,true,f.now) && !finish(false));
	CHECK(!open<3152>(f,first,calls) && !calls);
	request(true); f.trusted=false; CHECK(!router.permit(f.peer,f.now)); f.trusted=true; CHECK(!finish(true));
	request(true); const auto ticket=f.coordinator.beginFido(); CHECK(ticket && f.coordinator.finishFido(ticket) && !finish(true));
	request(true); f.now+=30000; CHECK(!finish(true));
	request(true); router.channelClosed(f.peer.channel,f.now); CHECK(!finish(true));
	request(true); const auto image=seal<3152>(f); CHECK(finish(true) && !finish(true));
	CHECK(!open<3152>(f,first,calls) && !open<3152>(f,image,calls) && !calls);
	request(true); const auto next=seal<3152>(f); CHECK(finish(true) && open<3152>(f,next,calls) && calls==1);
	CHECK(!open<3152>(f,next,calls));
}
void testWhole(){
	constexpr std::size_t N=ManagerHistoryTransfer::WholeBytes;
	Fixture f; unsigned calls=0;
	CHECK(!f.issue(N,Purpose::PreviousHistory));
	f.context.destination=0;
	CHECK(!f.issue(N) && !f.issue(3152,Purpose::PreviousEntry));
	auto id=f.issue(N,Purpose::PreviousHistory); CHECK(id && f.ack(id)); const auto backup=seal<N>(f);
	CHECK(!open<N>(f,backup,calls) && open<N>(f,backup,calls,Purpose::PreviousHistory) && calls==1);
	f.context.whole=true;
	CHECK(!f.issue(3152) && !f.issue(N,Purpose::PreviousEntry));
	id=f.issue(N,Purpose::PreviousHistory); CHECK(id && f.ack(id)); CHECK(!open<N>(f,backup,calls,Purpose::PreviousHistory));
	id=f.issue(N); CHECK(id && f.ack(id)); auto image=seal<N>(f);
	CHECK(open<N>(f,image,calls) && !open<N>(f,image,calls) && calls==2);
	for(std::size_t i:{6u,64u,20191u,20271u}){
		id=f.issue(N); CHECK(id && f.ack(id)); image=seal<N>(f); image[i]^=1;
		CHECK(!open<N>(f,image,calls) && calls==2);
	}
	f.context.destination=2; CHECK(!f.issue(N) && !f.issue(N,Purpose::PreviousHistory));
}
void testLifecycle(){
	Fixture f; unsigned calls=0;
	ManagerOwnerSession foreign(f.access); ManagerWriteCoordinator other(f.access,foreign);
	ManagerHistoryTransfer mismatch(f.access,f.owner,other,Fixture::Device);
	CHECK(!mismatch.issue(f.peer,f.context,Purpose::Incoming,2032,f.clock(),f.permit(),f.rng(),f.deliver()) && !f.grants);
	f.peer.transport=ManagerTransport::Http; CHECK(!f.issue() && !f.grants); f.peer.transport=ManagerTransport::VerifiedHttps;
	f.trusted=false; CHECK(!f.issue() && !f.grants); f.trusted=true;
	CHECK(!f.issue(0) && !f.issue(20192));
	CHECK(!f.transfer.issue(f.peer,f.context,Purpose::Incoming,2032,f.clock(),f.permit(),[](std::uint8_t*,std::size_t){return false;},f.deliver()) && !f.grants);
	CHECK(!f.transfer.issue(f.peer,f.context,Purpose::Incoming,2032,f.clock(),f.permit(),[](std::uint8_t* p,std::size_t n){std::fill_n(p,n,0);return true;},f.deliver()) && !f.grants);
	auto id=f.issue(); CHECK(id && !f.issue()); const auto first=seal<2032>(f); CHECK(!open<2032>(f,first,calls) && !calls);
	++f.peer.connection; CHECK(!f.ack(id)); --f.peer.connection; CHECK(f.ack(id)); CHECK(!f.ack(id)); CHECK(open<2032>(f,first,calls) && calls==1); CHECK(!open<2032>(f,first,calls) && calls==1);
	id=f.issue(); CHECK(id && !f.ack(id,false)); CHECK(!open<2032>(f,seal<2032>(f),calls));
	id=f.issue(); CHECK(id && f.ack(id)); f.now+=30000; CHECK(!f.transfer.poll(f.now,f.permit()) && !open<2032>(f,seal<2032>(f),calls));
	id=f.issue(); CHECK(id && f.ack(id)); const auto ft=f.coordinator.beginFido(); CHECK(ft && f.coordinator.finishFido(ft)); CHECK(!open<2032>(f,seal<2032>(f),calls));
	id=f.issue(); CHECK(id && f.ack(id)); f.transfer.channelClosed(2); CHECK(f.transfer.poll(f.now,f.permit())); f.transfer.channelClosed(1); CHECK(!open<2032>(f,seal<2032>(f),calls));
	id=f.issue(); CHECK(id && f.ack(id)); f.trusted=false; CHECK(!open<2032>(f,seal<2032>(f),calls)); f.trusted=true;
	// 失効を通知する許可確認の途中で状態が変わっても鍵を残さない。
	id=f.issue(); CHECK(id && f.ack(id)); CHECK(!f.transfer.poll(f.now,[&](const auto&){f.transfer.channelClosed(1); return true;})); CHECK(!open<2032>(f,seal<2032>(f),calls));
	try{ f.transfer.issue(f.peer,f.context,Purpose::Incoming,2032,f.clock(),f.permit(),f.rng(),[](const auto&,const auto&)->bool{throw std::runtime_error("test delivery failure");}); CHECK(false); }catch(const std::runtime_error&){}
	id=f.issue(); CHECK(id && f.ack(id)); f.owner.lock(); CHECK(!open<2032>(f,seal<2032>(f),calls) && !f.issue());
}
template<std::size_t N> void testBinding(){
	Fixture f; unsigned calls=0;
	// ヘッダー全64B・本文・タグの改変と再送は平文を公開しない。
	for(std::size_t offset=0;offset<N+80;++offset){ auto id=f.issue(N); CHECK(id && f.ack(id)); auto image=seal<N>(f); image[offset]^=1; CHECK(!open<N>(f,image,calls) && !calls); image[offset]^=1; CHECK(!open<N>(f,image,calls) && !calls); }
	auto id=f.issue(N,Purpose::PreviousEntry); CHECK(id && f.ack(id)); auto image=seal<N>(f); CHECK(!open<N>(f,image,calls) && !calls); CHECK(open<N>(f,image,calls,Purpose::PreviousEntry) && calls==1);
	id=f.issue(N); CHECK(id && f.ack(id)); image=seal<N>(f); auto context=f.context; ++f.context.destination; CHECK(!open<N>(f,image,calls)); f.context=context; CHECK(open<N>(f,image,calls) && calls==2);
	id=f.issue(N); CHECK(id && f.ack(id)); image=seal<N>(f); VaultMbedTlsAead aead; std::array<std::uint8_t,N> scratch{};
	CHECK(!f.transfer.open(f.context,Purpose::Incoming,image.data(),image.size()-1,scratch,f.clock(),f.permit(),aead,[&](const auto&){++calls;return true;})); CHECK(!open<N>(f,image,calls) && calls==2);
	id=f.issue(N); CHECK(id && f.ack(id)); image=seal<N>(f); CHECK(!f.transfer.open(f.context,Purpose::Incoming,image.data(),image.size(),scratch,f.clock(),f.permit(),aead,[&](const auto& b){CHECK(b==plain<N>()); ++calls; f.trusted=false; return true;})); CHECK(std::all_of(scratch.begin(),scratch.end(),[](auto b){return !b;})); f.trusted=true; CHECK(!open<N>(f,image,calls) && calls==3);
}
// 固定試験鍵のみでWeb Cryptoとの相互運用を確認する。製品鍵の出力経路ではない。
int exchange(const char* mode){
	Fixture f; const auto id=f.issue(3152); CHECK(id && f.ack(id));
	if(!std::strcmp(mode,"--offer")){ std::cout.write(reinterpret_cast<const char*>(f.grant.data()),f.grant.size()); return 0; }
	if(!std::strcmp(mode,"--open")){ std::array<std::uint8_t,3232> image{}; std::cin.read(reinterpret_cast<char*>(image.data()),image.size()); CHECK(std::cin.gcount()==static_cast<std::streamsize>(image.size()) && std::cin.peek()==EOF); unsigned calls=0; CHECK(open<3152>(f,image,calls) && calls==1); return 0; }
	return 2;
}
int main(int argc,char** argv){ if(argc==2){return exchange(argv[1]);} if(argc!=1){return 2;} testLifecycle(); testGrantRoute(); testWhole(); testBinding<2032>(); testBinding<3152>(); std::cout<<"History transfer PASS\n"; }
