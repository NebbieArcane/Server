/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* object_instance.hpp - persistenza eq editato in MySQL (no vnum 34k).
 * See docs/object-instance-plan.md.
 * */
#ifndef SRC_OBJECT_INSTANCE_HPP_
#define SRC_OBJECT_INSTANCE_HPP_

#include "config.hpp"
#include "flags.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace odb {
class database;
}

namespace Alarmud {

/** Valori `object_instance.source` (MySQL). */
inline constexpr const char* kObjInstSourceProcareaLoot = "procarea_loot";
inline constexpr const char* kObjInstSourceGodEdit = "god_edit";
inline constexpr const char* kObjInstSourceClanSymbol = "clan_symbol";
inline constexpr const char* kObjInstEventPlayerDust = "player_dust";

struct obj_data;
struct obj_affected_type;
struct char_data;

/**
 * Limiti stringhe allineati a object_instance MySQL (varchar).
 * Usati anche da osave su file, cosi' un pezzo troppo lungo non passa
 * in silenzio e poi fallisce al primo persist DB.
 */
inline constexpr std::size_t kObjInstMaxName = 128;
inline constexpr std::size_t kObjInstMaxShort = 128;
inline constexpr std::size_t kObjInstMaxDesc = 256;
inline constexpr std::size_t kObjInstMaxAction = 256;

/**
 * Suffisso description edit (EditAffectBroker rinomina / portale):
 * se il testo non dice gia' dove sta l'oggetto.
 */
inline constexpr const char* kObjEditGroundSuffix = " e' qui per terra.";

/**
 * Description finale unica (Soraya rinomina + portale):
 * maiuscola sulla prima lettera visibile; se non finisce con .!? e non
 * indica gia' il luogo, appende kObjEditGroundSuffix.
 * body puo' contenere $c; se plain e' vuoto si ricava togliendo i colori.
 */
[[nodiscard]] std::string object_edit_finalize_description(
	const std::string& body, std::string_view plain = {});

/** Keywords (name) ammesse: solo lettere ASCII (a-z, A-Z), cifre (0-9) e spazi.
 * Condiviso tra Soraya (rinomina) e portale. */
[[nodiscard]] bool object_edit_keywords_valid_chars(std::string_view in);

/**
 * Controlla name / short / description / action vs limiti persistenza.
 * true = ok. Se ch != nullptr, send_to_char del messaggio di errore.
 * out_err opzionale: testo senza $c (per log / broker).
 */
[[nodiscard]] bool object_instance_check_string_limits(const obj_data* obj,
													  char_data* ch = nullptr,
													  std::string* out_err = nullptr);

/**
 * Edit / object_instance: non devono saturare il contatore del prototipo
 * usato dai reset di zona (O/P/E/G). Idempotente.
 * Rilascia lo slot in obj_index[rnum_to_release] (default: item_number
 * corrente); non tocca obj_count. Aggiorna obj_count_edit / clan_symbol.
 */
void object_exclude_from_zone_limit(obj_data* obj, int rnum_to_release = -2);

/** true se l'oggetto e' escluso dal conteggio limited/zona. */
[[nodiscard]] bool object_is_zone_limit_exempt(const obj_data* obj) noexcept;

/**
 * true se il prototipo di origine (base_vnum / vnum mondo) ha ITEM2_VAULT
 * e quindi puo' andare in cassetta. Non guarda i flag dell'istanza live.
 */
[[nodiscard]] bool obj_vault_allowed(const obj_data* obj);

/** Estrae owner da keyword EDnome (senza il prefisso ED). Vuoto se assente. */
std::string object_instance_extract_ed_owner(const char* keywords);

/** Rimuove token EDxxx dalle keyword. */
std::string object_instance_strip_ed_tokens(const char* keywords);

/** Totali edit combat di un PG (tetti in edit_caps.hpp). */
struct ObjInstCombatTotals {
	long long hr{};
	long long dam{};
	long long sp{};
};

#if USE_MYSQL
/** Prototipo mondo da usare come base_vnum (char_vnum / non-34k). 0 se sconosciuto. */
int object_instance_resolve_base_vnum(const obj_data* obj);

/**
 * Crea o aggiorna object_instance (+ affect + extradesc) da obj.
 * actor = wiz/PG che salva (created/updated_by). owner da personal_owner / ED / PERSONAL.
 * write_event: true per osave/personalize; false per sync inventorio (no flood audit).
 * system_actor: etichetta audit se actor e' null (es. "boot" per migrazione al boot).
 * Non aggiorna istanze soft-deleted: ne crea una nuova.
 */
unsigned long long object_instance_persist(obj_data* obj, int base_vnum,
										   unsigned long long update_id = 0,
										   char_data* actor = nullptr,
										   bool write_event = true,
										   const char* system_actor = nullptr);

/** Diff ricco per object_instance_event.detail (stesso formato di persist).
 *  instance_id 0 = snapshot create. Va chiamato PRIMA di aggiornare il DB.
 */
std::string object_instance_history_detail(const obj_data* obj, int base_vnum,
										   unsigned long long instance_id);

/** Overlay stats/affect/name/extradesc da object_instance su obj gia' read_object(base).
 *  Le E del proto vengono sempre sostituite da quelle in DB (anche lista vuota).
 */
bool object_instance_apply(obj_data* obj, unsigned long long instance_id);

/** UPDATE istanza da obj live (path espliciti: odust, edit_pool strip, …).
 *  Non usato al rent: verita' possesso = inventorio PG. */
bool object_instance_sync(obj_data* obj, char_data* actor = nullptr);

/** read_object(base) + apply; caller fa obj_to_char / extract. nullptr se manca/deleted. */
obj_data* object_instance_materialize(unsigned long long instance_id);

/**
 * Ricostruisce lo stato al primo evento create (osave db procarea iniziale).
 * Per stat procarea: baseline modifiche staff. Caller deve extract_obj().
 */
obj_data* object_instance_materialize_create_baseline(unsigned long long instance_id);

/**
 * Riscrive (o crea) l'evento create dell'istanza con lo snapshot attuale di obj
 * (affect/flags/cost). Usato dopo recupero malus listino a 2x + PAID_MALUS,
 * cosi' i delta futuri non ripagano il malus tolto. false se MySQL/id assenti.
 */
[[nodiscard]] bool object_instance_rebase_create_baseline(
	struct obj_data* obj, const char* system_actor = "edit_portal_paid_malus");

/**
 * Baseline per delta edit / listino / tetti (stesso contratto di EditAffectBroker):
 * - PAID_MALUS + instance: create-baseline (post-recupero malus)
 * - premio + instance: create-baseline (rolled al primo persist)
 * - premio senza instance: affect vivi come baseline sospesa (niente DB)
 * - altrimenti: prototipo mondo
 * Caller: extract_obj().
 */
[[nodiscard]] obj_data* object_edit_load_baseline(const obj_data* obj);

/**
 * Elenco wiz. deleted_list=false: attivi (numeri densi 1..N);
 * deleted_list=true: soft-deleted (1..M).
 * filter vuoto=tutti (una query sola); numerico=numero lista; altrimenti
 * substring short/name/owner (filtrata in SQL).
 */
void object_instance_show_list(char_data* ch, const char* filter,
							   bool deleted_list = false);

/**
 * Totali edit di un PG: pool attivo + over (character_stats) e delta
 * affects vs prototipo (base_vnum) sulle object_instance attive di cui e'
 * owner (no clan_symbol). Vista staff (show edits).
 * Con with_list: aggiunge l'elenco pezzi con [delta]/[trasferimento]/ARTIFACT.
 */
void object_instance_show_edit_totals(char_data* ch, const char* name,
									  bool with_list = false);

/**
 * Riepilogo listino del proprio PG (comando player edits): pool + cap eq,
 * senza Over/Warn. Se poly, usa il personaggio originale.
 * Con with_list: aggiunge l'elenco pezzi con [delta]/[trasferimento]/ARTIFACT.
 */
void object_instance_show_own_edits(char_data* ch, bool with_list = false);

/**
 * Somma delta edit HR / DAM / SP del PG (HITNDAM→hr+dam, HITNSP→hr+sp), come
 * show edits: netto vs baseline, quindi [delta] + [trasferimento].
 * false se MySQL assente; out azzerato. Usare via edit_cap_owner_combat_totals.
 */
[[nodiscard]] bool object_instance_owner_combat_totals(const char* owner_name,
													   ObjInstCombatTotals& out);

/**
 * Saldo [trasferimento] dell'istanza per la location indicata: event di
 * trasferimento ADD / REMOVE in ordine cronologico, senza mai passare lo zero
 * (edit_cap_transfer_step). AC: valori negativi. 0 se assente o non MySQL.
 */
[[nodiscard]] long object_instance_sum_broker_delta(unsigned long long instance_id,
													int location);

/** Storico event (create/update/delete) per PK interno. */
void object_instance_show_history(char_data* ch, unsigned long long instance_id);

/**
 * Risolve un'istanza: numero di lista (denso nella lista scelta) oppure substring
 * short/name/owner. 0 = nessuna / ambigua (messaggi gia' inviati a ch se ch != nullptr).
 * Restituisce il PK MySQL stabile.
 */
unsigned long long object_instance_resolve_id(char_data* ch, const char* filter,
											 bool deleted_list = false);

/**
 * Soft-delete: marca deleted, tiene affect+event, aggiunge event "delete",
 * azzera instance_id in inventori e db_instance_id online.
 */
bool object_instance_delete(unsigned long long instance_id, char_data* actor = nullptr);

/**
 * Appende un object_instance_event (transazione propria).
 * system_actor usato se actor e' null (es. "edit_pool_boot").
 */
bool object_instance_append_event(unsigned long long instance_id, const char* kind,
								  const char* note = nullptr,
								  const char* detail = nullptr,
								  const char* system_actor = nullptr,
								  char_data* actor = nullptr);

/** Come append_event ma dentro una transazione ODB gia' aperta. */
void object_instance_append_event_tx(odb::database* db, unsigned long long instance_id,
									 const char* kind, const char* note = nullptr,
									 const char* detail = nullptr,
									 const char* system_actor = nullptr,
									 char_data* actor = nullptr);

/**
 * Broker transfer: persist A+B + eventi broker_transfer + broker_xfer_applied
 * in un'unica transazione ODB. Gli obj devono gia' essere mutati in memoria.
 * note di applied = xfer_id (chiave di riconciliazione). false = nulla committed.
 *
 * b_create_baseline_affects: se B non ha ancora instance (es. premio procarea),
 * create-event usa questi affect (stato pre-transfer / rolled) e poi aggiorna
 * al post-transfer nella stessa TX. nullptr = create/update normali da obj_b.
 */
bool object_instance_broker_transfer_commit(
	obj_data* obj_a, obj_data* obj_b, char_data* actor, const char* note_a,
	const char* note_b, const char* detail, const char* xfer_id,
	const obj_affected_type* b_create_baseline_affects = nullptr);

/** Marca broker_xfer_done (stesso xfer_id in note) sull'istanza B. */
bool object_instance_broker_transfer_mark_done(unsigned long long inst_b,
											   const char* xfer_id, const char* detail,
											   char_data* actor = nullptr,
											   const char* system_actor = nullptr);

/**
 * Chiude transfer applied senza done: addebita payment_xp e scrive done.
 * Online: XP persistito prima di done, con restore se done fallisce.
 * Offline: XP + done nella stessa TX (niente doppio addebito).
 * actor_name nullptr = tutti; altrimenti solo quel PG (case-insensitive).
 * notify_player: avvisa il PG online (false nel path transfer appena committed).
 * Ritorna quanti transfer sono stati chiusi.
 */
unsigned object_instance_broker_reconcile(const char* actor_name = nullptr,
										  bool notify_player = true);

/**
 * Rimborso pieno dei trasferimenti broker di resistenze (location 26/28, no
 * susc) all'actor che ha pagato payment_xp. apply=false: simulazione.
 * Idempotente: un evento broker_refund (note=xfer_id) per transfer.
 */
void object_instance_broker_resist_refund(char_data* ch, bool apply);

/** Riepilogo per conferma delete (false se id assente o gia' deleted). */
bool object_instance_send_summary(char_data* ch, unsigned long long instance_id);

/** where db: online + inventori MySQL con quel instance_id (PK). */
void object_instance_where(char_data* ch, unsigned long long instance_id);

/** Ultimo event (at DESC) per istanza; scrive su buf. false se nessuno. */
bool object_instance_latest_event_line(unsigned long long instance_id, char* buf,
									   size_t buflen);

/**
 * Numero denso nella lista attiva (1..N) per PK; 0 se manca o e' soft-deleted.
 */
unsigned object_instance_active_list_num(unsigned long long instance_id);

/**
 * Numero denso nella lista cancelled (1..M) per PK; 0 se manca o e' attiva.
 */
unsigned object_instance_deleted_list_num(unsigned long long instance_id);

/**
 * Boot: migra objects/<N> 34k con #header base fuori range, presente in mondo,
 * e token ED* (proprietario). Senza ED* non e' un edit: resta in objects/.
 * Crea/riusa object_instance (legacy_edit_vnum), legacyimport dei PG non migrati
 * che ancora tengono N, aggiorna inventari MySQL, sposta il file in
 * deleted/objects/ se non restano ref.
 */
void object_instance_boot_migrate();

/**
 * Boot: ripara object_instance container con weight < peso prototipo e senza
 * evento update di cambio peso (bug sync guscio-contenuto). Idempotente.
 */
void object_instance_heal_container_weights();

/**
 * Istanza attiva con legacy_edit_vnum = edit_vnum. 0 se assente.
 * out_base_vnum opzionale.
 */
unsigned long long object_instance_find_by_legacy_edit(unsigned edit_vnum,
													  unsigned* out_base_vnum = nullptr);

/**
 * Carica da inventorio/rent: instance_id, oppure 34k→legacy instance,
 * altrimenti read_object(vnum). nullptr se impossibile.
 * Se db_instance_id != 0 applica object_instance; il caller puo' poi
 * overlay-are values/flags/affect dal rent (rent vince; clan symbol no).
 */
obj_data* object_instance_load_stored(int item_number,
									  unsigned long long instance_id = 0);

/**
 * Normalizza vnum inventorio/rent per scrittura MySQL: 34k → base + instance_id
 * se esiste object_instance (legacy_edit_vnum). true se ha modificato qualcosa.
 */
bool object_instance_normalize_stored(unsigned* item_number,
									  unsigned long long* instance_id);
#else
inline int object_instance_resolve_base_vnum(const obj_data*) {
	return 0;
}
inline unsigned long long object_instance_persist(obj_data*, int, unsigned long long = 0,
												 char_data* = nullptr, bool = true,
												 const char* = nullptr) {
	return 0;
}
inline bool object_instance_apply(obj_data*, unsigned long long) {
	return false;
}
inline bool object_instance_sync(obj_data*, char_data* = nullptr) {
	return false;
}
inline obj_data* object_instance_materialize(unsigned long long) {
	return nullptr;
}
inline obj_data* object_instance_materialize_create_baseline(unsigned long long) {
	return nullptr;
}
inline bool object_instance_rebase_create_baseline(struct obj_data*,
												   const char* = nullptr) {
	return false;
}
inline obj_data* object_edit_load_baseline(const obj_data*) {
	return nullptr;
}
inline void object_instance_show_list(char_data*, const char*, bool = false) {}
inline void object_instance_show_edit_totals(char_data*, const char*, bool = false) {}
inline void object_instance_show_own_edits(char_data*, bool = false) {}
inline bool object_instance_owner_combat_totals(const char*, ObjInstCombatTotals& out) {
	out = {};
	return false;
}
inline long object_instance_sum_broker_delta(unsigned long long, int) {
	return 0;
}
inline void object_instance_show_history(char_data*, unsigned long long) {}
inline unsigned long long object_instance_resolve_id(char_data*, const char*,
													bool = false) {
	return 0;
}
inline bool object_instance_delete(unsigned long long, char_data* = nullptr) {
	return false;
}
inline bool object_instance_append_event(unsigned long long, const char*,
										 const char* = nullptr,
										 const char* = nullptr,
										 const char* = nullptr,
										 char_data* = nullptr) {
	return false;
}
inline void object_instance_append_event_tx(odb::database*, unsigned long long,
											const char*, const char* = nullptr,
											const char* = nullptr,
											const char* = nullptr,
											char_data* = nullptr) {}
inline bool object_instance_broker_transfer_commit(obj_data*, obj_data*, char_data*,
												   const char*, const char*, const char*,
												   const char*,
												   const obj_affected_type* = nullptr) {
	return false;
}
inline bool object_instance_broker_transfer_mark_done(unsigned long long, const char*,
													  const char*, char_data* = nullptr,
													  const char* = nullptr) {
	return false;
}
inline unsigned object_instance_broker_reconcile(const char* = nullptr, bool = true) {
	return 0;
}
inline void object_instance_broker_resist_refund(char_data*, bool) {}
inline bool object_instance_send_summary(char_data*, unsigned long long) {
	return false;
}
inline void object_instance_where(char_data*, unsigned long long) {}
inline bool object_instance_latest_event_line(unsigned long long, char*, size_t) {
	return false;
}
inline unsigned object_instance_active_list_num(unsigned long long) {
	return 0;
}
inline unsigned object_instance_deleted_list_num(unsigned long long) {
	return 0;
}
inline void object_instance_boot_migrate() {}
inline void object_instance_heal_container_weights() {}
inline unsigned long long object_instance_find_by_legacy_edit(unsigned,
															 unsigned* = nullptr) {
	return 0;
}
inline bool object_instance_normalize_stored(unsigned*, unsigned long long*) {
	return false;
}
obj_data* object_instance_load_stored(int item_number,
									  unsigned long long instance_id = 0);
#endif

} // namespace Alarmud
#endif
