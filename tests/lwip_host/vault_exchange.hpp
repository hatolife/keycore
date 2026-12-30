#pragma once
// 既存のPairedループバックと同じTLS設定・TCPクライアントで試験する。実ネットワークには接続しない。
namespace {
void testVaultPassword(Random& rng,const std::string& root){
	using Client=TlsClient<PairedFixture>;
	using Registry=PairedFixture::Registry;
	auto path=[&](const char* name,const char* ext){ return root+"/"+name+ext; };
	Identity server(path("server",".crt").c_str(),path("server",".key").c_str(),rng);
	Identity registered(path("registered",".crt").c_str(),path("registered",".key").c_str(),rng);
	Identity unknown(path("unknown",".crt").c_str(),path("unknown",".key").c_str(),rng);
	mbedtls_x509_crt ca; mbedtls_x509_crt_init(&ca);
	CHECK(mbedtls_x509_crt_parse_file(&ca,path("ca",".crt").c_str())==0);
	{
		PairedFixture f(rng,server,registered,ca);
		vault_tls_test::PasswordPort port(f.access);
		f.passwords=&port;
		CHECK(Registry::add(Registry::initial(),f.fingerprint,ManagerClientResource::Password,7,f.image));
		std::string request="POST /api/v1/paired-password HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nX-KeyCore-CSRF: 1234567890abcdef1234567890abcdef\r\nContent-Type: application/octet-stream\r\nContent-Length: 16\r\n\r\n";
		for(unsigned v:{1u,7u}){ request.push_back(static_cast<char>(v)); request.append(7,'\0'); }
		{
			Client c(f,ca,"keycore.test",&registered);
			const auto start=std::chrono::steady_clock::now();
			CHECK(c.handshake() && port.issued==1);
			// 既存の1接続制限。別のTCPソケットにセッション・許可を移さない。
			{
				TcpClient<PairedFixture> second(f,443);
				for(unsigned i=0;i<100 && !second.failed;++i){ f.poll(); }
				CHECK(second.failed && port.issued==1);
			}
			auto response=c.request(request);
			const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
			const auto body=response.find("\r\n\r\n");
			CHECK(response.find("HTTP/1.1 200 ")==0 && response.find("Cache-Control: no-store\r\n")<body);
			CHECK(body!=std::string::npos && response.size()==body+4+32);
			CHECK(!mbedtls_ct_memcmp(response.data()+body+4,port.input.other.data(),32));
			mbedtls_platform_zeroize(&response[0],response.size());
			CHECK(f.success==1 && f.calls==1 && port.authority.head.revision==5);
			std::cout<<"mTLS+PBKDF2+vault single transfer "<<elapsed<<" us, owner verification "<<port.kdfMicros
				<<" us, sizeof(port) "<<sizeof(port.port)<<", sizeof(transport) "<<sizeof(f.transport)<<" PASS\n";
		}
		auto denied=[&](const std::string& req,auto alter){
			const auto failures=f.failure;
			Client c(f,ca,"keycore.test",&registered);
			CHECK(c.handshake());
			alter();
			for(unsigned i=0;i<2000 && f.failure==failures;++i){
				const int r=mbedtls_ssl_write(&c.ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size());
				if(r>0){ CHECK(r==static_cast<int>(req.size())); break; }
				f.poll();
				if(!TcpClient<PairedFixture>::pending(r)){ break; }
			}
			for(unsigned i=0;i<2000 && f.failure==failures;++i){ f.poll(); }
			unsigned char b[101];
			CHECK(f.failure==failures+1 && f.success==1 && mbedtls_ssl_read(&c.ssl,b,sizeof(b))<=0);
		};
		std::string wrong=request;
		wrong[wrong.size()-8]=8;
		denied(wrong,[](){});
		wrong=request; wrong[wrong.size()-16]=0;
		denied(wrong,[](){});
		wrong=request; wrong.replace(wrong.find("paired-password"),15,"paired-otp");
		denied(wrong,[](){});
		denied(request,[&](){ ticks+=5000; });
		const auto registration=f.image;
		denied(request,[&](){ CHECK(Registry::revoke(registration,1,f.image)); });
		f.image=registration;
		CHECK(f.calls==1);
		const auto count=port.authority.head.revision;
		port.allow=false;
		{ Client c(f,ca,"keycore.test",&registered); c.handshake(); f.poll(); }
		CHECK(count==port.authority.head.revision && !f.tls.established());
		port.allow=true; port.wrong=true;
		{ Client c(f,ca,"keycore.test",&registered); c.handshake(); f.poll(); }
		CHECK(port.status().attempts==4 && !f.tls.established());
		port.wrong=false; port.slow=true;
		{ Client c(f,ca,"keycore.test",&registered); c.handshake(); f.poll(); }
		CHECK(port.status().attempts==5 && !f.tls.established());
		port.slow=false;
		{ Client c(f,ca,"keycore.test",&unknown); CHECK(!c.handshake()); }
		f.poll();
		denied(request,[&](){ CHECK(port.rotate()); });
		denied(request,[&](){ CHECK(port.put(2,port.input.factor)); });
		CHECK(f.success==1 && f.calls==1);
		f.transport.stop(); f.passwords=nullptr;
		std::cout<<"Paired password concurrent refusal, scope, sequence, expiry, revocation, owner rotation and vault update PASS\n";
	}
	mbedtls_x509_crt_free(&ca);
}
}
