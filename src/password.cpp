/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* password.cpp - hash e verifica delle password (see password.hpp).
 * crypt_r e' thread-safe (struct crypt_data per chiamata), crypt() no.
 * */
#include "password.hpp"

#include <crypt.h>

#include <cstddef>
#include <memory>
#include <random>

#include "config.hpp"
#include "flags.hpp"
#include "logging.hpp"
#include "Sql.hpp"
#include "odb/account-odb.hxx"

#if USE_MYSQL
#include <odb/database.hxx>
#include <odb/exception.hxx>
#include <odb/transaction.hxx>
#endif

namespace Alarmud {
namespace {

constexpr std::size_t kDesHashLen = 13;
constexpr std::size_t kSha512SaltLen = 16;
constexpr std::size_t kDesTruncatedMinLen = 3;
constexpr std::string_view kSaltChars =
	"./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

/* crypt_r su std::string: nullopt se fallisce (NULL o failure token '*'). */
std::optional<std::string> crypt_string(std::string_view plain, std::string_view setting) {
	const std::string phrase(plain);
	const std::string salt(setting);
	/* make_unique<T>() inizializza a zero; crypt_data e' grande, meglio sullo heap. */
	auto data = std::make_unique<crypt_data>();
	const char* out = crypt_r(phrase.c_str(), salt.c_str(), data.get());
	if(out == nullptr || *out == '\0' || *out == '*') {
		return std::nullopt;
	}
	return std::string(out);
}

/* Confronto a tempo costante (stessa lunghezza richiesta). */
bool constant_time_equal(std::string_view a, std::string_view b) noexcept {
	if(a.size() != b.size()) {
		return false;
	}
	unsigned char diff = 0;
	for(std::size_t i = 0; i < a.size(); ++i) {
		diff |= static_cast<unsigned char>(a[i] ^ b[i]);
	}
	return diff == 0;
}

#if USE_MYSQL
std::string sql_quote(std::string_view s) {
	std::string out;
	out.reserve(s.size() + 2);
	out.push_back('\'');
	for(const char c : s) {
		if(c == '\'' || c == '\\') {
			out.push_back('\\');
		}
		out.push_back(c);
	}
	out.push_back('\'');
	return out;
}

/* rows: righe cambiate (se rows != nullptr). */
bool execute_password_update(const std::string& sql, const char* who,
							 unsigned long long* rows = nullptr) {
	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const unsigned long long changed = db->execute(sql);
		t.commit();
		if(rows != nullptr) {
			*rows = changed;
		}
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "%s: %s", who, e.what());
		return false;
	}
}

/* toon e' un oggetto ODB con session attiva (Sql.cpp: odbSession globale, toon non ha
 * session(false)): getOne<toon> riesegue la SELECT ma restituisce l'istanza gia' in
 * cache senza rileggerne le colonne. Un UPDATE raw lascia quindi in RAM l'hash vecchio:
 * il login con la password nuova viene rifiutato (e quella vecchia continua a valere
 * fino al riavvio), e un Sql::update(*pg) successivo riscriverebbe l'hash vecchio nel DB.
 * Dopo ogni UPDATE raw di toon.password si riallinea l'istanza in cache. user invece e'
 * session(false), non serve. */
void toon_cache_set_password(unsigned long long toon_id, const std::string& hash) {
	try {
		const toonPtr cached = Sql::getOne<toon>(toonQuery::id == toon_id);
		if(cached && cached->id == toon_id) {
			cached->password = hash;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "toon_cache_set_password: %s", e.what());
	}
}

void toon_cache_set_password(const std::string& toon_name, const std::string& hash) {
	try {
		const toonPtr cached = Sql::getOne<toon>(toonQuery::name == toon_name);
		if(cached && cached->id != 0) {
			cached->password = hash;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "toon_cache_set_password: %s", e.what());
	}
}
#endif

} // namespace

// Stesso motivo di toon_cache_set_password: toon e' in cache di sessione ODB.
// do_rename cambia toon.name con una UPDATE raw, quindi senza questo
// riallineamento la cache tiene il nome vecchio: la lista PG dell'account lo
// mostra ancora e il login con quel nome non trova piu' la riga nel DB.
// Si cerca per id, perche' dopo il rename il nome vecchio non e' piu' nel DB.
void toon_cache_set_name(unsigned long long toon_id, const std::string& new_name) {
#if USE_MYSQL
	if(toon_id == 0 || new_name.empty()) {
		return;
	}
	try {
		const toonPtr cached = Sql::getOne<toon>(toonQuery::id == toon_id);
		if(cached && cached->id == toon_id) {
			cached->name = new_name;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "toon_cache_set_name: %s", e.what());
	}
#else
	(void)toon_id;
	(void)new_name;
#endif
}

bool password_length_ok(std::string_view plain) noexcept {
	return plain.size() >= kPasswordMinLen && plain.size() <= kPasswordMaxLen;
}

PasswordFormat password_classify(std::string_view stored) noexcept {
	if(stored.empty()) {
		return PasswordFormat::Empty;
	}
	if(stored.front() == '$') {
		return PasswordFormat::Modern;
	}
	if(stored.size() == kDesHashLen) {
		return PasswordFormat::LegacyDes;
	}
	return PasswordFormat::LegacyDesTruncated;
}

bool password_verify(std::string_view plain, std::string_view stored) {
	if(plain.empty() || stored.empty()) {
		return false;
	}
	if(stored.front() == '$') {
		const auto computed = crypt_string(plain, stored);
		return computed && constant_time_equal(*computed, stored);
	}
	/* DES: il salt sono i primi 2 caratteri dell'hash salvato. */
	if(stored.size() < 2) {
		return false;
	}
	const auto computed = crypt_string(plain, stored.substr(0, 2));
	if(!computed) {
		return false;
	}
	if(stored.size() >= kDesTruncatedMinLen && stored.size() < kDesHashLen) {
		if(computed->size() < stored.size()) {
			return false;
		}
		return constant_time_equal(std::string_view(*computed).substr(0, stored.size()), stored);
	}
	return constant_time_equal(*computed, stored);
}

std::optional<std::string> password_hash(std::string_view plain) {
	if(plain.empty()) {
		return std::nullopt;
	}
	std::random_device rd;
	std::uniform_int_distribution<std::size_t> pick(0, kSaltChars.size() - 1);
	std::string salt = "$6$";
	for(std::size_t i = 0; i < kSha512SaltLen; ++i) {
		salt.push_back(kSaltChars[pick(rd)]);
	}
	salt.push_back('$');
	std::optional<std::string> hashed = crypt_string(plain, salt);
	if(!hashed || hashed->compare(0, 3, "$6$") != 0) {
		return std::nullopt;
	}
	return hashed;
}

bool password_needs_rehash(std::string_view stored) noexcept {
	return !stored.empty() && stored.substr(0, 3) != "$6$";
}

bool toon_set_password(unsigned long long toon_id, const std::string& hash) {
#if USE_MYSQL
	if(toon_id == 0 || hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE toon SET password=" + sql_quote(hash) +
							" WHERE id=" + std::to_string(toon_id);
	if(!execute_password_update(sql, "toon_set_password")) {
		return false;
	}
	toon_cache_set_password(toon_id, hash);
	return true;
#else
	(void)toon_id;
	(void)hash;
	return false;
#endif
}

bool toon_set_password(const std::string& toon_name, const std::string& hash) {
#if USE_MYSQL
	if(toon_name.empty() || hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE toon SET password=" + sql_quote(hash) +
							" WHERE name=" + sql_quote(toon_name);
	if(!execute_password_update(sql, "toon_set_password")) {
		return false;
	}
	toon_cache_set_password(toon_name, hash);
	return true;
#else
	(void)toon_name;
	(void)hash;
	return false;
#endif
}

bool account_set_password(unsigned long long user_id, const std::string& hash) {
#if USE_MYSQL
	if(user_id == 0 || hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE user SET password=" + sql_quote(hash) +
							" WHERE id=" + std::to_string(user_id);
	return execute_password_update(sql, "account_set_password");
#else
	(void)user_id;
	(void)hash;
	return false;
#endif
}

bool toon_rehash_password(const std::string& toon_name, const std::string& expected_old,
						  const std::string& new_hash) {
#if USE_MYSQL
	if(toon_name.empty() || expected_old.empty() || new_hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE toon SET password=" + sql_quote(new_hash) +
							" WHERE name=" + sql_quote(toon_name) +
							" AND password=" + sql_quote(expected_old);
	unsigned long long rows = 0;
	if(!execute_password_update(sql, "toon_rehash_password", &rows) || rows != 1) {
		return false;
	}
	toon_cache_set_password(toon_name, new_hash);
	return true;
#else
	(void)toon_name;
	(void)expected_old;
	(void)new_hash;
	return false;
#endif
}

bool account_rehash_password(unsigned long long user_id, const std::string& expected_old,
							 const std::string& new_hash) {
#if USE_MYSQL
	if(user_id == 0 || expected_old.empty() || new_hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE user SET password=" + sql_quote(new_hash) +
							" WHERE id=" + std::to_string(user_id) +
							" AND password=" + sql_quote(expected_old);
	unsigned long long rows = 0;
	return execute_password_update(sql, "account_rehash_password", &rows) && rows == 1;
#else
	(void)user_id;
	(void)expected_old;
	(void)new_hash;
	return false;
#endif
}

bool account_rehash_after_login(user& acc, std::string_view plain) {
	if(acc.id == 0 || !password_needs_rehash(acc.password)) {
		return false;
	}
	const std::optional<std::string> fresh = password_hash(plain);
	if(!fresh) {
		mudlog(LOG_SYSERR, "Rehash account password: password_hash fallito per id %llu",
			   static_cast<unsigned long long>(acc.id));
		return false;
	}
	if(!account_rehash_password(acc.id, acc.password, *fresh)) {
		mudlog(LOG_SYSERR, "Rehash account password non riuscito per id %llu",
			   static_cast<unsigned long long>(acc.id));
		return false;
	}
	acc.password = *fresh;
	mudlog(LOG_CONNECT, "Rehashed account password for id %llu",
		   static_cast<unsigned long long>(acc.id));
	return true;
}

bool toon_rehash_after_login(const std::string& toon_name, std::string& stored,
							 std::string_view plain) {
	if(toon_name.empty() || !password_needs_rehash(stored)) {
		return false;
	}
	const std::optional<std::string> fresh = password_hash(plain);
	if(!fresh) {
		mudlog(LOG_SYSERR, "Rehash toon password: password_hash fallito per %s",
			   toon_name.c_str());
		return false;
	}
	if(!toon_rehash_password(toon_name, stored, *fresh)) {
		mudlog(LOG_SYSERR, "Rehash toon password non riuscito per %s", toon_name.c_str());
		return false;
	}
	stored = *fresh;
	mudlog(LOG_CONNECT, "Rehashed toon password for %s", toon_name.c_str());
	return true;
}

void account_reload_password(user& acc) {
#if USE_MYSQL
	if(acc.id == 0) {
		return;
	}
	try {
		const userPtr current = Sql::getOne<user>(userQuery::id == acc.id);
		if(current && current->id == acc.id) {
			acc.password = current->password;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "account_reload_password: %s", e.what());
	}
#else
	(void)acc;
#endif
}

} // namespace Alarmud
