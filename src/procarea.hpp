/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __PROCAREA_HPP
#define __PROCAREA_HPP
#include "typedefs.hpp"
namespace Alarmud {

constexpr long PROCAREA_VNUM_BASE = 60000L;
/** Zona runtime (non in myst.zon): #372 Dimensione Effimera, astral per IsOnPmp. */
constexpr int PROCAREA_ZONE_NUM = 372;
constexpr int PROCAREA_ZONE_BUFFER_TOP = 59999;
constexpr int PROCAREA_ZONE_TOP = 99998;
constexpr int PROCAREA_ZONE_PIN = 99999;
constexpr int PROCAREA_LAST_AREA_ZONE_NUM = 374;
constexpr int PROCAREA_SLOTS_PER_INSTANCE = 96;
constexpr int PROCAREA_MAX_ACTIVE = 200;

constexpr long PROCAREA_FOUNTAIN_ROOM = 3001L;
/** Tempio nella foresta: corpi dalle Dimensioni Effimere e preghiera di soccorso. */
constexpr long PROCAREA_DARKSTAR_TEMPLE = 3014L;

constexpr int PROCAREA_MIN_LEVEL = 1;
/** Livello massimo PG (mortali) usato per il calcolo livello mob in dimensione. */
constexpr int PROCAREA_PC_MAX_LEVEL = 51;
/** Cap livello mostrato per mob/trappole/boss generati in dimensione. */
constexpr int PROCAREA_MOB_LEVEL_CAP = 60;

/** Legacy GetCharBonusIndex (score/quest): solo confronto in log all'ingresso. */
constexpr float PROCAREA_EQ_SCALE_MIN = 30.0f;
constexpr float PROCAREA_EQ_SCALE_MAX = 12000.0f;

/** Curva difficolta' procarea da ProcAreaPowerIndex() in ingresso. */
constexpr float PROCAREA_POWER_SCALE_MIN = 200.0f;
constexpr float PROCAREA_POWER_SCALE_MAX = 20000.0f;
constexpr int PROCAREA_POWER_IMMUNE_CAP = 350;
constexpr float PROCAREA_GROUP_POWER_AVG_WEIGHT = 0.70f;
constexpr float PROCAREA_GROUP_POWER_MAX_WEIGHT = 0.30f;

constexpr int PROCAREA_ROOMS_MIN = 12;
constexpr int PROCAREA_ROOMS_MAX = 90;

constexpr int PROCAREA_BOSS_VNUM_BASE = 65000;
constexpr int PROCAREA_BOSSES_PER_BAND = 55;
constexpr int PROCAREA_BOSS_COUNT = 55;

/** Legacy vnum range (non usato dallo spawn runtime della dimensione). */
constexpr int PROCAREA_MOB_VNUM_BASE = 65000;
constexpr int PROCAREA_MOBS_PER_BAND = 170;
constexpr int PROCAREA_MOB_POOL_SIZE = 150;
constexpr int PROCAREA_TRAP_POOL_SIZE = 20;
constexpr int PROCAREA_ARCHETYPE_COUNT = 225;
constexpr int PROCAREA_THEME_COUNT = 50;
constexpr int PROCAREA_TEMPLATE_BANDS = 20;
/** Fasce storiche (0-9) con vnum premio fissi 65100-65329 (compatibilita' DB). */
constexpr int PROCAREA_REWARD_LEGACY_BANDS = 10;
/** Margine potenza ai confini fascia: evita scalino netto tra bande adiacenti. */
constexpr float PROCAREA_BAND_EDGE_MARGIN = 50.0f;
/** XP al kill se la potenza impressa all'ingresso e' molto sotto il livello (es. nudo). */
constexpr float PROCAREA_ENTRY_XP_MULT_MIN = 0.20f;

/** Gruppo fino a 3 PG: scaling mob invariato; oltre, +7% per PG (cap 9 PG). */
constexpr int PROCAREA_PARTY_BASE_SIZE = 3;
constexpr int PROCAREA_PARTY_SIZE_CAP = 9;
constexpr float PROCAREA_PARTY_EXTRA_MULT = 0.07f;

/**
 * Densita' nemici (stanze/spawn) per size gruppo: 50% a 2 PG → 100% a 5+;
 * oltre i 5 solo party_power (durezza), non altri mob. Join mid-run: rinforzi.
 */
constexpr int PROCAREA_PARTY_DENSITY_CAP = 5;
constexpr float PROCAREA_PARTY_DENSITY_FLOOR = 0.50f;

/** Vnum logico runtime oggetto procarea (65000+; puo' coincidere con mob/stanze). */
constexpr int PROCAREA_TREASURE_HOARD_OBJ = PROCAREA_MOB_VNUM_BASE + 1;
constexpr int PROCAREA_MOB_WEAPON_OBJ = PROCAREA_MOB_VNUM_BASE + 2;
/** Vnum logico runtime scorta (assolda tank/curatore). */
constexpr int PROCAREA_HIRELING_VNUM = PROCAREA_MOB_VNUM_BASE + 3;
/** Cristalli sintonia ingresso dimensione (5 colori). */
constexpr int PROCAREA_CRYSTAL_OBJ_BASE = PROCAREA_MOB_VNUM_BASE + 10;
constexpr int PROCAREA_CRYSTAL_COUNT = 5;
/** Secondi per scegliere il cristallo prima del rigetto in piazza. */
constexpr int PROCAREA_CRYSTAL_CHOICE_TIMEOUT_SEC = 90;
/** Istanza vuota (nessun PG dentro) prima del cleanup automatico. */
constexpr int PROCAREA_STALE_IDLE_SEC = 600;
/** Dopo morte in dimensione: tempo per rientrare col vortice/pray prima che l'istanza possa scadere. */
constexpr int PROCAREA_REENTRY_GRACE_SEC = 60 * 60;

/** Premi istanza: scudi indossabili su shield e back.
 *  Fasce 0-5 su 65100-65105, fasce 6-9 su 65326-65329 (storici invariati),
 *  fasce 10-19 su 65550-65559 (dopo il gear esteso 65330-65549). */
constexpr int PROCAREA_REWARD_SHIELD_VNUM_BASE = 65100;
constexpr int PROCAREA_REWARD_SHIELD_COUNT = PROCAREA_TEMPLATE_BANDS;
constexpr int PROCAREA_REWARD_SHIELD_LOW_COUNT = 6;
/** Bonus scudo premio per livello max gruppo/solitario: 1-10→1 … 51→5 slot. */
constexpr int PROCAREA_REWARD_BONUS_MAX = 5;

/** Cooldown pray DarkStar aiuto per uscire dalla dimensione → tempio (secondi). */
constexpr int PROCAREA_DARKSTAR_EXIT_COOLDOWN_SEC = 30 * 60;

/** Premi equip istanza: fasce 0-9 su 65106-65325 (220 vnum invariati),
 *  fasce 10-19 su 65330-65549 (220 nuovi vnum). */
constexpr int PROCAREA_REWARD_GEAR_VNUM_BASE = 65106;
constexpr int PROCAREA_REWARD_GEAR_LEGACY_COUNT = 220;
constexpr int PROCAREA_REWARD_GEAR_COUNT = 440;
/** Scudi premio fasce 6-9: subito dopo il gear storico (65326-65329). */
constexpr int PROCAREA_REWARD_SHIELD_HIGH_VNUM_BASE =
	PROCAREA_REWARD_GEAR_VNUM_BASE + PROCAREA_REWARD_GEAR_LEGACY_COUNT;
/** Gear premio fasce 10-19: subito dopo gli scudi 6-9 (65330-65549). */
constexpr int PROCAREA_REWARD_GEAR_HIGH_VNUM_BASE =
	PROCAREA_REWARD_SHIELD_HIGH_VNUM_BASE +
	(PROCAREA_REWARD_LEGACY_BANDS - PROCAREA_REWARD_SHIELD_LOW_COUNT);
/** Scudi premio fasce 10-19: subito dopo il gear esteso (65550-65559). */
constexpr int PROCAREA_REWARD_SHIELD_EXT_VNUM_BASE =
	PROCAREA_REWARD_GEAR_HIGH_VNUM_BASE +
	(PROCAREA_REWARD_GEAR_COUNT - PROCAREA_REWARD_GEAR_LEGACY_COUNT);
/** Ultimo vnum premio procarea (scudi + gear; range condiviso boot). */
constexpr int PROCAREA_REWARD_VNUM_LAST =
	PROCAREA_REWARD_SHIELD_EXT_VNUM_BASE +
	(PROCAREA_REWARD_SHIELD_COUNT - PROCAREA_REWARD_LEGACY_BANDS) - 1;
static_assert(PROCAREA_REWARD_SHIELD_VNUM_BASE + PROCAREA_REWARD_SHIELD_LOW_COUNT ==
				  PROCAREA_REWARD_GEAR_VNUM_BASE,
			  "scudi premio bassi e gear premio non devono sovrapporsi");
static_assert(PROCAREA_REWARD_GEAR_HIGH_VNUM_BASE == 65330,
			  "gear premio esteso atteso da 65330");
static_assert(PROCAREA_REWARD_VNUM_LAST == 65559, "range premi procarea atteso 65100-65559");

/** Vnum prototipo scudo premio per fascia (0-19). */
[[nodiscard]] constexpr int procarea_reward_shield_vnum_for_band(int band) {
	if(band < PROCAREA_REWARD_SHIELD_LOW_COUNT) {
		return PROCAREA_REWARD_SHIELD_VNUM_BASE + band;
	}
	if(band < PROCAREA_REWARD_LEGACY_BANDS) {
		return PROCAREA_REWARD_SHIELD_HIGH_VNUM_BASE + (band - PROCAREA_REWARD_SHIELD_LOW_COUNT);
	}
	return PROCAREA_REWARD_SHIELD_EXT_VNUM_BASE + (band - PROCAREA_REWARD_LEGACY_BANDS);
}

/** true se vnum e' un prototipo premio Dimensione Effimera (65100–65559). */
[[nodiscard]] inline bool procarea_is_reward_vnum(int vnum) {
	return vnum >= PROCAREA_REWARD_SHIELD_VNUM_BASE &&
		   vnum <= PROCAREA_REWARD_VNUM_LAST;
}

/** Runtime: flag ITEM2_PROCAREA_REWARD o vnum prototipo premio (65100–65559). */
[[nodiscard]] bool procarea_obj_is_reward(const struct obj_data* obj);

enum class ProcRewardWeaponDamage : int {
	Slash = 0,
	Pierce = 1,
	Blunt = 2,
};

enum class ProcRewardGearSlot : int {
	Light = 0,
	Finger,
	Neck,
	Body,
	Head,
	Legs,
	Feet,
	Hands,
	Arms,
	About,
	Waist,
	Wrist,
	Wield,
	Hold,
	Ear,
	Eyes,
	Count = 16,
};

/** Preferisci sempre il corpo PG reale (non ACT_POLYSELF) per prefs/contatori. */
[[nodiscard]] char_data* procarea_real_pc(char_data* ch);
[[nodiscard]] const char_data* procarea_real_pc(const char_data* ch);
/** Come get_char(name), ma se il match e' un poly restituisce desc->original. */
[[nodiscard]] char_data* procarea_get_pc_by_name(const char* name);

/** Vnum prototipo premio gear per slot, banda (0-19) e sotto-variante (lato doppio o tipo danno). */
long procarea_reward_gear_vnum(ProcRewardGearSlot slot, int band, int sub_variant = 0);

/** Premio equip "come una dimensione effimera solo" per le quest fisse (vedi
 *  procarea_internal::mint_quest_reward). nullptr se non riesce. */
struct obj_data* procarea_mint_quest_reward(struct char_data* ch, int qtype, int band_malus = 0, const char* reward_name = nullptr);

/** Roll bonus/proc su copia runtime di un'arma premio (band effettiva >= 14: slay e cause). */
void procarea_roll_reward_weapon(struct obj_data* obj, int template_band,
								 bool instance_has_ranger = false);

ACTION_FUNC(do_antro);
ACTION_FUNC(do_assolda);
ACTION_FUNC(do_topinstances);
ROOMSPECIAL_FUNC(procarea_portal);
ROOMSPECIAL_FUNC(procarea_boss_exit);
ROOMSPECIAL_FUNC(procarea_treasure);
ROOMSPECIAL_FUNC(procarea_t1_portal);
ROOMSPECIAL_FUNC(procarea_t1_exit);
ROOMSPECIAL_FUNC(procarea_entrance);

bool procarea_try_crystal_touch(struct char_data* ch, const char* arg);
void procarea_send_crystal_entry_spacing(char_data* ch);
void procarea_send_crystal_entrance_brief(struct char_data* ch);
void procarea_tick_crystal_timeouts();
void procarea_abort_pending_crystal(int instance_id);

long procarea_vnum_to_instance(long vnum);
bool procarea_is_generated_room(long vnum);
/** Bonus % al primo tiro dispel magic sui custodi, dal cristallo dell'istanza.
 *  0 fuori istanza, a cristallo in attesa, sui PG e sulle scorte. */
[[nodiscard]] int procarea_dispel_chance_bonus(const char_data* victim);
/** Aggiorna last_activity (e timer clear) per l'istanza che contiene vnum. */
void procarea_touch_instance_activity(long vnum);
/** In istanza: wear libero su ogni slot se, messo obj in pos, l'equip del PG non
 *  vale oltre 75 punti piu' di quello del suo primo ingresso (entrambi misurati
 *  sul PG reale, con gli edit e senza spell).
 *  Se nega, manda il messaggio al PG. Fuori istanza ritorna sempre true. */
bool procarea_instance_wear_slot_allowed(char_data* ch, struct obj_data* obj, int pos);
/** Da chiamare prima che il poly sposti l'equip del PG nell'inventario della forma. */
void procarea_note_pre_poly_gear(char_data* pc);
void procarea_on_mob_death(struct char_data* victim);
/** Tick AI scorta solitaria. true se ha consumato il pulse. */
bool procarea_hireling_activity(char_data* ch);
/** true se ch e' una scorta runtime della Dimensione Effimera. */
[[nodiscard]] bool procarea_is_hireling_mob(const char_data* ch);
/** Achievement: morte PG in stanza procarea generata. */
void procarea_achievement_on_pc_death(struct char_data* victim);
/** Achievement: kill procarea al death blow (killer PG; commandp = ProcMobKind). */
void procarea_achievement_on_mob_kill(struct char_data* killer, int proc_mob_kind);
/** Vnum logico 65000+; mob runtime con nr==-1 lo conserva in generic. */
int procarea_mob_iVNum(const char_data* mob);
void procarea_maybe_destroy(long instance_id);
void procarea_tick_cleanup();

bool procarea_try_pull_fountain(struct char_data* ch, const char* arg);
bool procarea_try_push_fountain(struct char_data* ch, const char* arg);
bool procarea_try_enter_nebbia(struct char_data* ch, const char* arg);
/** Sentiero solitario: touch fontana → entra nel vortice (vortice effimero). */
bool procarea_try_touch_solo_fountain(struct char_data* ch, const char* arg);
bool procarea_try_enter_vortice(struct char_data* ch, const char* arg);
/** Piazza 3001: enter fontana → Tempio di DarkStar (3014). */
bool procarea_try_enter_fontana(struct char_data* ch, const char* arg);

/** Spezza last_area e aggiunge zona #372 Dimensione Effimera (solo codice, senza myst.zon). */
void procarea_boot_zone();

/** Crea al boot il Tempio di DarkStar (3014) e l'uscita verso la piazza fontana. */
void procarea_boot_darkstar_temple();

/** Scrive in objects/ i prototipi premio (65100+) prima dell'indicizzazione oggetti. */
void procarea_boot_reward_shields();

/** Scrive in objects/ i prototipi gear premio (65106+) prima dell'indicizzazione oggetti. */
void procarea_boot_reward_gear();

/** Sposta il corpo PG dal dungeon effimero al tempio DarkStar (3014). */
void procarea_relocate_pc_corpse_to_temple(struct char_data* ch, struct obj_data* corpse);

/** pray DarkStar aiuto: in dimensione → tempio; fuori con istanza attiva → ingresso. */
bool procarea_try_darkstar_aid(struct char_data* ch, const char* prayer);

/** Secondi che mancano prima di poter richiedere di nuovo l'aiuto di DarkStar (0 = disponibile). */
int procarea_darkstar_aid_cooldown_seconds(struct char_data* ch);

/** pray DarkStar tempio: dalla piazza al tempio, solo senza istanza attiva (solo/gruppo). */
bool procarea_try_darkstar_temple_visit(struct char_data* ch, const char* prayer);

/** Login al tempio DarkStar dopo morte in dimensione: ripristina hometown salvata. */
void procarea_fixup_pc_hometown_after_temple_login(struct char_data* ch);

} // namespace Alarmud
#endif // __PROCAREA_HPP
