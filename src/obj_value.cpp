/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "obj_value.hpp"
#include "edit_listino.hpp"
#include "spells.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "autoenums.hpp"
#include "constants.hpp"
#include "structs.hpp"
#include "utils.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "utility.hpp"
#include "object_instance.hpp"
#include "multiclass.hpp"
#include "config.hpp"
#include "flags.hpp"
#include "procarea.hpp"
#if USE_MYSQL
#include "Sql.hpp"
#include "odb/account-odb.hxx"
#include <odb/mysql/connection.hxx>
#include <mysql/mysql.h>
#endif

namespace Alarmud {

/* Seed del listino unico: unica sorgente dei default (e fallback se il DB
 * e' vuoto o manca una riga). Prezzi BASE, senza moltiplicatore artifact.
 * Campi pool (hit/mana/move/regen): qui c'e' il prezzo BASE, cioe' la tabella
 * del listino pubblico / 1.5 (HP 10 = 30 Mxp / 30 rune, Mana 10 = 15 Mxp,
 * Move 10 = 10 Mxp, regen 5 = 15 Mxp, Move regen 5 = 10 Mxp):
 *  - editpool sul PG: base x artifact_mult (1.5) su xp e rune, poi xp x classi;
 *  - oggetto (bonus esistente / recupero malus PAID_MALUS): base, x2 il malus,
 *    x1.5 se Artifact. */
const EditListinoDefault kEditListinoDefaults[] = {
	{"none", "Nessuno", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_NONE, 0UL, 0, "", 1, 0},
	{"sex", "Sesso", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SEX, 0UL, 0, "", 1, 0},
	{"level", "Livello", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_LEVEL, 0UL, 0, "", 1, 0},
	{"age", "Eta", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AGE, 0UL, 0, "", 1, 0},
	{"char_weight", "Peso", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_CHAR_WEIGHT, 0UL, 0, "", 1, 0},
	{"char_height", "Altezza", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_CHAR_HEIGHT, 0UL, 0, "", 1, 0},
	{"gold", "Oro", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_GOLD, 0UL, 0, "", 1, 0},
	{"exp", "Esperienza", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_EXP, 0UL, 0, "", 1, 0},
	/* sign -1: come AC, negativo = meglio (handler: negatives make saving better). */
	{"saving_para", "Saving para", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVING_PARA, 0UL, 0, "", 1, 0},
	{"saving_rod", "Saving rod", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVING_ROD, 0UL, 0, "", 1, 0},
	{"saving_petri", "Saving petri", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVING_PETRI, 0UL, 0, "", 1, 0},
	{"saving_breath", "Saving breath", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVING_BREATH, 0UL, 0, "", 1, 0},
	{"saving_spell", "Saving spell", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVING_SPELL, 0UL, 0, "", 1, 0},
	{"save_all", "Saving tutti", "unused", 0L, 0, 1, -1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SAVE_ALL, 0UL, 0, "", 1, 0},
	{"eat_spell", "Eat spell", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_EAT_SPELL, 0UL, 0, "", 1, 0},
	{"backstab", "Backstab", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_BACKSTAB, 0UL, 0, "", 1, 0},
	{"kick", "Kick", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_KICK, 0UL, 0, "", 1, 0},
	{"sneak", "Sneak", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SNEAK, 0UL, 0, "", 1, 0},
	{"hide", "Hide", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_HIDE, 0UL, 0, "", 1, 0},
	{"bash", "Bash", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_BASH, 0UL, 0, "", 1, 0},
	{"pick", "Pick", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_PICK, 0UL, 0, "", 1, 0},
	{"steal", "Steal", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_STEAL, 0UL, 0, "", 1, 0},
	{"track", "Track", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_TRACK, 0UL, 0, "", 1, 0},
	{"haste", "Haste", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_HASTE, 0UL, 0, "", 1, 0},
	{"slow", "Slow", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SLOW, 0UL, 0, "", 1, 0},
	{"attacks", "Attacks", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_ATTACKS, 0UL, 0, "", 1, 0},
	{"find_traps", "Find traps", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_FIND_TRAPS, 0UL, 0, "", 1, 0},
	{"ride", "Ride", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_RIDE, 0UL, 0, "", 1, 0},
	{"race_slayer", "Race slayer", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_RACE_SLAYER, 0UL, 0, "", 1, 0},
	{"align_slayer", "Align slayer", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_ALIGN_SLAYER, 0UL, 0, "", 1, 0},
	{"mod_thirst", "Sete", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_MOD_THIRST, 0UL, 0, "", 1, 0},
	{"mod_hunger", "Fame", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_MOD_HUNGER, 0UL, 0, "", 1, 0},
	{"mod_drunk", "Ubriachezza", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_MOD_DRUNK, 0UL, 0, "", 1, 0},
	{"t_str", "Temp STR", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_STR, 0UL, 0, "", 1, 0},
	{"t_int", "Temp INT", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_INT, 0UL, 0, "", 1, 0},
	{"t_dex", "Temp DEX", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_DEX, 0UL, 0, "", 1, 0},
	{"t_wis", "Temp WIS", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_WIS, 0UL, 0, "", 1, 0},
	{"t_con", "Temp CON", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_CON, 0UL, 0, "", 1, 0},
	{"t_chr", "Temp CHR", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_CHR, 0UL, 0, "", 1, 0},
	{"t_hps", "Temp HP", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_HPS, 0UL, 0, "", 1, 0},
	{"t_move", "Temp Move", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_MOVE, 0UL, 0, "", 1, 0},
	{"t_mana", "Temp Mana", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_T_MANA, 0UL, 0, "", 1, 0},
	{"skip", "Skip", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SKIP, 0UL, 0, "", 1, 0},
	{"str", "Forza", "stat", 15000000L, 15, 1, 1, 3, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_STR, 0UL, 0, "", 1, 1},
	{"dex", "Destrezza", "stat", 15000000L, 15, 1, 1, 3, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_DEX, 0UL, 0, "", 1, 1},
	{"intel", "Intelligenza", "stat", 15000000L, 15, 1, 1, 3, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_INT, 0UL, 0, "", 1, 1},
	{"wis", "Saggezza", "stat", 15000000L, 15, 1, 1, 3, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WIS, 0UL, 0, "", 1, 1},
	{"con", "Costituzione", "unused", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_CON, 0UL, 0, "", 1, 0},
	{"chr", "Carisma", "stat", 15000000L, 10, 1, 1, 3, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_CHR, 0UL, 0, "", 1, 1},
	{"mana", "Mana", "pool", 1500000L, 22, 15, 1, 0, 1, 0, 1, 150, "", 0, 0, 0, 0L, 0L, 0, APPLY_MANA, 0UL, 0, "", 10, 1},
	{"hit", "Hit", "pool", 3000000L, 3, 1, 1, 0, 1, 0, 1, 100, "", 0, 0, 0, 0L, 0L, 0, APPLY_HIT, 0UL, 0, "", 10, 1},
	{"move", "Move", "pool", 1000000L, 1, 1, 1, 0, 1, 0, 1, 100, "", 0, 0, 0, 0L, 0L, 0, APPLY_MOVE, 0UL, 0, "", 10, 1},
	{"mana_regen", "Mana regen", "pool", 3000000L, 44, 15, 1, 0, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, APPLY_MANA_REGEN, 0UL, 0, "", 5, 1},
	{"hit_regen", "Hit regen", "pool", 3000000L, 44, 15, 1, 0, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, APPLY_HIT_REGEN, 0UL, 0, "", 5, 1},
	{"move_regen", "Move regen", "pool", 2000000L, 4, 1, 1, 0, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, APPLY_MOVE_REGEN, 0UL, 0, "", 5, 1},
	{"spellfail", "Spellfail", "pool", 20000000L, 24, 1, -1, 0, 1, 0, 1, 100, "", 50, 1, 24, 20000000L, 100000L, 50, APPLY_SPELLFAIL, 0UL, 0, "", 1, 1},
	{"dispel_bonus", "Bonus dispel", "pool", 0L, 0, 1, 1, 0, 1, 0, 1, 0, "", 20, 1, 40, 50000000L, 500000L, 50, APPLY_NONE, 0UL, 0, "", 1, 1},
	{"ac", "Classe armatura", "combat", 10000000L, 15, 1, -1, 40, 10, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AC, 0UL, 0, "", 1, 1},
	{"hitroll", "Hitroll", "combat", 45000000L, 50, 1, 1, 2, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_HITROLL, 0UL, 0, "", 1, 1},
	{"damroll", "Damroll", "combat", 100000000L, 120, 1, 1, 2, 1, 1, 0, 30, "dam_sp", 0, 0, 0, 0L, 0L, 0, APPLY_DAMROLL, 0UL, 0, "", 1, 1},
	{"spellpower", "Spellpower", "combat", 100000000L, 120, 1, 1, 2, 1, 1, 0, 30, "dam_sp", 0, 0, 0, 0L, 0L, 0, APPLY_SPELLPOWER, 0UL, 0, "", 1, 1},
	{"hitndam", "Hit-n-Dam", "combat", 145000000L, 170, 1, 1, 2, 1, 1, 0, 30, "dam_sp", 0, 0, 0, 0L, 0L, 0, APPLY_HITNDAM, 0UL, 0, "", 1, 1},
	{"hitnsp", "Hit-n-SP", "combat", 145000000L, 170, 1, 1, 2, 1, 1, 0, 30, "dam_sp", 0, 0, 0, 0L, 0L, 0, APPLY_HITNSP, 0UL, 0, "", 1, 1},
	/* Bit EQ spenti: le resistenze si comprano numeriche sul PG (resist_*). */
	{"immune_acid", "Resi acido", "resist_bit", 75000000L, 90, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_ACID, 50, "resist_acid", 1, 0},
	{"immune_elec", "Resi elettricita", "resist_bit", 150000000L, 180, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_ELEC, 50, "resist_elec", 1, 0},
	{"immune_fire", "Resi fuoco", "resist_bit", 100000000L, 120, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_FIRE, 50, "resist_fire", 1, 0},
	{"immune_cold", "Resi freddo", "resist_bit", 75000000L, 90, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_COLD, 50, "resist_cold", 1, 0},
	{"immune_energy", "Resi forza", "resist_bit", 150000000L, 180, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_ENERGY, 50, "resist_energy", 1, 0},
	{"immune_drain", "Resi necrotico", "resist_bit", 30000000L, 35, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_DRAIN, 50, "resist_drain", 1, 0},
	{"immune_hold", "Resi hold", "resist_bit", 75000000L, 90, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_HOLD, 50, "resist_hold", 1, 0},
	{"immune_poison", "Resi veleno", "resist_bit", 30000000L, 35, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_POISON, 50, "resist_poison", 1, 0},
	{"immune_slash", "Resi slash", "resist_bit", 150000000L, 200, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_SLASH, 50, "resist_slash", 1, 0},
	{"immune_pierce", "Resi pierce", "resist_bit", 150000000L, 200, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PIERCE, 50, "resist_pierce", 1, 0},
	{"immune_blunt", "Resi blunt", "resist_bit", 300000000L, 400, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_BLUNT, 50, "resist_blunt", 1, 0},
	{"immune_radiant", "Resi radiant", "resist_bit", 150000000L, 180, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_RADIANT, 50, "resist_radiant", 1, 0},
	{"immune_psychic", "Resi psychic", "resist_bit", 150000000L, 180, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PSYCHIC, 50, "resist_psychic", 1, 0},
	{"immune_thunder", "Resi thunder", "resist_bit", 150000000L, 180, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_THUNDER, 50, "resist_thunder", 1, 0},
	{"immune_sleep", "Resi sleep", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_SLEEP, 50, "resist_sleep", 1, 0},
	{"immune_charm", "Resi charm", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_CHARM, 50, "resist_charm", 1, 0},
	{"immune_nonmag", "Resi nonmag", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_NONMAG, 50, "resist_nonmag", 1, 0},
	{"immune_plus1", "Resi plus1", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PLUS1, 50, "resist_plus1", 1, 0},
	{"immune_plus2", "Resi plus2", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PLUS2, 50, "resist_plus2", 1, 0},
	{"immune_plus3", "Resi plus3", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PLUS3, 50, "resist_plus3", 1, 0},
	{"immune_plus4", "Resi plus4", "resist_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_IMMUNE, IMM_PLUS4, 50, "resist_plus4", 1, 0},
	{"mimmune_drain", "Immunita necrotico", "immune_bit", 100000000L, 100, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_DRAIN, 100, "resist_drain", 1, 0},
	{"mimmune_charm", "Immunita charm", "immune_bit", 60000000L, 60, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_CHARM, 100, "resist_charm", 1, 0},
	{"mimmune_poison", "Immunita veleno", "immune_bit", 100000000L, 100, 1, 1, 1, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_POISON, 100, "resist_poison", 1, 0},
	{"mimmune_fire", "Immunita fire", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_FIRE, 100, "resist_fire", 1, 0},
	{"mimmune_cold", "Immunita cold", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_COLD, 100, "resist_cold", 1, 0},
	{"mimmune_elec", "Immunita elec", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_ELEC, 100, "resist_elec", 1, 0},
	{"mimmune_energy", "Immunita forza", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_ENERGY, 100, "resist_energy", 1, 0},
	{"mimmune_blunt", "Immunita blunt", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_BLUNT, 100, "resist_blunt", 1, 0},
	{"mimmune_pierce", "Immunita pierce", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PIERCE, 100, "resist_pierce", 1, 0},
	{"mimmune_slash", "Immunita slash", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_SLASH, 100, "resist_slash", 1, 0},
	{"mimmune_acid", "Immunita acid", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_ACID, 100, "resist_acid", 1, 0},
	{"mimmune_sleep", "Immunita sleep", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_SLEEP, 100, "resist_sleep", 1, 0},
	{"mimmune_hold", "Immunita hold", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_HOLD, 100, "resist_hold", 1, 0},
	{"mimmune_nonmag", "Immunita nonmag", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_NONMAG, 100, "resist_nonmag", 1, 0},
	{"mimmune_plus1", "Immunita plus1", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PLUS1, 100, "resist_plus1", 1, 0},
	{"mimmune_plus2", "Immunita plus2", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PLUS2, 100, "resist_plus2", 1, 0},
	{"mimmune_plus3", "Immunita plus3", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PLUS3, 100, "resist_plus3", 1, 0},
	{"mimmune_plus4", "Immunita plus4", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PLUS4, 100, "resist_plus4", 1, 0},
	{"mimmune_radiant", "Immunita radiant", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_RADIANT, 100, "resist_radiant", 1, 0},
	{"mimmune_psychic", "Immunita psychic", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_PSYCHIC, 100, "resist_psychic", 1, 0},
	{"mimmune_thunder", "Immunita thunder", "immune_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_M_IMMUNE, IMM_THUNDER, 100, "resist_thunder", 1, 0},
	{"susc_fire", "Suscettibilita fire", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_FIRE, -100, "resist_fire", 1, 0},
	{"susc_cold", "Suscettibilita cold", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_COLD, -100, "resist_cold", 1, 0},
	{"susc_elec", "Suscettibilita elec", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_ELEC, -100, "resist_elec", 1, 0},
	{"susc_energy", "Suscettibilita forza", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_ENERGY, -100, "resist_energy", 1, 0},
	{"susc_blunt", "Suscettibilita blunt", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_BLUNT, -100, "resist_blunt", 1, 0},
	{"susc_pierce", "Suscettibilita pierce", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PIERCE, -100, "resist_pierce", 1, 0},
	{"susc_slash", "Suscettibilita slash", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_SLASH, -100, "resist_slash", 1, 0},
	{"susc_acid", "Suscettibilita acid", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_ACID, -100, "resist_acid", 1, 0},
	{"susc_poison", "Suscettibilita poison", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_POISON, -100, "resist_poison", 1, 0},
	{"susc_drain", "Suscettibilita necrotico", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_DRAIN, -100, "resist_drain", 1, 0},
	{"susc_sleep", "Suscettibilita sleep", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_SLEEP, -100, "resist_sleep", 1, 0},
	{"susc_charm", "Suscettibilita charm", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_CHARM, -100, "resist_charm", 1, 0},
	{"susc_hold", "Suscettibilita hold", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_HOLD, -100, "resist_hold", 1, 0},
	{"susc_nonmag", "Suscettibilita nonmag", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_NONMAG, -100, "resist_nonmag", 1, 0},
	{"susc_plus1", "Suscettibilita plus1", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PLUS1, -100, "resist_plus1", 1, 0},
	{"susc_plus2", "Suscettibilita plus2", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PLUS2, -100, "resist_plus2", 1, 0},
	{"susc_plus3", "Suscettibilita plus3", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PLUS3, -100, "resist_plus3", 1, 0},
	{"susc_plus4", "Suscettibilita plus4", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PLUS4, -100, "resist_plus4", 1, 0},
	{"susc_radiant", "Suscettibilita radiant", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_RADIANT, -100, "resist_radiant", 1, 0},
	{"susc_psychic", "Suscettibilita psychic", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_PSYCHIC, -100, "resist_psychic", 1, 0},
	{"susc_thunder", "Suscettibilita thunder", "susc_bit", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SUSC, IMM_THUNDER, -100, "resist_thunder", 1, 0},
	{"aff_invisible", "Invisibilita", "affect", 30000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_INVISIBLE, 0, "", 1, 1},
	{"aff_telepathy", "Telepathy", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_TELEPATHY, 0, "", 1, 1},
	{"aff_waterbreath", "Waterbreath", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_WATERBREATH, 0, "", 1, 1},
	{"aff_true_sight", "True sight", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_TRUE_SIGHT, 0, "", 1, 1},
	{"aff_scrying", "Spy / Scrying", "affect", 150000000L, 180, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SCRYING, 0, "", 1, 1},
	{"aff_protect_from_evil", "Protection from evil", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_PROTECT_FROM_EVIL, 0, "", 1, 1},
	{"aff_sense_life", "Sense life", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SENSE_LIFE, 0, "", 1, 1},
	{"aff_flying", "Fly", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_FLYING, 0, "", 1, 1},
	{"aff_globe_darkness", "Darkness", "affect", 50000000L, 70, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_GLOBE_DARKNESS, 0, "", 1, 1},
	{"aff_blind", "Blind", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_BLIND, 0, "", 1, 0},
	{"aff_detect_evil", "Detect Evil", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_DETECT_EVIL, 0, "", 1, 0},
	{"aff_detect_invisible", "Detect Invisible", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_DETECT_INVISIBLE, 0, "", 1, 0},
	{"aff_detect_magic", "Detect Magic", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_DETECT_MAGIC, 0, "", 1, 0},
	{"aff_life_prot", "Life Prot", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_LIFE_PROT, 0, "", 1, 0},
	{"aff_sanctuary", "Sanctuary", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SANCTUARY, 0, "", 1, 0},
	{"aff_dragon_ride", "Dragon Ride", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_DRAGON_RIDE, 0, "", 1, 0},
	{"aff_growth", "Growth", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_GROWTH, 0, "", 1, 0},
	{"aff_curse", "Curse", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_CURSE, 0, "", 1, 0},
	{"aff_poison", "Poison", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_POISON, 0, "", 1, 0},
	{"aff_tree_travel", "Tree Travel", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_TREE_TRAVEL, 0, "", 1, 0},
	{"aff_paralysis", "Paralysis", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_PARALYSIS, 0, "", 1, 0},
	{"aff_infravision", "Infravision", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_INFRAVISION, 0, "", 1, 0},
	{"aff_sleep", "Sleep", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SLEEP, 0, "", 1, 0},
	{"aff_travelling", "Travelling", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_TRAVELLING, 0, "", 1, 0},
	{"aff_sneak", "Sneak", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SNEAK, 0, "", 1, 0},
	{"aff_hide", "Hide", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_HIDE, 0, "", 1, 0},
	{"aff_silence", "Silence", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_SILENCE, 0, "", 1, 0},
	{"aff_charm", "Charm", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_CHARM, 0, "", 1, 0},
	{"aff_follow", "Follow", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_FOLLOW, 0, "", 1, 0},
	{"aff_fireshield", "Fireshield", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_FIRESHIELD, 0, "", 1, 0},
	{"aff_group", "Group", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_GROUP, 0, "", 1, 0},
	{"aff_undef_aff_1", "Undef Aff 1", "affect", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_SPELL, AFF_UNDEF_AFF_1, 0, "", 1, 0},
	{"aff2_danger_sense", "Psionic danger sense", "aff2", 150000000L, 180, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_DANGER_SENSE, 0, "", 1, 1},
	{"aff2_animal_invis", "Animal Invis", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_ANIMAL_INVIS, 0, "", 1, 0},
	{"aff2_heat_stuff", "Heat Stuff", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_HEAT_STUFF, 0, "", 1, 0},
	{"aff2_log_me", "Log Me", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_LOG_ME, 0, "", 1, 0},
	{"aff2_berserk", "Berserk", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_BERSERK, 0, "", 1, 0},
	{"aff2_parry", "Parry", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_PARRY, 0, "", 1, 0},
	{"aff2_con_order", "Con Order", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_CON_ORDER, 0, "", 1, 0},
	{"aff2_afk", "Afk", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_AFK, 0, "", 1, 0},
	{"aff2_pkiller", "Pkiller", "aff2", 0L, 0, 1, 1, 0, 1, 0, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_AFF2, AFF2_PKILLER, 0, "", 1, 0},
	/* Acquistabili sul PG (enabled+on_pc). Bit EQ sopra restano spenti. */
	{"resist_acid", "Resistenza acido (num)", "resist_num", 1500000L, 9, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_elec", "Resistenza elettricita (num)", "resist_num", 3000000L, 18, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_fire", "Resistenza fuoco (num)", "resist_num", 2000000L, 12, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_cold", "Resistenza freddo (num)", "resist_num", 1500000L, 9, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_energy", "Resistenza forza (num)", "resist_num", 3000000L, 18, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_radiant", "Resistenza radiant (num)", "resist_num", 3000000L, 18, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_psychic", "Resistenza psychic (num)", "resist_num", 3000000L, 18, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_thunder", "Resistenza thunder (num)", "resist_num", 3000000L, 18, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	/*
	 * drain/poison/charm - prezzi Nebbie (bit sito = da 0):
	 *  drain/poison: immu 100M/100r; resi 30M/35r → over = resto 70M/65r
	 *    listino step1 600k 7/10; over step10 (5 slot) xp=14M rune=13
	 *  charm: solo immu 60M/60r (niente resi a listino) → 600k/0.6r su 1..100
	 *    listino 600k 3/5; over step5 (10 slot) xp=3M rune=3
	 */
	{"resist_drain", "Resistenza necrotico (num)", "resist_num", 600000L, 7, 10, 1, 100, 1, 0, 1, 50, "", 50, 10, 13, 14000000L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_hold", "Resistenza hold (num)", "resist_num", 1500000L, 9, 5, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_poison", "Resistenza veleno (num)", "resist_num", 600000L, 7, 10, 1, 100, 1, 0, 1, 50, "", 50, 10, 13, 14000000L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_slash", "Resistenza slash (num)", "resist_num", 3000000L, 4, 1, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_pierce", "Resistenza pierce (num)", "resist_num", 3000000L, 4, 1, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_blunt", "Resistenza blunt (num)", "resist_num", 6000000L, 8, 1, 1, 100, 1, 0, 1, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_charm", "Resistenza charm (num)", "resist_num", 600000L, 3, 5, 1, 100, 1, 0, 1, 50, "", 50, 5, 3, 3000000L, 0L, 0, 0, 0UL, 0, "", 1, 1},
	{"resist_sleep", "Resistenza sleep (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"resist_nonmag", "Resistenza nonmag (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"resist_plus1", "Resistenza plus1 (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"resist_plus2", "Resistenza plus2 (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"resist_plus3", "Resistenza plus3 (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"resist_plus4", "Resistenza plus4 (num)", "resist_num", 0L, 0, 1, 1, 100, 1, 0, 0, 50, "", 0, 0, 0, 0L, 0L, 0, 0, 0UL, 0, "", 1, 0},
	{"artifact", "Artifact", "extra", 100000000L, 100, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, 0, ITEM_IMMUNE, 0, "", 1, 1},
	{"wspell_cause_light", "Cause light", "weapon_spell", 40000000L, 80, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_CAUSE_LIGHT, 0, "", 1, 1},
	{"wspell_cause_serious", "Cause serious", "weapon_spell", 100000000L, 200, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_CAUSE_SERIOUS, 0, "", 1, 1},
	{"wspell_cause_critical", "Cause critical", "weapon_spell", 150000000L, 300, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_CAUSE_CRITICAL, 0, "", 1, 1},
	{"wspell_chill_touch", "Chill touch", "weapon_spell", 100000000L, 200, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_CHILL_TOUCH, 0, "", 1, 1},
	{"wspell_faerie_fire", "Faerie fire", "weapon_spell", 20000000L, 40, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_FAERIE_FIRE, 0, "", 1, 1},
	{"wspell_curse", "Curse", "weapon_spell", 20000000L, 40, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_CURSE, 0, "", 1, 1},
	{"wspell_blindness", "Blindness", "weapon_spell", 150000000L, 300, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_BLINDNESS, 0, "", 1, 1},
	{"wspell_sunray", "Sunray", "weapon_spell", 100000000L, 200, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_SUNRAY, 0, "", 1, 1},
	{"wspell_warp_weapon", "Warp weapon", "weapon_spell", 20000000L, 40, 1, 1, 1, 1, 1, 0, 0, "", 0, 0, 0, 0L, 0L, 0, APPLY_WEAPON_SPELL, SPELL_WARP_WEAPON, 0, "", 1, 1}

};
const std::size_t kEditListinoDefaultsCount =
	sizeof(kEditListinoDefaults) / sizeof(kEditListinoDefaults[0]);

const EditListinoRuleDefault kEditListinoRulesDefaults[] = {
	{"artifact_mult", 3, 2},
	{"class_mult_1", 1, 1},
	{"class_mult_2", 3, 2},
	{"class_mult_3", 2, 1},
	{"malus_mult", 2, 1},
	{"xp_split_by_classes", 1, 1},
	{"rune_rounding", 1, 1},
	{"over_progression", 1, 1},
	{"artifact_cost_xp", 100000000, 1},
	{"broker_fee_percent", 25, 1}
};
const std::size_t kEditListinoRulesDefaultsCount =
	sizeof(kEditListinoRulesDefaults) / sizeof(kEditListinoRulesDefaults[0]);

const EditListinoCapGroupDefault kEditListinoCapGroupDefaults[] = {
	{"dam_sp", "Damroll + Spellpower"}
};
const std::size_t kEditListinoCapGroupDefaultsCount =
	sizeof(kEditListinoCapGroupDefaults) / sizeof(kEditListinoCapGroupDefaults[0]);

namespace {

[[nodiscard]] constexpr long SignedAffectCost(int modifier, long positiveUnit,
											  long negativeUnit) noexcept {
	if(modifier < 0) {
		return static_cast<long>(modifier) * negativeUnit;
	}
	return static_cast<long>(modifier) * positiveUnit;
}

[[nodiscard]] long ClampNonNegative(long v) noexcept {
	return std::max(0L, v);
}

[[nodiscard]] std::map<int, long> SumAffectsByLocation(const struct obj_data* obj);

[[nodiscard]] bool is_bitfield_apply(int loc) noexcept {
	return loc == APPLY_AFF2 || loc == APPLY_IMMUNE || loc == APPLY_M_IMMUNE ||
		   loc == APPLY_SPELL;
}

[[nodiscard]] unsigned or_affect_bits(const struct obj_data* obj, int loc) {
	unsigned bits = 0;
	if(!obj) {
		return 0;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == loc) {
			bits |= static_cast<unsigned>(obj->affected[i].modifier);
		}
	}
	return bits;
}

[[nodiscard]] bool listino_row_usable_on_obj(const EditListinoEntry& e,
											bool allow_on_pc) noexcept {
	if(!e.mud_supported || !e.enabled) {
		return false;
	}
	return e.on_obj || (allow_on_pc && e.on_pc);
}

/* Unita' listino per un solo APPLY: legge edit_listino (cache, fallback default).
 * allow_on_pc: voci pool (on_pc) solo con ITEM2_PAID_MALUS sul pezzo. */
[[nodiscard]] long AffectSlotValue(int location, int mod, bool allow_on_pc = false) {
	if(location == APPLY_NONE || location == APPLY_SKIP) {
		return 0;
	}

	if(location == APPLY_WEAPON_SPELL) {
		const EditListinoEntry* e =
			edit_listino_find_apply(location, static_cast<unsigned long>(mod));
		if(e == nullptr || !listino_row_usable_on_obj(*e, allow_on_pc)) {
			return 0;
		}
		return edit_listino_raw_unit_value(*e);
	}

	if(is_bitfield_apply(location)) {
		long valore = 0;
		for(const EditListinoEntry* e : edit_listino_rows_for_apply(location)) {
			if(e->apply_bit != 0 &&
			   IS_SET(static_cast<unsigned>(mod), e->apply_bit)) {
				valore += edit_listino_raw_unit_value(*e);
			}
		}
		(void)allow_on_pc;
		return valore;
	}

	const EditListinoEntry* e = edit_listino_find_apply(location, 0UL);
	if(e == nullptr || e->xp == 0 || !listino_row_usable_on_obj(*e, allow_on_pc)) {
		return 0;
	}
	const long unit = edit_listino_raw_unit_value(*e);
	const int step = edit_listino_entry_step(*e);
	if(e->sign < 0) {
		/* AC / spellfail: piu' negativo = piu' valore. Prezzo a slot: / step. */
		return (-static_cast<long>(mod) * unit) / static_cast<long>(step);
	}
	const auto& rules = edit_listino_rules_cache();
	const int den = rules.malus_mult_den > 0 ? rules.malus_mult_den : 1;
	const long malus = (unit * static_cast<long>(rules.malus_mult_num)) / den;
	/* Il seed delle voci pool (on_pc) e' il prezzo base (= tabella / 1.5): su un
	 * OGGETTO (bonus esistente o recupero malus con PAID_MALUS) vale cosi' com'e',
	 * poi x2 malus ed eventuale Artifact. Il x1.5 dell'editpool sta solo in
	 * edit_listino_normal_cost (personaggio). */
	return SignedAffectCost(mod, unit, malus) / static_cast<long>(step);
}

/*
 * Listino staff vs baseline (create/proto): conta solo bonus aggiunti.
 * Togliere affect gia' in baseline non abbassa il valore.
 * Senza ITEM2_PAID_MALUS i malus proto (mod < 0) non generano delta quando
 * spariscono; con il flag il recupero malus conta nel costo listino
 * (non nel credit edit_pool).
 */
[[nodiscard]] long IncrementalStaffAffectValore(const struct obj_data* edited,
												  const struct obj_data* baseline) {
	if(!edited || !baseline) {
		return 0;
	}
	const bool paid_malus = IS_OBJ_STAT2(edited, ITEM2_PAID_MALUS);
	const auto a = SumAffectsByLocation(edited);
	const auto b = SumAffectsByLocation(baseline);
	long valore = 0;

	auto ia = a.begin();
	auto ib = b.begin();
	while(ia != a.end() || ib != b.end()) {
		int loc = 0;
		if(ib == b.end() || (ia != a.end() && ia->first < ib->first)) {
			loc = ia->first;
			++ia;
		}
		else if(ia == a.end() || (ib != b.end() && ib->first < ia->first)) {
			loc = ib->first;
			++ib;
		}
		else {
			loc = ia->first;
			++ia;
			++ib;
		}

		if(is_bitfield_apply(loc)) {
			const unsigned added =
				or_affect_bits(edited, loc) & ~or_affect_bits(baseline, loc);
			if(added != 0) {
				valore += AffectSlotValue(loc, static_cast<int>(added), paid_malus);
			}
			continue;
		}

		const long cur = a.count(loc) ? a.at(loc) : 0;
		const long base = b.count(loc) ? b.at(loc) : 0;
		/* AC / spellfail / saving: piu' basso = meglio. */
		if(loc == APPLY_AC || loc == APPLY_SPELLFAIL || loc == APPLY_SAVE_ALL ||
		   loc == APPLY_SAVING_PARA || loc == APPLY_SAVING_ROD ||
		   loc == APPLY_SAVING_PETRI || loc == APPLY_SAVING_BREATH ||
		   loc == APPLY_SAVING_SPELL) {
			if(cur < base) {
				valore +=
					AffectSlotValue(loc, static_cast<int>(cur - base), paid_malus);
			}
			continue;
		}
		const long base_eff = paid_malus ? base : std::max(0L, base);
		const long delta = cur - base_eff;
		if(delta > 0) {
			valore += AffectSlotValue(loc, static_cast<int>(delta), paid_malus);
		}
	}
	return valore;
}

[[nodiscard]] ExpValue DiffFromRaw(const ExpValue& edited, const ExpValue& original) noexcept {
	ExpValue diff;
	/* Edit: aumento di valore rispetto al prototipo. */
	diff.valore = ClampNonNegative((edited.valore - original.valore) * kObjValueStorageScale);
	/*
	 * Derent: si "spende" per abbassare cost_per_day rispetto al prototipo
	 * (formula ProvaLocale su value_exp_total - value_exp).
	 */
	diff.derent = ClampNonNegative((original.derent - edited.derent) * kObjValueStorageScale);
	diff.rune = static_cast<int>(ClampNonNegative(static_cast<long>(original.rune - edited.rune)));
	return diff;
}

[[nodiscard]] bool DiffHasValue(const ExpValue& d) noexcept {
	return d.valore != 0 || d.derent != 0 || d.rune != 0;
}

[[nodiscard]] std::map<int, long> SumAffectsByLocation(const struct obj_data* obj) {
	std::map<int, long> out;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const int loc = obj->affected[i].location;
		const int mod = obj->affected[i].modifier;
		if(loc == APPLY_NONE || loc == APPLY_SKIP || mod == 0) {
			continue;
		}
		out[loc] += mod;
	}
	return out;
}

[[nodiscard]] std::string TypeName(int type, const char* names[]) {
	char buf[MAX_STRING_LENGTH];
	sprinttype(type, names, buf);
	return buf;
}

[[nodiscard]] std::string BitNames(unsigned long bits, const char* names[]) {
	char buf[MAX_STRING_LENGTH];
	sprintbit(bits, names, buf);
	return buf;
}

void AppendLine(std::ostringstream& out, const std::string& line) {
	out << "  " << line << "\n\r";
}

} // namespace (fine anonimo: helper pubblici dichiarati in obj_value.hpp)

/* Tabelle nomi uniche per apply/value a bitmask (oedit, ostat, vs-proto). */
static const char* kAlignSlayerBits[] = {"Good", "Neutral", "Evil", "\n"};
static const char* kTrapTriggerBits[] = {
	"On movement", "On get or put", "Hits whole room", "North", "East",
	"South", "West", "Up", "Down", "\n"
};
static const char* kContainerLockBits[] = {"Closeable", "Pickproof", "Closed", "Locked", "\n"};
static const char* kLiquidFlagBits[] = {"Poisoned", "Endless", "\n"};

const char** ApplyModifierBitNames(int location) {
	return ApplyModifierBitNames(location, false);
}

const char** ApplyModifierBitNames(int location, bool italian) {
	switch(location) {
	case APPLY_IMMUNE:
	case APPLY_SUSC:
	case APPLY_M_IMMUNE:
		return italian ? immunity_names_ita : immunity_names;
	case APPLY_SPELL:
		return italian ? affected_bits_ita : affected_bits;
	case APPLY_AFF2:
		return italian ? affected_bits2_ita : affected_bits2;
	case APPLY_ALIGN_SLAYER:
		return kAlignSlayerBits;
	default:
		return nullptr;
	}
}

const char** ObjValueBitNames(int type_flag, int idx) {
	if(type_flag == ITEM_TRAP && idx == 0) {
		return kTrapTriggerBits;
	}
	if(type_flag == ITEM_CONTAINER && idx == 1) {
		return kContainerLockBits;
	}
	if(type_flag == ITEM_DRINKCON && idx == 3) {
		return kLiquidFlagBits;
	}
	return nullptr;
}

const char* ObjValueBitLabel(int type_flag, int idx) {
	if(type_flag == ITEM_TRAP && idx == 0) {
		return "trigger flags";
	}
	if(type_flag == ITEM_CONTAINER && idx == 1) {
		return "lock flags";
	}
	if(type_flag == ITEM_DRINKCON && idx == 3) {
		return "liquid flags";
	}
	return "";
}

std::string FormatBitNamesFromMod(long mod, const char** names) {
	if(names == nullptr) {
		return "NOBITS";
	}
	return format_bit_names(AffectModAsBits(mod), names);
}

std::string FormatApplyModifierText(int location, long mod) {
	return FormatApplyModifierText(location, mod, false);
}

std::string FormatApplyModifierText(int location, long mod, bool italian) {
	const char** names = ApplyModifierBitNames(location, italian);
	if(names != nullptr) {
		return FormatBitNamesFromMod(mod, names);
	}
	return std::to_string(mod);
}

namespace {

/** +/− sui singoli bit vs prototipo, etichetta [delta] (nessuno split trasferimento). */
void AppendAffectBitDeltaLines(std::ostringstream& out, int loc, unsigned long now,
							   unsigned long before) {
	const char** names = ApplyModifierBitNames(loc);
	if(names == nullptr) {
		return;
	}
	const unsigned long added = now & ~before;
	const unsigned long removed = before & ~now;
	const std::string type = TypeName(loc, apply_types);
	if(added != 0) {
		AppendLine(out, "+ " + type + " " + format_bit_names(added, names) + " [delta]");
	}
	if(removed != 0) {
		AppendLine(out, "- " + type + " " + format_bit_names(removed, names) + " [delta]");
	}
}

void AppendFlagDelta(std::ostringstream& out, unsigned long edited, unsigned long original,
					 const char* names[], const char* label) {
	const unsigned long added = edited & ~original;
	const unsigned long removed = original & ~edited;
	if(added != 0) {
		AppendLine(out, std::string("+ ") + label + ": " + BitNames(added, names));
	}
	if(removed != 0) {
		AppendLine(out, std::string("- ") + label + ": " + BitNames(removed, names));
	}
}

/** Emette linee +/− affect vs proto, distinguendo quota wiz [delta] e [trasferimento]. */
void AppendAffectDeltaLines(std::ostringstream& out, int loc, long total_delta,
							unsigned long long instance_id) {
	long broker = 0;
#if USE_MYSQL
	if(instance_id != 0) {
		broker = object_instance_sum_broker_delta(instance_id, loc);
	}
#else
	(void)instance_id;
#endif
	auto emit = [&](long amount, const char* tag) {
		if(amount == 0) {
			return;
		}
		if(amount > 0) {
			AppendLine(out, "+ " + TypeName(loc, apply_types) + " by " +
								std::to_string(amount) + " [" + tag + "]");
		} else {
			/* Armor e malus: mostra il segno nel by (es. by -10 [trasferimento]). */
			AppendLine(out, "+ " + TypeName(loc, apply_types) + " by " +
								std::to_string(amount) + " [" + tag + "]");
		}
	};
	/*
	 * Netto vs proto zero ma c'e' quota trasferimento: etichetta comunque lo
	 * spostamento (es. armor tornata al valore proto dopo un transfer).
	 * Non inventare un [delta] compensativo.
	 */
	if(total_delta == 0) {
		if(broker != 0) {
			emit(broker, "trasferimento");
		}
		return;
	}
	/* Clamp broker dentro total_delta (stesso segno / non oltre). */
	if(loc == APPLY_AC) {
		/* total e broker tipicamente negativi se miglioramento. */
		if(total_delta >= 0) {
			broker = 0;
		} else {
			if(broker > 0) {
				broker = 0;
			}
			if(broker < total_delta) {
				broker = total_delta;
			}
		}
	} else {
		if(total_delta <= 0) {
			broker = 0;
		} else {
			if(broker < 0) {
				broker = 0;
			}
			if(broker > total_delta) {
				broker = total_delta;
			}
		}
	}
	const long wiz = total_delta - broker;
	/* Per rimozioni nette vs proto (total_delta<0 e non AC improve): riga unica. */
	if(loc != APPLY_AC && total_delta < 0 && broker == 0) {
		AppendLine(out, "- " + TypeName(loc, apply_types) + " by " +
							std::to_string(-total_delta) + " [delta]");
		return;
	}
	emit(wiz, "delta");
	emit(broker, "trasferimento");
}

[[nodiscard]] bool IsCombatChannelApply(int loc) noexcept {
	return loc == APPLY_HITROLL || loc == APPLY_DAMROLL || loc == APPLY_SPELLPOWER ||
		   loc == APPLY_HITNDAM || loc == APPLY_HITNSP;
}

[[nodiscard]] long CombatMapGet(const std::map<int, long>& m, int loc) {
	const auto it = m.find(loc);
	return it == m.end() ? 0 : it->second;
}

[[nodiscard]] long CombatEffHr(const std::map<int, long>& m) {
	return CombatMapGet(m, APPLY_HITROLL) + CombatMapGet(m, APPLY_HITNDAM) +
		   CombatMapGet(m, APPLY_HITNSP);
}

[[nodiscard]] long CombatEffDam(const std::map<int, long>& m) {
	return CombatMapGet(m, APPLY_DAMROLL) + CombatMapGet(m, APPLY_HITNDAM);
}

[[nodiscard]] long CombatEffSp(const std::map<int, long>& m) {
	return CombatMapGet(m, APPLY_SPELLPOWER) + CombatMapGet(m, APPLY_HITNSP);
}

[[nodiscard]] CombatChannelDeltas ComputeCombatChannelDeltas(
	const std::map<int, long>& edited, const std::map<int, long>& baseline,
	bool credit_losses) {
	CombatChannelDeltas out;
	long d_hr = CombatEffHr(edited) - CombatEffHr(baseline);
	long d_dam = CombatEffDam(edited) - CombatEffDam(baseline);
	long d_sp = CombatEffSp(edited) - CombatEffSp(baseline);
	const long hd_raw =
		std::max(0L, CombatMapGet(edited, APPLY_HITNDAM) -
						 CombatMapGet(baseline, APPLY_HITNDAM));
	const long hs_raw =
		std::max(0L, CombatMapGet(edited, APPLY_HITNSP) -
						 CombatMapGet(baseline, APPLY_HITNSP));

	const long hd = std::min({std::max(0L, d_hr), std::max(0L, d_dam), hd_raw});
	out.hitndam = hd;
	d_hr -= hd;
	d_dam -= hd;

	const long hs = std::min({std::max(0L, d_hr), std::max(0L, d_sp), hs_raw});
	out.hitnsp = hs;
	d_hr -= hs;
	d_sp -= hs;

	/* Residui di canale: non limitare alle location grezze (merge HR→HITNDAM). */
	out.hitroll = std::max(0L, d_hr);
	out.damroll = std::max(0L, d_dam);
	out.spellpower = std::max(0L, d_sp);
	d_hr -= out.hitroll;
	d_dam -= out.damroll;
	d_sp -= out.spellpower;

	if(credit_losses) {
		if(d_hr < 0) {
			out.hitroll += d_hr;
		}
		if(d_dam < 0) {
			out.damroll += d_dam;
		}
		if(d_sp < 0) {
			out.spellpower += d_sp;
		}
	}
	return out;
}

[[nodiscard]] std::string DescribeStructuralDiff(const struct obj_data* edited,
												 const struct obj_data* original) {
	std::ostringstream out;
	const unsigned long long iid =
		edited ? edited->db_instance_id : 0ull;

	const auto a = SumAffectsByLocation(edited);
	const auto b = SumAffectsByLocation(original);
	auto ia = a.begin();
	auto ib = b.begin();
	while(ia != a.end() || ib != b.end()) {
		if(ib == b.end() || (ia != a.end() && ia->first < ib->first)) {
			if(ApplyModifierBitNames(ia->first) != nullptr) {
				/* Solo sull'edit: tutti i bit sono aggiunte vs proto. */
				AppendAffectBitDeltaLines(out, ia->first, AffectModAsBits(ia->second), 0UL);
			}
			else if(!IsCombatChannelApply(ia->first)) {
				AppendAffectDeltaLines(out, ia->first, ia->second, iid);
			}
			++ia;
		}
		else if(ia == a.end() || (ib != b.end() && ib->first < ia->first)) {
			if(ApplyModifierBitNames(ib->first) != nullptr) {
				/* Presente solo sul proto: tutti i bit sono rimossi. */
				AppendAffectBitDeltaLines(out, ib->first, 0UL, AffectModAsBits(ib->second));
			}
			else if(!IsCombatChannelApply(ib->first)) {
				/* Presente solo sul proto: rimosso dall'edit (sempre delta wiz). */
				AppendLine(out, "- " + TypeName(ib->first, apply_types) + " by " +
									std::to_string(ib->second) + " [delta]");
			}
			++ib;
		}
		else {
			if(ApplyModifierBitNames(ia->first) != nullptr) {
				AppendAffectBitDeltaLines(out, ia->first, AffectModAsBits(ia->second),
										  AffectModAsBits(ib->second));
			}
			else if(!IsCombatChannelApply(ia->first)) {
				const long delta = ia->second - ib->second;
				AppendAffectDeltaLines(out, ia->first, delta, iid);
			}
			++ia;
			++ib;
		}
	}

	/*
	 * Combat: canali effettivi (HITNDAM in HR+DAM, HITNSP in HR+SP).
	 * Stesso helper del listino: residui di canale anche senza location grezza
	 * (merge HR→HITNDAM = solo +DAM).
	 */
	{
		const CombatChannelDeltas c = ComputeCombatChannelDeltas(a, b, true);
		const auto emit = [&](int loc, long delta) {
			if(delta > 0) {
				AppendAffectDeltaLines(out, loc, delta, iid);
			}
			else if(delta < 0) {
				AppendLine(out, "- " + TypeName(loc, apply_types) + " by " +
									std::to_string(-delta) + " [delta]");
			}
		};
		emit(APPLY_HITNDAM, c.hitndam);
		emit(APPLY_HITNSP, c.hitnsp);
		emit(APPLY_HITROLL, c.hitroll);
		emit(APPLY_DAMROLL, c.damroll);
		emit(APPLY_SPELLPOWER, c.spellpower);
	}

	AppendFlagDelta(out, edited->obj_flags.extra_flags, original->obj_flags.extra_flags,
					extra_bits, "extra");
	AppendFlagDelta(out, edited->obj_flags.extra_flags2, original->obj_flags.extra_flags2,
					extra_bits2, "extra2");
	AppendFlagDelta(out, edited->obj_flags.wear_flags, original->obj_flags.wear_flags,
					wear_bits, "wear");
	AppendFlagDelta(out, edited->obj_flags.bitvector, original->obj_flags.bitvector,
					affected_bits, "affect bits");

	if(edited->obj_flags.cost_per_day != original->obj_flags.cost_per_day) {
		AppendLine(out, "cost_per_day: " + std::to_string(original->obj_flags.cost_per_day) +
							" -> " + std::to_string(edited->obj_flags.cost_per_day));
	}
	if(edited->obj_flags.cost != original->obj_flags.cost) {
		AppendLine(out, "cost: " + std::to_string(original->obj_flags.cost) + " -> " +
							std::to_string(edited->obj_flags.cost));
	}
	if(edited->obj_flags.weight != original->obj_flags.weight) {
		AppendLine(out, "weight: " + std::to_string(original->obj_flags.weight) + " -> " +
							std::to_string(edited->obj_flags.weight));
	}
	for(int v = 0; v < 4; ++v) {
		if(edited->obj_flags.value[v] == original->obj_flags.value[v]) {
			continue;
		}
		const char** names =
			ObjValueBitNames(edited->obj_flags.type_flag, v);
		if(names == nullptr &&
		   original->obj_flags.type_flag != edited->obj_flags.type_flag) {
			names = ObjValueBitNames(original->obj_flags.type_flag, v);
		}
		if(names != nullptr) {
			const unsigned long now = AffectModAsBits(edited->obj_flags.value[v]);
			const unsigned long before = AffectModAsBits(original->obj_flags.value[v]);
			const unsigned long added = now & ~before;
			const unsigned long removed = before & ~now;
			const char* label = ObjValueBitLabel(edited->obj_flags.type_flag, v);
			if(label[0] == '\0') {
				label = ObjValueBitLabel(original->obj_flags.type_flag, v);
			}
			const std::string prefix = std::string("value[") + std::to_string(v) + "] " +
									   label;
			if(added != 0) {
				AppendLine(out, "+ " + prefix + ": " + format_bit_names(added, names));
			}
			if(removed != 0) {
				AppendLine(out, "- " + prefix + ": " + format_bit_names(removed, names));
			}
		}
		else {
			AppendLine(out, "value[" + std::to_string(v) + "]: " +
								std::to_string(original->obj_flags.value[v]) + " -> " +
								std::to_string(edited->obj_flags.value[v]));
		}
	}
	if(edited->obj_flags.type_flag != original->obj_flags.type_flag) {
		AppendLine(out, "type: " + TypeName(original->obj_flags.type_flag, item_types) +
							" -> " + TypeName(edited->obj_flags.type_flag, item_types));
	}

	return out.str();
}

[[nodiscard]] const char** ListinoPieceApplyNames(bool italian) noexcept {
	return italian ? apply_types_ita : apply_types;
}

/** Emette righe pezzo in stile edits list (senza prefisso "+ by"). */
void AppendListinoPieceNumeric(std::vector<std::string>& lines, int loc, long amount,
							   const char* tag, bool italian) {
	if(amount == 0 || !tag) {
		return;
	}
	std::ostringstream row;
	row << TypeName(loc, ListinoPieceApplyNames(italian)) << ' ';
	if(amount > 0) {
		row << '+' << amount;
	}
	else {
		row << amount;
	}
	row << " [" << tag << "]";
	lines.push_back(row.str());
}

void AppendListinoPieceBit(std::vector<std::string>& lines, int loc, unsigned long bits,
						   const char* tag, bool italian) {
	if(bits == 0 || !tag) {
		return;
	}
	const char** names = ApplyModifierBitNames(loc, italian);
	if(names == nullptr) {
		return;
	}
	std::ostringstream row;
	row << TypeName(loc, ListinoPieceApplyNames(italian)) << ' '
		<< format_bit_names(bits, names) << " [" << tag << "]";
	lines.push_back(row.str());
}

/**
 * Bit vs baseline: spezza in [delta] wiz e [trasferimento] se broker_delta
 * contiene bit presenti nell'aggiunta (stesso canale event del broker numerico).
 */
void AppendListinoPieceBitDeltas(std::vector<std::string>& lines, int loc,
								 unsigned long now, unsigned long before,
								 unsigned long long instance_id, bool italian) {
	const unsigned long added = now & ~before;
	const unsigned long removed = before & ~now;
	unsigned long broker_bits = 0UL;
#if USE_MYSQL
	if(instance_id != 0 && added != 0) {
		broker_bits =
			AffectModAsBits(object_instance_sum_broker_delta(instance_id, loc)) & added;
	}
#else
	(void)instance_id;
#endif
	AppendListinoPieceBit(lines, loc, added & ~broker_bits, "delta", italian);
	AppendListinoPieceBit(lines, loc, broker_bits, "trasferimento", italian);
	if(removed != 0) {
		const char** names = ApplyModifierBitNames(loc, italian);
		if(names != nullptr) {
			std::ostringstream row;
			row << "- " << TypeName(loc, ListinoPieceApplyNames(italian)) << ' '
				<< format_bit_names(removed, names) << " [delta]";
			lines.push_back(row.str());
		}
	}
}

/** Stesso split di AppendAffectDeltaLines, formato edits list. */
void AppendListinoPieceNumericDeltas(std::vector<std::string>& lines, int loc,
									 long total_delta, unsigned long long instance_id,
									 bool italian) {
	long broker = 0;
#if USE_MYSQL
	if(instance_id != 0) {
		broker = object_instance_sum_broker_delta(instance_id, loc);
	}
#else
	(void)instance_id;
#endif
	if(total_delta == 0) {
		if(broker != 0) {
			AppendListinoPieceNumeric(lines, loc, broker, "trasferimento", italian);
		}
		return;
	}
	if(loc == APPLY_AC) {
		if(total_delta >= 0) {
			broker = 0;
		}
		else {
			if(broker > 0) {
				broker = 0;
			}
			if(broker < total_delta) {
				broker = total_delta;
			}
		}
	}
	else {
		if(total_delta <= 0) {
			broker = 0;
		}
		else {
			if(broker < 0) {
				broker = 0;
			}
			if(broker > total_delta) {
				broker = total_delta;
			}
		}
	}
	const long wiz = total_delta - broker;
	if(loc != APPLY_AC && total_delta < 0 && broker == 0) {
		AppendListinoPieceNumeric(lines, loc, total_delta, "delta", italian);
		return;
	}
	AppendListinoPieceNumeric(lines, loc, wiz, "delta", italian);
	AppendListinoPieceNumeric(lines, loc, broker, "trasferimento", italian);
}

[[nodiscard]] std::vector<std::string> BuildListinoPieceEditLines(
	const struct obj_data* edited, const struct obj_data* original, bool italian) {
	std::vector<std::string> lines;
	if(!edited || !original) {
		return lines;
	}
	const unsigned long long iid = edited->db_instance_id;

	const auto a = SumAffectsByLocation(edited);
	const auto b = SumAffectsByLocation(original);
	auto ia = a.begin();
	auto ib = b.begin();
	while(ia != a.end() || ib != b.end()) {
		if(ib == b.end() || (ia != a.end() && ia->first < ib->first)) {
			if(ApplyModifierBitNames(ia->first) != nullptr) {
				AppendListinoPieceBitDeltas(lines, ia->first, AffectModAsBits(ia->second),
											0UL, iid, italian);
			}
			else if(!IsCombatChannelApply(ia->first)) {
				AppendListinoPieceNumericDeltas(lines, ia->first, ia->second, iid,
												italian);
			}
			++ia;
		}
		else if(ia == a.end() || (ib != b.end() && ib->first < ia->first)) {
			if(ApplyModifierBitNames(ib->first) != nullptr) {
				AppendListinoPieceBitDeltas(lines, ib->first, 0UL,
											AffectModAsBits(ib->second), iid, italian);
			}
			else if(!IsCombatChannelApply(ib->first)) {
				AppendListinoPieceNumeric(lines, ib->first, -ib->second, "delta",
										  italian);
			}
			++ib;
		}
		else {
			if(ApplyModifierBitNames(ia->first) != nullptr) {
				AppendListinoPieceBitDeltas(lines, ia->first, AffectModAsBits(ia->second),
											AffectModAsBits(ib->second), iid, italian);
			}
			else if(!IsCombatChannelApply(ia->first)) {
				AppendListinoPieceNumericDeltas(lines, ia->first, ia->second - ib->second,
												iid, italian);
			}
			++ia;
			++ib;
		}
	}

	{
		const CombatChannelDeltas c = ComputeCombatChannelDeltas(a, b, true);
		const auto emit = [&](int loc, long delta) {
			if(delta != 0) {
				AppendListinoPieceNumericDeltas(lines, loc, delta, iid, italian);
			}
		};
		emit(APPLY_HITNDAM, c.hitndam);
		emit(APPLY_HITNSP, c.hitnsp);
		emit(APPLY_HITROLL, c.hitroll);
		emit(APPLY_DAMROLL, c.damroll);
		emit(APPLY_SPELLPOWER, c.spellpower);
	}

	/* Solo ARTIFACT e' opzione di edit listinabile sul flag extra.
	 * - pezzo si / baseline no → [delta] (edit wiz / costo secco flag)
	 * - entrambi si su premio procarea o PAID_MALUS → [ereditato]/[inherited]
	 *   (gia' in create-baseline: transfer ensure_b o rebase malus); proto
	 *   mondo con ARTIFACT resta senza riga. */
	if(IS_OBJ_STAT(edited, ITEM_IMMUNE)) {
		if(!IS_OBJ_STAT(original, ITEM_IMMUNE)) {
			lines.emplace_back(italian ? "ARTEFATTO [delta]" : "ARTIFACT [delta]");
		}
		else if(procarea_obj_is_reward(edited) ||
				IS_OBJ_STAT2(edited, ITEM2_PAID_MALUS)) {
			lines.emplace_back(italian ? "ARTEFATTO [ereditato]"
									   : "ARTIFACT [inherited]");
		}
	}

	return lines;
}

[[nodiscard]] bool IsMarkedEdited(const struct obj_data* obj) noexcept {
	return IS_OBJ_STAT2(obj, ITEM2_EDIT) || IS_OBJ_STAT2(obj, ITEM2_PERSONAL);
}

[[nodiscard]] std::string ResolveEditOwnerName(const struct obj_data* obj) {
	if(obj && obj->personal_owner[0] != '\0') {
		return obj->personal_owner;
	}
	return object_instance_extract_ed_owner(obj ? obj->name : nullptr);
}

[[nodiscard]] int CountClassesInFileU(const struct char_file_u& st) {
	int tot = 0;
	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st.level[i]) {
			++tot;
		}
	}
	return tot;
}

[[nodiscard]] int CountOwnerClassesMysql(const std::string& name) {
#if !USE_MYSQL
	(void)name;
	return 0;
#else
	if(name.empty()) {
		return 0;
	}
	try {
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == name);
		if(!pg || !pg->id) {
			return 0;
		}
		DB* db = Sql::getMysql();
		if(!db) {
			return 0;
		}
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		std::ostringstream sql;
		sql << "SELECT COUNT(*) FROM character_classes WHERE toon_id=" << pg->id
			<< " AND level > 0";
		if(mysql_query(h, sql.str().c_str()) != 0) {
			return 0;
		}
		MYSQL_RES* res = mysql_store_result(h);
		if(!res) {
			return 0;
		}
		MYSQL_ROW row = mysql_fetch_row(res);
		const int n = (row && row[0]) ? static_cast<int>(strtol(row[0], nullptr, 10)) : 0;
		mysql_free_result(res);
		return n;
	}
	catch(...) {
		return 0;
	}
#endif
}

[[nodiscard]] int ResolveOwnerClassCount(const std::string& owner_name) {
	if(owner_name.empty()) {
		return 0;
	}
	struct char_data* online = get_char(owner_name.c_str());
	if(online && !IS_NPC(online)) {
		return HowManyClasses(online);
	}
	const int from_mysql = CountOwnerClassesMysql(owner_name);
	if(from_mysql > 0) {
		return from_mysql;
	}
	char_file_u st {};
	if(load_char_mysql(owner_name.c_str(), &st)) {
		const int n = CountClassesInFileU(st);
		if(n > 0) {
			return n;
		}
	}
	if(load_char(owner_name.c_str(), &st)) {
		return CountClassesInFileU(st);
	}
	return 0;
}

[[nodiscard]] double ClassMultFromCount(int class_count) noexcept {
	return edit_listino_class_mult(class_count);
}

/* Motore unico del prezzo listino per APPLY (definiti piu' sotto, stesso
 * namespace anonimo): usati da stat/oedit (ListinoAffectQuotes) e dal portale
 * (EditAffectDeltaListinoCost/Runes). */
[[nodiscard]] ObjListinoAffectQuote ListinoDeltaQuote(const struct obj_data* obj, int location,
													  int delta_mod, bool apply_malus_tariff,
													  bool use_artifact, double class_mult);

/**
 * Quote listino per APPLY vs baseline, con lo stesso motore del portale
 * (ListinoDeltaQuote = EditAffectDeltaListinoCost/Runes):
 * - recupero malus verso 0 (solo con PAID_MALUS): x malus_mult su xp e rune;
 * - bonus oltre 0: 1x; malus che passa a bonus = malus->0 a 2x + 0->bonus a 1x;
 * - class_mult solo sugli xp, artifact_mult su xp e rune.
 * - combat (HR/DAM/SP/HITNDAM/HITNSP): canali effettivi via
 *   ComputeCombatChannelDeltas (non per location grezza).
 * Senza PAID_MALUS i malus della baseline non costano (contano da 0); in
 * modalita' staff incrementale AC/SF recuperati restano a 1x come prima.
 * Solo fuori dalla modalita' incrementale: bonus scesi/bit tolti danno quote
 * negative (1x); il totale lo clampa il chiamante. Peggiorare dentro la zona
 * malus non da' credito.
 */
[[nodiscard]] std::vector<ObjListinoAffectQuote> ListinoAffectQuotes(
	const struct obj_data* obj, const struct obj_data* baseline, bool paid_malus,
	bool incremental, double class_mult, bool artifact_mult) {
	std::vector<ObjListinoAffectQuote> out;
	if(obj == nullptr || baseline == nullptr) {
		return out;
	}

	std::map<int, ObjListinoAffectQuote> acc;
	const auto add = [&](int loc, long delta_mod, bool malus_tariff, int sign) {
		if(delta_mod == 0) {
			return;
		}
		const ObjListinoAffectQuote q = ListinoDeltaQuote(
			obj, loc, static_cast<int>(delta_mod), malus_tariff, artifact_mult, class_mult);
		ObjListinoAffectQuote& slot = acc[loc];
		slot.location = loc;
		slot.xp += static_cast<long>(sign) * q.xp;
		slot.rune += sign * q.rune;
	};

	/* APPLY_WEAPON_SPELL: il modifier e' il numero dello spell, non una quantita'. */
	std::map<int, bool> spells_obj;
	std::map<int, bool> spells_base;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == APPLY_WEAPON_SPELL && obj->affected[i].modifier != 0) {
			spells_obj[obj->affected[i].modifier] = true;
		}
		if(baseline->affected[i].location == APPLY_WEAPON_SPELL &&
		   baseline->affected[i].modifier != 0) {
			spells_base[baseline->affected[i].modifier] = true;
		}
	}
	for(const auto& kv : spells_obj) {
		if(spells_base.count(kv.first) == 0) {
			add(APPLY_WEAPON_SPELL, kv.first, false, 1);
		}
	}
	if(!incremental) {
		for(const auto& kv : spells_base) {
			if(spells_obj.count(kv.first) == 0) {
				add(APPLY_WEAPON_SPELL, kv.first, false, -1);
			}
		}
	}

	/* Senza PAID_MALUS (confronto pieno col proto) i malus contano 0 slot per
	 * slot, come faceva CheckValueObjNonNegAffects: sommo solo gli slot "buoni". */
	const bool good_only = !paid_malus && !incremental;
	const auto sum_for = [good_only](const struct obj_data* o) {
		if(!good_only) {
			return SumAffectsByLocation(o);
		}
		std::map<int, long> m;
		for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
			const int l = o->affected[i].location;
			const int md = o->affected[i].modifier;
			if(l == APPLY_NONE || l == APPLY_SKIP || md == 0) {
				continue;
			}
			const EditListinoEntry* le = edit_listino_find_apply(l, 0UL);
			const bool lower = le != nullptr && le->sign < 0;
			if(is_bitfield_apply(l) || l == APPLY_WEAPON_SPELL || (lower ? md < 0 : md > 0)) {
				m[l] += md;
			}
		}
		return m;
	};
	const auto a = sum_for(obj);
	const auto b = sum_for(baseline);
	std::map<int, bool> locs;
	for(const auto& kv : a) {
		locs[kv.first] = true;
	}
	for(const auto& kv : b) {
		locs[kv.first] = true;
	}

	for(const auto& lk : locs) {
		const int loc = lk.first;
		if(loc == APPLY_WEAPON_SPELL || IsCombatChannelApply(loc)) {
			continue;
		}
		if(is_bitfield_apply(loc)) {
			const unsigned now = or_affect_bits(obj, loc);
			const unsigned before = or_affect_bits(baseline, loc);
			add(loc, static_cast<int>(now & ~before), false, 1);
			if(!incremental) {
				add(loc, static_cast<int>(before & ~now), false, -1);
			}
			continue;
		}

		const EditListinoEntry* e = edit_listino_find_apply(loc, 0UL);
		if(e == nullptr) {
			continue;
		}
		/* "Bonta'": positiva = bonus, negativa = malus (AC/SF: sign < 0). */
		const bool lower_better = e->sign < 0;
		const long cur = a.count(loc) ? a.at(loc) : 0;
		const long base = b.count(loc) ? b.at(loc) : 0;
		const long gc = lower_better ? -cur : cur;
		const long gb = lower_better ? -base : base;
		const auto to_mod = [lower_better](long good_delta) {
			return lower_better ? -good_delta : good_delta;
		};

		/* Recupero malus baseline verso 0. */
		if(gb < 0 && gc > gb) {
			const long rec = std::min(gc, 0L) - gb;
			if(paid_malus) {
				add(loc, to_mod(rec), true, 1);
			}
			else if(incremental && lower_better) {
				add(loc, to_mod(rec), false, 1);
			}
		}
		/* Bonus oltre max(base, 0). */
		const long bonus_from = std::max(gb, 0L);
		if(gc > bonus_from) {
			add(loc, to_mod(gc - bonus_from), false, 1);
		}
		/* Bonus sceso vs baseline (solo confronto pieno col prototipo). */
		if(!incremental) {
			const long lost_to = std::max(gc, 0L);
			if(bonus_from > lost_to) {
				add(loc, to_mod(bonus_from - lost_to), false, -1);
			}
		}
	}

	/*
	 * Combat: prezzo sui canali effettivi (come DescribeStructuralDiff), non
	 * sulla location grezza. Merge HR→HITNDAM addebita solo il +DAM.
	 */
	{
		const auto a_full = SumAffectsByLocation(obj);
		const auto b_full = SumAffectsByLocation(baseline);
		const CombatChannelDeltas c =
			ComputeCombatChannelDeltas(a_full, b_full, !incremental);
		const auto add_combat = [&](int loc, long delta) {
			if(delta == 0) {
				return;
			}
			if(delta > 0) {
				add(loc, delta, false, 1);
			}
			else {
				add(loc, -delta, false, -1);
			}
		};
		add_combat(APPLY_HITNDAM, c.hitndam);
		add_combat(APPLY_HITNSP, c.hitnsp);
		add_combat(APPLY_HITROLL, c.hitroll);
		add_combat(APPLY_DAMROLL, c.damroll);
		add_combat(APPLY_SPELLPOWER, c.spellpower);
	}

	for(const auto& kv : acc) {
		if(kv.second.xp != 0 || kv.second.rune != 0) {
			out.push_back(kv.second);
		}
	}
	return out;
}

/** "100", "1,5", "0,25": MegaXP con al piu' 2 decimali (centesimi di Mega). */
[[nodiscard]] std::string FormatMegaXp(long xp) {
	const bool neg = xp < 0;
	const long a = neg ? -xp : xp;
	const long mega = a / 1000000L;
	const long frac = (a % 1000000L) / 10000L;
	std::string s = neg ? "-" : "";
	s += format_thousands(mega);
	if(frac > 0) {
		s += ',';
		if(frac < 10) {
			s += '0';
		}
		s += std::to_string(frac % 10 == 0 ? frac / 10 : frac);
	}
	return s;
}

[[nodiscard]] std::string ListinoAlternativeText(long xp_total, int rune,
												int n_classes) {
	std::string s = FormatListinoXpAmount(xp_total, n_classes) + " oppure ";
	if(rune == 0) {
		s += "$c0014nessuna$c0007 alternativa in rune";
	}
	else {
		s += "$c0014" + format_thousands(rune) + "$c0007 rune";
	}
	return s;
}

[[nodiscard]] long listino_xp_scaled_from_mono(long xp_mono, int n_classes) noexcept {
	const auto [cn, cd] = edit_listino_class_mult_frac(n_classes);
	const int den = cd > 0 ? cd : 1;
	return static_cast<long>((static_cast<long long>(std::max(0L, xp_mono)) *
							  static_cast<long long>(cn)) /
							 static_cast<long long>(den));
}

} // namespace

CombatChannelDeltas ComputeObjCombatChannelDeltas(const struct obj_data* edited,
												  const struct obj_data* baseline,
												  bool credit_losses) {
	static const std::map<int, long> kEmpty;
	const auto a = edited ? SumAffectsByLocation(edited) : kEmpty;
	const auto b = baseline ? SumAffectsByLocation(baseline) : kEmpty;
	return ComputeCombatChannelDeltas(a, b, credit_losses);
}

std::vector<std::string> FormatListinoPieceEditLines(const struct obj_data* edited,
													   const struct obj_data* baseline,
													   bool italian) {
	return BuildListinoPieceEditLines(edited, baseline, italian);
}

std::string FormatListinoXpAmount(long xp_total, int n_classes) {
	const int n = std::max(1, n_classes);
	if(n > 1) {
		const long per = ApplyListinoXpClassSplit(xp_total, n);
		return "$c0014" + FormatMegaXp(per) +
			   "$c0007 MegaXP per ogni classe (totale $c0014" + FormatMegaXp(xp_total) +
			   "$c0007)";
	}
	return "$c0014" + FormatMegaXp(xp_total) + "$c0007 MegaXP";
}

ExpValue ScaleObjExpValue(const ExpValue& raw, long scale) noexcept {
	return ExpValue{
		raw.valore * scale,
		raw.derent * scale,
		raw.rune
	};
}

ExpValue CheckValueObj(const struct obj_data* obj, bool allow_on_pc) {
	if(obj == nullptr) {
		return {};
	}

	long valore = 0;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		valore += AffectSlotValue(obj->affected[i].location,
								  obj->affected[i].modifier, allow_on_pc);
	}

	const long dayUnits = static_cast<long>(
		std::ceil(static_cast<double>(obj->obj_flags.cost_per_day) / 1000.0));
	const long derent = dayUnits * (kObjValuePriceExp / 10000);
	const int rune = static_cast<int>(dayUnits * kObjValuePriceRune);

	return ExpValue{valore, derent, rune};
}

ExpValue CheckDiffValue(struct obj_data* obj) {
	return AnalyzeObjEdit(obj).diff;
}

ObjEditAnalysis AnalyzeObjEditAgainst(struct obj_data* obj, const struct obj_data* baseline,
									  bool staff_incremental_absolute) {
	ObjEditAnalysis report;
	if(obj == nullptr || baseline == nullptr) {
		return report;
	}

	const bool paid_malus = IS_OBJ_STAT2(obj, ITEM2_PAID_MALUS);
	/* Con PAID_MALUS entrambe le valutazioni includono on_pc (pool) cosi' il
	 * recupero malus SF/MOVE/... entra nel diff; senza flag restano a 0. */
	const ExpValue edited = CheckValueObj(obj, paid_malus);
	const ExpValue base_val = CheckValueObj(baseline, paid_malus);

	/* Derent/rune derent: confronto su cost_per_day (indipendente dagli affect). */
	if(staff_incremental_absolute) {
		/* Solo affect aggiunti vs baseline; togliere rolled/proto non e' negativo. */
		report.absolute.valore = ClampNonNegative(IncrementalStaffAffectValore(obj, baseline));
		report.absolute.derent = ClampNonNegative(edited.derent - base_val.derent);
		report.absolute.rune =
			static_cast<int>(ClampNonNegative(static_cast<long>(edited.rune - base_val.rune)));
	}
	else {
		report.absolute = edited;
	}
	const ExpValue cost_diff = DiffFromRaw(edited, base_val);
	report.diff.derent = cost_diff.derent;
	report.diff.rune = cost_diff.rune;

	report.owner_name = ResolveEditOwnerName(obj);
	report.owner_classes = ResolveOwnerClassCount(report.owner_name);
	report.class_mult = ClassMultFromCount(report.owner_classes);

	/*
	 * Valore edit = somma delle quote per APPLY, calcolate con lo stesso motore
	 * del portale (malus x2 su xp e rune, class_mult solo xp, +50% artifact se il
	 * pezzo e' o diventa ITEM_IMMUNE). Unica verita' tra stat, oedit e portale.
	 */
	const bool artifact_mult_applied = IS_OBJ_STAT(obj, ITEM_IMMUNE);
	std::vector<ObjListinoAffectQuote> quotes =
		ListinoAffectQuotes(obj, baseline, paid_malus, staff_incremental_absolute,
							report.class_mult, artifact_mult_applied);
	long xp_total = 0;
	long rune_total = 0;
	for(const auto& q : quotes) {
		xp_total += q.xp;
		rune_total += q.rune;
	}
	report.diff.valore = ClampNonNegative(xp_total);

	/*
	 * Flag ARTIFACT aggiunto vs baseline: solo se NON ci sono gia' edit
	 * listinabili (affect/derent/rune). Con edit il 3/2 copre artifact; il
	 * costo standalone del flag si applica solo a pezzi senza altre differenze
	 * a pagamento. XP e rune sono alternative di pagamento (portal slider):
	 * in vs-proto mostriamo il costo XP pieno, senza sommare anche le rune.
	 */
	const bool has_listino_edits = DiffHasValue(report.diff);

	/* Rune alternative del listino (diverse dalle rune derent di diff.rune). */
	if(report.diff.valore > 0) {
		report.listino_affects = std::move(quotes);
		report.listino_rune = static_cast<int>(std::max(0L, rune_total));
	}

	if(!has_listino_edits && IS_OBJ_STAT(obj, ITEM_IMMUNE) &&
	   !IS_OBJ_STAT(baseline, ITEM_IMMUNE)) {
		report.diff.valore += EditArtifactFlagListinoCost(obj);
		report.listino_rune += EditArtifactFlagListinoRunes();
	}

	report.changes = DescribeStructuralDiff(obj, baseline);
	report.listino_flags = edit_listino_obj_step_flags(obj, baseline);
	report.has_edit = IsMarkedEdited(obj) || DiffHasValue(report.diff) ||
					  !report.changes.empty();
	return report;
}

std::string FormatListinoAlternativeLines(const ObjEditAnalysis& analysis,
										  bool per_affect) {
	if(analysis.diff.valore <= 0 && analysis.listino_rune <= 0) {
		return {};
	}
	std::string out;
	const int n_owner = analysis.owner_classes;
	/* Classi non risolte: il totale e' a moltiplicatore 1.0 (mono). Si mostrano
	 * anche bi e tri, con XP per ogni classe, cosi' lo stat resta leggibile
	 * anche senza un PG di riferimento. */
	if(n_owner <= 0 && analysis.diff.valore > 0) {
		const long mono = analysis.diff.valore;
		out += "$c0005Listino$c0007:\n\r";
		out += "  monoclasse: " +
			   ListinoAlternativeText(mono, analysis.listino_rune, 1) + "\n\r";
		for(int n : {2, 3}) {
			const long total = listino_xp_scaled_from_mono(mono, n);
			out += (n == 2 ? "  biclasse: " : "  triclasse: ") +
				   ListinoAlternativeText(total, analysis.listino_rune, n) + "\n\r";
		}
	}
	else {
		out += "$c0005Listino$c0007: " +
			   ListinoAlternativeText(analysis.diff.valore, analysis.listino_rune,
									  std::max(1, n_owner)) +
			   "\n\r";
	}
	/* Con un solo APPLY la riga di dettaglio ripeterebbe il totale. */
	if(per_affect && analysis.listino_affects.size() > 1) {
		/* Le quote hanno gia' il class_mult dell'owner (1.0 se non risolto). */
		const int n_line = std::max(1, n_owner);
		for(const auto& q : analysis.listino_affects) {
			const bool known = q.location >= APPLY_NONE && q.location < E_APPLY_COUNT &&
							   q.location != APPLY_SKIP &&
							   apply_types[q.location] != nullptr &&
							   apply_types[q.location][0] != '\n';
			out += std::string("  ") + (known ? apply_types[q.location] : "UNKNOWN") +
				   ": " + ListinoAlternativeText(q.xp, q.rune, n_line) + "\n\r";
		}
	}
	return out;
}

ObjEditAnalysis AnalyzeProcareaStaffEdit(struct obj_data* obj) {
	ObjEditAnalysis report;
	if(obj == nullptr || !procarea_obj_is_reward(obj)) {
		return report;
	}
#if USE_MYSQL
	if(obj->db_instance_id == 0) {
		return report;
	}
	struct obj_data* baseline =
		object_instance_materialize_create_baseline(obj->db_instance_id);
	if(baseline == nullptr) {
		return report;
	}
	report = AnalyzeObjEditAgainst(obj, baseline, true);
	extract_obj(baseline);
#else
	(void)obj;
#endif
	return report;
}

[[nodiscard]] int ResolvePrototypeVnum(const struct obj_data* obj) {
	int iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;

	const bool useOriginal =
		(IS_OBJ_STAT2(obj, ITEM2_PERSONAL) || IS_OBJ_STAT2(obj, ITEM2_EDIT)) &&
		obj->char_vnum > 0 &&
		static_cast<int>(obj->char_vnum) != iVNum;

	if(useOriginal) {
		return static_cast<int>(obj->char_vnum);
	}
	return iVNum;
}

ObjEditAnalysis AnalyzeObjEdit(struct obj_data* obj) {
	ObjEditAnalysis report;
	if(obj == nullptr) {
		return report;
	}

	const int iVNum = ResolvePrototypeVnum(obj);
	const int rNum = real_object(iVNum);
	struct obj_data* original = nullptr;
	if(rNum >= 0) {
		original = read_object(rNum, REAL);
	}

	if(original == nullptr) {
		report.absolute = CheckValueObj(obj);
		report.diff = DiffFromRaw(report.absolute, ExpValue{});
		report.listino_flags = edit_listino_obj_step_flags(obj);
		if(IsMarkedEdited(obj) || DiffHasValue(report.diff)) {
			report.changes = "  (prototipo non disponibile)\n\r";
			report.has_edit = true;
		}
		return report;
	}

	report = AnalyzeObjEditAgainst(obj, original, false);
	extract_obj(original);
	return report;
}

long ApplyListinoXpClassSplit(long xp_total, int n_classes) noexcept {
	const auto& rules = edit_listino_rules_cache();
	const int n = std::max(1, n_classes);
	if(!rules.xp_split_by_classes || n <= 1 || xp_total <= 0) {
		return std::max(0L, xp_total);
	}
	return std::max(0L, xp_total / static_cast<long>(n));
}

long ListinoXpTotalFromPay(long xp_pay, int n_classes) noexcept {
	const auto& rules = edit_listino_rules_cache();
	const int n = std::max(1, n_classes);
	if(!rules.xp_split_by_classes || n <= 1 || xp_pay <= 0) {
		return std::max(0L, xp_pay);
	}
	return std::max(0L, xp_pay * static_cast<long>(n));
}

namespace {

[[nodiscard]] long long gcd_ll(long long a, long long b) noexcept {
	if(a < 0) {
		a = -a;
	}
	if(b < 0) {
		b = -b;
	}
	while(b != 0) {
		const long long t = a % b;
		a = b;
		b = t;
	}
	return a > 0 ? a : 1;
}

/**
 * Motore unico XP listino per un delta di APPLY (scala storage):
 * AffectSlotValue a 1x, x class_mult (1.0 per le rune), x malus_mult se
 * recupero malus, x artifact_mult se use_artifact.
 */
[[nodiscard]] long ListinoAffectXpCore(const struct obj_data* obj, int location,
									   int delta_mod, bool apply_malus_tariff,
									   bool use_artifact, double class_mult) {
	if(obj == nullptr || location == APPLY_NONE || location == APPLY_SKIP ||
	   delta_mod == 0) {
		return 0;
	}

	/* Recupero malus (apply_malus_tariff): include voci pool on_pc anche senza
	 * flag gia' sul pezzo (proto/premio con malus HIT/MANA/MOVE/...). */
	const bool allow_on_pc =
		IS_OBJ_STAT2(obj, ITEM2_PAID_MALUS) || apply_malus_tariff;
	const long raw = AffectSlotValue(location, delta_mod, allow_on_pc);
	if(raw <= 0) {
		return 0;
	}

	long scaled = raw * kObjValueStorageScale;
	if(class_mult != 1.0) {
		scaled = static_cast<long>(std::llround(static_cast<double>(scaled) * class_mult));
	}

	const auto& rules = edit_listino_rules_cache();
	if(apply_malus_tariff && scaled > 0) {
		const int mden = rules.malus_mult_den > 0 ? rules.malus_mult_den : 1;
		scaled = (scaled * rules.malus_mult_num) / mden;
	}

	if(use_artifact && scaled > 0) {
		const int den = rules.artifact_mult_den > 0 ? rules.artifact_mult_den : 1;
		scaled = (scaled * rules.artifact_mult_num) / den;
	}
	return scaled;
}

/**
 * XP listino affect (scala storage). apply_class_mult=false → rune path.
 */
[[nodiscard]] long EditAffectDeltaListinoCostImpl(struct obj_data* obj, int location,
												  int delta_mod, bool apply_malus_tariff,
												  bool pending_artifact,
												  bool apply_class_mult) {
	if(obj == nullptr || location == APPLY_NONE || location == APPLY_SKIP ||
	   delta_mod == 0) {
		return 0;
	}
	double mult = 1.0;
	if(apply_class_mult) {
		const std::string owner = ResolveEditOwnerName(obj);
		mult = ClassMultFromCount(ResolveOwnerClassCount(owner));
	}
	const bool use_artifact = pending_artifact || IS_OBJ_STAT(obj, ITEM_IMMUNE);
	return ListinoAffectXpCore(obj, location, delta_mod, apply_malus_tariff,
							   use_artifact, mult);
}

/* Bit da passare al rapporto xp->rune: il delta stesso per i bitfield. */
[[nodiscard]] unsigned long listino_rune_bit(int location, int delta_mod) noexcept {
	return (location == APPLY_IMMUNE || location == APPLY_M_IMMUNE ||
			location == APPLY_SUSC || location == APPLY_SPELL ||
			location == APPLY_AFF2 || location == APPLY_WEAPON_SPELL)
			   ? static_cast<unsigned long>(delta_mod)
			   : 0UL;
}

/** Rapporto XP (scala storage) / rune per unita' di modifier (o bit). */
[[nodiscard]] bool listino_affect_xp_rune_unit(int location, unsigned long apply_bit,
											   double& xp_per_unit, int& rune_num,
											   int& rune_den) {
	xp_per_unit = 0.0;
	rune_num = 0;
	rune_den = 1;

	auto add_entry = [&](const EditListinoEntry& e) {
		if(e.xp <= 0 || e.rune_num <= 0) {
			return false;
		}
		const int step = edit_listino_entry_step(e);
		const double xp_u =
			static_cast<double>(e.xp) / static_cast<double>(step > 0 ? step : 1);
		long r_num = e.rune_num;
		long r_den = static_cast<long>(e.rune_den > 0 ? e.rune_den : 1) *
					 static_cast<long>(step > 0 ? step : 1);
		const long g = static_cast<long>(gcd_ll(r_num, r_den));
		r_num /= g;
		r_den /= g;
		if(r_num <= 0 || r_den <= 0 || xp_u <= 0.0) {
			return false;
		}
		if(xp_per_unit <= 0.0) {
			xp_per_unit = xp_u;
			rune_num = static_cast<int>(r_num);
			rune_den = static_cast<int>(r_den);
			return true;
		}
		/* Bit multipli: somma XP unita' e combina frazioni rune. */
		xp_per_unit += xp_u;
		const long nn = static_cast<long>(rune_num) * r_den + r_num * rune_den;
		const long dd = static_cast<long>(rune_den) * r_den;
		const long gg = static_cast<long>(gcd_ll(nn, dd));
		rune_num = static_cast<int>(nn / gg);
		rune_den = static_cast<int>(dd / gg);
		return true;
	};

	/* Bitfield listino: immunita/resi, spell APPLY_SPELL/AFF2 (stesso schema). */
	if((location == APPLY_IMMUNE || location == APPLY_M_IMMUNE ||
		location == APPLY_SUSC || location == APPLY_SPELL ||
		location == APPLY_AFF2) &&
	   apply_bit != 0UL) {
		bool any = false;
		for(unsigned long b = 1UL; b != 0UL; b <<= 1) {
			if((apply_bit & b) == 0UL) {
				continue;
			}
			const EditListinoEntry* e = edit_listino_find_apply(location, b);
			if(e == nullptr || !add_entry(*e)) {
				continue;
			}
			any = true;
		}
		return any && xp_per_unit > 0.0 && rune_num > 0 && rune_den > 0;
	}

	if(location == APPLY_WEAPON_SPELL && apply_bit != 0UL) {
		const EditListinoEntry* e = edit_listino_find_apply(location, apply_bit);
		return e != nullptr && add_entry(*e);
	}

	const EditListinoEntry* e = edit_listino_find_apply(location, 0UL);
	return e != nullptr && add_entry(*e);
}

[[nodiscard]] int listino_affect_xp_to_runes(int location, long quote_xp,
											unsigned long apply_bit) {
	if(quote_xp <= 0) {
		return 0;
	}
	double xp_per_unit = 0.0;
	int rune_num = 0;
	int rune_den = 1;
	if(!listino_affect_xp_rune_unit(location, apply_bit, xp_per_unit, rune_num,
									rune_den) ||
	   xp_per_unit <= 0.0 || rune_num <= 0 || rune_den <= 0) {
		return 0;
	}
	const double rune = static_cast<double>(quote_xp) * static_cast<double>(rune_num) /
						(static_cast<double>(rune_den) * xp_per_unit);
	return std::max(0, static_cast<int>(std::ceil(rune - 1e-9)));
}

[[nodiscard]] ObjListinoAffectQuote ListinoDeltaQuote(const struct obj_data* obj, int location,
													  int delta_mod, bool apply_malus_tariff,
													  bool use_artifact, double class_mult) {
	ObjListinoAffectQuote q;
	q.location = location;
	q.xp = ListinoAffectXpCore(obj, location, delta_mod, apply_malus_tariff, use_artifact,
							   class_mult);
	/* Rune: stesso delta, malus e artifact, MAI class_mult. */
	const long xp_flat = class_mult == 1.0
		? q.xp
		: ListinoAffectXpCore(obj, location, delta_mod, apply_malus_tariff, use_artifact, 1.0);
	q.rune = listino_affect_xp_to_runes(location, xp_flat, listino_rune_bit(location, delta_mod));
	return q;
}

} // namespace

long EditAffectDeltaListinoCost(struct obj_data* obj, int location, int delta_mod,
								bool apply_malus_tariff, bool pending_artifact) {
	return EditAffectDeltaListinoCostImpl(obj, location, delta_mod, apply_malus_tariff,
										  pending_artifact, /*apply_class_mult=*/true);
}

int EditAffectDeltaListinoRunes(struct obj_data* obj, int location, int delta_mod,
								bool apply_malus_tariff, bool pending_artifact) {
	const long xp_flat = EditAffectDeltaListinoCostImpl(
		obj, location, delta_mod, apply_malus_tariff, pending_artifact,
		/*apply_class_mult=*/false);
	if(xp_flat <= 0) {
		return 0;
	}
	return listino_affect_xp_to_runes(location, xp_flat,
									  listino_rune_bit(location, delta_mod));
}

int EditListinoAffectRunesFromQuotedXp(const struct obj_data* obj, int location,
									   long xp_with_class_mult,
									   unsigned long apply_bit) {
	if(xp_with_class_mult <= 0) {
		return 0;
	}
	const std::string owner = ResolveEditOwnerName(obj);
	const int classes = std::max(1, ResolveOwnerClassCount(owner));
	const auto [cn, cd] = edit_listino_class_mult_frac(classes);
	const int cnum = cn > 0 ? cn : 1;
	const int cden = cd > 0 ? cd : 1;
	long xp_flat = xp_with_class_mult;
	if(cnum != cden) {
		xp_flat = static_cast<long>(std::llround(
			static_cast<double>(xp_with_class_mult) * static_cast<double>(cden) /
			static_cast<double>(cnum)));
	}
	return listino_affect_xp_to_runes(location, xp_flat, apply_bit);
}

long EditArtifactFlagListinoCost(const struct obj_data* obj) {
	const auto& rules = edit_listino_rules_cache();
	int den = rules.artifact_cost_xp_den > 0 ? rules.artifact_cost_xp_den : 1;
	long long base = rules.artifact_cost_xp_num;
	if(base <= 0) {
		const EditListinoEntry* row = edit_listino_find("artifact");
		base = (row != nullptr && row->xp > 0) ? row->xp : 100000000LL;
		den = 1;
	}
	const std::string owner = obj ? ResolveEditOwnerName(obj) : std::string();
	const int classes = std::max(1, ResolveOwnerClassCount(owner));
	const auto [cn, cd] = edit_listino_class_mult_frac(classes);
	const int cden = cd > 0 ? cd : 1;
	/* artifact_cost_xp x class_mult (1, 3/2, 2), NON x n_classi, senza artifact_mult. */
	const long long numer = base * static_cast<long long>(cn);
	const long long denom = static_cast<long long>(den) * static_cast<long long>(cden);
	if(denom <= 0) {
		return 0;
	}
	const long long xp = numer / denom;
	if(xp > 0x7fffffffLL) {
		return 0x7fffffff;
	}
	return static_cast<long>(xp);
}

int EditArtifactFlagListinoRunes() {
	const EditListinoEntry* row = edit_listino_find("artifact");
	if(row == nullptr) {
		return 0;
	}
	const int den = row->rune_den > 0 ? row->rune_den : 1;
	return row->rune_num / den; /* riga attuale: 100/1 = 100 rune, no class_mult */
}

bool ObjectHasListinoEditsAsideFromArtifact(struct obj_data* obj) {
	if(obj == nullptr) {
		return false;
	}
	/* Toglie temporaneamente ARTIFACT cosi' Analyze non conta il flag standalone. */
	const bool had_artifact = IS_OBJ_STAT(obj, ITEM_IMMUNE);
	if(had_artifact) {
		REMOVE_BIT(obj->obj_flags.extra_flags, ITEM_IMMUNE);
	}
	const ObjEditAnalysis report = AnalyzeObjEdit(obj);
	if(had_artifact) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_IMMUNE);
	}
	return report.diff.valore != 0 || report.diff.derent != 0 ||
		   report.diff.rune != 0;
}

} // namespace Alarmud
