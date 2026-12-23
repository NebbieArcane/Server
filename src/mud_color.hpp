/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef MUD_COLOR_HPP
#define MUD_COLOR_HPP
/***************************  System  include ************************************/
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
/***************************  Local    include ************************************/
namespace Alarmud {

/** Helper unici per i codici colore "$cNNNN" / "$$cNNNN" (c/C + 4 cifre).
 *  Un "$c" non seguito da 4 cifre (es. "$corazza") non e' un codice.
 *  Non gestiscono le sequenze ESC gia' espanse (vedi vt_screen, color_code_at). */

/** Lunghezza del codice colore che inizia in s[i]: "$cNNNN" (6) o "$$cNNNN" (7).
 *  0 se in s[i] non c'e' un codice. */
[[nodiscard]] inline std::size_t mud_color_code_len(std::string_view s, std::size_t i) noexcept {
	if(i >= s.size() || s[i] != '$') {
		return 0;
	}
	std::size_t j = i + 1;
	if(j < s.size() && s[j] == '$') {
		++j;
	}
	if(j >= s.size() || (s[j] != 'c' && s[j] != 'C')) {
		return 0;
	}
	if(j + 4 >= s.size()) {
		return 0; /* codice troncato a fine stringa */
	}
	for(std::size_t k = 1; k <= 4; ++k) {
		if(!std::isdigit(static_cast<unsigned char>(s[j + k]))) {
			return 0;
		}
	}
	return j + 5 - i;
}

/** Primo indice, a partire da i, dopo gli eventuali codici colore iniziali. */
[[nodiscard]] inline std::size_t mud_color_skip_leading(std::string_view s, std::size_t i = 0) noexcept {
	for(std::size_t n; i < s.size() && (n = mud_color_code_len(s, i)) != 0;) {
		i += n;
	}
	return i;
}

/** Copia di s senza i codici colore. */
[[nodiscard]] inline std::string strip_mud_colors(std::string_view s) {
	std::string out;
	out.reserve(s.size());
	for(std::size_t i = 0; i < s.size();) {
		if(const std::size_t n = mud_color_code_len(s, i)) {
			i += n;
			continue;
		}
		out.push_back(s[i++]);
	}
	return out;
}

/** Numero di caratteri visibili (ogni byte conta 1), esclusi i codici colore. */
[[nodiscard]] inline std::size_t mud_visible_length(std::string_view s) noexcept {
	std::size_t v = 0;
	for(std::size_t i = 0; i < s.size();) {
		if(const std::size_t n = mud_color_code_len(s, i)) {
			i += n;
			continue;
		}
		++i;
		++v;
	}
	return v;
}

struct MudColorEdges {
	std::string_view prefix;
	std::string_view core;
	std::string_view suffix;
};

/** Separa i codici colore iniziali e finali dal testo.
 *  "$c0008un pipistrello$c0007" -> { "$c0008", "un pipistrello", "$c0007" }.
 *  Se s e' fatta di soli codici colore, finiscono tutti in prefix. */
[[nodiscard]] inline MudColorEdges split_mud_color_edges(std::string_view s) noexcept {
	const std::size_t b = mud_color_skip_leading(s);
	std::size_t e = s.size();
	for(;;) {
		bool cut = false;
		for(const std::size_t len : {std::size_t{7}, std::size_t{6}}) {
			if(e - b >= len && mud_color_code_len(s, e - len) == len) {
				e -= len;
				cut = true;
				break;
			}
		}
		if(!cut) {
			break;
		}
	}
	return { s.substr(0, b), s.substr(b, e - b), s.substr(e) };
}

/** Maiuscola al primo carattere visibile: salta codici colore e spazi,
 *  si ferma se incontra prima un altro carattere (punteggiatura, cifre...). */
inline void capitalize_mud_text(char* s) noexcept {
	if(s == nullptr) {
		return;
	}
	const std::string_view sv(s);
	for(std::size_t i = 0; i < sv.size();) {
		if(const std::size_t n = mud_color_code_len(sv, i)) {
			i += n;
			continue;
		}
		const unsigned char c = static_cast<unsigned char>(sv[i]);
		if(std::isalpha(c)) {
			s[i] = static_cast<char>(std::toupper(c));
			return;
		}
		if(!std::isspace(c)) {
			return;
		}
		++i;
	}
}

inline void capitalize_mud_text(std::string& s) noexcept {
	capitalize_mud_text(s.data());
}

} // namespace Alarmud
#endif
