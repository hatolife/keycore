#pragma once
#include <cstdio>

namespace {
struct Capture {
	Applet app;
	Peer peer;
	Bytes random=fresh(24),trace;
	Capture(const Source& source,Wire& retained):app(source){
		peer.selected=profile().version;
		app.retained=&retained;
		peer.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		peer.observe=[&](bool input,Byte b){ trace.push_back(input?1:0); trace.push_back(b); };
	}
	void write(std::FILE* out){
		const unsigned n=peer.clocks;
		CHECK(peer.halted && !peer.ena && n && n<2048 && trace.size()==n*2);
		const Byte lengths[]={Byte(n),Byte(n>>8)};
		CHECK(std::fwrite(lengths,1,2,out)==2 && std::fwrite(trace.data(),1,n*2,out)==n*2);
	}
};
}
