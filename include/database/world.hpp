#pragma once

enum wstate3 : u_char
{
    S_RIGHT   = 0x00,
    S_TILE_LOCKED = 0x02,
    S_LOCKED  = 0x10,
    S_LEFT    = 0x20,
    S_SPLICED = 0x1d, // @todo understand the percise flags.
    S_TOGGLE  = 0x40,
    S_PUBLIC  = 0x80
};

/* locks that only occupy a number of tiles, and not the whole world. */
#define is_tile_lock(id) (id == 202/*small*/ || id == 204/*big*/ || id == 206/*huge*/ || id == 4994/*builder*/)

enum wstate4 : u_char
{
    S_WATER =    0x04,
    S_GLUE =     0x08,
    S_FIRE =     0x10,
    /* paint buckets */
    S_RED =      0x20,
    S_GREEN =    0x40,
    S_YELLOW =   S_RED | S_GREEN,
    S_BLUE =     0x80,
    S_AQUA =     S_GREEN | S_BLUE,
    S_PURPLE =   S_RED | S_BLUE,
    S_CHARCOAL = S_RED | S_GREEN | S_BLUE,
    S_VANISH =   S_RED | S_YELLOW | S_GREEN | S_AQUA | S_BLUE | S_PURPLE | S_CHARCOAL
};

enum lock_state : u_char
{
    AREA_LOCK = 0x01,
    DISABLE_MUSIC = 0x10,
    DISABLE_MUSIC_RENDER = 0x20,
    IGNORE_EMPTY_AIR = 0x20,
    ONLY_BUILDING = 0x40,
    RESTRICT_ADMINS = 0x80,
    RAINBOWS = 0x80
};

char get_type(const ::item &item);

#include "database.hpp"

struct block 
{
    block(short _fg = 0, short _bg = 0) : 
        fg(_fg), bg(_bg), state(0, 0, 0, 0) {}
    
    short fg{0}, bg{0};
    u_char state[4];

    u_char hits[2] = {0, 0}; // @note fg, bg

    void reset();

    ::blob to_blob() const;
    ::blob to_packet_blob() const;
};
#define cord(x,y) (y * 100 + x)

struct door 
{
    door(std::string _label, std::string _dest, std::string _id, ::pos _pos) : 
        label(_label), dest(_dest), id(_id), pos(_pos) {}

    std::string label{};
    std::string dest{};
    std::string id{};

    ::pos pos{};

    ::blob to_blob() const;
};

struct sign 
{
    sign(std::string _label, ::pos _pos) : 
        label(_label), pos(_pos) {}

    std::string label{};
    u_int idk{0xffffffff}; // @note unsigned bool. 0xffffffff = false and 1 = true.

    ::pos pos{};

    ::blob to_blob() const;
};

struct tree
{
    tree(u_int _tick, u_char _fruit, ::pos _pos) : 
        tick(_tick), fruit(_fruit), pos(_pos) {}

    /* @note MAP data */
    u_int tick{}; // @note last modified in seconds
    u_char fruit{};

    ::pos pos{};

    ::blob to_blob(bool seconds = false) const;
};

struct display
{
    display(u_int _id, ::pos _pos) : 
        id(_id), pos(_pos) {}

    u_int id{};
    ::pos pos{};
};

struct random_block
{
    random_block(u_char _value, ::pos _pos) : 
        value(_value), pos(_pos) {}

    u_char value{};
    ::pos pos{};
};

struct object 
{
    object(u_short _id = 0, u_short _count = 0, ::pos _pos = {0, 0}, u_int _uid = 0) : 
        id(_id), count(_count), pos(_pos), uid(_uid) {}
    u_short id{};
    u_short count{};
    ::pos pos{};

    u_int uid{};

    ::blob to_blob() const;
};

struct tile_lock
{
    tile_lock(::pos _pos = {0, 0}, int _owner = 0) :
        pos(_pos), owner(_owner) {}

    ::pos pos{};
    int owner{};

    std::vector<int> access{};  // @note {user_id} accounts with access
    std::vector<int> offers{};  // @note {user_id} accounts with a pending offer
    std::vector<int> tiles{};   // @note block indices covered by this lock

    u_char flags{};
    bool ignore_empty_air{};
    bool air_only{};
    bool builder_only{};
    bool restrict_admins{};
    u_int entry_level{1};
    u_int world_timer{};
};

struct vending
{
    ::pos pos{};
    int owner_id{};
    u_int item_id{};
    int count{};
    int price{};  // @note >0: WLs per item, <0: items per WL, 0: disabled
    int earned{}; // @note accumulated WLs
};

class world 
{
public:
    world(const std::string &name = "");/*DEFAULT*/
    ~world();

    bool exists(const std::string& name);

    template<typename T>
    void mysql_insert(const std::string& column, const T& value);

    template<typename T>
    void mysql_update(const std::string& column, const T& value);

    template<typename T>
    T    mysql_select(const std::string &column, const std::string &arg = "");
    void mysql_select_all();

    std::string name{};

    int owner{ 00 }; // @note owner of world using peer's user id.
    std::vector<int> access{}; // @note {user_id} @credit https://www.growtopiagame.com/forums/member/440629-yeldyt
    std::vector<int> access_offers{}; // @note {user_id} pending offers for the world lock

    bool is_public{}; // @note checks if world is public to break/place
    u_char lock_state{0x00}; // @note uses lock_state::
    u_int minimum_entry_level{1}; // @note minimal level required to enter a world
    int tempo{100}; // @note music BPM
    u_int world_timer{0}; // @note world timer in minutes

    u_char visitors{}; // @note the current number of peers in a world, excluding invisable peers
    u_char netid_counter{}; // @note a number that only increases, this value resets during ~world()

    std::vector<::block> blocks; // @note all blocks, size of 1D meaning (6000) instead of 2D (100, 60)
    std::vector<::tile_lock> tile_locks{}; // @note range locks (small/big/huge/builder)
    std::vector<int> tile_lock_map{}; // @note tile index -> lock tile index + 1 (0 = not area-locked)
    u_int last_object_uid{0};
    std::vector<::object> objects{};
    std::vector<::door> doors{};
    std::vector<::random_block> random_blocks{};
    std::vector<::sign> signs{};
    std::vector<::tree> trees{};
    std::vector<::vending> vendings{};

    ::pos spawn{}; // @note position of main door
    ::pos weather{};
    int weather_id{0};
    bool dirty{false};

    ::tile_lock *tile_lock_at(const ::pos &pos);
    const ::tile_lock *tile_lock_at(const ::pos &pos) const;
    ::vending *vending_at(const ::pos &pos);
    const ::vending *vending_at(const ::pos &pos) const;
    ::tile_lock *tile_lock_covering(const ::pos &pos);
    const ::tile_lock *tile_lock_covering(const ::pos &pos) const;
    bool is_locked_tile(const ::pos &pos) const;
    int  tile_owner_id(const ::pos &pos) const;
    bool tile_is_public(const ::pos &pos) const;
    void mark_block_locked(const ::pos &pos, ::block &block) const;
    bool has_access(int user_id, const ::pos &pos, int role = 0) const;
    bool can_break(int user_id, const ::pos &pos, int role = 0) const;
    bool can_place(int user_id, const ::pos &pos, int role = 0) const;
    bool has_any_access(int user_id) const;
    bool has_other_locks(int user_id) const;
    bool can_place_lock(int user_id, const ::pos &pos, int role = 0) const;
    bool can_place_world_lock(int user_id, const ::pos &pos, int role = 0) const;
    bool has_world_lock_block() const;
    int  world_lock_index() const;

    bool has_pending_offer(int user_id) const;
    bool accept_access_offers(int user_id);
    void remove_access_offers(int user_id);

    bool apply_tile_lock(::tile_lock &lock, int item_id, std::vector<int> *cleared = nullptr);
    std::vector<int> clear_tile_lock_area(::tile_lock &lock);
    bool remove_tile_lock(const ::pos &pos);
    void clear_world_lock();
    void refresh_tile_lock_map();

    void save();

    ::blob serialize();
};
extern std::vector<world> worlds;
inline constexpr std::size_t MAX_WORLD_OBJECTS = 400;

extern void autosave_dirty_state(bool force = false);

extern void send_lock_packet(ENetPeer *peer, int owner, int item_id, const ::pos &pos, const std::vector<int> &tiles);
extern void broadcast_lock_packet(const ::world &world, int owner, int item_id, const ::pos &pos, const std::vector<int> &tiles);

extern void send_gameMessage(ENetPeer *peer, ::gameMessage gameMessage) ;

extern void send_data(ENetPeer &peer, const ::blob &blob);

extern void send_gamePacket(ENetPeer &peer, gamePacket &gamePacket);

extern void tile_apply_damage(ENetEvent &event, gamePacket gamePacket, block &block, u_int value);

/*
* @brief set slot::count to nagative value if you want to remove an amount. 
* @return the remaining amount if exeeds 200. e.g. emplace(slot{0, 201}) returns 1.
*/
extern u_short modify_item_inventory(ENetEvent &event, ::slot slot);

extern void item_change_object(ENetEvent& event, ::gamePacket gamePacket);

extern void merge_object(ENetEvent& event, ::slot slot, const ::pos &pos, ::world &world);
extern void remove_object(ENetEvent& event, signed uid);
extern int  add_object(ENetEvent& event, ::slot slot, const ::pos &pos, ::world &world);

extern void add_drop(ENetEvent &event, ::slot im, ::pos pos, ::world &world);

extern void send_tile_update(ENetEvent &event, gamePacket s, ::block &b, ::world &world);
extern void broadcast_tile_update(::world &world, gamePacket s, ::block &b);

/*
* @param speed actually just the particle color & visual, not the speed.
* @param id seems to be a 0xc8 multiplier for multiple particles. unsure.
*/
extern void send_particle_effect(ENetEvent &event, const ::pos &pos, ::pos speed, int id = 0xc8*0, float offset = 0.0f);

extern void remove_fire(ENetEvent &event, gamePacket gamePacket, ::block &block, ::world& world);

extern void fireworks(ENetEvent &event, const ::pos &pos);

extern void generate_world(::world &world);

extern bool door_mover(::world &world, const ::pos &pos);

namespace blast
{
    extern void thermonuclear(::world &world);
}
