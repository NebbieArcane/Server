/* spec_antro_leviatano.cpp
 * Procedure speciali dell'Antro del Leviatano (zona 85). C++17.
 *
 * leviathan_vortex (mob 8505): a ogni tick di combattimento, se il Leviatano NON
 *   e' "laggato" (IS_WAITING, p.es. dopo un disarm o un comando che ne interrompe
 *   le azioni), con una certa probabilita' genera un vortice acquatico che risucchia
 *   i personaggi presenti e li scaglia in stanze diverse del mare sommerso. I pg
 *   devono tornare nel covo (8519) per riprendere il combattimento.
 *
 * NaturalistTeacher (mob 8514, Aelthuil): insegna SOLO "air bubble", con la stessa
 *   meccanica del marinaio che insegna "swim": 'practice' senza argomento mostra
 *   l'elenco, 'practice air bubble' la fa imparare (costa una sessione + oro,
 *   incremento in base all'INT). In piu' richiede classe mago/stregone/druido L49.
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "multiclass.hpp"
#include "skills.hpp"
#include "spec_procs.hpp"
#include "spells.hpp"
#include "spell_parser.hpp"
#include "spec_antro_leviatano.hpp"

namespace Alarmud {

#ifndef COSTO_LEZIONI
#define COSTO_LEZIONI 500
#endif

/* Stanze del mare sommerso dove il vortice puo' scagliare i pg (vnum). */
static const int kVortexRooms[] = {
	8522, 8527, 8536, 8540, 8545, 8546, 8551,
	8552, 8554, 8557, 8559, 8560, 8563, 8564
};
static const int kVortexRoomsCount =
	static_cast<int>(sizeof(kVortexRooms) / sizeof(kVortexRooms[0]));

int leviathan_vortex(struct char_data* ch, int cmd, const char* arg,
					 void* generic, int type) {
	(void) cmd;
	(void) arg;
	(void) generic;

	/* Solo sul battito periodico, e solo se il Leviatano sta combattendo. */
	if(type != EVENT_TICK) {
		return FALSE;
	}
	if(ch == nullptr) {
		return FALSE;
	}

	/* Il Leviatano e' un mob multiclasse Mago/Barbaro. Le classi dei mob non sono
	 * esprimibili nel file .mob (ogni mob nasce guerriero), quindi le impostiamo
	 * qui una volta sola (idempotente): cambia solo l'identita' di classe
	 * (casting/abilita'), non hp/danni che restano quelli fissati dal .mob. */
	if(IS_NPC(ch) && ch->player.iClass != (CLASS_MAGIC_USER | CLASS_BARBARIAN)) {
		int lvl = GET_LEVEL(ch, WARRIOR_LEVEL_IND);
		if(lvl <= 0) {
			lvl = GET_LEVEL(ch, MAGE_LEVEL_IND);
		}
		if(lvl <= 0) {
			lvl = GetMaxLevel(ch);
		}
		ch->player.iClass = CLASS_MAGIC_USER | CLASS_BARBARIAN;
		GET_LEVEL(ch, MAGE_LEVEL_IND)      = lvl;
		GET_LEVEL(ch, BARBARIAN_LEVEL_IND) = lvl;
		GET_LEVEL(ch, WARRIOR_LEVEL_IND)   = 0;
	}

	if(ch->specials.fighting == nullptr) {
		return FALSE;
	}
	/* Se e' "laggato" (disarmato / azione interrotta) non puo' creare il vortice. */
	if(IS_WAITING(ch)) {
		return FALSE;
	}
	/* Non a ogni tick: circa una volta su quattro. */
	if(number(1, 100) > 25) {
		return FALSE;
	}

	struct room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return FALSE;
	}

	/* Raccoglie prima i bersagli (muovere i pg altera la lista della stanza). */
	std::vector<struct char_data*> victims;
	for(struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
		if(t == ch || IS_NPC(t) || !AWAKE(t)) {
			continue;
		}
		victims.push_back(t);
	}

	if(victims.empty()) {
		return FALSE;
	}

	act("$n si avvolge su se stess$b e l'acqua inizia a girare in un $c0012vortice$c0007 "
		"che tutto risucchia!", FALSE, ch, nullptr, nullptr, TO_ROOM);

	for(struct char_data* v : victims) {
		const int dest = kVortexRooms[number(0, kVortexRoomsCount - 1)];
		stop_fighting(v);
		act("$n viene strappat$b dal vortice e sparisce nel buio dell'acqua!",
			FALSE, v, nullptr, nullptr, TO_ROOM);
		send_to_char("Il $c0012vortice$c0007 ti strappa via e ti scaglia lontano, "
					 "nel buio del mare sommerso!\n\r", v);
		char_from_room(v);
		char_to_room(v, dest);
		act("$n viene scaraventat$b qui dalla corrente, in un turbine d'acqua.",
			FALSE, v, nullptr, nullptr, TO_ROOM);
		send_to_char("Devi ritrovare la strada per il covo del Leviatano.\n\r", v);
		do_look(v, "", 0);
		WAIT_STATE(v, PULSE_VIOLENCE);
	}

	/* Il Leviatano, rimasto senza avversari vicini, smette di combattere. */
	if(ch->specials.fighting != nullptr) {
		stop_fighting(ch);
	}

	return TRUE;
}

int NaturalistTeacher(struct char_data* ch, int cmd, const char* arg,
					  void* generic, int type) {
	(void) type;
	struct char_data* mob = static_cast<struct char_data*>(generic);
	const static char* n_skills[] = {
		"air bubble",
		"\n",
	};
	char buf[256];
	int number = 0;
	int charge;

	if(ch == nullptr || mob == nullptr) {
		return FALSE;
	}
	/* Tick/combattimento: nessun comportamento speciale, lascia fare all'AI. */
	if(!cmd) {
		return FALSE;
	}
	if(IS_NPC(ch) || ch->skills == nullptr) {
		return FALSE;
	}

	for(; *arg == ' '; arg++) {
		/* salta gli spazi iniziali */
	}

	if(cmd == CMD_PRACTICE) {
		if(!arg || strlen(arg) == 0) {
			snprintf(buf, sizeof(buf), " air bubble :  %s\n\r",
					 how_good(ch->skills[SPELL_AIR_BUBBLE].learned));
			send_to_char("Aelthuil dice: 'Posso insegnarti una sola arte.'\n\r", ch);
			send_to_char(buf, ch);
			return TRUE;
		}

		number = old_search_block(arg, 0, strlen(arg), n_skills, FALSE);
		send_to_char("Aelthuil dice ", ch);
		if(number < 0) {
			send_to_char("'Non conosco quest'arte.'\n\r", ch);
			return TRUE;
		}
		/* unica skill valida: air bubble */
		if(!HasClass(ch, CLASS_MAGIC_USER) && !HasClass(ch, CLASS_SORCERER) &&
		   !HasClass(ch, CLASS_DRUID)) {
			send_to_char("'la bolla d'aria e' arte di maghi, stregoni e druidi. "
						 "Non fa per te.'\n\r", ch);
			return TRUE;
		}
		if(GetMaxLevel(ch) < 49 && !IS_PRINCE(ch)) {
			send_to_char("'torna quando avrai raggiunto il cinquantunesimo "
						 "livello.'\n\r", ch);
			return TRUE;
		}

		const int sk_num = SPELL_AIR_BUBBLE;
		charge = GetMaxLevel(ch) * COSTO_LEZIONI;

		if(GET_GOLD(ch) < charge) {
			send_to_char("'ma non hai abbastanza monete per pagare.'\n\r", ch);
			return TRUE;
		}
		if(ch->skills[sk_num].learned > 60) {
			send_to_char("'ora devi imparare con la pratica e l'esperienza.'\n\r", ch);
			return TRUE;
		}
		if(ch->specials.spells_to_learn <= 0) {
			send_to_char("'prima devi guadagnare altre sessioni di pratica.'\n\r", ch);
			return TRUE;
		}

		GET_GOLD(ch) -= charge;
		ch->specials.spells_to_learn--;

		if(!IS_SET(ch->skills[sk_num].flags, SKILL_KNOWN)) {
			SET_BIT(ch->skills[sk_num].flags, SKILL_KNOWN);
			if(HasClass(ch, CLASS_MAGIC_USER)) {
				SET_BIT(ch->skills[sk_num].flags, SKILL_KNOWN_MAGE);
			}
			if(HasClass(ch, CLASS_SORCERER)) {
				SET_BIT(ch->skills[sk_num].flags, SKILL_KNOWN_SORCERER);
			}
			if(HasClass(ch, CLASS_DRUID)) {
				SET_BIT(ch->skills[sk_num].flags, SKILL_KNOWN_DRUID);
			}
		}

		send_to_char("'cominciamo.'\n\r", ch);
		ch->skills[sk_num].learned += int_app[(int) GET_INT(ch)].learn;

		if(ch->skills[sk_num].learned >= 95) {
			send_to_char("Aelthuil dice: 'ora sei maestro della bolla d'aria.'\n\r", ch);
		}
		return TRUE;
	}

	return FALSE;
}

} // namespace Alarmud
