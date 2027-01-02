/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD */
/* $Id: magic.c,v 1.3 2002/03/14 21:48:56 Thunder Exp $ */
/***************************  System  include ************************************/
#include <cstdio>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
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
#include "utility.hpp"
#include "maximums.hpp"
#include "procarea.hpp"
/***************************  Local    include ************************************/
#include "magic.hpp"
#include "act.info.hpp"
#include "act.obj.hpp"
#include "act.wizard.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "magic2.hpp"
#include "magicutils.hpp"
#include "phase_boss.hpp"
#include "modify.hpp"
#include "opinion.hpp"
#include "pedit.hpp"
#include "regen.hpp"
#include "skills.hpp"
#include "spec_procs.hpp"
#include "spec_procs2.hpp"
#include "spec_procs4.hpp"
#include "spell_parser.hpp"
#include "spells1.hpp"
#include "spells2.hpp"
#include "object_instance.hpp"
#include "character_item_loss.hpp"
#include "toon_migration.hpp"
namespace Alarmud {


/* For future use in blinding those with infravision who are fireballed
   or otherwise subjected to lotsa heat quickly in dark rooms. */

void heat_blind(struct char_data* ch) {
	struct affected_type af;
	byte tmp;

	tmp=number(1,4);

	if(!ch) {              /* Dunno if this does anything */
		return;
	}

	if(IS_AFFECTED(ch, AFF_BLIND)) {
		return;                        /* no affect */
	}
	else if((IS_DARK(ch->in_room)) && (!IS_IMMORTAL(ch)) &&
			(!IS_AFFECTED(ch, AFF_TRUE_SIGHT)) &&
			(IS_AFFECTED(ch, AFF_INFRAVISION)))  {
		send_to_char("Aaarrrggghhh!!! La $c0015luce$c0007 ti $c0008acceca$c0007!!!\n\r", ch);
		af.type      = SPELL_BLINDNESS;
		af.location  = APPLY_HITROLL;
		af.modifier  = -4;  /* Make hitroll worse */
		af.duration  = tmp;
		af.bitvector = AFF_BLIND;
		affect_to_char(ch, &af);
	}
}


/* Offensive Spells */

void spell_magic_missile(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	int dam;

	assert(victim && ch);

	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	dam = dice(static_cast<int>((level / 2))+1,4)+(level / 2)+1;

	if(affected_by_spell(victim,SPELL_SHIELD)) {
		dam = 0;
	}

	MissileDamage(ch, victim, dam, SPELL_MAGIC_MISSILE, 5);
}



void spell_chill_touch(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;
	int dam;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	dam = number(level, 3*level);

	const bool saved = saves_spell(victim, SAVING_SPELL);
	if(!saved) {
		af.type      = SPELL_CHILL_TOUCH;
		af.duration  = 6;
		af.modifier  = -1;
		af.location  = APPLY_STR;
		af.bitvector = 0;
		affect_join(victim, &af, TRUE, FALSE);
	}
	dam = SpellDamageBeforeApply(ch, dam, SPELL_CHILL_TOUCH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	damage(ch, victim, dam, SPELL_CHILL_TOUCH, 5);
}

void spell_burning_hands(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	struct char_data* tmp_victim, *temp;

	assert(ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = dice(1,4) + level/2 + 1;

	send_to_char("Dalle tue mani si sprigionano lingue di $c0001fuoco$c0007!\n\r", ch);
	act("Ad un gesto di $n lingue di $c0001fuoco$c0007 scaturiscono dalle sue mani!\n\r",
		FALSE, ch, 0, 0, TO_ROOM);

	bool area_skipped = false; /* Blocco minimo: intoccabili saltati, il ciclo continua */
	for(tmp_victim = real_roomp(ch->in_room)->people; tmp_victim;
			tmp_victim = temp) {
		temp = tmp_victim->next_in_room;
		if(area_spell_untouchable(ch, tmp_victim)) {
			area_skipped = true;
			continue;
		}
		if((ch->in_room == tmp_victim->in_room) && (ch != tmp_victim)) {
			if(!in_group(ch, tmp_victim)) {
				act("$c0001Vieni raggiunt$b dalle fiamme!\n\r",
					FALSE, ch, 0, tmp_victim, TO_VICT);
				heat_blind(tmp_victim);
				const bool saved = saves_spell(tmp_victim, SAVING_SPELL);
				const int hit_dam =
					SpellDamageBeforeApply(ch, base_dam, SPELL_BURNING_HANDS, saved, true);
				SpellpowerSuppressGuard no_double_sp;
				MissileDamage(ch, tmp_victim, hit_dam, SPELL_BURNING_HANDS, 5);
			}
			else {
				act("Fortunatamente riesci ad evitare le $c0001fiamme$c0007.\n\r",
					FALSE, ch, 0, tmp_victim, TO_VICT);
				heat_blind(tmp_victim);
			}
		}
	}
	area_skip_notice(ch, area_skipped);
}



void spell_shocking_grasp(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {
	int dam;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	dam = number(1,8)+level;

	if(GET_HIT(victim) < -4 && IsHumanoid(victim) &&
			!IsUndead(victim)) {
		act("$n pronuncia a voce alta '$c0012clear$c0007', e tocca il torace di $N.",
			FALSE,ch, 0, victim, TO_ROOM);
		GET_HIT(victim) +=dam;
		alter_hit(victim,0);
		update_pos(victim);
		return;
	}

	if(!HitOrMiss(ch, victim, CalcThaco(ch, victim))) {
		dam = 0;
	}

	damage(ch, victim, dam, SPELL_SHOCKING_GRASP, 5);
}



void spell_lightning_bolt(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = dice(level,6);

	const bool saved = saves_spell(victim, SAVING_SPELL);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_LIGHTNING_BOLT, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	MissileDamage(ch, victim, hit_dam, SPELL_LIGHTNING_BOLT, 5);
}



void spell_colour_spray(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = 4 * level;

	const bool saved = saves_spell(victim, SAVING_SPELL);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_COLOUR_SPRAY, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	MissileDamage(ch, victim, hit_dam, SPELL_COLOUR_SPRAY, 5);

}


namespace {

constexpr int kNecroticPcCap = 50;                      // un PG conta al massimo +50 per il danno (come PreProcDam)
constexpr int kNecroticImmune = 100;                    // mob: totale >= +100 = immune
constexpr int kNecroticSuscThreshold = -50;             // totale <= -50 = suscettibile (fallisce sempre il tiro)
constexpr long long kDrainXpCapPerLevel = 5000;         // furto xp: mob colpito, PG colpito da PG
constexpr long long kDrainXpCapPcByMob = 50000000LL;    // furto xp: PG colpito da un mob (10%)

/** Resistenza necrotic usata per il DANNO: stessa regola di PreProcDam (PG max +50). */
int NecroticDamageResistance(const char_data* c) {
	int r = GetEffectiveResistance(c, IMM_DRAIN);
	if(IS_PC(c) && r > kNecroticPcCap) {
		r = kNecroticPcCap;
	}
	return r;
}

/** Immune al necrotic: solo i mob (bit M_immune o totale >= +100). Un PG non lo e' mai. */
bool IsNecroticImmune(const char_data* c) {
	if(IS_PC(c)) {
		return false;
	}
	return IS_SET(c->M_immune, IMM_DRAIN) ||
		   GetEffectiveResistance(c, IMM_DRAIN) >= kNecroticImmune;
}

/** base * (100 - r) / 100: con r negativo aumenta (-50 = +50%). Mai negativo, mai oltre un int. */
int ScaleByNecroticResistance(long long base, int r) {
	if(base <= 0) {
		return 0;
	}
	const long long pct = std::clamp(100 - r, 0, 200);
	const long long scaled = base * pct / 100;
	return static_cast<int>(std::min<long long>(scaled, std::numeric_limits<int>::max()));
}

/** Ritorno di fiamma su chi lancia: meta' del danno, ridotto dalla sua resistenza necrotic. */
void NecroticBackfire(struct char_data* ch, int spell_dam) {
	if(IsNecroticImmune(ch)) {
		send_to_char("Il tuo incantesimo fallisce miseramente.\n\r", ch);
		return;
	}
	send_to_char("Il tuo incantesimo ti si ritorce contro!\n\r", ch);
	const int dam = ScaleByNecroticResistance(spell_dam / 2, NecroticDamageResistance(ch));
	if(dam > 0) {
		/* TYPE_SUFFERING: damage(ch, ch, ...) con SPELL_ENERGY_DRAIN verrebbe rifiutato
		 * da DamDetailsOk; la resistenza e' gia' applicata qui sopra. */
		damage(ch, ch, dam, TYPE_SUFFERING, 5);
	}
}

/** Esperienza rubata da un tiro salvezza fallito. Va chiamata PRIMA di damage(): la vittima puo' morire. */
void DrainEnergyExperience(struct char_data* ch, struct char_data* victim, int resistance) {
	const long long victim_exp = std::max<long long>(0, GET_EXP(victim));
	const int victim_level = std::max<int>(1, GetMaxLevel(victim));
	const bool victim_is_pc = IS_PC(victim);
	const bool caster_gains = (ch != victim) && (!victim_is_pc || IS_PC(ch));

	long long base = 0;
	if(!victim_is_pc || caster_gains) {
		/* mob colpito, oppure PG colpito da un altro PG: exp / livello, tetto 5000 */
		base = std::min(victim_exp / victim_level, kDrainXpCapPerLevel);
	}
	else {
		/* PG colpito da un mob (o da se' stesso con la pozione): 10%, tetto 50 milioni */
		base = std::min(victim_exp / 10, kDrainXpCapPcByMob);
	}

	int loss = ScaleByNecroticResistance(base, resistance);
	loss = static_cast<int>(std::min<long long>(loss, std::max<long long>(0, victim_exp - 1)));

	if(!victim_is_pc) {
		/* Solo i mob perdono HP massimi (minimo 1), mai i PG */
		const int hp_loss = GET_MAX_HIT(victim) / victim_level;
		victim->points.max_hit = static_cast<sh_int>(std::max(1, victim->points.max_hit - hp_loss));
		victim->points.hit = static_cast<sh_int>(std::max(1, victim->points.hit - hp_loss));
	}

	if(loss <= 0) {
		return;
	}
	GET_EXP(victim) -= loss;

	if(victim_is_pc) {
		std::string msg = "$c0005Hai perso $c0013" + std::to_string(loss) + " $c0005" +
						  (loss == 1 ? "punto" : "punti") + " esperienza.\n\r";
		send_to_char(msg.c_str(), victim);
	}
	if(caster_gains) {
		/* al limite (int o gilda) entra solo quel che ci sta; la vittima perde comunque tutto */
		const int added = add_exp_checked(ch, loss);
		if(added > 0) {
			std::string msg = "$c0005Guadagni $c0013" + std::to_string(added) + " $c0005" +
							  (added == 1 ? "punto" : "punti") + " esperienza.\n\r";
			send_to_char(msg.c_str(), ch);
		}
	}
}

} // namespace

/* Energy drain: danno necrotic dice(level,7) con spellpower, tiro salvezza unico.
 * Fallito: danno pieno + furto di esperienza (scalato dalla resistenza necrotic).
 * Superato: meta' danno, niente furto. Vittima immune (solo mob): ritorno di fiamma. */
void spell_energy_drain(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	if(ch == nullptr || victim == nullptr) {
		return;
	}
	if(level < 0 || level > ABS_MAX_LVL) {
		return;
	}

	const bool self_cast = (ch == victim); /* pozione */
	if(!self_cast && combat_is_denied(ch, victim, SPELL_ENERGY_DRAIN)) {
		return; /* pace, intoccabile, PK negato: prima di toccare l'esperienza */
	}

	if(IS_IMMORTAL(victim)) {
		if(!self_cast) {
			send_to_char("Un misero mortale cerca di risucchiare la tua energia...\n\r", victim);
		}
		return;
	}

	const int base_dam = dice(level, 7);

	if(IsNecroticImmune(victim)) {
		if(self_cast) {
			send_to_char("Il tuo incantesimo fallisce miseramente.\n\r", ch);
		}
		else {
			ImmunityMessages(ch, victim, SPELL_ENERGY_DRAIN);
			NecroticBackfire(ch, SpellDamageBeforeApply(ch, base_dam, SPELL_ENERGY_DRAIN, false, false));
		}
		return;
	}

	/* Resistenza piena (-100..+100): decide suscettibilita' e furto di esperienza. */
	const int resistance = GetEffectiveResistance(victim, IMM_DRAIN);
	const bool saved =
		(resistance > kNecroticSuscThreshold) && saves_spell(victim, SAVING_SPELL);

	if(!saved) {
		if(!IS_IMMORTAL(ch)) {
			apply_alignment_delta(ch, -200); /* il minimo (-1000) e' applicato da set_alignment */
		}
		if(GetMaxLevel(victim) <= 1) {
			SpellpowerSuppressGuard no_double_sp;
			damage(ch, victim, 100, SPELL_ENERGY_DRAIN, 5); /* Kill the sucker */
			return;
		}
		/* xp e HP prima di damage(): la vittima puo' morire */
		DrainEnergyExperience(ch, victim, resistance);
		send_to_char("$c0008La tua energia vitale viene risucchiata!\n\r", victim);
	}

	const int dam = SpellDamageBeforeApply(ch, base_dam, SPELL_ENERGY_DRAIN, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	damage(ch, victim, dam, SPELL_ENERGY_DRAIN, 5);
	/* victim puo' essere morta: da qui in poi non viene piu' toccata */
}



void spell_fireball(byte level, struct char_data* ch,
					struct char_data* victim, struct obj_data* obj) {
	struct char_data* tmp_victim, *temp;

	assert(ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = dice(level,8);
	bool area_skipped = false; /* Blocco minimo: intoccabili saltati, il ciclo continua */
	for(tmp_victim = character_list; tmp_victim; tmp_victim = temp) {
		temp = tmp_victim->next;
		if(area_spell_untouchable(ch, tmp_victim)) {
			area_skipped = true;
			continue;
		}
		if((ch->in_room == tmp_victim->in_room) && (ch != tmp_victim)) {
			if(!in_group(ch,tmp_victim) && !IS_IMMORTAL(tmp_victim)) {
				const bool saved = saves_spell(tmp_victim, SAVING_SPELL);
				const int hit_dam =
					SpellDamageBeforeApply(ch, base_dam, SPELL_FIREBALL, saved, false);
				heat_blind(tmp_victim);
				SpellpowerSuppressGuard no_double_sp;
				MissileDamage(ch, tmp_victim, hit_dam, SPELL_FIREBALL, 5);
			}
			else {
				act("Riesci ad evitare la $c0001massa infuocata$c0007!\n\r",
					FALSE, ch, 0, tmp_victim, TO_VICT);
				heat_blind(tmp_victim);
			}
		}
		else {
			if(tmp_victim->in_room != NOWHERE) {
				if(real_roomp(ch->in_room)->zone ==
						real_roomp(tmp_victim->in_room)->zone) {
					send_to_char("Senti un $c0008boato$c0007 ed un soffio di aria $c0001rovente$c0007 sul volto.\n\r", tmp_victim);
				}
			}
		}
	}
	area_skip_notice(ch, area_skipped);
}


namespace {

[[nodiscard]] bool magic_viewer_has_pwp(const char_data* to, unsigned long flag) {
	if(to == nullptr) {
		return false;
	}
	const char_data* who = (to->desc && to->desc->original) ? to->desc->original : to;
	return IS_SET(who->player.user_flags, flag);
}

[[nodiscard]] bool magic_same_group(char_data* to, char_data* attacker) {
	if(to == nullptr || attacker == nullptr) {
		return false;
	}
	char_data* a = attacker;
	if(IS_NPC(a) && a->master != nullptr) {
		a = a->master;
	}
	if(a == to) {
		return true;
	}
	return in_group_strict(to, a) || in_group_strict(a, to);
}

// PWP: [N] a chi lancia, [-N] a chi subisce (niente "-" se 0).
void quake_pwp_attacker(std::string& msg, int dam) {
	msg += " $c0003[";
	msg += std::to_string(std::max(dam, 0));
	msg += "]$c0007";
}

void quake_pwp_victim(std::string& msg, int dam) {
	msg += " $c0001[";
	if(dam > 0) {
		msg += "-";
	}
	msg += std::to_string(std::max(dam, 0));
	msg += "]$c0007";
}

void send_room_heal_line(const char* room_msg, struct char_data* ch,
						 struct char_data* victim, int healpoints) {
	if(ch == nullptr || room_msg == nullptr || *room_msg == '\0') {
		return;
	}
	room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return;
	}
	std::string pwp_line = room_msg;
	pwp_line += (healpoints < 0) ? " $c0001[" : " $c0014[";
	pwp_line += std::to_string(healpoints);
	pwp_line += "]$c0007";
	for(char_data* to = rp->people; to != nullptr; to = to->next_in_room) {
		if(to == ch || to == victim) {
			continue;
		}
		act_to_one(magic_viewer_has_pwp(to, PWP_ALL_MODE) ? pwp_line.c_str() : room_msg,
				   false, ch, nullptr, victim, to);
	}
}

// Livello <= 4: la terra inghiotte la vittima invece di farla cadere.
[[nodiscard]] bool quake_swallows(char_data* victim) {
	return GetMaxLevel(victim) <= 4;
}

} // namespace

void earthquake_messages(struct char_data* ch, struct char_data* victim, int dam) {
	if(ch == nullptr || victim == nullptr) {
		return;
	}
	std::string to_ch;
	std::string to_vict;
	const char* to_room = nullptr;
	if(quake_swallows(victim)) {
		if(dam > 0) {
			to_ch = "La terra si apre ed inghiotte $N!";
			to_vict = "La terra si apre e ti inghiotte!";
			to_room = "La terra si apre ed inghiotte $N!";
		}
		else {
			to_ch = "La terra si apre sotto $N, che per un pelo non ci finisce dentro!";
			to_vict = "La terra si apre sotto di te, ma per un pelo non ci finisci dentro!";
			to_room = "La terra si apre sotto $N, che per un pelo non ci finisce dentro!";
		}
	}
	else if(dam > 0) {
		to_ch = "$N cade a terra e si fa male!";
		to_vict = "Cadi a terra e ti fai male!";
	}
	else {
		to_ch = "$N barcolla ma resta in piedi!";
		to_vict = "Barcolli ma resti in piedi!";
	}
	if(magic_viewer_has_pwp(ch, PWP_MODE)) {
		quake_pwp_attacker(to_ch, dam);
	}
	act(to_ch.c_str(), false, ch, nullptr, victim, TO_CHAR);
	if(magic_viewer_has_pwp(victim, PWP_MODE)) {
		quake_pwp_victim(to_vict, dam);
	}
	act(to_vict.c_str(), false, ch, nullptr, victim, TO_VICT);
	if(to_room != nullptr) {
		if(room_data* rp = real_roomp(ch->in_room); rp != nullptr) {
			for(char_data* to = rp->people; to != nullptr; to = to->next_in_room) {
				if(to == ch || to == victim) {
					continue;
				}
				if(magic_viewer_has_pwp(to, PWP_ALL_MODE)) {
					std::string line = to_room;
					if(magic_same_group(to, ch)) {
						quake_pwp_attacker(line, dam);
					}
					else {
						quake_pwp_victim(line, dam);
					}
					act_to_one(line.c_str(), false, ch, nullptr, victim, to);
				}
				else {
					act_to_one(to_room, false, ch, nullptr, victim, to);
				}
			}
		}
	}
}

// Firma fissa: e' nella tabella spell (spell_pointer) e chiamata da
// cast_earthquake; victim/obj non servono (colpisce tutta la stanza).
void spell_earthquake(byte level, struct char_data* ch,
					  struct char_data* /*victim*/, struct obj_data* /*obj*/) {
	assert(ch);
	const int lvl = static_cast<int>(level);
	if(lvl < 0 || lvl > ABS_MAX_LVL) {
		return;
	}

	const int dam = dice(1, 4) + lvl + 1;

	send_to_char("$c0003La terra sotto di te inizia a tremare!\n\r", ch);
	act("$c0003Ad un gesto di $n $c0003la terra trema e si scuote.",
		false, ch, nullptr, nullptr, TO_ROOM);

	// Stanza del lanciatore, letta una volta: serve per il tremito in zona.
	const room_data* const ch_room =
		(ch->in_room != NOWHERE) ? real_roomp(ch->in_room) : nullptr;

	// next salvato prima del danno: tmp_victim puo' morire ed essere liberato.
	char_data* next = nullptr;
	/* Blocco minimo: intoccabili annunciati prima del ciclo, che ha return interni. */
	bool area_skipped = false;
	for(char_data* u = real_roomp(ch->in_room)->people; u != nullptr; u = u->next_in_room) {
		if(area_spell_untouchable(ch, u)) {
			area_skipped = true;
		}
	}
	area_skip_notice(ch, area_skipped);
	for(char_data* tmp_victim = character_list; tmp_victim != nullptr; tmp_victim = next) {
		next = tmp_victim->next;
		if(area_spell_untouchable(ch, tmp_victim)) {
			continue;
		}

		// Il lanciatore ha gia' avuto il suo messaggio.
		if(tmp_victim == ch) {
			continue;
		}
		// Fuori stanza: solo il tremito, se stessa zona.
		if(tmp_victim->in_room != ch->in_room) {
			if(ch_room == nullptr || tmp_victim->in_room == NOWHERE) {
				continue;
			}
			const room_data* const vict_room = real_roomp(tmp_victim->in_room);
			if(vict_room != nullptr && vict_room->zone == ch_room->zone) {
				send_to_char("$c0003La terra trema...\n\r", tmp_victim);
			}
			continue;
		}

		// Compagni di gruppo e immortali non si fanno male.
		if(in_group(ch, tmp_victim) || IS_IMMORTAL(tmp_victim)) {
			act("Per poco non cadi facendoti male!",
				false, ch, nullptr, tmp_victim, TO_VICT);
			continue;
		}

		// Inghiottito: danno oltre i max hp (le riduzioni valgono comunque).
		const int to_deal = quake_swallows(tmp_victim) ? GET_MAX_HIT(tmp_victim) + 30 : dam;

		// Il testo col danno FINALE lo stampa DamageMessages (earthquake_messages),
		// come per kick/springleap.
		const int hp_before = GET_HIT(tmp_victim);
		const DamageResult res = MissileDamage(ch, tmp_victim, to_deal, SPELL_EARTHQUAKE, 5);
		if(res == SubjectDead) {
			// ch morto (es. fireshield): puo' essere gia' liberato.
			return;
		}
		if(res == AllLiving && GET_HIT(tmp_victim) >= hp_before &&
				!IsDamageImmune(tmp_victim, SPELL_EARTHQUAKE)) {
			// Nessun danno (assorbito, annullato): scampato. Immune: l'ha detto DamageMessages.
			earthquake_messages(ch, tmp_victim, 0);
		}
		// VictimDead: tmp_victim puo' essere liberato, non si tocca piu'.
	}
}



void spell_dispel_evil(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	int dam=1;
	assert(ch && victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(IS_PC(victim) || IS_POLY(victim)) {
		send_to_char("Non riesci a scacciarlo.\n\r", ch);
		return;
	}


	if(IsExtraPlanar(victim)) {
		if(IS_EVIL(ch)) {
			send_to_char("Non hai lo $c0015spirito$c0007 adatto per scacciare una $c0001creatura malvagia$c0007.\n\r", ch);
			return;
		}
		else {
			if(IS_GOOD(victim)) {
				act("La sua $c0014bonta'$c0007 protegge $N.", FALSE, ch, 0, victim, TO_CHAR);
				return;
			}
		}
		if(!saves_spell(victim, SAVING_SPELL)) {
			act("$c0014$n scaccia $N $c0014da questo piano di esistenza.", TRUE, ch, 0, victim, TO_NOTVICT);
			act("$c0014Scacci $N $c0014da questo piano di esistenza.", TRUE, ch, 0, victim, TO_CHAR);
			act("$c0014$n ti scaccia da questo piano di esistenza.", TRUE, ch, 0, victim,TO_VICT);
			gain_exp(ch, MIN(GET_EXP(victim)/2, 150000));
			extract_char(victim);
		}
		else {
			act("$N resiste all'attacco.",TRUE, ch, 0, victim, TO_CHAR);
			act("Resisti all'attacco di $n.", TRUE, ch, 0, victim, TO_VICT);
			damage(ch, victim, dam, SPELL_EARTHQUAKE, 5);
		}
	}
	else {
		act("$N ti ride in faccia.", TRUE, ch, 0, victim, TO_CHAR);
		act("$N ride in faccia a $n.", TRUE,ch, 0, victim, TO_NOTVICT);
		act("Ridi in faccia a $n.", TRUE,ch,0,victim,TO_VICT);
	}
}


void spell_call_lightning(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = dice(level+2, 8);

	if(OUTSIDE(ch) && (weather_info.sky>=SKY_RAINING)) {
		const bool saved = saves_spell(victim, SAVING_SPELL);
		const int hit_dam =
			SpellDamageBeforeApply(ch, base_dam, SPELL_CALL_LIGHTNING, saved, false);
		SpellpowerSuppressGuard no_double_sp;
		MissileDamage(ch, victim, hit_dam, SPELL_CALL_LIGHTNING, 5);
	}
	else {
		send_to_char("Non ci sono le condizioni atmosferiche adeguate.\n\r", ch);
		return;
	}
}



namespace {

void append_heal_pwp(std::string& msg, struct char_data* who, int healpoints) {
	if(!magic_viewer_has_pwp(who, PWP_MODE)) {
		return;
	}
	msg += " $c0014[";
	msg += std::to_string(healpoints);
	msg += "]$c0007";
}

} // namespace

int ApplyHealPoints(struct char_data* ch, struct char_data* victim, int healpoints,
					std::string_view feel_msg, HealNarration narration) {
	if(ch == nullptr || victim == nullptr || healpoints <= 0) {
		return 0;
	}

	const int room = hit_limit(victim) - GET_HIT(victim);
	healpoints = std::min(healpoints, std::max(0, room));
	if(healpoints <= 0) {
		return 0;
	}

	GET_HIT(victim) += healpoints;
	alter_hit(victim, 0);
	update_pos(victim);

	const bool necrotic = (narration == HealNarration::Necrotic);
	const char* room_other = necrotic
		? "$c0015$n$c0015 nutre $N$c0015 con energia oscura."
		: "$c0015$n$c0015 cura $N$c0015.";
	const char* room_self = necrotic
		? "$c0015$n$c0015 si nutre di energia oscura."
		: "$c0015$n$c0015 si cura.";

	if(ch != victim) {
		std::string to_char = necrotic ? "$c0015Rafforzi $N$c0015 con energia oscura."
									   : "$c0015Curi $N$c0015.";
		append_heal_pwp(to_char, ch, healpoints);
		act(to_char.c_str(), false, ch, nullptr, victim, TO_CHAR);
		send_room_heal_line(room_other, ch, victim, healpoints);
		std::string to_vict = necrotic ? "$c0015$n$c0015 ti nutre con energia oscura."
									   : "$c0015$n$c0015 ti cura.";
		append_heal_pwp(to_vict, victim, healpoints);
		act(to_vict.c_str(), false, ch, nullptr, victim, TO_VICT);
	}
	else {
		send_room_heal_line(room_self, ch, victim, healpoints);
		std::string to_self = necrotic ? "$c0015Ti nutri di energia oscura."
									   : "$c0015Ti curi.";
		append_heal_pwp(to_self, victim, healpoints);
		act(to_self.c_str(), false, ch, nullptr, victim, TO_VICT);
	}

	if(!feel_msg.empty()) {
		send_to_char(std::string(feel_msg).c_str(), victim);
	}
	return healpoints;
}

void NegativeEnergyTouch(struct char_data* ch, struct char_data* victim, int amount,
						 int spell_num, bool require_hit) {
	if(ch == nullptr || victim == nullptr || amount <= 0) {
		return;
	}
	if(IsUndead(victim)) {
		ApplyHealPoints(ch, victim, amount, "L'energia oscura ti rafforza!\n\r",
						HealNarration::Necrotic);
		return;
	}
	if(GET_RACE(ch) == RACE_GOD) {
		amount = 0;
	}
	if(require_hit && !HitOrMiss(ch, victim, CalcThaco(ch, victim))) {
		amount = 0;
	}
	damage(ch, victim, amount, spell_num, 5);
}

void PositiveEnergyTouch(struct char_data* ch, struct char_data* victim, int amount,
						 int spell_num, bool require_hit) {
	if(ch == nullptr || victim == nullptr || amount <= 0) {
		return;
	}
	if(IsUndead(victim)) {
		if(GET_RACE(ch) == RACE_GOD) {
			amount = 0;
		}
		if(require_hit && !HitOrMiss(ch, victim, CalcThaco(ch, victim))) {
			amount = 0;
		}
		/* amount gia' include SP cura; niente dadi d'attacco extra. */
		SpellpowerSuppressGuard no_double_sp;
		damage(ch, victim, amount, spell_num, 5);
		return;
	}
	ApplyHealPoints(ch, victim, amount);
}

namespace {

void cast_positive_energy(byte level, struct char_data* ch, struct char_data* victim,
						  ClericEnergyPower power) {
	switch(power) {
	case ClericEnergyPower::Light:
		cast_cure_light(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Serious:
		cast_cure_serious(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Critic:
		cast_cure_critic(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Major:
		cast_heal(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	}
}

void cast_negative_energy(byte level, struct char_data* ch, struct char_data* victim,
						  ClericEnergyPower power) {
	switch(power) {
	case ClericEnergyPower::Light:
		cast_cause_light(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Serious:
		cast_cause_serious(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Critic:
		cast_cause_critic(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	case ClericEnergyPower::Major:
		cast_harm(level, ch, "", SPELL_TYPE_SPELL, victim, nullptr);
		break;
	}
}

} // namespace

void CastClericHeal(byte level, struct char_data* ch, struct char_data* victim,
					ClericEnergyPower power) {
	if(ch == nullptr || victim == nullptr) {
		return;
	}
	if(IsUndead(victim)) {
		cast_negative_energy(level, ch, victim, power);
	}
	else {
		cast_positive_energy(level, ch, victim, power);
	}
}

void CastClericHarm(byte level, struct char_data* ch, struct char_data* victim,
					ClericEnergyPower power) {
	if(ch == nullptr || victim == nullptr) {
		return;
	}
	if(IsUndead(victim)) {
		cast_positive_energy(level, ch, victim, power);
	}
	else {
		cast_negative_energy(level, ch, victim, power);
	}
}

void spell_harm(byte level, struct char_data* ch,
				struct char_data* victim, struct obj_data* obj) {
	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	/* Base storica: lascia 1d4 PV (cap 100). SP come heal (cure maggiori),
	 * non i dadi d'attacco. */
	int dam = GET_HIT(victim) - dice(1, 4);
	if(dam < 0) {
		dam = 100;    /* Kill the suffering bastard */
	}
	dam = MIN(dam, 100) + SpellpowerMajorHealBonus(ch);

	if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch) && !IsUndead(victim)) {
		apply_alignment_delta(ch, -4);
	}

	SpellpowerSuppressGuard no_double_sp;
	NegativeEnergyTouch(ch, victim, dam, SPELL_HARM, true);
}



/* spells2.c - Not directly offensive spells */

void spell_armor(byte level, struct char_data* ch,
				 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(!affected_by_spell(victim, SPELL_ARMOR)
			&& !affected_by_spell(victim, SPELL_BARKSKIN)) { // SALVO non si puo' fare armor
		af.type      = SPELL_ARMOR;
		af.duration  = level / 2;
		af.modifier  = -20;
		af.location  = APPLY_AC;
		af.bitvector = 0;

		affect_to_char(victim, &af);
		send_to_char("Senti scendere su di te una $c0011protezione Divina$c0007.\n\r", victim);
	}
	else {
		send_to_char("Non sembra accadere nulla.\n\r", ch);
	}
}

#define ASTRAL_ENTRANCE   2701

void spell_astral_walk(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	Alarmud::QuestNoteTransportUsed(ch);
	struct char_data* tmp, *tmp2;
	struct room_data* rp;

	/* REQUIEM 2026: un bersaglio-quest (preda caccia / disperso salvataggio) non
	 * puo' teletrasportarsi ne' usare l'astrale per sfuggire alla quest. */
	if(IS_NPC(ch) && ch->specials.quest_ref != nullptr) {
		return;
	}

	if(IS_SET(SystemFlags, SYS_NOASTRAL)) {
		send_to_char("$c0012I piani astrali sono in movimento, non puoi raggiungerli!\n",ch);
		return;
	}

	rp = real_roomp(ch->in_room);
	if(BlockInstanceAstral(ch, ch->in_room)) {
		return;
	}
	if(ROOM_NO_ASTRAL(rp)) {
		send_to_char("Non riesci a raggiungere i $c0012piani astrali$c0007, sono troppo lontani!\n",ch);
		return;
	}
	for(tmp = rp->people; tmp; tmp = tmp2) {
		tmp2 = tmp->next_in_room;
		if(in_group_strict(ch, tmp) && !tmp->specials.fighting &&
				!anti_magic_shields(ch, tmp)) {
			act("$c0008$n $c0008sbiadisce e scompare.", FALSE, tmp, 0, 0, TO_ROOM);
			char_from_room(tmp);
			char_to_room(tmp, ASTRAL_ENTRANCE);
			do_look(tmp, "", 15);
			act("$c0008$n $c0008passa lentamente in questo piano di esistenza.", FALSE, tmp,
				NULL, NULL, TO_ROOM);
		}
	}

// AstralWalk Achievement
    if(IS_POLY(ch))
    {
        ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_ASTRAL] += 1;
        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
        {
            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
    }
    else
    {
        ch->specials.achievements[OTHER_ACHIE][ACHIE_ASTRAL] += 1;
        if(!IS_SET(ch->specials.act,PLR_ACHIE))
        {
            SET_BIT(ch->specials.act, PLR_ACHIE);
        }
    }
    CheckAchie(ch, ACHIE_ASTRAL, OTHER_ACHIE);
}

void spell_teleport(byte level, struct char_data* ch,
					struct char_data* victim, struct obj_data* obj) {
	Alarmud::QuestNoteTransportUsed(ch);
	int to_room, iTry = 0;
	struct room_data* room;

	assert(ch && victim);

	/* REQUIEM 2026: un bersaglio-quest (preda caccia / disperso salvataggio) non
	 * puo' teletrasportarsi ne' usare l'astrale per sfuggire alla quest. */
	if(IS_NPC(ch) && ch->specials.quest_ref != nullptr) {
		return;
	}

	if(victim != ch) {
		if(saves_spell(victim,SAVING_SPELL)) {
			send_to_char("Il tuo incantesimo non ha effetto.\n\r",ch);
			if(IS_NPC(victim)) {
				if(!victim->specials.fighting) {
					set_fighting(victim, ch);
				}
			}
			else {
				send_to_char("Hai una strana $c0013sensazione$c0007, ma passa presto.\n\r",victim);
			}
			return;
		}
		else {
			ch = victim;  /* the character (target) is now the victim */
		}
	}

	if(BlockOffPmpTravel(ch, victim->in_room, false, false)) {
		return;
	}


	do {
		to_room = number(0, top_of_world);
		room = real_roomp(to_room);
		if(room) {
			if((IS_SET(room->room_flags, PRIVATE)) ||
					(IS_SET(room->room_flags, DEATH) && IS_NPC(victim)) ||
					(IS_SET(room->room_flags, TUNNEL)) ||
					procarea_is_generated_room(to_room) ||
					ROOM_NO_SUMMON(room) ||
					(IS_SET(room->room_flags, NO_MAGIC)) ||
					!IsOnPmp(to_room) ||
					((room->number >= 34000) && (room->number <= 34999))
			  ) {
				room = 0;
				iTry++;
			}
		}

	}
	while(!room && iTry < 10);

	if(iTry >= 10) {
		send_to_char("La magia fallisce.\n\r", ch);
		return;
	}

	act("$n scompare lentamente dalla vista.", FALSE, ch,0,0,TO_ROOM);
	char_from_room(ch);
	mudlog(LOG_CHECK,"teleport %s to_room %ld", GET_NAME(ch), to_room); // SALVO loggo il teleport
	char_to_room(ch, to_room);
	act("$n torna $c0008visibile$c0007 un po' per volta.", FALSE, ch,0,0,TO_ROOM);

	do_look(ch, "", 15);

	check_falling(ch);

}



void spell_bless(byte level, struct char_data* ch,
				 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(ch && (victim || obj));
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(obj) {
		if((5*GET_LEVEL(ch,CLERIC_LEVEL_IND) > GET_OBJ_WEIGHT(obj)) &&
				(GET_POS(ch) != POSITION_FIGHTING) &&
				!IS_OBJ_STAT(obj, ITEM_ANTI_GOOD)) {
			SET_BIT(obj->obj_flags.extra_flags, ITEM_BLESS);
			act("$p $c0015brilla$c0007 per un istante.",FALSE,ch,obj,0,TO_CHAR);
		}
	}
	else {

		if((GET_POS(victim) != POSITION_FIGHTING) &&
				(!affected_by_spell(victim, SPELL_BLESS))) {

			send_to_char("Senti scendere su di te la $c0015benedizione Divina$c0007.\n\r", victim);
			af.type      = SPELL_BLESS;
			af.duration  = 6;
			af.modifier  = 1;
			af.location  = APPLY_HITROLL;
			af.bitvector = 0;
			affect_to_char(victim, &af);

			af.location = APPLY_SAVING_SPELL;
			af.modifier = -1;                 /* Make better */
			affect_to_char(victim, &af);
		}
	}
}



void spell_blindness(byte level, struct char_data* ch,
					 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(ch && victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}


	if(saves_spell(victim, SAVING_SPELL) ||
			affected_by_spell(victim, SPELL_BLINDNESS)) {
		return;
	}

	act("Sembra che $n sia diventat$b $c0008ciec$b$c0007!", TRUE, victim, 0, 0, TO_ROOM);
	act("Sei $c0008ciec$b$c0007! Non vedi piu' $c0008nulla$c0007!\n\r", FALSE, victim, NULL, NULL, TO_CHAR);

	af.type      = SPELL_BLINDNESS;
	af.location  = APPLY_HITROLL;
	af.modifier  = -4;  /* Make hitroll worse */
	af.duration  = level / 2;
	af.bitvector = AFF_BLIND;
	affect_to_char(victim, &af);


	af.location = APPLY_AC;
	af.modifier = +20; /* Make AC Worse! */
	affect_to_char(victim, &af);

	if(!victim->specials.fighting && victim != ch) {
		set_fighting(victim, ch);
	}

}



void spell_clone(byte level, struct char_data* ch,
				 struct char_data* victim, struct obj_data* obj) {

	assert(ch && (victim || obj));
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	send_to_char("Clone is not ready yet.", ch);

	if(obj) {

	}
	else {
		/* clone_char(victim); */
	}
}



void spell_control_weather(byte level, struct char_data* ch,
						   struct char_data* victim, struct obj_data* obj) {
	/* Control Weather is not possible here!!! */
	/* Better/Worse can not be transferred     */
}



void spell_create_food(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	struct obj_data* tmp_obj;

	assert(ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	CREATE(tmp_obj, struct obj_data, 1);
	clear_object(tmp_obj);

	tmp_obj->name = static_cast<char*>(strdup("fungo"));
	tmp_obj->short_description =  static_cast<char*>(strdup("un fungo magico"));
	tmp_obj->description =  static_cast<char*>(strdup("Un delizioso fungo magico e' qui a terra."));

	tmp_obj->obj_flags.type_flag = ITEM_FOOD;
	tmp_obj->obj_flags.wear_flags = ITEM_TAKE | ITEM_HOLD;
	tmp_obj->obj_flags.value[0] = 5+level;
	tmp_obj->obj_flags.weight = 1;
	tmp_obj->obj_flags.cost = 10;
	tmp_obj->obj_flags.cost_per_day = 1;

	tmp_obj->next = object_list;
	object_list = tmp_obj;

	obj_to_room(tmp_obj,ch->in_room);

	tmp_obj->item_number = -1;

	act("$p appare improvvisamente.",TRUE,ch,tmp_obj,0,TO_ROOM);
	act("$p appare improvvisamente.",TRUE,ch,tmp_obj,0,TO_CHAR);
}



void spell_create_water(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	int water;
	void name_to_drinkcon(struct obj_data *obj,int type);
	void name_from_drinkcon(struct obj_data *obj);

	assert(ch && obj);

	if(GET_ITEM_TYPE(obj) == ITEM_DRINKCON) {
		if((obj->obj_flags.value[2] != LIQ_WATER)
				&& (obj->obj_flags.value[1] != 0)) {

			name_from_drinkcon(obj);
			obj->obj_flags.value[2] = LIQ_SLIME;
			name_to_drinkcon(obj, LIQ_SLIME);

		}
		else {

			water = 2*level * ((weather_info.sky >= SKY_RAINING) ? 2 : 1);

			/* Calculate water it can contain, or water created */
			water = MIN(obj->obj_flags.value[0]-obj->obj_flags.value[1], water);

			if(water > 0) {
				obj->obj_flags.value[2] = LIQ_WATER;
				obj->obj_flags.value[1] += water;

				weight_change_object(obj, water);

				name_from_drinkcon(obj);
				name_to_drinkcon(obj, LIQ_WATER);
				act("Hai riempito d'$c0012acqua$c0007 $p.", FALSE, ch,obj,0,TO_CHAR);
			}
		}
	}
}



void spell_cure_blind(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj,
					  bool notify_if_not_blind) {

	if(!victim || level < 0 || level > ABS_MAX_LVL) {
		return;
	}

	bool cured = false;
	if(IS_AFFECTED(victim, AFF_BLIND)) {
		REMOVE_BIT(victim->specials.affected_by, AFF_BLIND);
		cured = true;
	}

	if(affected_by_spell(victim, SPELL_BLINDNESS)) {
		affect_from_char(victim, SPELL_BLINDNESS);
		cured = true;
	}

	if(cured) {
		send_to_char("Torni a $c0015vedere$c0007 di nuovo!\n\r", victim);
		if(ch && ch != victim) {
			act("Restituisci la $c0015vista$c0007 a $N!", FALSE, ch, 0, victim, TO_CHAR);
			act("$n restituisce la $c0015vista$c0007 a $N!", FALSE, ch, 0, victim, TO_NOTVICT);
		}
		else {
			act("$n torna a $c0015vedere$c0007 di nuovo!", FALSE, victim, 0, 0, TO_ROOM);
		}
	}
	else if(notify_if_not_blind && ch) {
		if(ch == victim) {
			act("Non sei ciec$b.", FALSE, ch, 0, 0, TO_CHAR);
		}
		else {
			act("$N non sembra ciec$B.", FALSE, ch, 0, victim, TO_CHAR);
		}
	}

	/* ACIDUS 2003 l'heal su se stessi non fa cambiare align */
	if(ch && IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch) && !(ch == victim)) {
		apply_alignment_delta(ch, 1);
	}

}



void spell_cure_critic(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	if(!victim) {
		send_to_char("Chi vuoi curare?",ch);
		mudlog(LOG_SYSERR,"Cure critic faile check");
		return;
	}

	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int healpoints = dice(3,8)+3 + SpellpowerMinorCureBonus(ch);
	if(IsUndead(victim)) {
		PositiveEnergyTouch(ch, victim, healpoints, SPELL_CURE_CRITIC, true);
		return;
	}
	ApplyHealPoints(ch, victim, healpoints, "Ti senti decisamente meglio!\n\r");
}


void spell_cure_light(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	if(!victim) {
		send_to_char("Chi vuoi curare?",ch);
		mudlog(LOG_SYSERR,"Cure light failed check");
		return;
	}

	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int healpoints = dice(1,8) + SpellpowerMinorCureBonus(ch);
	if(IsUndead(victim)) {
		PositiveEnergyTouch(ch, victim, healpoints, SPELL_CURE_LIGHT, true);
		return;
	}
	ApplyHealPoints(ch, victim, healpoints, "Ti senti leggermente meglio!\n\r");
}





void spell_curse(byte level, struct char_data* ch,
				 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim || obj);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(obj) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_GOOD);
		SET_BIT(obj->obj_flags.extra_flags, ITEM_NODROP);

		/* LOWER ATTACK DICE BY -1 */
		if(obj->obj_flags.type_flag == ITEM_WEAPON) {
			obj->obj_flags.value[2]--;
		}
		act("$p $c0015brilla$c0007 per un attimo di $c0009luce rossa$c0007.", FALSE, ch, obj, 0, TO_CHAR);
	}
	else {
		if(saves_spell(victim, SAVING_SPELL) ||
				affected_by_spell(victim, SPELL_CURSE)) {
			return;
		}

		af.type      = SPELL_CURSE;
		af.duration  = 24*7;       /* 7 Days */
		af.modifier  = -1;
		af.location  = APPLY_HITROLL;
		af.bitvector = AFF_CURSE;
		affect_to_char(victim, &af);

		af.location = APPLY_SAVING_PARA;
		af.modifier = 1; /* Make worse */
		affect_to_char(victim, &af);

		act("$n viene avvolto per un attimo da un $c0009alone rosso$c0007!", FALSE, victim, 0, 0, TO_ROOM);
		act("$c0009Ti senti molto a disagio.",FALSE,victim,0,0,TO_CHAR);
		if(IS_NPC(victim) && !victim->specials.fighting) {
			set_fighting(victim,ch);
		}

		if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch)) {
			apply_alignment_delta(ch, -2);
		}

	}
}



void spell_detect_evil(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(HasActiveDetectEvil(victim)) {
		return;
	}

	af.type      = SPELL_DETECT_EVIL;
	af.duration  = level*5;
	af.modifier  = 0;
	af.location  = APPLY_NONE;
	af.bitvector = AFF_DETECT_EVIL;

	affect_to_char(victim, &af);

	act("Gli occhi di $n $c0015brillano$c0007 per un attimo di una $c0015luce bianca$c0007.", FALSE, victim, 0, 0, TO_ROOM);
	send_to_char("I tuoi occhi $c0015brillano$c0007 per un attimo di una $c0015luce bianca$c0007.\n\r", victim);
}



void spell_detect_invisibility(byte level, struct char_data* ch,
							   struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(ch && victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(affected_by_spell(victim, SPELL_DETECT_INVISIBLE)) {
		return;
	}

	af.type      = SPELL_DETECT_INVISIBLE;
	af.duration  = level*5;
	af.modifier  = level;
	af.location  = APPLY_NONE;
	af.bitvector = AFF_DETECT_INVISIBLE;

	affect_to_char(victim, &af);
	act("Gli occhi di $n $c0015brillano$c0007 per un attimo di una $c0011luce gialla$c0007.", FALSE, victim, 0, 0, TO_ROOM);
	send_to_char("I tuoi occhi $c0015brillano$c0007 per un attimo di una $c0011luce gialla$c0007.\n\r", victim);
}



void spell_detect_magic(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	if(affected_by_spell(victim, SPELL_DETECT_MAGIC)) {
		return;
	}

	af.type      = SPELL_DETECT_MAGIC;
	af.duration  = level*5;
	af.modifier  = 0;
	af.location  = APPLY_NONE;
	af.bitvector = AFF_DETECT_MAGIC;

	affect_to_char(victim, &af);
    act("Gli occhi di $n $c0015brillano$c0007 per un attimo di una $c0012luce blu$c0007.", FALSE, victim, 0, 0, TO_ROOM);
	send_to_char("I tuoi occhi $c0015brillano$c0007 per un attimo di una $c0012luce blu$c0007.\n\r", victim);
}



#if 1
void spell_detect_poison(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	assert(ch && (victim || obj));

	if(victim) {
		if(victim == ch)
			if(IS_AFFECTED(victim, AFF_POISON)) {
				send_to_char("Senti che un $c0010veleno$c0007 mortale circola nel tuo $c0001sangue$c0007.\n\r", ch);
			}
			else {
				send_to_char("Ti senti a posto.\n\r", ch);
			}
		else if(IS_AFFECTED(victim, AFF_POISON)) {
			act("Percepisci che in $E e' presente un $c0010veleno$c0007.",FALSE,ch,0,victim,TO_CHAR);
		}
		else {
			act("Non percepisci alcun $c0010veleno$c0007 scorrere nel $c0001sangue$c0007 di $E.",FALSE,ch,0,victim,TO_CHAR);
		}
	}
	else {   /* It's an object */
		if((obj->obj_flags.type_flag == ITEM_DRINKCON) ||
				(obj->obj_flags.type_flag == ITEM_FOOD)) {
			if(obj->obj_flags.value[3]) {
				act("Percepisci il $c0010veleno$c0007 presente.",FALSE, ch, 0, 0, TO_CHAR);
			}
			else {
				send_to_char("Sembra perfettamente commestibile.\n\r", ch);
			}
		}
	}
}
#else
void spell_detect_poison(byte level, struct char_data* ch, struct char_data* victim, struct obj_data* obj) {
	assert(ch && (victim || obj));

	if(victim) {
		if(victim == ch)
			if(IS_AFFECTED(victim, AFF_POISON)) {
				send_to_char("Senti il $c0010veleno$c0007 circolare nel tuo $c0001sangue$c0007!\n\r", ch);
			}
			else {
				send_to_char("Non senti alcun $c0010veleno$c0007 nel tuo $c0001sangue$c0007.\n\r", ch);
			}
		else if(IS_AFFECTED(victim, AFF_POISON)) {
			act("Senti che $E e' $c0010avvelenat$b$c0007.",FALSE,ch,0,victim,TO_CHAR);
		}
		else {
			act("Non senti alcun $c0010veleno$c0007 nel $c0001sangue$c0007 di $E.",FALSE,ch,0,victim,TO_CHAR);
		}
	}
	else {   /* It's an object */
		if((obj->obj_flags.type_flag == ITEM_DRINKCON) ||
				(obj->obj_flags.type_flag == ITEM_FOOD)) {
			if(obj->obj_flags.value[3]) {
				act("Riveli la presenza di un $c0010veleno$c0007.",FALSE, ch, 0, 0, TO_CHAR);
			}
			else {
				send_to_char("Non senti la presenza di alcun $c0010veleno$c0007.\n\r", ch);
			}
		}
	}
}
#endif



void spell_enchant_weapon(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {
	int i;
	int count=0;

	assert(ch && obj);
	assert(MAX_OBJ_AFFECT >= 2);

	if(GET_ITEM_TYPE(obj) != ITEM_WEAPON) {
		send_to_char("Puoi incantare solo armi.\n\r", ch);
		return;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_MAGIC)) {
		send_to_char("L'oggetto e' gia' magico.\n\r", ch);
		return;
	}

	for(i=0; i < MAX_OBJ_AFFECT; i++) {
		if(obj->affected[i].location == APPLY_NONE) {
			count++;
		}
		if(obj->affected[i].location == APPLY_HITNDAM ||
				obj->affected[i].location == APPLY_HITROLL ||
				obj->affected[i].location == APPLY_DAMROLL) {
			send_to_char("L'oggetto non puo' sostenere ulteriori miglioramenti.\n\r", ch);
			return;
		}
	}

	if(count < 2) {
		send_to_char("L'oggetto non puo' essere incantato.\n\r", ch);
		return;
	}
	/*  find the slots */
	i = getFreeAffSlot(obj);

	SET_BIT(obj->obj_flags.extra_flags, ITEM_MAGIC);

	obj->affected[i].location = APPLY_HITROLL;
	obj->affected[i].modifier = 1;
	if(level > 20) {
		obj->affected[i].modifier += 1;
	}
	if(level > 40) {
		obj->affected[i].modifier += 1;
	}
	if(level > MAX_MORT) {
		obj->affected[i].modifier += 1;
	}
	if(level >= MAESTRO_DEL_CREATO) {
		obj->affected[i].modifier += 1;
	}

	i = getFreeAffSlot(obj);

	obj->affected[i].location = APPLY_DAMROLL;
	obj->affected[i].modifier = 1;
	if(level > 15) {
		obj->affected[i].modifier += 1;
	}
	if(level > 30) {
		obj->affected[i].modifier += 1;
	}
	if(level > MAX_MORT) {
		obj->affected[i].modifier += 1;
	}
	if(level >=MAESTRO_DEL_CREATO) {
		obj->affected[i].modifier += 1;
	}

	if(IS_GOOD(ch)) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_EVIL|ITEM_ANTI_NEUTRAL);
		act("Un $c0012alone blu$c0007 avvolge per un attimo $p.",FALSE,ch,obj,0,TO_CHAR);
	}
	else if(IS_EVIL(ch)) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_GOOD|ITEM_ANTI_NEUTRAL);
		act("Un $c0009alone rosso$c0007 avvolge per un attimo $p.",FALSE,ch,obj,0,TO_CHAR);
	}
	else {
		act("Un $c0011alone giallo$c0007 avvolge per un attimo $p.",FALSE,ch,obj,0,TO_CHAR);
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_GOOD|ITEM_ANTI_EVIL);
	}
}


void spell_heal(byte level, struct char_data* ch,
				struct char_data* victim, struct obj_data* obj) {
	if(victim == nullptr) {
		send_to_char("Chi vuoi curare?", ch);
		mudlog(LOG_SYSERR, "Heal failde check");
		return;
	}

	const int base_heal = 100 + SpellpowerMajorHealBonus(ch);
	if(IsUndead(victim)) {
		PositiveEnergyTouch(ch, victim, base_heal, SPELL_HEAL, true);
		return;
	}

	spell_cure_blind(level, ch, victim, obj, false);

	/* Heal lascia sempre un piccolo margine sotto il massimo (dice 1d4). */
	const int limit = hit_limit(victim);
	int healpoints = base_heal;
	GET_HIT(victim) += healpoints;

	if(GET_HIT(victim) >= limit) {
		healpoints = base_heal - (GET_HIT(victim) - limit);
		GET_HIT(victim) = limit - dice(1, 4);
		healpoints += GET_HIT(victim) - limit;
	}
	alter_hit(victim, 0);
	update_pos(victim);

	const auto append_heal_pwp_signed = [](std::string& msg, struct char_data* who, int amount) {
		if(!magic_viewer_has_pwp(who, PWP_MODE)) {
			return;
		}
		msg += (amount < 0) ? " $c0001[" : " $c0014[";
		msg += std::to_string(amount);
		msg += "]$c0007";
	};

	if(ch != victim) {
		std::string to_char = "$c0015Curi $N$c0015.";
		append_heal_pwp_signed(to_char, ch, healpoints);
		act(to_char.c_str(), false, ch, nullptr, victim, TO_CHAR);
		send_room_heal_line("$c0015$n$c0015 cura $N$c0015.", ch, victim, healpoints);
		std::string to_vict = "$c0015$n$c0015 ti cura.";
		append_heal_pwp_signed(to_vict, victim, healpoints);
		act(to_vict.c_str(), false, ch, nullptr, victim, TO_VICT);

		/* Full heal (non capped): base 100 + spellpower, non il vecchio == 100 fisso. */
		if(healpoints == base_heal && IS_PC(victim) && HasClass(ch, CLASS_CLERIC) && IS_PC(ch)) {
			struct char_data* achie_ch = IS_POLY(ch) ? ch->desc->original : ch;
			achie_ch->specials.achievements[CLASS_ACHIE][ACHIE_CLERIC_1] += 1;
			if(!IS_SET(achie_ch->specials.act, PLR_ACHIE)) {
				SET_BIT(achie_ch->specials.act, PLR_ACHIE);
			}
			CheckAchie(ch, ACHIE_CLERIC_1, CLASS_ACHIE);
		}
	}
	else {
		send_room_heal_line("$c0015$n$c0015 si cura.", ch, victim, healpoints);
		std::string to_self = "$c0015Ti curi.";
		append_heal_pwp_signed(to_self, victim, healpoints);
		act(to_self.c_str(), false, ch, nullptr, victim, TO_VICT);
	}

	if(healpoints > 0) {
		send_to_char("$c0015Senti un caldo formicolio pervadere il tuo corpo.\n\r", victim);
	}
	/* ACIDUS 2003 l'heal su se stessi non fa cambiare align */
	if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch) && ch != victim) {
		apply_alignment_delta(ch, 5);
	}
}


void spell_minor_heal(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	if(!victim) {
		send_to_char("Chi vuoi curare?", ch);
		mudlog(LOG_SYSERR, "Minor heal failed check");
		return;
	}

	if(level < 0 || level > ABS_MAX_LVL) {
		return;
	}

	const int healpoints = 60 + SpellpowerMajorHealBonus(ch);
	if(IsUndead(victim)) {
		PositiveEnergyTouch(ch, victim, healpoints, SPELL_MINOR_HEAL, true);
		return;
	}
	ApplyHealPoints(ch, victim, healpoints, "Ti senti meglio!\n\r");
}


void spell_minor_harm(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	assert(victim && ch);
	if(level < 0 || level > ABS_MAX_LVL) {
		return;
	}

	/* Stesso ammontare di minor heal: 60 + bonus cure maggiori. */
	const int dam = 60 + SpellpowerMajorHealBonus(ch);

	if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch) && !IsUndead(victim)) {
		apply_alignment_delta(ch, -4);
	}

	SpellpowerSuppressGuard no_double_sp;
	NegativeEnergyTouch(ch, victim, dam, SPELL_MINOR_HARM, true);
}


void spell_invisibility(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;
	int durata=0;
	assert((ch && obj) || victim);

	if(obj) {
		if(!IS_SET(obj->obj_flags.extra_flags, ITEM_INVISIBLE)) {
			act("$c0011$p $c0011diventa invisibile.",FALSE,ch,obj,0,TO_CHAR);
			act("$c0011$p $c0011diventa invisibile.",TRUE,ch,obj,0,TO_ROOM);
			SET_BIT(obj->obj_flags.extra_flags, ITEM_INVISIBLE);
		}
	}
	else {                /* Then it is a PC | NPC */
		if(!affected_by_spell(victim, SPELL_INVISIBLE)) {

			act("$c0011$n $c0011scompare lentamente dalla vista.", TRUE, victim,0,0,TO_ROOM);
			send_to_char("$c0011Svanisci.\n\r", victim);
			durata=(GET_AVE_LEVEL(victim)/2)+number(0,6)-3;

			af.type      = SPELL_INVISIBLE;
			af.duration  = durata;
			af.modifier  = -(40+level);
			af.location  = APPLY_AC;
			af.bitvector = AFF_INVISIBLE;
			affect_to_char(victim, &af);
			af.type      = SPELL_INVISIBLE;
			af.duration  = durata;
			af.modifier  = level;
			af.location  = APPLY_NONE;
			af.bitvector = 0;
			affect_to_char(victim, &af);

            if((HasClass(ch, CLASS_MAGIC_USER) || HasClass(ch, CLASS_SORCERER)) && ch == victim && IS_PC(ch))
            {
                if(IS_POLY(ch))
                {
                    if(HasClass(ch, CLASS_MAGIC_USER))
                        ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_MAGE_3] += 1;
                    else if(HasClass(ch, CLASS_SORCERER))
                        ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_SORCERER_3] += 1;
                    if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                }
                else
                {
                    if(HasClass(ch, CLASS_MAGIC_USER))
                        ch->specials.achievements[CLASS_ACHIE][ACHIE_MAGE_3] += 1;
                    else if(HasClass(ch, CLASS_SORCERER))
                        ch->specials.achievements[CLASS_ACHIE][ACHIE_SORCERER_3] += 1;
                    if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        SET_BIT(ch->specials.act, PLR_ACHIE);
                }

                if(HasClass(ch, CLASS_MAGIC_USER))
                    CheckAchie(ch, ACHIE_MAGE_3, CLASS_ACHIE);
                else if(HasClass(ch, CLASS_SORCERER))
                    CheckAchie(ch, ACHIE_SORCERER_3, CLASS_ACHIE);
            }
		}
	}
}


#if 1
void spell_locate_object(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	struct char_data* k;
	struct obj_data* i;
	char name[256], buf2[256];
	char buf[MAX_STRING_LENGTH];
	int j;
	bool isgod = FALSE;
	assert(ch);

	if(!obj) {
		send_to_char("Ovunque, li percepisci ovunque!?!\n\r",ch);
		return;
	}

	if(!obj->name || !(*obj->name)) {
		send_to_char("Cosa stai cercando??\n\r", ch);
		return;
	}

    if(IS_OBJ_STAT2(obj, ITEM2_NO_LOCATE) && !IS_IMMORTAL(ch))
    {
        send_to_char("Non trovi nulla di simile.\n\r",ch);
        return;
    }

	isgod=IS_CREATORE(ch);

	strcpy(name, obj->name);

	j=level>>1;

	sprintf(buf,"%s","");
	for(i = object_list; i && (j>0); i = i->next) {
		k=(struct char_data*)NULL;
		sprintf(buf2,"%s","");
		if(isname(name, i->name)) {
			if((k=i->carried_by)) {
				if(strlen(PERS(i->carried_by, ch))>0) {
					sprintf(buf2,"$c0015%s$c0007 fra gli oggetti trasportati da $c0015%s$c0007.\n\r",
							i->short_description,PERS(i->carried_by,ch));
				}
			}
			else if((k=i->equipped_by)) {
				if(strlen(PERS(i->equipped_by, ch))>0) {
					sprintf(buf2,"$c0015%s$c0007 addosso a $c0015%s$c0007.\n\r",
							i->short_description,PERS(i->equipped_by,ch));
				}
			}
			else if(i->in_obj) {
				sprintf(buf2,"$c0015%s$c0007 dentro $c0015%s$c0007.\n\r",i->short_description,
						i->in_obj->short_description);
			}
			else
				sprintf(buf2,"$c0015%s$c0007 in $c0015%s$c0007.\n\r",i->short_description,
						(i->in_room == NOWHERE ? "uso da qualche parte non meglio precisata." : real_roomp(i->in_room)->name));
			j--;
		}/* if isname */
		if((isgod || (k && !IS_DIO_MINORE(k)))
#ifdef ZONE_LOCATE
				&& (
					IS_IMMORTAL(ch) ||
					real_roomp(ch->in_room)->zone ==
					real_roomp(i->in_room)->zone
				)
#endif
		  ) {
			strncat(buf, buf2, sizeof(buf) - strlen(buf) - 1);
		}
	}/* fine for */
	/* buf e' sullo stack: il paginatore deve averne una copia */
	page_string(ch->desc, buf, true);

	if(j==0) {
		send_to_char("Hai molta confusione in testa.\n\r",ch);
	}
	if(j==level>>1) {
		send_to_char("Non trovi nulla di simile.\n\r",ch);
	}
}
#else
void spell_locate_object(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	struct obj_data* i;
	char name[256];
	char buf[MAX_STRING_LENGTH],buf2[256];
	int j;

	assert(ch);

	if(!obj) {
		send_to_char("Ovunque, senti la loro presenza ovunque!?!\n\r",ch);
		return;
	}

	if(!obj->name || !(*obj->name)) {
		send_to_char("Si, ma che cosa?\n\r", ch);
		return;
	}


	strcpy(name, obj->name);

	j=level>>2;
	if(j<2) {
		j=2;
	}

	buf[ 0 ] = 0;

	for(i = object_list; i && (j>0); i = i->next)
		if(isname(name, i->name)) {
			if(i->carried_by) {
				if(strlen(PERS(i->carried_by, ch))>0) {
					sprintf(buf2,"$c0015%s$c0007 fra gli oggetti trasportati da $c0015%s$c0007.\n\r",
							i->short_description,PERS(i->carried_by,ch));
					strcat(buf,buf2);
				}
			}
			else if(i->equipped_by) {
				if(strlen(PERS(i->equipped_by, ch))>0) {
					sprintf(buf2,"$c0015%s$c0007 addosso a $c0015%s$c0007.\n\r",
							i->short_description,PERS(i->equipped_by,ch));
					strcat(buf,buf2);
				}
			}
			else if(i->in_obj) {
				sprintf(buf2,"$c0015%s$c0007 dentro $c0015%s$c0007.\n\r",i->short_description,
						i->in_obj->short_description);
				strcat(buf,buf2);
			}
			else {
				sprintf(buf2,"$c0015%s$c0007 in $c0015%s$c0007.\n\r",i->short_description,
						(i->in_room == NOWHERE ? "uso non si sa dove." : real_roomp(i->in_room)->name));
				strcat(buf,buf2);
				j--;
			}
		}

	/* buf e' sullo stack: il paginatore deve averne una copia */
	page_string(ch->desc, buf, true);

	if(j==0) {
		send_to_char("Hai molta confusione in testa.\n\r",ch);
	}
	if(j==level>>1) {
		send_to_char("Non trovi nulla di simile.\n\r",ch);
	}
}


#endif


void spell_poison(byte level, struct char_data* ch,
				  struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim || obj);

	if(check_peaceful(victim, "")) { // SALVO metto il controllo peaceful
		return;
	}
	if(victim) {
		if(IS_SET(victim->M_immune,IMM_POISON)  /* should fix imm_poison bug */
		  ) {
			/* find better place later   */
			send_to_char("Il $c0010veleno$c0007 non sembra sortire alcun effetto!\n\r",victim);
			return;
		}

		if(IS_NPC(ch)) {
			if(!IS_SET(ch->specials.act, ACT_DEADLY)) {
				if(!ImpSaveSpell(victim, SAVING_PARA, 0)) {
					af.type = SPELL_POISON;
					af.duration = level*2;
					af.modifier = -2;
					af.location = APPLY_STR;
					af.bitvector = AFF_POISON;
					affect_join(victim, &af, FALSE, FALSE);
					send_to_char("$c0003Ti senti molto male.\n\r", victim);
					GET_HIT(victim) -= 1 ; // Gaia 2001
					alter_hit(victim, 0);    // Gaia 2001
					if(!IS_PC(victim)) {
						AddHated(victim, ch);
					}
					if(!victim->specials.fighting) {
						set_fighting(victim, ch);
					}
				}
				else {
					FailPoison(victim,ch);
					return;
				}
			}
			else {
				if(!ImpSaveSpell(victim, SAVING_PARA, 0)) {
					act("$c0010Un veleno mortale entra nelle tue vene.", FALSE, victim,
						0, 0, TO_CHAR);
					if(!IS_PC(victim)) {
						AddHated(victim, ch);
					}
					damage(victim, victim, MAX(10, GET_HIT(victim)*2), SPELL_POISON, 5);
				}
				else {
					FailPoison(victim,ch);
					return;
				}
			}
		}
		else {
			if(!ImpSaveSpell(victim, SAVING_PARA, 0)) {
				af.type = SPELL_POISON;
				af.duration = level*2;
				af.modifier = -2;
				af.location = APPLY_STR;
				af.bitvector = AFF_POISON;
				affect_join(victim, &af, FALSE, FALSE);

				send_to_char("$c0003Improvvisamente ti senti molto male.\n\r", victim);
                act("$c0003Sembra che $N $c0003si senta molto male.", FALSE, ch, 0,victim, TO_ROOM);
				GET_HIT(victim) -= 1 ; // Gaia 2001
				alter_hit(victim, 0);    // Gaia 2001
				if(!IS_PC(victim)) {
					AddHated(victim, ch);
				}
				if(!victim->specials.fighting && !IS_PC(victim)) {
					set_fighting(victim, ch);
				}
			}
			else {
				FailPoison(victim,ch);
			}
		}
	}
	else if(obj) {
		/* Object poison */
		if(obj->obj_flags.type_flag == ITEM_DRINKCON) {
			SET_BIT(obj->obj_flags.value[3], DRINK_POISON);
		}
		else if(obj->obj_flags.type_flag == ITEM_FOOD) {
			obj->obj_flags.value[3] = 1;
		}
	}
	else {
		mudlog(LOG_SYSERR, "!victim and !obj in spell_poison (magic.c)");
	}
}


void spell_protection_from_evil(byte level, struct char_data* ch,
								struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);

	if(HasActiveProtEvil(victim)) {
		return;
	}

	af.type      = SPELL_PROTECT_FROM_EVIL;
	af.duration  = 24;
	af.modifier  = 0;
	af.location  = APPLY_NONE;
	af.bitvector = AFF_PROTECT_FROM_EVIL;
	affect_to_char(victim, &af);
	send_to_char("$c0014Senti scendere su di te una protezione contro il Male!\n\r", victim);
}

void spell_protection_from_evil_group(byte level, struct char_data* ch,
									  struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;
	struct char_data* dude;
	bool applied = false;

	for(dude = skip_anti_magic(ch, real_roomp(ch->in_room)->people); dude; dude = skip_anti_magic(ch, dude->next_in_room))
		if(IS_FOLLOWING(ch,dude)) {
			if(HasActiveProtEvil(dude)) {
				continue;
			}
			af.type      = SPELL_PROT_FROM_EVIL_GROUP;
			af.duration  = 24;
			af.modifier  = 0;
			af.location  = APPLY_NONE;
			af.bitvector = AFF_PROTECT_FROM_EVIL;
			affect_to_char(dude, &af);
			send_to_char("$c0014Senti scendere su di te una protezione contro il Male!\n\r", dude);
			applied = true;
		}

	if(!applied) {
		send_to_char("L'incantesimo sembra sprecato.\n\r", ch);
	}
}


void spell_remove_curse(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	int i, found=FALSE;

	assert(ch && (victim || obj));

	if(obj) {
		if(IS_SET(obj->obj_flags.extra_flags, ITEM_NODROP)) {
			act("$p $c0015brilla$c0007 per un attimo di una $c0012luce azzurra$c0007.", TRUE, ch, obj, 0, TO_CHAR);
			act("$p, nelle mani di $n, $c0015brilla$c0007 per un attimo di una $c0012luce azzurra$c0007.", TRUE, ch, obj, 0, TO_ROOM);
			REMOVE_BIT(obj->obj_flags.extra_flags, ITEM_NODROP);
		}
	}
	else {
		/* Then it is a PC | NPC */
		if(affected_by_spell(victim, SPELL_CURSE)) {
			act("$n $c0015brilla$c0007 per un attimo di $c0009rosso$c0007, poi di $c0012azzurro$c0007.",FALSE,victim,0,0,TO_ROOM);
			act("Ti senti meglio.",FALSE,victim,0,0,TO_CHAR);
			affect_from_char(victim, SPELL_CURSE);
		}
		else {
			/* uncurse items equiped by a person */
			i=0;
			do {
				if(victim->equipment[i]) {
					if(IS_SET(victim->equipment[i]->obj_flags.extra_flags, ITEM_NODROP)) {
						spell_remove_curse(level,victim,NULL,victim->equipment[i]);
						found=TRUE;
					}
				}
				i++;
			}
			while(i<MAX_WEAR && !found);
		}

		/* ACIDUS 2003 l'heal su se stessi non fa cambiare align */
		if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch) && !(ch == victim)) {
			apply_alignment_delta(ch, 2);
		}
	}
}




void spell_remove_poison(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {

	assert(ch && (victim || obj));

	if(victim) {
		if(affected_by_spell(victim,SPELL_POISON)) {
			affect_from_char(victim,SPELL_POISON);
			act("$c0014Un caldo formicolio pervade il tuo corpo.", FALSE, victim, NULL,
				NULL, TO_CHAR);
			act("$c0014Sembra che $n $c0014stia meglio.", FALSE, victim, NULL, NULL, TO_ROOM);
		}
	}
	else {
		if((obj->obj_flags.type_flag == ITEM_DRINKCON) ||
				(obj->obj_flags.type_flag == ITEM_FOOD)) {
			obj->obj_flags.value[3] = 0;
			act("Una nuvola di $c0014vapore$c0007 avvolge momentaneamente $p.", FALSE, ch, obj,
				NULL, TO_CHAR);
			act("Una nuvola di $c0014vapore$c0007 avvolge momentaneamente $p.", TRUE, ch, obj,
				NULL, TO_ROOM);
		}
	}
}



void spell_fireshield(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	if(!affected_by_spell(victim, SPELL_FIRESHIELD)) {

		act("$n esegue un gesto con le mani ed uno $c0001scudo di fuoco$c0007 l$b avvolge.",TRUE,victim,0,0,TO_ROOM);
		act("Inizi a $c0015brillare$c0007 avvolt$b dalle $c0001fiamme$c0007 di uno $c0001scudo di fuoco$c0007.",TRUE,victim,0,0,TO_CHAR);

		af.type      = SPELL_FIRESHIELD;
		af.duration  = (level<LOW_IMMORTAL) ? 3 : level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = AFF_FIRESHIELD;
		affect_to_char(victim, &af);
	}
}

void spell_sanctuary(byte level, struct char_data* ch,
					 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	if(!HasActiveSanctuary(victim)) {

		act("$n viene avvolt$b da un alone di $c0015luce Divina$c0007.",TRUE,victim,0,0,TO_ROOM);
		act("Inizi a brillare di una $c0015luce Divina$c0007.",TRUE,victim,0,0,TO_CHAR);

		af.type      = SPELL_SANCTUARY;
		af.duration  = (level<LOW_IMMORTAL) ? 3 : level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = AFF_SANCTUARY;
		affect_to_char(victim, &af);

        if(HasClass(ch, CLASS_CLERIC) && IS_PC(victim) && ch != victim && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_CLERIC_3] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_CLERIC_3] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_CLERIC_3, CLASS_ACHIE);
        }
	}
}



void spell_sleep(byte level, struct char_data* ch,
				 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);

	if(phase_boss_resists_crowd_control(victim)) {
		FailSleep(victim, ch);
		return;
	}

	if(IsImmune(victim, IMM_SLEEP)) {
		FailSleep(victim, ch);
		return;
	}
	if(IsResist(victim, IMM_SLEEP)) {
		if(saves_spell(victim, SAVING_SPELL)) {
			FailSleep(victim, ch);
			return;
		}
		if(saves_spell(victim, SAVING_SPELL)) {
			FailSleep(victim, ch);
			return;
		}
	}
	else if(!IsSusc(victim, IMM_SLEEP)) {
		if(saves_spell(victim, SAVING_SPELL)) {
			FailSleep(victim, ch);
			return;
		}
	}

	af.type      = SPELL_SLEEP;
	af.duration  = 4+level;
	af.modifier  = 0;
	af.location  = APPLY_NONE;
	af.bitvector = AFF_SLEEP;
	affect_join(victim, &af, FALSE, FALSE);

	if(GET_POS(victim) > POSITION_SLEEPING) {
		act("Hai molto... molto sonno... zzzzzz!",FALSE,victim,0,0,TO_CHAR);
		act("$n si mette a dormire.",TRUE,victim,0,0,TO_ROOM);
		phase_boss_try_set_pos(victim, POSITION_SLEEPING);
	}
}



void spell_strength(byte level, struct char_data* ch,
					struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);


	if(!affected_by_spell(victim,SPELL_STRENGTH)) {
		act("Ti senti piu' $c0009forte$c0007!", FALSE, victim,0,0,TO_CHAR);
		act("$n sembra piu' $c0009forte$c0007!",
			FALSE, victim, 0, 0, TO_ROOM);
		af.type      = SPELL_STRENGTH;
		af.duration  = 2*level;
		if(IS_NPC(victim))
			if(level >= CREATOR) {
				af.modifier = 25 - GET_STR(victim);
			}
			else {
				af.modifier = number(1,6);
			}
		else {

			if(HasClass(ch, CLASS_WARRIOR) || HasClass(ch,CLASS_BARBARIAN)) {
				af.modifier = number(1,8);
			}
			else if(HasClass(ch, CLASS_CLERIC) ||
					HasClass(ch, CLASS_THIEF)) {
				af.modifier = number(1,6);
			}
			else {
				af.modifier = number(1,4);
			}
		}
		af.location  = APPLY_STR;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}
	else {

		act("Non succede nulla.", FALSE, ch,0,0,TO_CHAR);

	}
}



void spell_ventriloquate(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	/* Not possible!! No argument! */
}



void spell_word_of_recall(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {
	Alarmud::QuestNoteTransportUsed(ch);
	int location;


	assert(victim);

	if(IS_NPC(victim)) {
		return;
	}

	/*  loc_nr = GET_HOME(ch); */

	if(victim->player.hometown) {
		location = victim->player.hometown;
	}
	else {
		location = 3001;
	}

	if(!real_roomp(location)) {
		send_to_char("Non hai la piu' pallida idea di dove sei!\n\r", victim);
		location = 0;
		return;
	}

	if(victim->specials.fighting) {
		send_to_char("Eh gia', mentre combatti... e poi?!?\n\r",ch);
		return;
	}

	if(IS_AFFECTED2((IS_POLY(victim)) ? victim->desc->original : victim, AFF2_PKILLER)) {  // SALVO sistemato controllo pkiller
		send_to_char("L'incantesimo si spegne inefficace.\n\r",ch);
		return;
	}


	if(BlockOffPmpTravel(victim, victim->in_room, false, false)) {
		return;
	}

	/* a location has been found. */

	act("$n si $c0010smaterializza$c0007 e $c0008scompare$c0007.", TRUE, victim, 0, 0, TO_ROOM);
	char_from_room(victim);
	char_to_room(victim, location);
	act("La $c0008figura$c0007 di $n si $c0010materializza$c0007 improvvisamente davanti a te.", TRUE, victim, 0, 0, TO_ROOM);
	do_look(victim, "",15);

}


void spell_summon(byte level, struct char_data* ch,
				  struct char_data* victim, struct obj_data* obj) {
	struct char_data* tmp;
	struct room_data* rp;
	int count;

	assert(ch && victim);

	if(victim->in_room <= NOWHERE) {
		send_to_char("Non c'e' nessuno con quel nome!\n\r", ch);
		return;
	}

	if((rp = real_roomp(ch->in_room)) == NULL) {
		return;
	}

    if(!IS_PC(victim) && affected_by_spell(victim,STATUS_QUEST)) {
        act("Non si bara! ;)\n\r", FALSE, ch, 0, ch, TO_CHAR);
        return;
    }

	if(BlockInstanceTravelSelf(ch, ch->in_room)) {
		return;
	}

	if(ROOM_NO_SUMMON(rp) || IS_SET(rp->room_flags, NO_MAGIC)) {
		send_to_char("$c0008Un'oscura magia ti blocca.\n\r", ch);
		return;
	}

	if(IS_SET(rp->room_flags, TUNNEL)) {
		send_to_char("Non c'e' abbastanza spazio!\n\r", ch);
		return;
	}

	/* sott'acqua basta la bolla d'aria, che do_cast pretende gia' per lanciare */
	if(rp->sector_type == SECT_AIR) {
		send_to_char("$c0008Oscuri poteri$c0007 bloccano la tua evocazione.\n\r", ch);
		return;
	}

	if(check_peaceful(ch, "Antichi poteri bloccano la tua magia.\n\r")) {
		return;
	}

    if(BlockOffPmpTravel(ch, ch->in_room, false, false)) {
        return;
    }

	if(check_peaceful(victim, "")) {
		send_to_char("Non riesci a superare le difese magiche.\n\r", ch);
		return;
	}

	if(BlockInstanceTravelOther(ch, victim->in_room)) {
		return;
	}

	if(ROOM_NO_SUMMON(real_roomp(victim->in_room))) {
		send_to_char("Un'antica $c0012magia$c0007 blocca l'evocazione.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= LOW_IMMORTAL) {  // SALVO non deve agire su un immortale
		send_to_char("Una grossa mano appare improvvisamente e ti da' una botta in testa!\n\r", ch);
		return;
	}

	if(victim->specials.fighting) {
		send_to_char("Non riesci a mettere a $c0009fuoco$c0007 la sua posizione... sta combattendo!\n", ch);
		return;
	}

	if(IS_SET(SystemFlags,SYS_NOSUMMON)) {
		send_to_char("Una $c0008nebbia oscura$c0007 blocca il tuo tentativo!\n",ch);
		return;
	}

	if(BlockOffPmpTravel(ch, victim->in_room, true, false)) {
		return;
	}

	if(CanFightEachOther(ch,victim)) {
		if(saves_spell(victim, SAVING_SPELL) &&
				(GetMaxLevel(ch)-GetMaxLevel(victim)+number(1,100))>50) {
			act("Non riesci ad evocare $c0015$N$c0007!",FALSE,ch,0,victim,TO_CHAR);
			act("$c0015$n$c0007 ha appena cercato di evocarti!",FALSE,ch,0,victim,TO_VICT);
			return;
		}
	}


	if(!IS_PC(victim)) {
		count = 0;
		for(tmp=real_roomp(victim->in_room)->people;
				tmp; tmp = tmp->next_in_room) {
			count++;
		}

		if(count==0) {
			send_to_char("Non riesci.\n\r", ch);
			return;
		}
		else {
			count = number(0,count);

			for(tmp=real_roomp(victim->in_room)->people;
					count && tmp;
					tmp = tmp->next_in_room, count--)
				;

			if((tmp && GET_MAX_HIT(tmp) < GET_HIT(ch) &&
					!anti_magic_shields(ch, tmp) &&
					!saves_spell(tmp,SAVING_SPELL))) {
				RawSummon(tmp, ch);
			}
			else {
				send_to_char("Non riesci.\n\r", ch);
				return;
			}
		}
	}
	else {
		RawSummon(victim, ch);
	}
}


void RawSummon(struct char_data* v, struct char_data* c) {
	long   target;
	struct obj_data* o, *n;
	int    j;
	char buf[400];

	/* this section run if the mob is above 3 levels above the caster */
	/* destroys the mobs EQ */

	if(IS_NPC(v) && (!IS_SET(v->specials.act, ACT_POLYSELF)) &&
			(GetMaxLevel(v) > GetMaxLevel(c)+3)) {
		act("$N resiste, e tutto quello che indossava viene distrutto!", TRUE, c, 0, v, TO_CHAR);
		/* remove objects from victim */
		for(j = 0; j < MAX_WEAR; j++) {
			if(v->equipment[j]) {
				o = unequip_char(v, j);
				extract_obj(o);
			}
		}
		for(o = v->carrying; o; o = n) {
			n = o->next_content;
			obj_from_char(o);
			extract_obj(o);
		}
		AddHated(v, c);
	}
	else {
		if(!EasySummon) {
			send_to_char("Perdi conoscenza!\n\r",c);
			WAIT_STATE(c, PULSE_VIOLENCE*6); // summon
			GET_POS(c) = POSITION_STUNNED;
		}
	}

	act("$n $c0008scompare$c0007 improvvisamente.",TRUE,v,0,0,TO_ROOM);
	target = c->in_room;
	char_from_room(v);
	char_to_room(v,target);

	act("$c0015$n$c0007 appare improvvisamente.",TRUE,v,0,0,TO_ROOM);

	sprintf(buf, "$c0015%s$c0007 ti ha evocato a se!\n\r",
			(IS_NPC(c)?c->player.short_descr:GET_NAME(c)));
	send_to_char(buf, v);
	do_look(v,"",15);

	if(IS_NPC(v) && !(IS_SET(v->specials.act,ACT_POLYSELF)) &&
			((IS_SET(v->specials.act, ACT_AGGRESSIVE) ||
			  (IS_SET(v->specials.act, ACT_META_AGG))))) {
		if(CAN_SEE(v,c)) {
			act("$n ti $c0009ringhia$c0007 contro.", 1, v, 0, c, TO_VICT);
			act("$n $c0009ringhia$c0007 contro $N.", 1, v, 0, c, TO_NOTVICT);
			hit(v, c, TYPE_UNDEFINED);
		}
	}
}


void spell_charm_person(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(ch && victim);

	if(victim == ch) {
		send_to_char("Ti piaci ancora di piu'!\n\r", ch);
		return;
	}

	if(!IS_AFFECTED(victim, AFF_CHARM) && !IS_AFFECTED(ch, AFF_CHARM)) {
		if(circle_follow(victim, ch)) {
			send_to_char("State giocando a rincorrervi???\n\r", ch);
			return;
		}

		if(!IsPerson(victim)) {
			send_to_char("Uhm,  non e' che sia esattamente una persona...\n\r",ch);
			return;
		}

        if(IS_MOB(victim) && (mob_index[victim->nr].iVNum >= QUEST_ZONE && mob_index[victim->nr].iVNum <= QUEST_ZONE+99))
        {
            act("$N non vuole seguire nessuno!", TRUE, ch, 0, victim, TO_CHAR);
            return;
        }

		if(GetMaxLevel(victim) > GetMaxLevel(ch)+3) {
			FailCharm(victim, ch);
			return;
		}

		if(too_many_followers(ch)) {
			act("$N da un'occhiata alla quantita' di gente che ti segue e si rifiuta si aggiungersi!",
				TRUE, ch, ch->equipment[WIELD], victim, TO_CHAR);
			act("$N da un'occhiata alla quantita' di gente che segue $n e si rifiuta di seguirl$b!",
				TRUE, ch, ch->equipment[WIELD], victim, TO_ROOM);
			return;
		}

		if(IsImmune(victim, IMM_CHARM) || (WeaponImmune(victim))) {
			FailCharm(victim,ch);
			return;
		}

		if(IsResist(victim, IMM_CHARM)) {
			if(saves_spell(victim, SAVING_PARA)) {
				FailCharm(victim,ch);
				return;
			}

			if(saves_spell(victim, SAVING_PARA)) {
				FailCharm(victim,ch);
				return;
			}
		}
		else {
			if(!IsSusc(victim, IMM_CHARM)) {
				if(saves_spell(victim, SAVING_PARA)) {
					FailCharm(victim,ch);
					return;
				}
			}
		}

		if(victim->master) {
			stop_follower(victim);
		}

		add_follower(victim, ch);

		af.type      = SPELL_CHARM_PERSON;

		if(GET_CHR(ch)) {
			af.duration  = follow_time(ch);
		}
		else {
			af.duration  = 24*18;
		}

		if(IS_GOOD(victim) && IS_GOOD(ch)) {
			af.duration *= 2;
		}
		if(IS_EVIL(victim) && IS_EVIL(ch)) {
			af.duration  += af.duration >> 1;
		}


		af.modifier  = 0;
		af.location  = 0;
		af.bitvector = AFF_CHARM;
		affect_to_char(victim, &af);

		act("Non ti pare che $n sia proprio simpatic$b?",FALSE,ch,0,victim,TO_VICT);

		if(!IS_PC(ch)) {
			REMOVE_BIT(victim->specials.act, ACT_AGGRESSIVE);
			SET_BIT(victim->specials.act, ACT_SENTINEL);
		}
	}
}



void spell_charm_monster(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(ch && victim);

	if(victim == ch) {
		send_to_char("Ti piaci ancora di piu'!\n\r", ch);
		return;
	}

	if(IsVeggie(victim)) {
		send_to_char("Non puoi incantare una pianta!\n\r", ch);
		return;
	}

    if(IS_MOB(victim) && (mob_index[victim->nr].iVNum >= QUEST_ZONE && mob_index[victim->nr].iVNum <= QUEST_ZONE+99))
    {
        act("$N non vuole seguire nessuno!", TRUE, ch, 0, victim, TO_CHAR);
        return;
    }

	if(GetMaxLevel(victim) > GetMaxLevel(ch)+3) {
		FailCharm(victim, ch);
		return;
	}

	if(too_many_followers(ch)) {
		act("$N da' uno sguardo alla folla che ti segue e rifiuta di aggiungersi!",
			TRUE, ch, 0, victim, TO_CHAR);
		act("$N da' uno sguardo alla folla che segue $n e rifiuta di aggiungersi!",
			TRUE, ch, 0, victim, TO_ROOM);
		return;
	}

	if(!IS_AFFECTED(victim, AFF_CHARM) && !IS_AFFECTED(ch, AFF_CHARM)) {
		if(circle_follow(victim, ch)) {
			send_to_char("State giocando a rincorrevi?\n\r", ch);
			return;
		}
		if(IsImmune(victim, IMM_CHARM) || (WeaponImmune(victim))) {
			FailCharm(victim,ch);
			return;
		}
		if(IsResist(victim, IMM_CHARM)) {
			if(saves_spell(victim, SAVING_PARA)) {
				FailCharm(victim,ch);
				return;
			}

			if(saves_spell(victim, SAVING_PARA)) {
				FailCharm(victim,ch);
				return;
			}
		}
		else {
			if(!IsSusc(victim, IMM_CHARM)) {
				if(saves_spell(victim, SAVING_PARA)) {
					FailCharm(victim,ch);
					return;
				}
			}
		}

		if(victim->master) {
			stop_follower(victim);
		}

		add_follower(victim, ch);

		af.type      = SPELL_CHARM_PERSON;

		if(GET_CHR(ch)) {
			af.duration  = follow_time(ch);
		}
		else {
			af.duration  = 24*18;
		}

		if(IS_GOOD(victim) && IS_GOOD(ch)) {
			af.duration *= 2;
		}
		if(IS_EVIL(victim) && IS_EVIL(ch)) {
			af.duration  += af.duration >> 1;
		}


		af.modifier  = 0;
		af.location  = 0;
		af.bitvector = AFF_CHARM;
		affect_to_char(victim, &af);

		act("Non ti sembra che $n sia proprio simpatic$b?",FALSE,ch,0,victim,TO_VICT);

		if(!IS_PC(ch)) {
			REMOVE_BIT(victim->specials.act, ACT_AGGRESSIVE);
			SET_BIT(victim->specials.act, ACT_SENTINEL);
		}

	}
}


void spell_sense_life(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* /*obj*/) {
	if(victim == nullptr) {
		mudlog(LOG_SYSERR, "spell_sense_life: victim null (caster=%s)",
			   (ch && GET_NAME(ch)) ? GET_NAME(ch) : "?");
		return;
	}
	if(level < 0 || level > ABS_MAX_LVL) {
		return;
	}

	if(affected_by_spell(victim, SPELL_SENSE_LIFE) || IS_AFFECTED(victim, AFF_SENSE_LIFE)) {
		send_to_char("Percepisci gia' le forme di vita nascoste intorno a te.\n\r", victim);
		if(ch != nullptr && ch != victim) {
			act("$N percepisce gia' le forme di vita nascoste.", false, ch, nullptr, victim,
				TO_CHAR);
		}
		return;
	}

	affected_type af {};
	af.type = SPELL_SENSE_LIFE;
	af.duration = static_cast<int>(level) * 5;
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = AFF_SENSE_LIFE;
	affect_to_char(victim, &af);

	act("Gli occhi di $n vengono attraversati da un breve $c0015lampo di luce$c0007.", false,
		victim, nullptr, nullptr, TO_ROOM);
	send_to_char(
		"I tuoi sensi si affilano: percepisci le forme di vita nascoste intorno a te.\n\r",
		victim);
}

void spell_globe_minor_inv(byte level, struct char_data* ch,
						   struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);

	if(!affected_by_spell(victim, SPELL_GLOBE_MINOR_INV)) {
		if(ch != victim) {
			act("$n evoca un piccolo $c0012globo$c0007 di protezione attorno a se.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("Evochi un piccolo $c0012globo$c0007 di protezione attorno a $N.", FALSE, ch, 0, victim, TO_CHAR);
			act("$n evoca un piccolo $c0012globo$c0007 di protezione attorno a te.", FALSE, ch, 0, victim, TO_VICT);
		}
		else {
			act("$n evoca un piccolo $c0012globo$c0007 di protezione attorno a se.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("Evochi un piccolo $c0012globo$c0007 di protezione attorno a te.", FALSE, ch, 0, victim, TO_CHAR);
		}

		af.type      = SPELL_GLOBE_MINOR_INV;
		af.duration  = (level<LOW_IMMORTAL) ? level/10 : level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}
	else {
		if(ch != victim) {
            act("Non appena lanci l'incantesimo capisci che era gia' protett$B.", FALSE, ch, 0, victim, TO_CHAR);
		}
		else {
            act("Non appena lanci l'incantesimo capisci che eri gia' protett$b.", FALSE, ch, 0, victim, TO_CHAR);
		}
	}
}

void spell_globe_major_inv(byte level, struct char_data* ch,
						   struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	assert(victim);

	if(!affected_by_spell(victim, SPELL_GLOBE_MAJOR_INV)) {
		if(ch != victim) {
			act("$n evoca un $c0014globo$c0007 di protezione attorno a $N.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("Evochi un $c0014globo$c0007 di protezione attorno a $N.", FALSE, ch, 0, victim, TO_CHAR);
			act("$n evoca un $c0014globo$c0007 di protezione attorno a te.", FALSE, ch, 0, victim, TO_VICT);
		}
		else {
			act("$n evoca un $c0014globo$c0007 di protezione attorno a se.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("Evochi un $c0014globo$c0007 di protezione attorno a te.", FALSE, ch, 0, victim, TO_CHAR);
		}

		af.type      = SPELL_GLOBE_MAJOR_INV;
		af.duration  = (level<LOW_IMMORTAL) ? level/10 : level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}
	else {
		if(ch != victim) {
			act("Non appena lanci l'incantesimo capisci che era gia' protett$B.", FALSE, ch, 0, victim, TO_CHAR);
		}
		else {
			act("Non appena lanci l'incantesimo capisci che eri gia' protett$b.", FALSE, ch, 0, victim, TO_CHAR);
		}
	}

}

/* Globo anti-magia: quando si attiva toglie dal bersaglio solo i veri
 * incantesimi. Restano pray, quest, innati, skill (anche psioniche),
 * lingue, soffi, timer di riuso e il globo stesso. L'equipaggiamento e
 * gli innati di razza/classe non stanno in ch->affected, quindi restano. */
static bool is_shell_dispellable(int type) {
	if(type <= 0 || type > MAX_EXIST_SPELL) {
		return false;    /* soffi (FIRST_BREATH_WEAPON..) e TYPE_* compresi */
	}
	switch(type) {
	/* non sono incantesimi */
	case SPELL_PRAYER:
	case STATUS_QUEST:
	case SPELL_NO_MESSAGE:          /* flag pkiller, penalita' di skill */
	case SPELL_RICORDO_HP:          /* pergamene di sistema */
	case SPELL_DESTINO_HP:
	case SPELL_MIND_OVER_MATTER:    /* potere psionico */
	case SPELL_ANTI_MAGIC_SHELL:
	/* timer di riuso messi su chi lancia, non effetti attivi */
	case SPELL_CREEPING_DEATH:
	case SPELL_CHANGE_FORM:
	case SPELL_FAMILIAR:
	case SPELL_ANIMAL_FRIENDSHIP:
	case SPELL_ANIMAL_SUM_1:
	case SPELL_ANIMAL_SUM_2:
	case SPELL_ANIMAL_SUM_3:
	case SPELL_DUST_DEVIL:
	case SPELL_DRAGON_RIDE:
	/* trasformazioni: la fine richiede do_return, gestita solo allo scadere */
	case SPELL_POLY_SELF:
	case SPELL_TREE:
	/* innati */
	case INNATE_RACE_FLY:
	case INNATE_RACE_WATERBREATH:
	case INNATE_RACE_INFRAVISION:
	case INNATE_CLASS_DETECT_EVIL:
	case INNATE_CLASS_PROT_EVIL:
	/* lingue */
	case LANG_COMMON:
	case LANG_ELVISH:
	case LANG_HALFLING:
	case LANG_DWARVISH:
	case LANG_ORCISH:
	case LANG_GIANTISH:
	case LANG_OGRE:
	case LANG_GNOMISH:
	/* skill, psioniche comprese */
	case SKILL_SNEAK:
	case SKILL_HIDE:
	case SKILL_STEAL:
	case SKILL_BACKSTAB:
	case SKILL_PICK_LOCK:
	case SKILL_KICK:
	case SKILL_BASH:
	case SKILL_RESCUE:
	case SKILL_MANTRA:
	case SKILL_FIRST_AID:
	case SKILL_SIGN:
	case SKILL_RIDE:
	case SKILL_SWITCH_OPP:
	case SKILL_DODGE:
	case SKILL_REMOVE_TRAP:
	case SKILL_RETREAT:
	case SKILL_QUIV_PALM:
	case SKILL_SAFE_FALL:
	case SKILL_FEIGN_DEATH:
	case SKILL_HUNT:
	case SKILL_FIND_TRAP:
	case SKILL_SPRING_LEAP:
	case SKILL_DISARM:
	case SKILL_READ_MAGIC:
	case SKILL_EVALUATE:
	case SKILL_SPY:
	case SKILL_DOORBASH:
	case SKILL_SWIM:
	case SKILL_CONS_UNDEAD:
	case SKILL_CONS_VEGGIE:
	case SKILL_CONS_DEMON:
	case SKILL_CONS_ANIMAL:
	case SKILL_CONS_REPTILE:
	case SKILL_CONS_PEOPLE:
	case SKILL_CONS_GIANT:
	case SKILL_CONS_OTHER:
	case SKILL_DISGUISE:
	case SKILL_CLIMB:
	case SKILL_FINGER:
	case SKILL_TSPY:
	case SKILL_EAVESDROP:
	case SKILL_PARRY:
	case SKILL_MINER:
	case SKILL_BERSERK:
	case SKILL_TAN:
	case SKILL_AVOID_BACK_ATTACK:
	case SKILL_FIND_FOOD:
	case SKILL_FIND_WATER:
	case SKILL_MEMORIZE:
	case SKILL_BELLOW:
	case SKILL_DOORWAY:
	case SKILL_PORTAL:
	case SKILL_SUMMON:
	case SKILL_INVIS:
	case SKILL_CANIBALIZE:
	case SKILL_FLAME_SHROUD:
	case SKILL_AURA_SIGHT:
	case SKILL_GREAT_SIGHT:
	case SKILL_PSIONIC_BLAST:
	case SKILL_HYPNOSIS:
	case SKILL_MEDITATE:
	case SKILL_SCRY:
	case SKILL_ADRENALIZE:
	case SKILL_BREW:
	case SKILL_RATION:
	case SKILL_HOLY_WARCRY:
	case SKILL_BLESSING:
	case SKILL_LAY_ON_HANDS:
	case SKILL_HEROIC_RESCUE:
	case SKILL_DUAL_WIELD:
	case SKILL_PSI_SHIELD:
	case SKILL_ESP:
	case SKILL_MIND_BURN:
	case SKILL_CLAIRVOYANCE:
	case SKILL_DANGER_SENSE:
	case SKILL_DISINTEGRATE:
	case SKILL_TELEKINESIS:
	case SKILL_LEVITATION:
	case SKILL_CELL_ADJUSTMENT:
	case SKILL_CHAMELEON:
	case SKILL_PSI_STRENGTH:
	case SKILL_MIND_OVER_BODY:
	case SKILL_PROBABILITY_TRAVEL:
	case SKILL_PSI_TELEPORT:
	case SKILL_DOMINATION:
	case SKILL_MIND_WIPE:
	case SKILL_PSYCHIC_CRUSH:
	case SKILL_TOWER_IRON_WILL:
	case SKILL_MINDBLANK:
	case SKILL_PSYCHIC_IMPERSONATION:
	case SKILL_ULTRA_BLAST:
	case SKILL_INTENSIFY:
	case SKILL_SPOT:
	case SKILL_IMMOLATION:
	case SKILL_DAIMOKU:
	case SKILL_FORGE:
	case SKILL_DETERMINE:
	case SKILL_EQUILIBRIUM:
	case SKILL_HILT_SMASH:
	case SKILL_FURY_HOWL:
	case SKILL_PRESSURE_POINT:
	case SKILL_CHEAP_SHOT:
	case SKILL_TACTICAL_STRIKE:
	case SKILL_MIND_SPIKE:
	case SKILL_GROUND_GRAVITY:
		return false;
	default:
		return true;
	}
}

/* Toglie da victim tutti gli incantesimi (is_shell_dispellable), un tipo
 * alla volta, con il messaggio di fine come allo scadere naturale.
 * Torna false se victim non e' piu' valido. */
static bool anti_magic_strip(struct char_data* victim) {
	bool removed = true;
	while(removed) {
		removed = false;
		for(struct affected_type* af = victim->affected; af != nullptr; af = af->next) {
			if(!is_shell_dispellable(af->type)) {
				continue;
			}
			const short type = af->type;
			/* SpellWearOff tace se restano piu' affect dello stesso tipo */
			int same = 0;
			for(struct affected_type* a = victim->affected; a != nullptr; a = a->next) {
				if(a->type == type) {
					++same;
				}
			}
			for(; same > 1; --same) {
				one_affect_from_char(victim, type);
			}
			SpellWearOff(type, victim);
			if(!char_is_live(victim)) {
				return false;
			}
			if(affected_by_spell(victim, type)) {
				affect_from_char(victim, type);
			}
			removed = true;
			break;    /* la lista e' cambiata: si riparte dall'inizio */
		}
	}
	return true;
}

void spell_anti_magic_shell(byte level, struct char_data* ch,
							struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	if(!victim) {
		return;
	}

    if(!affected_by_spell(victim, SPELL_ANTI_MAGIC_SHELL)) {
        if(ch != victim) {
            act("$n evoca uno $c0012scudo anti-magia$c0007 attorno a $N.", FALSE, ch, 0, victim, TO_NOTVICT);
            act("Evochi uno $c0012scudo anti-magia$c0007 attorno a $N.", FALSE, ch, 0, victim, TO_CHAR);
            act("$n evoca uno $c0012scudo anti-magia$c0007 attorno a te.", FALSE, ch, 0, victim, TO_VICT);
        }
        else {
            act("$N evoca uno $c0012scudo anti-magia$c0007 attorno a se.", FALSE, ch, 0, victim, TO_NOTVICT);
            act("$c0012Crei uno scudo anti-magia attorno a te.", FALSE, ch, 0, victim, TO_CHAR);
        }

		/* prima chiamava spell_dispel_magic su ch (chi lancia), non sul bersaglio */
		if(!anti_magic_strip(victim)) {
			return;
		}

		af.type      = SPELL_ANTI_MAGIC_SHELL;
		af.duration  = (level<IMMORTALE) ? 1 : level;                                  /* one tic only! */
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}
	else {
		if(ch != victim) {
			act("$N ha gia' addosso uno $c0012scudo anti-magia$c0007.", FALSE, ch, 0, victim, TO_CHAR);
		}
		else {
			act("Hai gia' addosso uno $c0012scudo anti-magia$c0007.", FALSE, ch, 0, victim, TO_CHAR);
		}
	}

}


void spell_prismatic_spray(byte level, struct char_data* ch,
						   struct char_data* victim, struct obj_data* obj) {
	int dam;

	assert(ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	/* spell effects
	 * red 1 40 dam
	 * orange  2 80
	 * yellow 3 100
	 * green 4 poison
	 * blue 5 petrify
	 * indigo  6 feeble
	 * violet  7 teleport
	 */

	send_to_char("Lanci un fascio di luce $c0009p$c0010r$c0011i$c0012s$c0013m$c0014a$c0015t$c0009i$c0010c$c0011a$c0007 dalle tue mani.\n\r",ch);
	act("$n lancia un fascio di luce $c0009p$c0010r$c0011i$c0012s$c0013m$c0014a$c0015t$c0009i$c0010c$c0011a$c0007 dalle sue mani!",FALSE,ch,0,0,TO_ROOM);

	/* Blocco minimo: intoccabili annunciati prima del ciclo, che ha return interni. */
	bool area_skipped = false;
	for(char_data* u = real_roomp(ch->in_room)->people; u != nullptr; u = u->next_in_room) {
		if(area_spell_untouchable(ch, u)) {
			area_skipped = true;
		}
	}
	area_skip_notice(ch, area_skipped);
	/* Prima la lista: il raggio violetto teletrasporta (anche in una
	 * deathtrap), quindi next_in_room dopo l'effetto non e' affidabile. */
	const int room = ch->in_room;
	for(auto* const tmp_victim : room_people_snapshot(room)) {
		if(!char_in_room_people(ch, room)) {
			break;
		}
		if(!char_in_room_people(tmp_victim, room)) {
			continue; /* gia' portato via o estratto */
		}
		if(area_spell_untouchable(ch, tmp_victim)) {
			continue;
		}
		if(ch != tmp_victim) {
			if(!in_group(ch,tmp_victim) && !IS_IMMORTAL(tmp_victim)) {
				switch(number(1, 7)) {
				case 1:
					dam=40;
					if(!saves_spell(tmp_victim, SAVING_SPELL)) {
                        act("Colpisci $N con un raggio di $c0009luce rossa$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
						act("$N viene colpit$b da un raggio di $c0009luce rossa$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
						if(MissileDamage(ch, tmp_victim, dam, SPELL_PRISMATIC_SPRAY, 5) !=
								AllLiving) {
							return;
						}
					}
					break;
				case 2:
					dam=80;
					if(!saves_spell(tmp_victim, SAVING_SPELL)) {
                        act("Colpisci $N con un raggio di $c0015luce bianca$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
						act("$N viene colpit$b da un raggio di $c0015luce bianca$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
						if(MissileDamage(ch, tmp_victim, dam, SPELL_PRISMATIC_SPRAY, 5) !=
								AllLiving) {
							return;
						}
					}
					break;
				case 3:
					dam=100;
					if(!saves_spell(tmp_victim, SAVING_SPELL)) {
                        act("Colpisci $N con un raggio di $c0011luce gialla$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
						act("$N viene colpit$ da un raggio di $c0011luce gialla$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
						if(MissileDamage(ch, tmp_victim, dam, SPELL_PRISMATIC_SPRAY, 5) !=
								AllLiving) {
							return;
						}
					}
					break;
				/* these have internal saves already */
				case 4:
                    act("Colpisci $N con un raggio di $c0010luce verde$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
					act("$N viene colpit$b da un raggio di $c0010luce verde$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
					cast_poison(level,ch,"",SPELL_TYPE_SPELL,tmp_victim,NULL);
					break;
				case 5:
                    act("Colpisci $N con un raggio di $c0012luce blu$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
					act("$N viene colpit$b da un raggio di $c0012luce blu$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
					cast_paralyze(level,ch,"",SPELL_TYPE_SPELL,tmp_victim,NULL);
					break;
				case 6:
                    act("Colpisci $N con un raggio di $c0014luce celeste$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
					act("$N viene colpit$b da un raggio di $c0014luce celeste$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
					cast_feeblemind(level,ch,"",SPELL_TYPE_SPELL,tmp_victim,NULL);
					break;
				case 7:
                    act("Colpisci $N con un raggio di $c0013luce violetta$c0007!",FALSE,ch,0,tmp_victim,TO_CHAR);
					act("$N viene colpit$b da un raggio di $c0013luce violetta$c0007!",FALSE,ch,0,tmp_victim,TO_ROOM);
					cast_teleport(level,ch,"",SPELL_TYPE_SPELL,tmp_victim,NULL);
					break;
				default:        /* should never get here */
					dam=100;
					if(MissileDamage(ch, tmp_victim, dam, SPELL_PRISMATIC_SPRAY, 5) !=
							AllLiving) {
						return;
					}
					break;
				} /* end switch */
				if(!char_in_room_people(tmp_victim, room)) {
					continue; /* teletrasportato: niente combattimento a distanza */
				}
				if(!tmp_victim->specials.fighting &&      /* make them hate the caster */
						ch->specials.fighting != tmp_victim) {
					set_fighting(ch,tmp_victim);
				}
			}
			else
				act("Eviti il raggio $c0009c$c0010o$c0011l$c0012o$c0013r$c0014a$c0015t$c0009o$c0007!\n\r",FALSE, ch, 0, tmp_victim,
					TO_VICT);
		}
	}
} /* end pris */

void spell_incendiary_cloud(byte level, struct char_data* ch,struct char_data* victim, struct obj_data* obj) {
	struct char_data* tmp_victim, *temp;

	assert(ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	const int base_dam = dice(level,10);

	send_to_char("Nuvole di $c0001gas fiammeggiante$c0007 vengono sprigionate dalle tue mani.\n\r",ch);
	act("Nuvole di $c0001gas infuocato$c0007 si sprigionano dalle mani di $n!",FALSE,ch,0,0,TO_ROOM);

	bool area_skipped = false; /* Blocco minimo: intoccabili saltati, il ciclo continua */
	for(tmp_victim = character_list; tmp_victim; tmp_victim = temp) {
		temp = tmp_victim->next;
		if(area_spell_untouchable(ch, tmp_victim)) {
			area_skipped = true;
			continue;
		}
		if((ch->in_room == tmp_victim->in_room) && (ch != tmp_victim)) {
			if(!in_group(ch,tmp_victim) && !IS_IMMORTAL(tmp_victim)) {
				const bool saved = saves_spell(tmp_victim, SAVING_SPELL);
				const int hit_dam = SpellDamageBeforeApply(
					ch, base_dam, SPELL_INCENDIARY_CLOUD, saved, false);
				heat_blind(tmp_victim);
				SpellpowerSuppressGuard no_double_sp;
				MissileDamage(ch, tmp_victim, hit_dam, SPELL_INCENDIARY_CLOUD, 5);
			}
			else {
				act("Eviti di essere avvolto dalle fiamme!\n\r",FALSE, ch, 0, tmp_victim, TO_VICT);
			}
		}
	}          /* end for */

	area_skip_notice(ch, area_skipped);
}


void spell_comp_languages(byte level, struct char_data* ch,
						  struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;
	char buf[128];

	if(!victim) {
		return;
	}

	if(!affected_by_spell(victim, SPELL_COMP_LANGUAGES)) {

		if(ch != victim) {
			act("$c0003$n tocca dolcemente le orecchie di $N$c0003.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("$c0003Tocchi dolcemente le orecchie di $N$c0003.", FALSE, ch, 0, victim, TO_CHAR);
			act("$c0003$n $c0003tocca dolcemente le tue orecchie, ora riesci a comprendere tutto quello che viene detto!", FALSE, ch, 0, victim, TO_VICT);
		}
		else {
			act("$c0003$n$c0003 si tocca le orecchie.", FALSE, ch, 0, victim, TO_NOTVICT);
			act("$c0003Tocchi le tue orecchie, ora riesci a comprende tutto quello che viene detto!", FALSE, ch, 0, victim, TO_CHAR);
		}
		af.type      = SPELL_COMP_LANGUAGES;
		af.duration  = (level<LOW_IMMORTAL) ? static_cast<int>(level)/2 : level;                                  /* one tic only! */
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}

	else {
		if(ch != victim) {
			sprintf(buf,"$N puo' gia' capire tutti i linguaggi.");
		}
		else {
			sprintf(buf,"Riesci gia' a capire gli altri linguaggi.");
		}
		act(buf,FALSE,ch,0,victim,TO_CHAR);
	}

}


/* ***************************************************************************
 *                     Not cast-able spells                                  *
 * ************************************************************************* */


void spell_identify(byte level, struct char_data* ch,
					struct char_data* victim, struct obj_data* obj) {
	assert(ch && (obj || victim));

	/* Colori casuali: col1 scuro (2-8 tranne il 4), col2 chiaro (9-15),
	 * col3 contrasta con col2 per l'etichetta [RARO]. */
	const auto color_code = [](int code) {
		const std::string digits = std::to_string(code);
		return "$c" + std::string(4 - std::min<std::size_t>(digits.size(), 4), '0') + digits;
	};
	int dark = 0;
	do {
		dark = number(2, 8);
	} while(dark == 4);
	const int bright = number(9, 15);
	const std::string col1 = color_code(dark);
	const std::string col2 = color_code(bright);
	const std::string col3 = color_code(bright == 9 ? 15 : 9);

	const auto send = [ch](const std::string& text) {
		send_to_char(text.c_str(), ch);
	};
	const auto num = [](long long value) {
		return std::to_string(value);
	};
	const auto in_room_with = [ch](auto special) {
		return FindMobInRoomWithFunction(ch->in_room, reinterpret_cast<genericspecial_func>(special)) != nullptr;
	};

	if(obj) {
		if(!in_room_with(MobIdent) && !in_room_with(quest_item_shop) && !in_room_with(RentEditor)) {
			send_to_char("$c0011La conoscenza ti pervade:\n\r", ch);
		}

		std::string header = col1 + "Oggetto: '" + col2 + (obj->name != nullptr ? obj->name : "") + col1 +
							 "', Tipo di Oggetto " + col2 +
							 format_type_name(GET_ITEM_TYPE(obj), item_types_for(ch));
		if(IS_DIO(ch)) {
			header += " " + col1 + "V-Number Originario: " + col2 + num(obj->char_vnum);
		}
		send(header + "\n\r");

		const std::string owner = obj->personal_owner[0] != '\0' ?
								  std::string(obj->personal_owner) :
								  object_instance_extract_ed_owner(obj->name);
		if(!owner.empty()) {
			send(col1 + "Proprietario: " + col2 + owner + "\n\r");
		}

		if(obj->obj_flags.bitvector) {
			send(col1 + "L'oggetto dona le seguenti abilita':  ");
			send(col2 + format_bit_names(static_cast<unsigned>(obj->obj_flags.bitvector),
										 affected_bits_for(ch)) +
				 "\n\r");
		}

		send(col1 + "L'oggetto e': ");
		send(col2 + format_bit_names2(static_cast<unsigned>(obj->obj_flags.extra_flags),
									  extra_bits_for(ch),
									  static_cast<unsigned>(obj->obj_flags.extra_flags2),
									  extra_bits2_for(ch)) +
			 "\n\r");

		send(col1 + "Peso: " + col2 + num(obj->obj_flags.weight) +
			 col1 + ", Valore: " + col2 + format_thousands(obj->obj_flags.cost) +
			 col1 + ", Costo di rent: " + col2 + format_thousands(obj->obj_flags.cost_per_day) + " " +
			 col3 + (obj->obj_flags.cost >= LIM_ITEM_COST_MIN ? "[RARO]" : " ") + "\n\r");

		/* value[n] contiene il numero dell'incantesimo + 1 (0 = nessuno) */
		const auto send_spell = [&send, &col2, ch](int spell_plus_one) {
			if(spell_plus_one >= 1) {
				send(col2 + spell_display_name(spell_plus_one,
											   wants_italian_labels(ch)) +
					 "\n\r");
			}
		};
		const int* const value = obj->obj_flags.value;
		switch(GET_ITEM_TYPE(obj)) {
		case ITEM_SCROLL :
		case ITEM_POTION :
			send(col1 + "Livello " + col2 + num(value[0]) + col1 + " dell'incantesimo:\n\r");
			send_spell(value[1]);
			send_spell(value[2]);
			send_spell(value[3]);
			break;

		case ITEM_WAND :
		case ITEM_STAFF :
			send(col1 + "Ha " + col2 + num(value[1]) + col1 + " cariche totali, con " +
				 col2 + num(value[2]) + col1 + " cariche rimanenti.\n\r");
			send(col1 + "Livello " + col2 + num(value[0]) + col1 + " dell'incantesimo:\n\r");
			send_spell(value[3]);
			break;

		case ITEM_WEAPON : {
			send(col1 + "Dado di danno: '" + col2 + num(value[1]) + col1 + "d" +
				 col2 + num(value[2]) + col1 + "'\n\r");
			const unsigned dmg_bit = DamageTypeImmunityBit(Getw_type(obj));
			const std::string subtype = format_type_name(value[3], aszWeaponType);
			if(dmg_bit != 0) {
				const std::string dmg_label = format_bit_names(dmg_bit, immunity_names_for(ch));
				send(col1 + "Tipo di danno: '" + col2 + dmg_label + col1 + "' (" +
					 col2 + subtype + col1 + ")\n\r");
			}
			else {
				send(col1 + "Tipo di danno: '" + col2 + subtype + col1 + "'\n\r");
			}
			break;
		}

		case ITEM_ARMOR :
			send(col1 + (wants_italian_labels(ch) ? "Classe Armatura: " : "AC-apply di ") +
				 col2 + num(value[0]) + col1 + ".\n\r");
			break;

		default:
			break;
		}

		bool found = false;
		for(int i = 0; i < MAX_OBJ_AFFECT; i++) {
			const obj_affected_type& aff = obj->affected[i];
			if(aff.location == APPLY_NONE || aff.modifier == 0 || aff.location == APPLY_SKIP) {
				continue;
			}
			if(!found) {
				send(col1 + "Caratteristiche: \n\r");
				found = true;
			}
			std::string amount;
			bool is_numeric = false;
			switch(aff.location) {
			case APPLY_M_IMMUNE:
			case APPLY_IMMUNE:
			case APPLY_SUSC:
				amount = format_bit_names(static_cast<unsigned long>(aff.modifier),
										 immunity_names_for(ch));
				break;
			case APPLY_ATTACKS: {
				/* il modificatore e' in decimi di attacco */
				is_numeric = true;
				const long abs_mod = aff.modifier < 0 ? -aff.modifier : aff.modifier;
				amount = (aff.modifier < 0 ? "-" : "") + std::to_string(abs_mod / 10);
				if(abs_mod % 10 != 0) {
					amount += "." + std::to_string(abs_mod % 10);
				}
				break;
			}
			case APPLY_WEAPON_SPELL:
			case APPLY_EAT_SPELL:
				amount = format_type_name(aff.modifier - 1, spells_for(ch));
				break;
			case APPLY_SPELL:
				amount = format_bit_names(static_cast<unsigned long>(aff.modifier),
										  affected_bits_for(ch));
				break;
			case APPLY_AFF2:
				amount = format_bit_names(static_cast<unsigned long>(aff.modifier),
										  affected_bits2_for(ch));
				break;
			case APPLY_RACE_SLAYER:
				amount = RaceName[aff.modifier];
				break;
			case APPLY_ALIGN_SLAYER:
				amount = format_bit_names(static_cast<unsigned>(aff.modifier), gaszAlignSlayerBits);
				break;
			default:
				is_numeric = true;
				amount = num(aff.modifier);
				break;
			}
			const char* const sep = is_numeric ? (wants_italian_labels(ch) ? " di " : " by ") : ": ";
			send("    " + col1 + "Ti puo' dare : " + col2 +
				 format_type_name(aff.location, apply_types_for(ch)) + col1 + sep +
				 col2 + amount + "\n\r");
		}
	}
	else if(!IS_NPC(victim)) {
		struct time_info_data ma;
		age3(victim, &ma);
		send(col2 + num(ma.year) + col1 + " Anni,  " + col2 + num(ma.month) + col1 + " Mesi,  " +
			 col2 + num(ma.day) + col1 + " Giorni,  " + col2 + num(ma.hours) + col1 +
			 " Or" + (ma.hours == 1 ? "a" : "e") + " di vita.\n\r");

		send(col1 + "Altezza " + col2 + num(GET_HEIGHT(victim)) + col1 + " cm  Peso " +
			 col2 + num(static_cast<int>(GET_WEIGHT(victim) * 0.4536)) + col1 + " kg.\n\r");

		send(col1 + "Classe Armatura " + col2 + num(victim->points.armor) + col1 + ".\n\r");

		if(level > 30) {
			send(col1 + "Forza " + col2 + num(GET_STR(victim)) + col1 + "/" + col2 + num(GET_ADD(victim)) +
				 col1 + ", Intelligenza " + col2 + num(GET_INT(victim)) +
				 col1 + ", Saggezza " + col2 + num(GET_WIS(victim)) +
				 col1 + ", Destrezza " + col2 + num(GET_DEX(victim)) +
				 col1 + ", Costituzione " + col2 + num(GET_CON(victim)) +
				 col1 + ", Carisma " + col2 + num(GET_CHR(victim)) + col1 + ".\n\r");
		}
	}
	else {
		send_to_char("Non scopri nulla di nuovo.\n\r", ch);
	}

	if(GetMaxLevel(ch) < LOW_IMMORTAL && !in_room_with(MobIdent) && !in_room_with(quest_item_shop)) {
		if(!in_room_with(RentEditor)) {
			act("Vieni sopraffatt$b da un'ondata di stanchezza.", false, ch, nullptr, nullptr, TO_CHAR);
			act("$c0008$n$c0008 cade a terra priv$b di sensi.", false, ch, nullptr, nullptr, TO_ROOM);
		}
		WAIT_STATE(ch, PULSE_VIOLENCE * 2); // identify
	}
}





void spell_enchant_armor(byte level, struct char_data* ch,
						 struct char_data* victim, struct obj_data* obj) {
	int i;
	int count=0;

	assert(ch && obj);
	assert(MAX_OBJ_AFFECT >= 2);

	if(GET_ITEM_TYPE(obj) != ITEM_ARMOR) {
		send_to_char("Puoi incantare solo armature.\n\r", ch);
		return;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_MAGIC)) {
		send_to_char("L'oggetto e' gia' magico.\n\r", ch);
		return;
	}

	for(i=0; i < MAX_OBJ_AFFECT; i++) {
		if(obj->affected[i].location == APPLY_NONE) {
			count++;
		}
		if(obj->affected[i].location == APPLY_AC ||
				obj->affected[i].location == APPLY_SAVE_ALL ||
				obj->affected[i].location == APPLY_SAVING_PARA ||
				obj->affected[i].location == APPLY_SAVING_ROD ||
				obj->affected[i].location == APPLY_SAVING_PETRI ||
				obj->affected[i].location == APPLY_SAVING_BREATH ||
				obj->affected[i].location == APPLY_SAVING_SPELL ||
				obj->affected[i].location == APPLY_SAVE_ALL) {
			send_to_char("L'oggetto non puo' sostenere ulteriori miglioramenti.\n\r", ch);
			return;
		}
	}

	if(count < 2) {
		send_to_char("L'oggetto non puo' essere incantato.\n\r", ch);
		return;
	}
	/*  find the slots */
	i = getFreeAffSlot(obj);

	SET_BIT(obj->obj_flags.extra_flags, ITEM_MAGIC);

	obj->affected[i].location = APPLY_AC;
	obj->affected[i].modifier = -1;
	if(level >= APPRENDISTA) {
		obj->affected[i].modifier -= 1;
	}
	if(level >= INIZIATO) {
		obj->affected[i].modifier -= 1;
	}
	if(level >= BARONE) {
		obj->affected[i].modifier -= 1;
	}
	if(level > MAX_MORT) {
		obj->affected[i].modifier -= 1;
	}
	if(level >= IMMENSO) {
		obj->affected[i].modifier -= 1;
	}

	i = getFreeAffSlot(obj);

	obj->affected[i].location = APPLY_SAVE_ALL;
	obj->affected[i].modifier = 0;
	if(level >=INIZIATO) {
		obj->affected[i].modifier -= 1;
	}
	if(level >=BARONE) {
		obj->affected[i].modifier -= 1;
	}
	if(level > MAX_MORT) {
		obj->affected[i].modifier -= 1;
	}
	if(level >= IMMENSO) {
		obj->affected[i].modifier -= 1;
	}

	if(IS_GOOD(ch)) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_EVIL);
		act("$p $c0015brilla$c0007 di $c0012luce blu$c0007.",FALSE,ch,obj,0,TO_CHAR);
	}
	else if(IS_EVIL(ch)) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_GOOD);
		act("$p $c0015brilla$c0007 di $c0009luce rossa$c0007.",FALSE,ch,obj,0,TO_CHAR);
	}
	else {
		act("$p $c0015brilla$c0007 di $c0011luce gialla$c0007.",FALSE,ch,obj,0,TO_CHAR);
		SET_BIT(obj->obj_flags.extra_flags, ITEM_ANTI_GOOD|ITEM_ANTI_EVIL);
	}
}

void spell_quest(byte level, struct char_data* ch,
					 struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	if((!affected_by_spell(victim, STATUS_QUEST))) {

		act("$n viene colt$b dal senso del dovere.",TRUE,victim,0,0,TO_ROOM);
		act("$c0011Senti di avere un compito su questa terra.",TRUE,victim,0,0,TO_CHAR);

		af.type      = STATUS_QUEST;
        af.duration  = level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = 0;
		affect_to_char(victim, &af);
	}
}

/* ***************************************************************************
 *                     NPC spells..                                          *
 * ************************************************************************* */

void spell_fire_breath(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	int hpch;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	hpch = GET_MAX_HIT(ch);
	if(hpch<10) {
		hpch=10;
	}

	const int base_dam = hpch;
	const bool saved = saves_spell(victim, SAVING_BREATH);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_FIRE_BREATH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	if(MissileDamage(ch, victim, hit_dam, SPELL_FIRE_BREATH, 5) == VictimDead) {
		return; /* victim estratto (NPC liberato): niente secondo DamageStuff */
	}

    /* la possibilita' di danneggiare l'equipaggiamento e' raddoppiata per i soffi */
    DamageStuff(victim, SPELL_FIRE_BREATH, hit_dam, 5);
}


void spell_frost_breath(byte level, struct char_data* ch,
						struct char_data* victim, struct obj_data* obj) {
	int hpch;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	hpch = GET_MAX_HIT(ch);
	if(hpch<10) {
		hpch=10;
	}

	const int base_dam = hpch;
	const bool saved = saves_spell(victim, SAVING_BREATH);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_FROST_BREATH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	if(MissileDamage(ch, victim, hit_dam, SPELL_FROST_BREATH, 5) == VictimDead) {
		return; /* victim estratto (NPC liberato): niente secondo DamageStuff */
	}

    /* la possibilita' di danneggiare l'equipaggiamento e' raddoppiata per i soffi */
    DamageStuff(victim, SPELL_FROST_BREATH, hit_dam, 5);
}


void spell_acid_breath(byte level, struct char_data* ch,
					   struct char_data* victim, struct obj_data* obj) {
	int hpch;

	int apply_ac(struct char_data *ch, int eq_pos);

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	hpch = GET_MAX_HIT(ch);
	if(hpch<10) {
		hpch=10;
	}

	const int base_dam = hpch;
	const bool saved = saves_spell(victim, SAVING_BREATH);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_ACID_BREATH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	if(MissileDamage(ch, victim, hit_dam, SPELL_ACID_BREATH, 5) == VictimDead) {
		return; /* victim estratto (NPC liberato): niente secondo DamageStuff */
	}

    /* la possibilita' di danneggiare l'equipaggiamento e' raddoppiata per i soffi */
    DamageStuff(victim, SPELL_ACID_BREATH, hit_dam, 5);
}


void spell_gas_breath(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	int hpch;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	hpch = GET_MAX_HIT(ch);
	if(hpch<10) {
		hpch=10;
	}

	const int base_dam = hpch;
	const bool saved = saves_spell(victim, SAVING_BREATH);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_GAS_BREATH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	if(MissileDamage(ch, victim, hit_dam, SPELL_GAS_BREATH, 5) == VictimDead) {
		return; /* victim estratto (NPC liberato): niente secondo DamageStuff */
	}

    /* la possibilita' di danneggiare l'equipaggiamento e' raddoppiata per i soffi */
    DamageStuff(victim, SPELL_GAS_BREATH, hit_dam, 5);
}


void spell_lightning_breath(byte level, struct char_data* ch,
							struct char_data* victim, struct obj_data* obj) {
	int hpch;

	assert(victim && ch);
	if(level <0 || level >ABS_MAX_LVL) {
		return;
	}

	hpch = GET_MAX_HIT(ch);
	if(hpch<10) {
		hpch=10;
	}

	const int base_dam = hpch;
	const bool saved = saves_spell(victim, SAVING_BREATH);
	const int hit_dam =
		SpellDamageBeforeApply(ch, base_dam, SPELL_LIGHTNING_BREATH, saved, false);
	SpellpowerSuppressGuard no_double_sp;
	if(MissileDamage(ch, victim, hit_dam, SPELL_LIGHTNING_BREATH, 5) == VictimDead) {
		return; /* victim estratto (NPC liberato): niente secondo DamageStuff */
	}

    /* la possibilita' di danneggiare l'equipaggiamento e' raddoppiata per i soffi */
    DamageStuff(victim, SPELL_LIGHTNING_BREATH, hit_dam, 5);

}


void spell_wizard_eye(byte level, struct char_data* ch,
					  struct char_data* victim, struct obj_data* obj) {
	struct affected_type af;

	if(!affected_by_spell(victim, SPELL_WIZARDEYE)) {
		act("$n evoca un $c0011occhio magico$c0007 per esplorare i dintorni.",TRUE,victim,0,0,TO_ROOM);
		act("Evochi un $c0011occhio magico$c0007 per esplorare i dintorni.",TRUE,victim,0,0,TO_CHAR);

		af.type      = SPELL_WIZARDEYE;
		af.duration  = (level<LOW_IMMORTAL) ? 3 : level;
		af.modifier  = 0;
		af.location  = APPLY_NONE;
		af.bitvector = AFF_SCRYING;
		affect_to_char(victim, &af);
	}
	else {
		if(ch != victim) {
			act("$N ha gia' evocato un occhio magico.",FALSE,ch,0,victim,TO_CHAR);
		}
		else {
			act("Hai gia' un occhio magico.",FALSE,ch,0,victim,TO_CHAR);
		}
	}

}


void spell_disintegrate(byte level, struct char_data* ch,  struct char_data* victim, struct obj_data* obj) {
	disintegrate_core(level, ch, victim, obj, SPELL_DISINTEGRATE);
}

/* dam_type: SPELL_DISINTEGRATE per l'incantesimo, SKILL_DISINTEGRATE per lo psionico */
void disintegrate_core(byte level, struct char_data* ch,  struct char_data* victim, struct obj_data* obj, int dam_type) {
	int i,damage;
	struct obj_data* x;

	if(!ch) {
		mudlog(LOG_SYSERR, "!ch in spell_disintegrate");
		return;
	}

	if(!victim) {
		mudlog(LOG_SYSERR, "!victim in spell_disintegrate");
		return;
	}

	damage = dice(level,10);
	if(!saves_spell(victim, SAVING_SPELL)) {

		/* frag thier EQ */
		i=0;
		do {
			/* could make this check the carried EQ as well... */
			if(victim->equipment[i]) {
				obj=victim->equipment[i];
				if(!ItemSave(obj,FIRE_DAMAGE)) {
					act("$p di $N diviene $c0001incadescente$c0007 e sparisce "
						"in una $c0008nuvola$c0007 di $c0008fumo$c0007!", TRUE, ch, obj, victim, TO_CHAR);
					if(obj->equipped_by || obj->carried_by)
						act("$p di $N diviene $c0001incandescente$c0007 e "
							"sparisce in una $c0008nuvola$c0007 di $c0008fumo$c0007!", TRUE, ch, obj, victim,
							TO_ROOM);
					/* Traccia la distruzione come MakeScrap (snapshot SCRAP in
					 * character_inventory e audit character_item_loss), ma senza
					 * lasciare frammenti a terra: l'oggetto svanisce nella nuvola
					 * di fumo. Va fatto prima di unequip, finche' eq_pos e i
					 * collegamenti al proprietario sono validi. */
					if(IS_PC(victim)) {
						mudlog(LOG_PLAYERS,
							   "disintegrate: %s (vnum %d) of %s destroyed by %s",
							   obj->short_description ? obj->short_description : "?",
							   ObjVnum(obj), GET_NAME(victim), GET_NAME(ch));
#if USE_MYSQL
						if(toon_is_migrated_by_name(GET_NAME(victim))) {
							character_item_loss_log(victim, obj, kItemLossDisintegrate,
													std::string("disintegrate by ") + GET_NAME(ch));
							if(!mark_scrapped_item_mysql(GET_NAME(victim), obj)) {
								mudlog(LOG_SYSERR,
									   "disintegrate: mark_scrapped_item_mysql failed for %s",
									   GET_NAME(victim));
							}
						}
#endif
					}
					else {
						mudlog(LOG_CHECK,
							   "disintegrate: %s (vnum %d) of %s destroyed by %s",
							   obj->short_description ? obj->short_description : "?",
							   ObjVnum(obj), GET_NAME(victim), GET_NAME(ch));
					}
					if(obj->carried_by) {
						/* remove the obj */
						obj_from_char(obj);
					}
					else if(obj->equipped_by) {
						obj = unequip_char(obj->equipped_by, obj->eq_pos);
					}
					else if(obj->in_obj) {
						obj_from_obj(obj);
						obj_to_room(obj,ch->in_room);
					}
					else if(obj->contains) {
						while(obj->contains) {
							x = obj->contains;
							obj_from_obj(x);
							obj_to_room(x, ch->in_room);
						} /* end while */
					}  /* end contains */

					if(obj) {
						extract_obj(obj);
					}
				}
				else { /* saved */
					if(obj) {
						act("$c0010Gli atomi di $p $c0010rimangono saldamente uniti.",
							TRUE, ch, obj, victim, TO_VICT);
						act("$c0010Gli atomi di $p $c0010di $c0015$N$c0010 rimangono saldamente uniti.",
							FALSE, ch, obj, victim, TO_NOTVICT);
					}
				} /* end saved obj */
			}
			i++;
		}
		while(i<MAX_WEAR);
	}
	else {
		/* we saved ! 1/2 dam and no EQ frag */
		damage>>=1;
	}

	if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch)) {
		apply_alignment_delta(ch, -2);
	}

	MissileDamage(ch, victim, damage, dam_type, 5);

    if((HasClass(ch, CLASS_MAGIC_USER) || HasClass(ch, CLASS_SORCERER)) && IS_PC(ch))
    {
        if(IS_POLY(ch))
        {
            if(HasClass(ch, CLASS_MAGIC_USER))
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_MAGE_2] += 1;
            else if(HasClass(ch, CLASS_SORCERER))
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_SORCERER_2] += 1;
            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
        }
        else
        {
            if(HasClass(ch, CLASS_MAGIC_USER))
                ch->specials.achievements[CLASS_ACHIE][ACHIE_MAGE_2] += 1;
            else if(HasClass(ch, CLASS_SORCERER))
                ch->specials.achievements[CLASS_ACHIE][ACHIE_SORCERER_2] += 1;
            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                SET_BIT(ch->specials.act, PLR_ACHIE);
        }

        if(HasClass(ch, CLASS_MAGIC_USER))
            CheckAchie(ch, ACHIE_MAGE_2, CLASS_ACHIE);
        else if(HasClass(ch, CLASS_SORCERER))
            CheckAchie(ch, ACHIE_SORCERER_2, CLASS_ACHIE);
    }
}

} // namespace Alarmud
