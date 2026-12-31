/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*
***  AlarMUD
* $Id: skills.c,v 1.10 2002/03/23 16:55:46 Thunder Exp $
*/
/***************************  System  include ************************************/
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "spec_procs3.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "skills.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.off.hpp"
#include "act.wizard.hpp"
#include "character_item_loss.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "phase_boss.hpp"
#include "magic.hpp"
#include "multiclass.hpp"
#include "magic2.hpp"
#include "magicutils.hpp"
#include "opinion.hpp"
#include "regen.hpp"
#include "spec_procs.hpp"
#include "spell_parser.hpp"
#include "trap.hpp"
#include "procarea.hpp"
#include "utility.hpp"

namespace Alarmud {


struct hunting_data {
	char*        name;
	struct char_data** victim;
};


/*
**  Disarm:
*/

ACTION_FUNC(do_disarm) {
	char name[ MAX_INPUT_LENGTH ];
	int percent;
	struct char_data* victim;
	struct obj_data* w, *trap;

	if(!ch->skills) {
		return;
	}

	if(check_peaceful(ch,"Non in questo luogo di pace.\n\r")) {
		return;
	}

	if(!IS_PC(ch) && cmd) {
		return;
	}

	/*
	 *   get victim
	 */
	only_argument(arg, name);
	if(!(victim = get_char_room_vis(ch, name))) {
		if(ch->specials.fighting) {
			victim = ch->specials.fighting;
		}
		else {

			if(!ch->skills) {
				send_to_char("Non possiedi tale abilita'!\n\r",ch);
				return;
			}
			if(!ch->skills[SKILL_REMOVE_TRAP].learned) {
				send_to_char("Disarmare chi?\n\r", ch);
				return;
			}
			else {

				if(MOUNTED(ch)) {
					send_to_char("Certo... sicuramente... mentre sei a cavallo... -_-\n\r", ch);
					return;
				}

				if(!(trap = get_obj_in_list_vis(ch, name,
												real_roomp(ch->in_room)->contents))) {
					if(!(trap = get_obj_in_list_vis(ch, name, ch->carrying))) {
						send_to_char("Disarmare cosa?\n\r", ch);
						return;
					}
				}

				if(trap) {
					remove_trap(ch, trap);
					return;
				}
			}
		}
	}


	if(victim == ch) {
		send_to_char("Molto spiritoso...\n\r", ch);
		return;
	}
	/* PhaseBoss: disarm dell'arma ok; WAIT_STATE(victim) e' gia' no-op. */
	/* Ora si puo' iniziare un combattimento col disarm */
#ifndef ALAR
	if(victim != ch->specials.fighting) {
		send_to_char("Ma non ti stai battendo con loro!\n\r", ch);
		return;
	}
#endif
	if(ch->attackers > 3) {
		send_to_char("Non c'e' spazio per disarmare!\n\r", ch);
		return;
	}

    if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
    {
        if(!HasClass(ch, CLASS_WARRIOR | CLASS_PALADIN | CLASS_RANGER | CLASS_BARBARIAN | CLASS_MONK) && cmd == CMD_DISARM)
        {
            if(IS_POLY(ch) && IS_SET(ch->specials.act, ACT_WARRIOR | ACT_RANGER | ACT_BARBARIAN | ACT_PALADIN | ACT_MONK) && cmd == 0)
            {
                // do nothing
            }
            else
            {
                send_to_char("Non sei la persona adatta!\n\r", ch);
                return;
            }
        }

        if(!IsHumanoid(ch)) {
            send_to_char("Non hai la forma giusta!\n\r", ch);
            return;
        }
    }

	/* Blocco minimo (do_disarm non rifattorizzata): dopo classe/forma, prima del ritorno silenzioso non-PK. */
	if(!IS_IMMORTAL(ch) && victim_is_immortal_pc(victim)) {
		immortal_pc_fail_messages(ch, victim, ImmortalPcSkill::Disarm);
		GET_POS(ch) = POSITION_SITTING;
		WAIT_STATE(ch, PULSE_VIOLENCE * (CheckEquilibrium(ch) ? 2 : 3));
		return;
	}
	if(IS_PC(victim) && !IS_PKILLER(victim)) { // SALVO non si disarmano i non pk
		return;
	}
	if(combat_denied_notify(ch, victim, SKILL_DISARM)) {
		return;
	}

	/* Chi disarma si scopre, come quando colpisce in damage():
	 * altrimenti un mob nascosto/invisibile disarma senza che
	 * nessuno veda i messaggi (act con hide_invisible TRUE). */
	if(IS_AFFECTED(ch, AFF_INVISIBLE) || IS_AFFECTED2(ch, AFF2_ANIMAL_INVIS)) {
		appear(ch);
	}
	if(IS_AFFECTED(ch, AFF_HIDE)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_HIDE);
	}

	/*
	 *   make roll - modified by dex && level
	 */
	percent=number(1,101); /* 101% is a complete failure */

	percent -= dex_app[(int)GET_DEX(ch) ].reaction * 10;
	percent += dex_app[(int)GET_DEX(victim) ].reaction * 10;
	if(!ch->equipment[WIELD] && HasClass(ch, CLASS_MONK)) {
		percent -= 50;
	}

	percent += GetMaxLevel(victim);
	if(HasClass(victim, CLASS_MONK)) {
		percent += GetMaxLevel(victim);
	}

	if(HasClass(ch, CLASS_MONK)) {
		percent -= GetMaxLevel(ch);
	}
	else {
		percent -= GetMaxLevel(ch)>>1;
	}

	if(percent > ch->skills[SKILL_DISARM].learned) {
		/*
		 *   failure.
		 */
		act("$c0009Provi a disarmare $N$c0009, ma fallisci miseramente.",
			TRUE, ch, 0, victim, TO_CHAR);
		act("$c0009$n prova a disarmarti, ma fallisce miseramente.",
			TRUE, ch, 0, victim, TO_VICT);
		act("$n tenta una elegante mossa d'arti marziali, ma finisce rovinosamente a terra.",
			TRUE, ch, 0, 0, TO_ROOM);
		GET_POS(ch) = POSITION_SITTING;
		if((CanFightEachOther(ch,victim)) && (GET_POS(victim) > POSITION_SLEEPING) &&
				(!victim->specials.fighting)) {
			set_fighting(victim, ch);
		}
		LearnFromMistake(ch, SKILL_DISARM, 0, 95);
		/* Prima WAIT_STATE era un if/else macro: il ; era implicito. */
		if(CheckEquilibrium(ch)) {   //Acidus 2003 - skill better equilibrium
			WAIT_STATE(ch, PULSE_VIOLENCE*2); // disarm
		}
		else {
			WAIT_STATE(ch, PULSE_VIOLENCE*3); // disarm
		}
	}
	else {
		/*
		 *  success
		 */
		if(victim->equipment[WIELD]) {
			w = unequip_char(victim, WIELD);
			const bool keep_in_inventory =
				IS_PC(victim) && procarea_is_generated_room(victim->in_room);
			act("$n esegue una impressionante mossa d'arti marziali, disarmando il nemico.",
				TRUE, ch, 0, 0, TO_ROOM);
			act("$c0010Abilmente fai volare $p$c0010 dalla mano di $N.", TRUE, ch, w, victim,
				TO_CHAR);
			if(keep_in_inventory) {
				obj_to_char(w, victim);
				act("Ti disarmano e $p ti sfugge dalle mani, ma le rune del luogo non la lasciano "
					"cadere.",
					TRUE, ch, w, victim, TO_VICT);
			} else {
				character_item_loss_log(victim, w, kItemLossDisarm,
										"by " + item_loss_pc_name(ch));
				obj_to_room(w, victim->in_room);
				act("Ti disarmano e $p vola dalla tua presa.", TRUE, ch, w, victim, TO_VICT);
			}
			ActionAlignMod(ch,victim,cmd);

            if(HasClass(ch, CLASS_MONK) && IS_PC(ch))
            {
                if(IS_POLY(ch))
                {
                    ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_MONK_1] += 1;
                    if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                }
                else
                {
                    ch->specials.achievements[CLASS_ACHIE][ACHIE_MONK_1] += 1;
                    if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        SET_BIT(ch->specials.act, PLR_ACHIE);
                }

                CheckAchie(ch, ACHIE_MONK_1, CLASS_ACHIE);
            }
		}
		else if(phase_boss_resists_crowd_control(victim)) {
			act("Provi a disarmare $N, ma non ha armi in mano: la mossa scivola via inutilmente.",
				TRUE, ch, 0, victim, TO_CHAR);
			act("$n tenta di disarmare $N, ma senza un'arma da strappare la mossa e' vana.",
				TRUE, ch, 0, victim, TO_ROOM);
		}
		else {
			act("Nonostante $N non abbia nessuna arma, viene rallentato dalla tua mossa.",
				TRUE, ch, 0, victim, TO_CHAR);
			act("Con una mossa d'arti marziali $n disorienta l'avversario.",
				TRUE, ch, 0, 0, TO_ROOM);
		}
		if((CanFightEachOther(ch,victim)) && (GET_POS(victim) > POSITION_SLEEPING) &&
				(!victim->specials.fighting)) {
			set_fighting(victim, ch);
		}
		WAIT_STATE(victim, PULSE_VIOLENCE*2); // disarm
		WAIT_STATE(ch, PULSE_VIOLENCE*2); // disarm
	}
}
/* finger: nuova skill dei monaci: acceca l'avversario */

ACTION_FUNC(do_finger) {
	char name[ MAX_INPUT_LENGTH ];
	int percent;
	struct char_data* victim;
    struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(check_peaceful(ch,"Non in questo luogo di pace.\n\r")) {
		return;
	}

	if(!IS_PC(ch) && cmd) {
		return;
	}

	/*
	 *   get victim
	 */
	only_argument(arg, name);
	if(!(victim = get_char_room_vis(ch, name))) {
		if(ch->specials.fighting) {
			victim = ch->specials.fighting;
		}
		else {

			send_to_char("Accecare chi?\n\r", ch);
			return;
		}
	}

	if(MOUNTED(ch)) {
		send_to_char("Certo... sicuramente... mentre sei a cavallo... -_-\n\r", ch);
		return;
	}

	if(victim == ch) {
		send_to_char("Molto spiritoso...\n\r", ch);
		return;
	}
	/* Non si puo' iniziare un combattimento con finger ne fingerare
	 * qualcuno da diverso da quello contro cui si sta combattendo */
	if(victim != ch->specials.fighting) {
		send_to_char("Ma non ti stai battendo con loro!\n\r", ch);
		return;
	}
	if(ch->attackers > 3) {
		send_to_char("Non riesci ad avvicinarti abbastanza per accecare!\n\r", ch);
		return;
	}

	if(WIELDING(ch)) {
		send_to_char("Non stai combattendo a mani nude",ch);
		return;
	}

	/*
	 *   make roll - modified by dex && level
	 */
	/* Blocco minimo (do_finger): prima del tiro. */
	if(combat_denied_notify(ch, victim, SKILL_FINGER)) {
		return;
	}
	if(!IS_IMMORTAL(ch) && victim_is_immortal_pc(victim)) {
		immortal_pc_fail_messages(ch, victim, ImmortalPcSkill::Finger);
		GET_POS(ch) = POSITION_SITTING;
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return;
	}
	percent=number(1,101); /* 101% is a complete failure */

	percent -= dex_app[(int)GET_DEX(ch) ].reaction * 10;
	percent += dex_app[(int)GET_DEX(victim) ].reaction * 10;

	percent += GetMaxLevel(victim);
	if(HasClass(victim, CLASS_MONK)) {
		percent += GetMaxLevel(victim);
	}

	percent -= GetMaxLevel(ch);
	if(HasClass(ch,CLASS_MONK)) {
		percent -= GetMaxLevel(ch);
	}
	if(percent > ch->skills[SKILL_FINGER].learned) {
		/*
		 *   failure.
		 */
		act("$c0009Cerchi di accecare $N, ma $D ammacchi appena il naso.",
			TRUE, ch, 0, victim, TO_CHAR);
		act("$n cerca senza troppo successo di accecare $N.",
			TRUE, ch, 0, victim, TO_NOTVICT);
		act("$n cerca di accecarti.",
			TRUE, ch, 0, victim, TO_VICT);

		GET_POS(ch) = POSITION_SITTING;
		if((IS_NPC(victim)) && (GET_POS(victim) > POSITION_SLEEPING) &&
				(!victim->specials.fighting)) {
			set_fighting(victim, ch);
		}
		LearnFromMistake(ch, SKILL_FINGER, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*1); // finger
	}
	else {
		/*
		 *  success
		 */
		act("$c0010Le dita di $n saettano verso gli occhi di $N e l$B accecano.",
			TRUE, ch, 0, victim, TO_NOTVICT);
		act("Veloci come serpenti le tue dita raggiungono gli occhi"
			" di $N e l$B accecano.", TRUE, ch, 0, victim,
			TO_CHAR);
		act("$c0001AAAAARGH! $c0007$n ti ha accecato$B!!!",
			TRUE, ch, 0, victim, TO_VICT);
		ActionAlignMod(ch,victim,cmd);
		if((GET_POS(victim) > POSITION_SLEEPING) &&
				(!victim->specials.fighting)) {
			set_fighting(victim, ch);
		}
		WAIT_STATE(ch, PULSE_VIOLENCE*3); // finger
        //    SET_BIT(victim->specials.affected_by,AFF_BLIND);
        //    spell_blindness(2,ch,victim,0);         // tu accechi il tuo avversario ma poi viene castato blindness?
        af.type      = SPELL_BLINDNESS;
        af.location  = APPLY_HITROLL;
        af.modifier  = -4;  /* Make hitroll worse */
        af.duration  = GetMaxLevel(ch) / 15;
        af.bitvector = AFF_BLIND;
        affect_to_char(victim, &af);

        if(HasClass(ch, CLASS_MONK) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_MONK_3] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_MONK_3] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_MONK_3, CLASS_ACHIE);
        }
	}
}


/*
**   Track:
*/

int named_mobile_in_room(int room, struct hunting_data* c_data) {
	struct char_data*        scan;

	for(scan = real_roomp(room)->people; scan; scan = scan->next_in_room)
		if(isname(c_data->name, scan->player.name)) {
			*(c_data->victim) = scan;
			return 1;
		}
	return 0;
}

ACTION_FUNC(do_track) {
	char name[256], buf[256], found=FALSE;
	int dist, code;
	struct hunting_data        huntd;
	struct char_data* scan;

#if NOTRACK
	send_to_char("Mi dispiace, il 'tracking' e' disabilitato. Prova dopo il reboot.\n\r",ch);
	return;
#endif

	only_argument(arg, name);

	found = FALSE;
	for(scan = character_list; scan; scan = scan->next)
		if(isname(name, scan->player.name)) {
			found = TRUE;
		}


	if(!found) {
		send_to_char("Non sei in grado di trovare le tracce di nessuno.\n\r", ch);
		return;
	}

	if(!ch->skills) {
		dist = 10;
	}
	else {
		dist = ch->skills[SKILL_HUNT].learned;
	}


	if(IS_SET(ch->player.iClass, CLASS_RANGER)) {
		dist *= 3;
	}
	if(IS_SET(ch->player.iClass, CLASS_THIEF)) {
		dist *= 2;
	}

	switch(GET_RACE(ch)) {
	case RACE_ELVEN:
		dist *= 2;               /* even better */
		break;
	case RACE_DEVIL:
	case RACE_DEMON:
		dist = MAX_ROOMS;   /* as good as can be */
		break;
	default:
		break;
	}

	if(GetMaxLevel(ch) >= IMMORTAL) {
		dist = MAX_ROOMS;
	}


	if(affected_by_spell(ch, SPELL_MINOR_TRACK)) {
		dist = MAX(dist,GetMaxLevel(ch) * 50);
	}
	else if(affected_by_spell(ch, SPELL_MAJOR_TRACK)) {
		dist = MAX(dist,GetMaxLevel(ch) * 100);
	}

	if(dist == 0) {
		return;
	}

	ch->hunt_dist = dist;

	ch->specials.hunting = 0;
	huntd.name = name;
	huntd.victim = &ch->specials.hunting;

	if((GetMaxLevel(ch) < MIN_GLOB_TRACK_LEV) ||
			(!ch->skills) ||
			!ch->skills[SKILL_HUNT].learned) {
		code = find_path(ch->in_room, reinterpret_cast<find_func>(named_mobile_in_room), &huntd, -dist, 1);
	}
	else {
		code = find_path(ch->in_room, reinterpret_cast<find_func>(named_mobile_in_room), &huntd, -dist, 0);
	}

	WAIT_STATE(ch, PULSE_VIOLENCE*1);

	if(code == -1) {
		send_to_char("Non sei in grado di trovare le tracce di nessuno.\n\r", ch);
		return;
	}
	else {
		if(IS_LIGHT(ch->in_room)) {
			SET_BIT(ch->specials.act, (!IS_POLY(ch)) ? PLR_HUNTING : ACT_HUNTING); // SALVO fix track del poly
			if(code <6) {
				sprintf(buf, "Vedi una traccia della tua preda che va %s.\n\r",
						dirsTo[code]);
			}
			send_to_char(buf,ch);
		}
		else {
			ch->specials.hunting = 0;
			send_to_char("E' troppo scuro qui per seguire delle tracce...\n\r",ch);
			return;
		}
	}
}

int track(struct char_data* ch, struct char_data* vict) {

	char buf[256];
	int code;

	if((!ch || ch->nMagicNumber != CHAR_VALID_MAGIC) || (!vict || vict->nMagicNumber != CHAR_VALID_MAGIC)) { // SALVO migliorato il controllo
		return(-1);
	}

	if(GetMaxLevel(ch) < MIN_GLOB_TRACK_LEV ||
			affected_by_spell(ch, SPELL_MINOR_TRACK) ||
			affected_by_spell(ch, SPELL_MAJOR_TRACK)) {
		code = choose_exit_in_zone(ch->in_room, vict->in_room, ch->hunt_dist);
	}
	else {
		code = choose_exit_global(ch->in_room, vict->in_room, ch->hunt_dist);
	}
	if((!ch || ch->nMagicNumber != CHAR_VALID_MAGIC) || (!vict || vict->nMagicNumber != CHAR_VALID_MAGIC)) { // SALVO migliorato il controllo
		return(-1);
	}


	if(ch->in_room == vict->in_room) {
		send_to_char("$c0012Hai trovato la tua preda!\n\r",ch);
		return(FALSE);  /* false to stop the hunt */
	}
	if(code == -1) {
		send_to_char("$c0012Hai perso la traccia.\n\r",ch);
		return(FALSE);
	}
	else if(code <6) {  // SALVO migliorato controllo
		sprintf(buf, "$c0012Vedi una traccia della tua preda %s\n\r",
				dirsTo[code]);
		send_to_char(buf, ch);
		return(TRUE);
	}
	return false;
}

int dir_track(struct char_data* ch, struct char_data* vict) {

	char buf[256];
	int code;

	if((!ch || ch->nMagicNumber != CHAR_VALID_MAGIC) || (!vict || vict->nMagicNumber != CHAR_VALID_MAGIC)) { // SALVO migliorato il controllo
		return(-1);
	}


	if((GetMaxLevel(ch) >= MIN_GLOB_TRACK_LEV) ||
			(affected_by_spell(ch, SPELL_MINOR_TRACK)) ||
			(affected_by_spell(ch, SPELL_MAJOR_TRACK))) {
		code = choose_exit_global(ch->in_room, vict->in_room, ch->hunt_dist);
	}
	else {
		code = choose_exit_in_zone(ch->in_room, vict->in_room, ch->hunt_dist);
	}
	if((!ch || ch->nMagicNumber != CHAR_VALID_MAGIC) || (!vict || vict->nMagicNumber != CHAR_VALID_MAGIC)) { // SALVO migliorato il controllo
		return(-1);
	}

	if(code == -1) {
		if(ch->in_room == vict->in_room) {
			send_to_char("$c0012Hai trovato la tua preda!!!!\n\r",ch);
		}
		else {
			send_to_char("$c0012hai perso le tracce.\n\r",ch);
		}
		return(-1);  /* false to continue the hunt */
	}
	else {
		sprintf(buf, "$c0012Vedi una debole traccia %s\n\r", dirsTo[code]);
		send_to_char(buf, ch);
		return(code);
	}

}




/** Perform breadth first search on rooms from start (in_room) **/
/** until end (tgt_room) is reached. Then return the correct   **/
/** direction to take from start to reach end.                 **/

/* thoth@manatee.cis.ufl.edu
 * if dvar<0 then search THROUGH closed but not locked doors,
 * for mobiles that know how to open doors.
 */

#define IS_DIR    (real_roomp(q_head->room_nr)->dir_option[i])
#define GO_OK  (!IS_SET(IS_DIR->exit_info,EX_CLOSED)\
				&& (IS_DIR->to_room != NOWHERE))
#define GO_OK_SMARTER  (!IS_SET(IS_DIR->exit_info,EX_LOCKED)\
						&& (IS_DIR->to_room != NOWHERE))

void donothing(void* pDummy) {
	return;
}

int aRoom[ WORLD_SIZE ]; // E' definita esterna in modo da non sovraccaricare
// lo stack. Inoltre viene usata anche in utility.c

int find_path(int in_room, find_func predicate, const void* c_data,
			  int depth, int in_zone) {
	struct room_q* tmp_q, *q_head, *q_tail;
	int i, tmp_room, count=0, thru_doors;
	struct room_data* herep, *therep;
	struct room_data* startp;
	struct room_direction_data* exitp;

	/* If start = destination we are done */
	if((predicate)(in_room, c_data)) {
		return -1;
	}


	/* so you cannot track mobs in no_tracking rooms */
	if(in_room) {
		struct room_data* rp = real_roomp(in_room);
		if(rp && IS_SET(rp->room_flags, NO_TRACK)) {
			return(-1);
		}
	}


	if(depth < 0) {
		thru_doors = TRUE;
		depth = - depth;
	}
	else {
		thru_doors = FALSE;
	}

	startp = real_roomp(in_room);

	memset(aRoom, 0, sizeof(aRoom));
	aRoom[ in_room ] = -1;

	/* initialize queue */
	q_head = (struct room_q*) malloc(sizeof(struct room_q));
	q_tail = q_head;
	q_tail->room_nr = in_room;
	q_tail->next_q = 0;

	while(q_head) {
		herep = real_roomp(q_head->room_nr);
		/* for each room test all directions */
		if(herep->zone == startp->zone || !in_zone) {
			/* only look in this zone..
			 *  saves cpu time.  makes world
			 *  safer for players
			 */
			for(i = 0; i <= 5; i++) {
				exitp = herep->dir_option[i];
				if(exit_ok(exitp, &therep) && (thru_doors ? GO_OK_SMARTER : GO_OK)) {
					/* next room */
					tmp_room = herep->dir_option[i]->to_room;
					if(!((predicate)(tmp_room, c_data))) {
						/* shall we add room to queue ? */
						/* count determines total breadth and depth */
						if(!aRoom[ tmp_room ] && (count < depth)
								&& !IS_SET(RM_FLAGS(tmp_room),DEATH)) {
							count++;
							/* mark room as visted and put on queue */

							tmp_q = (struct room_q*) malloc(sizeof(struct room_q));
							tmp_q->room_nr = tmp_room;
							tmp_q->next_q = 0;
							q_tail->next_q = tmp_q;
							q_tail = tmp_q;

							/* ancestor for first layer is the direction */
							aRoom[ tmp_room ] = aRoom[ q_head->room_nr ] == -1 ?
												i + 1 : aRoom[ q_head->room_nr ];
						}
					}
					else {
						/* have reached our goal so free queue */
						tmp_room = q_head->room_nr;
						for(; q_head; q_head = tmp_q) {
							tmp_q = q_head->next_q;
							free(q_head);
						}
						/* return direction if first layer */
						if(aRoom[ tmp_room ] == -1
								|| aRoom[ tmp_room ] >= WORLD_SIZE) { // SALVO aggiungo controllo WORLD_SIZE
							return(i);
						}
						else {
							/* else return the ancestor */
							return(aRoom[ tmp_room ] - 1);
						}
					}
				}
			}
		}

		/* free queue head and point to next entry */
		tmp_q = q_head->next_q;
		free(q_head);
		q_head = tmp_q;
	}
	return(-1);
}

int choose_exit_global(int in_room, int tgt_room, int depth) {
	return find_path(in_room, is_target_room_p, reinterpret_cast<const void*>(tgt_room), depth, 0);
}

int choose_exit_in_zone(int in_room, int tgt_room, int depth) {
	return find_path(in_room, is_target_room_p, reinterpret_cast<const void*>(tgt_room), depth, 1);
}

void go_direction(struct char_data* ch, int dir) {
	if(ch->specials.fighting) {
		return;
	}

	if(!IS_SET(EXIT(ch,dir)->exit_info, EX_CLOSED)) {
		do_move(ch, "", dir+1);
		SetStatus("Returned from move in go_direction", NULL);
	}
	else if(IsHumanoid(ch) && !IS_SET(EXIT(ch,dir)->exit_info, EX_LOCKED) &&
			!IS_SET(EXIT(ch,dir)->exit_info,EX_SECRET)) {
		open_door(ch, dir);
	}
}


void slam_into_wall(struct char_data* ch, struct room_direction_data* exitp) {
	char doorname[128];
	char buf[256];

	if(exitp->keyword && *exitp->keyword) {
		if((strcmp(fname(exitp->keyword), "secret")==0) ||
				(IS_SET(exitp->exit_info, EX_SECRET))) {
			strcpy(doorname, "wall");
		}
		else {
			strcpy(doorname, fname(exitp->keyword));
		}
	}
	else {
		strcpy(doorname, "barrier");
	}
	sprintf(buf, "You slam against the %s with no effect\n\r", doorname);
	send_to_char(buf, ch);
	send_to_char("OUCH!  That REALLY Hurt!\n\r", ch);
	sprintf(buf, "$n crashes against the %s with no effect\n\r", doorname);
	act(buf, FALSE, ch, 0, 0, TO_ROOM);
	GET_HIT(ch) -= number(1, 10)*2;
	alter_hit(ch,0);
	if(GET_HIT(ch) < 0) {
		GET_HIT(ch) = 0;
		alter_hit(ch,0);
	}
	GET_POS(ch) = POSITION_STUNNED;
	return;
}

void ChangeAlignmentDoorBash(struct char_data* pChar, int nAmount) {
	if(pChar == nullptr || nAmount == 0) {
		return;
	}
	if(HasClass(pChar, CLASS_PALADIN) && GetMaxLevel(pChar) < IMMORTALE) {
		const int before = GET_ALIGNMENT(pChar);
		apply_alignment_delta(pChar, -nAmount);
		if(GET_ALIGNMENT(pChar) < before) {
			char buf[128];
			std::snprintf(buf, sizeof(buf), "Attent%c, stai tradendo la tua fede.\n\r",
						  GET_SEX(pChar) == SEX_FEMALE ? 'a' : 'o');
			send_to_char(buf, pChar);
		}
	}
}

/*
 * skill to allow fighters to break down doors
 */
ACTION_FUNC(do_doorbash) {
	int dir;
	int ok;
	struct room_direction_data* exitp;
	int was_in, roll;
	char buf[256], type[128], direction[128];

	if(!ch->skills ||
			!ch->skills[SKILL_DOORBASH].learned) { // SALVO il doorbash lo fa' chi ne ha la conoscenza
		send_to_char("Non possiedi la conoscenza necessaria.\n\r", ch);
		return;
	}

	if(GET_MOVE(ch) < 10) {
		send_to_char("You're too tired to do that\n\r", ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Yeah... right... while mounted\n\r", ch);
		return;
	}

	/*
	 * make sure that the argument is a direction, or a keyword.
	 */

	for(; *arg == ' '; arg++);

	argument_interpreter(arg, type, direction);

	if((dir = find_door(ch, type, direction)) >= 0) {
		ok = TRUE;
	}
	else {
		act("$n looks around, bewildered.", FALSE, ch, 0, 0, TO_ROOM);
		return;
	}

	if(!ok) {
		send_to_char("Hmm, you shouldn't have gotten this far\n\r", ch);
		return;
	}

	exitp = EXIT(ch, dir);
	if(!exitp) {
		send_to_char("you shouldn't have gotten here.\n\r", ch);
		return;
	}

	if(dir == UP) {
#if 1
		/* disabledfor now */
		send_to_char("Are you crazy, you can't door bash UPWARDS!\n\r",ch);
		return;
#else
		if(real_roomp(exitp->to_room)->sector_type == SECT_AIR &&
				!IS_AFFECTED(ch, AFF_FLYING)) {
			send_to_char("You have no way of getting there!\n\r", ch);
			return;
		}
#endif
	}

	sprintf(buf, "$n carica %s", dirsTo[dir]);
	act(buf, FALSE, ch, 0, 0, TO_ROOM);
	sprintf(buf, "Carichi %s\n\r", dirsTo[dir]);
	send_to_char(buf, ch);

	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		was_in = ch->in_room;
		char_from_room(ch);
		char_to_room(ch, exitp->to_room);
		do_look(ch, "", 15);

		DisplayMove(ch, dir, was_in, 1);
		if(!check_falling(ch)) {
			if(IS_SET(RM_FLAGS(ch->in_room), DEATH) &&
					!IS_IMMORTAL(ch)) {
				NailThisSucker(ch);
				return;
			}
			else {
				WAIT_STATE(ch, PULSE_VIOLENCE*3);
				GET_MOVE(ch) -= 10;
				alter_move(ch,0);
				/*** SALVO controllare se qui manca il return ***/
			}
		}
		else {
			return;
		}
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		GET_MOVE(ch) -= 10;
		alter_move(ch,0);
		return;
	}

	GET_MOVE(ch) -= 10;
	alter_move(ch,0);

	/* Provvisorio. Convertire le stanze e togliere EX_PICKPROOF */
	if(IS_SET(exitp->exit_info, EX_LOCKED) &&
			(IS_SET(exitp->exit_info, EX_PICKPROOF) ||
			 IS_SET(exitp->exit_info, EX_NOTBASH))) {
		slam_into_wall(ch, exitp);
		return;
	}

	/*
	 * now we've checked for failures, time to check for success;
	 */
	if(ch->skills) {
		if(ch->skills[SKILL_DOORBASH].learned) {
			roll = number(1, 100);
			if(roll > ch->skills[SKILL_DOORBASH].learned) {
				slam_into_wall(ch, exitp);
				ChangeAlignmentDoorBash(ch, 5);
				LearnFromMistake(ch, SKILL_DOORBASH, 0, 95);
			}
			else {
				/*
				 * unlock and open the door
				 */
				sprintf(buf, "$n slams into the %s, and it bursts open!",
						fname(exitp->keyword));
				act(buf, FALSE, ch, 0, 0, TO_ROOM);
				sprintf(buf, "You slam into the %s, and it bursts open!\n\r",
						fname(exitp->keyword));
				send_to_char(buf, ch);
				raw_unlock_door(ch, exitp, dir);
				raw_open_door(ch, dir);
				GET_HIT(ch) -= number(1,5);
				alter_hit(ch,0);
				ChangeAlignmentDoorBash(ch, 10);
				/*
				 * Now a dex check to keep from flying into the next room
				 */
				roll = number(1, 20);
				if(roll > GET_DEX(ch)) {
					was_in = ch->in_room;

					char_from_room(ch);
					char_to_room(ch, exitp->to_room);
					do_look(ch, "", 15);
					DisplayMove(ch, dir, was_in, 1);
					if(!check_falling(ch)) {
						if(IS_SET(RM_FLAGS(ch->in_room), DEATH) &&
								!IS_IMMORTAL(ch)) {
							NailThisSucker(ch);
							return;
						}
					}
					else {
						return;
					}
					WAIT_STATE(ch, PULSE_VIOLENCE*3);
					GET_MOVE(ch) -= 10;
					alter_move(ch,0);
					return;
				}
				else {
					WAIT_STATE(ch, PULSE_VIOLENCE*1);
					GET_MOVE(ch) -= 5;
					alter_move(ch,0);
					return;
				}
			}
		}
		else {
			send_to_char("You just don't know the nuances of door-bashing.\n\r", ch); // Gaia 2001
			slam_into_wall(ch, exitp); // Gaia 2001
			return;
		}
	}
	else {
		send_to_char("You're just a goofy mob.\n\r", ch);
		return;
	}
}

/*
 * skill to allow anyone to move through rivers and underwater
*/

ACTION_FUNC(do_swim) {

	struct affected_type af;
	byte percent;


	send_to_char("Ok, provi a nuotare.\n\r", ch);

	if(IS_AFFECTED(ch, AFF_WATERBREATH)) {
		/* kinda pointless if they don't need to...*/
		return;
	}

	if(affected_by_spell(ch, SKILL_SWIM)) {
		send_to_char("Stai gia' nuotando...\n\r", ch);
		return;
	}

	percent=number(1,101); /* 101% is a complete failure */

	if(!ch->skills) {
		return;
	}

	if(percent > ch->skills[SKILL_SWIM].learned) {
		send_to_char("Hai troppa paura dell'$c0012acqua$c0007!\n\r",ch);
		if(ch->skills[SKILL_SWIM].learned < 95 &&
				ch->skills[SKILL_SWIM].learned > 0) {
			if(number(1,101) > ch->skills[SKILL_SWIM].learned) {
				send_to_char("Ti senti piu' in sintonia con l'$c0012acqua$c0007!\n\r", ch);
				ch->skills[SKILL_SWIM].learned++;
			}
		}
		return;
	}

	af.type = SKILL_SWIM;
	af.duration = (ch->skills[SKILL_SWIM].learned/10)+1;
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = AFF_WATERBREATH;
	affect_to_char(ch, &af);

	af.type = SKILL_SWIM;
	af.duration = 13;
	af.modifier = -10;
	af.location = APPLY_MOVE;
	af.bitvector = 0;
	affect_to_char(ch, &af);

}
/*
 * skill to allow monks to lower AC
*/

ACTION_FUNC(do_mantra) {

	struct affected_type af;
	int sulcorpo=0,i=0;
	struct obj_data* ob;
	/* Attenzione, questo test e' ripetuto anche in spell_parser */
	for(i=0; i<=MAX_WEAR_POS; i++) {
		ob=(struct obj_data*)WEARING(ch,i);

		if(ob && (isname("tunica",ob->name) || isname("robe",ob->name))) {
			sulcorpo=1;
			break;
		}

	}

	if(!sulcorpo) {
		send_to_char("Devi indossare vesti piu' adatte alla meditazione.",ch);
		return;
	}
	if(!affected_by_spell(ch,SKILL_MANTRA)) {
		if(!HasClass(ch,CLASS_MONK)) {

			act("La tua mente e il tuo corpo $c0015v$c0007i$c0008b$c0007r$c0015a$c0007n$c0008o$c0007 all'unisono... piu' o meno.",
				FALSE,ch,0,0,TO_CHAR);
			act("$n chiude gli occhi e biascica un $c0013mantra$c0007 accovacciat$b in $c0003terra$c0007.",
				TRUE,ch,0,0,TO_ROOM);
		}
		else {

			act("La tua mente e il tuo corpo $c0015v$c0007i$c0008b$c0007r$c0015a$c0007n$c0008o$c0007 all'unisono.",
				FALSE,ch,0,0,TO_CHAR);
			act("$n chiude gli occhi e recita un $c0013mantra$c0007 accovacciat$b in $c0003terra$c0007.",
				TRUE,ch,0,0,TO_ROOM);
		}
		sulcorpo=GET_LEVEL(ch,MONK_LEVEL_IND);
		af.type = SKILL_MANTRA;
		af.duration =sulcorpo;
		af.modifier = -MAX(90,2*sulcorpo);
		af.location = APPLY_AC;
		af.bitvector = 0;
		affect_to_char(ch, &af);

		af.type = SPELL_NO_MESSAGE;
		af.duration = 2;
		af.modifier = MAX(90,2*sulcorpo);
		af.location = APPLY_AC;
		af.bitvector = 0;
		affect_to_char(ch, &af);
		/* L'effetto della spell inizia solo dopo 2 tick */
		GET_POS(ch)=POSITION_RESTING;
	}

}

/*
* skill to allow monks to regen hp
* */

ACTION_FUNC(do_daimoku) {

	int sulcorpo;
	int dummy;
	struct affected_type af;

	WEARING_N(ch,dummy,sulcorpo);

	if(sulcorpo || !HasClass(ch,CLASS_MONK)) {
		send_to_char("Cerchi di visualizzare la struttura del tuo corpo"
					 ", ma qualcosa te l'impedisce.",ch);
		return;
	}
	act("$n sembra trasfigurare nello sforzo di concentrarsi...", TRUE, ch, 0, 0, TO_ROOM);
	act("Poi, mentre le sue ferite inziano a rimarginarsi, cade a terra stremat$b.", TRUE, ch, 0, 0, TO_ROOM);
	act("Riesci a visualizzare l'intima struttura del tuo corpo.", FALSE, ch, 0, 0, TO_CHAR);
	act("Riannodi i nervi e ricongiungi le fibre... poi sprofondi nel nirvana.", FALSE, ch, 0, 0, TO_CHAR);
	dummy = number(0, 2);
	GET_POS(ch) = POSITION_INCAP;
	GET_HIT(ch) = -1;
	alter_hit(ch, 0);

	af.type      = SPELL_NO_MESSAGE;
	af.duration  = dummy;
	af.modifier  = MAX(100, GET_MAX_HIT(ch));
	af.location  = APPLY_HIT_REGEN;
	af.bitvector = 0;
	affect_to_char(ch, &af);

    if(!IS_DIO(ch))
    {
        af.type      = SKILL_DAIMOKU;
        af.duration  = dummy;
        af.modifier  = 0;
        af.location  = APPLY_NONE;
        af.bitvector = AFF_PARALYSIS;
        affect_join(ch, &af, FALSE, FALSE);
    }

}


int SpyCheck(struct char_data* ch) {
	if(!ch->skills) {
		return FALSE;
	}

	if(number(1, 101) > ch->skills[ SKILL_SPY ].learned &&
			!IS_SET(ch->skills[ SKILL_SPY ].special, SKILL_SPECIALIZED)) {
		return FALSE;
	}

	return TRUE;

}

ACTION_FUNC(do_spy) {

	struct affected_type af;
	byte percent;

	send_to_char("Cerchi di usare le tue doti di cacciatore per guardare "
				 "avanti.\n\r", ch);

	if(IS_AFFECTED(ch, AFF_SCRYING))
		/* kinda pointless if they don't need to...*/
	{
		return;
	}

	if(affected_by_spell(ch, SKILL_SPY)) {
		send_to_char("Ti stai gia' comportando da cacciatore.\n\r", ch);
		return;
	}

	percent = number(1, 101);   /* 101% is a complete failure */

	if(!ch->skills) {
		return;
	}

	if(percent > ch->skills[ SKILL_SPY ].learned &&
			!IS_SET(ch->skills[ SKILL_SPY ].special, SKILL_SPECIALIZED)) {
		if(ch->skills[ SKILL_SPY ].learned < 95 &&
				ch->skills[SKILL_SPY].learned > 0) {
			if(number(1, 101) > ch->skills[ SKILL_SPY ].learned) {
				ch->skills[SKILL_SPY].learned++;
			}
		}
		af.type = SKILL_SPY;
		af.duration = (ch->skills[ SKILL_SPY ].learned / 10) + 1;
		af.modifier = 0;
		af.location = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(ch, &af);
	}
	else {
		af.type = SKILL_SPY;
		af.duration = (ch->skills[ SKILL_SPY ].learned / 10) + 1;
		af.modifier = 0;
		af.location = APPLY_NONE;
		af.bitvector = AFF_SCRYING;
		affect_to_char(ch, &af);
	}
}

int remove_trap(struct char_data* ch, struct obj_data* trap) {
	int num;
	struct obj_data* t;
	/* to disarm traps inside item */
	if(ITEM_TYPE(trap)  == ITEM_CONTAINER) {
		for(t=trap->contains; t; t=t->next_content) {
			if(ITEM_TYPE(t) == ITEM_TRAP && GET_TRAP_CHARGES(t) >0) {
				return(remove_trap(ch,t));
			}
		} /* end for */
	}                                 /* not container, trap on floor */
	if(ITEM_TYPE(trap) != ITEM_TRAP) {  // SALVO tolto else perche' il disarm veniva effettuato su qualunque container
		send_to_char("That's no trap!\n\r", ch);
		return(FALSE);
	}

	if(GET_TRAP_CHARGES(trap) <= 0) {
		send_to_char("That trap is already sprung!\n\r", ch);
		return(FALSE);
	}
	num = number(1,101);
	if(num < ch->skills[SKILL_REMOVE_TRAP].learned) {
		send_to_char("<Click>\n\r", ch);
		act("$n disarms $p", FALSE, ch, trap, 0, TO_ROOM);
		GET_TRAP_CHARGES(trap) = 0;
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return(TRUE);
	}
	else {
		send_to_char("<Click>\n\r(uh oh)\n\r", ch);
		act("$n attempts to disarm $p", FALSE, ch, trap, 0, TO_ROOM);
		TriggerTrap(ch, trap);

		return(TRUE);
	}
}

ACTION_FUNC(do_feign_death) {
	struct room_data* rp;
	struct char_data* t;

	if(!ch->skills) {
		return;
	}

	if(!ch->specials.fighting) {
		send_to_char("Ma se non stai combattendo...\n\r", ch);
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch, CLASS_MONK) && !IS_PRINCE(ch)) {
			send_to_char("Cosa ti pensi di essere, un monaco?!?\n\r", ch);
			return;
		}

	if(MOUNTED(ch)) {
		send_to_char("Si... perfetto... ma se sei a cavallo!\n\r", ch);
		return;
	}

	rp = real_roomp(ch->in_room);
	if(!rp) {
		return;
	}

	act("Provi a fingerti mort$b!", FALSE, ch, 0, 0, TO_CHAR);

	death_cry(ch);
	act("$n e' mort$b! R.I.P.", FALSE, ch, 0, 0, TO_ROOM);

	if(number(1,101) < ch->skills[SKILL_FEIGN_DEATH].learned) {
		stop_fighting(ch);
		for(t = rp->people; t; t=t->next_in_room) {
			if(t->specials.fighting == ch) {
				stop_fighting(t);
				if(number(1,101) < ch->skills[SKILL_FEIGN_DEATH].learned/2) {
					SET_BIT(ch->specials.affected_by, AFF_HIDE);
				}
				GET_POS(ch) = POSITION_SLEEPING;
			}
		}
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}
	else {
		GET_POS(ch) = POSITION_SLEEPING;
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		if(ch->skills[SKILL_FEIGN_DEATH].learned < 95 &&
				ch->skills[SKILL_FEIGN_DEATH].learned > 0) {
			if(number(1,101) > ch->skills[SKILL_FEIGN_DEATH].learned) {
				ch->skills[SKILL_FEIGN_DEATH].learned++;
			}
		}
	}
}


ACTION_FUNC(do_first_aid) {
	struct affected_type af;
	int exp_level = 0;

	if(!ch->skills) {
		return;
	}

	if(!affected_by_spell(ch, SKILL_FIRST_AID)) {
		send_to_char("Cerchi di medicare alla meglio le tue ferite.\n\r", ch);
	}
	else {
		send_to_char("Devi aspettare ancora un po' prima di poter medicare "
					 "ancora le tue ferite.\n\r", ch);
		return;
	}

	if(IS_PC(ch)) {
		if(HasClass(ch, CLASS_BARBARIAN)) {
			exp_level =(int)(GET_LEVEL(ch, BARBARIAN_LEVEL_IND) / 1.5);
		}
		else if(HasClass(ch, CLASS_MONK)) {
			exp_level = GET_LEVEL(ch, MONK_LEVEL_IND) /2;
		}
		else if(HasClass(ch, CLASS_WARRIOR)) {
			exp_level = GET_LEVEL(ch, WARRIOR_LEVEL_IND)/ 4;
		}
		else if(HasClass(ch, CLASS_RANGER)) {
			exp_level = GET_LEVEL(ch, RANGER_LEVEL_IND);
		}
		else if(HasClass(ch, CLASS_PALADIN)) {
			exp_level = GET_LEVEL(ch, PALADIN_LEVEL_IND) / 2;    /* Bug fix GAia 2001 */
		}
	}

	if(number(1, 101) < ch->skills[SKILL_FIRST_AID].learned) {
		GET_HIT(ch) += number(1, 4) + (exp_level*2);
		if(GET_HIT(ch) > GET_MAX_HIT(ch)) {
			GET_HIT(ch) = GET_MAX_HIT(ch);
		}

		af.duration = 6;  /* Aumentata la frequenza Gaia 2001 */

        if(HasClass(ch, CLASS_BARBARIAN) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_BARBARIAN_3] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_BARBARIAN_3] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_BARBARIAN_3, CLASS_ACHIE);
        }
	}
	else {
		af.duration = 3;
		for(exp_level=0; exp_level<5; exp_level++) {

			if(ch->skills[SKILL_FIRST_AID].learned < 95 &&
					ch->skills[SKILL_FIRST_AID].learned > 0) {
				if(number(1, 101) > ch->skills[ SKILL_FIRST_AID ].learned) {
					ch->skills[ SKILL_FIRST_AID ].learned++;
				}
			}
		}

	}

	af.type = SKILL_FIRST_AID;
	af.modifier = 0;
	af.location = APPLY_SKIP;
	af.bitvector = 0;
	affect_to_char(ch, &af);
	return;
}


ACTION_FUNC(do_disguise) {
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	send_to_char("You attempt to disguise yourself\n\r", ch);

	if(affected_by_spell(ch, SKILL_DISGUISE)) {
		send_to_char("You can only do this once per day\n\r", ch);
		return;
	}

	if(number(1,101) < ch->skills[SKILL_DISGUISE].learned) {
		struct char_data* k;

		for(k=character_list; k; k=k->next) {
			if(k->specials.hunting == ch) {
				k->specials.hunting = 0;
			}
			if(number(1,101) < ch->skills[SKILL_DISGUISE].learned) {
				if(Hates(k, ch)) {
					ZeroHatred(k, ch);
				}
				if(Fears(k, ch)) {
					ZeroFeared(k, ch);
				}
			}
		}
	}
	else {
		if(ch->skills[SKILL_DISGUISE].learned < 95 &&
				ch->skills[SKILL_DISGUISE].learned > 0) {
			if(number(1,101) > ch->skills[SKILL_DISGUISE].learned) {
				ch->skills[SKILL_DISGUISE].learned++;
			}
		}
	}

	af.type = SKILL_DISGUISE;
	af.duration = 24;
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = 0;
	affect_to_char(ch, &af);
	return;
}

/* Skill for climbing walls and the like -DM */
ACTION_FUNC(do_climb) {
	int dir;
	struct room_direction_data* exitp;
	int was_in, roll;

	char buf[256], direction[128];

	if(GET_MOVE(ch) < 10) {
		send_to_char("You're too tired to do that\n\r", ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Yeah... right... while mounted\n\r", ch);
		return;
	}

	/*
	 * make sure that the argument is a direction, or a keyword.
	 */

	for(; *arg == ' '; arg++);

	only_argument(arg,direction);

	if((dir = search_block(direction, dirs, FALSE)) < 0) {
		send_to_char("You can't climb that way.\n\r", ch);
		return;
	}


	exitp = EXIT(ch, dir);
	if(!exitp) {
		send_to_char("You can't climb that way.\n\r", ch);
		return;
	}

	if(!IS_SET(exitp->exit_info, EX_CLIMB)) {
		send_to_char("You can't climb that way.\n\r", ch);
		return;
	}

	if(dir == UP) {
		if(real_roomp(exitp->to_room)->sector_type == SECT_AIR &&
				!IS_AFFECTED(ch, AFF_FLYING)) {
			send_to_char("You have no way of getting there!\n\r", ch);
			return;
		}
	}

	if(IS_SET(exitp->exit_info, EX_ISDOOR) &&
			IS_SET(exitp->exit_info, EX_CLOSED)) {
		send_to_char("You can't climb that way.\n\r", ch);
		return;
	}

	sprintf(buf, "$n attempts to climb %swards", dirs[dir]);
	act(buf, FALSE, ch, 0, 0, TO_ROOM);
	sprintf(buf, "You attempt to climb %swards\n\r", dirs[dir]);
	send_to_char(buf, ch);

	GET_MOVE(ch) -= 10;
	alter_move(ch,0);

	/*
	 * now we've checked for failures, time to check for success;
	 */
	if(ch->skills) {
		if(ch->skills[SKILL_CLIMB].learned) {
			roll = number(1, 100);
			if(roll > ch->skills[SKILL_CLIMB].learned) {
				slip_in_climb(ch, dir, exitp->to_room);
				LearnFromMistake(ch, SKILL_CLIMB, 0, 95);
			}
			else {
				was_in = ch->in_room;

				char_from_room(ch);
				char_to_room(ch, exitp->to_room);
				do_look(ch, "", 15);
				DisplayMove(ch, dir, was_in, 1);
				if(!check_falling(ch)) {
					if(IS_SET(RM_FLAGS(ch->in_room), DEATH) &&
							GetMaxLevel(ch) < IMMORTALE) {
						NailThisSucker(ch);
						return;
					}

				}
				WAIT_STATE(ch, PULSE_VIOLENCE*3); // climb
				GET_MOVE(ch) -= 10;
				alter_move(ch,0);
				return;
			}
		}
		else {
			send_to_char("You just don't know the nuances of climbing.\n\r", ch);
			slip_in_climb(ch, dir, exitp->to_room);
			return;
		}
	}
	else {
		send_to_char("You're just a goofy mob.\n\r", ch);
		return;
	}
}

void slip_in_climb(struct char_data* ch, int dir, int room) {
	int i;

	i = number(1, 6);

	if(dir != DOWN) {
		act("$n falls down and goes splut.", FALSE, ch, 0, 0, TO_ROOM);
		send_to_char("You fall.\n\r", ch);
	}
	else {
		act("$n loses $s grip and falls further down.", FALSE, ch, 0, 0, TO_ROOM);
		send_to_char("You slip and start to fall.\n\r", ch);
		i += number(1, 6);
		char_from_room(ch);
		char_to_room(ch, room);
		do_look(ch, "", 15);
	}

	GET_POS(ch) = POSITION_SITTING;
	/* Caduta: danno Contundente, filtrato da resistenze/immunita'. Non uccide mai. */
	i = PreProcDam(ch, TYPE_BLUDGEON, i, -1);
	if(i <= 0) {
		return;
	}
	if(i >= GET_HIT(ch)) {
		GET_HIT(ch) = 1;
	}
	else {
		GET_HIT(ch) -= i;
	}
	alter_hit(ch,0);
}


ACTION_FUNC(do_tan) {
	struct obj_data* j=0;
	struct obj_data* hide;
	char itemname[80],itemtype[80],article[80],hidetype[80],hidekeys[80],buf[MAX_STRING_LENGTH];
	int percent=0;
	int i =0 ;

	int acapply=0;
	int acbonus=0;
	int char_bonus=0;
	int total_bonus=0;
	int lev=0;
	int r_num=0;
	int special=0;
	int apply = 0;
	int app_val = 0;

	if(IS_NPC(ch)) {
		return;
	}

	if(!ch->skills) {
		return;
	}
	if(MOUNTED(ch)) {
		send_to_char("Non puoi conciare da cavallo!\n\r",ch);
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF)) {
		if(!HasClass(ch,CLASS_BARBARIAN|CLASS_WARRIOR|CLASS_RANGER|CLASS_DRUID)) {
			send_to_char("Pensi di essere un conciatore?\n\r",ch);
			return;
		}
	}

	arg = one_argument(arg,itemname);
	arg = one_argument(arg,itemtype);

	if(!*itemname) {
		send_to_char("Scuoiare cosa??\n\r",ch);
		return;
	}

	if(!*itemtype) {
		send_to_char("Si certo, ma cosa vuoi creare di preciso?\n\r",ch);
		return;
	}

	if(!(j = get_obj_in_list_vis(ch, itemname,
								 real_roomp(ch->in_room)->contents))) {
		send_to_char("Dov'e' andata la carcassa\n\r",ch);
		return;
	}
	else {
		/* affect[0] == race of corpse, affect[1] == level of corpse */
		if(j->affected[0].modifier !=0 && j->affected[1].modifier !=0) {
			percent = number(1,101); /* 101% is a complete failure */

			if(ch->skills && ch->skills[ SKILL_TAN ].learned &&
					GET_POS(ch) > POSITION_SLEEPING) {
				if(percent > ch->skills[SKILL_TAN].learned) {
					/* FAILURE! */
					j->affected[1].modifier=0; /* make corpse unusable for another tan */

					sprintf(buf,
							"Tenti di scuoiare %s ma non fai altro che distruggerne la pelle.\n\r",
							j->short_description);
					send_to_char(buf,ch);

					sprintf(buf, "%s tenta di scuoiare %s ma non fa altro che distruggerne la pelle.",
							GET_NAME(ch),j->short_description);
					act(buf,TRUE, ch, 0, 0, TO_ROOM);
					LearnFromMistake(ch, SKILL_TAN, 0, 95);
					WAIT_STATE(ch, PULSE_VIOLENCE * 3);
					return;
				}


				/* item not a corpse if v3 = 0 */
				if(!j->obj_flags.value[ 3 ]) {
					send_to_char("Non e' esattamente un corpo.\n\r",ch);
					return;
				}

				lev = j->affected[1].modifier/10 ;
				if(j->affected[1].modifier > 50) {
					lev ++ ;
				}
				char_bonus = GetMaxLevel(ch)/10  ;

				if(HasClass(ch,CLASS_WARRIOR)) {
					char_bonus ++ ;
				}
				if(HasClass(ch,CLASS_BARBARIAN)) {
					char_bonus +=2 ;
				}
				if(HasClass(ch,CLASS_RANGER)) {
					char_bonus +=5;
				}
				if(HasClass(ch,CLASS_DRUID)) {
					char_bonus +=4;
				}
				if(GET_DEX(ch) > 18) {
					char_bonus ++;
				}
				if(GET_DEX(ch) > 19) {
					char_bonus ++;
				}
				if(GET_RACE(ch) == RACE_TROLL) {
					char_bonus -= 2;
				}
				else if(GET_RACE(ch) == RACE_GOLD_ELF) {
					char_bonus += 2;
				}
				else if(GET_RACE(ch) == RACE_DARK_ELF) {
					char_bonus ++;
				}
				else if(GET_RACE(ch) == RACE_WILD_ELF) {
					char_bonus ++;
				}
				else if(GET_RACE(ch) == RACE_SEA_ELF) {
					char_bonus ++;
				}
				else if(GET_RACE(ch) == RACE_DWARF) {
					char_bonus += 3;
				}

				char_bonus -= HowManyClasses(ch);


				switch(j->affected[0].modifier) {
				/* We could use a array using the race as a pointer */
				/* but this way makes it more visable and easier to handle */
				/* however it is ugly. */
				/* Uso questo per definire le caratteristiche di base dell'
				   oggetto */

				case RACE_HALFBREED :
					sprintf(hidetype," in pelle d'halfbreed");
                    sprintf(hidekeys," pelle halfbreed");
					acapply=-1;
					break;
				case RACE_HUMAN     :
					sprintf(hidetype," di pelle umana");
                    sprintf(hidekeys," pelle umana");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_ELVEN     :
					sprintf(hidetype," di pelle elfica");
                    sprintf(hidekeys," pelle elfica elfo");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_DWARF     :
					sprintf(hidetype," di pelle nanica");
                    sprintf(hidekeys," pelle nanica nano");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_HALFLING  :
					sprintf(hidetype," in pelle d'halfling");
                    sprintf(hidekeys," pelle halfling");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_GNOME     :
					sprintf(hidetype," di pelle gnomica");
                    sprintf(hidekeys," pelle halfbreed");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_REPTILE  :
					sprintf(hidetype," in pelle di rettile");
                    sprintf(hidekeys," pelle rettile");
					acapply=3;
					break;
				case RACE_SPECIAL  :
				case RACE_LYCANTH  :
					sprintf(hidetype," di pelliccia");
                    sprintf(hidekeys," pelliccia");
					acapply=2;
					break;
				case RACE_DRAGON   :
					sprintf(hidetype," a scaglie di drago");
                    sprintf(hidekeys," scaglie drago");
					acapply=6;
					break;
				case RACE_UNDEAD   :
				case RACE_UNDEAD_VAMPIRE :
				case RACE_UNDEAD_LICH    :
				case RACE_UNDEAD_WIGHT   :
				case RACE_UNDEAD_GHAST   :
				case RACE_UNDEAD_SPECTRE :
				case RACE_UNDEAD_ZOMBIE  :
				case RACE_UNDEAD_SKELETON :
				case RACE_UNDEAD_GHOUL    :
					sprintf(hidetype," d'ossa");
                    sprintf(hidekeys," ossa");
					acapply=-2;
					lev=(int)lev/2;
					break;
				case RACE_ORC      :
					sprintf(hidetype," di pelle orchesca");
                    sprintf(hidekeys," pelle orchesca orco");
					acapply=0;
					lev=(int)lev/2;
					break;
				case RACE_INSECT   :
					sprintf(hidetype," di carapace d'insetto");
                    sprintf(hidekeys," carapace insetto");
					acapply=2;
					break;
				case RACE_ARACHNID :
					sprintf(hidetype," di ragnatele");
                    sprintf(hidekeys," ragnatele ragno");
					acapply=1;
					lev=(int)lev/2;
					break;
				case RACE_DINOSAUR :
					sprintf(hidetype," in pelle di sauro");
                    sprintf(hidekeys," pelle sauro");
					acapply=3;
					break;
				case RACE_FISH     :
					sprintf(hidetype," di lische");
                    sprintf(hidekeys," lische pesce");
					acapply=3;
					break;
				case RACE_BIRD     :
					sprintf(hidetype," di piume");
                    sprintf(hidekeys," piume uccello");
					acapply=0;
					lev=(int)lev/2;
					break;
				case RACE_GIANT    :
					sprintf(hidetype," di pelle spessa");
                    sprintf(hidekeys," pelle gigante");
					acapply=3;
					break;
				case RACE_PREDATOR :
					sprintf(hidetype," di pelle elastica");
                    sprintf(hidekeys," pelle elastica");
					acapply=1;
					break;
				case RACE_PARASITE :
					sprintf(hidetype," di pelle purulenta");
                    sprintf(hidekeys," pelle purulenta");
					acapply=1;
					break;
				case RACE_SLIME    :
					sprintf(hidetype," di materia gelatinosa");
                    sprintf(hidekeys," materia gelatinosa slime");
					acapply=0;
					lev=(int)lev/2;
					break;
				case RACE_DEMON    :
					sprintf(hidetype," in pelle di demone");
                    sprintf(hidekeys," pelle demone");
					acapply=4;
					break;
				case RACE_SNAKE    :
					sprintf(hidetype," in pelle di serpente");
                    sprintf(hidekeys," pelle serpente");
					acapply=3;
					break;
				case RACE_HERBIV   :
					sprintf(hidetype," di pelle gialla");
                    sprintf(hidekeys," pelle gialla");
					acapply=1;
					break;
				case RACE_TREE     :
					sprintf(hidetype," di corteccia");
                    sprintf(hidekeys," corteccia albero");
					acapply=5;
					break;
				case RACE_VEGGIE   :
					sprintf(hidetype," di foglie");
                    sprintf(hidekeys," foglie pianta");
					acapply=2;
					break;
				case RACE_ELEMENT  :
					sprintf(hidetype," di pelle colorata");
                    sprintf(hidekeys," pelle colorata elementale");
					acapply=1;
					break;
				case RACE_PLANAR   :
					sprintf(hidetype," in pelle di planare");
                    sprintf(hidekeys," pelle planare");
					acapply=1;
					break;
				case RACE_DEVIL    :
					sprintf(hidetype," di pelle rosso sangue");
                    sprintf(hidekeys," pelle diavolo");
					acapply=4;
					break;
				case RACE_GHOST    :
					sprintf(hidetype," di tessuti trasparenti");
                    sprintf(hidekeys," tessuti trasparenti fantasma");
					acapply=1;
					break;
				case RACE_GOBLIN   :
					sprintf(hidetype," in pelle di goblin");
                    sprintf(hidekeys," pelle goblin");
					acapply=0;
					lev=(int)lev/2;
					break;
				case RACE_TROLL    :
					sprintf(hidetype," in pelle di troll");
                    sprintf(hidekeys," pelle troll");
					acapply=2;
					break;
				case RACE_GNOLL    :
					sprintf(hidetype," in pelle di gnoll");
                    sprintf(hidekeys," pelle gnoll");
					acapply=2;
					break;
				case RACE_VEGMAN   :
					sprintf(hidetype," di fibre vegetali");
                    sprintf(hidekeys," pelle fibre vegetale");
					acapply=2;
					break;
				case RACE_MFLAYER  :
					sprintf(hidetype," in pelle di mindflayer");
                    sprintf(hidekeys," pelle mindflayer");
					acapply=1;
					break;
				case RACE_PRIMATE  :
					sprintf(hidetype," in pelliccia di scimmia");
                    sprintf(hidekeys," pelliccia scimmia");
					acapply=0;
					break;
				case RACE_ENFAN    :
					sprintf(hidetype," in pelle di enfan");
                    sprintf(hidekeys," pelle enfan");
					acapply=-1;
					lev=(int)lev/2;
					break;
				case RACE_DARK_ELF     :
					sprintf(hidetype," in pelle di drow");
                    sprintf(hidekeys," pelle drow");
					acapply=-2;
					lev=(int)lev/2;
					break;
				case RACE_GOLEM    :
					sprintf(hidetype," di materia animata");
                    sprintf(hidekeys," materia golem");
					acapply=1;
					break;
				case RACE_SKEXIE   :
					sprintf(hidetype," in pelle di skexie");
                    sprintf(hidekeys," pelle skexie");
					acapply=1;
					break;
				case RACE_LIZARDMAN:
					sprintf(hidetype," in pelle di lucertola");
                    sprintf(hidekeys," pelle lucertola");
					acapply=1;
					break;
				case RACE_TROGMAN  :
				case RACE_PATRYN   :
				case RACE_LABRAT   :
				case RACE_SARTAN   :
					sprintf(hidetype," di pelle sporca");
                    sprintf(hidekeys," pelle sporca");
					acapply=1;
					break;
				case RACE_TYTAN   :
					sprintf(hidetype," in pelle di titano");
                    sprintf(hidekeys," pelle titano");
					acapply=3;
					break;
				case RACE_SMURF    :
					sprintf(hidetype," in pelle di smurf");
                    sprintf(hidekeys," pelle smurf");
					acapply=0;
					break;
				case RACE_ROO      :
					sprintf(hidetype," in pelle di canguro");
                    sprintf(hidekeys," pelle canguro");
					acapply=1;
					break;
				case RACE_HORSE    :
				case RACE_DRAAGDIM :
					sprintf(hidetype," di pellame");
                    sprintf(hidekeys," pellame");
					acapply=2;
					break;
				case RACE_ASTRAL   :
					sprintf(hidetype," di pelle sconosciuta");
                    sprintf(hidekeys," pelle sconosciuta");
					acapply=2;
					break;
				case RACE_GOD      :
					sprintf(hidetype," di materia divina");
                    sprintf(hidekeys," materia divina");
					acapply=3;
					break;
				case RACE_GIANT_HILL   :
					sprintf(hidetype," verde collina");
                    sprintf(hidekeys," pelle gigante colline");
					acapply=2;
					break;
				case RACE_GIANT_FROST  :
					sprintf(hidetype," azzurro ghiaccio");
                    sprintf(hidekeys," pelle gigante ghiacci");
					acapply=2;
					break;
				case RACE_GIANT_FIRE   :
					sprintf(hidetype," rosso fuoco");
                    sprintf(hidekeys," pelle gigante fuoco");
					acapply=2;
					break;
				case RACE_GIANT_CLOUD  :
					sprintf(hidetype," bianco nuvola");
                    sprintf(hidekeys," pelle gigante nuvole");
					acapply=1;
					break;
				case RACE_GIANT_STORM  :
					sprintf(hidetype," blu tempesta");
                    sprintf(hidekeys," pelle gigante tempeste");
					acapply=2;
					break;
				case RACE_GIANT_STONE  :
					sprintf(hidetype," grigio pietra");
                    sprintf(hidekeys," pezzi gigante pietra");
					acapply=3;
					break;
				case RACE_DRAGON_RED   :
					sprintf(hidetype," a scaglie rosse");
                    sprintf(hidekeys," scaglie drago rosso");
					acapply = 6;
					break;
				case RACE_DRAGON_BLACK :
					sprintf(hidetype," a scaglie nere");
                    sprintf(hidekeys," scaglie drago nero");
					acapply = 5;
					break;
				case RACE_DRAGON_GREEN :
					sprintf(hidetype," a scaglie verdi");
                    sprintf(hidekeys," scaglie drago verde");
					acapply = 5;
					break;
				case RACE_DRAGON_WHITE :
					sprintf(hidetype," a scaglie bianche");
                    sprintf(hidekeys," scaglie drago bianco");
					acapply = 5;
					break;
				case RACE_DRAGON_BLUE  :
					sprintf(hidetype," a scaglie blu");
                    sprintf(hidekeys," scaglie drago blu");
					acapply = 6;
					break;
				case RACE_DRAGON_SILVER:
					sprintf(hidetype," di scaglie d'argento");
                    sprintf(hidekeys," scaglie drago argento");
					acapply = 6;
					break;
				case RACE_DRAGON_GOLD  :
					sprintf(hidetype," di scaglie d'oro");
                    sprintf(hidekeys," scaglie drago oro");
					acapply = 7;
					break;
				case RACE_DRAGON_BRONZE:
					sprintf(hidetype," di scaglie di bronzo");
                    sprintf(hidekeys," scaglie drago bronzo");
					acapply = 6;
					break;
				case RACE_DRAGON_COPPER:
					sprintf(hidetype," di scaglie ramate");
                    sprintf(hidekeys," scaglie drago ramato");
					acapply = 6;
					break;
				case RACE_DRAGON_BRASS :
					sprintf(hidetype," di scaglie d'ottone");
                    sprintf(hidekeys," scaglie drago ottone");
					acapply = 7;
					break;
				default:
					sprintf(hidetype," di cuoio");
                    sprintf(hidekeys," cuoio");
					acapply = 1;
					break;

				} /* end switch race of carcuss */

				/* figure out what type of armor it is and make it. */

				acapply += ((int)lev/3 + (int)char_bonus/3);  /* 1-6 */
				acbonus += ((int)lev/2 + (int)char_bonus/2);  /* 1-6 */


				if(acapply<0) {
					acapply=0;
				}

				if(!strcmp(itemtype,"scudo")) {
					if((r_num = real_object(TAN_SHIELD)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply++;
					acbonus+=3;
                    sprintf(article, "uno ");

					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 26 */

					switch(j->affected[0].modifier) {
					case RACE_ARACHNID :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_DEMON    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_SNAKE    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_POISON ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_POISON ;
						}
						break ;
					case RACE_TREE     :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_SLASH ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_FROST  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_GIANT_FIRE   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_CLOUD  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_GIANT_STORM  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
                    case RACE_UNDEAD   :
                    case RACE_UNDEAD_VAMPIRE :
                    case RACE_UNDEAD_LICH    :
                    case RACE_UNDEAD_WIGHT   :
                    case RACE_UNDEAD_GHAST   :
                    case RACE_UNDEAD_SPECTRE :
                    case RACE_UNDEAD_ZOMBIE  :
                    case RACE_UNDEAD_SKELETON :
                    case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						break ;
                    case RACE_DRAGON_RED   :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_DRAGON_BLACK :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_DRAGON_GREEN :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_WHITE :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_DRAGON_BLUE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
					case RACE_DRAGON_SILVER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_DRAGON_GOLD  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_CHARM ;
						}
						break ;
					case RACE_DRAGON_BRONZE:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DRAGON_COPPER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_BRASS :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_BLUNT ;
						}
						break ;
					case RACE_TROLL :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 2 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SUSC ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_SLIME      :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_ORC :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_CHR ;
							app_val = -1 ;
						}
						break ;
					case RACE_GOLEM      :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITROLL ;
							app_val = 2 ;
						}
						break ;
					case RACE_LIZARDMAN :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_TYTAN :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_AC ;
							app_val = -30 ;
						}
						break ;
					case RACE_GNOLL :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITNDAM ;
							app_val = 1 ;
						}
						break ;
					default:
						break;
					}


				}
				else if(!strcmp(itemtype,"armatura")) {
					if((r_num = real_object(TAN_ARMOR)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply++;
					acbonus+=(int)((lev+char_bonus)/2);
					sprintf(article, "un'");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 26 */
					switch(j->affected[0].modifier) {
					case RACE_ARACHNID :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_DEMON    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_SNAKE    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_POISON ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_POISON ;
						}
						break ;
					case RACE_TREE     :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_SLASH ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_FROST  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_GIANT_FIRE   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_CLOUD  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_GIANT_STORM  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
                    case RACE_UNDEAD   :
                    case RACE_UNDEAD_VAMPIRE :
                    case RACE_UNDEAD_LICH    :
                    case RACE_UNDEAD_WIGHT   :
                    case RACE_UNDEAD_GHAST   :
                    case RACE_UNDEAD_SPECTRE :
                    case RACE_UNDEAD_ZOMBIE  :
                    case RACE_UNDEAD_SKELETON :
                    case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						break ;
					case RACE_DRAGON_RED   :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_DRAGON_BLACK :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_DRAGON_GREEN :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_WHITE :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_DRAGON_BLUE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
					case RACE_DRAGON_SILVER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_DRAGON_GOLD  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_CHARM ;
						}
						break ;
					case RACE_DRAGON_BRONZE:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DRAGON_COPPER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_BRASS :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_INSECT   :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITROLL ;
							app_val = 2 ;
						}
						break ;
					case RACE_DINOSAUR :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_MOVE ;
							app_val = 20 ;
						}
						break ;
					case RACE_GIANT    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HIT ;
							app_val = 10 ;
						}
						break ;
					case RACE_GHOST    :
						if(total_bonus > 20) {
							special = 1 ;
							apply = APPLY_HIDE ;
							app_val = 5 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA ;
							app_val = 15 ;
						}
						break ;
					/* added by REQUIEM 2018 */

					case RACE_VEGGIE      :
					case RACE_VEGMAN      :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_HIT ;
							app_val = 20 ;
						}
						break ;
					case RACE_DARK_ELF     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_INT ;
							app_val = 4 ;
						}
						break ;
					case RACE_TROLL :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SUSC ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_SKEXIE      :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_MANA_REGEN ;
							app_val = 5 ;
						}
						break ;
					case RACE_TYTAN      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 2 ;
						}
						break ;
					default:
						break;
					}
				}
				else if(!strcmp(itemtype,"giacca")) {
					if((r_num = real_object(TAN_JACKET)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply++;
					acbonus+=(lev+char_bonus);
					sprintf(article, "una ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 26 */
					switch(j->affected[0].modifier) {
					case RACE_ARACHNID :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_DEMON    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_SNAKE    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_POISON ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_POISON ;
						}
						break ;
					case RACE_TREE     :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_SLASH ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_FROST  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_GIANT_FIRE   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_GIANT_CLOUD  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_GIANT_STORM  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
                    case RACE_UNDEAD   :
                    case RACE_UNDEAD_VAMPIRE :
                    case RACE_UNDEAD_LICH    :
                    case RACE_UNDEAD_WIGHT   :
                    case RACE_UNDEAD_GHAST   :
                    case RACE_UNDEAD_SPECTRE :
                    case RACE_UNDEAD_ZOMBIE  :
                    case RACE_UNDEAD_SKELETON :
                    case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						break ;
					case RACE_DRAGON_RED   :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_DRAGON_BLACK :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_DRAGON_GREEN :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_WHITE :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_COLD ;
						}
						break ;
					case RACE_DRAGON_BLUE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ELEC ;
						}
						break ;
					case RACE_DRAGON_SILVER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_DRAGON_GOLD  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_CHARM ;
						}
						break ;
					case RACE_DRAGON_BRONZE:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_PIERCE ;
						}
						break ;
					case RACE_DRAGON_COPPER:
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_DRAGON_BRASS :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ENERGY ;
						}
						break ;
					case RACE_INSECT   :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITROLL ;
							app_val = 2 ;
						}
						break ;
					case RACE_DINOSAUR :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_MOVE ;
							app_val = 20 ;
						}
						break ;
					case RACE_GIANT    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HIT ;
							app_val = 10 ;
						}
						break ;
					case RACE_GHOST    :
						if(total_bonus > 20) {
							special = 1 ;
							apply = APPLY_HIDE ;
							app_val = 5 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA ;
							app_val = 15 ;
						}
						break ;
					case RACE_VEGGIE      :
					case RACE_VEGMAN     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_HIT ;
							app_val = 20 ;
						}
						break ;
					case RACE_ENFAN     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_SNEAK ;
							app_val = 50 ;
						}
						break ;
					case RACE_TROLL     :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 2 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SUSC ;
							app_val = IMM_FIRE ;
						}
						break ;
					case RACE_SLIME     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_GOLEM     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_CON ;
							app_val = 3 ;
						}
						break ;
					case RACE_LIZARDMAN     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_HOLD ;
						}
						break ;
					case RACE_TYTAN     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_STR ;
							app_val = 3 ;
						}
						break ;
					case RACE_GNOLL     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_HITNDAM ;
							app_val = 1 ;
						}
						break ;
					default:
						break;
					}
				}
				else if(!strcmp(itemtype,"stivali")) {
					if((r_num = real_object(TAN_BOOTS)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply--;
					if(acapply <0) {
						acapply=0;
					}
					acbonus--;
					if(acbonus <0) {
						acbonus=0;
					}
					sprintf(article, "un paio di ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 30 */
					switch(j->affected[0].modifier) {
					case RACE_HALFBREED :
					case RACE_HUMAN     :
					case RACE_ELVEN     :
					case RACE_DWARF     :
					case RACE_HALFLING  :
					case RACE_GNOME     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX ;
							app_val = 1 ;
						}
						break ;
					case RACE_REPTILE  :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_KICK ;
							app_val = 5 ;
						}
						break ;
					case RACE_INSECT   :
					case RACE_ARACHNID :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_BIRD     :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MOVE_REGEN ;
							app_val = 10 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_MANA ;
							app_val = 10 ;
						}
						break ;
					case RACE_VEGGIE      :
					case RACE_VEGMAN     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_HIT_REGEN ;
							app_val = 10 ;
						}
						break ;
					case RACE_DARK_ELF     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_DEX ;
							app_val = 4 ;
						}
						break ;
					case RACE_PRIMATE     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_MOVE_REGEN ;
							app_val = 15 ;
						}
						break ;
					case RACE_GOLEM     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_CHAR_HEIGHT ;
							app_val = 50 ;
						}
						break ;
                    case RACE_UNDEAD   :
                    case RACE_UNDEAD_VAMPIRE :
                    case RACE_UNDEAD_LICH    :
                    case RACE_UNDEAD_WIGHT   :
                    case RACE_UNDEAD_GHAST   :
                    case RACE_UNDEAD_SPECTRE :
                    case RACE_UNDEAD_ZOMBIE  :
                    case RACE_UNDEAD_SKELETON :
                    case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						else if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_IMMUNE ;
							app_val = IMM_DRAIN ;
						}
						break ;
					case RACE_TYTAN     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_CHAR_HEIGHT ;
							app_val = 200 ;
						}
						break ;
					case RACE_GNOLL     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_CHAR_HEIGHT ;
							app_val = 100 ;
						}
						break ;
					default:
						break;
					}
				}
				else if(!strcmp(itemtype,"guanti")) {
					if((r_num = real_object(TAN_GLOVES)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}

					acapply--;
					if(acapply<0) {
						acapply=0;
					}
					acbonus--;
					if(acbonus<0) {
						acbonus=0;
					}
					sprintf(article, "dei ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 30 */
					switch(j->affected[0].modifier) {
					case RACE_HALFBREED :
					case RACE_HUMAN     :
					case RACE_ELVEN     :
					case RACE_DWARF     :
					case RACE_HALFLING  :
					case RACE_GNOME     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITNDAM ;
							app_val = 1 ;
						}
						break ;
					case RACE_REPTILE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_STR ;
							app_val = 1 ;
						}
						break ;
					case RACE_LYCANTH  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_STR ;
							app_val = 2 ;
						}
						break ;
					case RACE_DRAGON   :
					case RACE_DRAGON_RED   :
					case RACE_DRAGON_BLACK :
					case RACE_DRAGON_GREEN :
					case RACE_DRAGON_WHITE :
					case RACE_DRAGON_BLUE  :
					case RACE_DRAGON_SILVER:
					case RACE_DRAGON_GOLD  :
					case RACE_DRAGON_BRONZE:
					case RACE_DRAGON_COPPER:
					case RACE_DRAGON_BRASS :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_HITNDAM;
							app_val = 1 ;
						}
						break ;
					case RACE_UNDEAD   :
					case RACE_UNDEAD_VAMPIRE :
					case RACE_UNDEAD_LICH    :
					case RACE_UNDEAD_WIGHT   :
					case RACE_UNDEAD_GHAST   :
					case RACE_UNDEAD_SPECTRE :
					case RACE_UNDEAD_ZOMBIE  :
					case RACE_UNDEAD_SKELETON :
					case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -10 ;
						}
						break ;
					case RACE_INSECT   :
					case RACE_ARACHNID :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX;
							app_val = 1 ;
						}
						break ;
					case RACE_FISH     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_STEAL;
							app_val = 5 ;
						}
						break ;
					case RACE_ELEMENT  :
					case RACE_PLANAR   :
					case RACE_MFLAYER  :
					case RACE_ASTRAL   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 5 ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 10 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA;
							app_val = 20 ;
						}
						break ;
					case RACE_ENFAN     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_STEAL ;
							app_val = 30 ;
						}
						break ;
					case RACE_DARK_ELF      :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_MANA ;
							app_val = 25 ;
						}
						break ;
					case RACE_GNOLL     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_STR ;
							app_val = 2 ;
						}
						break ;
					default:
						break;
					}
				}
				else if(!strcmp(itemtype,"gambali")) {
					if((r_num = real_object(TAN_LEGGINGS)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply++;
					acbonus++;
					sprintf(article, "un set di ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 30 */
					switch(j->affected[0].modifier) {
					case RACE_HALFBREED :
					case RACE_HUMAN     :
					case RACE_ELVEN     :
					case RACE_DWARF     :
					case RACE_HALFLING  :
					case RACE_GNOME     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX ;
							app_val = 1 ;
						}
						break ;
					case RACE_REPTILE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_LYCANTH  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 2 ;
						}
						break ;
					case RACE_DRAGON   :
					case RACE_DRAGON_RED   :
					case RACE_DRAGON_BLACK :
					case RACE_DRAGON_GREEN :
					case RACE_DRAGON_WHITE :
					case RACE_DRAGON_BLUE  :
					case RACE_DRAGON_SILVER:
					case RACE_DRAGON_GOLD  :
					case RACE_DRAGON_BRONZE:
					case RACE_DRAGON_COPPER:
					case RACE_DRAGON_BRASS :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_STR;
							app_val = 2 ;
						}
						break ;
					case RACE_UNDEAD   :
					case RACE_UNDEAD_VAMPIRE :
					case RACE_UNDEAD_LICH    :
					case RACE_UNDEAD_WIGHT   :
					case RACE_UNDEAD_GHAST   :
					case RACE_UNDEAD_SPECTRE :
					case RACE_UNDEAD_ZOMBIE  :
					case RACE_UNDEAD_SKELETON :
					case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -10 ;
						}
						break ;
					case RACE_INSECT   :
					case RACE_ARACHNID :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX;
							app_val = 1 ;
						}
						break ;
					case RACE_FISH     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SNEAK;
							app_val = 5 ;
						}
						break ;
					case RACE_ELEMENT  :
					case RACE_PLANAR   :
					case RACE_MFLAYER  :
					case RACE_ASTRAL   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 5 ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA;
							app_val = 10 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -10 ;
						}
						break ;
					/* added by REQUIEM 2018 */

					case RACE_TROLL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HIT_REGEN;
							app_val = 30 ;
						}
						break ;
					case RACE_GOLEM    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITROLL;
							app_val = 3 ;
						}
						break ;
					case RACE_SKEXIE    :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 10 ;
						}
						break ;
					default:
						break;
					}
				}
				else if(!strcmp(itemtype,"maniche")) {
					if((r_num = real_object(TAN_SLEEVES)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply++;
					acbonus++;
					sprintf(article, "un set di ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 30 */
					switch(j->affected[0].modifier) {
					case RACE_HALFBREED :
					case RACE_HUMAN     :
					case RACE_ELVEN     :
					case RACE_DWARF     :
					case RACE_HALFLING  :
					case RACE_GNOME     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX ;
							app_val = 1 ;
						}
						break ;
					case RACE_REPTILE  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HITROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_LYCANTH  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_DRAGON   :
					case RACE_DRAGON_RED   :
					case RACE_DRAGON_BLACK :
					case RACE_DRAGON_GREEN :
					case RACE_DRAGON_WHITE :
					case RACE_DRAGON_BLUE  :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HITNDAM;
							app_val = 1 ;
						}
						break ;
					case RACE_DRAGON_SILVER:
					case RACE_DRAGON_GOLD  :
					case RACE_DRAGON_BRONZE:
					case RACE_DRAGON_COPPER:
					case RACE_DRAGON_BRASS :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_STR;
							app_val = 2 ;
						}
						break ;
					case RACE_UNDEAD   :
					case RACE_UNDEAD_VAMPIRE :
					case RACE_UNDEAD_LICH    :
					case RACE_UNDEAD_WIGHT   :
					case RACE_UNDEAD_GHAST   :
					case RACE_UNDEAD_SPECTRE :
					case RACE_UNDEAD_ZOMBIE  :
					case RACE_UNDEAD_SKELETON :
					case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA;
							app_val = 20 ;
						}
						break ;
					case RACE_INSECT   :
					case RACE_ARACHNID :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX;
							app_val = 1 ;
						}
						break ;
					case RACE_FISH     :
						if(total_bonus > 22) {
							special = 1 ;
							apply = APPLY_STEAL;
							app_val = 5 ;
						}
						break ;
					case RACE_ELEMENT  :
					case RACE_PLANAR   :
					case RACE_MFLAYER  :
					case RACE_ASTRAL   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 5 ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -15 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HITROLL;
							app_val = 2 ;
						}
						break ;

					/* added by REQUIEM 2018 */

					case RACE_DARK_ELF    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_INT;
							app_val = 4 ;
						}
						break ;
					case RACE_TROLL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HIT_REGEN;
							app_val = 30 ;
						}
						break ;
					case RACE_PRIMATE    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MOVE_REGEN;
							app_val = 25 ;
						}
						break ;
					case RACE_SKEXIE    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -15 ;
						}
						break ;
					case RACE_TYTAN    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DAMROLL;
							app_val = 2 ;
						}
						break ;
					default:
						break;
					}
				}
				else  if(!strcmp(itemtype,"elmo")) {
					if((r_num = real_object(TAN_HELMET)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					acapply--;
					if(acapply<0) {
						acapply=0;
					}
					acbonus--;
					if(acbonus<0) {
						acbonus=0;
					}
					sprintf(article, "un ");
					total_bonus=char_bonus+lev+number(1,12); /* A value between 1 and 30 */
					switch(j->affected[0].modifier) {
					case RACE_HALFBREED :
					case RACE_HUMAN     :
					case RACE_ELVEN     :
					case RACE_DWARF     :
					case RACE_HALFLING  :
					case RACE_GNOME     :
						if(total_bonus < 15) {
							special = 1 ;
							apply = APPLY_CHR ;
							app_val = -2 ;
						}
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_M_IMMUNE ;
							app_val = IMM_CHARM ;
						}
						break ;
					case RACE_LYCANTH  :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						break ;
					case RACE_DRAGON   :
					case RACE_DRAGON_RED   :
					case RACE_DRAGON_BLACK :
					case RACE_DRAGON_GREEN :
					case RACE_DRAGON_WHITE :
					case RACE_DRAGON_BLUE  :
					case RACE_DRAGON_SILVER:
					case RACE_DRAGON_GOLD  :
					case RACE_DRAGON_BRONZE:
					case RACE_DRAGON_COPPER:
					case RACE_DRAGON_BRASS :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_WIS;
							app_val = 3 ;
						}
						break ;
					case RACE_UNDEAD   :
					case RACE_UNDEAD_VAMPIRE :
					case RACE_UNDEAD_LICH    :
					case RACE_UNDEAD_WIGHT   :
					case RACE_UNDEAD_GHAST   :
					case RACE_UNDEAD_SPECTRE :
					case RACE_UNDEAD_ZOMBIE  :
					case RACE_UNDEAD_SKELETON :
					case RACE_UNDEAD_GHOUL    :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_SPELLFAIL;
							app_val = -15 ;
						}
						break ;
					case RACE_INSECT   :
					case RACE_ARACHNID :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_CON;
							app_val = 1 ;
						}
						break ;
					case RACE_FISH     :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_DEX;
							app_val = 1 ;
						}
						break ;
					case RACE_ELEMENT  :
					case RACE_PLANAR   :
					case RACE_MFLAYER  :
					case RACE_ASTRAL   :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_INT;
							app_val = 2 ;
						}
						break ;
					case RACE_DEVIL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_MANA_REGEN;
							app_val = 8 ;
						}
						break ;
					case RACE_GOD      :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HITROLL;
							app_val = 2 ;
						}
						break ;

					/* added by REQUIEM 2018 */

					case RACE_VEGGIE    :
					case RACE_VEGMAN    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_HIT_REGEN;
							app_val = 10 ;
						}
						break ;
					case RACE_DARK_ELF    :
						if(total_bonus > 25) {
							special = 1 ;
							apply = APPLY_FIND_TRAPS ;
							app_val = 100 ;
						}
						else if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_FIND_TRAPS ;
							app_val = 60 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_FIND_TRAPS ;
							app_val = 30 ;
						}
						break ;
					case RACE_TROLL    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_DAMROLL ;
							app_val = 1 ;
						}
						else if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_SUSC ;
							app_val = IMM_ACID ;
						}
						break ;
					case RACE_SKEXIE    :
						if(total_bonus > 23) {
							special = 1 ;
							apply = APPLY_MANA_REGEN ;
							app_val = 5 ;
						}
						break ;
					case RACE_TYTAN    :
						if(total_bonus > 24) {
							special = 1 ;
							apply = APPLY_HITNDAM ;
							app_val = 1 ;
						}
						break ;
					default:
						break;
					}
				}
				else  if(!strcmp(itemtype,"borsa")) {
					if((r_num = real_object(TAN_BAG)) >= 0) {
						hide = read_object(r_num, REAL);
						obj_to_char(hide,ch);
					}
					sprintf(article, "una ");
				}
				else {
					send_to_char("Non sai nemmeno cos'e'!\n\r",ch);
					return;
				}

				sprintf(buf,"%s name %s%s",itemtype,itemtype,hidekeys);
				do_ooedit(ch,buf,0);

				sprintf(buf,"%s ldesc %s%s%s e' qui a terra.",itemtype,article,itemtype,hidetype);
				do_ooedit(ch,buf,0);

				sprintf(buf,"%s sdesc %s%s%s opera di %s",itemtype, article, itemtype, hidetype, GET_NAME(ch));
				do_ooedit(ch,buf,0);

				/* we do not mess with vX if the thing is a bag */
				if(strcmp(itemtype,"borsa")) {
					sprintf(buf,"%s v0 %d",itemtype,acapply);
					do_ooedit(ch,buf,0);
					/* I think v1 is how many times it can be hit, so lev of
					 * corpse /10 times */
					sprintf(buf,"%s v1 %d",itemtype,(int)lev/10);
					do_ooedit(ch,buf,0);
					/* add in AC bonus here */
					sprintf(buf,"%s aff1 %d 17",itemtype,0-acbonus);
					do_ooedit(ch,buf,0);
				}                 /* was not a bag ^ */
				if(special) {
					i = getFreeAffSlot(hide);
					hide->affected[i].location = apply;
					hide->affected[i].modifier = app_val;
				}

				j->affected[1].modifier=0; /* make corpse unusable for another tan */

				sprintf(buf,"Scuoi %s e ne ricavi %s%s.\n\r",
						j->short_description,article,itemtype);
				send_to_char(buf,ch);

				sprintf(buf,"%s scuoia %s e ne ricava un pezzo d'equipaggiamento.",GET_NAME(ch),
						j->short_description);
				act(buf,TRUE, ch, 0, 0, TO_ROOM);
				WAIT_STATE(ch, PULSE_VIOLENCE*((int)lev/2));

                if(HasClass(ch, CLASS_RANGER) && IS_PC(ch))
                {
                    if(IS_POLY(ch))
                    {
                        ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_RANGER_1] += 1;
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                    }
                    else
                    {
                        ch->specials.achievements[CLASS_ACHIE][ACHIE_RANGER_1] += 1;
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                    }

                    CheckAchie(ch, ACHIE_RANGER_1, CLASS_ACHIE);
                }
				return;
			}
		}
		else {
			send_to_char("Non ci sono abbastanza resti per creare qualcosa.\n\r",ch);
			return;
		}
	}
}

ACTION_FUNC(do_find_food) {
	int r_num,percent=0;
	struct obj_data* obj;
	struct room_data* pRoom;

	if(!ch->skills) {
		return;
	}

	if(ch->skills[SKILL_FIND_FOOD].learned <=0) {
		send_to_char("Cerchi qualcosa da mangiare, ma non ne sei capace.\n\r",ch);
		return;
	}

	if(!OUTSIDE(ch)) {
		send_to_char("Devi essere all'aperto.\n\r",ch);
		return;
	}

	/*ACIDUS 2003, controllo il tipo di settore associato alla stanza del pg*/
	pRoom =  real_roomp(ch->in_room);

	if(pRoom->sector_type == SECT_AIR) {
		act("Stai fluttuando nell'aria, non riuscirai a trovare niente da mangiare!",
			TRUE, ch, 0, 0, TO_CHAR);
		return;
	}

	if(pRoom->sector_type == SECT_TREE) {
		act("Sei dentro un albero, non riuscirai a trovare niente da mangiare!",
			TRUE, ch, 0, 0, TO_CHAR);
		return;
	}

	percent = number(1,101); /* 101% is a complete failure */

	if(ch->skills && ch->skills[SKILL_FIND_FOOD].learned &&
			GET_POS(ch) > POSITION_SITTING) {
		if(percent > ch->skills[SKILL_FIND_FOOD].learned) {
			/* failed */
			act("Cerchi qualcosa da mangiare ma non riesci a trovare nulla.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n cerca qualcosa da mangiare ma non riesce a trovare nulla.",
				TRUE, ch, 0, 0, TO_ROOM);
		}
		else {
			/* made it */
			act("Cerchi da mangiare e trovi qualcosa di commestibile.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n cerca da mangiare e trova qualcosa di commestibile.",
				TRUE, ch, 0, 0, TO_ROOM);


			switch(pRoom->sector_type) {
			case SECT_UNDERWATER:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD1);
				}
				else {
					percent = number(1,100);
					if(percent <= 6) {
						r_num = real_object(FOUND_FOOD0);
					}
					else if(percent > 6 && percent <= 36) {
						r_num = real_object(FOUND_FOOD1);
					}
					else if(percent > 36 && percent <= 45) {
						r_num = real_object(FOUND_FOOD2);
					}
					else if(percent > 45 && percent <= 54) {
						r_num = real_object(FOUND_FOOD3);
					}
					else if(percent > 54 && percent <= 79) {
						r_num = real_object(FOUND_FOOD4);
					}
					else if(percent > 79 && percent <= 100) {
						r_num = real_object(FOUND_FOOD5);
					}
				}
				break ;
			case SECT_FOREST:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD39);
				}
				else {
					percent = number(1,100);
					if(percent <= 18) {
						r_num = real_object(FOUND_FOOD39);
					}
					else if(percent > 18 && percent <= 25) {
						r_num = real_object(FOUND_FOOD40);
					}
					else if(percent > 25 && percent <= 32) {
						r_num = real_object(FOUND_FOOD41);
					}
					else if(percent > 32 && percent <= 34) {
						r_num = real_object(FOUND_FOOD42);
					}
					else if(percent > 34 && percent <= 38) {
						r_num = real_object(FOUND_FOOD43);
					}
					else if(percent > 38 && percent <= 42) {
						r_num = real_object(FOUND_FOOD44);
					}
					else if(percent > 42 && percent <= 46) {
						r_num = real_object(FOUND_FOOD45);
					}
					else if(percent > 46 && percent <= 48) {
						r_num = real_object(FOUND_FOOD46);
					}
					else if(percent > 48 && percent <= 54) {
						r_num = real_object(FOUND_FOOD47);
					}
					else if(percent > 54 && percent <= 58) {
						r_num = real_object(FOUND_FOOD48);
					}
					else if(percent > 58 && percent <= 60) {
						r_num = real_object(FOUND_FOOD49);
					}
					else if(percent > 60 && percent <= 74) {
						r_num = real_object(FOUND_FOOD50);
					}
					else if(percent > 74 && percent <= 86) {
						r_num = real_object(FOUND_FOOD51);
					}
					else if(percent > 86 && percent <= 93) {
						r_num = real_object(FOUND_FOOD52);
					}
					else if(percent > 93 && percent <= 100) {
						r_num = real_object(FOUND_FOOD53);
					}
				}
				break ;
			case SECT_INSIDE:
			case SECT_CITY:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD63);
				}
				else {
					percent = number(1,100);
					if(percent <= 90) {
						r_num = real_object(FOUND_FOOD63);
					}
					else if(percent > 90 && percent <= 100) {
						r_num = real_object(FOUND_FOOD64);
					}
				}
				break ;
			case SECT_DARKCITY:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD54);
				}
				else {
					percent = number(1,100);
					if(percent <= 82) {
						r_num = real_object(FOUND_FOOD54);
					}
					else if(percent > 82 && percent <= 91) {
						r_num = real_object(FOUND_FOOD55);
					}
					else if(percent > 91 && percent <= 100) {
						r_num = real_object(FOUND_FOOD56);
					}
				}
				break ;
			case SECT_MOUNTAIN:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD7);
				}
				else {
					percent = number(1,100);
					if(percent <= 5) {
						r_num = real_object(FOUND_FOOD6);
					}
					else if(percent > 5 && percent <= 29) {
						r_num = real_object(FOUND_FOOD7);
					}
					else if(percent > 29 && percent <= 32) {
						r_num = real_object(FOUND_FOOD8);
					}
					else if(percent > 32 && percent <= 42) {
						r_num = real_object(FOUND_FOOD9);
					}
					else if(percent > 42 && percent <= 47) {
						r_num = real_object(FOUND_FOOD10);
					}
					else if(percent > 47 && percent <= 52) {
						r_num = real_object(FOUND_FOOD11);
					}
					else if(percent > 52 && percent <= 57) {
						r_num = real_object(FOUND_FOOD12);
					}
					else if(percent > 57 && percent <= 62) {
						r_num = real_object(FOUND_FOOD13);
					}
					else if(percent > 62 && percent <= 80) {
						r_num = real_object(FOUND_FOOD14);
					}
					else if(percent > 80 && percent <= 90) {
						r_num = real_object(FOUND_FOOD15);
					}
					else if(percent > 90 && percent <= 100) {
						r_num = real_object(FOUND_FOOD16);
					}
				}
				break ;
			case SECT_FIELD:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD19);
				}
				else {
					percent = number(1,100);
					if(percent <= 2) {
						r_num = real_object(FOUND_FOOD17);
					}
					else if(percent > 2 && percent <= 6) {
						r_num = real_object(FOUND_FOOD18);
					}
					else if(percent > 6 && percent <= 26) {
						r_num = real_object(FOUND_FOOD19);
					}
					else if(percent > 26 && percent <= 31) {
						r_num = real_object(FOUND_FOOD20);
					}
					else if(percent > 31 && percent <= 38) {
						r_num = real_object(FOUND_FOOD21);
					}
					else if(percent > 38 && percent <= 45) {
						r_num = real_object(FOUND_FOOD22);
					}
					else if(percent > 45 && percent <= 48) {
						r_num = real_object(FOUND_FOOD23);
					}
					else if(percent > 48 && percent <= 55) {
						r_num = real_object(FOUND_FOOD24);
					}
					else if(percent > 55 && percent <= 64) {
						r_num = real_object(FOUND_FOOD25);
					}
					else if(percent > 64 && percent <= 74) {
						r_num = real_object(FOUND_FOOD26);
					}
					else if(percent > 74 && percent <= 82) {
						r_num = real_object(FOUND_FOOD27);
					}
					else if(percent > 82 && percent <= 91) {
						r_num = real_object(FOUND_FOOD28);
					}
					else if(percent > 91 && percent <= 100) {
						r_num = real_object(FOUND_FOOD29);
					}
				}
				break ;
			case SECT_HILLS:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD30);
				}
				else {
					percent = number(1,100);
					if(percent <= 25) {
						r_num = real_object(FOUND_FOOD30);
					}
					else if(percent > 25 && percent <= 36) {
						r_num = real_object(FOUND_FOOD31);
					}
					else if(percent > 36 && percent <= 44) {
						r_num = real_object(FOUND_FOOD32);
					}
					else if(percent > 44 && percent <= 52) {
						r_num = real_object(FOUND_FOOD33);
					}
					else if(percent > 52 && percent <= 55) {
						r_num = real_object(FOUND_FOOD34);
					}
					else if(percent > 55 && percent <= 61) {
						r_num = real_object(FOUND_FOOD35);
					}
					else if(percent > 61 && percent <= 70) {
						r_num = real_object(FOUND_FOOD36);
					}
					else if(percent > 70 && percent <= 89) {
						r_num = real_object(FOUND_FOOD37);
					}
					else if(percent > 89 && percent <= 100) {
						r_num = real_object(FOUND_FOOD38);
					}
				}
				break ;
			case SECT_DESERT:

				/*il draagdim nel deserto segue una logica diversa, \E8 sul suo terreno*/
				if(GET_RACE(ch) == RACE_DRAAGDIM) {
					percent = number(1,100);
					if(GetMaxLevel(ch)<=10) {
						if(percent <= 95) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					else if(GetMaxLevel(ch)<=20) {
						if(percent <= 90) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					else if(GetMaxLevel(ch)<=30) {
						if(percent <= 85) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					else if(GetMaxLevel(ch)<=45) {
						if(percent <= 80) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					else if(GetMaxLevel(ch)<=50) {
						if(percent <= 75) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					else {
						if(percent <= 70) {
							r_num = real_object(FOUND_FOOD57);
						}
						else {
							r_num = real_object(FOUND_FOOD60);
						}
					}
					break ;
				}

				/* le altre razze hanno condizioni diverse dal Draagdim */
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD57);
				}
				else {
					percent = number(1,100);
					if(percent <= 45) {
						r_num = real_object(FOUND_FOOD57);
					}
					else if(percent > 45 && percent <= 57) {
						r_num = real_object(FOUND_FOOD58);
					}
					else if(percent > 57 && percent <= 62) {
						r_num = real_object(FOUND_FOOD59);
					}
					else if(percent > 62 && percent <= 67) {
						r_num = real_object(FOUND_FOOD60);
					}
					else if(percent > 67 && percent <= 82) {
						r_num = real_object(FOUND_FOOD61);
					}
					else if(percent > 82 && percent <= 100) {
						r_num = real_object(FOUND_FOOD62);
					}
				}
				break ;
			case SECT_WATER_SWIM:
			case SECT_WATER_NOSWIM:
				if(GetMaxLevel(ch)<20 ||
						!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER|CLASS_DRUID)) {
					r_num = real_object(FOUND_FOOD65);
				}
				else {
					percent = number(1,100);
					if(percent <= 39) {
						r_num = real_object(FOUND_FOOD65);
					}
					else if(percent > 39 && percent <= 44) {
						r_num = real_object(FOUND_FOOD66);
					}
					else if(percent > 44 && percent <= 56) {
						r_num = real_object(FOUND_FOOD67);
					}
					else if(percent > 56 && percent <= 84) {
						r_num = real_object(FOUND_FOOD68);
					}
					else if(percent > 84 && percent <= 100) {
						r_num = real_object(FOUND_FOOD69);
					}
				}
				break ;

			default:
				r_num = real_object(FOUND_FOOD);
				break;
			}


			if(r_num >= 0) {
				obj = read_object(r_num, REAL);
				obj_to_char(obj,ch);
			}
			/*else
				{
			  obj = read_object(real_object(FOUND_FOOD), REAL);
			  obj_to_char(obj,ch);
				}*/

		}
		/*ACIDUS 2003 il Draagdim non ha lag quando usa il find food*/
		if(GET_RACE(ch) == RACE_DRAAGDIM) {
			WAIT_STATE(ch, PULSE_VIOLENCE*1);
		}
		else {
			WAIT_STATE(ch, PULSE_VIOLENCE*3);
		}

	} /* ^ had the skill */
	else { /* didn't have the skill... */
		act("You search around for some edibles but failed to find anything.",
			TRUE, ch, 0, 0, TO_CHAR);
		act("$n searches and searches for something to eat but comes up empty.",
			TRUE, ch, 0, 0, TO_ROOM);
	}
}

ACTION_FUNC(do_find_food_old) {
	int r_num,percent=0;
	struct obj_data* obj;

	if(!ch->skills) {
		return;
	}

	if(ch->skills[SKILL_FIND_FOOD].learned <=0) {
		send_to_char("You search blindly for anything, but fail.\n\r.",ch);
		return;
	}

	if(!OUTSIDE(ch)) {
		send_to_char("You need to be outside.\n\r",ch);
		return;
	}

	percent = number(1,101); /* 101% is a complete failure */

	if(ch->skills && ch->skills[SKILL_FIND_FOOD].learned &&
			GET_POS(ch) > POSITION_SITTING) {
		if(percent > ch->skills[SKILL_FIND_FOOD].learned) {
			/* failed */
			act("You search around for some edibles but failed to find anything.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n searches and searches for something to eat but comes up empty.",
				TRUE, ch, 0, 0, TO_ROOM);
		}
		else {
			/* made it */
			act("You search around for some edibles and managed to find some roots and berries.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n searches the area for something to eat and manages to find something.",
				TRUE, ch, 0, 0, TO_ROOM);
			if((r_num = real_object(FOUND_FOOD)) >= 0) {
				obj = read_object(r_num, REAL);
				obj_to_char(obj,ch);
			}
		}
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
	} /* ^ had the skill */
	else { /* didn't have the skill... */
		act("You search around for some edibles but failed to find anything.",
			TRUE, ch, 0, 0, TO_CHAR);
		act("$n searches and searches for something to eat but comes up empty.",
			TRUE, ch, 0, 0, TO_ROOM);
	}
}



ACTION_FUNC(do_find_water) {
	int r_num,percent=0;
	struct obj_data* obj;

	if(!ch->skills) {
		return;
	}

	if(ch->skills[SKILL_FIND_WATER].learned <=0) {
		send_to_char("You search blindly for anything, but fail.\n\r.",ch);
		return;
	}


	if(!OUTSIDE(ch)) {
		send_to_char("You need to be outside.\n\r",ch);
		return;
	}

	percent = number(1,101); /* 101% is a complete failure */

	if(ch->skills && ch->skills[SKILL_FIND_WATER].learned &&
			GET_POS(ch) > POSITION_SITTING) {
		if(percent > ch->skills[SKILL_FIND_WATER].learned) {
			/* failed */
			act("You search around for stream or puddle of water but failed to find anything.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n searches and searches for something to drink but comes up empty.",
				TRUE, ch, 0, 0, TO_ROOM);
		}
		else {
			/* made it */
			act("You search around and find enough water to fill a water cup.",
				TRUE, ch, 0, 0, TO_CHAR);
			act("$n searches the area for something to drink and manages to find a small amount of water.",
				TRUE, ch, 0, 0, TO_ROOM);
			if((r_num = real_object(FOUND_WATER)) >= 0) {
				obj = read_object(r_num, REAL);
				obj_to_char(obj,ch);
			}
		}
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
	} /* ^ had the skill */
	else { /* didn't have the skill... */
		act("You search around for stream or puddle of water but failed to find anything.",
			TRUE, ch, 0, 0, TO_CHAR);
		act("$n searches and searches for something to drink but comes up empty.",
			TRUE, ch, 0, 0, TO_ROOM);
	}
}

ACTION_FUNC(do_find_traps) {
	if(!ch->skills) {
		return;
	}

	if(!IS_PC(ch)) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_THIEF)) {
			send_to_char("What do you think you are?!?\n\r",ch);
			return;
		}

	if(MOUNTED(ch)) {
		send_to_char("Yeah... right... while mounted\n\r", ch);
		return;
	}

	send_to_char("You are already on the look out for those silly.\n\r",ch);
}


ACTION_FUNC(do_find) {
	char findwhat[MAX_INPUT_LENGTH];

	if(!ch->skills) {
		return;
	}

	arg = one_argument(arg,findwhat); /* ACK! find water, call that function! */

	if(!strcmp(findwhat,"water")) {
		do_find_water(ch,arg,cmd);
	}
	else if(!strcmp(findwhat,"food")) {
		do_find_food(ch,arg,cmd);
	}
	else if(!strcmp(findwhat,"traps")) {
		do_find_traps(ch,arg,cmd);
	}
	else {
		send_to_char("Find what?!?!?\n\r",ch);
	}
}

/* Danno Tuono ad area di bellow a scaglioni di livello: i monoclasse hanno
 * un bonus fisso piu' alto dei multiclasse (stessi dadi). */
namespace {

struct BellowDamageTier {
	int max_level;
	int num_dice;
	int die_size;
	int mono_bonus;
	int multi_bonus;
};

constexpr BellowDamageTier kBellowDamageTiers[] = {
	{10, 1, 6,  4,  0},
	{20, 2, 6,  8,  4},
	{30, 3, 6, 15,  8},
	{40, 4, 8, 20, 15},
	{50, 5, 8, 30, 20},
	{99, 6, 8, 40, 30},
};

int bellow_base_damage(int level, bool is_mono) {
	for(const auto& tier : kBellowDamageTiers) {
		if(level <= tier.max_level) {
			return dice(tier.num_dice, tier.die_size) +
				(is_mono ? tier.mono_bonus : tier.multi_bonus);
		}
	}
	const auto& last = kBellowDamageTiers[5];
	return dice(last.num_dice, last.die_size) +
		(is_mono ? last.mono_bonus : last.multi_bonus);
}

} // namespace

ACTION_FUNC(do_bellow) {
	constexpr int kBellowManaCost = 15;

	if(ch == nullptr || ch->skills == nullptr) {
		return;
	}

	const bool is_pc_like = IS_PC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF);
	if(is_pc_like && !HasClass(ch, CLASS_BARBARIAN) && !HasClass(ch, CLASS_WARRIOR)) {
		send_to_char("Chi credi di essere, un guerriero o un barbaro?\n\r", ch);
		return;
	}

	if(check_peaceful(ch, "Non in questo luogo di pace.\n\r")) {
		return;
	}

	if(check_soundproof(ch)) {
		send_to_char("Non riesci a spezzare la barriera di silenzio in questo luogo.\n\r", ch);
		return;
	}

	if(GET_MANA(ch) < kBellowManaCost) {
		send_to_char("Non hai abbastanza energia per lanciare un urlo.\n\r", ch);
		return;
	}

	room_data* room = real_roomp(ch->in_room);
	if(room == nullptr) {
		return;
	}

	/* Blocco minimo (do_bellow): intoccabili saltati; se restano solo loro, niente tiro ne' mana. */
	bool area_skipped = false;
	bool any_target = false;
	for(char_data* v = room->people; v != nullptr; v = v->next_in_room) {
		if(v == ch || in_group(ch, v)) {
			continue;
		}
		if(area_target_untouchable(ch, v)) {
			area_skipped = true;
		}
		else {
			any_target = true;
		}
	}
	if(area_skipped && !any_target) {
		area_skip_notice(ch, true);
		area_no_target_notice(ch);
		return;
	}

	const int learned = ch->skills[SKILL_BELLOW].learned;
	if(learned <= 0 || number(1, 101) >= learned) {
		send_to_char("Emetti solo un verso strozzato!\n\r", ch);
		act("$n tenta di lanciare un urlo ma emette solo un verso strozzato, arrossendo.", false, ch, nullptr, nullptr, TO_ROOM);
		LearnFromMistake(ch, SKILL_BELLOW, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
		return;
	}

	GET_MANA(ch) -= kBellowManaCost;
	alter_mana(ch, 0);
	send_to_char("Lanci un urlo possente che fa tremare le ossa!\n\r", ch);
	act("$n lancia un urlo possente che ti fa tremare le ossa.", false, ch, nullptr, nullptr, TO_ROOM);

	int bellow_lv = is_pc_like ? std::max(GET_LEVEL(ch, BARBARIAN_LEVEL_IND),
										  GET_LEVEL(ch, WARRIOR_LEVEL_IND)) : 0;
	if(bellow_lv <= 0) {
		bellow_lv = GetMaxLevel(ch);
	}
	const bool is_mono = is_pc_like ? (HowManyClasses(ch) == 1) : true;
	const int caster_max_lv = GetMaxLevel(ch);

	for(char_data* vict = room->people, *next = nullptr; vict != nullptr; vict = next) {
		next = vict->next_in_room;
		if(vict == ch || in_group(ch, vict) || IS_IMMORTAL(vict) || area_target_untouchable(ch, vict)) {
			continue;
		}

		/* Un solo TS per bersaglio: dimezza il danno e decide stun/paura. */
		const bool saved = saves_spell(vict, SAVING_PARA);
		int dam = bellow_base_damage(bellow_lv, is_mono);
		if(saved) {
			dam /= 2;
		}

		const DamageResult res = damage(ch, vict, dam, SKILL_BELLOW, 5);
		if(res == SubjectDead) {
			break;
		}
		if(res == VictimDead || vict->in_room != ch->in_room || GET_POS(vict) <= POSITION_DEAD) {
			continue;
		}

		if(GetMaxLevel(vict) - 3 <= caster_max_lv && !saved) {
			if(caster_max_lv + number(1, 40) > 70) {
				act("Hai stordito $N con il tuo urlo!", true, ch, nullptr, vict, TO_CHAR);
				act("$n stordisce $N con un urlo assordante!", false, ch, nullptr, vict, TO_ROOM);
				phase_boss_try_set_pos(vict, POSITION_STUNNED);
				AddFeared(vict, ch);
			}
			else {
				act("Hai terrorizzato $N con il tuo urlo!", true, ch, nullptr, vict, TO_CHAR);
				act("$n terrorizza $N con un urlo assordante!", false, ch, nullptr, vict, TO_ROOM);
				do_flee(vict, "", 0);
				AddFeared(vict, ch);
			}
		}
		else {
			AddHated(vict, ch);
			set_fighting(vict, ch);
		}
	}

	area_skip_notice(ch, area_skipped);
	WAIT_STATE(ch, PULSE_VIOLENCE * 3);
}

/* ranger skill */
ACTION_FUNC(do_carve) {
	char arg1[MAX_STRING_LENGTH];
	char arg2[MAX_STRING_LENGTH];
	char buffer[MAX_STRING_LENGTH];
	struct obj_data* corpse;
	struct obj_data* food;
	int i,r_num;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_RANGER)) {
			send_to_char("Hum, you wonder how you would do this...\n\r",ch);
			return;
		}

	if(!ch->skills[SKILL_RATION].learned)    {
		send_to_char("Best leave the carving to the skilled.\n\r",ch);
		return;
	}

	const auto corpseToken = chop_argument(arg, sizeof(arg1) - 1, sizeof(arg2) - 1).first;
	corpse=get_obj_in_list_vis(ch, corpseToken.c_str(), (real_roomp(ch->in_room)->contents));

	if(!corpse)  {
		send_to_char("That's not here.\n\r",ch);
		return;
	}

	if(!IS_CORPSE(corpse)) {
		send_to_char("You can't carve that!\n\r",ch);
		return;
	}

	if(corpse->obj_flags.weight<70)    {
		send_to_char("There is no good meat left on it.\n\r",ch);
		return;
	}


	if((GET_MANA(ch) < 10) && GetMaxLevel(ch) < IMMORTALE)    {
		send_to_char("You don't have the concentration to do this.\n\r",ch);
		return;
	}


	if(ch->skills[SKILL_RATION].learned < dice(1,101)) {
		send_to_char("You can't seem to locate the choicest parts of the corpse.\n\r",ch);
		GET_MANA(ch) -= 5;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_RATION, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}

	act("$n carves up the $p and creates a healthy ration.",FALSE,ch,corpse,0,TO_ROOM);
	send_to_char("You carve up a fat ration.\n\r",ch);

	if((r_num = real_object(FOUND_FOOD)) >= 0) {
		food = read_object(r_num, REAL);
		food->name= (char*)strdup("ration slice filet food");
		sprintf(buffer,"a Ration of %s",corpse->short_description+10);
		food->short_description= (char*)strdup(buffer);
		food->action_description= (char*)strdup(buffer);
		std::snprintf(arg2, MAX_STRING_LENGTH, "%.20440s is lying on the ground.", buffer);
		food->description= (char*)strdup(arg2);
		corpse->obj_flags.weight=corpse->obj_flags.weight-50;
		i=number(1,6);
		if(i==6) {
			food->obj_flags.value[3]=1;
		}
		obj_to_room(food,ch->in_room);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);

        if(HasClass(ch, CLASS_RANGER) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_RANGER_3] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_RANGER_3] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_RANGER_3, CLASS_ACHIE);
        }
	} /* we got the numerb of the item... */

}

ACTION_FUNC(do_doorway) {
	char target_name[140];
	struct char_data* target;
	int location;
	struct room_data* rp;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI) && !IS_IMMORTAL(ch) && !IS_PRINCE(ch)) {
			send_to_char("Your mind is not developed enough to do this\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(BlockInstanceTravelSelf(ch, ch->in_room)) {
		return;
	}

	if(!ch->skills[SKILL_DOORWAY].learned) {
		send_to_char("You have not trained your mind to do this\n\r",ch);
		return;
	}

	only_argument(arg,target_name);
	if(!(target=get_char_vis_world(ch,target_name,NULL))) {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

	location = target->in_room;
	rp = real_roomp(location);

	if(GetMaxLevel(target) > MAX_MORT || !rp) {
		send_to_char("Your mind is not yet strong enough.\n\r", ch);
		return;
	}

	if(BlockInstanceTravelOther(ch, location)) {
		return;
	}

	if(ROOM_NO_PSI_RELOCATE(rp)) {
		send_to_char("Your mind is not yet strong enough.\n\r", ch);
		return;
	}

	if(IS_SET(SystemFlags,SYS_NOPORTAL)) {
		send_to_char("The planes are fuzzy, you cannot portal!\n",ch);
		return;
	}

	if(BlockOffPmpTravel(ch, ch->in_room, false, true)) {
		return;
	}

	if(BlockOffPmpTravel(ch, target->in_room, true, true)) {
		return;
	}

    if(!IS_PC(target) && affected_by_spell(target,STATUS_QUEST)) {
        send_to_char("Non si bara ;)\n\r", ch);
        return;
    }

	if(GetMaxLevel(target)>=IMMORTALE) {
		send_to_char("You mind does not have the power to doorway to this person\n\r",ch);
		return;
	}
	/* Added for pkillers Gaia 2001 */
	if(IS_AFFECTED2((IS_POLY(ch)) ? ch->desc->original : ch, AFF2_PKILLER) &&  // SALVO controllo sul pkiller
			rp->room_flags&PEACEFUL)  {
		send_to_char("Your mind get confused and cannot envision your target any more. \n\r", ch);
		return;
	}
	if((GET_MANA(ch) < 20) && GetMaxLevel(ch) <= PRINCIPE) {  // SALVO mana negativa solo agli immortali
		send_to_char("You have a headache. Better rest before you try this again.\n\r",ch);
		return;
	}
	else if(dice(1,101) > ch->skills[SKILL_DOORWAY].learned) {
		send_to_char("You cannot open a portal at this time.\n\r", ch);
		act("$n seems to briefly disappear, then returns!",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch)-=10;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_DOORWAY, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}
	else {
		GET_MANA(ch)-=20;
		alter_mana(ch,0);
		send_to_char("You close your eyes and open a portal and quickly step through.\n\r",ch);
		act("$n closes $s eyes and a shimmering portal appears!\n\r",FALSE,ch,0,0,TO_ROOM);
		act("$n steps through the portal and the portal dissapears!\n\r",FALSE,ch,0,0,TO_ROOM);
		char_from_room(ch);
		char_to_room(ch, location);
		act("A portal appears before you and $n steps through!",FALSE,ch,0,0,TO_ROOM);
		Alarmud::QuestNoteTransportUsed(ch);
		do_look(ch, "",15);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);

        if(HasClass(ch, CLASS_PSI) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PSI_1] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_PSI_1] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_PSI_1, CLASS_ACHIE);
        }
	}
}


ACTION_FUNC(do_psi_portal) {
	char target_name[140];
	struct char_data* target;
	struct char_data* follower;
	struct char_data* leader;
	struct follow_type* f_list;
	int location;
	int check=0;
	struct room_data* rp;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI) && !IS_IMMORTAL(ch)) {
			send_to_char("Your mind is not developed enough to do this.\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(BlockInstanceTravelSelf(ch, ch->in_room)) {
		return;
	}

	if(ROOM_NO_PSI_RELOCATE(real_roomp(ch->in_room))) {
		send_to_char("Arcane magics prevent you from opening a portal here.\n\r", ch);
		return;
	}

	if(!ch->skills[SKILL_PORTAL].learned) {
		send_to_char("You have not trained your mind to do this.\n\r",ch);
		return;
	}

	only_argument(arg,target_name);
	if(!(target=get_char_vis_world(ch,target_name,NULL))) {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

	location = target->in_room;
	rp = real_roomp(location);
	if(GetMaxLevel(target) > MAX_MORT || !rp) {
		send_to_char("You cannot penetrate the auras surrounding that person.\n\r", ch);
		return;
	}

	if(BlockInstanceTravelOther(ch, location)) {
		return;
	}

	if(ROOM_NO_PSI_RELOCATE(rp)) {
		send_to_char("You cannot penetrate the auras surrounding that person.\n\r", ch);
		return;
	}

	if(IS_SET(SystemFlags,SYS_NOPORTAL)) {
		send_to_char("The planes are fuzzy, you cannot portal!\n",ch);
		return;
	}

	if(BlockOffPmpTravel(ch, ch->in_room, false, true)) {
		return;
	}

	if(BlockOffPmpTravel(ch, target->in_room, true, true)) {
		return;
	}

    if(!IS_PC(target) && affected_by_spell(target,STATUS_QUEST)) {
        send_to_char("Non si bara! ;)\n\r", ch);
        return;
    }

	/* Added for Pkillers Gaia 2001 */
	if(IS_AFFECTED2((IS_POLY(ch)) ? ch->desc->original : ch, AFF2_PKILLER) &&  // SALVO controllo pkiller
			IS_SET(rp->room_flags, PEACEFUL))  {
		send_to_char("Your mind get confused and cannot envision your target anymore. \n\r", ch);
		return;
	}

	if((GET_MANA(ch) < 75) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You have a headache. Better rest before you try this again.\n\r",ch);
		return;
	}
	else if(dice(1,101) > ch->skills[SKILL_PORTAL].learned) {
		send_to_char("You fail to open a portal at this time.\n\r", ch);
		act("$n briefly summons a portal, then curses as it disappears.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch)-=37;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_PORTAL, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}
	else {
		GET_MANA(ch)-=75;
		alter_mana(ch,0);
		send_to_char("You close your eyes and open a portal and quickly step through.\n\r",ch);
		act("$n closes their eyes and a shimmering portal appears!",FALSE,ch,0,0,TO_ROOM);
		act("A portal appears before you!",FALSE,target,0,0,TO_ROOM);
		Alarmud::QuestNoteTransportUsed(ch);
		leader=ch->master;
		if(!leader) {
			leader=ch;
			check=1;
		}
		/* leader goes first, otherwise we miss them */
		if(leader!=ch &&
				(!leader->specials.fighting) &&
				(IS_AFFECTED(leader,AFF_GROUP)) &&
				(IS_PC(leader) || IS_SET(leader->specials.act,ACT_POLYSELF))) {
			act("$n steps through the portal and disappears!",FALSE,leader,0,0,TO_ROOM);
			send_to_char("You step through the shimmering portal.\n\r",leader);
			char_from_room(leader);
			char_to_room(leader,location);
			act("$n steps out of a portal before you!",FALSE,leader,0,0,TO_ROOM);
			do_look(leader,"",15);
		}

		for(f_list = leader->followers; f_list ; f_list = f_list->next) {
			if(!f_list) {
				mudlog(LOG_SYSERR, "logic error in portal follower loop");
				return;
			}
			follower = f_list->follower;
			if(!follower) {
				mudlog(LOG_SYSERR, "pointer error in portal follower loop");
				return;
			}

			if((follower)&&
					(follower->in_room==ch->in_room)&&
					(follower!=ch) &&
					(!follower->specials.fighting) &&
					(IS_PC(follower)||IS_SET(follower->specials.act,ACT_POLYSELF)) &&
					IS_AFFECTED(follower,AFF_GROUP) &&
					/* Added for Pkillers Gaia 2001 */
					!(IS_AFFECTED2((IS_POLY(ch)) ? ch->desc->original : ch, AFF2_PKILLER) &&  // SALVO controllo pkiller
					  IS_SET(rp->room_flags, PEACEFUL))) {
				act("$n steps through the portal and disappears!",FALSE,follower,0,0,TO_ROOM);
				send_to_char("You step through the shimmering portal.\n\r",follower);
				char_from_room(follower);
				char_to_room(follower,location);
				act("$n steps out of a portal before you!",FALSE,follower,0,0,TO_ROOM);
				do_look(follower,"",15);
			}

		}                       /* end follower list.. */

		if(check==1) { /* ch was leader */
			send_to_char("Now that all your comrades are through, you follow them and close the portal.\n\r",ch);
		}
		act("$n steps into the portal just before it disappears.",FALSE,ch,0,0,TO_ROOM);
		char_from_room(ch);
		char_to_room(ch,location);
		do_look(ch, "",15);
		act("$n appears out of the portal as it disappears!",FALSE,ch,0,0,TO_ROOM);

		WAIT_STATE(ch, PULSE_VIOLENCE*3);
	}

}





ACTION_FUNC(do_mindsummon) {
	char target_name[MAX_INPUT_LENGTH];
	struct char_data* target;
	int location;
	struct room_data* rp;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI) && !IS_IMMORTAL(ch)) {
			send_to_char("Your mind is not developed enough to do this\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(BlockInstanceTravelSelf(ch, ch->in_room)) {
		return;
	}

	if(ROOM_NO_PSI_RELOCATE(real_roomp(ch->in_room))) {
		send_to_char("Arcane magics prevent you from summoning here.\n\r", ch);
		return;
	}

	if(!ch->skills[SKILL_SUMMON].learned) {
		send_to_char("You have not trained your mind to do this\n\r",ch);
		return;
	}

	only_argument(arg,target_name);
	if(!(target=get_char_vis_world(ch,target_name,NULL)))   {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

    if(!IS_PC(target) && affected_by_spell(target,STATUS_QUEST)) {
        act("Non si bara! ;)\n\r", FALSE, ch, 0, ch, TO_CHAR);
        return;
    }

	if(target==ch)   {
		send_to_char("You're already in the room with yourself!\n\r",ch);
		return;
	}

	location = target->in_room;
	rp = real_roomp(location);
	if(!rp) {
		send_to_char("Your mind cannot seem to locate this individual.\n\r", ch);
		return;
	}

	if(BlockInstanceTravelOther(ch, location)) {
		return;
	}

	if(ROOM_NO_PSI_RELOCATE(rp)) {
		send_to_char("Your mind cannot seem to locate this individual.\n\r", ch);
		return;
	}

	if(IS_SET(SystemFlags,SYS_NOSUMMON)) {
		send_to_char("A mistical fog blocks your attemps!\n",ch);
		return;
	}

	if(BlockOffPmpTravel(ch, ch->in_room, false, true)) {
		return;
	}

	if(BlockOffPmpTravel(ch, target->in_room, true, true)) {
		return;
	}

	location = target->in_room;
	rp = real_roomp(location);
	if(!rp || rp->sector_type == SECT_AIR ||
			rp->sector_type == SECT_WATER_SWIM) {
		send_to_char("You cannot seem to focus on the target.\n\r",ch);
		return;
	}


	location = ch->in_room;
	rp = real_roomp(location);
	if(BlockInstanceTravelSelf(ch, rp)) {
		return;
	}

	if(!rp || ROOM_NO_PSI_RELOCATE(rp)) {
		send_to_char("Arcane magics prevent you from summoning here.\n\r", ch);
		return;
	}

	location = ch->in_room;
	rp = real_roomp(location);
	if(!rp || rp->sector_type == SECT_AIR
			|| rp->sector_type == SECT_WATER_SWIM) {
		send_to_char("You cannot seem to focus correctly here.\n\r",ch);
		return;
	}

	/* we check hps on mobs summons */

	if(!IS_SET(target->specials.act,ACT_POLYSELF) && !IS_PC(target))  {
		if(GetMaxLevel(target) > MAX_MORT || GET_MAX_HIT(target) > GET_HIT(ch)) {
			send_to_char("Your mind is not yet strong enough to summon this individual.\n\r", ch);
			return;
		}
	}
	else                           /* pc's we summon without HPS check */
		if(GetMaxLevel(target) > MAX_MORT) {
			send_to_char("Your mind is not yet strong enough to summon this individual.\n\r", ch);
			return;
		}

	if(CanFightEachOther(ch,target))
		if(saves_spell(target, SAVING_SPELL) &&
				(GetMaxLevel(ch)-GetMaxLevel(target)+number(1,100))>20) {
			act("You failed to summon $N!",FALSE,ch,0,target,TO_CHAR);
			act("$n tried to summon you!",FALSE,ch,0,target,TO_VICT);
			return;
		}


	if((GET_MANA(ch) < 30) && GetMaxLevel(ch) < IMMORTALE)    {
		send_to_char("You have a headache. Better rest before you try this again.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_SUMMON].learned < dice(1,101) || target->specials.fighting)   {
		send_to_char("You have failed to open the portal to summon this individual.\n\r",ch);
		act("$n seems to think really hard then gasps in anger.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch) -= 15;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_SUMMON, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}


	GET_MANA(ch) -=30;
	alter_mana(ch,0);

	if(saves_spell(target,SAVING_SPELL) && IS_NPC(target)) {
		act("$N resists your attempt to summon!",FALSE,ch,0,target,TO_CHAR);
		return;
	}

	act("You open a portal and bring forth $N!",FALSE,ch,0,target,TO_CHAR);
	const long long summon_level_gap = static_cast<long long>(GetMaxLevel(ch)) + 2LL;
	if(static_cast<long long>(GetMaxLevel(target)) < summon_level_gap && !IS_PC(target)) {
		send_to_char("Their head is reeling. Give them a moment to recover.\n\r",ch);
	}
	act("$n disappears in a shimmering wave of light!",TRUE,target,0,0,TO_ROOM);

	if(IS_PC(target)) {
		act("You are summoned by $n!",TRUE,ch,0,target,TO_VICT);
	}

	char_from_room(target);
	char_to_room(target,ch->in_room);

	act("$n summons $N from nowhere!",TRUE,ch,0,target,TO_NOTVICT);

	if(static_cast<long long>(GetMaxLevel(target)) < summon_level_gap && !IS_PC(target))  {
		act("$N is lying on the ground stunned!",TRUE,ch,0,target,TO_ROOM);
		target->specials.position = POSITION_STUNNED;
	}

	WAIT_STATE(ch, PULSE_VIOLENCE*4);
}

/**
* Flyp 20180128 --> immolation, ovvero canibaliaze modificato per i demoni
**/
ACTION_FUNC(do_immolation) {
	long hit_points,mana_points;  /* hit_points has to be long for storage */
	char number[80];  /* NOTE: the argument function returns FULL argument */
	/* if u just allocate 10 char it will overrun! */
	/* if the argument returns something > 10 char */
	int count;
	bool num_found=TRUE;

	if(!IS_IMMORTAL(ch))
	{
		if(GET_RACE(ch) != RACE_DEMON || !ch->skills[SKILL_IMMOLATION].learned) {
			send_to_char("Ma se non hai neanche le corna...", ch);
			return;
		}
	}

	/**
	* Per ora commento, ma potrebbe servire il controllo sulla classe
	if (!HasClass(ch,CLASS_MAGIC_USER))
	{
	  send_to_char ("You don't have any kind of control over your body like that!\n\r",ch);
	  return;
	}
	**/

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	only_argument(arg,number);

	if(!*number)
	{
		send_to_char("Ok, ma quanto?\n\r",ch);
		return;
	}

	/* polax version of number validation */
	/* NOTE: i changed num_found to be initially TRUE */

	for(count=0; num_found && (count < 9) && (number[count] != '\0'); count++) {
		if((number[count] < '0') || (number[count] > '9')) {  /* leading zero is ok */
			num_found = FALSE;
		}
	}

	/* polax modification ends */

#if 0
	for(count=0; (!num_found) && (count<9); count++)
		if((number[count]>='1') && (number[count]<='9')) {
			num_found=TRUE;
		}
#endif

	if(!num_found) {
		send_to_char("How many life do you want to immolate?\n\r",ch);
		return;
	}
	else {
		number[count] = '\0';    /* forced the string to be proper length */
	}

	sscanf(number,"%ld",&hit_points);   /* long int conversion */
	mudlog(LOG_SYSERR, "read [%i] hit points to sacrifice", hit_points);

	if((hit_points <1) || (hit_points > 65535)) {
		/* bug fix? */
		send_to_char("You cannot immolate such amount of life!.\n\r",ch);
		return;
	}

	// Check position: only standing or fighting.
	// demons has leech, so don't be too generous with them!
	switch(GET_POS(ch)) {
	case POSITION_STANDING:
		mana_points = hit_points;
		break;
	case POSITION_FIGHTING:
		mana_points = hit_points/2;
		break;
	default:
		send_to_char("You need to be standing and maybe fighting to do this!",ch);
		break;
	}

	mudlog(LOG_SYSERR, "I'll try to conbert to [%i] mana", mana_points);

	if(mana_points <0) {
		send_to_char("You can't do that, You Knob!\n\r",ch);
	}

	const long long min_required_hit = static_cast<long long>(hit_points) + 5LL;
	if(static_cast<long long>(ch->points.hit) < min_required_hit) {
		send_to_char("You don't have enough physical stamina to immolate.\n\r",ch);
		return;
	}

	if((static_cast<long long>(GET_MANA(ch)) + mana_points) > static_cast<long long>(GET_MAX_MANA(ch))) {
		send_to_char("Your mind cannot handle that much extra energy.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_IMMOLATION].learned < dice(1,101)) {
		send_to_char("You try to immolate your stamina but the energy escapes before you can harness it.\n\r",ch);
		act("$n yelps in pain.",FALSE,ch,0,0,TO_ROOM);
		GET_HIT(ch) -= hit_points;
		alter_hit(ch,0);
		update_pos(ch);
		if(GET_POS(ch)==POSITION_DEAD) {
			die(ch,SKILL_IMMOLATION, NULL);
		}
		LearnFromMistake(ch, SKILL_IMMOLATION, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}

	send_to_char("You sucessfully convert your stamina to Mental power.\n\r",ch);
	act("$n briefly is surrounded by a red aura.",FALSE,ch,0,0,TO_ROOM);
	GET_HIT(ch) -= hit_points;
	alter_hit(ch,0);
	GET_MANA(ch) += mana_points;
	alter_mana(ch,0);

	update_pos(ch);
	if(GET_POS(ch)==POSITION_DEAD) {
		die(ch,SKILL_IMMOLATION, NULL);
	}

	WAIT_STATE(ch, PULSE_VIOLENCE*1);
}


/** Flyp **/


ACTION_FUNC(do_canibalize) {
	long hit_points,mana_points;  /* hit_points has to be long for storage */
	char number[80];  /* NOTE: the argument function returns FULL argument */
	/* if u just allocate 10 char it will overrun! */
	/* if the argument returns something > 10 char */
	int count;
	bool num_found=TRUE;

	if(!ch->skills) {
		return;
	}


	if(!HasClass(ch,CLASS_PSI) ||!ch->skills[SKILL_CANIBALIZE].learned) {
		send_to_char("You don't have any kind of control over your body like that!\n\r",ch);
		return;
	}


	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	only_argument(arg,number);

	if(!*number)
	{
		send_to_char("Ok, ma quanto?\n\r",ch);
		return;
	}

	/* polax version of number validation */
	/* NOTE: i changed num_found to be initially TRUE */

	for(count=0; num_found && (count < 9) && (number[count] != '\0'); count++) {
		if((number[count] < '0') || (number[count] > '9')) {  /* leading zero is ok */
			num_found = FALSE;
		}
	}

	/* polax modification ends */

#if 0
	for(count=0; (!num_found) && (count<9); count++)
		if((number[count]>='1') && (number[count]<='9')) {
			num_found=TRUE;
		}
#endif

	if(!num_found) {
		send_to_char("Please include a number after the command.\n\r",ch);
		return;
	}
	else {
		number[count] = '\0';    /* forced the string to be proper length */
	}

	sscanf(number,"%ld",&hit_points);   /* long int conversion */

	if((hit_points <1) || (hit_points > 65535)) {
		/* bug fix? */
		send_to_char("Invalid number to canibalize.\n\r",ch);
		return;
	}

	mana_points = (hit_points * 2);

	/* Added by GAIA for CANIBALIZE of PRiNCES  */
	if(IS_PRINCE(ch)) {
		mana_points = (hit_points * 3);
	}
	if(mana_points <0) {
		send_to_char("You can't do that, You Knob!\n\r",ch);
	}

	const long long min_required_hit = static_cast<long long>(hit_points) + 5LL;
	if(static_cast<long long>(ch->points.hit) < min_required_hit) {
		send_to_char("You don't have enough physical stamina to canibalize.\n\r",ch);
		return;
	}

	if((static_cast<long long>(GET_MANA(ch)) + mana_points) > static_cast<long long>(GET_MAX_MANA(ch))) {
		send_to_char("Your mind cannot handle that much extra energy.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_CANIBALIZE].learned < dice(1,101)) {
		send_to_char("You try to canibalize your stamina but the energy escapes before you can harness it.\n\r",ch);
		act("$n yelps in pain.",FALSE,ch,0,0,TO_ROOM);
		GET_HIT(ch) -= hit_points;
		alter_hit(ch,0);
		update_pos(ch);
		if(GET_POS(ch)==POSITION_DEAD) {
			die(ch,SKILL_CANIBALIZE, NULL);
		}
		LearnFromMistake(ch, SKILL_CANIBALIZE, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}

	send_to_char("You sucessfully convert your stamina to Mental power.\n\r",ch);
	act("$n briefly is surrounded by a red aura.",FALSE,ch,0,0,TO_ROOM);
	GET_HIT(ch) -= hit_points;
	alter_hit(ch,0);
	GET_MANA(ch) += mana_points;
	alter_mana(ch,0);

	update_pos(ch);
	if(GET_POS(ch)==POSITION_DEAD) {
		die(ch,SKILL_CANIBALIZE, NULL);
	}

	WAIT_STATE(ch, PULSE_VIOLENCE*3);
}

ACTION_FUNC(do_flame_shroud) {
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You couldn't even light a match!\n\r",ch);
			return;
		}


	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_FLAME_SHROUD].learned)) {
		send_to_char("You haven't studied your psycokinetics.\n\r",ch);
		return;
	}
	if(affected_by_spell(ch,SPELL_FIRESHIELD)) {
		send_to_char("You're already surrounded with flames.\n\r",ch);
		return;
	}
	if(GET_MANA(ch) < 40 && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You'll need more psycic energy to attempt this.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_FLAME_SHROUD].learned < dice(1,101)) {
		send_to_char("You failed and barely avoided buring yourself.\n\r",ch);
		act("$n pats at a small flame on $s arm.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch) -= 20;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_FLAME_SHROUD, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}

	send_to_char("You summon a flaming aura to deter attackers.\n\r",ch);
	act("$n summons a flaming aura that surrounds $mself.",TRUE,ch,0,0,TO_ROOM);
	GET_MANA(ch) -= 40;
	alter_mana(ch,0);

	/* I do not use spell_fireshield because I want psi's shield to last longer */

	af.type       = SPELL_FIRESHIELD;
	af.duration   = GET_LEVEL(ch,PSI_LEVEL_IND)/5+10;
	af.modifier   = 0;
	af.location   = 0;
	af.bitvector  = AFF_FIRESHIELD;
	affect_to_char(ch,&af);

	WAIT_STATE(ch, PULSE_VIOLENCE*2);
}

ACTION_FUNC(do_aura_sight) {
	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You better find a mage or cleric.\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_AURA_SIGHT].learned)) {
		send_to_char("You haven't leanred how to detect auras yet.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SPELL_DETECT_EVIL|SPELL_DETECT_MAGIC)) {
		send_to_char("You already have partial aura sight.\n\r",ch);
		return;
	}

	if(GET_MANA(ch) < 40)   {
		send_to_char("You lack the energy to convert auras to visible light.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_AURA_SIGHT].learned < dice(1,101))   {
		send_to_char("You try to detect the auras around you but you fail.\n\r",ch);
		act("$n blinks $s eyes then sighs.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch) -= 20;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_AURA_SIGHT, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}

	GET_MANA(ch) -= 40;
	alter_mana(ch,0);

	spell_detect_evil(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);
	spell_detect_magic(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);

	WAIT_STATE(ch, PULSE_VIOLENCE*3);
}



ACTION_FUNC(do_great_sight) {
	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You need a cleric or mage for better sight.\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_GREAT_SIGHT].learned)) {
		send_to_char("You haven't learned to enhance your sight yet.\n\r",ch);
		return;
	}

	const bool has_detinv = affected_by_spell(ch, SPELL_DETECT_INVISIBLE) || IS_AFFECTED(ch, AFF_DETECT_INVISIBLE);
	const bool has_sense = affected_by_spell(ch, SPELL_SENSE_LIFE) || IS_AFFECTED(ch, AFF_SENSE_LIFE);
	const bool has_truesight = affected_by_spell(ch, SPELL_TRUE_SIGHT) || IS_AFFECTED(ch, AFF_TRUE_SIGHT);
	if(has_detinv && has_sense && has_truesight) {
		send_to_char("You already have partial great sight.\n\r",ch);
		return;
	}

	if(GET_MANA(ch) < 50)   {
		send_to_char("You haven't got the mental strength to try this.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_GREAT_SIGHT].learned < dice(1,101))   {
		send_to_char("You fail to enhance your sight.\n\r",ch);
		act("$n's eyes flash.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch) -= 25;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_GREAT_SIGHT, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}

	GET_MANA(ch) -= 50;
	alter_mana(ch,0);
	spell_detect_invisibility(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);
	spell_sense_life(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);
	spell_true_seeing(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);
	send_to_char("You succede in enhancing your vision.\n\rThere's so much you've missed.\n\r",ch);

	WAIT_STATE(ch, PULSE_VIOLENCE*2);
}

ACTION_FUNC(do_blast) {
	struct char_data* victim;
	char name[240];
	int potency,level,dam = 0;
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	only_argument(arg,name);

	if(IS_PC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("Non hai il potere della mente!\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Eh? Cos'e'?\n\r",ch);
		return;
	}

	if(ch->specials.fighting) {
		victim = ch->specials.fighting;
	}
	else {
		victim = get_char_room_vis(ch, name);
		if(!victim) {
			send_to_char("Chi e' che vuoi far esplodere esattamente?\n\r",ch);
			return;
		}
	}

	if(victim == ch) {
		send_to_char("Vorresti esplodere? Qualcuno potrebbe dispiacersi!\n\r",ch);
		return;
	}

	if(check_peaceful(ch, "C'e' troppa pace qui per essere violenti.\n\r")) {
		return;
	}

	/* Blocco minimo (do_blast): mortale contro pg immortale = fallimento come il tiro mancato. */
	if(combat_denied_notify(ch, victim, SKILL_PSIONIC_BLAST)) {
		return;
	}
	const bool imm_pc_fail = !IS_IMMORTAL(ch) && victim_is_immortal_pc(victim);
	if(!imm_pc_fail && (GetMaxLevel(victim) >= IMMORTALE || IS_IMMORTAL(victim))) {
		act("$N ignora la tua battuta di spirito!", TRUE, ch, 0, victim, TO_CHAR);
		return;
	}

	if(GET_MANA(ch) < 25 && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("La tua mente non ha abbastanza energia al momento.\n\r",ch);
		return;
	}
	if(imm_pc_fail) {
		immortal_pc_fail_messages(ch, victim, ImmortalPcSkill::PsionicBlast);
		GET_MANA(ch) -= 12;
		alter_mana(ch,0);
		WAIT_STATE(ch, PULSE_VIOLENCE * 2);
		return;
	}

	if(number(1, 101) > ch->skills[ SKILL_PSIONIC_BLAST ].learned) {
		GET_MANA(ch) -= 12;
		alter_mana(ch,0);
		send_to_char("Provi a focalizzare la tua energia, ma ottieni solo "
					 "qualche scintilla!\n\r",ch);
		LearnFromMistake(ch, SKILL_PSIONIC_BLAST, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE * 2);   // blast
		return;
	}

	if(check_nomind(ch, "Non riesci a concentrarti abbastanza in questo "
					"posto.",
					"$n cerca invano di concentrarsi.")) {
		return;
	}

	if(!IS_IMMORTAL(victim)) {
		act("$n focalizza la mente su quella di $N.", TRUE, ch, 0, victim,
			TO_ROOM);
		act("$n strapazza la tua mente come un uovo.", TRUE, ch, 0, victim,
			TO_VICT);
		act("Colpisci la mente di $n con un'esplosione di enegia psionica!",
			FALSE, victim, 0, ch, TO_VICT);
		GET_MANA(ch) -= 25;
		alter_mana(ch,0);
		level = GET_LEVEL(ch, PSI_LEVEL_IND);
		potency = 0;
		if(level>0) {
			potency=1;
		}
		if(level > 1) {
			potency++;
		}
		if(level > 4) {
			potency++;
		}
		if(level > 7) {
			potency++;
		}
		if(level > 10) {
			potency++;
		}
		if(level > 20) {
			potency += 2;
		}
		if(level > 30) {
			potency += 2;
		}
		if(level > 40) {
			potency += 2;
		}
		if(level > 49) {
			potency += 2;
		}
		if(level > 50) {
			potency++ ;
		}
		if(GetMaxLevel(ch) > 57) {
			potency = 17;
		}

		if((potency < 14) && (number(1, 50) < GetMaxLevel(victim))) {
			potency-- ;
		}
		if((potency < 15) && (number(1, 52) < GetMaxLevel(victim))) {
			potency -= 2 ;
		}

		switch(potency) {
		case 0:
			dam=1;
			break;
		case 1:
			dam=number(1,4);
			break;
		case 2:
			dam=number(2,10);
			break;
		case 3:
			dam=number(3,12);
			break;
		case 4:
			dam=number(4,16);
			break;
		case 5:
			dam = 20;
			if(!IS_AFFECTED(ch, AFF_BLIND)) {
				af.type = SPELL_BLINDNESS;
				af.duration = 5;
				af.modifier = -4;
				af.location = APPLY_HITROLL;
				af.bitvector = AFF_BLIND;
				affect_to_char(victim, &af);
				af.location = APPLY_AC;
				af.modifier = 20;
				affect_to_char(victim, &af);
			}
			break;
		case 6:
			dam = 20;
			break;
		case 7:
			dam = 35;
			if(!IS_AFFECTED(ch, AFF_BLIND)) {
				af.type = SPELL_BLINDNESS;
				af.duration = 5;
				af.modifier = -4;
				af.location = APPLY_HITROLL;
				af.bitvector = AFF_BLIND;
				affect_to_char(victim, &af);
				af.location = APPLY_AC;
				af.modifier = 20;
				affect_to_char(victim, &af);
			}
			if(GET_POS(victim) > POSITION_STUNNED) {
				phase_boss_try_set_pos(victim, POSITION_STUNNED);
			}
			break;
		case 8:
			dam = 50;
			break;
		case 9:
			dam = 70;
			if(GET_POS(victim) > POSITION_STUNNED) {
				phase_boss_try_set_pos(victim, POSITION_STUNNED);
			}
			if(GET_HITROLL(victim) > -50) {
				af.type = SKILL_PSIONIC_BLAST;
				af.duration = 5;
				af.modifier = -5;
				af.location = APPLY_HITROLL;
				af.bitvector = 0;
				affect_join(victim, &af, FALSE, FALSE);
			}
			break;
		case 10:
			dam=75;
			break;
		case 11:
			dam=100;
			if(GET_POS(victim) > POSITION_STUNNED) {
				phase_boss_try_set_pos(victim, POSITION_STUNNED);
			}
			if(GET_HITROLL(victim) > -50) {
				af.type = SKILL_PSIONIC_BLAST;
				af.duration = 5;
				af.modifier = -10;
				af.location = APPLY_HITROLL;
				af.bitvector = 0;
				affect_join(victim, &af, FALSE, FALSE);
			}
			break;
		case 12:
			dam = 100;
			if(GET_HITROLL(victim) > -50) {
				af.type = SKILL_PSIONIC_BLAST;
				af.duration = 5;
				af.modifier = -5;
				af.location = APPLY_HITROLL;
				af.bitvector = 0;
				affect_join(victim, &af, FALSE, FALSE);
			}
			break;
		case 13:
			dam = 150;
			if(GET_POS(victim) > POSITION_STUNNED) {
				phase_boss_try_set_pos(victim, POSITION_STUNNED);
			}
			if(!phase_boss_resists_crowd_control(victim) &&
					(!IsImmune(victim, IMM_HOLD)) &&
					(!IS_AFFECTED(victim, AFF_PARALYSIS))) {
				af.type = SPELL_PARALYSIS;
				af.duration = level;
				af.modifier = 0;
				af.location = APPLY_NONE;
				af.bitvector = AFF_PARALYSIS;
				affect_join(victim, &af, FALSE, FALSE);
			}
			break;
		case 14:
		case 15:
		case 16:
		case 17:
            dam = 200;
            if(IS_IMMORTAL(ch) && IS_PC(victim))
                dam = 0;
			if(GET_POS(victim) > POSITION_STUNNED) {
				phase_boss_try_set_pos(victim, POSITION_STUNNED);
			}
			if(!phase_boss_resists_crowd_control(victim)) {
				af.type = SPELL_PARALYSIS;
				af.duration = 100;
				af.modifier = 0;
				af.location = APPLY_NONE;
				af.bitvector = AFF_PARALYSIS;
				affect_join(victim, &af, FALSE, FALSE);
				send_to_char("Il tuo cervello e' stato tramutato in $c0008gelatina$c0007!\n\r",
							 victim);
				act("Hai tramutato il cervello di $N in $c0008gelatina$c0007!", FALSE, ch, 0,
					victim, TO_CHAR);
			}
			break;
		}
	}
	if(damage(ch, victim, dam, SKILL_PSIONIC_BLAST, 5) != SubjectDead) {
		WAIT_STATE(ch, PULSE_VIOLENCE * 2);    // blast
	}

    if(IS_IMMORTAL(ch) && IS_PC(victim))
        stop_fighting(ch);

    if(HasClass(ch, CLASS_PSI) && IS_PC(ch))
    {
        if(IS_POLY(ch))
        {
            ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PSI_2] += 1;
            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
        else
        {
            ch->specials.achievements[CLASS_ACHIE][ACHIE_PSI_2] += 1;
            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                SET_BIT(ch->specials.act, PLR_ACHIE);
        }

        CheckAchie(ch, ACHIE_PSI_2, CLASS_ACHIE);
    }
}

ACTION_FUNC(do_hypnosis) {
	char target_name[MAX_INPUT_LENGTH];
	struct char_data* victim;
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("Non ne sei capace.\n\r", ch);
			return;
		}


	if(affected_by_spell(ch, SPELL_FEEBLEMIND)) {
		send_to_char("Ehmm, cos'e'?\n\r", ch);
		return;
	}

	if(!ch->skills[ SKILL_HYPNOSIS ].learned) {
		send_to_char("Non hai ancora imparato la tecnica giusta.\n\r", ch);
		return;
	}

	if(check_peaceful(ch, "C'e' troppa pace qui per essere violenti.\n\r")) {
		return;
	}


	only_argument(arg, target_name);

	if(!*target_name)
	{
		send_to_char("Chi vorresti ipnotizzare?\n\r",ch);
		return;
	}

	victim = get_char_room_vis(ch, target_name);

	if(!victim) {
		send_to_char("Non c'e' nessuno con quel nome.\n\r", ch);
		return;
	}

	if(victim == ch) {
		send_to_char("Tu fai tutto quello che dirai.\n\r", ch);
		return;
	}

	/* Blocco minimo (do_hypnosis): mortale contro pg immortale = fallimento come il tiro mancato. */
	if(combat_denied_notify(ch, victim, SKILL_HYPNOSIS)) {
		return;
	}
	const bool imm_pc_fail = !IS_IMMORTAL(ch) && victim_is_immortal_pc(victim);
	if(!imm_pc_fail && IS_IMMORTAL(victim)) {
		send_to_char("Pah! Non penserai che questa sia una buona idea?\n\r",
					 ch);
		return;
	}

	if((GET_MANA(ch) < 25)  && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("Hai bisogno di riposo.\n\r", ch);
		return;
	}
	if(imm_pc_fail) {
		immortal_pc_fail_messages(ch, victim, ImmortalPcSkill::Hypnosis);
		GET_MANA(ch) -= 12;
		alter_mana(ch,0);
		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
		return;
	}

	if(circle_follow(victim, ch)) {
		send_to_char("Non puoi farti seguire da chi ti sta gia' seguendo.\n\r",
					 ch);
		return;
	}

	if(victim->tmpabilities.intel < 8) {
		send_to_char("Non sprecare il tuo tempo con questa creatura cosi' "
					 "stupida.\n",ch);
		return;
	}

	if(ch->skills[SKILL_HYPNOSIS].learned < number(1,101)) {
		send_to_char("Il tuo tentativo di ipnosi e' ridicolo.\n\r",ch);
		act("$n guarda negli occhi di $N, $n sembra addormentarsi!", FALSE, ch, 0,
			victim,TO_ROOM);
		GET_MANA(ch) -= 12;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_HYPNOSIS, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}

	/* Steve's easy level check addition */
	if(GetMaxLevel(victim) > GetMaxLevel(ch)) {
		send_to_char("Probabilmente otterrai solo un gran mal di testa.\n\r", ch);
		GET_MANA(ch) -= 12;
		alter_mana(ch,0);
		return;
	}

	if(IS_IMMORTAL(victim)) {
		send_to_char("Non puoi ipnotizzare quella persona.\n\r", ch);
		return;
	}

	if(saves_spell(victim, SAVING_SPELL) ||
			(IS_AFFECTED(victim,AFF_CHARM) && !IS_AFFECTED(ch,AFF_CHARM))) {
		send_to_char("Non riesci ad ipnotizzare quella persona.\n\r", ch);
		GET_MANA(ch) -= 25;
		alter_mana(ch,0);
		FailCharm(victim, ch);
		return;
	}

	GET_MANA(ch) -= 25;
	alter_mana(ch,0);

	act("$n ipnotizza $N!", TRUE, ch, 0, victim, TO_ROOM);
	act("Tu hai ipnotizzato $N!", TRUE, ch, 0, victim, TO_CHAR);
	if(IS_PC(victim)) {
		act("$n ti ha ipnotizzato!", TRUE, ch, 0, victim, TO_VICT);
	}

	add_follower(victim, ch);
	if(IS_SET(victim->specials.act, ACT_AGGRESSIVE)) {
		REMOVE_BIT(victim->specials.act, ACT_AGGRESSIVE);
	}
	if(!IS_SET(victim->specials.act, ACT_SENTINEL)) {
		SET_BIT(victim->specials.act, ACT_SENTINEL);
	}

	af.type = SPELL_CHARM_MONSTER;
	af.duration = 36;
	af.modifier = 0;
	af.location = 0;
	af.bitvector = AFF_CHARM;
	affect_to_char(victim, &af);

	WAIT_STATE(ch, PULSE_VIOLENCE * 3);
}






ACTION_FUNC(do_scry) {
	char target_name[MAX_INPUT_LENGTH];
	struct char_data* target;
	int location,old_location;
	struct room_data* rp;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI) && !IS_IMMORTAL(ch)) {
			send_to_char("Your mind is not developed enough to do this\n\r",ch);
			return;
		}


	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!ch->skills[SKILL_SCRY].learned) {
		send_to_char("You have not trained your mind to do this\n\r",ch);
		return;
	}

	only_argument(arg,target_name);

	if(!*target_name)
	{
		send_to_char("Scry? Who?\n\r",ch);
		return;
	}

	if(!(target=get_char_vis_world(ch,target_name,NULL))) {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

	old_location = ch->in_room;
	location = target->in_room;
	rp = real_roomp(location);

	if(IS_IMMORTAL(target) ||  !rp ||
			IS_SET(rp->room_flags,  PRIVATE | NO_MAGIC)) {
		send_to_char("Your mind is not yet strong enough.\n\r", ch);
		return;
	}


    if(!IS_PC(target) && affected_by_spell(target,STATUS_QUEST)) {

        if(IS_SINGLE(ch)) {
            send_to_char("Forte della tua disciplina mentale tenti l'impossibile...\n\r", ch);
        } else {
            send_to_char("Solo uno psionico puro potrebbe tanto.\n\r", ch);
            return;
        }
    }

	if((GET_MANA(ch) < 20) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You have a headache. Better rest before you try this again.\n\r",ch);
		return;
	}
	else if(dice(1,101) > ch->skills[SKILL_SCRY].learned) {
		send_to_char("You cannot open a window at this time.\n\r", ch);
		GET_MANA(ch)-=10;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_SCRY, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}
	else {
		GET_MANA(ch)-=20;
		alter_mana(ch,0);
		send_to_char("You close your eyes and envision your target.\n\r",ch);
		Alarmud::QuestOnEnterSuspend(true);  /* peek transitorio (scry): niente effetti quest */
		char_from_room(ch);
		char_to_room(ch, location);
		do_look(ch, "",15);
		char_from_room(ch);
		char_to_room(ch, old_location);
		Alarmud::QuestOnEnterSuspend(false);
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
	}
}




ACTION_FUNC(do_invisibililty) {
	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("Get a mage if you want to go Invisible!\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_INVIS].learned)) {
		send_to_char("You are unable to bend light.\n\r",ch);
		return;
	}

	if((GET_MANA(ch)<10) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You don't have enough mental power to hide yourself.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SPELL_INVISIBLE))   {
		send_to_char("You're already invisible.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_INVIS].learned<number(1,101))   {
		send_to_char("You cannot seem to bend light right now.\n\r",ch);
		act("$n fades from view briefly.",FALSE,ch,0,0,TO_ROOM);
		GET_MANA(ch)-=5;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_INVIS, 0, 95);
		WAIT_STATE(ch,PULSE_VIOLENCE*2);
		return;
	}

	GET_MANA(ch) -=10;
	alter_mana(ch,0);
	spell_invisibility(GET_LEVEL(ch,PSI_LEVEL_IND),ch,ch,0);
	WAIT_STATE(ch,PULSE_VIOLENCE*2);
}




ACTION_FUNC(do_adrenalize) {
	char target_name[140];
	struct char_data* target;
	struct affected_type af;
	char strength;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("Non sei in grado di adrenalizzare nessuno!\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Prego? Cosa?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_ADRENALIZE].learned)) {
		send_to_char("Non hai idea di come infondere adrenalina.\n\r",ch);
		return;
	}

	only_argument(arg,target_name);

	if(!*target_name)
	{
		send_to_char("A chi vorresti infondere la tua energia?\n\r",ch);
		return;
	}

	if(!(target=get_char_room_vis(ch,target_name))) {
		send_to_char("Non ti sembra di vedere nessuno con quel nome qui.\n\r",ch);
		return;
	}

	if(GET_MANA(ch) < 15 && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("Non hai abbastanza energia metale per farlo.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_ADRENALIZE].learned < dice(1,101)) {
		send_to_char("Non riesci a dare la scarica di adrenalina.\n\r",ch);
		act("$n sfiora la testa di $N, poi sospira.",FALSE,ch,0,target,TO_ROOM);
		GET_MANA(ch) -= 7;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_ADRENALIZE, 0, 95);
		WAIT_STATE(ch,PULSE_VIOLENCE*2);
		return;
	}

	if(affected_by_spell(target,SKILL_ADRENALIZE)) {
		send_to_char("E' gia' sotto l'effetto dell'adrenalina!\n\r",ch);
		GET_MANA(ch) -= 15;
		alter_mana(ch,0);
		return;
	}

	strength = 1 + (GET_LEVEL(ch,PSI_LEVEL_IND)/10);
	if(strength>4) {
		strength = 4;
	}

	af.type       = SKILL_ADRENALIZE;
	af.location   = APPLY_HITROLL;
	af.modifier   = -strength;
	af.duration   = 5;
	af.bitvector  = 0;
	affect_to_char(target,&af);

	af.location   = APPLY_DAMROLL;
	af.modifier   = strength;
	affect_to_char(target,&af);

	af.location   = APPLY_AC;
	af.modifier   = 20;
	affect_to_char(target,&af);

	GET_MANA(ch) -= 15;
	alter_mana(ch,0);
    if(ch == target)
    {
        act("Ti sfiori appena la testa, l'$c0009adrenalina$c0007 ti pervade!",TRUE,ch,0,target,TO_CHAR);
        act("$N si sfiora la testa e cambia espressione all'improvviso: noti uno sguardo $c0001folle$c0007 nei suoi occhi!",TRUE,ch,0,target,TO_NOTVICT);
    }
    else
    {
        act("Sfiori appena la testa di $N, l'$c0009adrenalina$c0007 l$B pervade!",TRUE,ch,0,target,TO_CHAR);
        act("$n ti sfiora appena la testa, senti l'$c0011energia$c0007 crescere a dismisura!",TRUE,ch,0,target,TO_VICT);
        act("$n sfiora la testa di $N.",TRUE,ch,0,target,TO_NOTVICT);
        act("$N cambia espressione all'improvviso: noti uno sguardo $c0001folle$c0007 nei suoi occhi!",TRUE,ch,0,target,TO_NOTVICT);
    }

    if(HasClass(ch, CLASS_PSI) && ch != target && IS_PC(target) && IS_PC(ch))
    {
        if(IS_POLY(ch))
        {
            ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PSI_3] += 1;
            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
        else
        {
            ch->specials.achievements[CLASS_ACHIE][ACHIE_PSI_3] += 1;
            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                SET_BIT(ch->specials.act, PLR_ACHIE);
        }

        CheckAchie(ch, ACHIE_PSI_3, CLASS_ACHIE);
    }
}

ACTION_FUNC(do_meditate) {
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You can't stand sitting down and waiting like this.\n\r",ch);
			return;
		}


	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_MEDITATE].learned)) {
		send_to_char("You haven't yet learned to clear your mind.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_MEDITATE].learned < dice(1,101)) {
		send_to_char("You can't clear your mind at this time.\n\r",ch);
		LearnFromMistake(ch, SKILL_MEDITATE, 0, 95);
		return;
	}

	if(ch->specials.conditions[FULL] == 0     /*hungry or*/
			or ch->specials.conditions[THIRST] == 0  /*thirsty or*/
			or ch->specials.conditions[DRUNK] > 0) {   /*alcohol in blood*/
		send_to_char("Your body has certain needs that have to be met before you can meditate.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SKILL_MEDITATE)) {
		send_to_char("Your mind is already prepared to meditate, so rest and become one with nature.\n\r", ch);
		return;
	}

	ch->specials.position=POSITION_RESTING; /* is meditating */
	send_to_char("You sit down and start resting and clear your mind of all thoughts.\n\r",ch);
	act("$n sits down and begins humming,'Oooommmm... Ooooommmm.'",TRUE,ch,0,0,TO_ROOM);
	af.type = SKILL_MEDITATE;
	af.location = 0;
	af.modifier = 0;
	af.duration = 2;
	af.bitvector = 0;
	affect_to_char(ch,&af);
}


int IS_FOLLOWING(struct char_data* tch, struct char_data* person) {
	if(person->master) {
		person = person->master;
	}
	if(tch->master) {
		tch= tch->master;
	}
	return (person == tch && IS_AFFECTED(person,AFF_GROUP) && IS_AFFECTED(tch,AFF_GROUP));
}

ACTION_FUNC(do_heroic_rescue) {
	struct char_data* dude, *enemy;
	int grp = 0, first = 1, rescue, rescued = 0,torescue = 0;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF))
		if(!HasClass(ch, CLASS_PALADIN)) {
			send_to_char("Pensi davvero di essere un Paladino?\n\r", ch);
			return;
		}

	if(check_peaceful(ch, "E chi potrebbe mai aver bisogno di aiuto in questa "
					  "pace?\n\r")) {
		return;
	}

	for(dude = real_roomp(ch->in_room)->people; dude;
			dude = dude->next_in_room) {
		if(dude->specials.fighting && dude != ch && IS_PC(dude) &&
				dude->attackers > 0) {
			torescue = 1;
			if(is_same_group(dude, ch)) {
				grp = 1;
			}
		}
	}

	if(!torescue) {
		send_to_char("Non c'e' nessuno da aiutare !\n\r", ch);
		return;
	}

	if(ch->skills[ SKILL_HEROIC_RESCUE ].learned < number(1, 101)) {
		send_to_char("Cerchi, invano, di portati sul fronte della battaglia.\n\r",
					 ch);
		LearnFromMistake(ch, SKILL_HEROIC_RESCUE, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE);   // rescue
		return;
	}

	bool area_skipped = false; /* Blocco minimo: nemici intoccabili saltati */
	for(dude = real_roomp(ch->in_room)->people; dude;
			dude = dude->next_in_room) {
		if(dude->specials.fighting && dude->specials.fighting != ch &&
				ch->specials.fighting != dude && dude != ch && IS_PC(dude) &&
				dude->attackers > 0) {
			rescue = 0;
			if(grp) {
				if(is_same_group(dude, ch)) {
					rescue = 1;
				}
			}
			else {
				rescue = 1;
			}
			if(rescue) {
				if(first) {
					act("$n si lancia con furia mistica sul fronte della battaglia!",
						FALSE, ch, 0, 0, TO_ROOM);
					send_to_char("$c0015'GLI DEI SONO CON ME!!' Urli saltando sul "
								 "fronte della battaglia accecato da furia "
								 "mistica!\n\r", ch);
					first = 0;
				}
				act("$n interviene in tuo soccorso, pervaso da furia mistica! "
					"Sei frastornato!", TRUE, ch, 0, dude, TO_VICT);
				act("Intervieni in soccorso di $N!", TRUE, ch, 0, dude, TO_CHAR);
				act("$n interviene in soccorso di $N!", TRUE, ch, 0, dude, TO_NOTVICT);
				rescued = 1;

				stop_fighting(dude);
				WAIT_STATE(dude, 2 * PULSE_VIOLENCE);   // rescue
				if(GET_ALIGNMENT(dude) >= 350) {
					apply_alignment_delta(ch, 10);
				}
				if(GET_ALIGNMENT(dude) >= 950) {
					apply_alignment_delta(ch, 10);
				}


				for(enemy = real_roomp(ch->in_room)->people; enemy;
						enemy = enemy->next_in_room) {
					if(enemy->specials.fighting == dude && area_target_untouchable(ch, enemy)) {
						area_skipped = true;
						continue;
					}
					if(enemy->specials.fighting == dude) {
						stop_fighting(enemy);
						set_fighting(enemy, ch);

						if(GET_ALIGNMENT(dude) > -350 &&
								GET_ALIGNMENT(enemy) < -350) {
							apply_alignment_delta(
								ch,
								MIN((GET_ALIGNMENT(dude) - GET_ALIGNMENT(enemy)) / 300, 3));
						}
					}
				}
			}
		}
	}

	area_skip_notice(ch, area_skipped);
	if(!rescued) {
		send_to_char("Sembra che non ci sia nessuno da aiutare!\n\r", ch);
	}

}



ACTION_FUNC(do_blessing) {
	int rating, factor, level;
	struct char_data* test, *dude;
	struct affected_type af;
	char dude_name[140];

	if(!ch->skills) {
		return;
	}

	only_argument(arg,dude_name);

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PALADIN)) {
			send_to_char("I bet you think you are a paladin, don't you?\n\r",ch);
			return;
		}

	if(IS_PC(ch) && GET_MANA(ch)<GET_LEVEL(ch,PALADIN_LEVEL_IND)*2) {
		send_to_char("You haven't the spiritual resources to do that now.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SKILL_BLESSING)) {
		send_to_char("You can only request a blessing from your diety once every 3 days.\n\r",ch);
		return;
	}

	if(number(1,101)>ch->skills[SKILL_BLESSING].learned) {
		send_to_char("You fail in the bestow your gods blessing.\n\r",ch);
		if(IS_PC(ch)) {
			GET_MANA(ch) -= GET_LEVEL(ch,PALADIN_LEVEL_IND);
			alter_mana(ch,0);
		}
		LearnFromMistake(ch, SKILL_BLESSING, 0, 95);
		return;
	}

	if(!(dude=get_char_room_vis(ch,dude_name))) {
		send_to_char("WHO do you wish to bless?\n\r",ch);
		return;
	}

	if(IS_PC(ch)) {
		GET_MANA(ch) -= GET_LEVEL(ch,PALADIN_LEVEL_IND)*2;
		alter_mana(ch,0);
	}
	factor=0;
	if(ch==dude) {
		factor++;
	}
	if(dude->specials.alignment > 350) {
		factor++;
	}
	if(dude->specials.alignment == 1000) {
		factor++;
	}
	level = GET_LEVEL(ch,PALADIN_LEVEL_IND);
	rating = (int)((level)*(GET_ALIGNMENT(ch))/1000)+factor;
	factor=0;
	for(test=real_roomp(ch->in_room)->people; test; test=test->next) {
		if(test!=ch) {
			if(ch->master) {
				if(circle_follow(ch->master,test)) {
					factor++;
				}
			}
			else if(circle_follow(ch,test)) {
				factor++;
			}
		}

	}
	rating += MIN(factor,3);
	if(rating<0) {
		send_to_char("You are so despised by your god that he punishes you!\n\r",ch);
		spell_blindness(level,ch,ch,0);
		spell_paralyze(level,ch,ch,0);
		return;
	}
	if(rating==0) {
		send_to_char("There's no one in your group to bless",ch);
		return;
	}
	if(!(affected_by_spell(dude,SPELL_BLESS))) {
		spell_bless(level,ch,dude,0);
	}
	if(rating>1) {
		if(!(affected_by_spell(dude,SPELL_ARMOR))) {
			spell_armor(level,ch,dude,0);
		}
	}

	if(rating>4)
		if(!(affected_by_spell(dude,SPELL_STRENGTH))) {
			spell_strength(level,ch,dude,0);
		}
	if(rating>6) {
		spell_second_wind(level,ch,dude,0);
	}
	if(rating>9)
		if(!(affected_by_spell(dude,SPELL_SENSE_LIFE))) {
			spell_sense_life(level,ch,dude,0);
		}
	if(rating>14)
		if(!(affected_by_spell(dude,SPELL_TRUE_SIGHT))) {
			spell_true_seeing(level,ch,dude,0);
		}
	if(rating>19) {
		spell_cure_critic(level,ch,dude,0);
	}
	if(rating>24)
		if(!(affected_by_spell(dude,SPELL_SANCTUARY))) {
			spell_sanctuary(level,ch,dude,0);
		}
	if(rating>29) {
		spell_heal(level,ch,dude,0);
	}
	if(rating>34) {
		spell_remove_poison(level,ch,dude,0);
		spell_remove_paralysis(level,ch,dude,0);
	}
	if(rating>39) {
		spell_heal(level,ch,dude,0);
	}
	if(rating>44) {
		if(dude->specials.conditions[FULL] != -1) {
			dude->specials.conditions[FULL] = 24;
		}
		if(dude->specials.conditions[THIRST] != -1) {
			dude->specials.conditions[THIRST] = 24;
		}
	}
	if(rating>54) {
		spell_heal(level,ch,dude,0);
		send_to_char("An awesome feeling of holy power overcomes you!\n\r",dude);
	}

	act("$n asks $s deity to bless $N!",TRUE,ch,0,dude,TO_NOTVICT);
	act("You pray for a blessing on $N!",TRUE,ch,0,dude,TO_CHAR);
	act("$n's deity blesses you!",TRUE,ch,0,dude,TO_VICT);

	af.type = SKILL_BLESSING;
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = 0;
	af.duration  = 24*3;    /* once every three days */
	affect_to_char(ch, &af);
	WAIT_STATE(ch,PULSE_VIOLENCE*2);

    if(HasClass(ch, CLASS_PALADIN) && IS_PC(ch))
    {
        if(IS_POLY(ch))
        {
            ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_1] += 1;
            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
        else
        {
            ch->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_1] += 1;
            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                SET_BIT(ch->specials.act, PLR_ACHIE);
        }

        CheckAchie(ch, ACHIE_PALADIN_1, CLASS_ACHIE);
    }
}



ACTION_FUNC(do_lay_on_hands) {
	struct char_data* victim;
	struct affected_type af;
	int wounds, healing;
	char victim_name[240];

	if(!ch->skills) {
		return;
	}

	only_argument(arg, victim_name);

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PALADIN)) {
			send_to_char("You are not a holy warrior!\n\r",ch);
			return;
		}

	if(!(victim=get_char_room_vis(ch,victim_name)))     {
		send_to_char("Your hands cannot reach that person\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SKILL_LAY_ON_HANDS)) {
		send_to_char("You have already healed once today.\n\r",ch);
		return;
	}

	wounds=GET_MAX_HIT(victim)-GET_HIT(victim);
	if(!wounds)     {
		send_to_char("Don't try to heal what ain't hurt!\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_LAY_ON_HANDS].learned<number(1,101))     {
		send_to_char("You cannot seem to call on your deity right now.\n\r",ch);
		LearnFromMistake(ch, SKILL_LAY_ON_HANDS, 0, 95);
		WAIT_STATE(ch,PULSE_VIOLENCE);
		return;
	}

	act("$n lays hands on $N.",FALSE,ch,0,victim, TO_NOTVICT);
	act("You lay hands on $N.",FALSE,ch,0,victim,TO_CHAR);
	act("$n lays hands on you.",FALSE,ch,0,victim,TO_VICT);

	if(GET_ALIGNMENT(victim)<0)   {
		act("You are too evil to benefit from this treatment.",FALSE,ch,0,victim,TO_VICT);
		act("$n is too evil to benefit from this treatment.",FALSE,victim,0,ch,TO_ROOM);
		return;
	}

	if(GET_ALIGNMENT(victim)<350) { /* should never be since they get converted */
		healing = GET_LEVEL(ch,PALADIN_LEVEL_IND);    /* after 349 */
	}
	else {
		healing = GET_LEVEL(ch,PALADIN_LEVEL_IND)*2;
	}

	if(healing>wounds) {
		GET_HIT(victim) = GET_MAX_HIT(victim);
	}
	else {
		GET_HIT(victim) +=healing;
	}
	alter_hit(victim,0);

	af.type = SKILL_LAY_ON_HANDS;
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = 0;
	af.duration  = 24;
	affect_to_char(ch, &af);
	WAIT_STATE(ch,PULSE_VIOLENCE);

    if(HasClass(ch, CLASS_PALADIN) && IS_PC(ch))
    {
        if(IS_POLY(ch))
        {
            ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_3] += 1;
            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
        else
        {
            ch->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_3] += 1;
            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                SET_BIT(ch->specials.act, PLR_ACHIE);
        }

        CheckAchie(ch, ACHIE_PALADIN_3, CLASS_ACHIE);
    }
}


ACTION_FUNC(do_holy_warcry) {
	char name[MAX_INPUT_LENGTH];
	int dam, dif,level;
	struct char_data* dude;

	if(!ch->skills) {
		return;
	}

	only_argument(arg,name);

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PALADIN) && !IS_PRINCE(ch)) {
			send_to_char("Il tuo goffo tentativo di grido di guerra fa solo ridere la tua vittima.\n\r",ch);
			return;
		}

	if(GET_ALIGNMENT(ch) < 350 && !IS_PRINCE(ch))  {
		send_to_char("Ti vergogni troppo della tua condotta per lanciare un grido sacro.\n\r",ch);
		return;
	}

	if(check_peaceful(ch,"La quiete di questo luogo soffoca del tutto il tuo grido di guerra.\n\r")) {
		return;
	}

	if(ch->specials.fighting) {
		dude = ch->specials.fighting;
	}
	else if(!(dude=get_char_room_vis(ch,name)))    {
		send_to_char("Urli a pieni polmoni, peccato che la tua vittima non sia qui a sentirti.\n\r",ch);
		return;
	}

	/* Blocco minimo (do_holy_warcry): prima del tiro. */
	if(combat_denied_notify(ch, dude, SKILL_HOLY_WARCRY)) {
		return;
	}
	if(!IS_IMMORTAL(ch) && victim_is_immortal_pc(dude)) {
		immortal_pc_fail_messages(ch, dude, ImmortalPcSkill::HolyWarcry);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		return;
	}
	if(IS_IMMORTAL(dude))  {
		send_to_char("Gli dei non si lasciano impressionare da chi gli urla contro.\n\r", ch);
		return;
	}

	if(ch->skills[SKILL_HOLY_WARCRY].learned<number(1,101))  {
		send_to_char("Il tuo possente grido di guerra esce dalla gola come un pigolio.\n\r",ch);
		LearnFromMistake(ch, SKILL_HOLY_WARCRY, 0, 95);
		WAIT_STATE(ch, PULSE_VIOLENCE*3);
		/* Blocco minimo: il fallimento non avvia piu' il combattimento. */
	}
	else {
		if(IS_PC(dude))    {
			act("$n ti sorprende con un grido di guerra che fa male.",FALSE,ch,0,dude,TO_VICT);
		}

		dif=(level=GET_LEVEL(ch,PALADIN_LEVEL_IND)-GetMaxLevel(dude));
		if(IS_PRINCE(ch)) {
			dif=(level=GetMaxLevel(ch)-GetMaxLevel(dude));
		}

		if(dif>19) {
			spell_paralyze(0,ch,dude,0);
			dam = (int)(level*2.5);
		}
		else if(dif>14) {
			dam = (int)(level*2.5);
		}
		else if(dif>10) {
			dam = (int)(level*2);
		}
		else if(dif>6) {
			dam = (int)(level*1.5);
		}
		else if(dif>-6) {
			dam = (int)(level);
		}
		else if(dif>-11) {
			dam = (int)(level*.5);
		}
		else {
			dam = 0;
		}
		/* Added by GAIA for WARCRY of PRiNCES  */
		if((dif>1) && IS_PRINCE(ch)) {
			spell_fear(GetMaxLevel(ch),ch,dude,0);
			dam = dam + (int)(level*2.5);
		}
		if(saves_spell(dude, SAVING_SPELL)) {
			dam /= 2;
		}
		act("$n ti attacca lanciando un grido di guerra eroico.", TRUE, ch, 0,
			dude,TO_VICT);
		act("$n lancia un grido di guerra contro $N con una furia tremenda.", TRUE, ch, 0,
			dude,TO_ROOM);
		act("Ti getti contro $N con un grido di guerra sacro.", TRUE, ch, 0, dude,
			TO_CHAR);
		if(damage(ch, dude, dam, SKILL_HOLY_WARCRY, 5) != VictimDead) {
			if(!ch->specials.fighting) {
				set_fighting(ch, dude);
			}
		}

        if(HasClass(ch, CLASS_PALADIN) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_2] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_PALADIN_2] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_PALADIN_2, CLASS_ACHIE);
        }

		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
	}
}



ACTION_FUNC(do_psi_shield) {
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You do not have the mental power to bring forth a shield!\n\r",ch);
			return;
		}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_PSI_SHIELD].learned)) {
		send_to_char("You are unable to use this skill.\n\r",ch);
		return;
	}

	if((GET_MANA(ch)<10) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You don't have enough mental power to protect yourself.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SKILL_PSI_SHIELD)) {
		send_to_char("You're already protected.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_PSI_SHIELD].learned<number(1,101)) {
		send_to_char("You failed to bring forth the protective shield.\n\r",ch);
		GET_MANA(ch)-=5;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_PSI_SHIELD, 0, 95);
		WAIT_STATE(ch,PULSE_VIOLENCE*2);
		return;
	}

	GET_MANA(ch) -=10;
	alter_mana(ch,0);
	act("$n summons a protective shield about $s body!",FALSE,ch,0,0,TO_ROOM);
	act("You errect a protective shield about your body.",FALSE,ch,0,0,TO_CHAR);
	af.type       = SKILL_PSI_SHIELD;
	af.location   = APPLY_AC;
	af.modifier   = ((int)GetMaxLevel(ch)/10)*-10;
	af.duration   = GetMaxLevel(ch);
	af.bitvector  = 0;
	affect_to_char(ch,&af);
	WAIT_STATE(ch,PULSE_VIOLENCE*2);

}

ACTION_FUNC(do_esp) {
	struct affected_type af;

	if(!ch->skills) {
		return;
	}

	if(IS_PC(ch) || IS_SET(ch->specials.act,ACT_POLYSELF))
		if(!HasClass(ch,CLASS_PSI)) {
			send_to_char("You do not have the mental power to do this!\n\r",ch);
			return;
		}


	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SKILL_ESP].learned)) {
		send_to_char("You are unable to use this skill.\n\r",ch);
		return;
	}

	if((GET_MANA(ch)<10) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You don't have enough mental power to do that.\n\r",ch);
		return;
	}

	if(affected_by_spell(ch,SKILL_ESP)) {
		send_to_char("You're already listening to others thoughts.\n\r",ch);
		return;
	}

	if(ch->skills[SKILL_ESP].learned<number(1,101)) {
		send_to_char("You failed open you mind to read others thoughts.\n\r",ch);
		GET_MANA(ch)-=5;
		alter_mana(ch,0);
		LearnFromMistake(ch, SKILL_ESP, 0, 95);
		return;
	}

	GET_MANA(ch) -=10;
	alter_mana(ch,0);
	act("You open your mind to read others thoughts.",FALSE,ch,0,0,TO_CHAR);
	af.type       = SKILL_ESP;
	af.location   = APPLY_NONE;
	af.modifier   = 0;
	af.duration   = (int)GetMaxLevel(ch)/2;
	af.bitvector  = 0;
	affect_to_char(ch,&af);
}

ACTION_FUNC(do_sending) {
	struct char_data* target;
	int skill_check=0;
	char target_name[140],buf[1024], message[MAX_INPUT_LENGTH+20];

	if(!ch->skills) {
		return;
	}

	if(affected_by_spell(ch,SPELL_FEEBLEMIND)) {
		send_to_char("Der, what is that ?\n\r",ch);
		return;
	}

	if(!(ch->skills[SPELL_SENDING].learned) &&
			!(ch->skills[SPELL_MESSENGER].learned)) {
		send_to_char("You are unable to use this skill.\n\r",ch);
		return;
	}

	if((GET_MANA(ch)<5) && GetMaxLevel(ch) < IMMORTALE) {
		send_to_char("You don't have the power to do that.\n\r",ch);
		return;
	}

	if(ch->skills[SPELL_SENDING].learned >
			ch->skills[SPELL_MESSENGER].learned) {
		skill_check=ch->skills[SPELL_SENDING].learned;
	}
	else {
		skill_check=ch->skills[SPELL_MESSENGER].learned;
	}

	if(skill_check<number(1,101)) {
		send_to_char("You fumble and screw up the spell.\n\r",ch);
		if(GetMaxLevel(ch)< IMMORTALE) {
			GET_MANA(ch)-=3;
			alter_mana(ch,0);
		}
		if(ch->skills[SPELL_SENDING].learned >
				ch->skills[SPELL_MESSENGER].learned) {
			LearnFromMistake(ch, SPELL_SENDING, 0, 95);
		}
		else {
			LearnFromMistake(ch, SPELL_MESSENGER, 0, 95);
		}
		return;
	}

	if(GetMaxLevel(ch)< IMMORTALE) {
		GET_MANA(ch) -=5;
		alter_mana(ch,0);
	}
	const auto [targetName, msgBody] =
	    chop_argument(arg, sizeof(target_name) - 1, sizeof(message) - 1);
	if(!(target=get_char_vis_world(ch, targetName.c_str(), NULL))) {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

	if(!IS_PC(target)) {
		send_to_char("You can't sense that person anywhere.\n\r",ch);
		return;
	}

	if(check_soundproof(target)) {
		send_to_char("Non riesce a sentire nemmeno la sua voce, li' dentro.\n\r",
					 ch);
		return;
	}


	if(IS_SET(target->specials.act,PLR_NOTELL)) {
		send_to_char("Sta ignorando qualsiasi tipo di messaggio.\n\r",ch);
		return;
	}

	if(IS_LINKDEAD(target)) {
		send_to_char("Non puo' ricevere il tuo messaggio. "
					 "Ha perso il senso della realta'.\n\r", ch);
		return;
	}

	sprintf(buf, "$c0013[$c0015$n$c0013] ti manda il messaggio '%s'", msgBody.c_str());
	act(buf, TRUE, ch, 0, target, TO_VICT);
	sprintf(buf, "$c0013Mandi a $N%s il messaggio '%s'",
			(IS_AFFECTED2(target,AFF2_AFK)?" (che e' AFK)":""), msgBody.c_str());
	act(buf, TRUE, ch, 0, target, TO_CHAR);
}

ACTION_FUNC(do_brew) {
	if(!ch->skills) {
		return;
	}

	send_to_char("Not implemented yet.\n\r",ch);
}


/* ACIDUS 2003, skill miner -- refactor C++17, Croneh 2026 */

namespace {

struct MineRoomRange {
	int from_vnum;
	int to_vnum;
};

/** Roll 1..100: prima entry con roll <= max_inclusive. vnum 0 = sentinel (balrog). */
struct MineRollEntry {
	int max_inclusive;
	int vnum;
};

constexpr std::array<MineRoomRange, 9> kMineRooms{{
	{4010, 4073},   /* moria, cave 1o livello - Requiem 2018 */
	{4100, 4125},   /* moria, cave 3o livello - Requiem 2018 */
	{4435, 4445},
	{4447, 4447},
	{4449, 4456},
	{4459, 4459},
	{6542, 6553},   /* luoghi profondi, gorrdar - Requiem 2018 */
	{16051, 16059}, /* mineshaft high mountains - Requiem 2018 */
	{37375, 37382}, /* miniere di mordor - Requiem 2018 */
}};

constexpr int kMineMobDisturb = 19500;
constexpr int kMineMobBalrog = 19501;
constexpr int kMineDigExhausted = 10;
constexpr int kMineMoveCost = 10;

/* Metalli: roll 1..98 (99=mob, 100=pietre). */
constexpr std::array<MineRollEntry, 9> kMineMetals{{
	{30, 19500}, /* rame */
	{55, 19501}, /* piombo */
	{70, 19502}, /* ferro */
	{80, 19503}, /* carbone */
	{90, 19504}, /* stagno */
	{95, 19505}, /* oro */
	{96, 19506}, /* platino */
	{97, 19507}, /* mithril */
	{98, 19508}, /* adamantite */
}};

/* Scelta blocco pietre (roll 1..100). */
constexpr std::array<MineRollEntry, 5> kMineGemBlocks{{
	{50, 1},
	{70, 2},
	{85, 3},
	{95, 4},
	{100, 5},
}};

constexpr std::array<MineRollEntry, 10> kMineGems1{{
	{10, 19509}, /* quarzo comune */
	{20, 19510}, /* ossidiana */
	{30, 19511}, /* opale */
	{40, 19512}, /* turchese */
	{50, 19513}, /* zircone */
	{60, 19514}, /* lapislazzuli */
	{70, 19515}, /* onice */
	{80, 19516}, /* malachite */
	{90, 19517}, /* ematite */
	{100, 19518}, /* giada */
}};

constexpr std::array<MineRollEntry, 5> kMineGems2{{
	{20, 19519}, /* resina fossile */
	{40, 19520}, /* crisoberillo */
	{60, 19521}, /* spinello blu */
	{80, 19522}, /* tormalina */
	{100, 19523}, /* quarzo comune clone */
}};

constexpr std::array<MineRollEntry, 5> kMineGems3{{
	{20, 19524}, /* quarzo rosa */
	{40, 19525}, /* agata */
	{60, 19526}, /* acquamarina */
	{80, 19527}, /* berillo */
	{100, 19528}, /* topazio */
}};

constexpr std::array<MineRollEntry, 5> kMineGems4{{
	{20, 19529}, /* spinello nero */
	{40, 19530}, /* fluorite */
	{60, 19531}, /* ametista */
	{80, 19532}, /* corindone */
	{100, 19533}, /* granato */
}};

/* vnum 0 = balrog (come roll > 80 nel blocco 5 originale). */
constexpr std::array<MineRollEntry, 5> kMineGems5{{
	{20, 19534}, /* zaffiro */
	{40, 19535}, /* smeraldo */
	{60, 19536}, /* rubino */
	{80, 19537}, /* diamante */
	{100, 0},
}};

template <std::size_t N>
[[nodiscard]] int mine_pick_vnum(const std::array<MineRollEntry, N>& table, int roll) {
	for(const MineRollEntry& e : table) {
		if(roll <= e.max_inclusive) {
			return e.vnum;
		}
	}
	return table.back().vnum;
}

[[nodiscard]] int mine_pick_gem_vnum(int blocco, int roll) {
				switch(blocco) {
				case 1:
		return mine_pick_vnum(kMineGems1, roll);
				case 2:
		return mine_pick_vnum(kMineGems2, roll);
				case 3:
		return mine_pick_vnum(kMineGems3, roll);
				case 4:
		return mine_pick_vnum(kMineGems4, roll);
				case 5:
		return mine_pick_vnum(kMineGems5, roll);
	default:
		return -1;
	}
}

void mine_try_break_tool(struct char_data* ch) {
	struct obj_data* pObj = ch->equipment[HOLD];
	if(pObj && IS_SET(pObj->obj_flags.extra_flags, ITEM_DIG) &&
	   !IS_SET(pObj->obj_flags.extra_flags, ITEM_IMMUNE)) {
		MakeScrap(ch, 0, pObj);
						return;
					}
	pObj = ch->equipment[WIELD];
	if(pObj && IS_SET(pObj->obj_flags.extra_flags, ITEM_DIG) &&
	   !IS_SET(pObj->obj_flags.extra_flags, ITEM_IMMUNE)) {
		MakeScrap(ch, 0, pObj);
	}
}

void mine_award_achievement(struct char_data* ch) {
	struct char_data* achie = ch;
	if(IS_POLY(ch) && ch->desc && ch->desc->original) {
		achie = ch->desc->original;
	}
	achie->specials.achievements[OTHER_ACHIE][ACHIE_MINING] += 1;
	if(!IS_SET(achie->specials.act, PLR_ACHIE)) {
		SET_BIT(achie->specials.act, PLR_ACHIE);
            }
            CheckAchie(ch, ACHIE_MINING, OTHER_ACHIE);
			}

void mine_apply_race_lag(struct char_data* ch) {
	int mult = 6;
        switch(GET_RACE(ch)) {
            case RACE_GIANT_STONE:
		mult = 1;
                break;
            case RACE_GIANT_FROST:
            case RACE_GIANT_FIRE:
		mult = 2;
                break;
            case RACE_GIANT_HILL:
            case RACE_DWARF:
            case RACE_DARK_DWARF:
		mult = 3;
                break;
            case RACE_GOBLIN:
            case RACE_ORC:
            case RACE_HALF_OGRE:
		mult = 4;
                break;
            case RACE_GNOME:
            case RACE_DEEP_GNOME:
		mult = 5;
                break;
            case RACE_HUMAN:
            case RACE_GNOLL:
            case RACE_HALFLING:
            default:
		mult = 6;
                break;
        }
	WAIT_STATE(ch, PULSE_VIOLENCE * mult);
}

void mine_spawn_mob(struct char_data* ch, int mob_vnum) {
	const int r_num = real_mobile(mob_vnum);
	if(r_num < 0) {
		mudlog(LOG_SYSERR, "mine_spawn_mob: mob %d non disponibile", mob_vnum);
			return;
	}
	struct char_data* pMob = read_mobile(r_num, REAL);
	if(pMob) {
		char_to_room(pMob, ch->in_room);
	}
}

} // namespace

int in_miniera(struct char_data* ch) {
	if(ch == nullptr) {
		return FALSE;
	}
	const int room = ch->in_room;
	const auto it = std::find_if(kMineRooms.begin(), kMineRooms.end(),
								 [room](const MineRoomRange& r) {
									 return r.from_vnum <= room && room <= r.to_vnum;
								 });
	return it != kMineRooms.end() ? TRUE : FALSE;
}

void do_miner(struct char_data* ch) {
	if(ch == nullptr || ch->skills == nullptr) {
		return;
	}

	if(!canDig(ch)) {
		send_to_char("Forse usando l'attrezzo adatto...\n\r", ch);
	return;
}

	if(ch->skills[SKILL_MINER].learned <= 0) {
		send_to_char("Non sei addestrato a scavare.\n\r", ch);
		return;
	}

	if(!in_miniera(ch)) {
		send_to_char("Qui non puoi scavare.\n\r", ch);
		return;
	}

	/* Restrizione razza (solo nani) disabilitata: scavare e' per tutti. */

	if(GetMaxLevel(ch) < 20) {
		send_to_char("Sei ancora troppo piccolo per scavare in miniera!\n\r", ch);
		return;
	}

	if(GET_POS(ch) <= POSITION_SITTING) {
		send_to_char("Devi alzarti: in questa posizione non puoi scavare.\n\r", ch);
		return;
	}

	struct room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return;
	}
	if(rp->dig >= kMineDigExhausted) {
		send_to_char("Qui non si riesce piu' a scavare, il filone sembra esaurito!\n\r", ch);
		return; /* niente move, niente lag */
	}

	if(GET_MOVE(ch) < kMineMoveCost) {
		send_to_char("Sei troppo stanco, e' meglio se ti riposi un po'.\n\r", ch);
		return;
	}

	const int skill_roll = number(1, 100); /* >=98 su fail: chance rottura piccone */

	GET_MOVE(ch) -= kMineMoveCost;
	alter_move(ch, 0);

	if(skill_roll > ch->skills[SKILL_MINER].learned) {
		act("Fai una mossa maldestra e non riesci a scavare.", TRUE, ch, 0, 0, TO_CHAR);
		act("$n fa una mossa maldestra e non riesce a scavare.", TRUE, ch, 0, 0, TO_ROOM);
		LearnFromMistake(ch, SKILL_MINER, 0, 95);
		if(skill_roll >= 98) {
			mine_try_break_tool(ch);
		}
		mine_apply_race_lag(ch);
		return;
	}

	rp->dig += 1;

	act("Ti dai da fare e scavando a fondo trovi qualcosa.", TRUE, ch, 0, 0, TO_CHAR);
	act("$n si da da fare e scavando a fondo trova qualcosa.", TRUE, ch, 0, 0, TO_ROOM);

	const int loot_roll = number(1, 100);

	if(loot_roll == 99) {
		act("ACCIDENTI!!! Qualcosa si muove nel punto in cui hai scavato!", TRUE, ch, 0, 0,
			TO_CHAR);
		act("ACCIDENTI!!! Qualcosa si muove nel punto in cui $n ha scavato!", TRUE, ch, 0, 0,
			TO_ROOM);
		mine_spawn_mob(ch, kMineMobDisturb);
		/* Come prima: return senza WAIT / senza achievement. */
		return;
	}

	std::optional<int> obj_vnum;
	if(loot_roll <= 98) {
		obj_vnum = mine_pick_vnum(kMineMetals, loot_roll);
	}
	else if(loot_roll == 100) {
		const int blocco = mine_pick_vnum(kMineGemBlocks, number(1, 100));
		const int gem_vnum = mine_pick_gem_vnum(blocco, number(1, 100));
		if(gem_vnum == 0) {
			act("Che gli DEI ti salvino!! Hai risvegliato un BALROG!", TRUE, ch, 0, 0, TO_CHAR);
			act("Che gli DEI ti salvino!! $n ha risvegliato un BALROG!", TRUE, ch, 0, 0, TO_ROOM);
			mine_spawn_mob(ch, kMineMobBalrog);
			return;
		}
		if(gem_vnum > 0) {
			obj_vnum = gem_vnum;
		}
	}

	if(obj_vnum.has_value()) {
		const int r_num = real_object(*obj_vnum);
		if(r_num >= 0) {
			struct obj_data* obj = read_object(r_num, REAL);
			if(obj != nullptr) {
				obj_to_char(obj, ch);
				mine_award_achievement(ch);
			}
		}
	}

	mine_apply_race_lag(ch);
}

/* ACIDUS 2003, skill forge -- refactor C++17, stessa logica. */

namespace {

constexpr int kForgeArmaBase = 19550;
constexpr int kForgeRoom = 4432;
constexpr int kForgeMoveCost = 10;
constexpr int kForgeMinLevel = 30;

struct ForgeCddBonus {
	int max_inclusive;
	int bonus;
};

/** Roll 1..100 -> bonus sul CDB (else = +11, cioe' roll 100). */
constexpr std::array<ForgeCddBonus, 11> kForgeCddBonus{{
	{25, 1},
	{45, 2},
	{60, 3},
	{70, 4},
	{80, 5},
	{85, 6},
	{90, 7},
	{94, 8},
	{97, 9},
	{99, 10},
	{100, 11},
}};

struct ForgeDicePair {
	int num;
	int size;
};

struct ForgeWeapon {
	const char* name;
	int cdd_delta; /* sottratto al cdd */
	int div_peso;
	int damtype;
	int nling;
	int urka_min_cdd;
	const char* desc_urka;
	const char* desc_norm;
};

constexpr std::array<ForgeWeapon, 7> kForgeWeapons{{
	{"pugnale", 5, 50, 1, 1, 25, "il pugnale ", "Un pugnale "},
	{"martello", 4, 20, 6, 2, 26, "il martello ", "Un martello "},
	{"piccone", 4, 20, 11, 2, 26, "il piccone ", "Un piccone "},
	{"mazza", 3, 15, 0, 3, 27, "la mazza ", "Una mazza "},
	{"mazzafrusto", 2, 10, 4, 4, 28, "il mazzafrusto ", "Un mazzafrusto "},
	{"spada", 1, 15, 3, 3, 29, "la spada ", "Una spada "},
	{"ascia", 0, 10, 5, 4, 30, "l'ascia ", "Un'ascia "},
}};

enum class ForgeDurab {
	None,
	BrittleAlways,
	BrittleChance,
	ResistantAlways,
	ResistantChance,
};

struct ForgeMetal {
	const char* name;
	int cdd_delta;
	int peso_mod;
	int vling;
	int valore;
	const char* desc_suffix; /* usato solo se !urka */
	ForgeDurab durab;
	int durab_chance; /* % se Chance */
};

constexpr std::array<ForgeMetal, 11> kForgeMetals{{
	{"oro", 1, 8, 19541, 8, "d'oro ", ForgeDurab::BrittleChance, 10},
	{"platino", 0, 10, 19540, 11, "di platino ", ForgeDurab::ResistantChance, 40},
	{"mithril", 0, -6, 19539, 11, "di mithril ", ForgeDurab::ResistantChance, 70},
	{"adamantite", 0, -2, 19538, 11, "d'adamantite ", ForgeDurab::ResistantAlways, 0},
	{"argento", 2, 4, 19546, 7, "d'argento ", ForgeDurab::None, 0},
	{"acciaio", 3, -2, 19548, 6, "d'acciaio ", ForgeDurab::ResistantChance, 20},
	{"ferro", 4, -2, 19547, 5, "di ferro ", ForgeDurab::None, 0},
	{"stagno", 5, -4, 19542, 4, "di stagno ", ForgeDurab::BrittleAlways, 0},
	{"piombo", 6, 6, 19545, 3, "di piombo ", ForgeDurab::BrittleChance, 40},
	{"bronzo", 7, 0, 19544, 2, "di bronzo ", ForgeDurab::None, 0},
	{"rame", 8, 2, 19543, 1, "di rame ", ForgeDurab::BrittleChance, 70},
}};

constexpr std::array<const char*, 40> kForgeGraphicLines{{
	"\n\rPrendi un martello, lo impugni bene e picchi violentemente!\n\r",
	"\n\rTi asciughi la fronte grondante di sudore.\n\r",
	"\n\rPer poco non facevi raffreddare il metallo!\n\r",
	"\n\rGuardi l'arma prendere pian piano la forma voluta!\n\r",
	"\n\rUfff... che caldo qui! Mandi giu' un boccalone di birra nanesca!\n\r",
	"\n\rBene, bene, stai lavorando con grande maestria!\n\r",
	"\n\rIl rumore violento degli attrezzi ti rimbomba nel cervello!\n\r",
	"\n\rLavori di precisione sul manico dell'arma!\n\r",
	"\n\rTi siedi un attimo per riposarti... ma proprio un attimo solo!\n\r",
	"\n\rCon una pinza pieghi una parte del metallo incandescente!\n\r",
	"\n\rTi gasi sempre di piu', sara' una buona arma, lo senti!\n\r",
	"\n\rOsservi il Custode della Fiamma che alimenta la Forgia ignorandoti.\n\r",
	"\n\rInfili l'arma nel fuoco vivo della Forgia.\n\r",
	"\n\rDai un colpo violento e l'arma vibra sull'incudine.\n\r",
	"\n\rDosi sapientemente la forza e la precisione.\n\r",
	"\n\rTi fermi un attimo a pensare al prossimo passo.\n\r",
	"\n\rPrendi un martello, lo impugni bene e picchi violentemente!\n\r",
	"\n\rPrendi un martello, lo impugni bene e picchi violentemente!\n\r",
	"\n\rPrendi un martello, lo impugni bene e picchi violentemente!\n\r",
	"\n\rTi pulisci le mani sporche sul grembiule.\n\r",
	"\n\rLa fuliggine ti entra negli occhi ma resisti!\n\r",
	"\n\rSenti l'odore del metallo fuso... e l'aspiri con avidita'!\n\r",
	"\n\rMetti l'arma dentro una morsa e ne pieghi una parte.\n\r",
	"\n\rMetti l'arma dentro una morsa e ne pieghi una parte.\n\r",
	"\n\rSogni di tuffarti in una rissa con la tua nuova arma!\n\r",
	"\n\rMetti insieme due pezzi fondendoli insieme.\n\r",
	"\n\rMetti insieme due pezzi fondendoli insieme.\n\r",
	"\n\rPrendi la mira e dai un colpo secco.\n\r",
	"\n\rPrendi la mira e dai un colpo secco.\n\r",
	"\n\rPrendi la mira e dai un colpo secco.\n\r",
	"\n\rOsservi l'arma prendere la forma desiderata.\n\r",
	"\n\rHai molta sete, e ti scoli un boccale di birra.\n\r",
	"\n\rEhm, a forza di bere birra sei alticcio... ma ti aumenta l'ispirazione!\n\r",
	"\n\rTrattieni il respiro e fai un lavoro di fino.\n\r",
	"\n\rTi fai una risatina goduriosa...\n\r",
	"\n\rMetti a fondere un lingotto.\n\r",
	"\n\rSoppesi il semilavorato per studiarne il bilanciamento.\n\r",
	"\n\rSoppesi il semilavorato per studiarne il bilanciamento.\n\r",
	"\n\rOh porc... per poco non ti davi una martellata su un dito!\n\r",
	"\n\rAhia! Ti cade una tenaglia su un piede!\n\r",
}};

struct ForgeXpBand {
	int max_cdd;
	int exp;
};

/* Stesse fasce dell'originale (cdd 30 senza urka: exp resta 0). */
constexpr std::array<ForgeXpBand, 17> kForgeXp{{
	{3, 10000},
	{6, 15000},
	{8, 20000},
	{10, 25000},
	{12, 30000},
	{14, 50000},
	{16, 70000},
	{17, 90000},
	{18, 100000},
	{19, 120000},
	{20, 150000},
	{21, 200000},
	{22, 300000},
	{23, 450000},
	{24, 500000},
	{25, 600000},
	{26, 750000},
}};

[[nodiscard]] const ForgeWeapon* forge_find_weapon(std::string_view name) {
	for(const ForgeWeapon& w : kForgeWeapons) {
		if(name == w.name) {
			return &w;
		}
	}
	return nullptr;
}

[[nodiscard]] const ForgeMetal* forge_find_metal(std::string_view name) {
	for(const ForgeMetal& m : kForgeMetals) {
		if(name == m.name) {
			return &m;
		}
	}
	return nullptr;
}

[[nodiscard]] int forge_cdd_from_roll(int cdb, int roll) {
	for(const ForgeCddBonus& e : kForgeCddBonus) {
		if(roll <= e.max_inclusive) {
			return cdb + e.bonus;
		}
	}
	return cdb + 11;
}

[[nodiscard]] std::optional<ForgeDicePair> forge_dice_for_cdd(int cdd) {
	auto pick = [](const ForgeDicePair* opts, int n) -> ForgeDicePair {
		return opts[number(1, n) - 1];
	};

			switch(cdd) {
			case 1:
		return ForgeDicePair{1, 1};
			case 2:
		return ForgeDicePair{1, 2};
	case 3: {
		static constexpr ForgeDicePair opts[] = {{1, 3}, {2, 1}};
		return pick(opts, 2);
	}
			case 4:
		return ForgeDicePair{1, 4};
	case 5: {
		static constexpr ForgeDicePair opts[] = {{1, 5}, {2, 2}, {3, 1}};
		return pick(opts, 3);
	}
	case 6:
		return ForgeDicePair{1, 6};
	case 7: {
		static constexpr ForgeDicePair opts[] = {{1, 7}, {2, 3}, {4, 1}};
		return pick(opts, 3);
	}
	case 8: {
		static constexpr ForgeDicePair opts[] = {{1, 8}, {3, 2}};
		return pick(opts, 2);
	}
	case 9: {
		static constexpr ForgeDicePair opts[] = {{1, 9}, {2, 4}, {5, 1}};
		return pick(opts, 3);
	}
	case 10:
		return ForgeDicePair{1, 10};
	case 11: {
		static constexpr ForgeDicePair opts[] = {{1, 11}, {2, 5}, {3, 3}, {4, 2}, {6, 1}};
		return pick(opts, 5);
	}
	case 12:
		return ForgeDicePair{1, 12};
	case 13: {
		static constexpr ForgeDicePair opts[] = {{1, 13}, {2, 6}, {7, 1}};
		return pick(opts, 3);
	}
	case 14: {
		static constexpr ForgeDicePair opts[] = {{1, 14}, {3, 4}, {5, 2}};
		return pick(opts, 3);
	}
	case 15: {
		static constexpr ForgeDicePair opts[] = {{1, 15}, {2, 7}, {4, 3}, {8, 1}};
		return pick(opts, 4);
	}
	case 16:
		return ForgeDicePair{1, 16};
	case 17: {
		static constexpr ForgeDicePair opts[] = {{1, 17}, {2, 8}, {3, 5}, {9, 1}};
		return pick(opts, 4);
	}
	case 18:
		return ForgeDicePair{1, 18};
	case 19: {
		static constexpr ForgeDicePair opts[] = {{1, 19}, {2, 9}, {4, 4}, {5, 3}, {10, 1}};
		return pick(opts, 5);
	}
	case 20: {
		static constexpr ForgeDicePair opts[] = {{1, 20}, {3, 6}, {7, 2}};
		return pick(opts, 3);
	}
	case 21: {
		static constexpr ForgeDicePair opts[] = {{1, 21}, {2, 10}};
		return pick(opts, 2);
	}
	case 22:
		return ForgeDicePair{1, 22};
	case 23: {
		static constexpr ForgeDicePair opts[] = {{1, 23}, {2, 11}, {3, 7}, {4, 5}, {6, 3}, {8, 2}};
		return pick(opts, 6);
	}
	case 24: {
		static constexpr ForgeDicePair opts[] = {{1, 24}, {5, 4}};
		return pick(opts, 2);
	}
	case 25: {
		static constexpr ForgeDicePair opts[] = {{1, 25}, {2, 12}};
		return pick(opts, 2);
	}
	case 26: {
		static constexpr ForgeDicePair opts[] = {{1, 26}, {3, 8}, {9, 2}};
		return pick(opts, 3);
	}
	case 27: {
		static constexpr ForgeDicePair opts[] = {{1, 27}, {2, 13}, {4, 6}, {7, 3}};
		return pick(opts, 4);
	}
	case 28:
		return ForgeDicePair{1, 28};
	case 29:
	case 30: {
		/* Come l'originale: anche cdd 30 usa sizedice 29. */
		static constexpr ForgeDicePair opts[] = {{1, 29}, {2, 14}, {3, 9}, {5, 5}, {6, 4}, {10, 2}};
		return pick(opts, 6);
	}
	default:
		return std::nullopt;
	}
}

/** Varianza peso: 1..5 +3, 6..15 +2, 16..35 +1; 66..85 -1, 86..95 -2; resto (36..65, 96..100) -3. */
[[nodiscard]] int forge_apply_peso_variance(int peso) {
	const int percent = number(1, 100);
	if(percent <= 5) {
		peso += 3;
	}
	else if(percent >= 6 && percent <= 15) {
		peso += 2;
	}
	else if(percent > 15 && percent <= 35) {
		peso += 1;
	}
	else if(percent > 65 && percent <= 85) {
		peso -= 1;
	}
	else if(percent > 85 && percent <= 95) {
		peso -= 2;
				}
				else {
		peso -= 3;
	}
	return MAX(peso, 1);
}

[[nodiscard]] int forge_exp_for_cdd(int cdd, bool urka) {
	if(urka) {
		return 3000000;
	}
	if(cdd == 27) {
		return 1000000;
	}
	if(cdd == 28) {
		return 1500000;
	}
	if(cdd == 29) {
		return 2000000;
	}
	for(const ForgeXpBand& b : kForgeXp) {
		if(cdd <= b.max_cdd) {
			return b.exp;
		}
	}
	/* cdd 30+ senza urka: originale lasciava exp non inizializzato -> 0 qui. */
	return 0;
}

[[nodiscard]] int forge_count_lingotti(struct char_data* ch, int vling) {
	int count = 0;
	for(struct obj_data* obj = ch->carrying; obj != nullptr; obj = obj->next_content) {
		const int vnum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
		if(vnum == vling) {
			++count;
		}
	}
	return count;
}

void forge_consume_lingotti(struct char_data* ch, int vling, int nling) {
	int taken = 0;
	struct obj_data* obj = ch->carrying;
	while(obj != nullptr && taken < nling) {
		const int vnum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
		if(vnum == vling) {
			obj_from_char(obj);
			extract_obj(obj);
			obj = ch->carrying;
			++taken;
				}
				else {
			obj = obj->next_content;
		}
	}
}

[[nodiscard]] long forge_weapon_exflags(const ForgeWeapon& weap, int peso, bool hold) {
	long exflags = ITEM_METAL + ITEM_ANTI_MONK;
	const std::string_view name = weap.name;

	if(name == "pugnale") {
		exflags += ITEM_ANTI_CLERIC + ITEM_SCYTHE;
		if(peso > 10) {
			exflags += ITEM_ANTI_DRUID;
		}
		if(!hold) {
			exflags += ITEM_ANTI_MAGE;
		}
	}
	else if(name == "martello") {
		exflags += ITEM_ANTI_THIEF + ITEM_ANTI_DRUID + ITEM_ANTI_MAGE;
	}
	else if(name == "piccone") {
		exflags += ITEM_DIG + ITEM_ANTI_CLERIC + ITEM_ANTI_DRUID + ITEM_ANTI_MAGE;
	}
	else if(name == "mazza" || name == "mazzafrusto") {
		exflags += ITEM_ANTI_THIEF + ITEM_ANTI_DRUID + ITEM_ANTI_MAGE;
	}
	else if(name == "spada" || name == "ascia") {
		exflags += ITEM_ANTI_THIEF + ITEM_ANTI_CLERIC + ITEM_ANTI_DRUID + ITEM_ANTI_MAGE;
	}

	if(!hold) {
		exflags += ITEM_ANTI_PSI;
	}
	return exflags;
}

void forge_apply_metal_durability(const ForgeMetal& metal, long& exflags) {
	switch(metal.durab) {
	case ForgeDurab::BrittleAlways:
		exflags += ITEM_BRITTLE;
				break;
	case ForgeDurab::BrittleChance:
		if(number(1, 100) < metal.durab_chance) {
			exflags += ITEM_BRITTLE;
				}
				break;
	case ForgeDurab::ResistantAlways:
		exflags += ITEM_RESISTANT;
		break;
	case ForgeDurab::ResistantChance:
		if(number(1, 100) < metal.durab_chance) {
			exflags += ITEM_RESISTANT;
				}
				break;
	case ForgeDurab::None:
	default:
				break;
	}
}

void forge_award_achievement(struct char_data* ch) {
	struct char_data* achie = ch;
	if(IS_POLY(ch) && ch->desc && ch->desc->original) {
		achie = ch->desc->original;
	}
	achie->specials.achievements[OTHER_ACHIE][ACHIE_WEAPONSMITH] += 1;
	if(!IS_SET(achie->specials.act, PLR_ACHIE)) {
		SET_BIT(achie->specials.act, PLR_ACHIE);
	}
	CheckAchie(ch, ACHIE_WEAPONSMITH, OTHER_ACHIE);
}

void forge_ooedit(struct char_data* ch, const std::string& cmd) {
	do_ooedit(ch, cmd.c_str(), 0);
}

} // namespace

void ForgeString(struct char_data* ch, const char* arg, int type) {
	if(type != 1) {
		if(arg == nullptr || !*arg || *arg == '\n') {
				return;
		}
	}

	struct obj_data* obj = ch->specials.objedit;
	if(type != 1) {
		if(obj == nullptr || ch->desc == nullptr) {
			return;
		}

		const std::string name_arg = arg;
		const std::string sdesc = name_arg + ", " +
								 (obj->short_description ? obj->short_description : "");
		const std::string keywords =
			name_arg + " " + (obj->name ? obj->name : "");

		if(obj->short_description) {
			free(obj->short_description);
		}
		obj->short_description = strdup(sdesc.c_str());

		if(obj->name) {
			free(obj->name);
		}
		obj->name = strdup(keywords.c_str());

		SET_STATE(ch->desc, CON_PLYNG);
		send_to_char("\n\r\n\r", ch);
		act("Lavori intensamente e alla fine riesci a forgiare quello che volevi.", TRUE, ch, 0, 0,
			TO_CHAR);
		act("$n lavora intensamente e alla fine riesce a forgiare quello che voleva.", TRUE, ch, 0,
			0, TO_ROOM);
		return;
	}

	if(ch->desc == nullptr) {
		return;
	}
	send_to_char("\n\rGli dei ti concedono di battezzare questo splendido oggetto!!", ch);
	send_to_char("\n\rInserisci il nome dell'oggetto forgiato: ", ch);
	SET_STATE(ch->desc, CON_OBJ_FORGING);
}

void ForgeGraphic(struct char_data* ch, int urka) {
	send_to_char("\n\r\n\r", ch);
	for(int i = 0; i < 10; ++i) {
		const int percent = number(1, 40);
		if(percent >= 1 && percent <= 40) {
			send_to_char(kForgeGraphicLines[static_cast<std::size_t>(percent - 1)], ch);
		}
	}

	if(!urka) {
		return;
	}

	send_to_char("\n\r\n\rNon hai sbagliato niente... questa e' un'arma eccezionale!\n\r\n\r", ch);
	if(struct char_data* vict = get_char_vis(ch, "custode")) {
		command_interpreter(vict, "gasp");
	}
	send_to_char("\n\r\n\r", ch);
	if(struct char_data* vict = get_char_vis(ch, "custode")) {
		command_interpreter(vict, "tell durin Grande forgiatura Re Durin!");
	}
	send_to_char("\n\r\n\r", ch);
	if(struct char_data* vict = get_char_vis(ch, "durin")) {
		const std::string say =
			std::string("Onore a ") + GET_NAME(ch) +
			" costruttore di un'arma orgoglio dei nani!";
		command_interpreter(vict, say.c_str());
		send_to_char("\n\r\n\r", ch);
	}
	if(struct char_data* vict = get_char_vis(ch, "durin")) {
		command_interpreter(vict, "shout Nessuno ha mai fatto di meglio!");
	}
	send_to_char("\n\r\n\r", ch);
}

ACTION_FUNC(do_forge) {
	/* one_argument scrive in buffer C: vincolo API interpreter. */
	char itemname[25];
	char itemmetal[25];

	if(ch == nullptr || ch->skills == nullptr) {
		return;
	}

	if(ch->skills[SKILL_FORGE].learned <= 0) {
		send_to_char("Pensi di essere un fabbro?\n\r", ch);
		return;
	}

	if(GET_RACE(ch) != RACE_DWARF) {
		send_to_char("Non sei mica un nano!\n\r", ch);
		return;
	}

	if(ch->in_room != kForgeRoom) {
		send_to_char("Qui non hai gli attrezzi adatti.\n\r", ch);
		return;
	}

	if(GetMaxLevel(ch) < kForgeMinLevel) {
		send_to_char("Non sei abbastanza maturo per forgiare oggetti.\n\r", ch);
		return;
	}

	arg = one_argument(arg, itemname);
	arg = one_argument(arg, itemmetal);

	if(!*itemname) {
		send_to_char("Forgiare cosa?\n\r", ch);
		return;
	}

	if(!*itemmetal) {
		send_to_char("Con che materiale?\n\r", ch);
		return;
	}

	if(GET_POS(ch) <= POSITION_SITTING) {
		send_to_char("Devi alzarti: in questa posizione non puoi forgiare.\n\r", ch);
		return;
	}

	const ForgeWeapon* weap = forge_find_weapon(itemname);
	if(weap == nullptr) {
		send_to_char("Non e' un oggetto che sai costruire.\n\r", ch);
		return;
	}

	const ForgeMetal* metal = forge_find_metal(itemmetal);
	if(metal == nullptr) {
		send_to_char("Non e' un materiale adatto.\n\r", ch);
		return;
	}

	const int nling = weap->nling;
	const int vling = metal->vling;
	if(forge_count_lingotti(ch, vling) < nling && GetMaxLevel(ch) < DIO) {
		send_to_char("\n\rNon hai il materiale sufficiente, procuratelo!\n\r", ch);
		return;
	}

	if(GET_MOVE(ch) < kForgeMoveCost) {
		send_to_char("Sei troppo stanco, e' meglio se ti riposi un po'.\n\r", ch);
		return;
	}

	GET_MOVE(ch) -= kForgeMoveCost;
	alter_move(ch, 0);

	const int skill_roll = number(1, 101); /* 101% = fallimento totale */

	if(skill_roll > ch->skills[SKILL_FORGE].learned) {
		act("Fai una mossa maldestra e rovini il lavoro fatto.", TRUE, ch, 0, 0, TO_CHAR);
		act("$n fa una mossa maldestra e rovina il lavoro fatto.", TRUE, ch, 0, 0, TO_ROOM);
		LearnFromMistake(ch, SKILL_FORGE, 0, 90);
		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
		return;
	}

	int bonus = ch->skills[SKILL_FORGE].learned / 10;
	bonus += GetMaxLevel(ch) / 10;
	if(IS_PRINCE(ch)) {
		bonus += 1;
	}

	int class_bonus = 0;
	if(HasClass(ch, CLASS_WARRIOR)) {
		class_bonus += 4;
	}
	if(HasClass(ch, CLASS_PALADIN)) {
		class_bonus += 3;
	}
	if(HasClass(ch, CLASS_CLERIC)) {
		class_bonus += 1;
	}
	class_bonus = class_bonus / HowManyClasses(ch);

	int dex_malus = MIN(17 - GET_DEX(ch), 4);
	dex_malus = MAX(dex_malus, 0);

	const int cdb = MAX(bonus + class_bonus - dex_malus, 1);
	int cdd = forge_cdd_from_roll(cdb, number(1, 100));

	cdd -= weap->cdd_delta;
	const int div_peso = weap->div_peso;
	const int damtype = weap->damtype;

	cdd -= metal->cdd_delta;
	int peso = metal->peso_mod;
	cdd = MAX(cdd, 1);

	bool urka = false;
	if(cdd >= weap->urka_min_cdd) {
		cdd -= 1;
		urka = true;
	}

	const std::optional<ForgeDicePair> dice = forge_dice_for_cdd(cdd);
	if(!dice.has_value()) {
		mudlog(LOG_SYSERR, "errore nel calcolo del CDD del forge (cdd=%d)", cdd);
		send_to_char("Qualcosa va storto nella forgiatura e interrompi il lavoro.\n\r", ch);
		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
		return; /* lingotti non consumati */
	}
	const int numdice = dice->num;
	const int sizedice = dice->size;

	const int r_num = real_object(kForgeArmaBase);
	struct obj_data* obj = (r_num >= 0) ? read_object(r_num, REAL) : nullptr;
	if(obj == nullptr) {
		mudlog(LOG_SYSERR, "forge: oggetto base %d non disponibile", kForgeArmaBase);
		send_to_char("Qualcosa va storto nella forgiatura e interrompi il lavoro.\n\r", ch);
		WAIT_STATE(ch, PULSE_VIOLENCE * 3);
		return; /* lingotti non consumati */
	}

	forge_consume_lingotti(ch, vling, nling);
	obj_to_char(obj, ch);

	std::string itemdesc = urka ? weap->desc_urka : weap->desc_norm;
			if(!urka) {
		itemdesc += metal->desc_suffix;
	}

	peso = static_cast<int>((cdd + peso) / (div_peso / 10));
	peso = forge_apply_peso_variance(peso);

	int valore = metal->valore * cdd * 100;
	int rent = (valore / 10) * 4;
	if(rent < 5000) {
		rent = 0;
	}

	bool hold = false;
	long wflags = ITEM_TAKE + ITEM_WIELD;
	if(cdd < 20 && peso < 6) {
		hold = true;
		wflags += ITEM_HOLD;
	}

	long exflags = forge_weapon_exflags(*weap, peso, hold);
	forge_apply_metal_durability(*metal, exflags);

	if(GetMaxLevel(ch) < DIO) {
		ForgeGraphic(ch, urka ? 1 : 0);
	}

	if(!urka) {
		send_to_char("\n\r\n\r", ch);
		act("Lavori intensamente e alla fine riesci a forgiare quello che volevi.", TRUE, ch, 0, 0,
			TO_CHAR);
		act("$n lavora intensamente e alla fine riesce a forgiare quello che voleva.", TRUE, ch, 0,
			0, TO_ROOM);
	}

	if(!IS_IMMORTAL(ch)) {
		const int exp = forge_exp_for_cdd(cdd, urka);
		const std::string exp_msg =
			"La tua esperienza e' aumentata di " + std::to_string(exp) + " punti.";
		act(exp_msg.c_str(), FALSE, ch, 0, 0, TO_CHAR);
				gain_exp(ch, exp);
			}

	const int peso_old = GET_OBJ_WEIGHT(obj);
	itemdesc += "di fattura nanesca";

	forge_ooedit(ch, std::string("arma name ") + itemname + " " + itemmetal);
	forge_ooedit(ch, std::string(itemname) + " sdesc " + itemdesc);
	forge_ooedit(ch, std::string(itemname) + " ldesc " + itemdesc + " giace qui a terra.");
	forge_ooedit(ch, std::string(itemname) + " v1 " + std::to_string(numdice));
	forge_ooedit(ch, std::string(itemname) + " v2 " + std::to_string(sizedice));
	forge_ooedit(ch, std::string(itemname) + " v3 " + std::to_string(damtype));
	forge_ooedit(ch, std::string(itemname) + " weight " + std::to_string(peso));
	forge_ooedit(ch, std::string(itemname) + " value " + std::to_string(valore));
	forge_ooedit(ch, std::string(itemname) + " cost " + std::to_string(rent));
	forge_ooedit(ch, std::string(itemname) + " exflags " + std::to_string(exflags));
	forge_ooedit(ch, std::string(itemname) + " wflags " + std::to_string(wflags));

			IS_CARRYING_W(obj->carried_by) -= peso_old;
			IS_CARRYING_W(obj->carried_by) += GET_OBJ_WEIGHT(obj);

	forge_award_achievement(ch);

			if(urka) {
		ch->specials.objedit = obj;
				ch->specials.oedit = 1;
				ForgeString(ch, "", 1);
		return; /* come prima: niente WAIT_STATE su urka */
			}

	WAIT_STATE(ch, PULSE_VIOLENCE * 3);
	}

} // namespace Alarmud
