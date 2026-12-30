#pragma once
namespace {
void pending(Device& d,Session& s,Word i,TlsFrame& in,TlsFrame& reply){
	REQUIRE(s.start() && s.relay.poll());
	auto& monitor=s.monitor;
	bool nested=false;
	switch(i){
	case 0: in[3]=2; break;
	case 1: ++in[4]; break;
	case 2: ++in[8]; break;
	case 3: in.back()=1; break;
	case 4: in[14]=1; break;
	case 5: in[12]=0; in[16]=0; break;
	case 6: --monitor.tick; break;
	case 7: ++monitor.generation; break;
	case 8: monitor.live=false; break;
	case 9: monitor.tick+=30000; break;
	case 10: ++in[2]; break;
	case 11: REQUIRE(!s.start()); break;
	default:{
		struct Attempt { Session& target; TlsFrame& request; TlsFrame& reply; bool& ran; Word mode; };
		Attempt event{s,in,reply,nested,i};
		monitor.parameter=&event;
		monitor.during=[](void* p){
			auto& hook=*static_cast<Attempt*>(p);
			hook.target.monitor.during=nullptr;
			hook.ran=true;
			auto& r=hook.target.relay;
			switch(hook.mode){
			case 12: REQUIRE(!r.poll()); break;
			case 13: REQUIRE(r.step(hook.request,hook.reply)==TlsProgress::Denied); break;
			case 14: r.cancel(); break;
			case 15: REQUIRE(!hook.target.start()); break;
			}
		};
		REQUIRE(s.relay.step(in,reply)==TlsProgress::Denied && nested);
		break;
	}
	}
	REQUIRE(s.relay.step(in,reply)==TlsProgress::Denied && reply==TlsFrame{});
	REQUIRE(s.relay.closed() && !monitor.held && !s.policy.used && !s.policy.authorized && d.user.head.revision==3);
}
void framing(){
	using Frame=TlsFrameCodec;
	TlsFrame data{},reply{};
	Word channel=123;
	const Byte value=11;
	std::size_t size=0;
	REQUIRE(!Frame::pack(data,0,1,&value,1) && !Frame::pack(data,channel,0,&value,1));
	REQUIRE(!Frame::pack(data,channel,1,nullptr,1) && !Frame::pack(data,channel,1,&value,1009));
	REQUIRE(Frame::pack(data,channel,1,&value,1));
	for(unsigned i=0;i<data.size();++i){
		data[i]^=1;
		const bool ok=Frame::valid(data,channel,1,size);
		REQUIRE(ok==(i==3 || i==16 || i==13));
		if(ok){ REQUIRE(size==(i==13?257u:1u)); }
		data[i]^=1;
	}
	TlsRelayBio io;
	TlsFrame source;
	source.fill(0x55);
	REQUIRE(Frame::pack(data,channel,1,source.data(),1008) && io.start(data,1008,reply));
	REQUIRE(!io.start(data,1,reply) && !io.empty());
	Byte first=0;
	REQUIRE(io.receive(&io,&first,1)==1 && first==0x55);
	REQUIRE(io.send(&io,source.data(),source.size())==1008);
	REQUIRE(io.send(&io,&first,1)==MBEDTLS_ERR_SSL_WANT_WRITE);
	io.end();
	REQUIRE(!io.start(data,1008,reply) && io.start(data,0,reply));
	REQUIRE(io.receive(&io,source.data(),source.size())==1007 && io.empty());
	REQUIRE(io.receive(&io,&first,1)==MBEDTLS_ERR_SSL_WANT_READ && io.waiting());
	io.end();
	REQUIRE(io.receive(&io,&first,1)<0 && io.send(&io,&first,1)<0);
}
void limits(Device& device){
	framing();
	for(Word i=0;i<16;++i){
		Session s(device,50+i);
		TlsFrame in{},out{};
		// 完全な最初の受信枠の後、このテストで検査する1つの条件だけを変える。
		const Byte hello=22;
		REQUIRE(TlsFrameCodec::pack(in,s.monitor.channel,1,&hello,1));
		out.fill(0x55);
		pending(device,s,i,in,out);
	}
}
}
