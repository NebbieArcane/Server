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

#include <cstddef>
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

/** Politica password, solo quando se ne IMPOSTA una (login non controlla la lunghezza). */
constexpr std::size_t kPasswordMinLen = 8;
constexpr std::size_t kPasswordMaxLen = 20;
/** Unico messaggio per lunghezza non valida (con \n\r finale). */
constexpr const char* kPasswordLengthMessage =
	"Password non valida: deve essere lunga da 8 a 20 caratteri.\n\r";
[[nodiscard]] bool password_length_ok(std::string_view plain) noexcept;

[[nodiscard]] PasswordFormat password_classify(std::string_view stored) noexcept;

/** true se plain corrisponde all'hash salvato. Vuoto (plain o stored) = false.
 * DES non '$' lungo 3..12: confronta il prefisso del risultato di crypt_r. */
[[nodiscard]] bool password_verify(std::string_view plain, std::string_view stored);

/** Hash di una nuova password: SHA-512 crypt ($6$, salt casuale di 16 caratteri).
 * nullopt se crypt_r fallisce o il risultato non inizia con $6$. */
[[nodiscard]] std::optional<std::string> password_hash(std::string_view plain);

/** true se l'hash e' presente e non e' gia' SHA-512 ($6$). */
[[nodiscard]] bool password_needs_rehash(std::string_view stored) noexcept;

/** UPDATE mirato di toon.password (per id). false se fallisce o nessuna riga. */
bool toon_set_password(unsigned long long toon_id, const std::string& hash);
/** UPDATE mirato di toon.password (per nome). */
bool toon_set_password(const std::string& toon_name, const std::string& hash);
/** UPDATE mirato di user.password. */
bool account_set_password(unsigned long long user_id, const std::string& hash);
/** UPDATE condizionale (rehash al login): scrive solo se la password nel DB e'
 * ancora expected_old. true solo se esattamente una riga e' cambiata. */
bool toon_rehash_password(const std::string& toon_name, const std::string& expected_old,
						  const std::string& new_hash);
bool account_rehash_password(unsigned long long user_id, const std::string& expected_old,
							 const std::string& new_hash);
/** Dopo un login RIUSCITO (password_verify ok): se l'hash e' vecchio lo riscrive in
 * $6$ e aggiorna acc.password / stored. Mai fatale: in caso d'errore logga e torna false. */
bool account_rehash_after_login(user& acc, std::string_view plain);
bool toon_rehash_after_login(const std::string& toon_name, std::string& stored,
							 std::string_view plain);
/** Ricarica user.password dal DB in acc (prima di un Sql::update dell'intera riga,
 * per non riscrivere una password vecchia). No-op se acc.id == 0. */
void account_reload_password(user& acc);
// Dopo un UPDATE raw di toon.name (rename): riallinea il nome nell'istanza toon
// in cache di sessione ODB, cercandola per id. No-op se toon_id == 0.
void toon_cache_set_name(unsigned long long toon_id, const std::string& new_name);

} // namespace Alarmud

#endif /* SRC_PASSWORD_HPP_ */
