/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD
 *
 * $Id: create.c,v 1.1.1.1 2002/02/13 11:14:53 root Exp $
 * */
/***************************  System  include ************************************/
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "create.hpp"
#include "comm.hpp"
#include "modify.hpp"
#include "snew.hpp"
#include "structs.hpp"
#include "utility.hpp"
#include "specialproc_room.hpp"
#include "vt100c.hpp"
#include "editor_term.hpp"

namespace Alarmud {

#define MAIN_MENU           0

#define CHANGE_NAME         1
#define CHANGE_DESC         2
#define CHANGE_FLAGS        3
#define CHANGE_TYPE         4
#define CHANGE_TYPE2        5
#define CHANGE_TYPE3        6

#define CHANGE_EXIT         7

#define CHANGE_EXIT_NORTH   8
#define CHANGE_EXIT_EAST    9
#define CHANGE_EXIT_SOUTH   10
#define CHANGE_EXIT_WEST    11
#define CHANGE_EXIT_UP      12
#define CHANGE_EXIT_DOWN    13
#define CHANGE_EXIT_DELETE  14

#define CHANGE_NUMBER_NORTH 15
#define CHANGE_NUMBER_EAST  16
#define CHANGE_NUMBER_SOUTH 17
#define CHANGE_NUMBER_WEST  18
#define CHANGE_NUMBER_UP    19
#define CHANGE_NUMBER_DOWN  20

#define CHANGE_KEY_NORTH    21
#define CHANGE_KEY_EAST     22
#define CHANGE_KEY_SOUTH    23
#define CHANGE_KEY_WEST     24
#define CHANGE_KEY_UP       25
#define CHANGE_KEY_DOWN     26

#define CHANGE_EXIT_KEYWORD_NORTH 27
#define CHANGE_EXIT_KEYWORD_EAST  28
#define CHANGE_EXIT_KEYWORD_SOUTH 29
#define CHANGE_EXIT_KEYWORD_WEST  30
#define CHANGE_EXIT_KEYWORD_UP    31
#define CHANGE_EXIT_KEYWORD_DOWN  32

#define CHANGE_EXIT_DESC 33

#define CHANGE_ROOM_SPECIAL 34

#define ENTER_CHECK        1



namespace {

/* Dichiarazioni interne anticipate: usate da do_redit/RoomEdit
 * e tra loro prima della definizione. */
/* invalid_count > 0: tra il menu e il prompt avvisa che la scelta non era
 * tra 1 e invalid_count (EditorBitMenuInvalid). */
void UpdateRoomMenu(struct char_data* ch, int invalid_count = 0);
void ChangeRoomSpecial(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeRoomName(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeRoomDesc(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeRoomType(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeExitDir(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void AddExitToRoom(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeExitNumber(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeKeyNumber(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void ChangeExitKeyword(struct room_data* rp, struct char_data* ch, const char* arg, int type);
void DeleteExit(struct room_data* rp, struct char_data* ch, const char* arg, int type);

const char* edit_menu = "    1) Name                       2) Description\n\r"
						"    3) Flags                      4) Sector Type\n\r"
						"    5) Exits                      6) Delete Exits\n\r"
						"    7) Special\n\r\n\r";

const char* exit_menu = "    1) North                      2) East\n\r"
						"    3) South                      4) West\n\r"
						"    5) Up                         6) Down\n\r"
						"\n\r";
const char* aszExitName[] = {
	"north",
	"east",
	"south",
	"west",
	"up",
	"down"
};

static void SendCurrentExits(struct room_data* rp, struct char_data* ch) {
	send_to_char("Current exits:\n\r", ch);
	for(int d = 0; d < 6; d++) {
		std::string line = "    " + std::to_string(d + 1) + ") " +
						   EditorPadRight(aszExitName[d], 5) + " ";
		if(rp->dir_option[d]) {
			line += std::to_string(rp->dir_option[d]->to_room);
		}
		else {
			line += "(none)";
		}
		line += "\n\r";
		EditorSend(ch, line);
	}
}

/* Schermata comune di "Exits" e "Delete Exits": nome e numero della stanza,
 * lista delle uscite e, se invalid_count > 0, l'avviso prima del prompt. */
static void SendExitScreen(struct room_data* rp, struct char_data* ch, int invalid_count) {
	int x = 0;
	EditorClear(ch);
	const std::string name = std::string("Room Name: ") + EditorStr(rp->name);
	EditorSend(ch, name);
	if(ch->term != VT100) {
		x = static_cast<int>(name.size());
	}
	EditorGoto(ch, 1, 40);
	EditorPadToColumn(ch, x, 40);
	EditorSend(ch, "Room Number: " + std::to_string(rp->number));
	if(ch->term != VT100) {
		send_to_char("\n\r\n\r", ch);
	}
	EditorGoto(ch, 4, 1);
	send_to_char(exit_menu, ch);
	SendCurrentExits(rp, ch);
	if(invalid_count > 0) {
		EditorBitMenuInvalid(ch, invalid_count);
	}
	EditorPrompt(ch, "--> ");
}

/* "Old room # ..." e il prompt della stanza di destinazione dell'uscita dir. */
static void SendExitNumberPrompt(struct room_data* rp, struct char_data* ch, int dir) {
	EditorSend(ch, std::string("\n\r\n\rOld room # of ") + aszExitName[ dir ] +
				   " exit: " + std::to_string(rp->dir_option[dir]->to_room) + ".");
	EditorPrompt(ch, (std::string("\n\rRoom # of ") + aszExitName[ dir ] +
					  " exit: ").c_str());
}

/* "Old key # ..." e il prompt della chiave dell'uscita dir. */
static void SendExitKeyPrompt(struct room_data* rp, struct char_data* ch, int dir) {
	EditorSend(ch, std::string("\n\r\n\rOld key # of ") + aszExitName[ dir ] +
				   " exit: " + std::to_string(rp->dir_option[dir]->key) + ".");
	EditorPrompt(ch, (std::string("\n\rKey # of ") + aszExitName[ dir ] +
					  " exit (0 for none): ").c_str());
}

static std::string RiverSpeedPrompt(const struct room_data* rp) {
	return "\n\rRiver Speed (current: " + std::to_string(rp->river_speed) + "): ";
}

static std::string RiverDirPrompt(const struct room_data* rp) {
	return "\n\rRiver Direction (0 - 5, current: " +
		   std::to_string(rp->river_dir) + "): ";
}

void ChangeRoomFlags(struct room_data* rp, struct char_data* ch, const char* arg, int type) {
	int update = 0;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	if(type != ENTER_CHECK) {
		parsed = EditorParseBitMenuArg(arg, 32, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.edit = MAIN_MENU;
			UpdateRoomMenu(ch);
			return;
		}
		if(parsed == EditorBitMenuParse::Valid) {
			const int i = 1 << update;

			if(IS_SET(rp->room_flags, i)) {
				REMOVE_BIT(rp->room_flags, i);
			}
			else {
				SET_BIT(rp->room_flags, i);
			}
		}
	}

	{
		const EditorBitWord words[] = {
			{static_cast<unsigned long>(rp->room_flags), room_bits, 32},
		};
		EditorShowBitMenuWords(ch, "Room Flags:", words, 1, nullptr, true);
	}
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorBitMenuInvalid(ch, 32);
	}

	EditorPrompt(ch, "Select the number to toggle, <C/R> to return to main menu.\n\r--> ");
}


} // namespace


ACTION_FUNC(do_redit) {
	struct room_data* rp;

	rp = real_roomp(ch->in_room);

	if(IS_NPC(ch)) {
		return;
	}

	if((IS_NPC(ch)) || (GetMaxLevel(ch)<IMMORTALE)) {
		return;
	}

	if(!ch->desc) { /* someone is forced to do something. can be bad! */
		return;    /* the ch->desc->str field will cause problems... */
	}


	if((GetMaxLevel(ch) < 56) && (rp->zone != GET_ZONE(ch))) {
		send_to_char("Mi dispiace, ma non hai l'autorizzazione per modificare "
					 "questa zona.\n\r", ch);
		return;
	}


	ch->specials.edit = MAIN_MENU;
	SET_STATE(ch->desc, CON_EDITING);

	act("$n inizia a $c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$c0011e$c0007 la materia.", FALSE, ch, 0, 0, TO_ROOM);

	UpdateRoomMenu(ch);
}


namespace {

void UpdateRoomMenu(struct char_data* ch, int invalid_count) {
	struct room_data* rp;
    int x = 0;

	rp = real_roomp(ch->in_room);

	EditorClear(ch);
	EditorGoto(ch, 1, 1);
	const std::string name = std::string("Room Name: ") + EditorStr(rp->name);
	EditorSend(ch, name);
    if(ch->term != VT100)
    {
        x = static_cast<int>(name.size());
    }
	EditorGoto(ch, 1, 40);
    EditorPadToColumn(ch, x, 40);
	const std::string number = "Number: " + std::to_string(rp->number);
	EditorSend(ch, number);
    if(ch->term != VT100)
    {
        x = static_cast<int>(number.size());
    }
	EditorGoto(ch, 1, 60);
    EditorPadToColumn(ch, x, 20);
	EditorSend(ch, std::string("Sector Type: ") + sector_types[rp->sector_type]);
    if(ch->term != VT100)
    {
        send_to_char("\n\r\n\r", ch);
    }
	EditorGoto(ch, 3, 1);
	send_to_char("Menu:\n\r", ch);
	send_to_char(edit_menu, ch);
	if(invalid_count > 0) {
		EditorBitMenuInvalid(ch, invalid_count);
	}
	EditorPrompt(ch, "--> ");
}


} // namespace


void RoomEdit(struct char_data* ch, const char* arg) {
	if(ch->specials.edit == MAIN_MENU) {
		if(!*arg || *arg == '\n') {
			SET_STATE(ch->desc, CON_PLYNG);
			act("$n smette $c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$c0011e$c0007 la materia.", FALSE, ch, 0, 0, TO_ROOM);
			return;
		}

		/* 0 o soli spazi: menu ridisegnato come prima; testo o numero fuori
		 * menu: menu ridisegnato con l'avviso. */
		int choice = 0;
		if(EditorParseIntRange(arg, 0, 7, &choice) == EditorBitMenuParse::Invalid) {
			UpdateRoomMenu(ch, 7);
			return;
		}
		switch(choice) {
		case 0:
			UpdateRoomMenu(ch);
			return;
		case CHANGE_NAME:
			ch->specials.edit = CHANGE_NAME;
			ChangeRoomName(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
		case CHANGE_DESC:
			ch->specials.edit = CHANGE_DESC;
			ChangeRoomDesc(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
		case CHANGE_FLAGS:
			ch->specials.edit = CHANGE_FLAGS;
			ChangeRoomFlags(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
		case CHANGE_TYPE:
			ch->specials.edit = CHANGE_TYPE;
			ChangeRoomType(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
		case 5:
			ch->specials.edit = CHANGE_EXIT;
			ChangeExitDir(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
        case 6:
            ch->specials.edit = CHANGE_EXIT_DELETE;
            DeleteExit(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
            return;
		case 7:
			ch->specials.edit = CHANGE_ROOM_SPECIAL;
			ChangeRoomSpecial(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
			return;
		default:
			UpdateRoomMenu(ch);
			return;
		}
	}

	switch(ch->specials.edit) {
	case CHANGE_NAME:
		ChangeRoomName(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_DESC:
		ChangeRoomDesc(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_FLAGS:
		ChangeRoomFlags(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_TYPE:
	case CHANGE_TYPE2:
	case CHANGE_TYPE3:
		ChangeRoomType(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_EXIT:
		ChangeExitDir(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_EXIT_NORTH:
	case CHANGE_EXIT_EAST:
	case CHANGE_EXIT_SOUTH:
	case CHANGE_EXIT_WEST:
	case CHANGE_EXIT_UP:
	case CHANGE_EXIT_DOWN:
		AddExitToRoom(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_KEY_NORTH:
	case CHANGE_KEY_EAST:
	case CHANGE_KEY_SOUTH:
	case CHANGE_KEY_WEST:
	case CHANGE_KEY_UP:
	case CHANGE_KEY_DOWN:
		ChangeKeyNumber(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_NUMBER_NORTH:
	case CHANGE_NUMBER_EAST:
	case CHANGE_NUMBER_SOUTH:
	case CHANGE_NUMBER_WEST:
	case CHANGE_NUMBER_UP:
	case CHANGE_NUMBER_DOWN:
		ChangeExitNumber(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_EXIT_KEYWORD_NORTH:
	case CHANGE_EXIT_KEYWORD_EAST:
	case CHANGE_EXIT_KEYWORD_SOUTH:
	case CHANGE_EXIT_KEYWORD_WEST:
	case CHANGE_EXIT_KEYWORD_UP:
	case CHANGE_EXIT_KEYWORD_DOWN:
		ChangeExitKeyword(real_roomp(ch->in_room), ch, arg, 0);
		return;
	case CHANGE_EXIT_DESC:
		ch->specials.edit = CHANGE_EXIT;
		ChangeExitDir(real_roomp(ch->in_room), ch, "", ENTER_CHECK);
		break;
    case CHANGE_EXIT_DELETE:
        DeleteExit(real_roomp(ch->in_room), ch, arg, 0);
        break;
	case CHANGE_ROOM_SPECIAL:
		ChangeRoomSpecial(real_roomp(ch->in_room), ch, arg, 0);
		return;
	default:
		mudlog(LOG_ERROR, "Got to bad spot in RoomEdit");
		return;
	}
}


namespace {

/* Procedura speciale della stanza, come la voce 22 di medit: solo in RAM,
 * myst.spe non viene toccato (al reboot torna quella del file). */
void ChangeRoomSpecial(struct room_data* rp, struct char_data* ch, const char* arg, int type) {
	const char* const prompt =
		"\n\r\n\rNew Room Special (name, parameters), type 'none' for no-special: ";
	if(!rp) {
		ch->specials.edit = MAIN_MENU;
		UpdateRoomMenu(ch);
		return;
	}

	if(type != ENTER_CHECK) {
		std::string_view in = arg ? arg : "";
		while(!in.empty() && (in.front() == ' ' || in.front() == '\t')) {
			in.remove_prefix(1);
		}
		while(!in.empty() && (in.back() == ' ' || in.back() == '\t' ||
							  in.back() == '\n' || in.back() == '\r')) {
			in.remove_suffix(1);
		}
		if(in.empty()) {
			ch->specials.edit = MAIN_MENU;
			UpdateRoomMenu(ch);
			return;
		}
		const std::size_t sp = in.find_first_of(" \t");
		const std::string name(in.substr(0, sp));
		std::string_view rest;
		if(sp != std::string_view::npos) {
			rest = in.substr(sp);
			while(!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) {
				rest.remove_prefix(1);
			}
		}
		const std::string parms(rest);

		if(!str_cmp(name.c_str(), "none") || !str_cmp(name.c_str(), "nessuna")) {
			rp->funct = nullptr;
			rp->specname = nullptr;
			if(rp->specparms) {
				free(rp->specparms);
				rp->specparms = nullptr;
			}
			mudlog(LOG_PLAYERS, "redit: %s toglie lo special alla stanza %ld",
				   GET_NAME(ch), rp->number);
		}
		else {
			const RoomSpecialProcEntry* found = nullptr;
			for(const RoomSpecialProcEntry* e = roomproc;
				e->nome && std::strcmp(e->nome, "zFineprocedure") != 0; ++e) {
				if(!str_cmp(name.c_str(), e->nome)) {
					found = e;
					break;
				}
			}
			if(!found) {
				const std::string msg = "\n\rMai sentita una procedura '" + name +
					"'. Controlla il nome (come in myst.spe).";
				send_to_char(msg.c_str(), ch);
				EditorPrompt(ch, prompt);
				return;
			}
			rp->funct = found->proc;
			rp->specname = found->nome;
			if(rp->specparms) {
				free(rp->specparms);
			}
			rp->specparms = strdup(parms.c_str());
			mudlog(LOG_PLAYERS, "redit: %s mette lo special %s alla stanza %ld",
				   GET_NAME(ch), found->nome, rp->number);
		}
		ch->specials.edit = MAIN_MENU;
		UpdateRoomMenu(ch);
		return;
	}

	EditorClear(ch);
	std::string current = "Current Room Special: ";
	if(rp->specname) {
		current += rp->specname;
	}
	else {
		current += "nothing";
	}
	if(rp->specparms && *rp->specparms) {
		current += " ";
		current += rp->specparms;
	}
	send_to_char(current.c_str(), ch);
	EditorPrompt(ch, prompt);
}


void ChangeRoomName(struct room_data* rp, struct char_data* ch, const char* arg,int type) {

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.edit = MAIN_MENU;
			UpdateRoomMenu(ch);
			return;
		}

	if(type != ENTER_CHECK) {
		if(rp->name) {
			free(rp->name);
		}
		rp->name = (char*)strdup(arg);
		ch->specials.edit = MAIN_MENU;
		UpdateRoomMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, std::string("Current Room Name: ") + EditorStr(rp->name));
	EditorPrompt(ch, "\n\r\n\rNew Room Name: ");

	return;
}


void ChangeRoomDesc(struct room_data* rp, struct char_data* ch, const char* arg, int type) {

	if(type != ENTER_CHECK) {
		ch->specials.edit = MAIN_MENU;
		UpdateRoomMenu(ch);
	}
	else {
		EditorClear(ch);

		send_to_char("Current Room Description:\n\r", ch);
		send_to_char(rp->description, ch);
		send_to_char("\n\r\n\rNew Room Description:\n\r", ch);
		send_to_char("(Terminate with a @. A lone @ before typing anything keeps the current text.\n\r Press <C/R> again to continue)\n\r", ch);
		EditorBeginText(ch, &rp->description);
	}
}


/* Tutti i settori del menu sono selezionabili, Dark City compresa. */
static const int kSectorChoiceCount = E_SECTOR_TYPES_COUNT;

void ChangeRoomType(struct room_data* rp, struct char_data* ch, const char* arg, int type) {
	int update = 0;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	if(type != ENTER_CHECK) {
		if(ch->specials.edit == CHANGE_TYPE) {
			parsed = EditorParseBitMenuArg(arg, kSectorChoiceCount, &update);
			if(parsed == EditorBitMenuParse::Empty) {
				ch->specials.edit = MAIN_MENU;
				UpdateRoomMenu(ch);
				return;
			}
			if(parsed == EditorBitMenuParse::Valid) {
				rp->sector_type = update;
				if(rp->sector_type == SECT_WATER_NOSWIM) {
					EditorPrompt(ch, RiverSpeedPrompt(rp).c_str());
					ch->specials.edit = CHANGE_TYPE2;
				}
				else {
					ch->specials.edit = MAIN_MENU;
					UpdateRoomMenu(ch);
				}
				return;
			}
			/* Non valido: si ridisegna il menu con l'avviso, qui sotto. */
		}
		else {
			if(ch->specials.edit == CHANGE_TYPE2) {
				/* Input 1..INT_MAX: il valore salvato resta n-1 (0 = niente
				 * corrente, come nel pulse del fiume). */
				const EditorBitMenuParse ip = EditorParseIntRange(
					arg, 1, std::numeric_limits<int>::max(), &update);
				if(ip == EditorBitMenuParse::Empty) {
					ch->specials.edit = MAIN_MENU;
					UpdateRoomMenu(ch);
					return;
				}
				if(ip == EditorBitMenuParse::Invalid) {
					EditorValueRangeInvalid(ch, 1, std::numeric_limits<int>::max(),
											RiverSpeedPrompt(rp).c_str());
					return;
				}
				rp->river_speed = update - 1;
				EditorPrompt(ch, RiverDirPrompt(rp).c_str());
				ch->specials.edit = CHANGE_TYPE3;
				return;
			}
			if(ch->specials.edit == CHANGE_TYPE3) {
				const EditorBitMenuParse ip = EditorParseIntRange(arg, 0, 5, &update);
				if(ip == EditorBitMenuParse::Empty) {
					ch->specials.edit = MAIN_MENU;
					UpdateRoomMenu(ch);
					return;
				}
				if(ip == EditorBitMenuParse::Invalid) {
					EditorValueRangeInvalid(ch, 0, 5, RiverDirPrompt(rp).c_str());
					return;
				}
				rp->river_dir = update;
				ch->specials.edit = MAIN_MENU;
				UpdateRoomMenu(ch);
				return;
			}
		}
	}

	const std::string title = std::string("Sector Type: ") +
							  sector_types[rp->sector_type];
	EditorShowChoiceMenu(ch, title.c_str(), sector_types, E_SECTOR_TYPES_COUNT,
						 EditorChoiceLayout{2, 4, 20});
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorBitMenuInvalid(ch, kSectorChoiceCount);
	}

	EditorPrompt(ch, "Select the number to set to, <C/R> to return to main menu.\n\r--> ");
}

void ChangeExitDir(struct room_data* rp, struct char_data* ch, const char* arg,
				   int type) {
	int invalid_count = 0;

	if(type != ENTER_CHECK) {
		if(!*arg || (*arg == '\n')) {
			ch->specials.edit = MAIN_MENU;
			UpdateRoomMenu(ch);
			return;
		}

		/* 1-6: direzione; 0 o soli spazi: si ridisegna; altro: avviso. */
		int choice = 0;
		const EditorBitMenuParse parsed = EditorParseIntRange(arg, 0, 6, &choice);
		if(parsed == EditorBitMenuParse::Valid && choice >= 1) {
			ch->specials.edit = CHANGE_EXIT_NORTH + (choice - 1);
			AddExitToRoom(rp, ch, "", ENTER_CHECK);
			return;
		}
		if(parsed == EditorBitMenuParse::Invalid) {
			invalid_count = 6;
		}
	}
	SendExitScreen(rp, ch, invalid_count);
}


void AddExitToRoom(struct room_data* rp, struct char_data* ch, const char* arg,
				   int type) {
	int update, dir, i = 0;

	dir = ch->specials.edit - CHANGE_EXIT_NORTH;

	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;
	if(type != ENTER_CHECK) {
		parsed = EditorParseBitMenuArg(arg, 9, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.edit = CHANGE_NUMBER_NORTH + dir;
			SendExitNumberPrompt(rp, ch, dir);
			ChangeExitNumber(rp, ch, "", ENTER_CHECK);
			return;
		}

		if(parsed == EditorBitMenuParse::Valid) {
			i = 1 << update;

			if(IS_SET(rp->dir_option[dir]->exit_info, i)) {
				REMOVE_BIT(rp->dir_option[dir]->exit_info, i);
			}
			else {
				SET_BIT(rp->dir_option[dir]->exit_info, i);
			}
		}
	}
	else if(!rp->dir_option[ dir ]) {
		CREATE(rp->dir_option[dir], struct room_direction_data, 1);
		rp->dir_option[dir]->exit_info = 0;
	}

	{
		const std::string title = std::string("Flags of ") + aszExitName[ dir ] + " exit:";
		const EditorBitWord words[] = {
			{static_cast<unsigned long>(rp->dir_option[dir]->exit_info), exit_bits, 9},
		};
		EditorShowBitMenuWords(ch, title.c_str(), words, 1, nullptr, true);
	}
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorBitMenuInvalid(ch, 9);
	}

	EditorPrompt(ch, "Select the number to toggle, <C/R> to return to continue.\n\r--> ");
}


void ChangeExitNumber(struct room_data* rp, struct char_data* ch, const char* arg, int type) {
	const int dir = ch->specials.edit - CHANGE_NUMBER_NORTH;

	if(type == ENTER_CHECK) {
		return;
	}

	/* Invio vuoto: la stanza di destinazione resta quella di prima. */
	int update = 0;
	const EditorBitMenuParse parsed = EditorParseIntRange(arg, 0, WORLD_SIZE, &update);
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorValueRangeInvalid(ch, 0, WORLD_SIZE, nullptr);
		SendExitNumberPrompt(rp, ch, dir);
		return;
	}
	if(parsed == EditorBitMenuParse::Valid) {
		rp->dir_option[dir]->to_room = update;
	}

	ch->specials.edit = CHANGE_KEY_NORTH + dir;

	SendExitKeyPrompt(rp, ch, dir);

	ChangeKeyNumber(rp, ch, "", ENTER_CHECK);
}


void ChangeKeyNumber(struct room_data* rp, struct char_data* ch, const char* arg,
					 int type) {
	const int dir = ch->specials.edit - CHANGE_KEY_NORTH;

	if(type == ENTER_CHECK) {
		return;
	}

	/* Invio vuoto: la chiave resta quella di prima. 0 = nessuna (come il
	 * prompt); il motore tratta anche key < 0 come nessuna chiave. */
	long update = 0;
	const EditorBitMenuParse parsed = EditorParseLongRange(
		arg, 0, std::numeric_limits<long>::max(), &update);
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorValueRangeInvalid(ch, 0, std::numeric_limits<long>::max(), nullptr);
		SendExitKeyPrompt(rp, ch, dir);
		return;
	}
	if(parsed == EditorBitMenuParse::Valid) {
		if(!rp->dir_option[dir]->keyword) {
			rp->dir_option[dir]->keyword = (char*)strdup("");
		}

		rp->dir_option[dir]->key = update;
	}

	ch->specials.edit =  CHANGE_EXIT_KEYWORD_NORTH + dir;
	EditorSend(ch, std::string("\n\rOld ") + aszExitName[ dir ] + " exit keywords: ");
	if(rp->dir_option[ dir ]->keyword && *(rp->dir_option[ dir ]->keyword)) {
		send_to_char(rp->dir_option[ dir ]->keyword, ch);
	}
	else {
		send_to_char("(none)", ch);
	}
	EditorPrompt(ch, (std::string("\n\rInsert ") + aszExitName[ dir ] +
					  " exit keywords: ").c_str());
}

void ChangeExitKeyword(struct room_data* rp, struct char_data* ch, const char* arg,
					   int type) {
	int dir = ch->specials.edit - CHANGE_EXIT_KEYWORD_NORTH;

	if(rp->dir_option[ dir ]->keyword) {
		free(rp->dir_option[ dir ]->keyword);
	}

	rp->dir_option[dir]->keyword = (char*)strdup(arg);
	if(rp->dir_option[dir]->keyword[0]=='\n' or rp->dir_option[dir]->keyword[0]=='\r') {
		rp->dir_option[dir]->keyword[0]='0';
	}

	EditorClear(ch);

	EditorSend(ch, std::string("Current ") + aszExitName[ dir ] + " exit description:\n\r");
	if(rp->dir_option[ dir ]->general_description &&
			*rp->dir_option[ dir ]->general_description) {
		send_to_char(rp->dir_option[ dir ]->general_description, ch);
	}
	else {
		send_to_char("(none)", ch);
	}
	EditorSend(ch, std::string("\n\r\n\rNew ") + aszExitName[ dir ] + " exit description:\n\r");
	send_to_char("(Terminate with a @. A lone @ before typing anything keeps the current text.\n\r Press <C/R> again to continue)\n\r", ch);
	EditorBeginText(ch, &rp->dir_option[ dir ]->general_description);
	ch->specials.edit =  CHANGE_EXIT_DESC;
}


void DeleteExit(struct room_data* rp, struct char_data* ch, const char* arg, int type)
{
    int invalid_count = 0;

    if(type != ENTER_CHECK)
    {
        if(!*arg || (*arg == '\n'))
        {
            ch->specials.edit = MAIN_MENU;
            UpdateRoomMenu(ch);
            return;
        }

        /* 1-6: direzione; 0 o soli spazi: si ridisegna; altro: avviso. */
        int choice = 0;
        const EditorBitMenuParse parsed = EditorParseIntRange(arg, 0, 6, &choice);
        if(parsed == EditorBitMenuParse::Valid && choice >= 1)
        {
            const int update = choice - 1;
            if(rp->dir_option[update])
            {
                free(rp->dir_option[update]->general_description);
                free(rp->dir_option[update]->keyword);
                free(rp->dir_option[update]);
                rp->dir_option[update] = NULL;
            }
            else
            {
                EditorSend(ch, std::string("\n\rThere is not any exits to ") +
                               aszExitName[ update ] + ".\n\r");
                DeleteExit(rp, ch, "", ENTER_CHECK);
                return;
            }
            EditorSend(ch, std::string("\n\rDone. Deleted exit to ") +
                           aszExitName[ update ] + ".\n\r");
            DeleteExit(rp, ch, "", ENTER_CHECK);
            return;
        }
        if(parsed == EditorBitMenuParse::Invalid)
        {
            invalid_count = 6;
        }
    }
    SendExitScreen(rp, ch, invalid_count);
}
} // namespace

} // namespace Alarmud

