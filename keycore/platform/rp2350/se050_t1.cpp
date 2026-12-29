#include "se050_t1.hpp"
extern "C" {
#include <phNxpEseProto7816_3.h>
#include <phNxpEsePal_i2c.h>
#include <sm_timer.h>
#include <fsl_sss_ftr.h>
extern phNxpEseProto7816_t phNxpEseProto7816_3_Var;
extern phNxpEse_Context_t gnxpese_ctxt;
}
#if !defined(T1oI2C_UM11225) || !SSS_HAVE_APPLET_SE05X_C || !SSS_HAVE_SE05X_VER_03_XX || defined(T1OI2C_RETRY_ON_I2C_FAILED)
#error NXP SE050C and bounded UM11225 evaluation required
#endif
static_assert(MAX_DATA_LEN==260 && I2C_BUS_0==0 && SMCOM_I2C_ADDRESS==(0x48<<1),"unexpected NXP transport");

namespace {
using Byte=std::uint8_t;
using keycore::nxp_detail::Io;
constexpr Byte Select[]={0,0xa4,4,0,16,0xa0,0,0,3,0x96,0x54,0x53,0,0,0,1,3,0,0,0,0,0};
constexpr Byte Version[]={0x80,4,0,0x20,11};

// 同期・選択・版照合は固定。認証経路も要求ごとに1フレームだけを許し、再送や別種の要求は線上に出さない。
class Transaction {
	enum class Part { Write, Header, Length, Body, Done };
	Part part_=Part::Write;
	Io io_;
	const std::uint32_t opened_;
	std::uint32_t start_,last_;
	const Byte* command_=nullptr;
	std::size_t size_=0,cap_=0;
	unsigned received_=0;
	unsigned request_=0,polls_=0;
	bool failed_=false;
	static constexpr unsigned LimitUs=500000;
public:
	explicit Transaction(Io io):io_(io),opened_(io.us(io.context)),start_(opened_),last_(start_){}
	bool good(){
		if(failed_){ return false; }
		const auto now=io_.us(io_.context);
		if(now-opened_>=30000000 || now-start_>=LimitUs || now-last_>=LimitUs){ return fail(); }
		last_=now; return true;
	}
	bool fail(){ failed_=true; return false; }
	bool done(){ return good() && part_==Part::Done; }
	bool next(){
		if(!done() || request_>=2){ return fail(); }
		++request_; polls_=0; part_=Part::Write;
		return true;
	}
	bool available(){
		// 承認待ち中はフレーム転送期限を延長せず、次の正規要求の開始時にだけ計り直す。
		if(failed_ || !io_.current(io_.context) || part_!=Part::Done || request_<2 || io_.us(io_.context)-opened_>=30000000){ return fail(); }
		return true;
	}
	bool transfer(const Byte* bytes,std::size_t n,Byte* out,std::size_t capacity,std::size_t& used){
		used=0;
		if(!available() || request_>=69 || !bytes || n<12 || n>128 || !out || capacity<2){ return fail(); }
		// 版照合後は最初に許可範囲のCreateSession。その後はProcessSessionCmdのみ。
		if(request_==2){
			constexpr Byte create[]={0x80,4,0,0x1b,6,0x41,4,0x4b,0x41};
			if(n!=12 || !std::equal(create,create+sizeof(create),bytes) || !(bytes[9]|bytes[10]) || bytes[11]!=12){ return fail(); }
		}else if(n<23 || bytes[0]!=0x80 || bytes[1]!=5 || bytes[2] || bytes[3] || bytes[4]+6u!=n ||
			bytes[5]!=0x10 || bytes[6]!=8 || bytes[15]!=0x41 || bytes[16]+18u!=n || bytes[n-1] ||
			(request_==3?(bytes[17]!=0x80 || bytes[18]!=0x50):(bytes[17]!=0x84 || (request_==4 && bytes[18]!=0x82)))){ return fail(); }
		keycore::SecretBuffer<128> copy;
		std::copy_n(bytes,n,copy.data());
		command_=bytes; size_=n; cap_=std::min<std::size_t>(capacity,90); received_=0;
		++request_; part_=Part::Write; polls_=0; start_=last_=io_.us(io_.context);
		phNxpEse_data cmd{static_cast<std::uint32_t>(n),copy.data()},rsp{static_cast<std::uint32_t>(cap_),out};
		const bool ok=phNxpEse_Transceive(nullptr,&cmd,&rsp)==ESESTATUS_SUCCESS && done() &&
			rsp.len==received_ && rsp.len>=2 && rsp.len<=cap_;
		command_=nullptr;
		if(!ok){ return fail(); }
		used=rsp.len;
		return true;
	}
	Byte sequence() const{ return (request_&1u)?0:0x40; }
	bool write(const Byte* p,std::size_t n){
		const Byte pcb=request_?sequence():0xc0;
		const auto len=request_==0?0u:request_==1?sizeof(Select):request_==2?sizeof(Version):size_;
		const auto* expected=request_==1?Select:request_==2?Version:command_;
		if(!good() || part_!=Part::Write || !p || n!=len+5 || p[0]!=0x5a || p[1]!=pcb ||
			p[2]!=len || (len && (!expected || !std::equal(p+3,p+3+len,expected))) ||
			!io_.send(io_.context,p,n) || !good()){ return fail(); }
		part_=Part::Header; return true;
	}
	bool read(Byte* p,std::size_t n){
		const Byte pcb=request_?sequence():0xe0;
		const auto len=request_==0?0u:request_==1?9u:request_==2?11u:received_;
		if(!good() || !p || !((part_==Part::Header && n==2) || (part_==Part::Length && n==1) ||
			(part_==Part::Body && n==len+2u)) || !io_.receive(io_.context,p,n) || !good()){ return fail(); }
		if(part_==Part::Header){
			if(!p[0] && !p[1] && ++polls_<=32){ return true; }
			if(p[0]!=0xa5 || p[1]!=pcb){ return fail(); }
			part_=Part::Length;
		}else if(part_==Part::Length){
			if(request_>2){
				if(p[0]<2 || p[0]>cap_){ return fail(); }
				received_=p[0];
			}else if(p[0]!=len){ return fail(); }
			part_=Part::Body;
		}else{ part_=Part::Done; }
		return true;
	}
	void delay(std::uint32_t ms){
		if(!good() || ms>50){ fail(); return; }
		const auto begin=io_.us(io_.context);
		for(unsigned i=0;i<2000000;++i){
			const auto elapsed=io_.us(io_.context)-begin;
			if(elapsed>=LimitUs || !good()){ break; }
			if(elapsed>=ms*1000){ return; }
		}
		fail();
	}
};
// 固定版NXPのグローバルコンテキストと同じく、Secure側コア0で排他的に使用する。
Transaction* active=nullptr;

template<std::size_t N> bool exchange(const Byte (&command)[N],Byte* out,std::uint32_t length){
	std::array<Byte,N> copy;
	std::copy_n(command,N,copy.begin());
	phNxpEse_data cmd{N,copy.data()},rsp{length,out};
	return active->next() && phNxpEse_Transceive(nullptr,&cmd,&rsp)==ESESTATUS_SUCCESS && active->done() &&
		rsp.len==length && out[length-2]==0x90 && out[length-1]==0;
}
}

extern "C" {
i2c_error_t axI2CInit(void** ptr,const char* device){
	if(!active || !active->good() || device || !ptr){ return I2C_FAILED; }
	*ptr=active; return I2C_OK;
}
void axI2CTerm(void* ptr,int mode){
	if(active && (ptr!=active || mode)){ active->fail(); }
}
i2c_error_t axI2CWrite(void* ptr,unsigned char bus,unsigned char addr,unsigned char* p,unsigned short n){
	if(!active){ return I2C_FAILED; }
	if(ptr==active && !bus && addr==SMCOM_I2C_ADDRESS && active->write(p,n)){ return I2C_OK; }
	active->fail(); return I2C_FAILED;
}
i2c_error_t axI2CRead(void* ptr,unsigned char bus,unsigned char addr,unsigned char* p,unsigned short n){
	if(!active){ return I2C_FAILED; }
	if(ptr==active && !bus && addr==SMCOM_I2C_ADDRESS && active->read(p,n)){ return I2C_OK; }
	if(p && n<=MAX_DATA_LEN){ mbedtls_platform_zeroize(p,n); }
	active->fail(); return I2C_FAILED;
}
void sm_sleep(uint32_t ms){ if(active){ active->delay(ms); } }
}

namespace keycore {
namespace nxp_detail {
bool Selected::current() const{ return !closed_ && active && active->available(); }
bool Selected::transfer(const Byte* data,std::size_t n,Byte* out,std::size_t cap,std::size_t& len){
	return current() && active->transfer(data,n,out,cap,len);
}
bool probe(Io io,const std::array<Byte,7>& expected,void* context,Visit visit){
	if(!inUse() || active || !io.context || !io.send || !io.receive || !io.us || !io.current){ return false; }
	Transaction tx(io);
	struct Cleanup {
		bool opened=false;
		bool close(){
			if(!opened){ return false; }
			opened=false;
			return phNxpEse_close(nullptr)==ESESTATUS_SUCCESS;
		}
		~Cleanup(){
			close();
			mbedtls_platform_zeroize(&gnxpese_ctxt,sizeof(gnxpese_ctxt));
			mbedtls_platform_zeroize(&phNxpEseProto7816_3_Var,sizeof(phNxpEseProto7816_3_Var));
			active=nullptr;
		}
	} cleanup;
	active=&tx;
	// DPD直後に限り、NXPの再同期のみの経路を使用する。既存セッションは再開しない。
	const phNxpEse_initParams params{ESE_MODE_RESUME};
	SecretBuffer<11> out;
	phNxpEse_data empty{out.size(),out.data()};
	cleanup.opened=phNxpEse_open(nullptr,params,nullptr)==ESESTATUS_SUCCESS;
	const bool ok=cleanup.opened && phNxpEse_init(nullptr,params,&empty)==ESESTATUS_SUCCESS && tx.done() && !empty.len &&
		exchange(Select,out.data(),9) && std::equal(expected.begin(),expected.end(),out.data()) &&
		exchange(Version,out.data(),11) && out.data()[0]==0x41 && out.data()[1]==7 &&
		std::equal(expected.begin(),expected.end(),out.data()+2);
	Selected selected;
	const bool completed=ok && (!visit || (context && visit(context,selected)));
	const bool closed=cleanup.close();
	return completed && closed && tx.done();
}
}
}
