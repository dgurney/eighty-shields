//! The overrides suite's screens: the interface's objects, the advisors, the city and diplomacy
//! screens, the front end, the map's view and the file browser.

pub mod advisor_form;
pub mod aerial_view;
pub mod animations;
pub mod advisor_spaceship;
pub mod advisor_wonders;
pub mod advisor_military;
pub mod advisor_military_rows;
pub mod advisor_culture;
pub mod advisor_domestic;
pub mod advisor_espionage;
pub mod advisor_foreign;
pub mod advisor_trade;
pub mod advisor_tree;
pub mod advisors;
pub mod city_life;
pub mod city_screen;
pub mod diplomacy_click;
pub mod civilopedia;
pub mod diplomacy_draw;
pub mod diplomacy_screen;
pub mod diplomacy_window;
pub mod credits_draw;
pub mod end_screens;
pub mod era_splash;
pub mod hall_of_fame_screen;
pub mod history_book;
pub mod palace_view;
pub mod file_browser;
pub mod front_end;
pub mod governor;
pub mod main_menu;
pub mod mp_setup_screen;
pub mod player_setup;
pub mod interface_art;
pub mod leader_art;
pub mod map_view;
pub mod mp_layer;
pub mod mp_setup;
pub mod net;
pub mod net_poll;
pub mod net_queue;
pub mod net_handlers;
pub mod net_received;
pub mod mp_lobby;
pub mod mp_popups;
pub mod pedia_entries;
pub mod pedia_records;
pub mod replay_screen;
pub mod date_texts;
pub mod object_ends;
pub mod tile_effects;
pub mod unit_art;
pub mod unit_id_lists;
pub mod victory_status;
pub mod yield_icons;
pub mod player_names;
pub mod screen_statics;
pub mod start_up;
pub mod ui;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![
        ui::module(),
        map_view::module(),
        city_screen::module(),
        city_life::module(),
        advisors::module(),
        advisor_form::module(),
        advisor_wonders::module(),
        advisor_spaceship::module(),
        advisor_military::module(),
        advisor_military_rows::module(),
        advisor_culture::module(),
        advisor_domestic::module(),
        advisor_espionage::module(),
        governor::module(),
        mp_setup_screen::module(),
        player_setup::module(),
        advisor_foreign::module(),
        advisor_tree::module(),
        advisor_trade::module(),
        diplomacy_screen::module(),
        diplomacy_click::module(),
        leader_art::module(),
        diplomacy_draw::module(),
        front_end::module(),
        pedia_entries::module(),
        civilopedia::module(),
        pedia_records::module(),
        main_menu::module(),
        interface_art::module(),
        file_browser::module(),
        start_up::module(),
        aerial_view::module(),
        animations::module(),
        player_names::module(),
        unit_art::module(),
        yield_icons::module(),
        object_ends::module(),
        tile_effects::module(),
        unit_id_lists::module(),
        date_texts::module(),
        era_splash::module(),
        victory_status::module(),
        history_book::module(),
        hall_of_fame_screen::module(),
        end_screens::module(),
        credits_draw::module(),
        palace_view::module(),
        screen_statics::module(),
        replay_screen::module(),
        net::module(),
        net_queue::module(),
        net_received::module(),
        mp_setup::module(),
        mp_layer::module(),
        net_poll::module(),
        mp_popups::module(),
        mp_lobby::module(),
    ]
}
