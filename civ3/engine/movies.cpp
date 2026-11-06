// The engine movie loop on the shared FFmpeg-backed Bink operations.
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/override.h"
#include "platform/input.h"
#include "platform/movie.h"

CIV3_HAND_WRITTEN(movie_player_destruct);
CIV3_HAND_WRITTEN(movie_player_frame);
CIV3_HAND_WRITTEN(pump_keyboard);
CIV3_HAND_WRITTEN(pump_mouse);
namespace {
using civ3::MoviePlayer;
namespace movie=platform::movie;
}
CIV3_THISCALL(movie_player_construct,0) {
	const MoviePlayer player(c,c.ecx);
	player.vtable()=civ3::globals::movie_player_vtable;
	player.movie()=nullptr;player.buffer()=nullptr;player.window()=0;player.x()=0;player.y()=0;player.unused18()=0;
	return player.addr;
}
CIV3_THISCALL(movie_player_delete,1) {
	const uint32_t self=c.ecx,flags=A(0);
	civ3::call_method(c,civ3_movie_player_destruct,self);
	if (flags&1) civ3::direct<civ3::crt::operator_delete>(c,self);
	return self;
}
CIV3_THISCALL(movie_player_destruct,0) {
	const MoviePlayer player(c,c.ecx);
	player.vtable()=civ3::globals::movie_player_vtable;
	if (player.movie().get()) movie::close(c,player.movie().get());
	if (player.buffer().get()) movie::buffer_close(c,player.buffer().get());
	player.movie()=nullptr;player.buffer()=nullptr;
	return c.eax;
}
CIV3_THISCALL(movie_player_play,4) {
	const MoviePlayer player(c,c.ecx);const uint32_t path=A(0),x=A(1),y=A(2),sound=A(3);
	if (!player.window()) return 7;
	if (sound) movie::sound_system(c,rc::rd32(c.mem,civ3::imports::BinkOpenDirectSound),sound);
	movie::io_size(c,10240000);
	player.movie().set(movie::open(c,path,0x1000000));
	if (!player.movie().get()||player.movie()->read_error()) return 1;
	player.buffer().set(movie::buffer_open(c,player.window(),player.movie()->width(),player.movie()->height(),0));
	if (!player.buffer().get()) return 1;
	player.x()=x;player.y()=y;
	movie::buffer_offset(c,player.buffer().get(),x,y);
	rc::wr8(c.mem,civ3::globals::key_swallowed,1);
	platform::input::show_cursor(c,false);
	for (;;) {
		while (movie::wait(c,player.movie().get())) {
			civ3::call(c,civ3_pump_keyboard);
			civ3::call(c,civ3_pump_mouse);
		}
		if (!rc::rd8(c.mem,civ3::globals::key_swallowed)) break;
		if (!(civ3::call_method(c,civ3_movie_player_frame,player.addr)&0xff)) break;
	}
	platform::input::show_cursor(c,true);
	return 0;
}
CIV3_THISCALL(movie_player_frame,0) {
	const MoviePlayer player(c,c.ecx);
	movie::decode(c,player.movie().get());
	if (movie::buffer_lock(c,player.buffer().get())) {
		const civ3::MovieBuffer buffer=*player.buffer();
		movie::copy(c,player.movie().get(),buffer.pixels().get(),buffer.pitch(),buffer.height(),0,0,buffer.format());
		movie::buffer_unlock(c,player.buffer().get());
	}
	const uint32_t count=movie::rectangles(c,player.movie().get(),player.buffer()->format());
	movie::buffer_blit(c,player.buffer().get(),player.movie().get()+civ3::MovieInfo::rectangles_at,count);
	if (player.movie()->frame_number()==player.movie()->frames()) return 0;
	movie::next(c,player.movie().get());
	return 1;
}
