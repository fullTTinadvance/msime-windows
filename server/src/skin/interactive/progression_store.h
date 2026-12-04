#pragma once

#include "skin/interactive/progression_types.h"

#include <sqlite3.h>
#include <chrono>
#include <filesystem>
#include <memory>

namespace InteractiveSkin
{
struct Wallet
{
    std::int64_t balance = 0;
    std::int64_t remainder = 0;
    std::int64_t lifetimeCharacters = 0;
};
enum class RedeemResult { Success, InvalidOffer, AlreadyUnlocked, InsufficientBalance, StorageError };

inline std::int64_t UnixSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

// Separate from typing statistics and publisher assets. SQLite serializes writes
// across processes; an unlock and its debit commit together or neither commits.
class ProgressionStore
{
    struct Statement
    {
        sqlite3_stmt *stmt = nullptr;
        Statement(sqlite3 *db, const char *sql)
        {
            if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            {
                sqlite3_finalize(stmt);
                stmt = nullptr;
            }
        }
        ~Statement() { sqlite3_finalize(stmt); }
        Statement(const Statement &) = delete;
        Statement &operator=(const Statement &) = delete;
        bool Text(int i, const std::string &value)
        {
            return stmt && sqlite3_bind_text(stmt, i, value.c_str(), -1, SQLITE_TRANSIENT) == SQLITE_OK;
        }
        bool Int(int i, std::int64_t value)
        {
            return stmt && sqlite3_bind_int64(stmt, i, value) == SQLITE_OK;
        }
        bool Done() { return stmt && sqlite3_step(stmt) == SQLITE_DONE; }
    };

  public:
    ~ProgressionStore() { sqlite3_close(db_); }
    ProgressionStore(const ProgressionStore &) = delete;
    ProgressionStore &operator=(const ProgressionStore &) = delete;

    static std::unique_ptr<ProgressionStore> Open(const std::filesystem::path &file)
    {
        if (file.empty())
            return {};
        std::error_code ec;
        if (!file.parent_path().empty())
        {
            std::filesystem::create_directories(file.parent_path(), ec);
            if (ec)
                return {};
        }
        sqlite3 *db = nullptr;
        const auto utf8 = file.u8string();
        if (sqlite3_open_v2(reinterpret_cast<const char *>(utf8.c_str()), &db,
                           SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK)
        {
            sqlite3_close(db);
            return {};
        }
        auto store = std::unique_ptr<ProgressionStore>(new ProgressionStore(db));
        sqlite3_busy_timeout(db, 250);
        if (!store->Exec("CREATE TABLE IF NOT EXISTS wallets("
                         "skin TEXT PRIMARY KEY, balance INTEGER NOT NULL CHECK(balance>=0), "
                         "remainder INTEGER NOT NULL CHECK(remainder>=0), "
                         "lifetime INTEGER NOT NULL CHECK(lifetime>=0));"
                         "CREATE TABLE IF NOT EXISTS unlocks("
                         "skin TEXT NOT NULL, item TEXT NOT NULL, expiry INTEGER NOT NULL CHECK(expiry>=0), "
                         "PRIMARY KEY(skin,item));"))
            return {};
        return store;
    }

    std::optional<Wallet> Read(const std::string &skin)
    {
        if (!ValidProgressId(skin))
            return std::nullopt;
        Statement s(db_, "SELECT balance,remainder,lifetime FROM wallets WHERE skin=?");
        if (!s.Text(1, skin))
            return std::nullopt;
        const int result = sqlite3_step(s.stmt);
        if (result == SQLITE_DONE)
            return Wallet{};
        if (result != SQLITE_ROW)
            return std::nullopt;
        return Wallet{sqlite3_column_int64(s.stmt, 0), sqlite3_column_int64(s.stmt, 1),
                      sqlite3_column_int64(s.stmt, 2)};
    }

    // Only aggregate character counts enter this method. Carry unused
    // characters into the next batch (including across application restarts).
    bool Earn(const ProgressionProfile &profile, std::int64_t characters)
    {
        const auto ratio = profile.charactersPerCredit;
        if (!ValidProgressId(profile.skinId) || ratio < 1 || ratio > 100000 ||
            characters < 0 || characters > 1000000000LL)
            return false;
        if (characters == 0)
            return true;
        Statement s(db_,
            "INSERT INTO wallets(skin,balance,remainder,lifetime) VALUES(?1,?2/?3,?2%?3,?2) "
            "ON CONFLICT(skin) DO UPDATE SET "
            "balance=min(1000000000000,balance+(remainder+?2)/?3),"
            "remainder=(remainder+?2)%?3,lifetime=min(1000000000000,lifetime+?2)");
        return s.Text(1, profile.skinId) && s.Int(2, characters) && s.Int(3, ratio) && s.Done();
    }

    bool IsUnlocked(const std::string &skin, const std::string &item, std::int64_t now)
    {
        if (!ValidProgressId(skin) || !ValidProgressId(item) || now <= 0)
            return false;
        Statement s(db_, "SELECT 1 FROM unlocks WHERE skin=?1 AND item=?2 AND (expiry=0 OR expiry>?3)");
        return s.Text(1, skin) && s.Text(2, item) && s.Int(3, now) &&
               sqlite3_step(s.stmt) == SQLITE_ROW;
    }

    RedeemResult Redeem(const ProgressionProfile &profile, const std::string &item, std::int64_t now)
    {
        const UnlockOffer *offer = nullptr;
        for (const auto &entry : profile.offers)
            if (entry.id == item)
            {
                offer = &entry;
                break;
            }
        if (!offer || !ValidProgressId(profile.skinId) || !ValidProgressId(item) ||
            offer->cost < 1 || offer->cost > kMaxCredit || offer->durationSeconds < 0 ||
            offer->durationSeconds > 31536000 || now <= 0 || now > 253402269599LL)
            return RedeemResult::InvalidOffer;

        if (!Exec("BEGIN IMMEDIATE"))
            return RedeemResult::StorageError;
        const auto rollback = [&](RedeemResult result) { Exec("ROLLBACK"); return result; };
        {
            Statement s(db_, "SELECT expiry FROM unlocks WHERE skin=?1 AND item=?2");
            if (!s.Text(1, profile.skinId) || !s.Text(2, item))
                return rollback(RedeemResult::StorageError);
            const int result = sqlite3_step(s.stmt);
            if (result == SQLITE_ROW)
            {
                const auto expiry = sqlite3_column_int64(s.stmt, 0);
                if (expiry == 0 || expiry > now)
                    return rollback(RedeemResult::AlreadyUnlocked);
            }
            else if (result != SQLITE_DONE)
                return rollback(RedeemResult::StorageError);
        }
        {
            Statement s(db_, "UPDATE wallets SET balance=balance-?2 WHERE skin=?1 AND balance>=?2");
            if (!s.Text(1, profile.skinId) || !s.Int(2, offer->cost) || !s.Done())
                return rollback(RedeemResult::StorageError);
            if (sqlite3_changes(db_) != 1)
                return rollback(RedeemResult::InsufficientBalance);
        }
        {
            Statement s(db_, "INSERT INTO unlocks(skin,item,expiry) VALUES(?1,?2,?3) "
                             "ON CONFLICT(skin,item) DO UPDATE SET expiry=excluded.expiry");
            const auto expiry = offer->durationSeconds == 0 ? 0 : now + offer->durationSeconds;
            if (!s.Text(1, profile.skinId) || !s.Text(2, item) || !s.Int(3, expiry) || !s.Done())
                return rollback(RedeemResult::StorageError);
        }
        return Exec("COMMIT") ? RedeemResult::Success : rollback(RedeemResult::StorageError);
    }

  private:
    explicit ProgressionStore(sqlite3 *db) : db_(db) {}
    bool Exec(const char *sql) { return sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) == SQLITE_OK; }
    sqlite3 *db_;
};
} // namespace InteractiveSkin
