// approval.cppの模擬基板と、ステージしたHIDコールバックを組み合わせる。
using Packet=std::array<std::uint8_t,16>;
Packet request(Packet p){
	const auto start=clockMs;
	spinning=true;
	tud_hid_set_report_cb(2,0,3,p.data(),16);
	spinning=false;
	assert(clockMs-start<=25);
	Packet r{};
	assert(tud_hid_get_report_cb(2,0,3,r.data(),16)==16);
	assert(r[0]==1 && r[1]==p[1] && r[2]==p[2]);
	assert(!tud_hid_get_report_cb(2,0,3,r.data(),16));
	return r;
}
void unlock(){
	run(110); const auto count=reports;
	entry=true; run(3060); entry=false; run(50);
	assert(request({1,17})[5]);
	edit=true; run(3060); edit=false; run(50);
	assert(request({1,17})[6] && count==reports);
}
void ramTrial(){
	assert(tud_hid_set_idle_cb(1,0));
	Packet write{1,3,9,0,2,0,0,0,80};
	assert(request(write)[3]==4);
	unlock();
	// 走査直後の押下、別のUSBイベント、未完了の送信、右の生入力をそれぞれ拒否する。
	late=true; assert(request(write)[3]==5); late=false; run(30);
	queued=true; assert(request(write)[3]==5); queued=false;
	usb.ints=1; assert(request(write)[3]==5); usb.ints=USB_INTS_DEV_SOF_BITS;
	for(auto flag:{USB_SIE_STATUS_SETUP_REC_BITS,USB_SIE_STATUS_BUS_RESET_BITS,USB_SIE_STATUS_SUSPENDED_BITS}){
		usb.sie_status=flag; assert(request(write)[3]==5);
	}
	usb.sie_status=0; usb.buf_status=1; assert(request(write)[3]==5); usb.buf_status=0;
	acked=false; tud_hid_report_failed_cb(1,0,nullptr,0); tick(); assert(sent);
	tud_hid_report_complete_cb(0,report.data(),8); assert(request(write)[3]==5);
	acked=true; tick(); active=true; run(36); assert(request(write)[3]==5); active=false; run(36);
	assert(request({1,2,0,0,2})[8]!=80);
	unsigned waited=0;
	for(unsigned n=0;n<32;++n){
		tick();
		const auto before=inbound.starts;
		write[8]=80+n;
		assert(request(write)[3]==0);
		if(inbound.starts>before){ ++waited; }
		assert(request({1,2,0,0,2})[8]==write[8]);
	}
	assert(waited);
	late=true; run(20); assert(first()==111); late=false; run(20); assert(!first());
	Packet data{1,2,11,0,2};
	tud_hid_set_report_cb(2,0,3,data.data(),16);
	tud_hid_set_report_cb(0,0,0,data.data(),16);
	assert(!tud_hid_get_report_cb(2,0,3,data.data(),16) && request(write)[3]==4);
	for(unsigned n=1;n<=10;++n){
		unlock(); ctap_state(n); tick(); ctap_state(0);
		assert(!request({1,17})[4] && request(write)[3]==4);
	}
	unlock(); missing=true; run(80);
	assert(!request({1,17})[4] && request(write)[3]==4);
	std::puts("FG16 RAM HID callbacks, 32 writes, 10 CTAP states and link loss PASS");
}
