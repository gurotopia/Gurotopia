#include "pch.hpp"
#include "tools/random.hpp"
#include "tools/time.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "world.hpp"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <functional>

namespace
{
    ::blob encode_int_list(const std::vector<int> &values)
    {
        ::blob blob;
        blob.i32(static_cast<int>(values.size()));
        for (int value : values) blob.i32(value);
        return blob;
    }

    void decode_int_list(::blob &blob, std::vector<int> &values)
    {
        values.clear();
        int pos{};
        int count{};
        if (!blob.read_i32(count, pos) || count < 0) return;

        for (int i = 0; i < count; ++i)
        {
            int value{};
            if (!blob.read_i32(value, pos)) break;
            values.emplace_back(value);
        }
    }

    std::vector<u_short> decompose_gems(int amount)
    {
        std::vector<u_short> pieces{};
        for (u_short denom : {u_short(100), u_short(50), u_short(10), u_short(5), u_short(1)})
        {
            for (; amount >= denom; amount -= denom)
                pieces.emplace_back(denom);
        }
        return pieces;
    }

    u_short tile_lock_capacity(int item_id)
    {
        if (item_id == 202/*small*/) return 10;
        if (item_id == 204/*big*/) return 48;
        if (item_id == 206/*huge*/ || item_id == 4994/*builder*/) return 200;
        return 0;
    }

    int tile_index_of(const ::pos &pos)
    {
        const int x = pos.x_int();
        const int y = pos.y_int();
        if (x < 0 || x >= 100 || y < 0 || y >= 60) return -1;
        return cord(x, y);
    }

    bool valid_tile_index(int index, std::size_t size)
    {
        return index >= 0 && static_cast<std::size_t>(index) < size;
    }

    void set_block_lock(::block &block, int lock_index)
    {
        block.state[0] = static_cast<u_char>(lock_index & 0xff);
        block.state[1] = static_cast<u_char>((lock_index >> 8) & 0xff);
        block.state[2] |= S_TILE_LOCKED;
    }

    void clear_block_lock(::block &block)
    {
        block.state[0] = 0;
        block.state[1] = 0;
        block.state[2] &= ~S_TILE_LOCKED;
    }

    u_short block_lock_pos(const ::block &block)
    {
        return static_cast<u_short>(block.state[0] | (block.state[1] << 8));
    }

    ::blob encode_tile_locks(const std::vector<::tile_lock> &locks)
    {
        ::blob blob;
        blob.i32(static_cast<int>(locks.size()));

        for (const ::tile_lock &lock : locks)
        {
            blob.i32(lock.pos.x_int());
            blob.i32(lock.pos.y_int());
            blob.i32(lock.owner);
            blob.u8(lock.flags);
            blob.u8(lock.ignore_empty_air);
            blob.u8(lock.air_only);
            blob.u8(lock.builder_only);
            blob.u8(lock.restrict_admins);
            blob.i32(static_cast<int>(lock.entry_level));
            blob.i32(static_cast<int>(lock.world_timer));
            blob.push_back(encode_int_list(lock.access));
            blob.push_back(encode_int_list(lock.offers));

            blob.i32(static_cast<int>(lock.tiles.size()));
            for (int tile : lock.tiles) blob.i32(tile);
        }
        return blob;
    }

    void decode_tile_locks(::blob &blob, std::vector<::tile_lock> &locks)
    {
        locks.clear();
        int pos{};
        int lock_count{};
        if (!blob.read_i32(lock_count, pos) || lock_count < 0) return;

        for (int i = 0; i < lock_count; ++i)
        {
            int x{}, y{};
            u_char bool_value{};
            ::tile_lock &lock = locks.emplace_back();
            if (!blob.read_i32(x, pos) || !blob.read_i32(y, pos) || !blob.read_i32(lock.owner, pos)) break;
            lock.pos = ::pos{x, y};

            if (!blob.read_u8(lock.flags, pos)) break;
            if (!blob.read_u8(bool_value, pos)) break;
            lock.ignore_empty_air = bool_value;
            if (!blob.read_u8(bool_value, pos)) break;
            lock.air_only = bool_value;
            if (!blob.read_u8(bool_value, pos)) break;
            lock.builder_only = bool_value;
            if (!blob.read_u8(bool_value, pos)) break;
            lock.restrict_admins = bool_value;

            int entry_level{};
            int world_timer{};
            if (!blob.read_i32(entry_level, pos)) break;
            if (!blob.read_i32(world_timer, pos)) break;
            lock.entry_level = static_cast<u_int>(std::max(entry_level, 1));
            lock.world_timer = static_cast<u_int>(std::max(world_timer, 0));

            int list_count{};
            if (!blob.read_i32(list_count, pos)) break;
            for (int j = 0; j < list_count; ++j)
            {
                int user_id{};
                if (!blob.read_i32(user_id, pos)) break;
                lock.access.emplace_back(user_id);
            }

            if (!blob.read_i32(list_count, pos)) break;
            for (int j = 0; j < list_count; ++j)
            {
                int user_id{};
                if (!blob.read_i32(user_id, pos)) break;
                lock.offers.emplace_back(user_id);
            }

            if (!blob.read_i32(list_count, pos)) break;
            for (int j = 0; j < list_count; ++j)
            {
                int tile{};
                if (!blob.read_i32(tile, pos)) break;
                lock.tiles.emplace_back(tile);
            }
        }
    }
}

char get_type(const ::item &item)
{
    switch (item.type)
    {
        case type::MAIN_DOOR: case type::DOOR: case type::PORTAL: return '\x01';
        case type::SIGN: return '\x02';
        case type::LOCK: return '\x03';
        case type::SEED: return '\x04';
        case type::RANDOM: return '\x08';
        case type::PROVIDER: return '\x09';
        case type::DISPLAY_BLOCK: return '\x17';
        case type::VENDING_MACHINE: return '\x18';
    }
    return '\x00';
}

void block::reset()
{
    this->fg = 0;
    this->bg = 0;
    for (u_char &s : this->state) s = 0;
}

::blob block::to_blob() const
{
    blob blob;
    blob.i16(this->fg);
    blob.i16(this->bg);
    blob.u8(this->state[0]);
    blob.u8(this->state[1]);
    blob.u8(this->state[2]);
    blob.u8(this->state[3]);

    return blob;
}

::blob block::to_packet_blob() const
{
    blob blob = this->to_blob();

    // @note Growtopia sends the parent lock tile index a second time for locked tiles.
    if (this->state[2] & S_TILE_LOCKED)
    {
        blob.u8(this->state[0]);
        blob.u8(this->state[1]);
    }

    return blob;
}

::blob object::to_blob() const
{
    blob blob;
    blob.i16(this->id);
    blob.f32(this->pos.x);
    blob.f32(this->pos.y);
    blob.i16(this->count);
    blob.i32(this->uid);

    return blob;
}

::blob door::to_blob() const
{
    blob blob;
    blob.i16(this->label.length());
    for (char c : this->label) blob.u8(c);
    blob.u8('\0');

    return blob;
}

::blob sign::to_blob() const
{
    blob blob;
    blob.i16(this->label.length());
    for (char c : this->label) blob.u8(c);
    blob.u32(this->idk);

    return blob;
}

::blob tree::to_blob(bool seconds) const
{
    blob blob;
    blob.i32((seconds) ? ticks() - this->tick : this->tick);
    blob.u8(this->fruit);

    return blob;
}

::tile_lock *world::tile_lock_at(const ::pos &pos)
{
    const int x = pos.x_int();
    const int y = pos.y_int();
    for (::tile_lock &lock : this->tile_locks)
        if (lock.pos.x_int() == x && lock.pos.y_int() == y) return &lock;
    return nullptr;
}

const ::tile_lock *world::tile_lock_at(const ::pos &pos) const
{
    const int x = pos.x_int();
    const int y = pos.y_int();
    for (const ::tile_lock &lock : this->tile_locks)
        if (lock.pos.x_int() == x && lock.pos.y_int() == y) return &lock;
    return nullptr;
}

::tile_lock *world::tile_lock_covering(const ::pos &pos)
{
    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->tile_lock_map.size())) return nullptr;

    const int lock_index = this->tile_lock_map[index];
    if (lock_index <= 0) return nullptr;

    const int lock_tile = lock_index - 1;
    return this->tile_lock_at(::pos{lock_tile % 100, lock_tile / 100});
}

const ::tile_lock *world::tile_lock_covering(const ::pos &pos) const
{
    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->tile_lock_map.size())) return nullptr;

    const int lock_index = this->tile_lock_map[index];
    if (lock_index <= 0) return nullptr;

    const int lock_tile = lock_index - 1;
    return this->tile_lock_at(::pos{lock_tile % 100, lock_tile / 100});
}

bool world::is_locked_tile(const ::pos &pos) const
{
    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->tile_lock_map.size())) return false;
    return this->tile_lock_map[index] > 0;
}

int world::tile_owner_id(const ::pos &pos) const
{
    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->blocks.size())) return 0;

    const ::block &block = this->blocks[index];
    const ::item &base = id_to_item(block.fg);

    if (base.type == type::LOCK)
    {
        if (!is_tile_lock(base.id)) return this->owner; // @note world lock

        const ::tile_lock *lock = this->tile_lock_at(pos);
        return (lock) ? lock->owner : 0;
    }

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
        return lock->owner;

    if (this->owner > 0 && !(block.state[2] & S_TILE_LOCKED))
        return this->owner;

    return 0;
}

bool world::tile_is_public(const ::pos &pos) const
{
    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->blocks.size())) return false;

    const ::block &block = this->blocks[index];

    if (this->owner > 0 && !(block.state[2] & S_TILE_LOCKED))
    {
        const int lock_index = this->world_lock_index();
        if (lock_index < 0) return false;
        return (this->blocks[lock_index].state[2] & S_PUBLIC) != 0;
    }

    if (id_to_item(block.fg).type == type::LOCK)
        return (block.state[2] & S_PUBLIC) != 0;

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
    {
        const int lock_index = tile_index_of(lock->pos);
        return valid_tile_index(lock_index, this->blocks.size()) &&
               (this->blocks[lock_index].state[2] & S_PUBLIC);
    }

    return false;
}

void world::mark_block_locked(const ::pos &pos, ::block &block) const
{
    if (id_to_item(block.fg).type == type::LOCK)
    {
        block.state[0] = 0;
        block.state[1] = 0;
        block.state[2] &= ~S_TILE_LOCKED;
        return;
    }

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
    {
        const int lock_index = tile_index_of(lock->pos);
        if (lock_index >= 0)
        {
            block.state[0] = static_cast<u_char>(lock_index & 0xff);
            block.state[1] = static_cast<u_char>((lock_index >> 8) & 0xff);
            block.state[2] |= S_TILE_LOCKED;
            return;
        }
    }

    block.state[0] = 0;
    block.state[1] = 0;
    block.state[2] &= ~S_TILE_LOCKED;
}

bool world::has_access(int user_id, const ::pos &pos, int role) const
{
    if (role) return true; // @note staff override

    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->blocks.size())) return false;

    const ::block &block = this->blocks[index];
    const ::item &base = id_to_item(block.fg);

    // @note punching a lock only checks that lock's accepted access list.
    if (base.type == type::LOCK)
    {
        if (!is_tile_lock(base.id))
            return std::ranges::find(this->access, user_id) != this->access.end();

        const ::tile_lock *lock = this->tile_lock_at(pos);
        return (lock) && std::ranges::find(lock->access, user_id) != lock->access.end();
    }

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
        return std::ranges::find(lock->access, user_id) != lock->access.end();

    if (this->owner > 0 && !(block.state[2] & S_TILE_LOCKED))
        return std::ranges::find(this->access, user_id) != this->access.end();

    return false;
}

bool world::can_break(int user_id, const ::pos &pos, int role) const
{
    if (role) return true;

    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->blocks.size())) return false;

    const ::block &block = this->blocks[index];
    const short base_id = (block.fg != 0) ? block.fg : block.bg;
    const ::item &item = id_to_item(base_id);

    if (item.type == type::LOCK) return false;
    if (item.cat & CAT_PUBLIC) return true;

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
    {
        if (lock->owner == user_id) return true;

        const int lock_index = tile_index_of(lock->pos);
        if (!valid_tile_index(lock_index, this->blocks.size())) return false;

        const ::block &lock_block = this->blocks[lock_index];
        const bool area_public = (lock_block.state[2] & S_PUBLIC) != 0;
        const bool access = std::ranges::find(lock->access, user_id) != lock->access.end();

        if (lock_block.fg == 4994/*builder's lock*/)
        {
            const bool is_placing_only = lock->builder_only; // @note "Only Allow Building!"
            if (area_public && !is_placing_only) return true;
            if (lock->restrict_admins) return access && !is_placing_only;
            return access;
        }

        return access || area_public;
    }

    if (this->owner > 0)
    {
        if (this->is_public) return true;
        if (user_id == this->owner) return true;
        if (this->has_access(user_id, pos, 0)) return true;
        return false;
    }

    return true;
}

bool world::can_place(int user_id, const ::pos &pos, int role) const
{
    if (role) return true;

    const int index = tile_index_of(pos);
    if (!valid_tile_index(index, this->blocks.size())) return false;

    const ::block &block = this->blocks[index];
    const short base_id = (block.fg != 0) ? block.fg : block.bg;
    const ::item &item = id_to_item(base_id);

    if (item.type == type::LOCK) return false;
    if (item.cat & CAT_PUBLIC) return true;

    if (const ::tile_lock *lock = this->tile_lock_covering(pos))
    {
        if (lock->owner == user_id) return true;

        const int lock_index = tile_index_of(lock->pos);
        if (!valid_tile_index(lock_index, this->blocks.size())) return false;

        const ::block &lock_block = this->blocks[lock_index];
        const bool area_public = (lock_block.state[2] & S_PUBLIC) != 0;
        const bool access = std::ranges::find(lock->access, user_id) != lock->access.end();

        if (lock_block.fg == 4994/*builder's lock*/)
        {
            const bool is_placing_only = lock->builder_only;
            if (area_public && is_placing_only) return true;
            if (lock->restrict_admins) return access && is_placing_only;
            return access;
        }

        return access || area_public;
    }

    if (this->owner > 0)
    {
        if (this->is_public) return true;
        if (user_id == this->owner) return true;
        if (this->has_access(user_id, pos, 0)) return true;
        return false;
    }

    return true;
}

bool world::has_any_access(int user_id) const
{
    if (this->owner > 0)
    {
        if (this->owner == user_id) return true;
        if (std::ranges::find(this->access, user_id) != this->access.end()) return true;
    }

    for (const ::tile_lock &lock : this->tile_locks)
    {
        if (lock.owner == user_id) return true;
        if (std::ranges::find(lock.access, user_id) != lock.access.end()) return true;
    }
    return false;
}

bool world::has_other_locks(int user_id) const
{
    for (int index = 0; index < static_cast<int>(this->blocks.size()); ++index)
    {
        const short fg = this->blocks[index].fg;
        if (fg == 0) continue;

        const ::item &item = id_to_item(fg);
        if (item.type != type::LOCK) continue;

        int owner = 0;
        if (is_tile_lock(item.id))
        {
            if (const ::tile_lock *lock = this->tile_lock_at(::pos{index % 100, index / 100}))
                owner = lock->owner;
        }
        else owner = this->owner;

        if (owner != user_id) return true;
    }
    return false;
}

int world::world_lock_index() const
{
    for (int index = 0; index < static_cast<int>(this->blocks.size()); ++index)
    {
        const short fg = this->blocks[index].fg;
        if (fg == 0) continue;
        const ::item &item = id_to_item(fg);
        if (item.type == type::LOCK && !is_tile_lock(item.id)) return index;
    }
    return -1;
}

bool world::has_world_lock_block() const
{
    return this->world_lock_index() >= 0;
}

bool world::can_place_lock(int user_id, const ::pos &pos, int role) const
{
    if (role) return true;
    if (this->owner > 0 && this->owner != user_id) return false;
    if (const ::tile_lock *covering = this->tile_lock_covering(pos))
        if (covering->owner != user_id) return false;

    return this->can_place(user_id, pos, role);
}

bool world::can_place_world_lock(int user_id, const ::pos &pos, int role) const
{
    if (role) return true;
    if (this->world_lock_index() >= 0) return false;
    if (this->owner > 0 && this->owner != user_id) return false;
    if (this->has_other_locks(user_id)) return false;
    return this->can_place(user_id, pos, role);
}

bool world::has_pending_offer(int user_id) const
{
    if (std::ranges::find(this->access_offers, user_id) != this->access_offers.end()) return true;
    for (const ::tile_lock &lock : this->tile_locks)
        if (std::ranges::find(lock.offers, user_id) != lock.offers.end()) return true;
    return false;
}

bool world::accept_access_offers(int user_id)
{
    bool changed{};

    auto offer = std::ranges::find(this->access_offers, user_id);
    if (offer != this->access_offers.end())
    {
        this->access_offers.erase(offer);
        if (user_id != this->owner && std::ranges::find(this->access, user_id) == this->access.end())
            this->access.emplace_back(user_id);
        changed = true;
    }

    for (::tile_lock &lock : this->tile_locks)
    {
        offer = std::ranges::find(lock.offers, user_id);
        if (offer == lock.offers.end()) continue;

        lock.offers.erase(offer);
        if (user_id != lock.owner && std::ranges::find(lock.access, user_id) == lock.access.end())
            lock.access.emplace_back(user_id);
        changed = true;
    }
    return changed;
}

void world::remove_access_offers(int user_id)
{
    auto offer = std::ranges::find(this->access_offers, user_id);
    if (offer != this->access_offers.end()) this->access_offers.erase(offer);

    for (::tile_lock &lock : this->tile_locks)
    {
        offer = std::ranges::find(lock.offers, user_id);
        if (offer != lock.offers.end()) lock.offers.erase(offer);
    }
}

std::vector<int> world::clear_tile_lock_area(::tile_lock &lock)
{
    std::vector<int> cleared{};
    const int lock_index = tile_index_of(lock.pos);
    const int expected_map = (lock_index >= 0) ? lock_index + 1 : -1;

    for (int index : lock.tiles)
    {
        if (!valid_tile_index(index, this->blocks.size())) continue;
        if (!valid_tile_index(index, this->tile_lock_map.size())) continue;
        if (expected_map >= 0 && this->tile_lock_map[index] != expected_map) continue;

        this->tile_lock_map[index] = 0;
        clear_block_lock(this->blocks[index]);
        cleared.emplace_back(index);
    }
    lock.tiles.clear();
    return cleared;
}

bool world::apply_tile_lock(::tile_lock &lock, int item_id, std::vector<int> *cleared)
{
    std::vector<int> cleared_tiles = this->clear_tile_lock_area(lock);
    if (cleared) *cleared = std::move(cleared_tiles);

    if (this->tile_lock_map.size() != this->blocks.size())
        this->tile_lock_map.assign(this->blocks.size(), 0);

    const int lock_index = tile_index_of(lock.pos);
    const u_short max_tiles = tile_lock_capacity(item_id);
    if (lock_index < 0 || max_tiles == 0) return false;

    const int lock_x = lock.pos.x_int();
    const int lock_y = lock.pos.y_int();

    // @note the lock tile itself is never covered by its own lock area.
    if (valid_tile_index(lock_index, this->blocks.size()))
    {
        clear_block_lock(this->blocks[lock_index]);
        this->tile_lock_map[lock_index] = 0;
    }

    u_short locked_tiles = 0;
    for (int ranges = 1; locked_tiles < max_tiles; ++ranges)
    {
        bool found_block = false;

        while (locked_tiles < max_tiles)
        {
            int selected_x = -1;
            int selected_y = -1;
            int min_tile_dist = INT_MAX;

            // @note matches Nomikai: x ascending, then y ascending; strict '<' keeps the first tie.
            for (int tile_x = lock_x - ranges; tile_x <= lock_x + ranges; ++tile_x)
            {
                if (tile_x < 0 || tile_x >= 100) continue;

                for (int tile_y = lock_y - ranges; tile_y <= lock_y + ranges; ++tile_y)
                {
                    if (tile_y < 0 || tile_y >= 60) continue;

                    const int index = cord(tile_x, tile_y);
                    if (index >= static_cast<int>(this->blocks.size())) continue;
                    if (index == lock_index) continue;
                    if (this->tile_lock_map[index] != 0) continue;

                    const ::block &block = this->blocks[index];
                    const short base_id = (block.fg != 0) ? block.fg : block.bg;
                    const ::item &base_item = id_to_item(base_id);

                    if (lock.air_only && base_id != 0) continue;
                    if (base_item.type == type::MAIN_DOOR || base_item.type == type::LOCK || base_id == 8/*bedrock*/) continue;
                    if (lock.ignore_empty_air && base_id == 0) continue;

                    bool adjacent = false;
                    constexpr int dx[4]{1, 0, -1, 0};
                    constexpr int dy[4]{0, 1, 0, -1};
                    for (int d = 0; d < 4; ++d)
                    {
                        const int nx = tile_x + dx[d];
                        const int ny = tile_y + dy[d];
                        if (nx < 0 || nx >= 100 || ny < 0 || ny >= 60) continue;

                        const int neighbor = cord(nx, ny);
                        if (neighbor == lock_index || this->tile_lock_map[neighbor] == lock_index + 1)
                        {
                            adjacent = true;
                            break;
                        }
                    }
                    if (!adjacent) continue;

                    const int distance = std::abs(tile_x - lock_x) + std::abs(tile_y - lock_y);
                    if (distance >= min_tile_dist) continue;

                    min_tile_dist = distance;
                    selected_x = tile_x;
                    selected_y = tile_y;
                }
            }

            if (selected_x == -1 && selected_y == -1) break;

            found_block = true;
            const int selected_index = cord(selected_x, selected_y);
            if (this->tile_lock_map[selected_index] == 0)
            {
                this->tile_lock_map[selected_index] = lock_index + 1;
                set_block_lock(this->blocks[selected_index], lock_index);
                lock.tiles.emplace_back(selected_index);
            }

            ++locked_tiles;
        }

        // @note Nomikai returns without sending the lock area packet if a ring has no blocks.
        if (!found_block) return false;
    }

    return locked_tiles >= max_tiles;
}

bool world::remove_tile_lock(const ::pos &pos)
{
    const int x = pos.x_int();
    const int y = pos.y_int();
    auto it = std::ranges::find_if(this->tile_locks, [x, y](const ::tile_lock &lock) {
        return lock.pos.x_int() == x && lock.pos.y_int() == y;
    });
    if (it == this->tile_locks.end()) return false;

    this->clear_tile_lock_area(*it);
    this->tile_locks.erase(it);
    return true;
}

void world::clear_world_lock()
{
    this->owner = 0;
    this->access.clear();
    this->access_offers.clear();
    this->is_public = false;
    this->lock_state = 0;
    this->minimum_entry_level = 1;
    this->tempo = 100;
    this->world_timer = 0;
}

void world::refresh_tile_lock_map()
{
    this->tile_lock_map.assign(this->blocks.size(), 0);

    for (::block &block : this->blocks)
        clear_block_lock(block);

    for (::tile_lock &lock : this->tile_locks)
    {
        const int lock_index = tile_index_of(lock.pos);
        if (!valid_tile_index(lock_index, this->blocks.size())) continue;

        this->tile_lock_map[lock_index] = 0;
        clear_block_lock(this->blocks[lock_index]);

        for (int index : lock.tiles)
        {
            if (!valid_tile_index(index, this->blocks.size())) continue;
            if (index == lock_index) continue;
            this->tile_lock_map[index] = lock_index + 1;
            set_block_lock(this->blocks[index], lock_index);
        }
    }
}

::blob world::serialize()
{
    blob blob;
    blob.i16(0x00); // @todo my rgt world says: 19 00
    blob.i32(0x00); // @todo my rgt world says: 40 00 00 00
    blob.i16(this->name.length());
    for (char c : this->name) blob.u8(c);

    const int y = this->blocks.size() / 100;
    const int x = this->blocks.size() / y;
    blob.i32(x);
    blob.i32(y);
    blob.i16(this->blocks.size());

    /*@todo*/
    blob.i32(0x00);
    blob.i16(0x00);
    blob.u8(0x00);

    for (u_short i = 0; const ::block &block : this->blocks)
    {
        blob.push_back(block.to_packet_blob());

        if (block.fg != 0 || block.fg!=2||block.fg!=4||block.fg!=8||block.fg!=14) // @note so we can save time
        if (char type = get_type(id_to_item(block.fg)); type > '\x00')
        {
            blob.u8(type);

            const ::pos block_pos{i % x, i / x};
            if (type == '\x01'/*doors, portal*/)
            {
                if (block.fg == 6/*Main Door*/) this->spawn = block_pos.by_32(false);

                auto door = std::ranges::find(this->doors, block_pos, &::door::pos);
                if (door != this->doors.end())
                {
                    blob.push_back(door->to_blob());
                }
            }
            else if (type == '\x02'/*sign*/)
            {
                auto sign = std::ranges::find(this->signs, block_pos, &::sign::pos);
                if (sign != this->signs.end())
                {
                    blob.push_back(sign->to_blob());
                }
            }
            else if (type == '\x03'/*lock*/)
            {
                const bool is_world_lock = !is_tile_lock(block.fg);
                const ::tile_lock *tile_lock = (is_world_lock) ? nullptr : this->tile_lock_at(block_pos);
                if (is_world_lock) this->is_public = (block.state[2] & S_PUBLIC); // @note world lock carries the world's public flag.

                blob.u8((tile_lock) ? tile_lock->flags : (is_world_lock) ? this->lock_state : 0x00);
                blob.u32(static_cast<u_int>((tile_lock) ? tile_lock->owner : (is_world_lock) ? this->owner : 0));

                const std::vector<int> *access = (tile_lock) ? &tile_lock->access : (is_world_lock) ? &this->access : nullptr;
                blob.u32(static_cast<u_int>(access ? access->size() : 0));
                if (access) for (int user_id : *access) blob.u32(static_cast<u_int>(user_id));
            }
            else if (type == '\x04'/*seed*/)
            {
                auto tree = std::ranges::find(this->trees, block_pos, &::tree::pos);
                if (tree != this->trees.end())
                {
                    blob.push_back(tree->to_blob(true));
                }
            }
        }
        ++i;
    }
    /*@todo*/
    blob.i32(0x00);
    blob.i32(0x00);
    blob.i32(0x00);

    blob.i32(this->objects.size()); // @note number of drops
    blob.i32(this->last_object_uid);
    for (const ::object &object : this->objects) 
    {
        blob.push_back(object.to_blob());
    }
    return blob;
}

bool world::exists(const std::string& name)
{
    ::hStmt hStmt{ "SELECT 1 FROM world WHERE name = ? LIMIT 1" };

    MYSQL_BIND param = make_bind_in(name); // WHERE
    hStmt.bind_param(&param);
    hStmt.execute();

    return (!mysql_stmt_store_result(hStmt.pStmt) && mysql_stmt_num_rows(hStmt.pStmt) > 0);
}

template<typename T>
void world::mysql_insert(const std::string& column, const T& value)
{
    ::hStmt hStmt{ std::format("INSERT INTO world ({}) VALUES (?)", column).c_str() };

    MYSQL_BIND param = make_bind_in(value); // VALUES
    hStmt.bind_param(&param);
    hStmt.execute();
}
template void world::mysql_insert<signed>(const std::string&, const signed&);
template void world::mysql_insert<unsigned>(const std::string&, const unsigned&);
template void world::mysql_insert<float>(const std::string&, const float&);
template void world::mysql_insert<std::string>(const std::string&, const std::string&);
template void world::mysql_insert<::blob>(const std::string&, const ::blob&);

template<typename T>
void world::mysql_update(const std::string& column, const T& value)
{
    ::hStmt hStmt{ std::format("UPDATE world SET {} = ? WHERE name = ?", column).c_str() };

    MYSQL_BIND params[2] = {
        make_bind_in(value),      // SET
        make_bind_in(this->name) // WHERE
    };
    hStmt.bind_param(params);
    hStmt.execute();
}
template void world::mysql_update<signed>(const std::string&, const signed&);
template void world::mysql_update<unsigned>(const std::string&, const unsigned&);
template void world::mysql_update<float>(const std::string&, const float&);
template void world::mysql_update<std::string>(const std::string&, const std::string&);
template void world::mysql_update<::blob>(const std::string&, const ::blob&);

template<typename T>
T world::mysql_select(const std::string &column, const std::string &arg)
{
    T value{};
    ::hStmt hStmt{ std::format("SELECT {}({}) FROM world WHERE name = ? LIMIT 1", arg, column).c_str() };

    MYSQL_BIND param = make_bind_in(this->name); // WHERE
    hStmt.bind_param(&param);

    u_long length = 0;
    MYSQL_BIND result = make_bind_out(value);
    result.length = &length;
    mysql_stmt_bind_result(hStmt.pStmt, &result);

    hStmt.execute();
    hStmt.fetch();
    if constexpr (std::is_same_v<T, std::string>)
        value.resize(length);
    else if constexpr (std::is_same_v<T, ::blob>)
        value.resize(length);

    return value;
}

void world::mysql_select_all()
{
    this->name = this->mysql_select<std::string>("name");
    this->owner = this->mysql_select<int>("owner");
    this->weather_id = this->mysql_select<int>("weather");
    this->is_public = this->mysql_select<int>("is_public") != 0;
    this->lock_state = static_cast<u_char>(this->mysql_select<int>("lock_state"));
    this->minimum_entry_level = static_cast<u_int>(std::max(this->mysql_select<int>("minimum_entry_level"), 1));
    this->tempo = this->mysql_select<int>("tempo");
    if (this->tempo < 1) this->tempo = 100;
    this->world_timer = static_cast<u_int>(std::max(this->mysql_select<int>("world_timer"), 0));
    {
        ::blob blob = this->mysql_select<::blob>("access_list");
        decode_int_list(blob, this->access);
    }
    {
        ::blob blob = this->mysql_select<::blob>("access_offers");
        decode_int_list(blob, this->access_offers);
    }
    {
        ::blob blob = this->mysql_select<::blob>("blocks");

        this->blocks.resize(cord(0, 60));
        const int x = this->blocks.size() / 60;
        int pos{};
        for (u_short i = 0; ::block &block : this->blocks)
        {
            blob.read_i16(block.fg, pos);
            blob.read_i16(block.bg, pos);
            blob.read_u8(block.state[0], pos);
            blob.read_u8(block.state[1], pos);
            blob.read_u8(block.state[2], pos);
            blob.read_u8(block.state[3], pos);

            if (block.fg != 0 || block.fg!=2||block.fg!=4||block.fg!=8||block.fg!=14) // @note so we can save time
            if (char type = get_type(id_to_item(block.fg)); type > '\x00')
            {
                const ::pos block_pos{i % x, i / x};
                if (type == '\x01'/*doors, portal*/)
                {
                    ::door &door = this->doors.emplace_back("","","", block_pos);

                    short len{};
                    blob.read_i16(len, pos);
                    door.label.resize(len);
                    for (char &c : door.label) blob.read_u8((u_char&)c, pos);
                    pos++;// @note \0
                }
                else if (type == '\x02'/*sign*/)
                {
                    ::sign &sign = this->signs.emplace_back("", block_pos);

                    short len{};
                    blob.read_i16(len, pos);
                    sign.label.resize(len);
                    for (char &c : sign.label) blob.read_u8((u_char&)c, pos);
                    blob.read_u32(sign.idk, pos);
                }
                else if (type == '\x04'/*seed*/)
                {
                    ::tree &tree = this->trees.emplace_back(0, 0, block_pos);

                    blob.read_u32(tree.tick, pos);
                    blob.read_u8(tree.fruit, pos);
                }
            }
            ++i;
        }
    } // @note delete blob, i
    {
        ::blob blob = this->mysql_select<::blob>("tile_locks");
        decode_tile_locks(blob, this->tile_locks);
        this->refresh_tile_lock_map();

        const int lock_index = this->world_lock_index();
        if (lock_index >= 0)
        {
            if (this->is_public) this->blocks[lock_index].state[2] |= S_PUBLIC;
            else this->blocks[lock_index].state[2] &= ~S_PUBLIC;
        }
    }
    {
        ::blob blob = this->mysql_select<::blob>("objects"); // @note ::blob is cut to the real length, std::vector<u_char> stays at the full buffer size
        
        int pos{};

        blob.read_u32(this->last_object_uid, pos); // @todo real gt has this as 8 bits not just 4.
        objects.resize(blob.size() >= sizeof(u_int) ? (blob.size() - sizeof(u_int)) / 16 : 0); // @note count from the saved data, not the last drop uid
        for (::object &object : this->objects)
        {
            blob.read_u16(object.id, pos);
            blob.read_f32(object.pos.x, pos);
            blob.read_f32(object.pos.y, pos);
            blob.read_u16(object.count, pos);
            blob.read_u32(object.uid, pos);
        }
    } // @note delete blob, pos
}

world::world(const std::string &name) : name(name)/*DEFAULT*/
{
    if (this->exists(this->name)) 
    {
        this->mysql_select_all();
    }
    else 
    {
        this->mysql_insert("name", this->name); // @note DEFAULT
        generate_world(*this);
        this->dirty = true;
    }
}
void world::save()
{
    if (this->name.empty() || this->blocks.empty()) return;

    this->mysql_update("owner", this->owner);
    this->mysql_update("weather", this->weather_id);
    this->mysql_update("is_public", static_cast<int>(this->is_public));
    this->mysql_update("lock_state", static_cast<int>(this->lock_state));
    this->mysql_update("minimum_entry_level", static_cast<int>(this->minimum_entry_level));
    this->mysql_update("tempo", this->tempo);
    this->mysql_update("world_timer", static_cast<int>(this->world_timer));
    this->mysql_update("access_list", encode_int_list(this->access));
    this->mysql_update("access_offers", encode_int_list(this->access_offers));
    this->mysql_update("tile_locks", encode_tile_locks(this->tile_locks));
    {
        ::blob blob;

        const int x = this->blocks.size() / 60;
        for (u_short i = 0; const ::block &block : this->blocks)
        {
            blob.push_back(block.to_blob());

            if (block.fg != 0) // @note so we can save time
            if (u_char type = get_type(id_to_item(block.fg)); type > 0x00)
            {
                const ::pos block_pos{i % x, i / x};
                if (type == '\x01'/*doors, portal*/)
                {
                    auto door = std::ranges::find(this->doors, block_pos, &::door::pos);
                    if (door != this->doors.end())
                    {
                        blob.push_back(door->to_blob());
                    }
                }
                else if (type == '\x02'/*sign*/)
                {
                    auto sign = std::ranges::find(this->signs, block_pos, &::sign::pos);
                    if (sign != this->signs.end())
                    {
                        blob.push_back(sign->to_blob());
                    }
                }
                else if (type == '\x04'/*seed*/)
                {
                    auto tree = std::ranges::find(this->trees, block_pos, &::tree::pos);
                    if (tree != this->trees.end())
                    {
                        blob.push_back(tree->to_blob());
                    }
                }
            }
            ++i;
        }
        this->mysql_update("blocks", blob);
    }
    {
        ::blob blob{};

        blob.i32(this->last_object_uid); // @todo add the other 4 bits like real growtopia
        for (::object &object : this->objects)
        {
            blob.push_back(object.to_blob());
        }
        this->mysql_update("objects", blob);
    }
    this->dirty = false;
}

world::~world()
{
    this->save();
}

std::vector<world> worlds;

void autosave_dirty_state(bool force)
{
    for (::world &w : worlds)
    {
        if (force || w.dirty) w.save();
    }
    peers("", PeerSearch::EVERYONE, [force](ENetPeer *p)
    {
        ::peer *pPeer = static_cast<::peer*>(p->data);
        if (pPeer && pPeer->logged_in && !pPeer->displaced && !pPeer->growid.empty() && (force || pPeer->dirty))
            pPeer->mysql_update_all();
    });
}

void send_gameMessage(ENetPeer *peer, ::gameMessage gameMessage) 
{
    send_data(*peer, compressMessage(gameMessage));
}

void send_data(ENetPeer &peer, const ::blob &blob)
{
    ENetPacket *packet = enet_packet_create(blob.data().data(), blob.size(), ENET_PACKET_FLAG_RELIABLE);
    if (packet == nullptr) return;

    if (enet_peer_send(&peer, 0, packet)) enet_packet_destroy(packet);
}

void send_gamePacket(ENetPeer &peer, ::gamePacket &gamePacket) 
{
    ::peer *pPeer = static_cast<::peer*>(peer.data);

    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&](ENetPeer *peer) 
    {
        send_data(*peer, compress_state(gamePacket));
    });
}

void tile_apply_damage(ENetEvent &event, ::gamePacket gamePacket, block &block, u_int value)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    (block.fg == 0) ? ++block.hits[1] : ++block.hits[0];
    gamePacket.type = (value << 24) | 0x000008; // @note 0x{}000008
    gamePacket.id = 6; // @note idk exactly
    gamePacket.netid = pPeer->netid;
	send_gamePacket(*event.peer, gamePacket);
}

u_short modify_item_inventory(ENetEvent &event, ::slot slot)
{   
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    ::gamePacket gamePacket{.id = slot.id};
    if (slot.count < 0) gamePacket.type = (slot.count*-1 << 16) | 0x000d; // @noote 0x00{}000d
    else                gamePacket.type = (slot.count    << 24) | 0x000d; // @noote 0x{}00000d
    send_data(*event.peer, compress_state(gamePacket)); // @note only the player whose backpack changes

    return pPeer->emplace(::slot(slot.id, slot.count));
}

void item_change_object(ENetEvent &event, ::gamePacket gamePacket) 
{
    gamePacket.type = 0x0e; // @note PACKET_ITEM_CHANGE_OBJECT

    send_gamePacket(*event.peer, gamePacket);
}

void merge_object(ENetEvent &event, ::slot slot, const ::pos &pos, ::world &world)
{
    add_object(event, slot, pos, world);
}

void remove_object(ENetEvent& event, signed uid)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world != worlds.end()) world->dirty = true;

    item_change_object(event, ::gamePacket{
        .netid = pPeer->netid,
        .uid   = (int)0xffffffff,
        .id    = uid
    });
}

int add_object(ENetEvent& event, ::slot slot, const ::pos& pos, ::world &world)
{
    if (slot.count <= 0) return 0;

    if (slot.id == 112/*gem*/)
    {
        const ::pos tile_pos = pos.by_32(true);
        std::vector<u_int> merge_uids{};
        std::vector<u_short> existing_counts{};
        int total = slot.count;

        for (const ::object &object : world.objects)
        {
            if (object.id != 112 || object.count >= 100 || object.pos.by_32(true) != tile_pos) continue;
            merge_uids.emplace_back(object.uid);
            existing_counts.emplace_back(object.count);
            total += object.count;
        }

        const std::vector<u_short> pieces = decompose_gems(total);
        const std::vector<u_short> incoming = decompose_gems(slot.count);
        std::vector<u_short> combined = existing_counts;
        combined.insert(combined.end(), incoming.begin(), incoming.end());
        std::ranges::sort(combined, std::greater<>{});

        const ::pos base_pos = tile_pos.by_32(false);
        int last_uid = 0;

        if (combined == pieces)
        {
            if (world.objects.size() + incoming.size() > MAX_WORLD_OBJECTS) return 0;
            for (u_short value : incoming)
            {
                const ::pos drop_pos{ base_pos.x + RandomRange(0, 16), base_pos.y + RandomRange(0, 16) };
                ::object &it = world.objects.emplace_back(::object(112, value, drop_pos, ++world.last_object_uid));
                last_uid = it.uid;
                world.dirty = true;

                item_change_object(event, ::gamePacket{
                    .netid = (int)0xffffffff,
                    .uid   = (int)it.uid,
                    .count = (float)it.count,
                    .id    = it.id,
                    .pos   = it.pos
                });
            }
            return last_uid;
        }

        if (world.objects.size() - merge_uids.size() + pieces.size() > MAX_WORLD_OBJECTS) return 0;
        for (u_int uid : merge_uids)
        {
            item_change_object(event, ::gamePacket{
                .netid = (int)0xfffffffe,
                .uid   = (int)0xffffffff,
                .id    = (int)uid
            });
        }
        std::erase_if(world.objects, [&merge_uids](const ::object &object) {
            return std::ranges::find(merge_uids, object.uid) != merge_uids.end();
        });

        for (u_short value : pieces)
        {
            const ::pos drop_pos{ base_pos.x + RandomRange(0, 16), base_pos.y + RandomRange(0, 16) };
            ::object &it = world.objects.emplace_back(::object(112, value, drop_pos, ++world.last_object_uid));
            last_uid = it.uid;
            world.dirty = true;

            item_change_object(event, ::gamePacket{
                .netid = (int)0xffffffff,
                .uid   = (int)it.uid,
                .count = (float)it.count,
                .id    = it.id,
                .pos   = it.pos
            });
        }
        return last_uid;
    }

    const ::pos tile_pos = pos.by_32(true);
    int remaining = slot.count;
    int last_uid = 0;

    for (::object &object : world.objects)
    {
        if (remaining <= 0) break;
        if (object.id != slot.id || object.count >= 200 || object.pos.by_32(true) != tile_pos) continue;

        const int add = std::min<int>(remaining, 200 - object.count);
        object.count += static_cast<u_short>(add);
        remaining -= add;
        last_uid = static_cast<int>(object.uid);
        world.dirty = true;

        item_change_object(event, ::gamePacket{
            .netid = (int)0xfffffffd,
            .uid   = (int)object.uid,
            .count = static_cast<float>(object.count),
            .id    = object.id,
            .pos   = object.pos
        });
    }

    while (remaining > 0)
    {
        if (world.objects.size() >= MAX_WORLD_OBJECTS) return 0;

        const int chunk = std::min<int>(remaining, 200);
        ::object &it = world.objects.emplace_back(::object(slot.id, static_cast<u_short>(chunk), pos, ++world.last_object_uid));
        remaining -= chunk;
        last_uid = static_cast<int>(it.uid);
        world.dirty = true;

        item_change_object(event, ::gamePacket{
            .netid = (int)0xffffffff,
            .uid   = (int)it.uid,
            .count = static_cast<float>(it.count),
            .id    = it.id,
            .pos   = pos
        });
    }
    return last_uid;
}

void add_drop(ENetEvent &event, ::slot im, ::pos pos, ::world &world) // @todo
{
    add_object(event, im, ::pos{
        pos.x + RandomRange(0, 16),
        pos.y + RandomRange(0, 16)
    }, world);
}

namespace
{
    ::blob tile_update_blob(::world &world, gamePacket gamePacket, ::block &block)
    {
        gamePacket.type = 05; // @note PACKET_SEND_TILE_UPDATE_DATA
        gamePacket.state = (int)gamePacketState::EXTENDED;
        ::blob blob = compress_state(gamePacket);

        blob.push_back(block.to_packet_blob());

        const ::item &item = id_to_item(block.fg);
        blob.u8(get_type(item));
        switch (item.type)
        {
            case type::DOOR:
            {
                auto door = std::ranges::find(world.doors, gamePacket.punch, &::door::pos);
                if (door != world.doors.end())
                {
                    blob.push_back(door->to_blob());
                }
                break;
            }
            case type::SIGN:
            {
                auto sign = std::ranges::find(world.signs, gamePacket.punch, &::sign::pos);
                if (sign != world.signs.end())
                {
                    blob.push_back(sign->to_blob());
                }
                break;
            }
            case type::LOCK:
            {
                const bool is_world_lock = !is_tile_lock(block.fg);
                const ::tile_lock *tile_lock = (is_world_lock) ? nullptr : world.tile_lock_at(gamePacket.punch);
                if (!is_world_lock)
                {
                    blob.u8((tile_lock) ? tile_lock->flags : 0x00);
                    blob.u32(static_cast<u_int>((tile_lock) ? tile_lock->owner : 0));
                    const std::size_t count = (tile_lock) ? tile_lock->access.size() : 0;
                    blob.u32(static_cast<u_int>(count));
                    if (tile_lock) for (int user_id : tile_lock->access) blob.u32(static_cast<u_int>(user_id));
                }
                else
                {
                    world.is_public = (block.state[2] & S_PUBLIC);

                    blob.u8(world.lock_state);
                    blob.u32(static_cast<u_int>(world.owner));
                    blob.u32(static_cast<u_int>(world.access.size()));
                    for (int user_id : world.access) blob.u32(static_cast<u_int>(user_id));
                }
                break;
            }
            case type::SEED:
            {
                auto tree = std::ranges::find(world.trees, gamePacket.punch, &::tree::pos);
                if (tree != world.trees.end())
                {
                    blob.push_back(tree->to_blob(true));
                }
                break;
            }
        }
        return blob;
    }
}

void send_tile_update(ENetEvent &event, ::gamePacket gamePacket, ::block &block, ::world &world) 
{
    world.dirty = true;
    ::blob blob = tile_update_blob(world, gamePacket, block);

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&blob](ENetPeer *peer) 
    {
        send_data(*peer, blob);
    });
}

void broadcast_tile_update(::world &world, ::gamePacket gamePacket, ::block &block)
{
    world.dirty = true;
    ::blob blob = tile_update_blob(world, gamePacket, block);
    peers(world.name, PeerSearch::WORLD, [&blob](ENetPeer *peer)
    {
        send_data(*peer, blob);
    });
}

void send_lock_packet(ENetPeer *peer, int owner, int item_id, const ::pos &pos, const std::vector<int> &tiles)
{
    if (!peer) return;

    std::vector<int> valid{};
    for (int index : tiles)
        if (index >= 0 && index < cord(0, 60)) valid.emplace_back(index);

    ::gamePacket packet{
        .type = 0x0f, // @note PACKET_SEND_LOCK
        .netid = owner,
        .uid = static_cast<int>(valid.size()),
        .state = (int)gamePacketState::EXTENDED,
        .id = item_id,
        .punch = pos,
        .size = static_cast<u_int>(valid.size() * 2)
    };
    ::blob blob = compress_state(packet);

    for (int index : valid)
    {
        blob.u8(static_cast<u_char>(index & 0xff));
        blob.u8(static_cast<u_char>((index >> 8) & 0xff));
    }
    send_data(*peer, blob);
}

void broadcast_lock_packet(const ::world &world, int owner, int item_id, const ::pos &pos, const std::vector<int> &tiles)
{
    peers(world.name, PeerSearch::WORLD, [&](ENetPeer *peer)
    {
        send_lock_packet(peer, owner, item_id, pos, tiles);
    });
}

void send_particle_effect(ENetEvent &event, const ::pos& pos, ::pos speed, int id, float offset)
{
    ::gamePacket gamePacket{
        .type = 0x11, // @note PACKET_SEND_PARTICLE_EFFECT
        .particle_effect = id,
        .id = id,
        .pos = pos,
        .speed = speed,
        .idk = offset
    };
    send_gamePacket(*event.peer, gamePacket);
}

void remove_fire(ENetEvent &event, gamePacket gamePacket, ::block &block, ::world &world)
{
    send_particle_effect(event, gamePacket.punch.by_32(), {0x00, 0x95});

    block.state[3] &= ~S_FIRE;
    send_tile_update(event, gamePacket, block, world);

    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (++pPeer->fires_removed % 100 == 0) 
    {
        on::ConsoleMessage(event.peer, "`oI'm so good at fighting fires, I rescused this `2Highly Combustible Box``!");
        modify_item_inventory(event, {3090/*Combustible Box*/, 1});
    }
    pPeer->add_xp(event, 1);
}

void fireworks(ENetEvent &event, const ::pos &pos)
{
    int type  [3]{ RandomRange(0x25, 0x28), RandomRange(0x25, 0x28), RandomRange(0x25, 0x28) };
    int offset[3]{ RandomRange(260, 2200), RandomRange(260, 2200), RandomRange(260, 2200) };

    send_particle_effect(event, pos, {0xb3, type[0]}, 0xc8*0, offset[0]);
    send_particle_effect(event, pos, {0xbe, type[1]}, 0xc8*1, offset[1]);
    send_particle_effect(event, pos, {0x7c, type[2]}, 0xc8*2, offset[2]);
}

void generate_world(::world &world)
{
    u_short main_door = RandomRange(2, cord(0, 60) / 100 - 4);
    std::vector<::block> blocks(cord(0, 60), ::block{0, 0});
    const int x = blocks.size() / 60;
    
    for (int i = 0ull; i < blocks.size(); ++i)
    {
        ::block &block = blocks[i];
        if (i >= cord(0, 37))
        {
            block.bg = 14; // @note cave background
            if (i >= cord(0, 38) && i < cord(0, 50) /* (above) lava level */ && RandomRange(0, 38) <= 1) block.fg = 10; // rock
            else if (i > cord(0, 50) && i < cord(0, 54) /* (above) bedrock level */ && RandomRange(0, 8) < 3) block.fg = 4; // lava
            else block.fg = (i >= cord(0, 54)) ? 8 : 2;
        }
        if (i == cord(main_door, 36))
        {
            block.fg = 6;
            world.doors.emplace_back(::door("EXIT","","", ::pos(i % x, i / x))); // @todo seems a bit hardcoded.
        }
        else if (i == cord(main_door, 37)) block.fg = 8; // @note bedrock (below main door)
    }
    world.blocks = std::move(blocks);
}

bool door_mover(::world &world, const ::pos &pos)
{
    std::vector<::block> &blocks = world.blocks;

    if (blocks[cord(pos.x, pos.y)].fg != 0 ||
        blocks[cord(pos.x, (pos.y + 1))].fg != 0) return false;

    for (std::size_t i = 0ull; i < blocks.size(); ++i)
    {
        if (blocks[i].fg == 6/*Main Door*/)
        {
            blocks[i].fg = 0; // @note remove main door
            blocks[cord(i % 100, (i / 100 + 1))].fg = 0; // @note remove bedrock below
            break;
        }
    }
    blocks[cord(pos.x, pos.y)].fg = 6;
    blocks[cord(pos.x, (pos.y + 1))].fg = 8;
    return true;
}

void blast::thermonuclear(::world &world)
{
    for (::block &block : world.blocks)
    {
        if (block.fg == 6/*main door*/ || block.fg == 8/*bedrock*/) continue;

        block.reset();
    }
}
