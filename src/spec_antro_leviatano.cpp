/* spec_antro_leviatano.cpp
 * Procedure speciali dell'Antro del Leviatano (zona 85). C++17.
 *
 * leviathan_vortex (mob 8505): a ogni tick di combattimento, se il Leviatano NON
 *   e' "laggato" (IS_WAITING, p.es. dopo un disarm o un comando che ne interrompe
 *   le azioni), con una certa probabilita' genera un vortice acquatico che risucchia
 *   i personaggi presenti e li scaglia in stanze diverse del mare sommerso. I pg
 *   devono tornare nel covo (8519) per riprendere il combattimento.
 *   Nei tick senza vortice puo' invece soffiare su tutti i presenti, a caso un
 *   getto d'acqua bollente (fuoco) o una corrente gelida (freddo): danno fisso, dimezzato dal tiro salvezza sui soffi.
 *
 *   Quando non combatte rigenera lentamente (kRestHeal).
 *   Alla morte paga le rune (PayBossRunes) al gruppo che l'ha ucciso.
 *
 * HighPriestSoul (mob 8515): se non e' laggata fa gettare le armi ai giocatori; se
 *   sono in piu' d'uno si colpiscono fra loro, se e' uno solo perde un round.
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
#include "character_item_loss.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "multiclass.hpp"
#include "regen.hpp"
#include "shop.hpp"
#include "skills.hpp"
#include "spec_nebbiearcane.hpp"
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

/* Non reagisce a nessun comando: e' il vortice a cercarla sullo scudo di chi
 * sta per essere trascinato via (vedi wears_leviathan_scale). */
int LeviathanScale(struct char_data* ch, int cmd, const char* arg,
				   void* generic, int type) {
	(void) ch;
	(void) cmd;
	(void) arg;
	(void) generic;
	(void) type;
	return FALSE;
}

static bool wears_leviathan_scale(const struct char_data* v) {
	const struct obj_data* const shield = v->equipment[WEAR_SHIELD];
	return shield != nullptr && shield->item_number >= 0 &&
		   obj_index[shield->item_number].func ==
		   reinterpret_cast<genericspecial_func>(LeviathanScale);
}

bool leviathan_scale_absorbs(const struct char_data* attacker, const struct char_data* victim) {
	return attacker != nullptr && victim != nullptr && IS_NPC(attacker) && attacker->nr >= 0 &&
		   mob_index[attacker->nr].func == reinterpret_cast<genericspecial_func>(leviathan_vortex) &&
		   wears_leviathan_scale(victim);
}

/* I soffi: bollente (fuoco) o gelido (freddo), con i tipi di danno dei soffi dei draghi.
 * Non usano BreathWeapon: li' il danno e' pari agli hp massimi di chi soffia. */
static constexpr int kBreathChance = 24; /* sui tick senza vortice: circa 18% totale */
static constexpr int kBreathMinDam = 200;
static constexpr int kBreathMaxDam = 300;

static bool breath_can_hit(struct char_data* ch, struct char_data* t) {
	return t != ch && !IS_IMMORTAL(t) &&
		   (IS_PC(t) || IS_AFFECTED(t, AFF_CHARM)) &&
		   !area_target_untouchable(ch, t);
}

static int leviathan_breath(struct char_data* ch) {
	struct room_data* const rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return FALSE;
	}

	std::vector<struct char_data*> victims;
	for(struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
		if(breath_can_hit(ch, t)) {
			victims.push_back(t);
		}
	}
	if(victims.empty()) {
		return FALSE;
	}

	const bool cold = number(0, 1) == 0;
	act(cold ? "$n spalanca le fauci e soffia una corrente d'acqua $c0014gelida$c0007!" :
		"$n spalanca le fauci e soffia un getto d'$c0012acqua$c0007 $c0009bollente$c0007!",
		FALSE, ch, nullptr, nullptr, TO_ROOM);

	const SpellpowerSuppressGuard no_spellpower;
	for(struct char_data* v : victims) {
		/* Un colpo precedente puo' aver cambiato chi c'e' nella stanza. */
		bool here = false;
		for(struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
			if(t == v) {
				here = true;
				break;
			}
		}
		if(!here || char_pending_extract(v)) {
			continue;
		}
		int dam = number(kBreathMinDam, kBreathMaxDam);
		if(saves_spell(v, SAVING_BREATH)) {
			dam /= 2;
			send_to_char(cold ?
						 "Ti scansi in tempo: il gelo ti investe solo in parte.\n\r" :
						 "Ti scansi in tempo: il getto ti investe solo in parte.\n\r", v);
		}
		else {
			send_to_char(cold ?
						 "Il gelo ti investe in pieno e ti morde fino alle ossa!\n\r" :
						 "Il getto ti investe in pieno!\n\r", v);
		}
		if(wears_leviathan_scale(v)) {
			/* il danno lo dimezza DamageTrivia, vedi leviathan_scale_absorbs */
			send_to_char("La scaglia del Leviatano assorbe meta' del soffio!\n\r", v);
		}
		if(MissileDamage(ch, v, dam, cold ? SPELL_FROST_BREATH : SPELL_FIRE_BREATH, 5) == SubjectDead ||
				char_pending_extract(ch)) {
			break;
		}
	}
	return TRUE;
}

/* BossKill ne darebbe 4 (dipendono dal livello). */
static constexpr int kLeviathanRunes = 10;
/* Hp recuperati a ogni battito (PULSE_MOBILE, 9 secondi) quando non combatte. */
static constexpr int kRestHeal = 30;

int leviathan_vortex(struct char_data* ch, int cmd, const char* arg,
					 void* generic, int type) {
	(void) cmd;
	(void) arg;
	(void) generic;

	if(ch == nullptr) {
		return FALSE;
	}
	if(type == EVENT_DEATH) {
		return PayBossRunes(ch, kLeviathanRunes) ? TRUE : FALSE;
	}
	/* Tutto il resto solo sul battito periodico. */
	if(type != EVENT_TICK) {
		return FALSE;
	}

	/* Fuori combattimento recupera le forze; poi lascia fare all'AI. */
	if(ch->specials.fighting == nullptr) {
		if(GET_POS(ch) > POSITION_STUNNED && GET_HIT(ch) < GET_MAX_HIT(ch)) {
			alter_hit(ch, -kRestHeal); /* negativo = cura, fino al massimo */
		}
		return FALSE;
	}
	/* Se e' "laggato" (disarmato / azione interrotta) non fa ne' vortice ne' soffi. */
	if(IS_WAITING(ch)) {
		return FALSE;
	}
	/* Vortice circa una volta su quattro; altrimenti, a volte, un soffio. */
	if(number(1, 100) > 25) {
		return number(1, 100) <= kBreathChance ? leviathan_breath(ch) : FALSE;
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
		if(wears_leviathan_scale(v)) {
			send_to_char("Il $c0012vortice$c0007 ti investe, ma riesci a resistere grazie "
						 "alla scaglia del Leviatano!\n\r", v);
			act("$n resiste al vortice, al riparo della scaglia del Leviatano.",
				FALSE, v, nullptr, nullptr, TO_ROOM);
			continue;
		}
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

	/* Trascinato via il suo avversario, il Leviatano si volta verso chi lo sta
	 * ancora combattendo; se non e' rimasto nessuno, smette. */
	if(ch->specials.fighting != nullptr && ch->specials.fighting->in_room != ch->in_room) {
		stop_fighting(ch);
		for(struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
			if(t != ch && t->specials.fighting == ch) {
				set_fighting(ch, t);
				break;
			}
		}
	}

	return TRUE;
}

/* L'anima del sacerdote supremo (mob 8515). I colpi che i giocatori si danno
 * fra loro sono inferti dall'anima: cosi' non scatta il blocco del pkill, e una
 * morte non lascia il flag PKILLER ne' la sua perdita di esperienza. */
static constexpr int kSoulChance = 25;
static constexpr int kSoulMaxAttacks = 4;

static bool soul_can_reach(struct char_data* soul, struct char_data* t) {
	return t != soul && IS_PC(t) && !IS_IMMORTAL(t) && AWAKE(t) &&
		   !area_target_untouchable(soul, t);
}

static bool in_room_list(const struct room_data* rp, const struct char_data* who) {
	for(const struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
		if(t == who) {
			return !char_pending_extract(who);
		}
	}
	return false;
}

/** Getta a terra l'arma impugnata e quella tenuta nell'altra mano. */
static void throw_weapons(struct char_data* v, const struct char_data* soul) {
	for(const int pos : {WIELD, HOLD}) {
		if(v->equipment[pos] == nullptr || ITEM_TYPE(v->equipment[pos]) != ITEM_WEAPON) {
			continue;
		}
		struct obj_data* const weapon = unequip_char(v, pos);
		if(weapon == nullptr) {
			continue;
		}
		act("Le tue dita si aprono da sole: getti a terra $p.", FALSE, v, weapon, nullptr, TO_CHAR);
		act("$n getta a terra $p.", FALSE, v, weapon, nullptr, TO_ROOM);
		character_item_loss_log(v, weapon, kItemLossDisarm, "by " + item_loss_pc_name(soul));
		obj_to_room(weapon, v->in_room);
	}
}

int HighPriestSoul(struct char_data* ch, int cmd, const char* arg,
				   void* generic, int type) {
	(void) cmd;
	(void) arg;
	(void) generic;

	if(type != EVENT_TICK || ch == nullptr || ch->specials.fighting == nullptr ||
			IS_WAITING(ch) || number(1, 100) > kSoulChance) {
		return FALSE;
	}
	const struct room_data* const rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return FALSE;
	}
	std::vector<struct char_data*> victims;
	for(struct char_data* t = rp->people; t != nullptr; t = t->next_in_room) {
		if(soul_can_reach(ch, t)) {
			victims.push_back(t);
		}
	}
	if(victims.empty()) {
		return FALSE;
	}

	act("$n alza una mano, e per un istante ogni pensiero nella stanza e' il suo.",
		FALSE, ch, nullptr, nullptr, TO_ROOM);
	for(struct char_data* v : victims) {
		throw_weapons(v, ch);
	}

	if(victims.size() == 1) {
		struct char_data* const v = victims.front();
		act("$c0010Una paura piu' antica di te ti paralizza!$c0007", FALSE, v, nullptr, nullptr, TO_CHAR);
		act("$c0010La paura paralizza $n!$c0007", FALSE, v, nullptr, nullptr, TO_ROOM);
		if(v->specials.fighting != nullptr) {
			/* niente attacchi in questo round: riprende quando viene colpito */
			stop_fighting(v);
		}
		WAIT_STATE(v, PULSE_VIOLENCE);
		return TRUE;
	}

	for(std::size_t i = 0; i < victims.size(); ++i) {
		struct char_data* const from = victims[i];
		struct char_data* const to = victims[(i + 1) % victims.size()];
		if(!in_room_list(rp, from) || !in_room_list(rp, to)) {
			continue; /* morto o portato via da un colpo precedente */
		}
		act("Le tue mani non ti obbediscono piu': ti avventi su $N!", FALSE, from, nullptr, to, TO_CHAR);
		act("$n, con lo sguardo vuoto, si avventa su di te!", FALSE, from, nullptr, to, TO_VICT);
		act("$n, con lo sguardo vuoto, si avventa su $N!", FALSE, from, nullptr, to, TO_NOTVICT);
		const int attacks = std::clamp(static_cast<int>(from->mult_att), 1, kSoulMaxAttacks);
		const int dam = attacks * std::max(1, number(2, 8) + GET_DAMROLL(from));
		if(damage(ch, to, dam, TYPE_HIT, 5) == SubjectDead || char_pending_extract(ch)) {
			break;
		}
	}
	return TRUE;
}

static constexpr int kDiaryVnum = 8510;
static constexpr int kCarvedStoneVnum = 8515;

/** Consegna del diario ad Aelthuil: lo tiene e da' in cambio il frammento inciso.
 *  false = non era il diario per lui, il comando give prosegue come al solito. */
static bool give_diary(struct char_data* ch, struct char_data* mob, const char* arg) {
	char obj_name[MAX_INPUT_LENGTH];
	char vict_name[MAX_INPUT_LENGTH];
	arg = one_argument(arg, obj_name);
	one_argument(arg, vict_name);
	if(*obj_name == '\0' || *vict_name == '\0' || get_char_room_vis(ch, vict_name) != mob) {
		return false;
	}
	if(strncasecmp(obj_name, "all", 3) == 0) {
		do_say(mob, "Una cosa alla volta, per favore.", 0);
		return true;
	}
	struct obj_data* const diary = get_obj_in_list_vis(ch, obj_name, ch->carrying);
	if(diary == nullptr || diary->item_number < 0 ||
			obj_index[diary->item_number].iVNum != kDiaryVnum) {
		return false;
	}
	const int stone_nr = real_object(kCarvedStoneVnum);
	struct obj_data* const stone = stone_nr >= 0 ? read_object(stone_nr, REAL) : nullptr;
	if(stone == nullptr) {
		mudlog(LOG_SYSERR, "give_diary: oggetto %d non caricabile", kCarvedStoneVnum);
		return false;
	}

	act("Dai $p a $N.", FALSE, ch, diary, mob, TO_CHAR);
	act("$n da' $p a $N.", FALSE, ch, diary, mob, TO_ROOM);
	obj_from_char(diary);
	extract_obj(diary);

	do_say(mob, "Il mio diario! Pensavo di averlo perso per sempre... Tieni, questo potrebbe esserti utile.", 0);
	obj_to_char(stone, ch);
	act("$n ti da' $p.", FALSE, mob, stone, ch, TO_VICT);
	act("$n da' $p a $N.", FALSE, mob, stone, ch, TO_NOTVICT);
	return true;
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
	/* Prima del controllo sugli NPC: un polimorfato perderebbe il diario. */
	if(cmd == CMD_GIVE) {
		return give_diary(ch, mob, arg) ? TRUE : FALSE;
	}
	if(IS_NPC(ch) || ch->skills == nullptr) {
		return FALSE;
	}

	for(; *arg == ' '; arg++) {
		/* salta gli spazi iniziali */
	}

	if(shop_command(ch, mob, cmd, arg)) {
		return TRUE;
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
						 "Non fa per te, ma posso venderti una fiala.'\n\r", ch);
			return TRUE;
		}
		if(GetMaxLevel(ch) < 49 && !IS_PRINCE(ch)) {
			send_to_char("'torna quando avrai raggiunto il quarantanovesimo "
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
