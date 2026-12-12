#pragma once
#include "secret_buffer.hpp"
#include <keycore/recovery_device_id.hpp>
#include <array>
#include <cstring>
#include <initializer_list>
namespace keycore {
namespace inventory_schema_detail {
// Pythonのensure_ascii=False形式を対象とし、非正規の文字エスケープは拒否する。
inline bool white(std::uint32_t c){ return (c>=9 && c<=13) || (c>=28 && c<=32) || c==0x85 || c==0xa0 || c==0x1680 || (c>=0x2000 && c<=0x200a) || c==0x2028 || c==0x2029 || c==0x202f || c==0x205f || c==0x3000; }
inline bool text(const std::uint8_t* p,std::size_t n,std::size_t limit,bool required,bool escaped){
	if(!p && n){ return false; }
	std::size_t count=0; bool content=false;
	for(std::size_t i=0;i<n;){
		std::uint32_t c=p[i++]; unsigned more=0; std::uint32_t min=0;
		if(escaped && c=='\\'){ if(i==n || (p[i]!='\\' && p[i]!='"')){ return false; } c=p[i++]; }
		else if(escaped && c=='"'){ return false; }
		else if(c>=0x80){
			if(c>=0xc2 && c<=0xdf){ more=1; c&=31; min=0x80; }
			else if(c>=0xe0 && c<=0xef){ more=2; c&=15; min=0x800; }
			else if(c>=0xf0 && c<=0xf4){ more=3; c&=7; min=0x10000; }
			else{ return false; }
			if(more>n-i){ return false; }
			while(more--){ const auto b=p[i++]; if((b&0xc0)!=0x80){ return false; } c=(c<<6)|(b&63); }
			if(c<min || c>0x10ffff || (c>=0xd800 && c<=0xdfff)){ return false; }
		}
		if(c<32 || ++count>limit){ return false; }
		content|=!white(c);
	}
	return !required || content;
}
// 最大4096B、512トークン、深さ8の非所有ビュー。文字列や秘密値は複製しない。
class Document {
	struct Token { std::uint16_t begin=0,end=0,next=0; };
	std::array<Token,512> tokens_{};
	const std::uint8_t* p_; std::size_t size_,pos_=0; unsigned used_=1;
	void ws(){ while(pos_<size_ && (p_[pos_]==' ' || p_[pos_]=='\n' || p_[pos_]=='\r' || p_[pos_]=='\t')){ ++pos_; } }
	bool take(char c){ ws(); if(pos_==size_ || p_[pos_]!=c){ return false; } ++pos_; return true; }
	unsigned parse(unsigned depth){
		ws(); if(depth>8 || pos_==size_ || used_==tokens_.size()){ return 0; }
		const unsigned id=used_++; auto& t=tokens_[id]; t.begin=static_cast<std::uint16_t>(pos_);
		const auto c=p_[pos_++];
		if(c=='"'){
			const auto start=pos_; while(pos_<size_ && p_[pos_]!='"'){ if(p_[pos_++]=='\\'){ if(pos_==size_){ return 0; } ++pos_; } }
			if(pos_==size_ || !text(p_+start,pos_-start,4096,false,true)){ return 0; } ++pos_;
		}else if(c=='{' || c=='['){
			const char close=c=='{'?'}':']';
			if(!take(close)){
				for(;;){
					const auto child=parse(depth+1); if(!child){ return 0; }
					if(c=='{'){
						if(type(child)!='"' || !take(':')){ return 0; }
						for(unsigned k=id+1;k<child;k=next(k+1)){ if(rawEqual(k,*this,child)){ return 0; } }
						if(!parse(depth+1)){ return 0; }
					}
					if(take(close)){ break; } if(!take(',')){ return 0; }
				}
			}
		}else if(c=='1' || c=='2' || c=='3' || c=='4'){}
		else{
			const char* rest=nullptr; if(c=='n'){ rest="ull"; } else if(c=='t'){ rest="rue"; } else if(c=='f'){ rest="alse"; } else{ return 0; }
			const auto n=std::strlen(rest); if(n>size_-pos_ || std::memcmp(p_+pos_,rest,n)){ return 0; } pos_+=n;
		}
		t.end=static_cast<std::uint16_t>(pos_); t.next=static_cast<std::uint16_t>(used_); return id;
	}
public:
	Document(const std::uint8_t* p,std::size_t size):p_(p),size_(size){}
	bool read(){ if(!p_ || !size_ || size_>4096 || parse(0)!=1){ return false; } ws(); return pos_==size_; }
	char type(unsigned i) const{ return i?static_cast<char>(p_[tokens_[i].begin]):0; }
	unsigned next(unsigned i) const{ return tokens_[i].next; }
	std::size_t begin(unsigned i) const{ return tokens_[i].begin; }
	std::size_t end(unsigned i) const{ return tokens_[i].end; }
	const std::uint8_t* data(unsigned i) const{ return p_+begin(i); }
	std::size_t length(unsigned i) const{ return end(i)-begin(i); }
	bool rawEqual(unsigned i,const Document& b,unsigned j) const{ return i && j && length(i)==b.length(j) && !std::memcmp(data(i),b.data(j),length(i)); }
	bool literal(unsigned i,const char* value) const{ const auto n=std::strlen(value); return type(i)=='"' && length(i)==n+2 && !std::memcmp(data(i)+1,value,n); }
	bool one(unsigned i,std::initializer_list<const char*> values) const{ for(auto value:values){ if(literal(i,value)){ return true; } } return false; }
	unsigned get(unsigned obj,const char* key) const{ if(type(obj)!='{'){ return 0; } for(unsigned k=obj+1;k<next(obj);k=next(k+1)){ if(literal(k,key)){ return k+1; } } return 0; }
	unsigned get(unsigned obj,const Document& other,unsigned key) const{ if(type(obj)!='{'){ return 0; } for(unsigned k=obj+1;k<next(obj);k=next(k+1)){ if(rawEqual(k,other,key)){ return k+1; } } return 0; }
	unsigned count(unsigned i) const{ unsigned n=0; for(unsigned k=i+1;k<next(i);k=next(k+(type(i)=='{'))){ ++n; } return n; }
	bool fields(unsigned i,std::initializer_list<const char*> names) const{ if(type(i)!='{' || count(i)!=names.size()){ return false; } for(auto name:names){ if(!get(i,name)){ return false; } } return true; }
	bool label(unsigned i,std::size_t max,bool required=false) const{ return type(i)=='"' && text(data(i)+1,length(i)-2,max,required,true); }
	bool hex(unsigned i,std::size_t n) const{ if(type(i)!='"' || length(i)!=n+2){ return false; } for(std::size_t k=1;k<=n;++k){ auto c=data(i)[k]; if(!((c>='0'&&c<='9') || (c>='a'&&c<='f'))){ return false; } } return true; }
	bool equal(unsigned i,const Document& b,unsigned j) const{
		if(!i || !j || type(i)!=b.type(j)){ return false; }
		if(type(i)=='{'){ if(count(i)!=b.count(j)){ return false; } for(unsigned k=i+1;k<next(i);k=next(k+1)){ if(!equal(k+1,b,b.get(j,*this,k))){ return false; } } return true; }
		if(type(i)=='['){ unsigned k=i+1,l=j+1; for(;k<next(i)&&l<b.next(j);k=next(k),l=b.next(l)){ if(!equal(k,b,l)){ return false; } } return k==next(i)&&l==b.next(j); }
		return rawEqual(i,b,j);
	}
};
inline bool passkey(const Document& d,unsigned item){ return d.one(d.get(item,"kind"),{"fido2-discoverable","fido2-nondiscoverable","u2f"}); }
inline bool source(const Document& d,unsigned i){ return d.one(i,{"device","user","backup","host"}); }
inline bool time(const Document& d,unsigned i){
	if(d.type(i)=='n'){ return true; }
	if(!d.fields(i,{"value","precision","source","confidence"}) || !source(d,d.get(i,"source")) || !d.one(d.get(i,"confidence"),{"verified","reported","estimated"})){ return false; }
	const auto v=d.get(i,"value"), precision=d.get(i,"precision"); const bool day=d.literal(precision,"day");
	if(!day && !d.literal(precision,"second")){ return false; }
	if(d.type(v)!='"' || d.length(v)!=(day?12u:22u)){ return false; }
	const auto* p=d.data(v)+1;
	const char* pattern=day?"0000-00-00":"0000-00-00T00:00:00Z";
	for(std::size_t k=0;pattern[k];++k){ if(pattern[k]=='0'){ if(p[k]<'0'||p[k]>'9'){ return false; } } else if(p[k]!=pattern[k]){ return false; } }
	auto two=[&](unsigned k){ return (p[k]-'0')*10+p[k+1]-'0'; };
	const int y=two(0)*100+two(2), m=two(5), date=two(8); if(!y || m<1 || m>12){ return false; }
	const int days[]={31,28,31,30,31,30,31,31,30,31,30,31}; const bool leap=y%4==0 && (y%100!=0 || y%400==0);
	return date>=1 && date<=days[m-1]+(m==2&&leap) && (day || (two(11)<24 && two(14)<60 && two(17)<60));
}
inline unsigned findItem(const Document& d,unsigned items,unsigned id){ for(unsigned i=items+1;i<d.next(items);i=d.next(i)){ if(d.rawEqual(d.get(i,"id"),d,id)){ return i; } } return 0; }
inline bool item(const Document& d,unsigned i,char version){
	if(d.type(i)!='{' || d.count(i)!=(version=='1'?12u:13u)){ return false; }
	for(auto key:{"id","kind","device","service","rp_id","account","comment","source","presence","pin_configured","recovery","times"}){ if(!d.get(i,key)){ return false; } }
	const auto kind=d.get(i,"kind"),pin=d.get(i,"pin_configured"), rp=d.get(i,"rp_id"),account=d.get(i,"account");
	const bool isPin=d.one(kind,{"fido-pin","manager-pin"});
	if(!d.hex(d.get(i,"id"),32) || (!passkey(d,i)&&!isPin&&!d.one(kind,{"totp","hotp"})) || !source(d,d.get(i,"source")) || !d.one(d.get(i,"presence"),{"present","removed","unknown"}) || !d.one(d.get(i,"recovery"),{"pending","registered","old-registration-removed","deferred","not-required"})){ return false; }
	if(!d.label(d.get(i,"device"),128,true) || !d.label(d.get(i,"service"),256) || !d.label(rp,253) || !d.label(account,256) || !d.label(d.get(i,"comment"),512)){ return false; }
	if(isPin){ if(!d.literal(rp,"") || !d.literal(account,"") || (d.type(pin)!='n' && d.type(pin)!='t' && d.type(pin)!='f')){ return false; } } else if(d.type(pin)!='n'){ return false; }
	if(version!='1'){ const auto label=d.get(i,"display_label"); if(!d.label(label,128) || (!passkey(d,i)&&!d.literal(label,""))){ return false; } }
	const auto times=d.get(i,"times"); if(d.type(times)!='{' || d.count(times)!=7){ return false; }
	for(auto key:{"created_at","registered_at","first_seen_at","last_verified_at","replaced_at","deleted_at","last_used_at"}){ if(!time(d,d.get(times,key))){ return false; } }
	return true;
}
inline bool schema(const Document& d,bool allowV4=false){
	if(!d.fields(1,{"version","inventory","bindings","key_check"}) || d.type(d.get(1,"version"))!='1'){ return false; }
	const auto inv=d.get(1,"inventory"), items=d.get(inv,"items"), links=d.get(inv,"replacements"), bindings=d.get(1,"bindings"), check=d.get(1,"key_check");
	const auto version=d.type(d.get(inv,"version"));
	if(version=='4' && !allowV4){ return false; }
	if((version!='1'&&version!='2'&&version!='3'&&version!='4') || !(version=='4'?d.fields(inv,{"version","items","replacements","device_ids"}):version=='3'?d.fields(inv,{"version","items","replacements"}):d.fields(inv,{"version","items"})) || d.type(items)!='[' || d.type(bindings)!='{' || (d.count(bindings)?!d.hex(check,64):d.type(check)!='n')){ return false; }
	for(unsigned i=items+1;i<d.next(items);i=d.next(i)){ if(!item(d,i,version) || findItem(d,items,d.get(i,"id"))!=i){ return false; } }
	for(unsigned k=bindings+1;k<d.next(bindings);k=d.next(k+1)){
		const auto i=findItem(d,items,k+1); if(!d.hex(k,64) || !i || !d.literal(d.get(i,"kind"),"fido2-discoverable") || !d.literal(d.get(i,"source"),"device")){ return false; }
		for(unsigned j=bindings+1;j<k;j=d.next(j+1)){ if(d.rawEqual(j+1,d,k+1)){ return false; } }
	}
	if(version=='4'){
		const auto ids=d.get(inv,"device_ids"); if(d.type(ids)!='{' || d.count(ids)>d.count(items)){ return false; }
		for(unsigned k=ids+1;k<d.next(ids);k=d.next(k+1)){
			RecoveryDeviceId id; const auto v=k+1;
			if(!findItem(d,items,k) || d.type(v)!='"' || d.length(v)!=38 || !decodeRecoveryDeviceId(id,reinterpret_cast<const char*>(d.data(v)+1),36)){ return false; }
		}
	}
	if(version=='3' || version=='4'){
		if(d.type(links)!='{'){ return false; }
		for(unsigned k=links+1;k<d.next(links);k=d.next(k+1)){
			const auto a=findItem(d,items,k),b=findItem(d,items,k+1); if(!a || !b || a==b || !passkey(d,a) || !passkey(d,b)){ return false; }
			for(auto key:{"rp_id","account"}){ const auto x=d.get(a,key); if(!d.label(x,256,true) || !d.rawEqual(x,d,d.get(b,key))){ return false; } }
			for(unsigned j=links+1;j<k;j=d.next(j+1)){ if(d.rawEqual(j+1,d,k+1)){ return false; } }
			unsigned current=k+1; for(unsigned n=0;current;n++){ if(n>=d.count(links)){ return false; } current=d.get(links,d,current); }
		}
	}
	return true;
}
enum class DeviceAssociation { Match, Missing, Invalid };
// schema検証済み文書の対象レコードについて、認証済み個体IDを照合する。
inline DeviceAssociation recoveryDeviceAssociation(const Document& d,unsigned inv,unsigned item,const RecoveryDeviceId& current){
	using R=DeviceAssociation;
	if(!current.valid() || !item || !d.hex(d.get(item,"id"),32)){ return R::Invalid; }
	if(d.type(d.get(inv,"version"))!='4'){ return R::Missing; }
	const auto mapping=d.get(inv,"device_ids"),v=d.get(mapping,d,d.get(item,"id"));
	if(d.type(mapping)!='{'){ return R::Invalid; }
	if(!v){ return R::Missing; }
	RecoveryDeviceId stored;
	if(d.type(v)!='"' || d.length(v)!=38 || !decodeRecoveryDeviceId(stored,reinterpret_cast<const char*>(d.data(v)+1),36)){ return R::Invalid; }
	if(stored!=current){ return R::Invalid; }
	return R::Match;
}
}
// メモ編集専用。明示した台帳ID以外の項目・照合表・日時・関連付けを変更できない。
class InventoryMetadataValidator {
	const char* target_;
	const bool allowV4_;
public:
	// v4は評価時の明示指定のみ。通常の製品経路では拒否する。
	explicit InventoryMetadataValidator(const char* target,bool allowV4=false):target_(target),allowV4_(allowV4){}
	bool valid(const std::uint8_t* p,std::size_t n) const{ inventory_schema_detail::Document d(p,n); return d.read() && inventory_schema_detail::schema(d,allowV4_); }
	bool transition(const std::uint8_t* p,std::size_t n,const std::uint8_t* q,std::size_t m) const{
		using namespace inventory_schema_detail;
		Document a(p,n),b(q,m); if(!target_ || !a.read() || !b.read() || !schema(a,allowV4_) || !schema(b,allowV4_)){ return false; }
		for(auto key:{"bindings","key_check"}){ if(!a.equal(a.get(1,key),b,b.get(1,key))){ return false; } }
		const auto ai=a.get(1,"inventory"),bi=b.get(1,"inventory"),as=a.get(ai,"items"),bs=b.get(bi,"items");
		const auto av=a.type(a.get(ai,"version")),bv=b.type(b.get(bi,"version")); const bool migrate=av=='1' && bv=='2';
		if((av!=bv && !migrate) || ((av=='3' || av=='4') && !a.equal(a.get(ai,"replacements"),b,b.get(bi,"replacements"))) || (av=='4' && !a.equal(a.get(ai,"device_ids"),b,b.get(bi,"device_ids"))) || a.count(as)!=b.count(bs)){ return false; }
		bool selected=false;
		for(unsigned i=as+1,j=bs+1;i<a.next(as);i=a.next(i),j=b.next(j)){
			const bool match=a.literal(a.get(i,"id"),target_); if(match){ if(!passkey(a,i)){ return false; } selected=true; }
			for(auto key:{"id","kind","device","service","rp_id","account","source","presence","pin_configured","recovery","times"}){ if(!a.equal(a.get(i,key),b,b.get(j,key))){ return false; } }
			if(!match && !a.equal(a.get(i,"comment"),b,b.get(j,"comment"))){ return false; }
			if(migrate){ if(b.literal(b.get(j,"display_label"),"")==match){ return false; } }
			else if(av!='1' && !match && !a.equal(a.get(i,"display_label"),b,b.get(j,"display_label"))){ return false; }
		}
		return selected;
	}
	// 元文書を変更せず、検査済みのUTF-8入力から保存候補を生成する。
	template<std::size_t C> bool plan(SecretBuffer<C>& out,std::size_t& size,const std::uint8_t* p,std::size_t n,const std::uint8_t* comment,std::size_t cn,const std::uint8_t* label,std::size_t ln) const{
		using namespace inventory_schema_detail;
		size=0; Document d(p,n); if(!target_ || !d.read() || !schema(d,allowV4_) || !text(comment,cn,512,false,false) || !text(label,ln,128,false,false)){ return false; }
		const auto inv=d.get(1,"inventory"),items=d.get(inv,"items"),ver=d.get(inv,"version"); const bool migrate=d.type(ver)=='1' && ln;
		unsigned selected=0; for(unsigned i=items+1;i<d.next(items);i=d.next(i)){ if(d.literal(d.get(i,"id"),target_)){ selected=i; break; } }
		if(!selected || !passkey(d,selected)){ return false; }
		SecretBuffer<C> candidate; std::size_t used=0,offset=0;
		auto append=[&](const std::uint8_t* q,std::size_t len){ if(len>C-used){ return false; } if(len){ std::memcpy(candidate.data()+used,q,len); } used+=len; return true; };
		auto ascii=[&](const char* s){ return append(reinterpret_cast<const std::uint8_t*>(s),std::strlen(s)); };
		auto quoted=[&](const std::uint8_t* q,std::size_t len){ if(!ascii("\"")){ return false; } for(std::size_t i=0;i<len;++i){ if((q[i]=='"'||q[i]=='\\') && !ascii("\\")){ return false; } if(!append(q+i,1)){ return false; } } return ascii("\""); };
		// トークン順に置換するため、フィールド順序が異なる入力も扱える。
		const auto ct=d.get(selected,"comment"),lt=d.get(selected,"display_label");
		for(unsigned k=1;k<d.next(1);++k){
			if(k==ct || k==lt || (migrate&&k==ver)){
				if(d.begin(k)<offset || !append(p+offset,d.begin(k)-offset)){ return false; }
				if(k==ct){ if(!quoted(comment,cn)){ return false; } } else if(k==lt){ if(!quoted(label,ln)){ return false; } } else if(!ascii("2")){ return false; }
				offset=d.end(k);
			}
			if(migrate){
				for(unsigned i=items+1;i<d.next(items);i=d.next(i)){ if(d.next(i)==k+1){ const auto end=d.end(i)-1; if(end<offset || !append(p+offset,end-offset) || !ascii(",\"display_label\":") || !(i==selected?quoted(label,ln):ascii("\"\""))){ return false; } offset=end; } }
			}
		}
		if(!append(p+offset,n-offset) || !transition(p,n,candidate.data(),used)){ return false; }
		out.clear(); std::memcpy(out.data(),candidate.data(),used); size=used; return true;
	}
};
}
