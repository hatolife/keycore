#pragma once
#include <rp2040_layout.hpp>
#include <storage_journal.hpp>
namespace keycore {
// 読取り専用バックエンド。起動時の復元処理に書込みAPIを提供しない。
template<std::size_t Actions> class StartupRestore {
	static_assert(Actions>0,"invalid keymap geometry");
	using Journal=StorageJournal<16+4*Actions,256>;
	Journal journal_;
	typename Journal::Payload image_{};
	template<class Reader> struct ReadOnly {
		Reader& reader;
		FlashLayout layout;
		bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){
			if(slot>=2 || !out || !n || off>Journal::slotBytes() || n>Journal::slotBytes()-off){ return false; }
			return reader.read(layout.slots[slot].begin+off,out,n);
		}
	};
public:
	// 信頼できる起動処理から一度だけ呼ぶ。不正な画像では既存のキーマップを変更しない。
	template<class Reader> bool restore(DynamicKeymap& map,std::uint32_t board,Reader& reader){
		FlashLayout layout{};
		if(!board || !rp2040ReservedLayout(reader.evidence(),Journal::slotBytes(),layout)){ return false; }
		ReadOnly<Reader> backend{reader,layout};
		return journal_.load(backend,image_) && loadKeymap(map,board,image_.data(),image_.size());
	}
};
}
