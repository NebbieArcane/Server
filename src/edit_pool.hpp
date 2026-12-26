/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef SRC_EDIT_POOL_HPP_
#define SRC_EDIT_POOL_HPP_

#include "structs.hpp"
#include "autoenums.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace Alarmud {

/** Massimali listino edits (per personaggio), unita' raw come APPLY sull'eq. */
inline constexpr int kEditPoolMaxHit = 100;
inline constexpr int kEditPoolMaxMana = 150;
inline constexpr int kEditPoolMaxMove = 100;
inline constexpr int kEditPoolMaxHitRegen = 50;
inline constexpr int kEditPoolMaxManaRegen = 50;
inline constexpr int kEditPoolMaxMoveRegen = 50;

[[nodiscard]] bool edit_pool_is_pool_apply(int location) noexcept;

/** true se location e' un APPLY pool migrato sul PG (hit/mana/move/regen/spellfail). */
[[nodiscard]] bool edit_pool_location_blocked_on_eq(int location) noexcept;

/**
 * Delta vs prototipo (solo APPLY pool). Proto nullptr → tutto conta come edit.
 * Esclusi premi procarea (65100–65329): bonus rolled al drop, non edit pool.
 */
void edit_pool_accumulate_obj_delta(const struct obj_data* obj,
									const struct obj_data* proto,
									struct char_edit_pool_data* add);

/**
 * Porta gli APPLY pool dell'oggetto ai valori del prototipo: toglie l'extra
 * editato (gia' accreditato a parte) e lascia HIT/MANA/MOVE/regen/SPELLFAIL di
 * base, poi rimette i dust_* (spellfail come APPLY negativo).
 * Proto nullptr → azzera solo i pool apply (legacy).
 */
bool edit_pool_strip_obj(struct obj_data* obj, const struct obj_data* proto);

/** Esito dello strip-only delle resistenze editabili su un oggetto. */
struct EditPoolResistStripResult {
	unsigned removed_immune = 0;
	unsigned removed_m_immune = 0;
	bool pool_restored = false;

	[[nodiscard]] bool stripped() const noexcept {
		return removed_immune != 0u || removed_m_immune != 0u;
	}
};

/**
 * Strip-only delle resistenze editabili (APPLY_IMMUNE/APPLY_M_IMMUNE oltre il
 * prototipo) su un singolo oggetto, senza accreditare nulla nel pool del PG.
 * Esclude simboli del clan e premi procarea; preserva bit del prototipo, bit
 * non editabili e polveri (dust_*). Se proto e' nullptr non tocca nulla.
 */
EditPoolResistStripResult edit_pool_strip_obj_resists(
	struct obj_data* obj, const struct obj_data* proto);

/**
 * Carica una copia temporanea del prototipo (base vnum, come la migrazione
 * pool: char_vnum, poi vnum, esclusi i 34k). nullptr se non risolvibile.
 * Il chiamante deve fare extract_obj sulla copia.
 */
[[nodiscard]] struct obj_data* edit_pool_load_proto_tmp(const struct obj_data* obj);

/**
 * Polvere achievement su APPLY pool: flag DUSTED, incrementa dust_*,
 * persist instance se il pezzo e' da edit pool e non ne ha una.
 */
void edit_pool_note_player_dust(struct obj_data* obj, struct char_data* ch,
								 int location, int bonus);

/**
 * Imposta un contatore polvere (valore assoluto >= 0) e allinea l'APPLY.
 * SPELLFAIL: n e' il bonus (sull'eq modifier -= n), come use.
 */
bool edit_pool_dust_set_absolute(struct obj_data* obj, int location, int value);

/** Azzera tutti i dust_*, toglie DUSTED, toglie gli APPLY corrispondenti. */
void edit_pool_dust_clear(struct obj_data* obj);

/**
 * Se DUSTED e dust_* ancora 0, copia il delta pool vs proto nei contatori
 * (osave dopo reboot, o flag staff). No-op se gia' tracciato.
 */
void edit_pool_maybe_capture_dust(struct obj_data* obj);

/**
 * Heal una tantum: istanze gia' strippate a APPLY_NONE ripristinano i pool
 * apply del base_vnum. Idempotente (event edit_pool_proto_restore).
 */
void edit_pool_heal_proto_pool_affects();

/**
 * Applica somma grezza ai campi edit/overedit rispettando i cap listino.
 * Non tocca `migrated`.
 */
void edit_pool_credit_raw(struct char_edit_pool_data* pool, int hit, int mana,
						  int move, int hit_regen, int mana_regen, int move_regen);

/** Campi del listino edit sul PG (comando editpool). */
enum class EditPoolField {
	Hp,
	Mana,
	Move,
	HpRegen,
	ManaRegen,
	MoveRegen,
	Spellfail,
	DispelBonus
	/* Resistenze: valori kEditPoolResistFieldBase + indice in
	 * kEditPoolResistTypes (vedi edit_pool_resist_field). Non hanno un
	 * enumeratore: gli switch esistenti li ignorano. */
};

/** Tipo di resistenza comprabile con editpool (una riga listino resist_*). */
struct EditPoolResistType {
	unsigned bit;            /* IMM_* */
	std::string_view token;  /* campo editpool: <token>, res_<token>, resist_<token> */
	std::string_view field;  /* nome nei messaggi/log (res_<token>) */
	std::string_view code;   /* codice listino (resist_<token>) */
	std::string_view label;  /* nome italiano (edits; non usa immunity_names) */
	std::string_view label_en; /* nome inglese (edits; non usa immunity_names) */
};

/** Tutti i tipi IMM_*: in vendita solo quelli con riga listino on_pc+enabled. */
inline constexpr std::array<EditPoolResistType, 21> kEditPoolResistTypes {{
	{IMM_FIRE, "fire", "res_fire", "resist_fire", "FUOCO", "FIRE"},
	{IMM_COLD, "cold", "res_cold", "resist_cold", "FREDDO", "COLD"},
	{IMM_ELEC, "elec", "res_elec", "resist_elec", "FULMINE", "LIGHTNING"},
	{IMM_ENERGY, "energy", "res_energy", "resist_energy", "FORZA", "FORCE"},
	{IMM_BLUNT, "blunt", "res_blunt", "resist_blunt", "IMPATTO", "BLUDGEONING"},
	{IMM_PIERCE, "pierce", "res_pierce", "resist_pierce", "PUNTA", "PIERCING"},
	{IMM_SLASH, "slash", "res_slash", "resist_slash", "TAGLIO", "SLASHING"},
	{IMM_ACID, "acid", "res_acid", "resist_acid", "ACIDO", "ACID"},
	{IMM_POISON, "poison", "res_poison", "resist_poison", "VELENO", "POISON"},
	{IMM_DRAIN, "drain", "res_drain", "resist_drain", "NECROTICO", "NECROTIC"},
	{IMM_SLEEP, "sleep", "res_sleep", "resist_sleep", "SONNO", "SLEEP"},
	{IMM_CHARM, "charm", "res_charm", "resist_charm", "CHARME", "CHARM"},
	{IMM_HOLD, "hold", "res_hold", "resist_hold", "PARALISI", "HOLD"},
	{IMM_NONMAG, "nonmag", "res_nonmag", "resist_nonmag", "ARMI-NON-MAGICHE", "NON-MAGIC"},
	{IMM_PLUS1, "plus1", "res_plus1", "resist_plus1", "ARMI+1", "+1"},
	{IMM_PLUS2, "plus2", "res_plus2", "resist_plus2", "ARMI+2", "+2"},
	{IMM_PLUS3, "plus3", "res_plus3", "resist_plus3", "ARMI+3", "+3"},
	{IMM_PLUS4, "plus4", "res_plus4", "resist_plus4", "ARMI+4", "+4"},
	{IMM_RADIANT, "radiant", "res_radiant", "resist_radiant", "RADIANTE", "RADIANT"},
	{IMM_PSYCHIC, "psychic", "res_psychic", "resist_psychic", "PSICHICO", "PSYCHIC"},
	{IMM_THUNDER, "thunder", "res_thunder", "resist_thunder", "TUONO", "THUNDER"},
}};

[[nodiscard]] inline const char* edit_pool_resist_display_label(
	const EditPoolResistType& rt, bool italian,
	bool short_en_phys = false) noexcept {
	if(italian) {
		return rt.label.data();
	}
	/* Eccezione account EN: token corti come i campi editpool (blunt/pierce/slash). */
	if(short_en_phys) {
		if(rt.bit == IMM_BLUNT) {
			return "BLUNT";
		}
		if(rt.bit == IMM_PIERCE) {
			return "PIERCE";
		}
		if(rt.bit == IMM_SLASH) {
			return "SLASH";
		}
	}
	return rt.label_en.data();
}

inline constexpr int kEditPoolResistFieldBase = 100;

/** Cap hard su edit_* (motore / strip): 50, o 100 drain/poison/charm.
 *  Listino tipico: cap_pc=50; drain/poison/charm usano anche over_cap=50
 *  (effettivo fino a 100 = edit + over). */
[[nodiscard]] inline constexpr int edit_pool_resist_pc_cap(unsigned bit) {
	return (bit & (IMM_DRAIN | IMM_POISON | IMM_CHARM)) != 0u ? 100 : 50;
}

/** Overedit drain/poison/charm: si paga come un edit normale (xp, rune o
 *  misto). Tutti gli altri overedit restano a costo fisso xp + rune + oro. */
[[nodiscard]] inline constexpr bool edit_pool_over_is_flexible(unsigned bit) {
	return (bit & (IMM_DRAIN | IMM_POISON | IMM_CHARM)) != 0u;
}

/** Tipi non editabili sul PG: plus1..4 sono binari (0 o 100), sleep e nonmag
 *  non sono in vendita. Esclusi da editpool (show, acquisto, cap 0). */
inline constexpr unsigned long kEditPoolResistNotEditable =
	IMM_SLEEP | IMM_NONMAG | IMM_PLUS1 | IMM_PLUS2 | IMM_PLUS3 | IMM_PLUS4;

[[nodiscard]] inline constexpr bool edit_pool_resist_editable(const EditPoolResistType& rt) {
	return (rt.bit & kEditPoolResistNotEditable) == 0u;
}

/**
 * Se edit supera cap_pc e c'e' over_cap, sposta l'eccesso in over
 * (es. strip che ha scritto 100 in edit → 50+50). Idempotente.
 */
void edit_pool_normalize_resist_edit_over(int& edit, int& over, unsigned bit);

/** Campo editpool del tipo kEditPoolResistTypes[type_idx]. */
[[nodiscard]] EditPoolField edit_pool_resist_field(std::size_t type_idx);

/** Tipo resistenza del campo, nullptr se il campo non e' una resistenza. */
[[nodiscard]] const EditPoolResistType* edit_pool_resist_type(EditPoolField field);

/** Come edit_pool_over_is_flexible(bit), per campo editpool:
 *  false se il campo non e' una resistenza. */
[[nodiscard]] inline bool edit_pool_over_is_flexible(EditPoolField field) {
	const EditPoolResistType* rt = edit_pool_resist_type(field);
	return rt != nullptr && edit_pool_over_is_flexible(rt->bit);
}

/** Slot in resistance[]/edit_resistance[] per un bit IMM_*, -1 se non valido. */
[[nodiscard]] int edit_pool_resist_slot(unsigned bit);

/** true se il tipo e' in vendita sul PG (riga listino on_pc + enabled). */
[[nodiscard]] bool edit_pool_resist_on_sale(const EditPoolResistType& rt);

[[nodiscard]] int edit_pool_field_cap(EditPoolField field);

/**
 * Costo listino edit pool (xp, rune) per units unita' di field, come
 * l'anteprima di editpool: listino x1.5 artifact x mult classi;
 * xp diviso per n_classes, rune per eccesso. n_classes < 1 -> 1.
 * Definita in act.wizard.cpp.
 */
[[nodiscard]] std::pair<long, int> editpool_cost_for_units_n(EditPoolField field,
															 int units,
															 int n_classes);

/**
 * Imposta il valore attivo (0..cap). Non tocca overedit_*.
 * Restituisce false se ch null. Spellfail vive su char_data, non sul pool .dat.
 */
bool edit_pool_set_absolute(struct char_data* ch, EditPoolField field, int value);

/**
 * Somma delta: positivo usa credit (overflow → overedit); negativo toglie
 * prima da edit_* poi da overedit_*.
 */
bool edit_pool_add_delta(struct char_data* ch, EditPoolField field, int delta);

/** Persiste edit_pool su character_stats (MySQL). Online o offline via toon. */
bool edit_pool_persist_char(struct char_data* ch);

/**
 * Persiste una sola resistenza editpool (edit_value/overedit_value) su
 * character_resistance.
 * Riga cancellata se edit e over sono entrambi a 0.
 */
bool edit_pool_persist_resistance(struct char_data* ch, unsigned bit);

/**
 * Dopo modifica pool: affect_total + clamp hit/mana/move correnti ai nuovi max.
 */
void edit_pool_apply_to_char(struct char_data* ch);

/**
 * Migrazione automatica EQ→PG per un personaggio online (dopo load inventorio).
 * Solo oggetti in range edit (34k) o con db_instance_id, proprietario (pers_on),
 * esclusi simboli del clan (ITEM_CLAN_SYMBOL / vnum in lista). Idempotente se edit_pool.migrated != 0.
 */
void edit_pool_migrate_char(struct char_data* ch);

/**
 * Boot: per ogni object_instance attiva, somma delta pool all'owner, strip affect,
 * aggiorna character_stats (crea stub se manca la riga). Poi marca migrated.
 */
void edit_pool_boot_migrate();

/**
 * Strip edit resistenze (APPLY_IMMUNE/M_IMMUNE oltre il prototipo, no SUSC)
 * dagli oggetti dei PG verso character_resistance. apply=false: simulazione.
 * apply=true rifiuta se un owner e' online o un'istanza e' in memoria.
 */
void edit_pool_strip_resist(struct char_data* ch, bool apply);

/** Resistenze non si editano piu' sugli oggetti (vanno sul PG via editpool). */
[[nodiscard]] inline constexpr bool edit_pool_resist_blocked_on_eq(int location) {
	return location == APPLY_IMMUNE || location == APPLY_M_IMMUNE;
}

/** Snapshot tag: "hit=20/0 ... vr=0/0 sf=0/0 db=0" (edit/over). */
std::string edit_pool_format_snapshot(const struct char_edit_pool_data& pool,
									  sh_int edit_sf = 0, sh_int over_sf = 0,
									  sh_int over_dispel = 0);
std::string edit_pool_format_snapshot(const struct char_data& ch);

/** "before ...; after ...". */
std::string edit_pool_format_before_after(const struct char_edit_pool_data& before,
										  const struct char_edit_pool_data& after,
										  sh_int before_sf = 0, sh_int before_over_sf = 0,
										  sh_int after_sf = 0, sh_int after_over_sf = 0,
										  sh_int before_over_dispel = 0,
										  sh_int after_over_dispel = 0);
std::string edit_pool_format_before_after(const struct char_edit_pool_data& before,
										  sh_int before_sf, sh_int before_over_sf,
										  const struct char_data& after,
										  sh_int before_over_dispel = 0);

/**
 * Appende una riga edit_pool_event. Errori solo in mudlog(LOG_SYSERR):
 * non solleva e non fa fallire il caller. toon_id==0 -> no-op.
 * actor, se un PC con nome, riempie actor_*; altrimenti system_actor.
 */
void edit_pool_log_event(unsigned long long toon_id, const char* toon_name,
						 struct char_data* actor, const char* system_actor,
						 const char* kind, const char* note, const char* detail);

/** Come edit_pool_log_event, risolve toon_id dal nome del target. */
void edit_pool_log_char(struct char_data* target, struct char_data* actor,
						const char* system_actor, const char* kind,
						const char* note, const char* detail);

} // namespace Alarmud

#endif /* SRC_EDIT_POOL_HPP_ */
