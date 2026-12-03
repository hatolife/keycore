#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace keycore {
namespace inventory_document_detail {
// 本体内の正規UTF-8 JSONを直接参照し、平文の文字列を別バッファへ複製しない。
struct Span { std::uint16_t pos=0, size=0; };
class Reader {
	const std::uint8_t* data_; std::size_t size_, pos_=0;
public:
	Reader(const std::uint8_t* data,std::size_t size):data_(data),size_(size){}
	std::size_t position() const{ return pos_; }
	bool done() const{ return pos_==size_; }
	bool take(char c){ if(pos_==size_ || data_[pos_]!=static_cast<std::uint8_t>(c)){ return false; } ++pos_; return true; }
	bool literal(const char* s){ const auto n=std::strlen(s); if(n>size_-pos_ || std::memcmp(data_+pos_,s,n)){ return false; } pos_+=n; return true; }
	Span span(std::size_t start) const{ return {static_cast<std::uint16_t>(start),static_cast<std::uint16_t>(pos_-start)}; }
	bool eq(Span a,const char* s) const{ return a.size==std::strlen(s) && !std::memcmp(data_+a.pos,s,a.size); }
	bool eq(Span a,Span b) const{ return a.size==b.size && !std::memcmp(data_+a.pos,data_+b.pos,a.size); }
	bool eq(Span a,const Reader& r,Span b) const{ return a.size==b.size && !std::memcmp(data_+a.pos,r.data_+b.pos,a.size); }
	const std::uint8_t* bytes(Span a) const{ return data_+a.pos; }
	// Python ensure_ascii=Falseの出力に限定する。引用符・逆斜線以外のエスケープは受理しない。
	bool string(Span& out,std::size_t max,bool required=false){
		if(!take('"')){ return false; } const auto start=pos_; std::size_t count=0; bool nonblank=false;
		while(pos_<size_ && data_[pos_]!='"'){
			std::uint32_t cp=data_[pos_++];
			if(cp=='\\'){
				if(pos_==size_ || (data_[pos_]!='"' && data_[pos_]!='\\')){ return false; } cp=data_[pos_++];
			}else if(cp>=0x80){
				unsigned n=0; std::uint32_t minimum=0;
				if(cp>=0xc2 && cp<=0xdf){ n=1; minimum=0x80; cp&=0x1f; }
				else if(cp>=0xe0 && cp<=0xef){ n=2; minimum=0x800; cp&=0xf; }
				else if(cp>=0xf0 && cp<=0xf4){ n=3; minimum=0x10000; cp&=7; }
				else{ return false; }
				if(n>size_-pos_){ return false; }
				while(n--){ const auto b=data_[pos_++]; if((b&0xc0)!=0x80){ return false; } cp=(cp<<6)|(b&0x3f); }
				if(cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)){ return false; }
			}
			if(cp<32 || ++count>max){ return false; }
			if(cp!=32 && cp!=0x85 && cp!=0xa0 && cp!=0x1680 && !(cp>=0x2000 && cp<=0x200a) && cp!=0x2028 && cp!=0x2029 && cp!=0x202f && cp!=0x205f && cp!=0x3000){ nonblank=true; }
		}
		out=span(start); return (!required || nonblank) && take('"');
	}
	bool hex(Span& s,std::size_t n){
		if(!string(s,n) || s.size!=n){ return false; }
		for(std::size_t i=0;i<n;++i){ const auto c=bytes(s)[i]; if(!(c>='0' && c<='9') && !(c>='a' && c<='f')){ return false; } } return true;
	}
	template<std::size_t N> int key(const std::array<const char*,N>& names){ Span s; if(!string(s,64) || !take(':')){ return -1; } for(std::size_t i=0;i<N;++i){ if(eq(s,names[i])){ return static_cast<int>(i); } } return -1; }
	template<std::size_t N> int choice(const std::array<const char*,N>& names){ Span s; if(!string(s,64)){ return -1; } for(std::size_t i=0;i<N;++i){ if(eq(s,names[i])){ return static_cast<int>(i); } } return -1; }
};
inline bool bit(unsigned& seen,int k){ if(k<0 || (seen&(1u<<k))){ return false; } seen|=1u<<k; return true; }
inline unsigned number(const std::uint8_t* p,unsigned n){ unsigned v=0; for(unsigned i=0;i<n;++i){ if(p[i]<'0' || p[i]>'9'){ return 100000u; } v=v*10+p[i]-'0'; } return v; }
inline bool date(const Reader& r,Span value,int precision){
	if(value.size!=(precision==0?10:20)){ return false; } const auto* p=r.bytes(value);
	if(p[4]!='-' || p[7]!='-'){ return false; }
	const auto y=number(p,4),m=number(p+5,2),d=number(p+8,2);
	if(!y || y>9999 || !m || m>12 || !d){ return false; }
	const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
	if(d>days[m-1]+(m==2 && y%4==0 && (y%100!=0 || y%400==0))){ return false; }
	return precision==0 || (p[10]=='T' && p[13]==':' && p[16]==':' && p[19]=='Z' && number(p+11,2)<24 && number(p+14,2)<60 && number(p+17,2)<60);
}
inline bool time(Reader& r){
	if(r.literal("null")){ return true; } if(!r.take('{')){ return false; }
	const std::array<const char*,4> keys{{"value","precision","source","confidence"}};
	const std::array<const char*,2> precision{{"day","second"}};
	const std::array<const char*,4> source{{"device","user","backup","host"}};
	const std::array<const char*,3> confidence{{"verified","reported","estimated"}};
	unsigned seen=0; Span value; int p=-1;
	do{ const int k=r.key(keys); if(!bit(seen,k)){ return false; }
		switch(k){ case 0: if(!r.string(value,20)){ return false; } break; case 1: p=r.choice(precision); if(p<0){ return false; } break; case 2: if(r.choice(source)<0){ return false; } break; case 3: if(r.choice(confidence)<0){ return false; } break; }
	}while(r.take(','));
	return seen==15 && r.take('}') && date(r,value,p);
}
inline bool times(Reader& r){
	const std::array<const char*,7> keys{{"created_at","registered_at","first_seen_at","last_verified_at","replaced_at","deleted_at","last_used_at"}};
	if(!r.take('{')){ return false; } unsigned seen=0;
	do{ const int k=r.key(keys); if(!bit(seen,k) || !time(r)){ return false; } }while(r.take(','));
	return seen==127 && r.take('}');
}
enum Field { Id,Kind,Device,Service,Rp,Account,Comment,Source,Presence,Pin,Recovery,Times,Display,FieldCount };
struct Item {
	std::array<Span,FieldCount> fields{}; Span id{},rp{},account{}; int kind=-1,source=-1,pin=-1; unsigned seen=0; bool rpNonblank=false,accountNonblank=false,displayNonempty=false;
};
inline bool nonblank(const Reader& r,Span s){
	// JSON文字列の空白判定は文字列検証と同じUnicode規則にする。
	Reader part(r.bytes(s)-1,static_cast<std::size_t>(s.size)+2); Span ignored; return part.string(ignored,256,true);
}
inline bool item(Reader& r,Item& out){
	const std::array<const char*,FieldCount> keys{{"id","kind","device","service","rp_id","account","comment","source","presence","pin_configured","recovery","times","display_label"}};
	const std::array<const char*,7> kinds{{"fido2-discoverable","fido2-nondiscoverable","u2f","fido-pin","manager-pin","totp","hotp"}};
	const std::array<const char*,4> sources{{"device","user","backup","host"}};
	const std::array<const char*,3> presence{{"present","removed","unknown"}};
	const std::array<const char*,5> recovery{{"pending","registered","old-registration-removed","deferred","not-required"}};
	if(!r.take('{')){ return false; }
	do{ const int k=r.key(keys); if(!bit(out.seen,k)){ return false; } const auto start=r.position(); Span s;
		switch(k){
		case Id: if(!r.hex(out.id,32)){ return false; } break;
		case Kind: out.kind=r.choice(kinds); if(out.kind<0){ return false; } break;
		case Device: if(!r.string(s,128,true)){ return false; } break;
		case Service: if(!r.string(s,256)){ return false; } break;
		case Rp: if(!r.string(out.rp,253)){ return false; } out.rpNonblank=nonblank(r,out.rp); break;
		case Account: if(!r.string(out.account,256)){ return false; } out.accountNonblank=nonblank(r,out.account); break;
		case Comment: if(!r.string(s,512)){ return false; } break;
		case Source: out.source=r.choice(sources); if(out.source<0){ return false; } break;
		case Presence: if(r.choice(presence)<0){ return false; } break;
		case Pin: if(r.literal("null")){ out.pin=0; }else if(r.literal("false")){ out.pin=1; }else if(r.literal("true")){ out.pin=2; }else{ return false; } break;
		case Recovery: if(r.choice(recovery)<0){ return false; } break;
		case Times: if(!times(r)){ return false; } break;
		case Display: if(!r.string(s,128)){ return false; } out.displayNonempty=s.size!=0; break;
		}
		out.fields[k]=r.span(start);
	}while(r.take(','));
	if((out.seen!=4095 && out.seen!=8191) || !r.take('}')){ return false; }
	if(out.kind==3 || out.kind==4){ if(out.rp.size || out.account.size){ return false; } }else if(out.pin){ return false; }
	return out.kind<3 || !out.displayNonempty;
}
struct Pair { Span key{},value{}; };
template<std::size_t Max> struct Document {
	std::array<Item,Max> items{}; std::array<Pair,Max> links{},bindings{}; std::size_t count=0,linkCount=0,bindingCount=0; int version=0; Span check{},inventory{},linkRaw{},bindingRaw{},checkRaw{};
	int find(const Reader& r,Span id) const{ for(std::size_t i=0;i<count;++i){ if(r.eq(items[i].id,id)){ return static_cast<int>(i); } } return -1; }
};
template<std::size_t Max> bool pairs(Reader& r,std::array<Pair,Max>& out,std::size_t& count,std::size_t keyLen){
	if(!r.take('{')){ return false; } if(r.take('}')){ return true; }
	do{ if(count==Max || !r.hex(out[count].key,keyLen) || !r.take(':') || !r.hex(out[count].value,32)){ return false; }
		for(std::size_t i=0;i<count;++i){ if(r.eq(out[i].key,out[count].key) || r.eq(out[i].value,out[count].value)){ return false; } } ++count;
	}while(r.take(',')); return r.take('}');
}
template<std::size_t Max> bool inventory(Reader& r,Document<Max>& doc){
	const std::array<const char*,3> keys{{"version","items","replacements"}};
	if(!r.take('{')){ return false; } unsigned seen=0;
	do{ const int k=r.key(keys); if(!bit(seen,k)){ return false; }
		if(k==0){ if(r.take('1')){ doc.version=1; }else if(r.take('2')){ doc.version=2; }else if(r.take('3')){ doc.version=3; }else{ return false; } }
		else if(k==1){ if(!r.take('[')){ return false; } if(!r.take(']')){ do{ if(doc.count==Max || !item(r,doc.items[doc.count])){ return false; } for(std::size_t i=0;i<doc.count;++i){ if(r.eq(doc.items[i].id,doc.items[doc.count].id)){ return false; } } ++doc.count; }while(r.take(',')); if(!r.take(']')){ return false; } } }
		else{ const auto start=r.position(); if(!pairs(r,doc.links,doc.linkCount,32)){ return false; } doc.linkRaw=r.span(start); }
	}while(r.take(','));
	if(seen!=(doc.version==3?7u:3u) || !r.take('}')){ return false; }
	for(std::size_t i=0;i<doc.count;++i){ if(doc.items[i].seen!=(doc.version>=2?8191u:4095u)){ return false; } }
	for(std::size_t i=0;i<doc.linkCount;++i){
		const int a=doc.find(r,doc.links[i].key),b=doc.find(r,doc.links[i].value); if(a<0 || b<0 || a==b){ return false; }
		const auto& x=doc.items[a]; const auto& y=doc.items[b];
		if(x.kind>=3 || y.kind>=3 || !x.rpNonblank || !x.accountNonblank || !r.eq(x.rp,y.rp) || !r.eq(x.account,y.account)){ return false; }
		Span next=doc.links[i].value; std::size_t hops=0;
		for(;;){ std::size_t j=0; while(j<doc.linkCount && !r.eq(doc.links[j].key,next)){ ++j; } if(j==doc.linkCount){ break; } if(++hops>doc.linkCount){ return false; } next=doc.links[j].value; }
	}
	return true;
}
template<std::size_t Max> bool local(Reader& r,Document<Max>& doc){
	const std::array<const char*,4> keys{{"version","inventory","bindings","key_check"}};
	if(!r.take('{')){ return false; } unsigned seen=0;
	do{ const int k=r.key(keys); if(!bit(seen,k)){ return false; } const auto start=r.position();
		if(k==0){ if(!r.take('1')){ return false; } }
		else if(k==1){ if(!inventory(r,doc)){ return false; } doc.inventory=r.span(start); }
		else if(k==2){ if(!pairs(r,doc.bindings,doc.bindingCount,64)){ return false; } doc.bindingRaw=r.span(start); }
		else{ if(!r.literal("null") && !r.hex(doc.check,64)){ return false; } doc.checkRaw=r.span(start); }
	}while(r.take(','));
	if(seen!=15 || !r.take('}') || !r.done() || (doc.bindingCount!=0)!=(doc.check.size!=0)){ return false; }
	for(std::size_t i=0;i<doc.bindingCount;++i){ const int j=doc.find(r,doc.bindings[i].value); if(j<0 || doc.items[j].kind!=0 || doc.items[j].source!=0){ return false; } }
	return true;
}
}
// 正規化済み本体台帳の形式検査。EditPasskeyMetadataに限定した遷移だけを許可する。
// 他操作（取込み・復元・再照合等）の候補生成/権限検証には流用しない。
template<std::size_t MaxItems=16,std::size_t MaxBytes=4096> class InventoryMetadataValidator {
	static_assert(MaxItems>0 && MaxItems<=1024 && MaxBytes>0 && MaxBytes<=65535,"invalid inventory bounds");
	using Doc=inventory_document_detail::Document<MaxItems>;
	using Reader=inventory_document_detail::Reader;
	static bool bounds(const std::uint8_t* p,std::size_t n){ return p && n && n<=MaxBytes; }
public:
	bool valid(const std::uint8_t* p,std::size_t n) const{ if(!bounds(p,n)){ return false; } Reader r(p,n); Doc doc; return inventory_document_detail::local(r,doc); }
	bool transition(const std::uint8_t* old,std::size_t oldSize,const std::uint8_t* next,std::size_t nextSize) const{
		using namespace inventory_document_detail;
		if(!bounds(old,oldSize) || !bounds(next,nextSize)){ return false; }
		Reader a(old,oldSize),b(next,nextSize); Doc x,y;
		if(!local(a,x) || !local(b,y) || x.count!=y.count || (x.version!=y.version && !(x.version==1 && y.version==2)) || !a.eq(x.bindingRaw,b,y.bindingRaw) || !a.eq(x.checkRaw,b,y.checkRaw) || !a.eq(x.linkRaw,b,y.linkRaw)){ return false; }
		std::size_t changed=0; bool labelAdded=false;
		for(std::size_t i=0;i<x.count;++i){ const auto& l=x.items[i]; const auto& r=y.items[i]; bool edit=false;
			for(unsigned k=0;k<FieldCount;++k){
				if(k==Display && x.version==1 && y.version==2){ if(r.displayNonempty){ edit=true; labelAdded=true; } continue; }
				if(a.eq(l.fields[k],b,r.fields[k])){ continue; }
				if(k!=Comment && k!=Display){ return false; } edit=true;
			}
			if(edit && (l.kind>=3 || ++changed>1)){ return false; }
		}
		return x.version==y.version || labelAdded;
	}
};
}
