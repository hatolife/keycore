#include "../keycore/auth/secret/anchor_channel.hpp"
#include <cstdlib>
#include <iostream>

namespace {
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Step=AnchorStep;
using State=AnchorState;
using Status=AnchorStatus;
using Byte=std::uint8_t;
const AnchorScope scope{{{1}},{{2}},3,4,AnchorPurpose::Vault};
const AnchorId ticket{{8}},session{{9}};
OwnerAnchor head(Byte v){ OwnerAnchor h{v,{}}; h.tag.fill(v); return h; }
const AnchorRequest query{scope,session,1,AnchorOperation::Read,{},{}};
const AnchorRequest change{scope,session,2,AnchorOperation::Replace,head(1),head(2)};
const AnchorReceipt first{query,State::Active,Status::Read,head(1),5};
const AnchorReceipt saved{change,State::Active,Status::Saved,head(2),4};
std::array<AnchorFrame,9> inputs{};
void formats(){
	const AnchorMessage messages[]={
		{Step::Request,{query},{}},{Step::Receipt,first,{}},{Step::Request,{change},{}},
		{Step::Challenge,{change},ticket},{Step::Permit,{change},ticket},{Step::Abort,{change},ticket},
		{Step::Receipt,saved,ticket},{Step::Receipt,{change,State::Active,Status::Denied,head(1),5},ticket},
		{Step::Receipt,{change,State::Active,Status::Conflict,head(3),3},{}}
	};
	for(unsigned i=0;i<inputs.size();++i){
		auto& expected=inputs[i];
		CHECK(std::cin.read(reinterpret_cast<char*>(expected.data()),expected.size()));
		AnchorFrame encoded;
		CHECK(AnchorWire::encode(messages[i],encoded) && encoded==expected);
		AnchorMessage parsed;
		CHECK(AnchorWire::decode(encoded.data(),encoded.size(),parsed));
		CHECK(parsed.body.request==messages[i].body.request && parsed.challenge==messages[i].challenge);
		AnchorFrame again;
		CHECK(AnchorWire::encode(parsed,again) && again==expected);
		for(unsigned n=0;n<encoded.size();++n){
			parsed=messages[i];
			CHECK(!AnchorWire::decode(encoded.data(),n,parsed) && parsed.body.request==AnchorRequest{});
		}
		for(auto n:{encoded.size()+1,SIZE_MAX}){ CHECK(!AnchorWire::decode(encoded.data(),n,parsed)); }
		CHECK(!AnchorWire::decode(nullptr,encoded.size(),parsed));
	}
	CHECK(std::cin.peek()==EOF);
	for(unsigned pos:{0,1,2,3,4,5,6,7,156,157,158,159}){
		for(unsigned v=0;v<=255;++v){
			auto bytes=inputs[6];
			bytes[pos]=static_cast<Byte>(v);
			AnchorMessage m;
			const bool ok=AnchorWire::decode(bytes.data(),bytes.size(),m);
			const bool purpose=pos==7 && v>=1 && v<=static_cast<unsigned>(AnchorPurpose::Assertion);
			CHECK(ok==(bytes==inputs[6] || purpose));
		}
	}
}
struct Script {
	AnchorFrame request=inputs[2],answer=inputs[4],challenge=inputs[3],receipt=inputs[6];
	bool server=true;
	unsigned received=0,sent=0;
	bool current(const AnchorScope& s) const{ return s==scope; }
	bool send(const AnchorFrame& frame){
		CHECK(sent<3);
		if(server){ CHECK(frame==(sent==0?inputs[1]:sent==1?inputs[3]:inputs[6])); }
		else{ CHECK(frame==(sent==0?inputs[0]:sent==1?inputs[2]:inputs[4])); }
		++sent; return true;
	}
	bool receive(AnchorFrame& frame){
		CHECK(received<3);
		if(server){ frame=received==0?inputs[0]:received==1?request:answer; }
		else{ frame=received==0?inputs[1]:received==1?challenge:receipt; }
		++received; return true;
	}
};
struct Store {
	unsigned commits=0;
	bool read(const AnchorRequest& r,AnchorReceipt& reply){ CHECK(query==r); reply=first; return true; }
	template<class Guard> bool replace(const AnchorRequest& r,Guard allow,AnchorReceipt& reply){
		CHECK(r==change);
		if(!allow()){ return false; }
		++commits; reply=saved; return true;
	}
};
void approvals(){
	auto random=[](Byte* p,std::size_t n){
		CHECK(n==ticket.size()); std::copy(ticket.begin(),ticket.end(),p); return true;
	};
	for(unsigned i=0;i<=200;++i){
		Script s; Store store;
		AnchorEndpoint<Script,Store,decltype(random)> endpoint(s,store,random,scope);
		if(i<200){ s.answer[i]^=1; }
		CHECK(endpoint.once());
		CHECK(endpoint.once()==(i==200) && store.commits==(i==200?1u:0u));
		if(i<200){ CHECK(!endpoint.once()); }
	}
	for(unsigned i=0;i<=200;++i){
		Script s; s.server=false;
		AnchorChannel<Script> channel(s,scope);
		IndependentAnchor<decltype(channel)> anchor(channel,scope,session);
		OwnerAnchor h;
		CHECK(anchor.load(h) && h==head(1));
		if(i<200){ s.receipt[i]^=1; }
		const auto result=anchor.replace(h,head(2),[](){ return true; });
		// 残量は正の減少なら許す。保存先だけが保証できる値である。
		CHECK(result==(i==200?OwnerAnchorWrite::Saved:OwnerAnchorWrite::Uncertain));
	}
	for(unsigned i=0;i<140;++i){
		Script s; s.server=false; s.challenge[i]^=1;
		AnchorChannel<Script> channel(s,scope);
		AnchorReceipt out;
		CHECK(channel.read(query,out));
		unsigned checks=0;
		CHECK(!channel.replace(change,[&](){ ++checks; return true; },out));
		CHECK(!checks && out.request==AnchorRequest{} && !channel.read(query,out));
	}
}
}
int main(){
	formats(); approvals();
	std::cout<<"Anchor wire: 9 Python vectors, 1800 truncations, 3072 field values, 540 changed replies PASS\n";
}
