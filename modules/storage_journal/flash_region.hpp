#pragma once
#include <cstddef>
#include <cstdint>
namespace keycore {
// アドレスはすべてFlash先頭からのオフセットとする。
struct FlashRegion {
	std::size_t begin, end;
	bool valid(std::size_t size) const{ return begin<=end && end<=size; }
	bool overlaps(FlashRegion r) const{ return begin<end && r.begin<r.end && begin<r.end && r.begin<end; }
};
struct FlashLayout {
	std::size_t capacity, sector, page;
	FlashRegion slots[2];
	FlashRegion firmware, auth, marker;
	bool valid(std::size_t actualCapacity,std::size_t required) const{
		if(!capacity || capacity!=actualCapacity || !sector || !page || sector%page || capacity%sector || !required || required%page){ return false; }
		if(!firmware.valid(capacity) || firmware.begin!=0 || !firmware.end || !auth.valid(capacity) || auth.begin==auth.end || !marker.valid(capacity)){ return false; }
		for(auto r:slots){ if(!r.valid(capacity) || r.begin%sector || r.end%sector || r.end-r.begin<required || r.overlaps(firmware) || r.overlaps(auth) || r.overlaps(marker)){ return false; } }
		return !slots[0].overlaps(slots[1]);
	}
};
// バックエンドのすべての操作を許可されたスロット内に限定する。排他制御はDevice側の責務とする。
template<class Device> class BoundedFlash {
	Device& device_;
	const FlashLayout layout_;
	const std::size_t required_;
	bool range(unsigned slot,std::size_t offset,std::size_t n) const{
		return layout_.valid(device_.capacity(),required_) && slot<2 && offset<=required_ && n<=required_-offset;
	}
public:
	BoundedFlash(Device& device,FlashLayout layout,std::size_t required):device_(device),layout_(layout),required_(required){}
	bool read(unsigned slot,std::size_t offset,std::uint8_t* out,std::size_t n){
		if(!out || !n || !range(slot,offset,n)){ return false; }
		return device_.read(layout_.slots[slot].begin+offset,out,n);
	}
	bool erase(unsigned slot){
		if(!range(slot,0,required_)){ return false; }
		const auto r=layout_.slots[slot]; return device_.erase(r.begin,r.end-r.begin);
	}
	bool program(unsigned slot,std::size_t offset,const std::uint8_t* in,std::size_t n){
		if(!in || !range(slot,offset,n) || n!=layout_.page || offset%layout_.page){ return false; }
		return device_.program(layout_.slots[slot].begin+offset,in,n);
	}
};
}
