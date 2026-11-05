# The golden master's sessions, which tools/tests/golden.sh sources and
# plays. Each is a call
#
#   session <name> <hashes> [save=<save>] [autosaves=<n>] [seed=<save> seeded=<years>]
#           [removes=<autosave>] script=<script>
#
# which plays `script` over `save` (none: the main menu) and expects
# `hashes` state and value hashes and `autosaves` autosaves (one by
# default), from an overlay that starts with copies of `seed` as the
# autosaves of the years AD `seeded`, and fails where the autosave
# `removes` is still there at the end. golden.sh prints the sessions in
# this order.
#
# A session's arguments, expanded, are all of this file that its results
# depend on: the stack audit keeps each session's logs by them, the files
# they name and golden.sh (tools/tests/stack-audit.sh), and a session
# added here leaves the others' as they were. So nothing else here may
# change what a session does: the rest only builds the scripts.
#
# The sessions:
# - benchmark: saves/benchmark_civ3complete.SAV, a late game. The
#   player ends the turn, the AI moves, and the player answers the advisors'
#   10 questions at the start of the next turn, after which the game
#   autosaves.
# - doomstacked: saves/doomstacked_gog.SAV, a late game with the AI winning
#   a war with large stacks, whose AI turn runs far more combat and AI code.
#   The game autosaves when it ends.
# - newgame: Quick Start from the main menu, which generates a map. The
#   player founds a city, changes its production and citizens on the city
#   screen, automates the worker and plays on to 3750 BC, autosaving at the
#   start of each turn. The overlay starts with the rotation session's five
#   autosaves of another game, which the new game's start removes (#158).
# - idleworkers: saves/idle_workers_gog.SAV, whose end-of-turn wait runs the
#   path search of two idle automated workers on every pass of the turn loop
#   (#63), then the AI's turn.
# - victory: saves/hiewatha_close_to_score_win.SAV. The last turn ends in a
#   win on score; the session goes through the end-of-game screens (the
#   replay, demographics, victory status, Historical Ranking, Hall of Fame),
#   plays on and autosaves.
# - defeat: saves/doomstack_almost_dead.sav. The AI asks for an audience and
#   offers peace, which the player accepts, and on the next AI turn takes the
#   player's last city.
# - skirmish: saves/doomstacked_gog.SAV again. The player attacks with a
#   knight and moves into German territory, and ends the turn: Germany
#   demands the troops leave, the player asks for a right of passage, is
#   refused and apologises, and the AI plays its turn.
# - battles: saves/huns_fall_of_rome_battles.SAV, the "3 Fall of Rome"
#   scenario's Huns with Catapults and Marauders (collateral damage, which no
#   unit of the standard rules has) placed in debug mode next to Sassanid
#   Arbela and Byzantine Nisibis (#122). A Catapult is ordered to bombard
#   Arbela automatically (declaring war), another bombards an irrigated tile
#   with no units, a Marauder takes Arbela, whose governor the player keeps,
#   and another takes Nisibis, which, of size 1, is destroyed. Two turns end:
#   the automatic bombardment runs at the end of the second, when the
#   Catapult has moves again and, Arbela being the player's, no enemy next to
#   it cancels its orders.
# - amphibious: saves/huns_amphibious_marauder.SAV, the battles save with its
#   Marauders made amphibious with blitz in the save's own rules, one placed
#   in debug mode on the lake west of Singara and a Sassanid Spearman on land
#   next to it. The Marauder attacks the Spearman (declaring war): with
#   blitz, it gets the attack bonus of an amphibious attack from water in
#   the battle's odds, which no unit of a standard ruleset reaches (#123).
#   A turn ends.
# - government: saves/iroquois_democracy_war_weary.SAV, the idleworkers save
#   with the player made a Democracy at war with Egypt at a war weariness of
#   2000 and its palace's culture achievement cleared. At the end of the
#   turn the war weariness overthrows the Democracy (the production phase's
#   revolution) and the people offer to expand the palace (the palace's
#   upgrade, whose screen the session closes). Six turns of anarchy later,
#   during which Egypt takes Neapolis, the player chooses Republic (the end
#   of anarchy).
# - scenario: the "1 Mesopotamia" scenario of Conquests!, started from the
#   main menu as Egypt: its file has a map (WCHR, WMAP, TILE, CONT), its
#   start locations, cities and units and its players, so that every reader
#   of the scenario's sections runs (#160). A turn ends, autosaving at the
#   start of each.
# - rotation: saves/idle_workers_gog.SAV (1345 AD) again, with the overlay
#   starting with the autosaves of the five turns up to it, 1325 to 1345 AD,
#   copies of the save. A turn ends, and the game autosaves 1350 AD and
#   removes the autosave of five turns before, 1325 AD, by its name (#158):
#   the five that are left are hashed, and the session fails where 1325 AD
#   is still there.
# - campaign: saves/huns_victory_point_limit.SAV, the battles save with the
#   game's victory point limit lowered to 1. A Marauder takes Arbela and the
#   turn ends: the next starts with the Huns' Victory Point Victory, in a
#   campaign of Conquests! (Fall of Rome), whose win the campaigns' record
#   keeps and the Campaigns screen shows (#165). The session goes through the
#   end-of-game screens and back to the main menu.
# - scenariolist: Civ-Content's Load Scenario list, of the Scenarios folders
#   of Conquests, Play the World and Civilization III (#166): the choice of a
#   file of each of the three games, then Earth (Standard).bic, which becomes
#   Latest Scenario; the player's set-up is cancelled, and the list opened
#   again finds Latest Scenario, whose OK starts it as Egypt. A turn ends,
#   autosaving at the start of each.
# - withdrawal: saves/doomstacked_gog.SAV, as skirmish until Germany demands
#   the troops leave: the player agrees to withdraw them, then demands that
#   Germany's leave the player's territory, which Germany agrees to, so that
#   each side's units that the other sees in its territory are moved out
#   (Leader_bounce_trespassing_units, #172). The AI plays its turn.
# - borders: saves/rome_borders_buildings.SAV, a Quick Start game set up in
#   debug mode (Rome with every tech, America given them all, Roman
#   buildings and units around Washington and Madrid). A Worker builds a
#   radar tower by Rome; three Settlers found cities beside a barbarian
#   camp, Rome's colony and a goody hut, whose borders take them; Veii is
#   abandoned, and Washington's claim takes its radar tower. At the end of
#   the turn Washington's borders grow over Rome's outpost and its airfield
#   with two Fighters, which America, knowing the airfield's tech, keeps
#   (the Fighters go to Antium), and Madrid's over Rome's airfield, which
#   Spain, without it, removes (#172).
# - unitactions: saves/rome_unit_actions.SAV, the borders save set up again
#   in debug mode with the air units, transports, great leaders and
#   workers that the other sessions never set to work, and America given
#   Rome's colony, an airfield, the radar tower and an outpost (#177). A
#   Fighter rebases from the airfield by Washington to Veii, a Stealth
#   Bomber's precision strike on Washington declares war on America, and
#   another Fighter flies a recon. From Rome a Paratrooper airdrops east of
#   it, a Rifleman boards the Helicopter, which airdrops it, Trajan forms
#   an army, which a Rifleman and the Knight load into, Maximus (a
#   scientific leader) starts a scientific golden age, and Mech Infantry
#   airlifts to the airfield. Workers build an airfield and an outpost, an
#   Explorer enters a goody hut, a Submarine attacks America's Destroyer
#   and Transport, Modern Armor walks into America's outpost and takes the
#   barbarian camp, and the turn ends: an AI's unit walks into America's
#   colony, and the borders take two airfields. In the next turn a
#   Paratrooper boards the Helicopter, which airdrops it, the other Stealth
#   Bomber bombs Washington, and the turn ends.
# - fate: saves/rome_city_fate.SAV, the borders save set up in debug mode
#   with Roman cities, Modern Armor by Madrid and Cuzco, barbarian Horsemen
#   by four Roman cities, and edited for culture flips, the Incas' end and
#   an eruption (#185). Veii sells its Temple; the Modern Armor takes Madrid,
#   Spain's only city, which the player razes, and Cuzco, the Incas', which
#   the player keeps: Spain comes back with a new city (Game::flags 0x80)
#   and the Incas, already come back once, are destroyed. In the turns that
#   follow, the barbarians raid Neapolis (its walls), Pisae (a citizen),
#   Ravenna (its production) and other cities (their gold), the volcano by
#   Lugdunum erupts and destroys Byzantium, Veii goes over to America by its
#   culture, Antium comes over to Rome, which takes it, and Caesaraugusta
#   goes over to America, which refuses it.
# - rebuff: fate's save and turns up to Antium's flip, which the player
#   rebuffs; the AI plays its turn.
# - regicide: saves/rome_regicide.SAV, fate's save with Game::flags 0x800
#   (regicide) set. The turn ends: Rome has no king, so the first check of
#   its end ends it, razing its cities, and the game ends.
# - wonders: saves/rome_city_wonders.SAV, the fate save's base set up again
#   with wonders in Madrid, Cuzco, Veii, Brundisium and three new Roman
#   cities by the Aztecs' Modern Armor, at war with Rome, and edited for
#   Veii's flip (#185). The Modern Armor takes Madrid and its Pyramids,
#   which the player razes, and Cuzco and its Colossus, which the player
#   keeps, and the player gives Syracuse to America in diplomacy. In the
#   turns that follow, the Aztecs take Jerusalem with Sun Tzu's Art of War,
#   raze Caesarea with the Great Wall, burn Tarentum, Rome and others to the
#   ground and take Brundisium with the Great Library, Veii goes over to
#   America with the Oracle, and Brundisium comes back to Rome by its
#   culture, which the player takes.
# - plague: saves/huns_plague_resources.SAV, the battles save with its
#   scenario's plague made to start in 324 AD, its resources made to run out
#   at every check and 1000 years a turn (#191). Two turns end: the plague
#   strikes every city and ends, resources run out, and the history book
#   (Great_Books.txt) comes once 1000 years have passed since the load.
# - era: saves/iroquois_new_era.SAV, the idleworkers save with the
#   Iroquois, the Byzantines and the Greeks (both scientific) given the
#   Middle Ages' techs but Magnetism, which they research with its cost
#   in hand (#191). The turn ends and all three enter the Industrial Ages:
#   the player sees the era's splash, the scientific civilisations get a
#   free tech, and the second to enter sets off the barbarians' uprising.
# - revolution: saves/iroquois_democracy_research.SAV, the idleworkers save
#   with the Iroquois researching Democracy with its cost in hand (#191).
#   The turn ends, and the player takes the offer of a revolution that comes
#   with the new government; asks for one again during the anarchy, chooses
#   Democracy at its end and asks for a revolution once more, declining it.
# - goldenwonder: saves/rome_golden_ages.SAV, the borders save set up in
#   debug mode with the Colossus in Rome, Sun Tzu's Art of War about to be
#   finished there, and a Legionary next to an American Warrior (#191). The
#   turn ends: the wonder completes the Romans' traits and starts a golden
#   age.
# - goldenbattle: the same save; the Legionary, Rome's unique unit, defeats
#   the Warrior, which starts a golden age, and the turn ends.
# - table: saves/xerxes_war_few_turns_from_score_win.SAV, Persia at war with
#   America and China, at peace with Greece and Japan (#200). The player sits
#   at the diplomacy table: Japan refuses a mutual protection pact, counters
#   an offer of luxuries with military alliances against America and China,
#   which the player accepts (Japan declares both wars), refuses an alliance
#   against the Greeks and a loan, trades maps, signs an embargo against
#   China, sells Satellites for gold a turn and a lump of gold (refusing a
#   city on top), refuses the player's demand of gold and takes a city as a
#   gift. China won't meet; America makes peace for gold (breaking Japan's
#   alliance against it) and refuses a demand, Greece refuses one of a tech,
#   and the player declares war on America while their peace still runs.
#   The turn ends, into 2047 AD.
# - peace: the table's save again (#200). Japan accepts an alliance
#   against America for Furs, Dyes and 800 gold (declaring war on it),
#   swaps world maps and refuses the player's demand of gold; America makes
#   peace for gold, which breaks Japan's alliance against it, and answers a
#   proposal. The turn ends, into 2047 AD.
# - tribute: saves/xerxes_rich_rivals_tribute.SAV, the table's save with
#   Greece and Japan given the treasuries that put them at the top of the
#   power ranking (#200). The turn ends, into 2047 AD: Greece demands
#   tribute, which the player refuses (the answer's default), and rolls to
#   declare war over it, and an AI proposes a deal.
# - warplan: saves/xerxes_rich_rivals_war_plan.SAV, the same with another
#   random state: the turn ends, into 2047 AD, and an AI at peace picks a
#   player to plot war against (#200).
# - plotwar: saves/idle_workers_war_plan.SAV, the idleworkers save with
#   another random state: three turns end, to 1360 AD, and an AI at peace
#   picks a player to plot war against (#200).
# - intruders: saves/rome_city_wonders.SAV, played without a move: the turn
#   ends, into 3650 BC, and an AI threatens the player's units that stand in
#   its territory (#200); the session ends at Spain's warning about them.
# - spyai: saves/xerxes_rich_rivals_spies.SAV, the tribute save with Greece
#   and Japan made hostile to Persia by spies of its caught in the past, and
#   another random state (#208). The AI spies only on people, and the more
#   hostile it is the more it does (docs/re/espionage.md, "Who spies"). In
#   the three turns that end, into 2047 AD, an AI establishes an embassy,
#   steals a tech, plants a spy, sabotages a city's production and has a
#   spy caught.
# - spyexpose: saves/xerxes_rich_rivals_spies_expose.SAV, the same with
#   another random state: an AI plants a spy and exposes Persia's.
# - spies: saves/xerxes_espionage.SAV, the table's save with Persia given
#   1,000,000 gold, its embassy and spy with Japan taken away, a Greek spy
#   in Persia and Greece made a Despotism (#208). From Persepolis' Conduct
#   Espionage the player runs each of the nine missions: an embassy with
#   Japan, a spy planted there (caught), investigating Athens, stealing a
#   tech from Greece, its world map and its plans, propaganda in Athens
#   (which fails, as it does against any city of a late game), sabotage
#   and exposing Greece's spy; propaganda against Japan, a Democracy and so
#   immune, which the screen refuses to set up. The turn ends.
# - princess: saves/rome_princess_captured.SAV, a game of Capture the
#   Princess (#293) a few turns in, whose Chinese hold Rome's captured
#   Princess and keep a Helicopter in Beijing (saves/README.md). Two
#   turns, the first answering the palace's offer: the air transport's AI
#   and the AIs' turns of a princess game.
# - aiflag: saves/middle_ages_flags.SAV, a game of Reverse Capture the Flag
#   ("4 MP Middle Ages.biq", #292) whose AIs carry relics: Germany's in
#   a city on Sicily, in one on the mainland and aboard a Galley, none of
#   which may enter Jerusalem, its only victory location, and an Abbasid
#   one, which may (saves/README.md). Six turns: the carriers' way home
#   (0x0044f760, to the victory location 0x0044f400 names, and the naval
#   transport's), Germany's empty Galley's search of a port while its
#   captive is in a city, and in the fifth the Abbasid relic delivered to
#   Jerusalem. There is no second seed: the scenario's rules don't keep the
#   random seed (Game::flags 0x100), so a load draws its own and the save's
#   random state changes nothing (docs/re/rand.md).
# - tinyworld, smallworld, largeworld, hugeworld, randomworld: the Custom
#   game from the main menu's New Game, whose World Setup generates a map
#   from the seed typed in and the settings chosen, which the player plays
#   for a turn (#220). Between them and newgame (Quick Start: Standard,
#   Roaming, Continents at 70% water, Normal, Temperate, 4 billion years)
#   every world size and every value of each world setting is generated,
#   "random" among them, in the WCHR record's numbers (docs/re/map.md, "The
#   object", in its order: aridity, barbarians, landmass, ocean,
#   temperature, age):
#   - tinyworld, seed 1: Tiny, No Barbarians, Pangaea at 80% water, Arid,
#     Warm, 3 billion years: 0, -1, 2, 0, 2, 0.
#   - smallworld, seed 22: Small, Sedentary, Continents at 70%, Normal,
#     Temperate, 4 billion: 1, 0, 1, 1, 1, 1.
#   - largeworld, seed 333: Large, Restless, Archipelago at 60%, Wet, Cool,
#     5 billion: 2, 2, 0, 2, 0, 2.
#   - hugeworld, seed 4444: Huge, Raging, the land and water Random and the
#     climate, temperature and age Random: 3, 3, 3, 3, 3, 3, which the map's
#     settings draw as 2, 3, 1, 1, 2, 2.
#   - randomworld, seed 55555: the world size Random (Tiny), the barbarians
#     Random, Pangaea at 60%, Arid, Cool, 4 billion: 0, 4, 2, 2, 0, 1, with
#     the barbarians drawn as 0.
# - pacific: Civ-Content's Load Scenario list again, with Conquests' "9 MP
#   WWII in the Pacific.biq", whose map has 108 cities and 9 colonies
#   (CITY, CLNY), 455 units and 5 start locations: the start of a scenario
#   that places colonies and cities, which no other session's does (#220).
#   China's turn ends, and the session stops at the first question of the
#   AI's turns, an American offer of a trade.
# - domination, culturecity, culture, wonderwin: saves/iroquois_*.SAV, the
#   idleworkers save edited so that the victory check ends the game when
#   the turn ends (#228, docs/re/players.md, "What ends a game"): the
#   GAME's shares of the land and of the population for domination lowered
#   to 1%, the culture of one city to win lowered to 1 (an AI's city has
#   it first: the person's cultural defeat), the Iroquois' culture raised
#   to 10,000,000, and the rule of a wonder victory set with every great
#   wonder built once. The person wins (or loses), goes through the
#   end-of-game screens, plays on and autosaves.
# - spacerace: saves/celts_space_race.SAV, the Celts with their spaceship's
#   last part a turn from done: two turns end, the spaceship screen opens,
#   its Launch plays the victory movie and the Celts win the space race.
# - unvote: saves/celts_un_vote.SAV, the same game with the Netherlands'
#   United Nations a turn from its vote, and the turn limit moved so that
#   the warning of the game's last 20 turns comes now. Two turns end: the
#   Netherlands call the election, the person abstains, the AIs vote and the
#   Netherlands win. The replay plays its first events, and the person goes
#   back to the main menu.
# - conquest: saves/rome_conquest.SAV, fate's save with Spain and the Incas
#   the only players left beside Rome and no new starts: Rome takes Madrid,
#   razes it, and Cuzco, which ends both, and the turn after starts with
#   Rome's conquest. The replay plays its first events.
# - retire: saves/idle_workers_gog.SAV: the person refuses Ctrl+Q's
#   retirement, then retires, and looks at the victory status's score.
# - alliancelimit, alliancevp: saves/pacific_*.SAV, the start of "9 MP WWII
#   in the Pacific.biq", the scenario whose victories go to alliances, with
#   the rule of a cultural victory added and the turn limit at the next
#   turn, and with the victory point limit lowered to 1: the turn ends in
#   the person's alliance's time limit loss and victory point win.
# - menus: a new game on a tiny map through the World Setup and the Player
#   Setup, with the Civilopedia and the game limits, the founding of Athens,
#   the city screen, the six advisors and the science advisor's choice, a
#   few turns, the preferences, retiring with the end-of-game screens and
#   the Hall of Fame, then the Hall of Fame from the main menu (#240). A
#   hash takes each screen. It was the stack audit's (tools/tests/menus.txt)
#   but for its save, which the Save dialog's listing of the install's
#   Saves folder would make depend on the install.
# - interface: saves/xerxes_espionage.SAV: the main screen's controls that
#   the other sessions don't use (#240). From the military advisor's units
#   the player picks a Pikeman in Logrono, activates it from the tile's
#   right-click menu and upgrades every Pikeman (Shift+U, Yes), presses a
#   unit's command button and the status panel, opens a tile's info (a
#   right click on the sea), the Civilopedia's entry of the Archer and the
#   five other advisors, and ends two turns. A hash takes each screen.
# - engineinput: the same save, with Pasargadae renamed through its popup:
#   typing, held-Shift selection, copy, cut, paste and caret editing. The
#   domestic advisor's city list scrolls by wheel and by dragging its bar.
#   A turn ends, so the renamed city is checked in the autosave (#275).
#   The game loses and regains focus before the rename.
# - enginesound: the same save, with all three volume sliders dragged and
#   music, effects and all sounds toggled off and on in Preferences. A
#   turn ends with the restored sound settings (#275).

# Main menu -> Load Game -> OK (on the preselected save) -> dismiss the
# summary, then end the turn and sample the state while the AI moves. The
# timed steps are the session's first version, whose hashes stay comparable;
# the steps after them wait for the game instead of guessing delays. The
# benchmark's autosave comes after the advisors' questions (Return answers each
# with its default). Coordinates are for the 1024x768 headless screen.
benchmark="2000 click 287 425;2500 click 287 425;4500 click 622 557"
benchmark+=";9000 hash;9000 click 726 232;11000 key shift+RETURN"
benchmark+=";12000 hash;20000 hash;30000 hash"
for _ in {1..10}; do benchmark+=";key RETURN;wait idle"; done
benchmark+=";hash;quit"
doomstacked="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
doomstacked+=";click 726 232;wait idle;hash;key shift+RETURN;wait idle;hash;quit"

# The sessions after these two wait for the game at every step. `load` opens
# the save and dismisses its summary, as doomstacked does; `returns n` presses
# Return n times, which ends the turn, answers the advisors and dialogs with
# their defaults and dismisses the map's messages.
load="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
load+=";click 726 232;wait idle"
returns() {
	local steps= k
	for ((k = 0; k < $1; k++)); do steps+=";key RETURN;wait idle"; done
	echo "$steps"
}
# Quick Start, found the city (b, then Return takes the offered name), open
# it: choose Worker from the production menu, make the citizen an entertainer
# (clicking its tile), a tax collector (clicking its face) and put it on
# another tile, close the city, automate the worker (a).
newgame="wait idle;click 287 383;wait idle;click 287 383;wait idle;click 785 256;wait idle"
newgame+=";key b;wait idle;key RETURN;wait idle;click 512 372;wait idle"
newgame+=";click 963 560;wait idle;click 875 255;wait idle;click 640 318;wait idle"
newgame+=";click 486 460;wait idle;click 600 345;wait idle;key ESCAPE;wait idle;hash"
newgame+=";key a;wait idle$(returns 8);hash;quit"
# Mouse moves make the turn loop handle messages, each pass with the workers'
# path searches.
idleworkers="$load;hash;move 500 300;wait idle;move 510 310;wait idle$(returns 3);hash;quit"
# After the win: close the leaders' screen, skip to the end of the replay,
# close the next four screens (the Historical Ranking ignores clicks until its
# animation is over) and the Hall of Fame, and play on.
victory="$load;hash$(returns 7);click 1010 18;wait idle;wait 10000;click 628 407;wait idle"
for _ in {1..4}; do victory+=";click 988 742;wait idle;wait 10000"; done
victory+=";click 995 740;wait idle;click 360 224;wait idle;key RETURN;wait idle;hash;quit"
# Ends on the screen of the defeat.
defeat="$load;hash$(returns 11);wait 10000;hash;quit"
# Select the knight north of Cologne, attack the enemy horseman south-west of
# it with go-to (g), end the turn, ask for a right of passage, apologise.
skirmish="$load;click 258 168;wait idle;key g;wait idle;click 447 392;wait idle"
skirmish+=";key shift+RETURN;wait idle;click 465 508;wait idle$(returns 12);hash;quit"
# The units are picked from the menu of the tile's right-click (Activate ...).
# Catapult: automatic bombardment (shift+b) of Arbela, declare war (pick "I
# said DO IT", Return). Catapult: bombard (b) the irrigation south. Marauder:
# attack Arbela (g), keep it, close its city screen. Then the Marauder west
# of Nisibis attacks it, declaring war.
battles="$load;hash;click 510 373 right;wait idle;click 600 416;wait idle;key shift+b;wait idle"
battles+=";move 575 405;wait idle;click 575 405;wait idle;click 660 244;wait idle;key RETURN;wait idle"
battles+=";click 510 373 right;wait idle;click 600 433;wait idle;key b;wait idle"
battles+=";move 510 437;wait idle;click 510 437;wait idle"
battles+=";click 510 373 right;wait idle;click 600 450;wait idle;key g;wait idle"
battles+=";move 575 405;wait idle;click 575 405;wait idle$(returns 2);key ESCAPE;wait idle"
battles+=";click 125 300 right;wait idle;click 280 377;wait idle;key g;wait idle"
battles+=";move 575 345;wait idle;click 575 345;wait idle;click 660 244;wait idle$(returns 3)"
battles+=";key shift+RETURN;wait idle$(returns 6);key shift+RETURN;wait idle;hash;quit"
# The Marauder on the lake is the active unit: go to (g) the Spearman, declare
# war ("I said DO IT", Return), end the turn.
amphibious="$load;hash;key g;wait idle;move 574 341;wait idle;click 574 341;wait idle"
amphibious+=";click 660 244;wait idle;key RETURN;wait idle;key shift+RETURN;wait idle;hash;quit"

# End the turn: dismiss the revolution's message, accept the palace's
# expansion and close the palace. Six more turns of anarchy, the military
# advisor's news of Neapolis, and the wait while the turn shows the city's
# capture; then pick Republic and OK.
government="$load;hash;key RETURN;wait idle;key RETURN;wait idle;click 645 214;wait idle;click 992 36;wait idle;hash"
for _ in {1..7}; do government+=";key shift+RETURN;wait idle"; done
government+=";key RETURN;wait idle;move 500 300;wait idle;wait 20000;move 510 310;wait idle"
government+=";click 408 250;wait idle;click 644 305;wait idle;move 500 300;wait idle;hash;quit"

# Conquests!, OK on the list's first scenario (Mesopotamia), Egypt and OK on
# the player's set-up, close the scenario's introduction, end the turn.
scenario="wait idle;click 290 467;wait idle;click 290 467;wait idle;click 972 744;wait idle"
scenario+=";click 219 129;wait idle;click 968 740;wait idle;click 964 723;wait idle;hash"
scenario+=";key shift+RETURN;wait idle;hash;quit"

# The autosaves of the five turns up to the idleworkers save's, which the
# rotation session starts with, and the newgame session too.
seeded="1325 1330 1335 1340 1345"
rotation="$load$(returns 3);hash;quit"
# The Marauder that the battles session sends first takes Arbela (declaring
# war: "I said DO IT", Return; then keep the city and close it), the turn
# ends; close the win's messages and the leaders' screen, skip to the end of
# the replay, close the next three screens and the Campaigns screen, and
# leave for the main menu ("Good! I'm done!").
campaign="$load;hash;click 510 373 right;wait idle;click 600 450;wait idle;key g;wait idle"
campaign+=";move 575 405;wait idle;click 575 405;wait idle;click 660 244;wait idle$(returns 2);key ESCAPE;wait idle"
campaign+=";key shift+RETURN;wait idle;key shift+RETURN;wait idle$(returns 2);click 988 32;wait idle;wait 10000"
campaign+=";click 628 407;wait idle"
for _ in {1..3}; do campaign+=";click 988 742;wait idle;wait 10000"; done
campaign+=";click 995 740;wait idle;wait 5000;key RETURN;wait idle;hash;quit"
# Civ-Content's list opens on its first file, 1 MP Mesopotamia.biq: choose
# age of bronze.bix (Play the World's), the last file, UK.bic, then a page
# up and two up, Earth (Huge).bic (Civilization III's), and Earth
# (Standard).bic, and OK; cancel the player's set-up, open the list again
# on Latest Scenario, OK, Egypt and OK, close the scenario's introduction,
# end the turn.
scenariolist="wait idle;click 290 509;wait idle;click 290 509;wait idle;click 177 637;wait idle"
scenariolist+=";key END;wait idle;key PAGEUP;wait idle;key UP;wait idle;key UP;wait idle;click 186 157;wait idle"
scenariolist+=";click 972 744;wait idle;click 995 740;wait idle;click 290 509;wait idle;click 972 744;wait idle"
scenariolist+=";click 357 129;wait idle;click 968 740;wait idle;click 964 723;wait idle;hash"
scenariolist+=";key shift+RETURN;wait idle;hash;quit"

# As skirmish, then agree to withdraw, demand that Germany withdraws (which
# it accepts) and say goodbye; the AI's turn.
withdrawal="$load;hash;click 258 168;wait idle;key g;wait idle;click 447 392;wait idle"
withdrawal+=";key shift+RETURN;wait idle;click 465 476;wait idle;click 488 508;wait idle;click 400 541;wait idle"
withdrawal+="$(returns 12);hash;quit"
# A Worker by Rome builds a radar tower (its order's button). On the
# zoomed-out map, the Settler by the camp founds Antium, then the next two
# selected found Cumae by the colony and Neapolis by the goody hut (each
# city's screen closed once its animation is over); Veii is abandoned from
# its menu ("Yes"), and the turn ends.
borders="$load;hash;click 143 688;wait idle;click 576 402;wait idle;click 596 703;wait idle"
borders+=";key z;wait idle;click 120 712;wait idle;click 547 432;wait idle"
for _ in {1..3}; do borders+=";key b;wait idle;key RETURN;wait idle;wait 5000;click 975 40;wait idle"; done
borders+=";click 142 710;wait idle;click 577 420 right;wait idle;click 634 668;wait idle;click 795 207;wait idle"
borders+=";key RETURN;wait idle;hash;key shift+RETURN;wait idle$(returns 12);hash;quit"
# The Fighter on the airfield rebases to Veii (its button, then Veii on the
# zoomed-out map); the Stealth Bomber's precision strike (p) on Washington,
# off the bottom of the screen, declares war ("I said DO IT", Return); the
# Fighter in Rome recons (r) to the east.
unitactions="$load;hash;click 565 700;wait idle;move 760 505;wait idle;click 760 505;wait idle"
unitactions+=";key z;wait idle;click 565 700;wait idle;move 640 458;wait idle;click 640 458;wait idle"
unitactions+=";key p;wait idle;move 512 766;wait 1500;move 512 500;wait idle;move 505 340;wait idle"
unitactions+=";click 505 340;wait idle;click 660 226;wait idle;key RETURN;wait idle;wait 3000"
unitactions+=";key r;wait idle;move 800 380;wait idle;click 800 380;wait idle;key SPACE;wait idle"
# Back at Rome (z, h), the units are picked from the menu of its right-click:
# the Paratrooper airdrops (a) east of Rome, a Rifleman boards (l) the
# Helicopter, which airdrops it, Trajan builds an army (his button), which a
# Rifleman boards (l, Return on the army), Maximus starts a scientific age
# (his second button), and Mech Infantry airlifts (shift+t) to the airfield.
unitactions+=";key z;wait idle;key h;wait idle;click 500 398 right;wait idle;click 600 282;wait idle"
unitactions+=";key a;wait idle;move 880 440;wait idle;click 880 440;wait idle;wait 3000"
unitactions+=";click 500 398 right;wait idle;click 600 316;wait idle;key l;wait idle"
unitactions+=";key a;wait idle;move 700 470;wait idle;click 700 470;wait idle;wait 3000"
unitactions+=";click 500 700;wait idle;wait 2000;click 500 398 right;wait idle;click 600 333;wait idle"
unitactions+=";key l;wait idle;key RETURN;wait idle;click 500 398 right;wait idle;click 600 163;wait idle"
unitactions+=";click 500 398 right;wait idle;click 600 180;wait idle;click 532 700;wait idle;key RETURN;wait idle"
unitactions+=";click 500 398 right;wait idle;click 600 333;wait idle;key z;wait idle;key shift+t;wait idle"
unitactions+=";move 512 766;wait 1500;move 512 500;wait idle;move 442 300;wait idle;click 442 300;wait idle"
# Hadrian waits, the army fortifies and the Knight boards it; a Worker builds
# an airfield, a Paratrooper goes into Rome, the Explorer enters the goody
# hut north-west of it and another Worker builds an outpost.
unitactions+=";wait 2000;key SPACE;wait idle;key z;wait idle;key f;wait idle;key l;wait idle"
unitactions+=";click 564 700;wait idle;key SPACE;wait idle;key g;wait idle;click 510 380;wait idle"
unitactions+=";key g;wait idle;click 440 220;wait idle;wait 2000;key SPACE;wait idle;key ctrl+o;wait idle"
# The Submarine attacks the American ships (g); Modern Armor goes to
# America's outpost and to the tile by its radar tower, and by the camp
# attacks its barbarian, takes the camp and heads for America's colony.
unitactions+=";key SPACE;wait idle;key g;wait idle;click 575 410;wait idle;key SPACE;wait idle"
unitactions+=";key SPACE;wait idle;key f;wait idle;click 445 595;wait idle;click 575 412 right;wait idle"
unitactions+=";click 685 380;wait idle;click 574 348 right;wait idle;key ESCAPE;wait idle;key g;wait idle"
unitactions+=";click 574 348;wait idle;wait 2000;click 900 310;wait idle;key g;wait idle;click 772 310;wait idle"
unitactions+=";wait 2000;click 384 370 right;wait idle;click 430 380;wait idle;click 492 348;wait idle"
unitactions+=";key g;wait idle;click 384 370;wait idle;wait 2000;click 120 712;wait idle;click 512 500;wait idle"
unitactions+=";key g;wait idle;click 448 468;wait idle;wait 3000;key g;wait idle;click 448 345;wait idle"
unitactions+=";wait 3000;key g;wait idle;click 575 545;wait idle;wait 3000"
# End the turn, declining the palace's expansion; close Veii's screen. The
# Fighters fortify, a Paratrooper boards the Helicopter (its menu's second
# choice), which airdrops it, the other Stealth Bomber bombs (b) Washington,
# and the turn ends.
unitactions+=";key shift+RETURN;wait idle;click 672 213;wait idle$(returns 6);click 975 40;wait idle"
unitactions+=";key f;wait idle;key SPACE;wait idle;key f;wait idle;click 500 398 right;wait idle"
unitactions+=";click 600 316;wait idle;key l;wait idle;click 365 224;wait idle;click 643 252;wait idle"
unitactions+=";click 500 398 right;wait idle;click 600 214;wait idle"
unitactions+=";key a;wait idle;move 700 470;wait idle;click 700 470;wait idle;wait 3000"
unitactions+=";key z;wait idle;key b;wait idle;move 512 766;wait 1500;move 512 500;wait idle"
unitactions+=";move 505 340;wait idle;click 505 340;wait idle;wait 2000;key z;wait idle;key h;wait idle"
unitactions+=";key shift+RETURN;wait idle$(returns 6);hash;quit"

# Veii's city screen (its menu's Zoom): sell the Temple (the improvement's
# menu, Return confirms). On the zoomed-out map, the Modern Armor by Madrid
# takes it (declaring war: "I said DO IT", Return) and razes it ("We don't
# want it"); the one by Cuzco takes it (declaring war) and keeps it, its city
# screen closes and the Incas' end is shown.
fate="$load;hash;click 512 390 right;wait idle;click 565 519;wait idle;click 50 538 right;wait idle;click 75 548;wait idle"
fate+=";key RETURN;wait idle;click 975 40;wait idle"
fate+=";key z;wait idle;key z;wait idle;click 97 707;wait idle;click 448 465 right;wait idle;click 520 508;wait idle;key g;wait idle"
fate+=";move 512 445;wait idle;click 512 445;wait idle;click 660 244;wait idle;key RETURN;wait idle;click 795 290;wait idle"
fate+=";key RETURN;wait idle;click 196 729;wait idle;click 445 525 right;wait idle;click 520 568;wait idle;key g;wait idle"
fate+=";move 512 505;wait idle;click 512 505;wait idle;click 660 244;wait idle$(returns 4);hash"
# The turns end on the main screen (shift+Return) and Return answers the
# rest: the raids, America's and Spain's complaints about the troops in
# their territory (once "Our mistake"), Veii's flip to America, the
# eruption, and Antium's to Rome, which fate takes (Return: "Great! Install
# a new governor") and rebuff rebuffs; fate plays on to Caesaraugusta's flip,
# which America refuses.
flips=";key shift+RETURN;wait idle$(returns 16);key shift+RETURN;wait idle$(returns 10)"
flips+=";key shift+RETURN;wait idle;key shift+RETURN;wait idle"
rebuff="$fate$flips;click 800 290;wait idle;key RETURN;wait idle;hash;quit"
fate+="$flips$(returns 2);key shift+RETURN;wait idle$(returns 2);click 470 508;wait idle$(returns 8)"
for _ in 1 2 3; do fate+=";key shift+RETURN;wait idle"; done
fate+=";key RETURN;wait idle;hash;quit"
# The turn ends and the player's end follows: the end-of-game screens.
regicide="$load;hash;key shift+RETURN;wait idle$(returns 7);wait 10000;hash;quit"
# As fate: the Modern Armor by Madrid takes it (declaring war) and razes it
# (the wonder's line makes the popup longer), the one by Cuzco takes it and
# keeps it. Diplomacy with America (the second in the list): propose a deal,
# put Syracuse on the table from the player's cities, give it, leave. Return
# answers the turns' messages and takes Brundisium ("Wow! Install a new
# governor").
wonders="$load;hash;key z;wait idle;key z;wait idle;click 97 707;wait idle;click 448 465 right;wait idle"
wonders+=";click 520 508;wait idle;key g;wait idle;move 512 445;wait idle;click 512 445;wait idle"
wonders+=";click 660 244;wait idle;key RETURN;wait idle;click 795 328;wait idle;key RETURN;wait idle"
wonders+=";click 196 729;wait idle;click 445 525 right;wait idle;click 520 568;wait idle;key g;wait idle"
wonders+=";move 512 505;wait idle;click 512 505;wait idle;click 660 244;wait idle$(returns 3)"
wonders+=";click 1001 665;wait idle;click 300 225;wait idle;key RETURN;wait idle;click 420 509;wait idle"
wonders+=";click 820 284;wait idle;click 834 506;wait idle;click 440 647;wait idle;click 420 543;wait idle;hash"
wonders+=";key shift+RETURN;wait idle$(returns 20);key shift+RETURN;wait idle$(returns 17)"
wonders+=";key shift+RETURN;wait idle$(returns 5);key shift+RETURN;wait idle$(returns 4);hash;quit"
# Two turns end: the plague strikes every city at the first and ends at the
# second, the resources run out at the first, and the 1000 years between
# the two bring the history book at the second. Return answers the
# Sassanids' complaint about the troops by Arbela and the book.
plague="$load;hash;key shift+RETURN;wait idle;key shift+RETURN;wait idle$(returns 4);hash;quit"
# The turn ends: the Iroquois, the Byzantines and the Greeks learn
# Magnetism and enter the Industrial Ages. Return dismisses the era's
# splash, the Science Advisor's choice of the next tech and its news, the
# Domestic Advisor's two questions, the people's offer to expand the palace
# and the palace's screen.
era="$load;hash;key shift+RETURN;wait idle$(returns 7);hash;quit"
# The turn ends: the Iroquois learn Democracy, and to the Domestic
# Advisor's question the player answers "Yes, let the revolt begin!"; Return
# dismisses the Science Advisor before it and the anarchy's messages after.
# In the next turn Shift+G asks for a revolution, which the advisor says is
# under way. Three turns of anarchy later the player chooses Democracy, and
# Shift+G asks again, which the player declines ("No. You can count me out").
revolution="$load;hash;key shift+RETURN;wait idle;key RETURN;wait idle;click 772 290;wait idle;key RETURN;wait idle"
revolution+="$(returns 38);key shift+g;wait idle;key RETURN;wait idle;hash"
for _ in 1 2 3 4; do revolution+=";key shift+RETURN;wait idle"; done
revolution+=";click 418 276;wait idle;key RETURN;wait idle;key shift+g;wait idle;click 760 233;wait idle"
revolution+=";key RETURN;wait idle;hash;quit"
# The turn ends: Rome, which has the Colossus (commercial), builds Sun Tzu's
# Art of War (militaristic), which completes the wonders of the Romans' two
# traits and starts a golden age. Return dismisses the wonder's screen, the
# advisors' and the map's messages and the golden age's.
goldenwonder="$load;hash;key shift+RETURN;wait idle$(returns 7);hash;quit"
# Zoomed out, the minimap centres the view on Rome, zoomed in again; the
# Legionary south-east of it attacks the American Warrior next to it (declaring war: "I said DO
# IT", Return) and wins, which starts a golden age; the turn ends as in
# goldenwonder, whose wonder then starts none.
goldenbattle="$load;hash;key z;wait idle;click 141 688;wait idle;key z;wait idle;click 704 471;wait idle;key g;wait idle"
goldenbattle+=";move 448 343;wait idle;click 448 343;wait idle;click 660 226;wait idle;key RETURN;wait idle"
goldenbattle+=";key RETURN;wait idle;hash;key shift+RETURN;wait idle$(returns 6);hash;quit"

# The table's clicks: Diplomacy (the advisors' bar), the leader from its
# list, then the screen's lines and the items of its two lists (ours left,
# theirs right), Clear Table (414 735) between deals, and the amount's box
# for gold (Backspace, the digits, OK at 600 417). Japan: a mutual
# protection pact (refused), its alliances for our luxuries (what they want
# for it, then accept the counter; dismiss the two declarations of war), an
# alliance against the Greeks swapped (refused), a loan (refused), maps,
# an embargo against China, Satellites for 5 gold a turn and 20 gold, with
# Osaka asked for too (refused, then taken off), 10 gold demanded
# (refused), Dakyanus offered for something (refused) and given.
table="$load;hash;click 1001 665;wait idle;click 300 251;wait idle;key RETURN;wait idle;click 420 474;wait idle"
table+=";click 868 233;wait idle;click 846 250;wait idle;click 430 647;wait idle;click 414 735;wait idle"
table+=";click 846 250;wait idle;click 414 735;wait idle;click 846 267;wait idle;click 846 284;wait idle"
table+=";click 96 284;wait idle;click 480 647;wait idle;click 380 647;wait idle;click 950 204;wait idle"
table+=";click 950 204;wait idle;click 420 508;wait idle;click 400 630;wait idle;click 400 508;wait idle"
table+=";click 420 508;wait idle;click 846 284;wait idle;click 400 647;wait idle;click 414 735;wait idle"
table+=";click 846 284;wait idle;click 414 735;wait idle;click 846 301;wait idle;click 850 318;wait idle"
table+=";click 400 647;wait idle;click 420 508;wait idle;click 846 403;wait idle;click 846 420;wait idle"
table+=";click 100 386;wait idle;click 90 403;wait idle;key BACKSPACE;key 5;wait idle;click 600 417;wait idle"
table+=";click 90 420;wait idle;key BACKSPACE;key 2;key 0;wait idle;click 600 417;wait idle"
table+=";click 90 403;wait idle;key BACKSPACE;key 2;key 0;wait idle;click 600 417;wait idle"
table+=";click 75 420;wait idle;click 400 664;wait idle;click 337 499;wait idle;click 400 664;wait idle"
table+=";click 420 508;wait idle;click 90 420;wait idle;key BACKSPACE;key 1;key 0;wait idle;click 600 417;wait idle"
table+=";click 420 647;wait idle;click 414 735;wait idle;click 836 590;wait idle;click 450 647;wait idle"
table+=";click 450 630;wait idle;click 420 542;wait idle"
# China refuses the envoy. America: its offer of peace for 20 gold, taken;
# 10 gold demanded (refused). Greece: Miniaturization demanded (refused),
# and asked what it wants for it (nothing). America: war declared, which
# the military advisor cheers ("You're right!").
table+=";click 1001 665;wait idle;click 290 172;wait idle;click 783 285;wait idle;click 950 222;wait idle"
table+=";click 1001 665;wait idle;click 290 198;wait idle;click 783 285;wait idle;click 450 516;wait idle"
table+=";click 345 630;wait idle;click 420 491;wait idle;click 90 488;wait idle;key BACKSPACE;key 1;key 0;wait idle"
table+=";click 600 417;wait idle;click 380 647;wait idle;click 330 681;wait idle;click 380 542;wait idle"
table+=";click 1001 665;wait idle;click 290 224;wait idle;click 783 285;wait idle;click 420 491;wait idle"
table+=";click 100 505;wait idle;click 420 647;wait idle;click 420 664;wait idle;click 330 681;wait idle"
table+=";click 330 542;wait idle;click 1001 665;wait idle;click 290 198;wait idle;click 783 285;wait idle"
table+=";click 450 525;wait idle;click 760 207;wait idle;click 950 262;wait idle;hash"
# Shift+Return ends the turn from the main screen, and Return answers what
# it brings with the answers' defaults: the AIs' audiences and the demand's
# refusal among them. In the large late games, the questions at the start of
# 2047 AD outlast the Returns, so the next Shift+Return lands on one of
# them and those sessions stay in 2047 AD; in intruders, the AIs' long turn
# outlasts them.
turn=";key shift+RETURN;wait idle$(returns 8)"
table+="$turn$turn;hash;quit"
# Japan: the alliance against America, our luxuries (Furs and Dyes) and
# 800 gold for it (dismiss its declaration of war); its offer of maps
# taken, and 10 gold demanded. America: its peace for 20 gold taken, a
# proposal and goodbye.
peace="$load;hash;click 1001 665;wait idle;click 300 251;wait idle;key RETURN;wait idle;click 420 474;wait idle"
peace+=";click 846 250;wait idle;click 860 284;wait idle;click 70 335;wait idle;click 840 352;wait idle"
peace+=";click 400 647;wait idle;click 840 352;wait idle;click 400 647;wait idle;click 846 352;wait idle"
peace+=";click 836 386;wait idle;key BACKSPACE;key 8;key 0;key 0;wait idle;click 600 417;wait idle"
peace+=";click 400 664;wait idle;click 950 204;wait idle;click 420 508;wait idle;click 400 630;wait idle"
peace+=";click 420 491;wait idle;click 85 403;wait idle;key BACKSPACE;key 1;key 0;wait idle;click 600 417;wait idle"
peace+=";click 420 647;wait idle;click 330 681;wait idle;click 420 542;wait idle"
peace+=";click 1001 665;wait idle;click 290 198;wait idle;click 783 285;wait idle;click 450 516;wait idle"
peace+=";click 345 630;wait idle;click 420 491;wait idle;click 90 488;wait idle;key BACKSPACE;key 1;key 0;wait idle"
peace+=";click 600 417;wait idle;click 380 647;wait idle;click 330 542;wait idle;click 330 681;wait idle"
peace+=";click 330 542;wait idle;hash$turn$turn$turn;hash;quit"
tribute="$load;hash$turn$turn$turn;hash;quit"
warplan="$load;hash$turn$turn$turn;hash;quit"
plotwar="$load;hash$turn$turn$turn$turn;hash;quit"
intruders="$load;hash"
for _ in {1..6}; do intruders+=";key shift+RETURN;wait idle$(returns 12)"; done
intruders+=";hash;quit"
# `spy m y` runs mission m (its button's y, 32 apart from the embassy's
# 173) of the screen's mission type against the city at y in its list, at
# the Safely level of cost, and Execute.
spy() { echo ";click 413 $1;wait idle;click 840 $2;wait idle;click 740 602;wait idle;click 740 652;wait idle"; }
spyai="$load;hash$turn$turn$turn;hash;quit"
spyexpose="$load;hash$turn$turn$turn;hash;quit"
# Right-click Persepolis, Conduct Espionage. The screen stays open behind
# each mission's report (Return), and the city screen that an embassy or an
# investigation opens (Escape). Japan (291 in the list of players):
# Diplomatic's embassy, then the Spy type (540 119) and its spy planted, and
# propaganda, whose city and cost the screen leaves unset, so Execute does
# nothing. Greece (233): Diplomatic (413 119) for the investigation of
# Athens and the theft of a tech, then the Spy type for the world map,
# plans, propaganda, sabotage and the spy exposed, all in Athens.
spies="$load;hash;click 378 186 right;wait idle;click 454 485;wait idle"
spies+=";click 200 291;wait idle$(spy 173 118);key RETURN;wait idle;key ESCAPE;wait idle"
spies+=";click 540 119;wait idle$(spy 301 118);key RETURN;wait idle;click 540 119;wait idle$(spy 365 118)"
spies+=";click 200 233;wait idle;click 413 119;wait idle$(spy 205 118);key RETURN;wait idle;key ESCAPE;wait idle"
spies+="$(spy 237 118);key RETURN;wait idle"
for mission in 269 333 365 397 429; do spies+=";click 540 119;wait idle$(spy $mission 118);key RETURN;wait idle"; done
spies+=";key ESCAPE;wait idle;hash$turn$turn;hash;quit"
# Two turns; Escape declines the palace's offer in the first.
princess="$load;hash;key shift+RETURN;wait idle;key ESCAPE;wait idle;hash;key shift+RETURN;wait idle;hash;quit"
# Six turns, which ask nothing of the person.
flagturn=";key shift+RETURN;wait idle"
aiflag="$load;hash$flagturn$flagturn;hash$flagturn$flagturn$flagturn$flagturn;hash;quit"

session benchmark 5 save=saves/benchmark_civ3complete.SAV script="$benchmark"
session doomstacked 2 save=saves/doomstacked_gog.SAV script="$doomstacked"
session newgame 2 autosaves=6 seed=saves/idle_workers_gog.SAV seeded="$seeded" script="$newgame"
session idleworkers 2 save=saves/idle_workers_gog.SAV script="$idleworkers"
session victory 2 save=saves/hiewatha_close_to_score_win.SAV script="$victory"
session defeat 2 save=saves/doomstack_almost_dead.sav script="$defeat"
session skirmish 1 save=saves/doomstacked_gog.SAV script="$skirmish"
session battles 2 autosaves=2 save=saves/huns_fall_of_rome_battles.SAV script="$battles"
session amphibious 2 save=saves/huns_amphibious_marauder.SAV script="$amphibious"
session government 3 autosaves=5 save=saves/iroquois_democracy_war_weary.SAV script="$government"
session scenario 2 autosaves=2 script="$scenario"
session rotation 1 autosaves=5 save=saves/idle_workers_gog.SAV seed=saves/idle_workers_gog.SAV seeded="$seeded" \
	removes="Conquests Autosave 1325 AD.SAV" script="$rotation"
session campaign 2 autosaves=0 save=saves/huns_victory_point_limit.SAV script="$campaign"
session scenariolist 2 autosaves=2 script="$scenariolist"
session withdrawal 2 save=saves/doomstacked_gog.SAV script="$withdrawal"
session borders 3 save=saves/rome_borders_buildings.SAV script="$borders"
session unitactions 2 autosaves=2 save=saves/rome_unit_actions.SAV script="$unitactions"
session fate 3 autosaves=5 save=saves/rome_city_fate.SAV script="$fate"
session rebuff 3 autosaves=4 save=saves/rome_city_fate.SAV script="$rebuff"
session regicide 2 autosaves=0 save=saves/rome_regicide.SAV script="$regicide"
session wonders 3 autosaves=4 save=saves/rome_city_wonders.SAV script="$wonders"
session plague 2 autosaves=2 save=saves/huns_plague_resources.SAV script="$plague"
session era 2 save=saves/iroquois_new_era.SAV script="$era"
session revolution 3 autosaves=5 save=saves/iroquois_democracy_research.SAV script="$revolution"
session goldenwonder 2 save=saves/rome_golden_ages.SAV script="$goldenwonder"
session goldenbattle 3 save=saves/rome_golden_ages.SAV script="$goldenbattle"
session table 3 save=saves/xerxes_war_few_turns_from_score_win.SAV script="$table"
session peace 3 save=saves/xerxes_war_few_turns_from_score_win.SAV script="$peace"
session tribute 2 save=saves/xerxes_rich_rivals_tribute.SAV script="$tribute"
session warplan 2 save=saves/xerxes_rich_rivals_war_plan.SAV script="$warplan"
session plotwar 2 autosaves=3 save=saves/idle_workers_war_plan.SAV script="$plotwar"
session intruders 2 save=saves/rome_city_wonders.SAV script="$intruders"
session spyai 2 save=saves/xerxes_rich_rivals_spies.SAV script="$spyai"
session spyexpose 2 autosaves=2 save=saves/xerxes_rich_rivals_spies_expose.SAV script="$spyexpose"
session spies 3 save=saves/xerxes_espionage.SAV script="$spies"
session princess 3 autosaves=2 save=saves/rome_princess_captured.SAV script="$princess"
session aiflag 3 autosaves=5 save=saves/middle_ages_flags.SAV script="$aiflag"

# Main menu -> New Game -> the Custom game's World Setup: its world size and
# barbarians by their buttons (from the top, then Random), the land and its
# water by one of the nine pictures (Pangaea, Continents and Archipelago,
# each at 80, 70 and 60% water) or Random, the climate, the temperature and
# the age by theirs (each of three, or the one Random of all three), and the
# seed typed in -> OK -> the Player Setup's OK; the start's message is
# dismissed and the state hashed. tools/tests/seed-check.sh plays it too.
world() {
	local size=$1 barbarians=$2 land=$3 climate=$4 temperature=$5 age=$6 seed=$7 steps= k
	steps="wait idle;click 287 341;wait idle;click 287 341;wait idle"
	steps+=";click 230 $((136 + 22 * size));wait idle;click 762 $((136 + 22 * barbarians));wait idle"
	if [[ $land == r ]]; then steps+=";click 480 376;wait idle"; else steps+=";click $((187 + 81 * land)) 315;wait idle"; fi
	if [[ $climate == r ]]; then
		steps+=";click 480 683;wait idle"
	else
		steps+=";click $((122 + 81 * climate)) 625;wait idle;click $((428 + 81 * temperature)) 625;wait idle"
		steps+=";click $((733 + 81 * age)) 625;wait idle"
	fi
	steps+=";click 760 34;wait idle;key END"
	for k in {1..10}; do steps+=";key BACKSPACE"; done
	for ((k = 0; k < ${#seed}; k++)); do steps+=";key ${seed:k:1}"; done
	echo "$steps;wait idle;click 968 740;wait idle;click 968 740;wait idle;key RETURN;wait idle;hash"
}
played="key shift+RETURN;wait idle$(returns 4);hash;quit"
pacific="wait idle;click 290 509;wait idle;click 290 509;wait idle;click 177 637;wait idle"
pacific+=";click 220 397;wait idle;click 972 744;wait idle;click 968 740;wait idle;click 964 723;wait idle;hash"
pacific+=";key shift+RETURN;wait idle;hash;quit"

session tinyworld 2 autosaves=2 script="$(world 0 0 0 0 0 0 1);$played"
session smallworld 2 autosaves=2 script="$(world 1 1 4 1 1 1 22);$played"
session largeworld 2 autosaves=2 script="$(world 3 3 8 2 2 2 333);$played"
session hugeworld 2 autosaves=2 script="$(world 4 4 r r r r 4444);$played"
session randomworld 2 autosaves=2 script="$(world 5 5 2 0 2 1 55555);$played"
session pacific 2 script="$pacific"

# The end of the game's screens after its popup (#228): the leaders' screen,
# the replay (skipped to its end), the demographics, the victory status, the
# Historical Ranking (which ignores clicks until its animation is over) and
# the Hall of Fame, where a hash takes the game's end. `played` plays the
# replay's first events instead, each of which waits for the mouse to move,
# and `scored` shows the victory status's score. After them the popup's
# Wait, lemme just play 'couple more turns plays on, as victory does, and
# the next turn autosaves the game that ended (`onward`: chosen with the
# keys, as the game shows the popup at the screen's left edge after the
# space race); unvote's Good! I'm done goes back to the main menu.
ending() {
	local steps=";key RETURN;wait idle;click 1010 18;wait idle" k
	if [[ ${1:-} == played ]]; then
		steps+=";click 540 407;wait idle"
		for k in {1..10}; do steps+=";move 500 500;wait 2000;move 510 510;wait 2000"; done
	else
		steps+=";wait 10000"
	fi
	steps+=";click 628 407;wait idle;click 988 742;wait idle;wait 10000;click 988 742;wait idle;wait 10000"
	[[ ${1:-} == scored ]] && steps+=";click 255 680;wait idle;click 210 720;wait idle"
	for k in {1..2}; do steps+=";click 988 742;wait idle;wait 10000"; done
	echo "$steps;hash;click 995 740;wait idle"
}
onward=";key DOWN;wait idle;key RETURN;wait idle;key RETURN;wait idle;hash;quit"
won="$load;hash;key shift+RETURN;wait idle$(returns 2)$(ending)$onward"
spacerace="$load;hash;key shift+RETURN;wait idle$(returns 6);click 858 502;wait idle$(ending)$onward"
unvote="$load;hash;key shift+RETURN;wait idle$(returns 15)$(ending played);key RETURN;wait idle;hash;quit"
# fate's captures of Madrid, razed, and Cuzco, kept, with Spain's end
# announced in between.
conquest="$load;hash;click 512 390 right;wait idle;click 565 519;wait idle;click 50 538 right;wait idle"
conquest+=";click 75 548;wait idle;key RETURN;wait idle;click 975 40;wait idle;key z;wait idle;key z;wait idle"
conquest+=";click 97 707;wait idle;click 448 465 right;wait idle;click 520 508;wait idle;key g;wait idle"
conquest+=";move 512 445;wait idle;click 512 445;wait idle;click 660 244;wait idle;key RETURN;wait idle"
conquest+=";click 795 290;wait idle;key RETURN;wait idle;key RETURN;wait idle;click 196 729;wait idle"
conquest+=";click 445 525 right;wait idle;click 520 568;wait idle;key g;wait idle;move 512 505;wait idle"
conquest+=";click 512 505;wait idle;click 660 226;wait idle$(returns 4);hash;key shift+RETURN;wait idle$(returns 8)"
conquest+="$(ending played)$onward"
# Ctrl+Q's Retire, refused, then again, with its Yes.
retire="$load;hash;key ctrl+q;wait idle;key RETURN;wait idle;key ctrl+q;wait idle;click 370 224;wait idle"
retire+=";key RETURN;wait idle$(ending scored);hash;quit"
alliance="$load;hash;key shift+RETURN;wait idle$(returns 36)$(ending)$onward"

session domination 3 save=saves/iroquois_domination.SAV script="$won"
session culturecity 3 save=saves/iroquois_culture_city.SAV script="$won"
session culture 3 save=saves/iroquois_culture.SAV script="$won"
session wonderwin 3 save=saves/iroquois_wonders.SAV script="$won"
session spacerace 3 save=saves/celts_space_race.SAV script="$spacerace"
session unvote 3 save=saves/celts_un_vote.SAV script="$unvote"
session conquest 4 save=saves/rome_conquest.SAV script="$conquest"
session retire 3 autosaves=0 save=saves/idle_workers_gog.SAV script="$retire"
session alliancelimit 3 save=saves/pacific_turn_limit.SAV script="$alliance"
session alliancevp 3 save=saves/pacific_victory_points.SAV script="$alliance"

# menus: New Game, Tiny and OK on the World Setup; on the Player Setup a
# civilization, the Civilopedia from its leader, the game limits and the
# rules, then OK. Found Athens (b, Return), open it; the six advisors
# (F1 to F6) and the science advisor's choice; five turns, with a worker
# automated (a) and a unit fortified (f); the preferences from the main
# menu; Ctrl+Q's retirement, through the end-of-game screens to the Hall of
# Fame, and the Hall of Fame again from the main menu. The Hall of Fame waits
# for input in a way that `wait idle` does not see, so its steps wait a time.
menus="wait idle;click 287 341;wait idle;hash;click 287 341;wait idle;click 231 136;wait idle;click 968 740;wait idle"
menus+=";click 219 150;wait idle;hash;click 512 394;wait idle;hash;click 487 148;wait idle;click 758 703;wait idle"
menus+=";click 512 434;wait idle;click 812 565;wait idle;click 83 533;click 350 731;wait idle;click 968 740;wait idle"
menus+=";click 815 213;wait idle;hash;click 83 533;wait idle;click 350 731;wait idle;click 968 740;wait idle"
menus+=";click 813 564;wait idle;key RETURN;wait idle;click 839 565;wait idle;click 83 546;wait idle"
menus+=";click 350 731;wait idle;click 968 740;wait idle;hash;click 785 256;wait idle;key b;wait idle"
menus+=";key RETURN;wait idle;click 505 378;wait idle;hash;click 973 40;wait idle;key F1;wait idle;hash"
for k in 2 3 4 5; do menus+=";key ESCAPE;wait idle;key F$k;wait idle"; done
menus+=";key ESCAPE;wait idle;key F6;wait idle;hash;key ESCAPE;wait idle;click 950 222;wait idle"
menus+=";click 140 413;wait idle;click 988 743;wait idle$(returns 3);click 973 40;wait idle"
menus+=";key shift+RETURN;wait idle;key a;wait idle"
for _ in {1..5}; do menus+=";key shift+RETURN;wait idle"; done
menus+=";key f;wait idle;click 35 25;wait idle;click 365 251;wait idle;click 643 364;wait idle;hash"
menus+=";click 108 259;wait idle;click 968 740;wait idle;key ctrl+q;wait idle;click 285 224;wait idle"
menus+=";click 722 253;wait 10000;wait idle;click 646 251;wait 10000;wait idle;hash;click 988 32;wait 10000;wait idle"
menus+=";click 540 407;wait 5000;wait idle"
for _ in {1..4}; do menus+=";click 988 743;wait 10000;wait idle"; done
menus+=";hash;click 237 162;wait 2000;click 629 106;wait 2000;click 995 740;wait 10000;click 297 551;wait 3000"
menus+=";click 995 740;wait 3000;hash;quit"
# interface: the military advisor's units by type (Unit), its first Pikeman
# (which centres the map on Logrono); the city's right-click menu activates
# the Pikeman, and Shift+U offers to upgrade all four Pikemen, Yes. The next
# unit's Fortify button, the status panel, a right click on the sea for the
# tile's info; the Civilopedia's button, Units and the Archer; the domestic,
# trade, foreign, cultural and science advisors; two turns end.
interface="$load;hash;key F3;wait idle;click 205 327;wait idle;hash;click 198 470;wait idle"
interface+=";click 505 380 right;wait idle;hash;click 600 424;wait idle;key shift+u;wait idle;hash"
interface+=";key RETURN;wait idle;hash;click 470 735;wait idle;click 860 720;wait idle;click 700 500 right;wait idle;hash"
interface+=";key ESCAPE;wait idle;click 73 25;wait idle;click 290 380;wait idle;click 340 342;wait idle;hash"
interface+=";key ESCAPE;wait idle"
for k in 1 2 4 5 6; do interface+=";key F$k;wait idle;hash;key ESCAPE;wait idle"; done
interface+="$turn$turn;hash;quit"

session menus 12 autosaves=6 script="$menus"
session interface 13 save=saves/xerxes_espionage.SAV script="$interface"

# This save's unaltered production needs more answers than `interface`,
# which changes production and upgrades units before ending the turn.
engine_turn=";key shift+RETURN;wait idle$(returns 24)"
engineinput="$load;hash;focus lost;wait 100;focus gained;wait idle;hash"
engineinput+=";click 511 412 right;wait idle;click 590 538;wait idle;type Engine275;wait idle"
engineinput+=";key HOME;wait idle;keydown shift;key END;wait idle;keyup shift;wait idle;hash"
engineinput+=";keydown ctrl;key c;wait idle;keyup ctrl;wait idle;key END;wait idle"
engineinput+=";keydown ctrl;key v;wait idle;keyup ctrl;wait idle;hash"
engineinput+=";key HOME;wait idle;keydown shift;key END;wait idle;keyup shift;wait idle"
engineinput+=";keydown ctrl;key x;wait idle;keyup ctrl;wait idle;hash"
engineinput+=";keydown ctrl;key v;wait idle;keyup ctrl;wait idle;key BACKSPACE;key LEFT;key DELETE;type 6;wait idle;hash"
engineinput+=";key RETURN;wait idle;key F1;wait idle;move 500 450;wheel -3;wait idle;hash"
engineinput+=";mouse down 965 350;wait 100;move 965 530;wait 100;mouse up 965 530;wait idle;hash"
engineinput+=";key ESCAPE;wait idle$engine_turn;hash;quit"
session engineinput 9 save=saves/xerxes_espionage.SAV script="$engineinput"

enginesound="$load;hash;key ctrl+p;wait idle"
for slider in '562 450' '591 370' '622 520'; do
	read -r y x <<<"$slider"
	enginesound+=";mouse down 635 $y;wait 100;move $x $y;wait 100;mouse up $x $y;wait idle"
done
enginesound+=";hash;click 110 592;wait idle;hash;click 110 622;wait idle;click 110 561;wait idle;hash"
enginesound+=";click 110 561;wait idle;click 110 592;wait idle;click 110 622;wait idle;key ESCAPE;wait idle"
enginesound+="$engine_turn;hash;quit"
session enginesound 5 save=saves/xerxes_espionage.SAV script="$enginesound"

# Nuclear strikes (#281): Washington's population and units, an empty
# sea tile, then a tile whose blast removes the neighbouring airfield and
# its aircraft. The third selection is still visible after the sea
# strike centres the map, so selecting it does not centre the map again.
nuclear="$load;hash;click 511 380 right;wait idle;click 621 458;wait idle"
nuclear+=";key b;wait idle;move 642 450;wait idle;click 642 450;wait idle"
nuclear+=";click 603 226;key RETURN;wait idle;hash"
nuclear+=";click 511 380 right;wait idle;click 621 458;wait idle"
nuclear+=";key b;wait idle;move 256 380;wait idle;click 256 380;wait idle;hash"
nuclear+=";click 767 380 right;wait idle;click 861 458;wait idle"
nuclear+=";key b;wait idle;move 895 380;wait idle;click 895 380;wait idle;hash"
nuclear+=";key shift+RETURN;wait idle;key RETURN;wait idle;key RETURN;wait idle;hash;quit"
session nuclear 5 save=saves/rome_nuclear_strikes.SAV script="$nuclear"

# The same launch is intercepted by America's Strategic Missile Defense.
sdi="$load;hash;click 511 380 right;wait idle;click 621 458;wait idle"
sdi+=";key b;wait idle;move 642 450;wait idle;click 642 450;wait idle"
sdi+=";click 603 226;key RETURN;wait idle;key RETURN;wait idle;hash"
sdi+=";key shift+RETURN;wait idle;key RETURN;wait idle;key RETURN;wait idle;hash;quit"
session sdi 3 save=saves/rome_nuclear_sdi.SAV script="$sdi"

# A cruise missile starts the war. Rome's fighters go on air superiority;
# after the AI turn America's jets intercept Rome's bombing missions. America's
# expanding borders take the airfield; Rome's aircraft rebase to Veii.
airstrikes="$load;hash;click 511 380 right;wait idle;click 630 526;wait idle"
airstrikes+=";key b;wait idle;move 642 450;wait idle;click 642 450;wait idle"
airstrikes+=";click 603 246;key RETURN;wait idle;hash;key s;wait idle"
airstrikes+=";click 511 380 right;wait idle;click 625 491;wait idle;key s;wait idle"
airstrikes+=";click 511 380 right;wait idle;click 625 509;wait idle;key s;wait idle"
airstrikes+=";key shift+RETURN;wait idle$(returns 2);hash"
for row in 368 385 402 419; do
	airstrikes+=";click 512 380 right;wait idle;click 630 $row;wait idle"
	airstrikes+=";key b;wait idle;move 384 316;wait idle;click 384 316;wait idle"
	[[ $row == 368 ]] && airstrikes+=";hash"
done
# Spain's offer interrupts the next AI turn; a timed map message then
# yields with an arrow cursor before the treasury warning appears.
airstrikes+=";hash;key shift+RETURN;wait idle;click 400 681;wait idle;wait 2000;wait idle"
airstrikes+=";key RETURN;wait idle;hash;quit"
session airstrikes 6 autosaves=2 save=saves/rome_air_missile_strikes.SAV script="$airstrikes"

# America's nuclear missiles survive the strike on Washington and answer
# with two ICBMs and a tactical nuke in the AI turn.
nuclearai="$load;hash;click 511 380 right;wait idle;click 630 577;wait idle"
nuclearai+=";key b;wait idle;move 642 450;wait idle;click 642 450;wait idle"
nuclearai+=";click 603 246;key RETURN;wait idle;hash"
nuclearai+=";key shift+RETURN;wait idle$(returns 2);hash;quit"
session nuclearai 3 save=saves/rome_air_missile_strikes.SAV script="$nuclearai"

# Rome's Strategic Missile Defense intercepts all three retaliations.
aisdi="$load;key c;wait idle;hash;click 511 380 right;wait idle;click 630 577;wait idle"
aisdi+=";key b;wait idle;move 642 450;wait idle;click 642 450;wait idle"
aisdi+=";click 603 246;key RETURN;wait idle;hash;key shift+RETURN;wait idle"
aisdi+="$(returns 3);wait 2000;wait idle$(returns 2);hash;quit"
session aisdi 3 save=saves/rome_air_missile_sdi.SAV script="$aisdi"
