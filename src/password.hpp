/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* password.hpp - hash e verifica delle password (toon e account), crypt_r.
 * La password vera sta solo nel DB (toon.password / user.password), intera.
 * Il pwd[11] di char_file_u e' solo formato legacy del .dat (sola lettura).
 * */
#ifndef SRC_PASSWORD_HPP_
#define SRC_PASSWORD_HPP_

#include <optional>
#include <string>
#include <string_view>

namespace Alarmud {

class user;

/** Formato di un hash salvato. */
enum class PasswordFormat {
	Empty,              /* nessuna password (PG entrato solo da account) */
	LegacyDes,          /* DES crypt(3) intero, 13 caratteri */
	LegacyDesTruncated, /* DES troncato (storicamente 10, a volte meno) */
	Modern              /* $id$... ($1$, $5$, $6$, $2y$...) */
};

[[nodiscard]] PasswordFormat password_classify(std::string_view stored) noexcept;

/** true se plain corrisponde all'hash salvato. Vuoto (plain o stored) = false.
 * DES non '$' lungo 3..12: confronta il prefisso del risultato di crypt_r. */
[[nodiscard]] bool password_verify(std::string_view plain, std::string_view stored);

/** Hash di una nuova password. Commit 1: DES con salt casuale di 2 caratteri.
 * nullopt se crypt_r fallisce. */
[[nodiscard]] std::optional<std::string> password_hash(std::string_view plain);

/** true se l'hash non e' gia' SHA-512 ($6$). */
[[nodiscard]] bool password_needs_rehash(std::string_view stored) noexcept;

/** UPDATE mirato di toon.password (per id). false se fallisce o nessuna riga. */
bool toon_set_password(unsigned long long toon_id, const std::string& hash);
/** UPDATE mirato di toon.password (per nome). */
bool toon_set_password(const std::string& toon_name, const std::string& hash);
/** UPDATE mirato di user.password. */
bool account_set_password(unsigned long long user_id, const std::string& hash);
/** Ricarica user.password dal DB in acc (prima di un Sql::update dell'intera riga,
 * per non riscrivere una password vecchia). No-op se acc.id == 0. */
void account_reload_password(user& acc);

} // namespace Alarmud

#endif /* SRC_PASSWORD_HPP_ */
