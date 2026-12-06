/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/*
 * Tratti innati razza / classe — unica sorgente dati.
 *
 * Resistenze: profili signed -100..+100 per bit IMM_* (indice = posizione bit).
 * In tabella i numeri sono espliciti via resist(IMM_*, valore, ...):
 *   +50  = ex "immune" (resistenza)
 *   +100 = ex "M_immune" (immunita')
 *   -100 = ex "susc"
 * SyncImmunities: somma strati (razza + classe + bit proto/eq/affect), poi clamp.
 * Cap mob: -100..+100. Cap PG/poly: -100..+50 (default), +80 se razza +100 su
 * quel bit, +100 su Poison/Drain/Charm; regole classe battono il cap.
 * Ponte bit legacy per il combat (M_immune >= +100, immune >= +50, susc <= -50).
 *
 * Affect AFF: solo righe presenti (lista sparsa).
 *
 * Se aggiungi una razza in e_races, aggiungi la riga qui: static_assert sul size.
 */
#ifndef __INNATE_TABLES_INC
#define __INNATE_TABLES_INC

inline constexpr short kResistResiValue = 50;
inline constexpr short kResistImmValue = 100;
inline constexpr short kResistSuscValue = -100;
/** Cap superiore PG/poly (default). */
inline constexpr short kResistCapPcDefault = 50;
/** Cap PG se contributo razziale sul bit e' +100. */
inline constexpr short kResistCapPcRacialImm = 80;
/** Cap PG su Poison/Drain/Charm, o se la classe impone +100 su quel bit. */
inline constexpr short kResistCapPcSpecial = 100;
/** Bit con cap speciale +100 per PG (indipendenti dalla razza). */
inline constexpr unsigned kResistPcSpecialBits =
	IMM_POISON | IMM_DRAIN | IMM_CHARM;

struct ResistanceProfile {
	std::array<short, kMaxResistTypes> v{};
};

/** Affect AFF di razza (INNATE_RACE_*). Una riga per tratto. */
struct RaceInnateAffectRow {
	int race;
	sh_int affect_type;
	long bitvector;
};

/** Soglie resistenza di classe. min_level inclusivo (>=). only_class: OnlyClass(). */
struct ClassImmunityRow {
	unsigned class_bits;
	int level_ind;
	int min_level;
	bool only_class;
	ResistanceProfile resist;
};

/**
 * Affect AFF di classe (INNATE_CLASS_*).
 * min_alignment: GET_ALIGNMENT >= valore.
 */
struct ClassInnateAffectRow {
	unsigned class_bits;
	int min_alignment;
	bool pc_only;
	sh_int affect_type;
	long bitvector;
};

[[nodiscard]] constexpr int resist_bit_index(unsigned bit) noexcept {
	int i = 0;
	unsigned b = bit;
	while(b > 1u) {
		b >>= 1u;
		++i;
	}
	return i;
}

constexpr void resist_set_one(ResistanceProfile& p, unsigned bit, short value) noexcept {
	if(bit == 0u || (bit & (bit - 1u)) != 0u) {
		return;
	}
	const int i = resist_bit_index(bit);
	if(i >= 0 && static_cast<std::size_t>(i) < p.v.size()) {
		p.v[static_cast<std::size_t>(i)] = value;
	}
}

/** Profilo con valori espliciti: resist(IMM_FIRE, 100, IMM_COLD, -100). */
[[nodiscard]] constexpr ResistanceProfile resist() noexcept {
	return {};
}

template<typename... Rest>
[[nodiscard]] constexpr ResistanceProfile resist(unsigned bit, short value,
												 Rest... rest) noexcept {
	ResistanceProfile p = resist(rest...);
	resist_set_one(p, bit, value);
	return p;
}

/** Bit presenti (valore != 0) in un profilo — per StripRaceImmunityBase. */
[[nodiscard]] constexpr unsigned resist_profile_bits(const ResistanceProfile& p) {
	unsigned out = 0;
	for(std::size_t i = 0; i < p.v.size(); ++i) {
		if(p.v[i] != 0) {
			out |= (1u << static_cast<unsigned>(i));
		}
	}
	return out;
}

/* Indice = valore e_races (0 .. E_RACES_COUNT-1). Commento = nome razza.
 * Numeri: +50 resi, +100 imm, -100 susc (stessa scala del sync). */
static constexpr ResistanceProfile kRaceResists[E_RACES_COUNT] = {
	/*  0 RACE_HALFBREED */ {},
	/*  1 RACE_HUMAN */ {},
	/*  2 RACE_ELVEN */ resist(IMM_CHARM, 50),
	/*  3 RACE_DWARF */ {},
	/*  4 RACE_HALFLING */ {},
	/*  5 RACE_GNOME */ {},
	/*  6 RACE_REPTILE */ {},
	/*  7 RACE_SPECIAL */ {},
	/*  8 RACE_LYCANTH */ resist(IMM_NONMAG, 100),
	/*  9 RACE_DRAGON */ {},
	/* 10 RACE_UNDEAD */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
								IMM_HOLD, 100, IMM_CHARM, 100),
	/* 11 RACE_ORC */ {},
	/* 12 RACE_INSECT */ {},
	/* 13 RACE_ARACHNID */ {},
	/* 14 RACE_DINOSAUR */ {},
	/* 15 RACE_FISH */ {},
	/* 16 RACE_BIRD */ {},
	/* 17 RACE_GIANT */ {},
	/* 18 RACE_PREDATOR */ {},
	/* 19 RACE_PARASITE */ {},
	/* 20 RACE_SLIME */ {},
	/* 21 RACE_DEMON */ resist(IMM_FIRE, 100, IMM_POISON, 100),
	/* 22 RACE_SNAKE */ {},
	/* 23 RACE_HERBIV */ {},
	/* 24 RACE_TREE */ {},
	/* 25 RACE_VEGGIE */ {},
	/* 26 RACE_ELEMENT */ {},
	/* 27 RACE_PLANAR */ {},
	/* 28 RACE_DEVIL */ {},
	/* 29 RACE_GHOST */ {},
	/* 30 RACE_GOBLIN */ {},
	/* 31 RACE_TROLL */ {},
	/* 32 RACE_VEGMAN */ {},
	/* 33 RACE_MFLAYER */ {},
	/* 34 RACE_PRIMATE */ {},
	/* 35 RACE_ENFAN */ {},
	/* 36 RACE_DARK_ELF */ resist(IMM_CHARM, 50),
	/* 37 RACE_GOLEM */ {},
	/* 38 RACE_SKEXIE */ {},
	/* 39 RACE_TROGMAN */ {},
	/* 40 RACE_PATRYN */ {},
	/* 41 RACE_LABRAT */ {},
	/* 42 RACE_SARTAN */ {},
	/* 43 RACE_TYTAN */ {},
	/* 44 RACE_SMURF */ {},
	/* 45 RACE_ROO */ {},
	/* 46 RACE_HORSE */ {},
	/* 47 RACE_DRAAGDIM */ {},
	/* 48 RACE_ASTRAL */ {},
	/* 49 RACE_GOD */ {},
	/* 50 RACE_GIANT_HILL */ {},
	/* 51 RACE_GIANT_FROST */ resist(IMM_COLD, 100, IMM_FIRE, -100),
	/* 52 RACE_GIANT_FIRE */ resist(IMM_FIRE, 100, IMM_COLD, -100),
	/* 53 RACE_GIANT_CLOUD */ resist(IMM_SLEEP, 100, IMM_ACID, -100),
	/* 54 RACE_GIANT_STORM */ resist(IMM_ELEC, 100),
	/* 55 RACE_GIANT_STONE */ resist(IMM_PIERCE, 100),
	/* 56 RACE_DRAGON_RED */ resist(IMM_FIRE, 100, IMM_COLD, -100),
	/* 57 RACE_DRAGON_BLACK */ resist(IMM_ACID, 100),
	/* 58 RACE_DRAGON_GREEN */ resist(IMM_SLEEP, 100),
	/* 59 RACE_DRAGON_WHITE */ resist(IMM_COLD, 100, IMM_FIRE, -100),
	/* 60 RACE_DRAGON_BLUE */ resist(IMM_ELEC, 100),
	/* 61 RACE_DRAGON_SILVER */ resist(IMM_ENERGY, 100),
	/* 62 RACE_DRAGON_GOLD */ resist(IMM_SLEEP, 100, IMM_ENERGY, 100),
	/* 63 RACE_DRAGON_BRONZE */ resist(IMM_COLD, 100, IMM_ACID, 100),
	/* 64 RACE_DRAGON_COPPER */ resist(IMM_FIRE, 100),
	/* 65 RACE_DRAGON_BRASS */ resist(IMM_ELEC, 100),
	/* 66 RACE_UNDEAD_VAMPIRE */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									   IMM_HOLD, 100, IMM_CHARM, 100),
	/* 67 RACE_UNDEAD_LICH */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									 IMM_HOLD, 100, IMM_CHARM, 100),
	/* 68 RACE_UNDEAD_WIGHT */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									  IMM_HOLD, 100, IMM_CHARM, 100),
	/* 69 RACE_UNDEAD_GHAST */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									  IMM_HOLD, 100, IMM_CHARM, 100),
	/* 70 RACE_UNDEAD_SPECTRE */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
										IMM_HOLD, 100, IMM_CHARM, 100),
	/* 71 RACE_UNDEAD_ZOMBIE */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									   IMM_HOLD, 100, IMM_CHARM, 100),
	/* 72 RACE_UNDEAD_SKELETON */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
										 IMM_HOLD, 100, IMM_CHARM, 100),
	/* 73 RACE_UNDEAD_GHOUL */ resist(IMM_POISON, 100, IMM_DRAIN, 100, IMM_SLEEP, 100,
									  IMM_HOLD, 100, IMM_CHARM, 100),
	/* 74 RACE_HALF_ELVEN */ {},
	/* 75 RACE_HALF_OGRE */ {},
	/* 76 RACE_HALF_ORC */ {},
	/* 77 RACE_HALF_GIANT */ {},
	/* 78 RACE_LIZARDMAN */ {},
	/* 79 RACE_DARK_DWARF */ {},
	/* 80 RACE_DEEP_GNOME */ {},
	/* 81 RACE_GNOLL */ {},
	/* 82 RACE_GOLD_ELF */ resist(IMM_CHARM, 50),
	/* 83 RACE_WILD_ELF */ resist(IMM_CHARM, 50),
	/* 84 RACE_SEA_ELF */ resist(IMM_CHARM, 50),
};

static_assert(sizeof(kRaceResists) / sizeof(kRaceResists[0]) == E_RACES_COUNT,
			  "kRaceResists size must match E_RACES_COUNT");

static constexpr RaceInnateAffectRow kRaceInnateAffects[] = {
	{RACE_BIRD, INNATE_RACE_FLY, AFF_FLYING},
	{RACE_DEMON, INNATE_RACE_FLY, AFF_FLYING},

	{RACE_FISH, INNATE_RACE_WATERBREATH, AFF_WATERBREATH},
	{RACE_SEA_ELF, INNATE_RACE_WATERBREATH, AFF_WATERBREATH},

	{RACE_ELVEN, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_DARK_ELF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_GOLD_ELF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_WILD_ELF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_SEA_ELF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_DWARF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_DARK_DWARF, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_DEEP_GNOME, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_GNOME, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_MFLAYER, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_TROLL, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_ORC, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_GOBLIN, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_HALFLING, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_GNOLL, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_DEMON, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_VAMPIRE, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_LICH, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_WIGHT, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_GHAST, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_GHOUL, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_SPECTRE, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_ZOMBIE, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_UNDEAD_SKELETON, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_HALF_ELVEN, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_HALF_OGRE, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_HALF_ORC, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
	{RACE_HALF_GIANT, INNATE_RACE_INFRAVISION, AFF_INFRAVISION},
};

/*
 * Soglie storiche: monk usava >N (quindi min = N+1), druido >=N.
 * Precedenza: se ha CLASS_MONK si applicano solo le righe monk (come prima).
 */
static constexpr ClassImmunityRow kClassImmunities[] = {
	{CLASS_MONK, MONK_LEVEL_IND, 11, false, resist(IMM_HOLD, 100)},
	{CLASS_MONK, MONK_LEVEL_IND, 19, false, resist(IMM_CHARM, 50)},
	{CLASS_MONK, MONK_LEVEL_IND, 23, false, resist(IMM_POISON, 100)},
	{CLASS_MONK, MONK_LEVEL_IND, 50, true, resist(IMM_DRAIN, 100)},

	{CLASS_DRUID, DRUID_LEVEL_IND, 14, false, resist(IMM_CHARM, 50)},
	{CLASS_DRUID, DRUID_LEVEL_IND, 32, false, resist(IMM_POISON, 100)},
};

/* Aura paladino: PC + align >= 350 (stesso vincolo di prima). */
static constexpr ClassInnateAffectRow kClassInnateAffects[] = {
	{CLASS_PALADIN, 350, true, INNATE_CLASS_DETECT_EVIL, AFF_DETECT_EVIL},
	{CLASS_PALADIN, 350, true, INNATE_CLASS_PROT_EVIL, AFF_PROTECT_FROM_EVIL},
};

/** Tipi AFF di razza noti: sync anche per rimuovere se la razza non li ha piu'. */
static constexpr sh_int kRaceInnateAffectTypes[] = {
	INNATE_RACE_FLY,
	INNATE_RACE_WATERBREATH,
	INNATE_RACE_INFRAVISION,
};

[[nodiscard]] inline const ResistanceProfile& race_resistance_profile(int race) {
	if(race < 0 || race >= E_RACES_COUNT) {
		static constexpr ResistanceProfile kEmpty {};
		return kEmpty;
	}
	return kRaceResists[race];
}

[[nodiscard]] inline bool race_has_innate_affect(int race, sh_int affect_type,
												 long* bitvector_out) {
	for(const auto& row : kRaceInnateAffects) {
		if(row.race == race && row.affect_type == affect_type) {
			if(bitvector_out != nullptr) {
				*bitvector_out = row.bitvector;
			}
			return true;
		}
	}
	return false;
}

#endif /* __INNATE_TABLES_INC */
