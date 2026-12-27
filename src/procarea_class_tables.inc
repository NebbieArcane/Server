/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/* Tabelle classe mob procarea: 10 classi PG (no stregone) + none solo corridoio. */
#ifndef __PROCAREA_CLASS_TABLES_INC
#define __PROCAREA_CLASS_TABLES_INC

struct ProcCorridorClassChancePct {
	int warrior;
	int cleric;
	int mage;
	int thief;
	int psi;
	int druid;
	int monk;
	int barbarian;
	int paladin;
	int ranger;
	int none;
};

struct ProcTreasureClassChancePct {
	int warrior;
	int cleric;
	int mage;
	int thief;
	int psi;
	int druid;
	int monk;
	int barbarian;
	int paladin;
	int ranger;
};

/** Corridoio: none 2-5% (piu' alto in basso); TH/PSI dalle fasce medio-basse. */
static constexpr ProcCorridorClassChancePct kProcCorridorClassByBand[PROCAREA_TEMPLATE_BANDS] = {
	{28, 18, 8, 0, 0, 9, 5, 12, 6, 9, 5}, /* band 0 */
	{28, 18, 8, 0, 0, 9, 5, 12, 6, 9, 5}, /* band 1 */
	{27, 18, 9, 0, 0, 9, 5, 12, 7, 9, 4}, /* band 2 */
	{27, 17, 9, 1, 0, 9, 5, 12, 7, 9, 4}, /* band 3 */
	{24, 16, 9, 3, 1, 10, 6, 11, 7, 9, 4}, /* band 4 */
	{24, 16, 9, 3, 1, 10, 6, 11, 7, 9, 4}, /* band 5 */
	{21, 16, 10, 4, 2, 10, 6, 11, 7, 9, 4}, /* band 6 */
	{21, 16, 10, 4, 2, 10, 6, 11, 7, 9, 4}, /* band 7 */
	{20, 15, 11, 4, 2, 10, 7, 10, 8, 9, 4}, /* band 8 */
	{19, 15, 11, 4, 2, 10, 7, 10, 8, 10, 4}, /* band 9 */
	{20, 15, 11, 4, 2, 10, 7, 10, 8, 10, 3}, /* band 10 */
	{19, 15, 11, 4, 2, 10, 7, 10, 8, 11, 3}, /* band 11 */
	{17, 14, 12, 5, 3, 11, 7, 9, 8, 11, 3}, /* band 12 */
	{17, 14, 12, 5, 3, 11, 7, 9, 8, 11, 3}, /* band 13 */
	{16, 14, 13, 5, 3, 11, 8, 9, 9, 10, 2}, /* band 14 */
	{16, 14, 13, 5, 3, 11, 8, 9, 9, 10, 2}, /* band 15 */
	{14, 13, 13, 6, 4, 12, 8, 8, 9, 11, 2}, /* band 16 */
	{14, 13, 13, 6, 4, 12, 8, 8, 9, 11, 2}, /* band 17 */
	{12, 13, 13, 6, 4, 12, 8, 8, 10, 12, 2}, /* band 18 */
	{12, 13, 13, 6, 4, 12, 8, 8, 10, 12, 2}, /* band 19 */
};

/** Tesoro: sempre una classe; TH leggermente piu' frequente del corridoio. */
static constexpr ProcTreasureClassChancePct kProcTreasureClassByBand[PROCAREA_TEMPLATE_BANDS] = {
	{26, 19, 9, 0, 0, 10, 6, 13, 7, 10}, /* band 0 */
	{26, 19, 9, 0, 0, 10, 6, 13, 7, 10}, /* band 1 */
	{28, 18, 9, 0, 0, 10, 6, 12, 7, 10}, /* band 2 */
	{26, 18, 9, 2, 0, 10, 6, 12, 7, 10}, /* band 3 */
	{25, 17, 9, 4, 1, 10, 6, 11, 7, 10}, /* band 4 */
	{25, 17, 9, 4, 1, 10, 6, 11, 7, 10}, /* band 5 */
	{22, 16, 10, 5, 2, 10, 6, 11, 7, 11}, /* band 6 */
	{22, 16, 10, 5, 2, 10, 6, 11, 7, 11}, /* band 7 */
	{21, 15, 11, 5, 2, 10, 7, 10, 8, 11}, /* band 8 */
	{21, 15, 11, 5, 2, 10, 7, 10, 8, 11}, /* band 9 */
	{21, 15, 11, 5, 2, 10, 7, 10, 8, 11}, /* band 10 */
	{21, 15, 11, 5, 2, 10, 7, 10, 8, 11}, /* band 11 */
	{19, 14, 12, 6, 3, 11, 7, 9, 8, 11}, /* band 12 */
	{19, 14, 12, 6, 3, 11, 7, 9, 8, 11}, /* band 13 */
	{17, 14, 13, 6, 3, 11, 8, 9, 9, 10}, /* band 14 */
	{17, 14, 13, 6, 3, 11, 8, 9, 9, 10}, /* band 15 */
	{15, 13, 13, 7, 4, 12, 8, 8, 9, 11}, /* band 16 */
	{15, 13, 13, 7, 4, 12, 8, 8, 9, 11}, /* band 17 */
	{13, 13, 13, 7, 4, 12, 8, 8, 10, 12}, /* band 18 */
	{13, 13, 13, 7, 4, 12, 8, 8, 10, 12}, /* band 19 */
};

[[nodiscard]] constexpr int procarea_corridor_class_sum(const ProcCorridorClassChancePct& row) {
	return row.warrior + row.cleric + row.mage + row.thief + row.psi + row.druid +
	       row.monk + row.barbarian + row.paladin + row.ranger + row.none;
}

[[nodiscard]] constexpr int procarea_treasure_class_sum(const ProcTreasureClassChancePct& row) {
	return row.warrior + row.cleric + row.mage + row.thief + row.psi + row.druid +
	       row.monk + row.barbarian + row.paladin + row.ranger;
}

/** Boss: prevalentemente CL/MU; MuCleric e' un bucket a se'. */
enum class ProcBossRollClass : int {
	MuCleric = 0,
	Cleric,
	Mage,
	Warrior,
	Thief,
	Psi,
	Druid,
	Monk,
	Barbarian,
	Paladin,
	Ranger,
	Count,
};

static constexpr int kProcBossClassWeights[static_cast<int>(ProcBossRollClass::Count)] = {
	30, /* MuCleric */
	10, /* Cleric */
	12, /* Mage */
	8,  /* Warrior */
	5,  /* Thief */
	6,  /* Psi */
	7,  /* Druid */
	4,  /* Monk */
	7,  /* Barbarian */
	5,  /* Paladin */
	6,  /* Ranger */
};

#endif /* __PROCAREA_CLASS_TABLES_INC */
