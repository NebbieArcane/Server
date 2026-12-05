/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __EDITOR_TERM_HPP
#define __EDITOR_TERM_HPP
/***************************  System  include ************************************/
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
/***************************  Local    include ************************************/
#include "specialproc_other.hpp"
namespace Alarmud {

struct char_data;
struct descriptor_data;
struct obj_data;
struct room_data;

/** Clear screen only in VT100 mode; otherwise emit a newline separator. */
void EditorClear(struct char_data* ch);
/** Cursor positioning only in VT100 mode; no output otherwise. */
void EditorGoto(struct char_data* ch, int row, int col);
/** Pad with spaces up to column in linear (non-VT100) mode; no-op in VT100. */
void EditorPadToColumn(struct char_data* ch, int already, int column);
/** Append a padded two-column line (left width, then right) ending with \\n\\r.
 *  If right is null or empty, appends only the left column. */
void EditorAppendTwoColumns(std::string& out, const char* left, const char* right, int left_width = 45);
/** Maschera dei livelli di immunita' +1..+4 (IMM_PLUS1|..|IMM_PLUS4): si
 *  escludono a vicenda (chi e' immune a +3 lo e' gia' a +2 e +1). */
unsigned long EditorImmunityLevelMask();
/** Numero di voci di una tabella nomi terminata da "\n". */
int EditorCountNames(const char* const* names);
/** Esito di EditorParseBitMenuArg. */
enum class EditorBitMenuParse {
	Empty,
	Invalid,
	Valid
};
/** Interpreta arg come scelta 1..count di un menu a bit (from_chars, tutta
 *  la stringa; spazi e a capo iniziali/finali ignorati). Empty: invio vuoto.
 *  Valid: *index e' 0-based. Invalid: non numerico o fuori da 1..count. */
[[nodiscard]] EditorBitMenuParse EditorParseBitMenuArg(const char* arg, int count,
													   int* index);
/** Come EditorParseBitMenuArg, ma accetta qualsiasi intero con segno (niente
 *  intervallo 1..count). Valid: *value e' il numero letto. */
[[nodiscard]] EditorBitMenuParse EditorParseIntArg(const char* arg, int* value);
/** arg senza spazi, tab e a capo iniziali/finali (nullptr: vista vuota). */
[[nodiscard]] std::string_view EditorTrimArg(const char* arg);
/** Prima parola di arg, senza spazi iniziali, in minuscolo come one_argument
 *  (solo A-Z). Non salta le parole filler. Stringa vuota se manca l'argomento. */
[[nodiscard]] std::string EditorFirstArgLower(const char* arg);
/** Intero in [min, max] (from_chars su tutta la stringa ripulita).
 *  Empty: invio vuoto. Invalid: non numerico, overflow o fuori intervallo:
 *  in quel caso *value non viene toccato (mai uno 0 silenzioso). */
[[nodiscard]] EditorBitMenuParse EditorParseIntRange(const char* arg, int min, int max,
													 int* value);
/** Come EditorParseIntRange, su long. */
[[nodiscard]] EditorBitMenuParse EditorParseLongRange(const char* arg, long min, long max,
													  long* value);
/** "Valore non valido." e di nuovo prompt (se non nullptr), per i campi
 *  numerici senza menu da ridisegnare. */
void EditorValueInvalid(struct char_data* ch, const char* prompt);
/** "Valore non valido: inserisci un numero da MIN a MAX." e di nuovo prompt
 *  (se non nullptr). Il campo non va toccato: lo gestisce il chiamante. */
void EditorValueRangeInvalid(struct char_data* ch, long min, long max,
							 const char* prompt);
/** send_to_char per std::string. */
void EditorSend(struct char_data* ch, const std::string& text);
/** Esito di EditorParseSpecialArg. */
enum class EditorSpecialParse {
	Empty,   /* invio vuoto: il chiamante torna al menu principale */
	None,    /* 'none' / 'nessuna' / 'nessuno': togliere la special */
	Assign,  /* procedura trovata: *out e' pronto */
	Handled  /* avviso o elenco gia' mostrato e prompt riproposto */
};
/** Voce di una tabella di special (otherproc o roomproc) vista dall'editor. */
struct EditorSpecialRef {
	const char* nome;
	const void* data; /* puntatore alla voce originale, stabile */
	bool allowed;     /* false: visibile solo per l'avviso "altro tipo" */
};
/** Procedura scelta e parametri (senza buffer di lunghezza fissa). */
struct EditorSpecialChoice {
	const void* data = nullptr;
	const char* nome = nullptr;
	std::string parms;
};
/** Tabelle per EditorParseSpecialArg: otherproc filtrata per tipo (allowed =
 *  Mob+Both o Obj+Both; le altre voci restano con allowed=false), o roomproc
 *  (tutte allowed, nessun filtro). */
[[nodiscard]] std::vector<EditorSpecialRef> EditorSpecialRefsOther(SpecialProcKind wanted);
[[nodiscard]] std::vector<EditorSpecialRef> EditorSpecialRefsRoom();
/** Input del prompt "Special (nome, parametri)" di medit/oedit/redit.
 *  table e' la vista della tabella (otherproc o roomproc). Il nome si cerca
 *  senza distinguere maiuscole e minuscole: nome esatto, altrimenti prefisso
 *  unico tra le voci allowed. Nome esatto con allowed=false: avviso
 *  wrong_kind_msg (se non nullptr) e nessuna assegnazione; se wrong_kind_msg
 *  e' nullptr viene trattato come sconosciuto. Prefisso ambiguo o sconosciuto,
 *  parametri troppo lunghi (max 255): avviso e prompt di nuovo (Handled).
 *  '?' spiega l'uso, '?prefisso' elenca in colonne le procedure allowed. */
[[nodiscard]] EditorSpecialParse EditorParseSpecialArg(struct char_data* ch, const char* arg,
													   const char* prompt,
													   EditorSpecialChoice* out,
													   const EditorSpecialRef* table, int count,
													   const char* wrong_kind_msg);
/** Schermata della special corrente: "Current <what> Special: nome parametri",
 *  breve suggerimento su '?', poi il prompt. */
void EditorShowSpecial(struct char_data* ch, const char* what, const char* specname,
					   const char* specparms, const char* prompt);
/** Campo char* di una struct pronto da concatenare: nullptr diventa "". */
[[nodiscard]] inline const char* EditorStr(const char* text) {
	return text != nullptr ? text : "";
}
/** text allineato a sinistra su width colonne (come "%-Ns"); mai troncato. */
[[nodiscard]] std::string EditorPadRight(std::string_view text, std::size_t width);
/** text allineato a destra su width colonne (come "%Nd"/"%Ns"); mai troncato. */
[[nodiscard]] std::string EditorPadLeft(std::string_view text, std::size_t width);
/** Intero con il segno sempre esplicito (come "%+ld"). */
[[nodiscard]] std::string EditorSignedInt(long value);
/** Decimale con decimals cifre dopo la virgola (come "%.Nf"). */
[[nodiscard]] std::string EditorFixed(double value, int decimals);
/** "Valore non valido: scegli un numero da 1 a N, invio vuoto per uscire." */
void EditorBitMenuInvalid(struct char_data* ch, int count);
/** Da "3" al bit 1UL<<2, se 1 <= n <= count; altrimenti 0. */
unsigned long EditorBitFromArg(const char* arg, int count);
/** Accende/spegne bit. Se bit e' nella exclusive_mask e lo si accende, gli
 *  altri bit della maschera vengono spenti. Il valore salvato resta la bitmask. */
unsigned long EditorToggleBit(unsigned long bits, unsigned long bit,
							  unsigned long exclusive_mask = 0UL);
/** Menu a due colonne "N [X] nome" (VT100 e lineare, come gli altri menu).
 *  title senza newline; footer facoltativo (con \n\r finali). */
void EditorShowBitMenu(struct char_data* ch, const char* title, unsigned long bits,
					   const char* const* names, const char* footer = nullptr);
/** Una word di un menu a bit: valore attuale, tabella nomi (terminata da
 *  "\n") e quante voci mostrarne (count < 0 = tutta la tabella). */
struct EditorBitWord {
	unsigned long bits;
	const char* const* names;
	int count;
};
/** Come EditorShowBitMenu, su una o piu' word (es. extra_flags + extra_flags2):
 *  la numerazione prosegue da una word all'altra. Con paged, in modo lineare
 *  la lista passa da page_string (titolo e footer restano send_to_char). */
void EditorShowBitMenuWords(struct char_data* ch, const char* title,
							const EditorBitWord* words, int nwords,
							const char* footer, bool paged);
/** Una voce di un menu di scelta singola: numero mostrato e testo. */
struct EditorChoiceItem {
	int number;
	const char* label;
};
/** Disposizione di un menu di scelta singola. columns: 2 (colonne a 5 e 45)
 *  o 3 (a 5, 30 e 55). first_row: riga VT100 della prima riga di voci.
 *  end_row: riga VT100 dove lasciare il cursore dopo le voci (0 = nessuna). */
struct EditorChoiceLayout {
	int columns;
	int first_row;
	int end_row;
};
/** Menu di scelta singola "N nome" (non toggle), VT100 e lineare come gli
 *  altri menu degli editor. title (senza newline, puo' essere nullptr) e'
 *  la riga "Cosa: valore attuale"; l'indicazione della voce corrente sta li'.
 *  In lineare la lista passa da page_string. Il parsing dell'input resta a
 *  EditorParseBitMenuArg / EditorBitMenuInvalid. */
void EditorShowChoiceMenuItems(struct char_data* ch, const char* title,
							   const EditorChoiceItem* items, int count,
							   const EditorChoiceLayout& layout);
/** Come EditorShowChoiceMenuItems, con voci numerate 1..count dalla tabella
 *  nomi names (i primi count nomi). */
void EditorShowChoiceMenu(struct char_data* ch, const char* title,
						  const char* const* names, int count,
						  const EditorChoiceLayout& layout);
/** Send an editor prompt. VT100: message only (byte-identical). Linear mode:
 *  strip leading newlines/CRs (they only space text after a VT100 home-clear),
 *  then append a newline if the message does not already end with one, so
 *  Mudlet and other modern clients flush the prompt immediately. */
void EditorPrompt(struct char_data* ch, const char* msg);
/** Start the multi-line text editor on *field for an oedit/medit/redit text.
 *  The current text is kept aside: ending with a lone @ before typing anything
 *  restores it instead of leaving the field empty. */
void EditorBeginText(struct char_data* ch, char** field);
/** Called when the multi-line editor terminates: restores the saved text if
 *  nothing was typed, otherwise drops it. Returns true if it restored. */
bool EditorFinishText(struct descriptor_data* d);
/** Descriptor closing while editing: put the saved text back. */
void EditorAbortText(struct descriptor_data* d);
/** True when the descriptor is inside oedit, medit or redit. */
bool IsEditorState(int connected);
/** Il mob/PG victim sta per essere liberato: ogni editor di testo (d->str)
 *  che punta nei suoi campi viene chiuso, e chi lo ha in medit torna in gioco. */
void EditorReleaseChar(struct char_data* victim);
/** Come EditorReleaseChar, per un oggetto (oedit, forgia, string obj, write). */
void EditorReleaseObj(struct obj_data* obj);
/** Come EditorReleaseChar, per una stanza che sta per perdere i suoi testi
 *  (rload, purge di stanze, procarea): chiude string/edit sui suoi campi e
 *  riporta in gioco chi e' in redit li'. */
void EditorReleaseRoom(struct room_data* rp);

} // namespace Alarmud
#endif // __EDITOR_TERM_HPP
