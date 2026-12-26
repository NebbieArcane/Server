/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef SRC_EDIT_CAPS_HPP_
#define SRC_EDIT_CAPS_HPP_

/*
 * Tetti edit / trasferimento: unica verita' per edit_listino (stat, oedit),
 * EditAffectBroker, portale e show edits.
 *
 * Per pezzo, [delta] e [trasferimento] hanno budget SEPARATI (stesso limite
 * ciascuno, quindi il pezzo puo' reggere il doppio solo se le due quote
 * coesistono):
 * - DAM+SP:  DAMROLL + SPELLPOWER + HITNDAM + HITNSP  <= 2
 * - Hitroll: HITROLL + HITNDAM + HITNSP               <= 2
 * - Armor:   miglioramento AC                         <= 40
 * - STR/DEX/INT/WIS/CHR: ogni statistica per conto suo <= 3 (CON e' spenta)
 *
 * Per personaggio le due quote si SOMMANO: DAM+SP <= 30, hitroll <= 42.
 *
 * I limiti vengono da edit_listino (cap_obj / cap_pc, override DB inclusi).
 * Da usare solo dal thread di gioco, come edit_listino.
 */

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "object_instance.hpp"

namespace Alarmud {

struct obj_data;

/** STR, DEX, INT, WIS, CHR: l'ordine e' quello di edit_cap_stat_location. */
inline constexpr std::size_t kEditCapStatCount = 5;

struct EditCapLimits {
	int piece_dam_sp = 2;
	int piece_hitroll = 2;
	int piece_armor = 40; /* in punti di miglioramento (40 = -40 AC) */
	std::array<int, kEditCapStatCount> piece_stat {{3, 3, 3, 3, 3}};
	int pc_dam_sp = 30;
	int pc_hitroll = 42;
};

/** Canali combinati; armor in segno "miglioramento" (AC -10 = +10). */
struct EditCapChannels {
	long hr = 0;
	long dam = 0;
	long sp = 0;
	long armor = 0;
	std::array<long, kEditCapStatCount> stat {{0, 0, 0, 0, 0}};

	/** Quota DAM+SP; un canale sotto baseline non compensa l'altro. */
	[[nodiscard]] long dam_sp() const {
		return (dam > 0 ? dam : 0) + (sp > 0 ? sp : 0);
	}
};

/** total = attuale - baseline; transfer = quota broker; delta = resto. */
struct EditCapPieceState {
	EditCapChannels total;
	EditCapChannels transfer;
	EditCapChannels delta;
};

enum class EditCapBudget { Delta, Transfer };
enum class EditCapChannel { DamSp, Hitroll, Armor, Stat };

struct EditCapBreach {
	EditCapBudget budget = EditCapBudget::Delta;
	EditCapChannel channel = EditCapChannel::DamSp;
	int stat_location = 0; /* APPLY_* se channel == Stat */
	long value = 0;        /* come si legge in gioco: negativo per armor */
	int limit = 0;         /* idem */
};

/** Totali edit del personaggio, [delta] + [trasferimento] insieme. */
using ToonCombatTotals = ObjInstCombatTotals;

/** Limiti correnti: edit_listino, con i valori di default come riserva. */
[[nodiscard]] EditCapLimits edit_cap_limits();

/** APPLY_* della statistica idx (0..kEditCapStatCount-1). */
[[nodiscard]] int edit_cap_stat_location(std::size_t idx);

/** true se loc e' una statistica con tetto (CON esclusa). */
[[nodiscard]] bool edit_cap_is_stat_location(int loc);

/** true se loc rientra in uno dei tetti per pezzo gestiti qui. */
[[nodiscard]] bool edit_cap_covers_location(int loc);

/**
 * Baseline per i tetti (object_edit_load_baseline): create per premi procarea
 * con instance e per PAID_MALUS, altrimenti prototipo. Puo' essere nullptr.
 * Il chiamante libera con extract_obj().
 */
[[nodiscard]] struct obj_data* edit_cap_load_baseline(const struct obj_data* obj);

/** Canali combinati a partire dalla somma dei modifier per location. */
[[nodiscard]] EditCapChannels
edit_cap_channels_from(const std::function<long(int)>& mod_of);

/**
 * Canali combinati di un oggetto. Con skip_slot >= 0 lo slot vale replacement
 * (simula un nuovo modifier senza toccare il pezzo).
 */
[[nodiscard]] EditCapChannels edit_cap_channels(const struct obj_data* obj,
												int skip_slot = -1,
												long replacement = 0);

/**
 * Stato del pezzo rispetto alla baseline. La quota broker si somma per canale e
 * si limita a [0, max(0, total)]: rimozioni nette e trasferimenti in uscita non
 * creano ne' quota trasferimento ne' [delta] fittizio.
 * paid_malus: il recupero di un malus di baseline (pagato a parte) non conta.
 */
[[nodiscard]] EditCapPieceState edit_cap_piece_state(const EditCapChannels& current,
													 const EditCapChannels& baseline,
													 unsigned long long instance_id,
													 bool paid_malus);

/** Come sopra da oggetti; baseline nullptr = tutto il pezzo conta come edit. */
[[nodiscard]] EditCapPieceState edit_cap_piece_state(const struct obj_data* obj,
													 const struct obj_data* baseline);

/** Tetti per pezzo superati in un solo budget. */
[[nodiscard]] std::vector<EditCapBreach>
edit_cap_piece_breaches(const EditCapPieceState& state, EditCapBudget budget,
						const EditCapLimits& limits);

/** Tetti per pezzo superati: prima [delta], poi [trasferimento]. */
[[nodiscard]] std::vector<EditCapBreach>
edit_cap_piece_breaches(const EditCapPieceState& state, const EditCapLimits& limits);

/** true se un modifier su loc muove il canale del breach. */
[[nodiscard]] bool edit_cap_breach_touches(const EditCapBreach& breach, int loc);

/** "Damroll/Spellpower", "Hitroll", "Armor", "Forza"... */
[[nodiscard]] const char* edit_cap_breach_label(const EditCapBreach& breach);

/** "[delta]" o "[trasferimento]", come in stat e show edits. */
[[nodiscard]] const char* edit_cap_budget_tag(EditCapBudget budget);

/**
 * Quota broker gia' ricevuta dal pezzo sul canale di loc (>= 0, armor come
 * miglioramento). Serve ad alzare il massimo assoluto selezionabile: il
 * trasferimento non consuma il budget [delta].
 */
[[nodiscard]] long edit_cap_transfer_quota(unsigned long long instance_id, int loc);

/** true se su loc un valore piu' basso e' un miglioramento (AC, spellfail, saving). */
[[nodiscard]] bool edit_cap_lower_is_better(int loc) noexcept;

/**
 * Un passo del saldo [trasferimento] di un pezzo, da applicare agli event in
 * ordine cronologico. broker_delta ha lo stesso segno su ADD e REMOVE (negativo
 * per AC): ADD lo somma, REMOVE lo sottrae.
 * Il saldo non passa mai lo zero: cedere via Soraya un [delta] proprio non crea
 * un debito che mangerebbe i trasferimenti ricevuti dopo.
 * Sui bitfield (resistenze, spell) i bit si aggiungono e si tolgono uno a uno.
 */
[[nodiscard]] long edit_cap_transfer_step(int loc, long running, long broker_delta,
										  bool is_add) noexcept;

/**
 * Somma hr / dam / sp editati su tutti i pezzi dell'owner (netto vs baseline,
 * quindi delta + trasferimento). false se MySQL non risponde; out azzerato.
 */
[[nodiscard]] bool edit_cap_owner_combat_totals(const char* owner,
												ToonCombatTotals& out);

/**
 * Tetto personaggio: blocca solo se si supera il tetto E si peggiora. Chi e'
 * gia' oltre puo' ancora ridistribuire a somma zero.
 */
[[nodiscard]] bool edit_cap_toon_exceeded(long long before, long long projected,
										  int limit);

} // namespace Alarmud

#endif /* SRC_EDIT_CAPS_HPP_ */
