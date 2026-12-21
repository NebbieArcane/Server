/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/* character_item_loss.hpp - audit perdite oggetti dal PG (MySQL). */
#ifndef SRC_CHARACTER_ITEM_LOSS_HPP_
#define SRC_CHARACTER_ITEM_LOSS_HPP_

#include "config.hpp"
#include "flags.hpp"

#include <string>
#include <string_view>
#include <vector>

/** Ore di retention in DB. Override: -DITEM_LOSS_RETENTION_HOURS=N.
 *  0 = non purgare (tieni tutto). Default: 168 (7 giorni). */
#ifndef ITEM_LOSS_RETENTION_HOURS
#define ITEM_LOSS_RETENTION_HOURS 168
#endif

namespace Alarmud {

struct obj_data;
struct char_data;

/** Valori `character_item_loss.kind` (varchar aperta). */
inline constexpr std::string_view kItemLossDrop = "DROP";
inline constexpr std::string_view kItemLossDropAll = "DROP_ALL";
inline constexpr std::string_view kItemLossGive = "GIVE";
inline constexpr std::string_view kItemLossSteal = "STEAL";
/** Arma disarmata a terra (non in procarea: li' resta in inventario). */
inline constexpr std::string_view kItemLossDisarm = "DISARM";
inline constexpr std::string_view kItemLossJunk = "JUNK";
inline constexpr std::string_view kItemLossDestroy = "DESTROY";
inline constexpr std::string_view kItemLossCombatBreak = "COMBAT_BREAK";
/** Oggetto disintegrato (incantesimo o psionico). */
inline constexpr std::string_view kItemLossDisintegrate = "DISINTEGRATE";
inline constexpr std::string_view kItemLossShopSell = "SHOP_SELL";
inline constexpr std::string_view kItemLossAuction = "AUCTION";
/** Eq/inventario finito sul cadavere alla morte del PG. */
inline constexpr std::string_view kItemLossDeathCorpse = "DEATH_CORPSE";
/** No-rent scartato in forcerent (tipicamente room 4). */
inline constexpr std::string_view kItemLossForcerentNorent = "FORCERENT_NORENT";
/** Limited in eccesso distrutti in forcerent (recep_offer senza receptionist). */
inline constexpr std::string_view kItemLossForcerentLimited = "FORCERENT_LIMITED";
inline constexpr std::string_view kItemLossOther = "OTHER";

/** Default giorni per `show loss` (finestra corta; retention DB separata). */
inline constexpr int kItemLossShowDefaultDays = 2;

/** Max giorni accettati da `show loss`. */
inline constexpr int kItemLossShowMaxDays =
	ITEM_LOSS_RETENTION_HOURS > 0
		? ((ITEM_LOSS_RETENTION_HOURS + 23) / 24)
		: 365;

/** Vista di `show loss`. */
enum class ItemLossShowView : unsigned char {
	Summary = 0, /**< Lista eventi (at+kind). */
	Detail = 1,  /**< Righe oggetto aggregate (×N). */
	Death = 2,   /**< Dettaglio di un DEATH_CORPSE (ultimo o filtro at). */
};

struct ItemLossShowOpts {
	int days = kItemLossShowDefaultDays;
	ItemLossShowView view = ItemLossShowView::Summary;
	/** Sottostringa di `to_simple_string(at)` (es. "12:56:53"). */
	std::string at_filter;
};

[[nodiscard]] std::string item_loss_pc_name(const char_data* ch);

#if USE_MYSQL

/** Una perdita. loser = PG che perde. Ignora NPC / immortali / MySQL off. */
void character_item_loss_log(char_data* loser, obj_data* obj, std::string_view kind,
							 std::string_view detail = {});

/** Batch in una sola transazione (es. drop all). */
void character_item_loss_log_list(char_data* loser, const std::vector<obj_data*>& objs,
								  std::string_view kind, std::string_view detail = {});

/** Wiz: show loss <nome> [detail|death] [giorni|at]. */
void character_item_loss_show(char_data* ch, std::string_view name,
							  const ItemLossShowOpts& opts = {});


#else

inline void character_item_loss_log(char_data*, obj_data*, std::string_view,
									std::string_view = {}) {}
inline void character_item_loss_log_list(char_data*, const std::vector<obj_data*>&,
										 std::string_view, std::string_view = {}) {}
inline void character_item_loss_show(char_data*, std::string_view,
									 const ItemLossShowOpts& = {}) {}
/* character_item_loss_purge_old(): vedi db_purge.hpp (stub in db_purge.cpp). */

#endif

} // namespace Alarmud

#endif /* SRC_CHARACTER_ITEM_LOSS_HPP_ */
