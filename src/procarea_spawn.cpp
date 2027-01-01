/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include "hash.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.off.hpp"
#include "comm.hpp"
#include "interpreter.hpp"
#include "procarea.hpp"
#include "procarea_internal.hpp"
#include "procarea_balance.hpp"
#include "procarea_exp.hpp"
#include "procarea_fatigue.hpp"
#include "fight.hpp"
#include "snew.hpp"
#include "utility.hpp"
#include "spells.hpp"
#include "spells2.hpp"
#include "magic.hpp"
#include "spell_parser.hpp"
#include "maximums.hpp"
#include "opinion.hpp"
#include "procarea_band_stats.inc"
#include "procarea_mob_themes.inc"
#include "mud_color.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <sys/stat.h>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace Alarmud {
namespace procarea_internal {

#include "procarea_reward_gear.inc"
#include "procarea_reward_names.inc"
#include "procarea_class_tables.inc"

static constexpr long kProcInstanceFlags = static_cast<long>(INSTANCE);
static constexpr int kProcExitPortalObj = 9071;
static constexpr int kProcTreasureHoardObj = PROCAREA_TREASURE_HOARD_OBJ;
static constexpr int kProcSentinelChancePct = 20;
static constexpr int kProcAggressiveChanceByBand[PROCAREA_TEMPLATE_BANDS] = {
	20,  /* band 0  */
	24,
	28,
	33,
	37,
	41,
	45,
	49,
	54,
	58,
	62,
	66,
	71,
	75,
	79,
	83,
	87,
	92,
	96,
	100, /* band 19 */
};

static_assert(std::size(kProcCorridorClassByBand) == PROCAREA_TEMPLATE_BANDS,
			  "procarea corridor class table must match PROCAREA_TEMPLATE_BANDS");
static_assert(std::size(kProcTreasureClassByBand) == PROCAREA_TEMPLATE_BANDS,
			  "procarea treasure class table must match PROCAREA_TEMPLATE_BANDS");
static_assert([] {
	for(const ProcCorridorClassChancePct& row : kProcCorridorClassByBand) {
		if(procarea_corridor_class_sum(row) != 100) {
			return false;
		}
	}
	return true;
}(), "procarea corridor class rows must sum to 100");
static_assert([] {
	for(const ProcTreasureClassChancePct& row : kProcTreasureClassByBand) {
		if(procarea_treasure_class_sum(row) != 100) {
			return false;
		}
	}
	return true;
}(), "procarea treasure class rows must sum to 100");
static_assert([] {
	int total = 0;
	for(int w : kProcBossClassWeights) {
		total += w;
	}
	return total == 100;
}(), "procarea boss class weights must sum to 100");

static char_data* procarea_create_mob(int archetype_index, float eq_index, int template_band,
									  int group_max_level, ProcMobKind kind,
									  ProcAreaInstance* inst,
									  bool follow_anchor_sentinel = false,
									  int add_slot = -1,
									  ProcMobClassContext class_ctx = ProcMobClassContext::Corridor,
									  bool solo_mode = false, float party_power_mult = 1.0f,
									  bool solo_owner_is_basher = true,
									  const char_data* boss_for_add = nullptr);
static char_data* procarea_spawn_scaled_mob(long room_vnum, int template_band, float eq_index,
											  int group_max_level, ProcMobKind kind, int theme_id,
											  ProcAreaInstance* inst,
											  bool follow_anchor_sentinel = false,
											  int add_slot = -1,
											  ProcMobClassContext class_ctx = ProcMobClassContext::Corridor,
											  bool solo_mode = false, float party_power_mult = 1.0f,
											  bool solo_owner_is_basher = true,
											  const char_data* boss_for_add = nullptr);
static struct obj_data* procarea_create_runtime_obj(int logical_vnum);

static void procarea_link_boss_add(char_data* add, char_data* boss);
static void procarea_link_anchor_add(char_data* add, char_data* anchor);
[[nodiscard]] static bool procarea_is_runtime_mob(const char_data* mob);

#include "procarea_mob_desc.inc"
#include "procarea_themes.inc"
#include "procarea_reward_compose.inc"

static_assert(std::size(kProcMobArchetypeTexts) == PROCAREA_ARCHETYPE_COUNT,
			  "procarea mob text table must match PROCAREA_ARCHETYPE_COUNT");

static constexpr std::size_t kThemeSetCount = std::size(kThemeSets);

[[nodiscard]] static const ProcRoomTemplate& procarea_pick_from_list(
	const ProcThemeRoomList& list) {
	if(list.items == nullptr || list.count == 0) {
		return kTheme0Corridors[0];
	}
	return list.items[number(0, static_cast<int>(list.count) - 1)];
}

[[nodiscard]] const ProcThemeSet& theme_set(int theme_id) {
	if(theme_id < 0 || static_cast<std::size_t>(theme_id) >= kThemeSetCount) {
		return kThemeSets[0];
	}
	return kThemeSets[static_cast<std::size_t>(theme_id)];
}

[[nodiscard]] static int procarea_pick_theme_id() {
	return number(0, static_cast<int>(kThemeSetCount) - 1);
}

[[nodiscard]] static const ProcRoomTemplate& pick_template(const ProcThemeSet& theme,
															 ProcArchetype type) {
	switch(type) {
	case ProcArchetype::Entrance:
		return procarea_pick_from_list(theme.entrance);
	case ProcArchetype::Corridor:
		return procarea_pick_from_list(theme.corridor);
	case ProcArchetype::Treasure:
		return procarea_pick_from_list(theme.treasure);
	case ProcArchetype::Trap:
		return procarea_pick_from_list(theme.trap);
	case ProcArchetype::Boss:
		return theme.boss != nullptr ? *theme.boss : kTheme0Boss;
	default:
		return procarea_pick_from_list(theme.corridor);
	}
}

[[nodiscard]] static float procarea_eq_factor(float eq_index) {
	return std::clamp((eq_index - PROCAREA_POWER_SCALE_MIN) /
						  (PROCAREA_POWER_SCALE_MAX - PROCAREA_POWER_SCALE_MIN),
					  0.0f, 1.0f);
}

/* Curva di combattimento di gruppo: la vecchia fascia 10 coincide con la
 * nuova fascia 14. HP, AC, damroll e dadi usano lo stesso rapporto.
 * Dalla 15 alla 20 il rapporto resta quello della 14 e salgono le tabelle
 * di fascia. Stanze e oro restano sul fattore 0-20000. */
[[nodiscard]] static float procarea_combat_ratio(float power_index) {
	struct Step {
		float power;
		float ratio;
	};
	static constexpr Step kSteps[] = {
		{200.0f, 0.66f},   {550.0f, 0.83f},   {1150.0f, 0.95f},
		{1850.0f, 1.06f},  {2650.0f, 1.21f},  {3550.0f, 1.40f},
		{4550.0f, 1.61f},  {5650.0f, 1.85f},  {6750.0f, 2.26f},
		{7850.0f, 2.71f},  {8950.0f, 3.03f},  {10050.0f, 3.14f},
		{11150.0f, 3.37f}, {12250.0f, 3.62f}, {13350.0f, 3.62f},
		{14450.0f, 3.62f}, {15550.0f, 3.62f}, {16650.0f, 3.62f},
		{17750.0f, 3.62f}, {18850.0f, 3.62f}, {20000.0f, 3.62f},
	};
	const float power = std::max(power_index, kSteps[0].power);
	if(power >= kSteps[std::size(kSteps) - 1].power) {
		return kSteps[std::size(kSteps) - 1].ratio;
	}
	for(std::size_t i = 1; i < std::size(kSteps); ++i) {
		if(power <= kSteps[i].power) {
			const float span = kSteps[i].power - kSteps[i - 1].power;
			const float t = span > 0.0f ? (power - kSteps[i - 1].power) / span : 0.0f;
			return kSteps[i - 1].ratio + (kSteps[i].ratio - kSteps[i - 1].ratio) * t;
		}
	}
	return kSteps[std::size(kSteps) - 1].ratio;
}

/* Tetto della scala precedente. Le soglie di combattimento tarate prima
 * delle 20 fasce restano su questa curva. */
[[nodiscard]] static float procarea_legacy_combat_factor(float power_index) {
	return std::clamp((power_index - PROCAREA_POWER_SCALE_MIN) / (9500.0f - PROCAREA_POWER_SCALE_MIN),
					  0.0f, 1.0f);
}

[[nodiscard]] static int procarea_lerp_int(float factor, int lo, int hi) {
	return lo + static_cast<int>((hi - lo) * factor + 0.5f);
}

static constexpr float kProcPowerBandThresholds[PROCAREA_TEMPLATE_BANDS] = {
	0.0f,     500.0f,   1100.0f,  1800.0f,  2600.0f,
	3500.0f,  4500.0f,  5600.0f,  6700.0f,  7800.0f,
	8900.0f,  10000.0f, 11100.0f, 12200.0f, 13300.0f,
	14400.0f, 15500.0f, 16600.0f, 17700.0f, 18800.0f,
};

[[nodiscard]] int template_band_from_power(float power_index) {
	for(int band = PROCAREA_TEMPLATE_BANDS - 1; band >= 0; --band) {
		if(power_index >= kProcPowerBandThresholds[band]) {
			return band;
		}
	}
	return 0;
}

[[nodiscard]] int effective_band_from_power(float power_index) {
	const int nominal = template_band_from_power(power_index);
	const float lower = kProcPowerBandThresholds[nominal];
	const bool has_upper_band = nominal < PROCAREA_TEMPLATE_BANDS - 1;
	const float upper = has_upper_band ? kProcPowerBandThresholds[nominal + 1]
									   : PROCAREA_POWER_SCALE_MAX + 1.0f;
	const float margin = PROCAREA_BAND_EDGE_MARGIN;

	if(nominal > 0 && power_index < lower + margin) {
		return nominal - 1;
	}
	if(has_upper_band && power_index >= upper - margin) {
		return nominal + 1;
	}
	return nominal;
}

[[nodiscard]] static int procarea_template_band_from_eq(float eq_index) {
	return template_band_from_power(eq_index);
}

[[nodiscard]] static int procarea_effective_band_from_eq(float eq_index) {
	return effective_band_from_power(eq_index);
}

[[nodiscard]] static int procarea_archetype_vnum(int archetype_index, int template_band) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(archetype_index < 0 || archetype_index >= PROCAREA_ARCHETYPE_COUNT) {
		return 0;
	}
	return PROCAREA_MOB_VNUM_BASE + band * PROCAREA_ARCHETYPE_COUNT + archetype_index;
}

[[nodiscard]] static int procarea_bias_scale_int(int value, float bias) {
	return std::max(0, static_cast<int>(static_cast<float>(value) * bias + 0.5f));
}

[[nodiscard]] static ProcAreaDifficulty procarea_difficulty_from_eq(float eq_index) {
	const float factor = procarea_eq_factor(eq_index);
	const ProcDensityConfig& cfg = procarea_density_config();
	const float bias = cfg.bias;
	ProcAreaDifficulty diff{};
	diff.eq_index = eq_index;
	diff.factor = factor;
	diff.template_band = procarea_template_band_from_eq(eq_index);
	diff.effective_band = procarea_effective_band_from_eq(eq_index);
	diff.rooms_min = procarea_bias_scale_int(
		procarea_lerp_int(factor, cfg.rooms_min_lo, cfg.rooms_min_hi), bias);
	diff.rooms_max = procarea_bias_scale_int(
		procarea_lerp_int(factor, cfg.rooms_max_lo, cfg.rooms_max_hi), bias);
	diff.rooms_min = std::clamp(diff.rooms_min, 4, PROCAREA_ROOMS_MAX);
	diff.rooms_max = std::clamp(diff.rooms_max, 4, PROCAREA_ROOMS_MAX);
	if(diff.rooms_max < diff.rooms_min) {
		diff.rooms_max = diff.rooms_min;
	}
	diff.max_branches = procarea_lerp_int(factor, cfg.br_lo, cfg.br_hi);
	diff.branch_chance = procarea_lerp_int(factor, cfg.bc_lo, cfg.bc_hi);
	diff.corridor_spawn_pct = std::clamp(
		procarea_bias_scale_int(procarea_lerp_int(factor, cfg.corr_lo, cfg.corr_hi), bias), 5, 95);
	diff.treasure_spawn_pct = std::clamp(
		procarea_bias_scale_int(procarea_lerp_int(factor, cfg.tes_lo, cfg.tes_hi), bias), 5, 98);
	diff.boss_adds = procarea_lerp_int(factor, cfg.adds_lo, cfg.adds_hi);
	diff.depth_extra_pct = std::clamp(
		procarea_bias_scale_int(procarea_lerp_int(factor, cfg.depth_lo, cfg.depth_hi), bias), 0,
		20);
	return diff;
}

[[nodiscard]] static ProcAreaDifficulty procarea_difficulty_apply_solo(ProcAreaDifficulty diff) {
	const ProcDensityConfig& cfg = procarea_density_config();
	diff.rooms_min =
		std::max(cfg.solo_rooms_min_floor, diff.rooms_min * cfg.solo_rooms_pct / 100);
	diff.rooms_max =
		std::max(cfg.solo_rooms_max_floor, diff.rooms_max * cfg.solo_rooms_pct / 100);
	diff.max_branches = std::max(1, diff.max_branches - cfg.solo_branches_delta);
	diff.branch_chance =
		std::max(cfg.solo_branch_chance_floor, diff.branch_chance - cfg.solo_branch_chance_delta);
	diff.corridor_spawn_pct =
		std::max(cfg.solo_corr_floor, diff.corridor_spawn_pct * cfg.solo_corr_pct / 100);
	diff.treasure_spawn_pct =
		std::max(cfg.solo_tes_floor, diff.treasure_spawn_pct - cfg.solo_tes_delta);
	diff.boss_adds = std::max(0, diff.boss_adds - cfg.solo_adds_delta);
	diff.depth_extra_pct =
		std::max(cfg.solo_depth_floor, diff.depth_extra_pct - cfg.solo_depth_delta);
	return diff;
}

/** Densita' gruppo: 50% a <=2 PG, lineare fino a 100% a 5+, poi piatto. */
[[nodiscard]] static float procarea_party_density_mult(int party_size) {
	const int n = std::clamp(party_size, 1, PROCAREA_PARTY_DENSITY_CAP);
	if(n <= 2) {
		return PROCAREA_PARTY_DENSITY_FLOOR;
	}
	if(n >= PROCAREA_PARTY_DENSITY_CAP) {
		return 1.0f;
	}
	const float t = static_cast<float>(n - 2) /
					static_cast<float>(PROCAREA_PARTY_DENSITY_CAP - 2);
	return PROCAREA_PARTY_DENSITY_FLOOR + (1.0f - PROCAREA_PARTY_DENSITY_FLOOR) * t;
}

[[nodiscard]] static int procarea_density_scale_int(int value, float dens, int floor_v) {
	return std::max(floor_v, static_cast<int>(std::lround(static_cast<float>(value) * dens)));
}

[[nodiscard]] static ProcAreaDifficulty procarea_difficulty_apply_party_density(
	ProcAreaDifficulty diff, int party_size) {
	const float dens = procarea_party_density_mult(party_size);
	if(dens >= 0.999f) {
		return diff;
	}
	diff.rooms_min = procarea_density_scale_int(diff.rooms_min, dens, 8);
	diff.rooms_max = procarea_density_scale_int(diff.rooms_max, dens, 12);
	diff.rooms_min = std::clamp(diff.rooms_min, 4, PROCAREA_ROOMS_MAX);
	diff.rooms_max = std::clamp(diff.rooms_max, 4, PROCAREA_ROOMS_MAX);
	if(diff.rooms_max < diff.rooms_min) {
		diff.rooms_max = diff.rooms_min;
	}
	diff.corridor_spawn_pct = std::clamp(
		procarea_density_scale_int(diff.corridor_spawn_pct, dens, 20), 5, 95);
	diff.treasure_spawn_pct = std::clamp(
		procarea_density_scale_int(diff.treasure_spawn_pct, dens, 30), 5, 98);
	return diff;
}

/** Alza solo le % spawn (layout gia' fissato) se il party cresce prima del cristallo. */
static void procarea_bump_pending_density_spawns(ProcAreaInstance& inst, int new_party_size) {
	const int dens_old =
		std::clamp(inst.party_size_at_density, 1, PROCAREA_PARTY_DENSITY_CAP);
	const int dens_new = std::clamp(new_party_size, 1, PROCAREA_PARTY_DENSITY_CAP);
	if(dens_new <= dens_old) {
		return;
	}
	const float d_old = procarea_party_density_mult(dens_old);
	const float d_new = procarea_party_density_mult(dens_new);
	if(d_old <= 0.01f || d_new <= d_old) {
		return;
	}
	const float ratio = d_new / d_old;
	ProcAreaDifficulty& diff = inst.cached_diff;
	diff.corridor_spawn_pct = std::clamp(
		static_cast<int>(std::lround(diff.corridor_spawn_pct * ratio)), 5, 95);
	diff.treasure_spawn_pct = std::clamp(
		static_cast<int>(std::lround(diff.treasure_spawn_pct * ratio)), 5, 98);
	mudlog(LOG_CHECK,
		   "procarea: instance %d pending density bump %d->%d PG (spawn x%.2f)",
		   inst.id, dens_old, dens_new, ratio);
}
[[nodiscard]] static bool procarea_archetype_fits_theme(unsigned long long mask, int theme_id) {
	if(mask == 0) {
		return false;
	}
	if(theme_id < 0 || theme_id >= PROCAREA_THEME_COUNT) {
		return false;
	}
	return (mask & (1ull << theme_id)) != 0;
}

[[nodiscard]] static int procarea_pick_archetype_index(int theme_id, int pool_start, int pool_size) {
	if(pool_size <= 0) {
		return pool_start;
	}
	int themed[PROCAREA_ARCHETYPE_COUNT];
	int themed_count = 0;
	int universal[PROCAREA_ARCHETYPE_COUNT];
	int universal_count = 0;
	for(int i = 0; i < pool_size; ++i) {
		const int idx = pool_start + i;
		if(idx < 0 || idx >= PROCAREA_ARCHETYPE_COUNT) {
			continue;
		}
		const unsigned long long mask = kProcArchetypeThemeMask[idx];
		if(mask == 0) {
			universal[universal_count++] = idx;
		} else if(procarea_archetype_fits_theme(mask, theme_id)) {
			themed[themed_count++] = idx;
		}
	}
	if(themed_count > 0) {
		return themed[number(0, themed_count - 1)];
	}
	if(universal_count > 0) {
		return universal[number(0, universal_count - 1)];
	}
	return pool_start + number(0, pool_size - 1);
}

[[nodiscard]] static int procarea_pick_mob_archetype(int theme_id, bool trap) {
	if(trap) {
		return procarea_pick_archetype_index(
			theme_id, PROCAREA_BOSS_COUNT + PROCAREA_MOB_POOL_SIZE, PROCAREA_TRAP_POOL_SIZE);
	}
	return procarea_pick_archetype_index(theme_id, PROCAREA_BOSS_COUNT, PROCAREA_MOB_POOL_SIZE);
}

[[nodiscard]] static int procarea_pick_boss_archetype(int theme_id) {
	return procarea_pick_archetype_index(theme_id, 0, PROCAREA_BOSS_COUNT);
}

[[nodiscard]] static bool procarea_short_has_article(std::string_view text) {
	static constexpr std::string_view kArticles[] = {
		"Il ", "Lo ", "La ", "L'", "Gli ", "Le ", "I ",
		"Un ", "Una ", "Uno ", "Un' ",
		"il ", "lo ", "la ", "l'", "gli ", "le ", "i ",
		"un ", "una ", "uno ", "un'",
	};
	for(const std::string_view prefix : kArticles) {
		if(text.size() >= prefix.size() &&
		   text.compare(0, prefix.size(), prefix) == 0) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] static std::string procarea_to_lower(std::string_view text) {
	std::string out(text);
	for(char& c : out) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return out;
}

[[nodiscard]] static bool procarea_is_rank_role(std::string_view word) {
	static const std::unordered_set<std::string> kRankRoles = {
		"capitano", "soldato", "sentinella",
	};
	return kRankRoles.count(std::string(procarea_to_lower(word))) != 0;
}

[[nodiscard]] static std::string procarea_article_phrase(std::string_view title) {
	const auto space = title.find(' ');
	if(space == std::string_view::npos) {
		return procarea_to_lower(title);
	}
	if(title.find(' ', space + 1) != std::string_view::npos) {
		return procarea_to_lower(title);
	}
	const std::string_view first = title.substr(0, space);
	const std::string_view second = title.substr(space + 1);
	if(procarea_is_rank_role(second) && !procarea_is_rank_role(first)) {
		return procarea_to_lower(second) + ' ' + procarea_to_lower(first);
	}
	return procarea_to_lower(title);
}

[[nodiscard]] static bool procarea_first_uses_lo_form(std::string_view lower_first) {
	static const std::unordered_set<std::string> kLoForms = {
		"gnomo", "scheletro", "spettro",
	};
	if(kLoForms.count(std::string(lower_first)) != 0) {
		return true;
	}
	if(lower_first.size() >= 2 && lower_first[0] == 's' && lower_first[1] != 'a' &&
	   lower_first[1] != 'e' && lower_first[1] != 'i' && lower_first[1] != 'o' &&
	   lower_first[1] != 'u' && lower_first[1] != 'h') {
		return true;
	}
	return !lower_first.empty() &&
		   (lower_first[0] == 'z' || lower_first.rfind("gn", 0) == 0 ||
			lower_first.rfind("ps", 0) == 0 || lower_first.rfind("pn", 0) == 0);
}

[[nodiscard]] static bool procarea_first_uses_l_apostrophe(std::string_view lower_first) {
	static const std::unordered_set<std::string> kLApostrophe = {
		"alfa", "esecutore", "ermite", "oracolo", "araldo", "augusto", "antico", "avatar",
		"arpione", "ombra", "augure", "arconte", "archivista", "erinia", "anguilla",
		"aracnide", "ape",
	};
	if(kLApostrophe.count(std::string(lower_first)) != 0) {
		return true;
	}
	return !lower_first.empty() &&
		   (lower_first[0] == 'a' || lower_first[0] == 'e' || lower_first[0] == 'i' ||
			lower_first[0] == 'o' || lower_first[0] == 'u');
}

[[nodiscard]] static bool procarea_title_is_feminine_plural(std::string_view lower_first) {
	static const std::unordered_set<std::string> kFemPlural = {
		"vespe", "rondini", "liane", "tarantole", "api",
	};
	return kFemPlural.count(std::string(lower_first)) != 0;
}

[[nodiscard]] static bool procarea_title_is_plural(std::string_view lower_first) {
	static const std::unordered_set<std::string> kMascPlural = {
		"scheletri",
	};
	if(kMascPlural.count(std::string(lower_first)) != 0 ||
	   procarea_title_is_feminine_plural(lower_first)) {
		return true;
	}
	return lower_first.size() >= 5 && lower_first.back() == 'i';
}

[[nodiscard]] static bool procarea_title_is_feminine(std::string_view lower_first, int sex) {
	static const std::unordered_set<std::string> kMasculineFirst = {
		"predatore", "signore", "custode", "drago", "capo", "demone", "diavolo", "imp", "manes",
		"gigante", "re", "lich",
		"principe", "balrog", "goblin", "troll", "ghoul", "vampiro", "ent", "capobanda",
		"sovrano", "arconte", "oracolo", "guerriero", "ragno", "worg", "parassita", "fulmine",
		"cristallo", "ghiaccio", "serpente", "fantasma", "scheletro", "spettro", "orco", "alfa",
		"guardiano", "insetto", "pipistrello",
	};
	static const std::unordered_set<std::string> kFeminineFirst = {
		"regina", "dama", "matriarca", "larva", "rana", "anguilla", "voce", "divinita",
		"arpia", "sentinella", "vipera", "gelatina", "mimica", "ragnatela", "nube", "porta",
		"trappola", "marea", "fessura", "vespa", "polvere", "madre", "matrona", "ombra",
		"fey",
	};
	if(kMasculineFirst.count(std::string(lower_first)) != 0) {
		return false;
	}
	if(kFeminineFirst.count(std::string(lower_first)) != 0 ||
	   procarea_title_is_feminine_plural(lower_first)) {
		return true;
	}
	if(sex == SEX_FEMALE) {
		return true;
	}
	if(sex == SEX_MALE) {
		return false;
	}
	return lower_first.size() > 1 && lower_first.back() == 'a' && lower_first != "arma";
}

[[nodiscard]] static std::string procarea_article_short(std::string_view title, int sex) {
	std::string s(title);
	if(s.empty() || procarea_short_has_article(s)) {
		return s;
	}
	const std::string phrase = procarea_article_phrase(s);
	const auto space = phrase.find(' ');
	const std::string first = space == std::string::npos ? phrase : phrase.substr(0, space);
	const std::string lower_first = first;
	const bool plural = procarea_title_is_plural(lower_first);
	const bool feminine = procarea_title_is_feminine(lower_first, sex);

	/* Articoli minuscoli: act()/look capitalizzano a inizio frase. */
	if(plural) {
		if(procarea_title_is_feminine_plural(lower_first) ||
		   (feminine && !lower_first.empty() && lower_first.back() == 'e')) {
			return "le " + phrase;
		}
		if(procarea_first_uses_lo_form(lower_first) ||
		   procarea_first_uses_l_apostrophe(lower_first)) {
			return "gli " + phrase;
		}
		return "i " + phrase;
	}

	if(feminine) {
		if(procarea_first_uses_l_apostrophe(lower_first)) {
			return "l'" + phrase;
		}
		return "la " + phrase;
	}

	if(procarea_first_uses_lo_form(lower_first)) {
		return "lo " + phrase;
	}
	if(procarea_first_uses_l_apostrophe(lower_first)) {
		return "l'" + phrase;
	}
	return "il " + phrase;
}

[[nodiscard]] static char* procarea_dup_text(const char* text, bool trailing_crlf) {
	if(text == nullptr) {
		return strdup("");
	}
	if(!trailing_crlf) {
		return strdup(text);
	}
	const std::size_t len = std::strlen(text);
	if(len >= 2 && text[len - 2] == '\n' && text[len - 1] == '\r') {
		return strdup(text);
	}
	const std::string wrapped = std::string(text) + "\n\r";
	return strdup(wrapped.c_str());
}

static void procarea_apply_band_combat(char_data* mob, int template_band, int archetype_index) {
	if(mob == nullptr) {
		return;
	}
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int archetype =
		std::clamp(archetype_index, 0, PROCAREA_ARCHETYPE_COUNT - 1);
	const ProcArchetypeCombat& combat = kProcBandCombat[band][archetype];

	GET_LEVEL(mob, WARRIOR_LEVEL_IND) = combat.level;
	mob->points.hitroll = static_cast<sbyte>(combat.hitroll);
	mob->points.armor = procarea_archetype_armor(band, archetype);
	mob->points.max_hit = std::max(1, dice(combat.level, 8) + combat.hp_bonus);
	mob->points.hit = mob->points.max_hit;
	mob->specials.damnodice = static_cast<ubyte>(combat.dam_n);
	mob->specials.damsizedice = static_cast<ubyte>(combat.dam_s);
	mob->points.damroll = static_cast<sbyte>(combat.dam_plus);
	mob->points.gold = combat.gold;
	mob->specials.position = POSITION_STANDING;
	mob->specials.default_pos = POSITION_STANDING;
	mob->player.sex = static_cast<ubyte>(std::clamp(combat.sex, 0, 2));
	mob->immune = combat.immune;
	mob->M_immune = combat.m_immune;
	mob->susc = combat.susc;
	SET_BIT(mob->M_immune, IMM_CHARM);
	mob->susc &= ~IMM_CHARM;
	mob->specials.act = combat.act;
	SET_BIT(mob->specials.act, ACT_ISNPC);
	mob->specials.affected_by = combat.affected_by;
	SET_BIT(mob->specials.affected_by, AFF_TRUE_SIGHT);
	mob->mult_att = combat.mult_att;
}

// Attacchi crescenti sulle 20 fasce: 2.0 in fascia 0, 5.0 in fascia 19.
[[nodiscard]] static float procarea_band_mult_att(int template_band, ProcMobKind kind) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const float t = static_cast<float>(band) /
					static_cast<float>(std::max(1, PROCAREA_TEMPLATE_BANDS - 1));
	float attacks = 2.0f + 3.0f * t;
	if(kind == ProcMobKind::Boss) {
		attacks += 0.5f;
	} else if(kind == ProcMobKind::Trap) {
		attacks += 0.25f;
	}
	return attacks;
}

/** In istanza niente faide da SetRacialStuff (drow vs elfi, orchi vs elfi, ecc.). */
static void procarea_clear_npc_grudges(char_data* mob) {
	if(mob == nullptr || !IS_NPC(mob)) {
		return;
	}
	FreeHates(mob);
	RemHatred(mob, HATE_RACE);
	RemHatred(mob, HATE_SEX);
	RemHatred(mob, HATE_GOOD);
	RemHatred(mob, HATE_EVIL);
	RemHatred(mob, HATE_CLASS);
	RemHatred(mob, HATE_VNUM);
}

static void procarea_apply_hold_defense(char_data* mob, ProcMobKind kind) {
	if(mob == nullptr) {
		return;
	}
	mob->susc &= ~IMM_HOLD;
	switch(kind) {
	case ProcMobKind::Boss:
	case ProcMobKind::Trap:
		SET_BIT(mob->M_immune, IMM_HOLD);
		mob->immune &= ~IMM_HOLD;
		break;
	case ProcMobKind::Normal:
	case ProcMobKind::Hireling:
		SET_BIT(mob->immune, IMM_HOLD);
		mob->M_immune &= ~IMM_HOLD;
		break;
	}
}

static constexpr unsigned long kProcClassActMask =
	ACT_MAGIC_USER | ACT_WARRIOR | ACT_CLERIC | ACT_THIEF | ACT_DRUID | ACT_MONK |
	ACT_BARBARIAN | ACT_PALADIN | ACT_RANGER | ACT_PSI | ACT_ARCHER;

enum class ProcRollClass : int {
	Warrior = 0,
	Cleric,
	Mage,
	Thief,
	Psi,
	Druid,
	Monk,
	Barbarian,
	Paladin,
	Ranger,
	None,
	Count,
};

static constexpr unsigned long kProcClassActFlags[static_cast<int>(ProcRollClass::Count)] = {
	ACT_WARRIOR,
	ACT_CLERIC,
	ACT_MAGIC_USER,
	ACT_THIEF,
	ACT_PSI,
	ACT_DRUID,
	ACT_MONK,
	ACT_BARBARIAN,
	ACT_PALADIN,
	ACT_RANGER,
	0UL,
};

static constexpr int kProcSoloNonFighterCasterClasses[] = {
	static_cast<int>(ProcRollClass::Mage),
	static_cast<int>(ProcRollClass::Psi),
	static_cast<int>(ProcRollClass::Druid),
};

static constexpr int kProcSoloNonFighterMeleeClasses[] = {
	static_cast<int>(ProcRollClass::Warrior),
	static_cast<int>(ProcRollClass::Cleric),
	static_cast<int>(ProcRollClass::Thief),
	static_cast<int>(ProcRollClass::Monk),
	static_cast<int>(ProcRollClass::Barbarian),
	static_cast<int>(ProcRollClass::Paladin),
	static_cast<int>(ProcRollClass::Ranger),
};

[[nodiscard]] static bool procarea_roll_class_casts(ProcRollClass roll_class) {
	switch(roll_class) {
	case ProcRollClass::Cleric:
	case ProcRollClass::Mage:
	case ProcRollClass::Psi:
	case ProcRollClass::Druid:
	case ProcRollClass::Paladin:
	case ProcRollClass::Ranger:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] static bool procarea_roll_class_wields_weapon(ProcRollClass roll_class) {
	switch(roll_class) {
	case ProcRollClass::Warrior:
	case ProcRollClass::Thief:
	case ProcRollClass::Barbarian:
	case ProcRollClass::Paladin:
	case ProcRollClass::Ranger:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] static int procarea_roll_class_weapon_dtype(ProcRollClass roll_class) {
	switch(roll_class) {
	case ProcRollClass::Thief:
		return 11;
	case ProcRollClass::Barbarian:
		return 6;
	default:
		return 3;
	}
}

[[nodiscard]] static int procarea_weighted_pick(const int* weights, int count) {
	if(weights == nullptr || count <= 0) {
		return 0;
	}
	int total = 0;
	for(int i = 0; i < count; ++i) {
		total += std::max(0, weights[i]);
	}
	if(total <= 0) {
		return 0;
	}
	const int roll = number(0, total - 1);
	int acc = 0;
	for(int i = 0; i < count; ++i) {
		acc += std::max(0, weights[i]);
		if(roll < acc) {
			return i;
		}
	}
	return count - 1;
}

static void procarea_fill_corridor_class_weights(const ProcCorridorClassChancePct& base,
												 int* weights) {
	weights[static_cast<int>(ProcRollClass::Warrior)] = base.warrior;
	weights[static_cast<int>(ProcRollClass::Cleric)] = base.cleric;
	weights[static_cast<int>(ProcRollClass::Mage)] = base.mage;
	weights[static_cast<int>(ProcRollClass::Thief)] = base.thief;
	weights[static_cast<int>(ProcRollClass::Psi)] = base.psi;
	weights[static_cast<int>(ProcRollClass::Druid)] = base.druid;
	weights[static_cast<int>(ProcRollClass::Monk)] = base.monk;
	weights[static_cast<int>(ProcRollClass::Barbarian)] = base.barbarian;
	weights[static_cast<int>(ProcRollClass::Paladin)] = base.paladin;
	weights[static_cast<int>(ProcRollClass::Ranger)] = base.ranger;
	weights[static_cast<int>(ProcRollClass::None)] = base.none;
}

static void procarea_fill_treasure_class_weights(const ProcTreasureClassChancePct& base,
												 int* weights) {
	weights[static_cast<int>(ProcRollClass::Warrior)] = base.warrior;
	weights[static_cast<int>(ProcRollClass::Cleric)] = base.cleric;
	weights[static_cast<int>(ProcRollClass::Mage)] = base.mage;
	weights[static_cast<int>(ProcRollClass::Thief)] = base.thief;
	weights[static_cast<int>(ProcRollClass::Psi)] = base.psi;
	weights[static_cast<int>(ProcRollClass::Druid)] = base.druid;
	weights[static_cast<int>(ProcRollClass::Monk)] = base.monk;
	weights[static_cast<int>(ProcRollClass::Barbarian)] = base.barbarian;
	weights[static_cast<int>(ProcRollClass::Paladin)] = base.paladin;
	weights[static_cast<int>(ProcRollClass::Ranger)] = base.ranger;
	weights[static_cast<int>(ProcRollClass::None)] = 0;
}

static void procarea_adjust_solo_non_fighter_class_weights(int* weights) {
	int caster_pool = 0;
	for(const int caster_class : kProcSoloNonFighterCasterClasses) {
		caster_pool += weights[caster_class];
		weights[caster_class] = 0;
	}
	if(caster_pool <= 0) {
		return;
	}

	int melee_sum = 0;
	for(const int melee_class : kProcSoloNonFighterMeleeClasses) {
		melee_sum += weights[melee_class];
	}
	if(melee_sum <= 0) {
		weights[static_cast<int>(ProcRollClass::Warrior)] += caster_pool;
		return;
	}

	int assigned = 0;
	const std::size_t melee_count = std::size(kProcSoloNonFighterMeleeClasses);
	for(std::size_t i = 0; i < melee_count; ++i) {
		const int melee_class = kProcSoloNonFighterMeleeClasses[i];
		int share = 0;
		if(i + 1 == melee_count) {
			share = caster_pool - assigned;
		} else {
			share = (caster_pool * weights[melee_class]) / melee_sum;
		}
		weights[melee_class] += share;
		assigned += share;
	}
}

/** Riduce pesi mu/psi/dr e redistribuisce su melee (anche basher "sfigati"). */
static void procarea_soft_casters_to_melee(int* weights, float caster_keep_mult) {
	if(weights == nullptr || caster_keep_mult >= 0.999f) {
		return;
	}
	caster_keep_mult = std::clamp(caster_keep_mult, 0.0f, 1.0f);
	int freed = 0;
	for(const int caster_class : kProcSoloNonFighterCasterClasses) {
		const int old = weights[caster_class];
		const int keep = static_cast<int>(static_cast<float>(old) * caster_keep_mult + 0.5f);
		freed += old - keep;
		weights[caster_class] = keep;
	}
	if(freed <= 0) {
		return;
	}
	int melee_sum = 0;
	for(const int melee_class : kProcSoloNonFighterMeleeClasses) {
		melee_sum += weights[melee_class];
	}
	if(melee_sum <= 0) {
		weights[static_cast<int>(ProcRollClass::Warrior)] += freed;
		return;
	}
	int assigned = 0;
	const std::size_t melee_count = std::size(kProcSoloNonFighterMeleeClasses);
	for(std::size_t i = 0; i < melee_count; ++i) {
		const int melee_class = kProcSoloNonFighterMeleeClasses[i];
		int share = 0;
		if(i + 1 == melee_count) {
			share = freed - assigned;
		} else {
			share = (freed * weights[melee_class]) / melee_sum;
		}
		weights[melee_class] += share;
		assigned += share;
	}
}

/** Alza % none corridoio togliendo in proporzione dalle altre classi. */
static void procarea_boost_corridor_none(int* weights, float none_mult) {
	if(weights == nullptr || none_mult <= 1.001f) {
		return;
	}
	const int none_i = static_cast<int>(ProcRollClass::None);
	const int old_none = weights[none_i];
	int total = 0;
	for(int i = 0; i < static_cast<int>(ProcRollClass::Count); ++i) {
		total += weights[i];
	}
	if(total <= 0) {
		return;
	}
	const int new_none = std::min(total,
		static_cast<int>(static_cast<float>(old_none) * none_mult + 0.5f));
	int need = new_none - old_none;
	if(need <= 0) {
		return;
	}
	weights[none_i] = new_none;
	int others = total - old_none;
	if(others <= 0) {
		return;
	}
	int taken = 0;
	for(int i = 0; i < static_cast<int>(ProcRollClass::Count); ++i) {
		if(i == none_i || weights[i] <= 0) {
			continue;
		}
		int cut = 0;
		if(taken >= need) {
			break;
		}
		/* Ultima classe non-none con peso: prende il resto. */
		bool last = true;
		for(int j = i + 1; j < static_cast<int>(ProcRollClass::Count); ++j) {
			if(j != none_i && weights[j] > 0) {
				last = false;
				break;
			}
		}
		if(last) {
			cut = std::min(weights[i], need - taken);
		} else {
			cut = std::min(weights[i], (need * weights[i]) / others);
		}
		weights[i] -= cut;
		taken += cut;
	}
	if(taken < need) {
		weights[none_i] = old_none + taken;
	}
}

static void procarea_apply_solo_kit_class_weights(int* weights, bool corridor,
												  float none_mult, float caster_keep) {
	if(weights == nullptr) {
		return;
	}
	procarea_soft_casters_to_melee(weights, caster_keep);
	if(corridor) {
		procarea_boost_corridor_none(weights, none_mult);
	}
}

static void procarea_sync_mob_weapon_dice(char_data* mob) {
	if(mob == nullptr || mob->equipment[WIELD] == nullptr ||
	   mob->equipment[WIELD]->obj_flags.type_flag != ITEM_WEAPON) {
		return;
	}
	struct obj_data* weapon = mob->equipment[WIELD];
	weapon->obj_flags.value[1] = std::max(1, static_cast<int>(mob->specials.damnodice));
	weapon->obj_flags.value[2] = std::max(1, static_cast<int>(mob->specials.damsizedice));
}

static void procarea_equip_mob_class_weapon(char_data* mob, ProcRollClass roll_class) {
	if(mob == nullptr || !procarea_roll_class_wields_weapon(roll_class)) {
		return;
	}
	if(mob->equipment[WIELD] != nullptr) {
		return;
	}

	struct obj_data* weapon = procarea_create_runtime_obj(PROCAREA_MOB_WEAPON_OBJ);
	if(weapon == nullptr) {
		return;
	}

	weapon->name = strdup("arma effimera dimensione");
	weapon->short_description = strdup("un'arma effimera");
	weapon->description = strdup("Un'arma forgiata al volo dalla bruma della dimensione.");
	weapon->obj_flags.type_flag = ITEM_WEAPON;
	weapon->obj_flags.wear_flags = ITEM_WIELD;
	weapon->obj_flags.value[0] = 0;
	weapon->obj_flags.value[1] = std::max(1, static_cast<int>(mob->specials.damnodice));
	weapon->obj_flags.value[2] = std::max(1, static_cast<int>(mob->specials.damsizedice));
	weapon->obj_flags.value[3] = procarea_roll_class_weapon_dtype(roll_class);
	weapon->obj_flags.weight = 1;
	weapon->obj_flags.cost = 0;

	equip_char(mob, weapon, WIELD);
}

static void procarea_apply_roll_class(char_data* mob, ProcRollClass roll_class) {
	if(mob == nullptr || roll_class == ProcRollClass::None) {
		if(mob != nullptr) {
			mob->specials.spellfail = 101;
		}
		return;
	}

	const unsigned long act_flag =
		kProcClassActFlags[static_cast<int>(roll_class)];
	if(act_flag != 0UL) {
		SET_BIT(mob->specials.act, act_flag);
	}
	mob->specials.spellfail = procarea_roll_class_casts(roll_class) ? 0 : 101;
	procarea_equip_mob_class_weapon(mob, roll_class);
}

static void procarea_apply_standalone_class(char_data* mob, int template_band,
											ProcMobClassContext class_ctx, bool solo_mode,
											bool solo_owner_is_basher, float none_mult = 1.0f,
											float caster_keep = 1.0f) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	int weights[static_cast<int>(ProcRollClass::Count)] = {};
	const bool corridor = (class_ctx != ProcMobClassContext::Treasure);
	if(class_ctx == ProcMobClassContext::Treasure) {
		procarea_fill_treasure_class_weights(kProcTreasureClassByBand[band], weights);
	} else {
		procarea_fill_corridor_class_weights(kProcCorridorClassByBand[band], weights);
	}
	if(solo_mode && !solo_owner_is_basher) {
		procarea_adjust_solo_non_fighter_class_weights(weights);
	}
	if(solo_mode) {
		procarea_apply_solo_kit_class_weights(weights, corridor, none_mult, caster_keep);
	}

	const int pick = procarea_weighted_pick(
		weights, static_cast<int>(ProcRollClass::Count));
	procarea_apply_roll_class(mob, static_cast<ProcRollClass>(pick));
}

[[nodiscard]] static ProcBossRollClass procarea_roll_boss_class(bool solo_non_basher) {
	if(solo_non_basher) {
		return ProcBossRollClass::Cleric;
	}
	const int pick = procarea_weighted_pick(
		kProcBossClassWeights, static_cast<int>(ProcBossRollClass::Count));
	return static_cast<ProcBossRollClass>(pick);
}

[[nodiscard]] static ProcRollClass procarea_boss_roll_to_proc_class(ProcBossRollClass roll) {
	switch(roll) {
	case ProcBossRollClass::Cleric:
		return ProcRollClass::Cleric;
	case ProcBossRollClass::Mage:
		return ProcRollClass::Mage;
	case ProcBossRollClass::Warrior:
		return ProcRollClass::Warrior;
	case ProcBossRollClass::Thief:
		return ProcRollClass::Thief;
	case ProcBossRollClass::Psi:
		return ProcRollClass::Psi;
	case ProcBossRollClass::Druid:
		return ProcRollClass::Druid;
	case ProcBossRollClass::Monk:
		return ProcRollClass::Monk;
	case ProcBossRollClass::Barbarian:
		return ProcRollClass::Barbarian;
	case ProcBossRollClass::Paladin:
		return ProcRollClass::Paladin;
	case ProcBossRollClass::Ranger:
		return ProcRollClass::Ranger;
	default:
		return ProcRollClass::Cleric;
	}
}

[[nodiscard]] static bool procarea_boss_roll_is_melee_pure(ProcBossRollClass roll) {
	switch(roll) {
	case ProcBossRollClass::Warrior:
	case ProcBossRollClass::Thief:
	case ProcBossRollClass::Monk:
	case ProcBossRollClass::Barbarian:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] static bool procarea_boss_roll_is_caster(ProcBossRollClass roll) {
	switch(roll) {
	case ProcBossRollClass::MuCleric:
	case ProcBossRollClass::Cleric:
	case ProcBossRollClass::Mage:
	case ProcBossRollClass::Psi:
	case ProcBossRollClass::Druid:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] static bool procarea_boss_roll_is_hybrid(ProcBossRollClass roll) {
	return roll == ProcBossRollClass::Paladin || roll == ProcBossRollClass::Ranger;
}

[[nodiscard]] static int procarea_damroll_cap(int template_band);

static void procarea_boost_mob_damage_pct(char_data* mob, float pct, int template_band) {
	if(mob == nullptr || pct <= 1.0f) {
		return;
	}
	mob->points.damroll = static_cast<sbyte>(std::clamp(
		static_cast<int>(std::lround(static_cast<float>(mob->points.damroll) * pct)), -30,
		procarea_damroll_cap(template_band)));
	const float dice_ratio = std::sqrt(pct);
	if(mob->specials.damnodice > 0) {
		mob->specials.damnodice = static_cast<ubyte>(std::clamp(
			static_cast<int>(std::lround(static_cast<float>(mob->specials.damnodice) * dice_ratio)),
			1, 50));
	}
	if(mob->specials.damsizedice > 0) {
		mob->specials.damsizedice = static_cast<ubyte>(std::clamp(
			static_cast<int>(std::lround(static_cast<float>(mob->specials.damsizedice) * dice_ratio)),
			1, 127));
	}
	if(mob->equipment[WIELD] != nullptr &&
	   mob->equipment[WIELD]->obj_flags.type_flag == ITEM_WEAPON) {
		struct obj_data* weapon = mob->equipment[WIELD];
		if(weapon->obj_flags.value[1] > 0) {
			weapon->obj_flags.value[1] = std::clamp(
				static_cast<int>(std::lround(static_cast<float>(weapon->obj_flags.value[1]) *
											 dice_ratio)),
				1, 50);
		}
		if(weapon->obj_flags.value[2] > 0) {
			weapon->obj_flags.value[2] = std::clamp(
				static_cast<int>(std::lround(static_cast<float>(weapon->obj_flags.value[2]) *
											 dice_ratio)),
				1, 127);
		}
	}
}

static void procarea_apply_boss_class_buffs(char_data* mob, int template_band,
											ProcBossRollClass roll, int combat_band) {
	if(mob == nullptr) {
		return;
	}
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(procarea_boss_roll_is_melee_pure(roll)) {
		mob->mult_att += 1.0f;
		procarea_boost_mob_damage_pct(mob, 1.15f, combat_band);
		return;
	}
	if(procarea_boss_roll_is_caster(roll)) {
		int spellpower = 6 + band;
		if(roll == ProcBossRollClass::MuCleric) {
			spellpower += 2;
		}
		GET_EQ_SPELLPOWER(mob) += spellpower;
		return;
	}
	if(procarea_boss_roll_is_hybrid(roll)) {
		GET_EQ_SPELLPOWER(mob) += 4 + band;
		procarea_boost_mob_damage_pct(mob, 1.08f, combat_band);
	}
}

[[nodiscard]] static ProcBossRollClass procarea_apply_boss_class(char_data* mob,
																 bool solo_non_basher) {
	if(mob == nullptr) {
		return ProcBossRollClass::Cleric;
	}
	const ProcBossRollClass roll = procarea_roll_boss_class(solo_non_basher);
	if(roll == ProcBossRollClass::MuCleric) {
		SET_BIT(mob->specials.act, ACT_MAGIC_USER | ACT_CLERIC);
		mob->specials.spellfail = 0;
		return roll;
	}
	procarea_apply_roll_class(mob, procarea_boss_roll_to_proc_class(roll));
	return roll;
}

[[nodiscard]] static bool procarea_mob_has_magic_user(const char_data* mob) {
	return mob != nullptr && IS_SET(mob->specials.act, ACT_MAGIC_USER);
}

static void procarea_apply_boss_add_class(char_data* mob, const char_data* boss, int template_band,
										  ProcMobClassContext class_ctx, bool solo_mode,
										  bool solo_owner_is_basher, float none_mult,
										  float caster_keep) {
	if(mob == nullptr || boss == nullptr) {
		return;
	}
	if(procarea_mob_has_magic_user(boss)) {
		procarea_apply_standalone_class(mob, template_band, class_ctx, solo_mode,
										solo_owner_is_basher, none_mult, caster_keep);
		return;
	}
	if(solo_mode && !solo_owner_is_basher) {
		procarea_apply_roll_class(mob, ProcRollClass::Cleric);
		return;
	}
	procarea_apply_roll_class(mob, number(0, 1) == 0 ? ProcRollClass::Cleric :
													   ProcRollClass::Mage);
}

static void procarea_apply_class_role(char_data* mob, ProcMobKind kind, int add_slot,
									  int template_band, ProcMobClassContext class_ctx,
									  bool solo_mode, bool solo_owner_is_basher,
									  const char_data* boss_for_add,
									  ProcBossRollClass* out_boss_roll,
									  float none_mult = 1.0f, float caster_keep = 1.0f) {
	if(mob == nullptr) {
		return;
	}
	mob->specials.act &= ~kProcClassActMask;
	if(kind == ProcMobKind::Trap) {
		if(solo_mode && !solo_owner_is_basher) {
			SET_BIT(mob->specials.act, ACT_CLERIC);
		} else {
			SET_BIT(mob->specials.act, ACT_MAGIC_USER | ACT_CLERIC);
		}
		mob->specials.spellfail = 0;
		return;
	}
	if(kind == ProcMobKind::Boss) {
		const ProcBossRollClass roll =
			procarea_apply_boss_class(mob, solo_mode && !solo_owner_is_basher);
		if(out_boss_roll != nullptr) {
			*out_boss_roll = roll;
		}
		return;
	}
	if(kind != ProcMobKind::Normal) {
		return;
	}
	if(add_slot >= 0) {
		if(boss_for_add != nullptr) {
			procarea_apply_boss_add_class(mob, boss_for_add, template_band, class_ctx, solo_mode,
										  solo_owner_is_basher, none_mult, caster_keep);
			return;
		}
		static constexpr ProcRollClass kAddClassOrder[] = {
			ProcRollClass::Warrior,
			ProcRollClass::Cleric,
			ProcRollClass::Mage,
			ProcRollClass::Thief,
			ProcRollClass::Psi,
			ProcRollClass::Druid,
			ProcRollClass::Monk,
			ProcRollClass::Barbarian,
			ProcRollClass::Paladin,
			ProcRollClass::Ranger,
		};
		static constexpr ProcRollClass kSoloNonFighterAddClassOrder[] = {
			ProcRollClass::Warrior,
			ProcRollClass::Cleric,
			ProcRollClass::Thief,
			ProcRollClass::Monk,
			ProcRollClass::Barbarian,
			ProcRollClass::Paladin,
			ProcRollClass::Ranger,
		};
		if(solo_mode && !solo_owner_is_basher) {
			const int idx =
				add_slot % static_cast<int>(std::size(kSoloNonFighterAddClassOrder));
			procarea_apply_roll_class(mob, kSoloNonFighterAddClassOrder[static_cast<size_t>(idx)]);
		} else {
			const int idx = add_slot % static_cast<int>(std::size(kAddClassOrder));
			procarea_apply_roll_class(mob, kAddClassOrder[static_cast<size_t>(idx)]);
		}
		return;
	}
	procarea_apply_standalone_class(mob, template_band, class_ctx, solo_mode,
									solo_owner_is_basher, none_mult, caster_keep);
}

static constexpr int kProcAlignPaladin = 1000;
static constexpr int kProcAlignRanger = 800;
static constexpr int kProcAlignGoodStrong = 750;
static constexpr int kProcAlignGood = 350;
static constexpr int kProcAlignEvil = -350;
static constexpr int kProcAlignEvilStrong = -750;

static void procarea_record_alignment_balance(ProcAreaInstance* inst, int alignment) {
	if(inst == nullptr) {
		return;
	}
	if(alignment >= 350) {
		inst->align_good_sum += alignment;
	} else if(alignment <= -350) {
		inst->align_evil_sum += -alignment;
	}
}

[[nodiscard]] static bool procarea_alignment_needs_good(const ProcAreaInstance* inst) {
	if(inst == nullptr) {
		return true;
	}
	if(inst->align_good_sum > inst->align_evil_sum) {
		return false;
	}
	if(inst->align_evil_sum > inst->align_good_sum) {
		return true;
	}
	return number(0, 1) == 0;
}

static void procarea_apply_mob_alignment(char_data* mob, ProcMobKind kind, ProcAreaInstance* inst) {
	if(mob == nullptr) {
		return;
	}

	const unsigned long act = mob->specials.act;
	int alignment = 0;

	if(IS_SET(act, ACT_PALADIN)) {
		alignment = kProcAlignPaladin;
	} else if(IS_SET(act, ACT_DRUID)) {
		alignment = 0;
	} else if(IS_SET(act, ACT_RANGER)) {
		alignment = kProcAlignRanger;
	} else if(kind == ProcMobKind::Trap) {
		alignment = kProcAlignEvil;
	} else if(IS_SET(act, ACT_MAGIC_USER) && IS_SET(act, ACT_CLERIC)) {
		alignment = procarea_alignment_needs_good(inst) ? kProcAlignGoodStrong : kProcAlignEvil;
	} else if(IS_SET(act, ACT_CLERIC)) {
		alignment = procarea_alignment_needs_good(inst) ? kProcAlignGoodStrong : 0;
	} else if(IS_SET(act, ACT_MONK)) {
		alignment = procarea_alignment_needs_good(inst) ? kProcAlignGood : 0;
	} else if(IS_SET(act, ACT_MAGIC_USER)) {
		alignment = procarea_alignment_needs_good(inst) ? 0 : kProcAlignEvil;
	} else if(IS_SET(act, ACT_THIEF)) {
		alignment = procarea_alignment_needs_good(inst) ? 0 : kProcAlignEvilStrong;
	} else if(IS_SET(act, ACT_BARBARIAN)) {
		alignment = procarea_alignment_needs_good(inst) ? 0 : kProcAlignEvil;
	} else if(IS_SET(act, ACT_WARRIOR) || IS_SET(act, ACT_PSI)) {
		alignment = procarea_alignment_needs_good(inst) ? kProcAlignGood : kProcAlignEvil;
	} else {
		alignment = procarea_alignment_needs_good(inst) ? kProcAlignGood : kProcAlignEvil;
	}

	mob->specials.alignment = alignment;
	procarea_record_alignment_balance(inst, alignment);
}

static void procarea_apply_sentinel(char_data* mob, ProcMobKind kind, bool follow_anchor_sentinel,
									ProcMobClassContext class_ctx) {
	if(mob == nullptr) {
		return;
	}
	const bool sentinel = kind == ProcMobKind::Boss || kind == ProcMobKind::Trap ||
						  follow_anchor_sentinel ||
						  class_ctx == ProcMobClassContext::Treasure ||
						  number(0, 99) < kProcSentinelChancePct;
	REMOVE_BIT(mob->specials.act, ACT_SENTINEL);
	if(sentinel) {
		SET_BIT(mob->specials.act, ACT_SENTINEL);
	}
}

static void procarea_apply_aggressive(char_data* mob, int template_band, ProcMobKind kind) {
	if(mob == nullptr) {
		return;
	}
	REMOVE_BIT(mob->specials.act, ACT_AGGRESSIVE);
	if(kind == ProcMobKind::Boss || kind == ProcMobKind::Trap) {
		SET_BIT(mob->specials.act, ACT_AGGRESSIVE);
		return;
	}
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int chance = kProcAggressiveChanceByBand[band];
	if(chance >= 100 || number(0, 99) < chance) {
		SET_BIT(mob->specials.act, ACT_AGGRESSIVE);
	}
}
[[nodiscard]] static int procarea_spawn_level(int group_max_level, int template_band,
											  ProcMobKind kind) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const ProcLevelConfig& cfg = procarea_level_config();
	const int fascia_effettiva = cfg.fascia[band];
	const int mob_level =
		std::clamp((group_max_level - 1) + fascia_effettiva, 1, PROCAREA_MOB_LEVEL_CAP);
	switch(kind) {
	case ProcMobKind::Boss:
		return std::clamp(mob_level + cfg.boss_bonus, 1, PROCAREA_MOB_LEVEL_CAP);
	case ProcMobKind::Trap: {
		const int bonus = number(cfg.trap_bonus_lo, cfg.trap_bonus_hi);
		return std::clamp(mob_level + bonus, 1, PROCAREA_MOB_LEVEL_CAP);
	}
	default:
		return mob_level;
	}
}
[[nodiscard]] static unsigned procarea_elemental_mask() {
	return IMM_FIRE | IMM_COLD | IMM_ELEC | IMM_ENERGY | IMM_ACID;
}
static void procarea_boss_elemental_defenses(unsigned& m_immune, unsigned& immune_resist) {
	static constexpr unsigned kElemental[] = {
		IMM_FIRE,
		IMM_COLD,
		IMM_ELEC,
		IMM_ENERGY,
		IMM_ACID,
	};
	constexpr int kElementalCount = static_cast<int>(std::size(kElemental));
	const int resist_a = number(0, kElementalCount - 1);
	int resist_b = number(0, kElementalCount - 1);
	while(resist_b == resist_a) {
		resist_b = number(0, kElementalCount - 1);
	}

	m_immune = 0;
	immune_resist = 0;
	for(int i = 0; i < kElementalCount; ++i) {
		if(i == resist_a || i == resist_b) {
			immune_resist |= kElemental[i];
		} else {
			m_immune |= kElemental[i];
		}
	}
}

static void procarea_apply_boss_elemental_traits(char_data* mob) {
	if(mob == nullptr) {
		return;
	}

	unsigned elemental_m_immune = 0;
	unsigned elemental_resist = 0;
	procarea_boss_elemental_defenses(elemental_m_immune, elemental_resist);

	const unsigned elemental_mask = procarea_elemental_mask();
	mob->M_immune &= ~elemental_mask;
	mob->M_immune |= IMM_CHARM | elemental_m_immune;
	mob->immune &= ~elemental_mask;
	SET_BIT(mob->immune, IMM_BLUNT | IMM_PIERCE | IMM_SLASH);
	mob->immune |= elemental_resist;
	mob->susc &= ~elemental_mask;

	/* Stessi tratti su base_resistance (unica base letta da SyncImmunities);
	 * SetMobBaseResistance riallinea i bit base_* e fa il Sync. */
	constexpr unsigned physical_mask = IMM_BLUNT | IMM_PIERCE | IMM_SLASH;
	for(std::size_t i = 0; i < mob->base_resistance.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if((bit & elemental_mask) != 0u) {
			SetMobBaseResistance(mob, static_cast<int>(i),
				(elemental_m_immune & bit) != 0u ? 100 : 50);
		}
		else if(bit == IMM_CHARM) {
			SetMobBaseResistance(mob, static_cast<int>(i), 100);
		}
		else if((bit & physical_mask) != 0u &&
				mob->base_resistance[i] < 50) {
			/* resist fisica, senza abbassare un'eventuale immunita' (+100). */
			SetMobBaseResistance(mob, static_cast<int>(i), 50);
		}
	}
}

static constexpr int kProcLowBandMaxInclusive = 3;
static constexpr int kProcSoloFireshieldMinMobLevel = 50;
static constexpr int kProcSoloBossFireshieldLowBandMinLevel = 46; /* > 45 */
/** Solitaria band 4+: corridoio da 30% a 80% (band 4-9), +10% per fascia. */
static constexpr int kProcSoloCorridorSancPctBand4 = 30;
static constexpr int kProcSoloCorridorSancPctPerBand = 10;
/** Solitaria band 4+: tesoro da 50% a 100% (band 4-9), +10% per fascia. */
static constexpr int kProcSoloTreasureSancPctBand4 = 50;
static constexpr int kProcSoloTreasureSancPctPerBand = 10;
static constexpr int kProcGroupSancBonusPct = 10;
static constexpr int kProcGroupTrapFireshieldPct = 50;
static constexpr int kProcGroupHighFactorFireshieldPct = 30;

[[nodiscard]] static int procarea_solo_normals_sanc_chance(int band, bool treasure_room) {
	if(band <= kProcLowBandMaxInclusive) {
		return 0;
	}
	const int steps = band - (kProcLowBandMaxInclusive + 1);
	if(treasure_room) {
		return std::min(100, kProcSoloTreasureSancPctBand4 + steps * kProcSoloTreasureSancPctPerBand);
	}
	return std::min(100, kProcSoloCorridorSancPctBand4 + steps * kProcSoloCorridorSancPctPerBand);
}

[[nodiscard]] static int procarea_group_normals_sanc_chance(int band, bool treasure_room) {
	return std::min(100,
					procarea_solo_normals_sanc_chance(band, treasure_room) + kProcGroupSancBonusPct);
}

[[nodiscard]] static bool procarea_is_trap_context(ProcMobKind kind, ProcMobClassContext class_ctx) {
	return kind == ProcMobKind::Trap || class_ctx == ProcMobClassContext::Trap;
}

static void procarea_maybe_fireshield(char_data* mob, int mob_level, int min_level, int chance_pct) {
	if(mob == nullptr || mob_level < min_level || chance_pct <= 0) {
		return;
	}
	if(chance_pct >= 100 || number(0, 99) < chance_pct) {
		SET_BIT(mob->specials.affected_by, AFF_FIRESHIELD);
	}
}

static void procarea_apply_solo_boss_fireshield(char_data* mob, int mob_level, int band) {
	if(mob == nullptr || mob_level < kProcSoloFireshieldMinMobLevel) {
		return;
	}
	if(band <= kProcLowBandMaxInclusive) {
		if(mob_level >= kProcSoloBossFireshieldLowBandMinLevel) {
			SET_BIT(mob->specials.affected_by, AFF_FIRESHIELD);
		}
		return;
	}
	SET_BIT(mob->specials.affected_by, AFF_FIRESHIELD);
}

static void procarea_apply_scaling_affects(char_data* mob, float eq_index, int template_band,
										   int group_max_level, ProcMobKind kind,
										   ProcMobClassContext class_ctx, bool solo_mode) {
	if(mob == nullptr) {
		return;
	}

	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int mob_level = procarea_spawn_level(group_max_level, band, kind);
	const bool trap_ctx = procarea_is_trap_context(kind, class_ctx);

	if(kind == ProcMobKind::Boss) {
		procarea_apply_boss_elemental_traits(mob);
		SET_BIT(mob->specials.affected_by, AFF_SANCTUARY);
		if(solo_mode) {
			procarea_apply_solo_boss_fireshield(mob, mob_level, band);
		} else {
			SET_BIT(mob->specials.affected_by, AFF_FIRESHIELD);
		}
		return;
	}

	if(trap_ctx) {
		SET_BIT(mob->specials.affected_by, AFF_SANCTUARY);
		if(solo_mode) {
			return;
		}
		procarea_maybe_fireshield(mob, mob_level, 0, kProcGroupTrapFireshieldPct);
		return;
	}

	if(solo_mode) {
		if(band <= kProcLowBandMaxInclusive) {
			return;
		}
		const bool treasure_room = class_ctx == ProcMobClassContext::Treasure;
		const int sanc_pct = procarea_solo_normals_sanc_chance(band, treasure_room);
		if(sanc_pct > 0 && number(0, 99) < sanc_pct) {
			SET_BIT(mob->specials.affected_by, AFF_SANCTUARY);
		}
		return;
	}

	const bool treasure_room = class_ctx == ProcMobClassContext::Treasure;
	const int sanc_pct = procarea_group_normals_sanc_chance(band, treasure_room);
	if(sanc_pct > 0 && number(0, 99) < sanc_pct) {
		SET_BIT(mob->specials.affected_by, AFF_SANCTUARY);
		if(procarea_legacy_combat_factor(eq_index) >= 0.75f &&
		   mob_level >= kProcSoloFireshieldMinMobLevel) {
			procarea_maybe_fireshield(mob, mob_level, kProcSoloFireshieldMinMobLevel,
									  kProcGroupHighFactorFireshieldPct);
		}
	}
}

[[nodiscard]] static float procarea_party_power_mult(int party_size) {
	const int clamped = std::clamp(party_size, 1, PROCAREA_PARTY_SIZE_CAP);
	const int extra = std::max(0, clamped - PROCAREA_PARTY_BASE_SIZE);
	return 1.0f + static_cast<float>(extra) * PROCAREA_PARTY_EXTRA_MULT;
}

[[nodiscard]] static bool procarea_room_has_pc(const struct room_data* rp) {
	if(rp == nullptr) {
		return false;
	}
	for(const char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
		if(IS_PC(ch)) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] static int procarea_room_runtime_mob_count(const struct room_data* rp) {
	int count = 0;
	if(rp == nullptr) {
		return 0;
	}
	for(const char_data* mob = rp->people; mob != nullptr; mob = mob->next_in_room) {
		if(procarea_is_runtime_mob(mob) && !is_hireling_mob(mob)) {
			++count;
		}
	}
	return count;
}

/** Rinforzi densita': Normal sparsi, mai in room con PG / entrance / boss. */
static int procarea_spawn_density_reinforcements(ProcAreaInstance& inst, int need) {
	if(need <= 0 || !inst.crystal_resolved) {
		return 0;
	}
	if(inst.cached_layout.size() != inst.room_vnums.size()) {
		return 0;
	}

	struct Candidate {
		size_t index;
		int mobs;
	};
	std::vector<Candidate> candidates;
	candidates.reserve(inst.room_vnums.size());
	for(size_t i = 0; i < inst.cached_layout.size(); ++i) {
		const ProcArchetype type = inst.cached_layout[i].type;
		if(type == ProcArchetype::Entrance || type == ProcArchetype::Boss) {
			continue;
		}
		const long vnum = inst.room_vnums[i];
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr || procarea_room_has_pc(rp)) {
			continue;
		}
		candidates.push_back(Candidate{i, procarea_room_runtime_mob_count(rp)});
	}
	if(candidates.empty()) {
		return 0;
	}

	const ProcAreaDifficulty& diff = inst.cached_diff;
	int spawned = 0;
	while(spawned < need && !candidates.empty()) {
		int min_mobs = candidates[0].mobs;
		for(const Candidate& c : candidates) {
			min_mobs = std::min(min_mobs, c.mobs);
		}
		std::vector<size_t> pool;
		for(size_t ci = 0; ci < candidates.size(); ++ci) {
			if(candidates[ci].mobs == min_mobs) {
				pool.push_back(ci);
			}
		}
		const size_t pick = pool[static_cast<size_t>(number(0, static_cast<int>(pool.size()) - 1))];
		const size_t room_i = candidates[pick].index;
		const long vnum = inst.room_vnums[room_i];
		const ProcArchetype type = inst.cached_layout[room_i].type;
		const ProcMobClassContext ctx = (type == ProcArchetype::Treasure) ?
											ProcMobClassContext::Treasure :
											ProcMobClassContext::Corridor;

		char_data* mob = procarea_spawn_scaled_mob(
			vnum, diff.effective_band, diff.eq_index, diff.group_max_level, ProcMobKind::Normal,
			inst.theme_id, &inst, false, -1, ctx, false, inst.party_power_mult, true);
		if(mob == nullptr) {
			break;
		}
		++spawned;
		candidates[pick].mobs += 1;
	}
	return spawned;
}

static int procarea_try_density_reinforce(ProcAreaInstance& inst, int new_party_size) {
	const int dens_old =
		std::clamp(inst.party_size_at_density, 1, PROCAREA_PARTY_DENSITY_CAP);
	const int dens_new = std::clamp(new_party_size, 1, PROCAREA_PARTY_DENSITY_CAP);
	if(dens_new <= dens_old || inst.density_anchor_mobs <= 0 ||
	   inst.density_size_at_anchor <= 0) {
		return 0;
	}
	const float d_anchor = procarea_party_density_mult(inst.density_size_at_anchor);
	const float d_new = procarea_party_density_mult(dens_new);
	if(d_anchor <= 0.01f || d_new <= d_anchor) {
		return 0;
	}
	const int target = static_cast<int>(
		std::lround(static_cast<float>(inst.density_anchor_mobs) * d_new / d_anchor));
	const int need = std::max(0, target - inst.density_quota_filled);
	if(need <= 0) {
		return 0;
	}
	const int spawned = procarea_spawn_density_reinforcements(inst, need);
	inst.density_quota_filled += spawned;
	mudlog(LOG_CHECK,
		   "procarea: instance %d density reinforce %d->%d PG need %d spawned %d (quota %d/%d)",
		   inst.id, dens_old, dens_new, need, spawned, inst.density_quota_filled, target);
	return spawned;
}

[[nodiscard]] static float procarea_solo_kind_mult(ProcMobKind kind) {
	switch(kind) {
	case ProcMobKind::Boss:
		return 0.85f;
	case ProcMobKind::Trap:
		return 0.78f;
	default:
		return 0.70f;
	}
}

/** Solo: combattimento due fasce sotto. Fascia mostrata, stanze e premi restano quelli della run. */
static constexpr int kProcSoloCombatBandLag = 2;

[[nodiscard]] static int procarea_combat_band(int template_band, bool solo_mode) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(!solo_mode) {
		return band;
	}
	return std::max(0, band - kProcSoloCombatBandLag);
}

[[nodiscard]] static float procarea_combat_power(float eq_index, int template_band, bool solo_mode) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int combat_band = procarea_combat_band(band, solo_mode);
	if(combat_band == band) {
		return eq_index;
	}
	const float shifted =
		eq_index - (kProcPowerBandThresholds[band] - kProcPowerBandThresholds[combat_band]);
	return std::max(PROCAREA_POWER_SCALE_MIN, shifted);
}

/* Scala la distanza da "nudo" (AC 100): factor > 1 da' sempre piu' armatura,
 * anche quando l'AC di partenza e' positiva.
 * Tetto AC: -100 in fascia 1, -200 in fascia 20. */
[[nodiscard]] static int procarea_armor_floor(int template_band) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	return -100 - (100 * band) / std::max(1, PROCAREA_TEMPLATE_BANDS - 1);
}

/* Tetto damroll: 40 in fascia 1, 100 in fascia 20. Sotto la fascia 10
 * la scala resta sotto 40, quindi il danno basso non cambia. */
[[nodiscard]] static int procarea_damroll_cap(int template_band) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	return 40 + (60 * band) / std::max(1, PROCAREA_TEMPLATE_BANDS - 1);
}

[[nodiscard]] static int procarea_scale_armor(int armor, float factor, int template_band) {
	const int scaled = 100 - static_cast<int>(static_cast<float>(100 - armor) * factor);
	return std::max(procarea_armor_floor(template_band), scaled);
}

static void procarea_apply_power_delta(char_data* mob, float delta, int template_band) {
	if(mob == nullptr || delta <= 0.0f) {
		return;
	}

	mob->points.max_hit = std::max(1, static_cast<int>(mob->points.max_hit * delta));
	mob->points.hit = std::max(1, static_cast<int>(mob->points.hit * delta));
	mob->points.damroll = static_cast<sbyte>(std::clamp(
		static_cast<int>(mob->points.damroll * delta), -30, procarea_damroll_cap(template_band)));
	mob->points.armor = procarea_scale_armor(mob->points.armor, delta, template_band);

	const float dice_delta = std::sqrt(delta);
	if(mob->specials.damnodice > 0) {
		mob->specials.damnodice = static_cast<ubyte>(std::clamp(
			static_cast<int>(mob->specials.damnodice * dice_delta), 1, 50));
	}
	if(mob->specials.damsizedice > 0) {
		mob->specials.damsizedice = static_cast<ubyte>(std::clamp(
			static_cast<int>(mob->specials.damsizedice * dice_delta), 1, 127));
	}
	mob->points.hitroll = static_cast<sbyte>(std::clamp(
		static_cast<int>(mob->points.hitroll * dice_delta), -50, 50));
}

[[nodiscard]] static bool procarea_is_runtime_mob(const char_data* mob) {
	return mob != nullptr && IS_NPC(mob) && mob->nr == -1 &&
		   !IS_SET(mob->specials.act, ACT_POLYSELF);
}

static void procarea_rescale_instance_mobs(const ProcAreaInstance& inst, float delta) {
	if(delta <= 1.0f) {
		return;
	}
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(char_data* mob = rp->people; mob != nullptr; mob = mob->next_in_room) {
			if(procarea_is_runtime_mob(mob) && !is_hireling_mob(mob)) {
				procarea_apply_power_delta(
					mob, delta, procarea_combat_band(inst.effective_band, inst.solo_mode));
			}
		}
	}
}

[[nodiscard]] static int procarea_count_pcs_in_instance(const ProcAreaInstance& inst) {
	int count = 0;
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			if(IS_PC(ch)) {
				++count;
			}
		}
	}
	return count;
}

static void procarea_echo_to_instance_pcs(const ProcAreaInstance& inst, const char* msg) {
	if(msg == nullptr) {
		return;
	}
	std::unordered_set<char_data*> sent;
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			if(IS_PC(ch) && ch->desc != nullptr && sent.insert(ch).second) {
				send_to_char(msg, ch);
			}
		}
	}
}

void notify_instance_party(const ProcAreaInstance& inst, const char* msg) {
	if(msg == nullptr) {
		return;
	}
	std::unordered_set<char_data*> sent;
	auto deliver = [&](char_data* member) {
		if(member == nullptr || !IS_PC(member) || member->desc == nullptr) {
			return;
		}
		if(sent.insert(member).second) {
			send_to_char(msg, member);
		}
	};
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			deliver(ch);
		}
	}
	if(!inst.owner_name.empty()) {
		deliver(get_char(inst.owner_name.c_str()));
	}
	for(const std::string& name : inst.member_names) {
		deliver(get_char(name.c_str()));
	}
}

/** AC: -100 (corazza piena) … 100 (nudo). Migliorare = abbassare il valore. */
static constexpr int kProcSoloArmorAnchor = 50;

[[nodiscard]] static int procarea_solo_entry_armor(ProcMobKind kind, int entry_level) {
	const int lvl = std::clamp(entry_level, PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	int drop = 20 + lvl / 6;
	switch(kind) {
	case ProcMobKind::Boss:
		drop = 38 + lvl / 3;
		break;
	case ProcMobKind::Trap:
		drop = 28 + lvl / 4;
		break;
	default:
		break;
	}
	return std::clamp(kProcSoloArmorAnchor - drop, -100, kProcSoloArmorAnchor);
}

// Fascia 0 tiene meta' del pavimento di livello; fascia 19 il pavimento pieno.
[[nodiscard]] static float procarea_solo_floor_band_scale(int template_band) {
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const float t = static_cast<float>(band) /
					static_cast<float>(std::max(1, PROCAREA_TEMPLATE_BANDS - 1));
	return 0.50f + 0.50f * t;
}

[[nodiscard]] static int procarea_scale_floor_int(int value, float scale, int min_v) {
	return std::max(min_v, static_cast<int>(std::lround(static_cast<float>(value) * scale)));
}

static void procarea_apply_entry_combat_floor(char_data* mob, ProcMobKind kind, int entry_max_hit,
											  int entry_level, int template_band) {
	if(mob == nullptr || entry_max_hit <= 0 || entry_level <= 0) {
		return;
	}

	int hp_pct = 85;
	switch(kind) {
	case ProcMobKind::Boss:
		hp_pct = 115;
		break;
	case ProcMobKind::Trap:
		hp_pct = 95;
		break;
	default:
		break;
	}
	const int min_hp = std::max(1, entry_max_hit * hp_pct / 100);
	if(mob->points.max_hit < min_hp) {
		mob->points.max_hit = min_hp;
		mob->points.hit = min_hp;
	}

	const int lvl = std::clamp(entry_level, PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	const float floor_scale = procarea_solo_floor_band_scale(template_band);
	int min_damroll = lvl / 4;
	int min_hitroll = lvl / 6;
	if(kind == ProcMobKind::Boss) {
		min_damroll += 2;
		min_hitroll += 2;
	} else if(kind == ProcMobKind::Trap) {
		min_damroll += 1;
		min_hitroll += 1;
	}
	min_damroll = procarea_scale_floor_int(min_damroll, floor_scale, 1);
	min_hitroll = procarea_scale_floor_int(min_hitroll, floor_scale, 0);
	mob->points.damroll =
		static_cast<sbyte>(std::max(static_cast<int>(mob->points.damroll), min_damroll));
	mob->points.hitroll =
		static_cast<sbyte>(std::max(static_cast<int>(mob->points.hitroll), min_hitroll));

	if(mob->specials.damnodice > 0) {
		const int min_n = procarea_scale_floor_int(std::clamp(2 + lvl / 20, 2, 8), floor_scale, 1);
		mob->specials.damnodice = static_cast<ubyte>(
			std::max(static_cast<int>(mob->specials.damnodice), min_n));
	}
	if(mob->specials.damsizedice > 0) {
		const int min_s = procarea_scale_floor_int(std::clamp(4 + lvl / 15, 4, 10), floor_scale, 2);
		mob->specials.damsizedice = static_cast<ubyte>(
			std::max(static_cast<int>(mob->specials.damsizedice), min_s));
	}

	const int armor_cap = procarea_solo_entry_armor(kind, entry_level);
	mob->points.armor = static_cast<sh_int>(
		std::min(static_cast<int>(mob->points.armor), armor_cap));
}

static void procarea_scale_mob(char_data* mob, float eq_index, int template_band,
							   int group_max_level, ProcMobKind kind,
							   ProcMobClassContext class_ctx, bool solo_mode,
							   float party_power_mult, const ProcAreaInstance* inst) {
	if(mob == nullptr) {
		return;
	}

	const int combat_band = procarea_combat_band(template_band, solo_mode);
	const float combat_power = procarea_combat_power(eq_index, template_band, solo_mode);
	const float base_ratio = procarea_combat_ratio(combat_power);
	float ratio = base_ratio;
	if(kind == ProcMobKind::Boss) {
		ratio *= 1.12f;
		ratio = std::min(ratio, std::max(3.0f, base_ratio * 1.12f));
	} else if(kind == ProcMobKind::Trap) {
		ratio *= 0.92f;
	}

	if(solo_mode) {
		ratio *= procarea_solo_kind_mult(kind);
		if(inst != nullptr && inst->solo_toughness_mult > 0.0f &&
		   inst->solo_toughness_mult < 0.999f) {
			ratio *= inst->solo_toughness_mult;
		}
	} else if(party_power_mult > 1.0f) {
		ratio *= party_power_mult;
	}

	float combat_ratio = ratio;
	float armor_ratio = ratio;
	if(inst != nullptr && inst->crystal_resolved) {
		combat_ratio *= inst->crystal_mob_mult;
		armor_ratio *= std::sqrt(inst->crystal_mob_mult);
	}

	mob->points.max_hit = std::max(1, static_cast<int>(mob->points.max_hit * combat_ratio));
	mob->points.hit = mob->points.max_hit;

	mob->points.damroll = static_cast<sbyte>(std::clamp(
		static_cast<int>(mob->points.damroll * combat_ratio), -30,
		procarea_damroll_cap(combat_band)));
	mob->points.armor = procarea_scale_armor(mob->points.armor, armor_ratio, combat_band);

	const float dice_ratio = std::sqrt(combat_ratio);
	if(mob->specials.damnodice > 0) {
		mob->specials.damnodice = static_cast<ubyte>(std::clamp(
			static_cast<int>(mob->specials.damnodice * dice_ratio), 1, 50));
	}
	if(mob->specials.damsizedice > 0) {
		mob->specials.damsizedice = static_cast<ubyte>(std::clamp(
			static_cast<int>(mob->specials.damsizedice * dice_ratio), 1, 127));
	}
	mob->points.hitroll = static_cast<sbyte>(std::clamp(
		static_cast<int>(mob->points.hitroll * dice_ratio), -50, 50));

	procarea_apply_scaling_affects(mob, eq_index, template_band, group_max_level, kind, class_ctx,
								   solo_mode);

	if(group_max_level > 0) {
		GET_LEVEL(mob, WARRIOR_LEVEL_IND) =
			procarea_spawn_level(group_max_level, template_band, kind);
	}

	if(inst != nullptr && inst->solo_mode && inst->entry_max_hit > 0) {
		procarea_apply_entry_combat_floor(mob, kind, inst->entry_max_hit, inst->group_max_level,
										  template_band);
	}
}

static void procarea_apply_air_room_flight(char_data* mob, long room_vnum) {
	if(mob == nullptr || !IS_NPC(mob)) {
		return;
	}
	const struct room_data* rp = real_roomp(room_vnum);
	if(rp != nullptr && rp->sector_type == SECT_AIR) {
		SET_BIT(mob->specials.affected_by, AFF_FLYING);
	}
}

static char_data* procarea_spawn_scaled_mob(long room_vnum, int template_band, float eq_index,
											int group_max_level, ProcMobKind kind, int theme_id,
											ProcAreaInstance* inst, bool follow_anchor_sentinel,
											int add_slot, ProcMobClassContext class_ctx,
											bool solo_mode, float party_power_mult,
											bool solo_owner_is_basher,
											const char_data* boss_for_add) {
	const int archetype = procarea_pick_mob_archetype(theme_id, kind == ProcMobKind::Trap);
	char_data* mob = procarea_create_mob(archetype, eq_index, template_band, group_max_level, kind,
										 inst, follow_anchor_sentinel, add_slot, class_ctx,
										 solo_mode, party_power_mult, solo_owner_is_basher,
										 boss_for_add);
	if(mob == nullptr) {
		mudlog(LOG_ERROR, "procarea: scaled spawn failed room %ld", room_vnum);
		return nullptr;
	}
	char_to_room(mob, room_vnum);
	procarea_apply_air_room_flight(mob, room_vnum);
	return mob;
}

static void procarea_link_boss_add(char_data* add, char_data* boss) {
	procarea_link_anchor_add(add, boss);
}

static void procarea_link_anchor_add(char_data* add, char_data* anchor) {
	if(add == nullptr || anchor == nullptr || add->master != nullptr) {
		return;
	}
	add->master = anchor;
	follow_type* link = nullptr;
	CREATE(link, follow_type, 1);
	link->follower = add;
	link->next = anchor->followers;
	anchor->followers = link;
	SET_BIT(add->specials.affected_by, AFF_GROUP);
}

[[nodiscard]] static bool procarea_is_treasure_hoard(const struct obj_data* obj) {
	return obj != nullptr && obj->item_number == -1 &&
		   obj->char_vnum == kProcTreasureHoardObj;
}

static struct obj_data* procarea_create_runtime_obj(int logical_vnum) {
	struct obj_data* obj = nullptr;
	CREATE(obj, struct obj_data, 1);
	if(obj == nullptr) {
		return nullptr;
	}
	clear_object(obj);
	obj->char_vnum = logical_vnum;
	obj->item_number = -1;
	obj->next = object_list;
	object_list = obj;
	return obj;
}

static const char* const kTreasureHoardDescriptions[] = {
	"Detriti e metallo contorto nascondono un forziere sigillato dalle rune effimere.",
	"Tra scorie e lamiere contorte si intravede un forziere chiuso da sigilli runici instabili.",
	"Un cumulo di detriti metallici cela un forziere sigillato da rune che vacillano nel vuoto.",
	"Frammenti d'acciaio piegato e macerie nascondono un forziere ancora sigillato da rune effimere.",
};

static struct obj_data* procarea_create_treasure_hoard() {
	struct obj_data* hoard = procarea_create_runtime_obj(kProcTreasureHoardObj);
	if(hoard == nullptr) {
		return nullptr;
	}
	const int desc_idx = number(0, static_cast<int>(sizeof(kTreasureHoardDescriptions) /
													 sizeof(kTreasureHoardDescriptions[0])) -
										1);
	hoard->name = strdup("cumulo forziere tesoro sigillo reliquie");
	hoard->short_description = strdup("un cumulo sigillato del tesoro");
	hoard->description = strdup(kTreasureHoardDescriptions[desc_idx]);
	hoard->obj_flags.type_flag = ITEM_CONTAINER;
	hoard->obj_flags.wear_flags = 0;
	hoard->obj_flags.value[0] = 10000;
	hoard->obj_flags.value[1] = CONT_CLOSEABLE | CONT_CLOSED | CONT_LOCKED;
	hoard->obj_flags.value[2] = -1;
	hoard->obj_flags.weight = 1;
	hoard->obj_flags.cost = 0;
	return hoard;
}

[[nodiscard]] static struct obj_data* procarea_find_treasure_hoard(long room_vnum) {
	struct room_data* rp = real_roomp(room_vnum);
	if(rp == nullptr) {
		return nullptr;
	}
	for(struct obj_data* obj = rp->contents; obj != nullptr; obj = obj->next_content) {
		if(procarea_is_treasure_hoard(obj)) {
			return obj;
		}
	}
	return nullptr;
}

[[nodiscard]] static bool procarea_valid_instance_room(long room_vnum) {
	const struct room_data* rp = real_roomp(room_vnum);
	return rp != nullptr && rp->number == room_vnum;
}

static void procarea_safe_send_to_room(long room_vnum, const char* msg) {
	if(msg == nullptr || !procarea_valid_instance_room(room_vnum)) {
		return;
	}
	send_to_room(msg, static_cast<int>(room_vnum));
}

static void procarea_ensure_treasure_obj_strings(struct obj_data* obj) {
	if(obj == nullptr) {
		return;
	}
	if(obj->name == nullptr || obj->name[0] == '\0') {
		if(obj->name != nullptr) {
			free(obj->name);
		}
		obj->name = strdup("reliquia effimera tesoro");
	}
	if(obj->short_description == nullptr || obj->short_description[0] == '\0') {
		if(obj->short_description != nullptr) {
			free(obj->short_description);
		}
		obj->short_description = strdup("una reliquia effimera");
	}
}

static void procarea_announce_treasure_item(char_data* ch, struct obj_data* item, long room_vnum,
											bool forged) {
	if(item == nullptr) {
		return;
	}
	procarea_ensure_treasure_obj_strings(item);
	if(ch != nullptr) {
		if(forged) {
			act("Dal cumulo emerge $p, forgiato dalle rune della dimensione!", FALSE, ch, item,
				nullptr, TO_CHAR);
		} else {
			act("Dal cumulo emerge $p!", FALSE, ch, item, nullptr, TO_CHAR);
		}
		act("Dal cumulo emerge $p!", TRUE, ch, item, nullptr, TO_ROOM);
		return;
	}

	const char* const label =
		item->short_description != nullptr ? item->short_description : "una reliquia effimera";
	std::ostringstream room_msg;
	room_msg << "Dal cumulo emerge " << label;
	if(forged) {
		room_msg << ", forgiato dalle rune della dimensione";
	}
	room_msg << "!\n\r";
	procarea_safe_send_to_room(room_vnum, room_msg.str().c_str());
}

[[nodiscard]] static std::string procarea_capitalize_label(std::string_view label) {
	std::string s(label);
	capitalize_mud_text(s);
	return s;
}

[[nodiscard]] static const char* procarea_mob_display_name(const char_data* mob) {
	if(mob == nullptr) {
		return "il custode della dimensione";
	}
	if(mob->player.short_descr != nullptr && mob->player.short_descr[0] != '\0') {
		return mob->player.short_descr;
	}
	if(mob->player.long_descr != nullptr && mob->player.long_descr[0] != '\0') {
		return mob->player.long_descr;
	}
	if(GET_NAME(mob) != nullptr && GET_NAME(mob)[0] != '\0') {
		return GET_NAME(mob);
	}
	return "il custode della dimensione";
}

[[nodiscard]] static bool procarea_room_in_instance(const ProcAreaInstance& inst, long vnum) {
	return std::find(inst.room_vnums.begin(), inst.room_vnums.end(), vnum) !=
		   inst.room_vnums.end();
}

static char_data* procarea_pick_treasure_opener(const ProcAreaInstance& inst, long prefer_room) {
	if(prefer_room > 0 && procarea_room_in_instance(inst, prefer_room)) {
		if(struct room_data* rp = real_roomp(prefer_room); rp != nullptr) {
			for(char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
				if(IS_PC(ch)) {
					return ch;
				}
			}
		}
	}
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			if(IS_PC(ch)) {
				return ch;
			}
		}
	}
	for(const std::string& name : inst.member_names) {
		if(char_data* ch = get_char(name.c_str());
		   ch != nullptr && IS_PC(ch) && procarea_room_in_instance(inst, ch->in_room)) {
			return ch;
		}
	}
	return nullptr;
}

static void procarea_release_all_treasures(ProcAreaInstance& inst, char_data* opener);

void break_treasure_seals(ProcAreaInstance& inst, const char_data* boss) {
	if(inst.boss_key_dropped || inst.treasure_vnums.empty()) {
		return;
	}
	inst.boss_key_dropped = true;
	const long boss_room = boss != nullptr ? boss->in_room : 0;
	char_data* opener = procarea_pick_treasure_opener(inst, boss_room);
	procarea_release_all_treasures(inst, opener);

	const bool boss_female = boss != nullptr && GET_SEX(boss) == SEX_FEMALE;
	std::ostringstream msg;
	msg << "\n\r$c0014" << procarea_capitalize_label(procarea_mob_display_name(boss))
		<< " cade: le rune dei cumuli si incrinano e cedono con "
		<< (boss_female ? "lei" : "lui") << ".$c0007\n\r"
		<< "$c0010I sigilli cedono su ogni cumulo:$c0007 oro e reliquie effimere giacciono nelle stanze del tesoro.\n\r"
		<< "Recati a raccogliere il bottino.\n\r";
	const std::string message = msg.str();
	notify_instance_party(inst, message.c_str());
}

/** Oro scalato dal cristallo (solo a cristallo scelto). 0 resta 0; un importo
 *  positivo resta almeno 1 (mai azzerato dall'arrotondamento); tetto INT_MAX. */
[[nodiscard]] static int procarea_crystal_scale_gold(const ProcAreaInstance& inst, int gold) {
	if(gold <= 0 || !inst.crystal_resolved) {
		return gold;
	}
	const float gold_mult = procarea_crystal_balance(static_cast<int>(inst.crystal_tier)).gold_mult;
	const long long scaled =
		std::llround(static_cast<double>(gold) * static_cast<double>(gold_mult));
	return static_cast<int>(std::clamp(scaled, 1LL, static_cast<long long>(INT_MAX)));
}

[[nodiscard]] static int procarea_treasure_gold_amount(const ProcAreaInstance& inst) {
	const float factor = procarea_eq_factor(inst.group_eq_index);
	const int band = std::clamp(inst.effective_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const float eq_part = inst.group_eq_index * (0.55f + factor * 0.45f);
	const int band_part = 100 + band * 125;
	const float jitter = 0.85f + static_cast<float>(number(0, 30)) / 100.0f;
	return std::max(50, static_cast<int>((eq_part + band_part) * jitter * 50.0f));
}

[[nodiscard]] static long procarea_reward_shield_vnum(int template_band) {
	const int band = std::clamp(template_band, 0, PROCAREA_REWARD_SHIELD_COUNT - 1);
	return procarea_reward_shield_vnum_for_band(band);
}

[[nodiscard]] static int procarea_find_free_affect_slot(struct obj_data* obj) {
	if(obj == nullptr) {
		return -1;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == APPLY_NONE) {
			return i;
		}
	}
	return -1;
}

[[nodiscard]] static unsigned procarea_roll_elemental_resist() {
	static constexpr unsigned kElemental[] = {
		IMM_FIRE,
		IMM_COLD,
		IMM_ELEC,
		IMM_ENERGY,
		IMM_ACID,
	};
	return kElemental[number(0, static_cast<int>(std::size(kElemental)) - 1)];
}

/** 85% pierce, 14.5% slash, 0.5% blunt (su 10000). */
[[nodiscard]] static unsigned procarea_roll_physical_resist() {
	const int roll = number(0, 9999);
	if(roll < 8500) {
		return IMM_PIERCE;
	}
	if(roll < 9950) {
		return IMM_SLASH;
	}
	return IMM_BLUNT;
}

/** 5% resistenza fisica solo se consentita (body), altrimenti elementale. */
[[nodiscard]] static unsigned procarea_roll_gear_resist(bool allow_physical) {
	if(allow_physical && number(0, 99) < 5) {
		return procarea_roll_physical_resist();
	}
	return procarea_roll_elemental_resist();
}

[[nodiscard]] static bool procarea_shield_bonus_used(const struct obj_data* obj, int location) {
	if(obj == nullptr) {
		return false;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == location) {
			return true;
		}
	}
	return false;
}

/** hit&dam ↔ hit/dam; hit&sp ↔ hit/sp; ramo dam ↔ ramo sp (hit&sp incluso). */
[[nodiscard]] static bool procarea_shield_bonus_allowed(const struct obj_data* obj, int location) {
	if(obj == nullptr) {
		return false;
	}
	if(procarea_shield_bonus_used(obj, location)) {
		return false;
	}
	const bool has_hitndam = procarea_shield_bonus_used(obj, APPLY_HITNDAM);
	const bool has_hitnsp = procarea_shield_bonus_used(obj, APPLY_HITNSP);
	const bool has_damroll = procarea_shield_bonus_used(obj, APPLY_DAMROLL);
	const bool has_hitroll = procarea_shield_bonus_used(obj, APPLY_HITROLL);
	const bool has_spellpower = procarea_shield_bonus_used(obj, APPLY_SPELLPOWER);
	const bool has_dam = has_hitndam || has_damroll;
	const bool has_sp_side = has_spellpower || has_hitnsp;

	if(has_hitndam && (location == APPLY_DAMROLL || location == APPLY_HITROLL ||
					   location == APPLY_HITNSP)) {
		return false;
	}
	if(has_hitnsp && (location == APPLY_HITROLL || location == APPLY_SPELLPOWER ||
					  location == APPLY_DAMROLL || location == APPLY_HITNDAM)) {
		return false;
	}
	if((has_damroll || has_hitroll) && location == APPLY_HITNDAM) {
		return false;
	}
	if((has_hitroll || has_spellpower) && location == APPLY_HITNSP) {
		return false;
	}
	if(has_sp_side && (location == APPLY_DAMROLL || location == APPLY_HITNDAM)) {
		return false;
	}
	if(has_dam && (location == APPLY_SPELLPOWER || location == APPLY_HITNSP)) {
		return false;
	}
	if(has_dam && !has_sp_side && location == APPLY_SPELLFAIL) {
		return false;
	}
	return true;
}

// Curva bonus premio su 20 fasce: B0=0.20, B13=1.45 (ex F17), B19=1.60.
[[nodiscard]] static float procarea_shield_band_factor(int band) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(b <= 13) {
		return 0.20f + (1.45f - 0.20f) * static_cast<float>(b) / 13.0f;
	}
	return 1.45f + (1.60f - 1.45f) * static_cast<float>(b - 13) / 6.0f;
}

[[nodiscard]] static int procarea_shield_bonus_count(int group_max_level) {
	const int level = std::clamp(group_max_level, PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	if(level <= 10) {
		return 1;
	}
	if(level <= 20) {
		return 2;
	}
	if(level <= 35) {
		return 3;
	}
	if(level <= 50) {
		return 4;
	}
	return PROCAREA_REWARD_BONUS_MAX;
}

static void procarea_shield_scaled_range(int ref_min, int ref_max, float scale, int& lo, int& hi) {
	lo = std::max(1, static_cast<int>(std::lround(static_cast<float>(ref_min) * scale)));
	hi = std::max(lo, static_cast<int>(std::lround(static_cast<float>(ref_max) * scale)));
}

// HITROLL / DAMROLL / SPELLPOWER: B0-B8 da scale con hi<=4; da B9 range fissi.
// Scudo damroll/spellpower: hi 6 da B16. Hitroll scudo resta a 5.
static void procarea_combat_flat_range(int band, bool is_shield, int& lo, int& hi) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(b >= 15) {
		lo = is_shield ? 4 : 3;
		hi = 5;
		return;
	}
	if(b >= 13) {
		lo = 3;
		hi = is_shield ? 5 : 4;
		return;
	}
	if(b >= 11) {
		lo = 2;
		hi = is_shield ? 5 : 4;
		return;
	}
	if(b >= 9) {
		lo = 2;
		hi = 4;
		return;
	}
	const float scale = procarea_shield_band_factor(b);
	lo = std::max(1, static_cast<int>(std::lround(1.0f * scale)));
	hi = std::max(lo, static_cast<int>(std::lround(4.0f * scale)));
	hi = std::min(hi, 4);
	lo = std::min(lo, hi);
}

// HITNDAM / HITNSP: B0-B8 da scale (ref gear 3 / scudo 4); da B9 range fissi.
// Scudo hit&dam / hit&sp: hi 6 da B18.
static void procarea_hitndam_range(int band, bool is_shield, int& lo, int& hi) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(b >= 15) {
		lo = is_shield ? 4 : 3;
		hi = is_shield ? 5 : 4;
		return;
	}
	if(b >= 13) {
		lo = 3;
		hi = is_shield ? 5 : 4;
		return;
	}
	if(b >= 11) {
		lo = 2;
		hi = is_shield ? 5 : 4;
		return;
	}
	if(b >= 9) {
		lo = 2;
		hi = is_shield ? 4 : 3;
		return;
	}
	const float scale = procarea_shield_band_factor(b);
	const int ref_max = is_shield ? 4 : 3;
	const int abs_cap = is_shield ? 5 : 4;
	lo = std::max(1, static_cast<int>(std::lround(1.0f * scale)));
	hi = std::max(lo, static_cast<int>(std::lround(static_cast<float>(ref_max) * scale)));
	hi = std::min(hi, abs_cap);
	lo = std::min(lo, hi);
}

/* Premi della Gilda dei Mercenari (mint_quest_reward, tutti i tipi): la banda viene
 * dal livello, quindi il valore massimo di alcuni effetti ha un tetto, pari al
 * massimo che l'effetto avrebbe nella banda di tetto. Il minimo continua a
 * crescere con la banda, mai oltre il massimo. Per i principi la potenza alza il
 * tetto (power_band): piu' sono forti, piu' il premio si apre. Attivo solo finche'
 * vive un ProcQuestRewardCapScope: le Dimensioni Effimere non lo usano.
 * Hitroll, damroll, spellpower e combinazioni: al massimo 2 sotto il livello 50 e
 * 3 al livello 50, scudi compresi, con un minimo sempre almeno 1 sotto il massimo
 * perche' il tiro vari (1-2 e 2-3). Nessun tetto per i principi. */
static bool g_quest_reward_cap_active = false;
static int g_quest_reward_cap_power_band = -1;
static int g_quest_reward_cap_level = 0;

struct ProcQuestRewardCapScope {
	ProcQuestRewardCapScope(int level, int power_band) {
		g_quest_reward_cap_active = true;
		g_quest_reward_cap_level = level;
		g_quest_reward_cap_power_band = power_band;
	}
	~ProcQuestRewardCapScope() {
		g_quest_reward_cap_active = false;
		g_quest_reward_cap_level = 0;
		g_quest_reward_cap_power_band = -1;
	}
	ProcQuestRewardCapScope(const ProcQuestRewardCapScope&) = delete;
	ProcQuestRewardCapScope& operator=(const ProcQuestRewardCapScope&) = delete;
};

/** Banda (0-19) del tetto, -1 = nessun tetto. Nei commenti la fascia (banda + 1). */
[[nodiscard]] static int procarea_quest_reward_cap_band(int location) {
	switch(location) {
	case APPLY_HIT:
		return 6;   /* fascia 7 */
	case APPLY_MANA:
		return 6;   /* fascia 7 */
	case APPLY_HIT_REGEN:
		return 7;   /* fascia 8 */
	case APPLY_MANA_REGEN:
		return 8;   /* fascia 9 */
	case APPLY_SAVE_ALL:
		return 4;   /* fascia 5 */
	case APPLY_SPELLFAIL:
		return 5;   /* fascia 6 */
	case APPLY_HITROLL:
	case APPLY_DAMROLL:
	case APPLY_SPELLPOWER:
	case APPLY_HITNDAM:
	case APPLY_HITNSP:
		if(g_quest_reward_cap_level >= PROCAREA_PC_MAX_LEVEL) {
			return -1;
		}
		return (g_quest_reward_cap_level >= 50) ? 7   /* fascia 8: massimo 3 */
												: 4;  /* fascia 5: massimo 2 */
	default:
		return -1;
	}
}

/** true per hitroll, damroll, spellpower e combinazioni. */
[[nodiscard]] static bool procarea_is_combat_bonus(int location) {
	return location == APPLY_HITROLL || location == APPLY_DAMROLL || location == APPLY_SPELLPOWER ||
		   location == APPLY_HITNDAM || location == APPLY_HITNSP;
}

[[nodiscard]] static bool procarea_shield_modifier_range_base(int location, int band, bool is_shield,
															  int& lo, int& hi, int& sign);

/** Range del |valore| tirato per un bonus premio + segno (+1/-1). false = location senza
 *  tiro (valore fisso 1). Unica fonte dei range: la usano il tiro e il riassunto qualita'. */
[[nodiscard]] static bool procarea_shield_modifier_range(int location, int band, bool is_shield,
														 int& lo, int& hi, int& sign) {
	if(!procarea_shield_modifier_range_base(location, band, is_shield, lo, hi, sign)) {
		return false;
	}
	if(!g_quest_reward_cap_active) {
		return true;
	}
	const int table_band = procarea_quest_reward_cap_band(location);
	if(table_band < 0) {
		return true;
	}
	/* MANA: una banda in meno anche sul tetto dato dalla potenza dei principi. */
	const int power_band = g_quest_reward_cap_power_band - (location == APPLY_MANA ? 1 : 0);
	const int cap_band = std::max(table_band, power_band);
	if(band > cap_band) {
		int cap_lo = 1;
		int cap_hi = 1;
		int cap_sign = 1;
		if(procarea_shield_modifier_range_base(location, cap_band, is_shield, cap_lo, cap_hi, cap_sign)) {
			hi = std::min(hi, cap_hi);
			lo = std::min(lo, hi);
		}
	}
	if(procarea_is_combat_bonus(location) && lo == hi && lo > 1) {
		--lo;  /* qui ci arrivano solo i non principi: 1-2 e 2-3, mai un valore fisso */
	}
	return true;
}

[[nodiscard]] static bool procarea_shield_modifier_range_base(int location, int band, bool is_shield,
															  int& lo, int& hi, int& sign) {
	const float scale = procarea_shield_band_factor(band);
	sign = 1;

	switch(location) {
	case APPLY_HIT:
		procarea_shield_scaled_range(10, 30, scale, lo, hi);
		return true;
	case APPLY_MANA:
		procarea_shield_scaled_range(40, 100, scale, lo, hi);
		return true;
	case APPLY_HIT_REGEN:
	case APPLY_MANA_REGEN:
		procarea_shield_scaled_range(5, 30, scale, lo, hi);
		return true;
	case APPLY_HITROLL:
		procarea_combat_flat_range(band, is_shield, lo, hi);
		return true;
	case APPLY_DAMROLL:
	case APPLY_SPELLPOWER:
		procarea_combat_flat_range(band, is_shield, lo, hi);
		// Scudo: damroll e spellpower fino a 6 da F17.
		if(is_shield && band >= 16) {
			hi = std::max(hi, 6);
		}
		return true;
	case APPLY_HITNDAM:
	case APPLY_HITNSP:
		procarea_hitndam_range(band, is_shield, lo, hi);
		// Scudo: hit&dam e hit&sp fino a 6 da F19.
		if(is_shield && band >= 18) {
			hi = std::max(hi, 6);
		}
		return true;
	case APPLY_SAVE_ALL:
		lo = std::max(1, static_cast<int>(std::lround(2.0f * scale)));
		hi = std::max(lo, static_cast<int>(std::lround(5.0f * scale)));
		sign = -1;
		return true;
	case APPLY_SPELLFAIL: {
		// B0: 5..10, B9: 15..23, B10: 17..26, B12: 20..30, B13: 21..31, B19: 22..34.
		static constexpr int kSpellfailAbsMinByBand[PROCAREA_TEMPLATE_BANDS] = {
			5, 6, 7, 8, 9, 11, 12, 13, 14, 15,
			17, 19, 20, 21, 21, 21, 22, 22, 22, 22,
		};
		static constexpr int kSpellfailAbsMaxByBand[PROCAREA_TEMPLATE_BANDS] = {
			10, 11, 13, 14, 16, 17, 19, 20, 22, 23,
			26, 28, 30, 31, 32, 32, 33, 33, 34, 34,
		};
		const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
		lo = kSpellfailAbsMinByBand[b];
		hi = kSpellfailAbsMaxByBand[b];
		sign = -1;
		return true;
	}
	default:
		return false;
	}
}

[[nodiscard]] static int procarea_roll_shield_bonus_modifier(int location, int band, bool is_shield) {
	int lo = 1;
	int hi = 1;
	int sign = 1;
	if(!procarea_shield_modifier_range(location, band, is_shield, lo, hi, sign)) {
		return 1;
	}
	return sign * number(lo, hi);
}

enum class ProcShieldRollModel {
	Tank,
	Caster,
	Hybrid,
	Generic,
};

struct ProcShieldBonusWeight {
	int location;
	int weight;
};

/** Prevalenza tank: HP, regen, save, melee (niente mana). */
static constexpr ProcShieldBonusWeight kShieldWeightsTank[] = {
	{ APPLY_HIT, 28 },
	{ APPLY_HIT_REGEN, 22 },
	{ APPLY_SAVE_ALL, 18 },
	{ APPLY_DAMROLL, 14 },
	{ APPLY_HITROLL, 10 },
	{ APPLY_HITNDAM, 6 },
};

/** Prevalenza caster: mana, spellpower, hit&sp, regen; niente dam/hitroll/hit regen. */
static constexpr ProcShieldBonusWeight kShieldWeightsCaster[] = {
	{ APPLY_MANA, 26 },
	{ APPLY_SPELLPOWER, 22 },
	{ APPLY_MANA_REGEN, 18 },
	{ APPLY_HITNSP, 12 },
	{ APPLY_SAVE_ALL, 12 },
	{ APPLY_SPELLFAIL, 8 },
	{ APPLY_HIT, 6 },
};

/** Multiclasse: melee-first (dam > sp, hit&dam > hit&sp) + filo caster. */
static constexpr ProcShieldBonusWeight kShieldWeightsHybrid[] = {
	{ APPLY_HIT, 16 },
	{ APPLY_MANA, 14 },
	{ APPLY_SAVE_ALL, 14 },
	{ APPLY_SPELLFAIL, 14 },
	{ APPLY_MANA_REGEN, 12 },
	{ APPLY_HIT_REGEN, 12 },
	{ APPLY_DAMROLL, 12 },
	{ APPLY_HITNDAM, 10 },
	{ APPLY_SPELLPOWER, 8 },
	{ APPLY_HITROLL, 6 },
	{ APPLY_HITNSP, 6 },
};

/** Fallback: peso uniforme. */
static constexpr ProcShieldBonusWeight kShieldWeightsGeneric[] = {
	{ APPLY_HIT, 10 },
	{ APPLY_MANA, 10 },
	{ APPLY_MANA_REGEN, 10 },
	{ APPLY_HIT_REGEN, 10 },
	{ APPLY_DAMROLL, 10 },
	{ APPLY_HITROLL, 10 },
	{ APPLY_SPELLPOWER, 10 },
	{ APPLY_HITNDAM, 10 },
	{ APPLY_SAVE_ALL, 10 },
};

[[nodiscard]] static int procarea_weighted_pick_index(const int* weights, int count) {
	int total = 0;
	for(int i = 0; i < count; ++i) {
		total += weights[i];
	}
	if(total <= 0) {
		return -1;
	}
	int roll = number(1, total);
	for(int i = 0; i < count; ++i) {
		roll -= weights[i];
		if(roll <= 0) {
			return i;
		}
	}
	return count - 1;
}

[[nodiscard]] static int procarea_shield_model_index(ProcShieldRollModel model) {
	switch(model) {
	case ProcShieldRollModel::Tank:
		return 0;
	case ProcShieldRollModel::Caster:
		return 1;
	case ProcShieldRollModel::Hybrid:
		return 2;
	case ProcShieldRollModel::Generic:
		break;
	}
	return 3;
}

[[nodiscard]] static ProcShieldRollModel procarea_shield_model_from_index(int index) {
	switch(index) {
	case 0:
		return ProcShieldRollModel::Tank;
	case 1:
		return ProcShieldRollModel::Caster;
	case 2:
		return ProcShieldRollModel::Hybrid;
	default:
		return ProcShieldRollModel::Generic;
	}
}

[[nodiscard]] static ProcShieldRollModel procarea_shield_archetype_for_char(char_data* ch) {
	if(ch == nullptr) {
		return ProcShieldRollModel::Generic;
	}
	if(IS_MULTI(ch)) {
		return ProcShieldRollModel::Hybrid;
	}
	if(IS_CASTER_N(ch)) {
		return ProcShieldRollModel::Caster;
	}
	if(IS_MELEE(ch)) {
		return ProcShieldRollModel::Tank;
	}
	if(IS_CASTER(ch) && IS_FIGHTER(ch)) {
		return ProcShieldRollModel::Hybrid;
	}
	if(IS_CASTER(ch)) {
		return ProcShieldRollModel::Caster;
	}
	if(IS_FIGHTER(ch)) {
		return ProcShieldRollModel::Tank;
	}
	return ProcShieldRollModel::Generic;
}

template<typename Fn>
static void procarea_for_each_resolved_member(const ProcAreaInstance& inst, Fn&& fn) {
	std::unordered_set<char_data*> seen;
	auto visit = [&](char_data* member) {
		if(member == nullptr || !IS_PC(member) || !seen.insert(member).second) {
			return;
		}
		fn(member);
	};
	if(!inst.owner_name.empty()) {
		visit(get_char(inst.owner_name.c_str()));
	}
	for(const std::string& name : inst.member_names) {
		visit(get_char(name.c_str()));
	}
}

[[nodiscard]] static bool procarea_instance_has_ranger(const ProcAreaInstance& inst) {
	bool found = false;
	procarea_for_each_resolved_member(inst, [&](char_data* member) {
		if(HasClass(member, CLASS_RANGER)) {
			found = true;
		}
	});
	return found;
}

/** PC online risolti nell'instance (owner + member_names, dedup). */
[[nodiscard]] static int procarea_live_party_count(const ProcAreaInstance& inst) {
	int count = 0;
	procarea_for_each_resolved_member(inst, [&](char_data* /*member*/) { ++count; });
	return count;
}

/** Roster iscritto all'istanza (owner + member_names, dedup) - stabile allo spawn. */
[[nodiscard]] static int procarea_roster_pc_count(const ProcAreaInstance& inst) {
	std::unordered_set<std::string_view> names;
	if(!inst.owner_name.empty()) {
		names.insert(inst.owner_name);
	}
	for(const std::string& name : inst.member_names) {
		if(!name.empty()) {
			names.insert(name);
		}
	}
	return std::max(1, static_cast<int>(names.size()));
}

/**
 * Banda usata solo al drop premio (vnum/AC + APPLY + arma).
 * Con 4+ PG live: +1 rispetto a effective_band, cap B9. Spawn mob invariato.
 */
[[nodiscard]] static int procarea_reward_band(const ProcAreaInstance& inst) {
	const int band = std::clamp(inst.effective_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(procarea_live_party_count(inst) >= 4) {
		return std::min(band + 1, PROCAREA_TEMPLATE_BANDS - 1);
	}
	return band;
}

/** Spostamento fascia premio dal cristallo: un tiro per oggetto.
 *  -1 (band_down_pct), +1 (band_up_pct), 0 altrimenti o a cristallo non scelto. */
[[nodiscard]] static int procarea_crystal_band_shift(const ProcAreaInstance& inst) {
	if(!inst.crystal_resolved) {
		return 0;
	}
	const ProcCrystalBalance& bal = procarea_crystal_balance(static_cast<int>(inst.crystal_tier));
	const int roll = number(0, 99);
	if(roll < bal.band_down_pct) {
		return -1;
	}
	if(roll < bal.band_down_pct + bal.band_up_pct) {
		return 1;
	}
	return 0;
}

[[nodiscard]] static ProcShieldRollModel
procarea_pick_shield_roll_model_solo(char_data* solo_ch) {
	/* Solitaria: sempre l'archetype del PG (niente spill caster↔melee). */
	return procarea_shield_archetype_for_char(solo_ch);
}

[[nodiscard]] static ProcShieldRollModel
procarea_pick_shield_roll_model_group(const ProcAreaInstance& inst, char_data* fallback_ch) {
	int weights[4] = { 0, 0, 0, 0 };
	bool has_tank = false;
	bool has_caster = false;
	bool has_hybrid = false;
	bool has_generic = false;

	procarea_for_each_resolved_member(inst, [&](char_data* member) {
		const ProcShieldRollModel archetype = procarea_shield_archetype_for_char(member);
		++weights[procarea_shield_model_index(archetype)];
		switch(archetype) {
		case ProcShieldRollModel::Tank:
			has_tank = true;
			break;
		case ProcShieldRollModel::Caster:
			has_caster = true;
			break;
		case ProcShieldRollModel::Hybrid:
			has_hybrid = true;
			break;
		case ProcShieldRollModel::Generic:
			has_generic = true;
			break;
		}
	});

	/* Hybrid ammesso se c'e' un multi o se party misto melee+caster. */
	if(has_tank && has_caster) {
		has_hybrid = true;
		weights[procarea_shield_model_index(ProcShieldRollModel::Hybrid)] +=
			weights[procarea_shield_model_index(ProcShieldRollModel::Tank)] +
			weights[procarea_shield_model_index(ProcShieldRollModel::Caster)];
	}

	/* C: azzera modelli assenti nel party (niente loot caster a solo melee, ecc.). */
	if(!has_tank) {
		weights[procarea_shield_model_index(ProcShieldRollModel::Tank)] = 0;
	}
	if(!has_caster) {
		weights[procarea_shield_model_index(ProcShieldRollModel::Caster)] = 0;
	}
	if(!has_hybrid) {
		weights[procarea_shield_model_index(ProcShieldRollModel::Hybrid)] = 0;
	}
	if(!has_generic) {
		weights[procarea_shield_model_index(ProcShieldRollModel::Generic)] = 0;
	}

	const int total = weights[0] + weights[1] + weights[2] + weights[3];
	if(total <= 0) {
		return procarea_shield_archetype_for_char(fallback_ch);
	}

	const int pick = procarea_weighted_pick_index(weights, 4);
	if(pick < 0) {
		return procarea_shield_archetype_for_char(fallback_ch);
	}
	return procarea_shield_model_from_index(pick);
}

[[nodiscard]] static ProcShieldRollModel procarea_pick_shield_roll_model(const ProcAreaInstance& inst,
																		 char_data* fallback_ch) {
	if(inst.solo_mode) {
		char_data* solo_ch = fallback_ch;
		if(solo_ch == nullptr && !inst.owner_name.empty()) {
			solo_ch = get_char(inst.owner_name.c_str());
		}
		if(solo_ch == nullptr && !inst.member_names.empty()) {
			solo_ch = get_char(inst.member_names.front().c_str());
		}
		return procarea_pick_shield_roll_model_solo(solo_ch);
	}
	return procarea_pick_shield_roll_model_group(inst, fallback_ch);
}

[[nodiscard]] static std::pair<const ProcShieldBonusWeight*, std::size_t>
procarea_shield_weight_table(ProcShieldRollModel model) {
	switch(model) {
	case ProcShieldRollModel::Tank:
		return { kShieldWeightsTank, std::size(kShieldWeightsTank) };
	case ProcShieldRollModel::Caster:
		return { kShieldWeightsCaster, std::size(kShieldWeightsCaster) };
	case ProcShieldRollModel::Hybrid:
		return { kShieldWeightsHybrid, std::size(kShieldWeightsHybrid) };
	case ProcShieldRollModel::Generic:
		break;
	}
	return { kShieldWeightsGeneric, std::size(kShieldWeightsGeneric) };
}

static bool procarea_apply_shield_bonus_roll(struct obj_data* obj, int band,
											 ProcShieldRollModel model, bool is_shield) {
	if(obj == nullptr) {
		return false;
	}

	const auto [table, table_size] = procarea_shield_weight_table(model);

	static constexpr int kMaxShieldBonusCandidates = 12;
	int candidates[kMaxShieldBonusCandidates];
	int candidate_weights[kMaxShieldBonusCandidates];
	int candidate_count = 0;

	for(std::size_t i = 0; i < table_size; ++i) {
		const int location = table[i].location;
		const int weight = table[i].weight;
		if(weight <= 0 || !procarea_shield_bonus_allowed(obj, location)) {
			continue;
		}
		if(candidate_count >= kMaxShieldBonusCandidates) {
			mudlog(LOG_SYSERR,
				   "procarea: shield bonus candidate overflow (model %d, table %zu)",
				   static_cast<int>(model), table_size);
			break;
		}
		candidates[candidate_count] = location;
		candidate_weights[candidate_count] = weight;
		++candidate_count;
	}
	if(candidate_count <= 0) {
		return false;
	}

	const int pick_idx =
		procarea_weighted_pick_index(candidate_weights, candidate_count);
	if(pick_idx < 0) {
		return false;
	}

	const int pick = candidates[pick_idx];
	const int slot = procarea_find_free_affect_slot(obj);
	if(slot < 0) {
		return false;
	}

	obj->affected[slot].location = pick;
	obj->affected[slot].modifier = procarea_roll_shield_bonus_modifier(pick, band, is_shield);
	return true;
}

static void procarea_apply_reward_prince_flags(struct obj_data* obj, int group_max_level) {
	if(obj == nullptr) {
		return;
	}
	if(group_max_level >= PROCAREA_PC_MAX_LEVEL) {
		SET_BIT(obj->obj_flags.extra_flags2, ITEM2_ONLY_PRINCE);
	} else {
		SET_BIT(obj->obj_flags.extra_flags2, ITEM2_NO_PRINCE);
	}
}

static void procarea_roll_reward_bonuses(const ProcAreaInstance& inst, struct obj_data* obj,
										 char_data* opener, bool allow_physical_immune,
										 bool try_ac_upgrade, bool is_shield, int band) {
	if(obj == nullptr) {
		return;
	}

	SET_BIT(obj->obj_flags.extra_flags, ITEM_RESISTANT);

	if(try_ac_upgrade && GET_ITEM_TYPE(obj) == ITEM_ARMOR) {
		const int ac_upgrade_chance = 30 + band * 5;
		if(number(0, 99) < ac_upgrade_chance) {
			const int ac_jitter_max = band >= 9 ? 2 : band >= 5 ? 1 : 0;
			const int ac_jitter = number(0, ac_jitter_max);
			obj->obj_flags.value[0] = std::max(3, obj->obj_flags.value[0] + ac_jitter);
			obj->obj_flags.value[1] = obj->obj_flags.value[0];
		}
	}

	const int bonus_count = procarea_shield_bonus_count(inst.group_max_level);
	const ProcShieldRollModel model = procarea_pick_shield_roll_model(inst, opener);
	for(int i = 0; i < bonus_count; ++i) {
		if(!procarea_apply_shield_bonus_roll(obj, band, model, is_shield)) {
			break;
		}
	}

	if(bonus_count < PROCAREA_REWARD_BONUS_MAX &&
	   !procarea_shield_bonus_used(obj, APPLY_IMMUNE)) {
		if(const int slot = procarea_find_free_affect_slot(obj); slot >= 0) {
			obj->affected[slot].location = APPLY_IMMUNE;
			obj->affected[slot].modifier =
				static_cast<int>(procarea_roll_gear_resist(allow_physical_immune));
		}
	}

	const int cost_jitter = number(90, 115);
	const long long scaled_cost =
		(static_cast<long long>(obj->obj_flags.cost) * static_cast<long long>(cost_jitter)) / 100LL;
	const long long clamped_cost = std::clamp(scaled_cost, 1LL, static_cast<long long>(INT_MAX));
	obj->obj_flags.cost = static_cast<int>(clamped_cost);
}

static void procarea_roll_reward_shield(const ProcAreaInstance& inst, struct obj_data* obj,
										char_data* opener, int band) {
	procarea_roll_reward_bonuses(inst, obj, opener, false, true, true, band);
}

static void procarea_roll_reward_gear_item(const ProcAreaInstance& inst, struct obj_data* obj,
										   char_data* opener, ProcRewardGearSlot slot, int band) {
	if(obj == nullptr) {
		return;
	}
	if(slot == ProcRewardGearSlot::Wield) {
		SET_BIT(obj->obj_flags.extra_flags, ITEM_RESISTANT);
		roll_reward_weapon_impl(obj, band, instance_has_ranger(inst));
		return;
	}
	const bool allow_physical = slot == ProcRewardGearSlot::Body;
	const bool try_ac = GET_ITEM_TYPE(obj) == ITEM_ARMOR;
	procarea_roll_reward_bonuses(inst, obj, opener, allow_physical, try_ac, false, band);
}

[[nodiscard]] static int procarea_treasure_gear_drop_pct(int hoard_count, int fatigue_tier) {
	return procarea_fatigue_gear_drop_pct(hoard_count, fatigue_tier);
}

[[nodiscard]] static int procarea_pick_gear_sub_variant(ProcRewardGearSlot slot) {
	switch(slot) {
	case ProcRewardGearSlot::Finger:
	case ProcRewardGearSlot::Neck:
	case ProcRewardGearSlot::Wrist:
	case ProcRewardGearSlot::Ear:
		return number(0, 1);
	default:
		return 0;
	}
}

[[nodiscard]] static bool procarea_pc_skips_weapon_loot(char_data* ch) {
	ch = procarea_real_pc(ch);
	return ch != nullptr && HasClass(ch, CLASS_MONK);
}

[[nodiscard]] static bool procarea_instance_thief_only(const ProcAreaInstance& inst) {
	bool any = false;
	bool all_thief = true;
	procarea_for_each_resolved_member(inst, [&](char_data* member) {
		any = true;
		if(!HasClass(member, CLASS_THIEF)) {
			all_thief = false;
		}
	});
	return any && all_thief;
}

[[nodiscard]] static bool procarea_reward_prefers_pierce_weapon(const ProcAreaInstance& inst) {
	return inst.solo_mode || procarea_instance_thief_only(inst);
}

/** sub_variant % 3: 0 slash, 1 pierce, 2 crush. */
[[nodiscard]] static int procarea_pick_weapon_damage_sub_variant(const ProcAreaInstance& inst) {
	if(procarea_reward_prefers_pierce_weapon(inst)) {
		static constexpr int kPierceBiasWeights[] = { 20, 60, 20 };
		return procarea_weighted_pick(kPierceBiasWeights, 3);
	}
	return number(0, 2);
}

/** true = scudo premio; false = slot gear in @p gear_slot. */
static void procarea_pick_random_treasure_loot(bool& is_shield, ProcRewardGearSlot& gear_slot,
											   char_data* roll_ch) {
	static constexpr int kMaxAttempts = 8;
	for(int attempt = 0; attempt < kMaxAttempts; ++attempt) {
		const int pick = number(0, static_cast<int>(ProcRewardGearSlot::Count));
		if(pick >= static_cast<int>(ProcRewardGearSlot::Count)) {
			is_shield = true;
			gear_slot = ProcRewardGearSlot::Light;
			return;
		}
		gear_slot = static_cast<ProcRewardGearSlot>(pick);
		if(gear_slot != ProcRewardGearSlot::Wield || !procarea_pc_skips_weapon_loot(roll_ch)) {
			is_shield = false;
			return;
		}
	}
	is_shield = false;
	gear_slot = static_cast<ProcRewardGearSlot>(
		number(0, static_cast<int>(ProcRewardGearSlot::Wield) - 1));
}

/* Imposta nome/short/long di un premio gear con il nome composto.
 * I campi di obj_data sono char* allocati con strdup e liberati da free_obj() con
 * free(): non c'e' un setter nel codice, quindi strdup/free restano necessari.
 * Il vecchio valore e' di proprieta' dell'oggetto (read_object lo ha copiato dal
 * prototipo), non e' condiviso: si puo' liberare. Prima la copia, poi la free,
 * cosi' se strdup fallisce l'oggetto resta col vecchio testo. */
static void procarea_restring_reward_gear(struct obj_data* item, const ProcComposedName& composed) {
	if(item == nullptr) {
		return;
	}
	const auto assign = [](char*& field, const std::string& text) {
		if(text.empty()) {
			return;
		}
		if(char* copy = strdup(text.c_str())) {
			free(field);
			field = copy;
		}
	};
	assign(item->name, composed.keywords);
	assign(item->short_description, composed.short_descr);
	assign(item->description, composed.long_descr);
}

/* Stato dell'oggetto appena letto dal prototipo, PRIMA del tiro dei bonus: serve a
 * distinguere i bonus aggiunti dal tiro da quelli del template. */
struct ProcRewardSnapshot {
	int affect_count; /* affect gia' presenti (slot 0..affect_count-1, contigui) */
	int armor_ac;     /* value[0] per ITEM_ARMOR */
};

[[nodiscard]] static ProcRewardSnapshot procarea_snapshot_reward(const struct obj_data* obj) {
	ProcRewardSnapshot snap{0, 0};
	if(obj == nullptr) {
		return snap;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location != APPLY_NONE) {
			++snap.affect_count;
		}
	}
	snap.armor_ac = obj->obj_flags.value[0];
	return snap;
}

/* Riassume il tiro reale (da chiamare DOPO procarea_roll_reward_*): quanti bonus, quanto
 * alti nel loro range, AC migliorata, resistenza fisica/blunt, proc dell'arma. Il
 * prestigio (0 umile, 1 normale, 2 pregiato) e' la somma di punteggi, clamp:
 *   bonus >= 4: +1 | bonus <= 1 (non arma): -1
 *   entita' media >= 70%: +1 | <= 30%: -1
 *   AC migliorata: +1 | resistenza fisica (pierce/slash): +1 | proc arma: +2
 * <= -1 -> 0, >= 2 -> 2, altrimenti 1. La fascia resta la base del nome. */
[[nodiscard]] static ProcComposeQuality
procarea_build_reward_quality(const struct obj_data* obj, const ProcRewardSnapshot& before,
							  int band, bool is_shield, bool is_weapon) {
	ProcComposeQuality q;
	q.band = band;
	if(obj == nullptr) {
		return q;
	}
	int bonus_count = 0;
	int magnitude_sum = 0;
	bool physical = false;
	bool weapon_proc = false;
	for(int i = before.affect_count; i < MAX_OBJ_AFFECT; ++i) {
		const int location = obj->affected[i].location;
		const int modifier = obj->affected[i].modifier;
		if(location == APPLY_NONE) {
			continue;
		}
		if(location == APPLY_IMMUNE) {
			const auto flags = static_cast<unsigned long>(static_cast<unsigned>(modifier));
			if((flags & IMM_BLUNT) != 0) {
				q.blunt_resist = true;
			}
			if((flags & (IMM_PIERCE | IMM_SLASH)) != 0) {
				physical = true;
			}
			continue;
		}
		if(location == APPLY_WEAPON_SPELL || location == APPLY_ALIGN_SLAYER ||
		   location == APPLY_RACE_SLAYER) {
			weapon_proc = true;
			continue;
		}
		int lo = 1;
		int hi = 1;
		int sign = 1;
		++bonus_count;
		if(procarea_shield_modifier_range(location, band, is_shield, lo, hi, sign) && hi > lo) {
			const int mag = std::clamp(std::abs(modifier), lo, hi);
			magnitude_sum += (100 * (mag - lo)) / (hi - lo);
		} else {
			magnitude_sum += 50;
		}
	}
	q.bonus_count = bonus_count;
	if(bonus_count > 0) {
		q.magnitude_pct = magnitude_sum / bonus_count;
	}

	int points = 0;
	if(bonus_count >= 4) {
		++points;
	} else if(bonus_count <= 1 && !is_weapon) {
		--points;
	}
	if(bonus_count > 0) {
		if(q.magnitude_pct >= 70) {
			++points;
		} else if(q.magnitude_pct <= 30) {
			--points;
		}
	}
	if(GET_ITEM_TYPE(obj) == ITEM_ARMOR && obj->obj_flags.value[0] > before.armor_ac) {
		++points;
	}
	if(physical) {
		++points;
	}
	if(weapon_proc) {
		points += 2;
	}
	if(points <= -1) {
		q.prestige = 0;
	} else if(points >= 2) {
		q.prestige = 2;
	} else {
		q.prestige = 1;
	}
	return q;
}

/** @p hoard_index posizione 1-based del cumulo aperto (1 = primo): il decay
 *  della fatigue scala per cumulo, non per numero totale di cumuli. */
static bool procarea_try_grant_treasure_item(char_data* roll_ch, ProcAreaInstance& inst,
											 long room_vnum, int hoard_index) {
	const int drop_pct = procarea_treasure_gear_drop_pct(hoard_index, inst.treasure_fatigue_tier);
	const bool roll_ok = number(0, 99) < drop_pct;
	const char* const result = roll_ok ? "item" : "no item"; /* godTrace usa vsprintf: solo tipi C */
	mudlog(LOG_CHECK, "procarea: instance %d treasure room %ld pile %d tier %d gear %d%% -> %s",
		   inst.id, room_vnum, hoard_index, inst.treasure_fatigue_tier, drop_pct, result);
	if(!roll_ok) {
		return false;
	}

	bool is_shield = false;
	ProcRewardGearSlot slot = ProcRewardGearSlot::Light;
	procarea_pick_random_treasure_loot(is_shield, slot, roll_ch);

	// Fascia premio: base (+1 con 4+ PG) - penalita' scorta, poi cristallo.
	const int base_band = procarea_reward_band(inst);
	const int hire_penalty = inst.solo_mode ? hireling_reward_penalty(inst) : 0;
	const int penalized_band = std::max(0, base_band - hire_penalty);
	const int band_shift = procarea_crystal_band_shift(inst);
	const int reward_band = std::clamp(penalized_band + band_shift, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int inst_id = inst.id;
	const int crystal_idx = static_cast<int>(inst.crystal_tier);
	mudlog(LOG_CHECK,
		   "procarea: instance %d treasure room %ld crystal %d band %d hire_pen %d shift %d -> %d",
		   inst_id, room_vnum, crystal_idx, base_band, hire_penalty, band_shift, reward_band);
	long vnum = -1;
	int sub_variant = 0;
	if(is_shield) {
		vnum = procarea_reward_shield_vnum(reward_band);
	} else {
		sub_variant = slot == ProcRewardGearSlot::Wield ?
						  procarea_pick_weapon_damage_sub_variant(inst) :
						  procarea_pick_gear_sub_variant(slot);
		vnum = reward_gear_vnum(slot, reward_band, sub_variant);
	}
	if(vnum < 0) {
		return false;
	}

	const int rnum = real_object(static_cast<int>(vnum));
	if(rnum < 0) {
		mudlog(LOG_SYSERR, "procarea: treasure loot vnum %ld not in object index", vnum);
		return false;
	}

	struct obj_data* item = read_object(rnum, REAL);
	if(item == nullptr) {
		mudlog(LOG_ERROR, "procarea: read_object(%ld) failed for treasure loot", vnum);
		return false;
	}

	if(is_shield) {
		const ProcRewardSnapshot before = procarea_snapshot_reward(item);
		procarea_roll_reward_shield(inst, item, roll_ch, reward_band);

		/* Nome composto anche per gli scudi, DOPO il tiro dei bonus: nome + materiale
		 * compatibile (fascia + qualita' del tiro) + epiteto del tema. Il wear flag
		 * ITEM_WEAR_SHIELD e' nel file oggetto, non nel nome. */
		const ProcComposeQuality quality =
			procarea_build_reward_quality(item, before, reward_band, true, false);
		const ProcComposedName composed = procarea_compose_shield_name(quality, inst.theme_id);
		procarea_restring_reward_gear(item, composed);
		const char* const composed_short = composed.short_descr.c_str();
		const char* const composed_kw = composed.keywords.c_str();
		const int q_prestige = quality.prestige;
		const int q_bonuses = quality.bonus_count;
		const int q_magn = quality.magnitude_pct;
		mudlog(LOG_CHECK,
			   "procarea: instance %d treasure room %ld reward shield theme %d prestige %d "
			   "bonuses %d magn %d name '%s' kw '%s'",
			   inst_id, room_vnum, inst.theme_id, q_prestige, q_bonuses, q_magn, composed_short,
			   composed_kw);
	} else {
		const ProcRewardSnapshot before = procarea_snapshot_reward(item);
		procarea_roll_reward_gear_item(inst, item, roll_ch, slot, reward_band);
		const ProcComposeQuality quality = procarea_build_reward_quality(
			item, before, reward_band, false, slot == ProcRewardGearSlot::Wield);

		/* Nome composto (nome + materiale di fascia + epiteto del tema). Per Wield nome e
		 * tipo di danno sono scelti insieme: la famiglia (taglio/punta/botta) e' quella del
		 * template (sub_variant % 3, come reward_gear_vnum()), il tipo dentro la famiglia
		 * va in value[3] dell'istanza (rent/DB lo salvano: reception.cpp, object_instance.cpp).
		 * Danni, dadi e vnum restano quelli del template. */
		ProcComposedName composed;
		int damage_type = -1;
		if(slot == ProcRewardGearSlot::Wield) {
			ProcComposedWeapon weapon = procarea_compose_weapon_name(
				std::clamp(sub_variant, 0, 2), quality, inst.theme_id);
			damage_type = weapon.damage_type;
			item->obj_flags.value[3] = damage_type;
			composed = std::move(weapon.name);
		} else {
			composed = procarea_compose_reward_name(slot, quality, inst.theme_id);
		}
		procarea_restring_reward_gear(item, composed);
		const char* const composed_short = composed.short_descr.c_str();
		const char* const composed_kw = composed.keywords.c_str();
		const int slot_idx = static_cast<int>(slot);
		const int q_prestige = quality.prestige;
		const int q_bonuses = quality.bonus_count;
		const int q_magn = quality.magnitude_pct;
		const int q_blunt = quality.blunt_resist ? 1 : 0;
		/* FORMAT (config.hpp) accetta al massimo 10 argomenti, formato incluso (FF_10):
		 * il log e' diviso in due righe. */
		mudlog(LOG_CHECK,
			   "procarea: instance %d treasure room %ld reward slot %d theme %d dtype %d "
			   "name '%s' kw '%s'",
			   inst_id, room_vnum, slot_idx, inst.theme_id, damage_type, composed_short,
			   composed_kw);
		mudlog(LOG_CHECK,
			   "procarea: instance %d treasure room %ld reward slot %d quality prestige %d "
			   "bonuses %d magn %d blunt %d",
			   inst_id, room_vnum, slot_idx, q_prestige, q_bonuses, q_magn, q_blunt);
	}
	procarea_apply_reward_prince_flags(item, inst.group_max_level);
	SET_BIT(item->obj_flags.extra_flags2, ITEM2_PROCAREA_REWARD);
	if(!procarea_valid_instance_room(room_vnum)) {
		mudlog(LOG_ERROR, "procarea: treasure item room %ld invalid after roll", room_vnum);
		extract_obj(item);
		return false;
	}
	obj_to_room(item, room_vnum);
	procarea_announce_treasure_item(nullptr, item, room_vnum, is_shield);
	return true;
}

static bool procarea_plant_treasure_hoard(long room_vnum) {
	struct obj_data* hoard = procarea_create_treasure_hoard();
	if(hoard == nullptr) {
		mudlog(LOG_ERROR, "procarea: create treasure hoard failed room %ld", room_vnum);
		return false;
	}
	obj_to_room(hoard, room_vnum);
	return true;
}

static void procarea_grant_treasure_loot(char_data* roll_ch, ProcAreaInstance& inst, long room_vnum) {
	if(inst.treasure_claimed.count(room_vnum) != 0) {
		return;
	}
	if(!procarea_valid_instance_room(room_vnum)) {
		mudlog(LOG_ERROR, "procarea: grant treasure loot invalid room %ld", room_vnum);
		return;
	}
	inst.treasure_claimed.insert(room_vnum);
	inst.run_hoard_peak =
		std::max(inst.run_hoard_peak, static_cast<int>(inst.treasure_claimed.size()));

	const int gold = procarea_crystal_scale_gold(inst, procarea_treasure_gold_amount(inst));
	if(gold > 0 && procarea_fatigue_roll_gold(inst.treasure_fatigue_tier)) {
		struct obj_data* money = create_money(gold);
		if(money != nullptr) {
			obj_to_room(money, room_vnum);
		}
	}

	procarea_try_grant_treasure_item(roll_ch, inst, room_vnum,
									 static_cast<int>(inst.treasure_claimed.size()));

	struct obj_data* hoard = procarea_find_treasure_hoard(room_vnum);
	if(hoard != nullptr) {
		extract_obj(hoard);
	}
}

static void procarea_release_all_treasures(ProcAreaInstance& inst, char_data* opener) {
	for(long vnum : inst.treasure_vnums) {
		if(inst.treasure_claimed.count(vnum) != 0) {
			continue;
		}
		if(procarea_find_treasure_hoard(vnum) == nullptr) {
			continue;
		}
		procarea_grant_treasure_loot(opener, inst, vnum);
	}
}

bool try_open_treasure(struct char_data* ch, struct room_data* room,
									   std::string_view target) {
	if(ch == nullptr || room == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(!cmd_is(target, { "cumulo", "forziere", "tesoro", "sigillo", "hoard" })) {
		return false;
	}

	ProcAreaInstance* inst = find_instance_by_vnum(room->number);
	if(inst == nullptr) {
		return false;
	}
	if(procarea_find_treasure_hoard(room->number) == nullptr) {
		return false;
	}
	if(!inst->boss_key_dropped) {
		send_to_char(
			"Il sigillo resiste finche' vive il custode della dimensione.\n\r"
			"Alla sua morte oro e reliquie cadranno a terra da soli.\n\r",
			ch);
		return true;
	}
	return false;
}

static int procarea_depth_spawn_bonus(const ProcAreaDifficulty& diff, int depth, int max_depth) {
	if(max_depth <= 0 || depth <= 0) {
		return 0;
	}
	const int mid = std::max(1, max_depth / 2);
	if(depth < mid) {
		return 0;
	}
	return (depth - mid + 1) * diff.depth_extra_pct;
}
[[nodiscard]] static long procarea_instance_base_vnum(int instance_id) {
	return PROCAREA_VNUM_BASE +
		   static_cast<long>(instance_id - 1) *
			   static_cast<long>(PROCAREA_SLOTS_PER_INSTANCE);
}

[[nodiscard]] static bool procarea_instance_fits_in_world(int instance_id, int room_count) {
	if(instance_id < 1 || instance_id > PROCAREA_MAX_ACTIVE || room_count <= 0) {
		return false;
	}

	const long base = procarea_instance_base_vnum(instance_id);
	if(base < PROCAREA_VNUM_BASE) {
		return false;
	}

	const long world_limit = static_cast<long>(WORLD_SIZE);
	const long room_span = static_cast<long>(room_count);
	if(room_span > world_limit || base > world_limit - room_span) {
		return false;
	}
	return true;
}

[[nodiscard]] static long procarea_local_vnum(int instance_id, int local_index) {
	return procarea_instance_base_vnum(instance_id) + local_index;
}

static void procarea_link_rooms(long from_vnum, int dir, long to_vnum) {
	struct room_data* const from = real_roomp(from_vnum);
	struct room_data* const to = real_roomp(to_vnum);
	if(from == nullptr || to == nullptr) {
		return;
	}

	if(dir < 0 || dir > 5) {
		return;
	}

	const int back = rev_dir[dir];
	if(back < 0 || back > 5) {
		return;
	}

	if(!from->dir_option[dir]) {
		CREATE(from->dir_option[dir], struct room_direction_data, 1);
		from->dir_option[dir]->general_description = strdup("");
		from->dir_option[dir]->keyword = strdup("");
		from->dir_option[dir]->exit_info = 0;
		from->dir_option[dir]->key = -1;
		from->dir_option[dir]->open_cmd = -1;
	}
	from->dir_option[dir]->to_room = to_vnum;

	if(!to->dir_option[back]) {
		CREATE(to->dir_option[back], struct room_direction_data, 1);
		to->dir_option[back]->general_description = strdup("");
		to->dir_option[back]->keyword = strdup("");
		to->dir_option[back]->exit_info = 0;
		to->dir_option[back]->key = -1;
		to->dir_option[back]->open_cmd = -1;
	}
	to->dir_option[back]->to_room = from_vnum;
}

void clear_world_links(const ProcAreaInstance& inst) {
	if(inst.return_room <= 0) {
		return;
	}
	struct room_data* const world = real_roomp(inst.return_room);
	if(world == nullptr) {
		return;
	}

	for(int dir = 0; dir <= 5; ++dir) {
		struct room_direction_data* const exit = world->dir_option[dir];
		if(exit == nullptr) {
			continue;
		}
		const auto linked = std::find(inst.room_vnums.begin(), inst.room_vnums.end(),
									  exit->to_room);
		if(linked == inst.room_vnums.end()) {
			continue;
		}
		free(exit->general_description);
		free(exit->keyword);
		free(exit);
		world->dir_option[dir] = nullptr;
	}
}

static int procarea_pick_direction(const std::array<bool, 6>& used) {
	std::vector<int> free_dirs;
	free_dirs.reserve(6);
	for(int dir = 0; dir <= 5; ++dir) {
		if(!used[static_cast<size_t>(dir)]) {
			free_dirs.push_back(dir);
		}
	}
	if(free_dirs.empty()) {
		return -1;
	}
	return free_dirs[static_cast<size_t>(number(0, static_cast<int>(free_dirs.size()) - 1))];
}

static bool procarea_assign_directions(const std::vector<ProcLayoutRoom>& layout,
									   std::vector<ProcLayoutEdge>& edges) {
	std::vector<std::array<bool, 6>> used_dirs(layout.size());
	for(size_t i = 0; i < layout.size(); ++i) {
		used_dirs[i].fill(false);
	}

	std::vector<int> queue;
	std::vector<bool> visited(layout.size(), false);
	queue.push_back(0);
	visited[0] = true;

	for(size_t qi = 0; qi < queue.size(); ++qi) {
		const int node = queue[qi];
		for(int neighbor : layout[static_cast<size_t>(node)].neighbors) {
			if(neighbor < 0 || neighbor >= static_cast<int>(layout.size())) {
				continue;
			}

			const bool already_linked =
				std::any_of(edges.begin(), edges.end(), [node, neighbor](const ProcLayoutEdge& edge) {
					return (edge.from == node && edge.to == neighbor) ||
						   (edge.from == neighbor && edge.to == node);
				});
			if(already_linked) {
				if(!visited[static_cast<size_t>(neighbor)]) {
					visited[static_cast<size_t>(neighbor)] = true;
					queue.push_back(neighbor);
				}
				continue;
			}

			const int dir = procarea_pick_direction(used_dirs[static_cast<size_t>(node)]);
			if(dir < 0) {
				return false;
			}
			const int back = rev_dir[dir];
			if(back < 0 || used_dirs[static_cast<size_t>(neighbor)][static_cast<size_t>(back)]) {
				return false;
			}

			used_dirs[static_cast<size_t>(node)][static_cast<size_t>(dir)] = true;
			used_dirs[static_cast<size_t>(neighbor)][static_cast<size_t>(back)] = true;
			edges.push_back({ node, neighbor, dir });

			if(!visited[static_cast<size_t>(neighbor)]) {
				visited[static_cast<size_t>(neighbor)] = true;
				queue.push_back(neighbor);
			}
		}
	}

	for(size_t i = 0; i < visited.size(); ++i) {
		if(!visited[i]) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] static int procarea_layout_count_type(const std::vector<ProcLayoutRoom>& layout,
													ProcArchetype type) {
	int count = 0;
	for(const ProcLayoutRoom& room : layout) {
		if(room.type == type) {
			++count;
		}
	}
	return count;
}

/** Ogni istanza deve avere almeno un cumulo: trap → tesoro, altrimenti un corridoio dello spine. */
static void procarea_ensure_min_treasure(std::vector<ProcLayoutRoom>& layout) {
	if(procarea_layout_count_type(layout, ProcArchetype::Treasure) > 0) {
		return;
	}
	for(ProcLayoutRoom& room : layout) {
		if(room.type == ProcArchetype::Trap) {
			room.type = ProcArchetype::Treasure;
			return;
		}
	}
	for(size_t i = 1; i + 1 < layout.size(); ++i) {
		if(layout[i].type == ProcArchetype::Corridor) {
			layout[i].type = ProcArchetype::Treasure;
			return;
		}
	}
}

static bool procarea_generate_layout(int target_rooms, int max_branches, int branch_chance,
									   std::vector<ProcLayoutRoom>& layout) {
	layout.clear();
	if(target_rooms < 8) {
		return false;
	}

	layout.push_back({ ProcArchetype::Entrance, {} });
	int spine_end = 0;
	int branch_count = 0;

	while(static_cast<int>(layout.size()) < target_rooms - 1) {
		const int new_idx = static_cast<int>(layout.size());
		layout.push_back({ ProcArchetype::Corridor, {} });
		layout[static_cast<size_t>(spine_end)].neighbors.push_back(new_idx);
		layout[static_cast<size_t>(new_idx)].neighbors.push_back(spine_end);

		if(branch_count < max_branches && static_cast<int>(layout.size()) < target_rooms - 2 &&
		   number(0, 99) < branch_chance) {
			const ProcArchetype branch_type =
				(number(0, 1) == 0) ? ProcArchetype::Treasure : ProcArchetype::Trap;
			const int branch_idx = static_cast<int>(layout.size());
			layout.push_back({ branch_type, {} });
			layout[static_cast<size_t>(new_idx)].neighbors.push_back(branch_idx);
			layout[static_cast<size_t>(branch_idx)].neighbors.push_back(new_idx);
			++branch_count;
		}

		spine_end = new_idx;
	}

	const int boss_idx = static_cast<int>(layout.size());
	layout.push_back({ ProcArchetype::Boss, {} });
	layout[static_cast<size_t>(spine_end)].neighbors.push_back(boss_idx);
	layout[static_cast<size_t>(boss_idx)].neighbors.push_back(spine_end);

	procarea_ensure_min_treasure(layout);

	return static_cast<int>(layout.size()) <= PROCAREA_SLOTS_PER_INSTANCE;
}

static struct room_data* procarea_create_room(long vnum, const ProcRoomTemplate& tmpl) {
	allocate_room(vnum);
	struct room_data* rp = real_roomp(vnum);
	if(rp == nullptr) {
		return nullptr;
	}

	memset(rp, 0, sizeof(*rp));
	rp->number = vnum;
	rp->zone = assign_zone(vnum);
	rp->sector_type = tmpl.sector_type;
	long flags = tmpl.room_flags | kProcInstanceFlags;
	if(number(0, 99) < 10) {
		flags |= NO_TRACK;
	}
	rp->room_flags = flags;
	rp->light = 0;
	rp->name = strdup(tmpl.name);
	rp->description = strdup(tmpl.description);
	return rp;
}


enum class ProcResistRole { Corridor, Treasure, Boss };

struct ProcResistAnchor {
	int band;
	int value;
};

/** Ancore 0-based (F1 = 0). Le fasce intermedie interpolano linearmente. */
static constexpr std::array<ProcResistAnchor, 10> kProcPhysBudgetCorridor{{
	{0, -40}, {2, -15}, {4, 10}, {7, 45}, {9, 65},
	{11, 85}, {13, 105}, {15, 125}, {17, 145}, {19, 165},
}};
static constexpr std::array<ProcResistAnchor, 10> kProcPhysBudgetBoss{{
	{0, 0}, {2, 20}, {4, 45}, {7, 80}, {9, 105},
	{11, 130}, {13, 155}, {15, 180}, {17, 205}, {19, 225},
}};
static constexpr std::array<ProcResistAnchor, 10> kProcMagicBudgetCorridor{{
	{0, -120}, {2, -40}, {4, 40}, {7, 140}, {9, 210},
	{11, 285}, {13, 360}, {15, 435}, {17, 510}, {19, 580},
}};
static constexpr std::array<ProcResistAnchor, 10> kProcMagicBudgetBoss{{
	{0, 0}, {2, 40}, {4, 100}, {7, 220}, {9, 300},
	{11, 390}, {13, 480}, {15, 560}, {17, 640}, {19, 720},
}};

static constexpr std::array<unsigned, 3> kProcPhysicalResistBits{{
	IMM_BLUNT, IMM_PIERCE, IMM_SLASH,
}};
static constexpr std::array<unsigned, 10> kProcMagicalResistBits{{
	IMM_FIRE, IMM_COLD, IMM_ELEC, IMM_ENERGY, IMM_ACID,
	IMM_POISON, IMM_DRAIN, IMM_RADIANT, IMM_PSYCHIC, IMM_THUNDER,
}};

[[nodiscard]] static int procarea_resist_index(unsigned bit) {
	int index = 0;
	while(bit > 1u) {
		bit >>= 1u;
		++index;
	}
	return index;
}

[[nodiscard]] static int procarea_round_div(int num, int den) {
	if(den <= 0) {
		return 0;
	}
	if(num >= 0) {
		return (2 * num + den) / (2 * den);
	}
	return -((2 * (-num) + den) / (2 * den));
}

[[nodiscard]] static int procarea_interp_resist_budget(
	int band, const std::array<ProcResistAnchor, 10>& anchors) {
	const int clamped = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	for(std::size_t i = 1; i < anchors.size(); ++i) {
		if(clamped <= anchors[i].band) {
			const ProcResistAnchor& a = anchors[i - 1];
			const ProcResistAnchor& b = anchors[i];
			const int den = b.band - a.band;
			return a.value + procarea_round_div((b.value - a.value) * (clamped - a.band), den);
		}
	}
	return anchors.back().value;
}

[[nodiscard]] static int procarea_resist_midpoint(int a, int b) {
	return procarea_round_div(a + b, 2);
}

[[nodiscard]] static ProcResistRole procarea_resist_role(ProcMobKind kind, int add_slot,
														 ProcMobClassContext class_ctx) {
	if(kind == ProcMobKind::Boss) {
		return ProcResistRole::Boss;
	}
	if(kind == ProcMobKind::Trap || add_slot >= 0 ||
	   class_ctx == ProcMobClassContext::Treasure || class_ctx == ProcMobClassContext::Trap) {
		return ProcResistRole::Treasure;
	}
	return ProcResistRole::Corridor;
}

[[nodiscard]] static int procarea_resist_budget(int band, ProcResistRole role, bool magical) {
	const int corridor = procarea_interp_resist_budget(
		band, magical ? kProcMagicBudgetCorridor : kProcPhysBudgetCorridor);
	const int boss = procarea_interp_resist_budget(
		band, magical ? kProcMagicBudgetBoss : kProcPhysBudgetBoss);
	switch(role) {
	case ProcResistRole::Boss:
		return boss;
	case ProcResistRole::Treasure:
		return procarea_resist_midpoint(corridor, boss);
	case ProcResistRole::Corridor:
		break;
	}
	return corridor;
}

[[nodiscard]] static int procarea_physical_resist_cap(ProcResistRole role) {
	switch(role) {
	case ProcResistRole::Boss:
		return 95;
	case ProcResistRole::Treasure:
		return 90;
	case ProcResistRole::Corridor:
		break;
	}
	return 85;
}

[[nodiscard]] static int procarea_magical_resist_cap(int band, ProcResistRole role) {
	const int clamped = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	switch(role) {
	case ProcResistRole::Corridor:
		return clamped >= 14 ? 100 : 85;
	case ProcResistRole::Treasure:
		return clamped >= 12 ? 100 : 85;
	case ProcResistRole::Boss:
		return clamped >= 10 ? 100 : 85;
	}
	return 85;
}

/**
 * Distribuisce il budget in modo uniforme su count tipi, ognuno in [lo, hi].
 * peak_count tipi scelti a caso salgono di peak_bonus; la differenza esce
 * dagli altri tipi, cosi' la somma resta il budget.
 */
static void procarea_distribute_resist_budget(int budget, int count, int lo, int hi,
											  int peak_count, int peak_bonus, int* out) {
	if(out == nullptr || count <= 0) {
		return;
	}
	const int target = std::clamp(budget, count * lo, count * hi);
	const int base = target / count;
	int rem = target - base * count;
	for(int i = 0; i < count; ++i) {
		out[i] = base;
	}
	std::array<int, 10> order{};
	for(int i = 0; i < count; ++i) {
		order[static_cast<std::size_t>(i)] = i;
	}
	for(int i = count - 1; i > 0; --i) {
		const int j = number(0, i);
		std::swap(order[static_cast<std::size_t>(i)], order[static_cast<std::size_t>(j)]);
	}
	for(int n = 0; rem != 0 && n < count; ++n) {
		const int i = order[static_cast<std::size_t>(n)];
		if(rem > 0 && out[i] < hi) {
			++out[i];
			--rem;
		}
		else if(rem < 0 && out[i] > lo) {
			--out[i];
			++rem;
		}
	}

	const int peaks = std::clamp(peak_count, 0, count);
	if(peaks <= 0 || peaks >= count || peak_bonus <= 0) {
		return;
	}
	int gained = 0;
	for(int p = 0; p < peaks; ++p) {
		const int peak = order[static_cast<std::size_t>(p)];
		const int add = std::min(peak_bonus, hi - out[peak]);
		if(add <= 0) {
			continue;
		}
		out[peak] += add;
		gained += add;
	}
	const int donors = count - peaks;
	int donor_step = 0;
	int guard = 0;
	while(gained > 0 && donors > 0 && guard < gained + count * 4) {
		const int donor = order[static_cast<std::size_t>(peaks + (donor_step % donors))];
		++donor_step;
		++guard;
		if(out[donor] > lo) {
			--out[donor];
			--gained;
		}
	}
	for(int p = 0; p < peaks && gained > 0; ++p) {
		const int peak = order[static_cast<std::size_t>(p)];
		while(gained > 0 && out[peak] > base) {
			--out[peak];
			--gained;
		}
	}
}

struct ProcHoldRange {
	int lo;
	int hi;
};

/** HOLD per fascia 0-based: intervallo casuale e probabilita' (per mille) di +100. */
[[nodiscard]] static ProcHoldRange procarea_hold_range(int band) {
	static constexpr ProcHoldRange kRanges[PROCAREA_TEMPLATE_BANDS] = {
		{0, 0},   {0, 0},   {0, 0},   {0, 0},
		{0, 15},  {3, 20},  {5, 25},
		{10, 35}, {13, 40}, {15, 45},
		{20, 55}, {20, 55}, {20, 55},
		{30, 75}, {30, 75}, {30, 75},
		{45, 85}, {45, 85}, {45, 85}, {45, 85},
	};
	return kRanges[std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1)];
}

[[nodiscard]] static int procarea_hold_immune_permille(int band, ProcResistRole role) {
	static constexpr int kCorridor[PROCAREA_TEMPLATE_BANDS] = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 50, 60, 80, 100, 110, 110, 120,
	};
	static constexpr int kBoss[PROCAREA_TEMPLATE_BANDS] = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 80, 80, 120, 130, 150, 180, 190, 190, 200,
	};
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	switch(role) {
	case ProcResistRole::Boss:
		return kBoss[b];
	case ProcResistRole::Treasure:
		return (kCorridor[b] + kBoss[b]) / 2;
	case ProcResistRole::Corridor:
		break;
	}
	return kCorridor[b];
}

[[nodiscard]] static int procarea_roll_hold_resist(int band, ProcResistRole role) {
	if(number(1, 1000) <= procarea_hold_immune_permille(band, role)) {
		return 100;
	}
	const ProcHoldRange range = procarea_hold_range(band);
	return number(range.lo, range.hi);
}

/**
 * Contributo di razza/classe/eq oltre base_resistance, per indice.
 * Azzera temporaneamente la base, sincronizza e legge resistance[].
 */
static void procarea_measure_resist_overlay(char_data* mob,
											std::array<short, kMaxResistTypes>& overlay) {
	const std::array<short, kMaxResistTypes> saved = mob->base_resistance;
	mob->base_resistance.fill(0);
	SyncImmunities(mob);
	overlay = mob->resistance;
	mob->base_resistance = saved;
}

static void procarea_set_final_resistance(char_data* mob, int index, int desired, int overlay) {
	const int base = std::clamp(desired - overlay, -100, 100);
	SetMobBaseResistance(mob, index, static_cast<short>(base));
}

/**
 * Se la razza impedisce a un tipo di raggiungere il valore voluto (base
 * gia' a +/-100), sposta la differenza sugli altri tipi dello stesso
 * gruppo che hanno margine, cosi' la somma del gruppo resta quella voluta.
 */
template <std::size_t N>
static void procarea_rebalance_resist_group(char_data* mob, const std::array<unsigned, N>& bits,
											const std::array<short, kMaxResistTypes>& overlay,
											int target_sum, int lo, int hi) {
	constexpr int kMaxPasses = 4;
	for(int pass = 0; pass < kMaxPasses; ++pass) {
		int sum = 0;
		for(const unsigned bit : bits) {
			sum += mob->resistance[static_cast<std::size_t>(procarea_resist_index(bit))];
		}
		int diff = target_sum - sum;
		if(diff == 0) {
			return;
		}
		for(const unsigned bit : bits) {
			if(diff == 0) {
				break;
			}
			const int index = procarea_resist_index(bit);
			const int current = mob->resistance[static_cast<std::size_t>(index)];
			int wanted = current;
			if(diff > 0) {
				wanted = std::min(hi, current + diff);
			}
			else {
				wanted = std::max(lo, current + diff);
			}
			if(wanted == current) {
				continue;
			}
			procarea_set_final_resistance(mob, index, wanted,
										  overlay[static_cast<std::size_t>(index)]);
			const int after = mob->resistance[static_cast<std::size_t>(index)];
			diff -= after - current;
		}
	}
}

/**
 * Resistenze Dimensione: budget di fascia diviso in modo uniforme.
 * Una fisica e tre magiche restano leggermente sopra le altre.
 * CHARM e SLEEP sempre +100, HOLD per fascia.
 * Le soglie arma (NONMAG, +1..+4) restano quelle dell'archetipo.
 * Da chiamare dopo SetRacialStuff, che sincronizza le resistenze di razza.
 */
static void procarea_apply_resist_budget(char_data* mob, int template_band, ProcMobKind kind,
										 int add_slot, ProcMobClassContext class_ctx) {
	if(mob == nullptr || kind == ProcMobKind::Hireling) {
		return;
	}
	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const ProcResistRole role = procarea_resist_role(kind, add_slot, class_ctx);

	std::array<short, kMaxResistTypes> overlay{};
	procarea_measure_resist_overlay(mob, overlay);

	constexpr int kResistFloor = -100;
	const int phys_cap = procarea_physical_resist_cap(role);
	const int magic_cap = procarea_magical_resist_cap(band, role);
	const int phys_budget = procarea_resist_budget(band, role, false);
	const int magic_budget = procarea_resist_budget(band, role, true);

	std::array<int, 3> phys{};
	std::array<int, 10> magic{};
	constexpr int kResistPeakBonus = 12;
	procarea_distribute_resist_budget(phys_budget, static_cast<int>(phys.size()), kResistFloor,
									  phys_cap, 1, kResistPeakBonus, phys.data());
	procarea_distribute_resist_budget(magic_budget, static_cast<int>(magic.size()), kResistFloor,
									  magic_cap, 3, kResistPeakBonus, magic.data());

	for(std::size_t i = 0; i < kProcPhysicalResistBits.size(); ++i) {
		const int index = procarea_resist_index(kProcPhysicalResistBits[i]);
		procarea_set_final_resistance(mob, index, phys[i], overlay[static_cast<std::size_t>(index)]);
	}
	for(std::size_t i = 0; i < kProcMagicalResistBits.size(); ++i) {
		const int index = procarea_resist_index(kProcMagicalResistBits[i]);
		procarea_set_final_resistance(mob, index, magic[i],
									  overlay[static_cast<std::size_t>(index)]);
	}

	const int charm_index = procarea_resist_index(IMM_CHARM);
	procarea_set_final_resistance(mob, charm_index, 100,
								  overlay[static_cast<std::size_t>(charm_index)]);
	const int sleep_index = procarea_resist_index(IMM_SLEEP);
	procarea_set_final_resistance(mob, sleep_index, 100,
								  overlay[static_cast<std::size_t>(sleep_index)]);
	const int hold_index = procarea_resist_index(IMM_HOLD);
	procarea_set_final_resistance(mob, hold_index, procarea_roll_hold_resist(band, role),
								  overlay[static_cast<std::size_t>(hold_index)]);

	const int phys_target = std::clamp(phys_budget, 3 * kResistFloor, 3 * phys_cap);
	const int magic_target = std::clamp(magic_budget, 10 * kResistFloor, 10 * magic_cap);
	procarea_rebalance_resist_group(mob, kProcPhysicalResistBits, overlay, phys_target,
									kResistFloor, phys_cap);
	procarea_rebalance_resist_group(mob, kProcMagicalResistBits, overlay, magic_target,
									kResistFloor, magic_cap);
	SyncImmunities(mob);
}

static char_data* procarea_create_mob(int archetype_index, float eq_index, int template_band,
									  int group_max_level, ProcMobKind kind, ProcAreaInstance* inst,
									  bool follow_anchor_sentinel, int add_slot,
									  ProcMobClassContext class_ctx, bool solo_mode,
									  float party_power_mult, bool solo_owner_is_basher,
									  const char_data* boss_for_add) {
	if(archetype_index < 0 || archetype_index >= PROCAREA_ARCHETYPE_COUNT) {
		mudlog(LOG_ERROR, "procarea: invalid archetype index %d", archetype_index);
		return nullptr;
	}

	const ProcMobArchetypeText& text = kProcMobArchetypeTexts[archetype_index];
	char_data* mob = nullptr;
	CREATE(mob, char_data, 1);
	if(mob == nullptr) {
		mudlog(LOG_ERROR, "procarea: CREATE mob failed for archetype %d", archetype_index);
		return nullptr;
	}

	clear_char(mob);
	mob->specials.last_direction = -1;
	mob->mult_att = 1.0f;
	mob->specials.spellfail = 101;
	mob->specials.mobtype = 'L';

	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int archetype =
		std::clamp(archetype_index, 0, PROCAREA_ARCHETYPE_COUNT - 1);
	const ProcArchetypeCombat& combat = kProcBandCombat[band][archetype];
	const std::string short_desc =
		procarea_article_short(text.short_title, combat.sex);
	mob->player.name = strdup(text.keywords != nullptr ? text.keywords : "");
	mob->player.short_descr = strdup(short_desc.c_str());
	mob->player.long_descr = procarea_dup_text(text.long_desc, true);
	mob->player.description = procarea_dup_text(text.look, true);
	mob->player.sounds = procarea_dup_text(text.agg, true);
	mob->player.distant_snds = procarea_dup_text(text.sound, true);
	mob->player.title = nullptr;

	SET_BIT(mob->specials.act, ACT_ISNPC);
	mob->player.iClass = 0;
	mob->player.time.birth = time(nullptr);
	mob->player.time.played = 0;
	mob->player.time.logon = time(nullptr);
	mob->player.weight = 200;
	mob->player.height = 198;
	for(int i = 0; i < 3; ++i) {
		GET_COND(mob, i) = -1;
	}
	for(int i = 0; i < MAX_WEAR; ++i) {
		mob->equipment[i] = nullptr;
	}

	const int combat_band = procarea_combat_band(template_band, solo_mode);
	procarea_apply_band_combat(mob, combat_band, archetype_index);
	if(combat_band != std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1)) {
		const int run_band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
		mob->points.gold = kProcBandCombat[run_band][archetype].gold;
	}
	mob->mult_att = procarea_band_mult_att(template_band, kind);
	procarea_apply_hold_defense(mob, kind);
	/* Prima di equip classe / scaling / SetRacialStuff: tutti chiamano
	 * SyncImmunities, che rilegge solo base_resistance. */
	CaptureImmunityBase(mob);
	procarea_apply_aggressive(mob, template_band, kind);
	ProcBossRollClass boss_roll = ProcBossRollClass::Cleric;
	float none_mult = 1.0f;
	float caster_keep = 1.0f;
	if(solo_mode && inst != nullptr) {
		none_mult = inst->solo_corridor_none_mult;
		caster_keep = inst->solo_caster_keep_mult;
	}
	procarea_apply_class_role(mob, kind, add_slot, template_band, class_ctx, solo_mode,
							  solo_owner_is_basher, boss_for_add, &boss_roll, none_mult,
							  caster_keep);
	procarea_apply_mob_alignment(mob, kind, inst);
	procarea_apply_sentinel(mob, kind, follow_anchor_sentinel, class_ctx);
	procarea_scale_mob(mob, eq_index, template_band, group_max_level, kind, class_ctx, solo_mode,
					   party_power_mult, inst);
	if(kind == ProcMobKind::Boss) {
		procarea_apply_boss_class_buffs(mob, template_band, boss_roll, combat_band);
	}
	procarea_sync_mob_weapon_dice(mob);

	const int level = GET_LEVEL(mob, WARRIOR_LEVEL_IND);
	mob->abilities.str = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->abilities.intel = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->abilities.wis = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->abilities.dex = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->abilities.con = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->abilities.chr = static_cast<ubyte>(MIN(10 + number(0, MAX(1, level / 5)), 18));
	mob->tmpabilities = mob->abilities;
	mob->points.max_mana = 100;
	mob->points.max_move = NewMobMov(mob);
	for(int i = 0; i < 5; ++i) {
		mob->specials.apply_saving_throw[i] =
			static_cast<sbyte>(MAX(20 - level, 2));
	}

	GET_EXP(mob) = procarea_compute_mob_exp(mob, group_max_level, template_band, kind,
											archetype_index,
											inst != nullptr ? inst->entry_xp_mult : 1.0f);
	/* Cristallo: moltiplicatore XP dopo la potenza impressa. Il tetto XP per
	 * kill (procarea_exp_cap) resta invariato. */
	if(inst != nullptr && inst->crystal_resolved) {
		const float xp_mult =
			procarea_crystal_balance(static_cast<int>(inst->crystal_tier)).xp_mult;
		const long long scaled =
			std::llround(static_cast<double>(GET_EXP(mob)) * static_cast<double>(xp_mult));
		GET_EXP(mob) = static_cast<int>(std::clamp(scaled, 1LL, static_cast<long long>(INT_MAX)));
	}
	/* Gruppo: allarga il pool prima dello split (duo/trio x n; 4+ x n-1). */
	if(inst != nullptr && !inst->solo_mode) {
		const int pool_mult =
			procarea_group_xp_pool_mult(procarea_roster_pc_count(*inst));
		if(pool_mult > 1) {
			const long long scaled =
				static_cast<long long>(GET_EXP(mob)) * static_cast<long long>(pool_mult);
			GET_EXP(mob) =
				static_cast<int>(std::clamp(scaled, 1LL, static_cast<long long>(INT_MAX)));
		}
	}
	/* Cristallo: moltiplicatore oro anche sull'oro dei mob (cade nel cadavere). */
	if(inst != nullptr) {
		GET_GOLD(mob) = procarea_crystal_scale_gold(*inst, GET_GOLD(mob));
	}

	mob->nr = -1;
	mob->generic = procarea_archetype_vnum(archetype_index, template_band);
	mob->commandp = static_cast<int>(kind);
	GET_RACE(mob) = text.race;
	SetRacialStuff(mob);
	// Budget resistenze fisiche/magiche per fascia: dopo SetRacialStuff (razza gia' sincronizzata).
	procarea_apply_resist_budget(mob, template_band, kind, add_slot, class_ctx);
	procarea_clear_npc_grudges(mob);
	mob->points.mana = mana_limit(mob);
	mob->points.move = move_limit(mob);
	mob->specials.tick = mob_tick_count++;
	if(mob_tick_count == TICK_WRAP_COUNT) {
		mob_tick_count = 0;
	}

	mob->next = character_list;
	character_list = mob;
	mob_count++;

	return mob;
}

static void procarea_populate_room(ProcAreaInstance& inst, const ProcAreaDifficulty& diff,
								   long room_vnum, ProcArchetype type, int depth, int max_depth,
								   int theme_id) {
	const int depth_bonus = procarea_depth_spawn_bonus(diff, depth, max_depth);
	const ProcDensityConfig& dens = procarea_density_config();
	const int sec_corr = std::clamp(
		procarea_bias_scale_int(dens.sec_corr, dens.bias), 0, 95);
	const int sec_tre =
		std::clamp(procarea_bias_scale_int(dens.sec_tre, dens.bias), 0, 95);
	const int sec_trap =
		std::clamp(procarea_bias_scale_int(dens.sec_trap, dens.bias), 0, 95);

	switch(type) {
	case ProcArchetype::Entrance:
		break;
	case ProcArchetype::Corridor: {
		const int chance = std::clamp(diff.corridor_spawn_pct + depth_bonus, 0, 95);
		if(number(0, 99) < chance) {
			procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
									  diff.group_max_level, ProcMobKind::Normal, theme_id, &inst,
									  false, -1, ProcMobClassContext::Corridor, diff.solo_mode,
									  diff.party_power_mult, diff.solo_owner_is_basher);
		}
		if(depth >= std::max(2, max_depth / 3) &&
		   number(0, 99) < std::clamp(sec_corr + depth_bonus, 0, 99)) {
			procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
									  diff.group_max_level, ProcMobKind::Normal, theme_id, &inst,
									  false, -1, ProcMobClassContext::Corridor, diff.solo_mode,
									  diff.party_power_mult, diff.solo_owner_is_basher);
		}
		break;
	}
	case ProcArchetype::Treasure: {
		// Ogni stanza tesoro ha almeno un custode; il secondo resta probabilistico.
		procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
								  diff.group_max_level, ProcMobKind::Normal, theme_id, &inst,
								  false, -1, ProcMobClassContext::Treasure, diff.solo_mode,
								  diff.party_power_mult, diff.solo_owner_is_basher);
		if(number(0, 99) < std::clamp(sec_tre + depth_bonus, 0, 99)) {
			procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
									  diff.group_max_level, ProcMobKind::Normal, theme_id, &inst,
									  false, -1, ProcMobClassContext::Treasure, diff.solo_mode,
									  diff.party_power_mult, diff.solo_owner_is_basher);
		}
		procarea_plant_treasure_hoard(room_vnum);
		break;
	}
	case ProcArchetype::Trap: {
		char_data* trap =
			procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
									  diff.group_max_level, ProcMobKind::Trap, theme_id, &inst,
									  false, -1, ProcMobClassContext::Corridor, diff.solo_mode,
									  diff.party_power_mult, diff.solo_owner_is_basher);
		int add_slot = 0;
		char_data* add =
			procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
									  diff.group_max_level, ProcMobKind::Normal, theme_id, &inst,
									  true, add_slot++, ProcMobClassContext::Trap, diff.solo_mode,
									  diff.party_power_mult, diff.solo_owner_is_basher);
		if(trap != nullptr && add != nullptr) {
			procarea_link_anchor_add(add, trap);
		}
		if(number(0, 99) < std::clamp(sec_trap + depth_bonus, 0, 99)) {
			add = procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
											diff.group_max_level, ProcMobKind::Normal, theme_id,
											&inst, true, add_slot++, ProcMobClassContext::Trap,
											diff.solo_mode, diff.party_power_mult,
											diff.solo_owner_is_basher);
			if(trap != nullptr && add != nullptr) {
				procarea_link_anchor_add(add, trap);
			}
		}
		break;
	}
	case ProcArchetype::Boss: {
		const int boss_idx = procarea_pick_boss_archetype(theme_id);
		char_data* boss = procarea_create_mob(boss_idx, diff.eq_index, diff.effective_band,
											  diff.group_max_level, ProcMobKind::Boss, &inst,
											  false, -1, ProcMobClassContext::Corridor,
											  diff.solo_mode, diff.party_power_mult,
											  diff.solo_owner_is_basher);
		if(boss == nullptr) {
			break;
		}
		char_to_room(boss, room_vnum);
		procarea_apply_air_room_flight(boss, room_vnum);
		for(int i = 0; i < diff.boss_adds; ++i) {
			char_data* add =
				procarea_spawn_scaled_mob(room_vnum, diff.effective_band, diff.eq_index,
										  diff.group_max_level, ProcMobKind::Normal, theme_id,
										  &inst, true, i, ProcMobClassContext::Corridor,
										  diff.solo_mode, diff.party_power_mult,
										  diff.solo_owner_is_basher, boss);
			if(add != nullptr) {
				procarea_link_boss_add(add, boss);
			}
		}
		break;
	}
	default:
		break;
	}
}

int count_mobs(const ProcAreaInstance& inst) {
	int count = 0;
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(struct char_data* mob = rp->people; mob != nullptr; mob = mob->next_in_room) {
			if(IS_NPC(mob) && !IS_SET(mob->specials.act, ACT_POLYSELF) && !is_hireling_mob(mob)) {
				++count;
			}
		}
	}
	return count;
}

void open_exit_portal(ProcAreaInstance& inst) {
	if(inst.exit_portal_open || inst.boss_vnum <= 0) {
		return;
	}

	inst.exit_portal_open = true;
	send_to_room(
		"\n\r$c0015Una luce fredda squarcia l'oscurita': si apre un portale verso la fontana di Myst!\n\r",
		inst.boss_vnum);

	const int portal_rnum = real_object(kProcExitPortalObj);
	if(portal_rnum < 0) {
		mudlog(LOG_ERROR, "procarea: exit portal obj %d not found", kProcExitPortalObj);
		return;
	}

	struct obj_data* portale = read_object(portal_rnum, REAL);
	if(portale == nullptr) {
		mudlog(LOG_ERROR, "procarea: read_object(%d) failed", kProcExitPortalObj);
		return;
	}
	obj_to_room(portale, inst.boss_vnum);
}

static int procarea_room_depth(const std::vector<ProcLayoutRoom>& layout, int node) {
	std::vector<int> depth(layout.size(), -1);
	std::vector<int> queue;
	queue.push_back(0);
	depth[0] = 0;
	for(size_t qi = 0; qi < queue.size(); ++qi) {
		const int current = queue[qi];
		for(int neighbor : layout[static_cast<size_t>(current)].neighbors) {
			if(neighbor < 0 || neighbor >= static_cast<int>(layout.size())) {
				continue;
			}
			if(depth[static_cast<size_t>(neighbor)] >= 0) {
				continue;
			}
			depth[static_cast<size_t>(neighbor)] = depth[static_cast<size_t>(current)] + 1;
			queue.push_back(neighbor);
		}
	}
	return depth[static_cast<size_t>(node)];
}

struct ProcCrystalProfile {
	float mob_mult;
	float frag_mult;
	int frag_drop_corridor_pct;
	int frag_drop_treasure_pct;
	const char* label;
	const char* flavor;
};

static constexpr const char* kProcCrystalLabels[PROCAREA_CRYSTAL_COUNT] = {
	"Verde", "Blu", "Rosso", "Arancione", "Fucsia",
};
static constexpr const char* kProcCrystalFlavors[PROCAREA_CRYSTAL_COUNT] = {
	"addestramento: custodi attenuati, pochi frammenti di runa",
	"sentiero morbido: la dimensione cede con parsimonia",
	"armonia con la tua essenza impressa all'ingresso",
	"foga crescente: custodi duri e rune generose",
	"estremo: ferocia massima e rune generose",
};

[[nodiscard]] static bool procarea_is_crystal_obj(const struct obj_data* obj) {
	if(obj == nullptr || obj->item_number != -1) {
		return false;
	}
	const int tier = obj->char_vnum - PROCAREA_CRYSTAL_OBJ_BASE;
	return tier >= 0 && tier < PROCAREA_CRYSTAL_COUNT;
}

[[nodiscard]] static int procarea_tier_index(ProcCrystalTier tier) {
	return static_cast<int>(tier);
}

[[nodiscard]] static ProcCrystalProfile procarea_crystal_profile(ProcCrystalTier tier) {
	const int idx = procarea_tier_index(tier);
	const int safe = (idx < 0 || idx >= PROCAREA_CRYSTAL_COUNT) ? 2 : idx;
	const ProcCrystalBalance& bal = procarea_rewards_config().crystal[safe];
	return ProcCrystalProfile{ bal.mob_mult, bal.frag_mult, bal.frag_drop_corridor_pct,
							   bal.frag_drop_treasure_pct, kProcCrystalLabels[safe],
							   kProcCrystalFlavors[safe] };
}

ProcCrystalTier parse_crystal_tier(std::string_view arg) {
	std::string lowered(arg);
	for(char& c : lowered) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	if(lowered.find("verde") != std::string::npos || lowered.find("green") != std::string::npos) {
		return ProcCrystalTier::Green;
	}
	if(lowered.find("blu") != std::string::npos || lowered.find("blue") != std::string::npos) {
		return ProcCrystalTier::Blue;
	}
	if(lowered.find("rosso") != std::string::npos || lowered.find("red") != std::string::npos) {
		return ProcCrystalTier::Red;
	}
	if(lowered.find("arancione") != std::string::npos || lowered.find("orange") != std::string::npos ||
	   lowered.find("ambra") != std::string::npos) {
		return ProcCrystalTier::Orange;
	}
	if(lowered.find("fucsia") != std::string::npos || lowered.find("fuchsia") != std::string::npos ||
	   lowered.find("magenta") != std::string::npos) {
		return ProcCrystalTier::Fuchsia;
	}
	return ProcCrystalTier::Pending;
}

static void procarea_add_room_extra(struct room_data* room, const char* keywords,
									const char* desc) {
	if(room == nullptr || keywords == nullptr || desc == nullptr) {
		return;
	}
	struct extra_descr_data* ed = nullptr;
	CREATE(ed, extra_descr_data, 1);
	ed->keyword = strdup(keywords);
	ed->description = strdup(desc);
	ed->next = room->ex_description;
	room->ex_description = ed;
}

static void procarea_clear_room_extras(struct room_data* room) {
	if(room == nullptr) {
		return;
	}
	for(struct extra_descr_data* ed = room->ex_description; ed != nullptr;) {
		struct extra_descr_data* next = ed->next;
		if(ed->keyword != nullptr) {
			free(ed->keyword);
		}
		if(ed->description != nullptr) {
			free(ed->description);
		}
		free(ed);
		ed = next;
	}
	room->ex_description = nullptr;
}

static const char* const kCrystalExtraKeys[] = {
	"verde cristallo-verde",
	"blu cristallo-blu",
	"rosso cristallo-rosso",
	"arancione cristallo-arancione",
	"fucsia cristallo-fucsia",
};

static const char* const kCrystalExtraDesc[] = {
	"$c0010Cristallo verde$c0007\n\r"
	"Fluttua a mezz'aria, tiepido come pelle appena svegliata: al tuo respiro si ammorbidisce e le rune\n\r"
	"nei muri perdono filo, come se la nebbia accettasse di farsi da parte.\n\r"
	"Sintonizzarlo aprirebbe un sentiero clemente: custodi smorzati, pochi frammenti di runa.\n\r"
	"Addestramento senza vanita', per chi vuole imparare il sigillo senza bruciarlo.",
	"$c0012Cristallo blu$c0007\n\r"
	"Sospeso nel semicerchio, batte lento come marea: ogni impulso lascia scie di luce fredda che\n\r"
	"si spegono subito, come stelle affogate.\n\r"
	"La dimensione obbedirebbe con parsimonia: sentiero morbido, guardie attenuate, rune\n\r"
	"contate. Non e' indulgenza: e' disciplina che risparmia il sangue.",
	"$c0009Cristallo rosso$c0007\n\r"
	"Risponde al ritmo del tuo cuore, o a quello impresso all'ingresso se il capogruppo e' altro.\n\r"
	"Le rune sulle pareti si allineano al battito e per un istante la nebbia sembra riconoscerti.\n\r"
	"Sintonia naturale con la potenza che avete portato oltre la fontana: ne' regalo, ne' trappola.",
	"$c0011Cristallo arancione$c0007\n\r"
	"Arde sotto la superficie opaca: non brucia la mano, ma l'aria intorno sa di ferro riscaldato\n\r"
	"e di pioggia imminente.\n\r"
	"La nebbia obbedirebbe con impazienza: custodi duri, rune generose, foga crescente.\n\r"
	"Per chi ha gia' misurato il rosso e vuole spingersi oltre senza chiedere permesso.",
	"$c1013Cristallo fucsia$c0007\n\r"
	"Taglia lo sguardo come vetro rotto al sole: la luce che emette non illumina, traccia.\n\r"
	"Per un attimo senti la gabbia toracica stringersi al ritmo del cristallo.\n\r"
	"Estremo rischio: ferocia massima, rune generose, custodi che non chiedono scusa.\n\r"
	"La dimensione non cederebbe: obbedirebbe solo per vedere se sopravvivi.",
};

static_assert(std::size(kCrystalExtraKeys) == PROCAREA_CRYSTAL_COUNT,
			  "procarea crystal extra keys");
static_assert(std::size(kCrystalExtraDesc) == PROCAREA_CRYSTAL_COUNT,
			  "procarea crystal extra desc");

static constexpr ProcRoomTemplate kProcCrystalChamberRoom {
	"$c0014Sala del Sigillo$c0007",
	"Una camera ovale sospesa nella nebbia, senza angoli veri: le pareti non sono pietra,\n\r"
	"ma rune instabili che si riscrivono da sole e non lasciano scorgere alcuna uscita.\n\r"
	"Sotto i piedi il pavimento e' luce opaca; l'aria sa di metallo freddo e di pioggia\n\r"
	"che non e' mai caduta.\n\r"
	"Al centro, cinque cristalli fluttuano a semicerchio.\n\r"
	"Il $c0010verde$c0007 vacilla, promettendo un sentiero clemente; il $c0012blu$c0007 pulsa\n\r"
	"lento e parsimonioso. Il $c0009rosso$c0007 batte al ritmo impresso all'ingresso,\n\r"
	"come naturale sintonia con la fontana. L'$c0011arancione$c0007 arde impaziente\n\r"
	"sotto la corteccia opaca; il $c1013fucsia$c0007 stride di luce tagliente.\n\r"
	"La sala attende un solo tocco. Finche' nessuno $c0014sceglie$c0007, le rune\n\r"
	"tengono chiuso il varco: oltre il vetro nulla prende forma, e la nebbia resta\n\r"
	"immobile come un respiro trattenuto.\n\r",
	SECT_INSIDE,
	static_cast<long>(INDOORS | DARK),
};

[[nodiscard]] static std::string hireling_classes_look_text(unsigned long mask) {
	struct Tok {
		unsigned long bit;
		const char* name;
	};
	static constexpr Tok kToks[] = {
		{ CLASS_MAGIC_USER, "maghi" },     { CLASS_SORCERER, "stregoni" },
		{ CLASS_PSI, "psionici" },         { CLASS_DRUID, "druidi" },
		{ CLASS_CLERIC, "chierici" },      { CLASS_WARRIOR, "guerrieri" },
		{ CLASS_THIEF, "ladri" },          { CLASS_MONK, "monaci" },
		{ CLASS_BARBARIAN, "barbari" },    { CLASS_PALADIN, "paladini" },
		{ CLASS_RANGER, "ranger" },
	};
	std::string out;
	for(const Tok& t : kToks) {
		if((mask & t.bit) == 0UL) {
			continue;
		}
		if(!out.empty()) {
			out += "$c0007, $c0015";
		}
		out += t.name;
	}
	if(out.empty()) {
		return "$c0009nessuna$c0007";
	}
	if(mask == PROCAREA_HIRELING_ALL_PC_CLASSES) {
		return "$c0015tutte$c0007";
	}
	return std::string("$c0015") + out + "$c0007";
}

static void procarea_append_room_description(struct room_data* room, const char* add) {
	if(room == nullptr || add == nullptr || add[0] == '\0') {
		return;
	}
	const char* old = room->description != nullptr ? room->description : "";
	std::string combined = std::string(old) + add;
	if(room->description != nullptr) {
		free(room->description);
	}
	room->description = strdup(combined.c_str());
}

/** Solo + hireling enabled: cartello lookable congelato alla config di creazione istanza. */
static void spawn_entrance_hireling_sign(ProcAreaInstance& inst, struct room_data* rp,
										 bool append_room_hint) {
	if(!inst.solo_mode || rp == nullptr) {
		return;
	}
	const ProcHirelingConfig& cfg = procarea_hireling_config();
	if(!cfg.enabled) {
		return;
	}

	std::ostringstream desc;
	desc << "$c0014=== Cartello della Scorta ===$c0007\n\r"
		 << "Rune $c0011dorate$c0007 e inchiostro di $c0012bruma$c0007 spiegano il patto:\n\r"
		 << "\n\r"
		 << "Comando: $c0015assolda tank$c0007 oppure $c0015assolda curatore$c0007\n\r"
		 << "Senza argomento, $c0015assolda$c0007 mostra sintassi, costi e penalita'.\n\r"
		 << "$c0014Tank$c0007: ti protegge, rescue, e colpisce i nemici.\n\r"
		 << "$c0014Curatore$c0007: ti segue, sanctuary, heal e cure, senza fare da tank.\n\r"
		 << "\n\r";
	if(cfg.allow_multi) {
		desc << "Chi: $c0010anche multiclasse$c0007, tra le classi ammesse.\n\r";
	} else {
		desc << "Chi: solo $c0010monoclasse$c0007, tra le classi ammesse.\n\r";
	}
	desc << "Classi: " << hireling_classes_look_text(cfg.class_mask) << ".\n\r"
		 << "\n\r"
		 << "Costi per acquisto in questa run (banda = fascia effettiva):\n\r"
		 << "  1o: solo $c0011frammenti$c0007 $c0015(livello x banda x " << cfg.frag_num
		 << ") / " << cfg.frag_den << "$c0007\n\r"
		 << "  2o: solo $c0011oro$c0007 $c0015livello x banda x "
		 << format_thousands(cfg.gold_per_level) << "$c0007\n\r"
		 << "  3o: solo oro $c0015x1.5$c0007 rispetto al 2o\n\r"
		 << "  4o in poi: solo oro $c0015x2$c0007 rispetto al 2o\n\r"
		 << "Se i frammenti non bastano, spezzi $c0013rune$c0007 intere ("
		 << procarea_fragments_per_rune() << " frag/runa; il resto resta in frammenti).\n\r"
		 << "\n\r"
		 << "Ogni acquisto fino al 3o abbassa di $c00091 fascia$c0007 gli $c0014oggetti$c0007 "
			"del tesoro del boss.\n\r"
		 << "Dal 4o acquisto la penalita' resta $c0009-3$c0007. I frammenti di runa non calano.\n\r"
		 << "\n\r";
	if(cfg.rebuy) {
		desc << "Se la scorta $c0009cade$c0007, in questa run $c0010puoi$c0007 riassoldarne un'altra.\n\r";
	} else {
		desc << "Se la scorta $c0009cade$c0007, in questa run $c0009non$c0007 puoi riassoldarne un'altra.\n\r";
	}
	desc << "Max $c0015una$c0007 scorta alla volta. La penalita' resta fino a fine run.";

	procarea_add_room_extra(rp, "cartello manifesto scorta assolda tabella", desc.str().c_str());
	if(append_room_hint) {
		procarea_append_room_description(
			rp,
			"Su un pilastro di rune fluttua un $c0014cartello$c0007 luminoso:\n\r"
			"spiega come $c0014assoldare$c0007 una scorta tank o curatore.\n\r");
	}
}

void spawn_entrance_crystals(ProcAreaInstance& inst) {
	if(inst.entrance_vnum <= 0) {
		return;
	}
	struct room_data* rp = real_roomp(inst.entrance_vnum);
	if(rp == nullptr) {
		return;
	}
	procarea_clear_room_extras(rp);
	for(int idx = 0; idx < PROCAREA_CRYSTAL_COUNT; ++idx) {
		procarea_add_room_extra(rp, kCrystalExtraKeys[idx], kCrystalExtraDesc[idx]);
	}
	spawn_entrance_hireling_sign(inst, rp, true);
}

void remove_entrance_crystals(ProcAreaInstance& inst) {
	if(inst.entrance_vnum <= 0) {
		return;
	}
	struct room_data* rp = real_roomp(inst.entrance_vnum);
	if(rp == nullptr) {
		return;
	}
	procarea_clear_room_extras(rp);
	struct obj_data* next = nullptr;
	for(struct obj_data* obj = rp->contents; obj != nullptr; obj = next) {
		next = obj->next_content;
		if(procarea_is_crystal_obj(obj)) {
			obj_from_room(obj);
			extract_obj(obj);
		}
	}
	/* Cartello scorta resta dopo la sintonia (extras cristallo rimossi). */
	spawn_entrance_hireling_sign(inst, rp, false);
}

void open_entrance_passage(ProcAreaInstance& inst) {
	if(inst.entrance_vnum <= 0 || inst.entrance_exit_dir < 0 || inst.entrance_neighbor_vnum <= 0) {
		return;
	}
	procarea_link_rooms(inst.entrance_vnum, inst.entrance_exit_dir, inst.entrance_neighbor_vnum);
}

void populate_instance_after_crystal(ProcAreaInstance& inst) {
	if(inst.cached_layout.empty() || inst.room_vnums.size() != inst.cached_layout.size()) {
		mudlog(LOG_SYSERR, "procarea: populate_instance_after_crystal layout mismatch instance %d",
			   inst.id);
		return;
	}
	if(!inst.solo_mode) {
		const int pcs_now = std::clamp(procarea_count_pcs_in_instance(inst), 1,
									   PROCAREA_PARTY_SIZE_CAP);
		if(pcs_now > inst.party_size_at_density) {
			procarea_bump_pending_density_spawns(inst, pcs_now);
			inst.party_size_at_density = pcs_now;
		}
	}
	const ProcAreaDifficulty& diff = inst.cached_diff;
	const int max_depth = inst.cached_max_depth;
	for(size_t i = 0; i < inst.cached_layout.size(); ++i) {
		if(inst.cached_layout[i].type == ProcArchetype::Entrance) {
			continue;
		}
		const long vnum = inst.room_vnums[i];
		const int depth = procarea_room_depth(inst.cached_layout, static_cast<int>(i));
		procarea_populate_room(inst, diff, vnum, inst.cached_layout[i].type, depth, max_depth,
							   inst.theme_id);
	}
	if(!inst.solo_mode) {
		inst.density_anchor_mobs = count_mobs(inst);
		inst.density_size_at_anchor =
			std::clamp(inst.party_size_at_density, 1, PROCAREA_PARTY_DENSITY_CAP);
		inst.density_quota_filled = inst.density_anchor_mobs;
		mudlog(LOG_CHECK,
			   "procarea: instance %d density anchor %d mobs at %d PG (dens %.2f)",
			   inst.id, inst.density_anchor_mobs, inst.density_size_at_anchor,
			   procarea_party_density_mult(inst.density_size_at_anchor));
	}
}

bool apply_crystal_choice(ProcAreaInstance& inst, ProcCrystalTier tier) {
	if(inst.crystal_resolved) {
		return false;
	}
	if(tier == ProcCrystalTier::Pending) {
		return false;
	}

	const ProcCrystalProfile profile = procarea_crystal_profile(tier);
	inst.crystal_tier = tier;
	inst.crystal_resolved = true;
	inst.crystal_mob_mult = profile.mob_mult;
	inst.crystal_frag_mult = profile.frag_mult;
	inst.crystal_frag_drop_corridor_pct = profile.frag_drop_corridor_pct;
	inst.crystal_frag_drop_treasure_pct = profile.frag_drop_treasure_pct;

	populate_instance_after_crystal(inst);
	open_entrance_passage(inst);
	remove_entrance_crystals(inst);

	std::ostringstream msg;
	msg << "\n\r$c0010Il Cristallo " << profile.label << " risponde al tocco del capogruppo:$c0007 "
		<< profile.flavor << ".\n\r"
		<< "La nebbia si dirada: il sentiero si apre.\n\r";
	notify_instance_party(inst, msg.str().c_str());

	mudlog(LOG_CHECK,
		   "procarea: instance %d crystal %s (mob x%.2f frag x%.2f corr %d%% tes %d%%)",
		   inst.id, profile.label, inst.crystal_mob_mult, inst.crystal_frag_mult,
		   inst.crystal_frag_drop_corridor_pct, inst.crystal_frag_drop_treasure_pct);
	return true;
}

int create_instance(float group_eq_index, int group_max_level, long return_room,
					long& entrance_vnum, const char* owner_name, bool solo_mode, int party_size,
					bool solo_owner_is_basher, int entry_max_hit, float solo_toughness_mult,
					float solo_corridor_none_mult, float solo_caster_keep_mult,
					const char* solo_kit_label) {
	ProcAreaDifficulty diff = procarea_difficulty_from_eq(group_eq_index);
	if(solo_mode) {
		diff = procarea_difficulty_apply_solo(diff);
	}
	diff.group_max_level = group_max_level;
	diff.solo_mode = solo_mode;
	diff.solo_owner_is_basher = solo_owner_is_basher;
	diff.solo_toughness_mult = solo_mode ? std::clamp(solo_toughness_mult, 0.70f, 1.00f) : 1.0f;
	diff.solo_corridor_none_mult = solo_mode ? std::max(1.0f, solo_corridor_none_mult) : 1.0f;
	diff.solo_caster_keep_mult =
		solo_mode ? std::clamp(solo_caster_keep_mult, 0.0f, 1.0f) : 1.0f;
	if(solo_mode) {
		diff.party_power_mult = 1.0f;
	} else {
		const int clamped_party = std::clamp(party_size, 1, PROCAREA_PARTY_SIZE_CAP);
		diff = procarea_difficulty_apply_party_density(diff, clamped_party);
		diff.party_power_mult = procarea_party_power_mult(clamped_party);
	}
	if(static_cast<int>(g_instances.size()) >= PROCAREA_MAX_ACTIVE) {
		mudlog(LOG_SYSERR, "procarea: too many active instances");
		return -1;
	}

	std::vector<ProcLayoutRoom> layout;
	std::vector<ProcLayoutEdge> edges;
	bool layout_ok = false;
	for(int attempt = 0; attempt < 12; ++attempt) {
		const int target_rooms = number(diff.rooms_min, diff.rooms_max);
		layout.clear();
		edges.clear();
		if(!procarea_generate_layout(target_rooms, diff.max_branches, diff.branch_chance,
									 layout)) {
			continue;
		}
		if(!procarea_assign_directions(layout, edges)) {
			continue;
		}
		if(!procarea_instance_fits_in_world(g_next_instance_id,
											static_cast<int>(layout.size()))) {
			mudlog(LOG_SYSERR, "procarea: instance %d vnums exceed WORLD_SIZE",
				   g_next_instance_id);
			return -1;
		}
		layout_ok = true;
		break;
	}
	if(!layout_ok) {
		mudlog(LOG_SYSERR, "procarea: layout/direction generation failed (eq %.0f)",
			   group_eq_index);
		return -1;
	}

	const int instance_id = g_next_instance_id++;

	ProcAreaInstance inst{};
	inst.id = instance_id;
	inst.group_eq_index = group_eq_index;
	inst.template_band = diff.template_band;
	inst.effective_band = diff.effective_band;
	inst.group_max_level = group_max_level;
	inst.entry_xp_mult =
		procarea_compute_entry_xp_mult(group_eq_index, group_max_level);
	inst.theme_id = procarea_pick_theme_id();
	inst.base_vnum = procarea_instance_base_vnum(instance_id);
	inst.return_room = return_room;
	inst.exit_portal_open = false;
	inst.created_at = time(nullptr);
	inst.last_activity = inst.created_at;
	if(owner_name != nullptr && *owner_name != '\0') {
		inst.owner_name = owner_name;
	}
	inst.solo_mode = solo_mode;
	inst.solo_owner_is_basher = solo_mode && solo_owner_is_basher;
	if(solo_mode) {
		inst.solo_toughness_mult = diff.solo_toughness_mult;
		inst.solo_corridor_none_mult = diff.solo_corridor_none_mult;
		inst.solo_caster_keep_mult = diff.solo_caster_keep_mult;
		inst.solo_kit_label =
			(solo_kit_label != nullptr && *solo_kit_label != '\0') ? solo_kit_label : "solo";
		inst.entry_max_hit = std::max(0, entry_max_hit);
		inst.party_size_at_scale = 1;
		inst.party_power_mult = 1.0f;
		inst.party_size_at_density = 1;
		inst.density_anchor_mobs = 0;
		inst.density_size_at_anchor = 0;
		inst.density_quota_filled = 0;
	} else {
		inst.solo_toughness_mult = 1.0f;
		inst.solo_corridor_none_mult = 1.0f;
		inst.solo_caster_keep_mult = 1.0f;
		inst.solo_kit_label = "";
		const int clamped_party = std::clamp(party_size, 1, PROCAREA_PARTY_SIZE_CAP);
		inst.party_size_at_scale = clamped_party;
		inst.party_power_mult = diff.party_power_mult;
		inst.party_size_at_density = clamped_party;
		inst.density_anchor_mobs = 0;
		inst.density_size_at_anchor = 0;
		inst.density_quota_filled = 0;
	}
	inst.cached_diff = diff;
	inst.cached_layout = layout;
	inst.cached_max_depth = procarea_room_depth(layout, static_cast<int>(layout.size()) - 1);
	inst.crystal_resolved = false;
	inst.crystal_tier = ProcCrystalTier::Pending;
	inst.room_vnums.reserve(layout.size());

	const ProcThemeSet& theme = theme_set(inst.theme_id);

	int entrance_node_index = -1;
	for(size_t i = 0; i < layout.size(); ++i) {
		if(layout[i].type == ProcArchetype::Entrance) {
			entrance_node_index = static_cast<int>(i);
			break;
		}
	}

	for(size_t i = 0; i < layout.size(); ++i) {
		const long vnum = procarea_local_vnum(instance_id, static_cast<int>(i));
		const ProcRoomTemplate& tmpl = layout[i].type == ProcArchetype::Entrance ?
										  kProcCrystalChamberRoom :
										  pick_template(theme, layout[i].type);
		if(procarea_create_room(vnum, tmpl) == nullptr) {
			mudlog(LOG_SYSERR, "procarea: create_room failed vnum=%ld (WORLD_SIZE=%d)",
				   vnum, WORLD_SIZE);
			destroy_rooms(inst.room_vnums);
			return -1;
		}
		inst.room_vnums.push_back(vnum);

		if(layout[i].type == ProcArchetype::Entrance) {
			inst.entrance_vnum = vnum;
			if(room_data* entrance_room = real_roomp(vnum); entrance_room != nullptr) {
				entrance_room->funct = procarea_entrance;
				entrance_room->specname = "procarea_entrance";
			}
		}
		if(layout[i].type == ProcArchetype::Boss) {
			inst.boss_vnum = vnum;
			if(room_data* boss_room = real_roomp(vnum); boss_room != nullptr) {
				boss_room->funct = procarea_boss_exit;
				boss_room->specname = "procarea_boss_exit";
			}
		}
		if(layout[i].type == ProcArchetype::Treasure) {
			inst.treasure_vnums.push_back(vnum);
			if(room_data* treasure_room = real_roomp(vnum); treasure_room != nullptr) {
				treasure_room->funct = procarea_treasure;
				treasure_room->specname = "procarea_treasure";
			}
		}
	}

	for(const ProcLayoutEdge& edge : edges) {
		if(entrance_node_index >= 0 && edge.from == entrance_node_index) {
			inst.entrance_exit_dir = edge.dir;
			inst.entrance_neighbor_vnum =
				procarea_local_vnum(instance_id, edge.to);
			continue;
		}
		const long from_vnum =
			procarea_local_vnum(instance_id, edge.from);
		const long to_vnum =
			procarea_local_vnum(instance_id, edge.to);
		procarea_link_rooms(from_vnum, edge.dir, to_vnum);
	}

	spawn_entrance_crystals(inst);

	g_instances.push_back(inst);
	entrance_vnum = inst.entrance_vnum;
	if(solo_mode) {
		const char* const kit_label =
			(inst.solo_kit_label != nullptr && *inst.solo_kit_label != '\0')
				? inst.solo_kit_label
				: "?";
		mudlog(LOG_CHECK,
			   "procarea: created instance %d theme '%s' power %.0f (factor %.2f, solo) kit %s tough %.2f with %zu rooms (entrance %ld, boss %ld, crystal pending)",
			   instance_id, theme.label, group_eq_index, diff.factor, kit_label,
			   inst.solo_toughness_mult, layout.size(), inst.entrance_vnum,
			   inst.boss_vnum);
	} else {
		mudlog(LOG_CHECK,
			   "procarea: created instance %d theme '%s' power %.0f (factor %.2f, party x%.2f dens %.2f) with %zu rooms (entrance %ld, boss %ld, crystal pending)",
			   instance_id, theme.label, group_eq_index, diff.factor, diff.party_power_mult,
			   procarea_party_density_mult(inst.party_size_at_density), layout.size(),
			   inst.entrance_vnum, inst.boss_vnum);
	}
	return instance_id;
}

void sync_party_power_scale(ProcAreaInstance& inst) {
	if(inst.solo_mode) {
		return;
	}

	const int pc_count = procarea_count_pcs_in_instance(inst);
	const int new_size = std::clamp(pc_count, 1, PROCAREA_PARTY_SIZE_CAP);
	if(new_size <= inst.party_size_at_scale && new_size <= inst.party_size_at_density) {
		return;
	}

	bool reinforced = false;
	bool toughened = false;

	if(new_size > inst.party_size_at_density) {
		if(inst.crystal_resolved) {
			reinforced = procarea_try_density_reinforce(inst, new_size) > 0;
		} else {
			procarea_bump_pending_density_spawns(inst, new_size);
		}
		inst.party_size_at_density = new_size;
	}

	if(new_size > inst.party_size_at_scale) {
		const float old_mult = inst.party_power_mult;
		const float new_mult = procarea_party_power_mult(new_size);
		if(new_mult > old_mult) {
			const float delta = new_mult / old_mult;
			inst.party_power_mult = new_mult;
			inst.cached_diff.party_power_mult = new_mult;
			if(inst.crystal_resolved) {
				procarea_rescale_instance_mobs(inst, delta);
			}
			toughened = true;
			mudlog(LOG_CHECK,
				   "procarea: instance %d party scale %d PG (mult %.2f -> %.2f, delta %.3f)",
				   inst.id, new_size, old_mult, new_mult, delta);
		}
		inst.party_size_at_scale = new_size;
	}

	if(reinforced && toughened) {
		procarea_echo_to_instance_pcs(
			inst,
			"\n\r$c0010La bruma effimera trema:\n\r"
			"nuove presenze piegano l'aldila': altri custodi emergono dalla nebbia,\n\r"
			"e quelli gia' desti si risvegliano piu' feroci.$c0007\n\r");
	} else if(reinforced) {
		procarea_echo_to_instance_pcs(
			inst,
			"\n\r$c0010La bruma effimera trema:\n\r"
			"nuove presenze piegano l'aldila', e altri custodi emergono dalla nebbia.$c0007\n\r");
	} else if(toughened) {
		procarea_echo_to_instance_pcs(
			inst,
			"\n\r$c0010La bruma effimera trema:\n\r"
			"nuove presenze piegano l'aldila', e i suoi custodi si risvegliano piu' feroci.$c0007\n\r");
	}
}
struct ProcRewardShieldTpl {
	long vnum;
	const char* name;
	const char* short_descr;
	const char* description;
	int ac;
	unsigned int extra_flags;
	unsigned int extra_flags2;
	int cost;
	int apply_ac;
};

static constexpr ProcRewardShieldTpl kProcRewardShields[PROCAREA_REWARD_SHIELD_COUNT] = {
	{
		procarea_reward_shield_vnum_for_band(0),
		"disco velo bruma opalescente",
		"un disco opalescente del velo brumoso",
		"Un disco giace abbandonato qui, la nebbia lo tiene composto sul pavimento.",
		4, ITEM_RESISTANT, 0, 500, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(1),
		"scudo bruma crepuscolo",
		"uno scudo del crepuscolo brumoso",
		"Uno scudo e' stato lasciato cadere, lamiera sottile ma densa di vapori gelidi.",
		5, ITEM_RESISTANT, 0, 950, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(2),
		"scudo runa sigillo pulsante",
		"uno scudo dal sigillo pulsante",
		"Uno scudo riposa sul pavimento, rune argentate pulsano sulla lamiera.",
		5, ITEM_RESISTANT, 0, 1200, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(3),
		"scudo runa eco spenta",
		"uno scudo dell'eco spenta",
		"Uno scudo e' stato dimenticato in un angolo, il metallo trattiene un'eco di incantesimi interrotti.",
		6, ITEM_RESISTANT, 0, 1700, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(4),
		"buckler nebbia piazza specchiata",
		"un buckler dalla Piazza specchiata",
		"Un buckler giace smarrito sulla pietra, la superficie riflette nebbia lontana da Myst.",
		7, ITEM_RESISTANT, 0, 2200, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(5),
		"scudo nebbia soglia intermedia",
		"uno scudo della soglia intermedia",
		"Uno scudo e' caduto qui, semidimenticato, forgiato dove il velo e' piu' denso.",
		8, ITEM_RESISTANT, 0, 2850, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(6),
		"pavese varco croce darkstar",
		"un pavese dalla croce DarkStar",
		"Un pavese giace abbandonato qui, sul bordo brilla la croce obliqua.",
		9, ITEM_RESISTANT, 0, 3500, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(7),
		"scudo custode lamiera vigilata",
		"uno scudo di lamiera vigilata",
		"Uno scudo e' stato lasciato cadere, segni di guardie effimere che non hanno ceduto.",
		9, ITEM_RESISTANT, 0, 4250, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(8),
		"scudo custode lamiera finale",
		"uno scudo di lamiera finale",
		"Uno scudo riposa sul pavimento, frammenti di sala finale fusi nella lamiera.",
		10, ITEM_RESISTANT, 0, 5000, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(9),
		"scudo eclisse disco assorbente",
		"uno scudo disco assorbente",
		"Uno scudo e' stato dimenticato in un angolo, la lamiera assorbe la luce come il varco.",
		10, ITEM_RESISTANT, 0, 7500, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(10),
		"scudo bruma orlo temperato",
		"uno scudo dall'orlo temperato",
		"Uno scudo giace sulla pietra, il bordo temperato riflette bagliori del varco.",
		11, ITEM_RESISTANT, 0, 2850, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(11),
		"pavese soglia lastra runica",
		"un pavese a lastra runica",
		"Un pavese e' stato lasciato qui, incisioni profonde percorrono l'intera lastra.",
		11, ITEM_RESISTANT, 0, 3150, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(12),
		"scudo varco bastione oscuro",
		"uno scudo del bastione oscuro",
		"Uno scudo riposa sul pavimento, forgiato con ferro estratto oltre la soglia.",
		12, ITEM_RESISTANT, 0, 3500, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(13),
		"scudo custode egida vigile",
		"un'egida del custode vigile",
		"Un'egida giace abbandonata qui, il metallo vibra al passaggio della nebbia.",
		12, ITEM_RESISTANT, 0, 3850, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(14),
		"pavese custode scaglia astrale",
		"un pavese di scaglia astrale",
		"Un pavese e' stato dimenticato in un angolo, scaglie opache ne rinforzano la faccia.",
		12, ITEM_RESISTANT, 0, 4250, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(15),
		"scudo abisso lamina spezzata",
		"uno scudo dalla lamina spezzata",
		"Uno scudo giace sulla pietra, le crepe luminose lo rendono piu' solido dell'acciaio.",
		13, ITEM_RESISTANT, 0, 4600, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(16),
		"egida eclisse corona d'ombra",
		"un'egida della corona d'ombra",
		"Un'egida e' stata lasciata cadere, un alone d'ombra ne smorza ogni riflesso.",
		13, ITEM_RESISTANT, 0, 5000, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(17),
		"pavese eclisse sigillo eterno",
		"un pavese dal sigillo eterno",
		"Un pavese riposa sul pavimento, un sigillo inciso al centro respinge l'aria circostante.",
		14, ITEM_RESISTANT, 0, 6200, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(18),
		"egida varco cuore d'eclissi",
		"un'egida cuore d'eclissi",
		"Un'egida giace qui, pesante e silenziosa, capace di inghiottire ogni scintilla.",
		14, ITEM_RESISTANT, 0, 7500, 0,
	},
	{
		procarea_reward_shield_vnum_for_band(19),
		"scudo assoluto baluardo dimensione",
		"un baluardo della dimensione effimera",
		"Un baluardo riposa dimenticato sulla pietra, la sua superficie piega la luce del varco.",
		14, ITEM_RESISTANT, 0, 9000, 0,
	},
};

static_assert(PROCAREA_REWARD_SHIELD_COUNT == PROCAREA_TEMPLATE_BANDS,
			  "procarea reward shields must match template bands");

static bool procarea_write_reward_shield_file(const ProcRewardShieldTpl& tpl) {
	char path[96];
	std::snprintf(path, sizeof(path), "%s/%ld", OBJ_DIR, tpl.vnum);
	FILE* f = std::fopen(path, "wt");
	if(f == nullptr) {
		mudlog(LOG_SYSERR, "procarea: cannot write reward shield %s (%s)", path,
			   std::strerror(errno));
		return false;
	}

	std::fprintf(f, "#%ld\n", tpl.vnum);
	fwrite_string(f, const_cast<char*>(tpl.name));
	fwrite_string(f, const_cast<char*>(tpl.short_descr));
	fwrite_string(f, const_cast<char*>(tpl.description));
	fwrite_string(f, nullptr);
	std::fprintf(f, "%d %u 1|512|131072\n", ITEM_ARMOR, tpl.extra_flags);
	std::fprintf(f, "%d %d 0 0\n", tpl.ac, tpl.ac);
	std::fprintf(f, "5 %d 0\n", tpl.cost);
	if(tpl.apply_ac != 0) {
		std::fprintf(f, "A\n%d %d\n", APPLY_AC, tpl.apply_ac);
	}
	if(tpl.extra_flags2 != 0) {
		std::fprintf(f, "F\n%u\n", tpl.extra_flags2);
	}
	std::fclose(f);
	return true;
}

void boot_reward_shields_impl() {
	for(const ProcRewardShieldTpl& tpl : kProcRewardShields) {
		if(procarea_write_reward_shield_file(tpl)) {
			mudlog(LOG_CHECK, "procarea: wrote reward shield %ld (%s)", tpl.vnum, tpl.short_descr);
		}
	}
}

// AC premio: F1 = lo, F14 = AC che aveva F17, F20 = hi.
[[nodiscard]] static int procarea_reward_gear_lerp(int lo, int hi, int band) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(PROCAREA_TEMPLATE_BANDS <= 1) {
		return lo;
	}
	const int mid = lo + (hi - lo) * 16 / 19;
	if(b <= 13) {
		return lo + (mid - lo) * b / 13;
	}
	return mid + (hi - mid) * (b - 13) / 6;
}

[[nodiscard]] static const ProcRewardGearSlotDef*
procarea_reward_gear_slot_def(ProcRewardGearSlot slot) {
	for(const ProcRewardGearSlotDef& def : kProcRewardGearSlots) {
		if(def.slot == slot) {
			return &def;
		}
	}
	return nullptr;
}

[[nodiscard]] static int procarea_reward_gear_variant_index(const ProcRewardGearSlotDef& def, int band,
															int sub_variant) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(def.type_flag == ITEM_WEAPON && def.variant_count == PROCAREA_TEMPLATE_BANDS * 3) {
		const int dtype = std::clamp(sub_variant, 0, 2);
		return b * 3 + dtype;
	}
	if(def.variant_count > PROCAREA_TEMPLATE_BANDS) {
		const int side = sub_variant != 0 ? 1 : 0;
		return b * 2 + side;
	}
	return b;
}

[[nodiscard]] static int procarea_reward_gear_band_from_variant(const ProcRewardGearSlotDef& def,
																int variant) {
	if(def.type_flag == ITEM_WEAPON && def.variant_count == PROCAREA_TEMPLATE_BANDS * 3) {
		return variant / 3;
	}
	if(def.variant_count > PROCAREA_TEMPLATE_BANDS) {
		return variant / 2;
	}
	return variant;
}

[[nodiscard]] static int procarea_reward_gear_weapon_damage_type(const ProcRewardGearSlotDef& def,
																 int variant) {
	if(def.type_flag == ITEM_WEAPON && def.variant_count == PROCAREA_TEMPLATE_BANDS * 3) {
		return variant % 3;
	}
	return 0;
}

struct ProcRewardWeaponDice {
	int num;
	int sides;
};

// Media danno ~9 (B0) -> ~18 (B13, F14) -> ~27 (B19, F20).
// Da F15 sale un dado e ripartono le facce, come 3d9 -> 4d7.
static constexpr ProcRewardWeaponDice kProcRewardWeaponDiceByBand[PROCAREA_TEMPLATE_BANDS] = {
	{ 2, 8 }, // B0:  9.0
	{ 2, 8 }, // B1:  9.0
	{ 2, 9 }, // B2:  10.0
	{ 2, 9 }, // B3:  10.0
	{ 3, 6 }, // B4:  10.5
	{ 3, 6 }, // B5:  10.5
	{ 3, 7 }, // B6:  12.0
	{ 3, 8 }, // B7:  13.5
	{ 3, 9 }, // B8:  15.0
	{ 4, 7 }, // B9:  16.0
	{ 4, 7 }, // B10: 16.0
	{ 4, 7 }, // B11: 16.0
	{ 4, 8 }, // B12: 18.0
	{ 4, 8 }, // B13: 18.0
	{ 5, 7 }, // B14: 20.0
	{ 5, 7 }, // B15: 20.0
	{ 5, 8 }, // B16: 22.5
	{ 5, 8 }, // B17: 22.5
	{ 5, 9 }, // B18: 25.0
	{ 6, 8 }, // B19: 27.0
};

static constexpr int kProcRewardWeaponDamageValue[] = {
	3,  /* slash */
	11, /* pierce */
	6,  /* blunt / crush */
};

[[nodiscard]] static int procarea_weapon_hit_dam_bonus(int band) {
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(b >= 11) {
		return 5;
	}
	if(b >= 5) {
		return 4;
	}
	return 3;
}

[[nodiscard]] static long procarea_reward_gear_vnum_for_variant(const ProcRewardGearSlotDef& def,
																int legacy_slot_offset,
																int variant) {
	const int per_band = std::max(1, def.variant_count / PROCAREA_TEMPLATE_BANDS);
	const int band = variant / per_band;
	const int sub = variant % per_band;
	if(band < PROCAREA_REWARD_LEGACY_BANDS) {
		return PROCAREA_REWARD_GEAR_VNUM_BASE + legacy_slot_offset + band * per_band + sub;
	}
	const int ext_band = band - PROCAREA_REWARD_LEGACY_BANDS;
	return PROCAREA_REWARD_GEAR_HIGH_VNUM_BASE + legacy_slot_offset + ext_band * per_band + sub;
}

long reward_gear_vnum(ProcRewardGearSlot slot, int band, int sub_variant) {
	const ProcRewardGearSlotDef* def = procarea_reward_gear_slot_def(slot);
	if(def == nullptr) {
		return -1;
	}
	const int variant = procarea_reward_gear_variant_index(*def, band, sub_variant);
	if(variant < 0 || variant >= def->variant_count) {
		return -1;
	}

	int legacy_offset = 0;
	for(const ProcRewardGearSlotDef& entry : kProcRewardGearSlots) {
		if(entry.slot == slot) {
			return procarea_reward_gear_vnum_for_variant(entry, legacy_offset, variant);
		}
		const int per_band = std::max(1, entry.variant_count / PROCAREA_TEMPLATE_BANDS);
		legacy_offset += per_band * PROCAREA_REWARD_LEGACY_BANDS;
	}
	return -1;
}

static void procarea_build_reward_gear_text(const ProcRewardGearSlotDef& def, int /*band*/, int variant,
											char* name, std::size_t name_len, char* short_descr,
											std::size_t short_len, char* description,
											std::size_t desc_len) {
	const ProcRewardNameEntry* entry = procarea_reward_name_for(def, variant);
	if(entry == nullptr) {
		std::snprintf(name, name_len, "reliquia dimensione effimera");
		std::snprintf(short_descr, short_len, "una reliquia della dimensione effimera");
		std::snprintf(description, desc_len,
					  "Rune instabili lo tengono fuori dal tempo di Myst.");
		return;
	}
	std::snprintf(name, name_len, "%s", entry->keywords);
	std::snprintf(short_descr, short_len, "%s", entry->short_descr);
	std::snprintf(description, desc_len, "%s", entry->description);
}

static bool procarea_write_reward_gear_file(long vnum, const ProcRewardGearSlotDef& def, int band,
											int variant) {
	char path[96];
	std::snprintf(path, sizeof(path), "%s/%ld", OBJ_DIR, vnum);
	FILE* f = std::fopen(path, "wt");
	if(f == nullptr) {
		mudlog(LOG_SYSERR, "procarea: cannot write reward gear %s (%s)", path,
			   std::strerror(errno));
		return false;
	}

	char name[160];
	char short_descr[160];
	char description[256];
	procarea_build_reward_gear_text(def, band, variant, name, sizeof(name), short_descr,
									sizeof(short_descr), description, sizeof(description));

	const int cost = kProcRewardGearCosts[std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1)];
	int value0 = 0;
	int value1 = 0;
	int value2 = 0;
	int value3 = 0;
	int weight = 1;

	if(def.type_flag == ITEM_ARMOR) {
		const int ac = procarea_reward_gear_lerp(def.ac_min, def.ac_max, band);
		value0 = ac;
		value1 = ac;
		weight = 3 + band;
	} else if(def.type_flag == ITEM_WEAPON) {
		const ProcRewardWeaponDice& dice = kProcRewardWeaponDiceByBand[std::clamp(band, 0,
																				   PROCAREA_TEMPLATE_BANDS -
																					   1)];
		const int dtype =
			std::clamp(procarea_reward_gear_weapon_damage_type(def, variant), 0, 2);
		value0 = 0;
		value1 = dice.num;
		value2 = dice.sides;
		value3 = kProcRewardWeaponDamageValue[dtype];
		weight = 2 + band;
	} else if(def.type_flag == ITEM_LIGHT) {
		value2 = def.light_hours;
		weight = 1;
	}

	std::fprintf(f, "#%ld\n", vnum);
	fwrite_string(f, name);
	fwrite_string(f, short_descr);
	fwrite_string(f, description);
	fwrite_string(f, nullptr);
	std::fprintf(f, "%d %lu %s\n", def.type_flag, ITEM_RESISTANT, def.wear_flags);
	std::fprintf(f, "%d %d %d %d\n", value0, value1, value2, value3);
	std::fprintf(f, "%d %d 0\n", weight, cost);
	if(def.type_flag == ITEM_WEAPON) {
		const int hit_dam = procarea_weapon_hit_dam_bonus(band);
		std::fprintf(f, "A\n%d %d\n", APPLY_HITROLL, hit_dam);
		std::fprintf(f, "A\n%d %d\n", APPLY_DAMROLL, hit_dam);
	}
	std::fclose(f);
	return true;
}

void boot_reward_gear_impl() {
	int legacy_offset = 0;
	for(const ProcRewardGearSlotDef& def : kProcRewardGearSlots) {
		for(int variant = 0; variant < def.variant_count; ++variant) {
			const long vnum = procarea_reward_gear_vnum_for_variant(def, legacy_offset, variant);
			const int band = procarea_reward_gear_band_from_variant(def, variant);
			if(procarea_write_reward_gear_file(vnum, def, band, variant)) {
				mudlog(LOG_CHECK, "procarea: wrote reward gear %ld (%s band %d)", vnum,
					   def.keyword, band);
			}
		}
		const int per_band = std::max(1, def.variant_count / PROCAREA_TEMPLATE_BANDS);
		legacy_offset += per_band * PROCAREA_REWARD_LEGACY_BANDS;
	}
}

static bool procarea_try_add_weapon_affect(struct obj_data* obj, int location,
										   int modifier) {
	if(obj == nullptr || modifier == 0) {
		return false;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == location) {
			return false;
		}
	}
	const int slot = procarea_find_free_affect_slot(obj);
	if(slot < 0) {
		return false;
	}
	obj->affected[slot].location = location;
	obj->affected[slot].modifier = modifier;
	return true;
}

[[nodiscard]] static int procarea_roll_nonhuman_race() {
	for(int attempt = 0; attempt < 32; ++attempt) {
		const int race = number(2, MAX_RACE - 1);
		if(race != RACE_HUMAN) {
			return race;
		}
	}
	return RACE_ELVEN;
}

[[nodiscard]] static int procarea_roll_align_slayer_flag() {
	switch(number(0, 2)) {
	case 0:
		return SLAYER_GOOD;
	case 1:
		return SLAYER_NEUTRAL;
	default:
		return SLAYER_EVIL;
	}
}

/** Un solo roll su 100000: al massimo una proc speciale per arma (band effettiva >= 7). */
static void procarea_roll_reward_weapon_proc(struct obj_data* obj) {
	const int roll = number(0, 99999);
	if(roll < 10) {
		procarea_try_add_weapon_affect(obj, APPLY_WEAPON_SPELL, SPELL_CAUSE_CRITICAL);
		return;
	}
	if(roll < 310) {
		procarea_try_add_weapon_affect(obj, APPLY_WEAPON_SPELL, SPELL_CAUSE_SERIOUS);
		return;
	}
	if(roll < 1310) {
		procarea_try_add_weapon_affect(obj, APPLY_WEAPON_SPELL, SPELL_CAUSE_LIGHT);
		return;
	}
	if(roll < 1360) {
		procarea_try_add_weapon_affect(obj, APPLY_ALIGN_SLAYER, procarea_roll_align_slayer_flag());
		return;
	}
	if(roll < 2360) {
		procarea_try_add_weapon_affect(obj, APPLY_RACE_SLAYER, procarea_roll_nonhuman_race());
	}
}

void roll_reward_weapon_impl(struct obj_data* obj, int template_band,
							 bool instance_has_ranger) {
	if(obj == nullptr || GET_ITEM_TYPE(obj) != ITEM_WEAPON) {
		return;
	}

	if(instance_has_ranger && number(0, 99) < 30) {
		SET_BIT(obj->obj_flags.wear_flags, ITEM_HOLD);
	}

	const int band = std::clamp(template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	if(band < 9) {
		return;
	}

	procarea_roll_reward_weapon_proc(obj);
}

bool instance_has_ranger(const ProcAreaInstance& inst) {
	return procarea_instance_has_ranger(inst);
}

void roll_reward_weapon_impl(struct obj_data* obj, const ProcAreaInstance& inst) {
	roll_reward_weapon_impl(obj, procarea_reward_band(inst), procarea_instance_has_ranger(inst));
}

/* Armi della Gilda. Il danno medio dipende solo dal livello: 18 ai principi e a
 * scendere a ogni banda di livello (0-19). La tabella tiene il doppio della media,
 * cioe' dadi * (facce + 1): fra le composizioni da 2 a 6 dadi (almeno 3 facce) con
 * quella media se ne tira una, es. 18 = 2d17, 3d11, 4d8 o 6d5.
 * Hitroll/damroll: massimo +2 sotto il livello 50, +3 al 50, +4 ai principi (+5 col
 * patto con la preda). Il template (condiviso con le Dimensioni Effimere) non
 * cambia: si abbassa solo l'istanza. */
static constexpr int kQuestWeaponMinDice = 2;
static constexpr int kQuestWeaponMaxDice = 6;
static constexpr int kQuestWeaponDoubleAvg[PROCAREA_TEMPLATE_BANDS] = {
    10, 12, 14, 15, 16, 18, 20, 21, 22, 24,
    25, 26, 27, 28, 30, 32, 33, 34, 35, 36,
};

/** true se num dadi possono dare esattamente quella media (con almeno 3 facce). */
[[nodiscard]] static constexpr bool quest_weapon_dice_fit(int double_avg, int num) {
    return double_avg % num == 0 && double_avg / num >= 4;
}

[[nodiscard]] static constexpr int quest_weapon_dice_options(int double_avg) {
    int count = 0;
    for(int num = kQuestWeaponMinDice; num <= kQuestWeaponMaxDice; ++num) {
        count += quest_weapon_dice_fit(double_avg, num) ? 1 : 0;
    }
    return count;
}

[[nodiscard]] static constexpr bool quest_weapon_table_ok() {
    for(int b = 0; b < PROCAREA_TEMPLATE_BANDS; ++b) {
        if(quest_weapon_dice_options(kQuestWeaponDoubleAvg[b]) == 0 ||
           (b > 0 && kQuestWeaponDoubleAvg[b] <= kQuestWeaponDoubleAvg[b - 1])) {
            return false;
        }
    }
    return kQuestWeaponDoubleAvg[PROCAREA_TEMPLATE_BANDS - 1] == 36;
}
static_assert(quest_weapon_table_ok(), "armi della Gilda: media crescente per banda, 18 ai principi");

static void tune_quest_weapon(struct obj_data* item, int level, bool from_parley) {
    const int level_band = std::clamp(((level - 1) * (PROCAREA_TEMPLATE_BANDS - 1)) / 50, 0,
                                      PROCAREA_TEMPLATE_BANDS - 1);
    const int double_avg = kQuestWeaponDoubleAvg[level_band];
    int pick = number(0, quest_weapon_dice_options(double_avg) - 1);
    for(int num = kQuestWeaponMinDice; num <= kQuestWeaponMaxDice; ++num) {
        if(quest_weapon_dice_fit(double_avg, num) && pick-- == 0) {
            item->obj_flags.value[1] = num;
            item->obj_flags.value[2] = double_avg / num - 1;
            break;
        }
    }
    int max_bonus = 2;
    if(level >= PROCAREA_PC_MAX_LEVEL) {
        max_bonus = from_parley ? 5 : 4;
    } else if(level >= 50) {
        max_bonus = 3;
    }
    for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
        obj_affected_type& aff = item->affected[i];
        if(aff.location == APPLY_HITROLL || aff.location == APPLY_DAMROLL) {
            aff.modifier = std::min(static_cast<int>(aff.modifier), max_bonus);
        }
    }
}

/* Nome "della Gilda dei Mercenari" per lo slot: il premio quest non usa il naming
 * a tema delle dimensioni (keywords, short description, long a terra). Per le armi
 * il nome (spada, pugnale, mazza...) e' quello scelto insieme al tipo di danno. */
static void mint_quest_reward_restring(struct obj_data* item, ProcRewardGearSlot slot,
                                       bool is_shield, const char* owner_name,
                                       const ProcComposeNoun* weapon_noun) {
    if(item == nullptr) {
        return;
    }
    struct GildaNaming { const char* kw; const char* sht; const char* lng; };
    static const GildaNaming kShield = {
        "scudo gilda mercenari",
        "uno scudo della Gilda dei Mercenari",
        "Uno scudo della Gilda dei Mercenari giace qui."
    };
    static const GildaNaming kBySlot[static_cast<int>(ProcRewardGearSlot::Count)] = {
        { "lanterna gilda mercenari",  "una lanterna della Gilda dei Mercenari",    "Una lanterna della Gilda dei Mercenari giace qui." },
        { "anello gilda mercenari",    "un anello della Gilda dei Mercenari",       "Un anello della Gilda dei Mercenari giace qui." },
        { "amuleto gilda mercenari",   "un amuleto della Gilda dei Mercenari",      "Un amuleto della Gilda dei Mercenari giace qui." },
        { "corazza gilda mercenari",   "una corazza della Gilda dei Mercenari",     "Una corazza della Gilda dei Mercenari giace qui." },
        { "elmo gilda mercenari",      "un elmo della Gilda dei Mercenari",         "Un elmo della Gilda dei Mercenari giace qui." },
        { "gambali gilda mercenari",   "dei gambali della Gilda dei Mercenari",     "Dei gambali della Gilda dei Mercenari giacciono qui." },
        { "stivali gilda mercenari",   "degli stivali della Gilda dei Mercenari",   "Degli stivali della Gilda dei Mercenari giacciono qui." },
        { "guanti gilda mercenari",    "dei guanti della Gilda dei Mercenari",      "Dei guanti della Gilda dei Mercenari giacciono qui." },
        { "spallacci gilda mercenari", "degli spallacci della Gilda dei Mercenari", "Degli spallacci della Gilda dei Mercenari giacciono qui." },
        { "mantello gilda mercenari",  "un mantello della Gilda dei Mercenari",     "Un mantello della Gilda dei Mercenari giace qui." },
        { "cintura gilda mercenari",   "una cintura della Gilda dei Mercenari",     "Una cintura della Gilda dei Mercenari giace qui." },
        { "bracciale gilda mercenari", "un bracciale della Gilda dei Mercenari",    "Un bracciale della Gilda dei Mercenari giace qui." },
        { "arma gilda mercenari",      "un'arma della Gilda dei Mercenari",         "Un'arma della Gilda dei Mercenari giace qui." },
        { "focus gilda mercenari",     "un focus della Gilda dei Mercenari",        "Un focus della Gilda dei Mercenari giace qui." },
        { "orecchino gilda mercenari", "un orecchino della Gilda dei Mercenari",    "Un orecchino della Gilda dei Mercenari giace qui." },
        { "visore gilda mercenari",    "un visore della Gilda dei Mercenari",       "Un visore della Gilda dei Mercenari giace qui." },
    };
    const GildaNaming* nm = &kShield;
    if(!is_shield) {
        const int idx = static_cast<int>(slot);
        if(idx < 0 || idx >= static_cast<int>(ProcRewardGearSlot::Count)) {
            return;
        }
        nm = &kBySlot[idx];
    }
    std::string base_kw = nm->kw;
    std::string base_sht = nm->sht;
    std::string base_lng = nm->lng;
    if(weapon_noun != nullptr) {
        base_kw = std::string(weapon_noun->kw) + " arma gilda mercenari";
        base_sht = compose_with_article(ProcComposeArt::Indefinite, weapon_noun->gn, weapon_noun->text) +
                   " della Gilda dei Mercenari";
        base_lng = base_sht + (compose_is_plural(weapon_noun->gn) ? " giacciono qui." : " giace qui.");
        base_lng[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(base_lng[0])));
    }
    const auto assign = [](char*& field, const char* text) {
        if(char* copy = strdup(text)) {
            free(field);
            field = copy;
        }
    };
    if(owner_name == nullptr || owner_name[0] == '\0') {
        assign(item->name, base_kw.c_str());
        assign(item->short_description, base_sht.c_str());
        assign(item->description, base_lng.c_str());
        return;
    }
    /* variante parley: stesso sostantivo/articolo, 'della Gilda dei Mercenari'
     * sostituito con 'di <nome mob>' (es. 'uno scudo di Grok'). */
    std::string owner(owner_name);
    std::string owner_lc = owner;
    for(char& c : owner_lc) { if(c >= 'A' && c <= 'Z') { c = static_cast<char>(c + 32); } }
    auto subst = [](std::string in, const std::string& from, const std::string& to) {
        const std::size_t p = in.find(from);
        if(p != std::string::npos) { in.replace(p, from.size(), to); }
        return in;
    };
    const std::string kw  = subst(base_kw,  "gilda mercenari", owner_lc);
    const std::string sht = subst(base_sht, "della Gilda dei Mercenari", "di " + owner);
    const std::string lng = subst(base_lng, "della Gilda dei Mercenari", "di " + owner);
    assign(item->name, kw.c_str());
    assign(item->short_description, sht.c_str());
    assign(item->description, lng.c_str());
}

/* Premio equip "come una dimensione effimera in solitaria" per le quest fisse.
 * qtype 0 (caccia): banda dal potere del PG, cristallo arancione (come il mob,
 * scalato sul potere). qtype 1/2 (salvataggio/ricerca): il potere non conta, la
 * banda la da' il livello, colore verde->fucsia. Riusa il tiro statistiche reale
 * del drop; il naming e' della Gilda, per le armi secondo il tipo di danno.
 * reward_name != nullptr = patto con la preda. nullptr se fallisce. */
struct obj_data* mint_quest_reward(struct char_data* ch, int qtype, int band_malus, const char* reward_name) {
    ch = procarea_real_pc(ch);
    if(ch == nullptr) {
        return nullptr;
    }
    const int lvl = GetMaxLevel(ch);

    /* salvataggio (qtype 1): tetto alla fascia ARANCIONE (bande 12-15, max banda 15);
     * ricerca (qtype 2) arriva fino a fucsia (banda 19). */
    const int max_band = (qtype == 1) ? 15 : (PROCAREA_TEMPLATE_BANDS - 1);
    /* Tutti i tipi: banda dal livello, con i tetti per effetto
     * (procarea_quest_reward_cap_band). La potenza non sposta la banda, alza i
     * tetti e solo ai principi (sotto). */
    const int base_band = std::clamp(((lvl - 1) * (PROCAREA_TEMPLATE_BANDS - 1)) / 50, 0, max_band);
    /* caccia: sempre cristallo arancione. Salvataggio e ricerca: dalla banda. */
    const int crystal_idx = (qtype == 0)
        ? static_cast<int>(ProcCrystalTier::Orange)
        : std::clamp(base_band / 4, 0, PROCAREA_CRYSTAL_COUNT - 1);

    int band_shift = 0;
    {
        const ProcCrystalBalance& bal = procarea_crystal_balance(crystal_idx);
        const int r = number(0, 99);
        if(r < bal.band_down_pct) {
            band_shift = -1;
        } else if(r < bal.band_down_pct + bal.band_up_pct) {
            band_shift = 1;
        }
    }
    const int band = std::clamp(base_band + band_shift - band_malus, 0, max_band);

    /* Principi: la potenza alza i tetti, con lo stesso tiro e la stessa fascia di
     * zona della banda. Sotto il livello 51 vale la sola tabella. */
    const int cap_power_band = (lvl >= PROCAREA_PC_MAX_LEVEL)
        ? std::clamp(effective_band_from_power(ProcAreaPowerIndex(ch)) + band_shift - band_malus, 0, max_band)
        : -1;
    const ProcQuestRewardCapScope quest_caps(lvl, cap_power_band);

    bool is_shield = false;
    ProcRewardGearSlot slot = ProcRewardGearSlot::Light;
    procarea_pick_random_treasure_loot(is_shield, slot, ch);

    long vnum;
    int sub_variant = 0;
    if(is_shield) {
        vnum = procarea_reward_shield_vnum_for_band(band);
    } else if(slot == ProcRewardGearSlot::Wield) {
        sub_variant = number(0, 2);
        vnum = reward_gear_vnum(slot, band, sub_variant);
    } else {
        sub_variant = procarea_pick_gear_sub_variant(slot);
        vnum = reward_gear_vnum(slot, band, sub_variant);
    }
    if(vnum < 0) {
        return nullptr;
    }
    const int rnum = real_object(static_cast<int>(vnum));
    if(rnum < 0) {
        return nullptr;
    }
    struct obj_data* item = read_object(rnum, REAL);
    if(item == nullptr) {
        return nullptr;
    }

    /* contesto solo minimale: serve a scudo (group_max_level, modello solo) e ai
     * bonus; per il gear non-scudo i campi non vengono letti. */
    ProcAreaInstance stub{};
    stub.solo_mode = true;
    stub.group_max_level = lvl;
    stub.crystal_tier = static_cast<ProcCrystalTier>(crystal_idx);
    stub.crystal_resolved = true;

    const ProcComposeNoun* weapon_noun = nullptr;
    if(is_shield) {
        procarea_roll_reward_shield(stub, item, ch, band);
    } else if(slot == ProcRewardGearSlot::Wield) {
        SET_BIT(item->obj_flags.extra_flags, ITEM_RESISTANT);
        roll_reward_weapon_impl(item, band, HasClass(ch, CLASS_RANGER));
        tune_quest_weapon(item, lvl, reward_name != nullptr);
        /* sub_variant e' la famiglia (taglio, punta, botta), non il tipo di danno:
         * nome e value[3] escono insieme, come nelle Dimensioni Effimere. */
        const ProcComposeWeaponNoun& weapon = procarea_pick_weapon_noun(sub_variant);
        item->obj_flags.value[3] = weapon.damage_type;
        weapon_noun = &weapon.noun;
    } else {
        procarea_roll_reward_bonuses(stub, item, ch, slot == ProcRewardGearSlot::Body,
                                     GET_ITEM_TYPE(item) == ITEM_ARMOR, false, band);
    }

    /* Flag prince come la Dimensione Effimera: ONLY_PRINCE solo per i Principi
     * (lvl 51), altrimenti NO_PRINCE, cosi' i premi sub-51 restano indossabili
     * (e diventano off-limits una volta Principe, in linea con le effimere). */
    procarea_apply_reward_prince_flags(item, lvl);

    mint_quest_reward_restring(item, slot, is_shield, reward_name, weapon_noun);

    /* Premio legato a chi lo ottiene (sacca e patto): PERSONAL col nome del pg
     * reale, dopo il restring. Le Dimensioni Effimere restano scambiabili. */
    pers_obj(ch, ch, item, CMD_PERSONALIZE);
    return item;
}

bool is_hireling_mob(const char_data* mob) {
	return mob != nullptr && IS_NPC(mob) &&
		   mob->commandp == static_cast<int>(ProcMobKind::Hireling);
}

void release_hireling(ProcAreaInstance& inst, bool mark_dead) {
	char_data* mob = inst.hireling;
	inst.hireling = nullptr;
	if(mark_dead) {
		inst.hireling_dead = true;
	} else {
		inst.hireling_dead = false;
	}
	if(mob == nullptr || mob->nMagicNumber != CHAR_VALID_MAGIC) {
		return;
	}
	if(!is_hireling_mob(mob)) {
		return;
	}
	if(mob->specials.fighting) {
		stop_fighting(mob);
	}
	if(mob->master != nullptr || mob->followers != nullptr) {
		die_follower(mob);
	}
	extract_char(mob);
}

int hireling_cost_band(const ProcAreaInstance& inst) {
	return std::clamp(inst.effective_band, 0, PROCAREA_TEMPLATE_BANDS - 1) + 1;
}

int hireling_reward_penalty(const ProcAreaInstance& inst) {
	return std::min(std::max(0, inst.hireling_hires), 3);
}

ProcHirelingCost hireling_next_cost(const ProcAreaInstance& inst, int level) {
	const ProcHirelingConfig& cfg = procarea_hireling_config();
	const int lvl = std::clamp(level, PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	const int band = hireling_cost_band(inst);
	ProcHirelingCost cost;
	if(inst.hireling_hires <= 0) {
		cost.fragments =
			std::max(1, (lvl * band * cfg.frag_num) / std::max(1, cfg.frag_den));
		cost.gold = 0;
		return cost;
	}
	const long long base =
		static_cast<long long>(lvl) * static_cast<long long>(band) *
		static_cast<long long>(cfg.gold_per_level);
	long long gold = base;
	if(inst.hireling_hires == 2) {
		gold = (base * 3LL) / 2LL;
	} else if(inst.hireling_hires >= 3) {
		gold = base * 2LL;
	}
	cost.fragments = 0;
	cost.gold = static_cast<int>(std::clamp(gold, 0LL, static_cast<long long>(INT_MAX)));
	return cost;
}

const char* hireling_role_label(ProcHirelingRole role) {
	switch(role) {
	case ProcHirelingRole::Tank:
		return "tank";
	case ProcHirelingRole::Curator:
		return "curatore";
	case ProcHirelingRole::None:
		break;
	}
	return "nessuna";
}

namespace {

enum class HireAlignBucket { Good, Neutral, Evil };

[[nodiscard]] HireAlignBucket hire_align_bucket(const char_data* ch) {
	if(ch == nullptr) {
		return HireAlignBucket::Neutral;
	}
	if(IS_GOOD(ch)) {
		return HireAlignBucket::Good;
	}
	if(IS_EVIL(ch)) {
		return HireAlignBucket::Evil;
	}
	return HireAlignBucket::Neutral;
}

struct HirelingForm {
	int race;
	const char* keywords;
	const char* short_descr;
	const char* long_descr;
};

[[nodiscard]] unsigned long hire_pick_class_bit(const char_data* pc, unsigned long mask) {
	static constexpr unsigned long kOrder[] = {
		CLASS_MAGIC_USER, CLASS_SORCERER, CLASS_PSI, CLASS_DRUID, CLASS_CLERIC,
		CLASS_WARRIOR,    CLASS_BARBARIAN, CLASS_PALADIN, CLASS_RANGER, CLASS_THIEF,
		CLASS_MONK,
	};
	for(unsigned long bit : kOrder) {
		if((mask & bit) != 0UL && HasClass(const_cast<char_data*>(pc), static_cast<int>(bit))) {
			return bit;
		}
	}
	return 0UL;
}

[[nodiscard]] HirelingForm hire_form_for(unsigned long class_bit, HireAlignBucket align) {
	const int a = static_cast<int>(align);
	/* [class][good/neut/evil] - always !IsHumanoid (no wear). */
	if(class_bit == CLASS_MAGIC_USER || class_bit == CLASS_SORCERER) {
		static constexpr HirelingForm kMu[3] = {
			{ RACE_ELEMENT, "beholder occhio cristallo scorta luce",
			  "un beholder di cristallo",
			  "Un beholder di cristallo fluttua al tuo fianco, pupille di luce.\n" },
			{ RACE_SPECIAL, "beholder occhio bruma scorta",
			  "un beholder della bruma",
			  "Un beholder della bruma veglia silenzioso, occhio centrale aperto.\n" },
			{ RACE_ELEMENT, "beholder occhio ombra scorta nero",
			  "un beholder d'ombra",
			  "Un beholder d'ombra fluttua, l'occhio nero fissa i nemici.\n" },
		};
		return kMu[a];
	}
	if(class_bit == CLASS_PSI) {
		static constexpr HirelingForm kPsi[3] = {
			{ RACE_PLANAR, "eco mentale nucleo scorta argenteo",
			  "un eco mentale argenteo",
			  "Un eco mentale argenteo pulsa a mezz'aria.\n" },
			{ RACE_PLANAR, "nucleo psionico scorta",
			  "un nucleo psionico",
			  "Un nucleo psionico orbita vicino a te.\n" },
			{ RACE_PLANAR, "larva mentale scorta",
			  "una larva mentale",
			  "Una larva mentale fremente ti segue.\n" },
		};
		return kPsi[a];
	}
	if(class_bit == CLASS_DRUID) {
		static constexpr HirelingForm kDr[3] = {
			{ RACE_TREE, "guardiano quercia albero scorta",
			  "un guardiano di quercia",
			  "Un guardiano di quercia animato si muove al tuo fianco.\n" },
			{ RACE_PREDATOR, "orso radure scorta",
			  "un orso delle radure",
			  "Un orso delle radure ti segue, massiccio e paziente.\n" },
			{ RACE_SLIME, "melma bosco scorta",
			  "una melma del bosco",
			  "Una melma del bosco striscia al tuo fianco.\n" },
		};
		return kDr[a];
	}
	if(class_bit == CLASS_CLERIC) {
		static constexpr HirelingForm kCl[3] = {
			{ RACE_ELEMENT, "elementale sacro scorta",
			  "un elementale sacro",
			  "Un elementale sacro di luce ti scorta.\n" },
			{ RACE_ELEMENT, "elementale culto scorta",
			  "un elementale del culto",
			  "Un elementale del culto ti resta vicino.\n" },
			{ RACE_ELEMENT, "elementale profano scorta",
			  "un elementale profano",
			  "Un elementale profano di fumo nero ti scorta.\n" },
		};
		return kCl[a];
	}
	if(class_bit == CLASS_BARBARIAN) {
		static constexpr HirelingForm kBa[3] = {
			{ RACE_PREDATOR, "orso bianco scorta",
			  "un orso bianco",
			  "Un orso bianco enorme ti segue.\n" },
			{ RACE_PREDATOR, "orso bruno scorta",
			  "un orso bruno",
			  "Un orso bruno ti scorta con passo pesante.\n" },
			{ RACE_PREDATOR, "orso nero rabbioso scorta",
			  "un orso nero",
			  "Un orso nero dagli occhi rossi ti segue.\n" },
		};
		return kBa[a];
	}
	if(class_bit == CLASS_WARRIOR) {
		static constexpr HirelingForm kWa[3] = {
			{ RACE_ELEMENT, "costrutto marmo scorta",
			  "un costrutto di marmo",
			  "Un costrutto di marmo avanza come scudo vivente.\n" },
			{ RACE_ELEMENT, "costrutto pietra scorta",
			  "un costrutto di pietra",
			  "Un costrutto di pietra ti resta al fianco.\n" },
			{ RACE_ELEMENT, "costrutto ossidiana scorta",
			  "un costrutto d'ossidiana",
			  "Un costrutto d'ossidiana nera ti scorta.\n" },
		};
		return kWa[a];
	}
	if(class_bit == CLASS_THIEF) {
		static constexpr HirelingForm kTh[3] = {
			{ RACE_SNAKE, "serpente verde scorta",
			  "un serpente verde",
			  "Un serpente verde si avvolge vicino ai tuoi piedi.\n" },
			{ RACE_ARACHNID, "ragno ombre scorta",
			  "un ragno delle ombre",
			  "Un ragno delle ombre ti segue silenzioso.\n" },
			{ RACE_SNAKE, "serpente nero scorta",
			  "un serpente nero",
			  "Un serpente nero lucido ti scorta.\n" },
		};
		return kTh[a];
	}
	if(class_bit == CLASS_RANGER) {
		static constexpr HirelingForm kRa[3] = {
			{ RACE_PREDATOR, "lupo bianco scorta",
			  "un lupo bianco",
			  "Un lupo bianco ti resta al fianco.\n" },
			{ RACE_PREDATOR, "lupo grigio scorta",
			  "un lupo grigio",
			  "Un lupo grigio ti segue fedele.\n" },
			{ RACE_PREDATOR, "lupo nero scorta",
			  "un lupo nero",
			  "Un lupo nero dagli occhi gialli ti scorta.\n" },
		};
		return kRa[a];
	}
	if(class_bit == CLASS_PALADIN) {
		static constexpr HirelingForm kPa[3] = {
			{ RACE_ELEMENT, "elementale luce scorta",
			  "un elementale di luce",
			  "Un elementale di luce ti protegge.\n" },
			{ RACE_ELEMENT, "elementale vincolato scorta",
			  "un elementale vincolato",
			  "Un elementale vincolato dal giuramento ti scorta.\n" },
			{ RACE_ELEMENT, "elementale spezzato scorta",
			  "un elementale spezzato",
			  "Un elementale spezzato di luce fioca ti segue.\n" },
		};
		return kPa[a];
	}
	if(class_bit == CLASS_MONK) {
		static constexpr HirelingForm kMk[3] = {
			{ RACE_ELEMENT, "spirito pietra scorta",
			  "uno spirito di pietra",
			  "Uno spirito di pietra fluttua in guardia.\n" },
			{ RACE_SLIME, "sfera ki scorta",
			  "una sfera di ki",
			  "Una sfera di ki pulsante ti orbita intorno.\n" },
			{ RACE_SLIME, "ombra fluida scorta",
			  "un'ombra fluida",
			  "Un'ombra fluida ti scorta senza rumore.\n" },
		};
		return kMk[a];
	}
	static constexpr HirelingForm kFallback[3] = {
		{ RACE_ELEMENT, "scudiero dimensione scorta",
		  "uno scudiero della Dimensione",
		  "Uno scudiero della Dimensione ti resta vicino.\n" },
		{ RACE_ELEMENT, "scudiero dimensione scorta",
		  "uno scudiero della Dimensione",
		  "Uno scudiero della Dimensione ti resta vicino.\n" },
		{ RACE_ELEMENT, "scudiero dimensione scorta",
		  "uno scudiero della Dimensione",
		  "Uno scudiero della Dimensione ti resta vicino.\n" },
	};
	return kFallback[a];
}

[[nodiscard]] HirelingForm hire_curator_form(HireAlignBucket align) {
	const int a = static_cast<int>(align);
	static constexpr HirelingForm kHealer[3] = {
		{ RACE_ELEMENT, "curatore luce spirito scorta",
		  "un curatore di luce",
		  "Un curatore di luce ti segue, pronto a chiudere le ferite.\n" },
		{ RACE_PLANAR, "curatore bruma spirito scorta",
		  "un curatore della bruma",
		  "Un curatore della bruma ti resta vicino, attento al respiro.\n" },
		{ RACE_ELEMENT, "curatore ombra spirito scorta",
		  "un curatore d'ombra",
		  "Un curatore d'ombra ti segue, le mani gia' tese a medicare.\n" },
	};
	return kHealer[a];
}

void hireling_set_resist(char_data* mob, unsigned bit, short value) {
	SetMobBaseResistance(mob, procarea_resist_index(bit), value);
}

void hireling_apply_resistances(char_data* mob, int band, ProcHirelingRole role) {
	if(mob == nullptr) {
		return;
	}
	const int b = std::clamp(band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const short phys = static_cast<short>(std::clamp(35 + b * 2, 35, 75));
	const short mag = static_cast<short>(std::clamp(25 + b * 2, 25, 65));
	const short hold = role == ProcHirelingRole::Tank
						   ? static_cast<short>(std::clamp(50 + b * 2, 50, 100))
						   : static_cast<short>(std::clamp(20 + b * 2, 20, 70));
	hireling_set_resist(mob, IMM_BLUNT, phys);
	hireling_set_resist(mob, IMM_PIERCE, phys);
	hireling_set_resist(mob, IMM_SLASH, phys);
	hireling_set_resist(mob, IMM_FIRE, role == ProcHirelingRole::Tank ? 100 : mag);
	hireling_set_resist(mob, IMM_COLD, mag);
	hireling_set_resist(mob, IMM_ELEC, mag);
	hireling_set_resist(mob, IMM_ENERGY, mag);
	hireling_set_resist(mob, IMM_ACID, mag);
	hireling_set_resist(mob, IMM_POISON, mag);
	hireling_set_resist(mob, IMM_DRAIN, mag);
	hireling_set_resist(mob, IMM_SLEEP, 50);
	hireling_set_resist(mob, IMM_CHARM, 50);
	hireling_set_resist(mob, IMM_HOLD, hold);
}

[[nodiscard]] bool hireling_try_remove(char_data* healer, char_data* patient) {
	if(healer == nullptr || patient == nullptr) {
		return false;
	}
	const byte level = static_cast<byte>(GetMaxLevel(healer));
	if(affected_by_spell(patient, SPELL_POISON) || IS_AFFECTED(patient, AFF_POISON)) {
		act("$n pronuncia le parole, '$c0015Via il veleno$c0007'.", FALSE, healer, nullptr, nullptr,
			TO_ROOM);
		cast_remove_poison(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
		return true;
	}
	if(affected_by_spell(patient, SPELL_BLINDNESS) || IS_AFFECTED(patient, AFF_BLIND)) {
		act("$n pronuncia le parole, '$c0015Torna a vedere$c0007'.", FALSE, healer, nullptr, nullptr,
			TO_ROOM);
		cast_cure_blind(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
		return true;
	}
	if(affected_by_spell(patient, SPELL_PARALYSIS)) {
		act("$n pronuncia le parole, '$c0015Sciogli i muscoli$c0007'.", FALSE, healer, nullptr,
			nullptr, TO_ROOM);
		cast_remove_paralysis(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
		return true;
	}
	if(affected_by_spell(patient, SPELL_CURSE)) {
		act("$n pronuncia le parole, '$c0015Spezza la maledizione$c0007'.", FALSE, healer, nullptr,
			nullptr, TO_ROOM);
		cast_remove_curse(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
		return true;
	}
	return false;
}

[[nodiscard]] bool hireling_try_heal(char_data* healer, char_data* patient) {
	if(healer == nullptr || patient == nullptr) {
		return false;
	}
	const int max_hit = std::max(1, GET_MAX_HIT(patient));
	const int hit = GET_HIT(patient);
	const int missing = max_hit - hit;
	if(missing <= 0) {
		return false;
	}
	const byte level = static_cast<byte>(GetMaxLevel(healer));
	// Meno di 40 HP mancanti: solo cure piccole. Altrimenti heal o minor heal.
	if(missing < 40) {
		if(missing >= 25 && level >= 12) {
			act("$n pronuncia le parole, '$c0015Le ferite si chiudono$c0007'.", TRUE, healer,
				nullptr, nullptr, TO_ROOM);
			CastClericHeal(level, healer, patient, ClericEnergyPower::Critic);
			return true;
		}
		if(missing >= 12 && level >= 8) {
			act("$n pronuncia le parole, '$c0015Tieni duro$c0007'.", TRUE, healer, nullptr, nullptr,
				TO_ROOM);
			CastClericHeal(level, healer, patient, ClericEnergyPower::Serious);
			return true;
		}
		act("$n pronuncia le parole, '$c0015Va meglio$c0007'.", TRUE, healer, nullptr, nullptr,
			TO_ROOM);
		CastClericHeal(level, healer, patient, ClericEnergyPower::Light);
		return true;
	}
	if(hit * 2 <= max_hit || missing >= 100) {
		act("$n pronuncia le parole, '$c0015Rialzati, ora$c0007'.", TRUE, healer, nullptr, nullptr,
			TO_ROOM);
		cast_heal(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
		return true;
	}
	act("$n pronuncia le parole, '$c0015Torna in piedi$c0007'.", TRUE, healer, nullptr, nullptr,
		TO_ROOM);
	cast_minor_heal(level, healer, "", SPELL_TYPE_SPELL, patient, nullptr);
	return true;
}

[[nodiscard]] bool hireling_try_sanctuary(char_data* healer, char_data* patient) {
	if(healer == nullptr || patient == nullptr || HasActiveSanctuary(patient)) {
		return false;
	}
	act("$n pronuncia le parole, '$c0015Luce, proteggilo$c0007'.", TRUE, healer, nullptr, nullptr,
		TO_ROOM);
	cast_sanctuary(static_cast<byte>(GetMaxLevel(healer)), healer, "", SPELL_TYPE_SPELL, patient,
				   nullptr);
	return true;
}

void hireling_ready_fighter_skills(char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	if(ch->skills == nullptr) {
		SpaceForSkills(ch);
	}
	if(ch->skills == nullptr) {
		return;
	}
	const int level = std::max(1, GetMaxLevel(ch));
	ch->skills[SKILL_RESCUE].learned =
		static_cast<ubyte>(std::clamp(level * 3 + 30, 40, 95));
	ch->skills[SKILL_BASH].learned = static_cast<ubyte>(std::clamp(10 + level * 4, 20, 90));
}

[[nodiscard]] char_data* hireling_master_threat(char_data* ch, char_data* master) {
	if(ch == nullptr || master == nullptr || ch->in_room != master->in_room) {
		return nullptr;
	}
	if(char_data* attacker = FindAnAttacker(master);
	   attacker != nullptr && attacker != ch && attacker->in_room == ch->in_room &&
	   CAN_SEE(ch, attacker)) {
		return attacker;
	}
	char_data* foe = master->specials.fighting;
	if(foe != nullptr && foe != ch && foe->in_room == ch->in_room && CAN_SEE(ch, foe) &&
	   foe->nMagicNumber == CHAR_VALID_MAGIC) {
		return foe;
	}
	return nullptr;
}

void hireling_engage(char_data* ch, char_data* threat) {
	if(ch == nullptr || threat == nullptr || threat == ch) {
		return;
	}
	if(ch->specials.fighting != nullptr && ch->specials.fighting != threat) {
		stop_fighting(ch);
	}
	if(ch->specials.fighting == nullptr) {
		hit(ch, threat, 0);
	}
}

[[nodiscard]] bool hireling_tank_activity(char_data* ch) {
	if(StandUp(ch)) {
		return true;
	}
	hireling_ready_fighter_skills(ch);
	char_data* master = ch->master;
	if(master == nullptr || master->in_room != ch->in_room ||
	   master->nMagicNumber != CHAR_VALID_MAGIC) {
		return false;
	}

	char_data* threat = hireling_master_threat(ch, master);
	if(threat == nullptr) {
		threat = ch->specials.fighting;
	}
	if(threat == nullptr || threat == ch || threat == master) {
		return false;
	}

	// Rescue solo se il nemico sta menando il padrone, non se il tank lo tiene gia'.
	if(threat->specials.fighting == master && ch->skills != nullptr) {
		do_rescue(ch, GET_NAME(master), 0);
		if(ch->specials.fighting == threat) {
			return true;
		}
	}

	hireling_engage(ch, threat);
	if(ch->specials.fighting == threat && GET_POS(ch) == POSITION_FIGHTING &&
	   ch->skills != nullptr && number(1, 4) == 1) {
		do_bash(ch, GET_NAME(threat), 0);
		return true;
	}
	return ch->specials.fighting != nullptr;
}

[[nodiscard]] int hireling_pc_bonus(const char_data* pc) {
	if(pc == nullptr) {
		return 0;
	}
	return std::max(0, std::max(static_cast<int>(GET_DAMROLL(pc)), SpellpowerTotal(pc)));
}

[[nodiscard]] int hireling_pc_damage_ref(char_data* pc) {
	if(pc == nullptr) {
		return 1;
	}
	const int str_dam = str_app[STRENGTH_APPLY_INDEX(pc)].todam;
	const int damroll = static_cast<int>(GET_DAMROLL(pc));
	int dice_avg = 1;
	const struct obj_data* wield = pc->equipment[WIELD];
	if(wield != nullptr && GET_ITEM_TYPE(wield) == ITEM_WEAPON) {
		const int nd = wield->obj_flags.value[1];
		const int sd = wield->obj_flags.value[2];
		if(nd > 0 && sd > 0) {
			dice_avg = nd * (sd + 1) / 2;
		}
	} else if(HasClass(pc, CLASS_MONK)) {
		dice_avg = 8;
	}
	const int melee = std::max(1, str_dam + damroll + dice_avg);

	const int sp = std::max(0, SpellpowerTotal(pc));
	const int ncls = std::max(1, HowManyClasses(pc));
	const int sp_mult = ncls == 1 ? 4 : (ncls == 2 ? 3 : 2);
	int spell = 0;
	if(HasClass(pc, CLASS_MAGIC_USER) || HasClass(pc, CLASS_SORCERER)) {
		spell = 4 * GetMaxLevel(pc) + sp * sp_mult;
	} else if(HasClass(pc, CLASS_CLERIC) || HasClass(pc, CLASS_DRUID)) {
		spell = 27 + sp * sp_mult;
	}
	return std::max(melee, spell);
}

} // namespace

char_data* spawn_hireling(ProcAreaInstance& inst, char_data* owner, ProcHirelingRole role) {
	if(owner == nullptr || owner->in_room == NOWHERE) {
		return nullptr;
	}
	if(role != ProcHirelingRole::Tank && role != ProcHirelingRole::Curator) {
		return nullptr;
	}
	char_data* real_pc = procarea_real_pc(owner);
	if(real_pc == nullptr) {
		real_pc = owner;
	}
	const bool curator = role == ProcHirelingRole::Curator;
	const ProcHirelingConfig& cfg = procarea_hireling_config();
	// Immortali: forma da qualsiasi classe PG, non solo h_classes.
	const unsigned long form_mask =
		IS_IMMORTALE(real_pc) ? PROCAREA_HIRELING_ALL_PC_CLASSES : cfg.class_mask;
	const unsigned long class_bit = hire_pick_class_bit(real_pc, form_mask);
	const HireAlignBucket align = hire_align_bucket(real_pc);
	const HirelingForm form =
		curator ? hire_curator_form(align) : hire_form_for(class_bit, align);
	const int level = std::clamp(GetMaxLevel(real_pc), PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	const int band = std::clamp(inst.effective_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	// HP: tank 1.6x, curatore 1.2x del max hit d'ingresso, +2.5% per fascia 0-based.
	const int hp_base = std::max(1, (inst.entry_max_hit * (curator ? 6 : 8)) / 5);
	const int hp = std::clamp(hp_base + (hp_base * band) / 40, 1, 32000);
	const int master_ac = GET_AC(real_pc);
	const int ac_pct = curator ? 15 : 30;
	const int hire_ac = master_ac - (std::abs(master_ac) * ac_pct) / 100;

	char_data* mob = nullptr;
	CREATE(mob, char_data, 1);
	if(mob == nullptr) {
		return nullptr;
	}
	clear_char(mob);
	mob->specials.last_direction = -1;
	// Tank: 3 attacchi in fascia 0, 4 in fascia 19. Curatore: 2, senza tankare.
	mob->mult_att = curator ? 2.0f : 3.0f + static_cast<float>(band) / 19.0f;
	mob->specials.spellfail = curator ? 0 : 101;
	mob->specials.mobtype = 'L';

	mob->player.name = strdup(form.keywords);
	mob->player.short_descr = strdup(form.short_descr);
	mob->player.long_descr = strdup(form.long_descr);
	mob->player.description =
		strdup(curator ? "Un curatore della Dimensione Effimera, fedele al suo padrone.\n"
					   : "Una scorta della Dimensione Effimera, fedele al suo padrone.\n");
	mob->player.sounds = nullptr;
	mob->player.distant_snds = nullptr;
	mob->player.title = nullptr;

	SET_BIT(mob->specials.act, ACT_ISNPC);
	if(curator) {
		SET_BIT(mob->specials.act, ACT_CLERIC);
	} else {
		SET_BIT(mob->specials.act, ACT_WARRIOR);
	}
	REMOVE_BIT(mob->specials.act, ACT_AGGRESSIVE);
	mob->player.iClass = curator ? CLASS_CLERIC : CLASS_WARRIOR;
	mob->player.time.birth = time(nullptr);
	mob->player.time.played = 0;
	mob->player.time.logon = time(nullptr);
	mob->player.weight = curator ? 180 : 400;
	mob->player.height = curator ? 170 : 200;
	for(int i = 0; i < 3; ++i) {
		GET_COND(mob, i) = -1;
	}
	for(int i = 0; i < MAX_WEAR; ++i) {
		mob->equipment[i] = nullptr;
	}

	GET_LEVEL(mob, WARRIOR_LEVEL_IND) = static_cast<short>(level);
	if(curator) {
		GET_LEVEL(mob, CLERIC_LEVEL_IND) = static_cast<short>(level);
	}
	mob->points.max_hit = static_cast<sh_int>(hp);
	mob->points.hit = static_cast<sh_int>(hp);
	GET_AC(mob) = hire_ac;
	mob->points.hitroll = static_cast<sbyte>(
		std::clamp(std::max(1, level / (curator ? 10 : 8)) + band / (curator ? 6 : 3), 1, 40));
	const int pc_bonus = hireling_pc_bonus(real_pc);
	const int band_damroll =
		std::max(1, level / (curator ? 14 : 10)) + band / (curator ? 6 : 3);
	const int scaled_damroll = curator ? band_damroll : band_damroll + pc_bonus / 2;
	mob->points.damroll =
		static_cast<sbyte>(std::clamp(scaled_damroll, 1, curator ? 30 : 80));
	mob->specials.damnodice = curator ? 1 : 2;
	mob->specials.damsizedice =
		static_cast<ubyte>(std::clamp((curator ? 7 : 10) + band / 5, 4, 16));
	GET_EXP(mob) = 0;
	mob->points.gold = 0;
	GET_ALIGNMENT(mob) = GET_ALIGNMENT(real_pc);

	if(curator) {
		mob->abilities.str = static_cast<sbyte>(std::clamp(11 + band / 8, 11, 16));
		mob->abilities.intel = static_cast<sbyte>(std::clamp(14 + band / 5, 14, 18));
		mob->abilities.wis = static_cast<sbyte>(std::clamp(16 + band / 4, 16, 20));
		mob->abilities.dex = static_cast<sbyte>(std::clamp(12 + band / 8, 12, 16));
		mob->abilities.con = static_cast<sbyte>(std::clamp(13 + band / 6, 13, 17));
		mob->abilities.chr = 12;
		// Spellpower fino a meta' del danno di riferimento del PG.
		GET_BASE_SPELLPOWER(mob) = static_cast<sbyte>(
			std::clamp(hireling_pc_damage_ref(real_pc) / 2, 0, 127));
		// mana_limit NPC usa max_mana solo se > 999.
		mob->points.max_mana =
			static_cast<sh_int>(std::clamp(1000 + level * 4 + band * 10, 1000, 3000));
	} else {
		mob->abilities.str = static_cast<sbyte>(std::clamp(16 + band / 4, 16, 20));
		mob->abilities.intel = 8;
		mob->abilities.wis = 8;
		mob->abilities.dex = static_cast<sbyte>(std::clamp(12 + band / 8, 12, 16));
		mob->abilities.con = static_cast<sbyte>(std::clamp(18 + band / 5, 18, 20));
		mob->abilities.chr = 8;
		mob->points.max_mana = 10;
	}
	mob->tmpabilities = mob->abilities;
	for(int i = 0; i < 5; ++i) {
		mob->specials.apply_saving_throw[i] = static_cast<sbyte>(MAX(20 - level, 2));
	}

	mob->nr = -1;
	mob->generic = PROCAREA_HIRELING_VNUM;
	mob->commandp = static_cast<int>(ProcMobKind::Hireling);
	GET_RACE(mob) = form.race;
	SetRacialStuff(mob);
	CaptureImmunityBase(mob);
	hireling_apply_resistances(mob, band, role);

	// Volo e sanctuary obbligatori per tank e curatore.
	SET_BIT(mob->specials.affected_by, AFF_FLYING | AFF_SANCTUARY);
	// Move generoso (NewMobMov): deve seguire ovunque senza restare a corto.
	mob->points.max_move = 0;
	mob->points.max_move = NewMobMov(mob);
	mob->points.mana = mana_limit(mob);
	mob->points.move = move_limit(mob);
	mob->specials.tick = mob_tick_count++;
	if(mob_tick_count == TICK_WRAP_COUNT) {
		mob_tick_count = 0;
	}

	mob->next = character_list;
	character_list = mob;
	mob_count++;

	char_to_room(mob, owner->in_room);
	add_follower(mob, owner);
	SET_BIT(mob->specials.affected_by, AFF_CHARM | AFF_TRUE_SIGHT);
	REMOVE_BIT(mob->specials.affected_by, AFF_GROUP);
	// SENTINEL: no wander. GUARDIAN: auto-assist. Tank: rescue e bash dedicati.
	SET_BIT(mob->specials.act, ACT_SENTINEL | ACT_GUARDIAN);
	if(!curator) {
		hireling_ready_fighter_skills(mob);
	}

	inst.hireling = mob;
	inst.hireling_dead = false;
	inst.hireling_role = role;
	return mob;
}

bool hireling_activity(char_data* ch) {
	if(!is_hireling_mob(ch) || !AWAKE(ch) || IS_WAITING(ch)) {
		return false;
	}
	if(!IS_SET(ch->specials.act, ACT_CLERIC)) {
		return hireling_tank_activity(ch);
	}
	if(StandUp(ch)) {
		return true;
	}
	if(check_soundproof(ch) || check_nomagic(ch, nullptr, nullptr)) {
		return false;
	}
	char_data* master = ch->master;
	if(master == nullptr || master->in_room != ch->in_room ||
	   master->nMagicNumber != CHAR_VALID_MAGIC) {
		return false;
	}

	if(hireling_try_remove(ch, master) || hireling_try_remove(ch, ch)) {
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return true;
	}
	if(hireling_try_sanctuary(ch, master)) {
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return true;
	}
	const int self_max = std::max(1, GET_MAX_HIT(ch));
	const bool self_critical = GET_HIT(ch) * 5 < self_max;
	if(self_critical && hireling_try_heal(ch, ch)) {
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return true;
	}
	if(hireling_try_heal(ch, master) || hireling_try_heal(ch, ch)) {
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return true;
	}
	return false;
}

} // namespace procarea_internal

bool procarea_hireling_activity(char_data* ch) {
	return procarea_internal::hireling_activity(ch);
}

bool procarea_is_hireling_mob(const char_data* ch) {
	return procarea_internal::is_hireling_mob(ch);
}

} // namespace Alarmud
