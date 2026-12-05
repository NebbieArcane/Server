/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef SRC_EDIT_POOL_HPP_
#define SRC_EDIT_POOL_HPP_

#include "structs.hpp"

#include <string>
#include <utility>

namespace Alarmud {

/** Massimali listino edits (per personaggio), unità raw come APPLY sull'eq. */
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
	Spellfail
};

[[nodiscard]] int edit_pool_field_cap(EditPoolField field) noexcept;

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

/** Snapshot tag: "hit=20/0 ... vr=0/0 sf=0/0" (edit/over). */
std::string edit_pool_format_snapshot(const struct char_edit_pool_data& pool,
									  sh_int edit_sf = 0, sh_int over_sf = 0);
std::string edit_pool_format_snapshot(const struct char_data& ch);

/** "before ...; after ...". */
std::string edit_pool_format_before_after(const struct char_edit_pool_data& before,
										  const struct char_edit_pool_data& after,
										  sh_int before_sf = 0, sh_int before_over_sf = 0,
										  sh_int after_sf = 0, sh_int after_over_sf = 0);
std::string edit_pool_format_before_after(const struct char_edit_pool_data& before,
										  sh_int before_sf, sh_int before_over_sf,
										  const struct char_data& after);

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
