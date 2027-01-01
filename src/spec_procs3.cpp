/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*$Id: spec_procs3.c,v 1.4 2002/03/23 17:15:15 Thunder Exp $
*/
/***************************  System  include ************************************/
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <vector>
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
#include "spec_procs3.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.obj.hpp"
#include "act.obj_common.hpp"
#include "act.off.hpp"
#include "act.other.hpp"
#include "act.social.hpp"
#include "act.wizard.hpp"
#include "board.hpp"
#include "comm.hpp"
#include "constants.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "gilde.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "magic.hpp"
#include "magic2.hpp"
#include "procarea_rune_fragments.hpp"
#include "procarea_balance.hpp"
#include "procarea.hpp"
#include "snew.hpp"
#include "mail.hpp"
#include "mindskills1.hpp"
#include "mobact.hpp"
#include "opinion.hpp"
#include "reception.hpp"
#include "regen.hpp"
#include "skills.hpp"
#include "spec_procs.hpp"
#include "spec_procs2.hpp"
#include "spell_parser.hpp"
#include "spells1.hpp"
#include "spells2.hpp"
#include "trap.hpp"
#include "utility.hpp"
#include "maximums.hpp"
namespace Alarmud {


/* chess_game() stuff starts here */
/* Inspiration and original idea by Feith */
/* Implementation by Gecko */
#define WHITE 0
#define BLACK 1

int side = WHITE;  /* to avoid having to pass side with each function call */

#define IS_BLACK(piece) (((piece) >= 1400) && ((piece) <= 1415))
#define IS_WHITE(piece) (((piece) >= 1448) && ((piece) <= 1463))
#define IS_PIECE(piece) ((IS_WHITE(piece)) || (IS_BLACK(piece)))
#define IS_ENEMY(piece) (side?IS_WHITE(piece):IS_BLACK(piece))
#define IS_FRIEND(piece) (side?IS_BLACK(piece):IS_WHITE(piece))
#define ON_BOARD(room) (((room) >= 1400) && ((room) <= 1463))
#define FORWARD (side?2:0)
#define BACK    (side?0:2)
#define LEFT    (side?1:3)
#define RIGHT   (side?3:1)

#define EXIT_ROOM(roomp,dir) ((roomp)?((roomp)->dir_option[dir]):nullptr)
#define CAN_GO_ROOM(roomp,dir) (EXIT_ROOM(roomp,dir) &&                                real_roomp(EXIT_ROOM(roomp,dir)->to_room))

/* get pointer to room in the given direction */
#define ROOMP(roomp,dir) ((CAN_GO_ROOM(roomp,dir)) ?                           real_roomp(EXIT_ROOM(roomp,dir)->to_room) : nullptr)

struct room_data* forward_square(struct room_data* room) {
	return ROOMP(room, FORWARD);
}

struct room_data* back_square(struct room_data* room) {
	return ROOMP(room, BACK);
}

struct room_data* left_square(struct room_data* room) {
	return ROOMP(room, LEFT);
}

struct room_data* right_square(struct room_data* room) {
	return ROOMP(room, RIGHT);
}

struct room_data* forward_left_square(struct room_data* room) {
	return ROOMP(ROOMP(room, FORWARD), LEFT);
}

struct room_data* forward_right_square(struct room_data* room) {
	return ROOMP(ROOMP(room, FORWARD), RIGHT);
}

struct room_data* back_right_square(struct room_data* room) {
	return ROOMP(ROOMP(room, BACK), RIGHT);
}

struct room_data* back_left_square(struct room_data* room) {
	return ROOMP(ROOMP(room, BACK), LEFT);
}

struct char_data* square_contains_enemy(struct room_data* square) {
	struct char_data* i;

	for(i = square->people; i; i = i->next_in_room)
		if(IS_MOB(i) && IS_ENEMY(mob_index[i->nr].iVNum)) {
			return i;
		}

	return nullptr;
}

int square_contains_friend(struct room_data* square) {
	struct char_data* i;

	for(i = square->people; i; i = i->next_in_room)
		if(IS_MOB(i) && IS_FRIEND(mob_index[i->nr].iVNum)) {
			return TRUE;
		}

	return FALSE;
}

int square_empty(struct room_data* square) {
	struct char_data* i;

	for(i = square->people; i; i = i->next_in_room)
		if(IS_MOB(i) && IS_PIECE(mob_index[i->nr].iVNum)) {
			return FALSE;
		}

	return TRUE;
}

MOBSPECIAL_FUNC(chess_game) {
	struct room_data* rp = nullptr, *crp = real_roomp(ch->in_room);
	struct char_data* ep = nullptr;
	int move_dir = 0, move_amount = 0, move_found = FALSE;
	int c = 0;

	if(cmd || !AWAKE(ch)) {
		return FALSE;
	}

	/* keep original fighter() spec_proc for kings and knights */
	if(ch->specials.fighting)
		switch(mob_index[ch->nr].iVNum) {
		case 1401:
		case 1404:
		case 1406:
		case 1457:
		case 1460:
		case 1462:
			return fighter(ch, cmd, arg, mob, type);
		default:
			return FALSE;
		}

	if(!crp || !ON_BOARD(crp->number)) {
		return FALSE;
	}

	if(side == WHITE && IS_BLACK(mob_index[ch->nr].iVNum)) {
		return FALSE;
	}

	if(side == BLACK && IS_WHITE(mob_index[ch->nr].iVNum)) {
		return FALSE;
	}

	if(number(0,15)) {
		return FALSE;
	}

	switch(mob_index[ch->nr].iVNum) {
	case 1408:
	case 1409:
	case 1410:
	case 1411:  /* black pawns */
	case 1412:
	case 1413:
	case 1414:
	case 1415:
	case 1448:
	case 1449:
	case 1450:
	case 1451:  /* white pawns */
	case 1452:
	case 1453:
	case 1454:
	case 1455:
		move_dir = number(0,3);
		switch(move_dir) {
		case 0:
			rp = forward_left_square(crp);
			break;
		case 1:
			rp = forward_right_square(crp);
			break;
		case 2:
			rp = forward_square(crp);
			break;
		case 3:
			if(real_roomp(ch->in_room) &&
					(real_roomp(ch->in_room)->number == mob_index[ch->nr].iVNum)) {
				rp = forward_square(crp);
				if(rp && square_empty(rp) && ON_BOARD(rp->number)) {
					crp = rp;
					rp = forward_square(crp);
				}
			}
		}
		if(rp && (!square_contains_friend(rp)) && ON_BOARD(rp->number)) {
			ep = square_contains_enemy(rp);
			if(((move_dir <= 1) && ep) || ((move_dir > 1) && !ep)) {
				move_found = TRUE;
			}
		}
		break;

	case 1400:  /* black rooks */
	case 1407:
	case 1456:  /* white rooks */
	case 1463:
		move_dir = number(0,3);
		move_amount = number(1,7);
		for(c = 0; c < move_amount; c++) {
			switch(move_dir) {
			case 0:
				rp = forward_square(crp);
				break;
			case 1:
				rp = back_square(crp);
				break;
			case 2:
				rp = right_square(crp);
				break;
			case 3:
				rp = left_square(crp);
			}
			if(rp && !square_contains_friend(rp) && ON_BOARD(rp->number)) {
				move_found = TRUE;
				if((ep = square_contains_enemy(rp))) {
					c = move_amount;
				}
				else {
					crp = rp;
				}
			}
			else {
				c = move_amount;
				rp = crp;
			}
		}
		break;

	case 1401:  /* black knights */
	case 1406:
	case 1457:  /* white knights */
	case 1462:
		move_dir = number(0,7);
		switch(move_dir) {
		case 0:
			rp = forward_left_square(forward_square(crp));
			break;
		case 1:
			rp = forward_right_square(forward_square(crp));
			break;
		case 2:
			rp = forward_right_square(right_square(crp));
			break;
		case 3:
			rp = back_right_square(right_square(crp));
			break;
		case 4:
			rp = back_right_square(back_square(crp));
			break;
		case 5:
			rp = back_left_square(back_square(crp));
			break;
		case 6:
			rp = back_left_square(left_square(crp));
			break;
		case 7:
			rp = forward_left_square(left_square(crp));
		}
		if(rp && !square_contains_friend(rp) && ON_BOARD(rp->number)) {
			move_found = TRUE;
			ep = square_contains_enemy(rp);
		}
		break;

	case 1402:  /* black bishops */
	case 1405:
	case 1458:  /* white bishops */
	case 1461:
		move_dir = number(0,3);
		move_amount = number(1,7);
		for(c = 0; c < move_amount; c++) {
			switch(move_dir) {
			case 0:
				rp = forward_left_square(crp);
				break;
			case 1:
				rp = forward_right_square(crp);
				break;
			case 2:
				rp = back_right_square(crp);
				break;
			case 3:
				rp = back_left_square(crp);
			}
			if(rp && !square_contains_friend(rp) && ON_BOARD(rp->number)) {
				move_found = TRUE;
				if((ep = square_contains_enemy(rp))) {
					c = move_amount;
				}
				else {
					crp = rp;
				}
			}
			else {
				c = move_amount;
				rp = crp;
			}
		}
		break;

	case 1403:  /* black queen */
	case 1459:  /* white queen */
		move_dir = number(0,7);
		move_amount = number(1,7);
		for(c = 0; c < move_amount; c++) {
			switch(move_dir) {
			case 0:
				rp = forward_left_square(crp);
				break;
			case 1:
				rp = forward_square(crp);
				break;
			case 2:
				rp = forward_right_square(crp);
				break;
			case 3:
				rp = right_square(crp);
				break;
			case 4:
				rp = back_right_square(crp);
				break;
			case 5:
				rp = back_square(crp);
				break;
			case 6:
				rp = back_left_square(crp);
				break;
			case 7:
				rp = left_square(crp);
			}
			if(rp && !square_contains_friend(rp) && ON_BOARD(rp->number)) {
				move_found = TRUE;
				if((ep = square_contains_enemy(rp))) {
					c = move_amount;
				}
				else {
					crp = rp;
				}
			}
			else {
				c = move_amount;
				rp = crp;
			}
		}
		break;

	case 1404:  /* black king */
	case 1460:  /* white king */
		move_dir = number(0,7);
		switch(move_dir) {
		case 0:
			rp = forward_left_square(crp);
			break;
		case 1:
			rp = forward_square(crp);
			break;
		case 2:
			rp = forward_right_square(crp);
			break;
		case 3:
			rp = right_square(crp);
			break;
		case 4:
			rp = back_right_square(crp);
			break;
		case 5:
			rp = back_square(crp);
			break;
		case 6:
			rp = back_left_square(crp);
			break;
		case 7:
			rp = left_square(crp);
		}
		if(rp && !square_contains_friend(rp) && ON_BOARD(rp->number)) {
			move_found = TRUE;
			ep = square_contains_enemy(rp);
		}
		break;
	}

	if(move_found && rp) {
		do_emote(ch, "leaves the room.", 0);
		char_from_room(ch);
		char_to_room(ch, rp->number);
		do_emote(ch, "has arrived.", 0);

		if(ep) {
			if(side)
				switch(number(0,3)) {
				case 0:
					do_emote(ch, "grins evilly and says, 'ONLY EVIL shall rule!'", 0);
					break;
				case 1:
					do_emote(ch, "leers cruelly and says, 'You will die now!'", 0);
					break;
				case 2:
					do_emote(ch, "issues a bloodcurdling scream.", 0);
					break;
				case 3:
					do_emote(ch, "glares with black anger.", 0);
				}
			else
				switch(number(0,3)) {
				case 0:
					do_emote(ch, "glows an even brighter pristine white.", 0);
					break;
				case 1:
					do_emote(ch, "chants a prayer and begins battle.", 0);
					break;
				case 2:
					do_emote(ch, "says, 'Black shall lose!", 0);
					break;
				case 3:
					do_emote(ch, "shouts, 'For the Flame! The Flame!'", 0);
				}
			hit(ch, ep, TYPE_UNDEFINED);
		}
		side = (side + 1) % 2;
		return TRUE;
	}
	return FALSE;
}
MOBSPECIAL_FUNC(AcidBlob) {
	struct obj_data* i;

	if(cmd || !AWAKE(ch)) {
		return(FALSE);
	}

	for(i = real_roomp(ch->in_room)->contents; i; i = i->next_content) {
		if(IS_SET(i->obj_flags.wear_flags, ITEM_TAKE) && !strncmp(i->name, "corpse", 6)) {
			act("$n destroys some trash.", FALSE, ch, 0, 0, TO_ROOM);

			obj_from_room(i);
			extract_obj(i);
			return(TRUE);
		}
	}
	return(FALSE);
}

MOBSPECIAL_FUNC(death_knight) {

	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(number(0,1)) {
		return(fighter(mob, cmd, arg, mob, type));
	}
	else {
		return(magic_user(mob, cmd, arg, mob, type));
	}
}

MOBSPECIAL_FUNC(acid_monster) {
	if(cmd) {
		return(FALSE);
	}

	if(ch->specials.fighting && number(0,2)) {
		act("You spit a stream of acid at $N!",FALSE,ch,0,ch->specials.fighting,TO_CHAR);
		act("$n spits a stream of acid at $N!",FALSE,ch,0,ch->specials.fighting,TO_NOTVICT);
		act("$n spits a stream of acid at you!",FALSE,ch,0,ch->specials.fighting,TO_VICT);
		spell_acid_breath(GetMaxLevel(ch),ch,ch->specials.fighting,0);
		return(TRUE);
	}

	return(FALSE);
}
MOBSPECIAL_FUNC(avatar_celestian) {

	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(number(0,1))   {
		return(fighter(mob, cmd, arg, mob, type));
	}
	else   {
		return(magic_user_imp(mob, cmd, arg, mob, type));
	}

}


MOBSPECIAL_FUNC(baby_bear) {
	struct char_data* t;
	struct room_data* rp;

	if(cmd) {
		return(FALSE);
	}

	if(ch->specials.fighting)  {
		command_interpreter(ch,"scream");
		rp = real_roomp(ch->in_room);
		if(!rp) {
			return(FALSE);
		}

		for(t=rp->people; t ; t=t->next_in_room) {
			if(GET_POS(t) == POSITION_SLEEPING)
				if(number(0,1)) {
					do_wake(t,"",0);
				}
		}
	}
	return(FALSE);
}

#define TimnusRoom 22602
#define TIMNUSNORTHLIMIT 30
#define TIMNUSWESTLIMIT 9

MOBSPECIAL_FUNC(timnus) {
	/* north = 1 */
	/* west  = 4 */

	struct char_data* vict;
	byte lspell;

	if(cmd) {
		if(cmd == CMD_NORTH && ch->in_room == TimnusRoom) {
			if((TIMNUSNORTHLIMIT < GetMaxLevel(ch)) &&
					(GetMaxLevel(ch) < IMMORTALE)) {
				if(!check_soundproof(ch)) {
					act("$n tells you 'Thou art not pure enough of heart.'", TRUE,
						mob, 0, ch, TO_VICT);
				}
				act("$n grins evilly.", TRUE, mob, 0, ch, TO_VICT);
				return TRUE;
			}
		}
		else if(cmd == CMD_WEST && ch->in_room == TimnusRoom) {
			if((TIMNUSWESTLIMIT < GetMaxLevel(ch)) &&
					(GetMaxLevel(ch) < IMMORTALE)) {
				if(!check_soundproof(ch)) {
					act("$n tells you 'Thou art not pure enough of heart.'", TRUE,
						mob, 0, ch, TO_VICT);
				}
				act("$n grins evilly.", TRUE, mob, 0, ch, TO_VICT);
				return(TRUE);
			}
		}
		return(FALSE);
	}
	else { /* end of if(cmd) */
		if(!IS_PC(ch)) {
			if(ch->specials.fighting) {
				if((GET_POS(ch) < POSITION_FIGHTING) &&
						(GET_POS(ch) > POSITION_STUNNED)) {
					StandUp(ch);
				}
				else {
					if(check_soundproof(ch) || check_nomagic(ch,0,0)) {
						MakeNiftyAttack(ch);
					}
					else {
						vict = ch->specials.fighting;
						if(!vict) {
							vict = FindVictim(ch);
						}
						if(!vict) {
							return(FALSE);
						}

						/* globo anti-magia addosso: ogni incantesimo svanirebbe, meglio non provarci */
						if(npc_own_anti_magic(ch)) {
							MakeNiftyAttack(ch);
							return false;
						}

						lspell = number(0,GetMaxLevel(ch));
						if(!IS_PC(ch)) {
							lspell += GetMaxLevel(ch)/5;
						}
						lspell = MIN(GetMaxLevel(ch), lspell);

						if(lspell < 1) {
							lspell = 1;
						}

						if(IS_AFFECTED(ch, AFF_BLIND) && (lspell > 15)) {
							act("$n utters the words 'Let me see the light!'",
								TRUE, ch, 0, 0, TO_ROOM);
							cast_cure_blind(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,ch,0);
							return(FALSE);
						}

						if(GET_MOVE(ch) < 0) {
							act("$n pulls a glass of lemonade out of thin air.  How refreshing.",
								1,ch,0,0,TO_ROOM);
							cast_refresh(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,ch,0);
							return(FALSE);
						}

						if(!(IS_AFFECTED(ch,AFF_FIRESHIELD)) && (lspell > 39)) {
							act("$n utters the words 'FLAME ON!!!'",1,ch,0,0,TO_ROOM);
							cast_fireshield(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,ch,0);
							return(FALSE);
						}

						if(!HasActiveSanctuary(ch) && (lspell > 25)) {
							act("$n utters the words 'Don't you just hate it when I do this?'",1,ch,0,0,TO_ROOM);
							cast_sanctuary(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,ch,0);
							return(FALSE);
						}

						if((HasActiveSanctuary(vict) && (lspell > 25)) &&
								(GetMaxLevel(ch) >= GetMaxLevel(vict))) {
							act("$n utters the words 'Do unto others as you'd have them "
								"do unto you...'", TRUE, ch, 0, 0, TO_ROOM);
							cast_dispel_magic(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,vict,0);
							return(FALSE);
						}

						if(((IS_AFFECTED(vict, AFF_FIRESHIELD)) && (lspell > 25)) &&
								(GetMaxLevel(ch) >= GetMaxLevel(vict))) {
							act("$n utters the words 'Do unto others as you'd have them "
								"do unto you...'", TRUE, ch, 0, 0, TO_ROOM);
							cast_dispel_magic(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,vict,0);
							return(FALSE);
						}

						if(lspell > 40) {
							act("$n utters the words 'Here's a penny, go buy a brain, "
								"and give me the change'", TRUE, ch, 0, 0, TO_ROOM);
							cast_feeblemind(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,vict,0);
							return(FALSE);
						}
						/* well, spells failed or not needed, let's kick someone :) */

						FighterMove(ch);
						return(FALSE);
					}
				}
			}
		}
	}
	return FALSE;
}


MOBSPECIAL_FUNC(winger) {
	struct char_data* vict;

	if(cmd) {
		return(FALSE);
	}

	if(check_soundproof(ch)) {
		return(FALSE);
	}

	if(check_nomagic(ch, 0, 0))  {
		return(FALSE);
	}

	/* globo anti-magia addosso: ogni incantesimo svanirebbe, meglio non provarci */
	if(npc_own_anti_magic(ch)) {
		return false;
	}

	if(IS_AFFECTED(ch, AFF_PARALYSIS)) {
		return(FALSE);
	}

	if(ch->specials.fighting) {
		vict = ch->specials.fighting;

		if(!vict) {
			vict = FindVictim(ch);
		}

		if(!vict) {
			return(FALSE);
		}

		if(IS_AFFECTED(vict,AFF_FLYING)) {
			act("$n utters the words 'Instant Wing Remover!'.",1, ch, 0, 0, TO_ROOM);
			cast_dispel_magic(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			return(TRUE);
		}
		else {
			/* As per request of Alfred, if we are fighting and they aren't  */
			/* affected by fly, then eek, we flee! */
			do_flee(ch,"",0);
			return(TRUE);
		}
	}
	return(FALSE);
}

#define STRAHD_ZOMBIE 30000
MOBSPECIAL_FUNC(strahd_zombie) {
	struct char_data* mobtmp;
	if(cmd) {
		return(FALSE);
	}

	if(ch->specials.fighting) {
		if((GET_POS(ch) < POSITION_FIGHTING) && (GET_POS(ch) > POSITION_STUNNED)) {
			StandUp(ch);
		}

		switch(number(0,4)) {
		case 1:
			return(shadow(ch,cmd,arg,mob,type));
		case 2: {
			if(number(0,1)) {
				mobtmp = read_mobile(real_mobile(STRAHD_ZOMBIE),REAL);
				char_to_room(mobtmp, ch->in_room);
				act("A body part falls from $n and forms into $N!", FALSE, ch, 0, mobtmp, TO_ROOM);
				/* avoid same name fighting */
				if(GET_NAME(ch)!=GET_NAME(ch->specials.fighting)) {
					const std::string killcmd = std::string("kill ") + GET_NAME(ch->specials.fighting);
					command_interpreter(mobtmp, killcmd.c_str());
				}
			}
			return(TRUE);
		}
		break;
		case 3 :
			return(wraith(ch,cmd,arg,mob,type));
			break;
		default:
			return(shadow(ch,cmd,arg,mob,type));
			break;
		} /* end switch */

	} /* end was fighting */

	return(FALSE);
} /* end zombie */


#define SUN_SWORD_RAVENLOFT  30750
#define MAX_SUN_SWORDS             3                /* to limit the number of sun swords */
#define HOLY_ITEM_RAVENLOFT  30751
#define STRAHD_VAMPIRE       30113        /* mob number of strahd */
#define STRAHD_RELOCATE_ROOM 30008      /* room to put second strahd */
MOBSPECIAL_FUNC(strahd_vampire) {
	struct char_data* mobtmp;
	static struct char_data* tmp;
	struct obj_data*  target_obj ;
	int i,r_num,iVNum,hasitem=FALSE;
	static int location = -1;
	static int vampnum = 0;

	int sun_loc[] =
	{    30041,    30085,    30088,    30025    };
	int holy_loc[] =
	{     30037,     30015,     30086     };

	/* first time he dies load another strahd at second location */
	/* and force it to hate the person that he was fighting      */

	if(type == EVENT_DEATH) {
		switch(vampnum) {
		case -1:
			vampnum = 0;
			break;
		case 0:
			vampnum++;
			mobtmp = read_mobile(real_mobile(STRAHD_VAMPIRE),REAL);
			char_to_room(mobtmp, STRAHD_RELOCATE_ROOM);
			AddHated(mobtmp,tmp);
			SetHunting(mobtmp,tmp);
			act("$n falls to the ground and crumbles into dust, a faint green "
				"shadow leaves the corpse.", FALSE, ch, 0, 0, TO_ROOM);
			act("$n summons an army of his faithful followers!", FALSE, mobtmp, 0, 0,
				TO_ROOM);
			ch = mobtmp;
			for(i = 0; i < 7; i++) {
				/* summon 7 zombies */
				mobtmp = read_mobile(real_mobile(STRAHD_ZOMBIE),REAL);
				char_to_room(mobtmp, ch->in_room);
				add_follower(mobtmp, ch);
				SET_BIT(mobtmp->specials.affected_by, AFF_CHARM);
				AddHated(mobtmp,tmp);
			}
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;

		default:
			act("$n falls to the ground and crumbles into dust, a faint sigh of relief seems to fill the castle.",
				FALSE, ch, 0, 0, TO_ROOM);
			vampnum = -1;
			return TRUE;
			break;
		} /* end switch */
	}
	else { /* end event DEATH */
		if(vampnum == -1) { /* fix this if the vamp is loaded and we are not dead */
			vampnum = 0;
		}
	}


	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(ch->specials.fighting) {
		tmp = ch->specials.fighting;

		switch(number(0,5)) {
		case 1:
		case 2:
			return(magic_user(mob,cmd,arg,mob,type));
			break;
		case 3:
			/* drain one level, check for sun or holy item here before doing! */

			if(tmp->equipment[WIELD]) {
				iVNum = (tmp->equipment[WIELD]->item_number >= 0) ?
						obj_index[tmp->equipment[WIELD]->item_number].iVNum : 0;
				if(iVNum == SUN_SWORD_RAVENLOFT) {
					hasitem = TRUE;
				}
			} /* end wielding */

			if(tmp->equipment[HOLD]) {
				iVNum = (tmp->equipment[HOLD]->item_number >= 0) ?
						obj_index[tmp->equipment[HOLD]->item_number].iVNum : 0;
				if(iVNum == HOLY_ITEM_RAVENLOFT) {
					hasitem = TRUE;
				}
			} /* end holding */

			if(hasitem) {
				act("$n tries to bite $N, but is repelled by some powerful force!", FALSE, ch, 0, tmp, TO_ROOM);
				return(TRUE);
			}
			/* wel'p they screwed up and didn't have either the sun sword */
			/* or the holy symbol, lets drain'em one level! */

			if(GetMaxLevel(tmp) <=1) {
				mudlog(LOG_CHECK, "Strahd tried to drain char below level 1");
			}
			else {
				act("$N bites you hard, OUCH!!!", FALSE, tmp, 0, ch, TO_CHAR);
				act("$n bites $N who looks drained and weak!", FALSE, ch, 0, tmp,
					TO_ROOM);
				drop_level(tmp,BestClassBIT(tmp),FALSE);
				set_title(tmp);
				do_save(tmp,"",0);
			} /* else GetMaxLevel */
			break;

		/* summon up Strahd Zombie and order it to protect and kill */
		default:
			tmp =ch->specials.fighting;
			mobtmp = read_mobile(real_mobile(STRAHD_ZOMBIE),REAL);
			char_to_room(mobtmp, ch->in_room);
			add_follower(mobtmp, ch);
			SET_BIT(mobtmp->specials.affected_by, AFF_CHARM);
			act("$n summons one of his faithful followers, $N!", FALSE, ch, 0,
				mobtmp, TO_ROOM);
			do_order(ch, "followers guard on", 0);
			const std::string ordercmd = std::string("followers kill ") + GET_NAME(tmp);
			do_order(ch, ordercmd.c_str(), 0);
			return(TRUE);
			break;
		} /* end switch */
	} /* end isfighting? */

	if(!ch->specials.fighting) {
		/* is the holy symbol in game? */
		if(location == -1) {
			if((target_obj = get_obj_vis_world(ch, "baabaabowie", nullptr)) &&
					target_obj->in_room != NOWHERE) {
				/* items already loaded! */
				location = target_obj->in_room;
				return FALSE;
			}
			else if(vampnum == 0) {
				/* item was not found, lets load up the items and randomise the */
				/* locations!                                                   */

				mudlog(LOG_CHECK, "Loading Ravenloft random location items.");
				/* place sun sword ... */
				/*        if (obj_index[SUN_SWORD_RAVENLOFT].number < MAX_SUN_SWORDS) */

				if((r_num = real_object(SUN_SWORD_RAVENLOFT)) >= 0) {
					target_obj = read_object(r_num, REAL);
					obj_to_room(target_obj,sun_loc[number(0,3)]);
				}

				/* place holy symbol */
				if((r_num = real_object(HOLY_ITEM_RAVENLOFT)) >= 0) {
					target_obj = read_object(r_num, REAL);
					obj_to_room(target_obj,holy_loc[number(0,2)]);
				}

				return(FALSE);
			} /* end loading items random rooms */
		} /* location != -1 */
	} /* end not fighting */
	return(magic_user(mob,cmd,arg,mob,type));
} /* end strahd */

/* Ritratto di Lorelai (Invisible Kingdom): artifact, indossabile da tutti.
 * Chi lo porta addosso non subisce il level drop della banshee di Lorelai. */
#define PORTRAIT_LORELAI_IK  18458

/* true se la vittima ha addosso, in qualunque slot, un oggetto il cui iVNum
 * compare in wards (lista terminata da -1). */
static bool victim_wears_ward(struct char_data* victim, const int* wards) {
	for(int slot = 0; slot < MAX_WEAR; slot++) {
		struct obj_data* obj = victim->equipment[slot];
		if(!obj || obj->item_number < 0) {
			continue;
		}
		const int iVNum = obj_index[obj->item_number].iVNum;
		for(const int* w = wards; *w != -1; w++) {
			if(iVNum == *w) {
				return true;
			}
		}
	}
	return false;
}

/* Corpo comune delle banshee. Il level drop e' inibito se la vittima indossa
 * uno degli oggetti in wards; in quel caso alla stanza va refuse_msg. */
static int banshee_common(struct char_data* ch, int cmd, const char* arg, struct char_data* mob, int type, const int* wards, const char* refuse_msg) {
	struct char_data* tmp;

	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(ch->specials.fighting && (ch->specials.fighting->in_room == ch->in_room)) {
		if(IS_DARK(ch->in_room)) {
			for(tmp = real_roomp(ch->in_room)->people; tmp; tmp = tmp->next_in_room) {
				if(tmp == ch || IS_IMMORTAL(tmp)) {
					continue;
				}
				act("$n wails loudly draining the life from your body!", TRUE, ch, 0, 0, TO_ROOM);
			}
		} else if(number(0,1)) {
			return(magic_user(mob,cmd,arg,mob,type));
		} else {
			tmp = ch->specials.fighting;
			if(victim_wears_ward(tmp, wards)) {
				act(refuse_msg, FALSE, ch, 0, tmp, TO_ROOM);
				return(FALSE);
			}
			if(GetMaxLevel(tmp) <= 1) {
				mudlog(LOG_CHECK, "Banshee tried to drain char below level 1");
			} else {
				act("$n bites $N who looks drained!", FALSE, ch, 0, tmp, TO_ROOM);
				act("$n bites you hard!", FALSE, ch, 0, tmp, TO_CHAR);
				drop_level(tmp,BestClassBIT(tmp),FALSE);
			}
			set_title(tmp);
			do_save(tmp,"",0);
		}
	}

	return(FALSE);
} /* end banshee_common */

/* Banshee di Ravenloft: protetta dalla Holy Item (la spada del sole e' per Strahd). */
MOBSPECIAL_FUNC(banshee) {
	static const int wards_ravenloft[] = { HOLY_ITEM_RAVENLOFT, -1 };
	return(banshee_common(ch, cmd, arg, mob, type, wards_ravenloft,
		"$n tries to bite $N, but is repelled by some powerful force!"));
} /* end banshee */


MOBSPECIAL_FUNC(mad_gertruda) {
	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(ch->specials.fighting &&
			(ch->specials.fighting->in_room == ch->in_room)) {
		return(fighter(mob, cmd, arg, mob, type));
	}
	return(FALSE);
}

MOBSPECIAL_FUNC(mad_cyrus) {
	if(cmd) {
		return(FALSE);
	}
	if(!AWAKE(mob)) {
		return(FALSE);
	}

	if(ch->specials.fighting &&
			(ch->specials.fighting->in_room == ch->in_room)) {
		return(fighter(mob, cmd, arg, mob, type));
	}
	return(FALSE);
}

#define IRON_DIR_STOP  EAST
#define IRON_ROOM_STOP 30078
MOBSPECIAL_FUNC(raven_iron_golem) {
	struct char_data* v;

	if(!AWAKE(ch)) {
		return(FALSE);
	}

	if(cmd == IRON_DIR_STOP && ch->in_room == IRON_ROOM_STOP) {
		return(CheckForBlockedMove(ch,cmd,arg,IRON_ROOM_STOP,IRON_DIR_STOP,0));
	}
	if(cmd) {
		return(FALSE);
	}

	if(ch->specials.fighting &&
			(ch->specials.fighting->in_room == ch->in_room)) {
		if(number(0,1)) {

			act("$n belows out a gout of green gas!",TRUE,ch,0,0,TO_ROOM);
			for(v = real_roomp(ch->in_room)->people; v; v = v->next_in_room) {
				if(ch != v && !IS_IMMORTAL(v)) {
					act("The green gas fills your lungs!.",FALSE,v,0,0,TO_CHAR);
					cast_sleep(GetMaxLevel(ch),v,"",SPELL_TYPE_SPELL, v, 0);
				}
			}            /* end for */
			return(TRUE);
		}
		else {
			return(fighter(mob, cmd, arg, mob, type));
		}
	}

	return(FALSE);
}


#if EGO_BLADE

OBJSPECIAL_FUNC(EvilBlade) {

	struct obj_data* xobj, *blade;
	struct char_data* joe, *holder;
	struct char_data* lowjoe = 0;
	char arg1[128], buf[250];

	if(type != EVENT_COMMAND) {
		return(FALSE);
	}

	if(IS_IMMORTAL(ch)) {
		return(FALSE);
	}
	if(!real_roomp(ch->in_room)) {
		return(FALSE);
	}

	for(xobj = real_roomp(ch->in_room)->contents; xobj ; xobj = xobj->next_content) {
		if(xobj->item_number >= 0 &&
				obj_index[xobj->item_number].func == reinterpret_cast<genericspecial_func>(EvilBlade)) {
			/* I am on the floor */
			for(joe = real_roomp(ch->in_room)->people; joe ; joe = joe->next_in_room) {
				if((GET_ALIGNMENT(joe) <= -400) && (!IS_IMMORTAL(joe))) {
					if(lowjoe) {
						if(GET_ALIGNMENT(joe) < GET_ALIGNMENT(lowjoe)) {
							lowjoe = joe;
						}
					}
					else {
						lowjoe = joe;
					}
				}
			}
			if(lowjoe) {
				if(CAN_GET_OBJ(lowjoe, xobj)) {
					obj_from_room(xobj);
					obj_to_char(xobj,lowjoe);

					snprintf(buf, sizeof(buf),"%s leaps into your hands!\n\r",xobj->short_description);
					send_to_char(buf,lowjoe);

					snprintf(buf, sizeof(buf),"%s jumps from the floor and leaps into %s's hands!\n\r",
							xobj->short_description,GET_NAME(lowjoe));
					act(buf,FALSE, lowjoe, 0, 0, TO_ROOM);

					if(!EgoBladeSave(lowjoe)) {
						if(!lowjoe->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you to wield it!\n\r",xobj->short_description);
							send_to_char(buf,lowjoe);
							wear(lowjoe, xobj, 12);
							return(FALSE);
						}
						else {
							snprintf(buf, sizeof(buf),"You can feel %s attept to make you wield it.\n\r",
									xobj->short_description);
							send_to_char(buf,lowjoe);
							return(FALSE);
						}
					}
				}
			}
		}
	}
	for(holder = real_roomp(ch->in_room)->people; holder ;
			holder = holder->next_in_room) {
		for(xobj = holder->carrying; xobj ; xobj = xobj->next_content) {
			if(xobj->item_number >= 0 && obj_index[xobj->item_number].func &&
					obj_index[xobj->item_number].func != reinterpret_cast<genericspecial_func>(board)) {
				/*held*/
				if(holder->equipment[WIELD]) {
					if((!EgoBladeSave(holder)) && (!EgoBladeSave(holder))) {
						snprintf(buf, sizeof(buf),"%s gets pissed off that you are wielding another weapon!\n\r",
								xobj->short_description);
						send_to_char(buf,holder);
						snprintf(buf, sizeof(buf),"%s knocks %s out of your hands!!\n\r",xobj->short_description,
								holder->equipment[WIELD]->short_description);
						send_to_char(buf,holder);
						blade = unequip_char(holder,WIELD);
						if(blade) {
							obj_to_room(blade,holder->in_room);
						}
						if(!holder->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you to wield it!\n\r",
									xobj->short_description);
							send_to_char(buf,holder);
							wear(holder, xobj, 12);
							return(FALSE);
						}
					}
				}
				if(!EgoBladeSave(holder)) {
					if(!EgoBladeSave(holder)) {
						if(!holder->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you yto wield it!\n\r",
									xobj->short_description);
							send_to_char(buf,holder);
							wear(holder, xobj, 12);
							return(FALSE);
						}
					}
				}
				if(affected_by_spell(holder,SPELL_CHARM_PERSON)) {
					affect_from_char(holder,SPELL_CHARM_PERSON);
					snprintf(buf, sizeof(buf),"Due to the %s, you feel less enthused about your master.\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}
			}
		}
		if(holder->equipment[WIELD]) {
			if(holder->equipment[WIELD]->item_number >= 0 &&
					obj_index[holder->equipment[WIELD]->item_number].func &&
					obj_index[holder->equipment[WIELD]->item_number].func != reinterpret_cast<genericspecial_func>(board)) {
				/*YES! I am being held!*/
				xobj = holder->equipment[WIELD];
				if(affected_by_spell(holder,SPELL_CHARM_PERSON)) {
					affect_from_char(holder,SPELL_CHARM_PERSON);
					snprintf(buf, sizeof(buf),"Due to the %s, you feel less enthused about your master.\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}
				if(holder->specials.fighting) {
					snprintf(buf, sizeof(buf),"%s almost sings in your hand!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
					snprintf(buf, sizeof(buf),"You can hear $n's %s almost sing with joy!",xobj->short_description);
					act(buf,FALSE, holder, 0, 0, TO_ROOM);
					if((holder == ch) && (cmd == CMD_FLEE)) {
						if(EgoBladeSave(ch) && EgoBladeSave(ch)) {
							snprintf(buf, sizeof(buf),"You can feel %s attempt to stay in the fight!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							return(FALSE);
						}
						else {
							snprintf(buf, sizeof(buf),"%s laughs at your attempt to flee from a fight!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
									xobj->short_description);
							act(buf,FALSE, ch, 0, 0, TO_ROOM);
							GET_HIT(ch) -= 25;
							alter_hit(ch,0);
							if(GET_HIT(ch) < 0) {
								GET_HIT(ch) = 0;
								alter_hit(ch,0);
								GET_POS(ch) = POSITION_STUNNED;
							}
							return(TRUE);
						}
					}
				}
				if((cmd == CMD_REMOVE) && (holder == ch)) {
					one_argument(arg, arg1);
					if(strcmp(arg1,"all") == 0) {
						if(!EgoBladeSave(ch)) {
							snprintf(buf, sizeof(buf),"%s laughs at your attempt remove it!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
									xobj->short_description);
							act(buf,FALSE, ch, 0, 0, TO_ROOM);

							GET_HIT(ch) -= 25;
							alter_hit(ch,0);
							if(GET_HIT(ch) < 0) {
								GET_HIT(ch) = 0;
								alter_hit(ch,0);
								GET_POS(ch) = POSITION_STUNNED;
							}
							return(TRUE);
						}
						else {
							snprintf(buf, sizeof(buf),"You can feel %s attempt to stay wielded!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							return(FALSE);
						}
					}
					else {
						if(isname(arg1,xobj->name)) {
							if(!EgoBladeSave(ch)) {
								snprintf(buf, sizeof(buf),"%s laughs at your attempt to remove it!\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
										xobj->short_description);
								act(buf,FALSE, ch, 0, 0, TO_ROOM);

								GET_HIT(ch) -= 25;
								alter_hit(ch,0);
								if(GET_HIT(ch) < 0) {
									GET_HIT(ch) = 0;
									alter_hit(ch,0);
									GET_POS(ch) = POSITION_STUNNED;
								}
								return(TRUE);
							}
							else {
								snprintf(buf, sizeof(buf),"You can feel %s attempt to stay wielded!\n\r",xobj->short_description);
								send_to_char(buf,ch);
								return(FALSE);
							}
						}
					}
				}
				for(joe = real_roomp(holder->in_room)->people; joe ;
						joe = joe->next_in_room) {
					if((GET_ALIGNMENT(joe) >= 500) &&
							(IS_MOB(joe)) && (CAN_SEE(holder,joe)) && (holder != joe)) {
						if(lowjoe) {
							if(GET_ALIGNMENT(joe) > GET_ALIGNMENT(lowjoe)) {
								lowjoe = joe;
							}
						}
						else {
							lowjoe = joe;
						}
					}
				}
				if(lowjoe) {
					if(!EgoBladeSave(holder)) {
						if(GET_POS(holder) != POSITION_STANDING) {
							snprintf(buf, sizeof(buf),"%s yanks you yo your feet!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							GET_POS(holder) = POSITION_STANDING;
						}
						snprintf(buf, sizeof(buf),"%s leaps out of control!!\n\r",
								xobj->short_description);
						send_to_char(buf,holder);
						snprintf(buf, sizeof(buf),"%s jumps for $n's neck!",xobj->short_description);
						act(buf,FALSE, lowjoe, 0, 0, TO_ROOM);
						do_hit(holder,lowjoe->player.name, 0);
						return(TRUE);
					}
					else {
						return(FALSE);
					}
				}
				if((cmd == CMD_HIT) && (holder == ch)) {
					snprintf(buf, sizeof(buf),"%s almost sings in your hands!!\n\r",
							xobj->short_description);
					send_to_char(buf,ch);
					snprintf(buf, sizeof(buf),"You can hear $n's %s almost sing with joy!",
							xobj->short_description);

					act(buf,FALSE, ch, 0, 0, TO_ROOM);
					return(FALSE);
				}
			}
		}
	}
	return(FALSE);
}

OBJSPECIAL_FUNC(GoodBlade) {
	struct obj_data* xobj, *blade;
	struct char_data* joe, *holder;
	struct char_data* lowjoe = 0;
	char arg1[128], buf[250];

	if(type != EVENT_COMMAND) {
		return(FALSE);
	}

	return(FALSE); /* disabled */

	if(IS_IMMORTAL(ch)) {
		return(FALSE);
	}
	if(!real_roomp(ch->in_room)) {
		return(FALSE);
	}

	for(xobj = real_roomp(ch->in_room)->contents;
			xobj ; xobj = xobj->next_content) {
		if(xobj->item_number >= 0 &&
				obj_index[xobj->item_number].func == reinterpret_cast<genericspecial_func>(GoodBlade)) {
			/* I am on the floor */
			for(joe = real_roomp(ch->in_room)->people; joe ;
					joe = joe->next_in_room) {
				if((GET_ALIGNMENT(joe) >= 350) && (!IS_IMMORTAL(joe))) {
					if(lowjoe) {
						if(GET_ALIGNMENT(joe) > GET_ALIGNMENT(lowjoe)) {
							lowjoe = joe;
						}
					}
					else {
						lowjoe = joe;
					}
				}
			}
			if(lowjoe) {
				if(CAN_GET_OBJ(lowjoe, xobj)) {
					obj_from_room(xobj);
					obj_to_char(xobj,lowjoe);

					snprintf(buf, sizeof(buf),"%s leaps into your hands!\n\r",xobj->short_description);
					send_to_char(buf,lowjoe);

					snprintf(buf, sizeof(buf),"%s jumps from the floor and leaps into %s's hands!\n\r",
							xobj->short_description,GET_NAME(lowjoe));
					act(buf,FALSE, lowjoe, 0, 0, TO_ROOM);

					if(!EgoBladeSave(lowjoe)) {
						if(!lowjoe->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you to wield it!\n\r",xobj->short_description);
							send_to_char(buf,lowjoe);
							wear(lowjoe, xobj, 12);
							return(FALSE);
						}
						else {
							snprintf(buf, sizeof(buf),"You can feel %s attept to make you wield it.\n\r",
									xobj->short_description);
							send_to_char(buf,lowjoe);
							return(FALSE);
						}
					}
				}
			}
		}
	}
	for(holder = real_roomp(ch->in_room)->people; holder ;
			holder = holder->next_in_room) {
		for(xobj = holder->carrying; xobj ; xobj = xobj->next_content) {
			if(xobj->item_number >= 0 && obj_index[xobj->item_number].func &&
					reinterpret_cast<void*>(obj_index[xobj->item_number].func) != reinterpret_cast<void*>(board)) {
				/*held*/
				if(holder->equipment[WIELD]) {
					if((!EgoBladeSave(holder)) && (!EgoBladeSave(holder))) {
						snprintf(buf, sizeof(buf),"%s gets pissed off that you are wielding another weapon!\n\r",
								xobj->short_description);
						send_to_char(buf,holder);
						snprintf(buf, sizeof(buf),"%s knocks %s out of your hands!!\n\r",xobj->short_description,
								holder->equipment[WIELD]->short_description);
						send_to_char(buf,holder);
						blade = unequip_char(holder,WIELD);
						if(blade) {
							obj_to_room(blade,holder->in_room);
						}
						if(!holder->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you to wield it!\n\r",
									xobj->short_description);
							send_to_char(buf,holder);
							wear(holder, xobj, 12);
							return(FALSE);
						}
					}
				}
				if(!EgoBladeSave(holder)) {
					if(!EgoBladeSave(holder)) {
						if(!holder->equipment[WIELD]) {
							snprintf(buf, sizeof(buf),"%s forces you yto wield it!\n\r",
									xobj->short_description);
							send_to_char(buf,holder);
							wear(holder, xobj, 12);
							return(FALSE);
						}
					}
				}
				if(affected_by_spell(holder,SPELL_CHARM_PERSON)) {
					affect_from_char(holder,SPELL_CHARM_PERSON);
					snprintf(buf, sizeof(buf),"Due to the effects of %s, you feel less enthused about your master.\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}
			}
		}
		if(holder->equipment[WIELD]) {
			if(holder->equipment[WIELD]->item_number >= 0 &&
					obj_index[holder->equipment[WIELD]->item_number].func &&
					reinterpret_cast<void*>(obj_index[holder->equipment[WIELD]->item_number].func) != reinterpret_cast<void*>(board)) {
				/*YES! I am being held!*/
				xobj = holder->equipment[WIELD];

				/* remove charm */
				if(affected_by_spell(holder,SPELL_CHARM_PERSON)) {
					affect_from_char(holder,SPELL_CHARM_PERSON);
					snprintf(buf, sizeof(buf),"Due to the effects of %s, you feel less enthused about your master.\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}

				/* remove blindness */
				if(affected_by_spell(holder,SPELL_BLINDNESS)) {
					affect_from_char(holder,SPELL_BLINDNESS);
					snprintf(buf, sizeof(buf),"%s hums in your hands, you can see!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}

				/* remove chill touch */
				if(affected_by_spell(holder,SPELL_CHILL_TOUCH)) {
					affect_from_char(holder,SPELL_CHILL_TOUCH);
					snprintf(buf, sizeof(buf),"%s hums in your hands, you feel warm again!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}


				/* remove slow */
				if(affected_by_spell(holder,SPELL_SLOW)) {
					affect_from_char(holder,SPELL_SLOW);
					snprintf(buf, sizeof(buf),"%s hums in your hands, you feel yourself speed back up!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}

				/* remove poison */
				if(affected_by_spell(holder,SPELL_POISON)) {
					affect_from_char(holder,SPELL_POISON);
					snprintf(buf, sizeof(buf),"%s hums in your hands, the sick feeling fades!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
				}

				/* wielder is hurt, heal them */
				if((number(1,101) > 90) && GET_HIT(holder) < GET_MAX_HIT(holder)/2) {
					act("You get a gentle warm pulse from $p, you feel MUCH better!",FALSE,holder,xobj,0,TO_CHAR);
					act("$n smiles as $p pulses in $s hands!",FALSE,holder,xobj,0,TO_ROOM);
					GET_HIT(holder) = (GET_MAX_HIT(holder)-number(1,10));
					alter_hit(holder,0);
					return(FALSE);
				}

				if(holder->specials.fighting) {
					snprintf(buf, sizeof(buf),"%s almost sings in your hand!\n\r",
							xobj->short_description);
					send_to_char(buf,holder);
					snprintf(buf, sizeof(buf),"You can hear %s almost sing with joy in $n's hands!",xobj->short_description);
					act(buf,FALSE, holder, 0, 0, TO_ROOM);
					if((holder == ch) && (cmd == CMD_FLEE)) {
						if(EgoBladeSave(ch) && EgoBladeSave(ch)) {
							snprintf(buf, sizeof(buf),"You can feel %s attempt to stay in the fight!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							return(FALSE);
						}
						else {
							snprintf(buf, sizeof(buf),"%s laughs at your attempt to flee from a fight!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
									xobj->short_description);
							act(buf,FALSE, ch, 0, 0, TO_ROOM);
							GET_HIT(ch) -= 10;
							alter_hit(ch,0);
							if(GET_HIT(ch) < 0) {
								GET_HIT(ch) = 0;
								alter_hit(ch,0);
								GET_POS(ch) = POSITION_STUNNED;
							}
							return(TRUE);
						}
					}
				}
				if((cmd == CMD_REMOVE) && (holder == ch)) {
					one_argument(arg, arg1);
					if(strcmp(arg1,"all") == 0) {
						if(!EgoBladeSave(ch)) {
							snprintf(buf, sizeof(buf),"%s laughs at your attempt remove it!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
									xobj->short_description);
							act(buf,FALSE, ch, 0, 0, TO_ROOM);

							GET_HIT(ch) -= 10;
							alter_hit(ch,0);
							if(GET_HIT(ch) < 0) {
								GET_HIT(ch) = 0;
								alter_hit(ch,0);
								GET_POS(ch) = POSITION_STUNNED;
							}
							return(TRUE);
						}
						else {
							snprintf(buf, sizeof(buf),"You can feel %s attempt to stay wielded!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							return(FALSE);
						}
					}
					else {
						if(isname(arg1,xobj->name)) {
							if(!EgoBladeSave(ch)) {
								snprintf(buf, sizeof(buf),"%s laughs at your attempt to remove it!\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"%s gives you a little warning...\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"%s twists around and smacks you!\n\r",
										xobj->short_description);
								send_to_char(buf,ch);
								snprintf(buf, sizeof(buf),"Wow! $n's %s just whipped around and smacked $m one!",
										xobj->short_description);
								act(buf,FALSE, ch, 0, 0, TO_ROOM);

								GET_HIT(ch) -= 10;
								alter_hit(ch,0);
								if(GET_HIT(ch) < 0) {
									GET_HIT(ch) = 0;
									alter_hit(ch,0);
									GET_POS(ch) = POSITION_STUNNED;
								}
								return(TRUE);
							}
							else {
								snprintf(buf, sizeof(buf),"You can feel %s attempt to stay wielded!\n\r",xobj->short_description);
								send_to_char(buf,ch);
								return(FALSE);
							}
						}
					}
				}
				for(joe = real_roomp(holder->in_room)->people; joe ;
						joe = joe->next_in_room) {
					if((GET_ALIGNMENT(joe) <=-350) &&
							(IS_MOB(joe)) && (CAN_SEE(holder,joe)) && (holder != joe)) {
						if(lowjoe) {
							if(GET_ALIGNMENT(joe) < GET_ALIGNMENT(lowjoe)) {
								lowjoe = joe;
							}
						}
						else {
							lowjoe = joe;
						}
					}
				}
				if(lowjoe) {
					if(!EgoBladeSave(holder)) {
						if(GET_POS(holder) != POSITION_STANDING) {
							snprintf(buf, sizeof(buf),"%s yanks you yo your feet!\n\r",
									xobj->short_description);
							send_to_char(buf,ch);
							GET_POS(holder) = POSITION_STANDING;
						}
						snprintf(buf, sizeof(buf),"%s leaps out of control!!\n\r",
								xobj->short_description);
						send_to_char(buf,holder);
						snprintf(buf, sizeof(buf),"%s howls out for $n's neck!",xobj->short_description);
						act(buf,FALSE, lowjoe, 0, 0, TO_ROOM);
						do_hit(holder,lowjoe->player.name, 0);
						return(TRUE);
					}
					else {
						return(FALSE);
					}
				}
				if((cmd == CMD_HIT) && (holder == ch)) {
					snprintf(buf, sizeof(buf),"%s almost sings in your hands!!\n\r",
							xobj->short_description);
					send_to_char(buf,ch);
					snprintf(buf, sizeof(buf),"You can hear $n's %s almost sing with joy!",
							xobj->short_description);

					act(buf,FALSE, ch, 0, 0, TO_ROOM);
					return(FALSE);
				}
			}
		}
	}

	return(FALSE);
}

OBJSPECIAL_FUNC(NeutralBlade) {
	return(FALSE);
}

#endif


MOBSPECIAL_FUNC(magic_user_imp) {
	struct char_data* vict;
	byte lspell;
	char buf[254];


	if(cmd || !AWAKE(ch) || IS_AFFECTED(ch, AFF_PARALYSIS)) {
		return(FALSE);
	}

	/* might move this somewhere else later... */

	SET_BIT(ch->player.iClass, CLASS_MAGIC_USER);
	ch->player.level[MAGE_LEVEL_IND] = GetMaxLevel(ch);

	/* --- */

	if(!ch->specials.fighting && !IS_PC(ch)) {
		if(GetMaxLevel(ch) < 25) {
			return FALSE;
		}
		else {
			/* globo anti-magia addosso: niente evocazioni */
			if(npc_own_anti_magic(ch)) {
				return false;
			}
			if(!ch->desc) {
				if(Summoner(ch, cmd, arg, mob, type)) {
					return(TRUE);
				}
				else {
					if(MobCanSummonHere(ch) &&
							NumCharmedFollowersInRoom(ch) < 5 &&
							!too_many_followers(ch) && // SALVO controllo che non puo' superare un limite
							IS_SET(ch->hatefield, HATE_CHAR)) {
						act("$n utters the words 'Here boy!'.", 1, ch, 0, 0, TO_ROOM);
						cast_mon_sum7(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
						do_order(ch, "followers guard on", 0);
						return(TRUE);
					}
				}
			}
			return FALSE;
		}
	}

	if(!ch->specials.fighting) {
		return FALSE;
	}

	if(!IS_PC(ch)) {
		if(GET_POS(ch) > POSITION_STUNNED && GET_POS(ch) < POSITION_FIGHTING) {
			if(GET_HIT(ch) > GET_HIT(ch->specials.fighting) / 2) {
				StandUp(ch);
			}
			else {
				StandUp(ch);
				WAIT_STATE(ch, PULSE_VIOLENCE * 3);
				do_flee(ch, "\0", 0);
			}
			WAIT_STATE(ch, PULSE_VIOLENCE * 3);
			return(TRUE);
		} /* had to stand */
	}

	if(check_nomagic(ch, 0, 0)) {
		return(FALSE);
	}

	/* globo anti-magia addosso: ogni incantesimo svanirebbe, meglio non provarci */
	if(npc_own_anti_magic(ch)) {
		return false;
	}

	if(number(0,1))
		if(UseViolentHeldItem(ch)) {
			return(TRUE);
		}

	if(check_soundproof(ch)) {
		return(FALSE);
	}

	/* Find a dude to to evil things upon ! */
	vict = ch->specials.fighting;

	if(!vict) {
		vict = FindVictim(ch);
	}

	if(!vict) {
		return(FALSE);
	}

	lspell = number(0,GetMaxLevel(ch)); /* gen number from 0 to level */
	if(!IS_PC(ch)) {
		lspell+= GetMaxLevel(ch)/5;   /* weight it towards the upper levels of
                                     the mages range */
	}
	lspell = MIN(GetMaxLevel(ch), lspell);

	/*
	**  check your own problems:
	*/

	if(lspell < 1) {
		lspell = 1;
	}

	/* only problem I can see with this new spell casting is if the mobs name
	   is the same as the victim....  */

	if(IS_AFFECTED(ch, AFF_BLIND) && lspell > 15) {
		snprintf(buf, sizeof(buf),"'remove blind' %s",GET_NAME(ch));
		do_cast(ch,buf,0);
		return TRUE;
	}

	if(IS_AFFECTED(ch, AFF_BLIND)) {
		return(FALSE);
	}

	if(IS_AFFECTED(vict, AFF_SANCTUARY) && lspell > 10 &&
			GetMaxLevel(ch) > GetMaxLevel(vict)) {
		snprintf(buf, sizeof(buf)," 'dispel magic' %s",GET_NAME(vict));
		do_cast(ch,buf,0);
		return(FALSE);
	}

	if(IS_AFFECTED(vict, AFF_FIRESHIELD) && lspell > 10 &&
			GetMaxLevel(ch) > GetMaxLevel(vict)) {
		snprintf(buf, sizeof(buf)," 'dispel magic' %s",GET_NAME(vict));
		do_cast(ch,buf,0);
		return(FALSE);
	}

	if(!IS_PC(ch)) {
		if(GET_HIT(ch) < (GET_MAX_HIT(ch) / 4) && lspell > 28 &&
				!IS_SET(ch->specials.act, ACT_AGGRESSIVE)) {
			snprintf(buf, sizeof(buf)," 'teleport' %s",GET_NAME(ch));
			do_cast(ch,buf,0);
			return(FALSE);
		}
	}

	if(!IS_PC(ch)) {
		if(GET_HIT(ch) < (GET_MAX_HIT(ch) / 4) && lspell > 15 &&
				!IS_SET(ch->specials.act, ACT_AGGRESSIVE)) {
			snprintf(buf, sizeof(buf)," 'teleport' %s",GET_NAME(ch));
			do_cast(ch,buf,0);
			return(FALSE);
		}
	}

	if(GET_HIT(ch) > (GET_MAX_HIT(ch) / 2) &&
			!IS_SET(ch->specials.act, ACT_AGGRESSIVE) &&
			GetMaxLevel(vict) < GetMaxLevel(ch) && number(0,1)) {
		/*  Non-damaging case: */
		if(((lspell>8) && (lspell<50)) && (number(0,6)==0)) {
			snprintf(buf, sizeof(buf)," 'web' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			return TRUE;
		}

		if(((lspell>5) && (lspell<10)) && (number(0,6)==0)) {
			snprintf(buf, sizeof(buf)," 'weakness' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			return TRUE;
		}

		if(((lspell>5) && (lspell<10)) && (number(0,7)==0)) {
			snprintf(buf, sizeof(buf)," 'armor' %s",GET_NAME(ch));
			do_cast(ch,buf,0);
			return TRUE;
		}

		if(((lspell>12) && (lspell<20)) && (number(0,7)==0)) {
			snprintf(buf, sizeof(buf)," 'curse' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			return TRUE;
		}

		if(((lspell>10) && (lspell < 20)) && (number(0,5)==0)) {
			snprintf(buf, sizeof(buf)," 'blind' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			return TRUE;
		}

		if(lspell>8 && lspell < 40 && number(0,5) == 0 &&
				vict->specials.fighting != ch) {
			snprintf(buf, sizeof(buf)," 'charm monster' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			if(IS_AFFECTED(vict, AFF_CHARM)) {
				if(!vict->specials.fighting) {
					snprintf(buf, sizeof(buf), "%s kill %s",
							GET_NAME(vict), GET_NAME(ch->specials.fighting));
					do_order(ch, buf, 0);
				}
				else {
					snprintf(buf, sizeof(buf), "%s remove all", GET_NAME(vict));
					do_order(ch, buf, 0);
				}
			}
		}

		/*  The really nifty case: */
		if(MobCanSummonHere(ch)) {
			switch(lspell) {
		case 1:
		case 2:
		case 3:
		case 4:
		case 5:
		case 6:
		case 7:
		case 8:
		case 9:
		case 10:
			snprintf(buf, sizeof(buf)," 'monsum one'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 11:
		case 12:
		case 13:
			snprintf(buf, sizeof(buf)," 'monsum two'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 14:
		case 15:
			snprintf(buf, sizeof(buf)," 'monsum three'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 16:
		case 17:
		case 18:
			snprintf(buf, sizeof(buf)," 'monsum four'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 19:
		case 20:
		case 21:
		case 22:
			snprintf(buf, sizeof(buf)," 'monsum five'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 23:
		case 24:
		case 25:
			snprintf(buf, sizeof(buf)," 'monsum six'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
		case 26:
		default:
			snprintf(buf, sizeof(buf)," 'monsum seven'");
			do_cast(ch,buf,0);
			do_order(ch, "followers guard on", 0);
			return(TRUE);
			break;
			}
		}
	}

	switch(lspell) {
		case 1:
		case 2:
			snprintf(buf, sizeof(buf)," 'magic missile' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			break;
		case 3:
		case 4:
		case 5:
			snprintf(buf, sizeof(buf)," 'shocking grasp' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			break;
		case 6:
		case 7:
		case 8:
			if(ch->attackers <= 2) {
				snprintf(buf, sizeof(buf)," 'web' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			else {
				snprintf(buf, sizeof(buf)," 'burning hands' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			break;
		case 9:
		case 10:
			snprintf(buf, sizeof(buf)," 'acid blast' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			break;
		case 11:
		case 12:
		case 13:
			if(ch->attackers <= 2) {
				snprintf(buf, sizeof(buf)," 'lightning bolt' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			else {
				snprintf(buf, sizeof(buf)," 'ice storm' %s", GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			break;
		case 14:
		case 15:
			snprintf(buf, sizeof(buf)," 'teleport' %s",GET_NAME(ch));
			do_cast(ch,buf,0);
			break;
		case 16:
		case 17:
		case 18:
		case 19:
		case 20:
		case 21:
		case 22:
		case 23:
		case 24:
		case 25:
		case 26:
		case 27:
		case 28:
		case 29:
			if(ch->attackers <= 2) {
				snprintf(buf, sizeof(buf)," 'colour spray' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			else {
				snprintf(buf, sizeof(buf)," 'cone of cold' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			break;
		case 30:
		case 31:
		case 32:
		case 33:
		case 34:
		case 35:
		case 36:
		case 37:
			snprintf(buf, sizeof(buf)," 'fireball' %s",GET_NAME(vict));
			do_cast(ch,buf,0);
			break;
		case 38:
		case 39:
		case 40:
		case 41:
			if(IS_EVIL(ch)) {
				snprintf(buf, sizeof(buf)," 'energy drain' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			break;
		default:
			if(ch->attackers <= 2) {
				snprintf(buf, sizeof(buf)," 'meteor swarm' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			else {
				snprintf(buf, sizeof(buf)," 'fireball' %s",GET_NAME(vict));
				do_cast(ch,buf,0);
			}
			break;
		}
	return TRUE;
}


MOBSPECIAL_FUNC(cleric_imp) {
	struct char_data* vict;
	byte lspell, healperc=0;


	if(cmd || !AWAKE(ch)) {
		return(FALSE);
	}

	if(GET_POS(ch)!=POSITION_FIGHTING) {
		if((GET_POS(ch)<POSITION_STANDING) && (GET_POS(ch)>POSITION_STUNNED)) {
			StandUp(ch);
		}
		return FALSE;
	}

	if(check_soundproof(ch)) {
		return(FALSE);
	}

	if(check_nomagic(ch, 0, 0)) {
		return(FALSE);
	}


	/* globo anti-magia addosso: ogni incantesimo svanirebbe, meglio non provarci */
	if(npc_own_anti_magic(ch)) {
		return false;
	}

	if(!ch->specials.fighting) {
		if(GET_HIT(ch) < GET_MAX_HIT(ch)-10) {
			if((lspell = GetMaxLevel(ch)) >= 20) {
				act("$n utters the words 'What a Rush!'.", 1, ch,0,0,TO_ROOM);
				CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Major);
			}
			else if(lspell > 12) {
				act("$n utters the words 'Woah! I feel GOOD! Heh.'.", 1, ch,0,0,TO_ROOM);
				CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Critic);
			}
			else if(lspell > 8) {
				act("$n utters the words 'I feel much better now!'.", 1, ch,0,0,TO_ROOM);
				CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Serious);
			}
			else {
				act("$n utters the words 'I feel good!'.", 1, ch,0,0,TO_ROOM);
				CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Light);
			}
		}
	}


	/* Find a dude to to evil things upon ! */

	if((vict = ch->specials.fighting) == nullptr)
		if((vict = FindAHatee(ch)) == nullptr)
			if((vict = FindVictim(ch)) == nullptr) {
				return FALSE;
			}


	/*
	 *  gen number from 0 to level
	 */

	lspell = number(0,GetMaxLevel(ch));
	lspell+= GetMaxLevel(ch)/5;
	lspell = MIN(GetMaxLevel(ch), lspell);

	if(lspell < 1) {
		lspell = 1;
	}


	if((GET_HIT(ch) < (GET_MAX_HIT(ch) / 4)) && (lspell > 31) &&
			(!IS_SET(ch->specials.act, ACT_AGGRESSIVE))) {
		act("$n utters the words 'Woah! I'm outta here!'",
			1, ch, 0, 0, TO_ROOM);
		vict = FindMobDiffZoneSameRace(ch);
		if(vict) {
			cast_astral_walk(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			return(TRUE);
		}
		cast_teleport(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
		return(FALSE);
	}


	/*
	  first -- hit a foe, or help yourself?
	  */

	if(ch->points.hit < (ch->points.max_hit / 2)) {
		healperc = 7;
	}
	else if(ch->points.hit < (ch->points.max_hit / 4)) {
		healperc = 5;
	}
	else if(ch->points.hit < (ch->points.max_hit / 8)) {
		healperc=3;
	}

	if(number(1,healperc+2)>3) {
		/* do harm */

		/* call lightning */
		if(OUTSIDE(ch) && (weather_info.sky>=SKY_RAINING) && (lspell >= 15) &&
				(number(0,5)==0)) {
			act("$n whistles.",1,ch,0,0,TO_ROOM);
			act("$n utters the words 'Here Lightning!'.",1,ch,0,0,TO_ROOM);
			cast_call_lightning(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			return(TRUE);
		}

		switch(lspell) {
		case 1:
		case 2:
		case 3:
			act("$n utters the words 'Moo ha ha!'.",1,ch,0,0,TO_ROOM);
			CastClericHarm(GetMaxLevel(ch), ch, vict, ClericEnergyPower::Light);
			break;
		case 4:
		case 5:
		case 6:
			act("$n utters the words 'Hocus Pocus!'.",1,ch,0,0,TO_ROOM);
			cast_blindness(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			break;
		case 7:
			act("$n utters the words 'Va-Voom!'.",1,ch,0,0,TO_ROOM);
			cast_dispel_magic(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			break;
		case 8:
			act("$n utters the words 'Urgle Blurg'.",1,ch,0,0,TO_ROOM);
			cast_poison(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			break;
		case 9:
		case 10:
			act("$n utters the words 'Take That!'.",1,ch,0,0,TO_ROOM);
			CastClericHarm(GetMaxLevel(ch), ch, vict, ClericEnergyPower::Critic);
			break;
		case 11:
			act("$n utters the words 'Burn Baby Burn'.",1,ch,0,0,TO_ROOM);
			cast_flamestrike(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, vict, 0);
			break;
		case 13:
		case 14:
		case 15:
		case 16: {
			if(!IS_SET(vict->M_immune, IMM_FIRE)) {
				act("$n utters the words 'Burn Baby Burn'.",1,ch,0,0,TO_ROOM);
				cast_flamestrike(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,vict,0);
			}
			else if(IS_AFFECTED(vict, AFF_SANCTUARY) &&
					(GetMaxLevel(ch) > GetMaxLevel(vict))) {
				act("$n utters the words 'Va-Voom!'.",1,ch,0,0,TO_ROOM);
				cast_dispel_magic(GetMaxLevel(ch),ch,"",SPELL_TYPE_SPELL,vict,0);
			}
			else {
				act("$n utters the words 'Take That!'.",1,ch,0,0,TO_ROOM);
				CastClericHarm(GetMaxLevel(ch), ch, vict, ClericEnergyPower::Critic);
			}
			break;
		}
		case 17:
		case 18:
		case 19:
		default:
			act("$n utters the words 'Hurts, doesn't it?!?'.",1,ch,0,0,TO_ROOM);
			CastClericHarm(GetMaxLevel(ch), ch, vict, ClericEnergyPower::Major);
			break;
		}

		return(TRUE);

	}
	else {
		/* do heal */

		if(IS_AFFECTED(ch, AFF_BLIND) && (lspell >= 4) & (number(0,3)==0)) {
			act("$n utters the words 'Praise <Deity Name>, I can SEE!'.", 1, ch,0,0,TO_ROOM);
			cast_cure_blind(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			return(TRUE);
		}

		if(IS_AFFECTED(ch, AFF_CURSE) && (lspell >= 6) && (number(0,6)==0)) {
			act("$n utters the words 'I'm rubber, you're glue.", 1, ch,0,0,TO_ROOM);
			cast_remove_curse(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			return(TRUE);
		}

		if(IS_AFFECTED(ch, AFF_POISON) && (lspell >= 5) && (number(0,6)==0)) {
			act("$n utters the words 'Praise <Deity Name> I don't feel sick no more!'.", 1, ch,0,0,TO_ROOM);
			cast_remove_poison(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			return(TRUE);
		}


		switch(lspell) {
		case 1:
		case 2:
			act("$n utters the words 'Abrazak'.",1,ch,0,0,TO_ROOM);
			cast_armor(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			break;
		case 3:
		case 4:
		case 5:
			act("$n utters the words 'I feel good!'.", 1, ch,0,0,TO_ROOM);
			CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Light);
			break;
		case 6:
		case 7:
		case 8:
		case 9:
		case 10:
			act("$n utters the words 'I feel much better now!'.", 1, ch,0,0,TO_ROOM);
			CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Serious);
			break;
		case 11:
		case 12:
		case 13:
		case 14:
		case 15:
		case 16:
			act("$n utters the words 'Woah! I feel GOOD! Heh.'.", 1, ch,0,0,TO_ROOM);
			CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Critic);
			break;
		case 17:
		case 18: /* heal */
			act("$n utters the words 'What a Rush!'.", 1, ch,0,0,TO_ROOM);
			CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Major);
			break;
		default:
			if(!HasActiveSanctuary(ch)) {
				act("$n utters the words 'Oooh, pretty!'.", 1, ch,0,0,TO_ROOM);
				cast_sanctuary(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			}
			break;

		}

		return(TRUE);

	}
}

MOBSPECIAL_FUNC(lich_church) {
	if(type == EVENT_DEATH) {
		/* add spec procs here for when he dies */

		return(FALSE);
	}

	if(number(0,1)) {
		return(magic_user_imp(ch,cmd,arg,mob,type));
	}
	else {
		return(shadow(ch,cmd,arg,mob,type));
	}
}
MOBSPECIAL_FUNC(medusa) {
	struct char_data* tar;
	int i;

	if(cmd || !AWAKE(ch)) {
		return(FALSE);
	}

	for(i=0; i<8; i++) {
		if((tar = FindAHatee(ch)) == nullptr) {
			tar = FindVictim(ch);
		}

		if(tar && (tar->in_room == ch->in_room)) {
			if(HitOrMiss(ch, tar, CalcThaco(ch, nullptr))) {
				act("$n glares at $N with an evil eye!", 1, ch, 0, tar, TO_NOTVICT);
				act("$n glares at you with and evil eye!", 1, ch, 0, tar, TO_VICT);
				if(!IS_AFFECTED(tar, AFF_PARALYSIS)) {
					cast_paralyze(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL,tar, 0);
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}

MOBSPECIAL_FUNC(Cockatrice) {
	struct char_data* tar;
	int i;

	if(cmd || (type != EVENT_TICK) || !AWAKE(ch)) {
		return(FALSE);
	}

	if(check_peaceful(ch, "")) {
		return FALSE;
	}

	for(i=0; i<8; i++) {
		/* Se � attaccato se la prende con l'avversario, altrimenti cerca qualcuno da beccare */
		if((tar = (ch->specials.fighting)) == nullptr) {
			if((tar = FindAHatee(ch)) == nullptr) {
				tar = FindVictim(ch);
			}
		}

		if(tar && (tar->in_room == ch->in_room) && !IS_AFFECTED(tar, AFF_PARALYSIS)) {
			if(HitOrMiss(ch, tar, CalcThaco(ch, nullptr))) {
				act("Becchi abilmente $N!", 1, ch, 0, tar, TO_CHAR);
				act("$n becca abilmente $N!", 1, ch, 0, tar, TO_NOTVICT);
				act("$n ti becca abilmente e ti viene a mancare il respiro!", 1, ch, 0, tar, TO_VICT);
				cast_paralyze(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL,tar, 0);
				return TRUE;
			}
		}
	}
	return FALSE;
}


MOBSPECIAL_FUNC(goblin_sentry) {
	struct char_data* sentrymob;

	if(!AWAKE(ch)) {
		return(FALSE);
	}


	if(!cmd) {
		if(ch->specials.fighting) {
			fighter(ch, cmd, arg, mob, type);
		}
	}
	else {
		sentrymob = FindMobInRoomWithFunction(ch->in_room, reinterpret_cast<genericspecial_func>(goblin_sentry));
		if(cmd >= 1 && cmd <= 6) {
			if(cmd == CMD_SOUTH) {
				return(FALSE);    /* can always go south */
			}
			/* everything else gets ya attacked */
			if(ch->desc && !IS_IMMORTAL(ch)) {
				if(number(0,1) && GET_RACE(ch) != RACE_GOBLIN && CAN_SEE(sentrymob,ch)) {
					act("$N blocks your path and attacks!",FALSE,ch,0,sentrymob, TO_CHAR);
					act("$N growls at $n and attacks!",TRUE, ch, 0, sentrymob, TO_ROOM);
					hit(sentrymob,ch,0);
					return(TRUE);
				}
			}
		}
	}
	return(FALSE);
}


MOBSPECIAL_FUNC(PostMaster) {

	/*****************************************************************
	** Below is the spec_proc for a postmaster using the above       **
	** routines.  Written by Jeremy Elson (jelson@server.cs.jhu.edu) **
	*****************************************************************/

	if(!ch->desc) {
		return(FALSE);    /* so mobs don't get caught here */
	}

	switch(cmd) {
	case CMD_MAIL: /* mail */
		postmaster_send_mail(ch, cmd, arg);
		return 1;
		break;
	case CMD_CHECK: /* check */
		postmaster_check_mail(ch, cmd, arg);
		return 1;
		break;
	case CMD_RECEIVE: /* receive */
		postmaster_receive_mail(ch, cmd, arg);
		return 1;
		break;
	default:
		return(FALSE);
		break;
	}

	return(FALSE);
}

MOBSPECIAL_FUNC(TreeThrowerMob) {
	struct char_data* vict;

	/*
	**  Throws people in various directions, value:(N=0,E=1,S=2,W=3,U=4,D=5)
	**  for checking a direction, add 1 to value, for throwing use value.
	*/

	if(!cmd) {
		if(AWAKE(ch) && ch->specials.fighting) {
			/*
			**  take this person and throw them
			*/
			vict = ch->specials.fighting;
			switch(ch->in_room) {
			case 13912:  /*Forest of Rhowyn, Bridge Troll*/
				ThrowChar(ch, vict, 1);  /* throw chars to the east */
				return(FALSE);
				break;
			case 6224:   /*Rhyiana, Sentinel Tree*/
				ThrowChar(ch, vict, 2); /*throw chars to the south*/
				return(FALSE);
				break;
			default:
				return(FALSE);
			}
		}
	}
	else {
		switch(ch->in_room) {
		case 13912:  /*Forest of Rhowyn, Bridge Troll*/
			if(cmd == CMD_NORTH) {
				/* north+1 */
				act("$n blocca la tua strada!", FALSE, mob, 0, ch, TO_VICT);
				act("$n blocca la strada di $N.", FALSE, mob, 0, ch, TO_NOTVICT);
				do_say(mob,"Se vuoi passare, dovrai prima prima sconfiggermi!",1);
				do_action(mob,nullptr,97); /*evil grin ;) */
				return(TRUE);
			}
			break;
		case 6224:   /*Rhyiana, Sentinel Tree*/
			if((cmd == CMD_NORTH) && (IS_EVIL(ch))) {
				act("Il vento scuote le foglie degli alberi che ti circondano.",FALSE,mob,0,ch,TO_VICT);
				act("Improvvisamente i rami ti raggiungono e ti sbarrano la strada!",
					FALSE,mob,0,ch,TO_VICT);
				act("I rami di un albero gigantesco si muovono improvvisamente, bloccando il cammino di $N!",
					FALSE,mob,0,ch,TO_NOTVICT);
				act("Una voce potente ti risuona nelle orecchie, 'La via a nord e' impedita a coloro che sono impuri di cuore'",FALSE,mob,0,ch,TO_VICT);
				act("Gli alberi sembrano sussurrare parole nel vento.",
					FALSE,mob,0,ch,TO_NOTVICT);
				return(TRUE);
			}
			break;
		default:
			return(FALSE);
		} /*end of switch*/
	}   /*end of else*/
	return(FALSE);
}


/*
 * well, this paladin will give a tough battle..
 * imho paladins just can't be stupid and do _random_ things on yourself
 * and on opponents.. grin

*/

MOBSPECIAL_FUNC(Paladin) {

	struct char_data* vict, *tch;
	char    buf[255];

	if(!ch->skills || GET_LEVEL(ch,PALADIN_LEVEL_IND) <= 0) {
		/* init skills */
		SET_BIT(ch->player.iClass, CLASS_PALADIN);
		if(!ch->skills) {
			SpaceForSkills(ch);
		}
		GET_LEVEL(ch, PALADIN_LEVEL_IND) = GetMaxLevel(ch);     /* needed in do_ */

		/* set skill levels */

		ch->skills[ SKILL_RESCUE ].learned = GetMaxLevel(ch) + 40;
		ch->skills[ SKILL_HOLY_WARCRY ].learned = GetMaxLevel(ch) + 40;
		ch->skills[ SKILL_LAY_ON_HANDS ].learned = GetMaxLevel(ch) + 40;
		ch->skills[ SKILL_BASH ].learned = GetMaxLevel(ch) + 40;
		ch->skills[ SKILL_KICK ].learned = GetMaxLevel(ch) + 40;
		ch->skills[ SKILL_BLESSING ].learned = GetMaxLevel(ch) + 40;

	}     /* done with setting skills */

	if(type == EVENT_COMMAND) {
		/* we will not give free blesses or lay on hands..
		   we will just ignore all commands.. yah. */

		return(FALSE);
	}

	if(affected_by_spell(ch, SPELL_PARALYSIS)) {    /* poor guy.. */
		return(FALSE);
	}

	if(!AWAKE(mob) && !affected_by_spell(mob, SPELL_SLEEP)) {
		/* hey, why you sleeping guy?  STAND AND FIGHT! */
		command_interpreter(mob,"wake");
		command_interpreter(mob,"stand");
		return TRUE;
	}

	if(ch->specials.fighting && ch->specials.fighting != ch) {

		if(GET_POS(ch) == POSITION_SITTING || GET_POS(ch) == POSITION_RESTING) {
			do_stand(ch, "", 0);
			return TRUE;
		}

		vict = ch->specials.fighting;

		if(!vict) {
			mudlog(LOG_SYSERR, "!vict in Paladin");
			return FALSE;
		}


		/* well, if we in battle, do some nice things on ourself..      */
		if(!affected_by_spell(ch, SKILL_BLESSING)) {
			snprintf(buf, sizeof(buf), "%s", GET_NAME(ch));     /* bless myself */
			do_blessing(ch, buf, 0);
			return TRUE;
		}

		if(!affected_by_spell(ch, SKILL_LAY_ON_HANDS) &&
				GET_HIT(ch) < (GET_MAX_HIT(ch) / 2)) {
			snprintf(buf, sizeof(buf),"%s",GET_NAME(ch));
			do_lay_on_hands(ch,buf,0);
			return(TRUE);
		}

		switch(number(1, 6)) {
		case 1: /* intellegent kick/bash.. hmm  */
		case 2:
		case 3:
			if(HasClass(vict, CLASS_SORCERER|CLASS_MAGIC_USER) ||
					HasClass(vict, CLASS_CLERIC|CLASS_PSI)) {
				do_bash(ch,"",0);
				return TRUE;
			}
			else {
				do_kick(ch, "", 0);
				return TRUE;
			}
			break;
		case 4:
			do_holy_warcry(ch,"",0);
			return TRUE;
			break;
		default:
			return(fighter(ch, cmd, arg, mob, type));
			break;
		} /* end switch */
	} /* end fighting */
	else {
		/* not FIGHTING */

		/* check our hps */
		if(GET_HIT(ch) < GET_MAX_HIT(ch) / 2 &&
				!affected_by_spell(ch, SKILL_LAY_ON_HANDS)) {
			snprintf(buf, sizeof(buf),"%s",GET_NAME(ch));
			do_lay_on_hands(ch,buf,0);
			return(TRUE);
		}
		if(GET_HIT(ch) < GET_MAX_HIT(ch) / 2 && GET_MANA(ch) > GET_MANA(ch) / 2 &&
				number(1, 6) > 4) {
			CastClericHeal(GetMaxLevel(ch), ch, ch, ClericEnergyPower::Light);
			return(TRUE);
		}

		/* lets check some spells on us.. */
		if(IS_AFFECTED(ch, AFF_POISON) && number(0, 6) == 0 &&
				GET_LEVEL(ch, PALADIN_LEVEL_IND) > 10) {
			act("$n asks $s diety to remove poison from $s blood!", 1, ch, 0, 0,
				TO_ROOM);
			if(GET_LEVEL(ch, PALADIN_LEVEL_IND) < 40) {
				cast_slow_poison(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			}
			else {
				cast_remove_poison(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch, 0);
			}
			return(TRUE);
		}

		if(!HasActiveProtEvil(ch) && number(0, 6) == 0) {
			act("$n prayed to $s diety to protect $m from evil.", 1, ch, 0, 0,
				TO_ROOM);
			cast_protection_from_evil(GetMaxLevel(ch), ch, "", SPELL_TYPE_SPELL, ch,
									  0);
			return(TRUE);
		}

		/* i dont like GreetPeople behaivor.. lets make it this way */

		if(IS_SET(ch->specials.act, ACT_GREET)) {
			for(tch = real_roomp(ch->in_room)->people; tch;
					tch = tch->next_in_room) {
				if(!IS_NPC(tch) && !number(0, 4)) {
					if(GetMaxLevel(tch) > 5 && CAN_SEE(ch, tch)) {
						if(GET_ALIGNMENT(tch) >= 900) {
							snprintf(buf, sizeof(buf), "bow %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							if(tch->player.sex == SEX_FEMALE) {
								do_say(ch, "Greetings, noble m'lady!",0);
							}
							else {
								do_say(ch, "Greetings, noble sir!",0);
							}
						}
						else if(GET_ALIGNMENT(tch) >= 350) {
							snprintf(buf, sizeof(buf), "smile %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							do_say(ch, "Greetings, adventurer",0);
						}
						else if(GET_ALIGNMENT(tch) >= -350) {
							snprintf(buf, sizeof(buf), "wink %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							do_say(ch, "Your doing well on your path of Neutrality", 0);
						}
						else if(GET_ALIGNMENT(tch) >= -750) {
							snprintf(buf, sizeof(buf), "nod %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							do_say(ch, "May the prophet smile upon you",0);
						}
						else if(GET_ALIGNMENT(tch) >= -900) {
							snprintf(buf, sizeof(buf), "wink %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							do_say(ch, "You falling in hands of evil, beware!", 0);
						}
						else {
							/* hmm, not nice guy.. */
							snprintf(buf, sizeof(buf), "glare %s", GET_NAME(tch));
							command_interpreter(ch, buf);
							do_say(ch, "I sense great evil here!", 0);
						}
						SET_BIT(ch->specials.act, ACT_GREET);
						break;
					} /* endif of can_see */
				}
			}
		}
		else if(!number(0, 50)) {
			REMOVE_BIT(ch->specials.act, ACT_GREET);
		}
	}       /* end not fighting */
	return(FALSE);
}


/* psi stuff here */

/* PSI_CAN is a shorthand for me, use ONLY for PSIs*/
#define PSI_CAN(skill,level) (spell_info[(skill)].min_level_psi <= (level) && spell_info[(skill)].min_level_psi > 0) // SALVO controllo spell_info

/* NOTAFF_N_LEARNED more shorthand, this one is general*/
#define NOTAFF_N_LEARNED(ch,spell,skill) (!affected_by_spell((ch),(spell))        && ((ch)->skills[(skill)].learned))

/* SP(el)L_(and target's)N(a)ME :: puts spell name and target's name together*/
#define SPL_NME(tname,spell) (snprintf(buf, sizeof(buf), "'%s' %s", spells[(spell)], (tname)), buf)

/* (Psychic)C(rush)_OR_B(last) if psi can do a crush he does, if not blast!*/
#define C_OR_B(ch,vict) ((ch)->skills[SKILL_PSYCHIC_CRUSH].learned ?         (mind_psychic_crush(PML,(ch),(vict),nullptr)) :         (do_blast((ch),(vict)->player.name,1)) )

/* CAST_OR_BLAST checks to see if psi can cast special attack spell, if not
   it will either do a psyhic crush or it will do a psionic blast */
#define CAST_OR_BLAST(ch,vict,spell) ((ch)->skills[(spell)].learned ?         do_cast((ch), SPL_NME((vict)->player.name, (spell)-1),370) :         C_OR_B((ch),(vict)))


/* Bugs: if 2 mobs of same name in room, may cause problems.
         fix add macro to add those "-" between parts and check for number of
         mobs with same name in room and figure out which one you are!!!
       * add teleport, prob travel, and disguise */

MOBSPECIAL_FUNC(Psionist) {
	int PML;          /*psi mob's level*/
	int Qmana;        /*psi mob's 1/4 mana*/
	int cmana;        /*psi mob's current mana level*/
	int hpcan;        /*safe to canibalize/summon*/
	char buf[100];    /*all purpose buffer*/
	struct char_data* targ;  /*who the psi_mob is fighting*/
	int group;        /* does targ have followers or is grouped? */

	if(cmd) {
		return(FALSE);
	}


	if(!AWAKE(mob) && !affected_by_spell(mob,SKILL_MEDITATE))
		/*no sleeping on the job!!!!*/
	{
		/* NOTE: this also prevents mobs who are incap from casting*/
		command_interpreter(mob,"wake");
		command_interpreter(mob,"stand");
		return(TRUE);
	}

	if(!IS_SET(mob->player.iClass, CLASS_PSI)) {
		SET_BIT(mob->player.iClass, CLASS_PSI);
		PML = GET_LEVEL(mob,PSI_LEVEL_IND) = GetMaxLevel(mob);
		SpaceForSkills(mob);
		/* SetSkillLevels first defensive, general spells. */
		/* I set all of these so that gods running quests can use the
		   psi mobs skills, unlike most other special procedure mobs*/
		if(PSI_CAN(SKILL_CANIBALIZE,PML)) {
			mob->skills[SKILL_CANIBALIZE].learned= MIN(95,10+dice(10,(int)PML/2));
		}
		if(PSI_CAN(SKILL_CELL_ADJUSTMENT,PML)) {
			mob->skills[SKILL_CELL_ADJUSTMENT].learned = MIN(95,10+dice(4,PML));
		}
		if(PSI_CAN(SKILL_CHAMELEON,PML)) {
			mob->skills[SKILL_CHAMELEON].learned = MIN(95,50+number(2,PML));
		}
		if(PSI_CAN(SKILL_FLAME_SHROUD,PML)) {
			mob->skills[SKILL_FLAME_SHROUD].learned = MIN(95,50+dice(5,PML));
		}
		if(PSI_CAN(SKILL_GREAT_SIGHT,PML)) {
			mob->skills[SKILL_GREAT_SIGHT].learned = MIN(95,33+dice(4,PML));
		}
		if(PSI_CAN(SKILL_INVIS,PML)) {
			mob->skills[SKILL_INVIS].learned = MIN(95,50+dice(3,PML));
		}
		if(PSI_CAN(SKILL_MEDITATE,PML)) {
			mob->skills[SKILL_MEDITATE].learned = MIN(95,33+dice((int)PML/5,20));
		}
		if(PSI_CAN(SKILL_MINDBLANK,PML)) {
			mob->skills[SKILL_MINDBLANK].learned = MIN(95,50+dice(4,PML));
		}
		if(PSI_CAN(SKILL_PORTAL,PML)) {
			mob->skills[SKILL_PORTAL].learned = MIN(95,40+dice(4,PML));
		}
		if(PSI_CAN(SKILL_PROBABILITY_TRAVEL,PML)) {
			mob->skills[SKILL_PROBABILITY_TRAVEL].learned=MIN(95,35+dice(3,PML));
		}
		if(PSI_CAN(SKILL_PSI_SHIELD,PML)) {
			mob->skills[SKILL_PSI_SHIELD].learned = MIN(95,66+dice(10,(int) PML/3));
		}
		if(PSI_CAN(SKILL_PSI_STRENGTH,PML)) {
			mob->skills[SKILL_PSI_STRENGTH].learned = MIN(95,dice((int)PML/5,20));
		}
		if(PSI_CAN(SKILL_PSYCHIC_IMPERSONATION,PML)) {
			mob->skills[SKILL_PSYCHIC_IMPERSONATION].learned=MIN(95,66+dice(2,PML));
		}
		if(PSI_CAN(SKILL_SUMMON,PML)) {
			mob->skills[SKILL_SUMMON].learned = MIN(95,66+PML);
		}
		if(PSI_CAN(SKILL_TOWER_IRON_WILL,PML)) {
			mob->skills[SKILL_TOWER_IRON_WILL].learned = MIN(95,50+dice(4,PML));
		}
		/*ATTACK -- TYPE SPELLS BEGIN HERE*/
		if(PSI_CAN(SKILL_MIND_BURN,PML)) {
			mob->skills[SKILL_MIND_BURN].learned = MIN(95,33+dice(2,PML));
		}
		if(PSI_CAN(SKILL_DISINTEGRATE,PML)) {
			mob->skills[SKILL_DISINTEGRATE].learned = MIN(95,33+dice(3,PML));
		}
		if(PSI_CAN(SKILL_MIND_WIPE,PML)) {
			mob->skills[SKILL_MIND_WIPE].learned = MIN(95,45+dice(2,PML));
		}
		if(PSI_CAN(SKILL_PSIONIC_BLAST,PML)) {
			mob->skills[SKILL_PSIONIC_BLAST].learned= MIN(99,33+dice((int)PML/10,30));
		}
		if(PSI_CAN(SKILL_PSYCHIC_CRUSH,PML)) {
			mob->skills[SKILL_PSYCHIC_CRUSH].learned = MIN(99,66+dice(2,PML));
		}
		if(PSI_CAN(SKILL_TELEKINESIS,PML)) {
			mob->skills[SKILL_TELEKINESIS].learned = MIN(95,dice((int)PML/10,30));
		}
		if(PSI_CAN(SKILL_PSI_TELEPORT,PML)) {
			mob->skills[SKILL_PSI_TELEPORT].learned = MIN(95,dice((int)PML/10,30));
		}
		if(PSI_CAN(SKILL_ULTRA_BLAST,PML)) {
			mob->skills[SKILL_ULTRA_BLAST].learned = MIN(99,66+dice(3,PML));
		}
		GET_MANA(mob) = 100;
	}

	/* Aarcerak's little bug fix.. sitting mobs can't cast/mind/etc.. */
	if(mob->specials.fighting) {
		if((GET_POS(mob)<POSITION_FIGHTING) && (GET_POS(mob)>POSITION_STUNNED)) {
			StandUp(mob);
			return (TRUE);
		}
	}


	if(affected_by_spell(mob,SPELL_FEEBLEMIND)) {
		if(!IS_AFFECTED(mob,AFF_HIDE)) {
			act("$n waits for $s death blow impatiently.",FALSE,mob,0,0,TO_ROOM);
		}
		return(TRUE);
	}

	if(GET_POS(mob) == POSITION_SITTING ||
			GET_POS(mob) == POSITION_RESTING) {
		do_stand(mob,"",0);
		return(TRUE);
	}

	PML = GET_LEVEL(mob,PSI_LEVEL_IND);

	if(NOTAFF_N_LEARNED(mob,SPELL_FIRESHIELD,SKILL_FLAME_SHROUD)) {
		do_flame_shroud(mob,mob->player.name,1);
		return(TRUE);
	}

	if(affected_by_spell(mob,SKILL_MEDITATE)) {
		if(GET_MANA(mob) <= .75*mob->points.max_mana) {
			return(TRUE);    /*regaining mana*/
		}
		else {
			command_interpreter(mob,"stand");
			return(TRUE);
		}
	}
	if(IS_AFFECTED(mob,AFF_HIDE)) {
		return (FALSE);    /*hiding, break fer flame shrd*/
	}

	Qmana = 51;
	hpcan = (int)(.75 * mob->points.max_hit);
	cmana = GET_MANA(mob);

	if(!mob->specials.fighting) {
		if(PSI_CAN(SKILL_CELL_ADJUSTMENT, PML) && (cmana > Qmana) &&
				(mob->points.hit < hpcan)) {
			do_say(mob,"That was too close for comfort.",1);
			mind_teleport(PML,mob,mob,nullptr);
			mind_cell_adjustment(PML, mob, mob, nullptr);
			return(TRUE);
		}
		if(cmana <= Qmana) {
			if((mob->points.hit>(hpcan+1))&&(mob->skills[SKILL_CANIBALIZE].learned)) {
				if((cmana + 2*(mob->points.hit - hpcan)) >= mob->points.max_mana) {
					snprintf(buf, sizeof(buf),"24");    /*Qmana=51>=cm, cm+(2*24) <= 99 */
				}
				else {
					snprintf(buf, sizeof(buf),"%d",(mob->points.hit - hpcan -1));
				}
				do_canibalize(mob,buf,1);
				return(TRUE);
			}
			else if(mob->skills[SKILL_MEDITATE].learned) {
				do_meditate(mob,mob->player.name,1);
				return(TRUE);
			}
		}
		if(NOTAFF_N_LEARNED(mob,SKILL_PSI_SHIELD,SKILL_PSI_SHIELD)) {
			do_psi_shield(mob,mob->player.name,1);
		}
		else if(NOTAFF_N_LEARNED(mob,SKILL_MINDBLANK,SKILL_MINDBLANK)) {
			mind_mindblank(PML,mob,mob,nullptr);
		}
		else if(NOTAFF_N_LEARNED(mob,SKILL_TOWER_IRON_WILL,SKILL_TOWER_IRON_WILL)) {
			mind_tower_iron_will(PML,mob,mob,nullptr);
		}
		else if(NOTAFF_N_LEARNED(mob,SPELL_SENSE_LIFE,SKILL_GREAT_SIGHT) &&
				!IS_AFFECTED(mob, AFF_SENSE_LIFE)) {
			do_great_sight(mob,mob->player.name,1);
		}
		else if(NOTAFF_N_LEARNED(mob,SKILL_PSI_STRENGTH,SKILL_PSI_STRENGTH)) {
			mind_psi_strength(PML, mob, mob, nullptr);
		}
		else if(IS_SET(mob->hatefield, HATE_CHAR) && (mob->points.hit>hpcan)) {
			do_say(mob,"It's payback time!",1);
			GET_MANA(mob) = 100;
			if(PSI_CAN(SKILL_PORTAL,PML) || PSI_CAN(SKILL_SUMMON,PML)) {
				return(Summoner(mob,0,nullptr,mob,0));
			}
		}
		else if(NOTAFF_N_LEARNED(mob,SPELL_INVISIBLE,SKILL_INVIS)) {
			do_invisibililty(mob,mob->player.name,1);
		}
		else if(mob->skills[SKILL_CHAMELEON].learned) {
			mind_chameleon(PML,mob,mob,nullptr);
		}
		return(TRUE);
	} /* end peace time castings */
	else {
		/*they are fighting someone, do something nasty to them!*/
		GET_MANA(mob) = 100; /*some psi combat spells still cost mana,
                             set to max mana start of every round of combat*/
		targ = mob->specials.fighting;
		if((mob->points.max_hit-hpcan) > (1.5 * mob->points.hit)) {
			if(!mob->skills[SKILL_PSI_TELEPORT].learned || (!IsOnPmp(mob->in_room))) {
				act("$n looks around frantically.",0,mob,0,0,TO_ROOM);
				command_interpreter(mob,"flee");
				return(TRUE);
			}
			act("$n screams defiantly, 'I'll get you yet, $N!'",0,mob,0,targ,TO_ROOM);
			mind_teleport(PML,mob,mob,0);
			return(TRUE);
		}

		group = ((targ->followers || targ->master) ? TRUE : FALSE);

		if(group && (dice(1,2)-1)) {
			group = FALSE;
		}
		if(!group) {
			/* not fighting a group, or has selected person fighting, for spec*/
			if(dice(1,2) - 1) {   /* do special attack 50% of time */
				if(IS_SET(targ->player.iClass, CLASS_MAGIC_USER | CLASS_CLERIC)) {
					if(dice(1, 2) - 1) {
						CAST_OR_BLAST(mob, targ, SKILL_TELEKINESIS);
					}
					else {
						CAST_OR_BLAST(mob, targ, SKILL_MIND_WIPE);
					}
				}
				else if(IS_SET(targ->player.iClass, CLASS_PSI | CLASS_SORCERER)) {
					/*special attack for psi & sorc opponents */
					if(affected_by_spell(targ, SPELL_FEEBLEMIND)) {
						CAST_OR_BLAST(mob, targ, SKILL_DISINTEGRATE);
					}
					else {
						CAST_OR_BLAST(mob, targ, SKILL_MIND_WIPE);
					}
				}
				else if(GetMaxLevel(targ) < 20 && (dice(1,2) - 1))
					/*special attack for fighter subtypes & thieves*/
				{
					CAST_OR_BLAST(mob,targ,SKILL_PSI_TELEPORT);
				}
				else {
					CAST_OR_BLAST(mob,targ,SKILL_DISINTEGRATE);
				}
			}
			else {
				C_OR_B(mob,targ);    /* norm attack, psychic crush or psionic blast*/
			}
		}
		else if(mob->skills[SKILL_ULTRA_BLAST].learned) {
			mind_ultra_blast(PML,mob,targ,nullptr);
		}
		else if(mob->skills[SKILL_MIND_BURN].learned) {
			mind_burn(PML, mob, targ, nullptr);
		}
		else {
			do_blast(mob, targ->player.name, 1);
		}
		return(TRUE);
	} /* end of fighting stuff */
	return(TRUE);
}
/*-------------------------end Psionist-------------------------*/
/* church bell for ators zone in town */
ROOMSPECIAL_FUNC(ChurchBell) {
	if(type != EVENT_COMMAND) {
		return FALSE;
	}

	if(cmd==CMD_PULL) {
		char buf[128];
		arg=one_argument(arg,buf); /* buf == object */

		if(!strcmp("rope",buf)) {
			send_to_all("The bells of Shadow Springs's church sound 'GONG! GONG! GONG! GONG!'\n");
			return(TRUE);
		} /* end strcmpi() */
		return(FALSE);
	} /* end pull */

	return(FALSE);
}


/* end church bell */

#define SLAV_DEAD_DONE_ROOM        3497                /* where to tel people when he is killed Gaia 2001 ex 3494 */
#define SLAV_LIVE_ROOM             3496        /* where he SHOULD live */
MOBSPECIAL_FUNC(Slavalis) {

	if(cmd /* || !AWAKE(mob) */) { // Gaia 2001
		return(FALSE);
	}

	if(type == EVENT_DEATH && ch->in_room == SLAV_LIVE_ROOM) {
		struct char_data* v;
		act("$n screams at you horridly 'I will return again!'",FALSE,ch,0,0,TO_ROOM);
		/* move all pc's to different room */
		for(v = real_roomp(ch->in_room)->people; v; v = v->next_in_room) {
			if(v != ch && !IS_IMMORTAL(v)) {
				act("You get a quezzy feeling as you fall into a swirling mist.\nYou arrive back on your home plane!",FALSE,v,0,ch,TO_CHAR);
				act("$n fades away blinking in curiousity.",FALSE,v,0,ch,TO_ROOM);
				char_from_room(v);
				char_to_room(v,SLAV_DEAD_DONE_ROOM);
				do_look(v,"\0",15);
			}
		} /* end for */


		/* ding bell... */

		send_to_all("The chruch bells of Myst sound off in a chorus of happiness!\n"); // Gaia 2001

		return(TRUE);
	} /* end event dead! */


	if(ch->specials.fighting) {
		if((GET_POS(ch) < POSITION_FIGHTING) &&
				(GET_POS(ch) > POSITION_STUNNED)) {
			StandUp(ch);
		}
		switch(number(1,2)) {
		case 1:
			return(Demon(ch, cmd, arg, mob, type));
			break;
		case 2:
			return(Psionist(ch, cmd, arg, mob, type));
			break;
		default:
			return(Demon(ch, cmd, arg, mob, type));
			break;
		} /* end switch */

	} /* fighting */   else {
		return(magic_user(ch, cmd, arg, mob, type));
	} /* else not fighting */

}

/* berserker sword */
#define BERSERK 329
OBJSPECIAL_FUNC(BerserkerItem) {

	if(type != EVENT_COMMAND) {
		return(FALSE);
	}

	if(ch->specials.fighting) {
		/* fighting! berserk! */
		if(!ch->equipment[WIELD]) {  /* nothing wielded */
			return(FALSE);
		}

		if(ch->equipment[WIELD] != obj) {          /* we are not wielded */
			return(FALSE);
		}

		if(!IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
			mudlog(LOG_CHECK, "trying to berserk because of item ");
			/* not berserked go berserk! */
			do_berserk(ch,"",0);
			return(FALSE);
		}
		else {
			/* already berserked */
			if(number(1, 10) == 1) {
				act("$n seems enraged to the point of exploding!", FALSE, ch, 0, 0,
					TO_ROOM);
				act("Your anger whells up inside, you fling yourself at your opponent!",  // Gaia 2001
					FALSE, ch, 0, 0, TO_CHAR);
			}
			return(FALSE);
		}
	}
	return(FALSE);
}

/* end berserker sword */

OBJSPECIAL_FUNC(AntiSunItem) {

	if(type != EVENT_COMMAND) {
		return FALSE;
	}

	if(OUTSIDE(ch) && weather_info.sunlight == SUN_LIGHT &&
			weather_info.sky<= SKY_CLOUDY &&
       !affected_by_spell(ch, SPELL_GLOBE_DARKNESS) &&
       !IS_AFFECTED(ch, AFF_GLOBE_DARKNESS)) {
		/* frag the item! */
		act("The sun strikes $p, causing it to fall appart!", FALSE, ch, obj,
			nullptr, TO_CHAR);
		act("The sun strikes $p worn by $n, causing it to fall appart!", FALSE,
			ch, obj, nullptr, TO_ROOM);
		MakeScrap(ch, 0, obj);
		return TRUE; /* if not TRUE mud will CRASH! */
	}

	return FALSE;
}

MOBSPECIAL_FUNC(Beholder) {
	int action=0;

	if(type != EVENT_TICK || !AWAKE(mob)) {
		return FALSE;
	}

	if(mob->specials.fighting) {

		if(GET_POS(mob) == POSITION_SITTING) {
			if(ch->specials.fighting) {
				GET_POS(mob) = POSITION_FIGHTING;
			}
			else {
				GET_POS(mob) = POSITION_STANDING;
			}
		}

		action = number(1, 100);

		if(action >= 90) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			cast_fear(GetMaxLevel(mob), mob, "", SPELL_TYPE_SPELL,
					  mob->specials.fighting, 0);
			return TRUE;
		}
		else if(action >= 80) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			cast_slow(GetMaxLevel(mob), mob, "", SPELL_TYPE_SPELL,
					  mob->specials.fighting, 0);
			return TRUE;
		}
		else if(action >= 75) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			cast_disintegrate(GetMaxLevel(mob), mob, "", SPELL_TYPE_SPELL,
							  mob->specials.fighting, 0);
			return TRUE;
		}
		else if(action >= 50) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			cast_dispel_magic(GetMaxLevel(mob), mob, "", SPELL_TYPE_SPELL,
							  mob->specials.fighting, 0);
			return TRUE;
		}
		else if(action >= 30) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			cast_charm_monster(GetMaxLevel(mob), mob, "", SPELL_TYPE_SPELL,
							   mob->specials.fighting, 0);
			return TRUE;
		}
		else if(action >= 10) {
			act("$n turns one of $m eye stalks at $N!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_NOTVICT);
			act("$n turns a evil looking eye stalk at you!", FALSE, mob, nullptr,
				mob->specials.fighting, TO_VICT);
			CastClericHarm(GetMaxLevel(mob), mob, mob->specials.fighting, ClericEnergyPower::Major);
			return TRUE;
		}
		else {
			return magic_user(ch, cmd, arg, mob, type);
		}
	} /* end he was fighting */

	return magic_user(ch, cmd, arg, mob, type);
}

/* Generic Archer */

int range_estimate(struct char_data* ch, struct obj_data* o, int type) {
	int r, sz, w = o->obj_flags.weight;

	/* Type 0 = fireweapon 1 = thrown */
	if(w>100) {
		sz = 3;
	}
	else if(w>25) {
		sz = 2;
	}
	else if(w>5) {
		sz = 1;
	}
	else {
		sz = 0;
	}
	r = (((GET_STR(ch)+GET_ADD(ch)/30)-3)/8)+2;
	r /= sz+1;
	if(!type) {
		r += ch->equipment[WIELD]->obj_flags.value[2];
	}
	/* r = r*2/3;*/
	return r;
}

int pick_archer_target(struct char_data* ch, int maxr,
					   struct char_data** targ, int* rn, int* dr) {
	int i, r, rm;
	struct char_data* ptarg;

	if(maxr > 5) {
		maxr=5;
	}
	for(i = 0; i < 6; i++) {
		rm = ch->in_room;
		r = 0;
		while(r <= maxr) {
			if(clearpath(ch, rm, i)) {
				r++;
				rm = real_roomp(rm)->dir_option[i]->to_room;
				for(ptarg = real_roomp(rm)->people; ptarg;
						ptarg = ptarg->next_in_room) {
					if(ptarg != ch && CAN_SEE(ch, ptarg)) {
						/* find PC's to kill if we are aggressive */
						if(IS_PC(ptarg) &&
								!IS_SET(ptarg->specials.act, PLR_NOHASSLE) &&
								(IS_SET(ch->specials.act, ACT_AGGRESSIVE) ||
								 IS_SET(ch->specials.act, ACT_META_AGG)) &&
								!IS_AFFECTED(ptarg, AFF_SNEAK)) {
							*targ = ptarg;
							*rn = r;
							*dr = i;
							return(TRUE);
						}
						/* find people we are hunting */
						else if(IS_SET(ch->specials.act,ACT_HUNTING) &&
								((ch->specials.hunting &&
								  ch->specials.hunting == ptarg) ||
								 (ch->specials.charging &&
								  ch->specials.charging == ptarg))) {
							*targ = ptarg;
							*rn = r;
							*dr = i;
							return(TRUE);
						}
						/* find hated peoples */
						else if(Hates(ch,ptarg)) {
							*targ = ptarg;
							*rn = r;
							*dr = i;
							return(TRUE);
						}
					}
				}
			}
			else {
				r = maxr+1;
			}
		}
	}
	return FALSE;
}

/* added - changed */
int archer_sub(struct char_data* ch) {
	struct obj_data* bow = nullptr, *missile = nullptr, *thrown = nullptr,
						 *spid = nullptr, *obj_object = nullptr, *next_obj = nullptr;
	int r, trng, tdir, found;
	struct char_data* td;


	if(ch->equipment[ WIELD ] &&
			ch->equipment[ WIELD ]->obj_flags.type_flag == ITEM_FIREWEAPON) {
		bow = ch->equipment[WIELD];
		if(ch->equipment[ LOADED_WEAPON ]) {
			missile = ch->equipment[ LOADED_WEAPON ];
		}
		else {
			/* Search inventory for a missile */
			for(spid = ch->carrying; spid; spid = spid->next_content) {
				if(spid->obj_flags.type_flag == ITEM_MISSILE &&
						spid->obj_flags.value[ 3 ] == bow->obj_flags.value[ 3 ]) {
					missile = spid;
				}
				else {
					/* see if they are carrying a quiver full of arrows,
					   if so get an arrow */
					if(GET_ITEM_TYPE(spid) == ITEM_CONTAINER) {
						found = FALSE;
						for(obj_object = spid->contains; obj_object && !found;
								obj_object = next_obj) {
							next_obj = obj_object->next_content;
							if(obj_object->obj_flags.type_flag == ITEM_MISSILE &&
									obj_object->obj_flags.value[ 3 ] ==
									bow->obj_flags.value[ 3 ]) {
								/* gets arrow out of quiver, next round they will load it */
								get(ch, obj_object, spid);
								found = TRUE;
							}
						}
					}
				}
			}
			/* If you found a missile, load it and return */
			if(missile) {
				do_weapon_load(ch, missile->name, 0);
				return TRUE;
			}
		}
		if(missile) {
			/* Pick a target and fire */
			r = range_estimate(ch, missile, 0);
			if(pick_archer_target(ch, r, &td, &trng, &tdir)) {
				missile = unequip_char(ch, LOADED_WEAPON);
				act("Lanci $p verso $N.", TRUE, ch, missile, td, TO_CHAR);
				act("$n lancia $p!", TRUE, ch, missile, 0, TO_ROOM);
				throw_weapon(missile, tdir, td, ch);
				return TRUE;
			}
			else {
				return FALSE;
			}
		}
	}
	/* Try and find a missile weapon and wield it */
	if(!bow) {
		for(spid = ch->carrying; spid; spid = spid->next_content) {
			if(spid->obj_flags.type_flag == ITEM_FIREWEAPON) {
				bow = spid;
			}
			if(GET_ITEM_TYPE(spid) == ITEM_CONTAINER) {
				found = FALSE;
				for(obj_object = spid->contains; obj_object && !found;
						obj_object = next_obj) {
					next_obj = obj_object->next_content;
					if(obj_object->obj_flags.type_flag == ITEM_FIREWEAPON) {
						/* gets bow out of container */
						get(ch, obj_object, spid);
						found = TRUE;
						bow = obj_object;
					}
				}
			}
		}
		if(bow) {
			if(ch->equipment[ WIELD ]) {
				do_remove(ch, ch->equipment[ WIELD ]->name, 0);
				return TRUE;
			}
			else {
				do_wield(ch, bow->name, 0);
				return TRUE;
			}
		}
	}

	/* No missile weapon or no ammo.  Try a thrown weapon */
	for(spid = ch->carrying; spid; spid = spid->next_content) {
		if(CAN_WEAR(spid, ITEM_THROW)) {
			thrown = spid;
		}
	}
	if(!thrown) {
		struct obj_data* pObj;
		for(pObj = real_roomp(ch->in_room)->contents; pObj;
				pObj = pObj->next_content) {
			if(IS_WEAPON(pObj) && CAN_GET_OBJ(ch, pObj) &&
					CAN_WEAR(pObj, ITEM_THROW)) {
				if(!special(ch, CMD_GET, fname(pObj->name))) {
					obj_from_room(pObj);
					obj_to_char(pObj, ch);
					act("$n raccoglie $p.", TRUE, ch, pObj, nullptr, TO_ROOM);
					return TRUE;
				}
			}
		}

		/* Just can't do nothing. */
		return FALSE;
	}
	/* Got a throw weapon, throw it. */
	r = range_estimate(ch, thrown, 1);
	if(pick_archer_target(ch, r, &td, &trng, &tdir)) {
		obj_from_char(thrown);
		act("Lanci $p verso $N.", TRUE, ch, thrown, td, TO_CHAR);
		act("$n lancia $p!", TRUE, ch, thrown, 0, TO_ROOM);
		throw_weapon(thrown, tdir, td, ch);
		return TRUE;
	}
	else {
		return FALSE;
	}
}

int archer_hth(struct char_data* ch) {
	struct obj_data* spid, *hth=nullptr;

	/* What to do if you are an archer and find yourself in HTH combat */
	/* I. If you are wielding a bow ditch it */
	if(ch->equipment[ WIELD ] &&
			ch->equipment[ WIELD ]->obj_flags.type_flag == ITEM_FIREWEAPON) {
		do_remove(ch, ch->equipment[ WIELD ]->name, 66);
		return TRUE;
	}
	else {
		if(ch->equipment[WIELD]) {
			return FALSE;
		}
		for(spid = ch->carrying; spid; spid = spid->next_content) {
			if(spid->obj_flags.type_flag == ITEM_WEAPON) {
				hth = spid;
			}
		}
		if(hth) {
			do_wield(ch, hth->name, 14);
			return TRUE;
		}
		return FALSE;
	}
}

MOBSPECIAL_FUNC(archer) {
	if(cmd || !AWAKE(ch)) {
		return(FALSE);
	}

	if(GET_POS(ch) == POSITION_FIGHTING) {
		return(archer_hth(ch));
	}
	else {
		return(archer_sub(ch));
	}

}

MOBSPECIAL_FUNC(fighter_mage) {
	if(number(1,100) >49) {
		return(fighter(ch,cmd,arg,mob,type));
	}
	else {
		return(magic_user(ch,cmd,arg,mob,type));
	}
}

MOBSPECIAL_FUNC(fighter_cleric) {
	if(number(1,100) >49) {
		return(fighter(ch,cmd,arg,mob,type));
	}
	else {
		return(cleric(ch,cmd,arg,mob,type));
	}
}

MOBSPECIAL_FUNC(cleric_mage) {
	if(number(1,100) >49) {
		return(cleric(ch,cmd,arg,mob,type));
	}
	else {
		return(magic_user(ch,cmd,arg,mob,type));
	}
}

MOBSPECIAL_FUNC(Ranger) {
	return(fighter(ch,cmd,arg,mob,type));
}

MOBSPECIAL_FUNC(Barbarian) {
	int percent=0;

	if((ch->specials.fighting) && (GET_POS(ch) == POSITION_FIGHTING)
			&& (!IS_SET(ch->specials.affected_by2,AFF2_BERSERK))) {
		percent = (GET_HIT(ch) / GET_MAX_HIT(ch)) * 100;
		if(
			((percent == 100) && (number(1,100)<=60)) ||
			((percent >= 60) && (percent < 100) && (number(1,100)<=75)) ||
			(percent < 60)
		) {
			do_berserk(ch,"",0);
			return(TRUE);
		}
		else {
			return(fighter(ch,cmd,arg,mob,type));
		}
	}
	else {
		return(fighter(ch,cmd,arg,mob,type));
	}
}

/***************************************************************************
  ObjIsOnGround restituisce TRUE se l'oggetto in arg e' nella stanza del
  carattere.
***************************************************************************/
int ObjIsOnGround(struct char_data* ch, const char* argument) {
	char arg1[ MAX_STRING_LENGTH ];
	char arg2[ MAX_STRING_LENGTH ];

	argument_interpreter(argument, arg1, arg2);
	if(*arg1) {
		if(*arg2) {
			if(str_cmp(arg2, "all") == 0 ||
					(get_obj_in_list_vis(ch, arg2, ch->carrying) == nullptr &&
					 get_obj_in_list_vis(ch, arg2,
										 real_roomp(ch->in_room)->contents) != nullptr)) {
				return TRUE;
			}
		}
		else { /* !*arg2 */
			if(str_cmp(arg1, "all")) {
				if(getall(arg1, arg2) == TRUE || getabunch(arg1, arg2) != 0) {
					snprintf(arg1, sizeof(arg1), "%s", arg2);
				}
				if(get_obj_in_list_vis(ch, arg1,
									   real_roomp(ch->in_room)->contents) != nullptr) {
					return TRUE;
				}
			}
			else {
				return TRUE;
			}

		}
	}
	return FALSE;
}

/***************************************************************************
 * ObjectsGuardian implementa un guardiano che non permette di prendere
 * oggetti dalla stanza in cui e' posto.
 *
 * Prima avverte e la seconda volta che qualcuno prova un get, attacca.
 * Dopo due ore virtuali si dimentica chi erano gli avvertiti ed,
 * eventualmente, li avverte di nuovo.
 *
 * Inoltre, se si posa un oggetto che vale piu' di 1000 monete, si viene
 * curati, liberati dalla magia e dal veleno.
 ***************************************************************************/


#define MINVALUETOHEAL 1000
MOBSPECIAL_FUNC(PrimoAlbero) {
	struct Avvertiti {
		struct char_data* pAvvertito;
		Avvertiti* pNext;
		int nTimer;
	};

	Avvertiti* pCurr;

	if(mob == nullptr || ch == nullptr) {
		mudlog(LOG_SYSERR,
			   "Grave errore in ObjectsGuardian (spec_procs3). ch or mob == NULL");
		return FALSE;
	}

	if(type == EVENT_COMMAND && (cmd == CMD_GET || cmd == CMD_TAKE) &&
			!mob->specials.fighting && AWAKE(mob) && !IS_IMMORTAL(ch) &&
			CAN_SEE(mob, ch) && ch != mob) {
		if(ObjIsOnGround(ch, arg)) {
			for(pCurr = static_cast<Avvertiti*>(mob->act_ptr); pCurr; pCurr = pCurr->pNext) {
				/* Se il carattere che ha dato il comando GET e' gia' stato avvertito,
				 * viene attaccato dal mob */
				if(pCurr->pAvvertito == ch) {
					act("$c0015$n$c0009 grida a $N 'Ti avevo avvertito!'", FALSE, mob, 0,
						ch, TO_NOTVICT);
					act("$c0015$n$c0009 grida verso di te 'Ti avevo avvertito!'", FALSE,
						mob, 0, ch, TO_VICT);
					hit(mob, ch, TYPE_UNDEFINED);
					break;
				}
			}
			if(pCurr == nullptr) {
				/* Non e' stato avvertito. Lo avverte e lo inserisce nella lista
				 * degli avvertiti. La testa della lista e' in mob->act_ptr */
				CREATE(pCurr, Avvertiti, 1);
				pCurr->pNext = static_cast<Avvertiti*>(mob->act_ptr);
				mob->act_ptr = pCurr;
				pCurr->pAvvertito = ch;
				pCurr->nTimer = (SECS_PER_MUD_HOUR * 8) / PULSE_MOBILE;
				/* Due ore virtuali */

				act("$c0015$n$c0011 punta un ramo verso $N e dice "
					"'Ti avverto, non toccare nulla!'", FALSE,
					mob, 0, ch, TO_NOTVICT);
				act("$c0015$n$c0011 punta un ramo verso te e dice "
					"'Ti avverto, non toccare nulla!'", FALSE,
					mob, 0, ch, TO_VICT);
			}
			return TRUE;
		}
	}
	else if(type == EVENT_COMMAND && cmd == CMD_DROP && !IS_IMMORTAL(ch) &&
			ch != mob) {
		char szObjName[ MAX_INPUT_LENGTH ], szDummy[ MAX_INPUT_LENGTH ];
		one_argument(arg, szObjName);
		if(getabunch(szObjName, szDummy) <= 1 &&
				str_cmp(szObjName, "all") != 0) {
			struct obj_data* pObject = get_obj_in_list_vis(ch, arg, ch->carrying);
			if(pObject) {
				if(!IS_OBJ_STAT(pObject, ITEM_NODROP) || IS_IMMORTAL(ch)) {
					act("Posi $p.", 1, ch, pObject, 0, TO_CHAR);
					act("$n posa $p.", 1, ch, pObject, 0, TO_ROOM);
					obj_from_char(pObject);
					obj_to_room(pObject,ch->in_room);
					check_falling_obj(pObject, ch->in_room);

					if(pObject->obj_flags.cost >= MINVALUETOHEAL) {
						send_to_room("Dai rami degli alberi di pietra si forma un "
									 "vortice di luci scintillanti.\n\r", ch->in_room);
						act("Il piccolo vortice scintillante, dopo un attimo di "
							"indecisione, avvolge $n", 0, ch, 0, 0, TO_ROOM);
						act("Il piccolo vortice scintillante, dopo un attimo di "
							"indecisione, ti avvolge", 0, ch, 0, 0, TO_CHAR);
						/* globo anti-magia: il vortice svanisce, niente cure ne' dispel */
						if(!blocked_by_anti_magic(mob, ch)) {
							spell_dispel_magic(MAESTRO_DEI_CREATORI, mob, ch, nullptr);
							spell_remove_poison(MAESTRO_DEI_CREATORI, mob, ch, nullptr);
							CastClericHeal(MAESTRO_DEI_CREATORI, mob, ch,
											ClericEnergyPower::Major);
						}
					}
				}
				else {
					if(singular(pObject))
						send_to_char("Non puoi lasciarlo, deve essere MALEDETTO!\n\r",
									 ch);
					else
						send_to_char("Non puoi lasciarli devono essere MALEDETTI!\n\r",
									 ch);
				}
			}
			else {
				send_to_char("Non hai niente del genere.\n\r", ch);
			}
		}
		else {
			act("$c0015$n$c0011 punta un ramo verso $N e dice "
				"'Puoi posare un solo oggetto alla volta.'", FALSE,
				mob, 0, ch, TO_NOTVICT);
			act("$c0015$n$c0011 punta un ramo verso te e dice "
				"'Puoi posare un solo oggetto alla volta.'", FALSE,
				mob, 0, ch, TO_VICT);
		}
		return TRUE;
	}
	else if(type == EVENT_COMMAND && cmd == CMD_FLEE && !NO_HASSLE(ch) &&
			ch != mob) {
		if(number(10, 25) > GET_DEX(ch)) {
			send_to_char("Inciampi nelle grosse radici dell'albero e cadi in "
						 "terra.\n\r", ch);
			act("$n cerca di fuggire ma inciampa nelle grosse radici dell'albero.",
				TRUE, ch, nullptr, nullptr, TO_ROOM);
			WAIT_STATE(ch, PULSE_VIOLENCE);
			GET_POS(ch) = POSITION_SITTING;
			return TRUE;
		}
	}
	else if(type == EVENT_TICK) {
		/* Ad ogni EVENT_TICK diminuisce il timer di ogni avvertito.
		 * Quando il timer raggiunge lo zero il carattere viene tolto
		 * dalla lista */
		Avvertiti* pNextCurr;
		for(pCurr = static_cast<Avvertiti*>(mob->act_ptr); pCurr; pCurr = pNextCurr) {
			pNextCurr = pCurr->pNext;
			pCurr->nTimer--;
			if(pCurr->nTimer == 0) {
				if(pCurr == static_cast<Avvertiti*>(mob->act_ptr)) {
					mob->act_ptr = pCurr->pNext;
				}
				else {
					Avvertiti* pTmp;
					for(pTmp = static_cast<Avvertiti*>(mob->act_ptr); pTmp && pTmp->pNext != pCurr;
							pTmp = pTmp->pNext);
					if(pTmp) {
						pTmp->pNext = pCurr->pNext;
					}
				}
				free(pCurr);
			}
		}

		if(mob->specials.hunting) {
			mob->persist = 0;
			mob->specials.hunting = nullptr;
			mob->hunt_dist = 0;
		}

		if(IS_SET(mob->specials.act, ACT_SENTINEL) &&
				mob->lStartRoom > 0 && mob->lStartRoom != mob->in_room) {
			// Torna a casa se non lo e' gia'.
			if(SentinelBackHome(mob)) {
				return TRUE;
			}
		}
	}
	else if(type == EVENT_DEATH) {
		/* In caso di morte del mob, libera la memoria. */
		while(mob->act_ptr != nullptr) {
			pCurr = static_cast<Avvertiti*>(mob->act_ptr);
			mob->act_ptr = pCurr->pNext;
			free(pCurr);
		}
	}
	return FALSE;
}

/***************************************************************************
 * LegionariV viene attaccata ai legionari della V legione.
 * Se attaccati si chiamano fra loro, altrimenti attaccano se qualcuno
 * ha l'insegna della V legione (oggetto #14009)
 ***************************************************************************/
#define OBJ_INSEGNA5LEGIO 14009
#define IsLegionarioV( ch ) ( (ch)->nr == 12014 || (ch)->nr == 12015 ||                               (ch)->nr == 12016 || (ch)->nr == 12017 ||                               (ch)->nr == 12021 || (ch)->nr == 12038 ||                               (ch)->nr == 12045 )

MOBSPECIAL_FUNC(LegionariV) {
	if(type == EVENT_TICK && AWAKE(mob)) {
		if(mob->specials.fighting && !check_soundproof(mob)) {
			if(number(1, 6) > 3) {
				char szBuf[ 180 ];
				struct char_data* pMob;
				int nNumber;

				snprintf(szBuf, sizeof(szBuf), "$c0015%s$c0009 grida 'Legionari a me! "
						"Ho bisogno del vostro aiuto'\n\r",
						GET_NAME_DESC(mob));
				CAP(szBuf);
				send_to_zone(szBuf, mob);

				for(pMob = character_list, nNumber = 3; pMob && nNumber;
						pMob = pMob->next) {
					if(IS_NPC(pMob) && IsLegionarioV(pMob) && pMob != mob &&
							!pMob->specials.fighting &&
							!IS_SET(pMob->specials.act, ACT_HUNTING) &&
							number(1, 3) == 1) {
						SetHunting(pMob, mob->specials.fighting);
						nNumber--;
					}
				}
			} /* if( number( 1, 6 ) > 3 ) */
		} /* if( mob->specials.fighting && !check_soundproof( mob ) ) */
		else if(!mob->specials.fighting) {
			for(struct char_data* p = real_roomp(mob->in_room)->people; p;
					p = p->next_in_room) {
				if(CAN_SEE(mob, p)) {
					struct obj_data* pObj;
					for(pObj = p->carrying; pObj; pObj = pObj->next_content) {
						if(CAN_SEE_OBJ(mob, pObj) && pObj->item_number >= 0 &&
								obj_index[ pObj->item_number ].iVNum == OBJ_INSEGNA5LEGIO) {
							act("$c0015$n$c0011 punta il dito verso $N e dice "
								"'Ma quella e' la nostra insegna'.", FALSE, mob, 0, p,
								TO_ROOM);
							hit(mob, p, TYPE_UNDEFINED);
							return TRUE;
						}
					}
				}
			}
		} /* if( !mob->specials.fighting ) */
	} /* if( type == EVENT_TICK && AWAKE( mob ) ) */
	return FALSE;
}


/****************************************************************************
*  Teleporta i presenti se all'interno di certi livelli. Room Procedure
* ****************************************************************************/
ROOMSPECIAL_FUNC(sTeleport) {
	const char* p;
	char dir[256];
	char lev1[256];
	char lev2[256];
	char msg[256];
	int ndir,nlev1,nlev2;
	p=room->specparms;
	p=one_argument(p,dir);
	p=one_argument(p,lev1);
	p=one_argument(p,lev2);
	only_argument(p,msg);
	ndir=atoi(dir);
	nlev1=atoi(lev1);
	nlev2=atoi(lev2);
	if(type == EVENT_COMMAND) {
		if((cmd != ndir) ||
				((GetMaxLevel(ch)>=nlev1) && (GetMaxLevel(ch)<=nlev2))) {
			return(FALSE);
		}
		else {
			if(!msg[0]) {
				snprintf(msg, sizeof(msg),"Una forza oscura ti impedisce di passare");
			}

			std::string out_msg = msg;
			out_msg += "\r\n";
			send_to_char(out_msg.c_str(), ch);
			return TRUE;
		}
	}
	return FALSE;
}
/****************************************************************************
*  Blocca il passaggio in una certa direzione. Room Procedure
****************************************************************************/
ROOMSPECIAL_FUNC(BlockWay) {
	const char* p;
	char dir[256];
	char lev1[256];
	char lev2[256];
	char msg[256];
	int ndir,nlev1,nlev2;
	p=room->specparms;
	p=one_argument(p,dir);
	p=one_argument(p,lev1);
	p=one_argument(p,lev2);
	only_argument(p,msg);
	ndir=atoi(dir);
	nlev1=atoi(lev1);
	nlev2=atoi(lev2);
	if(type == EVENT_COMMAND) {
		if((cmd != ndir) || ((GetMaxLevel(ch)>=nlev1) && (GetMaxLevel(ch)<=nlev2))) {
			return(FALSE);
		}
		else {
			if(!msg[0]) {
				snprintf(msg, sizeof(msg),"Una forza oscura ti impedisce di passare");
			}

			std::string out_msg = msg;
			out_msg += "\r\n";
			send_to_char(out_msg.c_str(), ch);
			return TRUE;
		}
	}
	return FALSE;
}
/****************************************************************************
*  Blocca il passaggio in una certa direzione. Mob/Obj Procedure
****************************************************************************/
MOBSPECIAL_FUNC(MobBlockWay) {
	const char* p;
	char dir[256];
	char lev1[256];
	char lev2[256];
	char msg[256];
	int ndir,nlev1,nlev2;
	p=GET_SPEC_PARM(mob);
	p=one_argument(p,dir);
	p=one_argument(p,lev1);
	p=one_argument(p,lev2);
	only_argument(p,msg);
	ndir=atoi(dir);
	nlev1=atoi(lev1);
	nlev2=atoi(lev2);
	if(type == EVENT_COMMAND) {
		if((cmd != ndir) ||
				((GetMaxLevel(ch)>=nlev1) && (GetMaxLevel(ch)<=nlev2))) {
			return(FALSE);
		}
		else {
			if(!msg[0]) {
				snprintf(msg, sizeof(msg),"Una forza oscura ti impedisce di passare");
			}
			std::string out_msg = msg;
			out_msg += "\r\n";
			act(out_msg.c_str(), FALSE, mob, 0, ch, TO_VICT);
			act("$n dice qualcosa a $N.", FALSE, mob, 0, ch, TO_NOTVICT);
			return TRUE;
		}
	}
	return FALSE;
}
MOBSPECIAL_FUNC(spTest) {
	char msg[256];
	snprintf(msg, sizeof(msg),"Char=%s Mob=%s Arg=%s evento=%d comando=%d",
			GET_NAME(ch),GET_NAME(mob),arg,type,cmd);
	act(msg, FALSE, mob, 0, ch, TO_ROOM);
	return(FALSE);
}

MOBSPECIAL_FUNC(Esattore) {
	if(cmd != CMD_GIVE) {
		return(FALSE);
	}
	/* Questo mob consente di togliersi xp. Viene usato da
	 * superni 58 - 59 per esigere i pagamenti in xp
	 * Per evitare abusi, deve essere il PC stesso che dona gli xp
	 * */
	const long long amount = parse_amount(arg != nullptr ? arg : "").value_or(0);
	const long long xp = amount / std::max(HowManyClasses(ch), 1);
	if(xp > GET_EXP(ch)) {
		do_say(mob, "Non hai abbastanza esperienza", CMD_SAY);
		return(FALSE);
	}
	GET_EXP(ch) -= static_cast<int>(xp);
	const std::string shout = std::string(GET_NAME(ch)) + " ha donato " + format_thousands(xp) +
							  " punti esperienza (per ogni classe) per la gloria del Clan";
	do_shout(mob, shout.c_str(), CMD_SAY);
	return(TRUE);
}

MOBSPECIAL_FUNC(spGeneric) {
	const char* p;
	char msg[256];
	if(mob == ch) {
		return(FALSE);
	}
	p=GET_SPEC_PARM(mob);
	snprintf(msg, sizeof(msg),"Char=%s Mob=%s Arg=%s evento=%d comando=%d parms=%s",
			GET_NAME(ch),GET_NAME(mob),arg,type,cmd,p?p:"");
	act(msg, FALSE, mob, 0, ch, TO_ROOM);
	return(FALSE);
}


MOBSPECIAL_FUNC(ForceMobToAction)
/*Specparms:
* ncmd1: comando (numero) trigger
* trg1: 1=si, 0=no(se si, l'oggetto del comando deve essere il mob che ha la
*       special )
* nmob: vnum del mob che deve eseguire l'azione (0 = self)
* cmd2: comando (testo)
* trg2: 1 sul pc, 0 senza oggetto
* msg: testo libero comando da eseguire dopo l'azione principale
* il comando viene costruito cosi'
* primo comando: nmob esegue cmd2 [pc se trg2]
* secondo comando: msg
* */

{
	const char* p;
	char cmd1[256];
	char trg1[256];
	char mobnum[256];
	char cmd2[256];
	char trg2[256];
	char msg[256];
	char actinfo[256];
	char buf[1024];
	int ncmd1,ntrg1,nmob,ntrg2;
	struct char_data* killer;
	p=GET_SPEC_PARM(mob);
	p=one_argument(p,cmd1);
	p=one_argument(p,trg1);
	p=one_argument(p,mobnum);
	p=one_argument(p,cmd2);
	p=one_argument(p,trg2);
	only_argument(p,msg);
	arg=one_argument(arg,actinfo);
	ncmd1=atoi(cmd1);
	ntrg1=atoi(trg1);
	nmob=atoi(mobnum);
	ntrg2=atoi(trg2);
	if(type == EVENT_COMMAND) {
		if((cmd == ncmd1) && (ch!=mob)) {
			if(!ntrg1 || (!strncasecmp(GET_NAME(mob),actinfo,strlen(actinfo)) && strlen(actinfo))) {
				/* Il comando aveva come target il mob della special! */
				killer=FindMobInRoomWithVNum(real_roomp(ch->in_room)->number,
											 nmob);
				if(!killer) {
					return(FALSE);
				}
				if(ntrg2) {
					snprintf(buf, sizeof(buf),"%s %s",cmd2,GET_NAME(ch));
					command_interpreter(killer,buf);
					snprintf(buf, sizeof(buf),"%s",msg);
					command_interpreter(killer,buf);
				}
				else {
					snprintf(buf, sizeof(buf),"%s",msg);
					command_interpreter(killer,buf);
					snprintf(buf, sizeof(buf),"%s %s",cmd2,GET_NAME(ch));
					command_interpreter(killer,buf);
				}

				return TRUE;
			}

		}
	}
	return FALSE;
}
/* Agganciata ad un oggetto questa procedura permette di ingannare identify.
 * Infatti il danno dell'arma NON E' quello caricato nelle stat dell'oggetto,
 * ma quello restituito da questa special
 * */
OBJSPECIAL_FUNC(TrueDam) {
	int numero=0;
	int faccie=0;
	int bonus=0;
	char buf[50];
	if(type != EVENT_FIGHTING) {
		return(FALSE);
	}
	sscanf(obj_index[cmd].specparms," %dd%d %d",&numero,&faccie,&bonus);
	if(IsTest()) {
		snprintf(buf, sizeof(buf),"Applicato dam da proc: %dd%d %d\n\r",numero,faccie,bonus);
		act(buf, FALSE, ch, 0, 0, TO_CHAR);
	}

	return (dice(numero,faccie)+bonus);
}

void trap_obj_damage(struct char_data* v, int damtype, int amnt, struct obj_data* t) {
	amnt = SkipImmortals(v, amnt,damtype);
	if(amnt == -1) {
		return;
	}

	if(IS_AFFECTED(v, AFF_SANCTUARY)) {
		amnt = MAX((int)(amnt/2), 0);    /* Max 1/2 damage when sanct'd */
	}

	amnt = PreProcDam(v, damtype, amnt, -1);

	if(saves_spell(v, SAVING_PETRI)) {
		amnt = MAX((int)(amnt/2),0);
	}

	DamageStuff(v, damtype, amnt, 5);

	amnt=MAX(amnt,0);

	GET_HIT(v)-=amnt;
	alter_hit(v,0);

	update_pos(v);

	//TrapDam(v, damtype, amnt, t);

	InformMess(v);
	if(GET_POS(v) == POSITION_DEAD) {
		if(!IS_NPC(v)) {
			if(real_roomp(v->in_room)->name) {

				mudlog(LOG_PLAYERS, "%s killed by an obj_trap at %s",
					   GET_NAME(v), real_roomp(v->in_room)->name);
				/*ALAR: DEATH */
			}

		}
		else {
			mudlog(LOG_CHECK, "%s killed by an obj_trap.", GET_NAME_DESC(v));
		}

		die(v, 0, nullptr);
	}
}

OBJSPECIAL_FUNC(trap_obj) {
	struct char_data* v;
	int tipo=0;
	int tick=0;
	int level=0;
	int true_type=0;
	char msg[256];
	const char* p;
	char ctipo[256];
	char ctick[256];
	char clevel[256];

	if(!ch) {
		//funziona solo se droppato
		if(obj->in_room == NOWHERE) {
			return(FALSE);
		}

		p=obj_index[obj->item_number].specparms;
		p=one_argument(p,ctipo);
		p=one_argument(p,ctick);
		p=one_argument(p,clevel);
		only_argument(p,msg);
		tipo=atoi(ctipo);
		tick=atoi(ctick);
		level=atoi(clevel);
		level = level * number(1,4);

		obj->obj_flags.value[0]++;
		if(obj->obj_flags.value[0] == tick) {
			obj->obj_flags.value[0] = 0;

			switch(tipo) {
			case 1:
				true_type = SPELL_FIREBALL;
				break;
			case 2:
				true_type = SPELL_ACID_BLAST;
				break;
			case 3:
				true_type = SPELL_CONE_OF_COLD;
				break;
			case 4:
				true_type = SPELL_LIGHTNING_BOLT;
				break;
			case 5:
				true_type = SPELL_COLOUR_SPRAY;
				break;
			case 6:
				true_type = TYPE_BLUDGEON;
				break;
			case 7:
				true_type = TYPE_PIERCE;
				break;
			case 8:
				true_type = TYPE_SLASH;
				break;
			case 9:
				true_type = 0;
				break;
			case 10:
				true_type = 0;
				break;
			case 11:
				true_type = 0;
				break;
			case 12:
				true_type = 0;
				break;
			case 13:
				true_type = 0;
				break;
			default:
				break;
			}

			for(v = real_roomp(obj->in_room)->people; v; v = v->next_in_room) {
				send_to_char("\n\r",v);
				send_to_char(msg,v);
				send_to_char("\n\r",v);
				trap_obj_damage(v,true_type,level,obj);
			}

		}
	}

	return (FALSE);
}

/* Idem come sorap, ma modifica il to-hit */
OBJSPECIAL_FUNC(ModHit) {
	int bonus=0;
	char buf[50];
	if(type != EVENT_FIGHTING) {
		return(FALSE);
	}
	sscanf(obj_index[cmd].specparms," %d ",&bonus);
	if(IsTest()) {
		snprintf(buf, sizeof(buf),"Applicato bonus da proc: %d\n\r",bonus);
		act(buf, FALSE, ch, 0, 0, TO_CHAR);
	}
	return (bonus);
}

#define WARLOCK_MOB 18419
#define WARLOCK_ROOM 18463
MOBSPECIAL_FUNC(banshee_lorelai) {
	struct char_data* pWarlock;
	struct char_data* vict;

	if(type == EVENT_DEATH && ch->in_room == WARLOCK_ROOM) {
		if((pWarlock = read_mobile(real_mobile(WARLOCK_MOB), REAL))) {
			char_to_room(pWarlock, WARLOCK_ROOM);
			act("Come $n muore, senti un lamento agghiacciante e il cadavere nella bara, "
				"in preda alle convulsioni, riesce angosciosamente a mettersi "
				"in posizione eretta.", FALSE, mob, nullptr, pWarlock, TO_ROOM);
			act("$c0015[$c0013$n$c0015] dice 'Maledetti, avete ucciso la mia Principessa!\n\r"
				"La vostra ricompensa sara' la $c0011MORTE$c0015!'",
				FALSE, pWarlock, nullptr, nullptr, TO_ROOM);

			vict = FindVictim(pWarlock);
			if(!vict) {
				return(FALSE);
			}

			/*WAIT_STATE(pWarlock, PULSE_VIOLENCE*2); non lagga il mob */
			do_hit(pWarlock, GET_NAME(vict), 0);

		}
		return(TRUE);
	}

	if(type != EVENT_TICK) {
		return(FALSE);
	}

	if(!AWAKE(ch)) {
		return(FALSE);
	}

	static const int wards_ik[] = { PORTRAIT_LORELAI_IK, -1 };
	return(banshee_common(ch, cmd, arg, mob, type, wards_ik,
		"$n vede il ritratto di Lorelai indossato da $N e si ritrae con un lamento."));

}

/*
	Diamo un po' di vita ad alcuni mob! Con questa procedura un mob marchiato come "Interact" reagisce a
	specifici comandi dati da un piggi *** Flyp 20020204 ***
*/

MOBSPECIAL_FUNC(Interact) {
	struct char_data* interattivo;
	char argument[128];

	if(type != EVENT_COMMAND) {
		return TRUE;
	}

	interattivo = FindMobInRoomWithFunction(mob->in_room, reinterpret_cast<genericspecial_func>(Interact));

	if(!interattivo) {
		return TRUE;
	}

	/*
	per ora basta fare cosi', visto che l'unico mobbo utilizzato e'
	Drunky a Myst. Se si usassero anche altri mobbi con altre spec
	Considerare il check anche sul nome *** Flyp 20030204 ***
	*/

	if(cmd==CMD_PRACTICE) {
		return(sailor(ch, cmd, arg, mob, type));
	}


	if(cmd == CMD_ASK) {
		only_argument(arg, argument);

		if(!CAN_SEE(mob,ch)) {
			act("$N ti dice 'Non do retta a chi non vedo...!'.", FALSE, ch, 0, mob, TO_CHAR);
			return TRUE ;
		}

		if(strstr(argument,"info")) {
			if(GetMaxLevel(ch) >= NOVIZIO && GetMaxLevel(ch) < ALLIEVO) {
				act("$N ti dice: 'Perche' non provi a picchiare i burocrati, dovrebbe essere divertente'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= ALLIEVO && GetMaxLevel(ch) < APPRENDISTA) {
				act("$N ti dice: 'ALLIEVO!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= APPRENDISTA && GetMaxLevel(ch) < INIZIATO) {
				act("$N ti dice: 'APPRENDISTA!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= INIZIATO && GetMaxLevel(ch) < ESPERTO) {
				act("$N ti dice: 'INIZIATO!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= ESPERTO && GetMaxLevel(ch) < MAESTRO) {
				act("$N ti dice: 'ESPERTO!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= MAESTRO && GetMaxLevel(ch) < BARONE) {
				act("$N ti dice: 'MAESTRO!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= BARONE && GetMaxLevel(ch) < PRINCIPE) {
				act("$N ti dice: 'BARONE!!'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
			if(GetMaxLevel(ch) >= PRINCIPE) {
				act("$N ti dice: 'Sei abbastanza esperto per sapere dove andare... O almeno lo dovresti essere...'", FALSE, ch, 0, mob, TO_CHAR);
				return TRUE;
			}
		}
		else {
			act("$N ti dice: 'Machecazz' stai a di'?!?'!!", FALSE, ch, 0, mob, TO_CHAR);
			return TRUE;
		}

		if(strstr(argument,"nani")) {
			act("$N ti dice 'Partendo da myst:\n\rSegui  la strada carovaniera dell'est...\n\rquando le montagne ti sbarreranno il passaggio,\n\recco che guardando verso nord potrai intravedere l'opera dei nani...\n\rma sta attento perche' non sono i soli a vivere da quelle parti...'",
				FALSE, ch, 0, mob, TO_CHAR);
			return TRUE;
		}
		else {
			act("$N ti dice: 'Machecazz' stai a di'?!?'!!", FALSE, ch, 0, mob, TO_CHAR);
			return TRUE;
		}

	}
	return FALSE;
}


// ACIDUS 2003 - Fucina, da usare con skill Miner
#define NUM_COMB 10     //Numero di combinazioni esistenti
#define N_TAB 76        //Lunghezza massima della tabella dei componenti
MOBSPECIAL_FUNC(Capo_Fucina) {
	struct obj_data* obj;
	int iVNum, found, i, k, c, r_num, built;
	struct tab_lingotti {
		int comb;                 //numero combinazione
		int vnum;                 //vnum del componente richiesto
		struct obj_data* oggetto; //oggetto richiesto
	};

	//Tabella delle combinazioni possibili
	struct tab_lingotti ctab[N_TAB]= {
		{1,19508,nullptr},
		{1,19508,nullptr},
		{1,19508,nullptr},
		{1,19508,nullptr},
		{1,19508,nullptr},
		{2,19507,nullptr},
		{2,19507,nullptr},
		{2,19507,nullptr},
		{2,19507,nullptr},
		{2,19507,nullptr},
		{3,19506,nullptr},
		{3,19506,nullptr},
		{3,19506,nullptr},
		{3,19506,nullptr},
		{3,19506,nullptr},
		{4,19505,nullptr},
		{4,19505,nullptr},
		{4,19505,nullptr},
		{4,19505,nullptr},
		{4,19505,nullptr},
		{5,19504,nullptr},
		{5,19504,nullptr},
		{5,19504,nullptr},
		{5,19504,nullptr},
		{5,19504,nullptr},
		{6,19500,nullptr},
		{6,19500,nullptr},
		{6,19500,nullptr},
		{6,19500,nullptr},
		{6,19500,nullptr},
		{7,19500,nullptr},
		{7,19500,nullptr},
		{7,19500,nullptr},
		{7,19504,nullptr},
		{7,19504,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{8,19501,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{9,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19502,nullptr},
		{10,19503,nullptr},
		{10,19503,nullptr},
	};

	long lingotto[NUM_COMB+1];   //tabella dei lingotti prodotti dalle varie combinazioni
	lingotto[1]=19538;
	lingotto[2]=19539;
	lingotto[3]=19540;
	lingotto[4]=19541;
	lingotto[5]=19542;
	lingotto[6]=19543;
	lingotto[7]=19544;
	lingotto[8]=19546;  //test fatto nel loop per aggiungere gli altri 3 lingotti
	lingotto[9]=19547;
	lingotto[10]=19548;


	if(type != EVENT_COMMAND) {
		return(TRUE);
	}


	if(cmd == CMD_NOD) {
		built = FALSE;
		k = 1;
		while(k <= NUM_COMB) {
			//Testo la combinazione k
			obj = mob->carrying;
			while(obj) {
				iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
				found = FALSE;
				i = 0;
				while(!found && (i<N_TAB)) {
					if((ctab[i].comb == k) && (ctab[i].vnum == iVNum) && !(ctab[i].oggetto)) {
						ctab[i].oggetto = obj;
						found = TRUE;
					}
					i = i+1;
				}
				obj = obj->next_content;
			}
			found = TRUE; //Appena trovo un vnum che non ha l'oggetto associato, faccio fallire
			i = 0;
			while(found && (i<N_TAB)) {
				if((ctab[i].comb == k) && !(ctab[i].oggetto)) {
					found = FALSE;
				}
				i = i+1;
			}
			//Se e' tutto ok cancello i componenti e creo il lingotto
			if(found) {
				i = 0;
				while(i<N_TAB) {
					if((ctab[i].comb == k) && (ctab[i].oggetto)) {
						obj_from_char(ctab[i].oggetto);
						extract_obj(ctab[i].oggetto);
					}
					i = i+1;
				}
				if(k == 8) {  //do i 3 lingotti di piombo
					for(c = 0; c < 3; c++) {
						r_num = real_object(19545);
						obj = read_object(r_num, REAL);
						obj_to_char(obj,ch);
					}
				}

				r_num = real_object(lingotto[k]);
				if(r_num > 0) {
					obj = read_object(r_num, REAL);
					obj_to_char(obj,ch);
					act("[$N] ti dice 'Ecco fatto!!'",FALSE,ch,0,mob,TO_CHAR);

                // Bar Achievement
                    if(k == 8)
                    {
                        for(c = 0; c < 4; c++)
                        {
                            if(IS_POLY(ch))
                            {
                                ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_BAR] += 1;
                                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                                }
                            }
                            else
                            {
                                ch->specials.achievements[OTHER_ACHIE][ACHIE_BAR] += 1;
                                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(ch->specials.act, PLR_ACHIE);
                                }
                            }
                            CheckAchie(ch, ACHIE_BAR, OTHER_ACHIE);
                        }
                    }
                    else
                    {
                        if(IS_POLY(ch))
                        {
                            ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_BAR] += 1;
                            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                            {
                                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                            }
                        }
                        else
                        {
                            ch->specials.achievements[OTHER_ACHIE][ACHIE_BAR] += 1;
                            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                            {
                                SET_BIT(ch->specials.act, PLR_ACHIE);
                            }
                        }
                        CheckAchie(ch, ACHIE_BAR, OTHER_ACHIE);
                    }

                // GoldenBar Achievement
                    if(k == 4)
                    {
                        if(IS_POLY(ch))
                        {
                            ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_GOLDENBAR] += 1;
                            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                            {
                                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                            }
                        }
                        else
                        {
                            ch->specials.achievements[OTHER_ACHIE][ACHIE_GOLDENBAR] += 1;
                            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                            {
                                SET_BIT(ch->specials.act, PLR_ACHIE);
                            }
                        }
                        CheckAchie(ch, ACHIE_GOLDENBAR, OTHER_ACHIE);
                    }

					built = TRUE;
				}
			}
			k = k +1;
		} //fine loop sulle combinazioni possibili

		if(!built) act("[$N] ti dice 'Non mi far perdere tempo!! Con questa roba non ci faccio nulla!!'"
						   ,FALSE,ch,0,mob,TO_CHAR);
		return(TRUE);
	}

	return(FALSE);
}

OBJSPECIAL_FUNC(msg_obj) {
	int numero;
	int num_msg, diffusione;  //diffusione: 1=stanza, 2=zona, 3=mondo
	struct room_data* rp;
	struct char_data* tmp, *tmp2;

	//if (type != EVENT_COMMAND) return(FALSE);

	if(obj->iGeneric==0) {

		if(obj->in_room == NOWHERE) {
			return(FALSE);
		}
		rp = real_roomp(obj->in_room);

		for(tmp = rp->people; tmp; tmp = tmp2) {
			tmp2 = tmp->next_in_room;
			if(IS_PC(tmp) || IS_POLY(tmp)) {
				sscanf(obj_index[obj->item_number].specparms,"%d %d",&num_msg,&diffusione);
				numero = room_of_object(obj);
				obj->iGeneric=1;                  //al prossimo giro il msg non compare pi�

				switch(num_msg) {
				case 1:
					send_to_room("\n\r",numero);
					send_to_room("Un innaturale vento si alza, cogliendoti impreparato. Polvere, sabbia e pietre si\n\r",numero);
					send_to_room("fanno pigramente trasportare dalla brezza che porta in se' una voce tetra e terribile...\n\r",numero);
					send_to_room("\n\r",numero);
					send_to_room("'$c0008La Torre del $c0001Sangue$c0008, il cuore dell'impero di Xarah, dove venivano\n\r",numero);
					send_to_room("$c0008forgiati gli uomini d'arme al servizio del Culto di Thion. L'onore e la forza resero\n\r",numero);
					send_to_room("$c0008grande quest'ordine, la superbia e l'arroganza segnarono la sua fine...\n\r",numero);
					send_to_room("\n\r",numero);
					send_to_room("$c0008Osserva Straniero, e sii testimone del destino dei Cavalieri di Xarah...'$c0007\n\r",numero);
					send_to_room("\n\r",numero);
					break;
				case 2:
					send_to_room("\n\r",numero);
					send_to_room("Un gelo improvviso cala sulla citta', provocandoti brividi e tremiti fin dentro le ossa.\n\r",numero);
					send_to_room("Un grido straziato e incomprensibile scoppia in un boato di suoni, accompagnando una\n\r",numero);
					send_to_room("voce suadente...\n\r",numero);
					send_to_room(" \n\r",numero);
					send_to_room("'$c0008Queste sono le rovine di Xarah, l'orgoglio di Thion tramutatosi nella sua miseria. \n\r",numero);
					send_to_room("$c0008Gli abitanti comuni vennero stritolati nella morsa delle rocce, morendo per aver abbracciato \n\r",numero);
					send_to_room("$c0008il culto del Dio dell'Ombra...$c0007' \n\r",numero);
					send_to_room(" \n\r",numero);
					send_to_room("$c0004La voce si fa piu' sottile, quasi un sibilo$c0007\n\r",numero);
					send_to_room(" \n\r",numero);
					send_to_room("'$c0008E fu a loro che tocco' la miglior sorte...$c0007'\n\r",numero);
					send_to_room(" \n\r",numero);
					break;
				case 3:
					send_to_room(" \n\r",numero);
					send_to_room("Un eco lontano, remoto, affiora quando varchi la soglia della Torre dei Sortilegi. Un tono\n\r",numero);
					send_to_room("greve si diffonde nell'aria, recitando queste parole :\n\r",numero);
					send_to_room(" \n\r",numero);
					send_to_room("'$c0008La Torre dei Maghi di Xarah venne colpita dalla maledizione di Alar l'Oscuro fin\n\r",numero);
					send_to_room("$c0008dalle sue fondamenta, appestando la stessa struttura che gli usufruitori di magia credevano\n\r",numero);
					send_to_room("$c0008inaccessibile a qualsiasi sortilegio$c0007'\n\r",numero);
					send_to_room(" \n\r",numero);
					send_to_room("'$c0008La loro stessa illusione fu la punizione decretata dall'Oscuro, quando il contagio si\n\r",numero);
					send_to_room("$c0008diffuse tra i neofiti per passare poi ai Maestri, che videro le proprie capacita' magiche,\n\r",numero);
					send_to_room("$c0008di cui andavano orgogliosi sin dall'alba dei tempi, diminuire fin quasi a scomparire come\n\r",numero);
					send_to_room("$c0008neve al sole...$c0007'\n\r",numero);
					send_to_room(" \n\r",numero);
					break;
				case 4:
					send_to_room("\n\r",numero);
					send_to_room("Fiumi di parole vengono riversate nella tua mente con la stessa intensita' del fragore di un\n\r",numero);
					send_to_room("fulmine che riempie l'aria, costringendoti a portare le mani alle orecchie per non impazzire...\n\r",numero);
					send_to_room("\n\r",numero);
					send_to_room("'$c0001La Torre delle $c0008Ombre$c0001, Ove il peccato venne consumato piu' che in ogni altro\n\r",numero);
					send_to_room("$c0001luogo di questa citta'... Qui ebbero inizio i natali della citta' e della sua antica dinastia,\n\r",numero);
					send_to_room("$c0001e sempre qui il sacrilego popolo di Xarah venne incontro al proprio destino$c0007'\n\r",numero);
					send_to_room("\n\r",numero);
					break;
				case 5:
					send_to_room("\n\r",numero);
					send_to_room("Improvvisamente cala il silenzio, come se la realta' che ti circonda desiderasse prendere parte\n\r",numero);
					send_to_room("a cio' che sta per accadere... sussurri portati dal vento sembrano chiederti se sarai tu colui\n\r",numero);
					send_to_room("che spezzera' il giogo dell'Oscuro.\n\r",numero);
					send_to_room("'$c0006Le Porte del Santuario sono ora aperte$c0007' sibila qualcuno all'interno del tempio.\n\r",numero);
					send_to_room("'$c0006Sono aperte per te...$c0007'\n\r",numero);
					send_to_room("\n\r",numero);
					break;
				default:
					return(FALSE);
				}
				return(FALSE);
			}


		}
	}

	return(FALSE);
}

#define THION_MOB 19719
#define THION_ROOM 19755
OBJSPECIAL_FUNC(thion_loader) {
	int numero, iVnum, percent, r_num, r_num2;
	int x1 = 0;
	int x2 = 0;
	int x3 = 0;
	int x4 = 0;
	int x5 = 0;
	int x6 = 0;
	int x7 = 0;
	struct obj_data* tmp;
	struct obj_data* obj_object;
	struct obj_data* sub_object;
	struct char_data* pThion;


	if(obj->iGeneric==0) {
		for(tmp = obj->contains; tmp; tmp = tmp->next_content) {
			iVnum = (tmp->item_number >= 0) ? obj_index[tmp->item_number].iVNum : 0;
			switch(iVnum) {
			case 19705:
				x1 = 1;
				break;
			case 19706:
				x2 = 1;
				break;
			case 19715:
				x3 = 1;
				break;
			case 19716:
				x4 = 1;
				break;
			case 19722:
				x5 = 1;
				break;
			case 19739:
				x6 = 1;
				break;
			case 19740:
				x7 = 1;
				break;
			default:
				break;
			}
			if(x1+x2+x3+x4+x5+x6+x7 == 7) {
				numero = room_of_object(obj);
				send_to_room(" \n\r",numero);
				send_to_room("Non appena poni l'ultimo pezzo nell'altare le pareti del tempio cominciano a vibrare, mentre il\n\r",numero);
				send_to_room("pavimento pare lentamente sfaldarsi sotto i tuoi piedi. L' $c0008Altare$c0007 sembra animarsi,\n\r",numero);
				send_to_room("colorandosi di un inquietante alone purpureo, mentre il tempio cade vittima dell'abbraccio\n\r",numero);
				send_to_room("gelido e silenzioso delle tenebre...\n\r",numero);
				send_to_room(" \n\r",numero);
				send_to_room("$c0008... E, in lontananza, l'eco di una folle risata rimbomba tra le pareti del Santuario della Luna...$c0007\n\r",numero);
				send_to_room(" \n\r",numero);

				if((pThion = read_mobile(real_mobile(THION_MOB), REAL))) {
					char_to_room(pThion, THION_ROOM);
				}

				//estrazione casuale del premio
				percent = number(1,100);

				if(percent <= 10) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19755);
                    }
                    else if(percent > 68 && percent <= 76)
                    {
                        r_num = real_object(19780);
                    }
                    else if(percent > 76 && percent <= 84)
                    {
                        r_num = real_object(19779);
                    }
                    else if(percent > 84 && percent <= 92)
                    {
                        r_num = real_object(19778);
                    }
                    else if(percent > 92 && percent <= 100)
                    {
                        r_num = real_object(19777);
                    }
				}
				else if(percent > 10 && percent <= 20) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19756);
                    }
                    else if(percent > 68 && percent <= 76)
                    {
                        r_num = real_object(19781);
                    }
                    else if(percent > 76 && percent <= 84)
                    {
                        r_num = real_object(19782);
                    }
                    else if(percent > 84 && percent <= 92)
                    {
                        r_num = real_object(19783);
                    }
                    else if(percent > 92 && percent <= 100)
                    {
                        r_num = real_object(19784);
                    }
				}
				else if(percent > 20 && percent <= 35) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19757);
                    }
                    else if(percent > 68 && percent <= 76)
                    {
                        r_num = real_object(19785);
                    }
                    else if(percent > 76 && percent <= 84)
                    {
                        r_num = real_object(19786);
                    }
                    else if(percent > 84 && percent <= 92)
                    {
                        r_num = real_object(19787);
                    }
                    else if(percent > 92 && percent <= 100)
                    {
                        r_num = real_object(19788);
                    }
				}
				else if(percent > 35 && percent <= 45) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19758);
                    }
                    else if(percent > 68 && percent <= 84)
                    {
                        r_num = real_object(19789);
                    }
                    else if(percent > 84 && percent <= 100)
                    {
                        r_num = real_object(19790);
                    }
				}
				else if(percent > 45 && percent <= 55) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19759);
                    }
                    else if(percent > 68 && percent <= 84)
                    {
                        r_num = real_object(19791);
                    }
                    else if(percent > 84 && percent <= 100)
                    {
                        r_num = real_object(19792);
                    }
				}
				else if(percent > 55 && percent <= 70) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19760);
                    }
                    else if(percent > 68 && percent <= 76)
                    {
                        r_num = real_object(19793);
                    }
                    else if(percent > 76 && percent <= 84)
                    {
                        r_num = real_object(19794);
                    }
                    else if(percent > 84 && percent <= 92)
                    {
                        r_num = real_object(19795);
                    }
                    else if(percent > 92 && percent <= 100)
                    {
                        r_num = real_object(19796);
                    }
				}
				else if(percent > 70 && percent <= 80) {
                    percent = number(1,100);
                    if(percent <= 68)
                    {
                        r_num = real_object(19761);
                    }
                    else if(percent > 68 && percent <= 76)
                    {
                        r_num = real_object(19699);
                    }
                    else if(percent > 76 && percent <= 84)
                    {
                        r_num = real_object(19698);
                    }
                    else if(percent > 84 && percent <= 92)
                    {
                        r_num = real_object(19697);
                    }
                    else if(percent > 92 && percent <= 100)
                    {
                        r_num = real_object(19696);
                    }
				}
				else if(percent > 80 && percent <= 85) {
                    percent = number(1,100);
                    if(percent <= 70)
                    {
                        r_num = real_object(19763);
                    }
                    else if(percent > 70 && percent <= 85)
                    {
                        r_num = real_object(19797);
                    }
                    else if(percent > 85 && percent <= 100)
                    {
                        r_num = real_object(19798);
                    }
				}
				else if(percent > 85 && percent <= 90) {
                    percent = number(1,100);
                    if(percent <= 70)
                    {
                        r_num = real_object(19766);
                    }
                    else if(percent > 70 && percent <= 85)
                    {
                        r_num = real_object(19695);
                    }
                    else if(percent > 85 && percent <= 100)
                    {
                        r_num = real_object(19694);
                    }
				}
				else if(percent > 90 && percent <= 95) {
                    percent = number(1,100);
                    if(percent <= 70)
                    {
                        r_num = real_object(19767);
                    }
                    else if(percent > 70 && percent <= 85)
                    {
                        r_num = real_object(19693);
                    }
                    else if(percent > 85 && percent <= 100)
                    {
                        r_num = real_object(19692);
                    }
				}
				else if(percent > 95 && percent <= 100) {
                    percent = number(1,100);
                    if(percent <= 70)
                    {
                        r_num = real_object(19768);
                    }
                    else if(percent > 70 && percent <= 85)
                    {
                        r_num = real_object(19690);
                    }
                    else if(percent > 85 && percent <= 100)
                    {
                        r_num = real_object(19691);
                    }
				}

				r_num2 = real_object(19773);
				obj_object = read_object(r_num2, REAL);
				sub_object = read_object(r_num, REAL);

				obj_to_char(obj_object,pThion);
				obj_to_obj(sub_object, obj_object);


				obj->iGeneric=1;                  //al prossimo giro non accade piu' nulla
				return(FALSE);
			}

		}

	}

	return(FALSE);
}

/****************************/
/* REQUIEM 2018 Quest fisse */
/****************************/
/* Tenendo conto delle procedure create da salvo per l'assegnazione
 dei premi, creiamo ora delle procedure per la creazione e l'assegnazione
 delle quest dai mob. */

/* REQUIEM 2026: helper per le quest di caccia (spawn lazy + bilanciamento
 * all'ingresso zona + rigenerazione deterministica dell'identita' della preda).
 *
 * Descrittore della caccia salvato in STATUS_QUEST->modifier. Il campo e'
 * altrimenti inutilizzato e location resta APPLY_NONE, quindi NON viene
 * applicato ad alcuna statistica: nessun cambio al formato del personaggio.
 * 0 = nessuna caccia armata.
 * Codifica: 1 + tipo*QUEST_DESC_TYPE_MUL + zona*QUEST_DESC_ZONE_MUL + offset_vnum
 * (offset in [0,99], tipo: 0 caccia, 1 salvataggio, altri futuri).
 * A quest conclusa si somma QUEST_DESC_DONE_MUL: il modifier viene salvato col
 * personaggio, quindi "conclusa" sopravvive a quit e riavvio (il set in memoria
 * g_quest_completed no). Le funzioni QuestDesc* tolgono il flag prima di
 * decodificare. Massimo ~1.3e8, dentro l'int del modifier. */
static constexpr int QUEST_DESC_ZONE_MUL = 100;
static constexpr int QUEST_DESC_TYPE_MUL = 10000000;
static constexpr int QUEST_DESC_DONE_MUL = 100000000;

static int QuestDescPack(int qtype, int zone_idx, int vnum_off) {
    return 1 + (qtype * QUEST_DESC_TYPE_MUL) + (zone_idx * QUEST_DESC_ZONE_MUL) + vnum_off;
}
static bool QuestDescValid(long m)  { return m > 0; }
static long QuestDescBase(long m)   { return (m - 1) % QUEST_DESC_DONE_MUL; }  /* senza flag conclusa */
static bool QuestDescDone(long m)   { return m > QUEST_DESC_DONE_MUL; }  /* (m-1)/DONE_MUL >= 1, senza aritmetica con segno */
static int  QuestDescType(long m)   { return static_cast<int>(QuestDescBase(m) / QUEST_DESC_TYPE_MUL); }
/* Il campo "zona" del descrittore e' una chiave d'area: zona_runtime +
 * QUEST_AREA_MUL * sotto-area (utility.hpp). QuestDescArea la restituisce
 * intera (nome, rotta, tier, stanza di spawn); QuestDescZone solo la zona di
 * runtime (confronti con room->zone). I descrittori salvati prima delle
 * sotto-aree hanno sotto-area 0 e restano validi. */
static int  QuestDescArea(long m)   { return static_cast<int>((QuestDescBase(m) % QUEST_DESC_TYPE_MUL) / QUEST_DESC_ZONE_MUL); }
static int  QuestDescZone(long m)   { return QuestDescArea(m) % QUEST_AREA_MUL; }
static int  QuestDescOffset(long m) { return static_cast<int>(QuestDescBase(m) % QUEST_DESC_ZONE_MUL); }

/* Affect STATUS_QUEST sul personaggio (nullptr se assente). */
static struct affected_type* QuestAffect(struct char_data* ch) {
    if(ch == nullptr) {
        return nullptr;
    }
    for(struct affected_type* af = ch->affected; af; af = af->next) {
        if(af->type == STATUS_QUEST) {
            return af;
        }
    }
    return nullptr;
}

/* Soggetto reale su cui ragionare (originale se in polymorph). */
static struct char_data* QuestRealSelf(struct char_data* ch) {
    if(ch != nullptr && IS_POLY(ch) && ch->desc != nullptr && ch->desc->original != nullptr) {
        return ch->desc->original;
    }
    return ch;
}

/* PRNG deterministico (xorshift32) sul seed: stessa base => stesso
 * vnum/nome/descrizione ad ogni respawn/relog, senza memorizzare stringhe. */
static unsigned int QuestSeed(struct char_data* ch, long descriptor) {
    if(descriptor > 0) {
        descriptor = 1 + QuestDescBase(descriptor);  /* stessa identita' prima e dopo la conclusione */
    }
    unsigned int h = 2166136261u;  /* FNV-1a sul nome del personaggio */
    const char* nm = (ch && ch->player.name) ? ch->player.name : "?";
    for(const char* p = nm; *p; ++p) {
        h ^= static_cast<unsigned char>(*p);
        h *= 16777619u;
    }
    h ^= static_cast<unsigned int>(descriptor) * 2654435761u;
    return h ? h : 1u;
}
static int QuestPick(unsigned int* s, int n) {  /* indice deterministico in [0, n-1] */
    if(n <= 0) {
        return 0;
    }
    unsigned int x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x ? x : 1u;
    return static_cast<int>(x % static_cast<unsigned int>(n));
}

/* Nome generato deterministicamente dal seed (come NameGenStart/Mid/End). */
static std::string QuestMobName(unsigned int seed) {
    unsigned int s = seed;
    int cs, cm, ce;
    for(cs = 0; NameGenStart[cs] != nullptr; cs++);
    for(cm = 0; NameGenMid[cm]   != nullptr; cm++);
    for(ce = 0; NameGenEnd[ce]   != nullptr; ce++);
    std::string out = NameGenStart[QuestPick(&s, cs)];
    out += NameGenMid[QuestPick(&s, cm)];
    out += NameGenEnd[QuestPick(&s, ce)];
    return out;
}

/* --- Raggiungibilita' a piedi dal Crocevia -------------------------------
 * Calcolata una volta (all'avvio, o al primo uso) allagando il mondo a partire
 * da Il Crocevia. Regole: non si attraversano le deathtrap; si puo' usare al
 * massimo UNA chiave diversa (la stessa puo' aprire piu' porte), e solo se la
 * chiave esiste; porte normali, segrete e a meccanismo (open_cmd) si passano;
 * le stanze teleport portano alla loro destinazione. Le stanze SECT_TREE non
 * si attraversano (serve l'incantesimo tree travel), quindi resta fuori anche
 * tutto cio' che sta solo dietro di esse. Una seconda mappa, che gli alberi li
 * attraversa, vale per chi ha tree travel di classe (QuestCanTreeTravel).
 * Lo stato delle porte e' quello dei reset di zona (comandi D), non quello del
 * momento: le zone si resettano solo al primo ingresso di un giocatore.
 * Serve a non istanziare prede, dispersi e oggetti in stanze dove il questante
 * non puo' arrivare, senza dover curare a mano liste di vnum. */
static constexpr long QUEST_HUB_ROOM = 3087;
static std::unordered_set<long> g_quest_reach;       /* a piedi, senza tree travel */
static std::unordered_set<long> g_quest_reach_tree;  /* come sopra, ma attraversando gli alberi */
static bool g_quest_reach_built = false;
static bool g_quest_reach_valid = false;

/* Una passata: allaga dal Crocevia e riempie 'seen'. key_ok e' il vnum dell'unica
 * chiave ammessa (-1: nessuna). 'frontier', se non nullo, raccoglie le chiavi
 * (esistenti) delle porte a chiave incontrate e lasciate chiuse. */
static void QuestReachFlood(const std::unordered_map<long long, int>& door_state, long key_ok, bool tree_ok,
                            std::unordered_set<long>& seen, std::unordered_set<long>* frontier) {
    std::vector<long> todo;
    todo.push_back(QUEST_HUB_ROOM);
    seen.insert(QUEST_HUB_ROOM);
    const auto visit = [&todo, &seen, tree_ok](long to) {
        const struct room_data* const dest = real_roomp(to);
        if(dest == nullptr || IS_SET(dest->room_flags, DEATH)) {
            return;
        }
        if(!tree_ok && dest->sector_type == SECT_TREE) {
            return;  /* RawMove: negli alberi si entra e si esce solo con tree travel */
        }
        if(seen.insert(to).second) {
            todo.push_back(to);
        }
    };
    while(!todo.empty()) {
        const long cur = todo.back();
        todo.pop_back();
        const struct room_data* const rp = real_roomp(cur);
        if(rp == nullptr || IS_SET(rp->room_flags, DEATH)) {
            continue;
        }
        for(int d = 0; d < 6; d++) {
            const struct room_direction_data* const ex = rp->dir_option[d];
            if(ex == nullptr || ex->to_room <= 0) {
                continue;
            }
            const auto it = door_state.find(static_cast<long long>(cur) * 8 + d);
            const bool has_reset = (it != door_state.end());
            const bool locked = has_reset ? (it->second == 2) : (IS_SET(ex->exit_info, EX_LOCKED) != 0);
            const bool closed = has_reset ? (it->second >= 1) : (IS_SET(ex->exit_info, EX_CLOSED) != 0);
            if(locked) {
                const long key = ex->key;
                if(key <= 0 || real_object(static_cast<int>(key)) < 0) {
                    continue;  /* chiave inesistente: muro */
                }
                if(key != key_ok) {
                    if(frontier != nullptr) {
                        frontier->insert(key);
                    }
                    continue;  /* servirebbe un'altra chiave */
                }
            }
            if(closed && ex->open_cmd != -1 && ex->open_cmd <= 0) {
                continue;  /* comando di apertura non valido: non si apre */
            }
            visit(ex->to_room);
        }
        if(rp->tele_targ > 0 && rp->tele_targ != rp->number) {
            visit(rp->tele_targ);
        }
    }
}

void QuestReachabilityBuild() {
    g_quest_reach.clear();
    g_quest_reach_tree.clear();
    g_quest_reach_built = true;
    g_quest_reach_valid = false;
    if(real_roomp(QUEST_HUB_ROOM) == nullptr) {
        mudlog(LOG_ERROR, "Quest: stanza %ld (Crocevia) assente, filtro raggiungibilita' disattivato.", QUEST_HUB_ROOM);
        return;
    }
    /* stato porte dai reset: chiave mappa = stanza*8 + direzione; 0 aperta, 1 chiusa, 2 a chiave */
    std::unordered_map<long long, int> door_state;
    for(int z = 0; z <= top_of_zone_table; z++) {
        const reset_com* const cmds = zone_table[z].cmd;
        if(cmds == nullptr) {
            continue;
        }
        for(int i = 0; cmds[i].command != 'S'; i++) {
            if(cmds[i].command == 'D') {
                door_state[static_cast<long long>(cmds[i].arg1) * 8 + cmds[i].arg2] = cmds[i].arg3;
            }
        }
    }
    /* 1) senza chiavi; 2) per ogni chiave vista sul bordo, una passata con quella sola
     * chiave: l'unione e' cio' che si raggiunge con al massimo UNA chiave diversa.
     * Il tutto due volte: senza e con tree travel. */
    int no_key = 0;
    for(int pass = 0; pass < 2; pass++) {
        const bool tree_ok = (pass == 1);
        std::unordered_set<long>& out = tree_ok ? g_quest_reach_tree : g_quest_reach;
        std::unordered_set<long> frontier;
        QuestReachFlood(door_state, -1, tree_ok, out, &frontier);
        if(!tree_ok) {
            no_key = static_cast<int>(out.size());
        }
        for(const long key : frontier) {
            std::unordered_set<long> with_key;
            QuestReachFlood(door_state, key, tree_ok, with_key, nullptr);
            out.insert(with_key.begin(), with_key.end());
        }
    }
    g_quest_reach_valid = true;
    mudlog(LOG_CHECK, "Quest: stanze raggiungibili dal Crocevia: %d senza chiavi, %d con al massimo una chiave, %d con tree travel.",
           no_key, static_cast<int>(g_quest_reach.size()), static_cast<int>(g_quest_reach_tree.size()));
}

/* tree_ok: il questante sa lanciare tree travel (vedi QuestCanTreeTravel). */
bool QuestRoomReachable(long vnum, bool tree_ok) {
    if(!g_quest_reach_built) {
        QuestReachabilityBuild();
    }
    if(!g_quest_reach_valid) {
        return true;  /* nessuna mappa: non filtro nulla */
    }
    return (tree_ok ? g_quest_reach_tree : g_quest_reach).count(vnum) > 0;
}

/* Il personaggio ha tree travel di suo: druido tra le classi, al livello
 * dell'incantesimo (8, vedi spell_list.cpp). Solo PG. */
bool QuestCanTreeTravel(struct char_data* ch) {
    return ch != nullptr && IS_PC(ch) && HasClass(ch, CLASS_DRUID)
        && GET_LEVEL(ch, DRUID_LEVEL_IND) >= 8;
}

/* Stanze della zona di runtime di 'from' raggiungibili senza uscirne (porte
 * nello stato attuale: una chiusa a chiave passa solo se la chiave esiste).
 * In caccia uscire dalla zona fa fallire l'incarico: il bersaglio deve stare in
 * un pezzo di zona collegato a quello in cui il questante e' entrato. Alcune
 * zone sono fatte di pezzi uniti solo passando da altre zone (es. le Strade
 * Carovaniere attorno al Crocevia). */
static void QuestLinkedInZone(long from, bool tree_ok, std::unordered_set<long>& out) {
    const struct room_data* const start = real_roomp(from);
    if(start == nullptr) {
        return;
    }
    const long zone = start->zone;
    std::vector<long> todo;
    todo.push_back(from);
    out.insert(from);
    const auto visit = [&todo, &out, zone, tree_ok](long to) {
        const struct room_data* const dest = real_roomp(to);
        if(dest == nullptr || dest->zone != zone || IS_SET(dest->room_flags, DEATH)) {
            return;
        }
        if(!tree_ok && dest->sector_type == SECT_TREE) {
            return;
        }
        if(out.insert(to).second) {
            todo.push_back(to);
        }
    };
    while(!todo.empty()) {
        const long cur = todo.back();
        todo.pop_back();
        const struct room_data* const rp = real_roomp(cur);
        if(rp == nullptr) {
            continue;
        }
        for(int d = 0; d < 6; d++) {
            const struct room_direction_data* const ex = rp->dir_option[d];
            if(ex == nullptr || ex->to_room <= 0) {
                continue;
            }
            if(IS_SET(ex->exit_info, EX_LOCKED) && (ex->key <= 0 || real_object(static_cast<int>(ex->key)) < 0)) {
                continue;
            }
            if(IS_SET(ex->exit_info, EX_CLOSED) && ex->open_cmd != -1 && ex->open_cmd <= 0) {
                continue;
            }
            visit(ex->to_room);
        }
        if(rp->tele_targ > 0 && rp->tele_targ != rp->number) {
            visit(rp->tele_targ);
        }
    }
}

/* true se vnum e' una stanza adatta a ospitare preda, disperso o oggetto. */
static bool QuestSpawnRoomOk(int vnum, int area_key, bool tree_ok) {
    struct room_data* rp = real_roomp(vnum);
    if(rp == nullptr || rp->zone != area_key % QUEST_AREA_MUL) {
        return false;
    }
    /* dentro una delle righe dell'area: i pezzi lasciati fuori dai sotto-range
     * (parti oltre l'acqua, pezzi di zona con un altro nome) non sono meta */
    if(!QuestRoomInArea(vnum, area_key)) {
        return false;
    }
    /* stanza effettivamente usata: deve avere una descrizione pertinente
     * (molte stanze nei range sono segnaposto inutilizzati, desc vuota) */
    if(rp->description == nullptr || strlen(rp->description) < 10) {
        return false;
    }
    /* no_mob/deathtrap/private/peaceful e stanze teleport */
    if(IS_SET(rp->room_flags, NO_MOB|DEATH|PRIVATE|PEACEFUL)) {
        return false;
    }
    /* niente spawn in stanze subacquee */
    if(rp->sector_type == SECT_UNDERWATER) {
        return false;
    }
    /* niente stanze teleport, con o senza conteggio: il pulse sposterebbe
     * preda/disperso/oggetto nella destinazione (a volte una deathtrap) */
    if(rp->tele_targ > 0 || IS_SET(TELE_COUNT, rp->tele_mask)) {
        return false;
    }
    /* il questante deve poterci arrivare a piedi dal Crocevia */
    if(!QuestRoomReachable(vnum, tree_ok)) {
        return false;
    }
    /* serve almeno un'uscita: evita stanze scollegate dal mondo */
    bool has_exit = false;
    for(int d = 0; d < 6; d++) {
        if(rp->dir_option[d]) { has_exit = true; break; }
    }
    if(!has_exit) {
        return false;
    }
    /* la stanza di caricamento non deve contenere altri mob (ne' aggressivi
     * ne' boss ne' innocui): deve essere "pulita" per la preda/il disperso */
    bool has_mob = false;
    for(struct char_data* p = rp->people; p; p = p->next_in_room) {
        if(IS_MOB(p)) {
            has_mob = true;
            break;
        }
    }
    if(has_mob) {
        return false;
    }
    return true;
}

/* Stanza casuale dentro un'area quest (range della sotto-area), -1 se nessuna
 * valida. Con 'only' la scelta e' limitata a quell'insieme di stanze. */
static int QuestRandomRoomInZone(int area_key, bool tree_ok, const std::unordered_set<long>* only = nullptr) {
    /* area_key: chiave d'area (zona + sotto-area). La stanza si pesca nel range
     * della sotto-area, che sta sempre dentro la zona di runtime. */
    int lo = 0;
    int hi = -1;
    if(!QuestAreaRange(area_key, &lo, &hi)) {
        return -1;
    }
    if(only != nullptr) {
        std::vector<int> cand;
        for(const long v : *only) {
            if(v >= lo && v <= hi && QuestSpawnRoomOk(static_cast<int>(v), area_key, tree_ok)) {
                cand.push_back(static_cast<int>(v));
            }
        }
        if(cand.empty()) {
            return -1;
        }
        return cand[number(0, static_cast<int>(cand.size()) - 1)];
    }
    for(int tries = 0; tries < 300; tries++) {
        const int vnum = number(lo, hi);
        if(QuestSpawnRoomOk(vnum, area_key, tree_ok)) {
            return vnum;
        }
    }
    return -1;
}

/* Un offset vnum valido nel range QUEST_ZONE..+99 (evita il loop infinito
 * della vecchia do/while), -1 se nessun template esiste. */
static int QuestPickVnumOffset() {
    int candidates[100];
    int n = 0;
    for(int off = 0; off < 100; off++) {
        if(real_mobile(QUEST_ZONE + off) >= 0) {
            candidates[n++] = off;
        }
    }
    if(n == 0) {
        return -1;
    }
    return candidates[number(0, n - 1)];
}

/* Offset di un oggetto questitem valido (QUEST_ZONE+off), escluso il contratto
 * (offset 99). Per le quest di ricerca: -1 se nessuno e' definito. */
static int QuestPickObjOffset() {
    int cand[99];
    int n = 0;
    /* off < 97: esclude 97 (sacca del mercenario 9797), 98 (pagina atlante 9798) e 99
     * (contratto 9799). Gli oggetti ricerca validi sono i questitem sotto. */
    for(int off = 0; off < 97; off++) {
        if(real_object(QUEST_ZONE + off) >= 0) {
            cand[n++] = off;
        }
    }
    if(n == 0) {
        return -1;
    }
    return cand[number(0, n - 1)];
}

/* true se l'oggetto e' un oggetto-quest di proprieta' di un altro questante:
 * solo il proprietario (e gli immortali) possono raccoglierlo. */
bool QuestObjPickupBlocked(struct char_data* ch, struct obj_data* obj) {
    if(ch == nullptr || obj == nullptr) {
        return false;
    }
    if(obj->char_vnum < QUEST_ZONE || obj->char_vnum > QUEST_ZONE + 99) {
        return false;  /* non e' un oggetto-quest */
    }
    if(!IS_OBJ_STAT2(obj, ITEM2_PERSONAL) || obj->personal_owner[0] == '\0') {
        return false;  /* non assegnato a nessuno */
    }
    struct char_data* self = QuestRealSelf(ch);
    if(self == nullptr) {
        return true;
    }
    if(IS_PC(self) && GetMaxLevel(self) >= IMMORTALE) {
        return false;  /* gli immortali (giocatori) possono sempre; i mob no */
    }
    if(GET_NAME(self) && str_cmp(obj->personal_owner, GET_NAME(self)) == 0) {
        return false;  /* e' il proprietario */
    }
    return true;
}

static bool QuestBadAreaName(const char* nm);  /* fwd */

/* Nome della zona dato il suo indice: cerca la prima stanza reale del range
 * e ne ricava il nome con zonename_by_room. nullptr se la zona non ha stanze. */
static const char* QuestZoneNameByIndex(int area_key) {
    if(area_key < 0) {
        return nullptr;
    }
    /* area quest: nome gdr della sua riga (sotto-area compresa) */
    const char* const an = QuestAreaName(area_key);
    if(an != nullptr) {
        return an;
    }
    const int zone_idx = area_key % QUEST_AREA_MUL;
    if(zone_idx > top_of_zone_table) {
        return nullptr;
    }
    for(int v = zone_table[zone_idx].bottom; v <= zone_table[zone_idx].top; v++) {
        struct room_data* rp = real_roomp(v);
        if(rp && rp->zone == zone_idx) {
            return zonename_by_room(v);
        }
    }
    return nullptr;
}

/* Indizio derivato dal DESCRITTORE della quest (non dall'istanza del bersaglio,
 * che per caccia/salvataggio esiste solo dentro la zona e per la ricerca non
 * esiste affatto). Restituisce la zona bersaglio (il miglior indizio noto
 * all'ingaggio) ed il nome del bersaglio/oggetto. Stringa vuota se non c'e'
 * una quest valida armata. */
std::string QuestHintLine(struct char_data* ch) {
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return {};
    }
    const int qtype = QuestDescType(af->modifier);
    const int zone_idx = QuestDescArea(af->modifier);
    const char* zname = QuestZoneNameByIndex(zone_idx);
    if(zname == nullptr || QuestBadAreaName(zname)) {
        zname = "terre lontane";
    }

    /* niente prefisso col nome del PG: comm_direct_deliver incapsula gia' il tell
     * col destinatario, il nome finirebbe nel testo parlato dal mercenario. */
    std::ostringstream os;
    if(qtype == 2) {
        os << "Cio' che cerchi si troverebbe da qualche parte verso " << zname << ".";
    } else {
        const std::string tgt = QuestMobName(QuestSeed(QuestRealSelf(ch), af->modifier));
        if(qtype == 1) {
            os << tgt << "? L'ultima volta pare si trovasse verso " << zname << ".";
        } else {
            os << tgt << "? Pare si aggiri da qualche parte verso " << zname << ".";
        }
    }
    return os.str();
}

/* Nomi di zona non validi come bersaglio quest: segnaposto "free", aree
 * speciali e l'errore di lookup. Evita ingaggi verso zone vuote/senza senso. */
static bool QuestBadAreaName(const char* nm) {
    if(nm == nullptr) {
        return true;
    }
    return strcmp(nm, "free") == 0
        || strcmp(nm, "last_area") == 0
        || strcmp(nm, "polymorph & change form") == 0
        || strcmp(nm, "Scratch zone for static game") == 0
        || strncmp(nm, "un posto che non esiste", 23) == 0;
}

/* Sceglie una stanza bersaglio in una zona con nome reale (non "free"/speciale).
 * Ritorna il vnum della room (per nome area e seed) o -1; *zone_out = chiave
 * d'area (zona di runtime + sotto-area), da passare a QuestDescPack. */
static int QuestPickTargetRoom(struct char_data* ch, int* zone_out, bool rescue_only) {
    for(int tries = 0; tries < 80; tries++) {
        const int r = RandomRoomByLevel(GetMaxLevel(ch), rescue_only, !rescue_only && QuestCanTreeTravel(ch));
        struct room_data* rp = real_roomp(r);
        if(rp == nullptr) {
            continue;
        }
        if(QuestBadAreaName(zonename_by_room(r))) {
            continue;
        }
        *zone_out = QuestAreaKeyByVnum(r);  /* chiave d'area: zona + sotto-area */
        return r;
    }
    return -1;
}

/* Vnum dell'oggetto "Contratto di caccia": ultimo slot del range quest
 * (9700-9799) nell'area QuestFisse in Aree. Clonato e personalizzato
 * all'ingaggio, distrutto a fine quest. */
static constexpr int QUEST_CONTRACT_VNUM = QUEST_ZONE + 99;  /* 9799 */

/* Cacciatori gia' avvisati che un passo (a piedi) uscirebbe dalla zona: il
 * primo tentativo viene ignorato con un avviso, il successivo lasciato passare.
 * Transiente (per nome pg), non persiste e non tocca il formato del pg. */
static std::unordered_set<std::string> g_quest_leave_warned;

/* PG che hanno gia' ricevuto l'indizio per la quest in corso: un solo indizio
 * per quest, e nessuno a quest conclusa (durante il cooldown di STATUS_QUEST).
 * Transiente (per nome reale), azzerato all'ingaggio e a fine quest. */
static std::unordered_set<std::string> g_quest_hint_used;

static const char* QuestHintKey(struct char_data* ch) {
    struct char_data* self = QuestRealSelf(ch);
    return GET_NAME(self ? self : ch);
}
bool QuestHintAlreadyGiven(struct char_data* ch) {
    if(ch == nullptr) { return false; }
    const char* k = QuestHintKey(ch);
    return k != nullptr && g_quest_hint_used.count(k) > 0;
}
void QuestHintMarkGiven(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_hint_used.insert(k); }
}
void QuestHintResetGiven(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_hint_used.erase(k); }
}

/* PG che hanno gia' COMPLETATO (con successo) la quest in corso. STATUS_QUEST
 * resta come cooldown, ma la preda NON va piu' re-istanziata rientrando in zona
 * (altrimenti ricompaiono i messaggi d'ingresso e il mob sarebbe ri-uccidibile
 * e ri-pagabile). Transiente (per nome reale), azzerato all'ingaggio e a fine
 * quest, come g_quest_hint_used. */
static std::unordered_set<std::string> g_quest_completed;
bool QuestIsCompleted(struct char_data* ch) {
    if(ch == nullptr) { return false; }
    /* flag salvato nel descrittore: vale anche dopo quit/rientro e riavvio */
    const struct affected_type* const af = QuestAffect(ch);
    if(af != nullptr && QuestDescDone(af->modifier)) {
        return true;
    }
    const char* k = QuestHintKey(ch);
    return k != nullptr && g_quest_completed.count(k) > 0;
}
/* Cooldown di una quest conclusa al rientro in gioco: scorre anche offline, ma
 * piu' piano che online (una volta e mezza il tempo), cosi' restare collegati e
 * cambiare pg sono due scelte diverse. Conta dall'ultimo salvataggio. Una quest
 * ancora da concludere non scala: offline non si puo' perdere. 0 = scaduto. */
static constexpr int QUEST_OFFLINE_SECS_PER_TICK = SECS_PER_MUD_HOUR * 3 / 2;  /* 112s, online 75s */
int QuestDurationAfterOffline(long modifier, int duration, long last_save, long now) {
    if(!QuestDescDone(modifier) || last_save <= 0 || now <= last_save) {
        return duration;
    }
    const long ticks = (now - last_save) / QUEST_OFFLINE_SECS_PER_TICK;
    return (ticks >= duration) ? 0 : duration - static_cast<int>(ticks);
}
static void QuestMarkCompleted(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_completed.insert(k); }
    struct affected_type* const af = QuestAffect(ch);
    if(af != nullptr && QuestDescValid(af->modifier) && !QuestDescDone(af->modifier)) {
        af->modifier += QUEST_DESC_DONE_MUL;  /* persistente: salvato col personaggio */
    }
}
static void QuestClearCompleted(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_completed.erase(k); }
}

/* --- Parley "squarciato" (solo caccia): stato per nome player, come g_quest_completed ---
 * Quando la preda scende sotto il 20% HP si tira un dado; se passa, entrambi
 * smettono di combattere e la preda offre un patto (vedi MobCaccia). */
static const int QUEST_PARLEY_PCT     = 20;   /* prob. di offerta parley su preda squarciata */
static const int QUEST_PARLEY_TIMEOUT = 15;   /* tick (~9s l'uno) prima che la preda attacchi da sola */
static std::unordered_map<std::string, int> g_quest_parley;    /* key -> tick dall'offerta */
static std::unordered_set<std::string> g_quest_parley_rolled;  /* key -> dado gia' tirato */
static std::unordered_map<std::string, float> g_quest_entry_power; /* key -> potenza d'ingresso best-owned (ProcAreaPowerIndex) */
static std::unordered_set<std::string> g_quest_transport_used; /* key -> ha usato una spell di trasporto nella quest */

static bool QuestParleyActive(struct char_data* ch) {
    if(ch == nullptr) { return false; }
    const char* k = QuestHintKey(ch);
    return k != nullptr && g_quest_parley.count(k) > 0;
}
static int QuestParleyTicks(struct char_data* ch) {
    if(ch == nullptr) { return 0; }
    const char* k = QuestHintKey(ch);
    if(k == nullptr) { return 0; }
    auto it = g_quest_parley.find(k);
    return (it == g_quest_parley.end()) ? 0 : it->second;
}
static void QuestParleyEnter(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_parley[k] = 0; }
}
static void QuestParleyBumpTick(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k == nullptr) { return; }
    auto it = g_quest_parley.find(k);
    if(it != g_quest_parley.end()) { it->second++; }
}
static void QuestParleyClear(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_parley.erase(k); }
}
static bool QuestParleyRolled(struct char_data* ch) {
    if(ch == nullptr) { return false; }
    const char* k = QuestHintKey(ch);
    return k != nullptr && g_quest_parley_rolled.count(k) > 0;
}
static void QuestParleyMarkRolled(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_parley_rolled.insert(k); }
}
static void QuestParleyForgetAll(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_parley.erase(k); g_quest_parley_rolled.erase(k); g_quest_entry_power.erase(k); g_quest_transport_used.erase(k); }
}

/* ---- Potenza d'ingresso della caccia (parita' con le dimensioni effimere) ----
 * Registrata alla scalatura della preda; usata dal gate per-slot per consentire
 * qualsiasi cambio eq che non accresca il potenziale oltre quello d'ingresso. */
bool procarea_weapon_wieldable(struct char_data* ch, struct obj_data* obj);  /* snew.cpp */
static constexpr float QUEST_HUNT_WEAR_POWER_SLACK = 75.0f;  /* stesso margine della Dimensione Effimera */

static void QuestEntryPowerSet(struct char_data* ch) {
    if(ch == nullptr) { return; }
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_entry_power[k] = ProcAreaPowerIndex(ch); }
}
static bool QuestEntryPowerGet(struct char_data* ch, float& out) {
    if(ch == nullptr) { return false; }
    const char* k = QuestHintKey(ch);
    if(k == nullptr) { return false; }
    auto it = g_quest_entry_power.find(k);
    if(it == g_quest_entry_power.end()) { return false; }
    out = it->second;
    return true;
}

/* Trasporto: segnato quando il questante lancia una spell/potere di trasporto
 * durante la quest; al premio da' +1 banda (entro il tier) chi non l'ha usato. */
void QuestNoteTransportUsed(struct char_data* ch) {
    if(ch == nullptr || !IS_PC(ch)) { return; }
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) { return; }  /* nessuna quest attiva */
    const char* k = QuestHintKey(ch);
    if(k != nullptr) { g_quest_transport_used.insert(k); }
}
static bool QuestTransportUsed(struct char_data* ch) {
    if(ch == nullptr) { return false; }
    const char* k = QuestHintKey(ch);
    return k != nullptr && g_quest_transport_used.count(k) > 0;
}

/* Trigger del parley "squarciato" (solo caccia). Chiamato dall'EVENT_TICK di
 * MobCaccia e anche dal ramo lag di check_mobile_activity: cosi' scatta pure
 * se la preda e' in lag (bash/disarm) e salterebbe il tick, evitando di morire
 * a <20% HP prima dell'offerta. Auto-protetto: un solo tiro per quest. */
void QuestHuntTryParley(struct char_data* mob) {
    if(mob == nullptr || !IS_NPC(mob)) { return; }
    struct char_data* t = mob->specials.quest_ref;
    if(!char_is_live(t)) { return; }
    if(mob->specials.fighting != t) { return; }          /* deve combattere il questante */
    if(QuestParleyActive(t) || QuestParleyRolled(t)) { return; }
    if(GET_HIT(mob) >= GET_MAX_HIT(mob) / 5) { return; }  /* non ancora squarciato (<20%) */
    struct affected_type* af = QuestAffect(t);
    if(af == nullptr || !QuestDescValid(af->modifier) || QuestDescType(af->modifier) != 0) {
        return;  /* solo caccia */
    }
    QuestParleyMarkRolled(t);
    if(number(1, 100) <= QUEST_PARLEY_PCT) {
        if(mob->specials.fighting) { stop_fighting(mob); }
        if(t->specials.fighting)   { stop_fighting(t); }  /* evita SYSERR se t non sta gia' combattendo */
        QuestParleyEnter(t);
        /* Il questante puo' essere ancora in lag (bash, disarm...) e avere in
         * coda comandi scritti durante il combattimento: eseguiti dopo l'offerta,
         * conterebbero come "altra azione" e la preda attaccherebbe prima del
         * nod. Tolgo il lag pregresso e scarto i comandi in coda. */
        if(t->desc != nullptr) {
            t->desc->wait = 1;
            char pending[MAX_STRING_LENGTH];
            while(get_from_q(&t->desc->input, pending)) {
                /* scarto i comandi in coda */
            }
        }
        send_to_char("\n\r$c0014Il combattimento si placa per un istante, l'aria e' tesa....$c0007\n\r", t);
        /* Proposta recapitata col send_to_char diretto (canale garantito): do_tell
         * verrebbe soppresso se la preda e' cieca/silenziata/stunnata/addormentata
         * o il PG e' invisibile, facendo perdere al PG l'istruzione per il nod. */
        std::string msg = std::string("$c0014La tua preda, a corto di fiato, ti dice:$c0007 '") +
            "Non deve per forza finire cosi'... lasciami andare e ti daro' qualcosa di prezioso. "
            "Annuisci senza movimenti bruschi se ci stai, o fatti sotto'\n\r";
        send_to_char(msg.c_str(), t);
    }
}

/* Crea e consegna il Contratto d'ingaggio (nota NODROP, obj QUEST_CONTRACT_VNUM),
 * con testo dedicato al tipo di quest (0 caccia, 1 salvataggio, altri generico).
 * 'subject' e' il nome della preda/del disperso, 'area' il luogo. Ritorna
 * l'oggetto consegnato (per il gesto di consegna) o nullptr se l'oggetto base
 * non e' nel mondo (Aree non aggiornate): in tal caso la quest resta valida. */
static struct obj_data* QuestGiveContract(struct char_data* ch, int quest_type,
                                          const std::string& subject, const std::string& area,
                                          const std::string& room = "") {
    const int rnum = real_object(QUEST_CONTRACT_VNUM);
    if(rnum < 0) {
        return nullptr;
    }
    struct obj_data* contract = read_object(rnum, REAL);
    if(contract == nullptr) {
        return nullptr;
    }

    std::string kind_kw;
    std::string kind_short;
    std::string body = "$c0015--- Gilda dei Mercenari ---$c0007\n\r\n\r";

    switch(quest_type) {
        case 0:  /* caccia */
            kind_kw    = "caccia";
            kind_short = "un $c0003contratto di caccia$c0007 per " + subject;
            body += "La Gilda ha vidimato un nuovo ingaggio a tuo nome.\n\r\n\r";
            body += "  $c0011Obiettivo:$c0007   " + subject + "\n\r";
            body += "  $c0011Avvistato a:$c0007 " + area + "\n\r\n\r";
            body += "Mettiti sulle sue tracce. Quando sentirai la preda vicina non\n\r";
            body += "darle tregua: al primo tentennamento ti sfuggira' per sempre.\n\r\n\r";
            body += "$c0008Che gli Dei guidino la tua lama.$c0007\n\r";
            break;
        case 1:  /* salvataggio */
            kind_kw    = "salvataggio";
            kind_short = "un $c0003contratto di salvataggio$c0007 per " + subject;
            body += "La Gilda ti affida una missione di salvataggio.\n\r\n\r";
            body += "  $c0011Da ritrovare:$c0007 " + subject + "\n\r";
            body += "  $c0011Smarrito a:$c0007   " + area + "\n\r\n\r";
            body += "Raggiungilo e proteggilo: se cade prima che tu lo metta in\n\r";
            body += "salvo, l'ingaggio e' fallito.\n\r\n\r";
            body += "$c0008Che gli Dei veglino sui tuoi passi.$c0007\n\r";
            break;
        case 2:  /* ricerca */
            kind_kw    = "ricerca";
            kind_short = "un $c0003contratto di ricerca$c0007 per " + subject;
            body += "La Gilda ti affida una missione di recupero.\n\r\n\r";
            body += "  $c0011Da recuperare:$c0007 " + subject + "\n\r";
            if(!room.empty()) {
                body += "  $c0011Zona:$c0007 " + area + "\n\r";
                body += "  $c0011Stanza:$c0007 " + room + "\n\r\n\r";
            } else {
                body += "  $c0011Si troverebbe a:$c0007 " + area + "\n\r\n\r";
            }
            body += "Solo tu puoi raccogliere cio' che cerchi: nessun altro potra'\n\r";
            body += "metterci le mani. Recuperalo e riportamelo consegnandomelo in\n\r";
            body += "mano, e la ricompensa sara' tua.\n\r\n\r";
            body += "$c0008Che gli Dei guidino i tuoi passi.$c0007\n\r";
            break;
        default: /* consegna o futuri: contratto generico */
            kind_kw    = "ingaggio";
            kind_short = "un $c0003contratto d'ingaggio$c0007 per " + subject;
            body += "La Gilda ti affida un incarico.\n\r\n\r";
            body += "  $c0011Dettagli:$c0007 " + subject + "\n\r";
            body += "  $c0011Luogo:$c0007    " + area + "\n\r\n\r";
            body += "$c0008Che gli Dei guidino i tuoi passi.$c0007\n\r";
            break;
    }

    obj_replace_dup_cstr(contract->name, "contratto " + kind_kw + " pergamena " + subject);
    obj_replace_dup_cstr(contract->short_description, kind_short);
    obj_replace_dup_cstr(contract->description, "Un contratto della Gilda dei Mercenari giace qui. $c0015[$c0009quest$c0015]$c0007");
    obj_replace_dup_cstr(contract->action_description, body);

    obj_to_char(contract, ch);
    return contract;
}

/* Vnum della "pagina dell'atlante delle nebbie": penultimo slot del range quest,
 * nota leggibile personalizzata con le direzioni dal Crocevia alla zona. */
static constexpr int QUEST_ATLAS_VNUM = QUEST_ZONE + 98;  /* 9798 */

/* Indice-zona bersaglio della quest attiva su ch (dal descrittore), o -1. */
int QuestTargetZoneIndex(struct char_data* ch) {
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return -1;
    }
    return QuestDescZone(af->modifier);
}

/* Chiave d'area (zona + sotto-area) della quest attiva su ch, o -1: per nome
 * e rotta dell'atlante. */
int QuestTargetAreaKey(struct char_data* ch) {
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return -1;
    }
    return QuestDescArea(af->modifier);
}

/* Crea e consegna una pagina dell'atlante con le direzioni (a piedi) dal Crocevia
 * all'ingresso della zona zone_idx. Ritorna l'oggetto (per il gesto di consegna)
 * o nullptr se non c'e' rotta per quella zona o l'oggetto base non e' nel mondo. */
struct obj_data* QuestGiveAtlasPage(struct char_data* ch, int zone_idx) {
    if(ch == nullptr) {
        return nullptr;
    }
    const char* route = QuestAtlasRoute(zone_idx);
    if(route == nullptr || route[0] == '\0') {
        return nullptr;
    }
    const int rnum = real_object(QUEST_ATLAS_VNUM);
    if(rnum < 0) {
        return nullptr;
    }
    struct obj_data* page = read_object(rnum, REAL);
    if(page == nullptr) {
        return nullptr;
    }
    const char* zn = QuestZoneNameByIndex(zone_idx);
    if(zn == nullptr || QuestBadAreaName(zn)) {
        zn = "terre lontane";
    }

    /* il marker di troncamento (se presente) va su riga propria, attenuato */
    std::string rt(route);
    std::string cut;
    const std::string MARK = "la mappa si interrompe";
    const std::size_t mp = rt.find(MARK);
    if(mp != std::string::npos) {
        cut = "...la mappa si interrompe";
        rt.erase(mp);
        while(!rt.empty() && (rt.back() == ' ' || rt.back() == '.')) {
            rt.pop_back();
        }
    }

    std::ostringstream os;
    os << "$c0015--- Atlante delle Nebbie ---$c0007\n\r\n\r";
    os << "Una pagina vergata a mano, con il cammino da $c0011Il Crocevia$c0007\n\r";
    os << "fino a " << zn << ":\n\r\n\r";
    os << "  $c0003" << rt << "$c0007\n\r";
    if(!cut.empty()) {
        os << "  $c0008" << cut << "$c0007\n\r";
    }
    os << "\n\r$c0008(n nord, e est, s sud, w ovest, u alto, d basso)$c0007\n\r";

    obj_replace_dup_cstr(page->action_description, os.str());
    obj_to_char(page, ch);
    return page;
}

/* Distrugge i fogli-quest in mano al PG: contratto d'ingaggio e pagine
 * dell'atlante delle nebbie. Mostra un messaggio per cio' che si dissolve.
 * Le mappe spariscono negli stessi punti del contratto (fine quest). */
static void QuestDustCarriedPapers(struct char_data* ch) {
    if(ch == nullptr) {
        return;
    }
    bool had_contract = false;
    bool had_map = false;
    for(struct obj_data* o = ch->carrying; o != nullptr; ) {
        struct obj_data* nxt = o->next_content;
        const int ivn = (o->item_number >= 0) ? obj_index[o->item_number].iVNum : -1;
        if(ivn == QUEST_CONTRACT_VNUM) {
            had_contract = true;
            extract_obj(o);
        } else if(ivn == QUEST_ATLAS_VNUM) {
            had_map = true;
            extract_obj(o);
        }
        o = nxt;
    }
    if(had_contract) {
        send_to_char("\n\r$c0008Il tuo contratto si sbriciola magicamente nell'aria...$c0007\n\r", ch);
    }
    if(had_map) {
        send_to_char("\n\r$c0008Le pagine dell'atlante si dissolvono nella nebbia...$c0007\n\r", ch);
    }
}

/* Bilanciamento della preda sulle potenzialita' del cacciatore. */
/* Riduzione di difficolta' della preda, per "banda" (moltiplicatore su
 * HP e danno, come il bump monaco ma al contrario). Preda monaca: -1 banda;
 * avversario caster puro (monoclasse): -2 bande; cumulabili. */
static const float QUEST_DIFFICULTY_BAND = 0.80f;  /* ogni banda in meno ~= -20% */

/* Media dado-danno dell'arma impugnabile piu' forte posseduta (mano, inventario,
 * contenitori), come la potenza d'ingresso delle effimere: la preda e' tarata sul
 * massimo potenziale del PG, cosi' cambiare arma in gioco non banalizza la caccia. */
static void QuestScanBestWeaponDice(struct char_data* ch, struct obj_data* list,
                                    int depth, int& best) {
    if(depth > 3) { return; }
    for(struct obj_data* o = list; o != nullptr; o = o->next_content) {
        if(GET_ITEM_TYPE(o) == ITEM_WEAPON && procarea_weapon_wieldable(ch, o)) {
            const int avg = o->obj_flags.value[1] * (o->obj_flags.value[2] + 1) / 2;
            if(avg > best) { best = avg; }
        }
        if(GET_ITEM_TYPE(o) == ITEM_CONTAINER && o->contains != nullptr) {
            QuestScanBestWeaponDice(ch, o->contains, depth + 1, best);
        }
    }
}
static int QuestBestOwnedWeaponDiceAvg(struct char_data* ch) {
    if(ch == nullptr) { return 0; }
    int best = 0;
    if(struct obj_data* w = WIELDING(ch)) {
        if(GET_ITEM_TYPE(w) == ITEM_WEAPON) {
            best = w->obj_flags.value[1] * (w->obj_flags.value[2] + 1) / 2;
        }
    }
    QuestScanBestWeaponDice(ch, ch->carrying, 0, best);
    for(int i = 0; i < MAX_WEAR; i++) {
        struct obj_data* worn = ch->equipment[i];
        if(worn != nullptr && worn->contains != nullptr) {
            QuestScanBestWeaponDice(ch, worn->contains, 1, best);
        }
    }
    return best;
}

static void QuestScaleHuntTarget(struct char_data* ch, struct char_data* quest_tgt) {
    const int lvl = GetMaxLevel(ch);
    const bool caster = OnlyClass(ch, CLASS_MAGIC_USER | CLASS_DRUID | CLASS_CLERIC |
                                  CLASS_PSI | CLASS_SORCERER);

    /* --- profilo "sudata ma vinta" (manopole, ritoccabili in gioco) --- */
    const float HIT     = 0.55f;                  /* tasso con cui il mob colpisce il PG */
    const int   ROUNDS  = caster ? 7 : 10;        /* durata target del combattimento */
    const float SURVIVE = caster ? 0.45f : 0.35f; /* HP residui del PG a vittoria */
    const float HPFACT  = caster ? 0.60f : 1.0f;  /* correzione HP mob per profilo */
    const float PG_HIT  = 0.80f;                   /* tasso-colpire stimato del PG sul mob */

    GET_LEVEL(quest_tgt, WARRIOR_LEVEL_IND) = lvl;

    /* 1) HITROLL dall'AC del PG. Il to-hit richiede d20 >= (20 - hitroll_mob) - AC/10,
     *    quindi per P(hit)=HIT: hitroll_mob = (20*HIT - 1) - AC/10. */
    const int ac10 = GET_AC(ch) / 10;  /* basso = buona difesa */
    quest_tgt->points.hitroll =
        std::clamp(static_cast<int>(20.0f * HIT) - 1 - ac10, 0, 30);

    /* 2) DANNO per colpo dall'HP del PG: portarlo a SURVIVE in ROUNDS a tasso HIT.
     *    Il grosso dai dadi, una quota dal damroll. */
    const float dmg_hit = static_cast<float>(GET_MAX_HIT(ch)) * (1.0f - SURVIVE) /
                          (static_cast<float>(ROUNDS) * HIT);
    const int dsize = std::clamp(lvl / 8, 4, 12);
    const int dnum  = std::clamp(
        static_cast<int>(dmg_hit * 0.75f / ((dsize + 1) / 2.0f)), 1, 50);
    quest_tgt->specials.damnodice   = dnum;
    quest_tgt->specials.damsizedice = std::clamp(dsize, 1, 127);
    quest_tgt->points.damroll       = std::clamp(static_cast<int>(dmg_hit * 0.25f), 0, 80);

    /* AC del mob: neutra (facile da colpire: la sfida sta in HP/danno, non nello schivare) */
    quest_tgt->points.armor = 0;

    /* 3) HP del mob: durata ~ROUNDS contro l'offesa del PG. Per i melee stimo il DPS
     *    (arma + damroll) * attacchi * PG_HIT; i caster feriscono con le spell (non
     *    stimabili qui), quindi uso una base sul livello. */
    int hp_mob;
    if(caster) {
        hp_mob = static_cast<int>(lvl * 22 * HPFACT);
    } else {
        const int   weap_avg   = QuestBestOwnedWeaponDiceAvg(ch);  /* arma piu' forte posseduta (parita' effimera) */
        const int   pg_dmg_hit = std::max(1, weap_avg + GET_DAMROLL(ch));
        const int   attacks    = std::clamp(1 + lvl / 20, 1, 4);  /* stima attacchi/round */
        const float pg_dps     = PG_HIT * static_cast<float>(pg_dmg_hit) * static_cast<float>(attacks);
        hp_mob = static_cast<int>(pg_dps * ROUNDS * HPFACT);
    }
    quest_tgt->points.max_hit = std::max(1, hp_mob);
    GET_HIT(quest_tgt) = GET_MAX_HIT(quest_tgt);

    quest_tgt->points.max_move = NewMobMov(quest_tgt);
    GET_MOVE(quest_tgt) = GET_MAX_MOVE(quest_tgt);

    /* Monaco: preda piu' dura, come i boss ARANCIONI delle dimensioni effimere
     * (combat_ratio: HP e damroll * ratio, dadi e hitroll * sqrt(ratio)). */
    if(HasClass(ch, CLASS_MONK)) {
        const float ratio = procarea_rewards_config().crystal[3].mob_mult;  /* 3 = Arancione */
        if(ratio > 1.0f) {
            const float root = sqrt(ratio);
            quest_tgt->points.max_hit =
                std::max(1, static_cast<int>(quest_tgt->points.max_hit * ratio));
            GET_HIT(quest_tgt) = GET_MAX_HIT(quest_tgt);
            quest_tgt->points.damroll =
                std::clamp(static_cast<int>(quest_tgt->points.damroll * ratio), -30, 80);
            quest_tgt->points.hitroll =
                std::clamp(static_cast<int>(quest_tgt->points.hitroll * root), 0, 50);
            if(quest_tgt->specials.damnodice > 0) {
                quest_tgt->specials.damnodice =
                    std::clamp(static_cast<int>(quest_tgt->specials.damnodice * root), 1, 50);
            }
            if(quest_tgt->specials.damsizedice > 0) {
                quest_tgt->specials.damsizedice =
                    std::clamp(static_cast<int>(quest_tgt->specials.damsizedice * root), 1, 127);
            }
        }
    }

    /* Riduzioni di difficolta' per banda: preda monaca -1 banda; avversario
     * caster puro (monoclasse chierico/druido/psi/mago/stregone) -2 bande. */
    int bands_down = 0;
    if(IS_SET(quest_tgt->specials.act, ACT_MONK)) {  /* classe preda negli action_bits, non iClass */
        bands_down += 1;
    }
    {
        const int cls = GET_CLASS(ch);
        if(cls == CLASS_MAGIC_USER || cls == CLASS_CLERIC || cls == CLASS_DRUID ||
                cls == CLASS_PSI || cls == CLASS_SORCERER) {
            bands_down += 2;
        }
    }
    if(bands_down > 0) {
        float f = 1.0f;
        for(int b = 0; b < bands_down; b++) { f *= QUEST_DIFFICULTY_BAND; }
        const float broot = sqrt(f);
        quest_tgt->points.max_hit =
            std::max(1, static_cast<int>(quest_tgt->points.max_hit * f));
        GET_HIT(quest_tgt) = GET_MAX_HIT(quest_tgt);
        quest_tgt->points.damroll =
            std::clamp(static_cast<int>(quest_tgt->points.damroll * f), -30, 80);
        quest_tgt->points.hitroll =
            std::clamp(static_cast<int>(quest_tgt->points.hitroll * broot), 0, 50);
        if(quest_tgt->specials.damnodice > 0) {
            quest_tgt->specials.damnodice =
                std::clamp(static_cast<int>(quest_tgt->specials.damnodice * broot), 1, 50);
        }
        if(quest_tgt->specials.damsizedice > 0) {
            quest_tgt->specials.damsizedice =
                std::clamp(static_cast<int>(quest_tgt->specials.damsizedice * broot), 1, 127);
        }
    }
}

/* Bilanciamento del disperso (salvataggio) sulle potenzialita' del questante. */
static void QuestScaleRescueTarget(struct char_data* ch, struct char_data* quest_tgt) {
    if(GetMaxLevel(ch) < IMMORTALE) {
        GET_LEVEL(quest_tgt, WARRIOR_LEVEL_IND) = GetMaxLevel(ch);
    }
    if(HasClass(ch, CLASS_MONK)) {
        quest_tgt->points.max_hit = GET_MAX_HIT(ch);
    } else if(HasClass(ch, CLASS_WARRIOR | CLASS_PALADIN | CLASS_RANGER |
                       CLASS_BARBARIAN | CLASS_THIEF)) {
        quest_tgt->points.max_hit = floor(GET_MAX_HIT(ch)*1.5);
    } else {
        quest_tgt->points.max_hit = GET_MAX_HIT(ch)*2;
    }
    GET_HIT(quest_tgt) = GET_MAX_HIT(quest_tgt);
    quest_tgt->points.max_move = NewMobMov(quest_tgt);
    GET_MOVE(quest_tgt) = GET_MAX_MOVE(quest_tgt);
}

/* REQUIEM 2026: chiusura centralizzata di una quest.
 * Slinca i riferimenti, rimuove (se presente) il mob/oggetto quest ancora vivo,
 * toglie STATUS_QUEST dal personaggio cosi' che possa richiederne un'altra, e
 * conteggia il fallimento se richiesto. Da NON usare nel death-handler del mob
 * quest stesso (li' il mob viene gia' estratto dal normale flusso di morte). */
/* Rimuove dal mondo l'oggetto di una ricerca (ovunque sia: a terra, in mano o in
 * un contenitore), identificato dal vnum nel descrittore e dal proprietario. Usato
 * sia da EndQuest sia alla scadenza naturale di STATUS_QUEST (fallimento/timeout),
 * dove non si puo' estrarre il mob ma l'oggetto deve comunque sparire. */
void QuestRemovePlacedObject(struct char_data* ch, long modifier) {
    if(ch == nullptr || !QuestDescValid(modifier) || QuestDescType(modifier) != 2) {
        return;
    }
    const int ovnum = QUEST_ZONE + QuestDescOffset(modifier);
    struct char_data* self = QuestRealSelf(ch);
    const char* owner = GET_NAME(self ? self : ch);
    if(owner == nullptr) {
        return;
    }
    for(struct obj_data* o = object_list; o != nullptr; ) {
        struct obj_data* nxt = o->next;
        if(o->item_number >= 0 && obj_index[o->item_number].iVNum == ovnum
           && IS_OBJ_STAT2(o, ITEM2_PERSONAL)
           && str_cmp(o->personal_owner, owner) == 0) {
            extract_obj(o);
        }
        o = nxt;
    }
}

void EndQuest(struct char_data* ch, bool failed) {
    if(ch == nullptr) {
        return;
    }

    /* Distruggi il contratto eventualmente in mano al questante e, se stava
     * trasportando l'oggetto di una ricerca, togli anche quello. L'oggetto
     * ricerca eventualmente ancora a terra nel mondo viene rimosso piu' sotto
     * (scansione di object_list, solo per il tipo ricerca). */
    {
        struct affected_type* qaf = QuestAffect(ch);
        const bool had_quest = (qaf && QuestDescValid(qaf->modifier));
        QuestDustCarriedPapers(ch);  /* contratto + pagine atlante */
        /* ricerca: oggetto cercato eventualmente ancora in mano */
        for(struct obj_data* o = ch->carrying; o != nullptr; ) {
            struct obj_data* nxt = o->next_content;
            const bool is_questobj = (o->char_vnum >= QUEST_ZONE && o->char_vnum <= QUEST_ZONE + 99
                                      && IS_OBJ_STAT2(o, ITEM2_PERSONAL));
            if(is_questobj) {
                extract_obj(o);
            }
            o = nxt;
        }
        /* ricerca: rimuovi l'oggetto cercato ovunque sia nel mondo (anche a terra) */
        if(had_quest) {
            QuestRemovePlacedObject(ch, qaf->modifier);
        }
    }

    g_quest_leave_warned.erase(GET_NAME(ch));
    QuestHintResetGiven(ch);
    QuestClearCompleted(ch);
    QuestParleyForgetAll(ch);  /* parley squarciato: pulizia a fine quest */

    struct char_data* mob = ch->specials.quest_ref;
    unlink_quest_refs(ch);

    if(char_is_live(mob) && !IS_PC(mob)) {
        struct room_data* rp = real_roomp(mob->in_room);
        if(rp && rp->people) {
            act("\n\r$c0014$n$c0014 si confonde tra la folla e scompare per sempre...$c0007", FALSE, mob, 0, 0, TO_ROOM);
        }
        /* mob puo' essere il killer di ch, ancora dentro il colpo: non liberarlo ora */
        extract_char_deferred(mob);
    }

    if(affected_by_spell(ch, STATUS_QUEST)) {
        affect_from_char(ch, STATUS_QUEST);
    }

    if(failed) {
        CheckQuestFail(ch);
    }
}

/* Ricompensa base di una CACCIA per il questante t con affetto af (oro, xp,
 * rune). E' il riferimento ("una caccia") su cui si scalano salvataggio (75%)
 * e ricerca (50%). Niente aggiustamento eq_val qui: resta nella morte della
 * caccia. */
static void QuestComputeHuntPremio(struct char_data* t, struct affected_type* af, int premio[3]) {
    premio[0] = premio[1] = premio[2] = 0;
    if(t == nullptr || af == nullptr) {
        return;
    }
    const int x = GetMaxLevel(t) / 2;
    premio[0] = (x * 20010) - ((x - af->duration) * 20000);
    if(IS_PKILLER(t)) {
        premio[1] = (x * 100000) - ((x - af->duration) * 100000);
    }
    if(IS_PRINCE(t) && af->duration >= x - 2) {
        premio[2] = 1;
    }
}

/* Paga una ricompensa base scalata a pct% (oro, xp e rune). Le rune frazionarie
 * vengono pagate in frammenti (PROCAREA_RUNE_FRAGMENTS_PER_RUNE frammenti = 1
 * runa): es. 75% di 1 runa = 750 frammenti. Solo le componenti positive. */
/* Scala un valore (>=0) a pct%. Usa aritmetica unsigned per la divisione cosi'
 * da non incorrere in -Wstrict-overflow (overflow signed assunto assente). */
static long long QuestScalePct(long long base, int pct) {
    if(base <= 0) {
        return 0;
    }
    return static_cast<long long>(static_cast<unsigned long long>(base) *
                                  static_cast<unsigned>(pct) / 100u);
}

/* true se l'area bersaglio della quest ha una rotta d'atlante TRONCATA
 * ("...la mappa si interrompe"): mete piu' ardue da raggiungere, per cui la
 * Gilda raddoppia oro/xp/rune. */
static bool QuestMapTruncated(struct char_data* t) {
    struct affected_type* af = QuestAffect(t);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return false;
    }
    const char* route = QuestAtlasRoute(QuestDescArea(af->modifier));
    return route != nullptr && strstr(route, "la mappa si interrompe") != nullptr;
}

static void QuestPayScaledReward(struct char_data* t, const int premio_base[3], int pct) {
    if(t == nullptr) {
        return;
    }
    int base[3] = { premio_base[0], premio_base[1], premio_base[2] };
    if(QuestMapTruncated(t)) {
        base[0] *= 2;
        base[1] *= 2;
        base[2] *= 2;
        send_to_char("\n\r$c0014La meta era ardua da raggiungere: la Gilda raddoppia la ricompensa.$c0007\n\r", t);
    }
    /* malus indizio: se il PG ha chiesto l'indizio per questa quest, il premio
     * finale e' ulteriormente dimezzato (oltre al frazionamento per tipo). Il
     * flag di completamento viene marcato dopo il pagamento, quindi qui riflette
     * solo l'uso effettivo dell'indizio. */
    if(QuestHintAlreadyGiven(t)) {
        pct /= 2;
        send_to_char("\n\r$c0014Aver chiesto un indizio dimezza la ricompensa della Gilda, e niente sacca del mercenario.$c0007\n\r", t);
    }
    const long long gold = QuestScalePct(base[0], pct);
    const long long xp   = QuestScalePct(base[1], pct);
    const long long frag = QuestScalePct(static_cast<long long>(base[2]) *
                                         PROCAREA_RUNE_FRAGMENTS_PER_RUNE, pct);
    const int cls = std::max(1, HowManyClasses(t));
    bool paid = false;

    if(gold > 0) {
        GET_GOLD(t) += static_cast<int>(gold);
        std::string r = "$c0011Ricevi " + format_thousands(static_cast<long long>(gold)) + " monete d'oro!$c0007\n\r";
        send_to_char(r.c_str(), t);
        paid = true;
    }
    if(xp > 0) {
        const int xp_added = add_exp_checked(t, static_cast<int>(xp) / cls);
        if(xp_added > 0) {
            std::string r = "$c0011Ottieni " + format_thousands(static_cast<long long>(xp_added) * cls) + " punti esperienza!$c0007\n\r";
            send_to_char(r.c_str(), t);
            paid = true;
        }
    }
    if(frag > 0) {
        const int whole = static_cast<int>(frag / PROCAREA_RUNE_FRAGMENTS_PER_RUNE);
        const int rem   = static_cast<int>(frag % PROCAREA_RUNE_FRAGMENTS_PER_RUNE);
        std::string r = std::string("$c0011Vieni marchiat") + SSLF(t) + " con ";
        if(whole > 0) {
            GET_RUNEDEI(t) += whole;
            r += format_thousands(whole) + (whole == 1 ? " runa" : " rune");
            if(rem > 0) {
                r += " e ";
            }
        }
        if(rem > 0) {
            (void)procarea_rune_fragments_add(t, rem);
            r += format_thousands(rem) + (rem == 1 ? " frammento" : " frammenti");
        }
        r += " degli Dei!$c0007\n\r";
        send_to_char(r.c_str(), t);
        paid = true;
    }

    if(!paid) {
        send_to_char("\n\r$c0011...non vinci un piffero. Cerca di essere piu' veloce e piu' coerente!$c0007\n\r", t);
    } else {
        save_char(t, AUTO_RENT, 0);
    }
}

/* Ricompensa per una ricerca consegnata: 50% di una caccia equivalente. */
/* vnum della "sacca del mercenario": container del premio extra a tempo record,
 * definito nella zona QuestFisse (Aree). Escluso dal pool oggetti-ricerca
 * (QuestPickObjOffset, off < 97) e non usato come premio altrove. */
static constexpr int QUEST_CHEST_VNUM = QUEST_ZONE + 97;  /* 9797 */
/* Tempo massimo per il premio 'a tempo record': tick trascorsi sullo spell
 * STATUS_QUEST (1 tick = 75s; cadenza globale, quindi ~75s di tolleranza).
 * 2 => ~2-2.5 min; alza o abbassa il valore per regolare la finestra. */
static constexpr int QUEST_RECORD_MAX_TICKS = 2;

/* Premio extra "sacca del mercenario", per chi conclude la quest in tempo
 * RECORD (entro QUEST_RECORD_MAX_TICKS tick dello spell). Indipendente da oro/
 * xp/rune: va anche agli immortali (per i test). Contenuto cumulativo:
 *   - POZIONI (tutti i livelli): 40% tre pozioni;
 *   - GEMMA (solo >= 51): 10% (achievement, no granato/diamante);
 *   - EQUIP (solo pkiller): tiro a parte 50%, un oggetto come
 *     una dimensione effimera solo (procarea_mint_quest_reward).
 * Chi ha chiesto l'indizio non riceve la sacca.
 * La sacca si istanzia se esce qualcosa; altrimenti i singoli vanno al PG. */
static void QuestTryRecordChest(struct char_data* t) {
    if(t == nullptr || QuestHintAlreadyGiven(t)) {
        return;  /* con l'indizio niente sacca */
    }
    struct affected_type* af = QuestAffect(t);
    if(af == nullptr) {
        return;
    }
    const int lvl   = GetMaxLevel(t);
    const int qtype = QuestDescValid(af->modifier) ? QuestDescType(af->modifier) : 0;

    /* tempo record (tick trascorsi sullo spell quest, 1 tick = 75s): caccia 2,
     * ricerca 3, salvataggio 4. */
    const int max_ticks = (qtype == 1) ? 4 : (qtype == 2) ? 3 : QUEST_RECORD_MAX_TICKS;
    const int x = GetMaxLevel(t) / 2;
    if(af->duration < x - max_ticks) {
        return;  /* non e' tempo record */
    }

    /* pozioni (tutti i livelli) e gemma (solo >= 51), stessa tabella d100 */
    int gem_vnum = -1;
    int n_pot = 0;
    const int roll = number(1, 100);
    if(roll <= 10 && lvl >= 51) {
        /* gemma solo >= 51; gemme achievement escluse granato (19533) e diamante (19537) */
        static const int gems[] = {
            19509, 19510, 19511, 19512, 19513, 19514, 19515, 19516, 19517, 19518,
            19519, 19520, 19521, 19522, 19523, 19524, 19525, 19526, 19527, 19528,
            19529, 19530, 19531, 19532, 19534, 19535, 19536
        };
        gem_vnum = gems[number(0, static_cast<int>(sizeof(gems) / sizeof(gems[0])) - 1)];
    } else if(roll <= 50) {
        n_pot = 3;  /* 40% tre pozioni */
    }

    /* equip: tiro a parte, pkiller (immortali inclusi per i test); 50%.
     * Oggetto come una dimensione effimera solo (vedi
     * procarea_mint_quest_reward). */
    struct obj_data* equip = nullptr;
    if(IS_PKILLER(t) || IS_IMMORTALE(t)) {
        if(number(1, 100) <= 50) {
            int zmalus = QuestZoneRewardMalus(QuestDescArea(af->modifier));
            /* Bonus monoclasse: +1 banda nelle quest caccia (qualsiasi classe singola). */
            if(HowManyClasses(t) == 1 && qtype == 0) {
                zmalus -= 1;
            }
            if(!QuestTransportUsed(t)) { zmalus -= 1; }  /* bonus: nessuna spell di trasporto usata */
            if(zmalus < 0) { zmalus = 0; }  /* cap: i bonus non superano il pieno (Tier 1) */
            equip = procarea_mint_quest_reward(t, qtype, zmalus);
        }
    }

    if(gem_vnum < 0 && n_pot == 0 && equip == nullptr) {
        return;  /* nulla */
    }

    struct obj_data* chest = nullptr;
    const int crn = real_object(QUEST_CHEST_VNUM);
    if(crn >= 0) {
        chest = read_object(crn, REAL);
    }

    if(gem_vnum >= 0) {
        const int grn = real_object(gem_vnum);
        if(grn >= 0) {
            struct obj_data* gem = read_object(grn, REAL);
            if(gem) {
                if(chest) { obj_to_obj(gem, chest); } else { obj_to_char(gem, t); }
            }
        }
    }
    for(int i = 0; i < n_pot; i++) {
        const int pv  = POT_REWARD_STAFF_BASE + number(0, POT_REWARD_STAFF_COUNT - 1);
        const int prn = real_object(pv);
        if(prn >= 0) {
            struct obj_data* pot = read_object(prn, REAL);
            if(pot) {
                if(chest) { obj_to_obj(pot, chest); } else { obj_to_char(pot, t); }
            }
        }
    }
    if(equip != nullptr) {
        if(chest) { obj_to_obj(equip, chest); } else { obj_to_char(equip, t); }
    }
    /* standard: il premio (equip, gemma o pozioni) sta sempre in una sacca, cosi' il
     * testo e' sempre coerente. Il ramo sciolto scatta solo se la sacca non si
     * istanzia (deploy mancante dell'obj 9797), e li' il messaggio non la nomina. */
    if(chest) {
        obj_to_char(chest, t);
        send_to_char("\n\r$c0014Per la tua prestazione da record, la Gilda ti lascia una sacca del mercenario.$c0007\n\r", t);
        act("$c0014La Gilda dei Mercenari lascia a $n una sacca del mercenario.$c0007", FALSE, t, 0, 0, TO_ROOM);
    } else {
        send_to_char("\n\r$c0014Per la tua prestazione da record, la Gilda ti lascia una ricompensa.$c0007\n\r", t);
        act("$c0014La Gilda dei Mercenari ricompensa $n per la sua prestazione.$c0007", FALSE, t, 0, 0, TO_ROOM);
    }
    mudlog(LOG_PLAYERS, "%s earns a mercenary's pouch (record quest).", GET_NAME(t));
    save_char(t, AUTO_RENT, 0);
}

static void QuestRicercaReward(struct char_data* ch) {
    struct affected_type* af = QuestAffect(ch);
    int premio[3] = { 0 };
    QuestComputeHuntPremio(ch, af, premio);
    QuestPayScaledReward(ch, premio, 50);
}

/* Consegna di una ricerca: il questante passa l'oggetto cercato al questor con
 * 'give'. Verifica tipo-quest, destinatario (il questor) e identita' dell'oggetto
 * (vnum del questitem riservato nel descrittore). Ritorna true se gestita. */
static bool QuestRicercaTryDeliver(struct char_data* ch, struct char_data* questor, const char* arg) {
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier) || QuestDescType(af->modifier) != 2) {
        return false;
    }
    char a_obj[MAX_INPUT_LENGTH];
    char a_vict[MAX_INPUT_LENGTH];
    const char* rest = one_argument(arg, a_obj);
    one_argument(rest, a_vict);
    if(!*a_obj || !*a_vict) {
        return false;
    }
    if(get_char_room_vis(ch, a_vict) != questor) {
        return false;  /* non lo sta dando al questor */
    }
    struct obj_data* item = get_obj_in_list_vis(ch, a_obj, ch->carrying);
    if(item == nullptr) {
        return false;
    }
    const int ovnum = QUEST_ZONE + QuestDescOffset(af->modifier);
    if(item->item_number < 0 || obj_index[item->item_number].iVNum != ovnum) {
        return false;  /* non e' l'oggetto della ricerca */
    }

    /* Immortali: possono concludere la quest (il questor accetta l'oggetto) ma
     * la Gilda non li paga, e non maturano achievement. */
    const bool immortal = (GetMaxLevel(ch) >= IMMORTALE);
    if(immortal) {
        send_to_char("\n\r$c0014La Gilda dei Mercenari non ammette immortali!$c0007\n\r", ch);
        act("$n prende $p e lo ripone, senza versarti ricompensa.", FALSE, questor, item, ch, TO_VICT);
    } else {
        char buf[MAX_STRING_LENGTH];
        snprintf(buf, sizeof(buf), "%s Ottimo lavoro! Ecco la tua ricompensa.", GET_NAME(ch));
        do_tell(questor, buf, CMD_TELL);
        act("$n prende $p e annuisce soddisfatto.", FALSE, questor, item, ch, TO_VICT);
        QuestRicercaReward(ch);

        struct char_data* self = QuestRealSelf(ch);
        if(IS_POLY(ch) && ch->desc && ch->desc->original) {
            self = ch->desc->original;
        }
        if(self) {
            self->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESEARCH_COMPLETE] += 1;
            self->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_COMPLETE] += 1;
        }
        CheckAchie(ch, ACHIE_QUEST_RESEARCH_COMPLETE, OTHER_ACHIE);
        CheckAchie(ch, ACHIE_QUEST_COMPLETE, OTHER_ACHIE);
    }

    extract_obj(item);

    /* Successo: NON rimuovo STATUS_QUEST. Come caccia e salvataggio, l'effetto
     * resta sul PG e scade da se', facendo da cooldown prima di poterne chiedere
     * un'altra (EndQuest, che lo toglie, e' per morte/fallimento). Consumo
     * contratto e pagine dell'atlante. */
    QuestTryRecordChest(ch);  /* premio oggetto a tempo record: consegnato anche agli immortali */
    QuestDustCarriedPapers(ch);
    QuestHintMarkGiven(ch);  /* quest conclusa: niente altri indizi nel cooldown */
    QuestMarkCompleted(ch);  /* cooldown: non re-istanziare */
    g_quest_leave_warned.erase(GET_NAME(ch));
    unlink_quest_refs(ch);
    return true;
}

/* Istanzia e bilancia il bersaglio quando il questante entra nella zona.
 * Dispatcha per tipo (0 caccia, 1 salvataggio). Identita' (vnum/nome/descr)
 * rigenerata in modo deterministico dal descrittore + nome del pg, cosi' resta
 * identica ad ogni respawn/relog. */
static void QuestSpawnTarget(struct char_data* ch) {
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return;
    }
    if(char_is_live(ch->specials.quest_ref)) {
        return;  /* gia' spawnato */
    }

    const int qtype    = QuestDescType(af->modifier);
    const bool rescue  = (qtype == 1);
    const int zone_idx = QuestDescArea(af->modifier);  /* chiave d'area: spawn nella sotto-area */
    const int vnum     = QUEST_ZONE + QuestDescOffset(af->modifier);

    if(real_mobile(vnum) < 0) {
        send_to_char("\n\r$c0014Il bersaglio della tua missione sembra svanito nel nulla...$c0007\n\r", ch);
        EndQuest(ch, true);
        return;
    }

    /* Un solo proc per tutti i template: il tipo lo decide l'istanza (vedi
     * MobQuestFissa). mob_index[].func e' per prototipo e i template sono in
     * comune fra caccia e salvataggio. */
    AssignMob(vnum, MobQuestFissa, "MobQuestFissa", "");

    struct char_data* quest_tgt = read_mobile(real_mobile(vnum), REAL);
    if(quest_tgt == nullptr) {
        send_to_char("\n\r$c0014Il bersaglio della tua missione sembra svanito nel nulla...$c0007\n\r", ch);
        EndQuest(ch, true);
        return;
    }

    /* salvataggio: mai tra gli alberi, il disperso non potrebbe seguire */
    const bool tree_ok = !rescue && QuestCanTreeTravel(ch);
    /* prima scelta: una stanza collegata, senza uscire dalla zona, a quella da
     * cui il questante e' appena entrato */
    std::unordered_set<long> linked;
    QuestLinkedInZone(ch->in_room, tree_ok, linked);
    int dest = QuestRandomRoomInZone(zone_idx, tree_ok, &linked);
    if(dest < 0) {
        dest = QuestRandomRoomInZone(zone_idx, tree_ok);  /* nessuna collegata: come prima */
    }
    if(dest < 0) {
        dest = ch->in_room;  /* fallback: stanza del questante */
    }
    char_to_room(quest_tgt, dest);

    /* identita' deterministica: stesso vnum/nome/descrizione ad ogni respawn */
    const std::string gen = QuestMobName(QuestSeed(QuestRealSelf(ch), af->modifier));
    quest_tgt->player.name = strdup(gen.c_str());
    {
        std::string full = gen + ", " + quest_tgt->player.short_descr;
        quest_tgt->player.short_descr = strdup(full.c_str());
    }

    /* link bersaglio <-> questante */
    ch->specials.quest_ref = quest_tgt;
    quest_tgt->specials.quest_ref = ch;
    QuestParleyForgetAll(ch);  /* preda nuova: stato parley pulito (anche al resume post-relogin) */

    /* EqValueIndex del pg al momento dello spawn: bilanciamento d'ingresso */
    quest_tgt->specials.eq_val_idx = GetCharBonusIndex(ch);

    /* sentinella + non aggressivo in entrambi i casi */
    SET_BIT(quest_tgt->specials.act, ACT_SENTINEL);
    REMOVE_BIT(quest_tgt->specials.act, ACT_AGGRESSIVE);
    REMOVE_BIT(quest_tgt->specials.act, ACT_META_AGG);
    REMOVE_BIT(quest_tgt->specials.act, ACT_HATEFUL);
    REMOVE_BIT(quest_tgt->specials.act, ACT_WIMPY);  /* niente fuga automatica a basso HP: la preda resta e combatte (poi eventuale parley) */

    /* fly + water breath: il bersaglio non resta bloccato su acqua/vuoto */
    SET_BIT(quest_tgt->specials.affected_by, AFF_FLYING | AFF_WATERBREATH);

    if(rescue) {
        QuestScaleRescueTarget(ch, quest_tgt);
        /* niente pin/volo e niente print: il player entra/esce liberamente */
        spell_quest(GetMaxLevel(ch)/4, quest_tgt, quest_tgt, 0);
        /* true sight permanente (livello >= 52): il disperso vede sempre il
         * player, anche invisibile, cosi' il follow e la consegna non restano
         * bloccati su un CAN_SEE fallito. Serve l'affect, non il solo flag:
         * su player invisibile CAN_SEE usa il modifier dell'affect
         * SPELL_TRUE_SIGHT per bucare l'invisibilita'. */
        {
            struct affected_type taf;
            taf.type      = SPELL_TRUE_SIGHT;
            taf.duration  = kQuestMobPermanentDuration;    /* permanente */
            taf.modifier  = MAX(52, GetMaxLevel(ch)) + 10;  /* buca qualunque invis */
            taf.location  = APPLY_NONE;
            taf.bitvector = AFF_TRUE_SIGHT;
            affect_to_char(quest_tgt, &taf);
        }
    } else {
        QuestScaleHuntTarget(ch, quest_tgt);
        QuestEntryPowerSet(ch);  /* snapshot potenza d'ingresso (best-owned) per il gate eq */
        /* preda pinnata nella zona: non deve uscire dall'area */
        SET_BIT(quest_tgt->specials.act, ACT_STAY_ZONE);
        SET_BIT(quest_tgt->specials.affected_by, AFF_FLYING);
        SET_BIT(quest_tgt->specials.affected_by, AFF_WATERBREATH);
        spell_quest(GetMaxLevel(ch)/2, quest_tgt, quest_tgt, 0);
        /* Caster di alto livello: la preda guadagna difese extra. Player
         * druido/mago/stregone/chierico di livello >= 50 -> scudo di fuoco;
         * da >= 51 anche globo di tenebre. Affect permanenti e silenziosi
         * (come fly/waterbreath/truesight). */
        if(GetMaxLevel(ch) >= 50 &&
                HasClass(ch, CLASS_MAGIC_USER | CLASS_DRUID | CLASS_SORCERER | CLASS_CLERIC)) {
            struct affected_type af;
            af.type      = SPELL_FIRESHIELD;
            af.duration  = kQuestMobPermanentDuration;
            af.modifier  = 0;
            af.location  = APPLY_NONE;
            af.bitvector = AFF_FIRESHIELD;
            affect_to_char(quest_tgt, &af);
            if(GetMaxLevel(ch) >= 51) {
                af.type      = SPELL_GLOBE_DARKNESS;
                af.duration  = kQuestMobPermanentDuration;
                af.modifier  = 5;
                af.location  = APPLY_HIDE;
                af.bitvector = AFF_GLOBE_DARKNESS;
                affect_to_char(quest_tgt, &af);
            }
        }
        send_to_char("\n\r$c0011Senti che la tua preda e' vicina... allontanarsi da quest'area potrebbe farla scappare!$c0007\n\r", ch);
    }

    mudlog(LOG_CHECK, "%s quest spawn (tipo %d): %s in %s", GET_NAME(ch), qtype, GET_NAME(quest_tgt), zonename_by_room(quest_tgt->in_room));
}

/* Equip bloccato finche' il cacciatore e' nella zona della preda spawnata:
 * impedisce di ri-tarare il combattimento cambiando equipaggiamento. */
bool QuestHuntGearLocked(struct char_data* ch) {
    struct char_data* self = QuestRealSelf(ch);
    if(self == nullptr || !IS_PC(self)) {
        return false;
    }
    struct affected_type* af = QuestAffect(self);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return false;
    }
    if(QuestDescType(af->modifier) != 0) {
        return false;  /* solo la caccia blocca l'equip; il salvataggio no */
    }
    struct char_data* mob = self->specials.quest_ref;
    if(!char_is_live(mob) || IS_PC(mob)) {
        return false;  /* preda non ancora spawnata */
    }
    struct room_data* prp = real_roomp(ch->in_room);
    struct room_data* mrp = real_roomp(mob->in_room);
    if(prp == nullptr || mrp == nullptr) {
        return false;
    }
    return prp->zone == mrp->zone;
}

/* Gate di potenza al cambio eq durante la caccia (parita' effimera): consente
 * qualsiasi variazione che non porti il potenziale del PG oltre quello d'ingresso
 * (best-owned-weapon) + slack. Ri-impugnare la propria arma dopo un disarm o
 * rimettere la borsa restano sotto il tetto; equipaggiare qualcosa di piu' forte
 * dell'ingresso viene negato. Il remove non passa di qui (non alza mai la potenza).
 * Chiamato da procarea_instance_wear_slot_allowed con lo slot gia' risolto. */
bool QuestHuntWearSlotDenied(struct char_data* ch, struct obj_data* obj, int pos) {
    if(ch == nullptr || obj == nullptr) { return false; }
    if(!QuestHuntGearLocked(ch)) { return false; }  /* caccia attiva, preda spawnata, stessa zona */
    float entry = 0.0f;
    if(!QuestEntryPowerGet(ch, entry)) { return false; }
    const float simulated = ProcAreaPowerIndexWithSlot(ch, pos, obj);
    if(simulated <= entry + QUEST_HUNT_WEAR_POWER_SLACK) { return false; }
    send_to_char("Non puoi accrescere il tuo potenziale oltre quello d'ingresso "
                 "mentre dai la caccia alla tua preda!\n\r", ch);
    return true;
}

/* Chiamata da char_to_room per ogni PC, cosi' da coprire TUTTI i modi di
 * entrare/uscire da una zona (camminata, portal, astral walk, transport via
 * tree/plant, doorway, skill psioniche, goto immortale): spawn della preda
 * all'ingresso della zona bersaglio, fallimento all'uscita dall'area. */
static bool QuestRescueTryDeliver(struct char_data* mob, struct char_data* t);
static bool QuestRescueTryFollow(struct char_data* mob, struct char_data* t);

/* Soppressione temporanea degli effetti quest all'ingresso stanza: la usa do_at
 * (immortale/scrying), che con char_to_room sposta il PG solo per sbirciare e poi
 * lo riporta indietro. Senza, 'look <dir>' su una stanza di un'altra zona farebbe
 * fallire la caccia. Contatore (do_at puo' annidarsi). */
static int g_quest_on_enter_suspend = 0;
void QuestOnEnterSuspend(bool on) {
    if(on) { g_quest_on_enter_suspend++; }
    else if(g_quest_on_enter_suspend > 0) { g_quest_on_enter_suspend--; }
}

void QuestHuntOnEnterRoom(struct char_data* ch) {
    if(ch == nullptr || !IS_PC(ch)) {
        return;
    }
    if(g_quest_on_enter_suspend > 0) {
        return;  /* spostamento transitorio (do_at / look <dir>): nessun effetto quest */
    }
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return;  /* nessuna caccia armata (o salvataggio) */
    }
    if(QuestDescType(af->modifier) == 2) {
        return;  /* ricerca: l'oggetto e' piazzato all'ingaggio, nessuno spawn qui */
    }
    if(QuestIsCompleted(ch)) {
        return;  /* quest gia' conclusa con successo: STATUS_QUEST e' solo cooldown */
    }
    struct room_data* prp = real_roomp(ch->in_room);
    if(prp == nullptr) {
        return;
    }

    if(char_is_live(ch->specials.quest_ref)) {
        /* solo la caccia fallisce uscendo dall'area; il salvataggio e' libero:
         * il player puo' entrare e uscire a piacimento senza far fallire. */
        if(QuestDescType(af->modifier) == 0) {
            /* parley aperto: se il player ha cambiato stanza (la preda e' rimasta
             * indietro) la preda coglie l'attimo e fugge, quest fallita. */
            if(QuestParleyActive(ch) && ch->specials.quest_ref->in_room != ch->in_room) {
                send_to_char("\n\r$c0014Lasci la stanza: la preda coglie l'attimo e fugge. La caccia fallisce.$c0007\n\r", ch);
                EndQuest(ch, true);
                return;
            }
            struct room_data* mrp = real_roomp(ch->specials.quest_ref->in_room);
            if(mrp == nullptr || mrp->zone != prp->zone) {
                send_to_char("\n\r$c0014Hai lasciato l'area: la tua preda ti sfugge e la caccia fallisce.$c0007\n\r", ch);
                EndQuest(ch, true);
            } else {
                g_quest_leave_warned.erase(GET_NAME(ch));  /* di nuovo in zona */
            }
        } else {
            /* salvataggio: percorso istantaneo, niente attesa del tick. Se porto
             * il disperso in una stanza col receptionist consegno subito;
             * altrimenti, se sono nella sua stanza, avvio il follow. */
            struct char_data* dmob = ch->specials.quest_ref;
            if(!QuestRescueTryDeliver(dmob, ch)) {
                QuestRescueTryFollow(dmob, ch);
            }
        }
        return;
    }

    /* armata ma non spawnata: entrando nella zona bersaglio istanzio il bersaglio */
    if(prp->zone == QuestDescZone(af->modifier)) {
        QuestSpawnTarget(ch);
    }
}

/* Camminata (RawMove): se il passo porterebbe fuori dalla zona della preda, la
 * prima volta ignora il comando con un avviso; al tentativo successivo lo
 * lascia passare (sara' char_to_room/QuestHuntOnEnterRoom a far fallire).
 * Solo per la caccia a piedi: gli altri trasferimenti non sono inibiti. */
bool QuestHuntWalkBlocked(struct char_data* ch, long new_room) {
    if(ch == nullptr || !IS_PC(ch)) {
        return false;
    }
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        return false;
    }
    if(QuestDescType(af->modifier) != 0) {
        return false;  /* solo la caccia e' vincolata all'area */
    }
    if(!char_is_live(ch->specials.quest_ref)) {
        return false;  /* preda non ancora spawnata: nessun vincolo */
    }
    struct room_data* mrp = real_roomp(ch->specials.quest_ref->in_room);
    struct room_data* drp = real_roomp(new_room);
    if(mrp == nullptr || drp == nullptr) {
        return false;
    }
    if(drp->zone == mrp->zone) {
        g_quest_leave_warned.erase(GET_NAME(ch));  /* resta in zona */
        return false;
    }
    const std::string key = GET_NAME(ch);
    if(g_quest_leave_warned.find(key) == g_quest_leave_warned.end()) {
        g_quest_leave_warned.insert(key);
        send_to_char("\n\r$c0014Stai per lasciare la zona, la tua preda potrebbe fuggire...$c0007\n\r", ch);
        return true;   /* ignora il comando (prima volta) */
    }
    return false;      /* gia' avvisato: lascia uscire */
}

/* DEBUG immortali: forza il completamento con successo della quest attiva, con lo
 * STESSO esito del completamento naturale per un immortale (niente paga, ma sacca
 * a tempo record, contratto/mappa consumati, bersaglio/oggetto rimosso,
 * STATUS_QUEST lasciato come cooldown). true se gestito. */
static bool QuestImmoForceComplete(struct char_data* ch, struct char_data* questor) {
    if(ch == nullptr || !IS_PC(ch) || GetMaxLevel(ch) < IMMORTALE) {
        return false;  /* solo immortali */
    }
    struct affected_type* af = QuestAffect(ch);
    if(af == nullptr || !QuestDescValid(af->modifier)) {
        if(questor != nullptr) {
            do_tell(questor, "Non risulti avere un incarico in corso.", CMD_TELL);
        }
        return true;
    }
    if(QuestIsCompleted(ch)) {
        if(questor != nullptr) {
            do_tell(questor, "Hai gia' concluso il tuo incarico.", CMD_TELL);
        }
        return true;
    }
    const long modifier = af->modifier;

    /* stesso esito del ramo immortale naturale (caccia/salvataggio/ricerca) */
    send_to_char("\n\r$c0014La Gilda dei Mercenari non ammette immortali!$c0007\n\r", ch);
    QuestTryRecordChest(ch);
    QuestDustCarriedPapers(ch);
    QuestHintMarkGiven(ch);
    QuestMarkCompleted(ch);

    /* rimuovo il bersaglio gia' istanziato (caccia/salvataggio) e l'oggetto di
     * una ricerca ovunque sia. */
    struct char_data* mob = ch->specials.quest_ref;
    unlink_quest_refs(ch);
    if(char_is_live(mob)) {
        extract_char_deferred(mob);
    }
    QuestRemovePlacedObject(ch, modifier);

    act("$c0014$n ha reso onore alla Gilda dei Mercenari!$c0007", FALSE, ch, 0, 0, TO_ROOM);
    g_quest_leave_warned.erase(GET_NAME(ch));
    return true;
}

MOBSPECIAL_FUNC(AssignQuest) {
	char buf[MAX_STRING_LENGTH];
	struct char_data* questor;
    struct obj_data* given_contract = nullptr;  /* contratto consegnato, per il gesto finale */
    int durata;
    int quest_type;     /* 0.Caccia 1.salvataggio 2.ricerca 3.Consegna */

	questor = FindMobInRoomWithFunction(ch->in_room, reinterpret_cast<genericspecial_func>(AssignQuest));

	if(!questor) {
		return(FALSE);
	}

    /* DEBUG immortali: 'say completa' (o ''completa') a un mercenario risolve la
     * quest attiva con lo stesso esito del completamento naturale. */
    if(type == EVENT_COMMAND && (cmd == CMD_SAY || cmd == CMD_SAY_APICE)
       && IS_PC(ch) && IS_IMMORTALE(ch)) {
        char said[MAX_INPUT_LENGTH];
        one_argument(arg, said);
        if(!str_cmp(said, "completa")) {
            return QuestImmoForceComplete(ch, questor) ? TRUE : FALSE;
        }
    }

    /* Consegna di una ricerca: il questante fa 'give <oggetto> <questor>'. */
    if(type == EVENT_COMMAND && cmd == CMD_GIVE && IS_PC(ch)) {
        if(QuestRicercaTryDeliver(ch, questor, arg)) {
            return(TRUE);
        }
        return(FALSE);
    }

    if(type == EVENT_COMMAND && cmd == CMD_ASK && IS_PC(ch)) {

        arg = one_argument(arg, buf);
        if(!*buf || get_char_room_vis(ch, buf) != questor) {
            return(FALSE);
        }

        if(!CAN_SEE(questor, ch)) {
            do_say(questor, "Eh? Chi ha parlato??", CMD_SAY);
            return(FALSE);
        }

        if(GetMaxLevel(ch) < INIZIATO) {
            snprintf(buf, sizeof(buf),"%s Torna quando cresci.",GET_NAME(ch));
            do_tell(questor, buf, CMD_TELL);
            return(FALSE);
        }

        if(strstr(arg, "quest") != nullptr) {

            if(!affected_by_spell(ch, STATUS_QUEST)) {

            /* REQUIEM 2026: scelta diretta caccia/salvataggio/ricerca (rimosso lo
             * switch per razza + messaggio fuorviante: il tipo veniva comunque
             * sovrascritto subito dopo). Consegna (3) scartata. */
            quest_type = number(0,2);
            QuestHintResetGiven(ch);
            QuestClearCompleted(ch);  /* nuovo ingaggio: un indizio disponibile */
            QuestParleyForgetAll(ch);  /* parley squarciato: slate pulito */

            switch(quest_type) {

                case 0      : {

                    /* CACCIA (REQUIEM 2026): non spawno ora. Riservo una zona
                     * bersaglio e armo STATUS_QUEST (descrittore in modifier);
                     * la preda viene istanziata e bilanciata quando il cacciatore
                     * entra nella zona -> QuestHuntOnEnterRoom/QuestSpawnTarget. */
                    int zone_idx = -1;
                    const int target_room = QuestPickTargetRoom(ch, &zone_idx, false);  /* caccia: tutte le zone */
                    const int off = QuestPickVnumOffset();

                    if(zone_idx < 0 || off < 0) {
                        snprintf(buf, sizeof(buf), "%s Al momento non ho cacce da affidarti, torna piu' tardi.", GET_NAME(ch));
                        do_tell(questor, buf, CMD_TELL);
                        return(TRUE);
                    }

                    const int descriptor = QuestDescPack(0, zone_idx, off);

                    durata = GetMaxLevel(ch)/2;
                    spell_quest(durata, ch, ch, 0);
                    {
                        struct affected_type* qaf = QuestAffect(ch);
                        if(qaf) {
                            qaf->modifier = descriptor;
                        }
                    }

                    /* niente caccia al seguito/in gruppo */
                    if(ch->master) {
                        stop_follower(ch);
                    }
                    if(IS_AFFECTED(ch, AFF_GROUP)) {
                        REMOVE_BIT(ch->specials.affected_by, AFF_GROUP);
                    }

                    /* nome della preda: deterministico dallo stesso seed dello
                     * spawn, cosi' coincide con quello che il player trovera'. */
                    const std::string prey_name = QuestMobName(QuestSeed(QuestRealSelf(ch), descriptor));

                    /* I dettagli vanno sul contratto (la battuta di do_tell si
                     * troncava): qui solo nome + "eccoti il contratto". */
                    given_contract = QuestGiveContract(ch, 0, prey_name, zonename_by_room(target_room));

                    snprintf(buf, sizeof(buf), "%s Ho un contratto di caccia per te: la tua preda si chiama %s, eccoti il contratto con i dettagli. Mettiti sulle sue tracce, e buona fortuna.", GET_NAME(ch), prey_name.c_str());

                // Quest Achievement
                    if(IS_POLY(ch))
                    {
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_HUNT_TOTAL] += 1;
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_HUNT_TOTAL] += 1;
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                        }
                    }

                    mudlog(LOG_CHECK, "%s hunt armed: zona %s vnum %d", GET_NAME(ch), zonename_by_room(target_room), QUEST_ZONE + off);

                    break;
                }
                case 1      : {
                    /* SALVATAGGIO (REQUIEM 2026): come la caccia, armo lo stato;
                     * il disperso viene istanziato e bilanciato all'ingresso
                     * nella zona (QuestHuntOnEnterRoom -> QuestSpawnTarget). A
                     * differenza della caccia, il player puo' entrare e uscire
                     * liberamente: nessun fallimento all'uscita, nessun lock. */
                    int zone_idx = -1;
                    const int target_room = QuestPickTargetRoom(ch, &zone_idx, true);  /* salvataggio: solo zone basse-medie */
                    const int off = QuestPickVnumOffset();

                    if(zone_idx < 0 || off < 0) {
                        snprintf(buf, sizeof(buf), "%s Al momento non ho missioni da affidarti, torna piu' tardi.", GET_NAME(ch));
                        do_tell(questor, buf, CMD_TELL);
                        return(TRUE);
                    }

                    const int descriptor = QuestDescPack(1, zone_idx, off);

                    durata = GetMaxLevel(ch)/2;  /* stesso budget tempo della caccia: premio scalato al 75% */
                    spell_quest(durata, ch, ch, 0);
                    {
                        struct affected_type* qaf = QuestAffect(ch);
                        if(qaf) {
                            qaf->modifier = descriptor;
                        }
                    }

                    const std::string lost_name = QuestMobName(QuestSeed(QuestRealSelf(ch), descriptor));

                    given_contract = QuestGiveContract(ch, 1, lost_name, zonename_by_room(target_room));

                    snprintf(buf, sizeof(buf), "%s %s si e' smarrito da qualche parte verso %s... eccoti il contratto, trovalo!", GET_NAME(ch), lost_name.c_str(), zonename_by_room(target_room));

                // Quest Achievement
                    if(IS_POLY(ch))
                    {
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESCUE_TOTAL] += 1;
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESCUE_TOTAL] += 1;
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                        }
                    }

                    mudlog(LOG_CHECK, "%s rescue armed: zona %s vnum %d", GET_NAME(ch), zonename_by_room(target_room), QUEST_ZONE + off);

                    break;
                }
                case 2      : {
                    /* RICERCA (REQUIEM 2026): come il salvataggio ma con un
                     * oggetto. Piazzo un questitem in una zona bassa-media, di
                     * proprieta' del questante (solo lui lo raccoglie, gate in
                     * obj_run_get). Va riportato al questor e consegnato con
                     * 'give' (intercettato qui su CMD_GIVE). Entrata/uscita
                     * libere, nessun lock, nessuno spawn all'ingresso. */
                    int zone_idx = -1;
                    const int target_room = QuestPickTargetRoom(ch, &zone_idx, false);  /* ricerca: tutte le zone, come la caccia */
                    const int ooff = QuestPickObjOffset();

                    if(zone_idx < 0 || ooff < 0) {
                        snprintf(buf, sizeof(buf), "%s Al momento non ho ricerche da affidarti, torna piu' tardi.", GET_NAME(ch));
                        do_tell(questor, buf, CMD_TELL);
                        return(TRUE);
                    }

                    const int ovnum = QUEST_ZONE + ooff;
                    struct obj_data* item = read_object(real_object(ovnum), REAL);
                    if(item == nullptr) {
                        snprintf(buf, sizeof(buf), "%s Al momento non ho ricerche da affidarti, torna piu' tardi.", GET_NAME(ch));
                        do_tell(questor, buf, CMD_TELL);
                        return(TRUE);
                    }

                    const int droom = QuestRandomRoomInZone(zone_idx, QuestCanTreeTravel(ch));
                    if(droom < 0) {
                        extract_obj(item);
                        snprintf(buf, sizeof(buf), "%s Al momento non ho ricerche da affidarti, torna piu' tardi.", GET_NAME(ch));
                        do_tell(questor, buf, CMD_TELL);
                        return(TRUE);
                    }

                    const int descriptor = QuestDescPack(2, zone_idx, ooff);

                    durata = GetMaxLevel(ch)/2;  /* stesso budget tempo della caccia: premio scalato al 50% */
                    spell_quest(durata, ch, ch, 0);
                    {
                        struct affected_type* qaf = QuestAffect(ch);
                        if(qaf) {
                            qaf->modifier = descriptor;
                        }
                    }

                    /* marca l'oggetto come quest e di proprieta' del questante */
                    item->char_vnum = QUEST_ZONE;  /* marker oggetto-quest */
                    SET_BIT(item->obj_flags.extra_flags2, ITEM2_PERSONAL);
                    {
                        struct char_data* self = QuestRealSelf(ch);
                        const char* nm = (self && GET_NAME(self)) ? GET_NAME(self) : GET_NAME(ch);
                        strncpy(item->personal_owner, nm, sizeof(item->personal_owner) - 1);
                        item->personal_owner[sizeof(item->personal_owner) - 1] = '\0';
                    }
                    obj_to_room(item, droom);

                    const std::string obj_name = (item->short_description && *item->short_description)
                                                 ? std::string(item->short_description) : std::string("l'oggetto cercato");

                    std::string droom_name;
                    if(struct room_data* drp = real_roomp(droom)) {
                        if(drp->name) {
                            droom_name = drp->name;
                        }
                    }
                    given_contract = QuestGiveContract(ch, 2, obj_name, zonename_by_room(target_room), droom_name);

                    /* $c0013 dopo il nome oggetto: il suo $c0007 interno resetta
                     * al colore di default, qui ripristino il colore del tell. */
                    snprintf(buf, sizeof(buf), "%s Recupera %s$c0013 da %s e riportamelo: eccoti il contratto.", GET_NAME(ch), obj_name.c_str(), zonename_by_room(target_room));

                // Quest Achievement
                    if(IS_POLY(ch))
                    {
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESEARCH_TOTAL] += 1;
                        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESEARCH_TOTAL] += 1;
                        ch->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_TOTAL] += 1;
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                        }
                    }

                    mudlog(LOG_CHECK, "%s research armed: obj %d zona %s", GET_NAME(ch), ovnum, zonename_by_room(target_room));

                    break;
                }
                case 3      :
                    break;
                default:
                    break;
            }

            /* Caccia e salvataggio ora armano soltanto lo stato: lo spawn e il
             * bilanciamento del bersaglio avvengono all'ingresso nella zona
             * (QuestSpawnTarget), non qui. */

            } else {

                snprintf(buf, sizeof(buf), "%s Non puoi sobbarcarti di tutto il lavoro del regno, torna piu' tardi!",GET_NAME(ch));
            }

        } else if(strstr(arg, "indizio") != nullptr) {
            if(!affected_by_spell(ch, STATUS_QUEST)) {
                snprintf(buf, sizeof(buf), "%s Indizi? Ma di che parli che non hai alcun affare qui...",GET_NAME(ch));
            } else {
                snprintf(buf, sizeof(buf), "%s Affido solamente gli ingaggi. Per le informazioni e' ad orecchie di ladri, cacciatori e mercanti che devi rivolgerti.",GET_NAME(ch));
            }
        } else {
            snprintf(buf, sizeof(buf), "%s Se vuoi ho un lavoretto per te. Chiedimi una quest...",GET_NAME(ch));
        }

        do_tell(questor, buf, CMD_TELL);

        /* gesto di consegna del contratto, dopo la battuta del questor */
        if(given_contract != nullptr) {
            act("$n ti consegna $p.", FALSE, questor, given_contract, ch, TO_VICT);
        }

    } else {
        return(FALSE);
    }

    return(TRUE);

	}

/**************************/
/* SALVO 2006 Quest fisse */
/**************************/
/*
R xxxx MobKillInRoom VNum Tipo Premio SideProcedure
M xxxx ItemGiven VNum Tipo Premio SideProcedure
O xxxx ItemPut VNum Tipo Premio SideProcedure
O xxxx TransformObj LIST_BEG LIST_END RESULT
O xxxx SummonMOB LIST_BEG LIST_END RESULT ROOM

TransformObj
dove xxxxx e' un oggetto (ovviamente container)
LIST_BEG e LIST_END sono i VNUM di due oggetti dell'area; se tutti gli
oggetti della lista si trovano all'interno dell'oggetto xxxxx vengono
junkati ed al loro post0 compare l'oggetto di VNUM [RESULT]

SummonMOB
Dove RESULT stavolta e' il VNUM del MOB da evocare e, se ROOM e' specificato
e' la stanza dove il MOB compare, altrimenti il MOB compare nella stessa
stanza.

Allora, a livello di parametri le procedure funzionano circa allo stesso
modo, cambia solo il loro metodo di attivazione:
R MobKillInRoom si attiva quando il mostro VNum muore nella stanza specificata
M ItemGiven si attiva quando il MOB riceve l'oggetto VNum (l'oggetto viene
junkato)
O ItemPut si attiva quando nel contenitore viene posto l'oggetto VNum
(l'oggetto viene junkato)

Tipo e' il tipo di premio; il significato del parametro Premio dipende dal
tipo di quest:
0 il premio viene dato in XP
1 il premio viene dato in Gold
2 il premio viene dato in Rune degli eroi; e' importante non pagare rune ai
PG che hanno piu' livelli del MOB ucciso, in tal modo possiamo creare quest
fisse anche per bassi livelli senza che i principi vi si affollino per
ottenere rune facili
3 il premio e' un oggetto specifico (magari da usare assieme ad una delle
altre)
4 il premio e' un oggetto casuale scelto da una lista (come in Xarah); il
parametro Premio in questo caso contiene un contatore (0 vuol dire che non
ci sono premi) che indica la dimensione della tabella dei premi; la tabella
parte dall'ultimo oggetto dell'area (per convenzione vnum xxx99) e va
indietro per n valori (xxx99-n+1);
5 il premio e' un oggetto casuale generato sul momento; Premio e' il livello
indicativo dell'oggetto

SideProcedure e' una procedura addizionale da attivare alla fine della
quest; si usa senza parametri e si occupa di tutti gli effetti speciali (ad
esempio teleport)

Il premio in XP o Rune viene assegnato al gruppo di cui fa parte il PG che
compie l'azione scatenante (uccide il MOB o consegna l'oggetto). In ogni
caso vengono divisi in parti eque ed eventuali resti vengono distribuiti ai
membri del gruppo in ordine di join (iniziando dal capogruppo); ad esempio
in un gruppo di  4 persone, se il premio e' 6 Rune, sono 1 runa a testa +1
runa addizionale per il  capogruppo e per il secondo che joina.

Per i premi in Gold o Oggetti e' piu' complesso: se la procedura e' legata
alla room l'oggetto (o il tesoro) dovrebbe apparire in terra con un
messaggio; se la procedura e' legata ad un MOB il MOB da il premio al
capogruppo del gruppo che contiene il PG che compie l'azione; se la
procedura e' legata ad un oggetto, il premio verra' caricato al suo interno.

So che le procedure sono complesse, ma possiamo procedere per passi a
realizzarle. Innanzitutto ti direi di cominciare con la MobCaccia ed
implementare solo il tipo di premio 2 (rune degli eroi), senza pero'
implementare l'utilizzo del parametro SideProcedure che puo' aspettare; in
questo modo possiamo subito iniziare ad implementare delle quest fisse anche
se molto semplici tipo uccidi il MOB e prendi le rune.

Poi se hai tempo procedi a creare i tipi 1, 0 e 3 che verranno usate molto
meno. Per la 4 credo che ti basti copiare un po' di codice dalla special che
genera Thion.
*/


/* Proc unico dei bersagli delle quest fisse. I template 9700+ sono condivisi
 * fra caccia e salvataggio e il proc speciale si assegna al PROTOTIPO, non
 * all'istanza: assegnando MobCaccia o MobSalvataggio ad ogni spawn, il secondo
 * questante con lo stesso template cambiava il comportamento anche della preda
 * (o del disperso) del primo, che alla morte non pagava. Qui il tipo viene
 * letto dal descrittore del questante collegato a QUESTA istanza. */
MOBSPECIAL_FUNC(MobQuestFissa) {
    int qtype = 0;
    if(mob != nullptr && char_is_live(mob->specials.quest_ref)) {
        const struct affected_type* const qa = QuestAffect(mob->specials.quest_ref);
        if(qa != nullptr && QuestDescValid(qa->modifier)) {
            qtype = QuestDescType(qa->modifier);
        }
    }
    return (qtype == 1) ? MobSalvataggio(ch, cmd, arg, mob, type)
                        : MobCaccia(ch, cmd, arg, mob, type);
}

MOBSPECIAL_FUNC(MobCaccia) {
    struct affected_type* af;
    struct char_data* t;
    struct char_data* p;
    struct room_data* rp;
    int premio[3] = { 0 }; /* 0.coin, 1.xp, 2.rune */
    int n,x;

    if(!char_is_live(mob->specials.quest_ref)) {
        unlink_quest_refs(mob);
        if(type == EVENT_DEATH) {
            mudlog(LOG_CHECK, "Quest: preda %s morta senza questante collegato, nessun premio.", GET_NAME(mob));
        }
        if(type == EVENT_TICK) {
            rp = real_roomp(mob->in_room);
            if(rp && rp->people) {
                act("\n\r$c0014$n$c0014 ha perso il senso della sua esistenza...$c0007", FALSE, mob, 0, 0, TO_ROOM);
            }
            extract_char_deferred(mob);
        }
        return FALSE;
    }

    t = mob->specials.quest_ref;

    switch(type) {

    case EVENT_DEATH    :

        if(!char_is_live(t)) {
            unlink_quest_refs(mob);
            return FALSE;
        }

        if(t->lastmkill != nullptr && t->in_room == ch->in_room && strstr(t->lastmkill, GET_NAME(ch))) {

            unlink_quest_refs(t);

            for(af = t->affected; af; af = af->next) {
                if(af->type == STATUS_QUEST) {

                    if(GetMaxLevel(t) >= IMMORTALE) {
                        send_to_char("\n\r$c0014La Gilda dei Mercenari non ammette immortali!$c0007\n\r", t);
                        QuestTryRecordChest(t);  /* premio oggetto a tempo record: consegnato anche agli immortali */
                        QuestDustCarriedPapers(t);  /* immortale: niente paga, ma via contratto e mappa */
                        QuestHintMarkGiven(t);
                        QuestMarkCompleted(t);  /* immortale: quest conclusa, cooldown senza re-spawn */
                        return FALSE;
                    }

                    x = GetMaxLevel(t)/2;

                    premio[0] = (x*20010)-((x-af->duration)*20000);
                    const int  premio0_base = premio[0];               /* base pre-correzioni, per il floor */
                    const bool eccellente   = (af->duration >= x - 2); /* eccellente = tempo record */
                    if(IS_PKILLER(t)) {
                        premio[1] = (x*100000)-((x-af->duration)*100000);
                    }
                    if(IS_PRINCE(t) && af->duration >= x-2) {
                        premio[2] = 1;
                    }

                    if(t->followers || t->master) {
                        send_to_char("\n\r$c0014La Gilda dei Mercenari.... si vergogna di te! Non hai avuto il coraggio di affrontarlo in solitaria.$c0007\n\r", t);

                        if(t->followers) {
                            send_to_char("\n\r$c0014Non puoi affrontare una sfida con dei seguaci.$c0007\n\r", t);
                        }

                        if(t->master) {
                            send_to_char("\n\r$c0014Non puoi affrontare una sfida con quando segui qualcuno.$c0007\n\r", t);
                        }

                        mudlog(LOG_CHECK, "Quest: %s uccide la preda in gruppo, nessun premio.", GET_NAME(t));
                        return FALSE;
                    }

                    const int ticks = x - af->duration;
                    mudlog(LOG_CHECK, "%s completes %s quest in %d ticks.", GET_NAME(t), HSHR(t), ticks);

                    std::string msg = "\n\r$c0014Completi la tua missione in ";
                    if(ticks < 2) {
                        msg += "un'ora";
                    } else {
                        msg += std::to_string(ticks);
                        msg += " ore";
                    }
                    msg += ", la Gilda dei Mercenari valuta la tua prestazione in maniera ";
                    if(af->duration >= x-2) {
                        msg += "eccellente! 'Estremamente veloce ed efficiente, complimenti!'.";
                    } else if(af->duration >= floor(x/2)) {
                        msg += "sufficiente. 'Ti consigliamo di allenarti ulteriormente'.";
                    } else {
                        msg += "scarsa. 'Non ci siamo proprio, ti suggeriamo di chiedere dei consigli in futuro... magari ladri e mercanti sapranno indicarti'.";
                    }
                    msg += "\n\r";
                    send_to_char(msg.c_str(), t);

                    if((x = GetCharBonusIndex(t) - ch->specials.eq_val_idx) > 0) {
                        mudlog(LOG_CHECK, "Eq value of %s increased of %d",GET_NAME(t), x);
                        send_to_char("$c0011Tenendo conto che il tuo potere e' cresciuto molto rispetto a quando ti abbiamo ingaggiato... $c0007\n\r", t);

                        premio[0] -= x*200;
                        premio[1] -= x*1600;
                        premio[2] = 0;

                    } else if(x < 0) {
                        mudlog(LOG_CHECK, "Eq value of %s decreased of %d",GET_NAME(t), x);
                        send_to_char("$c0011Tenendo conto che la tua sfida era superiore alle tue capacita'... $c0007\n\r", t);

                        premio[0] -= x*100;   /* x<0: bonus +|x| (sfida piu' dura delle tue capacita') */
                        premio[1] -= x*500;
                    }

                    ch->specials.eq_val_idx = 0;

                    /* mappa troncata: meta ardua da raggiungere, premio doppio */
                    if(QuestMapTruncated(t)) {
                        premio[0] *= 2;
                        premio[1] *= 2;
                        premio[2] *= 2;
                        send_to_char("\n\r$c0014La meta era ardua da raggiungere: la Gilda raddoppia la ricompensa.$c0007\n\r", t);
                    }
                    /* malus indizio: dimezza il premio finale della caccia */
                    if(QuestHintAlreadyGiven(t)) {
                        premio[0] /= 2;
                        premio[1] /= 2;
                        premio[2] /= 2;
                        send_to_char("\n\r$c0014Aver chiesto un indizio dimezza la ricompensa della Gilda, e niente sacca del mercenario.$c0007\n\r", t);
                    }

                    /* le penalita' riducono ma non creano premi negativi */
                    if(premio[0] < 0) { premio[0] = 0; }
                    if(premio[1] < 0) { premio[1] = 0; }
                    if(premio[2] < 0) { premio[2] = 0; }
                    /* una prestazione eccellente/record non finisce mai a "non vinci
                     * un piffero": le penalita' la riducono ma non la annullano. */
                    if(eccellente && premio[0] < premio0_base / 4) {
                        premio[0] = premio0_base / 4;
                    }

                    if(premio[0]+premio[1]+premio[2] <= 0) {
                        send_to_char("\n\r$c0011...non vinci un piffero. Cerca di essere piu' veloce e piu' coerente!$c0007\n\r", t);

                    } else {

                        for(n = 0;n < 3;n++) {
                            if(premio[n] > 0) {
                                std::string reward;
                                switch(n) {
                                    case 0  :
                                        GET_GOLD(t) += premio[0];
                                        reward = "$c0011Ricevi " + format_thousands(premio[0]) + " monete d'oro!$c0007\n\r";
                                        break;
                                    case 1  : {
                                        /* add_exp_checked avvisa da se' (limite/gilda); "Ottieni" solo se entra qualcosa */
                                        const int xp_added = add_exp_checked(t, premio[1] / std::max(1, HowManyClasses(t)));
                                        if(xp_added > 0) {
                                            reward = "$c0011Ottieni " + format_thousands(static_cast<long long>(xp_added) * std::max(1, HowManyClasses(t))) + " punti esperienza!$c0007\n\r";
                                        }
                                        break;
                                    }
                                    case 2  :
                                        GET_RUNEDEI(t) += premio[2];
                                        reward = std::string("$c0011Vieni marchiat") + SSLF(t) + " con " +
                                                 format_thousands(premio[2]) + " run" +
                                                 (premio[2] == 1 ? "a" : "e") + " degli Dei!$c0007\n\r";
                                        break;
                                    default:
                                        break;
                                }
                                if(!reward.empty()) {
                                    send_to_char(reward.c_str(), t);
                                }
                            }
                        }
                        save_char(t, AUTO_RENT, 0);
                    }
                act("$c0014$n ha reso onore alla Gilda dei Mercenari!$c0007", FALSE, t, 0, 0, TO_ROOM);

            // Quest Achievement
                if(IS_POLY(t))
                {
                    t->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_HUNT_COMPLETE] += 1;
                    t->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_COMPLETE] += 1;
                    if(!IS_SET(t->desc->original->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(t->desc->original->specials.act, PLR_ACHIE);
                    }
                }
                else
                {
                    t->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_HUNT_COMPLETE] += 1;
                    t->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_COMPLETE] += 1;
                    if(!IS_SET(t->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(t->specials.act, PLR_ACHIE);
                    }
                }
                CheckAchie(t, ACHIE_QUEST_COMPLETE, OTHER_ACHIE);
                CheckAchie(t, ACHIE_QUEST_HUNT_COMPLETE, OTHER_ACHIE);
                QuestTryRecordChest(t);  /* premio oggetto a tempo record */
                QuestHintMarkGiven(t);  /* quest conclusa: niente altri indizi nel cooldown */
                QuestMarkCompleted(t);  /* cooldown: non re-istanziare la preda */
                QuestDustCarriedPapers(t);  /* a fine quest: via contratto e pagine atlante */

                return TRUE;
            }
        }
        /* preda uccisa dal suo cacciatore, ma senza piu' STATUS_QUEST: prima
         * finiva qui in silenzio, ora lo dico al giocatore e lo scrivo nel log. */
        mudlog(LOG_CHECK, "Quest: %s uccide la preda %s senza STATUS_QUEST, nessun premio.", GET_NAME(t), GET_NAME(ch));
        send_to_char("\n\r$c0014La Gilda dei Mercenari non trova alcun incarico attivo a tuo nome: nessuna paga.$c0007\n\r", t);
    } else {
        mudlog(LOG_CHECK, "Quest: preda %s di %s uccisa da altri (lastmkill '%s', stanza pg %ld, stanza preda %ld), nessun premio.",
               GET_NAME(ch), GET_NAME(t), t->lastmkill != nullptr ? t->lastmkill : "-",
               static_cast<long>(t->in_room), static_cast<long>(ch->in_room));
        send_to_char("\n\r$c0014Qualcun altro compie il tuo dovere e finisci senza paga.$c0007\n\r", t);
        unlink_quest_refs(t);
        affect_from_char(t, STATUS_QUEST);
        CheckQuestFail(t);
        return FALSE;
    }

    break;

    case EVENT_COMMAND  :

        /* Parley squarciato aperto: il questante decide con la prossima azione.
         * (prima dell'early-return su arg vuoto: NOD non ha argomento) */
        if(QuestParleyActive(t) && ch == t) {
            if(cmd == CMD_NOD) {
                /* accetta: oggetto di 2 bande sopra la stima (fino a fucsia),
                 * restring 'di <nome mob>'; quest fallita, nessun altro premio. */
                struct affected_type* qaf = QuestAffect(ch);
                const int zone = (qaf && QuestDescValid(qaf->modifier)) ? QuestDescArea(qaf->modifier) : 0;
                struct obj_data* reward = procarea_mint_quest_reward(ch, 0, QuestZoneBandMalus(zone) - 2, mob->player.name);
                if(reward != nullptr) {
                    obj_to_char(reward, ch);
                }
                {
                    const char* nm = (mob->player.name && *mob->player.name) ? mob->player.name : "La preda";
                    std::string msg = std::string("\n\r$c0014") + nm + " ti consegna un prezioso oggetto, e scappa senza voltarsi....$c0007\n\r";
                    send_to_char(msg.c_str(), ch);
                }
                QuestParleyForgetAll(ch);
                struct char_data* preda = mob;
                unlink_quest_refs(ch);   /* rompe il link bilaterale */
                extract_char_deferred(preda);     /* preda via, senza messaggio extra */
                EndQuest(ch, true);      /* quest fallita: niente altri premi */
                return TRUE;
            }
            if((cmd >= CMD_NORTH && cmd <= CMD_DOWN) || cmd == CMD_FLEE) {
                /* il player lascia la stanza: la fuga la chiude QuestHuntOnEnterRoom
                 * al cambio stanza reale. Lascio proseguire il movimento. */
                return FALSE;
            }
            /* qualsiasi altra azione: la preda reagisce e attacca. */
            QuestParleyClear(ch);
            do_say(mob, "Tsk! Perle ai porci!", CMD_SAY);
            if(char_is_live(t) && t->in_room == mob->in_room) {
                hit(mob, t, 0);
            }
            return TRUE;
        }

        if(!*arg) {
            return FALSE;
        }

        if(cmd == CMD_KILL) {
            const std::string who = chop_argument(arg).first;

            if(!who.empty() && get_char_room_vis(mob, who.c_str()) == mob) {
                if(CAN_SEE(mob, ch)) {
                    const std::string tell = std::string(GET_NAME(ch)) + " Non mi arrendero' mai!";
                    do_tell(mob, tell.c_str(), CMD_TELL);
                } else {
                    do_tell(mob, who.c_str(), CMD_TELL);
                }
            }
        }

    return FALSE;

    break;

    case EVENT_TICK     :

            rp = real_roomp(mob->in_room);

            /* parley squarciato in corso: conta i tick; dopo il timeout la preda
             * attacca da sola. Niente logica normale di tick mentre e' aperto. */
            if(QuestParleyActive(t)) {
                QuestParleyBumpTick(t);
                if(QuestParleyTicks(t) >= QUEST_PARLEY_TIMEOUT) {
                    QuestParleyClear(t);
                    if(char_is_live(t) && t->in_room == mob->in_room) {
                        do_say(mob, "Il tuo silenzio mi innervosisce...", CMD_SAY);
                        hit(mob, t, 0);
                    }
                }
                return FALSE;
            }

            if(mob->specials.fighting) {

                if(!rp) {
                    return FALSE;
                }

                for(p = rp->people; p; p=p->next_in_room) {
                    if((p != mob) && IS_PC(p) && mob->specials.quest_ref != p && p->specials.fighting == mob && GetMaxLevel(p) < IMMORTALE) {
                        WAIT_STATE(p, PULSE_VIOLENCE*3);

                        act("\n\r$c0014$n si vede messo alle strette e se la da' a gambe!$c0007", FALSE, mob, 0, p, TO_VICT);

                        stop_fighting(mob);
                        {
                            /* REQUIEM 2026: la preda fugge ma resta nella sua
                             * zona (altrimenti uscirebbe dall'area e la caccia
                             * fallirebbe senza che il cacciatore si muova). */
                            const int oldroom = mob->in_room;
                            struct room_data* mr = real_roomp(oldroom);
                            /* resta anche nella sotto-area dell'incarico, se la
                             * preda e' ancora nella zona di quella */
                            int fkey = mr ? static_cast<int>(mr->zone) : -1;
                            {
                                const struct affected_type* const fa = QuestAffect(mob->specials.quest_ref);
                                if(mr && fa != nullptr && QuestDescValid(fa->modifier)
                                        && QuestDescZone(fa->modifier) == mr->zone) {
                                    fkey = QuestDescArea(fa->modifier);
                                }
                            }
                            std::unordered_set<long> flinked;  /* e in un pezzo di zona collegato */
                            QuestLinkedInZone(oldroom, QuestCanTreeTravel(mob->specials.quest_ref), flinked);
                            int fdest = mr ? QuestRandomRoomInZone(fkey, QuestCanTreeTravel(mob->specials.quest_ref), &flinked) : -1;
                            if(fdest < 0) {
                                fdest = oldroom;
                            }
                            char_from_room(mob);
                            char_to_room(mob, fdest);
                        }

                        if(p->master == t) {
                            do_shout(mob,"Inutile che mandi i tuoi scagnozzi, non mi troverai mai!",CMD_SHOUT);
                        }

                        return FALSE;

                    }
                }

                /* trigger parley (anche se laggato: vedi check_mobile_activity) */
                QuestHuntTryParley(mob);

            } else {

                if(!char_is_live(t) || !affected_by_spell(t, STATUS_QUEST)) {
                    if(rp && rp->people) {
                        act("\n\r$c0014$n$c0014 si confonde tra la folla e scompare per sempre...$c0007", FALSE, mob, 0, 0, TO_ROOM);
                    }
                    unlink_quest_refs(mob);
                    extract_char_deferred(mob);
                    return FALSE;
                }

                if(GET_POS(mob) == POSITION_STANDING) {
                    if(t->in_room == mob->in_room && CAN_SEE(mob, t)) {
                        const std::string tell = std::string(GET_NAME(t)) + " Dannazione come mi hai trovato? Non mi avrai cosi' facilmente!";
                        do_tell(mob, tell.c_str(), CMD_TELL);
                        hit(mob, t, 0);
                        return FALSE;
                    }
                }
            }
    break;
    }

    return FALSE;
}

/* ---- Salvataggio: percorsi condivisi tick / ingresso-stanza ----
 * Entrambi gli helper sono invocati sia dall'EVENT_TICK di MobSalvataggio
 * (rete di sicurezza) sia da QuestHuntOnEnterRoom (percorso istantaneo lato
 * player, unico chokepoint char_to_room). mob = disperso, t = PC. */

/* Consegna del disperso in salvo: richiede un receptionist nella stanza del
 * player e il disperso al seguito (o gia' nella sua stanza). Paga, estrae il
 * disperso e chiude la quest. Ritorna true se la consegna e' avvenuta.
 * L'estrazione riguarda il disperso (mai il player): e' sicura anche durante
 * il movimento del player, perche' stop_follower toglie il disperso da
 * t->followers prima che MoveGroup ne iteri la lista. */
static bool QuestRescueTryDeliver(struct char_data* mob, struct char_data* t) {
    struct affected_type* af;
    int premio[3] = { 0 }; /* 0.coin, 1.xp, 2.rune */
    int x;

    if(!mob || !char_is_live(t)) {
        return false;
    }
    if(!FindMobInRoomWithFunction(t->in_room, reinterpret_cast<genericspecial_func>(receptionist))) {
        return false;
    }
    /* Il rapito deve essere fisicamente nella stanza del giocatore: se e'
     * rimasto indietro (recall, fuga) la consegna non vale, anche se e'
     * ancora suo follower. */
    if(mob->in_room != t->in_room) {
        return false;
    }

    {
        const std::string tell = std::string(GET_NAME(t)) + " Grazie, senza di te non ce l'avrei fatta!";
        do_tell(mob, tell.c_str(), CMD_TELL);
    }

    if(mob->master) {
        stop_follower(mob);
    }
    if(IS_AFFECTED(mob, AFF_GROUP)) {
        REMOVE_BIT(mob->specials.affected_by, AFF_GROUP);
    }
    if(t->specials.bodyguarding) {
        free(t->specials.bodyguarding);
        t->specials.bodyguarding = nullptr;
    }

    unlink_quest_refs(mob);
    extract_char_deferred(mob);  /* la consegna puo' partire dal tick di mob stesso */

    for(af = t->affected; af; af = af->next) {
        if(af->type == STATUS_QUEST) {

            if(GetMaxLevel(t) >= IMMORTALE) {
                send_to_char("\n\r$c0014La Gilda dei Mercenari non ammette immortali!$c0007\n\r", t);
                QuestTryRecordChest(t);  /* premio oggetto a tempo record: consegnato anche agli immortali */
                QuestDustCarriedPapers(t);  /* immortale: niente paga, ma via contratto e mappa */
                QuestHintMarkGiven(t);
                QuestMarkCompleted(t);  /* immortale: quest conclusa, cooldown senza re-spawn */
                return true;
            }

            x = GetMaxLevel(t)/2;

            /* premio base = una CACCIA; il salvataggio ne paga il 75% */
            QuestComputeHuntPremio(t, af, premio);

            const int ticks = x - af->duration;
            mudlog(LOG_CHECK, "%s completes %s quest in %d ticks.", GET_NAME(t), HSHR(t), ticks);

            std::string msg = "\n\r$c0014Completi la tua missione in ";
            if(ticks < 2) {
                msg += "un ora";
            } else {
                msg += std::to_string(ticks);
                msg += " ore";
            }
            msg += ", la Gilda dei Mercenari valuta la tua prestazione in maniera ";
            if(af->duration >= x-2) {
                msg += "eccellente! 'Estremamente veloce ed efficiente, complimenti!'.";
            } else if(af->duration >= floor(x/2)) {
                msg += "sufficiente. 'Ti consigliamo di allenarti ulteriormente'.";
            } else {
                msg += "scarsa. 'Non ci siamo proprio, ti suggeriamo di chiedere dei consigli in futuro... magari ladri e mercanti sapranno indicarti'.";
            }
            msg += "\n\r";
            send_to_char(msg.c_str(), t);

            QuestPayScaledReward(t, premio, 75);
            act("$c0014$n ha reso onore alla Gilda dei Mercenari!$c0007", FALSE, t, 0, 0, TO_ROOM);

        // Quest Achievement
            if(IS_POLY(t))
            {
                t->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESCUE_COMPLETE] += 1;
                t->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_COMPLETE] += 1;
                if(!IS_SET(t->desc->original->specials.act,PLR_ACHIE))
                {
                    SET_BIT(t->desc->original->specials.act, PLR_ACHIE);
                }
            }
            else
            {
                t->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_RESCUE_COMPLETE] += 1;
                t->specials.achievements[OTHER_ACHIE][ACHIE_QUEST_COMPLETE] += 1;
                if(!IS_SET(t->specials.act,PLR_ACHIE))
                {
                    SET_BIT(t->specials.act, PLR_ACHIE);
                }
            }
            CheckAchie(t, ACHIE_QUEST_COMPLETE, OTHER_ACHIE);
            CheckAchie(t, ACHIE_QUEST_RESCUE_COMPLETE, OTHER_ACHIE);
            QuestTryRecordChest(t);  /* premio oggetto a tempo record */
            QuestHintMarkGiven(t);  /* quest conclusa: niente altri indizi nel cooldown */
            QuestMarkCompleted(t);  /* cooldown: non re-istanziare la preda */
            QuestDustCarriedPapers(t);  /* a fine quest: via contratto e pagine atlante */

            return true;
        }
    }

    return true;  /* disperso estratto: quest comunque conclusa */
}

/* Primo incontro col disperso: avvia il follow. Ritorna true se ha gestito
 * l'incontro (player invisibile, oppure follow avviato). */
static bool QuestRescueTryFollow(struct char_data* mob, struct char_data* t) {
    if(!mob || !char_is_live(t)) {
        return false;
    }
    if(t->in_room != mob->in_room || GET_POS(mob) != POSITION_STANDING) {
        return false;  /* non ancora pronti: ci pensera' il tick (sveglia/alza) */
    }
    if(!CAN_SEE(mob, t)) {
        do_say(mob, "Eh? Chi va la'?... Dev'essere stato il vento... o un entita' invisibile!", CMD_SAY);
        return true;
    }
    if(mob->master != t) {
        const std::string tell = std::string(GET_NAME(t)) +
            " Speravo mandassero qualcuno a cercarmi, portami alla locanda piu' vicina e da li sapro' cavarmela da sol" +
            SSLF(mob) + ".";
        do_tell(mob, tell.c_str(), CMD_TELL);

        send_to_char("\n\r$c0014Riporta il tuo obiettivo a casa, ma ricorda che non puo' seguirti attraverso i portali e negli stagni astrali!$c0007\n\r", t);

        if(mob->master) {
            stop_follower(mob);
        }

        add_follower(mob, t);

        return true;
    }
    return false;
}

MOBSPECIAL_FUNC(MobSalvataggio) {
    struct char_data* t;

    if(!mob) {
        return FALSE;
    }

    if(!char_is_live(mob->specials.quest_ref)) {
        unlink_quest_refs(mob);
        if(type == EVENT_TICK) {
            room_data* rp = real_roomp(mob->in_room);
            if(rp && rp->people) {
                act("\n\r$c0014$n$c0014 ha perso il senso della sua esistenza...$c0007", FALSE, mob, 0, 0, TO_ROOM);
            }
            extract_char_deferred(mob);
        }
        return FALSE;
    }

    t = mob->specials.quest_ref;

    switch(type) {

    case EVENT_DEATH    :

            if(char_is_live(t)) {
                send_to_char("\n\r$c0014Il tuo obiettivo ha fatto una brutta fine e finisci senza paga.$c0007\n\r", t);
                unlink_quest_refs(t);
                affect_from_char(t, STATUS_QUEST);
                CheckQuestFail(t);
            }
            else {
                unlink_quest_refs(mob);
            }

            return FALSE;

    break;

    case EVENT_COMMAND  :


        if(!*arg) {
            return FALSE;
        }

        if(cmd == CMD_KILL) {
            const std::string who = chop_argument(arg).first;

            if(!who.empty() && get_char_room_vis(mob, who.c_str()) == mob) {
                if(CAN_SEE(mob, ch)) {
                    const std::string tell = std::string(GET_NAME(ch)) + " Traditore!";
                    do_tell(mob, tell.c_str(), CMD_TELL);
                } else {
                    do_tell(mob, who.c_str(), CMD_TELL);
                }
            }
        }

    return FALSE;

    break;

    case EVENT_TICK     :

            if(!char_is_live(t) || !affected_by_spell(t, STATUS_QUEST)) {
                room_data* rp = real_roomp(mob->in_room);
                if(rp && rp->people) {
                    act("\n\r$c0014$n$c0014 si confonde tra la folla e scompare per sempre...$c0007", FALSE, mob, 0, 0, TO_ROOM);
                }
                unlink_quest_refs(mob);
                extract_char_deferred(mob);
                return FALSE;
            }

            if(!AWAKE(mob)) {
                if(!IS_AFFECTED(mob, AFF_SLEEP)) {
                    do_wake(mob, "", 0);
                    return FALSE;
                }
            }
            else if(GET_POS(mob) > POSITION_SLEEPING &&
                    GET_POS(mob) < POSITION_FIGHTING) {
                do_stand(mob, "", 0);
                return FALSE;
            }

            if(GET_POS(mob) == POSITION_STANDING) {
                if(t->in_room == mob->in_room) {
                    if(QuestRescueTryDeliver(mob, t)) {
                        return TRUE;
                    }
                    QuestRescueTryFollow(mob, t);
                }
            }

    break;
    }

    return FALSE;
}

/* procedure generiche per le zone quest */

ROOMSPECIAL_FUNC(MobKillInRoom) {
	if(type == EVENT_DEATH && ch->in_room == room->number) {
		const char* p;
		char killed[8];
		int iKilled, iTipo;
		char tipo[3];
		char premio[25];
		char sideprocedure[25];
		p=room->specparms;
		p=one_argument(p,killed);
		iKilled = atoi(killed);
		p=one_argument(p,tipo);
		iTipo = atoi(tipo);
		p=one_argument(p,premio);
		only_argument(p,sideprocedure);
		if(GET_MOB_VNUM(ch) == iKilled) {

			if(iTipo == 2) {
				char buf[80];
				snprintf(buf, sizeof(buf),"Complimenti hai vinto %s rune degli eroi.",premio);
				act(buf, FALSE, ch, 0, ch, TO_ROOM);
			}
			else {
				act("ATTENZIONE il tipo di premio implementato e' solo il 2 ovvero in rune.", FALSE, ch, 0, ch, TO_ROOM);
			}
		}
	}
	return FALSE;
}

MOBSPECIAL_FUNC(ItemGiven) {
	if(cmd == CMD_GIVE) {
		const char* p;
		char oggetto[8];
		int iOggetto, iTipo;
		char tipo[3];
		char premio[25];
		char sideprocedure[25];
		char obj_name[80];
		struct obj_data* obj;

		p=GET_SPEC_PARM(mob);
		p=one_argument(p,oggetto);
		iOggetto = atoi(oggetto);
		p=one_argument(p,tipo);
		iTipo = atoi(tipo);
		p=one_argument(p,premio);
		only_argument(p,sideprocedure);
		arg=one_argument(arg,obj_name);
		if((obj = get_obj_in_list_vis(ch, obj_name, ch->carrying))) {
			char mob_name[80];
			arg=one_argument(arg,mob_name);
			if(GET_OBJ_VNUM(obj) == iOggetto && (mob = get_char_room_vis(ch, mob_name))) {
				if(iTipo == 2) {
					char buf[80];
					snprintf(buf, sizeof(buf),"Complimenti hai vinto %s rune degli eroi.\n\r",premio);
					send_to_all(buf);
				}
				else {
					send_to_all("ATTENZIONE il tipo di premio implementato e' solo il 2 ovvero in rune.\n\r");
				}
			}
		}
	}
	return FALSE;
}

OBJSPECIAL_FUNC(ItemPut) {
	if(cmd == CMD_PUT) {
		const char* p;
		char oggetto[8];
		int iOggetto, iTipo;
		char tipo[3];
		char premio[25];
		char sideprocedure[25];
		char obj_name1[80];
		struct obj_data* obj1;

		p=obj_index[obj->item_number].specparms;
		p=one_argument(p,oggetto);
		iOggetto = atoi(oggetto);
		p=one_argument(p,tipo);
		iTipo = atoi(tipo);
		p=one_argument(p,premio);
		only_argument(p,sideprocedure);
		arg=one_argument(arg,obj_name1);
		if((obj1 = get_obj_in_list_vis(ch, obj_name1, ch->carrying)))
		{
			struct obj_data* obj2=nullptr;
			char obj_name2[80];

			arg=one_argument(arg,obj_name2);
			if(obj1 && (obj2 = get_obj_in_list_vis(ch, obj_name2, ch->carrying)))
			{
				if(GET_OBJ_VNUM(obj2) == iOggetto)
				{
					if(iTipo == 2)
					{
						char buf[80];
						snprintf(buf, sizeof(buf),"Complimenti hai vinto %s rune degli eroi.\n\r",premio);
						send_to_all(buf);
					}
					else
					{
						send_to_all("ATTENZIONE il tipo di premio implementato e' solo il 2 ovvero in rune.\n\r");
					}
				}
			}
		}
	}
	return FALSE;
}
/*******************************/
/* SALVO 2006 fine Quest fisse */
/*******************************/
} // namespace Alarmud
