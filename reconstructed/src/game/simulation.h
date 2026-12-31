#pragma once

#include "asset/string_table.h"
#include "asset/template_loader.h"
#include "game/pathfinding.h"
#include "game/terrain.h"
#include "io/banished_save.h"
#include "io/mod_manager.h"
#include "io/virtual_fs.h"
#include "math/math3d.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bani::game {

enum class BuildingType : uint8_t {
    WoodHouse = 0,
    StorageBarn = 1,
    CutterYard = 2,
    GathererShelter = 3,
    ForesterLodge = 4,
    Well = 5,
    Chapel = 6,
    Blacksmith = 7,
    FishermansDock = 8,
    DirtRoad = 9,
    Tailor = 10,
    CropField = 11,
    SchoolHouse = 12,
    Herbalist = 13,
    Hospital = 14,
    Pasture = 15,
    TradingPost = 16,
    StoneHouse = 17,
    Hostel = 18,
    Market = 19,
    TownHall = 20,
    HunterLodge = 21,
    Tavern = 22,
    IronMine = 23,
    Quarry = 24,
    Cemetery = 25,
    Orchard = 26,
    StorageYard = 27,
    StoneRoad = 28,
    WoodBridge = 29,
    StorageCart = 30,
    Tunnel = 31,
    CustomMod = 32,
    Count = 33,
};

enum class HarvestFilter : uint8_t {
    All = 0,
    TreesOnly = 1,
    StoneOnly = 2,
    IronOnly = 3,
    RoadsOnly = 4,
    Cancel = 5,
    Priority = 6,
};

enum class MerchantType : uint8_t {
    GeneralGoods = 0,
    Resource = 1,
    Food = 2,
    Seed = 3,
    Livestock = 4,
};

struct BuildingSpec {
    BuildingType type = BuildingType::WoodHouse;
    const char* name = "";
    const char* template_name = "";
    const char* mesh_complete = "";
    const char* mesh_build = "";
    const char* mesh_build2 = "";
    int footprint_w = 4;
    int footprint_h = 4;
    int cost_logs = 0;
    int cost_stone = 0;
    int cost_iron = 0;
    float work_required = 10.0f;
    int housing_capacity = 0;
    int max_workers = 0;
};

struct Resources {
    int logs = 60;
    int stone = 30;
    int iron = 20;
    int coal = 0;
    int firewood = 60;
    int food = 600;
    int food_protein = 150;
    int food_grain = 150;
    int food_vegetable = 150;
    int food_fruit = 150;
    int tools = 25;
    int iron_tools = 25;
    int steel_tools = 0;
    int coats = 25;
    int leather_coats = 15;
    int wool_coats = 10;
    int warm_coats = 0;
    int herbs = 10;
    int wool = 10;
    int leather = 10;
    int ale = 0;
};

struct ResourceLimits {
    int logs = 500;
    int stone = 300;
    int iron = 200;
    int coal = 200;
    int firewood = 400;
    int food = 3000;
    int tools = 100;
    int coats = 100;
    int herbs = 100;
    int ale = 100;
    int textiles = 200;
};

// Phase 22: Full Itemized Resource Catalog (matches TownHall -> Inventory, StorageBarn, Market, TradingPost)
enum class ItemId : uint8_t {
    Log = 0, Stone, Iron, Coal, Firewood, Herbs, Ale, Leather, Wool,
    IronTool, SteelTool, HideCoat, WoolCoat, WarmCoat,
    // Protein (14..19)
    Beef, Venison, Chicken, Mutton, Eggs, Fish,
    // Grain (20..21)
    Wheat, Corn,
    // Vegetable (22..30)
    Bean, Cabbage, Pepper, Potato, Pumpkin, Squash, Mushroom, Onions, Roots,
    // Fruit / Nuts (31..39)
    Berries, Apple, Cherry, Chestnut, Peach, Pear, Pecan, Plum, Walnut,
    Count
};

// 11 Production categories matching TownHall -> Production (Capturar3.PNG)
enum class ResourceCategory : uint8_t {
    Logs = 0, Stone = 1, Iron = 2, Fuel = 3, Tools = 4, Food = 5,
    Herbs = 6, Clothes = 7, Alcohol = 8, Coal = 9, Textiles = 10,
    Count = 11
};

struct ItemInfo {
    ItemId id = ItemId::Log;
    const char* name = "";
    const char* icon_sprite = "";
    int trade_value = 1;
    ResourceCategory category = ResourceCategory::Logs;
    int8_t food_group = -1; // -1=non-food, 0=protein, 1=grain, 2=veg, 3=fruit
    bool stockpile_item = false;
};

enum class AutoPurchaseMode : uint8_t { Never = 0, OnArrive = 1, OnLeave = 2 };
enum class OrderFrequency : uint8_t { Never = 0, Once = 1, EveryVisit = 2 };

struct AutoPurchaseRule {
    ResourceCategory category = ResourceCategory::Logs;
    int desired_count = 0;
};

struct NewGameSettings {
    std::string town_name = "AldeiaNova";
    uint32_t seed = 2026u;
    int map_size = 96;  // 96 (Quick), 256 (Small), 384 (Medium), 512 (Large)
    TerrainStyle terrain_style = TerrainStyle::Valleys;
    int climate = 1;    // 0 = Mild (0.1), 1 = Fair (0.4), 2 = Harsh (0.6)
    int difficulty = 1; // 0 = Easy, 1 = Medium, 2 = Hard
    bool disasters = true;
};

struct HistorySample {
    int year = 1;
    int population = 0;
    int adults = 0;
    int students = 0;
    int children = 0;
    int food = 0;
    int logs = 0;
    int firewood = 0;
    int stone = 0;
    int iron = 0;
    int tools = 0;
    int coats = 0;
    std::array<int, static_cast<size_t>(ResourceCategory::Count)> stock{};
    std::array<int, static_cast<size_t>(ResourceCategory::Count)> used{};
    std::array<int, static_cast<size_t>(ResourceCategory::Count)> produced{};
    int avg_health = 100;
    int avg_happiness = 85;
};

struct YearlyFlow {
    int food_produced = 0;
    int food_used = 0;
    int logs_produced = 0;
    int logs_used = 0;
    int firewood_produced = 0;
    int firewood_used = 0;
    int tools_produced = 0;
    int coats_produced = 0;
    int stone_produced = 0;
    int iron_produced = 0;
};

struct AchievementEntry {
    std::string key;
    std::string title;
    std::string description;
    bool unlocked = false;
};

struct TutorialState {
    bool active = false;
    int scenario = 0; // 0=Getting Started, 1=Survival, 2=Food Production, 3=Trade & Expansion
    int step = 0;
    bool completed = false;
    std::string scenario_title;
    std::string step_goal;
};

enum class NaturalKind : uint8_t {
    OakTree = 0,
    AppleTree = 1,
    StoneRock = 2,
    IronOre = 3,
    BirchTree = 4,
    PineTree = 5,
    Blueberry = 6,
    WildHerb = 7,
    Mushroom = 8,
    Onion = 9,
    Root = 10,
};

struct NaturalObject {
    uint32_t id = 0;
    NaturalKind kind = NaturalKind::OakTree;
    int tx = 0;
    int ty = 0;
    float yaw = 0.0f;
    float scale = 1.0f;
    int yield_amount = 4;
    uint8_t variant = 0; // Birch01..04 / Pine01..04
    bool marked_for_harvest = false;
    bool high_priority = false;
    bool alive = true;
};

struct Building {
    uint32_t id = 0;
    BuildingType type = BuildingType::WoodHouse;
    int tx = 0;
    int ty = 0;
    int rotation = 0;
    int width = 0;  // Non-zero for drag-resized CropField/Orchard/Pasture/Cemetery/StorageYard
    int height = 0;
    uint8_t variant = 0;
    uint16_t custom_template_idx = 0; // Index into VillageSimulation::custom_buildings() when type == CustomMod
    float build_progress = 0.0f;
    bool complete = false;
    float production_timer = 0.0f;
    float crop_growth = 0.0f; // 0..1 seasonal crop maturity for CropField / Orchard
    bool on_fire = false;
    float fire_damage = 0.0f; // 0..100; extinguished by Well/villagers
    bool work_paused = false;
    bool high_priority = false;
    bool marked_for_demolish = false;
    bool infested = false;    // CropDisease infestation on CropField/Orchard/Pasture
    int graves_used = 0;      // Used by Cemetery
    int remaining_yield = 0;  // Finite deposit for IronMine (400) / Quarry (300); -1 = unlimited
    int local_food = 0;       // Local building storage (Houses, Market, Barns)
    int local_fuel = 0;       // Local firewood/coal storage (Houses, Market)
    int local_goods = 0;      // Local trade/market stock (TradingPost, Market)
    int cost_logs = 0;        // Required logs for construction/upgrade
    int cost_stone = 0;       // Required stone for construction/upgrade
    int cost_iron = 0;        // Required iron for construction/upgrade
    int delivered_logs = 0;   // Logs hauled to site so far
    int delivered_stone = 0;  // Stone hauled to site so far
    int delivered_iron = 0;   // Iron hauled to site so far
    int target_workers = 1;   // Per-building worker allocation (Dialog\Work_workersUpDown)
    int assigned_workers = 0; // Actual citizens assigned to THIS building by reconcile_workforce()
    int clear_total = 0;      // Trees/rocks/iron initially blocking footprint (Dialog\Build Remove card)
    int clear_done = 0;       // Trees/rocks/iron cleared so far
    int initial_yield = 0;    // Starting deposit for IronMine / Quarry (% remaining bar)
    int season_produced = 0;  // Units produced in current year (Dialog\Work / Cycle popup)
    int prev_year_produced = 0; // Units produced in previous year (Dialog\Work / Cycle popup)
    int pasture_max_animals = 10; // Slider limit for Pasture herd size (Dialog\Pasture_slider)
    int8_t pasture_species = -1;  // -1=empty/unset, 0=Cattle, 1=Sheep, 2=Chicken
    int storage_capacity = 0;     // Per-building item capacity (StorageBarn, StockPile, Market, TradingPost, Houses)
    std::array<int, static_cast<size_t>(ItemId::Count)> inventory{}; // Per-building itemized inventory
    int storage_used() const {
        int sum = 0;
        for (int q : inventory) sum += q;
        return sum;
    }
    float storage_fill_ratio() const {
        if (storage_capacity <= 0) return 0.0f;
        return std::min(1.0f, static_cast<float>(storage_used()) / static_cast<float>(storage_capacity));
    }
    bool needs_resources() const {
        return delivered_logs < cost_logs || delivered_stone < cost_stone || delivered_iron < cost_iron;
    }
};

enum class EventCategory : uint8_t {
    Town = 0,
    Death = 1,
    DeathOld = 2,
    Disaster = 3,
    Storage = 4,
};

struct GameEvent {
    uint32_t id = 0;
    EventCategory category = EventCategory::Town;
    std::string text;
    float wx = 0.0f;
    float wy = 0.0f;
    bool has_pos = false;
    float age_sec = 0.0f;
};

struct TraderBoatState {
    bool active = false;
    bool docked = false;
    bool departing = false;
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    float dock_timer = 0.0f;
    MerchantType merchant_type = MerchantType::GeneralGoods;
    std::string merchant_name = "River Merchant";
    int stock_food = 180;
    int stock_stone = 40;
    int stock_iron = 30;
    int stock_tools = 15;
    int stock_coats = 15;
    int stock_herbs = 20;
    uint8_t offered_crop_seed = 2;     // Unlockable crop index (0..7)
    uint8_t offered_orchard_seed = 1;  // Unlockable orchard index (0..7)
    uint8_t offered_livestock = 0;     // Unlockable livestock species (0..2)
};

struct TornadoState {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float life = 0.0f;
    float spin = 0.0f;
};

enum class CitizenJob : uint8_t {
    Laborer = 0,
    Builder = 1,
    Woodcutter = 2,
    Gatherer = 3,
    Forester = 4,
    Blacksmith = 5,
    Fisherman = 6,
    Tailor = 7,
    Farmer = 8,
    Cleric = 9,
    Teacher = 10,
    Herbalist = 11,
    Physician = 12,
    Herdsman = 13,
    Trader = 14,
    Hunter = 15,
    Brewer = 16,
    Miner = 17,
    Stonecutter = 18,
    Vendor = 19,
    Count = 20,
};

enum class CitizenTask : uint8_t {
    Idle = 0,
    WalkingToBuild = 1,
    Building = 2,
    WalkingToHarvest = 3,
    Harvesting = 4,
    WalkingToWork = 5,
    Working = 6,
    Wandering = 7,
};

struct Citizen {
    uint32_t id = 0;
    std::string name;
    bool is_female = false;
    float age = 18.0f;
    float health = 1.0f;
    float happiness = 0.85f;
    float warmth = 1.0f;
    float food_meter = 1.0f;
    bool educated = false;
    bool is_student = false;
    bool is_sick = false;
    bool is_nomad = false;
    bool carrying_barrow = false;
    uint8_t disease_id = 0; // 0..11 authentic Banished diseases (Game\Disease\*)
    float sick_timer = 0.0f;

    CitizenJob job = CitizenJob::Laborer;
    CitizenTask task = CitizenTask::Idle;
    uint32_t home_id = 0;
    uint32_t workplace_id = 0; // Assigned workplace building ID (for Citizen Workplace button & Pathing 3D arrows)
    uint32_t target_id = 0;
    uint8_t coat_tier = 1;     // 0=None, 1=Fair (Hide/Wool), 2=Warm
    uint8_t tool_tier = 1;     // 0=None, 1=Iron, 2=Steel
    std::array<int, static_cast<size_t>(ItemId::Count)> inventory{}; // Items currently carried by citizen
    float action_timer = 0.0f;
    float anim_time = 0.0f;

    math::Vec3 pos;
    float yaw = 0.0f;
    std::vector<GridPos> path;
    size_t path_index = 0;
};

struct Wildlife {
    uint32_t id = 0;
    bool is_deer = true;
    math::Vec3 pos;
    float yaw = 0.0f;
    math::Vec3 target;
    float wait_timer = 0.0f;
    float anim_time = 0.0f;
};

struct Livestock {
    uint32_t id = 0;
    uint32_t pasture_id = 0;
    uint8_t species = 0; // 0 = Cow, 1 = Sheep, 2 = Chicken
    math::Vec3 pos;
    float yaw = 0.0f;
    math::Vec3 target;
    float wait_timer = 0.0f;
    float anim_time = 0.0f;
};

class VillageSimulation {
public:
    VillageSimulation();

    const BuildingSpec& spec(BuildingType type) const;
    static const BuildingSpec& get_spec(BuildingType type);
    static float building_radius(BuildingType type);
    static CitizenJob building_job(BuildingType type);
    static bool is_resizable(BuildingType type);
    static const char* crop_name(uint8_t variant);
    static const char* orchard_name(uint8_t variant);
    int building_width(const Building& b) const;
    int building_height(const Building& b) const;

    // Dynamically loads building costs/footprints/capacities and citizen aging from Template\*.crs (respecting .pkm mods!).
    int apply_templates(const io::VirtualFS& vfs);
    float citizen_aging_factor() const { return citizen_aging_factor_; }

    void new_world(uint32_t seed = 1337u, int map_size = 96, const std::string& town_name = "BanishedTown");
    void new_world_ex(const NewGameSettings& settings);
    void tick(float dt_seconds);

    // Player actions
    bool can_afford(BuildingType type) const;
    bool can_place_building(BuildingType type, int tx, int ty, int rotation) const;
    uint32_t place_building(BuildingType type, int tx, int ty, int rotation, uint8_t variant = 0);
    bool can_place_rect_building(BuildingType type, int tx, int ty, int w, int h) const;
    uint32_t place_rect_building(BuildingType type, int tx, int ty, int w, int h, uint8_t variant = 0);
    int place_road_line(int x0, int y0, int x1, int y1, bool stone_road = false);
    int place_bridge_line(int x0, int y0, int x1, int y1);
    int place_tunnel_line(int x0, int y0, int x1, int y1);
    bool demolish_building(uint32_t building_id);
    bool mark_building_demolish(uint32_t building_id);
    bool upgrade_building(uint32_t building_id); // Upgrades WoodHouse -> StoneHouse in place
    bool toggle_building_pause(uint32_t building_id);
    bool cycle_building_variant(uint32_t building_id);
    int mark_harvest_area(int cx, int cy, int radius);
    int mark_harvest_rect(int x0, int y0, int x1, int y1);
    int mark_area_filtered(int x0, int y0, int x1, int y1, HarvestFilter filter);

    // Diet, Tool/Coat Tiers & Finite/Unlimited Mines
    int diet_variety_count() const;
    void set_unlimited_mines(bool unlimited) { unlimited_mines_ = unlimited; }
    bool unlimited_mines() const { return unlimited_mines_; }

    // Diseases & Crop/Pasture Infestation (Game\Disease\* & ParticleSystems\CropDisease)
    static const char* disease_name(uint8_t disease_id);
    bool trigger_crop_infestation(uint32_t building_id = 0);
    bool clear_infestation(uint32_t building_id);

    // Citizen Selection (for Floating Citizen Inspector + Follow Camera)
    uint32_t find_citizen_at(float wx, float wy) const;
    const Citizen* find_citizen_by_id(uint32_t id) const;

    // Advanced TradingPost (5 Merchant types, Seed/Livestock unlocks, Custom Orders, Auto-Purchase)
    bool is_crop_unlocked(uint8_t idx) const { return unlocked_crops_[idx % 8]; }
    bool is_orchard_unlocked(uint8_t idx) const { return unlocked_orchards_[idx % 8]; }
    bool is_livestock_unlocked(uint8_t idx) const { return unlocked_livestock_[idx % 3]; }
    int unlocked_crop_count() const;
    int unlocked_orchard_count() const;
    bool buy_seed_or_livestock(int kind); // 0=Crop seed, 1=Orchard seed, 2=Livestock
    int trade_order() const { return trade_order_; }
    void set_trade_order(int order) { trade_order_ = order; }
    bool auto_purchase() const { return auto_purchase_; }
    void set_auto_purchase(bool on) { auto_purchase_ = on; }

    // TownHall Nomads, Resource Limits & Event Log
    int pending_nomads() const { return pending_nomads_; }
    void trigger_nomads(int count = 5);
    int accept_nomads();
    void deny_nomads();
    ResourceLimits& limits() { return limits_; }
    const ResourceLimits& limits() const { return limits_; }
    const std::vector<std::string>& event_log() const { return event_log_; }
    const std::vector<GameEvent>& rich_events() const { return rich_events_; }
    void push_event(const std::string& msg, EventCategory cat = EventCategory::Town,
                    float wx = 0.0f, float wy = 0.0f, bool has_pos = false);

    // Phase 19-20: Per-building worker/harvest/pasture controls & Official Value-Based Economy (RawMaterial*_value.crs)
    bool adjust_building_workers(uint32_t building_id, int delta);
    bool harvest_now(uint32_t building_id);
    bool cut_orchard(uint32_t building_id);
    bool set_pasture_limit(uint32_t building_id, int max_animals);
    bool split_pasture(uint32_t building_id);
    bool empty_pasture(uint32_t building_id);
    bool select_pasture_species(uint32_t building_id, int8_t species);
    int deliver_purchased_livestock(uint8_t species, int count);
    int pasture_animal_count(uint32_t building_id) const;
    static int trade_value(int item_id); // Legacy 0..13 index
    static const char* trade_item_name(int item_id);
    int trading_post_stock(int item_id) const;
    bool transfer_trading_post_stock(int item_id, int delta);
    bool execute_value_trade(int buy_item, int buy_qty, int sell_item, int sell_qty, bool is_order = false);
    bool dismiss_trader_boat();

    // Phase 21-25: Itemized Inventory, Category History, Authentic Professions & 4-Tab Trading Post
    static const ItemInfo& item_info(ItemId id);
    static const char* category_name(ResourceCategory cat);
    static const char* category_icon(ResourceCategory cat);
    int item_count_global(ItemId id, int filter_mode = 3) const; // 0=Storage, 1=Homes, 2=TradePosts, 3=All
    int category_current(ResourceCategory cat) const;
    int category_limit(ResourceCategory cat) const;
    void adjust_category_limit(ResourceCategory cat, int delta);
    int category_used_cur(ResourceCategory cat) const;
    int category_produced_cur(ResourceCategory cat) const;
    int category_used_years(ResourceCategory cat, int years) const;
    int category_produced_years(ResourceCategory cat, int years) const;

    // Trading Post 4-Tab API (Inventory, Trade, Purchase, Orders)
    int trade_desired(ItemId id) const;
    void adjust_trade_desired(ItemId id, int delta);
    int trade_post_item_count(ItemId id) const;
    int merchant_item_count(ItemId id) const;
    int merchant_livestock_count(uint8_t species) const;
    bool execute_itemized_trade(const std::array<int, static_cast<size_t>(ItemId::Count)>& buy_items,
                                const std::array<int, 3>& buy_livestock,
                                int buy_crop_seed, int buy_orchard_seed,
                                const std::array<int, static_cast<size_t>(ItemId::Count)>& sell_items);
    AutoPurchaseMode auto_purchase_mode() const { return auto_purchase_mode_; }
    void set_auto_purchase_mode(AutoPurchaseMode m) { auto_purchase_mode_ = m; auto_purchase_ = (m != AutoPurchaseMode::Never); }
    const std::vector<AutoPurchaseRule>& auto_purchase_rules() const { return auto_purchase_rules_; }
    void adjust_auto_purchase_rule(size_t idx, int delta);
    void move_auto_purchase_rule(size_t idx, int dir);
    OrderFrequency order_frequency() const { return order_frequency_; }
    void set_order_frequency(OrderFrequency f) { order_frequency_ = f; }
    bool is_order_item_selected(int slot) const { return slot >= 0 && slot < 16 ? order_selected_[static_cast<size_t>(slot)] : false; }
    void toggle_order_item(int slot) { if (slot >= 0 && slot < 16) order_selected_[static_cast<size_t>(slot)] = !order_selected_[static_cast<size_t>(slot)]; }

    // Selection helpers (returns building id at (wx, wy), or 0 if none)
    uint32_t find_building_at(float wx, float wy) const;
    const Building* find_building_by_id(uint32_t id) const;

    // Professions management (mirrors Banished F2 Professions & TownHall Overview)
    static const char* job_name(CitizenJob job);
    int profession_count(CitizenJob job) const;
    int profession_job_slots(CitizenJob job) const;
    int profession_location_count(CitizenJob job) const;
    uint32_t next_building_for_job(CitizenJob job, uint32_t after_id = 0) const;
    bool adjust_profession(CitizenJob job, int delta);
    void reconcile_workforce();

    // TownHall Overview exact demographic counters
    int adult_count() const;
    int child_count() const;
    int home_count() const;
    int family_count() const;
    int clothed_percent() const;
    int educated_percent() const;

    // Inspection helper (returns formatted description of building or citizen near (wx, wy))
    std::string inspect_at(float wx, float wy) const;

    // Calendar & environment
    const std::string& town_name() const { return town_name_; }
    int year() const { return year_; }
    int month_index() const { return month_index_; }
    bool is_winter() const { return month_index_ >= 9; }
    bool is_autumn() const { return month_index_ >= 6 && month_index_ <= 8; }
    bool is_raining() const { return rain_intensity_ > 0.05f && !is_winter(); }
    float rain_intensity() const { return rain_intensity_; }
    int climate_mode() const { return climate_mode_; }
    float temperature_c() const;
    float temperature_f() const { return temperature_c() * 1.8f + 32.0f; }
    float climate_snow_severity() const;
    math::Vec3 sun_direction() const;

    // Phase 6: TownHall 5-Tab History (1-100 yrs), Yearly Produced vs Used, 36 Achievements & 4 Tutorials
    const std::vector<HistorySample>& history() const { return history_; }
    const YearlyFlow& current_year_flow() const { return cur_flow_; }
    const YearlyFlow& prev_year_flow() const { return prev_flow_; }
    int load_achievements(const io::VirtualFS& vfs);
    const std::vector<AchievementEntry>& achievements() const { return achievements_; }
    int unlocked_achievement_count() const;
    void start_tutorial(int scenario_id);
    void stop_tutorial() { tutorial_.active = false; }
    const TutorialState& tutorial() const { return tutorial_; }

    // Accessors
    const Terrain& terrain() const { return terrain_; }
    const Resources& resources() const { return resources_; }
    const std::vector<Building>& buildings() const { return buildings_; }
    const std::vector<NaturalObject>& naturals() const { return naturals_; }
    const std::vector<Citizen>& citizens() const { return citizens_; }
    const std::vector<Wildlife>& wildlife() const { return wildlife_; }
    const std::vector<Livestock>& livestock() const { return livestock_; }

    int total_housing_capacity() const;
    int completed_building_count() const;
    int educated_count() const;
    int student_count() const;
    int sick_count() const;
    bool trigger_disease_outbreak();

    // TradingPost + TraderBoat barter system (exact Banished value exchange)
    const TraderBoatState& trader_boat() const { return trader_boat_; }
    bool summon_trader_boat();
    bool execute_trade(int offer_logs, int offer_firewood,
                       int buy_food, int buy_stone, int buy_iron,
                       int buy_tools, int buy_coats, int buy_herbs);

    // Disasters (Building Fire extinguished by Well + 3D Tornado)
    bool disasters_enabled() const { return disasters_enabled_; }
    void set_disasters_enabled(bool enabled) { disasters_enabled_ = enabled; }
    const TornadoState& tornado() const { return tornado_; }
    bool trigger_fire(uint32_t building_id = 0);
    int burning_building_count() const;
    void trigger_tornado();

    // Data-driven custom .pkm mod buildings (Phase 8)
    const std::vector<asset::CustomBuildingTemplate>& custom_buildings() const { return custom_buildings_; }
    bool can_place_custom_building(uint16_t custom_idx, int tx, int ty, int rotation) const;
    uint32_t place_custom_building(uint16_t custom_idx, int tx, int ty, int rotation);

    // Bidirectional Original Banished Block 1 (0xAAAAAAAA) .sav export (Phase 8)
    bool export_original_banished_sav(const std::filesystem::path& path,
                                      const std::vector<io::ModEntry>& enabled_mods = {}) const;

    // Legacy raw save & Banished-native v2 .sav container save/load
    bool save_to_file(const std::filesystem::path& path) const;
    bool load_from_file(const std::filesystem::path& path);

    bool save_banished_sav(const std::filesystem::path& path,
                           const std::vector<io::ModEntry>& enabled_mods = {}) const;
    bool load_banished_sav(const std::filesystem::path& path,
                           io::BanishedSaveMeta* out_meta = nullptr);

private:
    void serialize_state(std::vector<uint8_t>& out) const;
    bool deserialize_state(const std::vector<uint8_t>& in);

    void populate_forest_and_ore(uint32_t seed);
    void spawn_starting_village(int difficulty);
    void add_food(int group, int amount);
    void consume_food(int amount);
    void add_tools(bool steel, int amount);
    void add_coats(int tier, int amount);
    void deposit_item(ItemId id, int amount, uint32_t preferred_building_id = 0);
    int withdraw_item(ItemId id, int amount);
    void sync_resources_from_storage();
    void init_building_storage_capacity(Building& b);
    void update_citizen(Citizen& c, float dt);
    void update_wildlife(Wildlife& w, float dt);
    void update_livestock(Livestock& a, float dt);
    void update_buildings_and_economy(float dt);
    void update_education_and_health(float dt);
    void update_trader_and_disasters(float dt);
    void update_achievements();
    void update_tutorial();
    void record_history_sample();
    void spawn_pasture_livestock(const Building& b, int count);
    void assign_task(Citizen& c);

    std::array<BuildingSpec, static_cast<size_t>(BuildingType::Count)> specs_;
    std::vector<asset::CustomBuildingTemplate> custom_buildings_;
    float citizen_aging_factor_ = 2.0f;

    std::string town_name_ = "BanishedTown";
    Terrain terrain_;
    Resources resources_;
    ResourceLimits limits_;
    std::vector<Building> buildings_;
    std::vector<NaturalObject> naturals_;
    std::vector<Citizen> citizens_;
    std::vector<Wildlife> wildlife_;
    std::vector<Livestock> livestock_;
    std::vector<std::string> event_log_;
    std::vector<GameEvent> rich_events_;
    std::array<int, 11> trade_post_inv_{}; // Legacy TradingPost dock inventory (0..10)
    std::array<int, static_cast<size_t>(CitizenJob::Count)> profession_targets_{};
    std::array<int, static_cast<size_t>(ResourceCategory::Count)> cur_cat_used_{};
    std::array<int, static_cast<size_t>(ResourceCategory::Count)> cur_cat_produced_{};
    std::array<int, static_cast<size_t>(ItemId::Count)> trade_desired_{};
    std::array<int, static_cast<size_t>(ItemId::Count)> merchant_stock_{};
    std::array<int, 3> merchant_livestock_{};
    AutoPurchaseMode auto_purchase_mode_ = AutoPurchaseMode::Never;
    std::vector<AutoPurchaseRule> auto_purchase_rules_;
    OrderFrequency order_frequency_ = OrderFrequency::Never;
    std::array<bool, 16> order_selected_{};
    TerrainStyle terrain_style_ = TerrainStyle::Valleys;
    TraderBoatState trader_boat_;
    TornadoState tornado_;
    bool disasters_enabled_ = true;
    bool unlimited_mines_ = false;
    int climate_mode_ = 1; // 0=Mild, 1=Fair, 2=Harsh
    std::array<bool, 8> unlocked_crops_{true, true, true, false, false, false, false, false};
    std::array<bool, 8> unlocked_orchards_{true, true, false, false, false, false, false, false};
    std::array<bool, 3> unlocked_livestock_{true, true, false};
    int trade_order_ = 0; // 0=None, 1=Food, 2=Stone, 3=Iron, 4=Tools, 5=Coats, 6=Herbs, 7=Seeds, 8=Livestock
    bool auto_purchase_ = false;

    std::vector<HistorySample> history_;
    YearlyFlow cur_flow_{};
    YearlyFlow prev_flow_{};
    std::vector<AchievementEntry> achievements_;
    TutorialState tutorial_{};
    int trades_completed_ = 0;
    int fires_extinguished_ = 0;
    int roads_built_ = 0;
    int bridges_built_ = 0;
    int tunnels_built_ = 0;
    int pending_nomads_ = 0;
    float rain_intensity_ = 0.0f;
    float weather_timer_ = 0.0f;
    float trader_cooldown_ = 25.0f;

    uint32_t next_id_ = 1;
    uint32_t rng_state_ = 1;
    int year_ = 1;
    int month_index_ = 0;
    float month_timer_ = 0.0f;
    float season_length_sec_ = 18.0f;

    uint32_t next_rand();
    float rand01();
};

} // namespace bani::game
