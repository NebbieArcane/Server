/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/***************************  System  include ************************************/
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "structs.hpp"
#include "autoenums.hpp"
/***************************  Local    include ************************************/
#include "editor_term.hpp"
#include "comm.hpp"
#include "modify.hpp"      /* page_string */
#include "create.obj.hpp"   /* oedit_snapshot_clear */
#include "vt100c.hpp"
#include "vt_screen.hpp"     /* vt_csi_pos */

namespace Alarmud {

void EditorClear(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	if(ch->term == VT100) {
		send_to_char(VT_HOMECLR, ch);
	}
	else {
		send_to_char("\n\r", ch);
	}
}

void EditorGoto(struct char_data* ch, int row, int col) {
	if(ch == nullptr || ch->term != VT100) {
		return;
	}
	send_to_char(vt_csi_pos(row, col).c_str(), ch);
}

void EditorPadToColumn(struct char_data* ch, int already, int column) {
	if(ch == nullptr || ch->term == VT100 || column <= 0) {
		return;
	}
	/* Match the historic menu padding: at least one space if the field
	 * already reached or passed the target column. */
	unsigned pad = 1u;
	if(already < column) {
		pad = static_cast<unsigned>(column - already);
	}
	const std::string spaces(pad, ' ');
	send_to_char(spaces.c_str(), ch);
}

void EditorAppendTwoColumns(std::string& out, const char* left, const char* right, int left_width) {
	const char* l = (left != nullptr) ? left : "";
	out.append(l);
	if(right == nullptr || *right == '\0') {
		out.append("\n\r");
		return;
	}
	const int len = static_cast<int>(std::strlen(l));
	int pad = left_width - len;
	if(pad < 1) {
		pad = 1;
	}
	out.append(static_cast<std::size_t>(pad), ' ');
	out.append(right);
	out.append("\n\r");
}


unsigned long EditorImmunityLevelMask() {
	return static_cast<unsigned long>(IMM_PLUS1 | IMM_PLUS2 | IMM_PLUS3 | IMM_PLUS4);
}

int EditorCountNames(const char* const* names) {
	int n = 0;
	if(names == nullptr) {
		return 0;
	}
	while(names[n] != nullptr && names[n][0] != '\n') {
		++n;
	}
	return n;
}

std::string_view EditorTrimArg(const char* arg) {
	if(arg == nullptr) {
		return std::string_view();
	}
	std::string_view in(arg);
	const auto is_blank = [](char c) {
		return c == ' ' || c == '\t' || c == '\n' || c == '\r';
	};
	while(!in.empty() && is_blank(in.front())) {
		in.remove_prefix(1);
	}
	while(!in.empty() && is_blank(in.back())) {
		in.remove_suffix(1);
	}
	return in;
}

namespace {

/** from_chars su tutta la vista ripulita, poi l'intervallo [min, max]. */
template<typename T>
EditorBitMenuParse EditorParseNumber(const char* arg, T min, T max, T* value) {
	const std::string_view in = EditorTrimArg(arg);
	if(in.empty()) {
		return EditorBitMenuParse::Empty;
	}
	T parsed {};
	const char* const last = in.data() + in.size();
	const auto [ptr, ec] = std::from_chars(in.data(), last, parsed);
	if(ec != std::errc() || ptr != last || parsed < min || parsed > max) {
		return EditorBitMenuParse::Invalid;
	}
	if(value != nullptr) {
		*value = parsed;
	}
	return EditorBitMenuParse::Valid;
}

} // namespace

EditorBitMenuParse EditorParseBitMenuArg(const char* arg, int count, int* index) {
	int value = 0;
	const EditorBitMenuParse parsed = EditorParseNumber<int>(arg, 1, count, &value);
	if(parsed == EditorBitMenuParse::Valid && index != nullptr) {
		*index = value - 1;
	}
	return parsed;
}

EditorBitMenuParse EditorParseIntArg(const char* arg, int* value) {
	return EditorParseNumber<int>(arg, std::numeric_limits<int>::min(),
								  std::numeric_limits<int>::max(), value);
}

EditorBitMenuParse EditorParseIntRange(const char* arg, int min, int max, int* value) {
	return EditorParseNumber<int>(arg, min, max, value);
}

EditorBitMenuParse EditorParseLongRange(const char* arg, long min, long max, long* value) {
	return EditorParseNumber<long>(arg, min, max, value);
}

void EditorValueInvalid(struct char_data* ch, const char* prompt) {
	if(ch == nullptr) {
		return;
	}
	send_to_char("Valore non valido.\n\r", ch);
	if(prompt != nullptr) {
		EditorPrompt(ch, prompt);
	}
}

void EditorValueRangeInvalid(struct char_data* ch, long min, long max,
							 const char* prompt) {
	if(ch == nullptr) {
		return;
	}
	const std::string msg =
		"Valore non valido: inserisci un numero da " + std::to_string(min) +
		" a " + std::to_string(max) + ".\n\r";
	send_to_char(msg.c_str(), ch);
	if(prompt != nullptr) {
		EditorPrompt(ch, prompt);
	}
}

void EditorSend(struct char_data* ch, const std::string& text) {
	if(ch != nullptr) {
		send_to_char(text.c_str(), ch);
	}
}

std::string EditorPadRight(std::string_view text, std::size_t width) {
	std::string out(text);
	if(out.size() < width) {
		out.append(width - out.size(), ' ');
	}
	return out;
}

std::string EditorPadLeft(std::string_view text, std::size_t width) {
	std::string out;
	if(text.size() < width) {
		out.assign(width - text.size(), ' ');
	}
	out += text;
	return out;
}

std::string EditorSignedInt(long value) {
	return (value >= 0 ? "+" : "") + std::to_string(value);
}

std::string EditorFixed(double value, int decimals) {
	std::ostringstream out;
	out.setf(std::ios::fixed, std::ios::floatfield);
	out.precision(decimals);
	out << value;
	return out.str();
}

namespace {

std::string PadLeftInt(int n, int width) {
	std::string s = std::to_string(n);
	if(static_cast<int>(s.size()) < width) {
		s.append(static_cast<std::size_t>(width) - s.size(), ' ');
	}
	return s;
}

std::string FormatNumberedLabel(int number, const char* label) {
	return PadLeftInt(number, 2) + " " + (label != nullptr ? label : "");
}

std::string FormatBitMenuEntry(int number, bool set, const char* name) {
	return PadLeftInt(number, 2) + " [" + (set ? "X" : " ") + "] " +
		   (name != nullptr ? name : "");
}

} // namespace

void EditorBitMenuInvalid(struct char_data* ch, int count) {
	if(ch == nullptr) {
		return;
	}
	const std::string msg =
		"Valore non valido: scegli un numero da 1 a " + std::to_string(count) +
		", invio vuoto per uscire.\n\r";
	send_to_char(msg.c_str(), ch);
}

unsigned long EditorBitFromArg(const char* arg, int count) {
	int index = 0;
	if(EditorParseBitMenuArg(arg, count, &index) != EditorBitMenuParse::Valid ||
			index >= 32) {
		return 0UL;
	}
	return 1UL << index;
}

unsigned long EditorToggleBit(unsigned long bits, unsigned long bit,
							  unsigned long exclusive_mask) {
	if((bits & bit) != 0UL) {
		return bits & ~bit;
	}
	if((bit & exclusive_mask) != 0UL) {
		bits &= ~exclusive_mask;
	}
	return bits | bit;
}

void EditorShowBitMenuWords(struct char_data* ch, const char* title,
							const EditorBitWord* words, int nwords,
							const char* footer, bool paged) {
	if(ch == nullptr || words == nullptr || nwords <= 0) {
		return;
	}
	struct Entry {
		bool set;
		const char* name;
	};
	constexpr int kMaxBits = static_cast<int>(sizeof(unsigned long) * 8);
	std::vector<Entry> entries;
	for(int w = 0; w < nwords; ++w) {
		const EditorBitWord& word = words[w];
		if(word.names == nullptr) {
			continue;
		}
		const int avail = EditorCountNames(word.names);
		int n = (word.count < 0) ? avail : std::min(word.count, avail);
		n = std::min(n, kMaxBits);
		for(int i = 0; i < n; ++i) {
			entries.push_back({(word.bits & (1UL << i)) != 0UL, word.names[i]});
		}
	}
	const int count = static_cast<int>(entries.size());
	const char* t = (title != nullptr) ? title : "";

	if(ch->term == VT100) {
		EditorClear(ch);
		send_to_char(t, ch);
		int row = 0;
		for(int i = 0; i < count; i++) {
			EditorGoto(ch, row + 4, ((i & 1) ? 45 : 5));
			if(i & 1) {
				row++;
			}
			const std::string line = FormatBitMenuEntry(i + 1, entries[i].set,
														entries[i].name);
			send_to_char(line.c_str(), ch);
		}
		EditorGoto(ch, std::max(20, 4 + (count + 1) / 2 + 1), 1);
		if(footer != nullptr && *footer != '\0') {
			send_to_char(footer, ch);
		}
		return;
	}

	std::string head("\n\r");
	head.append(t);
	head.append("\n\r\n\r");
	std::string list;
	for(int i = 0; i < count; i += 2) {
		const std::string left = "     " + FormatBitMenuEntry(i + 1, entries[i].set,
															  entries[i].name);
		std::string right;
		if(i + 1 < count) {
			right = FormatBitMenuEntry(i + 2, entries[i + 1].set, entries[i + 1].name);
		}
		EditorAppendTwoColumns(list, left.c_str(), right.empty() ? nullptr : right.c_str(), 45);
	}
	list.append("\n\r");

	if(paged && ch->desc != nullptr) {
		send_to_char(head.c_str(), ch);
		page_string(ch->desc, list.c_str(), true);
		if(footer != nullptr && *footer != '\0') {
			send_to_char(footer, ch);
		}
		return;
	}

	std::string sb = head + list;
	if(footer != nullptr && *footer != '\0') {
		sb.append(footer);
	}
	send_to_char(sb.c_str(), ch);
}

void EditorShowBitMenu(struct char_data* ch, const char* title, unsigned long bits,
					   const char* const* names, const char* footer) {
	if(ch == nullptr || names == nullptr) {
		return;
	}
	const EditorBitWord word{bits, names, -1};
	EditorShowBitMenuWords(ch, title, &word, 1, footer, false);
}


void EditorShowChoiceMenuItems(struct char_data* ch, const char* title,
							   const EditorChoiceItem* items, int count,
							   const EditorChoiceLayout& layout) {
	if(ch == nullptr || items == nullptr || count < 0) {
		return;
	}
	static const int kCols2[2] = {5, 45};
	static const int kCols3[3] = {5, 30, 55};
	const int ncols = (layout.columns == 3) ? 3 : 2;
	const int* const cols = (ncols == 3) ? kCols3 : kCols2;

	if(ch->term == VT100) {
		EditorClear(ch);
		if(title != nullptr) {
			send_to_char(title, ch);
		}
		for(int i = 0; i < count; i++) {
			EditorGoto(ch, layout.first_row + i / ncols, cols[i % ncols]);
			const std::string line = FormatNumberedLabel(items[i].number, items[i].label);
			send_to_char(line.c_str(), ch);
		}
		if(layout.end_row > 0) {
			EditorGoto(ch, layout.end_row, 1);
		}
		return;
	}

	std::string head("\n\r");
	if(title != nullptr) {
		head.append(title);
		head.append("\n\r\n\r");
	}
	send_to_char(head.c_str(), ch);

	/* Righe come prima: la prima voce rientra di 5 spazi, le altre si
	 * allineano alla colonna; "\n\r" solo dopo l'ultima colonna e una volta
	 * in fondo. */
	std::string list;
	int x = 0;
	for(int i = 0; i < count; i++) {
		const int col = i % ncols;
		if(col == 0) {
			const std::string line = "     " + FormatNumberedLabel(items[i].number,
																   items[i].label);
			list.append(line);
			x = static_cast<int>(line.size());
		}
		else {
			const std::string line = FormatNumberedLabel(items[i].number, items[i].label);
			const int pad = std::max(1, cols[col] - x);
			list.append(static_cast<std::size_t>(pad), ' ');
			list.append(line);
			x += pad + static_cast<int>(line.size());
		}
		if(col == ncols - 1) {
			list.append("\n\r");
		}
	}
	list.append("\n\r");
	if(ch->desc != nullptr) {
		page_string(ch->desc, list.c_str(), true);
	}
	else {
		send_to_char(list.c_str(), ch);
	}
}

void EditorShowChoiceMenu(struct char_data* ch, const char* title,
						  const char* const* names, int count,
						  const EditorChoiceLayout& layout) {
	if(ch == nullptr || names == nullptr || count < 0) {
		return;
	}
	std::vector<EditorChoiceItem> items;
	items.reserve(static_cast<std::size_t>(count));
	for(int i = 0; i < count; i++) {
		items.push_back(EditorChoiceItem{i + 1, names[i]});
	}
	EditorShowChoiceMenuItems(ch, title, items.data(), count, layout);
}


void EditorPrompt(struct char_data* ch, const char* msg) {
	if(ch == nullptr || msg == nullptr) {
		return;
	}
	if(ch->term == VT100) {
		send_to_char(msg, ch);
		return;
	}
	/* Gli a capo iniziali diventano uno solo: niente righe vuote in piu',
	 * ma la domanda resta su una riga sua anche dopo un "Current ...: X"
	 * mandato senza a capo. */
	bool had_newline = false;
	while(*msg == '\n' || *msg == '\r') {
		had_newline = true;
		++msg;
	}
	if(had_newline) {
		send_to_char("\n\r", ch);
	}
	send_to_char(msg, ch);
	const std::size_t n = std::strlen(msg);
	if(n == 0 || (msg[n - 1] != '\n' && msg[n - 1] != '\r')) {
		send_to_char("\n\r", ch);
	}
}

void EditorBeginText(struct char_data* ch, char** field) {
	if(ch == nullptr || ch->desc == nullptr || field == nullptr) {
		return;
	}
	struct descriptor_data* d = ch->desc;
	if(d->str_backup != nullptr) {
		free(d->str_backup);
	}
	d->str_backup = *field;
	*field = nullptr;
	d->str = field;
	d->max_str = MAX_STRING_LENGTH;
}

bool EditorFinishText(struct descriptor_data* d) {
	if(d == nullptr || d->str_backup == nullptr) {
		return false;
	}
	char* saved = d->str_backup;
	d->str_backup = nullptr;
	if(d->str != nullptr && (*d->str == nullptr || **d->str == '\0')) {
		if(*d->str != nullptr) {
			free(*d->str);
		}
		*d->str = saved;
		return true;
	}
	free(saved);
	return false;
}

void EditorAbortText(struct descriptor_data* d) {
	if(d == nullptr || d->str_backup == nullptr) {
		return;
	}
	if(d->str != nullptr) {
		if(*d->str != nullptr) {
			free(*d->str);
		}
		*d->str = d->str_backup;
		d->str = nullptr;
	}
	else {
		free(d->str_backup);
	}
	d->str_backup = nullptr;
}

bool IsEditorState(int connected) {
	return connected == CON_OBJ_EDITING ||
	       connected == CON_MOB_EDITING ||
	       connected == CON_EDITING;
}

namespace {

/* true se d->str punta a uno dei campi testo di victim. */
[[nodiscard]] bool editor_str_in_char(const descriptor_data* d, char_data* victim) {
	char_player_data& p = victim->player;
	for(char** const field : {&p.name, &p.short_descr, &p.long_descr, &p.description,
							   &p.title, &p.sounds, &p.distant_snds}) {
		if(d->str == field) {
			return true;
		}
	}
	return false;
}

/* true se d->str punta a un campo testo di obj o a una sua extra description. */
[[nodiscard]] bool editor_str_in_obj(const descriptor_data* d, obj_data* obj) {
	for(char** const field : {&obj->name, &obj->description, &obj->short_description,
							   &obj->action_description}) {
		if(d->str == field) {
			return true;
		}
	}
	for(extra_descr_data* ed = obj->ex_description;
			ed != nullptr && ed->nMagicNumber == EXDESC_VALID_MAGIC; ed = ed->next) {
		if(d->str == &ed->description) {
			return true;
		}
	}
	return false;
}

/* true se d->str punta a un campo testo di rp: nome, descrizione, uscite
 * (descrizione e keyword) o extra description. */
[[nodiscard]] bool editor_str_in_room(const descriptor_data* d, room_data* rp) {
	if(d->str == &rp->name || d->str == &rp->description) {
		return true;
	}
	for(room_direction_data* const door : rp->dir_option) {
		if(door != nullptr && (d->str == &door->general_description || d->str == &door->keyword)) {
			return true;
		}
	}
	for(extra_descr_data* ed = rp->ex_description; ed != nullptr; ed = ed->next) {
		if(d->str == &ed->description || d->str == &ed->keyword) {
			return true;
		}
	}
	return false;
}

/* Stacca d->str dal bersaglio che sta per essere liberato. Con il testo
 * originale da parte (oedit/medit/redit) lo rimette nel campo, che poi
 * libera free_char/free_obj; senza, il testo scritto resta nel campo e
 * viene liberato con lui. In entrambi i casi d->str non punta piu' li'. */
void editor_drop_text(descriptor_data* d) {
	if(d->str_backup != nullptr) {
		EditorAbortText(d);
	}
	d->str = nullptr;
}

/* Riporta in gioco chi era in medit/oedit/forgia su un bersaglio sparito. */
void editor_leave_state(descriptor_data* d, const char* msg) {
	char_data* const editor = d->character;
	send_to_char(msg, editor);
	if(d->connected == CON_OBJ_FORGING) {
		descriptor_set_connected(d, CON_PLYNG);
		return;
	}
	oedit_snapshot_clear(editor);
	act("$n smette di $c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$c0011e$c0007 la materia.",
		false, editor, nullptr, nullptr, TO_ROOM);
	descriptor_set_connected(d, CON_PLYNG);
	editor->specials.position = POSITION_STANDING;
}

} // namespace

void EditorReleaseChar(struct char_data* victim) {
	if(victim == nullptr) {
		return;
	}
	for(descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		char_data* const editor = d->character;
		if(d->str != nullptr && editor_str_in_char(d, victim)) {
			editor_drop_text(d);
			if(editor != nullptr && editor != victim && editor->specials.mobedit != victim) {
				send_to_char("\n\rCio' su cui stavi scrivendo non esiste piu'.\n\r", editor);
			}
		}
		if(editor == nullptr || editor == victim || editor->specials.mobedit != victim) {
			continue;
		}
		editor->specials.mobedit = nullptr;
		if(d->connected == CON_MOB_EDITING) {
			editor_leave_state(d, "\n\rIl mob che stavi modificando non esiste piu'.\n\r");
		}
	}
}

void EditorReleaseObj(struct obj_data* obj) {
	if(obj == nullptr) {
		return;
	}
	for(descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		char_data* const editor = d->character;
		if(d->str != nullptr && editor_str_in_obj(d, obj)) {
			editor_drop_text(d);
			if(editor != nullptr && editor->specials.objedit != obj) {
				send_to_char("\n\rCio' su cui stavi scrivendo non esiste piu'.\n\r", editor);
			}
		}
		if(editor == nullptr || editor->specials.objedit != obj) {
			continue;
		}
		editor->specials.objedit = nullptr;
		if(d->connected == CON_OBJ_EDITING || d->connected == CON_OBJ_FORGING) {
			editor_leave_state(d, "\n\rL'oggetto che stavi modificando non esiste piu'.\n\r");
		}
	}
}

void EditorReleaseRoom(struct room_data* rp) {
	if(rp == nullptr) {
		return;
	}
	for(descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		char_data* const editor = d->character;
		/* redit lavora sempre su real_roomp(editor->in_room): va chiuso finche'
		 * il builder e' ancora nella stanza, prima che venga spostato altrove. */
		const bool in_redit = editor != nullptr && d->connected == CON_EDITING &&
							  editor->in_room == rp->number;
		if(d->str != nullptr && editor_str_in_room(d, rp)) {
			editor_drop_text(d);
			if(editor != nullptr && !in_redit) {
				send_to_char("\n\rCio' su cui stavi scrivendo non esiste piu'.\n\r", editor);
			}
		}
		if(in_redit) {
			editor_leave_state(d, "\n\rLa stanza che stavi modificando e' stata ricaricata o distrutta.\n\r");
		}
	}
}

} // namespace Alarmud
