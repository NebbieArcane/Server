/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __PROCAREA_BALANCE_HPP
#define __PROCAREA_BALANCE_HPP
#include "autoenums.hpp"
#include "procarea.hpp"
#include "procarea_fatigue.hpp"
#include "typedefs.hpp"
namespace Alarmud {

/** Densita' layout/spawn Dimensione Effimera (runtime, WIZ + DB). Default = profilo MID. */
struct ProcDensityConfig {
	float bias = 1.0f;

	int rooms_min_lo = 12;
	int rooms_min_hi = 55;
	int rooms_max_lo = 18;
	int rooms_max_hi = 70;

	int corr_lo = 45;
	int corr_hi = 62;
	int tes_lo = 60;
	int tes_hi = 75;
	int adds_lo = 0;
	int adds_hi = 2;
	int depth_lo = 3;
	int depth_hi = 8;
	int br_lo = 2;
	int br_hi = 5;
	int bc_lo = 25;
	int bc_hi = 42;

	int sec_corr = 12;
	int sec_tre = 22;
	int sec_trap = 25;

	int solo_rooms_pct = 45;
	int solo_rooms_min_floor = 10;
	int solo_rooms_max_floor = 15;
	int solo_branches_delta = 2;
	int solo_branch_chance_delta = 12;
	int solo_branch_chance_floor = 15;
	int solo_corr_pct = 65;
	int solo_corr_floor = 35;
	int solo_tes_delta = 8;
	int solo_tes_floor = 50;
	int solo_adds_delta = 1;
	int solo_depth_delta = 3;
	int solo_depth_floor = 2;
};

struct ProcCrystalBalance {
	float mob_mult = 1.0f;
	float frag_mult = 1.0f;
	int frag_drop_corridor_pct = 15;
	int frag_drop_treasure_pct = 35;
	/* Premi per cristallo (applicati al gameplay). */
	float xp_mult = 1.0f;   /* XP mob (il tetto XP per kill resta invariato) */
	float gold_mult = 1.0f; /* tutto l'oro: cumuli e mob */
	int band_down_pct = 0;  /* % premio una fascia sotto (tiro per oggetto) */
	int band_up_pct = 0;    /* % premio una fascia sopra (tiro per oggetto) */
	int dispel_pct = 0;     // bonus % al primo tiro dispel sui custodi
};

/** Premi numerici (fatigue %, frammenti, cristalli, conversione). */
struct ProcRewardsConfig {
	int fatigue_gear_base[PROCAREA_FATIGUE_TIER_COUNT] = { 100, 75, 60, 45, 30, 10 };
	int fatigue_gear_decay[PROCAREA_FATIGUE_TIER_COUNT] = { 25, 19, 15, 11, 8, 10 };
	int fatigue_gold_pct[PROCAREA_FATIGUE_TIER_COUNT] = { 100, 86, 72, 58, 44, 30 };

	/* Corridor, Treasure, Add, Trap, Boss */
	int frag_drop_pct[5] = { 15, 35, 25, 100, 100 };
	int frag_qty_mult[5] = { 100, 130, 110, 250, 400 };
	float frag_qty_bias = 1.0f;
	int fragments_per_rune = 1000;

	ProcCrystalBalance crystal[PROCAREA_CRYSTAL_COUNT] = {
		// mob, frag, drop corr/tes, xp, gold, band down %, band up %, dispel %
		{ 0.75f, 0.50f, 9, 21, 1.00f, 0.80f, 80, 0, 10 },
		{ 0.88f, 0.75f, 12, 28, 1.50f, 0.90f, 40, 0, 5 },
		{ 1.00f, 1.00f, 15, 35, 2.50f, 1.00f, 0, 0, 2 },
		{ 1.20f, 1.38f, 18, 41, 4.00f, 1.15f, 0, 10, 0 },
		{ 1.30f, 1.50f, 19, 44, 7.00f, 1.30f, 0, 20, 0 },
	};
};

/**
 * Fascia livelli mob per banda template (runtime, WIZ + DB).
 * Default B1½: bande 0-3→1, 4-6→2, 7-8→3, 9→4.
 * Livello normale = (group_max_level - 1) + fascia[band]; trap/boss + bonus.
 */
struct ProcLevelConfig {
	int fascia[PROCAREA_TEMPLATE_BANDS] = {
		1, 1, 1, 1, 1, 1, 1, 1, 2, 2,
		2, 2, 2, 2, 3, 3, 3, 3, 4, 4,
	};
	int boss_bonus = 3;
	int trap_bonus_lo = 1;
	int trap_bonus_hi = 2;
};

/**
 * Kit solitaria (runtime, WIZ + DB). cl/mk = baseline 1.00 (com'e' oggi);
 * gli altri scendono. Fascia dall'eq grezzo; queste manopole ritoccano
 * durezza mob e mix classi / % none corridoio.
 */
enum class ProcSoloKit : int {
	ClMk = 0,
	FullHybrid,
	HealHybrid,
	SupportCaster,
	DpsHybrid,
	PureMelee,
	PureHealer,
	BeholderCaster,
	OtherCaster,
	Count,
};

constexpr int PROCAREA_SOLO_KIT_COUNT = static_cast<int>(ProcSoloKit::Count);

struct ProcSoloKitConfig {
	/* durezza relativa (cl/mk = 1.00) */
	float kit_base[PROCAREA_SOLO_KIT_COUNT] = {
		1.00f, 0.95f, 0.92f, 0.90f, 0.88f, 0.86f, 0.86f, 0.85f, 0.81f,
	};
	/* boost % none corridoio */
	float corridor_none_mult[PROCAREA_SOLO_KIT_COUNT] = {
		1.00f, 1.00f, 1.05f, 1.10f, 1.10f, 1.40f, 2.00f, 1.25f, 2.75f,
	};
	/* quanto tenere dei caster nel mix (1 = invariato) */
	float caster_keep_mult[PROCAREA_SOLO_KIT_COUNT] = {
		1.00f, 1.00f, 0.95f, 0.95f, 0.95f, 0.85f, 0.75f, 0.90f, 1.00f,
	};
	/* curva beholder (nudo): alto in basso, basso in alto */
	float beholder_mult_low = 1.10f;
	float beholder_mult_high = 0.90f;
	float toughness_min = 0.70f;
	float toughness_max = 1.00f; /* mai sopra cl/mk */
};

/** Tutte le classi PG ammesse ad assoldare (default aperto). */
constexpr unsigned long PROCAREA_HIRELING_ALL_PC_CLASSES =
	CLASS_MAGIC_USER | CLASS_CLERIC | CLASS_WARRIOR | CLASS_THIEF | CLASS_DRUID |
	CLASS_MONK | CLASS_BARBARIAN | CLASS_SORCERER | CLASS_PALADIN | CLASS_RANGER |
	CLASS_PSI;

/** Scorta solitaria (assolda tank/curatore): policy + costi. Persistenza prefisso h_. */
struct ProcHirelingConfig {
	bool enabled = true;
	bool rebuy = true; /* dopo morte hireling */
	bool allow_multi = true;
	/** Classi ammesse (bit CLASS_*). Default: tutte le classi PG. */
	unsigned long class_mask = PROCAREA_HIRELING_ALL_PC_CLASSES;
	/** 1o acquisto: frammenti = (livello * band * frag_num) / frag_den */
	int frag_num = 1;
	int frag_den = 10;
	/** 2o acquisto: oro = livello * band * gold_per_level. Poi x1.5 e x2. */
	int gold_per_level = 500;
};

void procarea_balance_boot();
void procarea_balance_save();
void procarea_balance_reset_density();
void procarea_balance_reset_rewards();
void procarea_balance_reset_levels();
void procarea_balance_reset_solo_kit();
void procarea_balance_reset_hireling();

[[nodiscard]] const ProcDensityConfig& procarea_density_config();
[[nodiscard]] const ProcRewardsConfig& procarea_rewards_config();
/** Profilo cristallo per indice (0 verde .. 4 fucsia); fuori range = rosso. */
[[nodiscard]] const ProcCrystalBalance& procarea_crystal_balance(int crystal_index);
[[nodiscard]] const ProcLevelConfig& procarea_level_config();
[[nodiscard]] const ProcSoloKitConfig& procarea_solo_kit_config();
[[nodiscard]] const ProcHirelingConfig& procarea_hireling_config();
[[nodiscard]] ProcDensityConfig& procarea_density_config_mut();
[[nodiscard]] ProcRewardsConfig& procarea_rewards_config_mut();
[[nodiscard]] ProcLevelConfig& procarea_level_config_mut();
[[nodiscard]] ProcSoloKitConfig& procarea_solo_kit_config_mut();
[[nodiscard]] ProcHirelingConfig& procarea_hireling_config_mut();

[[nodiscard]] int procarea_fragments_per_rune();

/** true se ha gestito densita/premi/livelli/kit/scorta (anche errori di sintassi). */
bool procarea_try_balance_wiz_command(char_data* ch, const char* subcmd, const char* rest);

} // namespace Alarmud
#endif // __PROCAREA_BALANCE_HPP
