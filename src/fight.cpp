/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*AlarMUD */
/* $Id: fight.c,v 2.0 2002/03/24 19:46:06 Thunder Exp $ */
/***************************  System  include ************************************/
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cassert>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <map>
#include <utility>
#include <cstdint>
#include <limits>
#include <optional>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utility.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "fight.hpp"
#include "spec_procs3.hpp"  // EndQuest, QuestIsCompleted (fallimento quest su morte)
#include "combat_view.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.off.hpp"
#include "act.other.hpp"
#include "clan_symbol.hpp"
#include "character_item_loss.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "magic.hpp"
#include "magicutils.hpp"
#include "mobact.hpp"
#include "opinion.hpp"
#include "phase_boss.hpp"
#include "reception.hpp"
#include "regen.hpp"
#include "procarea.hpp"
#include "procarea_exp.hpp"
#include "spec_mount_olymp.hpp"
#include "spell_parser.hpp"
#include "toon_migration.hpp"
#include "mud_color.hpp"
#include "spec_antro_leviatano.hpp"

namespace Alarmud {

/* File modificato da GAIA nel 7/2000 per aggiungere la locazione
   negli oggetti DamageResult. Inoltre implementato il comando
   PARRY e la dipendenza del danno dalla locazione colpita.
   Per trovare le zone modificate cercare la keyword Gaia */


#define DUAL_WIELD(ch) (ch->equipment[WIELD] && ch->equipment[HOLD] && ITEM_TYPE(ch->equipment[WIELD])==ITEM_WEAPON && 			ITEM_TYPE(ch->equipment[HOLD])==ITEM_WEAPON)
#define GET_GRP_LEVEL(ch) (GetMaxLevel(ch)+(GetSecMaxLev(ch)/2)+  (GetThirdMaxLev(ch)/3))
/* Structures */


struct char_data* combat_list = 0;   /* head of l-list of fighting chars    */
struct char_data* missile_list = 0;   /* head of l-list of fighting chars    */
struct char_data* combat_next_dude = 0; /* Next dude global trick           */
struct char_data* missile_next_dude = 0; /* Next dude global trick           */
char PeacefulWorks = 1;  /* set in @set */
char DestroyedItems;  /* set in MakeScraps */

static void unlink_from_combat_list(char_data* ch);

/* Condizioni condivise da damage()/hit() e dai pre-controlli delle skill: non devono divergere. */
namespace {
[[nodiscard]] bool room_blocks_violence(char_data* ch, int type) {
	if(!PeacefulWorks || ch == nullptr) {
		return false;
	}
	const room_data* rp = real_roomp(ch->in_room);
	return rp != nullptr && IS_SET(rp->room_flags, PEACEFUL) &&
		   type != SPELL_POISON && type != SPELL_HEAT_STUFF && type != TYPE_SUFFERING;
}

/* Danno nel tempo (veleno, equipaggiamento arroventato, sofferenza): il
 * tick con 0 punti non e' un colpo mancato e non stampa nulla. */
[[nodiscard]] bool damage_over_time_type(int type) {
	return type == SPELL_POISON || type == SPELL_HEAT_STUFF || type == TYPE_SUFFERING;
}

/* Frase di myst.dam utilizzabile: le voci segnaposto ("***suffer miss
 * room.", "***Suffer god Char..") non vanno mai mostrate ai giocatori. */
[[nodiscard]] bool dam_text_usable(const char* text) {
	if(text == nullptr) {
		return false;
	}
	const std::string_view view(text);
	return !view.empty() && view.compare(0, 3, "***") != 0;
}

/* ACT_IMMORTAL, oppure gia' uscito di scena e in attesa di estrazione. */
[[nodiscard]] bool mob_untouchable(char_data* v) {
	return IS_NPC(v) && (IS_SET(v->specials.act, ACT_IMMORTAL) || char_pending_extract(v));
}

[[nodiscard]] bool pk_blocked([[maybe_unused]] char_data* ch, [[maybe_unused]] char_data* v) {
#if PREVENT_PKILL
	return !IS_IMMORTAL(real_pc(ch)) && ch != v && !CanFightEachOther(ch, v);
#else
	return false;
#endif
}

[[nodiscard]] bool fight_forbidden(char_data* a, char_data* b) {
	return (a != nullptr && mob_untouchable(a)) || (b != nullptr && mob_untouchable(b));
}

/* Tutti i messaggi di rifiuto/fallimento in un solo posto. $b = genere di ch, $B = genere della vittima. */
struct DenyLines {
	const char* to_char;
	const char* to_vict;
	const char* to_room;
};
using DenyPool = std::array<DenyLines, 3>;

template <typename Pool>
[[nodiscard]] const typename Pool::value_type& pick(const Pool& pool) {
	return pool[static_cast<std::size_t>(number(0, static_cast<int>(pool.size()) - 1))];
}

constexpr std::array<const char*, 4> kImmortalMobRefusal{{
	"$N e' fuori dalla portata di qualsiasi colpo: lascia perdere.",
	"$N ride di fronte al tuo attacco: lascia perdere.",
	"$N nemmeno si accorge del tuo tentativo.",
	"$N ti guarda con aria di sufficienza: non e' roba per te.",
}};
constexpr std::array<const char*, 3> kAreaSkipped{{
	"Qualcuno qui non fa una piega: la tua mossa gli scivola addosso.",
	"Non tutti qui sono alla tua portata: qualcuno resta del tutto illeso.",
	"Alcuni dei presenti non si accorgono nemmeno di quello che hai fatto.",
}};
constexpr std::array<const char*, 2> kAreaNoTarget{{
	"Non c'e' nessuno qui che tu possa davvero colpire.",
	"Ti guardi in giro, ma qui non c'e' nessuno alla tua portata.",
}};
/* Mortale contro pg immortale, per i chiamanti senza ramo fail/sit/lag. */
constexpr std::array<DenyLines, 4> kImmortalPcDenied{{
	{"Il tuo attacco verso $N non ha alcun effetto: e' ben oltre la tua portata.",
	 "$n prova ad attaccarti, ma non ha alcun effetto.",
	 "$n prova ad attaccare $N, senza alcun effetto."},
	{"$N ride di fronte al tuo attacco: lascia perdere.",
	 "Ridi di fronte all'attacco di $n.",
	 "$N ride di fronte all'attacco di $n."},
	{"$N nemmeno si accorge del tuo tentativo.",
	 "$n tenta qualcosa contro di te, ma nemmeno ci fai caso.",
	 "$n tenta di attaccare $N, che nemmeno se ne accorge."},
	{"$N ti guarda con sufficienza: non e' roba per te.",
	 "Guardi $n con sufficienza: non e' roba per l$b.",
	 "$N guarda $n con sufficienza e $n rinuncia."},
}};

constexpr DenyPool kBash{{
	{"$N si sposta appena di lato e tu finisci lung$b per terra.",
	 "$n si lancia contro di te, ma ti scansi e finisce lung$b per terra.",
	 "$n si lancia contro $N, che si scansa: $n finisce lung$b per terra."},
	{"Carichi $N con tutto il peso, ma e' come sbattere contro una montagna: ti ritrovi a terra.",
	 "$n ti carica e rimbalza indietro come una palla di stracci.",
	 "$n carica $N e rimbalza indietro, finendo a terra."},
	{"$N alza un dito e il tuo slancio si spegne: cadi sedut$b come un sacco di patate.",
	 "Con un dito fermi la carica di $n, che cade sedut$b.",
	 "$N ferma la carica di $n con un dito, e $n cade sedut$b."},
}};
constexpr DenyPool kBackstab{{
	{"$N si gira un attimo prima del colpo e ti guarda divertit$B: niente da fare.",
	 "Ti accorgi che $n prova a colpirti alle spalle e lo eviti senza sforzo.",
	 "$N evita senza fatica l'attacco alla schiena di $n."},
	{"La tua lama trova solo aria: $N e' gia' da un'altra parte.",
	 "$n prova a pugnalarti alle spalle, ma ti sposti con calma.",
	 "$n affonda la lama nel vuoto alle spalle di $N."},
	{"$N ti afferra il polso prima ancora che tu possa colpire, poi ti lascia andare con un sorrisetto.",
	 "Blocchi il polso di $n prima che ti pugnali, poi l$b lasci andare.",
	 "$N blocca il polso di $n a meta' pugnalata e l$b lascia andare con un sorrisetto."},
}};
constexpr DenyPool kDisarm{{
	{"Allunghi la mano verso l'arma di $N, ma ti fa lo sgambetto e finisci col sedere per terra.",
	 "$n prova a disarmarti: un colpetto di piede e finisce sedut$b per terra.",
	 "$n tenta di disarmare $N, ma si ritrova sedut$b per terra senza capire come."},
	{"Provi a strappare l'arma a $N, ma la presa non cede e tu perdi l'equilibrio.",
	 "$n tira la tua arma come un bambino capriccioso e finisce a terra.",
	 "$n prova a strappare l'arma a $N e perde l'equilibrio."},
	{"$N ruota il polso e la tua mossa si trasforma in una capriola goffa.",
	 "Una rotazione del polso e $n fa una capriola goffa fino al pavimento.",
	 "$n tenta di disarmare $N e finisce in una capriola goffa."},
}};
constexpr DenyPool kKick{{
	{"Tiri un calcio a $N, che ti afferra la gamba e ti manda col sedere per terra.",
	 "$n prova a prenderti a calci: blocchi la gamba e finisce sedut$b per terra.",
	 "$n tira un calcio a $N, che blocca la gamba: $n finisce sedut$b per terra."},
	{"Il tuo calcio colpisce $N come se fosse un muro: ti fa un male cane e cadi.",
	 "$n ti calcia e rimbalza via zoppicando, fino a sedersi per terra.",
	 "$n calcia $N, rimbalza indietro e cade sedut$b."},
	{"$N fa un passo indietro e il tuo calcio va a vuoto: finisci gambe all'aria.",
	 "Fai un passo indietro e $n scalcia l'aria, finendo gambe all'aria.",
	 "$n scalcia l'aria davanti a $N e finisce gambe all'aria."},
}};
constexpr DenyPool kSpringLeap{{
	{"Scatti da terra verso $N, ma si sposta e ricadi pesantemente sul sedere.",
	 "$n scatta da terra verso di te: ti scansi e ricade sedut$b per terra.",
	 "$n scatta da terra verso $N, che si scansa: $n ricade sedut$b per terra."},
	{"Il tuo balzo si ferma a mezz'aria: $N ti guarda e tu ricadi come una pera cotta.",
	 "$n balza verso di te e ricade come una pera cotta.",
	 "$n balza verso $N e ricade come una pera cotta."},
	{"Salti verso $N, ma ti ritrovi di nuovo a terra senza nemmeno averl$B sfiorat$B.",
	 "$n salta verso di te e torna giu' senza nemmeno sfiorarti.",
	 "$n salta verso $N e torna a terra senza nemmeno sfiorarl$B."},
}};
constexpr DenyPool kQuiveringPalm{{
	{"La vibrazione si spegne inefficace contro $N.",
	 "$n ti sfiora con un palmo che vibra, ma non senti nulla.",
	 "$n sfiora $N con un palmo vibrante, senza alcun effetto."},
	{"Appoggi il palmo su $N e senti la vibrazione tornarti indietro nel braccio.",
	 "$n ti appoggia un palmo addosso: un leggero solletico, niente di piu'.",
	 "$n appoggia un palmo su $N, che nemmeno se ne accorge."},
	{"$N ti scosta la mano come si fa con una mosca.",
	 "Scosti la mano di $n come si fa con una mosca.",
	 "$N scosta la mano di $n come si fa con una mosca."},
}};
constexpr DenyPool kRescue{{
	{"Provi a metterti in mezzo, ma $N ti scansa senza nemmeno guardarti.",
	 "$n prova a mettersi in mezzo: l$b scansi senza nemmeno guardarl$b.",
	 "$n prova a mettersi in mezzo, ma $N l$b scansa senza nemmeno guardarl$b."},
	{"Ti lanci davanti a $N, che ti sposta di lato con una mano.",
	 "$n ti si para davanti: l$b sposti di lato con una mano.",
	 "$n si para davanti a $N e viene spostat$b di lato con una mano."},
	{"$N ti lancia un'occhiata e ti passa la voglia di fare l'eroe.",
	 "Lanci un'occhiata a $n e la sua voglia di fare l'eroe svanisce all'istante.",
	 "$N lancia un'occhiata a $n, che rinuncia a fare l'eroe."},
}};
constexpr DenyPool kRanged{{
	{"$N afferra al volo il tuo colpo e te lo rimanda con un sorrisetto.",
	 "Afferri al volo il colpo di $n e glielo rimandi indietro.",
	 "$N afferra al volo il colpo di $n e glielo rimanda."},
	{"Il tuo colpo devia all'ultimo istante e manca $N di un palmo.",
	 "Il colpo di $n devia all'ultimo istante, lontano da te.",
	 "Il colpo di $n verso $N devia all'ultimo istante."},
	{"Prendi la mira su $N, ma non ti toglie gli occhi di dosso: abbassi l'arma.",
	 "$n ti prende di mira, poi incrocia il tuo sguardo e abbassa l'arma.",
	 "$n prende di mira $N, poi abbassa l'arma di colpo."},
}};
constexpr DenyPool kBerserk{{
	{"La furia ti monta dentro, ma davanti a $N si spegne subito.",
	 "$n prova ad andare in berserk davanti a te, poi si calma di colpo.",
	 "$n ringhia contro $N, poi si calma di colpo."},
	{"Digrigni i denti, ma lo sguardo di $N ti fa passare la rabbia.",
	 "$n digrigna i denti contro di te, poi abbassa lo sguardo.",
	 "$n digrigna i denti contro $N, poi abbassa lo sguardo."},
	{"Cerchi la frenesia, ma davanti a $N trovi solo un gran senso di ridicolo.",
	 "$n sbuffa e ringhia contro di te, ma non combina niente.",
	 "$n sbuffa e ringhia contro $N senza combinare niente."},
}};
constexpr DenyPool kFinger{{
	{"Punti agli occhi di $N, ma ti prende il dito e ti fa sedere per terra.",
	 "$n prova ad accecarti: una torsione del dito e finisce sedut$b per terra.",
	 "$n prova ad accecare $N e finisce sedut$b per terra."},
	{"Le tue dita si fermano a un soffio dagli occhi di $N, che ti spinge giu' con un buffetto.",
	 "Fermi le dita di $n a un soffio dai tuoi occhi e l$b spingi giu' con un buffetto.",
	 "$N ferma le dita di $n e l$b spinge a terra con un buffetto."},
	{"$N sbatte le palpebre e tu, chissa' come, ti ritrovi sedut$b per terra.",
	 "Sbatti le palpebre e $n, chissa' come, si ritrova sedut$b per terra.",
	 "$N sbatte le palpebre e $n si ritrova sedut$b per terra."},
}};
constexpr DenyPool kPsionicBlast{{
	{"La tua mente urta contro quella di $N e torna indietro come uno schiaffo.",
	 "Senti $n frugarti in testa: l$b respingi senza fatica.",
	 "$n fissa $N con intensita', poi si massaggia le tempie."},
	{"Lanci il tuo colpo psionico, ma la mente di $N e' un muro liscio.",
	 "Il colpo psionico di $n ti scivola addosso come pioggia.",
	 "$n concentra il pensiero su $N, ma non succede nulla."},
	{"Per un istante vedi la mente di $N: e' troppo grande, e ti gira la testa.",
	 "$n sbircia nella tua mente e ne esce con un gran mal di testa.",
	 "$n barcolla dopo aver fissato $N."},
}};
constexpr DenyPool kHypnosis{{
	{"Fissi $N negli occhi, ma e' il tuo sguardo a cedere.",
	 "$n prova a ipnotizzarti: ricambi lo sguardo e abbassa gli occhi.",
	 "$n prova a ipnotizzare $N, ma abbassa gli occhi per prim$b."},
	{"Muovi le mani davanti a $N, che sbadiglia annoiat$B.",
	 "$n agita le mani davanti a te: sbadigli.",
	 "$n agita le mani davanti a $N, che sbadiglia annoiat$B."},
	{"La tua voce suadente si perde nel vuoto: $N non ti degna di attenzione.",
	 "$n ti sussurra qualcosa di strano: l$b ignori.",
	 "$n sussurra qualcosa a $N, che l$b ignora del tutto."},
}};
constexpr DenyPool kHolyWarcry{{
	{"Il tuo grido di guerra si spegne davanti a $N, che nemmeno ti degna di uno sguardo.",
	 "$n ti lancia contro un grido di guerra: non fai una piega.",
	 "$n lancia un grido di guerra contro $N, che non fa una piega."},
	{"Urli a pieni polmoni contro $N, ma ne esce un pigolio.",
	 "$n ti urla contro e ne esce un pigolio.",
	 "$n urla contro $N e ne esce un pigolio."},
	{"$N si porta un dito alle labbra e il tuo grido ti muore in gola.",
	 "Ti porti un dito alle labbra e $n ammutolisce all'istante.",
	 "$N si porta un dito alle labbra e $n ammutolisce all'istante."},
}};
constexpr DenyPool kSteal{{
	{"Allunghi le dita verso $N, ma ti ritrovi la mano stretta nella sua: meglio lasciar perdere.",
	 "Becchi $n con le mani nelle tue tasche e gliele stringi un attimo.",
	 "$N becca $n con le mani nelle sue tasche."},
	{"Frughi nelle tasche di $N e ci trovi solo un biglietto: 'Bel tentativo.'",
	 "$n ti fruga nelle tasche e trova il tuo biglietto di avvertimento.",
	 "$n fruga nelle tasche di $N con aria delusa."},
	{"$N si volta proprio mentre allunghi la mano: fai finta di niente.",
	 "Ti volti e sorprendi $n con la mano tesa verso di te.",
	 "$N si volta e sorprende $n con la mano tesa."},
}};

[[nodiscard]] const DenyPool& immortal_pc_pool(ImmortalPcSkill skill) {
	switch(skill) {
	case ImmortalPcSkill::Bash: return kBash;
	case ImmortalPcSkill::Backstab: return kBackstab;
	case ImmortalPcSkill::Disarm: return kDisarm;
	case ImmortalPcSkill::Kick: return kKick;
	case ImmortalPcSkill::SpringLeap: return kSpringLeap;
	case ImmortalPcSkill::QuiveringPalm: return kQuiveringPalm;
	case ImmortalPcSkill::Rescue: return kRescue;
	case ImmortalPcSkill::Ranged: return kRanged;
	case ImmortalPcSkill::Berserk: return kBerserk;
	case ImmortalPcSkill::Finger: return kFinger;
	case ImmortalPcSkill::PsionicBlast: return kPsionicBlast;
	case ImmortalPcSkill::Hypnosis: return kHypnosis;
	case ImmortalPcSkill::HolyWarcry: return kHolyWarcry;
	case ImmortalPcSkill::Steal: return kSteal;
	}
	return kBash;
}
} // namespace

bool victim_is_immortal_pc(char_data* v) {
	if(v == nullptr) {
		return false;
	}
	char_data* const pc = real_pc(v);
	return IS_PC(pc) && GetMaxLevel(pc) > MAX_MORT;
}

bool is_untouchable_mob(char_data* v) {
	return v != nullptr && mob_untouchable(v);
}

void immortal_mob_refusal(char_data* ch, char_data* victim) {
	act(pick(kImmortalMobRefusal), FALSE, ch, nullptr, victim, TO_CHAR);
}

void immortal_pc_fail_messages(char_data* ch, char_data* victim, ImmortalPcSkill skill) {
	const DenyLines& l = pick(immortal_pc_pool(skill));
	act(l.to_char, FALSE, ch, nullptr, victim, TO_CHAR);
	act(l.to_vict, FALSE, ch, nullptr, victim, TO_VICT);
	act(l.to_room, FALSE, ch, nullptr, victim, TO_NOTVICT);
}

bool area_target_untouchable(char_data* ch, char_data* v) {
	return ch != nullptr && v != nullptr && v != ch && v->in_room == ch->in_room &&
		   (mob_untouchable(v) || victim_is_immortal_pc(v));
}

/* Nome italiano degli incantesimi di danno, con genere e numero per
 * accordare articoli e verbi nei messaggi. Se manca, si usa
 * "incantesimo <nome inglese>". */
struct SpellNameIt {
	const char* nome;
	bool femminile;
	bool plurale;
};

static SpellNameIt spell_name_it(int type) {
	switch(type) {
	case SPELL_ACID_BLAST:       return {"scarica acida", true, false};
	case SPELL_ACID_BREATH:      return {"soffio acido", false, false};
	case SPELL_BURNING_HANDS:    return {"mani di fuoco", true, true};
	case SPELL_CALL_LIGHTNING:   return {"richiamo del fulmine", false, false};
	case SPELL_CAUSE_CRITICAL:   return {"ferita critica", true, false};
	case SPELL_CAUSE_LIGHT:      return {"ferita leggera", true, false};
	case SPELL_CAUSE_SERIOUS:    return {"ferita grave", true, false};
	case SPELL_CURE_CRITIC:      return {"tocco poderoso", false, false};
	case SPELL_CURE_LIGHT:       return {"tocco leggero", false, false};
	case SPELL_CURE_SERIOUS:     return {"tocco", false, false};
	case SPELL_HEAL:             return {"luce intensa", true, false};
	case SPELL_MINOR_HEAL:       return {"luce", true, false};
	case SPELL_CHAIN_LIGHTNING:  return {"fulmini a catena", false, true};
	case SPELL_CHILL_TOUCH:      return {"tocco gelido", false, false};
	case SPELL_COLOUR_SPRAY:     return {"raggio multicolore", false, false};
	case SPELL_CONE_OF_COLD:     return {"cono di freddo", false, false};
	case SPELL_DISINTEGRATE:     return {"raggio disintegrante", false, false};
	case SPELL_EARTHQUAKE:       return {"terremoto", false, false};
	case SPELL_ENERGY_DRAIN:     return {"prosciugamento vitale", false, false};
	case SPELL_FIREBALL:         return {"palla di fuoco", true, false};
	case SPELL_FIRESTORM:        return {"tempesta di fuoco", true, false};
	case SPELL_FIRE_BREATH:      return {"soffio di fiamma", false, false};
	case SPELL_FLAMESTRIKE:      return {"colonna di fiamme", true, false};
	case SPELL_FROST_BREATH:     return {"soffio di gelo", false, false};
	case SPELL_GAS_BREATH:       return {"soffio velenoso", false, false};
	case SPELL_GEYSER:           return {"getto bollente", false, false};
	case SPELL_GREEN_SLIME:      return {"melma verde", true, false};
	case SPELL_HARM:             return {"ferita devastante", true, false};
	case SPELL_HOLY_WORD:        return {"parola sacra", true, false};
	case SPELL_ICE_STORM:        return {"tempesta di ghiaccio", true, false};
	case SPELL_INCENDIARY_CLOUD: return {"nube di fuoco", true, false};
	case SPELL_LIGHTNING_BOLT:   return {"fulmine", false, false};
	case SPELL_LIGHTNING_BREATH: return {"soffio elettrico", false, false};
	case SPELL_MAGIC_MISSILE:    return {"dardo magico", false, false};
	case SPELL_METEOR_SWARM:     return {"sciame di meteore", false, false};
	case SPELL_MINOR_HARM:       return {"ferita lacerante", true, false};
	case SPELL_POISON:           return {"veleno", false, false};
	case SPELL_PRISMATIC_SPRAY:  return {"getto prismatico", false, false};
	case SPELL_PWORD_KILL:       return {"parola della morte", true, false};
	case SPELL_SHOCKING_GRASP:   return {"stretta folgorante", true, false};
	case SPELL_SUNRAY:           return {"raggio solare", false, false};
	case SPELL_UNHOLY_WORD:      return {"parola empia", true, false};
	default:                     return {nullptr, false, false};
	}
}

/* Articolo davanti al nome: "lo" per s impura, z, x, y, gn, ps, pn. */
static bool vuole_lo(const char* n) {
	const auto c0 = static_cast<unsigned char>(n[0]);
	const auto c1 = static_cast<unsigned char>(n[0] != '\0' ? n[1] : '\0');
	if(c0 == 'z' || c0 == 'x' || c0 == 'y') {
		return true;
	}
	if(c0 == 's' && c1 != '\0' && std::strchr("aeiou", c1) == nullptr) {
		return true;
	}
	return (c0 == 'g' && c1 == 'n') || (c0 == 'p' && (c1 == 's' || c1 == 'n'));
}

static bool inizia_vocale(const char* n) {
	return n[0] != '\0' && std::strchr("aeiou", n[0]) != nullptr;
}

/* "la palla di fuoco", "l'arroventamento", "lo sciame di meteore", "i fulmini a catena" */
static std::string con_articolo(const SpellNameIt& sn) {
	const char* art;
	if(sn.plurale) {
		art = sn.femminile ? "le " : ((inizia_vocale(sn.nome) || vuole_lo(sn.nome)) ? "gli " : "i ");
	}
	else if(inizia_vocale(sn.nome)) {
		art = "l'";
	}
	else {
		art = sn.femminile ? "la " : (vuole_lo(sn.nome) ? "lo " : "il ");
	}
	return std::string(art) + sn.nome;
}

/* "la tua palla di fuoco", "i tuoi fulmini a catena" */
static std::string con_tuo(const SpellNameIt& sn) {
	const char* tuo = sn.plurale ? (sn.femminile ? "le tue " : "i tuoi ")
								 : (sn.femminile ? "la tua " : "il tuo ");
	return std::string(tuo) + sn.nome;
}

static std::string maiuscola(std::string s) {
	if(!s.empty()) {
		s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
	}
	return s;
}

/* Globo anti-magia: lo attraversa solo un personaggio (non mob) di livello
 * MAESTRO_DEGLI_DEI o piu', come in spell_dispel_magic. Se polimorfato conta
 * il personaggio originale. */
bool anti_magic_bypass(char_data* caster) {
	if(caster == nullptr) {
		return false;
	}
	char_data* const real = real_pc(caster);
	return !IS_NPC(real) && GetMaxLevel(real) >= MAESTRO_DEGLI_DEI;
}

bool anti_magic_shields(char_data* caster, char_data* target) {
	return target != nullptr && affected_by_spell(target, SPELL_ANTI_MAGIC_SHELL) &&
		   !anti_magic_bypass(caster);
}

bool npc_ai_caster(char_data* ch) {
	return ch != nullptr && IS_NPC(ch) && ch->desc == nullptr;
}

/* Solo il globo del mob stesso: quello del bersaglio il mob non lo conosce. */
bool npc_own_anti_magic(char_data* ch) {
	return npc_ai_caster(ch) && anti_magic_shields(ch, ch);
}

bool blocked_by_anti_magic(char_data* ch, char_data* victim, int spl) {
	if(ch == nullptr) {
		return false;
	}
	/* mob IA col suo globo: bloccato in silenzio, altrimenti il messaggio si ripete a ogni round */
	if(npc_own_anti_magic(ch)) {
		return true;
	}
	/* con il nome italiano (incantesimi di danno) "La palla di fuoco di $n svanisce...",
	 * altrimenti il generico "L'incantesimo di $n svanisce..." */
	const SpellNameIt sn = spell_name_it(spl);
	const std::string tuo = (sn.nome != nullptr) ? maiuscola(con_tuo(sn)) : "Il tuo incantesimo";
	const std::string art = (sn.nome != nullptr) ? maiuscola(con_articolo(sn)) : "L'incantesimo";
	const std::string svanisce = sn.plurale ? " svaniscono" : " svanisce";
	if(anti_magic_shields(ch, ch)) {
		act((tuo + svanisce + " contro il tuo stesso globo $c0012anti-magia$c0007!").c_str(),
			FALSE, ch, nullptr, nullptr, TO_CHAR);
		act((art + " di $n" + svanisce + " contro il suo stesso globo $c0012anti-magia$c0007.").c_str(),
			FALSE, ch, nullptr, nullptr, TO_ROOM);
		return true;
	}
	if(victim != nullptr && victim != ch && anti_magic_shields(ch, victim)) {
		act((tuo + svanisce + " contro il globo $c0012anti-magia$c0007 di $N!").c_str(),
			FALSE, ch, nullptr, victim, TO_CHAR);
		act((art + " di $n" + svanisce + " contro il tuo globo $c0012anti-magia$c0007!").c_str(),
			FALSE, ch, nullptr, victim, TO_VICT);
		act((art + " di $n" + svanisce + " contro il globo $c0012anti-magia$c0007 di $N.").c_str(),
			FALSE, ch, nullptr, victim, TO_NOTVICT);
		return true;
	}
	return false;
}

bool area_spell_untouchable(char_data* ch, char_data* v) {
	return area_target_untouchable(ch, v) ||
		   (ch != nullptr && v != nullptr && v != ch && v->in_room == ch->in_room &&
			anti_magic_shields(ch, v));
}

char_data* skip_anti_magic(char_data* ch, char_data* v) {
	while(v != nullptr && v != ch && anti_magic_shields(ch, v)) {
		v = v->next_in_room;
	}
	return v;
}

/* Immortale/intoccabile "percepibile": altrimenti kAreaSkipped rivelerebbe
 * chi e' invisibile o in stealth nella stanza. */
[[nodiscard]] static bool area_skip_noticeable(char_data* ch, char_data* v) {
	if(ch == nullptr || v == nullptr || v == ch) {
		return false;
	}
	if(!CAN_SEE(ch, v)) {
		return false;
	}
	char_data* const pc = real_pc(v);
	if(pc != nullptr && IS_PC(pc) && IS_SET(pc->specials.act, PLR_STEALTH)) {
		return false;
	}
	return true;
}

void area_skip_notice(char_data* ch, bool skipped) {
	if(!skipped || ch == nullptr) {
		return;
	}
	room_data* const rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return;
	}
	/* skipped dice che l'effetto ha saltato qualcuno; l'avviso parte solo se
	 * resta in stanza almeno un saltato che il caster puo' percepire. */
	for(char_data* u = rp->people; u != nullptr; u = u->next_in_room) {
		if(!area_spell_untouchable(ch, u)) {
			continue;
		}
		if(area_skip_noticeable(ch, u)) {
			act(pick(kAreaSkipped), FALSE, ch, nullptr, nullptr, TO_CHAR);
			return;
		}
	}
}

void area_no_target_notice(char_data* ch) {
	if(ch != nullptr) {
		act(pick(kAreaNoTarget), FALSE, ch, nullptr, nullptr, TO_CHAR);
	}
}

void staff_skip_notice(char_data* ch, bool skip_group) {
	if(ch == nullptr || real_roomp(ch->in_room) == nullptr) {
		return;
	}
	bool skipped = false;
	for(char_data* u = real_roomp(ch->in_room)->people; u != nullptr; u = u->next_in_room) {
		if(skip_group && in_group(ch, u)) {
			continue;
		}
		if(area_spell_untouchable(ch, u) && area_skip_noticeable(ch, u)) {
			skipped = true;
			break;
		}
	}
	area_skip_notice(ch, skipped);
}

/* true se p e' ancora nella lista della stanza: confronta solo i puntatori,
 * quindi non legge memoria gia' liberata da extract_char. */
bool char_in_room_people(const char_data* p, int room) {
	const auto* rp = real_roomp(room);
	if(p == nullptr || rp == nullptr) {
		return false;
	}
	for(const char_data* u = rp->people; u != nullptr; u = u->next_in_room) {
		if(u == p) {
			return u->nMagicNumber == CHAR_VALID_MAGIC;
		}
	}
	return false;
}

std::vector<char_data*> room_people_snapshot(int room) {
	std::vector<char_data*> people;
	if(const auto* rp = real_roomp(room)) {
		for(auto* u = rp->people; u != nullptr; u = u->next_in_room) {
			people.push_back(u);
		}
	}
	return people;
}

namespace {

int g_staff_spell = TYPE_UNDEFINED;

[[nodiscard]] bool staff_spell_is_violent() {
	return g_staff_spell >= 1 && g_staff_spell < MAX_SPL_LIST &&
		   IS_SET(spell_info[g_staff_spell].targets, TAR_VIOLENT);
}

[[nodiscard]] bool staff_who_ok(char_data* ch, char_data* v, StaffTargets who, const StaffOptions& opt) {
	switch(who) {
	case StaffTargets::Hostile:
		return opt.victim_first ? !in_group(v, ch) : !in_group(ch, v);
	case StaffTargets::Group:
		return in_group(ch, v);
	case StaffTargets::Others:
		return v != ch;
	case StaffTargets::All:
		return true;
	}
	return false;
}

[[nodiscard]] bool staff_target_ok(char_data* ch, char_data* v, StaffTargets who, const StaffOptions& opt) {
	if(v != ch && anti_magic_shields(ch, v)) {
		return false;
	}
	if(opt.untouchable && area_spell_untouchable(ch, v)) {
		return false;
	}
	if(!staff_who_ok(ch, v, who, opt)) {
		return false;
	}
	/* Magie violente: stesso blocco PK/consenso/pg immortale di do_cast.
	 * Gli intoccabili con skip_untouchable sono gia' esclusi sopra, in silenzio. */
	if(staff_spell_is_violent() &&
	   (combat_denied_notify(ch, v, g_staff_spell) || immortal_pc_denied_notify(ch, v))) {
		return false;
	}
	return true;
}

} // namespace

StaffSpellScope::StaffSpellScope(int spl) noexcept : prev_(g_staff_spell) {
	g_staff_spell = spl;
}

StaffSpellScope::~StaffSpellScope() {
	g_staff_spell = prev_;
}

void staff_for_each(char_data* ch, StaffTargets who, const StaffOptions& opt,
					const std::function<void(char_data*)>& fn) {
	if(ch == nullptr || real_roomp(ch->in_room) == nullptr) {
		return;
	}
	if(opt.untouchable) {
		staff_skip_notice(ch, who == StaffTargets::Hostile); /* Blocco minimo: intoccabili saltati dal bastone */
	}
	const int room = ch->in_room;
	/* Prima la lista: la spell puo' uccidere o spostare il bersaglio. */
	for(auto* v : room_people_snapshot(room)) {
		if(!char_in_room_people(ch, room)) {
			break; /* chi usa il bastone e' morto o non e' piu' qui */
		}
		if(!char_in_room_people(v, room)) {
			continue; /* estratto o portato via (teleport, recall) */
		}
		if(staff_target_ok(ch, v, who, opt)) {
			fn(v);
		}
	}
}

/* PC reale per il consenso al dispel: in poly usa real_pc.
 * nullptr se e' un mob vero o un poly senza originale risolvibile. */
[[nodiscard]] static char_data* dispel_real_pc(char_data* ch) {
	if(ch == nullptr) {
		return nullptr;
	}
	char_data* const pc = real_pc(ch);
	if(IS_NPC(pc)) {
		return nullptr;
	}
	return pc;
}

bool dispel_consent_allows(char_data* ch, char_data* victim) {
	char_data* const caster = dispel_real_pc(ch);
	char_data* const target = dispel_real_pc(victim);
	if(caster == nullptr || target == nullptr) {
		return false;
	}
	if(GetMaxLevel(caster) >= MAESTRO_DEGLI_DEI) {
		return true;
	}
	return IS_SET(target->player.user_flags, ACCEPT_DISPEL);
}

namespace {

enum class CombatDeny { Ok, Peace, Untouchable, Pk };

[[nodiscard]] CombatDeny combat_deny_kind(char_data* ch, char_data* victim, int type) {
	if(ch == nullptr || victim == nullptr) {
		return CombatDeny::Ok;
	}
	if(room_blocks_violence(ch, type)) {
		return CombatDeny::Peace;
	}
	if(mob_untouchable(victim)) {
		return CombatDeny::Untouchable;
	}
	if(pk_blocked(ch, victim) && !victim_is_immortal_pc(victim)) {
		if(type == SPELL_DISPEL_MAGIC && dispel_consent_allows(ch, victim)) {
			return CombatDeny::Ok;
		}
		return CombatDeny::Pk;
	}
	return CombatDeny::Ok;
}

} // namespace

bool combat_is_denied(char_data* ch, char_data* victim, int type) {
	return combat_deny_kind(ch, victim, type) != CombatDeny::Ok;
}

bool combat_denied_notify(char_data* ch, char_data* victim, int type) {
	switch(combat_deny_kind(ch, victim, type)) {
	case CombatDeny::Peace:
		send_to_char("C'e' troppa pace qui per essere violenti.\n\r", ch);
		return true;
	case CombatDeny::Untouchable:
		immortal_mob_refusal(ch, victim);
		return true;
	case CombatDeny::Pk:
		if(type == SPELL_DISPEL_MAGIC) {
			act("$N non accetta che altri dissolvano le sue magie.", FALSE, ch, nullptr, victim, TO_CHAR);
		}
		else if(type > 0 && type < MAX_SPL_LIST && spell_info[type].spell_pointer) {
			act("La tua magia non puo' colpire $N.", FALSE, ch, nullptr, victim, TO_CHAR);
		}
		else {
			act("Il tuo attacco verso $N non ha effetto!", FALSE, ch, nullptr, victim, TO_CHAR);
		}
		return true;
	case CombatDeny::Ok:
		break;
	}
	return false;
}

/* Blocco minimo: pg immortale bersaglio di un mortale, per i chiamanti senza ramo fail/sit/lag. */
bool immortal_pc_denied_notify(char_data* ch, char_data* victim) {
	if(ch == nullptr || victim == nullptr || victim == ch || IS_IMMORTAL(real_pc(ch)) || !victim_is_immortal_pc(victim)) {
		return false;
	}
	const DenyLines& l = pick(kImmortalPcDenied);
	act(l.to_char, FALSE, ch, nullptr, victim, TO_CHAR);
	act(l.to_vict, FALSE, ch, nullptr, victim, TO_VICT);
	act(l.to_room, FALSE, ch, nullptr, victim, TO_NOTVICT);
	return true;
}

namespace {

inline bool char_is_valid(const char_data* ch) noexcept {
	return ch != nullptr && ch->nMagicNumber == CHAR_VALID_MAGIC;
}

inline bool combat_pulse_ended(DamageResult result) noexcept {
	return result == SubjectDead || result == VictimDead;
}

/** True if obj is still allocated but linked nowhere (limbo / "Nemmeno Dio..."). */
[[nodiscard]] bool obj_is_unplaced(const obj_data* obj) noexcept {
	return obj != nullptr
		&& obj->equipped_by == nullptr
		&& obj->carried_by == nullptr
		&& obj->in_obj == nullptr
		&& obj->in_room == NOWHERE;
}

/**
 * Re-link a weapon temporarily unequipped for dual-wield combat.
 * prefer_pos: WIELD/HOLD if free, else inventory; if ch dead, drop to fallback_room.
 * No-op if already placed. Caller must not pass an extracted (freed) obj.
 */
void reattach_or_place(char_data* ch, obj_data* obj, int prefer_pos,
					   long fallback_room) {
	if(!obj_is_unplaced(obj)) {
		return;
	}
	if(char_is_valid(ch)) {
		if(prefer_pos >= 0 && prefer_pos < MAX_WEAR
				&& ch->equipment[prefer_pos] == nullptr) {
			equip_char(ch, obj, prefer_pos);
			return;
		}
		obj_to_char(obj, ch);
		return;
	}
	if(fallback_room != NOWHERE) {
		obj_to_room(obj, fallback_room);
		return;
	}
	const char* oname = (obj->name != nullptr) ? obj->name : "?";
	mudlog(LOG_SYSERR, "reattach_or_place: orphan %s (no char/room)", oname);
}

/**
 * After owner death (SubjectDead): floating dual weapon must not reattach to the
 * menu PC (still CHAR_VALID_MAGIC) or it is purged silently on re-enter.
 * Prefer the PC corpse (already at temple if instance); never leave gear on the
 * instance floor.
 */
void place_floating_weapon_after_owner_death(char_data* ch, obj_data* obj,
											long fallback_room) {
	if(!obj_is_unplaced(obj)) {
		return;
	}

	const char* const pc_name =
		(ch != nullptr && GET_NAME(ch) != nullptr && *GET_NAME(ch) != '\0')
			? GET_NAME(ch)
			: nullptr;

	if(pc_name != nullptr) {
		for(obj_data* o = object_list; o != nullptr; o = o->next) {
			if(!IS_CORPSE(o) || o->oldfilename[0] == '\0') {
				continue;
			}
			if(str_cmp(o->oldfilename, pc_name) != 0) {
				continue;
			}
			/* Dopo il batch DEATH_CORPSE di make_corpse: log separato. */
			character_item_loss_log(ch, obj, kItemLossDeathCorpse,
								   "dual floating");
			obj_to_obj(obj, o);
			mudlog(LOG_CHECK,
				   "dual/death: floating weapon into corpse of %s", pc_name);
			return;
		}
	}

	const bool instance_room =
		fallback_room != NOWHERE && procarea_is_generated_room(fallback_room);
	if(instance_room && real_roomp(PROCAREA_DARKSTAR_TEMPLE) != nullptr) {
		character_item_loss_log(ch, obj, kItemLossDrop, "dual floating temple");
		obj_to_room(obj, PROCAREA_DARKSTAR_TEMPLE);
		mudlog(LOG_SYSERR,
			   "dual/death: no corpse for %s, floating weapon at temple",
			   pc_name != nullptr ? pc_name : "?");
		return;
	}

	character_item_loss_log(ch, obj, kItemLossDrop, "dual floating");
	reattach_or_place(nullptr, obj, -1, fallback_room);
}

/**
 * After off-hand dual swing: offhand was in WIELD, primary was floating.
 * If offhand was destroyed mid-hit, do not touch its pointer.
 * SubjectDead: primary into corpse (not menu PC, not instance floor).
 */
void restore_dual_after_offhand_hit(char_data* ch, obj_data* primary,
									obj_data* offhand, long fallback_room,
									DamageResult result) {
	if(result == SubjectDead || !char_is_valid(ch) ||
			GET_POS(ch) == POSITION_DEAD) {
		/* Offhand era in WIELD a make_corpse: gia' nel cadavere. */
		place_floating_weapon_after_owner_death(ch, primary, fallback_room);
		return;
	}
	if(ch->equipment[WIELD] == offhand) {
		unequip_char(ch, WIELD);
		reattach_or_place(ch, offhand, HOLD, fallback_room);
	}
	/* else: 2nd arma distrutta (SALVO) - non dereferenziare offhand */
	reattach_or_place(ch, primary, WIELD, fallback_room);
}

void drop_stale_opponent(char_data* ch, char_data* victim) {
	if(!char_is_valid(ch)) {
		return;
	}
	char_data* foe = ch->specials.fighting;
	if(foe == victim || (foe != nullptr && !char_is_valid(foe))) {
		unlink_from_combat_list(ch);
	}
}

} // namespace

void remap_hostility_from_to(char_data* from, char_data* to) {
	for(char_data* k = character_list; k != nullptr; k = k->next) {
		if(k == from || k == to) {
			continue;
		}
		if(k->specials.hunting == from) {
			k->specials.hunting = to;
		}
		if(Hates(k, from)) {
			RemHated(k, from);
			AddHated(k, to);
		}
		if(Fears(k, from)) {
			RemFeared(k, from);
			AddFeared(k, to);
		}
	}
}

void retarget_combat_to(char_data* pers, char_data* was_fighting,
						const std::vector<char_data*>& fighters) {
	for(char_data* f : fighters) {
		if(!char_is_valid(f) || f->specials.fighting != nullptr) {
			continue;
		}
		if(f->in_room != pers->in_room) {
			continue;
		}
		if(pers->attackers >= 6) {
			break;
		}
		set_fighting(f, pers);
	}

	if(char_is_valid(was_fighting) && pers->specials.fighting == nullptr &&
			was_fighting->in_room == pers->in_room &&
			was_fighting->attackers < 6) {
		set_fighting(pers, was_fighting);
	}
}

namespace {

/* Un-poly for death: move desc to the real PC, retarget combat/hate onto pers,
 * then free the poly body so mid-pulse NPCs never keep a dangling fighting ptr. */
char_data* unpoly_before_death(char_data* poly) {
	char_data* pers = poly->desc->original;
	char_data* was_fighting = poly->specials.fighting;
	std::vector<char_data*> fighters;

	for(char_data* f = combat_list; f != nullptr; f = f->next_fighting) {
		if(f->specials.fighting == poly && f != pers) {
			fighters.push_back(f);
		}
	}

	if(pers->in_room != NOWHERE) {
		char_from_room(pers);
	}
	char_to_room(pers, poly->in_room);
	SwitchStuff(poly, pers);
	SyncInnateAffects(pers);
	/* SwitchStuff scarica l'eq in inventario: ri-indossa il simbolo. */
	clan_symbol_enforce_single(pers);

	StopAllFightingWith(poly);
	purge_char_from_combat(poly);

	remap_hostility_from_to(poly, pers);
	retarget_combat_to(pers, was_fighting, fighters);

	poly->desc->character = pers;
	poly->desc->original = nullptr;
	pers->desc = poly->desc;
	poly->desc = nullptr;

	extract_char(poly);
	return pers;
}


/** gain_exp e quanti xp sono davvero entrati (0 se scartati: limite, immortale, tetto gilda). */
[[nodiscard]] long long gain_exp_delta(char_data* ch, int exp) {
	const long long before = static_cast<long long>(GET_EXP(ch));
	gain_exp(ch, exp);
	return static_cast<long long>(GET_EXP(ch)) - before;
}
} // namespace


/* Weapon attack texts */
struct attack_hit_type attack_hit_text[] = {
	{"colpisci",    "colpisce"  },          /*  TYPE_HIT            */
	{"randelli",    "randella"  },          /*  TYPE_BLUDGEON       */
	{"perfori",     "perfora"   },          /*  TYPE_PIERCE         */
	{"tagli",       "taglia"    },          /*  TYPE_SLASH          */
	{"frusti",      "frusta"    },          /*  TYPE_WHIP           */
	{"artigli",     "artiglia"  },          /*  TYPE_CLAW           */
	{"mordi",       "morde"     },          /*  TYPE_BITE           */
	{"pungi",       "punge"     },          /*  TYPE_STING          */
	{"frantumi",    "frantuma"  },          /*  TYPE_CRUSH          */
	{"fendi",       "fende"     },          /*  TYPE_CLEAVE         */
	{"pugnali",     "pugnala"   },          /*  TYPE_STAB           */
	{"distruggi",   "distrugge" },          /*  TYPE_SMASH          */
	{"impatti",     "impatta"   },          /*  TYPE_SMITE          */
	{"fracassi",    "fracassa"  },          /*  TYPE_BLAST          */
	{"centri",      "centra"    }           /*  type RANGE_WEAPON   */
};

/* Location of attack texts */
/* Modificate per renderle compatibili con gli indici
   dell equip indossato. I valori da 0-2 sono messi per
   aumentare la probabilita' di colpire il body
   Gaia 7/2000 */

struct attack_hit_type location_hit_text[] = {
	/* indice = slot WEAR_* che DamageStuff puo' rompere */
	{"alla mano che regge la luce", "alla mano che regge la luce" },  /* 0  WEAR_LIGHT    */
	{"sulla mano destra",       "sulla mano destra"     },  /* 1  WEAR_FINGER_R */
	{"sulla mano sinistra",     "sulla mano sinistra"   },  /* 2  WEAR_FINGER_L */
	{"sul collo",               "sul collo"             },  /* 3  WEAR_NECK_1   */
	{"sul collo",               "sul collo"             },  /* 4  WEAR_NECK_2   */
	{"sul corpo",               "sul corpo"             },  /* 5  WEAR_BODY     */
	{"alla testa",              "alla testa"            },  /* 6  WEAR_HEAD     */
	{"alla gamba",              "alla gamba"            },  /* 7  WEAR_LEGS     (lato a caso) */
	{"sul piede",               "sul piede"             },  /* 8  WEAR_FEET     (lato a caso) */
	{"sulla mano",              "sulla mano"            },  /* 9  WEAR_HANDS    (lato a caso) */
	{"sul braccio",             "sul braccio"           },  /* 10 WEAR_ARMS     (lato a caso) */
	{"sullo scudo",             "sullo scudo"           },  /* 11 WEAR_SHIELD   */
	{"sulle spalle",            "sulle spalle"          },  /* 12 WEAR_ABOUT    */
	{"alla vita",               "alla vita"             },  /* 13 WEAR_WAISTE   */
	{"sul polso destro",        "sul polso destro"      },  /* 14 WEAR_WRIST_R  */
	{"sul polso sinistro",      "sul polso sinistro"    },  /* 15 WEAR_WRIST_L  */
	{"sulla mano destra",       "sulla mano destra"     },  /* 16 WIELD         */
	{"sulla mano sinistra",     "sulla mano sinistra"   }   /* 17 HOLD          */
};

/* Locazione con lato (destra/sinistra) scelto a caso per gambe, piedi,
   mani e braccia; uguale per tutti e tre i messaggi dello stesso colpo. */
static const char* location_hit_side[4][2] = {
	{"alla gamba destra",   "alla gamba sinistra"  },  /* 7  WEAR_LEGS  */
	{"sul piede destro",    "sul piede sinistro"   },  /* 8  WEAR_FEET  */
	{"sulla mano destra",   "sulla mano sinistra"  },  /* 9  WEAR_HANDS */
	{"sul braccio destro",  "sul braccio sinistro" }   /* 10 WEAR_ARMS  */
};

static const char* LocationHitText(struct char_data* victim, int location) {
	if(location < 0 || location > 17) {
		return location_hit_text[5].singular;
	}
	/* Senza una luce equipaggiata lo slot 0 non ha senso: colpo sul corpo */
	if(location == WEAR_LIGHT && (victim == nullptr || victim->equipment[WEAR_LIGHT] == nullptr)) {
		return location_hit_text[WEAR_BODY].singular;
	}
	/* Senza scudo il colpo arriva sul braccio sinistro */
	if(location == WEAR_SHIELD && (victim == nullptr || victim->equipment[WEAR_SHIELD] == nullptr)) {
		return "sul braccio sinistro";
	}
	if(location >= 7 && location <= 10) {
		return location_hit_side[location - 7][number(0, 1)];
	}
	return location_hit_text[location].singular;
}

/* Questa routine viene tolta dal damage message
   per poter implementare piu' agilmente la gestione
   contemporanea di locazione/modifica del danno
   e scrap in modo consistente.

   Se il PG sta parando la locazione diventa lo scudo

   Viene fatto in questa routine il check per il PARRY
   il PARRY dipende dal numero dei mobs che ti attaccano
   dalla tua dexterity e dalla classe. Questo e' fatto in
   modo da evitare un abuso di parry da parte dei caster.
   In pratica il parry ad un caster non entra (quasi) mai.
   Infine messa la dipendenza dal numero di classi sempre
   per evitare che un multi MU/WA vada in  facilmente in
   parry e usi solo
   le spell per infliggere danno.

   Aggiunto che i ranger parano con la seconda arma invece che
   con lo scudo.

   Gaia (7/2000) */

int Hit_Location(struct char_data* victim) {
	int hitloc ;
	int riuscita;
	int abilita;
	int mult = 0 ;

	if(!char_is_valid(victim)) {
		return number(1, 17);
	}

	/* Check su PARRY e generate random hit location */

	if(IS_SET(victim->specials.affected_by2, AFF2_PARRY))

	{

		riuscita = number(1, 120) ; /* da 100 a 120 si sbaglia sempre */

		abilita = GetMaxLevel(victim)/8 + GET_DEX(victim) ;

		if(HasClass(victim, CLASS_WARRIOR) || HasClass(victim, CLASS_PALADIN)
				|| HasClass(victim, CLASS_RANGER)) {
			mult = 5;
		}
		else if(HasClass(victim, CLASS_BARBARIAN)) {
			mult = 4;
		}
		else if(HasClass(victim, CLASS_DRUID) || HasClass(victim, CLASS_MONK)) {
			mult = 3;
		}
		else if(HasClass(victim, CLASS_PSI) || HasClass(victim, CLASS_CLERIC)) {
			mult = 2;
		}
		else {
			mult = 1;
		}

		abilita = (abilita*mult)/HowManyClasses(victim) ;

		abilita -= victim->attackers * 10 ;

		if(riuscita<=abilita && riuscita <= 100) {
			if(DUAL_WIELD(victim) && HasClass(victim, CLASS_RANGER)) {
				hitloc = 17;
			}
			else {
				hitloc = 11;
			}
			return(hitloc) ;
		}
	}

	hitloc = number(0,17);

	/* make body/chest hits happen more often than the others */

	if(hitloc !=0 && hitloc != 1 && hitloc != 2 && hitloc != 5) {
		hitloc = number(0,17);
	}

	/* make sure the mob has this body part first! */                                         if(!HasHands(victim)) {
		hitloc = 0;    /* if not then just make it a body hit hitloc=0 */
	}

	return(hitloc) ;
}

char_data* Fighting(char_data* pChar) {
	return pChar->specials.fighting;
}


/* The Fight related routines */
bool CheckMirror(struct char_data* victim) {
	int n=0;
	n=how_many_spell(victim,SPELL_MIRROR_IMAGES);
	if(n &&
			(!(victim->specials.fighting) || number(0,n))) {
		SpellWearOff(SPELL_MIRROR_IMAGES,victim);
		one_affect_from_char(victim,SPELL_MIRROR_IMAGES);
		return(TRUE);
	}
	else {
		return(FALSE);
	}
}

//ACIDUS 2003: skill Better Equilibrium
bool CheckEquilibrium(struct char_data* ch) {
	int val;
	int percent;

	if(phase_boss_resists_crowd_control(ch)) {
		return true;
	}

	if(!(GET_RACE(ch) == RACE_DWARF)) {
		return(FALSE);
	}

	percent = number(1,100);

	if(ch->skills && ch->skills[SKILL_EQUILIBRIUM].learned
			&& (percent < ch->skills[SKILL_EQUILIBRIUM].learned)
	  ) {

		percent = number(1,100);
		val = (int)(GetMaxLevel(ch) * 0.333);  // (livello/51)*17 - 17 � l'apporto massimo dato dal livello
		val += (int)((GET_DEX(ch)-5) * 1.417);  // (dex-5/12)*17 - 17 � l'apporto massimo dato dalla dex

		if(percent > val) {
			return(FALSE);
		}
		else {
			send_to_char("Riesci a tenerti in equilibrio.\n\r", ch);
			return(TRUE);
		}
	}
	return(FALSE);
}


bool equipment_grants_invis(struct char_data* ch);

void appear(struct char_data* ch) {
	act("$n appare improvvisamente!", FALSE, ch,0,0,TO_ROOM);

	if(affected_by_spell(ch, SPELL_INVISIBLE)) {
		affect_from_char(ch, SPELL_INVISIBLE);
	}

	if(affected_by_spell(ch, SPELL_INVIS_TO_ANIMALS)) {
		affect_from_char(ch, SPELL_INVIS_TO_ANIMALS);
	}

	REMOVE_BIT(ch->specials.affected_by, AFF_INVISIBLE);
}



int LevelMod(struct char_data* ch, struct char_data* v, int exp) {
	float ratio = 0.0;
	float fexp;

	ratio = (float)GET_GRP_LEVEL(v) / GET_GRP_LEVEL(ch);

	if(ratio < 1.0) {
		fexp = ratio * exp;
	}
	else {
		fexp = exp;
	}

	return (int)fexp;
}


int RatioExp(struct char_data* ch, struct char_data* victim, int total) {
	if(!IS_SET(victim->specials.act, ACT_AGGRESSIVE) &&
			!IS_SET(victim->specials.act, ACT_META_AGG) &&
			!IS_AFFECTED(victim, AFF_CHARM)) {
		if(GetMaxLevel(ch) > 15) {
			total = LevelMod(ch, victim, total);
		}
	}

	return total;
}



void load_messages() {
	FILE* f1;
	int i,type;
	struct message_type* messages;
	char chk[100];

	if(!(f1 = fopen(MESS_FILE.c_str(), "r"))) {
		mudlog(LOG_ERROR,"%s:%s","read messages",strerror(errno));
		mudlog(LOG_ERROR,"Combat messages file not found: %s. Server will continue without combat messages.", MESS_FILE.c_str());
		return; // Gracefully continue without combat messages
	}

	/*
	 * find the memset way of doing this...
	 */

	for(i = 0; i < MAX_MESSAGES; i++)        {
		fight_messages[i].a_type = 0;
		fight_messages[i].number_of_attacks=0;
		fight_messages[i].msg = 0;
	}

	fscanf(f1, " %s \n", chk);

	i = 0;

	while(*chk == 'M') {
		fscanf(f1," %d\n", &type);

		if(i>=MAX_MESSAGES) {
			mudlog(LOG_SYSERR, "Too many combat messages.");
			exit(0);
		}

		CREATE(messages,struct message_type,1);
		fight_messages[i].number_of_attacks++;
		fight_messages[i].a_type=type;
		messages->next=fight_messages[i].msg;
		fight_messages[i].msg=messages;

		messages->die_msg.attacker_msg      = fread_string(f1);
		messages->die_msg.victim_msg        = fread_string(f1);
		messages->die_msg.room_msg          = fread_string(f1);
		messages->miss_msg.attacker_msg     = fread_string(f1);
		messages->miss_msg.victim_msg       = fread_string(f1);
		messages->miss_msg.room_msg         = fread_string(f1);
		messages->hit_msg.attacker_msg      = fread_string(f1);
		messages->hit_msg.victim_msg        = fread_string(f1);
		messages->hit_msg.room_msg          = fread_string(f1);
		messages->god_msg.attacker_msg      = fread_string(f1);
		messages->god_msg.victim_msg        = fread_string(f1);
		messages->god_msg.room_msg          = fread_string(f1);
		fscanf(f1, " %s \n", chk);
		i++;
	}

	fclose(f1);
}


void update_pos(struct char_data* victim) {

	if((GET_HIT(victim) > 0) && (GET_POS(victim) > POSITION_STUNNED)) {
		return;
	}
	else if(GET_HIT(victim) > 0) {
		if(GET_POS(victim) == POSITION_STUNNED && IS_WAITING(victim)) {
			return;
		}
		if(!IS_AFFECTED(victim, AFF_PARALYSIS)) {
			if(!MOUNTED(victim)) {
				GET_POS(victim) = POSITION_STANDING;
			}
			else {
				GET_POS(victim) = POSITION_MOUNTED;
			}
		}
		else {
			GET_POS(victim) = POSITION_STUNNED;
		}
	}
	else if(GET_HIT(victim) <= -11) {
		GET_POS(victim) = POSITION_DEAD;
	}
	else if(GET_HIT(victim) <= -6) {
		GET_POS(victim) = POSITION_MORTALLYW;
	}
	else if(GET_HIT(victim) <= -3) {
		GET_POS(victim) = POSITION_INCAP;
	}
	else {
		GET_POS(victim) = POSITION_STUNNED;
	}
}


int check_peaceful(struct char_data* ch, const char* msg) {
	struct room_data* rp;

	if(!PeacefulWorks) {
		return(0);
	}

	if(!ch) {
		return(FALSE);
	}

	rp = real_roomp(ch->in_room);
	if(rp && rp->room_flags&PEACEFUL) {
		send_to_char(msg, ch);
		return 1;
	}
	return 0;
}

/* start one char fighting another */

void set_fighting(struct char_data* ch, struct char_data* vict) {
	if(!char_is_valid(ch) || !char_is_valid(vict) ||
			ch->in_room == NOWHERE || vict->in_room == NOWHERE) {
		mudlog(LOG_SYSERR, "set_fighting: invalid or unplaced char/victim");
		return;
	}

	/* Blocco minimo: mai un combattimento con un mob ACT_IMMORTAL, in nessuna direzione (vale per ogni chiamante). */
	if(fight_forbidden(ch, vict)) {
		return;
	}

	if(ch->specials.fighting) {
		mudlog(LOG_SYSERR, "Fighting character set to fighting another.");
		return;
	}

	for(const struct char_data* node = combat_list; node != nullptr; node = node->next_fighting) {
		if(node == ch) {
			mudlog(LOG_SYSERR, "set_fighting: %s already in combat_list", GET_NAME(ch));
			return;
		}
		if(!char_is_valid(node)) {
			break;
		}
	}

	if(vict->attackers <= 5) {
		vict->attackers++;
	}
	else {
		mudlog(LOG_SYSERR, "more than 6 people attacking one target");
	}

	ch->next_fighting = combat_list;
	combat_list = ch;

	if(IS_AFFECTED(ch, AFF_SLEEP)) {
		affect_from_char(ch, SPELL_SLEEP);
	}

	/* if memorizing, distirb it and remove it */

	if(affected_by_spell(ch, SKILL_MEMORIZE)) {
		affect_from_char(ch, SKILL_MEMORIZE);
	}

	/* same here */

	if(affected_by_spell(ch, SKILL_MEDITATE)) {
		affect_from_char(ch, SKILL_MEDITATE);
	}


	ch->specials.fighting = vict;
	GET_POS(ch) = POSITION_FIGHTING;

	/* player has lost link and mob is killing him, force PC to flee */
#ifdef DOFLEEFIGHTINGLD
	if(IS_LINKDEAD(ch) && !IS_POLY(ch)) {
		do_flee(ch,"\0",0);
	}

	if(IS_LINKDEAD(vict) && !IS_POLY(vict)) {
		do_flee(vict,"\0",0);
	}
#endif
}

void StopAllFightingWith(char_data* pChar) {
	char_data* pFighting, *pNextFighting;
	for(pFighting = combat_list; pFighting ; pFighting = pNextFighting) {
		pNextFighting = pFighting->next_fighting;
		if(pFighting->specials.fighting == pChar) {
			stop_fighting(pFighting);
		}
	}
}

/* remove a char from the list of fighting chars */
void stop_fighting(struct char_data* ch) {
	struct char_data* tmp;

	if(!ch->specials.fighting) {
		char buf[300];
		sprintf(buf, "%s not fighting at invocation of stop_fighting",
				GET_NAME(ch));
		return;
	}

	ch->specials.fighting->attackers--;

	if(ch->specials.fighting->attackers < 0) {
		mudlog(LOG_SYSERR, "too few people attacking");
		ch->specials.fighting->attackers = 0;
	}

	/* Dovrebbe togliere il flag AFF2_BERSERK solo se il numero di attaccanti
	 e' uguale a zero. Purtroppo non funziona. */

	if( /*ch->attackers <= 0 && */
		IS_SET(ch->specials.affected_by2, AFF2_BERSERK)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_BERSERK);
		act("$n sembra essersi calmato!", FALSE, ch, 0, 0, TO_ROOM);
		act("Ti sei calmato.", FALSE,ch, 0, 0, TO_CHAR);
	}

	/* Rimuovo il flag PARRY Gaia 7/2000 */

	if(IS_SET(ch->specials.affected_by2, AFF2_PARRY)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_PARRY);
		act("$n smette di proteggersi con lo scudo.", FALSE, ch, 0, 0, TO_ROOM);
		act("Smetti di proteggerti con lo scudo.", FALSE,ch, 0, 0, TO_CHAR);
	}

	if(ch == combat_next_dude) {
		combat_next_dude = ch->next_fighting;
	}

	if(combat_list == ch) {
		combat_list = ch->next_fighting;
	}
	else {
		for(tmp = combat_list; tmp && (tmp->next_fighting != ch);
				tmp = tmp->next_fighting);
		if(!tmp) {
			mudlog(LOG_SYSERR,
				   "Char fighting not found Error (fight.c, stop_fighting)");
			assert(0);
		}
		tmp->next_fighting = ch->next_fighting;
	}

	ch->next_fighting = 0;
	ch->specials.fighting = 0;
	if(MOUNTED(ch)) {
		GET_POS(ch) = POSITION_MOUNTED;
	}
	else {
		GET_POS(ch) = POSITION_STANDING;
	}
	update_pos(ch);

	/* Fine combattimento: ripristina l'invisibilita' da equipaggiamento
	 * sospesa da affect_total() durante il fight. */
	if(GET_POS(ch) > POSITION_DEAD && !IS_AFFECTED(ch, AFF_INVISIBLE) &&
			equipment_grants_invis(ch)) {
		affect_total(ch);
	}
}


#define REAL 0
#define MAX_NPC_CORPSE_TIME 8
#define MAX_PC_CORPSE_TIME 12
#define SEVERED_HEAD       60
void make_corpse(struct char_data* ch, int killedbytype) {
	struct obj_data* corpse, *o, *cp;
	struct obj_data* money;
	char buf[MAX_INPUT_LENGTH],
		 spec_desc[255]; /* used in describing the corpse */
	int r_num,i, ADeadBody=FALSE;

	/*   char *strdup(char *source); */

	CREATE(corpse, struct obj_data, 1);
	clear_object(corpse);

	corpse->item_number = NOWHERE;
	corpse->in_room = NOWHERE;

	if(!IS_NPC(ch) || (!IsUndead(ch))) {
		/* this is so we drop a severed head at the corpse, just for visual */
		if(GET_HIT(ch) < -20 && (killedbytype == TYPE_SLASH ||
								 killedbytype == TYPE_CLEAVE)) {
			if((r_num = real_object(SEVERED_HEAD)) >= 0) {
				cp = read_object(r_num, REAL);
				snprintf(buf,MAX_INPUT_LENGTH -1,"head severed %s",corpse->name);
				cp->name=strdup(buf);
				snprintf(buf,MAX_INPUT_LENGTH -1,"the severed head of %s",
						 (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
				cp->short_description=strdup(buf);
				cp->action_description=strdup(buf);
				strncat(buf," is lying on the ground.",MAX_INPUT_LENGTH -strlen(buf) -1);
				cp->description=strdup(buf);

				cp->obj_flags.type_flag = ITEM_CONTAINER;
				cp->obj_flags.wear_flags = ITEM_TAKE;
				cp->obj_flags.value[0] = 0; /* You can't store stuff in a corpse */
				cp->affected[0].modifier=GET_RACE(ch);     /* race of corpse not used */
				cp->affected[1].modifier=GetMaxLevel(ch);  /* level of corpsenot used */
				cp->obj_flags.value[3] = 1; /* corpse identifyer */
				if(IS_NPC(ch)) {
					cp->obj_flags.timer= MAX_NPC_CORPSE_TIME;
				}

				else {
					cp->obj_flags.timer = MAX_PC_CORPSE_TIME;    /*Non per i PC */
				}

				obj_to_room(cp,ch->in_room);
			} /* we got the numerb of the item... */
		}

		/* so we can have some description on the corpse */
		/* msw                                           */
        if(GET_NAME(ch))
        {
            switch(killedbytype) {
            case SPELL_COLOUR_SPRAY:
                sprintf(spec_desc," resti multicolori di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            case SPELL_ACID_BLAST:
                sprintf(spec_desc," resti corrosi di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            case SPELL_FIREBALL:
                sprintf(spec_desc," resti carbonizzati di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            case SPELL_CHAIN_LIGHTNING:
            case SPELL_LIGHTNING_BOLT:
                sprintf(spec_desc," resti strinati di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            case SKILL_PSIONIC_BLAST:
                sprintf(spec_desc," resti gelatinosi di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            default:
                sprintf(spec_desc,"l corpo di %s",
                        (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
                break;
            } /* end switch */
        }
        else
            sprintf(spec_desc, "l corpo sfigurato di qualcuno");

        if(GET_NAME(ch))
            sprintf(buf, "corpo %s",GET_NAME(ch));
        else
            sprintf(buf, "corpo");
		corpse->name = strdup(buf);
		{
			std::string corpse_desc = "I";
			corpse_desc += spec_desc;
			if(IS_AFFECTED(ch,AFF_FLYING)) {
				corpse_desc += ", ancora a mezz'aria.";
			}
			else {
				corpse_desc += ".";
			}
			corpse->description = strdup(corpse_desc.c_str());
		}

        if(GET_NAME(ch))
            sprintf(buf, "il corpo di %s",  /* for the dissolve message */
                    (IS_NPC(ch) ? ch->player.short_descr : GET_NAME(ch)));
        else
            sprintf(buf, "il corpo sfigurato di qualcuno");
		corpse->short_description = strdup(buf);

		ADeadBody = TRUE;

	}
	else if(IsUndead(ch)) {
		corpse->name = strdup("dust pile bones");
		corpse->description = strdup("A pile of dust and bones is here.");
		corpse->short_description = strdup("a pile of dust and bones");
	}


	corpse->contains = ch->carrying;
	if(GET_GOLD(ch) > 0) {
		money = create_money(GET_GOLD(ch));
		GET_GOLD(ch)=0;
		obj_to_obj(money,corpse);
	}

	corpse->obj_flags.type_flag = ITEM_CONTAINER;
	corpse->obj_flags.wear_flags = ITEM_TAKE;
	corpse->obj_flags.value[0] = 0; /* You can't store stuff in a corpse */

	corpse->affected[0].modifier=GET_RACE(ch); /* race of corpse */
	corpse->affected[1].modifier=GetMaxLevel(ch);  /* level of corpse */

	corpse->obj_flags.value[3] = 1; /* corpse identifyer */
	/* Peso: non usare IS_CARRYING_W qui. Con EQPESANTE true include gia' l'eq
	 * indossato, e obj_to_obj sotto lo riconta. Inventario e' agganciato per
	 * puntatore senza passare da obj_to_obj: il totale si ricalcola a fine
	 * make_corpse (corpo + contenuto top-level). */
	corpse->obj_flags.weight = 0;
	corpse->obj_flags.cost_per_day = 100000;
	if(IS_NPC(ch)) {
		corpse->obj_flags.timer = MAX_NPC_CORPSE_TIME;
	}
	else {
		corpse->obj_flags.timer = MAX_PC_CORPSE_TIME;
	}

	struct obj_data* clan_sym = nullptr;
	for(i=0; i<MAX_WEAR; i++) {
		if(!ch->equipment[i]) {
			continue;
		}
		/* Simbolo del clan: non va nel corpo. Unequip in inventario (dopo il
		 * reset di carrying) cosi' char_to_store non toglie due volte gli HIT. */
		if(!IS_NPC(ch) && clan_symbol_is_obj(ch->equipment[i])) {
			clan_sym = unequip_char(ch, i);
			continue;
		}
		obj_to_obj(unequip_char(ch, i), corpse);
	}

	ch->carrying = 0;
	IS_CARRYING_N(ch) = 0;
	IS_CARRYING_W(ch) = 0;

	if(clan_sym) {
		obj_to_char(clan_sym, ch);
	}

	for(o = corpse->contains; o; o = o->next_content) {
		o->in_obj = corpse;
		o->carried_by = nullptr;
	}

	/* Eventuali simboli finiti in inventorio (o in contenitori nel corpo):
	 * riporta sul PG. Non ri-indossare qui: il save deve vedere il simbolo
	 * non equipaggiato; auto-wear al login (enforce_single). */
	if(!IS_NPC(ch) && corpse->contains) {
		struct obj_data* next_c = nullptr;
		for(struct obj_data* co = corpse->contains; co; co = next_c) {
			next_c = co->next_content;
			struct obj_data* next_in = nullptr;
			for(struct obj_data* in = co->contains; in; in = next_in) {
				next_in = in->next_content;
				if(!clan_symbol_is_obj(in)) {
					continue;
				}
				obj_from_obj(in);
				if(clan_symbol_can_receive(ch, in, true)) {
					obj_to_char(in, ch);
				}
				else {
					extract_obj(in);
				}
			}
			if(!clan_symbol_is_obj(co)) {
				continue;
			}
			obj_from_obj(co);
			if(clan_symbol_can_receive(ch, co, true)) {
				obj_to_char(co, ch);
			}
			else {
				extract_obj(co);
			}
		}
	}

	/* Peso finale: corpo (o 1 se dust) + ogni oggetto top-level nel cadavere.
	 * Copre inventario (link diretto), oro ed eq (obj_to_obj) una sola volta;
	 * le borse includono gia' il peso del contenuto in GET_OBJ_WEIGHT. */
	{
		int corpse_weight = ADeadBody ? GET_WEIGHT(ch) : 1;
		for(struct obj_data* co = corpse->contains; co != nullptr; co = co->next_content) {
			corpse_weight += GET_OBJ_WEIGHT(co);
		}
		corpse->obj_flags.weight = corpse_weight;
	}

	/* Audit: eq/inv lasciati sul cadavere (dopo recupero simbolo clan). */
	if(!IS_NPC(ch) && corpse->contains != nullptr) {
		std::vector<obj_data*> lost;
		std::vector<obj_data*> stack;
		for(obj_data* o = corpse->contains; o != nullptr; o = o->next_content) {
			stack.push_back(o);
		}
		while(!stack.empty()) {
			obj_data* o = stack.back();
			stack.pop_back();
			lost.push_back(o);
			for(obj_data* in = o->contains; in != nullptr; in = in->next_content) {
				stack.push_back(in);
			}
		}
		if(!lost.empty()) {
			character_item_loss_log_list(ch, lost, kItemLossDeathCorpse);
		}
	}

	if(IS_NPC(ch)) {
		corpse->char_vnum = procarea_mob_iVNum(ch);
		corpse->oldfilename[ 0 ] = 0;
	}
	else {
		if(ch->desc) {
			strcpy(corpse->oldfilename, GET_NAME(ch));
			corpse->char_vnum = 0;
		}
		else {
			strcpy(corpse->oldfilename, GET_NAME(ch));
			corpse->char_vnum = 100;
		}
	}


	corpse->carried_by = 0;
	corpse->equipped_by = 0;

	corpse->next = object_list;
	object_list = corpse;

	for(o = corpse->contains; o; o = o->next_content) {
		o->in_obj = corpse;
	}

	object_list_new_owner(corpse, 0);

	obj_to_room(corpse, ch->in_room);
	if(!IS_NPC(ch)) {
		procarea_relocate_pc_corpse_to_temple(ch, corpse);
	}

	/* this must be set before dispel_magic, because if they */
	/* are flying and in a fly zone then the mud will crash  */
	if(GET_POS(ch) != POSITION_DEAD) {
		GET_POS(ch) = POSITION_DEAD;
	}

	/*
	 remove spells
	 */
	RemAllAffects(ch); /* new msw, 8/7/94 */

	/*   spell_dispel_magic(MAESTRO_DEI_CREATORI,ch,ch,0); */

	/* Use corpse room: procarea may have relocated the corpse to the temple. */
	check_falling_obj(corpse, corpse->in_room);
}

void change_alignment(struct char_data* ch, struct char_data* victim) {
	int change;

	if(IS_NPC(ch) || IS_IMMORTAL(ch)) {
		return;
	}

	if(IS_GOOD(ch) && (IS_GOOD(victim))) {
		change = (GET_ALIGNMENT(victim)  / 200) * (MAX(1,GetMaxLevel(victim) -
				 GetMaxLevel(ch)));
	}
	else if(IS_EVIL(ch) && (IS_GOOD(victim))) {
		change = (GET_ALIGNMENT(victim) / 30) * (MAX(1, GetMaxLevel(victim) -
				 GetMaxLevel(ch)));
	}
	else if(IS_EVIL(victim) && (IS_GOOD(ch))) {
		change = (GET_ALIGNMENT(victim) / 30) * (MAX(1, GetMaxLevel(victim) -
				 GetMaxLevel(ch)));
	}
	else if(IS_EVIL(ch) && (IS_EVIL(victim))) {
		change = ((GET_ALIGNMENT(victim) / 200)+1) * (MAX(1, GetMaxLevel(victim) -
				 GetMaxLevel(ch)));
	}
	else {
		change = ((GET_ALIGNMENT(victim) / 200)+1) * (MAX(1, GetMaxLevel(victim) -
				 GetMaxLevel(ch)));
	}
#if defined NEW_ALIGN
	change/=10;
#endif
	if(change == 0) {
		if(GET_ALIGNMENT(victim) > 0) {
			change = 1;
		}
		else if(GET_ALIGNMENT(victim) < 0) {
			change = -1;
		}
	}

	/* Soft clamp di classe (paladino/ranger/druido): niente perdita classe. */
	switch(GET_RACE(ch)) {
	case RACE_ORC:
	case RACE_GOBLIN:
	case RACE_TROLL:
	case RACE_DARK_DWARF:
	case RACE_DEEP_GNOME:
		set_alignment(ch, -1000);
		break;
	default:
		apply_alignment_delta(ch, -change);
		break;
	}
}

void death_cry(struct char_data* ch) {
	int door, was_in;

	if(ch->in_room == -1) {
		return;
	}

	act("$c0005Il tuo sangue si gela al grido di morte di $c0015$n$c0005.",
		FALSE, ch,0,0,TO_ROOM);
	was_in = ch->in_room;

	for(door = 0; door <= 5; door++) {
		if(CAN_GO(ch, door)) {
			ch->in_room = (real_roomp(was_in))->dir_option[door]->to_room;
			act("$c0005Il tuo sangue si gela quando odi un grido di morte.",
				FALSE, ch, 0, 0, TO_ROOM);
			ch->in_room = was_in;
		}
	}
}



void raw_kill(struct char_data* ch,int killedbytype) {
	struct char_data* tmp, *tch;
	/* tell mob to hate killer next load here, or near here */

	StopAllFightingWith(ch);

	if((tmp = ch->specials.fighting) != NULL) {
		if(is_murdervict(ch) &&
				(IS_PC(tmp) || IS_SET(tmp->specials.act,ACT_POLYSELF)) && ch != tmp) {
			int i = 0;
			for(tch = real_roomp(ch->in_room)->people; tch;
					tch = tch->next_in_room) {
				i++;
				if(i > 60) {
					mudlog(LOG_SYSERR, "Problemi nella locazione %d. "
						   "Piu' di 60 caratteri.", ch->in_room);
					break;
				}

				if(ch != tch && GET_POS(tch) > POSITION_SLEEPING &&
						IS_NPC(tch) && CAN_SEE(tch, tmp)) {
					if(IS_GOOD(tch) || IS_NEUTRAL(tch)) {
						mudlog(LOG_PLAYERS, "Setting MURDER bit on %s for killing %s.",
							   GET_NAME(tmp),GET_NAME(ch));
						SET_BIT(tmp->player.user_flags,MURDER_1);
						act("$c0009[$c0015$n$c0009] punta a $N ed urla 'ASSASSINO'!",
							FALSE, tch, 0, tmp, TO_NOTVICT);
						act("$c0009[$c0015$n$c0009] punta verso di te ed urla 'ASSASSINO'!",
							FALSE, tch, 0, tmp, TO_VICT);
					} /* good/neut */
				} /* npc */
			} /* for */
		} /* start murder stuff */

		stop_fighting(ch);
	}

	death_cry(ch);

	if(IS_MOB(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF) &&
	   ch->nr >= 0 && ch->nr <= top_of_mobt && mob_index[ch->nr].func) {
		(*mob_index[ch->nr].func)(ch, 0, const_cast<char*>(""), ch, EVENT_DEATH);
	}

	/*
	 * give them some food and water so they don't whine.
	*/
	if(GetMaxLevel(ch)<IMMORTALE) {
		GET_COND(ch,THIRST)=10;
	}
	if(GetMaxLevel(ch)<IMMORTALE) {
		GET_COND(ch,FULL)=10;
	}
	/* Non sono riuscito a trovare il bug della morte in reception
	 * per cui gli rialzo gli hp */
	GET_HIT(ch)=MIN(50,GET_MAX_HIT(ch));
	alter_hit(ch,0);

	/* remove berserk after they flee/die... */

	if(IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
		REMOVE_BIT(ch->specials.affected_by2,AFF2_BERSERK);
	}

	/* Rimuovo anche il flag del PARRY Gaia 7/2000 */

	if(IS_SET(ch->specials.affected_by2, AFF2_PARRY)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_PARRY);
	}

    if(IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
        REMOVE_BIT(ch->specials.affected_by2,AFF2_BERSERK);
    }

	/* Feeblemind: l'affect (INT/spellfail) non sopravvive alla morte.
	 * La skill azzerata dallo spell resta (cicatrice permanente). */
	if(affected_by_spell(ch, SPELL_FEEBLEMIND)) {
		affect_from_char(ch, SPELL_FEEBLEMIND);
	}

	/*
	 *   return them from polymorph
	 */
	/* REQUIEM 2026: la MORTE in quest fa fallire l'incarico (penale). Rent/
	 * quit/linkdeath NON fallisce (pulizia silenziosa in extract_char), e una
	 * quest gia' completata (cooldown) non viene fatta fallire.
	 * Eseguito PRIMA di make_corpse/zero_rent cosi' polverizza contratto/oggetti
	 * quest in inventario e chiude eventuali achievement prima dello spoglio. */
	if(IS_PC(ch) && !IS_POLY(ch) && !QuestIsCompleted(ch) &&
			(ch->specials.quest_ref != nullptr || affected_by_spell(ch, STATUS_QUEST))) {
		send_to_char("$c0011Mi dispiace, hai fallito la tua quest!\n\r", ch);
		mudlog(LOG_PLAYERS, "%s has failed the quest (death)!", GET_NAME(ch));
		EndQuest(ch, true);
	}
	make_corpse(ch,killedbytype);
	zero_rent(ch);
	/* Real PC (after un-poly): instance death -> DarkStar temple. Poly/NPC: mob path. */
	if(IS_PC(ch) && !IS_POLY(ch)) {
		const long save_room =
			procarea_is_generated_room(ch->in_room) ?
				PROCAREA_DARKSTAR_TEMPLE :
				static_cast<long>(NOWHERE);
		extract_char_smarter(ch, save_room);
	}
	else {
		if(IS_NPC(ch)) {
			procarea_on_mob_death(ch);
			olympian_try_rune_fragment_drop(ch);
		}
		extract_char(ch);
	}
}

/*
 * Tributo del vassallo al principe presente nella stanza: il 6% della parte.
 * Preso solo se il principe lo incassa davvero (non al limite xp): altrimenti
 * il vassallo tiene tutto. I messaggi passano dal riepilogo (add_tribute_summary).
 */
int clan_gain(struct char_data* ch, int gain) {
	if(!IS_PC(ch) || !HAS_PRINCE(ch)) {
		return gain;
	}
	char_data* const prince = get_char_room(GET_PRINCE(ch), ch->in_room);
	if(prince == nullptr || !IS_PC(prince)) {
		return gain;
	}
	/* 6% calcolato senza troncare prima: con gain / 100 * 6 le parti sotto
	 * i 100 xp davano quota 0 e il tributo spariva. */
	const int quota = static_cast<int>(static_cast<long long>(gain) * 6 / 100);
	if(quota <= 0 || gain_exp_delta(prince, quota) <= 0) {
		return gain;
	}
	add_tribute_summary(ch, prince, quota);
	return gain - quota;
}
void save_exp_to_file(struct char_data* ch,int xp) {
	(void)xp;
#if DEATH_FIX
	if(IS_PC(ch)) {
		death_snapshot_save(GET_NAME(ch), static_cast<long>(GET_EXP(ch)),
							static_cast<long>(time(nullptr)));
	}
#endif
}

void die(struct char_data* ch,int killedbytype, struct char_data* killer)
{
	struct affected_type af;
	int i;
	int fraction;
	int HaPersoUnLivello=0;
	/* need at least 1/fraction worth of exp for the minimum needed for */
	/* the pc's current level, or else you lose a level.  If all three  */
	/* classes are lacking in exp, you lose one level in each class. */
	increase_blood(ch->in_room);

	fraction = 3;
	/* Un-poly before XP/death save: avoid extract_char's save_room=NOWHERE path
	 * (that would send migrated toons back to hometown/locanda). */
	if(IS_POLY(ch)) {
		if(ch->desc && ch->desc->original) {
			ch = unpoly_before_death(ch);
		}
		else {
			/* Poly orfano / senza descriptor: stessa idea del forcerent. */
			struct char_data* const real_pc = linkdead_unpoly(ch, true);
			if(real_pc != nullptr && real_pc != ch && IS_PC(real_pc) && !IS_POLY(real_pc)) {
				mudlog(LOG_CHECK, "die: linkdead_unpoly '%s' before death save",
					   GET_NAME(real_pc));
				ch = real_pc;
			}
			else if(IS_POLY(ch)) {
				mudlog(LOG_SYSERR,
					   "die: poly '%s' without original; death proceeds as mob form (no XP penalty)",
					   GET_NAME_DESC(ch));
			}
		}
	}

#if DEATH_FIX && USE_MYSQL
	/* Un solo istante per la morte: deleted_on degli oggetti DEATH e died_at della
	 * fotografia in character_death_history (refund nome death N [pg]). Prima di
	 * qualunque penalita', anche quando la morte costa un livello. */
	const long long death_epoch = static_cast<long long>(time(nullptr));
	const bool death_record =
		IS_PC(ch) && !IS_POLY(ch) && toon_is_migrated_by_name(GET_NAME(ch));
	if(death_record) {
		death_history_record_before_mysql(ch, killer, killedbytype, death_epoch);
		if(!mark_inventory_deleted_mysql(GET_NAME(ch), "DEATH", death_epoch)) {
			mudlog(LOG_SYSERR, "die: mark_inventory_deleted_mysql(DEATH) failed for %s",
				   GET_NAME(ch));
		}
	}
#endif

#if LEVEL_LOSS
	/* Blocco minimo: i mob non perdono livelli alla morte (dopo unpoly_before_death, i poly restano pg). */
	if(!IS_NPC(ch)) {
	for(i=0; i<MAX_CLASS; i++) {
		if(GET_LEVEL(ch,i) > 1) {
			if(GET_LEVEL(ch,i) >= IMMORTALE) {
				break;
			}
			if(GET_EXP(ch) < (titles[i][(int)GET_LEVEL(ch, i) ].exp/fraction)) {
				const int level = GET_LEVEL(ch, i);
				int lost_hp = 0; /* PRINCIPE -> BARONE: niente HP ne' riga */
				if(level == PRINCIPE) {
					lost_hp = 0;
				}
				else if(const auto stored = hp_for_level_loss(ch, i, level)) {
					lost_hp = *stored;
				}
				else {
					mudlog(LOG_SYSERR, "die: %s senza storico HP (classe %d livello %d), uso max_hit/livello",
						   GET_NAME(ch), i, level);
					lost_hp = ch->points.max_hit / GetMaxLevel(ch);
				}
				ch->points.max_hit = static_cast<sh_int>(std::max(1, ch->points.max_hit - lost_hp));
				GET_LEVEL(ch, i) -= 1;
				ch->specials.spells_to_learn -=
					MAX(1, MAX(2, wis_app[(int)GET_RWIS(ch) ].bonus)/HowManyClasses(ch));
				if(ch->specials.spells_to_learn < 0) { // SALVO corregger bug pracche negative
					ch->specials.spells_to_learn = 0;
				}
				send_to_char("\n\rL'insufficiente esperienza ti costa un livello!\n\r",
							 ch);
				HaPersoUnLivello=1;
			}
		}
	}
	} /* !IS_NPC */
#endif
	/* GGPATCH Morte et similia.
	 * Poly orfano (unpoly fallito): niente penale XP / snapshot. IS_PC e' vero
	 * sul poly, ma extract_char su un NPC non fa body save: la penale resterebbe
	 * solo in RAM e lo snapshot resurrect sarebbe quello del mob. */
	if(!HaPersoUnLivello && !IS_POLY(ch)) /* Quando si cominciano a perdere livelli
			   * si smette di perdere xp
			   * */
	{
#if DEATH_FIX
		if(IS_PC(ch)) {
			save_exp_to_file(ch,GET_EXP(ch));
		}
#endif

#if NICE_PKILL
		if(killer && (killer->master))  // SALVO il pkill dei mob schiavi va' al padrone
			if(!IS_PC(killer)) {
				killer = killer->master;
			}

		if(killer && IS_PC(killer)) {
			if(killedbytype == SPELL_CHANGE_FORM) {
				gain_exp_rev(ch,-200000);
			}
			else {
				if(!IS_PRINCE(ch)) {
					gain_exp_rev(ch, -(GET_EXP(ch) / 100));
				}
				else {
					gain_exp_rev(ch,-5000000);
				}
			}

			if(IS_PC(ch) && !(killedbytype == SPELL_CHANGE_FORM)) {
				if(!IS_PRINCE(ch)) {
					gain_exp_rev(killer, -(GET_EXP(killer) / 100));
				}
				else {
					gain_exp_rev(killer,-5000000);
				}
				af.type=SPELL_NO_MESSAGE;
				af.duration=MAX(5,20+GetMaxLevel(killer)-GetMaxLevel(ch));
				af.modifier=0;
				af.location=APPLY_AFF2;
				af.bitvector=AFF2_PKILLER;
				if(killer!=ch) {  // SALVO non si puo' mettere il pkill per un suicidio
					if(IS_POLY(killer)) { // SALVO il flag pkiller va' all'originale, corretto
						affect_to_char(killer->desc->original,&af);
                        killer->desc->original->lastpkill = strdup(GET_NAME(ch));
                        mudlog(LOG_PLAYERS,"Set Lastkill of %s on %s",GET_NAME(ch),GET_NAME(killer));
					}
					else {
						affect_to_char(killer,&af);
                        killer->lastpkill = strdup(GET_NAME(ch));
                        mudlog(LOG_PLAYERS,"Set Lastkill of %s on %s",GET_NAME(ch),GET_NAME(killer));
					}
				}
			}
		}
		else {
#endif
#if NEW_EXP
			if(GetMaxLevel(ch) > 15) {
				gain_exp(ch, -GET_EXP(ch)/2);
			}
			else if(GetMaxLevel(ch) > 10) {
				gain_exp(ch, -GET_EXP(ch)/3);
			}
			else if(GetMaxLevel(ch) > 5) {
				gain_exp(ch, -GET_EXP(ch)/4);
			}
			else {
				gain_exp(ch, -GET_EXP(ch)/5);
			}
#else
#if OLD_EXP
			gain_exp(ch, -GET_EXP(ch)/2);
#else

			/* New exp loss... Thanatos, da qualche parte, sorride....  */
#if NEWER_EXP
			int loss=0;
			int oldloss=0;
			int mclass=0,mlevel=0;
			mlevel=GetMaxLevel(ch);
			mclass=GetMaxClass(ch);
			if((mlevel< 6) ||
					(GET_EXP(ch)<titles[mclass][mlevel-1].exp)
			  ) {
				loss=GET_EXP(ch)/20; // Xp loss al 5% per i novizi <6^ livello
			}
			else {
				loss=GET_EXP(ch)/10; // Xp loss al 10% per gli altri
			}
#if NICE_MULTICLASS
			loss=loss/((HowManyClasses(ch)+1)/2);
#endif
#if GROUP_DEATH
			oldloss=loss;
			loss=group_loss(ch,loss);
			if(loss<oldloss) {
				send_to_char("Il gruppo ha preso su di se' una parte della tua perdita\n",ch);
			}
#endif
			//if (IS_PRINCE(ch))
			//  loss=50000000;
			if(loss>20000000) {
				loss=20000000;    // Cappaggio della hole per tutti a 20MXp
			}
			gain_exp(ch,-loss);
			mudlog(LOG_PLAYERS,"%s ha perso %d(%d) xp",GET_NAME(ch),loss,oldloss);
#endif //NEWER
#endif //NEW
#endif //OLD
#if NICE_PKILL
		}
#endif
#if LEVEL_LOSS

		/* warn people if their next death will result in a level loss */
		for(i=0; i<MAX_CLASS; i++) {
			if(GET_LEVEL(ch,i) > 1) {
				if(GET_EXP(ch) < (titles[i][(int)GET_LEVEL(ch, i) ].exp / fraction)) {
					send_to_char("\n\r\n\r$c5009ATTENZIONE! ATTENZIONE! ATTENZIONE! ATTENZIONE!\n\r",
								 ch);
					send_to_char("La tua prossima morte ti costera' la perdita di un livello,\n\r",
								 ch);
					const long long missing =
						static_cast<long long>(titles[i][static_cast<int>(GET_LEVEL(ch, i))].exp / fraction) -
						static_cast<long long>(GET_EXP(ch));
					send_to_char(("a meno che tu non acquisisca almeno " + format_thousands(missing) +
								  " ulteriori punti esperienza.\n\r").c_str(),
								 ch);
				}
			}
		}
#endif
	}
#if DEATH_FIX && USE_MYSQL
	if(death_record) {
		death_history_record_after_mysql(ch, death_epoch);
	}
#endif
	DeleteHatreds(ch);
	DeleteFears(ch);

	raw_kill(ch,killedbytype);
}

#define EXP_CAP          150000
#define EXP_CAP_1        250000
#define EXP_CAP_2        350000
#define EXP_CAP_3        450000
#define EXP_CAP_4        500000
#define EXP_CAP_5        550000
#define EXP_CAP_6        600000
#define EXP_CAP_7        700000
#define EXP_CAP_8        800000
#define EXP_CAP_9        900000
#define EXP_CAP_OTHER   1000000
long ExpCaps(struct char_data* ch, int group_count, long passedtotal, struct char_data* victim) {
	if(victim != nullptr && procarea_is_procarea_victim(victim)) {
		return procarea_exp_cap(ch, group_count, passedtotal);
	}

	int k;
	int i;
	long total; /*GGPATCH*/
	if(group_count >= 1) {
		switch(group_count) {
		case 1:
			total = EXP_CAP_1;
			break;
		case 2:
			total=EXP_CAP_2;
			break;
		case 3:
			total=EXP_CAP_3;
			break;
		case 4:
			total=EXP_CAP_4;
			break;
		case 5:
			total=EXP_CAP_5;
			break;
		case 6:
			total=EXP_CAP_6;
			break;
		case 7:
			total=EXP_CAP_7;
			break;
		case 8:
			total=EXP_CAP_8;
			break;
		case 9:
			total=EXP_CAP_9;
			break;
		default:
			total=EXP_CAP_OTHER;
			break;
		} /* end switch */
	}
	else {
		/* not grouped, so limit max exp gained so */
		total = EXP_CAP;        /* grouping will be used more and benifical */
	}
	if(passedtotal > total) {
		k=0;
		for(i=MAGE_LEVEL_IND; i<=MAX_CLASS; i++) {
			if(GET_LEVEL(ch,i)) {
				k++;
			}
		}
		k--;
		total+=((total/2)*k);
	}
	if(passedtotal> total) {
		passedtotal=total;
	}
	return(passedtotal);
}

long GroupLevelRatioExp(struct char_data* ch,int group_max_level,
						long experiencepoints) {
	unsigned int diff=0;
	//diff=abs(group_max_level-GetMaxLevel(ch));
	/*Eliminata la penalizzazione eccessiva sui gruppi verticali*/

//#ifndef ALAR

	if(diff) {
		/* More than 10 levels difference, then we knock down
		 * the ratio of EXP he gets, keeping high level people
		 * from getting newbies up to fast... */
		/* Inadatto alle nuove tabelle di gain, dobbiamo
		   aumentare i rapporti altrimenti un novizio che
		   gruppa con un principe diventa chump al primo MOB
		   e Allievo al secondo! E' una necessit�, non una
		   limitazione!

		if ( diff >= 45 )
		experiencepoints = 1;
		else if( diff >= 40 )
		experiencepoints = experiencepoints / 10;
		else if( diff >= 30 )
		experiencepoints = experiencepoints / 5;
		else if( diff >= 20 )
		experiencepoints = experiencepoints / 3;
		else if( diff >= 10 )
		experiencepoints = experiencepoints / 2; */
		//else if( diff >= 40 )
		//experiencepoints = 1;
		/*if ( diff >= 45 )
		  experiencepoints = 1;
		else if ( diff >= 40 )
		  experiencepoints /= 4000;
		else if( diff >= 35 )
		  experiencepoints /= 1500;
		else if( diff >= 30 )
		  experiencepoints /= 400;
		else if( diff >= 25 )
		  experiencepoints /= 144;
		else if( diff >= 20 )
		  experiencepoints /= 50;
		else if( diff >= 15 )
		  experiencepoints /= 18;
		else if( diff >= 10 )
		  experiencepoints /= 6;
		else if( diff >= 5 )
		  experiencepoints /= 2;*/
	}

//#else
//   /* Qui su myst preferiamo che i gruppi siano verticali */
//   if (diff >=30)
//   experiencepoints/=2;
//   else if (diff >= 40)                           /*GG*/
//   experiencepoints /=3;   /*GG*/
//#endif

	return experiencepoints;
}

#define XPDISTRATIO 1.0/2.5

double GroupXPRatio[ABS_MAX_LVL]= {
	0,
	1,
	pow((titles[0][3].exp-titles[0][2].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][4].exp-titles[0][3].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][5].exp-titles[0][4].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][6].exp-titles[0][5].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][7].exp-titles[0][6].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][8].exp-titles[0][7].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][9].exp-titles[0][8].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][10].exp-titles[0][9].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][11].exp-titles[0][10].exp)/titles[0][2].exp,XPDISTRATIO), // 10
	pow((titles[0][12].exp-titles[0][11].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][13].exp-titles[0][12].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][14].exp-titles[0][13].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][15].exp-titles[0][14].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][16].exp-titles[0][15].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][17].exp-titles[0][16].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][18].exp-titles[0][17].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][19].exp-titles[0][18].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][20].exp-titles[0][19].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][21].exp-titles[0][20].exp)/titles[0][2].exp,XPDISTRATIO), // 20
	pow((titles[0][22].exp-titles[0][21].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][23].exp-titles[0][22].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][24].exp-titles[0][23].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][25].exp-titles[0][24].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][26].exp-titles[0][25].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][27].exp-titles[0][26].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][28].exp-titles[0][27].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][29].exp-titles[0][28].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][30].exp-titles[0][29].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][31].exp-titles[0][30].exp)/titles[0][2].exp,XPDISTRATIO), // 30
	pow((titles[0][32].exp-titles[0][31].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][33].exp-titles[0][32].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][34].exp-titles[0][33].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][35].exp-titles[0][34].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][36].exp-titles[0][35].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][37].exp-titles[0][36].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][38].exp-titles[0][37].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][39].exp-titles[0][38].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][40].exp-titles[0][39].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][41].exp-titles[0][40].exp)/titles[0][2].exp,XPDISTRATIO), // 40
	pow((titles[0][42].exp-titles[0][41].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][43].exp-titles[0][42].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][44].exp-titles[0][43].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][45].exp-titles[0][44].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][46].exp-titles[0][45].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][47].exp-titles[0][46].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][48].exp-titles[0][47].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][49].exp-titles[0][48].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((titles[0][50].exp-titles[0][49].exp)/titles[0][2].exp,XPDISTRATIO),
	pow((184000000-titles[0][50].exp)/titles[0][2].exp,XPDISTRATIO), // 50
	pow((184000000-titles[0][50].exp)/titles[0][2].exp,XPDISTRATIO),
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0 // 60
};

namespace {
/** Nel gruppo e nella stessa stanza di chi ha ucciso. */
[[nodiscard]] bool grouped_with(const char_data* member, const char_data* killer) {
	return IS_AFFECTED(member, AFF_GROUP) && member->in_room == killer->in_room;
}

/** Parte grezza (storico: float -> long -> int). */
[[nodiscard]] int raw_share(float share, char_data* member) {
	return static_cast<int>(static_cast<long>(share * GroupXPRatio[GetMaxLevel(member)]));
}

/**
 * Bonus gruppo in long long: total *= (100+bonus) / 100 in int a 32 bit
 * overflowava con share ~21M (boss dimensione) e toglieva XP al party.
 */
[[nodiscard]] int apply_group_pc_bonus(int raw, int percent_bonus) {
	if(percent_bonus <= 0) {
		return raw;
	}
	const long long scaled =
		static_cast<long long>(raw) * (100LL + static_cast<long long>(percent_bonus)) / 100LL;
	if(scaled > static_cast<long long>(std::numeric_limits<int>::max())) {
		return std::numeric_limits<int>::max();
	}
	if(scaled < static_cast<long long>(std::numeric_limits<int>::min())) {
		return std::numeric_limits<int>::min();
	}
	return static_cast<int>(scaled);
}

/**
 * Cintura: total < 0 su kill NPC non deve entrare in gain_exp (perdita assorda).
 * Log + skip; se total > 0 il payout normale (cap incluso) resta invariato.
 */
void grant_group_kill_exp(char_data* beneficiary, int total, const char_data* victim) {
	if(beneficiary == nullptr) {
		return;
	}
	if(total < 0) {
		mudlog(LOG_SYSERR,
			"group_gain: total=%d negativo per %s (victim=%s exp=%d) - skip",
			total,
			GET_NAME(beneficiary),
			victim != nullptr ? GET_NAME_DESC(victim) : "?",
			victim != nullptr ? GET_EXP(victim) : 0);
		return;
	}
	if(total == 0) {
		return;
	}
	if(gain_exp_delta(beneficiary, total) > 0) {
		add_group_share_summary(beneficiary, total);
	}
}
} // namespace

/*
 * Divide l'esperienza di victim tra i membri del gruppo di ch presenti nella
 * stanza. Il messaggio "La tua parte..." passa dal riepilogo per pulse
 * (add_group_share_summary): una riga sola anche per uccisioni multiple.
 */
void group_gain(struct char_data* ch, struct char_data* victim) {
	/* A regime l'uccisione di un PC deve far perdere xp: niente parte */
	if(IS_PC(victim)) {
		return;
	}

	/* senza master ch e' il leader */
	char_data* const leader = (ch->master != nullptr) ? ch->master : ch;
	const bool leader_here = grouped_with(leader, ch);

	float no_members = 0;
	int group_max_level = 1; /* the highest level number the group has */
	if(leader_here) {
		group_max_level = GetMaxLevel(leader);
		no_members = GroupXPRatio[GetMaxLevel(leader)];
	}

	int pc = 0;
	for(follow_type* f = leader->followers; f != nullptr; f = f->next) {
		char_data* const member = f->follower;
		if(!grouped_with(member, ch)) {
			continue;
		}
		no_members += GroupXPRatio[GetMaxLevel(member)];
		group_max_level = std::max(group_max_level, GetMaxLevel(member));
		if(IS_PC(member)) {
			pc++;
		}
	}

	int group_count = 0;
	if(leader_here && IS_PC(leader) &&
	   static_cast<long long>(group_max_level) - static_cast<long long>(GetMaxLevel(leader)) < 25LL) {
		group_count++;
	}
	for(follow_type* f = leader->followers; f != nullptr; f = f->next) {
		if(grouped_with(f->follower, ch) && IS_PC(f->follower)) {
			group_count++;
		}
	}
	if(group_count > 0) {
		group_count--;
	}
	pc = std::min(pc, 10);

	const float share = (no_members >= 1) ? GET_EXP(victim) / no_members : 0;

	if(leader_here) {
		int total = raw_share(share, leader);
		if(pc) {
			total = apply_group_pc_bonus(total, 3 * pc);
		}
		total = RatioExp(leader, victim, total);
		total = GroupLevelRatioExp(leader, group_max_level, total);
		total = ExpCaps(leader, group_count, total, victim); /* figure EXP MAXES */
		total = clan_gain(leader, total);
		grant_group_kill_exp(leader, total, victim);
		change_alignment(leader, victim);
	}

	for(follow_type* f = leader->followers; f != nullptr; f = f->next) {
		char_data* const member = f->follower;
		if(!grouped_with(member, ch)) {
			continue;
		}
		int total = raw_share(share, member);

		if(IS_PC(member)) {
			total = apply_group_pc_bonus(total, pc);
			total = RatioExp(member, victim, total);
			total = GroupLevelRatioExp(member, group_max_level, total);
			total = ExpCaps(member, group_count, total, victim); /* figure EXP MAXES */
			total = clan_gain(member, total);
			grant_group_kill_exp(member, total, victim);
			change_alignment(member, victim);
			continue;
		}

		total /= 2;
		if(member->master != nullptr && IS_AFFECTED(member, AFF_CHARM)) {
			/* la parte del charmato va al padrone, se e' nella stessa stanza */
			total = RatioExp(member->master, victim, total);
			total = GroupLevelRatioExp(member, group_max_level, total);
			total = ExpCaps(member, group_count, total, victim); /* figure EXP MAXES */
			if(member->master->in_room == member->in_room) {
				if(total < 0) {
					mudlog(LOG_SYSERR,
						"group_gain: total=%d negativo charm->%s (victim=%s) - skip",
						total, GET_NAME(member->master),
						GET_NAME_DESC(victim));
				}
				else if(total > 0) {
					act(("Ricevi " + format_thousands(total) +
						 " punti della parte di esperienza di $N.").c_str(),
						false, member->master, nullptr, member, TO_CHAR);
					gain_exp(member->master, total);
				}
				change_alignment(member, victim);
			}
		}
		else {
			total = RatioExp(member, victim, total);
			total = GroupLevelRatioExp(member, group_max_level, total);
			total = ExpCaps(member, group_count, total, victim); /* figure EXP MAXES */
			grant_group_kill_exp(member, total, victim);
			change_alignment(member, victim);
		}
	}
}

int group_loss(struct char_data* ch,int loss) {
	/* La morte di chi e' di livello inferiore penalizza i membri del gruppo
	 * di livello superiore
	 * */
	const int perdita[10] = {
		/* 4  9 14 19 24 29 34  39  44  49 */
		0, 0, 1, 5,15,35,60,100,200,300
	};
	char buf[512];
	struct char_data* k;
	struct follow_type* f;
	int diff=0;
	int lose=0;
	int multi=100;
	int victlevel=0;
	if(!IS_AFFECTED(ch, AFF_GROUP)) {
		return(loss);
	}
	PushStatus("Group-Loss");
	loss/=100;
	if(!(k = ch->master)) {
		k = ch;    /*Questo PC non ha master.. vuol dire che era il leader*/
	}
	victlevel=GET_AVE_LEVEL(ch);
	PushStatus("Followers");
	for(f = k->followers; f; f = f->next) {
		if(IS_AFFECTED(f->follower, AFF_GROUP)) {
			diff=(GET_AVE_LEVEL(f->follower)-victlevel);
			if(diff>0) {
				diff=MAX(0,(int)(diff/5));
				lose=(loss*perdita[diff]);
				sprintf(buf,"La morte di $N ti e' costata %d punti.",
						lose);
				act(buf, FALSE, f->follower, 0, ch, TO_CHAR);
				mudlog(LOG_PLAYERS,"GD dead:%s(%d), perdita=%d, diff=%d, %s(%d) perde:%d",
					   GET_NAME(ch),
					   GET_AVE_LEVEL(ch),
					   (loss*100),diff,
					   GET_NAME(f->follower),
					   GET_AVE_LEVEL(f->follower),lose);
				if(lose>0) {
					multi-=(4+number(1,8));
					gain_exp(f->follower, -lose);
				}
			}
		}
	}
	if(k!=ch) {
		if(IS_AFFECTED(k, AFF_GROUP)) {
			diff=(GET_AVE_LEVEL(k)-victlevel);
			if(diff>0) {
				diff=MAX(0,(int)(diff/5));
				lose=(loss*perdita[diff]);
				sprintf(buf,"La morte di $N ti e' costata %d punti.",
						lose);
				act(buf, FALSE, k, 0, ch, TO_CHAR);
				mudlog(LOG_PLAYERS,"GD dead:%s(%d), perdita=%d, diff=%d, %s(%d) perde:%d",
					   GET_NAME(ch),
					   GET_AVE_LEVEL(ch),
					   (loss*100),
					   diff,
					   GET_NAME(k),
					   GET_AVE_LEVEL(k),
					   lose);
				if(lose > 0) {
					multi-=(4+number(1,8));
					gain_exp(k, -lose);
				}
			}
		}
	}
	return(loss*MAX(70,multi));
}

namespace {
/* Testi di dam_message per fascia di danno. Nei modelli:
   #W = verbo alla terza persona (attack_hit_text.plural),
   #w = verbo alla seconda persona (attack_hit_text.singular),
   #L e #l = parte del corpo colpita (stesso testo per tutti e due). */
struct DamMessageTier {
	int max_dam;                /* danno massimo della fascia, compreso */
	std::string_view to_room;
	std::string_view to_char;
	std::string_view to_victim;
};

constexpr std::array<DamMessageTier, 14> dam_message_tiers{{
	{0,                               /*     0    */
	 "$n manca $N.",
	 "manchi $N.",
	 "$n ti manca."},
	{2,                               /*  1..  2  */
	 "$n #W $N #l graffiandol$B.",
	 "#w $N #l graffiandol$B.",
	 "$n ti #W #L graffiandoti."},
	{4,                               /*  3..  4  */
	 "$n #W appena $N #l.",
	 "#w appena $N #l.",
	 "$n ti #W appena #L."},
	{10,                              /*  5.. 10  */
	 "$n #W $N #l.",
	 "#w $N #l.",
	 "$n ti #W #L."},
	{15,                              /* 11.. 15  */
	 "$n #W $N duramente #l.",
	 "#w $N duramente #l.",
	 "$n ti #W duramente #L."},
	{25,                              /* 16.. 25  */
	 "$n #W $N molto duramente #l.",
	 "#w $N molto duramente #l.",
	 "$n ti #W molto duramente #L."},
	{35,                              /* 26.. 35  */
	 "$n #W $N con estrema forza #l.",
	 "#w $N con estrema forza #l.",
	 "$n ti #W con estrema forza #L."},
	{45,                              /* 36.. 45  */
	 "$n #W $N #l $c0011massacrandol$B$c0007!",
	 "#w $N #l $c0010massacrandol$B$c0007!",
	 "$n ti #W #L $c0009massacrandoti$c0007!"},
	{55,                              /* 46.. 55  */
	 "$n #W $N #l $c0011devastandol$B$c0007!",
	 "#w $N #l $c0010devastandol$B$c0007!",
	 "$n ti #W #L $c0009devastandoti$c0007!"},
	{65,                              /* 56.. 65  */
	 "$n #W $N #l $c0011sbaragliandol$B$c0007!",
	 "#w $N #l $c0010sbaragliandol$B$c0007!",
	 "$n ti #W #L $c0009sbaragliandoti$c0007!"},
	{75,                              /* 66.. 75  */
	 "$n #W $N #l $c0011polverizzandol$B$c0007!",
	 "#w $N #l $c0010polverizzandol$B$c0007!",
	 "$n ti #W #L $c0009polverizzandoti$c0007!"},
	{85,                              /* 76.. 85  */
	 "$n #W $N #l $c0011sbriciolandol$B$c0007!",
	 "#w $N #l $c0010sbriciolandol$B$c0007!",
	 "$n ti #W #L $c0009sbriciolandoti$c0007!"},
	{95,                              /* 86.. 95  */
	 "$n #W $N #l $c0011annientandol$B$c0007!",
	 "#w $N #l $c0010annientandol$B$c0007!",
	 "$n ti #W #L $c0009annientandoti$c0007!"},
	{std::numeric_limits<int>::max(), /* > 95     */
	 "$n #W $N #l $c0011sterminandol$B$c0007!",
	 "#w $N #l $c0010sterminandol$B$c0007!",
	 "$n ti #W #L $c0009sterminandoti$c0007!"}
}};

/* Fascia del danno: la prima con dam <= max_dam (dam <= 0 = mancato).
   L'ultima ha max_dam = INT_MAX, quindi una fascia si trova sempre. */
[[nodiscard]] const DamMessageTier& dam_message_tier(int dam) {
	for(const auto& tier : dam_message_tiers) {
		if(dam <= tier.max_dam) {
			return tier;
		}
	}
	return dam_message_tiers.back();
}

/* Verbi dell'arma e parte colpita da mettere nei modelli. */
struct DamMessageWords {
	std::string_view verb_3rd;  /* #W */
	std::string_view verb_2nd;  /* #w */
	std::string_view location;  /* #L e #l */
};

/* Sostituisce tutti i #W, #w, #L, #l del modello; il resto (anche i codici
   $c e $n/$N per act) resta com'e'. */
[[nodiscard]] std::string expand_dam_template(std::string_view tpl, const DamMessageWords& words) {
	std::string out;
	out.reserve(tpl.size() + words.verb_3rd.size() + words.location.size());
	for(std::size_t i = 0; i < tpl.size(); ++i) {
		if(tpl[i] != '#' || i + 1 >= tpl.size()) {
			out += tpl[i];
			continue;
		}
		switch(tpl[i + 1]) {
		case 'W':
			out += words.verb_3rd;
			++i;
			break;
		case 'w':
			out += words.verb_2nd;
			++i;
			break;
		case 'L':
		case 'l':
			out += words.location;
			++i;
			break;
		default:
			out += '#';
			break;
		}
	}
	return out;
}

/* Danno tra parentesi quadre per chi ha PWP_MODE, es. " $c0003[12]$c0007". */
void append_pwp_damage(std::string& msg, std::string_view color, bool minus_sign, int shown_dam) {
	msg += ' ';
	msg += color;
	msg += '[';
	if(minus_sign) {
		msg += '-';
	}
	msg += std::to_string(shown_dam);
	msg += "]$c0007";
}
} // namespace

/* ===== Visualizzazione del combattimento (comando COMBAT) =====
 * Opzioni del giocatore in player.combat_view (combat_view.hpp), per
 * categoria della riga vista da chi la riceve (combat_category): i tuoi
 * colpi, quelli che subisci, quelli del tuo gruppo, gli altri (mob).
 * Per ognuna: completa (una riga per colpo), compatta (una riga per
 * attaccante, vittima e tipo a fine round) o nascosta; mancati e
 * incantesimi d'arma si possono nascondere. In piu': raggruppa i mob
 * uguali "(Nx)" e riepilogo del gruppo a fine round.
 * Danno, locazione ed effetti si calcolano come sempre: cambia solo il testo.
 * I colpi si raccolgono in g_compact_entries mentre c'e' un CompactCombatScope
 * aperto (tutto il round in perform_violence, oppure hit()): quando si chiude
 * il piu' esterno escono le righe compatte. Senza scope la riga esce subito.
 * Mob uguali (NPC senza giocatore, stesso nome e short_descr) che colpiscono
 * la stessa vittima con lo stesso tipo di colpo escono in una riga sola con
 * "(Nx) " davanti; i pg mai. Le voci di un char escono prima della sua morte e quando
 * lascia la stanza o viene estratto (compact_combat_forget), cosi' non
 * restano puntatori pendenti. */
namespace {

/* Protezione che ha fermato un incantesimo d'arma (scudo, globi...):
 * None = voce normale di colpi a segno/mancati. */
enum class DeflectKind : unsigned char {
	None,
	Shield,
	IronWill,
	AntiMagic,
	GlobeMinor,
	GlobeMajor
};

struct CompactCombatEntry {
	char_data* ch;
	char_data* victim;
	int type;                  /* TYPE_HIT.. per la mischia, SPELL_* per l'arma */
	bool weapon_spell;         /* riga da incantesimo (anche il rimbalzo del fireshield) */
	bool fireshield;           /* rimbalzo del fireshield: non e' un incantesimo d'arma */
	int hits;
	int misses;
	int dam;                   /* danno finale sommato dei colpi a segno */
	const char* immunity_msg;  /* riga d'immunita' alle armi per l'attaccante */
	int regen;                 /* rigenerazione del troll sommata (DamageEpilog) */
	int leech;                 /* leech vitale dei demoni sommato (HitVictim) */
	DeflectKind deflect;       /* != None: incantesimo d'arma fermato da una protezione */
	int deflected;             /* quante volte e' stato fermato */
	std::array<std::string, 3> deflect_lines; /* righe per attaccante, vittima, stanza */
	int dodges = 0;            /* schivate complete del monaco (MonkDodge), mai danno */
};

std::vector<CompactCombatEntry> g_compact_entries;
int g_compact_scope_depth = 0;

/* Caster che hanno gia' mostrato "non succede nulla di nuovo" (incantesimo
 * d'arma, vista Mine compatta) nello scope compatto corrente: le ripetizioni
 * dello stesso round vengono soppresse. Solo confronto di puntatori. */
std::vector<const char_data*> g_no_new_effect_shown;

/* Chi sta lanciando l'incantesimo della propria arma (WeaponSpell), o
 * nullptr. Solo confronto di puntatori, mai dereferenziato. */
const char_data* g_weapon_spell_caster = nullptr;

struct WeaponSpellCasterGuard {
	explicit WeaponSpellCasterGuard(const char_data* caster)
		: prev(g_weapon_spell_caster) {
		g_weapon_spell_caster = caster;
	}
	~WeaponSpellCasterGuard() {
		g_weapon_spell_caster = prev;
	}
	WeaponSpellCasterGuard(const WeaponSpellCasterGuard&) = delete;
	WeaponSpellCasterGuard& operator=(const WeaponSpellCasterGuard&) = delete;
	const char_data* prev;
};

/* Chi sta rimbalzando il proprio fireshield sull'attaccante
 * (FireshieldRebound), o nullptr. Solo confronto di puntatori. */
const char_data* g_fireshield_rebound_caster = nullptr;

struct FireshieldReboundGuard {
	explicit FireshieldReboundGuard(const char_data* caster)
		: prev(g_fireshield_rebound_caster) {
		g_fireshield_rebound_caster = caster;
	}
	~FireshieldReboundGuard() {
		g_fireshield_rebound_caster = prev;
	}
	FireshieldReboundGuard(const FireshieldReboundGuard&) = delete;
	FireshieldReboundGuard& operator=(const FireshieldReboundGuard&) = delete;
	const char_data* prev;
};

/* Danno effettivamente applicato dal colpo in corso di HitVictim (dopo
 * DamageTrivia e DoDamage): evita che il leech dei demoni scatti su colpi
 * azzerati da immunita', stoneskin, scudo di mana o schivate. Solo confronto
 * di puntatori, mai dereferenziato. */
const char_data* g_hit_applied_attacker = nullptr;
const char_data* g_hit_applied_victim = nullptr;
int g_hit_applied_dam = 0;

struct HitAppliedDamGuard {
	HitAppliedDamGuard(const char_data* ch, const char_data* v)
		: prev_ch(g_hit_applied_attacker),
		  prev_v(g_hit_applied_victim),
		  prev_dam(g_hit_applied_dam) {
		g_hit_applied_attacker = ch;
		g_hit_applied_victim = v;
		g_hit_applied_dam = 0;
	}
	~HitAppliedDamGuard() {
		g_hit_applied_attacker = prev_ch;
		g_hit_applied_victim = prev_v;
		g_hit_applied_dam = prev_dam;
	}
	HitAppliedDamGuard(const HitAppliedDamGuard&) = delete;
	HitAppliedDamGuard& operator=(const HitAppliedDamGuard&) = delete;
	const char_data* prev_ch;
	const char_data* prev_v;
	int prev_dam;
};

/* Opzioni di chi riceve la riga: se e' in switch/poly contano quelle del pg. */
[[nodiscard]] int combat_view_value(const char_data* to) {
	const char_data* who = (to->desc && to->desc->original) ? to->desc->original : to;
	return who->player.combat_view;
}

/* attacker fa parte del gruppo di to: seguaci e charmati contano come il
 * loro padrone; stesso criterio di in_group_strict (senza il clan). */
[[nodiscard]] bool combat_same_group(char_data* to, char_data* attacker) {
	char_data* a = attacker;
	if(IS_NPC(a) && a->master != nullptr) {
		a = a->master;
	}
	if(a == to) {
		return true;
	}
	return in_group_strict(to, a) || in_group_strict(a, to);
}

[[nodiscard]] bool viewer_has_pwp(const char_data* to, unsigned long flag) {
	if(to == nullptr) {
		return false;
	}
	const char_data* who = (to->desc && to->desc->original) ? to->desc->original : to;
	return IS_SET(who->player.user_flags, flag);
}

/* Suffisso PWP per chi guarda dalla stanza (TO_NOTVICT) con PWP_ALL_MODE:
 * giallo [N] se l'attaccante e' nel gruppo di to, rosso [-N] (o [0]) altrimenti. */
void append_room_pwp_damage(std::string& line, char_data* to, char_data* attacker, int dam) {
	if(!viewer_has_pwp(to, PWP_ALL_MODE)) {
		return;
	}
	const int shown = std::max(0, dam);
	if(attacker != nullptr && combat_same_group(to, attacker)) {
		append_pwp_damage(line, "$c0003", false, shown);
	}
	else {
		append_pwp_damage(line, "$c0001", shown > 0, shown);
	}
}

/* Invia una riga di danno alla stanza (TO_NOTVICT), aggiungendo PWP a chi
 * ha PWP_ALL_MODE e lasciando il testo invariato agli altri. */
void send_room_damage_line(const char* room_msg, int hide_invisible, char_data* ch,
						   obj_data* obj, char_data* victim, int dam) {
	if(ch == nullptr || room_msg == nullptr || *room_msg == '\0') {
		return;
	}
	room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return;
	}
	for(char_data* to = rp->people; to != nullptr; to = to->next_in_room) {
		if(to == ch || to == victim) {
			continue;
		}
		if(viewer_has_pwp(to, PWP_ALL_MODE)) {
			std::string line = room_msg;
			append_room_pwp_damage(line, to, ch, dam);
			act_to_one(line.c_str(), hide_invisible, ch, obj, victim, to);
		}
		else {
			act_to_one(room_msg, hide_invisible, ch, obj, victim, to);
		}
	}
}

/* Categoria della riga per chi la riceve: i suoi colpi, i colpi che subisce,
 * quelli del suo gruppo, tutto il resto (mob o estranei su chiunque). */
[[nodiscard]] combat_view::Category combat_category(char_data* to, char_data* attacker,
													char_data* victim) {
	if(to == attacker) {
		return combat_view::Category::Mine;
	}
	if(to == victim) {
		return combat_view::Category::Taken;
	}
	if(combat_same_group(to, attacker)) {
		return combat_view::Category::Group;
	}
	return combat_view::Category::Mobs;
}

/* Opzioni di to per una riga di attacker su victim. */
struct CombatLineView {
	combat_view::Mode mode;
	bool no_miss;
	bool no_weapon_spell;
	bool stack;
};

[[nodiscard]] CombatLineView combat_line_view(char_data* to, char_data* attacker, char_data* victim) {
	const int v = combat_view_value(to);
	const combat_view::Category cat = combat_category(to, attacker, victim);
	return CombatLineView{combat_view::mode(v, cat), combat_view::no_miss(v, cat),
						  combat_view::no_weapon_spell(v, cat), combat_view::stack(v)};
}

enum class CombatViewRole { Attacker, Victim, Room };

/* Chiama f(destinatario, ruolo) per attaccante, vittima e chi sta nella
 * stanza dell'attaccante (come TO_CHAR, TO_VICT e TO_NOTVICT di act). */
template <typename F>
void for_each_combat_viewer(char_data* ch, char_data* victim, F&& f) {
	f(ch, CombatViewRole::Attacker);
	if(victim != ch) {
		f(victim, CombatViewRole::Victim);
	}
	room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return;
	}
	for(char_data* to = rp->people; to; to = to->next_in_room) {
		if(to != ch && to != victim) {
			f(to, CombatViewRole::Room);
		}
	}
}

[[nodiscard]] std::string compact_times(int n) {
	return n == 1 ? std::string("1 volta") : std::to_string(n) + " volte";
}

/* Intensita' della riga compatta in base al danno MEDIO per colpo andato a
 * segno nel turno (totale / colpi riusciti, arrotondato), stesse fasce di
 * dam_message_tiers (senza il mancato); il [danno] PWP resta il totale. before va prima della
 * vittima ("tagli appena l'orco"), after dopo il conteggio ("2 volte con
 * estrema forza"), gerund in fondo ("massacrandolo"); strong = colorato e
 * con il punto esclamativo. */
struct CompactTier {
	int max_dam;
	std::string_view before;
	std::string_view after;
	std::string_view gerund;
	bool strong;
};

constexpr std::array<CompactTier, 13> compact_tiers{{
	{2,                               "",                "",                  "graffiando",    false},
	{4,                               "appena",          "",                  "",              false},
	{10,                              "",                "",                  "",              false},
	{15,                              "duramente",       "",                  "",              false},
	{25,                              "molto duramente", "",                  "",              false},
	{35,                              "",                "con estrema forza", "",              false},
	{45,                              "",                "",                  "massacrando",   true},
	{55,                              "",                "",                  "devastando",    true},
	{65,                              "",                "",                  "sbaragliando",  true},
	{75,                              "",                "",                  "polverizzando", true},
	{85,                              "",                "",                  "sbriciolando",  true},
	{95,                              "",                "",                  "annientando",   true},
	{std::numeric_limits<int>::max(), "",                "",                  "sterminando",   true}
}};

[[nodiscard]] const CompactTier& compact_tier(int dam) {
	for(const auto& tier : compact_tiers) {
		if(dam <= tier.max_dam) {
			return tier;
		}
	}
	return compact_tiers.back();
}

/* Riga compatta di mischia per un ruolo (modello per act: $n, $N, $B). */
[[nodiscard]] std::string compact_melee_line(const CompactCombatEntry& e,
											 CombatViewRole role, bool no_miss) {
	std::size_t weapon_index = 0;
	if(e.type >= TYPE_HIT && static_cast<std::size_t>(e.type - TYPE_HIT) < std::size(attack_hit_text)) {
		weapon_index = static_cast<std::size_t>(e.type - TYPE_HIT);
	}
	const attack_hit_type& wt = attack_hit_text[weapon_index];

	std::string out;
	const bool show_misses = e.misses > 0 && !no_miss;
	const bool show_dodges = e.dodges > 0; /* visibili anche con nomiss */
	const std::string dodge_text = e.dodges == 1 ? std::string("1 schivato") :
								   std::to_string(e.dodges) + " schivati";
	if(e.hits == 0 && show_dodges && !show_misses) {
		/* solo schivate: la riga della schivata, conteggio se piu' d'una */
		const std::string times = e.dodges > 1 ? " (" + compact_times(e.dodges) + ")" : "";
		switch(role) {
		case CombatViewRole::Attacker:
			out = "$N schiva l'attacco" + times + ".";
			break;
		case CombatViewRole::Victim:
			out = "Schivi l'attacco" + times + ".";
			break;
		case CombatViewRole::Room:
			out = "$N schiva l'attacco di $n" + times + ".";
			break;
		}
		return out;
	}
	if(e.hits == 0 && show_misses && show_dodges) {
		/* mancati e schivate: "ti manca (1 volta, 2 schivati)." */
		const std::string times = " (" + compact_times(e.misses) + ", " + dodge_text + ")";
		switch(role) {
		case CombatViewRole::Attacker:
			out = "manchi $N" + times + ".";
			break;
		case CombatViewRole::Victim:
			out = "$n ti manca" + times + ".";
			break;
		case CombatViewRole::Room:
			out = "$n manca $N" + times + ".";
			break;
		}
		return out;
	}
	if(e.hits == 0 && e.misses == 0) {
		return out; /* nessun colpo da mostrare */
	}
	if(e.hits == 0) {
		/* tutto a vuoto: con i mancanti nascosti niente conteggio */
		const std::string times = (!no_miss && e.misses > 1) ? " " + compact_times(e.misses) : "";
		switch(role) {
		case CombatViewRole::Attacker:
			out = "manchi $N" + times + ".";
			break;
		case CombatViewRole::Victim:
			out = "$n ti manca" + times + ".";
			break;
		case CombatViewRole::Room:
			out = "$n manca $N" + times + ".";
			break;
		}
		return out;
	}

	/* media per colpo a segno, arrotondata; assorbiti a 0: graffio, come
	 * dam_message */
	const int avg_dam = (e.dam + e.hits / 2) / e.hits;
	const CompactTier& tier = compact_tier(std::max(1, avg_dam));
	switch(role) {
	case CombatViewRole::Attacker:
		out = wt.singular;
		out += ' ';
		if(!tier.before.empty()) {
			out += tier.before;
			out += ' ';
		}
		out += "$N";
		break;
	case CombatViewRole::Victim:
		out = "$n ti ";
		out += wt.plural;
		if(!tier.before.empty()) {
			out += ' ';
			out += tier.before;
		}
		break;
	case CombatViewRole::Room:
		out = "$n ";
		out += wt.plural;
		out += ' ';
		if(!tier.before.empty()) {
			out += tier.before;
			out += ' ';
		}
		out += "$N";
		break;
	}
	if(e.hits > 1) {
		out += ' ';
		out += compact_times(e.hits);
	}
	if(!tier.after.empty()) {
		out += ' ';
		out += tier.after;
	}
	if(!tier.gerund.empty()) {
		out += ' ';
		if(tier.strong) {
			out += role == CombatViewRole::Attacker ? "$c0010" :
				   role == CombatViewRole::Victim ? "$c0009" : "$c0011";
		}
		out += tier.gerund;
		out += role == CombatViewRole::Victim ? "ti" : "l$B";
		if(tier.strong) {
			out += "$c0007";
		}
	}
	if(!no_miss && e.misses > 0) {
		out += role == CombatViewRole::Victim ? ", mancandoti " : ", mancandol$B ";
		out += compact_times(e.misses);
	}
	if(show_dodges) {
		out += " (" + dodge_text + ")";
	}
	out += tier.strong ? "!" : ".";
	return out;
}

/* Riga compatta dell'incantesimo d'arma: le stesse frasi di myst.dam che
 * escono colpo per colpo (hit_msg, oppure miss_msg se li ha mancati tutti),
 * prese dalla prima voce caricata per quell'incantesimo, con il conteggio
 * fra parentesi prima della punteggiatura finale:
 *   "Il tocco della tua mano genera atroci dolori nel corpo di $N (3 volte)!"
 * Senza voce in myst.dam: frase generica ("lanci il tuo incantesimo..."). */
[[nodiscard]] const message_type* weapon_spell_messages(int spell) {
	for(int i = 0; i < MAX_MESSAGES; ++i) {
		if(fight_messages[i].a_type == spell && fight_messages[i].msg != nullptr) {
			return fight_messages[i].msg;
		}
	}
	return nullptr;
}

/* Inserisce suffix prima della punteggiatura finale (. ! ? anche ripetuti),
 * lasciando dopo di essa gli eventuali codici colore $cNNNN di chiusura.
 * Senza punteggiatura il suffisso va in fondo al testo. */
[[nodiscard]] std::string insert_before_final_punct(std::string_view line, const std::string& suffix) {
	std::string body(line);
	while(!body.empty() && (body.back() == ' ' || body.back() == '\n' || body.back() == '\r')) {
		body.pop_back();
	}
	/* copie possedute: le view di edges puntano dentro body, che viene riscritto sotto */
	const MudColorEdges edges = split_mud_color_edges(body);
	std::string tail;
	if(edges.core.empty()) {
		/* solo codici colore: sono codici di chiusura */
		tail = body;
		body.clear();
	}
	else {
		tail.assign(edges.suffix);
		std::string head(edges.prefix);
		head.append(edges.core);
		body = std::move(head);
	}
	std::string punct;
	while(!body.empty() && (body.back() == '.' || body.back() == '!' || body.back() == '?')) {
		punct.insert(punct.begin(), body.back());
		body.pop_back();
	}
	return body + suffix + punct + tail;
}

/* Frase generica per gli incantesimi d'arma senza voce in myst.dam. */
[[nodiscard]] std::string weapon_spell_generic_line(CombatViewRole role, bool all_missed) {
	switch(role) {
	case CombatViewRole::Attacker:
		return all_missed ? "manchi $N con il tuo incantesimo." : "lanci il tuo incantesimo contro $N!";
	case CombatViewRole::Victim:
		return all_missed ? "$n ti manca con il suo incantesimo." : "$n lancia il suo incantesimo contro di te!";
	case CombatViewRole::Room:
		break;
	}
	return all_missed ? "$n manca $N con il suo incantesimo." : "$n lancia il suo incantesimo contro $N!";
}

/* Riga compatta dell'incantesimo d'arma per un ruolo. */
[[nodiscard]] std::string compact_weapon_spell_line(const CompactCombatEntry& e,
													CombatViewRole role, bool no_miss) {
	const bool all_missed = e.hits == 0;

	/* conteggio: "(3 volte)", "(3 volte, 1 a vuoto)", "(1 a vuoto)";
	 * tutti mancati: "(3 volte)"; con i mancanti nascosti niente a vuoto */
	std::string counts;
	if(all_missed) {
		if(!no_miss && e.misses > 1) {
			counts = compact_times(e.misses);
		}
	}
	else {
		if(e.hits > 1) {
			counts = compact_times(e.hits);
		}
		if(!no_miss && e.misses > 0) {
			if(!counts.empty()) {
				counts += ", ";
			}
			counts += std::to_string(e.misses) + " a vuoto";
		}
	}
	const std::string suffix = counts.empty() ? std::string() : " (" + counts + ")";

	std::string text;
	if(const message_type* messages = weapon_spell_messages(e.type)) {
		const msg_type& m = all_missed ? messages->miss_msg : messages->hit_msg;
		const char* src = role == CombatViewRole::Attacker ? m.attacker_msg :
						  role == CombatViewRole::Victim ? m.victim_msg : m.room_msg;
		text = dam_text_usable(src) ? src : "";
	}
	if(text.empty()) {
		text = weapon_spell_generic_line(role, all_missed);
	}
	return insert_before_final_punct(text, suffix);
}

/* Riga compatta di una voce per un destinatario (ruolo role), con il
 * [danno] PWP e l'eventuale prefisso "(Nx) " (solo vittima e stanza). */
void compact_send_line(const CompactCombatEntry& e, char_data* to, CombatViewRole role,
					   bool no_miss, const std::string& prefix) {
	if(e.deflect != DeflectKind::None) {
		/* fermato da scudo/globo: nessun danno, niente [0] PWP; resta
		 * visibile anche a chi nasconde i mancati */
		const std::string& text = e.deflect_lines[static_cast<std::size_t>(role)];
		const std::string suffix = e.deflected > 1 ? " (" + compact_times(e.deflected) + ")" : std::string();
		const std::string line = insert_before_final_punct(text, suffix);
		act_to_one(line.c_str(), FALSE, e.ch, nullptr, e.victim, to,
				   role == CombatViewRole::Attacker ? nullptr : prefix.c_str());
		return;
	}
	std::string line;
	if(!e.weapon_spell && e.hits == 0 && e.immunity_msg != nullptr &&
			role == CombatViewRole::Attacker) {
		/* immunita' alle armi: all'attaccante la sua riga, come oggi */
		line = e.immunity_msg;
	}
	else if(e.weapon_spell) {
		line = compact_weapon_spell_line(e, role, no_miss);
	}
	else {
		line = compact_melee_line(e, role, no_miss);
		if(line.empty()) {
			return;
		}
	}
	if(role == CombatViewRole::Attacker && viewer_has_pwp(to, PWP_MODE)) {
		append_pwp_damage(line, "$c0003", false, std::max(0, e.dam));
	}
	else if(role == CombatViewRole::Victim && viewer_has_pwp(to, PWP_MODE)) {
		append_pwp_damage(line, "$c0001", e.dam > 0, std::max(0, e.dam));
	}
	else if(role == CombatViewRole::Room && viewer_has_pwp(to, PWP_ALL_MODE)) {
		append_room_pwp_damage(line, to, e.ch, e.dam);
	}
	act_to_one(line.c_str(), FALSE, e.ch, nullptr, e.victim, to,
			   role == CombatViewRole::Attacker ? nullptr : prefix.c_str());
}

/* Stampa una voce (o la somma di un gruppo di mob uguali, members) a chi
 * la vede compatta nella sua categoria; chi la vede completa ha gia' letto i
 * colpi uno per uno, chi la nasconde non legge niente. count > 1: chi
 * raggruppa i mob legge "(Nx) " a inizio riga, gli altri una riga per mob. */
void compact_print_entry(const CompactCombatEntry& e, int count,
						 const std::vector<CompactCombatEntry>& members) {
	if(!char_is_valid(e.ch) || !char_is_valid(e.victim)) {
		return;
	}
	if(real_roomp(e.ch->in_room) == nullptr) {
		return;
	}
	const std::string prefix = count > 1 ? "(" + std::to_string(count) + "x) " : std::string();
	for_each_combat_viewer(e.ch, e.victim, [&](char_data* to, CombatViewRole role) {
		const CombatLineView view = combat_line_view(to, e.ch, e.victim);
		if(view.mode != combat_view::Mode::Compact) {
			return;
		}
		if(e.weapon_spell && !e.fireshield && view.no_weapon_spell) {
			return;
		}
		if(count > 1 && !view.stack) {
			for(const auto& m : members) {
				if(!char_is_valid(m.ch)) {
					continue;
				}
				const CombatViewRole r = to == m.ch ? CombatViewRole::Attacker :
										 to == m.victim ? CombatViewRole::Victim : CombatViewRole::Room;
				compact_send_line(m, to, r, view.no_miss, std::string());
			}
			return;
		}
		compact_send_line(e, to, role, view.no_miss, prefix);
	});
}

/* Righe "rigenera!" del troll per un colpo, subito, con la stessa
 * visibilita' di DamageEpilog (act con hide_invisible TRUE: vittima,
 * attaccante, stanza dell'attaccante), solo a chi vede completa la riga di
 * quel colpo (categoria di ch su victim). Chi la vede compatta legge la
 * somma del round (compact_print_regen), chi la nasconde niente. NPC =
 * tutto completo. */
void send_regen_lines(char_data* ch, char_data* victim, int regen) {
	if(!char_is_valid(ch) || !char_is_valid(victim) || real_roomp(ch->in_room) == nullptr) {
		return;
	}
	auto wanted = [ch, victim](char_data* to) {
		return combat_line_view(to, ch, victim).mode == combat_view::Mode::Full;
	};
	const std::string pwp = " $c0006[+" + std::to_string(regen) + "]$c0007";
	if(wanted(victim)) {
		std::string to_victim = "Rigeneri!";
		if(viewer_has_pwp(victim, PWP_MODE)) {
			to_victim += pwp;
		}
		act_to_one(to_victim.c_str(), TRUE, victim, nullptr, ch, victim);
	}
	if(wanted(ch)) {
		std::string to_char = "$N rigenera!";
		if(viewer_has_pwp(ch, PWP_MODE)) {
			to_char += pwp;
		}
		act_to_one(to_char.c_str(), TRUE, ch, nullptr, victim, ch);
	}
	for(char_data* to = real_roomp(ch->in_room)->people; to; to = to->next_in_room) {
		if(to != ch && to != victim && wanted(to)) {
			if(viewer_has_pwp(to, PWP_ALL_MODE)) {
				const std::string to_room = "$N rigenera!" + pwp;
				act_to_one(to_room.c_str(), TRUE, ch, nullptr, victim, to);
			}
			else {
				act_to_one("$N rigenera!", TRUE, ch, nullptr, victim, to);
			}
		}
	}
}

/* Rigenerazione sommata del turno per una vittima (tutti gli attaccanti):
 * una riga sola, a chi vede compatta almeno una delle righe su di lei
 * (attackers = attaccanti di quelle righe). Il [+N] PWP lo leggono la
 * vittima e chi l'ha colpita. */
void compact_print_regen(char_data* victim, int regen,
						 const std::vector<char_data*>& attackers) {
	if(!char_is_valid(victim)) {
		return;
	}
	room_data* rp = real_roomp(victim->in_room);
	if(rp == nullptr) {
		return;
	}
	const std::string pwp = " $c0006[+" + std::to_string(regen) + "]$c0007";
	for(char_data* to = rp->people; to; to = to->next_in_room) {
		bool sees_compact = false;
		for(char_data* a : attackers) {
			if(char_is_valid(a) &&
					combat_line_view(to, a, victim).mode == combat_view::Mode::Compact) {
				sees_compact = true;
				break;
			}
		}
		if(!sees_compact) {
			continue;
		}
		std::string line = to == victim ? "Rigeneri!" : "$n rigenera!";
		const bool attacker = std::find(attackers.begin(), attackers.end(), to) != attackers.end();
		if(((to == victim || attacker) && viewer_has_pwp(to, PWP_MODE)) ||
				viewer_has_pwp(to, PWP_ALL_MODE)) {
			line += pwp;
		}
		act_to_one(line.c_str(), TRUE, victim, nullptr, nullptr, to);
	}
}

[[nodiscard]] std::string_view leech_line(int leech, CombatViewRole role) {
	if(leech <= 5) {
		switch(role) {
		case CombatViewRole::Attacker:
			return "Assaggi l'energia vitale di $N.";
		case CombatViewRole::Victim:
			return "$n assaggia la tua energia vitale.";
		case CombatViewRole::Room:
			return "$n assaggia l'energia vitale di $N.";
		}
	}
	else if(leech < 11) {
		switch(role) {
		case CombatViewRole::Attacker:
			return "Assorbi l'energia vitale di $N.";
		case CombatViewRole::Victim:
			return "$n assorbe la tua energia vitale.";
		case CombatViewRole::Room:
			return "$n assorbe l'energia vitale di $N.";
		}
	}
	switch(role) {
	case CombatViewRole::Attacker:
		return "Banchetti con l'energia vitale di $N.";
	case CombatViewRole::Victim:
		return "$n banchetta con la tua energia vitale.";
	case CombatViewRole::Room:
		return "$n banchetta con l'energia vitale di $N.";
	}
	return {};
}

/* Righe del leech vitale dei demoni per un singolo colpo, subito, con la
 * stessa visibilita' dell'attacco. Con include_compact = false stampa solo a
 * chi vede completa la riga (i viewer Compact leggono la somma al flush);
 * con include_compact = true (colpi fuori turno, backstab, a distanza) stampa
 * anche ai viewer Compact. Chi nasconde il combattimento non vede niente. */
void send_leech_lines(char_data* ch, char_data* victim, int leech, bool include_compact) {
	if(!char_is_valid(ch) || !char_is_valid(victim) || real_roomp(ch->in_room) == nullptr) {
		return;
	}
	const std::string pwp = " $c0006[+" + std::to_string(leech) + "]$c0007";
	for_each_combat_viewer(ch, victim, [&](char_data* to, CombatViewRole role) {
		const combat_view::Mode mode = combat_line_view(to, ch, victim).mode;
		if(mode != combat_view::Mode::Full &&
				(!include_compact || mode != combat_view::Mode::Compact)) {
			return;
		}
		std::string line(leech_line(leech, role));
		const bool show_pwp = (role == CombatViewRole::Room)
								  ? viewer_has_pwp(to, PWP_ALL_MODE)
								  : viewer_has_pwp(to, PWP_MODE);
		if(show_pwp) {
			line += pwp;
		}
		act_to_one(line.c_str(), TRUE, ch, nullptr, victim, to);
	});
}

/* Leech vitale sommato del turno per la coppia (ch, victim): una riga sola
 * al flush del round, a chi vede compatta la riga di ch su victim. */
void compact_print_leech(char_data* ch, char_data* victim, int leech) {
	if(!char_is_valid(ch) || !char_is_valid(victim) || real_roomp(ch->in_room) == nullptr) {
		return;
	}
	const std::string pwp = " $c0006[+" + std::to_string(leech) + "]$c0007";
	for_each_combat_viewer(ch, victim, [&](char_data* to, CombatViewRole role) {
		if(combat_line_view(to, ch, victim).mode != combat_view::Mode::Compact) {
			return;
		}
		std::string line(leech_line(leech, role));
		const bool show_pwp = (role == CombatViewRole::Room)
								  ? viewer_has_pwp(to, PWP_ALL_MODE)
								  : viewer_has_pwp(to, PWP_MODE);
		if(show_pwp) {
			line += pwp;
		}
		act_to_one(line.c_str(), TRUE, ch, nullptr, victim, to);
	});
}

/* Voci raggruppabili: stessa vittima, tipo e incantesimo d'arma, attaccanti
 * mob uguali (NPC senza giocatore, stesso nome e short_descr, stessa stanza).
 * I pg non si raggruppano mai. */
[[nodiscard]] bool compact_same_group(const CompactCombatEntry& a, const CompactCombatEntry& b) {
	if(a.ch == b.ch || a.victim != b.victim || a.type != b.type ||
			a.weapon_spell != b.weapon_spell || a.fireshield != b.fireshield ||
			a.deflect != b.deflect) {
		return false;
	}
	if(!char_is_valid(a.ch) || !char_is_valid(b.ch)) {
		return false;
	}
	if(!IS_NPC(a.ch) || !IS_NPC(b.ch) || a.ch->desc != nullptr || b.ch->desc != nullptr ||
			a.ch->in_room != b.ch->in_room || a.ch->master != b.ch->master) {
		/* stesso padrone: per chi guarda la categoria e' la stessa */
		return false;
	}
	auto same = [](const char* x, const char* y) {
		return (x == nullptr || y == nullptr) ? x == y : std::strcmp(x, y) == 0;
	};
	return same(a.ch->player.short_descr, b.ch->player.short_descr) &&
		   same(a.ch->player.name, b.ch->player.name);
}

/* Riepilogo del gruppo (COMBAT SUMMARY): danni inflitti e subiti nel round
 * da ogni membro del gruppo di chi guarda (lui compreso, con seguaci e
 * charmati), per chi l'ha chiesto ed e' in gruppo. Si somma a ogni uscita di
 * voci, qualunque sia la vista delle righe, e si stampa alla chiusura dello
 * scope piu' esterno. viewer non resta mai pendente: compact_combat_forget
 * lo toglie; i membri sono solo chiavi, il nome e' copiato subito. */
struct GroupSummaryMember {
	const char_data* who;
	std::string name;
	int dam;
};

struct GroupSummaryTally {
	char_data* viewer;
	std::vector<GroupSummaryMember> dealt;
	std::vector<GroupSummaryMember> taken;
};

std::vector<GroupSummaryTally> g_group_summary;

[[nodiscard]] std::string group_summary_name(const char_data* c) {
	const char* n = IS_NPC(c) ? c->player.short_descr : GET_NAME(c);
	return n != nullptr ? std::string(n) : std::string("qualcuno");
}

void group_summary_add(std::vector<GroupSummaryMember>& list, const char_data* who, int dam) {
	auto it = std::find_if(list.begin(), list.end(),
						   [who](const GroupSummaryMember& m) {
							   return m.who == who;
						   });
	if(it == list.end()) {
		list.push_back(GroupSummaryMember{who, group_summary_name(who), dam});
	}
	else {
		it->dam += dam;
	}
}

GroupSummaryTally& group_summary_tally(char_data* to) {
	auto it = std::find_if(g_group_summary.begin(), g_group_summary.end(),
						   [to](const GroupSummaryTally& t) {
							   return t.viewer == to;
						   });
	if(it != g_group_summary.end()) {
		return *it;
	}
	g_group_summary.push_back(GroupSummaryTally{to, {}, {}});
	return g_group_summary.back();
}

void compact_tally_viewers(const CompactCombatEntry& e, room_data* rp) {
	for(char_data* to = rp->people; to; to = to->next_in_room) {
		if(to->desc == nullptr || !IS_AFFECTED(to, AFF_GROUP) ||
				!combat_view::summary(combat_view_value(to))) {
			continue;
		}
		const bool dealt = combat_same_group(to, e.ch);
		const bool taken = combat_same_group(to, e.victim);
		if(!dealt && !taken) {
			continue;
		}
		GroupSummaryTally& t = group_summary_tally(to);
		if(dealt) {
			group_summary_add(t.dealt, e.ch, e.dam);
		}
		if(taken) {
			group_summary_add(t.taken, e.victim, e.dam);
		}
	}
}

void compact_tally_summary(const std::vector<CompactCombatEntry>& out) {
	for(const auto& e : out) {
		if(e.hits <= 0 || e.dam <= 0 || e.deflected > 0 ||
				!char_is_valid(e.ch) || !char_is_valid(e.victim)) {
			continue;
		}
		room_data* rp = real_roomp(e.ch->in_room);
		if(rp != nullptr) {
			compact_tally_viewers(e, rp);
		}
		if(e.victim->in_room != e.ch->in_room) {
			room_data* vrp = real_roomp(e.victim->in_room);
			if(vrp != nullptr) {
				compact_tally_viewers(e, vrp);
			}
		}
	}
}

/* Una lista del riepilogo: "<prefisso>$c0015Nome $c0011N$c0008, ..." dal
 * danno piu' alto, con "(tot. N)" se i membri sono almeno due. Va a capo
 * oltre kGroupSummaryWidth caratteri visibili (senza i codici colore), con le
 * righe seguenti rientrate sotto il primo nome. */
constexpr std::size_t kGroupSummaryWidth = 75;

void send_group_summary_list(char_data* viewer, std::string_view prefix, std::size_t prefix_vis,
							 std::vector<GroupSummaryMember> list, std::string_view num_color) {
	std::stable_sort(list.begin(), list.end(),
					 [](const GroupSummaryMember& a, const GroupSummaryMember& b) {
						 return a.dam > b.dam;
					 });
	std::string line(prefix);
	std::size_t vis = prefix_vis;
	auto wrap = [&]() {
		line += "$c0007";
		act_to_one(line.c_str(), FALSE, viewer, nullptr, nullptr, viewer);
		line.assign(prefix_vis, ' ');
		vis = prefix_vis;
	};
	long long total = 0;
	for(std::size_t i = 0; i < list.size(); ++i) {
		const std::string num = std::to_string(list[i].dam);
		const std::size_t item_vis = list[i].name.size() + 1 + num.size();
		if(i > 0) {
			line += "$c0008,";
			++vis;
			if(vis + 1 + item_vis > kGroupSummaryWidth) {
				wrap();
			}
			else {
				line += ' ';
				++vis;
			}
		}
		line += "$c0015" + list[i].name + " ";
		line += num_color;
		line += num;
		vis += item_vis;
		total += list[i].dam;
	}
	if(list.size() >= 2) {
		const std::string tot = std::to_string(total);
		const std::size_t tot_vis = 6 + tot.size() + 1; /* "(tot. N)" */
		if(vis + 1 + tot_vis > kGroupSummaryWidth) {
			wrap();
			line += "$c0008(tot. ";
		}
		else {
			line += "$c0008 (tot. ";
		}
		line += num_color;
		line += tot + "$c0008)";
	}
	line += "$c0007";
	act_to_one(line.c_str(), FALSE, viewer, nullptr, nullptr, viewer);
}

void compact_print_summaries() {
	if(g_group_summary.empty()) {
		return;
	}
	std::vector<GroupSummaryTally> out;
	out.swap(g_group_summary);
	for(auto& t : out) {
		if((t.dealt.empty() && t.taken.empty()) || !char_is_valid(t.viewer)) {
			continue;
		}
		if(!t.dealt.empty()) {
			/* "[Gruppo] Inflitti: " = 19 visibili */
			send_group_summary_list(t.viewer, "$c0006[Gruppo] $c0003Inflitti: ", 19,
									std::move(t.dealt), "$c0011");
			/* subiti incolonnati sotto gli inflitti */
			if(!t.taken.empty()) {
				send_group_summary_list(t.viewer, "$c0006[Gruppo] $c0001Subiti:   ", 19,
										std::move(t.taken), "$c0009");
			}
		}
		else {
			send_group_summary_list(t.viewer, "$c0006[Gruppo] $c0001Subiti: ", 17,
									std::move(t.taken), "$c0009");
		}
	}
}

/* Toglie dalla lista le voci per cui pred e' vero e le stampa. Prima le
 * tolgo e poi stampo: la stampa non deve vedere la lista a meta'. */
template <typename Pred>
void compact_flush_if(Pred&& pred) {
	if(g_compact_entries.empty()) {
		return;
	}
	std::vector<CompactCombatEntry> out;
	auto it = g_compact_entries.begin();
	while(it != g_compact_entries.end()) {
		if(pred(*it)) {
			out.push_back(*it);
			it = g_compact_entries.erase(it);
		}
		else {
			++it;
		}
	}
	compact_tally_summary(out);
	/* Mob uguali: le voci si sommano in quella del primo colpo (l'ordine
	 * resta quello dei primi colpi); counts = quanti mob nel gruppo, anche
	 * quelli che hanno mancato tutto; members = le voci singole, per chi non
	 * raggruppa. */
	std::vector<CompactCombatEntry> groups;
	std::vector<int> counts;
	std::vector<std::vector<CompactCombatEntry>> members;
	for(const auto& e : out) {
		bool merged = false;
		for(std::size_t g = 0; g < groups.size(); ++g) {
			if(compact_same_group(groups[g], e)) {
				groups[g].hits += e.hits;
				groups[g].misses += e.misses;
				groups[g].dam += e.dam;
				groups[g].regen += e.regen;
				groups[g].leech += e.leech;
				groups[g].deflected += e.deflected;
				groups[g].dodges += e.dodges;
				if(groups[g].immunity_msg == nullptr) {
					groups[g].immunity_msg = e.immunity_msg;
				}
				++counts[g];
				members[g].push_back(e);
				merged = true;
				break;
			}
		}
		if(!merged) {
			groups.push_back(e);
			counts.push_back(1);
			members.push_back({e});
		}
	}
	for(std::size_t i = 0; i < groups.size(); ++i) {
		compact_print_entry(groups[i], counts[i], members[i]);
		/* Dopo l'ultima voce di (ch, victim): una sola riga di leech dei demoni
		 * con il totale del round (anche se usa tipi d'attacco diversi). */
		bool last_of_pair = true;
		int leech = 0;
		for(std::size_t j = 0; j < groups.size(); ++j) {
			if(groups[j].ch == groups[i].ch && groups[j].victim == groups[i].victim) {
				leech += groups[j].leech;
				if(j > i) {
					last_of_pair = false;
				}
			}
		}
		if(last_of_pair && leech > 0) {
			compact_print_leech(groups[i].ch, groups[i].victim, leech);
		}
		/* Dopo l'ultima voce della vittima: una sola riga di rigenerazione
		 * con il totale (tutti gli attaccanti, mischia + incantesimi d'arma). */
		bool last_of_victim = true;
		int regen = 0;
		std::vector<char_data*> attackers;
		for(std::size_t j = 0; j < groups.size(); ++j) {
			if(groups[j].victim == groups[i].victim) {
				regen += groups[j].regen;
				attackers.push_back(groups[j].ch);
				if(j > i) {
					last_of_victim = false;
				}
			}
		}
		if(last_of_victim && regen > 0) {
			compact_print_regen(groups[i].victim, regen, attackers);
		}
	}
}

void compact_flush_all() {
	compact_flush_if([](const CompactCombatEntry&) {
		return true;
	});
}

/* Voci in cui ch attacca o viene colpito. */
void compact_flush_char(const char_data* ch) {
	compact_flush_if([ch](const CompactCombatEntry& e) {
		return e.ch == ch || e.victim == ch;
	});
}

/* Fuori da un turno (nessuno scope aperto) la riga esce subito. */
void compact_flush_if_idle() {
	if(g_compact_scope_depth == 0) {
		compact_flush_all();
		compact_print_summaries();
	}
}

/* Il colpo si puo' raccogliere: attaccante e vittima diversi e nella stessa
 * stanza. Le armi a distanza restano colpo per colpo. */
[[nodiscard]] bool compact_recordable(const char_data* ch, const char_data* victim) {
	return ch != victim && ch->in_room != NOWHERE && ch->in_room == victim->in_room;
}

/* Nuova voce in coda. Il rimbalzo del fireshield va subito dopo l'ultima
 * voce del colpo che l'ha provocato (attaccante = victim, vittima = ch),
 * cosi' in compatta esce sempre sotto i colpi dell'attaccante. */
void compact_push_entry(CompactCombatEntry entry) {
	auto pos = g_compact_entries.end();
	if(entry.fireshield) {
		for(auto it = g_compact_entries.begin(); it != g_compact_entries.end(); ++it) {
			if(it->ch == entry.victim && it->victim == entry.ch && !it->fireshield) {
				pos = std::next(it);
			}
		}
	}
	g_compact_entries.insert(pos, std::move(entry));
}

void compact_record(char_data* ch, char_data* victim, int type, bool weapon_spell,
					bool fireshield, bool hit_ok, int dam, const char* immunity_msg) {
	for(auto& e : g_compact_entries) {
		if(e.ch == ch && e.victim == victim && e.type == type && e.weapon_spell == weapon_spell &&
				e.fireshield == fireshield && e.deflect == DeflectKind::None) {
			if(hit_ok) {
				++e.hits;
				e.dam += std::max(0, dam);
			}
			else {
				++e.misses;
			}
			if(immunity_msg != nullptr) {
				e.immunity_msg = immunity_msg;
			}
			return;
		}
	}
	compact_push_entry(CompactCombatEntry{
		ch, victim, type, weapon_spell, fireshield, hit_ok ? 1 : 0, hit_ok ? 0 : 1,
		hit_ok ? std::max(0, dam) : 0, immunity_msg, 0, 0, DeflectKind::None, 0, {}, 0});
}

/* Incantesimo d'arma fermato da una protezione: una voce per
 * (attaccante, vittima, incantesimo, protezione), il conteggio sale a ogni
 * proc fermato allo stesso modo. Mai sommata ai colpi a segno/mancati. */
void compact_record_deflect(char_data* ch, char_data* victim, int type, DeflectKind kind,
							bool fireshield, const std::array<std::string, 3>& lines) {
	for(auto& e : g_compact_entries) {
		if(e.ch == ch && e.victim == victim && e.type == type && e.weapon_spell &&
				e.fireshield == fireshield && e.deflect == kind) {
			++e.deflected;
			return;
		}
	}
	compact_push_entry(CompactCombatEntry{
		ch, victim, type, true, fireshield, 0, 0, 0, nullptr, 0, 0, kind, 1, lines, 0});
}

/* Schivata completa del monaco: si somma alla voce normale di mischia
 * (ch, victim, type), senza toccare colpi, mancati e danno. */
void compact_record_dodge(char_data* ch, char_data* victim, int type) {
	for(auto& e : g_compact_entries) {
		if(e.ch == ch && e.victim == victim && e.type == type && !e.weapon_spell &&
				!e.fireshield && e.deflect == DeflectKind::None) {
			++e.dodges;
			return;
		}
	}
	compact_push_entry(CompactCombatEntry{
		ch, victim, type, false, false, 0, 0, 0, nullptr, 0, 0, DeflectKind::None, 0, {}, 1});
}

/* Rigenerazione del troll dopo un colpo gia' contato in una voce compatta
 * (mischia, o incantesimo dell'arma di ch): si somma alla voce e la riga
 * esce con lei. false = nessuna voce (fuori turno, colpo non raccolto):
 * il chiamante stampa subito come sempre. */
[[nodiscard]] bool compact_add_regen(const char_data* ch, const char_data* victim,
									 int attacktype, int regen) {
	if(g_compact_scope_depth <= 0 || g_compact_entries.empty()) {
		return false;
	}
	const bool melee = attacktype >= TYPE_HIT && attacktype < TYPE_RANGE_WEAPON;
	const bool fireshield = !melee && g_fireshield_rebound_caster != nullptr &&
							g_fireshield_rebound_caster == ch;
	const bool weapon_spell = !melee && (fireshield || (g_weapon_spell_caster != nullptr &&
							  g_weapon_spell_caster == ch));
	if(!melee && !weapon_spell) {
		return false;
	}
	for(auto& e : g_compact_entries) {
		if(e.ch == ch && e.victim == victim && e.type == attacktype &&
				e.weapon_spell == weapon_spell && e.fireshield == fireshield &&
				e.deflect == DeflectKind::None) {
			e.regen += regen;
			return true;
		}
	}
	return false;
}

/* Leech vitale del demone dopo un colpo di mischia gia' contato in una voce
 * compatta: si somma alla voce e la riga esce con lei al flush del turno.
 * false = nessuna voce (fuori turno, backstab, colpo a distanza): il
 * chiamante stampa subito ai viewer Full e Compact. */
[[nodiscard]] bool compact_add_leech(const char_data* ch, const char_data* victim,
									 int attacktype, int leech) {
	if(g_compact_scope_depth <= 0 || g_compact_entries.empty()) {
		return false;
	}
	if(attacktype < TYPE_HIT || attacktype >= TYPE_RANGE_WEAPON) {
		return false;
	}
	for(auto& e : g_compact_entries) {
		if(e.ch == ch && e.victim == victim && e.type == attacktype &&
				!e.weapon_spell && !e.fireshield && e.deflect == DeflectKind::None) {
			e.leech += leech;
			return true;
		}
	}
	return false;
}
} // namespace

CompactCombatScope::CompactCombatScope() {
	++g_compact_scope_depth;
}

CompactCombatScope::~CompactCombatScope() {
	if(g_compact_scope_depth > 1) {
		--g_compact_scope_depth;
		return;
	}
	/* scope piu' esterno: escono le righe del turno e i riepiloghi */
	g_compact_scope_depth = 0;
	compact_flush_all();
	compact_print_summaries();
	g_no_new_effect_shown.clear();
}

void compact_combat_forget(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	g_no_new_effect_shown.erase(std::remove(g_no_new_effect_shown.begin(),
			g_no_new_effect_shown.end(), ch), g_no_new_effect_shown.end());
	if(!g_compact_entries.empty()) {
		compact_flush_char(ch);
	}
	/* riepilogo in sospeso: chi lascia la stanza o il mondo lo perde (dopo il
	 * flush, che potrebbe avergli appena sommato qualcosa) */
	g_group_summary.erase(std::remove_if(g_group_summary.begin(), g_group_summary.end(),
										 [ch](const GroupSummaryTally& t) {
											 return t.viewer == ch;
										 }),
						  g_group_summary.end());
}

/* Incantesimo d'arma che non aggiunge nulla (bersaglio gia' afflitto): in
 * vista "Mine" compatta il messaggio "non succede nulla di nuovo" esce una
 * sola volta per round, non a ogni colpo. true = va mostrato. */
bool CombatCompactShouldShowNoNewEffect(struct char_data* ch) {
	if(ch == nullptr || g_weapon_spell_caster != ch || g_compact_scope_depth <= 0) {
		return true;  /* lancio manuale o fuori round: comportamento normale */
	}
	const char_data* who = (ch->desc && ch->desc->original) ? ch->desc->original : ch;
	if(combat_view::mode(who->player.combat_view, combat_view::Category::Mine)
			!= combat_view::Mode::Compact) {
		return true;  /* vista completa: ogni colpo */
	}
	if(std::find(g_no_new_effect_shown.begin(), g_no_new_effect_shown.end(), ch)
			!= g_no_new_effect_shown.end()) {
		return false;  /* gia' mostrato in questo round */
	}
	g_no_new_effect_shown.push_back(ch);
	return true;
}

void dam_message(int dam, char_data* ch, char_data* victim,
				 int w_type, int location, int display_dam, const char* to_char_override,
				 bool compact_recorded) {
	/* display_dam negativo = mostra dam; in PWP mai sotto 0 */
	const int shown_dam = std::max(0, display_dam < 0 ? dam : display_dam);

	/* w_type parte da TYPE_HIT; fuori tabella (non succede: DamageMessages
	   chiama solo con TYPE_HIT..TYPE_RANGE_WEAPON) si usa TYPE_HIT. */
	std::size_t weapon_index = 0;
	if(w_type >= TYPE_HIT && static_cast<std::size_t>(w_type - TYPE_HIT) < std::size(attack_hit_text)) {
		weapon_index = static_cast<std::size_t>(w_type - TYPE_HIT);
	}
	const attack_hit_type& weapon_text = attack_hit_text[weapon_index];

	obj_data* const wield = ch->equipment[WIELD];
	const DamMessageTier& tier = dam_message_tier(dam);

	/* Una sola chiamata: il lato a caso (number(0, 1)) e' lo stesso per
	   stanza, attaccante e vittima. */
	const DamMessageWords words{weapon_text.plural, weapon_text.singular,
								LocationHitText(victim, location)};

	const std::string to_room = expand_dam_template(tier.to_room, words);

	std::string to_char = (to_char_override != nullptr)
						  ? std::string(to_char_override)
						  : expand_dam_template(tier.to_char, words);
	if(viewer_has_pwp(ch, PWP_MODE)) {
		append_pwp_damage(to_char, "$c0003", false, shown_dam);
	}

	std::string to_victim = expand_dam_template(tier.to_victim, words);
	if(viewer_has_pwp(victim, PWP_MODE)) {
		append_pwp_damage(to_victim, "$c0001", shown_dam > 0, shown_dam);
	}

	/* Riga per riga secondo le opzioni di chi la riceve (COMBAT), nella
	 * categoria della riga: nascosta niente, compatta il riassunto del turno
	 * (se il colpo e' raccolto), chi nasconde i mancati salta il "manca".
	 * La riga d'immunita' dell'attaccante non e' un semplice mancato: resta. */
	const bool is_miss = dam <= 0;
	for_each_combat_viewer(ch, victim, [&](char_data* to, CombatViewRole role) {
		const CombatLineView view = combat_line_view(to, ch, victim);
		if(view.mode == combat_view::Mode::Hidden) {
			return;
		}
		if(compact_recorded && view.mode == combat_view::Mode::Compact) {
			return;
		}
		const bool override_line = role == CombatViewRole::Attacker && to_char_override != nullptr;
		if(is_miss && !override_line && view.no_miss) {
			return;
		}
		if(role == CombatViewRole::Room && viewer_has_pwp(to, PWP_ALL_MODE)) {
			std::string room_pwp = to_room;
			append_room_pwp_damage(room_pwp, to, ch, shown_dam);
			act_to_one(room_pwp.c_str(), false, ch, wield, victim, to);
			return;
		}
		const std::string& line = role == CombatViewRole::Attacker ? to_char :
								  role == CombatViewRole::Victim ? to_victim : to_room;
		act_to_one(line.c_str(), false, ch, wield, victim, to);
	});
}

int DamCheckDeny(struct char_data* ch, struct char_data* victim, int type) {
	if(!char_is_valid(victim)) {
		mudlog(LOG_SYSERR, "DamCheckDeny: invalid victim (type %d)", type);
		return TRUE;
	}
	if(!char_is_valid(ch)) {
		mudlog(LOG_SYSERR, "DamCheckDeny: invalid attacker against %s (type %d)",
			   GET_NAME(victim), type);
		return TRUE;
	}
	if(GET_POS(victim) == POSITION_DEAD) {
		mudlog(LOG_SYSERR, "GET_POS(%s) == POSITION_DEAD in DamCheckDeny fight.cpp", GET_NAME(victim));
		return TRUE;
	}
	if(room_blocks_violence(ch, type)) {
		mudlog(LOG_SYSERR, "damage %s vs %s called in PEACEFUL room", GET_NAME(ch), GET_NAME(victim));
		return TRUE; /* negato */
	}
	return FALSE;
}

int DamDetailsOk(struct char_data* ch, struct char_data* v, int dam, int type) {

	if(dam < 0) {
		return(FALSE);
	}

	/* we check this already I think, be sure to keep an eye out. msw */
	if(type != TYPE_RANGE_WEAPON &&
			(type < TYPE_GENERIC_FIRST || type > TYPE_GENERIC_LAST) &&
			ch->in_room != v->in_room) {
		return(FALSE);
	}

	if(ch == v && type != SPELL_POISON && type != SPELL_HEAT_STUFF &&
			type != SPELL_CHANGE_FORM &&       /*ACIDUS shock change_form */
			(type < TYPE_GENERIC_FIRST || type > TYPE_GENERIC_LAST) &&
			type != TYPE_SUFFERING) {
		return(FALSE);
	}

	if(MOUNTED(ch)) {
		if(MOUNTED(ch) == v) {
			FallOffMount(ch, v);
			Dismount(ch, MOUNTED(ch), POSITION_SITTING);
		}
	}

	return(TRUE);
}


int SetCharFighting(struct char_data* ch, struct char_data* v) {
	if(v != ch && !fight_forbidden(ch, v) && /* Blocco minimo */ GET_POS(ch) > POSITION_STUNNED && !ch->specials.fighting &&
			v->attackers < 6) {
		set_fighting(ch, v);
		/*GET_POS(ch) = POSITION_FIGHTING;*/
		return(TRUE);
	}
	return(FALSE);
}


int SetVictFighting(struct char_data* ch, struct char_data* v) {

	if(v != ch && !fight_forbidden(ch, v) && /* Blocco minimo */ GET_POS(v) > POSITION_STUNNED && !v->specials.fighting &&
			ch->attackers < 6) {
		set_fighting(v, ch);
		/*GET_POS(v) = POSITION_FIGHTING;*/
		return(TRUE);
	}
	return(FALSE);
}

/* Ultimo colpo fermato da WeaponCheck (immunita' alle armi): la riga per
 * l'attaccante ("ignora il tuo stupido attacco", "colpo inefficace"), oppure
 * nullptr. Impostato da DamageTrivia, letto e azzerato da DamageMessages,
 * che la da' al posto del "manchi" cosi' l'attaccante legge una riga sola. */
static const char* g_weapon_immunity_msg = nullptr;

/* Ultimo colpo annullato da un'immunita' totale al tipo di danno (PreProcDam).
 * Impostato da DamageTrivia, letto e azzerato da DamageMessages. */
static bool g_damage_immunity = false;

namespace {

/* Testi d'immunita' per tipo di danno ($B, $D, $L: genere della vittima). */
const DenyLines* immunity_type_lines(unsigned long bit) {
	static const DenyLines kFire{
		"Le tue fiamme avvolgono $N, che vi resta immers$B come fosse nat$B dal fuoco.",
		"Le fiamme di $n ti avvolgono come un mantello senza bruciarti.",
		"$N emerge dalle fiamme di $n senza una sola ustione."};
	static const DenyLines kCold{
		"Il tuo gelo si abbatte su $N, ma l'inverno non ha nulla da insegnar$D.",
		"Il gelo di $n ti avvolge. Lo conosci da sempre.",
		"La brina di $n ricopre $N, che non ha nemmeno un brivido."};
	static const DenyLines kElec{
		"Il tuo fulmine centra $N e $D scivola lungo il corpo fino a terra, innocuo.",
		"Il fulmine di $n ti attraversa e si scarica a terra. Non senti che un formicolio.",
		"Il fulmine di $n centra $N e si scarica a terra in un lampo innocuo."};
	static const DenyLines kAcid{
		"Il tuo acido investe $N, sfrigola e scivola via senza intaccarl$B.",
		"L'acido di $n ti cola addosso fumando, ma la tua pelle non cede.",
		"L'acido di $n fuma su $N e gocciola a terra senza intaccarl$B."};
	static const DenyLines kForce{
		"La tua magia si abbatte su $N e si sfalda in polvere di luce, senza scalfirl$B.",
		"La magia di $n si abbatte su di te e si sfalda in polvere di luce.",
		"La magia di $n si sfalda in polvere di luce contro $N, senza scalfirl$B."};
	static const DenyLines kRadiant{
		"La luce divina avvolge $N, ma non trova in $L nulla da purificare.",
		"La luce emessa da $n ti avvolge, ma non trova in te nulla da purificare.",
		"La luce emessa da $n avvolge $N e si spegne: non vi trova nulla da purificare."};
	static const DenyLines kPsychic{
		"Ti spingi nella mente di $N e trovi soltanto un muro: liscio, freddo, senza crepe.",
		"Il pensiero di $n bussa alla tua mente e trova la porta sbarrata.",
		"$N sostiene senza battere ciglio lo sguardo di $n."};
	static const DenyLines kThunder{
		"Il tuo tuono esplode addosso a $N, che non arretra di un passo.",
		"Il tuono di $n ti esplode addosso. Lo senti rimbombare, ma non ti scuote.",
		"Il tuono di $n esplode su $N, che resta sald$B al suo posto."};
	static const DenyLines kNecrotic{
		"La tua magia necrotica afferra $N, ma non trova vita da consumare.",
		"Il tocco della morte di $n ti sfiora. Sei gia' oltre la sua portata.",
		"L'ombra di $n si stringe attorno a $N e si dissolve senza trovare vita da consumare."};
	static const DenyLines kPoison{
		"Il tuo veleno raggiunge il sangue di $N e vi si spegne, inerte.",
		"Senti il veleno di $n scorrerti nelle vene, debole come acqua.",
		"$N non mostra il minimo segno del veleno di $n."};
	static const DenyLines kSlash{
		"La tua lama morde $N, ma non apre ferita: e' come colpire la roccia.",
		"La lama di $n ti colpisce, ma non riesce a ferirti.",
		"La lama di $n colpisce $N senza riuscire a ferirl$B."};
	static const DenyLines kPierce{
		"La tua punta trova $N, ma si arresta come contro la pietra.",
		"La punta di $n ti raggiunge e si ferma, incapace di penetrare.",
		"La punta di $n raggiunge $N e si ferma, incapace di penetrare."};
	static const DenyLines kBlunt{
		"Il tuo colpo si abbatte su $N con un tonfo sordo, senza farl$B vacillare.",
		"Il colpo di $n ti si abbatte addosso, ma non vacilli nemmeno.",
		"Il colpo di $n si abbatte su $N con un tonfo sordo, senza farl$B vacillare."};

	switch(bit) {
	case IMM_FIRE:    return &kFire;
	case IMM_COLD:    return &kCold;
	case IMM_ELEC:    return &kElec;
	case IMM_ACID:    return &kAcid;
	case IMM_ENERGY:  return &kForce;
	case IMM_RADIANT: return &kRadiant;
	case IMM_PSYCHIC: return &kPsychic;
	case IMM_THUNDER: return &kThunder;
	case IMM_DRAIN:   return &kNecrotic;
	case IMM_POISON:  return &kPoison;
	case IMM_SLASH:   return &kSlash;
	case IMM_PIERCE:  return &kPierce;
	case IMM_BLUNT:   return &kBlunt;
	default:          return nullptr;
	}
}

/* Incantesimi con un testo d'immunita' proprio, al posto di quello del tipo. */
const DenyLines* immunity_spell_lines(int type) {
	static const DenyLines kMeteor{
		"Le tue meteore si schiantano su $N senza scalfirl$B.",
		"Le meteore di $n si schiantano su di te senza scalfirti.",
		"Le meteore di $n si schiantano su $N senza scalfirl$B."};

	switch(type) {
	case SPELL_METEOR_SWARM: return &kMeteor;
	default:                 return nullptr;
	}
}

const DenyLines* immunity_lines(int type) {
	if(const DenyLines* lines = immunity_spell_lines(type)) {
		return lines;
	}
	return immunity_type_lines(DamageTypeImmunityBit(type));
}

} // namespace

bool ImmunityMessages(struct char_data* ch, struct char_data* v, int type) {
	if(ch == nullptr || v == nullptr || ch == v || !char_is_valid(ch) || !char_is_valid(v)) {
		return false;
	}
	const DenyLines* lines = immunity_lines(type);
	if(lines == nullptr) {
		return false;
	}
	std::string to_char = lines->to_char;
	if(viewer_has_pwp(ch, PWP_MODE)) {
		append_pwp_damage(to_char, "$c0003", false, 0);
	}
	std::string to_vict = lines->to_vict;
	if(viewer_has_pwp(v, PWP_MODE)) {
		append_pwp_damage(to_vict, "$c0001", false, 0);
	}
	/* Incantesimo dell'arma: rispetta le opzioni COMBAT di chi guarda. */
	const bool from_weapon = g_weapon_spell_caster != nullptr && g_weapon_spell_caster == ch;
	const bool from_fireshield = g_fireshield_rebound_caster != nullptr &&
								 g_fireshield_rebound_caster == ch;
	for_each_combat_viewer(ch, v, [&](char_data* to, CombatViewRole role) {
		if(from_weapon || from_fireshield) {
			const CombatLineView view = combat_line_view(to, ch, v);
			if(view.mode == combat_view::Mode::Hidden ||
					(from_weapon && !from_fireshield && view.no_weapon_spell)) {
				return;
			}
		}
		if(role == CombatViewRole::Room && viewer_has_pwp(to, PWP_ALL_MODE)) {
			std::string room_pwp = lines->to_room;
			append_room_pwp_damage(room_pwp, to, ch, 0);
			act_to_one(room_pwp.c_str(), FALSE, ch, nullptr, v, to);
			return;
		}
		const char* line = role == CombatViewRole::Attacker ? to_char.c_str() :
						   role == CombatViewRole::Victim ? to_vict.c_str() : lines->to_room;
		act_to_one(line, FALSE, ch, nullptr, v, to);
	});
	return true;
}

/* Poteri psionici: non sono magia, l'anti magic shell non li ferma.
 * Non stanno in IsMagicSpell perche' li' decidono anche l'assorbimento. */
static bool is_psionic_attack(int type) {
	switch(type) {
	case SKILL_PSIONIC_BLAST:
	case SKILL_MIND_BURN:
	case SKILL_PSYCHIC_CRUSH:
	case SKILL_ULTRA_BLAST:
	case SKILL_DISINTEGRATE:
		return true;
	default:
		return false;
	}
}

/* Messaggi di un attacco fermato da scudo/globo/protezione psionica.
 * Incantesimo lanciato a mano: act() subito, come sempre. Incantesimo
 * dell'arma (WeaponSpell): rispetta le opzioni COMBAT di chi guarda
 * (nascosto, niente incantesimi d'arma, completo subito, compatto in una
 * riga raggruppata a fine turno). */
static void DeflectMessages(char_data* ch, char_data* v, int type, DeflectKind kind,
							const std::string& to_char, const std::string& to_vict,
							const std::string& to_room) {
	const bool from_fireshield = g_fireshield_rebound_caster != nullptr &&
								 g_fireshield_rebound_caster == ch && ch != v;
	const bool from_weapon = !from_fireshield && g_weapon_spell_caster != nullptr &&
							 g_weapon_spell_caster == ch && ch != v;
	if(!from_weapon && !from_fireshield) {
		act(to_room.c_str(), FALSE, ch, nullptr, v, TO_NOTVICT);
		act(to_char.c_str(), FALSE, ch, nullptr, v, TO_CHAR);
		act(to_vict.c_str(), FALSE, ch, nullptr, v, TO_VICT);
		return;
	}
	const bool compact = compact_recordable(ch, v);
	if(compact) {
		compact_record_deflect(ch, v, type, kind, from_fireshield, {to_char, to_vict, to_room});
	}
	for_each_combat_viewer(ch, v, [&](char_data* to, CombatViewRole role) {
		const CombatLineView view = combat_line_view(to, ch, v);
		if(view.mode == combat_view::Mode::Hidden || (from_weapon && view.no_weapon_spell) ||
				(compact && view.mode == combat_view::Mode::Compact)) {
			return;
		}
		const std::string& line = role == CombatViewRole::Attacker ? to_char :
								  role == CombatViewRole::Victim ? to_vict : to_room;
		act_to_one(line.c_str(), FALSE, ch, nullptr, v, to);
	});
	if(compact) {
		compact_flush_if_idle();
	}
}

/* Schivata completa del monaco (MonkDodge) sul colpo in corso di HitVictim:
 * DamageMessages stampa la schivata al posto del mancato. Solo confronto di
 * puntatori, azzerato al primo uso e all'uscita dalla guardia. */
namespace {
const char_data* g_monk_dodge_attacker = nullptr;
const char_data* g_monk_dodge_victim = nullptr;

class MonkDodgeGuard {
public:
	MonkDodgeGuard(const char_data* ch, const char_data* v, bool active) {
		if(active) {
			g_monk_dodge_attacker = ch;
			g_monk_dodge_victim = v;
		}
	}
	~MonkDodgeGuard() {
		g_monk_dodge_attacker = nullptr;
		g_monk_dodge_victim = nullptr;
	}
	MonkDodgeGuard(const MonkDodgeGuard&) = delete;
	MonkDodgeGuard& operator=(const MonkDodgeGuard&) = delete;
};

[[nodiscard]] bool take_monk_dodge(const char_data* ch, const char_data* v) {
	if(g_monk_dodge_attacker == nullptr || g_monk_dodge_attacker != ch ||
			g_monk_dodge_victim != v) {
		return false;
	}
	g_monk_dodge_attacker = nullptr;
	g_monk_dodge_victim = nullptr;
	return true;
}

/* Righe della schivata del monaco con le opzioni COMBAT di chi guarda:
 * nascosta niente, completa subito, compatta sommata alla riga del turno
 * dell'attacco (visibile anche con nomiss). */
void MonkDodgeMessages(char_data* ch, char_data* v, int type) {
	const std::string to_char = "$N schiva l'attacco.";
	const std::string to_vict = "Schivi l'attacco.";
	const std::string to_room = "$N schiva l'attacco di $n.";
	const bool compact = type != TYPE_RANGE_WEAPON && compact_recordable(ch, v);
	if(compact) {
		compact_record_dodge(ch, v, type);
	}
	for_each_combat_viewer(ch, v, [&](char_data* to, CombatViewRole role) {
		const CombatLineView view = combat_line_view(to, ch, v);
		if(view.mode == combat_view::Mode::Hidden ||
				(compact && view.mode == combat_view::Mode::Compact)) {
			return;
		}
		std::string line = role == CombatViewRole::Attacker ? to_char :
						   role == CombatViewRole::Victim ? to_vict : to_room;
		/* [0] PWP come sui mancati */
		if(role == CombatViewRole::Attacker && viewer_has_pwp(to, PWP_MODE)) {
			append_pwp_damage(line, "$c0003", false, 0);
		}
		else if(role == CombatViewRole::Victim && viewer_has_pwp(to, PWP_MODE)) {
			append_pwp_damage(line, "$c0001", false, 0);
		}
		else if(role == CombatViewRole::Room && viewer_has_pwp(to, PWP_ALL_MODE)) {
			append_room_pwp_damage(line, to, ch, 0);
		}
		act_to_one(line.c_str(), FALSE, ch, nullptr, v, to);
	});
	if(compact) {
		compact_flush_if_idle();
	}
}
} // namespace

int DamageTrivia(struct char_data* ch, struct char_data* v,
				 int dam, int type, int location, int* stuff_dam) {

	int classe=-1;
	int dummy,result;
	g_weapon_immunity_msg = nullptr;
	g_damage_immunity = false;
	if(stuff_dam != nullptr) {
		*stuff_dam = -1; /* -1 = niente danni all'eq */
	}
	if((type == TYPE_SUFFERING) || (type == SPELL_CHANGE_FORM)) { /*ACIDUS shock change_form */
		return(dam);
	}

	// ACIDUS modifica per berserk in gruppo
	if((v->master == ch) && !IS_SET(ch->specials.affected_by2, AFF2_BERSERK)) {
		stop_follower(v);
	}

	if(IS_AFFECTED(ch, AFF_INVISIBLE) || IS_AFFECTED2(ch, AFF2_ANIMAL_INVIS)) {
		appear(ch);
	}

	if(IS_AFFECTED(ch, AFF_SNEAK)) {
		affect_from_char(ch, SKILL_SNEAK);
	}

	if(IS_AFFECTED(ch, AFF_HIDE)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_HIDE);
	}

	if(IS_AFFECTED(v, AFF_SANCTUARY)) {
		dam = MAX((int)(dam / 2), 0);    /* Max 1/2 damage when sanct'd */
	}
	if(leviathan_scale_absorbs(ch, v)) {
		dam = MAX(dam / 2, 0);
	}

	if(IS_SET(ch->specials.affected_by2, AFF2_BERSERK)
			&& type >= TYPE_HIT) { /*chec to see if berserked and using a weapon */
		dam = berserkdambonus(ch, dam);       /* More damage if berserked */
	}
	/*
	 * Eccezioni attaccante per PreProcDam (monk bypass / barb tetto resi).
	 * Solo danno fisico (IsPhysicalCombatDamage): spell/breath/magia usano
	 * resistenze normali. Non usare HasClass sugli NPC: torna quasi sempre
	 * TRUE ("tutte le classi"). PC/poly: HasClass. NPC: ACT_MONK / ACT_BARBARIAN.
	 */
	WEARING_N(ch, dummy, result);
	const unsigned carried =
		static_cast<unsigned>(IS_CARRYING_N(ch)) + static_cast<unsigned>(result);
	const bool unarmed_monk_load =
		!((ch->equipment[WIELD]) &&
		  (ch->equipment[WIELD]->obj_flags.type_flag == ITEM_WEAPON)) &&
		!((ch->equipment[HOLD]) &&
		  (ch->equipment[HOLD]->obj_flags.type_flag == ITEM_WEAPON)) &&
		(carried < static_cast<unsigned>(MONK_MAX_RENT) + 5u);
	const bool att_is_pc = IS_PC(ch); /* include ACT_POLYSELF */
	const bool att_monk = att_is_pc ? HasClass(ch, CLASS_MONK)
									: IS_SET(ch->specials.act, ACT_MONK);
	const bool att_barb = att_is_pc ? HasClass(ch, CLASS_BARBARIAN)
									: IS_SET(ch->specials.act, ACT_BARBARIAN);
	if(IsPhysicalCombatDamage(type)) {
		if(att_monk && unarmed_monk_load) {
			classe = CLASS_MONK;
		}
		if(att_barb) {
			classe = CLASS_BARBARIAN; /* priorita' su monk se entrambi */
		}
	}
	const int dam_before_resist = dam;
	dam = PreProcDam(v, type, dam, classe);
	g_damage_immunity = dam_before_resist > 0 && dam == 0 && IsDamageImmune(v, type, classe);


	/* Blocco minimo (DamageTrivia non rifattorizzata): stessa condizione di combat_denied_notify. */
	if(pk_blocked(ch, v)) {
		act("Il tuo attacco verso $N non ha effetto!", FALSE, ch, nullptr, v, TO_CHAR);
		act("L'attacco di $n non ha effetto!", FALSE, ch, nullptr, v, TO_VICT);
		dam = -1;
	}

	/* shield makes you immune to magic missle! */
	/* Una sola protezione per colpo: appena una ferma l'attacco (dam < 0)
	 * le successive non controllano ne' stampano piu' niente. */
	if(dam >= 0 && affected_by_spell(v, SPELL_SHIELD) && type == SPELL_MAGIC_MISSILE) {
		DeflectMessages(ch, v, type, DeflectKind::Shield,
						"Lo scudo di $N devia il tuo missile magico!",
						"Il tuo scudo devia il missile magico di $n!",
						"Il missile magico di $n e' deviato dallo scudo di $N!");
		dam = -1;
	}

	if(dam >= 0 && affected_by_spell(v, SKILL_TOWER_IRON_WILL) &&
			type == SKILL_PSIONIC_BLAST) {
		DeflectMessages(ch, v, type, DeflectKind::IronWill,
						"Lo scudo psionico di $N lo protegge dal tuo attacco!",
						"La tua protezione psionica ti protegge dall'attacco di $n!",
						"L'attacco psionico di $n e' ignorato da $N!");
		dam = -1;
	}

	/* we check for prot from breath weapons here */
	if(dam >= 0 && type >= FIRST_BREATH_WEAPON && type <= LAST_BREATH_WEAPON) {
		int right_protection=FALSE;

		if(affected_by_spell(v,SPELL_PROT_DRAGON_BREATH)) {
			/* immune to all breath */
			right_protection = TRUE;
		}
		else if(affected_by_spell(v,SPELL_PROT_BREATH_FIRE) &&
				type == SPELL_FIRE_BREATH) {
			right_protection = TRUE;
		}
		else if(affected_by_spell(v,SPELL_PROT_BREATH_GAS) &&
				type == SPELL_GAS_BREATH) {
			right_protection = TRUE;
		}
		else if(affected_by_spell(v,SPELL_PROT_BREATH_FROST) &&
				type == SPELL_FROST_BREATH) {
			right_protection = TRUE;
		}
		else if(affected_by_spell(v,SPELL_PROT_BREATH_ACID) &&
				type == SPELL_ACID_BREATH) {
			right_protection = TRUE;
		}
		else if(affected_by_spell(v,SPELL_PROT_BREATH_ELEC) &&
				type == SPELL_LIGHTNING_BREATH) {
			right_protection = TRUE;
		}

		if(right_protection) {
			act("$N sorride come parte del soffio e' deviato dal suo globo "
				"protettivo!", FALSE, ch, 0, v, TO_NOTVICT);
			act("Il globo protettivo di $N devia parte del tuo soffio!", FALSE, ch,
				0, v, TO_CHAR);
			act("Il tuo globo protettivo devia parte del soffio di $n!", FALSE, ch,
				0, v, TO_VICT);
			dam = (int)dam/4;  /* 1/4 half damage */
		}

	} /* else non-breath type hit/spell */
	else if(dam >= 0) {
		if(anti_magic_shields(ch, v) &&
				IsMagicSpell(type) && !is_psionic_attack(type)) {
			SpellNameIt sn = spell_name_it(type);
			std::string nome_fallback;
			if(sn.nome == nullptr) {
				nome_fallback = "incantesimo " + spell_display_name(type, true);
				sn = {nome_fallback.c_str(), false, false};
			}
			const std::string art = con_articolo(sn);
			const std::string tuo = maiuscola(con_tuo(sn));
			const std::string spegne = sn.plurale ? "si spengono" : "si spegne";
			DeflectMessages(ch, v, type, DeflectKind::AntiMagic,
							tuo + " " + spegne + " contro il globo anti-magia di $N!",
							maiuscola(art) + " di $n " + spegne + " contro il tuo globo anti-magia!",
							"$N ridacchia mentre " + art + " di $n " + spegne +
							" sul suo globo anti-magia!");
			dam = -1;
		}
		else if(affected_by_spell(v, SPELL_GLOBE_MINOR_INV) &&
				type < TYPE_HIT && spell_info[ type ].min_level_magic < 6
				&& spell_info[ type ].spell_pointer) { // SALVO se torna 0 non sono nella spell_list.h
			/* minor globe: immune a spell mage livello 1-5 */
			const std::string sn = spell_display_name(type, true);
			DeflectMessages(ch, v, type, DeflectKind::GlobeMinor,
							"Il globo di $N devia il tuo " + sn + "!",
							"Il tuo globo devia " + sn + " di $n!",
							"$N ridacchia mentre " + sn + " di $n svanisce sul suo globo!");
			dam = -1;
		}
		/* major globe: immune a spell mage livello 5-10 (con entrambi i
		 * globi un solo messaggio: quello del minore, se basta) */
		else if(affected_by_spell(v,SPELL_GLOBE_MAJOR_INV) && type < TYPE_HIT &&
				spell_info[type].min_level_magic < 11
				&& spell_info[ type ].spell_pointer) { // SALVO se torna 0 non sono nella spell_list.h
			const std::string sn = spell_display_name(type, true);
			DeflectMessages(ch, v, type, DeflectKind::GlobeMajor,
							"Il globo di $N devia completamente il tuo " + sn + "!",
							"Il tuo globo devia completamente " + sn + " di $n!",
							"$N ride mentre " + sn + " di $n rimbalza sul suo globo!");
			dam = -1;
		}
	} /* was not breath spell */

	if(dam < 0) {
		g_damage_immunity = false; /* globo, scudo, PK: hanno gia' il loro messaggio */
	}

	if(dam > -1) {
		const int dam_before_immunity = dam;
		const char* immunity_msg = nullptr;
		dam = WeaponCheck(ch, v, type, dam, &immunity_msg);
		/* immunita' alle armi (+1..+4, non magiche): il colpo non passa,
		 * DamageMessages deve dare il mancato e non il colpo assorbito */
		if(dam == 0 && dam_before_immunity > 0) {
			g_weapon_immunity_msg = immunity_msg;
		}

		/* danni all'eq col danno di adesso (dopo WeaponCheck, prima di
		 * life-saver, cavalcatura e mana shield), come prima. Con stuff_dam
		 * il chiamante li applica dopo DamageMessages, cosi' "cade a terra
		 * in frantumi" esce dopo la riga del colpo che rompe il pezzo. */
		if(stuff_dam != nullptr) {
			*stuff_dam = dam;
		}
		else {
			DamageStuff(v, type, dam, location);
		}

		dam=MAX(dam,0);


		/*
		 *  check if this hit will send the target over the edge to -hits
		 */
		if(GET_HIT(v) - dam < 1) {
			if(IS_AFFECTED(v, AFF_LIFE_PROT)) {
				const bool obj_broken = BreakLifeSaverObj(v);
				dam = 0;
				GET_HIT(v) = GET_MAX_HIT(v);
				/* Se v e' un mob e nessun oggetto si e' rotto, il flag e'
				 * innato (da file): lo si consuma, cosi' salva una sola volta.
				 * Per un PG il bit sparisce da solo via unequip_char. */
				if(!obj_broken && IS_NPC(v)) {
					REMOVE_BIT(v->specials.affected_by, AFF_LIFE_PROT);
				}
				if(number(1,55)>GetMaxLevel(v)) {
					act("La mano di Alar scende su di te e"
						" ti allontana dalla mischia",FALSE,
						v,0,0,TO_CHAR);
					act("La mano di Alar scende su $n e"
						" l$b allontana dalla mischia",FALSE,
						v,0,0,TO_ROOM);
					stop_fighting(v);
					char_from_room(v);
					char_to_room(v,GET_HOME(v));
					do_look(v,"room",CMD_LOOK);
				}
			}

			if(MOUNTED(v)) {
				if(!RideCheck(v, -(dam / 2))) {
					FallOffMount(v, MOUNTED(v));
					WAIT_STATE(v, PULSE_VIOLENCE * 2);   // mount
					Dismount(v, MOUNTED(v), POSITION_SITTING);
				}
			}
			else if(RIDDEN(v)) {
				if(!RideCheck(RIDDEN(v), -dam)) {
					FallOffMount(RIDDEN(v), v);
					WAIT_STATE(RIDDEN(v), PULSE_VIOLENCE * 2);     // mount
					Dismount(RIDDEN(v), v, POSITION_SITTING);
				}
			}
		}
	}

	if(dam > 0) {
		dam = AbsorbManaShieldDamage(v, dam, type);
	}

	return(dam);
}

DamageResult DoDamage(struct char_data* ch, struct char_data* v, int dam, int type, int location) {

	/* Qui si toglie solo la vita e si aggiorna la posizione. Il rimbalzo del
	 * fireshield NON parte piu' da qui: va dopo DamageMessages (vedi
	 * FireshieldRebound), cosi' il messaggio del colpo esce per primo.
	 * Per questo DoDamage ritorna sempre AllLiving. */
	if(dam >= 0) {
		GET_HIT(v) -=dam;
		alter_hit(v,0);
		update_pos(v);
		if(dam > 0 && g_hit_applied_dam == 0 &&
				ch == g_hit_applied_attacker && v == g_hit_applied_victim) {
			g_hit_applied_dam = dam;
		}
	}

	return AllLiving;
}

namespace {

/**
 * Rimbalzo del fireshield di v sul colpo normale di ch (type fra TYPE_HIT e
 * TYPE_SUFFERING). Va chiamato dopo DamageMessages e prima di DamageEpilog.
 * Parte solo se il danno finale e' > 0 (un colpo a vuoto non rimbalza).
 * Ritorna SubjectDead se il rimbalzo ha ucciso ch: in quel caso ch puo' essere
 * gia' stato liberato (free_char) e il chiamante non deve piu' leggerlo.
 */
DamageResult FireshieldRebound(struct char_data* ch, struct char_data* v,
							   int dam, int type, int location) {
	if(dam <= 0 || ch == v || type < TYPE_HIT || type >= TYPE_SUFFERING) {
		return AllLiving;
	}
	/* Se il colpo ha gia' ucciso v, il fireshield non rimbalza: evita la
	 * morte reciproca (v resterebbe DEAD ma non estratto, perche'
	 * DamageEpilog non viene chiamato dopo SubjectDead). */
	if(GET_POS(v) <= POSITION_DEAD) {
		return AllLiving;
	}
	if(!IS_AFFECTED(v, AFF_FIRESHIELD) || IS_AFFECTED(ch, AFF_FIRESHIELD)) {
		return AllLiving;
	}

	DamageResult rebound = AllLiving;
	{
		/* il rimbalzo segue le opzioni COMBAT (compatta: una riga a fine
		 * turno sotto i colpi di ch), ma non e' un incantesimo d'arma */
		FireshieldReboundGuard fireshield_guard(v);
		rebound = damage(v, ch, dam, SPELL_FIREBALL, location);
	}

	/* Se il rimbalzo ha ucciso ch, die() lo ha gia' estratto e un NPC e'
	 * stato liberato con free(): prima di leggere GET_POS(ch) controllo
	 * che sia ancora valido. */
	if(rebound == VictimDead && !char_is_valid(ch)) {
		return SubjectDead;
	}
	if(GET_POS(ch) == POSITION_DEAD) {
		return SubjectDead;
	}
	return AllLiving;
}

} // namespace

/**
* FLYP 20180221: demon leech + balancing
**/
int leechResult(struct char_data* ch, int dam) {
	int leech = 0;
	int chNumClass = 0;
	int baseLeech = 5;

	chNumClass = HowManyClasses(ch);

	int wisBonus = wis_app[(int)GET_RWIS(ch) ].bonus;
	int maxLevel = GetMaxLevel(ch);
	baseLeech =  MAX((maxLevel + wisBonus)/10, 1);

	if(HasClass(ch, CLASS_MAGIC_USER)) {
		leech += baseLeech * 3;
	}
	if(HasClass(ch, CLASS_THIEF)) {
		leech += baseLeech *2;
	}
	if(HasClass(ch, CLASS_WARRIOR)) {
		leech += baseLeech * 0;
	}

	switch(chNumClass) {
	case 3:
	// we don't have 3class demon. we left this switch here for future evolution (if happens)
	case 2:
		leech = leech/3;
		break;
	default:
		// right now do nothing..
		break;
	}

	leech = MIN(dice(1,leech), dam);
	return leech;
}


void DamageMessages(struct char_data* ch, struct char_data* v, int dam,
					int attacktype, int location, int dam_req) {
	int nr, max_hit, i, j;
	struct message_type* messages;

	/* Skill/spell RIUSCITO (dam_req > 0) ma danno finale ridotto a 0
	 * (sanctuary, scudo, immunita'...): testo di colpo, non di fallimento.
	 * Il fallimento chiama damage() con 0 (dam_req == 0) -> miss.
	 * Non vale per i colpi d'arma (TYPE_HIT..TYPE_RANGE_WEAPON): un colpo di
	 * mischia o a distanza ridotto a 0 si legge e si conta come mancato. */
	const bool melee_type = attacktype >= TYPE_HIT && attacktype <= TYPE_RANGE_WEAPON;
	/* Immunita' totale al tipo di danno: testo d'immunita' al posto del colpo.
	 * Per i colpi d'arma solo la riga dell'attaccante (come WeaponCheck). */
	const bool damage_immune = g_damage_immunity && dam == 0;
	g_damage_immunity = false;
	const char* immunity_msg = g_weapon_immunity_msg;
	g_weapon_immunity_msg = nullptr;
	if(immunity_msg == nullptr && damage_immune && melee_type) {
		if(const DenyLines* lines = immunity_lines(attacktype)) {
			immunity_msg = lines->to_char;
		}
	}
	const bool immunity_block = immunity_msg != nullptr;
	const bool hit_ok_zero = (dam == 0 && dam_req > 0 && !immunity_block && !melee_type);

	/* Vittima morta da un colpo che non e' di mischia: le righe compatte
	 * ancora in sospeso su di lei escono prima del messaggio di morte. */
	if(!melee_type && !g_compact_entries.empty() && char_is_valid(v) &&
			GET_POS(v) == POSITION_DEAD) {
		compact_flush_char(v);
	}

	/* kick/springleap: testo col danno FINALE da qui. Con dam_req == 0 non stampa
	 * (miss esplicito: kick_messages(..., -1) in act.off). Assorbito a 0: lo
	 * stampa off_kick_strike con kick_messages(..., 0) = hit. */
	if(attacktype == SKILL_KICK) {
		if(dam > 0 && char_is_valid(ch) && char_is_valid(v)) {
			kick_messages(ch, v, dam);
		}
		return;
	}
	else if(attacktype == SPELL_EARTHQUAKE) {
		/* Terremoto: testo col danno FINALE (dopo immunita', scudi, spellpower).
		 * Con dam <= 0 lo stampa spell_earthquake (una volta sola). Niente
		 * return: lo switch sotto (shock, wimpy...) deve girare lo stesso. */
		if(damage_immune) {
			ImmunityMessages(ch, v, attacktype);
		}
		else if(dam > 0 && char_is_valid(ch) && char_is_valid(v)) {
			earthquake_messages(ch, v, dam);
		}
	}
	else if(attacktype >= TYPE_HIT && attacktype <= TYPE_RANGE_WEAPON) {
		if(!char_is_valid(ch) || !char_is_valid(v)) {
			return;
		}
		/* Colpo d'arma ridotto a 0 (sanctuary, armatura...): mancato. */
		/* immunita': vittima e stanza leggono il mancato, l'attaccante la
		 * riga dell'immunita' al posto del suo "manchi". */
		/* Schivata completa del monaco: la sua riga al posto del mancato. */
		if(dam == 0 && take_monk_dodge(ch, v)) {
			MonkDodgeMessages(ch, v, attacktype);
			return;
		}
		/* Visualizzazione compatta: il colpo si conta per la riga di fine
		 * turno (le armi a distanza restano colpo per colpo). */
		const bool compact = attacktype != TYPE_RANGE_WEAPON && compact_recordable(ch, v);
		if(compact) {
			compact_record(ch, v, attacktype, false, false, dam > 0 || hit_ok_zero, dam, immunity_msg);
		}
		dam_message(hit_ok_zero ? 1 : dam, ch, v, attacktype, location, dam, immunity_msg,
					compact);
		if(compact) {
			if(GET_POS(v) == POSITION_DEAD) {
				/* colpo mortale: la riga compatta esce prima della morte */
				compact_flush_char(v);
			}
			else {
				compact_flush_if_idle();
			}
		}
		/* do not wanna frag the bow, frag the arrow instead! */
		if(ch->equipment[ WIELD ] && attacktype != TYPE_RANGE_WEAPON) {
			BrittleCheck(ch,v, dam);
		}
	}
	else if(damage_immune && ImmunityMessages(ch, v, attacktype)) {
		/* immunita' al tipo di danno: niente riga di colpo da myst.dam */
	}
	else {

		for(i = 0; i < MAX_MESSAGES; i++) {
			if(fight_messages[i].a_type == attacktype) {
				nr=dice(1,fight_messages[i].number_of_attacks);

				for(j=1,messages=fight_messages[i].msg; (j<nr)&&(messages); j++) {
					messages=messages->next;
				}

				if(!IS_NPC(v) && (GetMaxLevel(v) > MAX_MORT)) {
					/* tick a 0 di veleno/calore/sofferenza: niente, come il miss sotto */
					if(dam == 0 && !hit_ok_zero && damage_over_time_type(attacktype)) {
						continue;
					}
					if(ch != v && dam_text_usable(messages->god_msg.attacker_msg)) {
						std::string to_char = messages->god_msg.attacker_msg;
						if(viewer_has_pwp(ch, PWP_MODE)) {
							append_pwp_damage(to_char, "$c0003", false, std::max(0, dam));
						}
						act(to_char.c_str(), FALSE, ch, ch->equipment[WIELD], v, TO_CHAR);
					}
					if(dam_text_usable(messages->god_msg.victim_msg)) {
						std::string to_victim = messages->god_msg.victim_msg;
						if(viewer_has_pwp(v, PWP_MODE)) {
							append_pwp_damage(to_victim, "$c0001", dam > 0, std::max(0, dam));
						}
						act(to_victim.c_str(), FALSE, ch, ch->equipment[WIELD], v, TO_VICT);
					}
					if(dam_text_usable(messages->god_msg.room_msg)) {
						send_room_damage_line(messages->god_msg.room_msg,
											  FALSE, ch, ch->equipment[WIELD], v, dam);
					}
				}
				else {
					/* die/hit con colpo riuscito, miss con dam == 0 (dam < 0 niente) */
					const msg_type* text = nullptr;
					bool is_miss = false;
					bool is_death = false;
					if(dam > 0 || hit_ok_zero) {
						is_death = GET_POS(v) == POSITION_DEAD;
						text = is_death ? &messages->die_msg : &messages->hit_msg;
					}
					else if(dam == 0 && !damage_over_time_type(attacktype)) {
						/* veleno/calore/sofferenza a 0 punti (rigenerazione che
						 * pareggia, immortali): nessun "mancato" */
						text = &messages->miss_msg;
						is_miss = true;
					}
					if(text != nullptr) {
						std::string to_char = text->attacker_msg ? text->attacker_msg : "";
						if(viewer_has_pwp(ch, PWP_MODE)) {
							append_pwp_damage(to_char, "$c0003", false, std::max(0, dam));
						}
						std::string to_victim = text->victim_msg ? text->victim_msg : "";
						if(viewer_has_pwp(v, PWP_MODE)) {
							append_pwp_damage(to_victim, "$c0001", dam > 0, std::max(0, dam));
						}
						/* Incantesimo dell'arma (WeaponSpell) che non uccide: riga
						 * per riga secondo le opzioni di chi guarda. La morte si
						 * vede sempre per intero. */
						const bool from_fireshield = !is_death && g_fireshield_rebound_caster != nullptr &&
													 g_fireshield_rebound_caster == ch && ch != v;
						const bool from_weapon = !is_death && g_weapon_spell_caster != nullptr &&
												 g_weapon_spell_caster == ch && ch != v;
						if(from_weapon || from_fireshield) {
							const bool compact = compact_recordable(ch, v);
							if(compact) {
								compact_record(ch, v, attacktype, true, from_fireshield, !is_miss, dam, nullptr);
							}
							const char* room_line = text->room_msg;
							for_each_combat_viewer(ch, v, [&](char_data* to, CombatViewRole role) {
								const CombatLineView view = combat_line_view(to, ch, v);
								if(view.mode == combat_view::Mode::Hidden ||
										(compact && view.mode == combat_view::Mode::Compact) ||
										(!from_fireshield && view.no_weapon_spell) ||
										(is_miss && view.no_miss)) {
									return;
								}
								const char* const src = role == CombatViewRole::Attacker ? text->attacker_msg :
														role == CombatViewRole::Victim ? text->victim_msg : room_line;
								if(!dam_text_usable(src)) {
									return;
								}
								if(role == CombatViewRole::Room && viewer_has_pwp(to, PWP_ALL_MODE)) {
									std::string room_pwp = room_line;
									append_room_pwp_damage(room_pwp, to, ch, dam);
									act_to_one(room_pwp.c_str(), FALSE, ch, ch->equipment[WIELD], v, to);
									return;
								}
								const char* line = role == CombatViewRole::Attacker ? to_char.c_str() :
												   role == CombatViewRole::Victim ? to_victim.c_str() : room_line;
								act_to_one(line, FALSE, ch, ch->equipment[WIELD], v, to);
							});
							if(compact) {
								compact_flush_if_idle();
							}
						}
						else {
							if(ch != v && dam_text_usable(text->attacker_msg)) {
								act(to_char.c_str(), FALSE, ch, ch->equipment[WIELD], v, TO_CHAR);
							}
							if(dam_text_usable(text->victim_msg)) {
								act(to_victim.c_str(), FALSE, ch, ch->equipment[WIELD], v, TO_VICT);
							}
							if(dam_text_usable(text->room_msg)) {
								send_room_damage_line(text->room_msg, FALSE, ch, ch->equipment[WIELD], v, dam);
							}
						}
					}
				}
			} /* fight messages == atk type */
		}
	}
	switch(GET_POS(v)) {
	case POSITION_MORTALLYW:
		act("$n is mortally wounded, and will die soon, if not aided.",
			TRUE, v, 0, 0, TO_ROOM);
		send_to_char("$c0009You are mortally wounded, and will die soon, if not "
					 "aided.\n", v);
		break;
	case POSITION_INCAP:
		act("$n is incapacitated and will slowly die, if not aided.",
			TRUE, v, 0, 0, TO_ROOM);
		send_to_char("$c0009You are incapacitated and you will slowly die, if "
					 "not aided.\n", v);
		break;
	case POSITION_STUNNED:
		act("$n is stunned, but will probably regain consciousness again.",
			TRUE, v, 0, 0, TO_ROOM);
		send_to_char("$c0009You're stunned, but you will probably regain "
					 "consciousness again.\n", v);
		break;
	case POSITION_DEAD:
		break;

	default:  /* >= POSITION SLEEPING */

		max_hit=hit_limit(v);

		if(dam > (max_hit/5)) {
			/* ALAR: system shock */

			act("That Really $c0010HURT!$c0007",FALSE, v, 0, 0, TO_CHAR);
			if(con_app[(int)GET_CON(v)].shock<number(1,120-GetMaxLevel(v))) {
				act("$c0010La paura ti paralizza!!!$c0007",FALSE, v, 0, 0, TO_CHAR);
				act("$c0010La paura paralizza $n!!!$c0007",FALSE, v, 0, 0, TO_ROOM);
				stop_fighting(v);
				WAIT_STATE(v,PULSE_VIOLENCE); // hurt
			}

		}
		if(GET_HIT(v) < max_hit / 5 && GET_HIT(v) > 0  && GET_HIT(v) < 50) {
			act("You wish that your wounds would stop $c0010BLEEDING$c0007 so much!",
				FALSE,v,0,0,TO_CHAR);
		}

		if(!IS_WAITING(v) &&
				((IS_NPC(v) && IS_SET(v->specials.act, ACT_WIMPY)) ||
				 (!IS_NPC(v) && IS_SET(v->specials.act, PLR_WIMPY)
				  && GET_HIT(v)<v->specials.WimpyLevel))) {
			std::string flee_cmd = "flee";
			command_interpreter(v, flee_cmd.data());
		}
		if(MOUNTED(v)) {
			/* chance they fall off */
			RideCheck(v, -(dam / 2));
		}
		if(RIDDEN(v)) {
			/* chance the rider falls off */
			RideCheck(RIDDEN(v), (0 - dam));
		}
		break;
	}
}


namespace {
/**
 * Uccisioni e XP accumulate nel pulse corrente, per PG (vedi flush_kill_summary):
 * solo = uccisioni da solo, group = parti di esperienza di gruppo.
 */
struct KillSummary {
	/* tributo pagato al principe (nome come lo vede il vassallo) */
	std::string tribute_to;
	int tribute_paid_kills = 0;
	long long tribute_paid_xp = 0;
	/* tributi ricevuti, per nome del vassallo come lo vede il principe */
	std::map<std::string, std::pair<int, long long>> tribute_from;
	int solo_kills = 0;
	long long solo_xp = 0;
	int group_kills = 0;
	long long group_xp = 0;
};

std::unordered_map<const char_data*, KillSummary>& kill_summaries() {
	static std::unordered_map<const char_data*, KillSummary> summaries;
	return summaries;
}

void send_solo_summary(char_data* ch, const KillSummary& summary) {
	if(summary.solo_kills == 1) {
		act(("La tua esperienza e' aumentata di " + format_thousands(summary.solo_xp) + " punti.").c_str(),
			false, ch, nullptr, nullptr, TO_CHAR);
	}
	else if(summary.solo_kills > 1) {
		act(("Hai ucciso " + std::to_string(summary.solo_kills) + " nemici e guadagnato " +
			 format_thousands(summary.solo_xp) + " punti esperienza.").c_str(),
			false, ch, nullptr, nullptr, TO_CHAR);
	}
}

void send_group_summary(char_data* ch, const KillSummary& summary) {
	if(summary.group_kills == 1) {
		act(("La tua parte di esperienza e' di " + format_thousands(summary.group_xp) + " punti.").c_str(),
			false, ch, nullptr, nullptr, TO_CHAR);
	}
	else if(summary.group_kills > 1) {
		act(("La tua parte: " + std::to_string(summary.group_kills) + " uccisioni, " +
			 format_thousands(summary.group_xp) + " punti esperienza in tutto.").c_str(),
			false, ch, nullptr, nullptr, TO_CHAR);
	}
}

void send_tribute_summary(char_data* ch, const KillSummary& summary) {
	if(summary.tribute_paid_kills == 1) {
		act(("Paghi il giusto tributo di esperienza (" + format_thousands(summary.tribute_paid_xp) +
			 " punti) a " + summary.tribute_to + "!").c_str(), false, ch, nullptr, nullptr, TO_CHAR);
	}
	else if(summary.tribute_paid_kills > 1) {
		act(("Paghi a " + summary.tribute_to + " il tributo di " + std::to_string(summary.tribute_paid_kills) +
			 " uccisioni: " + format_thousands(summary.tribute_paid_xp) + " punti esperienza in tutto.").c_str(),
			false, ch, nullptr, nullptr, TO_CHAR);
	}
	for(const auto& entry : summary.tribute_from) {
		const int kills = entry.second.first;
		const long long xp = entry.second.second;
		if(kills == 1) {
			act(("Ricevi da " + entry.first + " un tributo di esperienza (" + format_thousands(xp) +
				 " punti)!").c_str(), false, ch, nullptr, nullptr, TO_CHAR);
		}
		else {
			act(("Ricevi da " + entry.first + " il tributo di " + std::to_string(kills) + " uccisioni: " +
				 format_thousands(xp) + " punti esperienza in tutto.").c_str(),
				false, ch, nullptr, nullptr, TO_CHAR);
		}
	}
}
} // namespace

void add_tribute_summary(char_data* vassal, char_data* prince, long long quota) {
	auto& summaries = kill_summaries();
	KillSummary& paid = summaries[vassal];
	paid.tribute_to = PERS(prince, vassal);
	++paid.tribute_paid_kills;
	paid.tribute_paid_xp += quota;
	std::pair<int, long long>& received = summaries[prince].tribute_from[PERS(vassal, prince)];
	++received.first;
	received.second += quota;
}

void add_kill_summary(char_data* ch, long long exp) {
	KillSummary& summary = kill_summaries()[ch];
	++summary.solo_kills;
	summary.solo_xp += exp;
}

void add_group_share_summary(char_data* ch, long long exp) {
	KillSummary& summary = kill_summaries()[ch];
	++summary.group_kills;
	summary.group_xp += exp;
}

void flush_kill_summary(char_data* ch) {
	auto& summaries = kill_summaries();
	const auto it = summaries.find(ch);
	if(it == summaries.end()) {
		return;
	}
	const KillSummary summary = it->second;
	summaries.erase(it);
	send_solo_summary(ch, summary);
	send_group_summary(ch, summary);
	send_tribute_summary(ch, summary);
}

void clear_kill_summaries() {
	kill_summaries().clear();
}

int DamageEpilog(struct char_data* ch, struct char_data* victim,
				 int killedbytype, int dam) {
	int exp, regenerate = 0;
	char buf[256];
	struct room_data* rp;

	if(IS_LINKDEAD(victim)) {
		if(GET_POS(victim) != POSITION_DEAD) {
			do_flee(victim,"\0",0);
			return(FALSE);
		}
		else {
			die(victim, killedbytype, ch);
			return(TRUE);
		}
	}

	if(!AWAKE(victim))
		if(victim->specials.fighting) {
			stop_fighting(victim);
		}

	if(GET_POS(victim) == POSITION_DEAD) {
		/* special for no-death rooms */
		if((rp = real_roomp(victim->in_room))) {
			if(rp->funct)
				if((rp->funct)(victim, 0, "", rp, EVENT_DEATH)) {
					return TRUE;
				}

			if(IS_SET(rp->room_flags, NO_DEATH)) {
				GET_HIT(victim) = GET_MAX_HIT(victim) / 2;
				alter_hit(victim,0);
				GET_POS(victim) = POSITION_STANDING;
				if(!special(victim, CMD_FLEE, "")) {
					act("La magia di questa stanza impedisce a $n di morire e $d infonde "
						"nuova energia.", FALSE, victim, NULL, NULL, TO_ROOM);
					act("La magia di questa stanza ti impedisce di morire e ti infonde "
						"nuova energia.", FALSE, victim, NULL, NULL, TO_CHAR);
					do_flee(victim, "", 0);
				}
				return(TRUE);
			}
			act("$c0015$n is dead! $c0011R.I.P.", TRUE, victim, 0, 0, TO_ROOM);
			send_to_char("$c0008You are dead!  Sorry...\n", victim);
		}


		if(ch->specials.fighting == victim) {
			stop_fighting(ch);
		}
		if(IS_NPC(victim) && !IS_SET(victim->specials.act, ACT_POLYSELF) &&
				victim != ch) {
			if(IS_AFFECTED(ch, AFF_GROUP)) {
				group_gain(ch, victim);
			}
			else {
				/* Calculate level-difference bonus */
				exp = GET_EXP(victim);

				exp = MAX(exp, 1);

				if(!IS_PC(victim)) {
					char_data* xp_to = ch;
					if(IS_NPC(ch) && IS_AFFECTED(ch, AFF_CHARM) && ch->master != nullptr &&
					   IS_PC(ch->master) && ch->master->in_room == ch->in_room) {
						xp_to = ch->master;
					}
					exp = RatioExp(xp_to, victim, exp);
					exp = ExpCaps(xp_to, 0, exp, victim); /* bug fix for non_grouped peoples */

					if(gain_exp_delta(xp_to, exp) > 0 && !IS_IMMORTAL(xp_to)) {
						add_kill_summary(xp_to, exp);
					}
				}
				change_alignment(ch, victim);
			}
		}


		if(IS_PC(victim)) {
			if(victim == ch) {
				switch(killedbytype) {
				case SPELL_POISON:
					sprintf(buf, "%s e' stat%s uccis%s dal veleno a %s\n\r",
							GET_NAME(victim), SSLF(victim), SSLF(victim),
							victim->in_room > -1 ?
							(real_roomp(victim->in_room))->name : "Nowere");
					break;
				case TYPE_SUFFERING:
					sprintf(buf, "%s e' mort%s di sofferenza.\n\r",
							GET_NAME(victim), SSLF(victim));
					break;
				case SPELL_HEAT_STUFF:
					sprintf(buf, "%s e' mort%s bruciat%s dal suo equipaggiamento.\n\r",
							GET_NAME(victim), SSLF(victim), SSLF(victim));
					break;
				case SPELL_CHANGE_FORM: /* ACIDUS shock da change form */
					sprintf(buf, "%s e' stat%s uccis%s dal trauma della mutazione.\n\r",
							GET_NAME(victim), SSLF(victim), SSLF(victim));
					break;
				default:
					sprintf(buf, "%s e' mort%s\n\r", GET_NAME(victim),
							SSLF(victim));
				}

                if(IS_POLY(victim))
                {
                    victim->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                    if(!IS_SET(victim->desc->original->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(victim->desc->original->specials.act, PLR_ACHIE);
                    }
                }
                else
                {
                    victim->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                    if(!IS_SET(victim->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(victim->specials.act, PLR_ACHIE);
                    }
                }
                CheckAchie(victim, ACHIE_DEATH, OTHER_ACHIE);

				/* global death messages */
				send_to_all(buf);
			}
			else { /* victim != ch */
				if(!IS_PC(ch)) {
					/* killed by npc */

					if(IS_MURDER(victim)) {
						REMOVE_BIT(victim->player.user_flags,MURDER_1);
					}

					/* same here, with stole */
					if(IS_STEALER(victim)) {
						REMOVE_BIT(victim->player.user_flags,STOLE_1);
					}

                    if(IS_POLY(victim))
                    {
                        victim->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                        if(!IS_SET(victim->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(victim->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        victim->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                        if(!IS_SET(victim->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(victim->specials.act, PLR_ACHIE);
                        }
                    }
                    CheckAchie(victim, ACHIE_DEATH, OTHER_ACHIE);

					sprintf(buf, "%s e' stat%s uccis%s da %s a %s\n\r",
							GET_NAME(victim), SSLF(victim), SSLF(victim),
							ch->player.short_descr,
							victim->in_room > -1 ?
							(real_roomp(victim->in_room))->name : "Nowhere");

					/* global death messages */
				}
				else {
					/* killed by PC */
					if(IS_PC(victim)) {
						if(!IS_IMMORTAL(victim)) {
							SET_BIT(ch->player.user_flags,MURDER_1);
							mudlog(LOG_PLAYERS, "Setting MURDER bit on %s for killing %s.",
								   GET_NAME(ch),GET_NAME(victim));

						}
					}

                // Racekill Achievement in PvP
                    if(IS_POLY(ch))
                    {
                        if(GET_RACE(victim) == RACE_HUMAN)
                        {
                            ch->desc->original->specials.achievements[RACESLAYER_ACHIE][RACE_HUMAN] += 1;
                        }
                        else if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
                        {
                            // da togliere il commento se attivi gli achievement per ogni razza
                            // ch->desc->original->specials.achievements[RACESLAYER_ACHIE][GET_RACE(victim)] += 1;
                        }

                        //if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
						if(GET_RACE(victim) <= GROUP_HUMANOID)
                        {
                            ch->desc->original->specials.achievements[RACESLAYER_ACHIE][race_achievement(GET_RACE(victim))] += 1;
                        }
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        if(GET_RACE(victim) == RACE_HUMAN)
                        {
                            ch->specials.achievements[RACESLAYER_ACHIE][RACE_HUMAN] += 1;
                        }
                        else if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
                        {
                            // da togliere il commento se attivi gli achievement per ogni razza
                            // ch->specials.achievements[RACESLAYER_ACHIE][GET_RACE(victim)] += 1;
                        }

                        //if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
						if(GET_RACE(victim) <= GROUP_HUMANOID)
                        {
                            ch->specials.achievements[RACESLAYER_ACHIE][race_achievement(GET_RACE(victim))] += 1;
                        }
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                        }
                    }
                    CheckAchie(ch, race_achievement(GET_RACE(victim)), RACESLAYER_ACHIE);
                    if(GET_RACE(victim) == RACE_HUMAN)
                    {
                        CheckAchie(ch, RACE_HUMAN, RACESLAYER_ACHIE);
                    }

                // Pkill Achievement
                    if(IS_PC(victim) && !IS_IMMORTALE(ch))
                    {
                        if((GetMaxLevel(victim) >= INIZIATO && GetMaxLevel(victim) < ESPERTO && (GetMaxLevel(ch) - GetMaxLevel(victim)) < 5) || (GetMaxLevel(victim) >= ESPERTO && GetMaxLevel(victim) < MAESTRO && (GetMaxLevel(ch) - GetMaxLevel(victim)) < 4) || (GetMaxLevel(victim) >= MAESTRO && GetMaxLevel(victim) < BARONE && (GetMaxLevel(ch) - GetMaxLevel(victim)) < 3) || (GetMaxLevel(victim) == BARONE && (GetMaxLevel(ch) - GetMaxLevel(victim)) < 2) || (IS_PRINCE(ch) && IS_PRINCE(victim)))
                        {
                            if(IS_POLY(ch))
                            {
                                ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_PKILL_WIN] += 1;
                                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                                }
                            }
                            else
                            {
                                ch->specials.achievements[OTHER_ACHIE][ACHIE_PKILL_WIN] += 1;
                                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(ch->specials.act, PLR_ACHIE);
                                }
                            }
                            CheckAchie(ch, ACHIE_PKILL_WIN, OTHER_ACHIE);

                            if(IS_POLY(victim))
                            {
                                victim->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_PKILL_LOSS] += 1;
                                if(!IS_SET(victim->desc->original->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(victim->desc->original->specials.act, PLR_ACHIE);
                                }
                            }
                            else
                            {
                                victim->specials.achievements[OTHER_ACHIE][ACHIE_PKILL_LOSS] += 1;
                                if(!IS_SET(victim->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(victim->specials.act, PLR_ACHIE);
                                }
                            }
                            CheckAchie(victim, ACHIE_PKILL_LOSS, OTHER_ACHIE);
                        }
                    }

                // Conteggio morti PG
                    if(IS_POLY(victim))
                    {
                        victim->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                        if(!IS_SET(victim->desc->original->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(victim->desc->original->specials.act, PLR_ACHIE);
                        }
                    }
                    else
                    {
                        victim->specials.achievements[OTHER_ACHIE][ACHIE_DEATH] += 1;
                        if(!IS_SET(victim->specials.act,PLR_ACHIE))
                        {
                            SET_BIT(victim->specials.act, PLR_ACHIE);
                        }
                    }
                    CheckAchie(victim, ACHIE_DEATH, OTHER_ACHIE);

					sprintf(buf, "%s e' stat%s uccis%s da %s a %s\n\r",
							GET_NAME(victim), SSLF(victim), SSLF(victim),
							GET_NAME(ch),victim->in_room > -1 ?
							(real_roomp(victim->in_room))->name : "Nowhere");
				}
				send_to_all(buf);
			}
			mudlog(LOG_PLAYERS, buf);
		}
		else { /* victim is not pc */
			if(IS_PC(ch)) {

                free(ch->lastmkill);
                ch->lastmkill = strdup(GET_NAME(victim));

                // Achievement stuff
                const int victim_vnum = procarea_mob_iVNum(victim);

            // Bosskill Achievement
                if(victim_vnum > 0 &&
                   n_bosskill(victim_vnum, BOSSKILL_ACHIE) > -1)
                {
                    struct char_data* tmp;

                    for(tmp = real_roomp(ch->in_room)->people; tmp; tmp=tmp->next_in_room)
                    {
                        if(IS_PC(tmp) && in_group(tmp, ch))
                        {
                            if(IS_POLY(tmp))
                            {
                                tmp->desc->original->specials.achievements[BOSSKILL_ACHIE][n_bosskill(victim_vnum, BOSSKILL_ACHIE)] += 1;
                                if(!IS_SET(tmp->desc->original->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(tmp->desc->original->specials.act, PLR_ACHIE);
                                }
                            }
                            else
                            {
                                tmp->specials.achievements[BOSSKILL_ACHIE][n_bosskill(victim_vnum, BOSSKILL_ACHIE)] += 1;
                                if(!IS_SET(tmp->specials.act,PLR_ACHIE))
                                {
                                    SET_BIT(tmp->specials.act, PLR_ACHIE);
                                }
                            }
                            CheckAchie(tmp, n_bosskill(victim_vnum, BOSSKILL_ACHIE), BOSSKILL_ACHIE);
                        }
                    }
                }

            // Quest Achievement
                if(victim_vnum > 0 && CheckMobQuest(victim_vnum) > -1)
                {
                    struct char_data* tmp;
                    const int quest_idx = CheckMobQuest(victim_vnum);
                    for(tmp = real_roomp(ch->in_room)->people; tmp; tmp=tmp->next_in_room)
                    {
                        if(IS_PC(tmp) && in_group(tmp, ch))
                        {
                            AssignMobQuestToToon(tmp, quest_idx, victim_vnum);
                            if(CheckQuest(tmp, quest_idx))
                            {
                                if(IS_POLY(tmp))
                                {
                                    tmp->desc->original->specials.achievements[QUEST_ACHIE][quest_idx] += 1;
                                    if(!IS_SET(tmp->desc->original->specials.act,PLR_ACHIE))
                                    {
                                        SET_BIT(tmp->desc->original->specials.act, PLR_ACHIE);
                                    }
                                }
                                else
                                {
                                    tmp->specials.achievements[QUEST_ACHIE][quest_idx] += 1;
                                    if(!IS_SET(tmp->specials.act,PLR_ACHIE))
                                    {
                                        SET_BIT(tmp->specials.act, PLR_ACHIE);
                                    }
                                }
                                CheckAchie(tmp, quest_idx, QUEST_ACHIE);
                            }
                        }
                    }
                }

            // Contatore dei dell'Olimpo (OTHER)
                if(victim_vnum > 0 && is_olympian_god_vnum(victim_vnum))
                {
                    struct char_data* tmp;
                    for(tmp = real_roomp(ch->in_room)->people; tmp; tmp = tmp->next_in_room)
                    {
                        if(IS_PC(tmp) && in_group(tmp, ch))
                        {
                            if(IS_POLY(tmp))
                            {
                                tmp->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_OLYMP_GODS] += 1;
                                if(!IS_SET(tmp->desc->original->specials.act, PLR_ACHIE))
                                {
                                    SET_BIT(tmp->desc->original->specials.act, PLR_ACHIE);
                                }
                            }
                            else
                            {
                                tmp->specials.achievements[OTHER_ACHIE][ACHIE_OLYMP_GODS] += 1;
                                if(!IS_SET(tmp->specials.act, PLR_ACHIE))
                                {
                                    SET_BIT(tmp->specials.act, PLR_ACHIE);
                                }
                            }
                            CheckAchie(tmp, ACHIE_OLYMP_GODS, OTHER_ACHIE);
                        }
                    }
                }

            // Racekill Achievement in PvE
                if(IS_POLY(ch))
                {
                    if(GET_RACE(victim) == RACE_HUMAN)
                    {
                        ch->desc->original->specials.achievements[RACESLAYER_ACHIE][RACE_HUMAN] += 1;
                    }
                    else if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
                    {
                        // da togliere il commento se attivi gli achievement per ogni razza
                        // ch->desc->original->specials.achievements[RACESLAYER_ACHIE][GET_RACE(victim)] += 1;
                    }

                    //if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
					if(GET_RACE(victim) <= GROUP_HUMANOID)
                    {
                        ch->desc->original->specials.achievements[RACESLAYER_ACHIE][race_achievement(GET_RACE(victim))] += 1;
                    }
                    if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                    }
                }
                else
                {
                    if(GET_RACE(victim) == RACE_HUMAN)
                    {
                        ch->specials.achievements[RACESLAYER_ACHIE][RACE_HUMAN] += 1;
                    }
                    else if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
                    {
                        // da togliere il commento se attivi gli achievement per ogni razza
                        // ch->specials.achievements[RACESLAYER_ACHIE][GET_RACE(victim)] += 1;
                    }

                    //if(GET_RACE(victim) != RACE_GOLEM && GET_RACE(victim) != RACE_GOD)
					if(GET_RACE(victim) <= GROUP_HUMANOID)
                    {
                        ch->specials.achievements[RACESLAYER_ACHIE][race_achievement(GET_RACE(victim))] += 1;
                    }
                    if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    {
                        SET_BIT(ch->specials.act, PLR_ACHIE);
                    }
                }
                CheckAchie(ch, race_achievement(GET_RACE(victim)), RACESLAYER_ACHIE);
                if(GET_RACE(victim) == RACE_HUMAN)
                {
                    CheckAchie(ch, RACE_HUMAN, RACESLAYER_ACHIE);
                }

				mudlog(LOG_PLAYERS, "%s ha ucciso %s", GET_NAME(ch), GET_NAME_DESC(victim));
			}
		}

		if(IS_PC(victim)) {
			procarea_achievement_on_pc_death(victim);
		}
		if(IS_NPC(victim) && !IS_SET(victim->specials.act, ACT_POLYSELF) && victim != ch &&
		   procarea_is_procarea_victim(victim)) {
			char_data* creditee = ch;
			if(IS_NPC(ch) && ch->master != nullptr && IS_PC(ch->master)) {
				creditee = ch->master;
			}
			if(IS_PC(creditee)) {
				procarea_achievement_on_mob_kill(creditee, victim->commandp);
			}
		}

		die(victim, killedbytype, ch);
		/*
		 *  if the victim is dead, return TRUE.
		 */
		victim = 0;
		return(TRUE);
	} /* Fine caso morte victim */
	else {
		/* ALAR Modificato per regenerate dei troll */
		switch(GET_RACE(victim)) {
		case RACE_TROLL:
			switch(killedbytype) {
			case TYPE_GENERIC_FIRE:
			case TYPE_GENERIC_ACID:
			case TYPE_SUFFERING:
			case SPELL_BURNING_HANDS:
			case SPELL_FIREBALL:
			case SPELL_POISON:
			case SPELL_FLAMESTRIKE:
			case SPELL_ACID_BLAST:
			case SPELL_FIRESTORM:
			case SKILL_FLAME_SHROUD:
			case SPELL_HEAT_STUFF:
			case SPELL_INCENDIARY_CLOUD:
			case SKILL_MIND_BURN:
			case SPELL_FIRE_BREATH:
			case SPELL_ACID_BREATH:
				break;
			default:
				regenerate = MIN((con_app[(int)GET_CON(victim)].hitp +
								  number(0, GetMaxLevel(ch))), dam / 2);
				GET_HIT(victim) += regenerate;
				alter_hit(victim, 0);
				/* visualizzazione compatta: a chi ha la compatta la riga esce
				 * sommata dopo quella del turno (compact_print_regen) */
				if(dam > 0 && regenerate > 0 && ch != victim &&
						compact_add_regen(ch, victim, killedbytype, regenerate)) {
					/* contata nella voce compatta: chi vede completa la riga
					 * del colpo la legge subito, come sempre */
					send_regen_lines(ch, victim, regenerate);
				}
				else if(dam > 0 && regenerate > 0) {
					const std::string pwp = " $c0006[+" + std::to_string(regenerate) + "]$c0007";
					std::string to_victim = "Rigeneri!";
					if(viewer_has_pwp(victim, PWP_MODE)) {
						to_victim += pwp;
					}
					act(to_victim.c_str(), TRUE, victim, nullptr, ch, TO_CHAR);
					/* "$N rigenera!" non a chi rigenera: su self-damage ch==victim
					 * TO_NOTVICT resta visibile alla stanza. */
					if(ch != victim) {
						std::string to_char = "$N rigenera!";
						if(viewer_has_pwp(ch, PWP_MODE)) {
							to_char += pwp;
						}
						act(to_char.c_str(), TRUE, ch, nullptr, victim, TO_CHAR);
					}
					if(room_data* rp = real_roomp(ch->in_room); rp != nullptr) {
						const std::string room_pwp = "$N rigenera!" + pwp;
						for(char_data* to = rp->people; to != nullptr; to = to->next_in_room) {
							if(to == ch || to == victim) {
								continue;
							}
							act_to_one(viewer_has_pwp(to, PWP_ALL_MODE) ? room_pwp.c_str() : "$N rigenera!",
									   TRUE, ch, nullptr, victim, to);
						}
					}
				}
				break;
			}
		/* no break */
		default:
			break;
		}

		if(DestroyedItems) {
			if(check_falling(victim)) { /* 0 = ok, 1 = dead */
				return(TRUE);
			}
			DestroyedItems = 0;
		}
		return(FALSE);
	}
}

namespace {

/**
 * Danni all'eq di victim rimandati da DamageTrivia: dopo DamageMessages e
 * prima del fireshield e di DamageEpilog (che gestisce DestroyedItems e la
 * morte). Stessa formula e stesse probabilita' di DamageStuff; victim non e'
 * ancora stato estratto (lo fa solo DamageEpilog), il controllo e' una
 * sicurezza. Gli oggetti rotti vengono estratti da MakeScrap e qui non si
 * usano piu'.
 */
void ApplyDeferredStuffDamage(struct char_data* victim, int attacktype, int stuff_dam,
							  int location) {
	if(stuff_dam < 0 || !char_is_valid(victim)) {
		return;
	}
	DamageStuff(victim, attacktype, stuff_dam, location);
}

} // namespace

DamageResult MissileDamage(struct char_data* ch, struct char_data* victim,
						   int dam, int attacktype, int location) {
	if(DamCheckDeny(ch, victim, attacktype)) {
		return AllLiving;
	}

	dam = SkipImmortals(victim, dam, attacktype);

	if(!DamDetailsOk(ch, victim, dam, attacktype)) {
		return AllLiving;
	}
	const int dam_req = dam; /* danno richiesto, prima delle riduzioni */

	dam = ApplySpellpowerOffensive(ch, dam, attacktype, true);

	SetVictFighting(ch, victim);
	/*
	 * make the ch hate the loser who used a missile attack on them.
	 */
	if(!IS_PC(victim)) {
		if(!Hates(victim, ch)) {
			AddHated(victim, ch);
		}
	}
	int stuff_dam = -1;
	dam = DamageTrivia(ch, victim, dam, attacktype, location, &stuff_dam);

	if(DoDamage(ch, victim, dam, attacktype, location) == SubjectDead) {
		return SubjectDead;
	}

	DamageMessages(ch, victim, dam, attacktype, location, dam_req);
	ApplyDeferredStuffDamage(victim, attacktype, stuff_dam, location);

	if(FireshieldRebound(ch, victim, dam, attacktype, location) == SubjectDead) {
		return SubjectDead;
	}

	if(DamageEpilog(ch, victim,attacktype,dam)) {
		return VictimDead;
	}

	return AllLiving;  /* not dead */

}

DamageResult damage(struct char_data* ch, struct char_data* victim,
					int dam, int attacktype, int location) {

	if(DamCheckDeny(ch, victim, attacktype)) {
		return AllLiving;
	}

	dam = SkipImmortals(victim, dam, attacktype);

	if(!DamDetailsOk(ch, victim, dam, attacktype)) {
		return AllLiving;
	}
	const int dam_req = dam; /* danno richiesto, prima delle riduzioni */

	if(attacktype != TYPE_RANGE_WEAPON && attacktype != SPELL_GREEN_SLIME &&
			attacktype != SPELL_CHANGE_FORM &&   /* Acidus shock da change_form */
			(attacktype < TYPE_GENERIC_FIRST || attacktype > TYPE_GENERIC_LAST)) {
		/*this ain't smart, pc's wielding bows? */

		/* ACIDUS modifica per berserk in gruppo:
		   ch e vict si attaccano se ch non � in berserk oppure se non � in gruppo
		   con vict */
		if(!IS_PC(ch) || !IS_SET(ch->specials.affected_by2, AFF2_BERSERK) ||
				((ch->master==NULL) && (victim->master==NULL)) ||
				!((victim->master==ch) || (victim==ch->master) || (victim->master==ch->master))
		  ) {
			SetVictFighting(ch, victim);
			SetCharFighting(ch, victim);
		}
	}

	dam = ApplySpellpowerOffensive(ch, dam, attacktype, false);
	int stuff_dam = -1;
	dam = DamageTrivia(ch, victim, dam, attacktype, location, &stuff_dam);
	/* Ecco la riga responsabile del raddoppio del danno.
	 * Meno male che c'e' papa' Alar che di sabato corregge il mud  :-)))
	 * */
	/*   GET_HIT(victim) -=dam; alter_hit(victim,0);*/

	if(DoDamage(ch, victim, dam, attacktype, location) == SubjectDead) {
		return SubjectDead;
	}

	DamageMessages(ch, victim, dam, attacktype, location, dam_req);
	ApplyDeferredStuffDamage(victim, attacktype, stuff_dam, location);

	if(FireshieldRebound(ch, victim, dam, attacktype, location) == SubjectDead) {
		return SubjectDead;
	}

    if(attacktype == SKILL_BACKSTAB)
    {
        if(HasClass(ch, CLASS_THIEF) && IS_PC(ch))
        {
            if(IS_POLY(ch))
            {
                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_1] += 1;
                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
            }
            else
            {
                ch->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_1] += 1;
                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                    SET_BIT(ch->specials.act, PLR_ACHIE);
            }

            CheckAchie(ch, ACHIE_THIEF_1, CLASS_ACHIE);
        }

    }



	if(DamageEpilog(ch, victim, attacktype, dam)) {
        if(attacktype == SKILL_BACKSTAB)
        {
            if(HasClass(ch, CLASS_THIEF) && IS_PC(ch))
            {
                if(IS_POLY(ch))
                {
                    ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_2] += 1;
                    if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                        SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                }
                else
                {
                    ch->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_2] += 1;
                    if(!IS_SET(ch->specials.act,PLR_ACHIE))
                        SET_BIT(ch->specials.act, PLR_ACHIE);
                }

                CheckAchie(ch, ACHIE_THIEF_2, CLASS_ACHIE);
            }
        }
		return VictimDead;
	}

	return AllLiving;  /* not dead */
}



int GetWeaponType(struct char_data* ch, struct obj_data** wielded) {
	int w_type;

	if(ch->equipment[WIELD] &&
			(ch->equipment[WIELD]->obj_flags.type_flag == ITEM_WEAPON)) {

		*wielded = ch->equipment[WIELD];
		w_type = Getw_type(*wielded);

	}
	else {
		if(IS_NPC(ch) && (ch->specials.attack_type >= TYPE_HIT)) {
			w_type = ch->specials.attack_type;
		}
		else {
			w_type = TYPE_HIT;
		}

		*wielded = 0;  /* no weapon */

	}
	return(w_type);

}

int Getw_type(struct obj_data* wielded) {
	int w_type;


	switch(wielded->obj_flags.value[3]) {
	case 0  :
		w_type = TYPE_SMITE;
		break;
	case 1  :
		w_type = TYPE_STAB;
		break;
	case 2  :
		w_type = TYPE_WHIP;
		break;
	case 3  :
		w_type = TYPE_SLASH;
		break;
	case 4  :
		w_type = TYPE_SMASH;
		break;
	case 5  :
		w_type = TYPE_CLEAVE;
		break;
	case 6  :
		w_type = TYPE_CRUSH;
		break;
	case 7  :
		w_type = TYPE_BLUDGEON;
		break;
	case 8  :
		w_type = TYPE_CLAW;
		break;
	case 9  :
		w_type = TYPE_BITE;
		break;
	case 10 :
		w_type = TYPE_STING;
		break;
	case 11 :
		w_type = TYPE_PIERCE;
		break;
	case 12 :
		w_type = TYPE_BLAST;
		break;
	case 13 :
		w_type = TYPE_RANGE_WEAPON;
		break;
	default :
		w_type = TYPE_HIT;
		break;
	}
	return(w_type);
}

int HitCheckDeny(struct char_data* ch, struct char_data* victim, int type,
				 int DistanceWeapon) {
	/* Blocco minimo: mai combattere un mob ACT_IMMORTAL (prima del costo in movimento); i giocatori lo sanno sempre. */
	if(fight_forbidden(ch, victim)) {
		if(ch->specials.fighting) {
			stop_fighting(ch);
		}
		if(IS_PC(ch) || IS_POLY(ch)) {
			immortal_mob_refusal(ch, victim);
		}
		return(TRUE);
	}
	/* Blocco minimo (HitCheckDeny non rifattorizzata): predicati condivisi con damage(). */
	if(room_blocks_violence(ch, type)) {
		mudlog(LOG_SYSERR, "hit() called in PEACEFUL room");
		stop_fighting(ch);
		return(TRUE);
	}

	if((ch->in_room != victim->in_room) && !DistanceWeapon) {
		mudlog(LOG_SYSERR, "NOT in same room when fighting : %s, %s",
			   ch->player.name, victim->player.name);
		stop_fighting(ch);
		return(TRUE);
	}

	/* this should help stop pkills */
	{
		if(pk_blocked(ch, victim)) {
			mudlog(LOG_PLAYERS, "%s was found fighting %s!", GET_NAME(ch),
				   GET_NAME(victim));
			act("Provi un profondo senso di vergogna e scappi imbarazzato!", FALSE,
				ch, NULL, victim, TO_CHAR);
			act("$n sembra quasi attaccarti, ma all'improvviso cambia espressione "
				"e scappa!", FALSE, ch, NULL, victim, TO_VICT);
			do_flee(ch, "", 999);
			stop_fighting(ch);
			return(TRUE);
		}
	}


	if(GET_MOVE(ch) < -10) {
		send_to_char("You're too exhausted to fight\n\r",ch);
		stop_fighting(ch);
		return(TRUE);
	}


	if(victim->attackers >= 6 && ch->specials.fighting != victim) {
		send_to_char("You can't attack them,  no room!\n\r", ch);
		return(TRUE);
	}

	/*
	 *  if the character is already fighting several opponents, and he wants
	 *  to hit someone who is not currently attacking him, then deny them.
	 *  if he is already attacking that person, he can continue, even if they
	 *  stop fighting him.
	 */
	if((ch->attackers >= 6) && (victim->specials.fighting != ch) &&
			ch->specials.fighting != victim) {
		send_to_char("There are too many other people in the way.\n\r", ch);
		return(TRUE);
	}

#if 1
	/* forces mob/pc to flee if person fighting cuts link */
	if(!IS_PC(ch)) {
		if(ch->specials.fighting && IS_PC(ch->specials.fighting) &&
				!ch->specials.fighting->desc) {
			do_flee(ch,"\0",0);
			return(TRUE);
		}
	}
#endif

	/* force link dead persons to flee from all battles */
	if(IS_LINKDEAD(victim) && (victim->specials.fighting)) {
		do_flee(victim,"",0);
	}

	if(IS_LINKDEAD(ch) && ch->specials.fighting) {
		do_flee(ch,"",0);
	}
	/* end link dead flees */

#if 1

	if(IS_LINKDEAD(ch)) {
		return(TRUE);
	}

#endif

	if(victim == ch) {
		if(Hates(ch,victim)) {
			RemHated(ch, victim);
		}
		return(TRUE);
	}

	if(GET_POS(victim) == POSITION_DEAD) {
		return(TRUE);
	}

	if(MOUNTED(ch)) {
		if(!RideCheck(ch, -5)) {
			FallOffMount(ch, MOUNTED(ch));
			Dismount(ch, MOUNTED(ch), POSITION_SITTING);
			return(TRUE);
		}
	}
	else {
		if(RIDDEN(ch)) {
			if(!RideCheck(RIDDEN(ch),-10)) {
				FallOffMount(RIDDEN(ch), ch);
				Dismount(RIDDEN(ch), ch, POSITION_SITTING);
				return(TRUE);
			}
		}
	}
	return(FALSE);
}

int CalcThaco(struct char_data* ch, struct char_data* victim) {
	int calc_thaco;

	/* Calculate the raw armor including magic armor */
	/* The lower AC, the better                      */

	if(!IS_NPC(ch))
		calc_thaco = thaco[ BestFightingClass(ch) ]
					 [(int)GET_LEVEL(ch, BestFightingClass(ch)) ];
	else
		/* THAC0 for monsters is set in the HitRoll */
	{
		calc_thaco = 20;
	}

	/*  Drow are -4 to hit during daylight or lighted rooms. */
	if(!IS_DARK(ch->in_room) && GET_RACE(ch) == RACE_DARK_ELF && IS_PC(ch)
			&& !affected_by_spell(ch, SPELL_GLOBE_DARKNESS) &&
			!IS_AFFECTED(ch, AFF_GLOBE_DARKNESS) && !IS_UNDERGROUND(ch)) {
		calc_thaco += 4;
	}

	if(IS_SET(ch->specials.affected_by2,AFF2_BERSERK) && IS_PC(ch)) {
		calc_thaco += berserkthaco(ch);
	}

	/* you get -4 to hit a mob if your evil and he has */
	/* prot from evil */
	if(victim) {
		if(HasActiveProtEvil(victim) &&
				IS_EVIL(ch)) {
			calc_thaco += 4;
		}
	}

	calc_thaco -= str_app[STRENGTH_APPLY_INDEX(ch)].tohit;
	calc_thaco -= GET_HITROLL(ch);
	calc_thaco += GET_COND(ch, DRUNK)/5;

	/* Added by Gaia for tired and wounded PCS
	   Not applied to MONK, PSI and berserk
	   see also damage routine */

	if(IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
		calc_thaco -= 1 - (int)(10*(GET_MAX_HIT(ch) - GET_HIT(ch))/GET_MAX_HIT(ch)) ;
	}
	else if(!HasClass(ch,CLASS_MONK | CLASS_PSI) || IS_NPC(ch)) {
		calc_thaco += (int)(GET_MOVE(ch) - GET_MAX_MOVE(ch))/20 + 1 ;
		calc_thaco -= 1 - (int)(10*(GET_MAX_HIT(ch) - GET_HIT(ch))/GET_MAX_HIT(ch)) ;
	}


#if defined (GGDEBUG)
	mudlog(LOG_CHECK,"%s ha thaco = %d",GET_NAME(ch),calc_thaco);
#endif
	return(calc_thaco);
}

int HitOrMiss(struct char_data* ch, struct char_data* victim, int calc_thaco)

{
	int diceroll, victim_ac;
	struct obj_data* wielded=0;  /* this is rather important. */
	long indice = 0;

	GetWeaponType(ch, &wielded);
	diceroll = number(1,20);
	/* L'affected blind influenza il to hit SEMPRE */
	if(IS_AFFECTED(ch,AFF_BLIND) && !affected_by_spell(ch,SPELL_BLINDNESS)) {
		diceroll-=5;
	}

	if(wielded) {
		indice=wielded->item_number;
		if((indice > -1) && obj_index[indice].func &&
				!strcasecmp(obj_index[indice].specname,"ModHit")
		  ) {
			diceroll+=((*obj_index[indice].func)
					   (ch, indice, "", wielded, EVENT_FIGHTING));
		}
	}

	victim_ac  = GET_AC(victim)/10;

	if(!AWAKE(victim)) {
		victim_ac -= dex_app[(int)GET_DEX(victim) ].defensive;
	}

	victim_ac = MAX(procarea_is_procarea_victim(victim) ? -20 : -10, victim_ac);  /* -10, -20 in dimensione */
#if defined (GGDEBUG)
	mudlog(LOG_CHECK,"%s thaco %d - hit %d = %d vs armor %d",
		   GET_NAME(ch),calc_thaco,diceroll,calc_thaco-diceroll,victim_ac);
#endif
	if(diceroll < 20 && AWAKE(victim) &&
			(diceroll == 1 || (calc_thaco - diceroll) > victim_ac)) {
		return(FALSE);
	}
	else {
		return(!CheckMirror(victim));
	}
}

DamageResult MissVictim(struct char_data* ch, struct char_data* v, int type,
						int w_type, damage_func dam_func, int location) {
	struct obj_data* o;

	if(type <= 0) {
		type = w_type;
	}

	if(dam_func == MissileDamage) {
		if(ch->equipment[WIELD]) {
			o = unequip_char(ch, WIELD);
			if(o) {
				act("$p cade a terra senza far danno.", FALSE, ch, o, 0, TO_CHAR);
				act("$p cade a terra senza far danno.", FALSE, ch, o, 0, TO_ROOM);
				obj_to_room(o, ch->in_room);
			}
		}
	}
	return (*dam_func)(ch, v, 0, w_type, location);
}

int GetWeaponDam(struct char_data* ch, struct char_data* v,
				 struct obj_data* wielded, int location) {
	int dam, j;
	struct obj_data* obj;
	long indice=0;

	dam  = str_app[STRENGTH_APPLY_INDEX(ch)].todam;
	dam += GET_DAMROLL(ch);

	/* Modifico il danno se uno e' affaticato o ferito Gaia 2000 */

	if(IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
		dam += (int)(10*(GET_MAX_HIT(ch)-GET_HIT(ch))/GET_MAX_HIT(ch)) ;
	}
	else if(!HasClass(ch,CLASS_MONK | CLASS_PSI) || IS_NPC(ch)) {
		dam += (int)((GET_MOVE(ch) - GET_MAX_MOVE(ch))/30) + 1 ;
		dam -= (int)(8*(GET_MAX_HIT(ch)-GET_HIT(ch))/GET_MAX_HIT(ch)) + 1 ;
	}


	if(!wielded) {
		if(IS_NPC(ch) || HasClass(ch, CLASS_MONK)) {
			dam += dice(ch->specials.damnodice, ch->specials.damsizedice);
		}
		else {
			dam += number(0,2);    /* Max. 2 dam with bare hands */
		}
	}
	else {
		indice=wielded->item_number;
		if(wielded->obj_flags.value[2] > 0) {
#if 0
			if(IS_SET(wielded->obj_flags.value[0], WSPEC_FOR_GIANTS)) {

			}

#endif
			{
				if((indice>-1) && obj_index[indice].func &&
						!strcasecmp(obj_index[indice].specname,"TrueDam")) {
					dam+=((*obj_index[indice].func)
						  (ch, indice, "", wielded, EVENT_FIGHTING));
				}
				else {
					dam += dice(wielded->obj_flags.value[1],wielded->obj_flags.value[2]);
				}

			}
		}
		else {
			act("$p snaps into pieces!", TRUE, ch, wielded, 0, TO_CHAR);
			act("$p snaps into pieces!", TRUE, ch, wielded, 0, TO_ROOM);
			if((obj = unequip_char(ch, WIELD))!=NULL) {
				MakeScrap(ch,v, obj);
				dam += 1;
				/* MakeScrap estrae l'oggetto: wielded non va piu' usato. */
				wielded = nullptr;
			}
		}
		/* aarcerak bug fix..get_str(ch) can't be used because of additional str */
		if(wielded && wielded->obj_flags.weight > str_app[STRENGTH_APPLY_INDEX(ch)].wield_w) {
			if(ch->equipment[HOLD]) {
				/*
				 * its too heavy to wield properly
				 */
				dam /= 2;
			}
		}

		/*
		 * check for the various APPLY_RACE_SLAYER and APPLY_ALIGN_SLAYR
		 * here.
		 */


		for(j=0; wielded && j<MAX_OBJ_AFFECT; j++) {
			if(wielded->affected[j].location == APPLY_RACE_SLAYER) {
				if(wielded->affected[j].modifier == GET_RACE(v)) {
					mudlog(LOG_CHECK, "race slay X2");
					dam *= 2;
				}
			}

			if(wielded->affected[j].location ==  APPLY_ALIGN_SLAYER) {
				if(IS_SET(wielded->affected[j].modifier, SLAYER_GOOD)) {
					if(IS_GOOD(v)) {
						mudlog(LOG_CHECK, "X2 good");
						dam *= 2;
					}
				}

				if(IS_SET(wielded->affected[j].modifier, SLAYER_NEUTRAL)) {
					if(!IS_EVIL(v) && !IS_GOOD(v)) {
						mudlog(LOG_CHECK, "X2 neutral");
						dam *= 2;
					}
				}

				if(IS_SET(wielded->affected[j].modifier, SLAYER_EVIL)) {
					if(IS_EVIL(v)) {
						mudlog(LOG_CHECK, "X2 evil");
						dam *= 2;
					}
				}
			}
		}
	}

	if(GET_POS(v) < POSITION_FIGHTING) {
		dam *= 1+(POSITION_FIGHTING-GET_POS(v))/3;
	}
	/* Position  sitting  x 1.33 */
	/* Position  resting  x 1.66 */
	/* Position  sleeping x 2.00 */
	/* Position  stunned  x 2.33 */
	/* Position  incap    x 2.66 */
	/* Position  mortally x 3.00 */

	if(GET_POS(v) <= POSITION_DEAD) {
		return(0);
	}

#if defined (GGDEBUG)
	mudlog(LOG_CHECK,"%s damage (prima di AC mod) = %d",GET_NAME(ch),dam);
#endif

	/* GAIA 2000 Parte che controlla che pezzo di Eq e' a proteggere
	   la parte colpita e diminuisce o aumenta il danno
	   di conseguenza da +4 a -4.
	   Nel caso dei mobs non viene guardata
	   la zona colpita ma semplicemente la AC complessiva

	   Se la locazione e' il braccio sinistro viene colpito lo scudo
	   in questo caso la protezione e' elevata (AC*2), ma in compenso
	   lo scudo si danneggia facilmente (vedi DamageStuff)

	   Se un ranger para in dual wield viene protetto dall'arma

	   Gaia (7/2000) */

	if(IS_NPC(v) || !HasHands(v)) {
		dam = dam + (int)(GET_AC(v)/25);
	}

	else

	{

		if(location <= 2) {
			location = 5 ;
		}

		if(DUAL_WIELD(v) && HasClass(v, CLASS_RANGER) && location == 17) {
			dam = dam - (int)(v->equipment[location]->obj_flags.value[2] * 2.5);
		}
		else if
		(v->equipment[location] && ITEM_TYPE(v->equipment[location]) == ITEM_ARMOR) {
			if(location == 11) {
				dam = dam - (v->equipment[location]->obj_flags.value[0] * 3);
			}
			else {
				dam = dam - (v->equipment[location]->obj_flags.value[0] - 3);
			}
		}
		else {
			dam = dam + 5 ;
		}
	}

	/* da qui in poi e' possibile facilmente introdurre
	   special effects a seconda delle parti colpite */

	{
		const int enrage_bonus = phase_boss_enrage_bonus_pct(ch);
		if(enrage_bonus > 0) {
			dam = (dam * (100 + enrage_bonus)) / 100;
		}
	}

	dam = MAX(1, dam);  /* Not less than 0 damage */

#if defined (GGDEBUG)
	mudlog(LOG_CHECK,"%s danno= %d",GET_NAME(ch),dam);
#endif
	return(dam);
}

int LoreBackstabBonus(struct char_data* ch, struct char_data* v) {
	int mult = 0;
	int learn=0;

	if(IsAnimal(v) && ch->skills[SKILL_CONS_ANIMAL].learned) {
		learn = ch->skills[SKILL_CONS_ANIMAL].learned;
	}
	if(IsVeggie(v) && ch->skills[SKILL_CONS_VEGGIE].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_VEGGIE].learned);
	}
	if(IsDiabolic(v) && ch->skills[SKILL_CONS_DEMON].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_DEMON].learned);
	}
	if(IsReptile(v) && ch->skills[SKILL_CONS_REPTILE].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_REPTILE].learned);
	}
	if(IsUndead(v) && ch->skills[SKILL_CONS_UNDEAD].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_UNDEAD].learned);
	}
	if(IsGiantish(v)&& ch->skills[SKILL_CONS_GIANT].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_GIANT].learned);
	}
	if(IsPerson(v) && ch->skills[SKILL_CONS_PEOPLE].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_PEOPLE].learned);
	}
	if(IsOther(v)&& ch->skills[SKILL_CONS_OTHER].learned) {
		learn = MAX(learn, ch->skills[SKILL_CONS_OTHER].learned/2);
	}

	if(learn > 40) {
		mult += 1;
	}
	if(learn > 74) {
		mult += 1;
	}

	if(mult > 0) {
		send_to_char("Your lore aids your attack!\n\r", ch);
	}

	return(mult);
}

DamageResult HitVictim(struct char_data* ch, struct char_data* v, int dam,
					   int type, int w_type,damage_func dam_func, int location) {
	DamageResult dead;
	const HitAppliedDamGuard hit_applied_guard(ch, v);
	int hit_type = w_type;

	if(type == SKILL_BACKSTAB) {
		int tmp;
		if(GET_LEVEL(ch, THIEF_LEVEL_IND)) {
			tmp = backstab_mult[(int)GET_LEVEL(ch, THIEF_LEVEL_IND) ];
			tmp += LoreBackstabBonus(ch, v);
		}
		else {
			tmp = backstab_mult[ GetMaxLevel(ch) ];
		}

		dam *= tmp;
		hit_type = type;
		dead = (*dam_func)(ch, v, dam, type, location);

	}
	else {
		/* reduce damage for dodge skill: */
		bool monk_dodged = false;
		if(v->skills && v->skills[ SKILL_DODGE ].learned) {
			if(number(1,101) <= v->skills[SKILL_DODGE].learned) {
				dam -= number(1,3);
				if(HasClass(v, CLASS_MONK)) {
					monk_dodged = MonkDodge(ch, v, &dam) != 0;
				}
			}
		}
		/* dam_func gira comunque (ingaggio, odio, check_killer...): con la
		 * schivata completa DamageMessages stampa la schivata, non il mancato */
		const MonkDodgeGuard monk_dodge_guard(ch, v, monk_dodged);
		dead = (*dam_func)(ch, v, dam, w_type, location);
	}

	const int applied_dam = g_hit_applied_dam;

	/* un affondo andato a segno (stab/pierce, backstab) buca la bolla d'aria */
	if(dead == AllLiving && applied_dam > 0 &&
			(w_type == TYPE_STAB || w_type == TYPE_PIERCE || type == SKILL_BACKSTAB)) {
		pop_air_bubble(v, BubblePop::Pierced);
	}

	/** FLYP: if a demon do damage, it will leech vital energy */
	if(dead == AllLiving && canLeech(ch, v) && applied_dam > 0) {
		const int leech = leechResult(ch, applied_dam);
		if(leech > 0) {
			GET_HIT(ch) += leech;
			alter_hit(ch, 0);
			const bool compacted = compact_add_leech(ch, v, hit_type, leech);
			send_leech_lines(ch, v, leech, !compacted);
		}
	}

	/*  if the victim survives, lets hit him with a weapon spell */
	if(dead == AllLiving) {
		WeaponSpell(ch, v, 0, w_type);
		if(!char_is_valid(ch) || GET_POS(ch) == POSITION_DEAD) {
			return SubjectDead;
		}
		if(!char_is_valid(v) || GET_POS(v) == POSITION_DEAD) {
			return VictimDead;
		}
	}

	return dead;
}

int canLeech(struct char_data* ch, struct char_data* victim) {
	if(
		GET_RACE(ch) != RACE_DEMON ||
		!HasClass(ch, CLASS_MAGIC_USER) ||
		GET_RACE(victim) == RACE_UNDEAD ||
		GET_RACE(victim)==RACE_GHOST ||
		(GET_RACE(victim) >= RACE_UNDEAD_VAMPIRE && GET_RACE(victim)<=RACE_UNDEAD_GHOUL)) {
		return 0;
	}

	return 1;
}


DamageResult root_hit(struct char_data* ch, struct char_data* orig_victim,
					  int type, damage_func dam_func, int DistanceWeapon, int location) {
	struct char_data* tmp_victim, *temp, *victim ;
	struct obj_data* wielded=0;  /* this is rather important. */

	victim = orig_victim ;

	if(HitCheckDeny(ch, victim, type, DistanceWeapon)) {
		return AllLiving;
	}

	/* Evita che uno usi il parry per far finire il move ai mobs
	   se il pg e' in parry il mob non perde move
	   Gaia 7/2000 */

	if(!IS_SET(victim->specials.affected_by2, AFF2_PARRY)) {
		GET_MOVE(ch) -=1;
		alter_move(ch,0);
	}

	int w_type = GetWeaponType(ch, &wielded);
	if(w_type == TYPE_HIT) {
		w_type = GetFormType(ch);    /* races have different types of attack */
	}

	/* Qui si mette un bello switch per il berserk. Un barbaro in berserk
	   potrebbe sbagliare il target e beccare qualcuno in giro per
	   per la stanza Gaia 2001 */

	if(ch->attackers >= 1 &&
			IS_SET(ch->specials.affected_by2, AFF2_BERSERK)) {
		for(tmp_victim = real_roomp(ch->in_room)->people; tmp_victim;
				tmp_victim = temp) {
			temp = tmp_victim->next_in_room;
			if((ch->in_room == tmp_victim->in_room)
					&& (ch != tmp_victim)
					&& CAN_SEE(ch, tmp_victim)
					&& number(1,20) == 1) {
				victim = tmp_victim ;
				/*  act( "$n vuole attaccare $N", FALSE, ch, 0, victim,
				      TO_ROOM ); */
			}
		}
	}

	/* in pratica ogni volte che ci si mena con una terza persona presente
	   si vede se per caso non parte una randellata fuori bersaglio Gaia 2001 */

	int tohit = CalcThaco(ch, victim);

	/* Modifico la chiamata a GetWeaponDam
	   per aggiungere la HIT LOCATION Gaia 7/2000 */

	if(HitOrMiss(ch, victim, tohit))

	{
		int dam = GetWeaponDam(ch, victim, wielded, location);
		if(dam > 0) {
			return HitVictim(ch, victim, dam, type, w_type, dam_func, location);
		}
		else {
			return MissVictim(ch, victim, type, w_type, dam_func, location);
		}
	}
	else {
		return MissVictim(ch, victim, type, w_type, dam_func, location);
	}
	return AllLiving;
}

DamageResult MissileHit(struct char_data* ch, struct char_data* victim,
						int type) {
	if(!char_is_valid(ch)) {
		return SubjectDead;
	}
	if(!char_is_valid(victim)) {
		drop_stale_opponent(ch, victim);
		return AllLiving;
	}
	return root_hit(ch, victim, type, MissileDamage, TRUE, Hit_Location(victim));
}

DamageResult hit(struct char_data* ch, struct char_data* victim,
				 int type) {
	if(!char_is_valid(ch)) {
		return SubjectDead;
	}
	if(!char_is_valid(victim)) {
		/* Do not stop_fighting: that would dereference the stale opponent. */
		drop_stale_opponent(ch, victim);
		return AllLiving;
	}
	/* fuori da perform_violence (primo colpo, charge...): le righe compatte
	 * escono alla fine di questo hit */
	const CompactCombatScope compact_scope;
	return root_hit(ch, victim, type, damage, FALSE, Hit_Location(victim));
}

void PCAttacks(char_data* pChar) {
	float fAttacks = pChar->mult_att;
	obj_data* pTmp = nullptr;
	obj_data* pWeapon = nullptr; // SALVO: primaria durante lo swap off-hand
	int perc = 0;
	const long start_room = pChar->in_room;
	bool pulse_ended = false;
	DamageResult last_hit = AllLiving;

	/* Controlla se il tipo e' in parrying, in questo caso
	   diminuisce gli attacchi di uno per ogni attacco
	   avversario. Se il tipo e' un ranger non usa il dual wield
	   ma i suoi attacchi calcolati sono aumentati di uno.
	   Gaia (7/2000) */

	if(IS_SET(pChar->specials.affected_by2, AFF2_PARRY)) {

		if(HasClass(pChar, CLASS_RANGER) && DUAL_WIELD(pChar)) {
			fAttacks += 1 ;
		}

		if(char_is_valid(pChar->specials.fighting)) {
			fAttacks -= pChar->specials.fighting->mult_att;
		}
		if(fAttacks <= 0.0) {
			fAttacks = 0.0 ;
		}
	}

	/* if dude is a monk, and is wielding something */

	if(HasClass(pChar, CLASS_MONK)) {
		if(pChar->equipment[ WIELD ] || pChar->equipment[LOADED_WEAPON]) {
			/* set it to one, they only get one attack */
			fAttacks = 1.00;
		}

		/* have to check for monks holding things. */
		else if(pChar->equipment[ HOLD ] &&
				ITEM_TYPE(pChar->equipment[ HOLD ]) == ITEM_WEAPON &&
				HasClass(pChar, CLASS_MONK)) {
			fAttacks = 1.01;
		}
		else if(IS_CARRYING_N(pChar) > MONK_MAX_RENT+5) {
			fAttacks = MIN((int)fAttacks,(int)2)+0.1;
		}

	}

	if(MOUNTED(pChar)) {
		fAttacks /= 2.0;
	}
	/* work through all of their attacks, until there is not
	 * a full attack left */

	/* REQUIEM 2018 random haste */

	if(affected_by_spell(pChar, SPELL_HASTE)) {
            GET_MOVE(pChar) -= number(1,5)*((int)(fAttacks));
            alter_move(pChar, 0);
    }

	/* Dual: HOLD aside during primary swings. Must re-link before any exit
	 * (VictimDead/SubjectDead), else the weapon stays in limbo. */
	obj_data* held_aside = nullptr;
	if(DUAL_WIELD(pChar)) {
		held_aside = unequip_char(pChar, HOLD);
	}

	auto mark_pulse_ended = [&](DamageResult result) -> bool {
		last_hit = result;
		if(combat_pulse_ended(result)) {
			pulse_ended = true;
			return true;
		}
		return false;
	};

	while(fAttacks > 0.999) {
		if(pChar->specials.fighting) {
			if(mark_pulse_ended(hit(pChar, pChar->specials.fighting,
									TYPE_UNDEFINED))) {
				break;
			}
		}
		else {
			fAttacks = 0.0;
			break;
		}
		fAttacks -= 1.0;
	}
#if 0
	if(GET_RACE(pChar) == RACE_MFLAYER && pChar->specials.fighting) {
		MindflayerAttack(pChar, pChar->specials.fighting);
	}
#endif
	if(!pulse_ended && fAttacks > .01) {
#if 1

		perc = number(1,100);

		/* check to see if the chance to make the last attack
		 * is successful */
		/* Added modifier for weight of wielded weapon Gaia 2001 */

		if(pChar->equipment[WIELD] &&
				(pChar->equipment[WIELD]->obj_flags.type_flag == ITEM_WEAPON)) {
			if(perc <= ((int)(fAttacks * 100.0) + 10 -
						(pChar->equipment[ WIELD ]->obj_flags.weight)*2)) {
				if(pChar->specials.fighting) {
					mark_pulse_ended(hit(pChar, pChar->specials.fighting,
										 TYPE_UNDEFINED));
				}
			}
		}
		else if(perc <= (fAttacks * 100.0)) {
			if(pChar->specials.fighting) {
				mark_pulse_ended(hit(pChar, pChar->specials.fighting,
									 TYPE_UNDEFINED));
			}
		}
#else
		/* lets give them the hit */
		if(pChar->specials.fighting) {
			mark_pulse_ended(hit(pChar, pChar->specials.fighting,
								 TYPE_UNDEFINED));
		}
#endif
	}

	/* VictimDead: rimetti in HOLD. SubjectDead: floating → cadavere (non terra in istanza). */
	if(last_hit == SubjectDead) {
		place_floating_weapon_after_owner_death(pChar, held_aside, start_room);
	}
	else {
		reattach_or_place(pChar, held_aside, HOLD, start_room);
	}
	held_aside = nullptr;

	if(pulse_ended) {
		return;
	}

	/* check for the second attack */
	/* Se sei in parry non puoi usare il dual wield Gaia 7/2000 */
	if(DUAL_WIELD(pChar) && pChar->skills
			&& !IS_SET(pChar->specials.affected_by2, AFF2_PARRY)) {
		/* check the skill */
		if((perc = number(1, 101)) <
				pChar->skills[ SKILL_DUAL_WIELD ].learned) {
			/* if a success, remove the weapon in the wielded hand,
			 * place the weapon in the off hand in the wielded hand.
			 */
			pWeapon = unequip_char(pChar, WIELD);
			pTmp = unequip_char(pChar, HOLD);
			equip_char(pChar, pTmp, WIELD);
			/* adjust to_hit based on dex */
			if(pChar->specials.fighting) {
				const DamageResult offhand_hit =
					hit(pChar, pChar->specials.fighting, TYPE_UNDEFINED);
				if(combat_pulse_ended(offhand_hit)) {
					restore_dual_after_offhand_hit(pChar, pWeapon, pTmp,
												   start_room, offhand_hit);
					return;
				}
			}
			/* get rid of the to_hit adjustment */
			/* put the weapons back, checking for destroyed items */
			if(pChar->equipment[ WIELD ]) {
				pTmp = unequip_char(pChar, WIELD);
				equip_char(pChar, pTmp, HOLD);
				equip_char(pChar, pWeapon, WIELD);
			}
			else if(pWeapon) {  // SALVO si e' distrutta la 2nd arma
				equip_char(pChar, pWeapon, WIELD);
			}
		}
		else {
			if(!HasClass(pChar, CLASS_RANGER) ||
					number(1, 20) > GET_DEX(pChar)) {
				const bool keep_in_inventory =
					IS_PC(pChar) && procarea_is_generated_room(pChar->in_room);
				pTmp = unequip_char(pChar, HOLD);
				if(keep_in_inventory) {
					obj_to_char(pTmp, pChar);
					act("$p ti sfugge dalle mani, ma le rune del luogo non la lasciano cadere.",
						0, pChar, pTmp, pTmp, TO_CHAR);
					act("$p sfugge dalle mani di $n, ma non cade a terra.",
						0, pChar, pTmp, pTmp, TO_ROOM);
				}
				else {
					obj_to_room(pTmp, pChar->in_room);
					act("$p ti cade dalle mani", 0, pChar, pTmp, pTmp, TO_CHAR);
					act("$p cade dalle mani di $n", 0, pChar, pTmp, pTmp, TO_ROOM);
				}
				if(number(1, 20) > GET_DEX(pChar)) {
					pTmp = unequip_char(pChar, WIELD);
					if(keep_in_inventory) {
						obj_to_char(pTmp, pChar);
						act("e ti sfugge anche $p, finendo al sicuro nello zaino!",
							0, pChar, pTmp, pTmp, TO_CHAR);
						act("e $d sfugge anche $p!", 0, pChar, pTmp, pTmp, TO_ROOM);
					}
					else {
						obj_to_room(pTmp, pChar->in_room);
						act("e ti casca anche $p!", 0, pChar, pTmp, pTmp, TO_CHAR);
						act("e $d casca anche $p!", 0, pChar, pTmp, pTmp, TO_ROOM);
					}
					if(HasClass(pChar, CLASS_RANGER)) {
						LearnFromMistake(pChar, SKILL_DUAL_WIELD, FALSE, 95);
					}
				}
			}
		}
	}
}

void NPCAttacks(char_data* pChar) {
	if(!char_is_valid(pChar)) {
		return;
	}

	auto swing_at = [pChar](char_data* victim) -> bool {
		if(!char_is_valid(victim) || victim->attackers >= 6) {
			return false;
		}
		return combat_pulse_ended(hit(pChar, victim, TYPE_UNDEFINED));
	};

	auto swing_once = [pChar, &swing_at]() -> bool {
		if(!char_is_valid(pChar)) {
			return true;
		}
		char_data* victim = pChar->specials.fighting;
		if(victim != nullptr) {
			if(!char_is_valid(victim)) {
				unlink_from_combat_list(pChar);
				return true;
			}
			return combat_pulse_ended(hit(pChar, victim, TYPE_UNDEFINED));
		}
		if(char_data* hatee = FindAHatee(pChar)) {
			return swing_at(hatee);
		}
		if(char_data* attacker = FindAnAttacker(pChar)) {
			return swing_at(attacker);
		}
		return false;
	};

	float fAttacks = pChar->mult_att;
	while(fAttacks > 0.999) {
		if(swing_once()) {
			return;
		}
		fAttacks -= 1.0;
	}
#if 0
	if(GET_RACE(pChar) == RACE_MFLAYER && pChar->specials.fighting) {
		MindflayerAttack(pChar, pChar->specials.fighting);
	}
#endif
	if(fAttacks > .01) {
		const int iPerc = number(1, 100);
		if(iPerc <= static_cast<int>(fAttacks * 100.0) && swing_once()) {
			return;
		}
	}
}

static void unlink_from_combat_list(struct char_data* ch) {
	struct char_data* tmp;

	if(ch == nullptr) {
		return;
	}

	if(combat_next_dude == ch) {
		combat_next_dude = ch->next_fighting;
	}

	if(combat_list == ch) {
		combat_list = ch->next_fighting;
	}
	else {
		for(tmp = combat_list; tmp && tmp->next_fighting != ch; tmp = tmp->next_fighting);
		if(tmp) {
			tmp->next_fighting = ch->next_fighting;
		}
	}

	ch->next_fighting = nullptr;
	ch->specials.fighting = nullptr;
}

void purge_char_from_combat(char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	StopAllFightingWith(ch);
	if(ch->specials.fighting != nullptr) {
		stop_fighting(ch);
	}
	else {
		unlink_from_combat_list(ch);
	}
}

/* control the fights going on */

void perform_violence(unsigned long currentPulse) {
	struct char_data* ch;
	int tdir, cmv, max_cmv, caught, rng, tdr;

	/* Visualizzazione compatta: i colpi di tutto il round escono alla fine,
	 * una riga per attaccante (o gruppo di mob uguali), vittima e tipo. */
	std::optional<CompactCombatScope> compact_round;
	compact_round.emplace();

	for(ch = combat_list; ch; ch = combat_next_dude) {
		struct room_data* rp;
		struct char_data* vict;

		if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "perform_violence: stale combat_list entry (magic %d), truncating combat_list",
				   ch->nMagicNumber);
			/* Cannot safely read ch->next_fighting or write into a freed char;
			 * unlink ch and any untrustworthy tail behind it. */
			if(combat_list == ch) {
				combat_list = nullptr;
			}
			else {
				struct char_data* prev = combat_list;
				while(prev != nullptr && prev->next_fighting != ch) {
					if(prev->nMagicNumber != CHAR_VALID_MAGIC) {
						prev = nullptr;
						break;
					}
					prev = prev->next_fighting;
				}
				if(prev != nullptr) {
					prev->next_fighting = nullptr;
				}
			}
			combat_next_dude = nullptr;
			break;
		}

		combat_next_dude = ch->next_fighting;

		rp = real_roomp(ch->in_room);

		vict = ch->specials.fighting;
		if(vict == nullptr || vict->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "perform_violence: %s fighting stale opponent",
				   GET_NAME(ch));
			unlink_from_combat_list(ch);
			continue;
		}
		else if(rp && rp->room_flags&PEACEFUL) {
			mudlog(LOG_SYSERR,
				   "perform_violence() found %s fighting in a PEACEFUL room.",
				   ch->player.name);
			stop_fighting(ch);
		}
		else if(ch == ch->specials.fighting) {
			stop_fighting(ch);
		}
		else {
			if(IS_NPC(ch)) {
				struct char_data* rec;

				DevelopHatred(ch, ch->specials.fighting);
				rec = ch->specials.fighting;
				if(!IS_PC(ch->specials.fighting)) {
					while(rec->master) {
						if(rec->master->in_room == ch->in_room) {
							AddHated(ch, rec->master);
							rec = rec->master;
						}
						else {
							break;
						}
					}
				}
			}

			if(AWAKE(ch) && ch->in_room == ch->specials.fighting->in_room &&
					!IS_AFFECTED(ch, AFF_PARALYSIS)) {
				if(!IS_NPC(ch)) {
					PCAttacks(ch);
				}
				else {
					NPCAttacks(ch);
				}
			}
			else { /* Not in same room or not awake */
				stop_fighting(ch);
			}
		}
	}

	/* fine del round: escono le righe compatte */
	compact_round.reset();

	char_data* pNext;
	/* charging loop */
	for(ch = character_list; ch; ch = pNext) {
		pNext = ch->next;
		/* If charging deal with that */
		if(ch->specials.charging && !char_pending_extract(ch)) {
			caught = 0;
			max_cmv = 2;
			cmv = 0;
			while(cmv < max_cmv && caught == 0) {
				if(ch->in_room == ch->specials.charging->in_room) {
					caught = 1;
				}
				else {
					/* Continue in a straight line */
					if(clearpath_move(ch, ch->in_room, ch->specials.charge_dir)) {
						do_move(ch, "\0", ch->specials.charge_dir + 1);
						if(!ch || ch->nMagicNumber != CHAR_VALID_MAGIC) {  // SALVO controllo che non sia caduto in DT
							ch = pNext;
							break;
						}
						cmv++;
					}
					else {
						caught = 2;
					}
				}
			}
			switch(caught) {
			case 1 : /* Caught him */
				act("$n vede $N ed attacca!", TRUE, ch, 0, ch->specials.charging,
					TO_NOTVICT);
				act("$n ti vede ed attacca!", TRUE, ch, 0, ch->specials.charging,
					TO_VICT);
				act("Vedi $N e l$B attacchi!", TRUE, ch, 0, ch->specials.charging,
					TO_CHAR);
				if(hit(ch, ch->specials.charging, TYPE_UNDEFINED) != SubjectDead) {
					ch->specials.charging = NULL;
				}
				break;
			case 2 : /* End of line and didn't catch him */
				tdir = can_see_linear(ch, ch->specials.charging, &rng, &tdr);
				if(tdir > -1) {
					ch->specials.charge_dir = tdr;
				}
				else {
					ch->specials.charging = NULL;
					act("$n si guarda intorno scoraggiat$b.", FALSE, ch, 0, 0,
						TO_ROOM);
				}
				break;
			default : /* Still charging */
				break;
			}
		}
	}
}

/****************************************************************************
* Questa procedura da (e restituisce) un punteggio a pNewChar in base alle
* preferenze di pChar in tema di attacco. In pratica serve per scegliere
* quale personaggio attaccare in caso di piu' personaggi in una locazione
* *************************************************************************/

int GetBonusToAttack(struct char_data* pChar, struct char_data* pNewChar) {
	int aiClassBonus[ 4 ][ 7 ] = {
		/* W  C  T   N   M   K  D   */
		{ 4, 0, 1, -2, -3,  3, 2 },
		{ 4, 2, 1, -2, -1,  3, 1 },
		{ 4, 3, 0, -2,  1, -1, 1 },
		{ 1, 6, 0, -2,  2, -1, 2 }
	};
	int iBonus = 0, iIntIdx;


	if(IS_AFFECTED(pNewChar, AFF_FIRESHIELD)) {
#if ALAR
		return -1*number(4,14);
#else
		return -4;
#endif
	}

	/*
	 * A seconda della intelligenza, la creatura preferisce attaccare i
	 * guerrieri od i seguaci della magia (maghi e chierici).
	 *
	 */

	if(pChar->abilities.intel <= 8) {
		iIntIdx = 0;
	}
	else if(pChar->abilities.intel <= 10) {
		iIntIdx = 1;
	}
	else if(pChar->abilities.intel <= 12) {
		iIntIdx = 2;
	}
	else {
		iIntIdx = 3;
	}

	if(!IS_NPC(pNewChar)) {
		if(affected_by_spell(pNewChar, SKILL_DISGUISE) ||
				affected_by_spell(pNewChar, SKILL_PSYCHIC_IMPERSONATION)) {
			/* 50% chance to not attack disguised person */
			if(number(1, 101) > 50) {
				return -10;
			}
		}
		if(HasClass(pNewChar, CLASS_WARRIOR | CLASS_BARBARIAN |
					CLASS_PALADIN | CLASS_RANGER)) {
			iBonus += aiClassBonus[ iIntIdx ][ 0 ];
		}

		if(HasClass(pNewChar, CLASS_CLERIC)) {
			iBonus += aiClassBonus[ iIntIdx ][ 1 ];
		}

		if(HasClass(pNewChar, CLASS_MAGIC_USER) ||
				HasClass(pNewChar, CLASS_SORCERER)) {
			iBonus += aiClassBonus[ iIntIdx ][ 4 ];
		}

		if(HasClass(pNewChar, CLASS_THIEF | CLASS_PSI)) {
			iBonus += aiClassBonus[ iIntIdx ][ 2 ];
		}

		if(HasClass(pNewChar, CLASS_DRUID)) {
			iBonus += aiClassBonus[ iIntIdx ][ 6 ];
		}

		if(HasClass(pNewChar, CLASS_MONK)) {
			iBonus += aiClassBonus[ iIntIdx ][ 5 ];
		}
	}
	else {
		iBonus += aiClassBonus[ iIntIdx ][ 3 ];
	}

	if(pChar->abilities.intel >= 15) {
		iBonus -= pNewChar->attackers*2;
	}
#if !ALAR
	if(IS_GOOD(pChar)) {
		if(IS_EVIL(pNewChar)) {
			iBonus++;
		}
		else if(IS_GOOD(pNewChar)) {
			iBonus--;
		}
	}
	else if(IS_EVIL(pChar)) {
		if(IS_NEUTRAL(pNewChar)) {
			iBonus += 1;
		}
		else if(IS_GOOD(pChar)) {
			iBonus += 2;
		}
	}
#else
	if(IS_GOOD(pChar)) {
		if(IS_EVIL(pNewChar)) {
			iBonus+=5;
		}
		else if(IS_GOOD(pNewChar)) {
			iBonus-=10;
		}
	}
	else if(IS_EVIL(pChar)) {
		if(IS_EVIL(pNewChar)) {
			iBonus -= 5;
		}
		else if(IS_GOOD(pNewChar)) {
			iBonus += 10;
		}
	}
	iBonus +=(GetMaxLevel(pChar)-GetMaxLevel(pNewChar));
	iBonus +=(int)((GET_HIT(pChar)-GET_HIT(pNewChar))/50);
#endif
	/* I multiclasse vengono attaccati per primi */
	iBonus += (HowManyClasses(pNewChar)-1) * 5;

	return iBonus;
}

/***************************************************************************
* Questa procedura , chiamata dalle varie findvictim, switcha dalla vittima
* al suo principe se questi e' in vista.
* *************************************************************************/
struct char_data* SwitchVictimToPrince(struct char_data* pAtt,
									   struct char_data* pVict) {
	struct char_data* pTemp=(struct char_data*)NULL;
	struct char_data* pTemp2=(struct char_data*)NULL;
	bool isBG;
	isBG=HAS_BODYGUARD(pVict);
	PushStatus("SwitchVictimToPrince");
	if(pVict && pAtt && (HAS_PRINCE(pVict) || isBG)) {
		if(isBG) {
			pTemp=get_char_room_vis(pAtt,GET_BODYGUARD(pVict));
		}
		if(!pTemp &&HAS_PRINCE(pVict)) {
			pTemp=get_char_room_vis(pAtt,GET_PRINCE(pVict));
		}
		if(pTemp &&IS_PRINCE(pTemp) &&HAS_BODYGUARD(pTemp))
			/* Prince, se con la guardia del corpo riswitcho */
		{
			pTemp2=get_char_room_vis(pAtt,GET_BODYGUARD(pTemp));
			if(pTemp2 && in_group_strict(pTemp,pTemp2)) {
				pTemp=pTemp2;
			}
		}
		if(pTemp && in_group_strict(pTemp,pVict) && number(1,19)<(isBG?GET_DEX(pTemp):20)) {
			mudlog(LOG_CHECK,"SWITCH1 %s (saver)",GET_NAME(pTemp));
			mudlog(LOG_CHECK,"SWITCH2 %s (saved)",GET_NAME(pVict));
			act("Stavi per essere attaccat$B ma $n interviene!",
				FALSE, pTemp,0,pVict,TO_VICT);
			act("$N stava per essere attaccat$B ma tu intervieni!",
				FALSE, pTemp,0,pVict,TO_CHAR);
			act("$N stava per essere attaccat$B ma $n interviene!",
				FALSE, pTemp,0,pVict,TO_NOTVICT);
			pVict=pTemp;

		}
	}
	PopStatus();
	return(pVict);
}


/***************************************************************************
* Le tre procedure che seguono restituiscono il puntatore ad un personaggio
* da attaccare. La prima e' usata in genere per le creature agressive e
* restituisce solo PC o creature che non appartengono alla stessa razza o
* zona di pChar. La seconda cerca qualunque vittima senza preoccuparsi
* se la creatura appartiene alla propria zona.
* La terza viene usata per le creature che proteggono il loro padrone o per
* quelle attaccate che devono decidere a chi fare qualcosa di cattivo.
* ************************************************************************/

struct char_data* FindVictim(struct char_data* pChar) {
	struct char_data* pLoopChar, *pBetterChar = NULL;
	int iBonus, iBetterBonus = -1;

	if(pChar->in_room < 0) {
		return NULL;
	}
	if(mob_untouchable(pChar)) { /* Blocco minimo: un mob ACT_IMMORTAL non sceglie bersagli */
		return nullptr;
	}
	PushStatus("FindVictim");

	for(pLoopChar = (real_roomp(pChar->in_room))->people; pLoopChar;
			pLoopChar = pLoopChar->next_in_room) {
		if(fight_forbidden(pChar, pLoopChar)) { /* Blocco minimo: mai bersagli ACT_IMMORTAL */
			continue;
		}
		/* Olimpo: NPC area non si aggrediscono tra loro. */
		if(is_olympus_npc(pChar) && is_olympus_npc(pLoopChar)) {
			continue;
		}
		if(IS_PC(pLoopChar) ||
				((pLoopChar->specials.zone != pChar->specials.zone &&
				  !strchr(zone_table[ pChar->specials.zone ].races,
						  GET_RACE(pLoopChar))) ||
				 IS_SET(pLoopChar->specials.act, ACT_ANNOYING))) {
			if(!IS_SET(pChar->specials.act, ACT_WIMPY) || !AWAKE(pLoopChar)) {
				if(!in_group(pChar, pLoopChar)) {

					if((IS_NPC(pLoopChar) ||
							!IS_SET(pLoopChar->specials.act, PLR_NOHASSLE)) &&
							!IS_AFFECTED(pLoopChar, AFF_SNEAK) && pChar != pLoopChar &&
							CAN_SEE(pChar, pLoopChar)) {

						iBonus = GetBonusToAttack(pChar, pLoopChar);

						if(pBetterChar == NULL ||
								(iBonus >= iBetterBonus && iBonus > -10)) {
							pBetterChar = pLoopChar;
							iBetterBonus = iBonus;
						}
					}
				}

			}
		}
	}
	pBetterChar=SwitchVictimToPrince(pChar,pBetterChar);
	PopStatus();
	return(pBetterChar);
}

struct char_data* FindAnyVictim(struct char_data* pChar) {
	struct char_data* pLoopChar, *pBetterChar = NULL;
	int iBonus, iBetterBonus = -1;

	if(pChar->in_room < 0) {
		return NULL;
	}
	PushStatus("FindAnyVictim");
	for(pLoopChar = (real_roomp(pChar->in_room))->people; pLoopChar;
			pLoopChar = pLoopChar->next_in_room) {
		if(IS_PC(pLoopChar) || !SameRace(pChar, pLoopChar)) {
			if(!IS_AFFECTED(pChar, AFF_CHARM) || pChar->master != pLoopChar) {
				if((IS_NPC(pLoopChar) ||
						!IS_SET(pLoopChar->specials.act, PLR_NOHASSLE)) &&
						CAN_SEE(pChar, pLoopChar)) {
					iBonus = GetBonusToAttack(pChar, pLoopChar);

					if(pBetterChar == NULL || iBonus >= iBetterBonus) {
						pBetterChar = pLoopChar;
						iBetterBonus = iBonus;
					}
				}
			}
		}
	}
	pBetterChar=SwitchVictimToPrince(pChar,pBetterChar);
	PopStatus();
	return pBetterChar;
}

struct char_data* FindAnAttacker(struct char_data* pChar) {
	struct char_data* pLoopChar, *pBetterChar = NULL;
	int iBonus, iBetterBonus = -1;

	if(pChar->in_room < 0) {
		return NULL;
	}
	PushStatus("FindAnAttacker");
	for(pLoopChar = (real_roomp(pChar->in_room))->people; pLoopChar;
			pLoopChar = pLoopChar->next_in_room) {
		if(pChar != pLoopChar && pLoopChar->specials.fighting == pChar) {
			iBonus = GetBonusToAttack(pChar, pLoopChar);

			if(pBetterChar == NULL || iBonus >= iBetterBonus) {
				pBetterChar = pLoopChar;
				iBetterBonus = iBonus;
			}
		}
	}
	PopStatus();
	return pBetterChar;
}

bool BreakLifeSaverObj(struct char_data* ch) {
	int found=-1, i, j;
	struct obj_data* o;
	bool broken = false;

	/* check eq for object with the effect */
	for(i = 0; i< MAX_WEAR && (found<0); i++) {
		if(ch->equipment[i]) {
			o = ch->equipment[i];
			for(j=0; j<MAX_OBJ_AFFECT; j++) {
				if(o->affected[j].location == APPLY_SPELL) {
					if(IS_SET(o->affected[j].modifier,AFF_LIFE_PROT)) {
						mudlog(LOG_CHECK,"LIFE-PROT ha salvato la pelle a %s",
							   GET_NAME(ch));
						found = i;
					}

				}
			}
		}
	}
	if(found>=0) {
		/* break the object. */
		act("$c0011$p $c0007si $c0009frantuma $c0007"
			"in un accecante lampo di luce!", TRUE, ch,
			ch->equipment[ found ], 0, TO_CHAR);
		if((o = unequip_char(ch, found)) != NULL) {
			MakeScrap(ch,NULL, o);
			broken = true;
		}
	}
	return broken;
}

int BrittleCheck(struct char_data* ch, struct char_data* v, int dam) {
	char buf[200];
	struct obj_data* obj;

	if(dam <= 0 || !char_is_valid(ch)) {
		return FALSE;
	}

	auto slot_sane = [](struct obj_data* o) -> bool {
		return o != nullptr &&
			   reinterpret_cast<std::uintptr_t>(o) > 0x10000u;
	};

	if(slot_sane(ch->equipment[LOADED_WEAPON])) {
		obj = ch->equipment[LOADED_WEAPON];
		if(obj->equipped_by != ch) {
			ch->equipment[LOADED_WEAPON] = nullptr;
			return FALSE;
		}
		if((obj = unequip_char(ch, LOADED_WEAPON)) != nullptr) {
			sprintf(buf, "%s si danneggia nel colpo.\n\r", obj->short_description);
			send_to_char(buf, ch);
			MakeScrap(ch, v, obj);
			return TRUE;
		}
	}
	else if(ch->equipment[LOADED_WEAPON]) {
		ch->equipment[LOADED_WEAPON] = nullptr;
	}

	if(slot_sane(ch->equipment[WIELD]) &&
			IS_OBJ_STAT(ch->equipment[WIELD], ITEM_BRITTLE)) {
		obj = ch->equipment[WIELD];
		if(obj->equipped_by != ch) {
			ch->equipment[WIELD] = nullptr;
			return FALSE;
		}
		if((obj = unequip_char(ch, WIELD)) != nullptr) {
			sprintf(buf, "%s si distrugge.\n\r", obj->short_description);
			send_to_char(buf, ch);
			MakeScrap(ch, v, obj);
			return TRUE;
		}
	}
	else if(ch->equipment[WIELD] && !slot_sane(ch->equipment[WIELD])) {
		ch->equipment[WIELD] = nullptr;
	}
	return FALSE;
}

unsigned DamageTypeImmunityBit(int type) {
	unsigned Our_Bit = 0;

	switch(type) {
	case SPELL_FIREBALL:
	case SPELL_BURNING_HANDS:
	case SPELL_FLAMESTRIKE:
	case SPELL_FIRE_BREATH:
	case SPELL_HEAT_STUFF:
	case SPELL_FIRESTORM:
	case SPELL_INCENDIARY_CLOUD:
	case SKILL_MIND_BURN:
	case SPELL_GEYSER:
	case TYPE_GENERIC_FIRE:
		Our_Bit = IMM_FIRE;
		break;

	case SPELL_SHOCKING_GRASP:
	case SPELL_LIGHTNING_BOLT:
	case SPELL_CALL_LIGHTNING:
	case SPELL_LIGHTNING_BREATH:
	case SPELL_CHAIN_LIGHTNING:
	case TYPE_GENERIC_ELEC:
		Our_Bit = IMM_ELEC;
		break;

	case SPELL_CHILL_TOUCH:
	case SPELL_CONE_OF_COLD:
	case SPELL_ICE_STORM:
	case SPELL_FROST_BREATH:
	case TYPE_GENERIC_COLD:
		Our_Bit = IMM_COLD;
		break;

	case SPELL_MAGIC_MISSILE:
	case SPELL_PRISMATIC_SPRAY:
	case SPELL_METEOR_SWARM:
	case SPELL_DISINTEGRATE:
	case SKILL_DISINTEGRATE:
	case TYPE_GENERIC_ENERGY:
		Our_Bit = IMM_ENERGY;
		break;

	case SPELL_SUNRAY:
	case SPELL_COLOUR_SPRAY:
	case SKILL_HOLY_WARCRY:
	case SPELL_HOLY_WORD:
	case SPELL_HEAL:
	case SPELL_MINOR_HEAL:
	case SPELL_CURE_LIGHT:
	case SPELL_CURE_SERIOUS:
	case SPELL_CURE_CRITIC:
		Our_Bit = IMM_RADIANT;
		break;

	case SKILL_PSIONIC_BLAST:
	case SKILL_PSYCHIC_CRUSH:
	case SKILL_ULTRA_BLAST:
		Our_Bit = IMM_PSYCHIC;
		break;

	case SPELL_EARTHQUAKE:
	case SKILL_BELLOW:
		Our_Bit = IMM_THUNDER;
		break;

	case SPELL_ENERGY_DRAIN:
	case SPELL_UNHOLY_WORD:
	case SPELL_HARM:
	case SPELL_MINOR_HARM:
	case SPELL_CAUSE_LIGHT:
	case SPELL_CAUSE_SERIOUS:
	case SPELL_CAUSE_CRITICAL:
		Our_Bit = IMM_DRAIN;
		break;

	case SPELL_ACID_BREATH:
	case SPELL_ACID_BLAST:
	case SPELL_GREEN_SLIME:
	case TYPE_GENERIC_ACID:
		Our_Bit = IMM_ACID;
		break;

	case SKILL_BACKSTAB:
	case TYPE_PIERCE:
	case TYPE_STING:
	case TYPE_STAB:
	case TYPE_RANGE_WEAPON:
		Our_Bit = IMM_PIERCE;
		break;

	case TYPE_SLASH:
	case TYPE_WHIP:
	case TYPE_CLEAVE:
	case TYPE_CLAW:
		Our_Bit = IMM_SLASH;
		break;

	case TYPE_BLUDGEON:
	case TYPE_HIT:
	case SKILL_KICK:
	case SKILL_BASH:
	case TYPE_CRUSH:
	case TYPE_BITE:
	case TYPE_SMASH:
	case TYPE_SMITE:
	case TYPE_BLAST:
		Our_Bit = IMM_BLUNT;
		break;

	case SPELL_POISON:
	case SPELL_GAS_BREATH:
		Our_Bit = IMM_POISON;
		break;

	default:
		break;
	}
	return Our_Bit;
}

namespace {
/* Resistenza di ch (la VITTIMA) al tipo bit, con i tetti per classe
 * dell'attaccante. Monaco: bypass totale (0). Barbaro: tetto +50. */
int PreProcResistance(struct char_data* ch, unsigned bit, int classe) {
	if(classe == CLASS_MONK) {
		return 0;
	}
	int r = GetEffectiveResistance(ch, bit);
	/* Necrotic (IMM_DRAIN): un PG conta al massimo +50 (+80 se la razza e'
	 * immune, fino a 60/65 con protezione dalla necrosi), quindi non e' mai
	 * immune al danno necrotic. */
	if(bit == IMM_DRAIN && IS_PC(ch)) {
		r = std::min(r, NecroticPcDamageCap(ch));
	}
	if(classe == CLASS_BARBARIAN && r > 50) {
		r = 50;
	}
	return r;
}
} // namespace

bool IsDamageImmune(struct char_data* ch, int type, int classe) {
	const unsigned bit = DamageTypeImmunityBit(type);
	return bit != 0 && PreProcResistance(ch, bit, classe) >= 100;
}

int PreProcDam(struct char_data* ch, int type, int dam, int classe) {
	const unsigned Our_Bit = DamageTypeImmunityBit(type);
	if(Our_Bit == 0) {
		return dam;
	}

	/*
	 * Resistenze percentuali su resistance[] (sync gia' fatto).
	 * r>=100 -> dam=0 (immune totale): il messaggio d'immunita' lo da'
	 * DamageMessages (DamageTrivia segna il tipo in g_immunity_bit).
	 * I -1 di globo/shield/anti-magia restano altrove: hanno gia' il loro act.
	 */
	const int r = PreProcResistance(ch, Our_Bit, classe);
	if(r >= 100) {
		return 0;
	}
	if(r != 0) {
		dam -= (dam * r) / 100;
	}

	return dam;
}


int DamageOneItem(struct char_data* ch, int dam_type, struct obj_data* obj) {
	int num;
	char buf[256];

	num = DamagedByAttack(obj, dam_type);
	if(num) {
		sprintf(buf, "%s si %s.\n\r",obj->short_description,
				ItemDamType[dam_type-1]);
		send_to_char(buf,ch);
		if(num == -1) {   /* destroy object*/
			return(TRUE);

		}
		else {     /* "damage item"  (armor), (weapon) */
			if(DamageItem(ch, obj, num)) {
				return(TRUE);
			}
		}
	}
	return(FALSE);

}

void MakeScrap(struct char_data* ch,struct char_data* v, struct obj_data* obj) {
	struct obj_data* t, *x;
	struct char_data* owner = nullptr;

	if(obj == nullptr) {
		return;
	}

	if(obj->carried_by) {
		owner = obj->carried_by;
	}
	else if(obj->equipped_by) {
		owner = obj->equipped_by;
	}
	else if(ch && IS_PC(ch)) {
		/* DamageAllStuff unequips before MakeScrap; owner links are cleared. */
		owner = ch;
	}

#if USE_MYSQL
	if(owner && IS_PC(owner) && toon_is_migrated_by_name(GET_NAME(owner))) {
		character_item_loss_log(owner, obj, kItemLossCombatBreak);
		if(!mark_scrapped_item_mysql(GET_NAME(owner), obj)) {
			mudlog(LOG_SYSERR, "MakeScrap: mark_scrapped_item_mysql failed for %s",
				   GET_NAME(owner));
		}
	}
#endif

	if(obj == nullptr) {
		return;
	}

	act("$p cade a terra in frantumi.", TRUE, ch, obj, 0, TO_CHAR);
	act("$p cade a terra in frantumi.", TRUE, ch, obj, 0, TO_ROOM);

	t = read_object(30, VIRTUAL);

	const std::string desc = "I frammenti di " +
		std::string(obj->short_description ? obj->short_description : "") +
		" sono sparsi qui per terra.";

	free(t->description);
	t->description = strdup(desc.c_str());

	const std::string sdesc = "i frammenti di " +
		std::string(obj->short_description ? obj->short_description : "");
	free(t->short_description);
	t->short_description = strdup(sdesc.c_str());

	if(obj->carried_by) {
		obj_from_char(obj);
	}
	else if(obj->equipped_by) {
		obj = unequip_char(ch, obj->eq_pos);
	}

	if(v) {
		obj_to_room(t, ch->in_room);
	}
	else {
		obj_to_room(t, ch->in_room);
	}

	t->obj_flags.value[0] = 20;

	while(obj->contains) {
		x = obj->contains;
		obj_from_obj(x);
		obj_to_room(x, ch->in_room);
	}


	check_falling_obj(t, ch->in_room);

	extract_obj(obj);

	DestroyedItems = 1;

}

void DamageAllStuff(struct char_data* ch, int dam_type) {
	int j;
	struct obj_data* obj, *next;

	/* this procedure takes all of the items in equipment and inventory
	 and damages the ones that should be damaged */

	/* equipment */

	for(j = 0; j < MAX_WEAR; j++) {
		if(ch->equipment[j] && ch->equipment[j]->item_number>=0) {
			obj = ch->equipment[j];
			if(DamageOneItem(ch, dam_type, obj)) {
				/* TRUE == destroyed */
				if((obj = unequip_char(ch,j))!=NULL) {
					MakeScrap(ch,NULL, obj);
				}
				else {
					mudlog(LOG_SYSERR, "hmm, really wierd in DamageAllStuff!");
				}
			}
		}
	}

	/* inventory */

	obj = ch->carrying;
	while(obj) {
		next = obj->next_content;
		if(obj->item_number >= 0) {
			if(DamageOneItem(ch, dam_type, obj)) {
				MakeScrap(ch,NULL, obj);
			}
		}
		obj = next;
	}

}


int DamageItem(struct char_data* ch, struct obj_data* o, int num) {
	/*  damage weapons or armor */

	if(ITEM_TYPE(o) == ITEM_ARMOR) {
		o->obj_flags.value[0] -= num;
		if(o->obj_flags.value[0] < 0) {
			return(TRUE);
		}
	}
	else if(ITEM_TYPE(o) == ITEM_WEAPON) {
		o->obj_flags.value[2] -= num;
		if(o->obj_flags.value[2] <= 0) {
			return(TRUE);
		}
	}
	return(FALSE);
}

int ItemSave(struct obj_data* i, int dam_type) {
	int num, j;

	/* obj fails save automatically it brittle */
	if(IS_OBJ_STAT(i,ITEM_BRITTLE)) {
		return(FALSE);
	}

	/* this is to keep immune objects from getting dammaged */
	if(IS_OBJ_STAT(i, ITEM_IMMUNE)) {
		return(TRUE);
	}

	/* this is to give resistant magic items a better chance to save */
	if(IS_OBJ_STAT(i, ITEM_RESISTANT)) {
		if(number(1,100)>=50) {
			return(TRUE);
		}
	}

	num = number(1,20);
	/* ALAR */
	/* Inserito drastico miglioramento dei tiri salvezza..
	 * solo una su 4 testa il tiro*/
	/* Rimosso per riammettere lo scrap nel mondo */
#if NOSCRAP
	if(number(0,3)) {
		return(TRUE);
	}
#endif
	if(num <= 1) {
		return(FALSE);
	}
	if(num >= 20) {
		return(TRUE);
	}

	for(j=0; j<MAX_OBJ_AFFECT; j++) {
		if((i->affected[j].location == APPLY_SAVING_SPELL) ||
				(i->affected[j].location == APPLY_SAVE_ALL)) {
			num -= i->affected[j].modifier;
		}
	}
	if(ITEM_TYPE(i) != ITEM_ARMOR) {
		num += 1;
	}

	if(num <= 1) {
		return(FALSE);
	}
	if(num >= 20) {
		return(TRUE);
	}

	if(num >= ItemSaveThrows[(int)GET_ITEM_TYPE(i)-1][dam_type-1]) {
		return(TRUE);
	}
	else {
		return(FALSE);
	}
}



int DamagedByAttack(struct obj_data* i, int dam_type) {
	int num = 0;

	if((ITEM_TYPE(i) == ITEM_ARMOR) || (ITEM_TYPE(i) == ITEM_WEAPON)) {
		while(!ItemSave(i,dam_type)) {
			num+=1;
			if(num > 75) {
				return(num);
			}  /* so anything with over 75 ac points will not be
			destroyed */
		}
		return(num);
	}
	else {
		if(ItemSave(i, dam_type)) {
			return(0);
		}
		else {
			return(-1);
		}
	}
}

int WeaponCheck(struct char_data* ch, struct char_data* v, int type, int dam, const char** block_msg) {
	int Immunity, total, j;

	/* Solo immune vera (+100) su nonmag/+1..+4; resist +50 sulle plus non conta.
	 * Il livello piu' alto basta (es. +3 copre anche +1/+2). */
	Immunity = GetWeaponImmunityLevel(v);

	if(Immunity < 0) {
		return(dam);
	}

	if((type < TYPE_HIT) || (type > TYPE_RANGE_WEAPON)) {
		return(dam);
	}
	else {
		if(type == TYPE_HIT || IS_NPC(ch)) {
			if(GetMaxLevel(ch) > ((Immunity+1) * (Immunity+1))+6 ||
					(HasClass(ch, CLASS_BARBARIAN)  &&
					 BarbarianToHitMagicBonus(ch) >= Immunity) ||
					(HasClass(ch,CLASS_MONK) && !WIELDING(ch) &&
					 BarbarianToHitMagicBonus(ch)+1 >= Immunity)) {
				return(dam);
			}
			else {
				if(block_msg != nullptr) {
					*block_msg = "Il tuo colpo e' inefficace contro $N.";
				}
				return(0);
			} /* was not TYPE_HIT or NPC */

		}
		else {
			total = 0;
			if(!ch->equipment[ WIELD ]) {
				if(block_msg != nullptr) {
					*block_msg = "$N ignora il tuo stupido attacco.";
				}
				return(0);
			}

			for(j=0; j<MAX_OBJ_AFFECT; j++) {
				if((ch->equipment[ WIELD ]->affected[ j ].location == APPLY_HITROLL)
						|| (ch->equipment[ WIELD ]->affected[ j ].location ==
							APPLY_HITNDAM)) {
					total += ch->equipment[ WIELD ]->affected[ j ].modifier;
				}
			}

			if(HasClass(ch, CLASS_BARBARIAN) && BarbarianToHitMagicBonus(ch) >
					total) {
				total = BarbarianToHitMagicBonus(ch);
			}

			if(total > Immunity) {
				return(dam);
			}
			else {
				if(block_msg != nullptr) {
					*block_msg = "$N ignora il tuo stupido attacco.";
				}
				return(0);
			}
		}
	}
}

void DamageStuff(struct char_data* v, int type, int dam, int location) {
	int num, dam_type;
	struct obj_data* obj;

	/* add a check for anti-magic shell or some other item protection */
	/* spell right here I would think */


	if(type >= TYPE_HIT && type <= TYPE_RANGE_WEAPON) {
		num = location ; /* modified to be consistent with location Gaia (7/2000)
                          also the shield is now subject to easy breaking */
		if(v->equipment[ num ]) {
			if((type == TYPE_BLUDGEON && dam > 10) ||
					(type == TYPE_CRUSH && dam > 5) ||
					(type == TYPE_SMASH && dam > 10) ||
					(type == TYPE_BITE && dam > 15) ||
					(type == TYPE_CLAW && dam > 20) ||
					(type == TYPE_SLASH && dam > 30) ||
					(type == TYPE_SMITE && dam > 10) ||
					(type == TYPE_HIT && dam > 40) ||
					(num == WEAR_SHIELD && dam > 1)) {
				if(DamageOneItem(v, BLOW_DAMAGE, v->equipment[ num ])) {
					if((obj = unequip_char(v, num)) != NULL) {
						MakeScrap(v, NULL, obj);
					}
				}
			}
		}
	}
	else {
		dam_type = GetItemDamageType(type);
		if(dam_type) {
			num = number(1, 50); /* as this number increases or decreases
				 * the chance of item damage decreases
				 * or increases */
			if(dam >= num) {
				DamageAllStuff(v, dam_type);
			}
		}
	}
}


int GetItemDamageType(int type) {

	switch(type) {
	case SPELL_FIREBALL:
	case SPELL_FLAMESTRIKE:
	case SPELL_FIRE_BREATH:
	case SPELL_INCENDIARY_CLOUD:
	case SKILL_MIND_BURN:
	case TYPE_GENERIC_FIRE:
		return(FIRE_DAMAGE);
		break;

	case SPELL_LIGHTNING_BOLT:
	case SPELL_CALL_LIGHTNING:
	case SPELL_LIGHTNING_BREATH:
	case TYPE_GENERIC_ELEC:
		return(ELEC_DAMAGE);
		break;

	case SPELL_CONE_OF_COLD:
	case SPELL_ICE_STORM:
	case SPELL_FROST_BREATH:
	case TYPE_GENERIC_COLD:
		return(COLD_DAMAGE);
		break;

	case SPELL_COLOUR_SPRAY:
	case SPELL_PRISMATIC_SPRAY:
	case SPELL_METEOR_SWARM:
	case SPELL_GAS_BREATH:
	case SPELL_DISINTEGRATE:
	case SKILL_DISINTEGRATE:
	case TYPE_GENERIC_ENERGY:
		return(BLOW_DAMAGE);
		break;

	case SPELL_ACID_BREATH:
	case SPELL_ACID_BLAST:
	case TYPE_GENERIC_ACID:
		return(ACID_DAMAGE);
	default:
		return(0);
		break;
	}

}

int SkipImmortals(struct char_data* v, int amnt, int attacktype) {
	if(victim_is_immortal_pc(v)) {
		amnt = 0; /* immortale: la lotta parte, nessun danno */
	}
	if(mob_untouchable(v)) {
		amnt = -1;
	}
	if(IS_PC(v) && IS_LINKDEAD(v) &&
			(attacktype == TYPE_SUFFERING || attacktype == SPELL_POISON || attacktype == SPELL_HEAT_STUFF)) {
		amnt = -1; /* pg linkdead: niente danni da veleno/calore/sofferenza */
	}
	return amnt;

}

void WeaponSpell(struct char_data* c, struct char_data* v,
				 struct obj_data* obj, int type) {
	int j, num;

	if(!char_is_valid(c) || !char_is_valid(v) ||
			c->in_room == NOWHERE || v->in_room == NOWHERE ||
			GET_POS(c) == POSITION_DEAD || GET_POS(v) == POSITION_DEAD) {
		return;
	}

	if((c->in_room == v->in_room && GET_POS(v) != POSITION_DEAD) ||
			(GET_POS(v) != POSITION_DEAD && type == TYPE_RANGE_WEAPON)) {
		if(GET_LEVEL(c, BestMagicClass(c)) > 6) {        /* GAIA 2000 bug fix */
			if((c->equipment[WIELD] && type >= TYPE_BLUDGEON && type <= TYPE_SMITE)
					|| (type == TYPE_RANGE_WEAPON && obj)) {
				struct obj_data* weapon;

				if(type == TYPE_RANGE_WEAPON) {
					weapon = obj;
				}
				else {
					weapon = c->equipment[WIELD];
				}

				for(j = 0; j < MAX_OBJ_AFFECT; j++) {
					if(!char_is_valid(c) || !char_is_valid(v) ||
							c->in_room == NOWHERE || v->in_room == NOWHERE ||
							GET_POS(c) == POSITION_DEAD || GET_POS(v) == POSITION_DEAD) {
						return;
					}
					if(type != TYPE_RANGE_WEAPON &&
							(c->in_room != v->in_room || c->equipment[WIELD] != weapon)) {
						return;
					}
					if(weapon->affected[j].location == APPLY_WEAPON_SPELL) {
						int iLevel;
						num = weapon->affected[j].modifier;
						if(num <= 0) {
							num = 1;
						}
						iLevel = MIN(4, GET_LEVEL(c, BestMagicClass(c)) / 6);
						/* Weapon procs cast as weak wands: no spellpower bonus. */
						SpellpowerSuppressGuard no_weapon_spell_sp;
						/* DamageMessages riconosce l'incantesimo dell'arma
						 * (visualizzazione compatta, opzione incantesimo arma) */
						WeaponSpellCasterGuard weapon_spell_caster(c);
						(*spell_info[num].spell_pointer)(iLevel, c, "", SPELL_TYPE_WAND,
														 v, 0);
					} /* was weapon spell */
				} /* MAX_OBJ for */
			} /* type check */
		} /* Check if newbie */
	} /* in same room */
}

void shoot(struct char_data* ch, struct char_data* victim) {
#if 0
	struct obj_data* bow, *arrow;
	int oldth,oldtd;
	int tohit=0, todam=0;

	/*
	 **  check for bow and arrow.
	 */


	bow = ch->equipment[HOLD];
	arrow = ch->equipment[WIELD];

	/* this is checked in do_shoot now */
	if(!bow) {
		send_to_char("Ti serve un'arma da tiro (come un arco).\n\r", ch);
		return;
	}
	else if(!arrow) {
		send_to_char("Ti serve un proiettile da sparare!\n\r", ch);
	}
	else if(!bow && !arrow) {
		send_to_char("Ti servono un'arma da tiro e un proiettile!\n\r",ch);
	}
	else {
		/*
		 **  for bows:  value[0] = arrow type
		 **             value[1] = type 0=short,1=med,2=longranged
		 **             value[2] = + to hit
		 **             value[3] = + to damage
		 */


		if(bow->obj_flags.value[0] != arrow->obj_flags.value[0]) {
			send_to_char("Quel proiettile non entra in quell'arma.\n\r", ch);
			return;
		}

		/*
		 **  check for bonuses on the bow.
		 */
		tohit = bow->obj_flags.value[2];
		todam = bow->obj_flags.value[3];

		/*
		 **   temporarily remove other stuff and add bow bonuses.
		 */
		oldth=GET_HITROLL(ch);
		oldtd=GET_DAMROLL(ch);
		/* figure range mods for this weapon */
		if(victim->in_room != ch->in_room) {
			switch(bow->obj_flags.value[1]) {
			case 0:
				tohit -=4;  /* short range weapon -4 to hit */
				break;
			case 1:
				tohit -=3;  /* med range weapon -3 to hit */
				break;
			case 2:
				tohit -=2;  /* long range weapon -2 to hit */
				break;
			default:
				tohit-=1;  /* unknown, default to -1 tohit */
				break;
			} /* end switch */
		}

		/* set tohit and dam to bows only, lets not use cumalitive of what */
		/* they already have */

		GET_HITROLL(ch)=tohit;
		GET_DAMROLL(ch)=todam;

		act("$n spara $p contro $N!", FALSE, ch, arrow, victim, TO_NOTVICT);
		act("$n ti lancia $p", FALSE, ch, arrow, victim, TO_VICT);
		act("Spari a $N con $p", FALSE, ch, arrow, victim, TO_CHAR);

		/*
		 **   fire the weapon.
		 */
		MissileHit(ch, victim, TYPE_UNDEFINED);

		GET_HITROLL(ch)=oldth;
		GET_DAMROLL(ch)=oldtd;

	}

	mudlog(LOG_CHECK, "end shoot, fight.c");

#endif
}

struct char_data* FindMetaVictim(struct char_data* ch) {
	struct char_data* tmp_ch;
	unsigned char found=FALSE;
	unsigned short total=0;

	if(mob_untouchable(ch)) { /* Blocco minimo: un mob ACT_IMMORTAL non sceglie bersagli */
		return nullptr;
	}
	PushStatus("FindMetaVictim");
	if(ch->in_room < 0) {
		return(0);
	}

	for(tmp_ch = (real_roomp(ch->in_room))->people; tmp_ch;
			tmp_ch=tmp_ch->next_in_room) {
		if(is_olympus_npc(ch) && is_olympus_npc(tmp_ch)) {
			continue;
		}
		if(CAN_SEE(ch,tmp_ch) && !IS_SET(tmp_ch->specials.act,PLR_NOHASSLE) && !fight_forbidden(ch, tmp_ch)) {
			if(!(IS_AFFECTED(ch, AFF_CHARM)) || (ch->master != tmp_ch)) {
				if(!SameRace(ch, tmp_ch)) {
					found = TRUE;
					total++;
				}
			}
		}
	}

	/* if no legal enemies have been found, return 0 */

	if(!found) {
		PopStatus();
		return(0);
	}

	total = number(1,(int)total);

	for(tmp_ch = (real_roomp(ch->in_room))->people; tmp_ch;
			tmp_ch=tmp_ch->next_in_room) {
		if(is_olympus_npc(ch) && is_olympus_npc(tmp_ch)) {
			continue;
		}
		if(CAN_SEE(ch,tmp_ch) && !IS_SET(tmp_ch->specials.act,PLR_NOHASSLE) && !fight_forbidden(ch, tmp_ch)) {
			if(!SameRace(tmp_ch, ch)) {
				total--;
				if(total == 0) {
					tmp_ch=SwitchVictimToPrince(ch,tmp_ch);
					PopStatus();
					return(tmp_ch);
				}

			}
		}
	}
	PopStatus();
	if(ch->specials.fighting) {
		return(ch->specials.fighting);
	}

	return(0);

}


/*
* returns, extracts, switches etc.. anyone.
*/
void NailThisSucker(struct char_data* ch) {

	long room_num;
	room_num=ch->in_room;

	char_from_room(ch);
	if(IS_PC(ch)) {
		mudlog(LOG_PLAYERS, "%s hit a DeathTrap in room %s[%ld]\r\n",
			   GET_NAME_DESC(ch), real_roomp(room_num)->name,room_num);
		char_to_room(ch,1);
		GET_MANA(ch) = 1;
		alter_mana(ch,0);
		GET_MOVE(ch) = 1;
		alter_move(ch,0);
		GET_HIT(ch) = 1;
		alter_hit(ch,0);

		/* danneggio l'eq come accade da Thanatos, gli oggetti artifact
		si salveranno. */

		for(auto i=TYPE_GENERIC_FIRST; i<=TYPE_GENERIC_LAST; i++) {
#if NOSCRAP
			DamageStuff(ch,i,200,5);
			DamageStuff(ch,i,200,5);
			DamageStuff(ch,i,200,5);
#endif
			DamageStuff(ch,i,200,5);
		}

		GET_POS(ch) = POSITION_STUNNED;
		send_to_char("\n$c0008Il nulla ti avvolge mentre la tua forma corporea viene dilaniata...$c0007\n", ch);
	}
	else {
		mudlog(LOG_MOBILES, "%s hit a DeathTrap in room %s[%ld]\r\n",
			   GET_NAME_DESC(ch), real_roomp(room_num)->name,room_num);
		if(ch->lStartRoom != 0) {
			char_to_room(ch, ch->lStartRoom);
		}
		else {
			/* transfer rimuove la stanza d'appartenenza al mob, mettiamo un check che
			   elimini direttamente il mob nel caso. */
			extract_char(ch);
		}
	}
}


int GetFormType(struct char_data* ch) {
	int num;

	num = number(1,100);
	switch(GET_RACE(ch)) {
	case RACE_REPTILE:
		if(num <= 50) {
			return(TYPE_CLAW);
		}
		else {
			return(TYPE_BITE);
		}
		break;
	case RACE_LYCANTH:
	case RACE_DRAGON:
	case RACE_DRAGON_RED    :
	case RACE_DRAGON_BLACK  :
	case RACE_DRAGON_GREEN  :
	case RACE_DRAGON_WHITE  :
	case RACE_DRAGON_BLUE   :
	case RACE_DRAGON_SILVER :
	case RACE_DRAGON_GOLD   :
	case RACE_DRAGON_BRONZE :
	case RACE_DRAGON_COPPER :
	case RACE_DRAGON_BRASS  :
	case RACE_PREDATOR:
	case RACE_LABRAT:
		if(num <= 33) {
			return(TYPE_BITE);
		}
		else {
			return(TYPE_CLAW);
		}
		break;
	case RACE_INSECT:
		if(num <= 50) {
			return(TYPE_BITE);
		}
		else {
			return(TYPE_STING);
		}
		break;
	case RACE_ARACHNID:
	case RACE_DINOSAUR:
	case RACE_FISH:
	case RACE_SNAKE:
		return(TYPE_BITE);
		break;
	case RACE_BIRD:
	case RACE_SKEXIE:
		return(TYPE_CLAW);
		break;
	case RACE_GIANT:
	case RACE_GIANT_HILL   :
	case RACE_GIANT_FROST  :
	case RACE_GIANT_FIRE   :
	case RACE_GIANT_CLOUD  :
	case RACE_GIANT_STORM  :
	case RACE_GIANT_STONE  :
	case RACE_GOLEM:
		return(TYPE_BLUDGEON);
		break;
	case RACE_DEMON:
	case RACE_DEVIL:
	case RACE_TROLL:
	case RACE_TROGMAN:
	case RACE_LIZARDMAN:
		return(TYPE_CLAW);
		break;
	case RACE_TREE:
        if(num <= 60) {
			return(TYPE_WHIP);
		}
		else if(num < 80) {
			return(TYPE_SMITE);
		}
		else {
			return(TYPE_STING);
		}

		break;
	case RACE_MFLAYER:
		if(num <= 60) {
			return(TYPE_WHIP);
		}
		else if(num < 80) {
			return(TYPE_BITE);
		}
		else {
			return(TYPE_HIT);
		}
		break;
	case RACE_PRIMATE:
		if(num <= 70) {
			return(TYPE_HIT);
		}
		else {
			return(TYPE_BITE);
		}
		break;
	case RACE_TYTAN:
		return(TYPE_BLAST);
		break;
	default:
		return(TYPE_HIT);
	}
}

int MonkDodge(struct char_data* ch, struct char_data* v, int* dam) {
	if(number(1, 20000) < v->skills[SKILL_DODGE].learned*
			GET_LEVEL(v, MONK_LEVEL_IND)) {
		/* messaggi in DamageMessages (MonkDodgeMessages), con le opzioni COMBAT */
		*dam = 0;
		return 1;
	}
	*dam -= GET_LEVEL(ch, MONK_LEVEL_IND)/10;
	return 0;
}

int BarbarianToHitMagicBonus(struct char_data* ch) {
	int bonus=0;

	if(GetMaxLevel(ch) <=7) {
		bonus = 1;
	}
	else if(GetMaxLevel(ch) <= 8) {
		bonus = 2;
	}
	else if(GetMaxLevel(ch) <= 20) {
		bonus = 3;
	}
	else if(GetMaxLevel(ch) <= 28) {
		bonus = 4;
	}
	else if(GetMaxLevel(ch) <= 35) {
		bonus = 5;
	}
	else if(GetMaxLevel(ch) >35) {
		bonus = 5;
	}

	return(bonus);
}

int berserkthaco(struct char_data* ch) {
	if(GetMaxLevel(ch) <= 10) { /* -5 to hit when berserked */
		return(5);
	}
	if(GetMaxLevel(ch) <= 25) { /* -3 */
		return(3);
	}
	if(GetMaxLevel(ch) <= 40) { /* -2 */
		return(2);
	}
	return(2);
}

int berserkdambonus(struct char_data* ch, int dam) {
	if(GetMaxLevel(ch) <= 10) {     /* 1.33 dam when berserked */
		return (int)(dam * 1.33);
	}
	else if(GetMaxLevel(ch) <= 25) {     /* 1.5 */
		return (int)(dam * 1.5);
	}
	else if(GetMaxLevel(ch) <= 40) {     /* 1.7 */
		return (int)(dam * 1.7);
	}
	else {
		return (int)(dam * 1.7);
	}
}


int range_hit(struct char_data* ch, struct char_data* targ, int rng, struct
			  obj_data* missile, int tdir, int max_rng) {
	/* Returns 1 on a hit, 0 otherwise */
	/* Does the roll, damage, messages, and everything */

	int calc_thaco, i, dam = 0, diceroll, victim_ac, location;
	const char* dir_name[] = {
		"da nord",
		"da est",
		"da sud",
		"da ovest",
		"dall'alto",
		"dal basso"
	};
	int opdir[] = { 2, 3, 0, 1, 5, 4 }, rmod, cdir, rang, cdr;
	char buf[MAX_STRING_LENGTH];

	if(!IS_NPC(ch)) {
		calc_thaco=20;
		for(i=1; i<5; i++) {
			if(thaco[ i-1 ][ GetMaxLevel(ch) ] < calc_thaco) {
				calc_thaco=thaco[i-1][GetMaxLevel(ch)];
			}
		}
	}
	else {
		/* THAC0 for monsters is set in the HitRoll */
		calc_thaco = 20;
	}

	calc_thaco -= GET_HITROLL(ch);
	rmod = 20*rng/max_rng;
	calc_thaco += rmod;
	if(GET_POS(targ)==POSITION_SITTING) {
		calc_thaco += 7;
	}
	if(GET_POS(targ)==POSITION_RESTING) {
		calc_thaco += 10;
	}

	diceroll = number(1,20);

	victim_ac  = GET_AC(targ)/10;

	if(AWAKE(targ)) {
		victim_ac += dex_app[(int)GET_DEX(targ) ].defensive;
	}

	victim_ac = MAX(procarea_is_procarea_victim(targ) ? -20 : -10, victim_ac);  /* -10, -20 in dimensione */

	if((diceroll < 20) &&
			((diceroll==1) || ((calc_thaco-diceroll) > victim_ac))) {
		/* Missed! */
		if(rng > 0 && tdir >= 0) {
			sprintf(buf,"$p %s sfiora $n!", dir_name[ opdir[ tdir ] ]);
			act(buf, FALSE, targ, missile, 0, TO_ROOM);
			act("$p sfiora $N.", TRUE, ch, missile, targ, TO_CHAR);
		}
		else {
			act("$p sfiora $n!",FALSE,targ,missile,0,TO_ROOM);
		}
		if(AWAKE(targ)) {
			if(rng > 0 && tdir >= 0) {
				sprintf(buf,"$p %s ti passa a pochi millimetri!",
						dir_name[ opdir[ tdir ] ]);
				act(buf, TRUE, targ, missile, 0, TO_CHAR);
			}
			else {
				act("$n lancia $p mancandoti di poco!", TRUE, ch, missile, targ,
					TO_VICT);
			}
			if(IS_NPC(targ)) {
				if(rng == 0) {
					hit(targ, ch, TYPE_UNDEFINED);
				}
				else {
					cdir = can_see_linear(targ, ch, &rang, &cdr);
					if(IS_NPC(targ) && !targ->specials.charging) {
						if(cdir != -1) {
							if(GET_POS(targ) != POSITION_FIGHTING &&
									GET_POS(targ) > POSITION_STUNNED) {
								if(number(1, 2) == 1) {
									GET_POS(targ) = POSITION_STANDING;
									/* Ain't gonna take any more of this missile crap! */
									AddHated(targ, ch);
                                    if(targ->master != NULL && targ->in_room == targ->master->in_room)
                                    {
                                        act("$n appare piuttosto contrariat$b ma rimane a proteggere $N!", TRUE, targ, 0, targ->master, TO_ROOM);
                                        return 0;
                                    }
									act("$n appare piuttosto contrariat$b!", TRUE, targ, 0, 0,
										TO_ROOM);
									targ->specials.charging = ch;
									targ->specials.charge_dir = cdr;
								}
							}
						}
					}
				}
			}
		}
		return 0;
	}
	else {
		dam += dice(missile->obj_flags.value[1],missile->obj_flags.value[2]);
		dam = MAX(1, dam);  /* Not less than 0 damage */
		if(missile->obj_flags.type_flag != ITEM_MISSILE) {
			dam *= 3;
		}

		if(!IS_PC(targ)) {
			AddHated(targ,ch);
		}
		if(tdir >= 0) {
			sprintf(buf, "$p %s colpisce $n!", dir_name[ opdir[ tdir ] ]);
		}
		else {
			sprintf(buf, "$p colpisce $n!");
		}
		act(buf, TRUE, targ, missile, 0, TO_ROOM);
		if(ch->in_room != targ->in_room) {
			act("$p colpisce $N!", TRUE, ch, missile, targ, TO_CHAR);
		}
		if(tdir >= 0) {
			sprintf(buf, "$p %s ti ha colpito!",dir_name[ opdir[ tdir ] ]);
		}
		else {
			sprintf(buf, "$p ti ha colpito!");
		}
		act(buf,TRUE,targ,missile,0,TO_CHAR);
		location = Hit_Location(targ) ;
		if(damage(ch, targ, dam, TYPE_RANGE_WEAPON, location) == VictimDead) {
			targ = 0;
		}

		if(!targ || GET_HIT(targ) < 1) {
			return 1;
		}
		else {
			if(ch->in_room != targ->in_room) {
				WeaponSpell(ch, targ, missile, TYPE_RANGE_WEAPON);
				if(!char_is_valid(ch) || !char_is_valid(targ) ||
						GET_POS(targ) == POSITION_DEAD || GET_HIT(targ) < 1) {
					return 1;
				}
			}
		}

		if(GET_POS(targ) != POSITION_FIGHTING &&
				GET_POS(targ) > POSITION_STUNNED) {
			if(IS_NPC(targ) && !targ->specials.charging) {
				GET_POS(targ) = POSITION_STANDING;
				if(rng == 0) {
					hit(targ, ch, TYPE_UNDEFINED);
				}
				else {
					cdir = can_see_linear(targ, ch, &rang, &cdr);
					if(cdir != -1) {
                        if(targ->master != NULL && targ->in_room == targ->master->in_room)
                        {
                            act("$n appare piuttosto contrariat$b ma rimane a proteggere $N!", TRUE, targ, 0, targ->master, TO_ROOM);
                            return 0;
                        }
						act("$n appare piuttosto contrariat$b!",TRUE,targ,0,0,TO_ROOM);
						targ->specials.charging = ch;
						targ->specials.charge_dir = cdr;
					}
				}
			}
		}
		return 1;
	}
}

void increase_blood(int rm) {
	RM_BLOOD(rm) = MIN(RM_BLOOD(rm) +1, 10);
	/*mudlog(LOG_ERROR,"Blood %d nella stanza %d",RM_BLOOD(rm),rm);*/
}

} // namespace Alarmud
