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

bool execute_password_update(const std::string& sql, const char* who) {
	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		db->execute(sql);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "%s: %s", who, e.what());
		return false;
	}
}
#endif

} // namespace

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
	std::string salt;
	salt.push_back(kSaltChars[pick(rd)]);
	salt.push_back(kSaltChars[pick(rd)]);
	return crypt_string(plain, salt);
}

bool password_needs_rehash(std::string_view stored) noexcept {
	return stored.substr(0, 3) != "$6$";
}

bool toon_set_password(unsigned long long toon_id, const std::string& hash) {
#if USE_MYSQL
	if(toon_id == 0 || hash.empty()) {
		return false;
	}
	const std::string sql = "UPDATE toon SET password=" + sql_quote(hash) +
							" WHERE id=" + std::to_string(toon_id);
	return execute_password_update(sql, "toon_set_password");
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
	return execute_password_update(sql, "toon_set_password");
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
