#include "anchor_tls_fixture.hpp"
#include "../keycore/auth/transport/anchor_client.hpp"

namespace {
enum class Case {
	Normal,WrongName,WrongPin,WrongClient,WrongCa,Expired,EmptyPeer,EmptyName,NoRandom,NoGeneration,
	SentRevoked,ReceivedRevoked,NestedSend,NestedReceive,ReadSize,WriteSize,Lost,Changed,Denied,
	SecondOpen,SessionChange,WrongScope,Sequence,ExternalStop,ExpiredCa,ExpiredSelf,BeforeOpen,Count
};
struct Identity {
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context rng;
	mbedtls_x509_crt cert,ca;
	mbedtls_pk_context key;
	explicit Identity(Case n){
		mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng);
		CHECK(!mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,nullptr,0));
		mbedtls_x509_crt_init(&cert); mbedtls_x509_crt_init(&ca); mbedtls_pk_init(&key);
		const std::string name=n==Case::WrongClient?"unknown":"registered";
		CHECK(!mbedtls_x509_crt_parse_file(&ca,n==Case::WrongCa?"other-ca.crt":"ca.crt"));
		CHECK(!mbedtls_x509_crt_parse_file(&cert,(name+".crt").c_str()));
		CHECK(FileIdentity{}(name,key,rng));
	}
	~Identity(){
		mbedtls_pk_free(&key); mbedtls_x509_crt_free(&ca); mbedtls_x509_crt_free(&cert);
		mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy);
	}
};
struct Stream;
using Connection=AnchorClient<Lease,Stream>;
struct Stream {
	int fd;
	Lease& lease;
	Connection* owner=nullptr;
	Case mode=Case::Normal;
	unsigned writes=0,reads=0;
	int send(const Byte* p,std::size_t n){
		++writes;
		if(mode==Case::WriteSize){ return static_cast<int>(n+1); }
		if(mode==Case::SentRevoked){ lease.active=false; }
		if(mode==Case::NestedSend){ CHECK(!owner->current()); }
		return Client::send(&fd,p,n);
	}
	int receive(Byte* p,std::size_t n){
		++reads;
		if(mode==Case::ReadSize){ return static_cast<int>(n+1); }
		if(mode==Case::ReceivedRevoked){ lease.active=false; }
		if(mode==Case::NestedReceive){ CHECK(!owner->current()); }
		return Client::receive(&fd,p,n);
	}
};
void verify(int fd,Case n){
	Identity identity(n);
	Lease lease;
	Stream io{fd,lease};
	auto pin=n==Case::EmptyPeer?AnchorPeer{}:fingerprint(n==Case::WrongPin?"unknown.crt":"server.crt");
	auto binding=scope;
	if(n==Case::NoGeneration){ binding.generation=0; }
	Connection client(lease,io,binding,pin,identity.cert,identity.ca);
	io.owner=&client;
	const char* name=n==Case::WrongName?"wrong.test":n==Case::EmptyName?"":"keycore.test";
	if(n==Case::Expired){ lease.active=false; }
	if(n==Case::BeforeOpen){ CHECK(!client.current()); }
	auto open=[&](){ return client.open(name,identity.key,n==Case::NoRandom?nullptr:mbedtls_ctr_drbg_random,&identity.rng); };
	const bool handshake=n==Case::Normal || n==Case::WrongClient || (n>=Case::SentRevoked && n<Case::BeforeOpen);
	CHECK(open()==handshake);
	if(n==Case::BeforeOpen || (n>=Case::Expired && n<=Case::NoGeneration)){ CHECK(!io.writes && !io.reads); }
	if(handshake){
		CHECK(client.current());
		AnchorId session{};
		CHECK(!mbedtls_ctr_drbg_random(&identity.rng,session.data(),session.size()));
		IndependentAnchor<Connection> anchor(client,scope,session);
		OwnerAnchor head{};
		if(n==Case::WrongClient){ CHECK(!anchor.load(head)); }
		else{
			CHECK(anchor.load(head) && head==OwnerAnchor{});
			io.mode=n;
			if(n==Case::Normal || n==Case::Denied || n==Case::Lost || n==Case::Changed){
				unsigned calls=0;
				const auto result=anchor.replace(head,first,[&](){ return ++calls==1 || n!=Case::Denied; });
				CHECK(calls==2);
				if(n==Case::Normal || n==Case::Denied){
					CHECK(result==(n==Case::Normal?Write::Saved:Write::Denied));
					CHECK(anchor.load(head) && head==(n==Case::Normal?first:OwnerAnchor{}));
					client.revoke();
				}else{ CHECK(result==Write::Uncertain && !anchor.load(head)); }
			}else if(n==Case::SecondOpen){ CHECK(!open()); }
			else if(n==Case::ExternalStop){ client.revoke(); }
			else{
				if(n==Case::ExpiredCa){ identity.ca.valid_to.year=2001; }
				if(n==Case::ExpiredSelf){ identity.cert.valid_to.year=2001; }
				AnchorRequest r{scope,session,2,AnchorOperation::Read};
				if(n==Case::WrongScope){ ++r.scope.object; }
				if(n==Case::SessionChange){ r.session[2]^=1; }
				if(n==Case::Sequence){ --r.sequence; }
				AnchorReceipt receipt{};
				receipt.current=first;
				CHECK(!client.read(r,receipt) && receipt.current==OwnerAnchor{} && receipt.status==AnchorStatus::Unknown);
			}
		}
	}
	const auto r=io.reads,w=io.writes;
	lease.active=true;
	AnchorReceipt reply;
	CHECK(client.stopped() && !open() && !client.current() && !client.read({},reply) && io.reads==r && io.writes==w);
}
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	for(unsigned i=0;i<static_cast<unsigned>(Case::Count);++i){
		const auto n=static_cast<Case>(i);
		const auto path=std::string(argv[1])+"-owner-client-"+std::to_string(i);
		manufacture(path);
		const auto fault=n==Case::Lost?Fault::Lost:n==Case::Changed?Fault::ChangedReceipt:Fault::None;
		withAnchorServer(path,fault,scope,[&](int fd){ verify(fd,n); });
		Storage store{path};
		IndependentAnchor<Storage> anchor(store,scope,id(11));
		OwnerAnchor head;
		const bool saved=n==Case::Normal || n==Case::Lost || n==Case::Changed;
		CHECK(anchor.load(head) && head==(saved?first:OwnerAnchor{}));
	}
	std::cout<<"Anchor client, OpenSSL and SQLite: "<<static_cast<unsigned>(Case::Count)<<" bounded connection cases PASS\n";
}
