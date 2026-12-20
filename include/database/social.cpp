#include "pch.hpp"

#include "database.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include <algorithm>

#include "social.hpp"

namespace
{
    std::vector<social::social_entry> fetch_entries(hStmt &stmt)
    {
        std::vector<social::social_entry> entries;

        int uid = 0;
        std::string growid;
        unsigned long growid_len = 0;
        my_bool uid_null = 0;
        my_bool growid_null = 0;

        MYSQL_BIND results[2] = {
            make_bind_out(uid),
            make_bind_out(growid)
        };
        results[0].is_null = &uid_null;
        results[1].length = &growid_len;
        results[1].is_null = &growid_null;

        if (mysql_stmt_bind_result(stmt.pStmt, results))
        {
            stmt.log_stmt_error();
            return entries;
        }
        stmt.execute();
        if (mysql_stmt_store_result(stmt.pStmt))
        {
            stmt.log_stmt_error();
            return entries;
        }

        while (true)
        {
            const int rc = mysql_stmt_fetch(stmt.pStmt);
            if (rc == MYSQL_NO_DATA) break;
            if (rc == 1)
            {
                stmt.log_stmt_error();
                break;
            }
            if (uid_null || growid_null) continue;
            const std::size_t safe_len = std::min<std::size_t>(growid_len, growid.size());
            entries.push_back({ uid, std::string(growid.data(), safe_len) });
        }
        return entries;
    }
}

namespace social
{
    friend_req_result send_friend_request(int from_uid, int to_uid)
    {
        if (from_uid <= 0 || to_uid <= 0 || from_uid == to_uid)
            return friend_req_result::invalid;

        if (is_ignoring(from_uid, to_uid) || is_ignoring(to_uid, from_uid))
            return friend_req_result::ignored;

        const int a = std::min(from_uid, to_uid);
        const int b = std::max(from_uid, to_uid);

        {
            ::hStmt stmt{ "SELECT status, requester_uid FROM friend_relation WHERE uid_a = ? AND uid_b = ? LIMIT 1" };
            MYSQL_BIND params[2] = { make_bind_in(a), make_bind_in(b) };
            stmt.bind_param(params);

            int status = 0;
            int requester_uid = 0;
            MYSQL_BIND results[2] = { make_bind_out(status), make_bind_out(requester_uid) };
            if (mysql_stmt_bind_result(stmt.pStmt, results))
            {
                stmt.log_stmt_error();
                return friend_req_result::invalid;
            }
            stmt.execute();
            if (mysql_stmt_store_result(stmt.pStmt))
            {
                stmt.log_stmt_error();
                return friend_req_result::invalid;
            }

            if (mysql_stmt_fetch(stmt.pStmt) == 0)
            {
                if (status == 1) return friend_req_result::already_friends;
                if (requester_uid == from_uid) return friend_req_result::already_pending;

                ::hStmt accept_stmt{ "UPDATE friend_relation SET status = 1 WHERE uid_a = ? AND uid_b = ?" };
                MYSQL_BIND upd_params[2] = { make_bind_in(a), make_bind_in(b) };
                accept_stmt.bind_param(upd_params);
                accept_stmt.execute();
                if (mysql_stmt_errno(accept_stmt.pStmt) != 0)
                    return friend_req_result::invalid;
                return friend_req_result::accepted_mutual;
            }
        }

        ::hStmt insert_stmt{ "INSERT INTO friend_relation (uid_a, uid_b, status, requester_uid) VALUES (?, ?, 0, ?)" };
        MYSQL_BIND params[3] = { make_bind_in(a), make_bind_in(b), make_bind_in(from_uid) };
        insert_stmt.bind_param(params);
        insert_stmt.execute();
        return (mysql_stmt_errno(insert_stmt.pStmt) == 0 && mysql_stmt_affected_rows(insert_stmt.pStmt) > 0)
            ? friend_req_result::sent
            : friend_req_result::invalid;
    }

    bool accept_friend(int uid, int requester_uid)
    {
        if (uid <= 0 || requester_uid <= 0 || uid == requester_uid) return false;

        const int a = std::min(uid, requester_uid);
        const int b = std::max(uid, requester_uid);

        ::hStmt stmt{
            "UPDATE friend_relation SET status = 1 "
            "WHERE uid_a = ? AND uid_b = ? AND status = 0 AND requester_uid = ?"
        };
        MYSQL_BIND params[3] = { make_bind_in(a), make_bind_in(b), make_bind_in(requester_uid) };
        stmt.bind_param(params);
        stmt.execute();
        return (mysql_stmt_errno(stmt.pStmt) == 0 && mysql_stmt_affected_rows(stmt.pStmt) > 0);
    }

    bool decline_or_remove_friend(int uid, int other_uid)
    {
        if (uid <= 0 || other_uid <= 0 || uid == other_uid) return false;

        const int a = std::min(uid, other_uid);
        const int b = std::max(uid, other_uid);

        ::hStmt stmt{ "DELETE FROM friend_relation WHERE uid_a = ? AND uid_b = ?" };
        MYSQL_BIND params[2] = { make_bind_in(a), make_bind_in(b) };
        stmt.bind_param(params);
        stmt.execute();
        return (mysql_stmt_errno(stmt.pStmt) == 0 && mysql_stmt_affected_rows(stmt.pStmt) > 0);
    }

    bool is_friends(int u1, int u2)
    {
        if (u1 <= 0 || u2 <= 0 || u1 == u2) return false;

        const int a = std::min(u1, u2);
        const int b = std::max(u1, u2);

        ::hStmt stmt{ "SELECT 1 FROM friend_relation WHERE uid_a = ? AND uid_b = ? AND status = 1 LIMIT 1" };
        MYSQL_BIND params[2] = { make_bind_in(a), make_bind_in(b) };
        stmt.bind_param(params);
        stmt.execute();
        return (!mysql_stmt_store_result(stmt.pStmt) && mysql_stmt_num_rows(stmt.pStmt) > 0);
    }

    std::vector<social_entry> get_friends(int uid)
    {
        if (uid <= 0) return {};

        ::hStmt stmt{
            "SELECT p.uid, p.growid "
            "FROM friend_relation f "
            "JOIN peer p ON p.uid = CASE WHEN f.uid_a = ? THEN f.uid_b ELSE f.uid_a END "
            "WHERE (f.uid_a = ? OR f.uid_b = ?) AND f.status = 1 "
            "ORDER BY p.growid ASC"
        };
        MYSQL_BIND params[3] = { make_bind_in(uid), make_bind_in(uid), make_bind_in(uid) };
        stmt.bind_param(params);
        return fetch_entries(stmt);
    }

    std::vector<social_entry> get_pending_requests(int uid)
    {
        if (uid <= 0) return {};

        ::hStmt stmt{
            "SELECT p.uid, p.growid "
            "FROM friend_relation f "
            "JOIN peer p ON p.uid = f.requester_uid "
            "WHERE (f.uid_a = ? OR f.uid_b = ?) AND f.status = 0 AND f.requester_uid != ? "
            "ORDER BY f.created_at ASC"
        };
        MYSQL_BIND params[3] = { make_bind_in(uid), make_bind_in(uid), make_bind_in(uid) };
        stmt.bind_param(params);
        return fetch_entries(stmt);
    }

    bool set_ignore(int uid, int target_uid)
    {
        if (uid <= 0 || target_uid <= 0 || uid == target_uid) return false;

        ::hStmt stmt{ "INSERT IGNORE INTO peer_ignore (uid, target_uid) VALUES (?, ?)" };
        MYSQL_BIND params[2] = { make_bind_in(uid), make_bind_in(target_uid) };
        stmt.bind_param(params);
        stmt.execute();
        return (mysql_stmt_errno(stmt.pStmt) == 0 && mysql_stmt_affected_rows(stmt.pStmt) > 0);
    }

    bool remove_ignore(int uid, int target_uid)
    {
        if (uid <= 0 || target_uid <= 0 || uid == target_uid) return false;

        ::hStmt stmt{ "DELETE FROM peer_ignore WHERE uid = ? AND target_uid = ?" };
        MYSQL_BIND params[2] = { make_bind_in(uid), make_bind_in(target_uid) };
        stmt.bind_param(params);
        stmt.execute();
        return (mysql_stmt_errno(stmt.pStmt) == 0 && mysql_stmt_affected_rows(stmt.pStmt) > 0);
    }

    bool is_ignoring(int uid, int target_uid)
    {
        if (uid <= 0 || target_uid <= 0 || uid == target_uid) return false;

        ::hStmt stmt{ "SELECT 1 FROM peer_ignore WHERE uid = ? AND target_uid = ? LIMIT 1" };
        MYSQL_BIND params[2] = { make_bind_in(uid), make_bind_in(target_uid) };
        stmt.bind_param(params);
        stmt.execute();
        return (!mysql_stmt_store_result(stmt.pStmt) && mysql_stmt_num_rows(stmt.pStmt) > 0);
    }

    std::vector<social_entry> get_ignored(int uid)
    {
        if (uid <= 0) return {};

        ::hStmt stmt{
            "SELECT p.uid, p.growid "
            "FROM peer_ignore i "
            "JOIN peer p ON p.uid = i.target_uid "
            "WHERE i.uid = ? "
            "ORDER BY p.growid ASC"
        };
        MYSQL_BIND param = make_bind_in(uid);
        stmt.bind_param(&param);
        return fetch_entries(stmt);
    }

    int resolve_uid_by_growid(const std::string &growid)
    {
        if (growid.empty()) return 0;

        ::hStmt stmt{ "SELECT uid FROM peer WHERE LOWER(growid) = LOWER(?) LIMIT 1" };
        MYSQL_BIND param = make_bind_in(growid);
        stmt.bind_param(&param);

        int uid = 0;
        my_bool is_null = 0;
        MYSQL_BIND result = make_bind_out(uid);
        result.is_null = &is_null;
        if (mysql_stmt_bind_result(stmt.pStmt, &result))
        {
            stmt.log_stmt_error();
            return 0;
        }
        stmt.execute();
        if (mysql_stmt_store_result(stmt.pStmt))
        {
            stmt.log_stmt_error();
            return 0;
        }
        if (mysql_stmt_fetch(stmt.pStmt) == 0 && !is_null)
            return uid;
        return 0;
    }

    std::string resolve_growid_by_uid(int uid)
    {
        if (uid <= 0) return {};

        ::hStmt stmt{ "SELECT growid FROM peer WHERE uid = ? LIMIT 1" };
        MYSQL_BIND param = make_bind_in(uid);
        stmt.bind_param(&param);

        std::string growid;
        unsigned long length = 0;
        my_bool is_null = 0;
        MYSQL_BIND result = make_bind_out(growid);
        result.length = &length;
        result.is_null = &is_null;
        if (mysql_stmt_bind_result(stmt.pStmt, &result))
        {
            stmt.log_stmt_error();
            return {};
        }
        stmt.execute();
        if (mysql_stmt_store_result(stmt.pStmt))
        {
            stmt.log_stmt_error();
            return {};
        }
        if (mysql_stmt_fetch(stmt.pStmt) == 0 && !is_null)
        {
            growid.resize(std::min<std::size_t>(length, growid.size()));
            return growid;
        }
        return {};
    }

    ENetPeer *find_online_peer_by_uid(int uid)
    {
        if (uid <= 0 || host == nullptr) return nullptr;

        ENetPeer *found = nullptr;
        peers("", PeerSearch::EVERYONE, [&found, uid](ENetPeer *p)
        {
            if (found != nullptr || p->data == nullptr) return;
            ::peer *pPeer = static_cast<::peer*>(p->data);
            if (pPeer->user_id == uid) found = p;
        });
        return found;
    }

    int count_online_friends(int uid)
    {
        if (uid <= 0) return 0;

        int count = 0;
        for (const auto &entry : get_friends(uid))
        {
            if (find_online_peer_by_uid(entry.uid) != nullptr)
                ++count;
        }
        return count;
    }

    bool send_private_message(ENetEvent &event, ENetPeer *target_peer, const std::string &message)
    {
        if (event.peer == nullptr || event.peer->data == nullptr || target_peer == nullptr || target_peer->data == nullptr)
            return false;

        ::peer *pSender = static_cast<::peer*>(event.peer->data);
        ::peer *pTarget = static_cast<::peer*>(target_peer->data);
        if (pSender->user_id <= 0 || pTarget->user_id <= 0 || message.empty())
            return false;

        if (pSender->user_id == pTarget->user_id)
        {
            on::ConsoleMessage(event.peer, "`6>> You can't send a private message to yourself.``");
            return false;
        }
        if (is_ignoring(pTarget->user_id, pSender->user_id))
        {
            on::ConsoleMessage(event.peer, "`6>> `4SYSTEM``: Sorry! This player is ignoring you.``");
            return false;
        }
        if (is_ignoring(pSender->user_id, pTarget->user_id))
        {
            on::ConsoleMessage(event.peer,
                std::format("`6>> You are ignoring `${}``. Unignore them to send a message.``", pTarget->growid));
            return false;
        }

        on::ConsoleMessage(event.peer,
            std::format("CT:[MSG]_ `6>> (Sent to `${}``)`` `${}``", pTarget->growid, message));
        on::ConsoleMessage(target_peer,
            std::format("CT:[MSG]_ `6>> from (`${}``)`` `${}``", pSender->growid, message));
        return true;
    }
}
