// 専用のローカル試験用。引数1は用途、引数2は試験ケース。標準入力は接続済みのソケット対の片側。
#include "../anchor_tls_peer.hpp"

namespace {
struct Service {
	Storage db{"anchor.sqlite"};
	const bool lose;
	unsigned reads=0,writes=0;
	explicit Service(bool fault):lose(fault){}
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		++reads;
		return db.read(r,out);
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		++writes;
		// 14回の成功分・1回の不一致分を含む版18の後、次の予約確定時に応答だけを失う。
		if(lose && r.after.revision==19){ db.cut=Cut::LoseReply; }
		return db.replace(r,guard,out);
	}
};
}

int main(int argc,char** argv){
	CHECK(argc==3);
	std::signal(SIGPIPE,SIG_IGN);
	const bool data=std::string(argv[1])=="files";
	CHECK(data || std::string(argv[1])=="owner");
	const bool loss=std::string(argv[2])=="lost";
	CHECK(loss || std::string(argv[2])=="revoke" || std::string(argv[2])=="delay");
	AnchorScope binding{id(1),id(2),1,data?1u:2u,data?AnchorPurpose::Vault:AnchorPurpose::Owner};
	Service service(!data && loss);
	manufacture(service.db.path,binding);
	timeval timeout{240,0};
	CHECK(!setsockopt(0,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout));
	CHECK(!setsockopt(0,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout));
	Server peer(0,Fault::None,binding);
	CHECK(peer.ready);
	peer.end=Clock::now()+std::chrono::minutes(15);
	auto challenge=[](Byte* p,std::size_t n){ return n==16 && RAND_bytes(p,16)==1; };
	AnchorEndpoint<Server,Service,decltype(challenge)> endpoint(peer,service,challenge,binding);
	while(peer.ready && endpoint.once()){}
	CHECK(service.reads>0 && service.writes==(data?2u:loss?19u:5u));
	std::cout<<service.reads<<" "<<service.writes<<"\n";
}
