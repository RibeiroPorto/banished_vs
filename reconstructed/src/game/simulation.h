#pragma once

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
    Count = 17,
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
    int firewood = 60;
    int food = 600;
    int tools = 25;
    int coats = 25;
    int herbs = 10;
    int wool = 10;
};

enum class NaturalKind : uint8_t {
    OakTree = 0,
    AppleTree = 1,
    StoneRock = 2,
    IronOre = 3,
};

struct NaturalObject {
    uint32_t id = 0;
    NaturalKind kind = NaturalKind::OakTree;
    int tx = 0;
    int ty = 0;
    float yaw = 0.0f;
    float scale = 1.0f;
    int yield_amount = 4;
    bool marked_for_harvest = false;
    bool alive = true;
};

struct Building {
    uint32_t id = 0;
    BuildingType type = BuildingType::WoodHouse;
    int tx = 0;
    int ty = 0;
    int rotation = 0;
    uint8_t variant = 0;
    float build_progress = 0.0f;
    bool complete = false;
    float production_timer = 0.0f;
    float crop_growth = 0.0f; // 0..1 seasonal crop maturity for CropField
    bool on_fire = false;
    float fire_damage = 0.0f; // 0..100; extinguished by Well/villagers
};

struct TraderBoatState {
    bool active = false;
    bool docked = false;
    bool departing = false;
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    float dock_timer = 0.0f;
    std::string merchant_name = "River Merchant";
    int stock_food = 180;
    int stock_stone = 40;
    int stock_iron = 30;
    int stock_tools = 15;
    int stock_coats = 15;
    int stock_herbs = 20;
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
    Count = 15,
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
    float sick_timer = 0.0f;

    CitizenJob job = CitizenJob::Laborer;
    CitizenTask task = CitizenTask::Idle;
    uint32_t home_id = 0;
    uint32_t target_id = 0;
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

    // Dynamically loads building costs/footprints/capacities and citizen aging from Template\*.crs (respecting .pkm mods!).
    int apply_templates(const io::VirtualFS& vfs);
    float citizen_aging_factor() const { return citizen_aging_factor_; }

    void new_world(uint32_t seed = 1337u, int map_size = 96, const std::string& town_name = "BanishedTown");
    void tick(float dt_seconds);

    // Player actions
    bool can_afford(BuildingType type) const;
    bool can_place_building(BuildingType type, int tx, int ty, int rotation) const;
    uint32_t place_building(BuildingType type, int tx, int ty, int rotation, uint8_t variant = 0);
    int place_road_line(int x0, int y0, int x1, int y1);
    int mark_harvest_area(int cx, int cy, int radius);
    int mark_harvest_rect(int x0, int y0, int x1, int y1);

    // Professions management (mirrors Banished F2 Professions dialog)
    static const char* job_name(CitizenJob job);
    int profession_count(CitizenJob job) const;
    bool adjust_profession(CitizenJob job, int delta);

    // Inspection helper (returns formatted description of building or citizen near (wx, wy))
    std::string inspect_at(float wx, float wy) const;

    // Calendar & environment
    const std::string& town_name() const { return town_name_; }
    int year() const { return year_; }
    int month_index() const { return month_index_; }
    bool is_winter() const { return month_index_ >= 9; }
    float temperature_c() const;
    math::Vec3 sun_direction() const;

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
    void spawn_starting_village();
    void update_citizen(Citizen& c, float dt);
    void update_wildlife(Wildlife& w, float dt);
    void update_livestock(Livestock& a, float dt);
    void update_buildings_and_economy(float dt);
    void update_education_and_health(float dt);
    void update_trader_and_disasters(float dt);
    void spawn_pasture_livestock(const Building& b, int count);
    void assign_task(Citizen& c);

    std::array<BuildingSpec, static_cast<size_t>(BuildingType::Count)> specs_;
    float citizen_aging_factor_ = 2.0f;

    std::string town_name_ = "BanishedTown";
    Terrain terrain_;
    Resources resources_;
    std::vector<Building> buildings_;
    std::vector<NaturalObject> naturals_;
    std::vector<Citizen> citizens_;
    std::vector<Wildlife> wildlife_;
    std::vector<Livestock> livestock_;
    TraderBoatState trader_boat_;
    TornadoState tornado_;
    bool disasters_enabled_ = true;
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
