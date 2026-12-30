#pragma once
#include "anchor_tls_peer.hpp"

namespace {
using Transport=AnchorTls<Lease>;
using Channel=AnchorChannel<Transport>;
using Anchored=IndependentAnchor<Channel>;
void server(int fd,const std::string& path,Fault fault,const AnchorScope& binding){
	Server peer(fd,fault,binding);
	Storage database{path,fault==Fault::Lost?Cut::LoseReply:Cut::None};
	auto challenge=[&](Byte* out,std::size_t n){
		CHECK(n==16);
		return fault!=Fault::Random && RAND_bytes(out,16)==1;
	};
	AnchorEndpoint<Server,Storage,decltype(challenge)> endpoint(peer,database,challenge,binding);
	while(peer.ready && endpoint.once()){}
}
template<class Task>
void withAnchorServer(const std::string& path,Fault fault,const AnchorScope& binding,Task task){
	int fd[2];
	CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,fd)==0);
	timeval limit{3,0};
	for(auto socket:fd){
		CHECK(!setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof(limit)));
		CHECK(!setsockopt(socket,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof(limit)));
	}
	std::cout.flush();
	const auto pid=fork();
	CHECK(pid>=0);
	if(!pid){
		close(fd[0]);
		server(fd[1],path,fault,binding);
		close(fd[1]);
		_exit(0);
	}
	close(fd[1]);
	task(fd[0]);
	close(fd[0]);
	int status=0;
	CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}
template<class Task,class Loader=FileIdentity>
void connectAnchor(const std::string& path,Fault fault,const AnchorScope& binding,Task task,Loader select={}){
	withAnchorServer(path,fault,binding,[&](int socket){
		Client client(socket,fault,select);
		if(fault==Fault::NoKey){ CHECK(!client.ready); }
		else if(fault!=Fault::NoClient && fault!=Fault::ForeignClient && fault!=Fault::ServerName){ CHECK(client.ready); }
		Lease lease(binding);
		const auto pin=fingerprint(fault==Fault::ServerPin?"unknown.crt":"server.crt");
		if(fault==Fault::OwnDate){ lease.expiry=&client.certificate.valid_to.year; }
		if(fault==Fault::AuthorityDate){ lease.expiry=&client.ca.valid_to.year; }
		Transport transport(client.ssl,lease,binding,pin,client.certificate,client.ca);
		Channel channel(transport,binding);
		AnchorId nonce{};
		CHECK(!mbedtls_ctr_drbg_random(&client.rng,nonce.data(),nonce.size()));
		task(channel,lease,nonce);
	});
}
}
