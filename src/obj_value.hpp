/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __OBJ_VALUE_HPP
#define __OBJ_VALUE_HPP
/***************************  System  include ************************************/
#include <string>
#include <vector>
/***************************  Local    include ************************************/
#include "typedefs.hpp"

namespace Alarmud {

/**
 * Valore di edit di un oggetto (idea da branch ProvaLocale).
 *
 * - valore: costo "edit" stimato dagli APPLY sull'oggetto
 * - derent: componente legata a cost_per_day (affitto)
 * - rune:  rune stimata da cost_per_day
 *
 * CheckValueObj restituisce unita' "raw".
 * CheckDiffValue restituisce la differenza rispetto al prototipo in unita'
 * storage legacy (raw * kObjValueStorageScale) per valore/derent, come in
 * ProvaLocale quando i campi venivano cachati su obj->value_exp.
 */
struct ExpValue {
	long valore{};
	long derent{};
	int rune{};
};

/** Quota listino di un singolo APPLY vs prototipo (xp con class_mult/artifact, rune alternative). */
struct ObjListinoAffectQuote {
	int location{};
	/** XP listino (scala storage), con segno: negativo = affect sceso vs proto. */
	long xp{};
	/** Rune alternative listino (senza class_mult), stesso segno di xp. */
	int rune{};
};

/** Report completo per wiz (stat): valori + elenco modifiche vs prototipo. */
struct ObjEditAnalysis {
	ExpValue absolute{};
	ExpValue diff{};
	/** Righe descrittive delle differenze (vuoto se identico al prototipo). */
	std::string changes;
	/**
	 * true se l'oggetto e' marcato EDIT/PERSONAL, oppure ha diff di valore,
	 * oppure ha differenze strutturali vs prototipo.
	 */
	bool has_edit{};
	/** Owner usato per moltiplicatore multiclasse (vuoto se sconosciuto). */
	std::string owner_name;
	/** 0 = non risolto (si applica x1); altrimenti HowManyClasses. */
	int owner_classes{};
	/** 1.0 / 1.5 / 2.0 da listino edits (mono/bi/tri). */
	double class_mult{1.0};
	/** Avvisi step/cap (es. AC non a slot di -10). Vuoto se ok. */
	std::string listino_flags;
	/**
	 * Rune alternative del listino per diff.valore ("N MegaXP oppure M rune").
	 * NON sono le rune derent/cost_per_day di diff.rune.
	 */
	int listino_rune{};
	/** Dettaglio per APPLY di listino_rune (vuoto se nessuna differenza di valore). */
	std::vector<ObjListinoAffectQuote> listino_affects;
};

/**
 * Quota XP listino: "N MegaXP" oppure, se n_classes>1,
 * "N MegaXP per ogni classe (totale T)". Colori inclusi, senza "oppure rune".
 */
[[nodiscard]] std::string FormatListinoXpAmount(long xp_total, int n_classes);

/**
 * Righe "Listino: N MegaXP oppure M rune" (totale vs proto) con, se per_affect,
 * una riga per APPLY (solo se sono piu' di uno). Se owner_classes>1 la cifra XP
 * e' per ogni classe, con il totale tra parentesi. Se le classi dell'owner non
 * sono note, elenca mono/bi/tri. Colori inclusi, righe chiuse da \n\r.
 * Stringa vuota se il listino non ha differenza di valore. Distinta dalle rune derent.
 */
[[nodiscard]] std::string FormatListinoAlternativeLines(const ObjEditAnalysis& analysis,
														bool per_affect = true);

/** Fattore usato in ProvaLocale per cachare value_exp / value_exp_total. */
inline constexpr long kObjValueStorageScale = 10000L;

/** Allineati a pedit.cpp (RentEditor). */
inline constexpr int kObjValuePriceRune = 1;
inline constexpr long kObjValuePriceExp = 2000000L;

/** Listino nebbiearcane.it: biclasse x1.5, triclasse x2.0. */
inline constexpr double kObjValueClassMultBi = 1.5;
inline constexpr double kObjValueClassMultTri = 2.0;

/**
 * Stima il valore assoluto di un oggetto dagli affect + cost_per_day.
 * Non modifica l'oggetto. obj == nullptr -> {0,0,0}.
 * allow_on_pc: se true include voci listino on_pc (pool) - solo con
 * ITEM2_PAID_MALUS, per prezzare la rimozione malus sull'eq.
 */
[[nodiscard]] ExpValue CheckValueObj(const struct obj_data* obj,
									 bool allow_on_pc = false);

/**
 * Differenza di valore rispetto al prototipo (vnum / char_vnum se PERSONAL).
 * Unita': valore/derent in scala storage (* kObjValueStorageScale), rune raw.
 * Listino edit: +50% artifact solo se il pezzo ha ITEM_IMMUNE (o pending in quote).
 */
[[nodiscard]] ExpValue CheckDiffValue(struct obj_data* obj);

/**
 * Analisi unica (un solo load del prototipo): valori + testo modifiche.
 * Usare questo da wiz invece di chiamare Check* + Describe separati.
 */
[[nodiscard]] ObjEditAnalysis AnalyzeObjEdit(struct obj_data* obj);

/** Vnum del prototipo da confrontare: char_vnum se PERSONAL/EDIT e diverso
 *  dall'iVNum corrente, altrimenti iVNum dell'indice. */
[[nodiscard]] int ResolvePrototypeVnum(const struct obj_data* obj);

/**
 * Diff vs baseline esplicito (non carica il prototipo boot).
 * staff_incremental_absolute: valore = solo affect *aggiunti* vs baseline
 * (togliere bonus gia' in create/proto non abbassa il listino).
 */
[[nodiscard]] ObjEditAnalysis AnalyzeObjEditAgainst(struct obj_data* obj,
													const struct obj_data* baseline,
													bool staff_incremental_absolute = false);

/** Listino edit solo su modifiche staff dopo il primo osave db procarea. */
[[nodiscard]] ObjEditAnalysis AnalyzeProcareaStaffEdit(struct obj_data* obj);

/**
 * Costo listino unificato (scala storage, come diff.valore).
 * base = AffectSlotValue * scale * class_mult;
 * se apply_malus_tariff: × malus_mult (recupero malus, tipicamente 2);
 * se artifact (ITEM_IMMUNE sull'obj oppure pending_artifact): × artifact_mult.
 * delta_mod: quantita' numerica oppure bitmask aggiunta (bitfield APPLY_*).
 */
[[nodiscard]] long EditAffectDeltaListinoCost(struct obj_data* obj, int location,
											  int delta_mod,
											  bool apply_malus_tariff = false,
											  bool pending_artifact = false);

/**
 * Rune listino per lo stesso delta di EditAffectDeltaListinoCost, ma SENZA
 * class_mult (mono/bi/tri). Restano malus_mult e artifact_mult.
 * Helper unico mud + portale; non usare il rapporto XP→rune con class_mult.
 */
[[nodiscard]] int EditAffectDeltaListinoRunes(struct obj_data* obj, int location,
											   int delta_mod,
											   bool apply_malus_tariff = false,
											   bool pending_artifact = false);

/**
 * Da XP affect gia' quotato (con class_mult) a rune alternative: toglie
 * class_mult dell'owner, tiene malus/artifact gia' nell'XP, applica il
 * rapporto rune/xp della riga listino. apply_bit per IMMUNE/M_IMMUNE/SUSC.
 */
[[nodiscard]] int EditListinoAffectRunesFromQuotedXp(const struct obj_data* obj,
													  int location,
													  long xp_with_class_mult,
													  unsigned long apply_bit = 0UL);

/**
 * Ripartizione XP listino come Esattore / editpool (regola xp_split_by_classes):
 * addebito = totale / n_classi. Rune non si ripartiscono e non prendono class_mult.
 */
[[nodiscard]] long ApplyListinoXpClassSplit(long xp_total, int n_classes) noexcept;
/** Inverso di ApplyListinoXpClassSplit: da addebito a totale listino (per rune). */
[[nodiscard]] long ListinoXpTotalFromPay(long xp_pay, int n_classes) noexcept;

/**
 * Costo del solo flag ITEM_IMMUNE (artifact): artifact_cost_xp x class_mult
 * (mono 100M, bi 150M, tri 200M). Non include artifact_mult 3/2.
 * Non applica ancora / n_classi: usare ApplyListinoXpClassSplit in quote/apply.
 * Da usare solo se il pezzo non ha altri edit listinabili; rune = alternativa
 * (EditArtifactFlagListinoRunes), non da sommare al vs-proto.
 */
[[nodiscard]] long EditArtifactFlagListinoCost(const struct obj_data* obj);
/** Rune alternative della riga listino 'artifact' (oggi 100), senza class_mult. */
[[nodiscard]] int EditArtifactFlagListinoRunes();

/**
 * true se vs-proto ha gia' costo listino da affect/derent/rune (non dal solo
 * flag ARTIFACT). Usato per non listinare il flag da solo su pezzi editati.
 */
[[nodiscard]] bool ObjectHasListinoEditsAsideFromArtifact(struct obj_data* obj);

/**
 * Applica la scala storage legacy a un ExpValue raw (valore/derent * scale).
 */
[[nodiscard]] ExpValue ScaleObjExpValue(const ExpValue& raw,
										long scale = kObjValueStorageScale) noexcept;

/** Tabella nomi se l'apply ha come modificatore una bitmask, altrimenti nullptr.
 *  Vale per APPLY_IMMUNE / SUSC / M_IMMUNE, SPELL, AFF2, ALIGN_SLAYER. */
[[nodiscard]] const char** ApplyModifierBitNames(int location);
[[nodiscard]] const char** ApplyModifierBitNames(int location, bool italian);
/** Tabella nomi se value[idx] e' una bitmask (trap trigger, container lock,
 *  drinkcon liquid), altrimenti nullptr. */
[[nodiscard]] const char** ObjValueBitNames(int type_flag, int idx);
/** Etichetta breve per quei value a bit ("trigger flags", "lock flags", ...). */
[[nodiscard]] const char* ObjValueBitLabel(int type_flag, int idx);
/** Nomi dei bit del modifier; "NOBITS" se il valore e' 0. */
[[nodiscard]] std::string FormatBitNamesFromMod(long mod, const char** names);
/** Nomi dei bit per un apply a bitmask, oppure il numero in decimale. */
[[nodiscard]] std::string FormatApplyModifierText(int location, long mod);
[[nodiscard]] std::string FormatApplyModifierText(int location, long mod, bool italian);
/** Interpreta un modifier/value con segno come bitmask. */
[[nodiscard]] inline unsigned long AffectModAsBits(long mod) noexcept {
	return static_cast<unsigned long>(static_cast<unsigned>(mod));
}

/**
 * Delta combat a canali (HR/DAM/SP) vs baseline: overlap su HITNDAM/HITNSP,
 * residui anche senza location grezza (merge HR→HITNDAM = solo +DAM).
 * Usato da stat/listino e EditAffectBroker.
 */
struct CombatChannelDeltas {
	long hitndam = 0;
	long hitnsp = 0;
	long hitroll = 0;
	long damroll = 0;
	long spellpower = 0;
};

[[nodiscard]] CombatChannelDeltas ComputeObjCombatChannelDeltas(
	const struct obj_data* edited, const struct obj_data* baseline,
	bool credit_losses = false);

/**
 * Righe pezzo per `edits list` / `show edits <nome> list`: affect con
 * [delta]/[trasferimento]; ARTIFACT [delta] se aggiunto vs baseline, oppure
 * [ereditato]/[inherited] se gia' in create su procarea o PAID_MALUS.
 * Vuoto se il pezzo non ha edit listinabili (create/rolled puri).
 * italian: nomi apply/bit come set labels IT (apply_types_ita / *\_ita).
 */
[[nodiscard]] std::vector<std::string> FormatListinoPieceEditLines(
	const struct obj_data* edited, const struct obj_data* baseline,
	bool italian = false);

} // namespace Alarmud
#endif // __OBJ_VALUE_HPP
