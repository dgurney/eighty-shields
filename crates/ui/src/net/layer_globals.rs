//! The state shared by the game and the session layer's event handlers. The
//! layer's critical sections (mp_hosts_lock 0x009afcb0, mp_received_lock
//! 0x009afc98, mp_players_lock 0x009afc80) have nothing to guard here: the
//! session's listener runs on the game's thread with the state it is lent, as
//! every other caller of the layer does.
