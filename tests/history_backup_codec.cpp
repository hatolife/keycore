#include <history_backup_entry.hpp>
#include <history_configuration_image.hpp>
#include <iostream>
#include <cstring>
using namespace keycore;
// Python/ブラウザの内部バックアップ形式を製品と同じ検証器で照合する。
int verify(bool single){
	constexpr std::uint32_t board=0x53533434;
	using Codec=HistoryConfigurationImage<896,32>; using Snapshot=HistorySnapshot<Codec::ImageBytes,10>; using Backup=HistoryBackupEntry<Snapshot>;
	const HistoryCapacityGeometry g{Codec::ImageBytes,64,32,256,4096,40960};
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map);
	Backup::Bytes entry{};
	if(single){
		Snapshot::Entry decoded{};
		if(!std::cin.read(reinterpret_cast<char*>(entry.data()),entry.size()) || std::cin.peek()!=std::char_traits<char>::eof() || !Backup::decode(entry,board,decoded,codec)){ return 1; }
	}else{
		Snapshot::Payload bytes{}; Snapshot snapshot{};
		if(!std::cin.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) || std::cin.peek()!=std::char_traits<char>::eof() || !snapshot.decode(bytes,board,g,codec)){ return 1; }
		if(snapshot.count<2 || !Backup::encode(snapshot,snapshot.entries[1].info.id,board,g,entry,codec)){ return 1; }
	}
	std::cout.write(reinterpret_cast<const char*>(entry.data()),entry.size());
	return std::cout?0:1;
}
int main(int argc,char** argv){ if(argc!=2){ return 2; } if(!std::strcmp(argv[1],"single")){ return verify(true); } if(!std::strcmp(argv[1],"whole")){ return verify(false); } return 2; }
