#include "game/simulation.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

namespace bani::game {

namespace {
constexpr uint32_t SAVE_MAGIC = 0x56415342u; // "BSAV"
constexpr uint32_t SAVE_VERSION = 9u;

const BuildingSpec DEFAULT_SPECS[static_cast<size_t>(BuildingType::Count)] = {
    {BuildingType::WoodHouse, "Wood House", "WoodHouse",
     "Models\\Buildings\\WoodHouse\\WoodHouse1Mesh_resource.crs",
     "Models\\Buildings\\WoodHouse\\WoodHouse1Build01Mesh_resource.crs",
     "Models\\Buildings\\WoodHouse\\WoodHouse1Build02Mesh_resource.crs",
     4, 4, 16, 8, 0, 8.0f, 5, 0},
    {BuildingType::StorageBarn, "Storage Barn", "StorageBarn",
     "Models\\Buildings\\StorageBarn\\StorageBarnMesh_resource.crs",
     "Models\\Buildings\\StorageBarn\\StorageBarnBuild01Mesh_resource.crs",
     "Models\\Buildings\\StorageBarn\\StorageBarnBuild02Mesh_resource.crs",
     6, 5, 48, 16, 0, 14.0f, 0, 0},
    {BuildingType::CutterYard, "Woodcutter", "CutterYard",
     "Models\\Buildings\\CutterYard\\CutterYardMesh_resource.crs",
     "Models\\Buildings\\CutterYard\\CutterYardBuild01Mesh_resource.crs",
     "Models\\Buildings\\CutterYard\\CutterYardBuild02Mesh_resource.crs",
     4, 4, 24, 8, 0, 9.0f, 0, 1},
    {BuildingType::GathererShelter, "Gatherer Hut", "GathererShelter",
     "Models\\Buildings\\GathererShelter\\GathererShelterMesh_resource.crs",
     "Models\\Buildings\\GathererShelter\\GathererShelterBuild01Mesh_resource.crs",
     "Models\\Buildings\\GathererShelter\\GathererShelterBuild02Mesh_resource.crs",
     5, 5, 30, 12, 0, 10.0f, 0, 4},
    {BuildingType::ForesterLodge, "Forester Lodge", "ForesterLodge",
     "Models\\Buildings\\ForesterLodge\\ForesterLodgeMesh_resource.crs",
     "Models\\Buildings\\ForesterLodge\\ForesterLodgeBuild01Mesh_resource.crs",
     "Models\\Buildings\\ForesterLodge\\ForesterLodgeBuild02Mesh_resource.crs",
     5, 5, 32, 12, 0, 10.0f, 0, 4},
    {BuildingType::Well, "Well", "Well",
     "Models\\Buildings\\Well\\WellMesh_resource.crs",
     "Models\\Buildings\\Well\\WellBuild01Mesh_resource.crs",
     "",
     3, 3, 4, 40, 0, 5.0f, 0, 0},
    {BuildingType::Chapel, "Chapel", "Chapel",
     "Models\\Buildings\\Chapel\\ChapelMesh_resource.crs",
     "Models\\Buildings\\Chapel\\ChapelBuild01Mesh_resource.crs",
     "Models\\Buildings\\Chapel\\ChapelBuild02Mesh_resource.crs",
     6, 8, 50, 130, 30, 20.0f, 0, 1},
    {BuildingType::Blacksmith, "Blacksmith", "Blacksmith",
     "Models\\Buildings\\Blacksmith\\BlacksmithMesh_resource.crs",
     "Models\\Buildings\\Blacksmith\\BlacksmithBuild01Mesh_resource.crs",
     "",
     5, 5, 55, 32, 32, 14.0f, 0, 1},
    {BuildingType::FishermansDock, "Fishing Dock", "FishermansDock",
     "Models\\Buildings\\FishermansDock\\FishermansDockMesh_resource.crs",
     "Models\\Buildings\\FishermansDock\\FishermansDockBuild01Mesh_resource.crs",
     "Models\\Buildings\\FishermansDock\\FishermansDockBuild02Mesh_resource.crs",
     4, 5, 30, 16, 0, 11.0f, 0, 4},
    {BuildingType::DirtRoad, "Dirt Road", "DirtRoad",
     "", "", "", 1, 1, 0, 0, 0, 0.5f, 0, 0},
    {BuildingType::Tailor, "Tailor", "Tailor",
     "Models\\Buildings\\Tailor\\TailorMesh_resource.crs",
     "Models\\Buildings\\Tailor\\TailorBuild01Mesh_resource.crs",
     "Models\\Buildings\\Tailor\\TailorBuild02Mesh_resource.crs",
     4, 5, 32, 48, 16, 12.0f, 0, 1},
    {BuildingType::CropField, "Crop Field", "",
     "", "", "", 6, 6, 0, 0, 0, 4.0f, 0, 2},
    {BuildingType::SchoolHouse, "School House", "SchoolHouse",
     "Models\\Buildings\\SchoolHouse\\SchoolHouseMesh_resource.crs",
     "Models\\Buildings\\SchoolHouse\\SchoolHouseBuild01Mesh_resource.crs",
     "Models\\Buildings\\SchoolHouse\\SchoolHouseBuild02Mesh_resource.crs",
     4, 5, 50, 16, 16, 14.0f, 0, 1},
    {BuildingType::Herbalist, "Herbalist", "Herbalist",
     "Models\\Buildings\\Herbalist\\HerbalistMesh_resource.crs",
     "Models\\Buildings\\Herbalist\\HerbalistBuild01Mesh_resource.crs",
     "Models\\Buildings\\Herbalist\\HerbalistBuild02Mesh_resource.crs",
     4, 4, 30, 12, 0, 10.0f, 0, 2},
    {BuildingType::Hospital, "Hospital", "DoctorHouse",
     "Models\\Buildings\\DoctorHouse\\DoctorHouseMesh_resource.crs",
     "Models\\Buildings\\DoctorHouse\\DoctorHouseBuild01Mesh_resource.crs",
     "Models\\Buildings\\DoctorHouse\\DoctorHouseBuild02Mesh_resource.crs",
     5, 5, 52, 78, 32, 16.0f, 0, 1},
    {BuildingType::Pasture, "Pasture", "",
     "", "", "", 7, 7, 12, 0, 0, 5.0f, 0, 2},
    {BuildingType::TradingPost, "Trading Post", "TradingPost",
     "Models\\Buildings\\TradingPost\\TradingPostMesh_resource.crs",
     "Models\\Buildings\\TradingPost\\TradingPostBuild01Mesh_resource.crs",
     "Models\\Buildings\\TradingPost\\TradingPostBuild02Mesh_resource.crs",
     6, 6, 64, 40, 20, 16.0f, 0, 2},
    {BuildingType::StoneHouse, "Stone House", "StoneHouse",
     "Models\\Buildings\\StoneHouse\\StoneHouse1Mesh_resource.crs",
     "Models\\Buildings\\StoneHouse\\StoneHouse1Build01Mesh_resource.crs",
     "Models\\Buildings\\StoneHouse\\StoneHouse1Build02Mesh_resource.crs",
     4, 4, 24, 40, 10, 12.0f, 5, 0},
    {BuildingType::Hostel, "Boarding House", "Hostel",
     "Models\\Buildings\\Hostel\\HostelMesh_resource.crs",
     "Models\\Buildings\\Hostel\\HostelBuild01Mesh_resource.crs",
     "Models\\Buildings\\Hostel\\HostelBuild02Mesh_resource.crs",
     8, 5, 100, 45, 0, 18.0f, 25, 0},
    {BuildingType::Market, "Market", "Market",
     "Models\\Buildings\\Market\\MarketMesh_resource.crs",
     "Models\\Buildings\\Market\\MarketBuild01Mesh_resource.crs",
     "Models\\Buildings\\Market\\MarketBuild02Mesh_resource.crs",
     10, 10, 58, 62, 40, 20.0f, 0, 4},
    {BuildingType::TownHall, "Town Hall", "TownHall",
     "Models\\Buildings\\TownHall\\TownHallMesh_resource.crs",
     "Models\\Buildings\\TownHall\\TownHallBuild01Mesh_resource.crs",
     "Models\\Buildings\\TownHall\\TownHallBuild02Mesh_resource.crs",
     8, 8, 62, 124, 48, 22.0f, 0, 0},
    {BuildingType::HunterLodge, "Hunting Cabin", "HunterLodge",
     "Models\\Buildings\\HunterLodge\\HunterLodgeMesh_resource.crs",
     "Models\\Buildings\\HunterLodge\\HunterLodgeBuild01Mesh_resource.crs",
     "Models\\Buildings\\HunterLodge\\HunterLodgeBuild02Mesh_resource.crs",
     5, 5, 34, 12, 0, 10.0f, 0, 3},
    {BuildingType::Tavern, "Tavern", "Tavern",
     "Models\\Buildings\\Tavern\\TavernMesh_resource.crs",
     "Models\\Buildings\\Tavern\\TavernBuild01Mesh_resource.crs",
     "Models\\Buildings\\Tavern\\TavernBuild02Mesh_resource.crs",
     5, 5, 52, 12, 20, 14.0f, 0, 1},
    {BuildingType::IronMine, "Mine", "IronMine",
     "Models\\Buildings\\IronMine\\IronMineMesh_resource.crs",
     "Models\\Buildings\\IronMine\\IronMineBuild01Mesh_resource.crs",
     "Models\\Buildings\\IronMine\\IronMineBuild02Mesh_resource.crs",
     8, 6, 48, 68, 0, 18.0f, 0, 6},
    {BuildingType::Quarry, "Quarry", "Quarry",
     "Models\\Buildings\\Quarry\\QuarryMesh_resource.crs",
     "Models\\Buildings\\Quarry\\QuarryBuild01Mesh_resource.crs",
     "Models\\Buildings\\Quarry\\QuarryBuild02Mesh_resource.crs",
     8, 8, 80, 40, 0, 18.0f, 0, 6},
    {BuildingType::Cemetery, "Cemetery", "Cemetery",
     "Models\\Buildings\\Cemetery\\CemeteryMesh_resource.crs",
     "Models\\Buildings\\Cemetery\\CemeteryBuild01Mesh_resource.crs",
     "Models\\Buildings\\Cemetery\\CemeteryBuild02Mesh_resource.crs",
     6, 6, 0, 24, 0, 10.0f, 0, 0},
    {BuildingType::Orchard, "Orchard", "",
     "", "", "", 6, 6, 8, 0, 0, 4.0f, 0, 2},
    {BuildingType::StorageYard, "Stockpile", "",
     "", "", "", 5, 5, 0, 0, 0, 2.0f, 0, 0},
    {BuildingType::StoneRoad, "Stone Road", "",
     "", "", "", 1, 1, 0, 1, 0, 0.5f, 0, 0},
    {BuildingType::WoodBridge, "Wooden Bridge", "",
     "Models\\Bridges\\WoodBridge\\WoodBridge1Mesh_resource.crs",
     "Models\\Bridges\\WoodBridge\\WoodBridge1Build01Mesh_resource.crs",
     "Models\\Bridges\\WoodBridge\\WoodBridge1Build02Mesh_resource.crs",
     1, 1, 4, 0, 0, 2.0f, 0, 0},
    {BuildingType::StorageCart, "Storage Cart", "StorageCart",
     "Models\\Buildings\\StorageCart\\StorageCartMesh_resource.crs",
     "Models\\Buildings\\StorageCart\\StorageCartMesh_resource.crs",
     "Models\\Buildings\\StorageCart\\StorageCartMesh_resource.crs",
     3, 2, 0, 0, 0, 1.0f, 0, 0},
    {BuildingType::Tunnel, "Mountain Tunnel", "",
     "Models\\Bridges\\Tunnel\\TunnelMesh_resource.crs",
     "Models\\Bridges\\Tunnel\\TunnelBuild01Mesh_resource.crs",
     "Models\\Bridges\\Tunnel\\TunnelBuild02Mesh_resource.crs",
     1, 1, 0, 4, 0, 3.0f, 0, 0},
    {BuildingType::CustomMod, "Mod Building", "",
     "", "", "", 4, 4, 16, 8, 0, 10.0f, 0, 0},
};

const char* MALE_NAMES[] = {"Alden", "Bram", "Cedric", "Ewan", "Gareth", "Hugh", "Owen", "Rowan"};
const char* FEMALE_NAMES[] = {"Alys", "Bryn", "Clara", "Edith", "Faye", "Gwen", "Maren", "Nora"};
} // namespace

VillageSimulation::VillageSimulation() {
    for (size_t i = 0; i < specs_.size(); ++i) {
        specs_[i] = DEFAULT_SPECS[i];
    }
}

const BuildingSpec& VillageSimulation::spec(BuildingType type) const {
    return specs_[static_cast<size_t>(type) % specs_.size()];
}

const BuildingSpec& VillageSimulation::get_spec(BuildingType type) {
    return DEFAULT_SPECS[static_cast<size_t>(type) % static_cast<size_t>(BuildingType::Count)];
}

int VillageSimulation::apply_templates(const io::VirtualFS& vfs) {
    int loaded = 0;
    for (auto& sp : specs_) {
        if (!sp.template_name || sp.template_name[0] == '\0') continue;
        asset::BuildingTemplateData td;
        if (!asset::TemplateLoader::load_building_template(vfs, sp.template_name, td)) continue;

        if (td.loaded_build) {
            int logs = 0, stone = 0, iron = 0;
            for (const auto& req : td.requirements) {
                if (req.material_ref.find("Wood") != std::string::npos) logs += req.count;
                else if (req.material_ref.find("Stone") != std::string::npos) stone += req.count;
                else if (req.material_ref.find("Iron") != std::string::npos) iron += req.count;
            }
            sp.cost_logs = logs;
            sp.cost_stone = stone;
            sp.cost_iron = iron;
            if (td.work_required > 0) {
                // Scale work units smoothly into interactive build seconds
                sp.work_required = std::max(4.0f, static_cast<float>(td.work_required) * 0.28f);
            }
        }
        if (td.loaded_map && sp.type != BuildingType::DirtRoad) {
            sp.footprint_w = std::clamp(td.footprint_w, 2, 12);
            sp.footprint_h = std::clamp(td.footprint_h, 2, 12);
        }
        if (td.loaded_residence && td.max_occupants > 0) {
            sp.housing_capacity = td.max_occupants;
        }
        ++loaded;
    }

    asset::CitizenTemplateData ctd;
    if (asset::TemplateLoader::load_citizen_template(vfs, ctd) && ctd.loaded) {
        citizen_aging_factor_ = ctd.aging_factor;
        ++loaded;
    }
    loaded += asset::TemplateLoader::discover_custom_buildings(vfs, custom_buildings_);
    return loaded;
}

bool VillageSimulation::can_place_custom_building(uint16_t custom_idx, int tx, int ty, int rotation) const {
    if (custom_idx >= custom_buildings_.size()) return false;
    const auto& cb = custom_buildings_[custom_idx];
    const int fw = (rotation % 2 == 0) ? cb.footprint_w : cb.footprint_h;
    const int fh = (rotation % 2 == 0) ? cb.footprint_h : cb.footprint_w;
    return terrain_.can_place_footprint(tx, ty, fw, fh);
}

uint32_t VillageSimulation::place_custom_building(uint16_t custom_idx, int tx, int ty, int rotation) {
    if (!can_place_custom_building(custom_idx, tx, ty, rotation)) return 0;
    const auto& cb = custom_buildings_[custom_idx];

    const int fw = (rotation % 2 == 0) ? cb.footprint_w : cb.footprint_h;
    const int fh = (rotation % 2 == 0) ? cb.footprint_h : cb.footprint_w;
    for (auto& n : naturals_) {
        if (n.alive && n.tx >= tx && n.tx < tx + fw && n.ty >= ty && n.ty < ty + fh) {
            n.marked_for_harvest = true;
        }
    }

    Building b;
    b.id = next_id_++;
    b.type = BuildingType::CustomMod;
    b.custom_template_idx = custom_idx;
    b.tx = tx;
    b.ty = ty;
    b.rotation = rotation & 3;
    b.width = fw;
    b.height = fh;
    b.cost_logs = cb.cost_logs;
    b.cost_stone = cb.cost_stone;
    b.cost_iron = cb.cost_iron;
    b.delivered_logs = 0;
    b.delivered_stone = 0;
    b.delivered_iron = 0;
    b.build_progress = 0.0f;
    b.complete = false;
    buildings_.push_back(b);
    for (int y = ty; y < ty + fh; ++y) {
        for (int x = tx; x < tx + fw; ++x) {
            terrain_.set_tile(x, y, TileState::Building);
        }
    }
    push_event("Edificio de mod colocado: " + cb.display_name + ".");
    return b.id;
}

float VillageSimulation::building_radius(BuildingType type) {
    switch (type) {
        case BuildingType::ForesterLodge:   return 14.0f;
        case BuildingType::GathererShelter: return 14.0f;
        case BuildingType::HunterLodge:     return 14.0f;
        case BuildingType::Herbalist:       return 14.0f;
        case BuildingType::Market:          return 18.0f;
        case BuildingType::Chapel:          return 16.0f;
        case BuildingType::Well:            return 12.0f;
        case BuildingType::TownHall:        return 20.0f;
        default:                            return 0.0f;
    }
}

CitizenJob VillageSimulation::building_job(BuildingType type) {
    switch (type) {
        case BuildingType::CutterYard:      return CitizenJob::Woodcutter;
        case BuildingType::GathererShelter: return CitizenJob::Gatherer;
        case BuildingType::ForesterLodge:   return CitizenJob::Forester;
        case BuildingType::Blacksmith:      return CitizenJob::Blacksmith;
        case BuildingType::FishermansDock:  return CitizenJob::Fisherman;
        case BuildingType::Tailor:          return CitizenJob::Tailor;
        case BuildingType::CropField:
        case BuildingType::Orchard:         return CitizenJob::Farmer;
        case BuildingType::Chapel:          return CitizenJob::Cleric;
        case BuildingType::SchoolHouse:     return CitizenJob::Teacher;
        case BuildingType::Herbalist:       return CitizenJob::Herbalist;
        case BuildingType::Hospital:        return CitizenJob::Physician;
        case BuildingType::Pasture:         return CitizenJob::Herdsman;
        case BuildingType::TradingPost:     return CitizenJob::Trader;
        case BuildingType::HunterLodge:     return CitizenJob::Hunter;
        case BuildingType::Tavern:          return CitizenJob::Brewer;
        case BuildingType::IronMine:        return CitizenJob::Miner;
        case BuildingType::Quarry:          return CitizenJob::Stonecutter;
        case BuildingType::Market:          return CitizenJob::Vendor;
        default:                            return CitizenJob::Laborer;
    }
}

bool VillageSimulation::is_resizable(BuildingType type) {
    return type == BuildingType::CropField || type == BuildingType::Orchard ||
           type == BuildingType::Pasture || type == BuildingType::Cemetery ||
           type == BuildingType::StorageYard;
}

const char* VillageSimulation::crop_name(uint8_t variant) {
    static const char* NAMES[8] = {"Wheat", "Corn", "Beans", "Cabbage", "Pepper", "Potato", "Pumpkin", "Squash"};
    return NAMES[variant % 8];
}

const char* VillageSimulation::orchard_name(uint8_t variant) {
    static const char* NAMES[8] = {"Apple", "Cherry", "Chestnut", "Peach", "Pear", "Pecan", "Plum", "Walnut"};
    return NAMES[variant % 8];
}

int VillageSimulation::building_width(const Building& b) const {
    if (b.width > 0) return b.width;
    const auto& sp = spec(b.type);
    return (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
}

int VillageSimulation::building_height(const Building& b) const {
    if (b.height > 0) return b.height;
    const auto& sp = spec(b.type);
    return (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
}

int VillageSimulation::diet_variety_count() const {
    int cnt = 0;
    if (resources_.food_protein > 0) ++cnt;
    if (resources_.food_grain > 0) ++cnt;
    if (resources_.food_vegetable > 0) ++cnt;
    if (resources_.food_fruit > 0) ++cnt;
    return cnt;
}

void VillageSimulation::add_food(int group, int amount) {
    if (amount <= 0) return;
    if (group == 0) resources_.food_protein += amount;
    else if (group == 1) resources_.food_grain += amount;
    else if (group == 2) resources_.food_vegetable += amount;
    else resources_.food_fruit += amount;
    cur_flow_.food_produced += amount;
    resources_.food = resources_.food_protein + resources_.food_grain + resources_.food_vegetable + resources_.food_fruit;
}

void VillageSimulation::consume_food(int amount) {
    if (amount <= 0) return;
    cur_flow_.food_used += amount;
    int rem = amount;
    int* groups[4] = {&resources_.food_protein, &resources_.food_grain, &resources_.food_vegetable, &resources_.food_fruit};
    for (int pass = 0; pass < 2 && rem > 0; ++pass) {
        int active = 0;
        for (int g = 0; g < 4; ++g) if (*groups[g] > 0) ++active;
        if (active == 0) break;
        const int share = std::max(1, rem / active);
        for (int g = 0; g < 4 && rem > 0; ++g) {
            if (*groups[g] > 0) {
                const int take = std::min({*groups[g], share, rem});
                *groups[g] -= take;
                rem -= take;
            }
        }
    }
    resources_.food = resources_.food_protein + resources_.food_grain + resources_.food_vegetable + resources_.food_fruit;
}

void VillageSimulation::add_tools(bool steel, int amount) {
    if (amount <= 0) return;
    cur_flow_.tools_produced += amount;
    if (steel) resources_.steel_tools += amount;
    else resources_.iron_tools += amount;
    resources_.tools = resources_.iron_tools + resources_.steel_tools;
}

void VillageSimulation::add_coats(int tier, int amount) {
    if (amount <= 0) return;
    cur_flow_.coats_produced += amount;
    if (tier == 2) resources_.warm_coats += amount;
    else if (tier == 1) resources_.wool_coats += amount;
    else resources_.leather_coats += amount;
    resources_.coats = resources_.leather_coats + resources_.wool_coats + resources_.warm_coats;
}

uint32_t VillageSimulation::next_rand() {
    rng_state_ = rng_state_ * 1664525u + 1013904223u;
    return rng_state_;
}

float VillageSimulation::rand01() {
    return static_cast<float>(next_rand() & 0xFFFFu) / 65535.0f;
}

void VillageSimulation::new_world(uint32_t seed, int map_size, const std::string& town_name) {
    NewGameSettings cfg;
    cfg.seed = seed;
    cfg.map_size = map_size;
    cfg.town_name = town_name;
    new_world_ex(cfg);
}

void VillageSimulation::new_world_ex(const NewGameSettings& cfg) {
    town_name_ = cfg.town_name.empty() ? "BanishedTown" : cfg.town_name;
    rng_state_ = cfg.seed ? cfg.seed : 1u;
    next_id_ = 1;
    year_ = 1;
    month_index_ = 0;
    month_timer_ = 0.0f;
    climate_mode_ = std::clamp(cfg.climate, 0, 2);
    disasters_enabled_ = cfg.disasters;
    pending_nomads_ = 0;
    rain_intensity_ = 0.0f;
    weather_timer_ = 0.0f;
    resources_ = {};
    if (cfg.difficulty == 0) { // Easy
        resources_.logs = 120; resources_.stone = 70; resources_.iron = 40;
        resources_.firewood = 100;
        resources_.food_protein = 250; resources_.food_grain = 250; resources_.food_vegetable = 250; resources_.food_fruit = 250;
        resources_.food = 1000;
        resources_.iron_tools = 30; resources_.steel_tools = 10; resources_.tools = 40;
        resources_.leather_coats = 20; resources_.wool_coats = 15; resources_.warm_coats = 5; resources_.coats = 40;
    } else if (cfg.difficulty == 2) { // Hard
        resources_.logs = 40; resources_.stone = 15; resources_.iron = 10;
        resources_.firewood = 30;
        resources_.food_protein = 100; resources_.food_grain = 100; resources_.food_vegetable = 80; resources_.food_fruit = 70;
        resources_.food = 350;
        resources_.iron_tools = 15; resources_.steel_tools = 0; resources_.tools = 15;
        resources_.leather_coats = 15; resources_.wool_coats = 0; resources_.warm_coats = 0; resources_.coats = 15;
    }
    if (cfg.difficulty == 0) { // Easy: all seeds & livestock unlocked!
        unlocked_crops_.fill(true);
        unlocked_orchards_.fill(true);
        unlocked_livestock_.fill(true);
    } else if (cfg.difficulty == 2) { // Hard: only 1 crop, 1 orchard, 1 livestock unlocked!
        unlocked_crops_ = {true, false, false, false, false, false, false, false};
        unlocked_orchards_ = {true, false, false, false, false, false, false, false};
        unlocked_livestock_ = {true, false, false};
    } else { // Medium: starter subset unlocked; expand via Seed & Livestock Merchants!
        unlocked_crops_ = {true, true, true, false, false, false, false, false};
        unlocked_orchards_ = {true, true, false, false, false, false, false, false};
        unlocked_livestock_ = {true, true, false};
    }
    trade_order_ = 0;
    auto_purchase_ = false;
    buildings_.clear();
    naturals_.clear();
    citizens_.clear();
    wildlife_.clear();
    livestock_.clear();
    event_log_.clear();
    trader_boat_ = {};
    tornado_ = {};
    trader_cooldown_ = 25.0f;

    terrain_.generate(cfg.map_size, cfg.map_size, cfg.seed, cfg.terrain_style);
    spawn_starting_village(cfg.difficulty);
    populate_forest_and_ore(cfg.seed);
    history_.clear();
    cur_flow_ = {};
    prev_flow_ = {};
    trades_completed_ = 0;
    fires_extinguished_ = 0;
    roads_built_ = 0;
    bridges_built_ = 0;
    tunnels_built_ = 0;
    record_history_sample();
    push_event("Vila '" + town_name_ + "' fundada (seed " + std::to_string(cfg.seed) + ").");
}

void VillageSimulation::spawn_starting_village(int difficulty) {
    const int cx = terrain_.width() / 2;
    const int cy = terrain_.height() / 2;

    auto spawn_ready = [&](BuildingType type, int tx, int ty, int rot) {
        const auto& sp = spec(type);
        const int fw = (rot % 2 == 0) ? sp.footprint_w : sp.footprint_h;
        const int fh = (rot % 2 == 0) ? sp.footprint_h : sp.footprint_w;
        if (!terrain_.can_place_footprint(tx, ty, fw, fh)) return;
        Building b;
        b.id = next_id_++;
        b.type = type;
        b.tx = tx;
        b.ty = ty;
        b.rotation = rot;
        b.build_progress = sp.work_required;
        b.complete = true;
        buildings_.push_back(b);
        for (int y = ty; y < ty + fh; ++y) {
            for (int x = tx; x < tx + fw; ++x) {
                terrain_.set_tile(x, y, TileState::Building);
            }
        }
    };

    if (difficulty == 2) {
        // Authentic Banished Hard Start: only the wooden StorageCart + 10 settlers!
        spawn_ready(BuildingType::StorageCart, cx - 1, cy - 1, 0);
    } else {
        spawn_ready(BuildingType::StorageBarn, cx - 3, cy - 2, 0);
        spawn_ready(BuildingType::WoodHouse, cx - 9, cy - 2, 0);
        spawn_ready(BuildingType::WoodHouse, cx + 5, cy - 2, 2);
        spawn_ready(BuildingType::CutterYard, cx - 3, cy + 5, 0);
        spawn_ready(BuildingType::Well, cx + 3, cy + 5, 0);
        if (difficulty == 1) {
            spawn_ready(BuildingType::StorageCart, cx - 8, cy + 5, 0);
        }
    }

    for (int x = cx - 10; x <= cx + 10; ++x) {
        if (terrain_.tile(x, cy + 3) == TileState::Free) terrain_.set_tile(x, cy + 3, TileState::Road);
    }
    for (int y = cy - 5; y <= cy + 9; ++y) {
        if (terrain_.tile(cx + 3, y) == TileState::Free) terrain_.set_tile(cx + 3, y, TileState::Road);
    }

    const CitizenJob starter_jobs[10] = {
        CitizenJob::Builder, CitizenJob::Builder,
        CitizenJob::Woodcutter, CitizenJob::Gatherer, CitizenJob::Forester,
        CitizenJob::Blacksmith, CitizenJob::Fisherman, CitizenJob::Farmer,
        CitizenJob::Laborer, CitizenJob::Laborer,
    };

    // Find starter WoodHouse IDs for household assignment
    std::vector<uint32_t> starter_homes;
    for (const auto& b : buildings_) {
        if (b.type == BuildingType::WoodHouse) starter_homes.push_back(b.id);
    }

    for (int i = 0; i < 10; ++i) {
        Citizen c;
        c.id = next_id_++;
        c.is_female = (i % 2 == 1);
        c.name = c.is_female ? FEMALE_NAMES[i % 8] : MALE_NAMES[i % 8];
        c.age = 16.0f + rand01() * 14.0f;
        c.job = starter_jobs[i];
        if (!starter_homes.empty()) {
            c.home_id = starter_homes[static_cast<size_t>(i) % starter_homes.size()];
        }

        const float wx = static_cast<float>(cx - 4 + (i % 5) * 2) + 0.5f;
        const float wy = static_cast<float>(cy + 3 + (i / 5)) + 0.5f;
        c.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
        c.yaw = rand01() * 6.28318f;
        c.anim_time = rand01() * 2.0f;
        citizens_.push_back(std::move(c));
    }

    for (int i = 0; i < 6; ++i) {
        Wildlife w;
        w.id = next_id_++;
        w.is_deer = (i < 4);
        const float angle = static_cast<float>(i) * 1.05f;
        const float dist = w.is_deer ? 20.0f : 9.0f;
        const float wx = std::clamp(static_cast<float>(cx) + std::cos(angle) * dist, 4.0f, static_cast<float>(terrain_.width() - 5));
        const float wy = std::clamp(static_cast<float>(cy) + std::sin(angle) * dist, 4.0f, static_cast<float>(terrain_.height() - 5));
        w.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
        w.target = w.pos;
        w.yaw = rand01() * 6.28318f;
        w.anim_time = rand01() * 2.0f;
        wildlife_.push_back(w);
    }
}

void VillageSimulation::populate_forest_and_ore(uint32_t /*seed*/) {
    const int cx = terrain_.width() / 2;
    const int cy = terrain_.height() / 2;

    for (int ty = 3; ty < terrain_.height() - 3; ++ty) {
        for (int tx = 3; tx < terrain_.width() - 3; ++tx) {
            if (terrain_.tile(tx, ty) != TileState::Free) continue;
            const int dx = tx - cx;
            const int dy = ty - cy;
            if (dx * dx + dy * dy < 13 * 13) continue;

            const float r = rand01();
            if (r < 0.044f) {
                NaturalObject o;
                o.id = next_id_++;
                const float sp_r = rand01();
                if (sp_r < 0.42f) o.kind = NaturalKind::OakTree;
                else if (sp_r < 0.68f) o.kind = NaturalKind::PineTree;
                else if (sp_r < 0.90f) o.kind = NaturalKind::BirchTree;
                else o.kind = NaturalKind::AppleTree;
                o.variant = static_cast<uint8_t>(next_rand() % 4);
                o.tx = tx;
                o.ty = ty;
                o.yaw = rand01() * 6.28318f;
                o.scale = 0.8f + rand01() * 0.45f;
                o.yield_amount = 4;
                naturals_.push_back(o);
                terrain_.set_tile(tx, ty, TileState::Tree);
            } else if (r < 0.051f) {
                NaturalObject o;
                o.id = next_id_++;
                o.kind = (rand01() < 0.65f) ? NaturalKind::StoneRock : NaturalKind::IronOre;
                o.tx = tx;
                o.ty = ty;
                o.yaw = rand01() * 6.28318f;
                o.scale = 0.7f + rand01() * 0.5f;
                o.yield_amount = (o.kind == NaturalKind::StoneRock) ? 4 : 3;
                naturals_.push_back(o);
                terrain_.set_tile(tx, ty, (o.kind == NaturalKind::StoneRock) ? TileState::Stone : TileState::Iron);
            } else if (r < 0.057f) {
                // Forest Gatherables (Blueberry, WildHerb, Mushroom, Onion, Root)
                NaturalObject o;
                o.id = next_id_++;
                o.kind = static_cast<NaturalKind>(static_cast<int>(NaturalKind::Blueberry) + (next_rand() % 5));
                o.tx = tx;
                o.ty = ty;
                o.yaw = rand01() * 6.28318f;
                o.scale = 0.85f + rand01() * 0.35f;
                o.yield_amount = 6;
                naturals_.push_back(o);
            }
        }
    }
}

bool VillageSimulation::can_afford(BuildingType type) const {
    const auto& sp = spec(type);
    return resources_.logs >= sp.cost_logs &&
           resources_.stone >= sp.cost_stone &&
           resources_.iron >= sp.cost_iron;
}

bool VillageSimulation::can_place_building(BuildingType type, int tx, int ty, int rotation) const {
    // Authentic Banished: blueprints can ALWAYS be placed regardless of current resources,
    // and trees/stone/iron on the footprint do NOT block placement (they are cleared by Laborers).
    if (type == BuildingType::DirtRoad) {
        return terrain_.in_bounds(tx, ty) && Terrain::is_clearable(terrain_.tile(tx, ty));
    }
    if (type == BuildingType::StoneRoad) {
        if (!terrain_.in_bounds(tx, ty)) return false;
        const TileState s = terrain_.tile(tx, ty);
        return Terrain::is_clearable(s) || s == TileState::Road;
    }
    if (type == BuildingType::WoodBridge) {
        if (!terrain_.in_bounds(tx, ty)) return false;
        const TileState s = terrain_.tile(tx, ty);
        return s == TileState::Water || Terrain::is_clearable(s);
    }
    const auto& sp = spec(type);
    const int fw = (rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
    const int fh = (rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
    const bool allow_water = (type == BuildingType::FishermansDock || type == BuildingType::TradingPost);
    const bool allow_steep = (type == BuildingType::IronMine || type == BuildingType::Tunnel);
    return terrain_.can_place_footprint(tx, ty, fw, fh, allow_water, allow_steep);
}

uint32_t VillageSimulation::place_building(BuildingType type, int tx, int ty, int rotation, uint8_t variant) {
    if (!can_place_building(type, tx, ty, rotation)) return 0;

    auto mark_footprint_naturals = [&](int x0, int y0, int w, int h, bool instant_clear) {
        for (auto& n : naturals_) {
            if (!n.alive) continue;
            if (n.tx >= x0 && n.tx < x0 + w && n.ty >= y0 && n.ty < y0 + h) {
                if (instant_clear) {
                    n.alive = false;
                    if (n.kind == NaturalKind::StoneRock) resources_.stone += n.yield_amount;
                    else if (n.kind == NaturalKind::IronOre) resources_.iron += n.yield_amount;
                    else resources_.logs += n.yield_amount;
                } else {
                    n.marked_for_harvest = true;
                }
            }
        }
    };

    if (type == BuildingType::DirtRoad) {
        mark_footprint_naturals(tx, ty, 1, 1, true);
        terrain_.set_tile(tx, ty, TileState::Road);
        return next_id_++;
    }
    if (type == BuildingType::StoneRoad) {
        mark_footprint_naturals(tx, ty, 1, 1, true);
        if (resources_.stone > 0) resources_.stone -= 1;
        terrain_.set_tile(tx, ty, TileState::StoneRoad);
        return next_id_++;
    }
    if (type == BuildingType::WoodBridge) {
        mark_footprint_naturals(tx, ty, 1, 1, true);
        resources_.logs = std::max(0, resources_.logs - std::min(4, resources_.logs));
        terrain_.set_tile(tx, ty, TileState::Bridge);
        Building b;
        b.id = next_id_++;
        b.type = BuildingType::WoodBridge;
        b.tx = tx;
        b.ty = ty;
        b.rotation = rotation & 3;
        b.build_progress = spec(type).work_required;
        b.complete = true;
        buildings_.push_back(b);
        return b.id;
    }

    const auto& sp = spec(type);
    const int fw = (rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
    const int fh = (rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;

    // Mark any trees/rocks/iron inside the footprint for automatic clearing (Stage 1)
    mark_footprint_naturals(tx, ty, fw, fh, false);

    Building b;
    b.id = next_id_++;
    b.type = type;
    b.tx = tx;
    b.ty = ty;
    b.rotation = rotation & 3;
    b.width = fw;
    b.height = fh;
    b.variant = variant;
    b.cost_logs = sp.cost_logs;
    b.cost_stone = sp.cost_stone;
    b.cost_iron = sp.cost_iron;
    b.delivered_logs = 0;
    b.delivered_stone = 0;
    b.delivered_iron = 0;
    b.build_progress = 0.0f;
    b.complete = false;
    if (type == BuildingType::IronMine) b.remaining_yield = unlimited_mines_ ? -1 : 400;
    else if (type == BuildingType::Quarry) b.remaining_yield = unlimited_mines_ ? -1 : 300;
    buildings_.push_back(b);

    for (int y = ty; y < ty + fh; ++y) {
        for (int x = tx; x < tx + fw; ++x) {
            if (terrain_.tile(x, y) != TileState::Water) {
                terrain_.set_tile(x, y, TileState::Building);
            }
        }
    }
    return b.id;
}

bool VillageSimulation::can_place_rect_building(BuildingType type, int tx, int ty, int w, int h) const {
    if (!is_resizable(type)) return false;
    const int min_s = (type == BuildingType::StorageYard) ? 2 : 4;
    const int max_s = (type == BuildingType::StorageYard) ? 10
                    : (type == BuildingType::CropField || type == BuildingType::Orchard) ? 15 : 20;
    if (w < min_s || h < min_s || w > max_s || h > max_s) return false;
    return terrain_.can_place_footprint(tx, ty, w, h, false, false);
}

uint32_t VillageSimulation::place_rect_building(BuildingType type, int tx, int ty, int w, int h, uint8_t variant) {
    if (!can_place_rect_building(type, tx, ty, w, h)) return 0;
    const auto& sp = spec(type);

    for (auto& n : naturals_) {
        if (n.alive && n.tx >= tx && n.tx < tx + w && n.ty >= ty && n.ty < ty + h) {
            n.marked_for_harvest = true;
        }
    }

    Building b;
    b.id = next_id_++;
    b.type = type;
    b.tx = tx;
    b.ty = ty;
    b.rotation = 0;
    b.width = w;
    b.height = h;
    b.variant = variant;
    b.cost_logs = sp.cost_logs;
    b.cost_stone = sp.cost_stone;
    b.cost_iron = sp.cost_iron;
    b.delivered_logs = 0;
    b.delivered_stone = 0;
    b.delivered_iron = 0;
    b.build_progress = 0.0f;
    b.complete = false;
    buildings_.push_back(b);

    for (int y = ty; y < ty + h; ++y) {
        for (int x = tx; x < tx + w; ++x) {
            terrain_.set_tile(x, y, TileState::Building);
        }
    }
    push_event(std::string(sp.name) + " " + std::to_string(w) + "x" + std::to_string(h) + " demarcado.");
    return b.id;
}

bool VillageSimulation::upgrade_building(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id != building_id) continue;
        if (!b.complete || b.type != BuildingType::WoodHouse) return false;
        const auto& wsp = spec(BuildingType::WoodHouse);
        const auto& ssp = spec(BuildingType::StoneHouse);
        b.cost_logs = std::max(0, ssp.cost_logs - wsp.cost_logs / 2);
        b.cost_stone = std::max(0, ssp.cost_stone - wsp.cost_stone / 2);
        b.cost_iron = std::max(0, ssp.cost_iron);
        b.delivered_logs = 0;
        b.delivered_stone = 0;
        b.delivered_iron = 0;
        b.type = BuildingType::StoneHouse;
        b.complete = false;
        b.build_progress = 0.0f;
        push_event("Upgrade iniciado: Wood House #" + std::to_string(b.id) + " -> Stone House!");
        return true;
    }
    return false;
}

int VillageSimulation::place_road_line(int x0, int y0, int x1, int y1, bool stone_road) {
    int placed = 0;
    auto try_road = [&](int x, int y) {
        if (!terrain_.in_bounds(x, y)) return;
        const TileState ts = terrain_.tile(x, y);
        if (stone_road) {
            if (Terrain::is_clearable(ts) || ts == TileState::Road) {
                for (auto& n : naturals_) {
                    if (n.alive && n.tx == x && n.ty == y) {
                        n.alive = false;
                        if (n.kind == NaturalKind::StoneRock) resources_.stone += n.yield_amount;
                        else if (n.kind == NaturalKind::IronOre) resources_.iron += n.yield_amount;
                        else resources_.logs += n.yield_amount;
                    }
                }
                if (resources_.stone > 0) --resources_.stone;
                terrain_.set_tile(x, y, TileState::StoneRoad);
                ++placed;
            }
        } else if (Terrain::is_clearable(ts)) {
            for (auto& n : naturals_) {
                if (n.alive && n.tx == x && n.ty == y) {
                    n.alive = false;
                    if (n.kind == NaturalKind::StoneRock) resources_.stone += n.yield_amount;
                    else if (n.kind == NaturalKind::IronOre) resources_.iron += n.yield_amount;
                    else resources_.logs += n.yield_amount;
                }
            }
            terrain_.set_tile(x, y, TileState::Road);
            ++placed;
        }
    };
    const int sx = (x1 >= x0) ? 1 : -1;
    for (int x = x0; x != x1 + sx; x += sx) try_road(x, y0);
    const int sy = (y1 >= y0) ? 1 : -1;
    for (int y = y0; y != y1 + sy; y += sy) try_road(x1, y);
    roads_built_ += placed;
    return placed;
}

int VillageSimulation::place_bridge_line(int x0, int y0, int x1, int y1) {
    int placed = 0;
    const bool horiz = std::abs(x1 - x0) >= std::abs(y1 - y0);
    const int rot = horiz ? 0 : 1;
    auto try_bridge = [&](int x, int y) {
        if (can_place_building(BuildingType::WoodBridge, x, y, rot)) {
            if (place_building(BuildingType::WoodBridge, x, y, rot) != 0) ++placed;
        }
    };
    if (horiz) {
        const int sx = (x1 >= x0) ? 1 : -1;
        for (int x = x0; x != x1 + sx; x += sx) try_bridge(x, y0);
    } else {
        const int sy = (y1 >= y0) ? 1 : -1;
        for (int y = y0; y != y1 + sy; y += sy) try_bridge(x0, y);
    }
    if (placed > 0) {
        ++bridges_built_;
        push_event("Ponte de madeira construida (" + std::to_string(placed) + " segmentos).");
    }
    return placed;
}

int VillageSimulation::place_tunnel_line(int x0, int y0, int x1, int y1) {
    int placed = 0;
    const bool horiz = std::abs(x1 - x0) >= std::abs(y1 - y0);
    const int rot = horiz ? 0 : 1;
    std::vector<GridPos> pts;
    if (horiz) {
        const int sx = (x1 >= x0) ? 1 : -1;
        for (int x = x0; x != x1 + sx; x += sx) pts.push_back({x, y0});
    } else {
        const int sy = (y1 >= y0) ? 1 : -1;
        for (int y = y0; y != y1 + sy; y += sy) pts.push_back({x0, y});
    }
    if (pts.size() < 2) return 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        const int tx = pts[i].x;
        const int ty = pts[i].y;
        if (!terrain_.in_bounds(tx, ty)) continue;
        const TileState ts = terrain_.tile(tx, ty);
        if (ts == TileState::Water || ts == TileState::Building) continue;
        if (resources_.stone < 4) break;
        resources_.stone -= 4;
        terrain_.set_tile(tx, ty, TileState::Tunnel);
        ++placed;
        // Place Tunnel entrance/exit portal meshes at start and end!
        if (i == 0 || i + 1 == pts.size()) {
            Building b;
            b.id = next_id_++;
            b.type = BuildingType::Tunnel;
            b.tx = tx;
            b.ty = ty;
            b.rotation = (i == 0) ? rot : ((rot + 2) & 3);
            b.width = 1;
            b.height = 1;
            b.build_progress = spec(BuildingType::Tunnel).work_required;
            b.complete = true;
            buildings_.push_back(b);
        }
    }
    if (placed > 0) {
        ++tunnels_built_;
        push_event("Tunel escavado na montanha (" + std::to_string(placed) + " blocos)!");
    }
    return placed;
}

bool VillageSimulation::mark_building_demolish(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id == building_id) {
            b.marked_for_demolish = !b.marked_for_demolish;
            push_event(std::string(b.marked_for_demolish ? "Marcado para demolicao: " : "Demolicao cancelada: ") +
                       spec(b.type).name + ".");
            return true;
        }
    }
    return false;
}

int VillageSimulation::mark_area_filtered(int x0, int y0, int x1, int y1, HarvestFilter filter) {
    const int min_x = std::min(x0, x1);
    const int max_x = std::max(x0, x1);
    const int min_y = std::min(y0, y1);
    const int max_y = std::max(y0, y1);
    int affected = 0;

    if (filter == HarvestFilter::RoadsOnly) {
        for (int y = min_y; y <= max_y; ++y) {
            for (int x = min_x; x <= max_x; ++x) {
                const TileState ts = terrain_.tile(x, y);
                if (ts == TileState::Road || ts == TileState::StoneRoad) {
                    terrain_.set_tile(x, y, TileState::Free);
                    ++affected;
                }
            }
        }
        return affected;
    }

    if (filter == HarvestFilter::Priority) {
        for (auto& b : buildings_) {
            if (b.tx >= min_x && b.tx <= max_x && b.ty >= min_y && b.ty <= max_y) {
                b.high_priority = true;
                ++affected;
            }
        }
        for (auto& n : naturals_) {
            if (n.alive && n.marked_for_harvest && n.tx >= min_x && n.tx <= max_x && n.ty >= min_y && n.ty <= max_y) {
                n.high_priority = true;
                ++affected;
            }
        }
        if (affected > 0) push_event("Prioridade elevada em " + std::to_string(affected) + " alvos.");
        return affected;
    }

    if (filter == HarvestFilter::Cancel) {
        for (auto& n : naturals_) {
            if (n.alive && n.marked_for_harvest && n.tx >= min_x && n.tx <= max_x && n.ty >= min_y && n.ty <= max_y) {
                n.marked_for_harvest = false;
                n.high_priority = false;
                ++affected;
            }
        }
        for (auto& b : buildings_) {
            if (b.marked_for_demolish && b.tx >= min_x && b.tx <= max_x && b.ty >= min_y && b.ty <= max_y) {
                b.marked_for_demolish = false;
                ++affected;
            }
        }
        return affected;
    }

    for (auto& n : naturals_) {
        if (!n.alive || n.tx < min_x || n.tx > max_x || n.ty < min_y || n.ty > max_y) continue;
        const bool is_tree = (n.kind == NaturalKind::OakTree || n.kind == NaturalKind::AppleTree ||
                              n.kind == NaturalKind::BirchTree || n.kind == NaturalKind::PineTree);
        bool match = (filter == HarvestFilter::All);
        if (filter == HarvestFilter::TreesOnly && is_tree) match = true;
        if (filter == HarvestFilter::StoneOnly && n.kind == NaturalKind::StoneRock) match = true;
        if (filter == HarvestFilter::IronOnly && n.kind == NaturalKind::IronOre) match = true;
        if (match && !n.marked_for_harvest) {
            n.marked_for_harvest = true;
            ++affected;
        }
    }
    return affected;
}

const char* VillageSimulation::disease_name(uint8_t disease_id) {
    static const char* NAMES[12] = {
        "Cholera", "Diptheria", "Dysentery", "Influenza", "Measles", "Mumps",
        "Plague", "Scarlet Fever", "Smallpox", "Tuberculosis", "Typhus", "Yellow Fever"
    };
    return NAMES[disease_id % 12];
}

bool VillageSimulation::trigger_crop_infestation(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (!b.complete || b.infested) continue;
        if (b.type != BuildingType::CropField && b.type != BuildingType::Orchard && b.type != BuildingType::Pasture) continue;
        if (building_id != 0 && b.id != building_id) continue;
        b.infested = true;
        push_event(std::string("Praga detectada em ") + spec(b.type).name + " #" + std::to_string(b.id) + "!");
        return true;
    }
    return false;
}

bool VillageSimulation::clear_infestation(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id == building_id && b.infested) {
            b.infested = false;
            b.crop_growth = 0.0f;
            push_event(std::string("Praga limpa em ") + spec(b.type).name + " #" + std::to_string(b.id) + ".");
            return true;
        }
    }
    return false;
}

uint32_t VillageSimulation::find_citizen_at(float wx, float wy) const {
    float best_d2 = 1.96f; // 1.4 tile radius
    uint32_t best_id = 0;
    for (const auto& c : citizens_) {
        const float dx = c.pos.x - wx;
        const float dy = c.pos.y - wy;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best_id = c.id;
        }
    }
    return best_id;
}

const Citizen* VillageSimulation::find_citizen_by_id(uint32_t id) const {
    for (const auto& c : citizens_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

int VillageSimulation::unlocked_crop_count() const {
    int n = 0;
    for (bool v : unlocked_crops_) if (v) ++n;
    return n;
}

int VillageSimulation::unlocked_orchard_count() const {
    int n = 0;
    for (bool v : unlocked_orchards_) if (v) ++n;
    return n;
}

bool VillageSimulation::buy_seed_or_livestock(int kind) {
    if (!trader_boat_.active || !trader_boat_.docked) return false;
    const int cost_fw = (kind == 2) ? 20 : 15; // Firewood barter cost
    if (resources_.firewood < cost_fw) return false;
    if (kind == 0) {
        for (uint8_t i = 0; i < 8; ++i) {
            const uint8_t idx = static_cast<uint8_t>((trader_boat_.offered_crop_seed + i) % 8);
            if (!unlocked_crops_[idx]) {
                resources_.firewood -= cost_fw;
                unlocked_crops_[idx] = true;
                push_event(std::string("Semente desbloqueada no comercio: ") + crop_name(idx) + "!");
                return true;
            }
        }
        return false;
    }
    if (kind == 1) {
        for (uint8_t i = 0; i < 8; ++i) {
            const uint8_t idx = static_cast<uint8_t>((trader_boat_.offered_orchard_seed + i) % 8);
            if (!unlocked_orchards_[idx]) {
                resources_.firewood -= cost_fw;
                unlocked_orchards_[idx] = true;
                push_event(std::string("Muda de pomar desbloqueada: ") + orchard_name(idx) + "!");
                return true;
            }
        }
        return false;
    }
    if (kind == 2) {
        static const char* LNAMES[3] = {"Cattle", "Sheep", "Chickens"};
        for (uint8_t i = 0; i < 3; ++i) {
            const uint8_t idx = static_cast<uint8_t>((trader_boat_.offered_livestock + i) % 3);
            if (!unlocked_livestock_[idx]) {
                resources_.firewood -= cost_fw;
                unlocked_livestock_[idx] = true;
                push_event(std::string("Rebanho desbloqueado: ") + LNAMES[idx] + "!");
                return true;
            }
        }
        return false;
    }
    return false;
}

bool VillageSimulation::demolish_building(uint32_t building_id) {
    for (size_t i = 0; i < buildings_.size(); ++i) {
        if (buildings_[i].id != building_id) continue;
        const auto b = buildings_[i];
        const auto& sp = spec(b.type);
        const int fw = building_width(b);
        const int fh = building_height(b);
        for (int y = b.ty; y < b.ty + fh; ++y) {
            for (int x = b.tx; x < b.tx + fw; ++x) {
                if (b.type == BuildingType::WoodBridge) {
                    const float h = terrain_.height_at_world(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                    terrain_.set_tile(x, y, h < 0.05f ? TileState::Water : TileState::Free);
                } else {
                    terrain_.set_tile(x, y, TileState::Free);
                }
            }
        }
        // Authentic Banished: incomplete site refunds 100% of delivered materials; completed building refunds 50%
        if (!b.complete) {
            resources_.logs += b.delivered_logs;
            resources_.stone += b.delivered_stone;
            resources_.iron += b.delivered_iron;
        } else {
            resources_.logs += sp.cost_logs / 2;
            resources_.stone += sp.cost_stone / 2;
        }
        resources_.iron += sp.cost_iron / 2;
        // Remove any livestock owned by demolished Pasture
        livestock_.erase(std::remove_if(livestock_.begin(), livestock_.end(),
            [building_id](const Livestock& a) { return a.pasture_id == building_id; }), livestock_.end());
        for (auto& c : citizens_) {
            if (c.home_id == building_id) c.home_id = 0;
        }
        buildings_.erase(buildings_.begin() + static_cast<std::ptrdiff_t>(i));
        push_event(std::string("Demolido: ") + sp.name + " (50% materiais recuperados).");
        return true;
    }
    return false;
}

bool VillageSimulation::toggle_building_pause(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id == building_id) {
            b.work_paused = !b.work_paused;
            return true;
        }
    }
    return false;
}

bool VillageSimulation::cycle_building_variant(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id == building_id) {
            int mod = 3;
            if (b.type == BuildingType::CropField || b.type == BuildingType::Orchard) mod = 8;
            else if (b.type == BuildingType::Blacksmith || b.type == BuildingType::IronMine) mod = 2;
            b.variant = static_cast<uint8_t>((b.variant + 1) % mod);
            if (b.type == BuildingType::Pasture) {
                for (auto& a : livestock_) {
                    if (a.pasture_id == building_id) a.species = b.variant % 3;
                }
            }
            return true;
        }
    }
    return false;
}

void VillageSimulation::push_event(const std::string& msg, EventCategory cat,
                                   float wx, float wy, bool has_pos) {
    event_log_.push_back("[Ano " + std::to_string(year_) + "] " + msg);
    if (event_log_.size() > 40) {
        event_log_.erase(event_log_.begin());
    }
    GameEvent ev;
    ev.id = next_id_++;
    ev.category = cat;
    ev.text = "[Y" + std::to_string(year_) + "] " + msg;
    ev.wx = wx;
    ev.wy = wy;
    ev.has_pos = has_pos;
    ev.age_sec = 0.0f;
    rich_events_.push_back(std::move(ev));
    if (rich_events_.size() > 60) {
        rich_events_.erase(rich_events_.begin());
    }
}

bool VillageSimulation::adjust_building_workers(uint32_t building_id, int delta) {
    for (auto& b : buildings_) {
        if (b.id != building_id) continue;
        const int max_w = std::max(1, spec(b.type).max_workers);
        b.target_workers = std::clamp(b.target_workers + delta, 0, max_w);
        return true;
    }
    return false;
}

bool VillageSimulation::harvest_now(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (b.id != building_id || !b.complete) continue;
        if (b.type != BuildingType::CropField && b.type != BuildingType::Orchard) return false;
        const int area = building_width(b) * building_height(b);
        const int yield = std::max(10, static_cast<int>(static_cast<float>(area) * 1.4f * std::max(0.25f, b.crop_growth)));
        add_food((b.type == BuildingType::Orchard) ? 3 : 1, yield);
        b.season_produced += yield;
        cur_flow_.food_produced += yield;
        b.crop_growth = 0.0f;
        push_event("Colheita manual: +" + std::to_string(yield) + " comida!", EventCategory::Town,
                   static_cast<float>(b.tx) + 2.0f, static_cast<float>(b.ty) + 2.0f, true);
        return true;
    }
    return false;
}

int VillageSimulation::pasture_animal_count(uint32_t building_id) const {
    int cnt = 0;
    for (const auto& a : livestock_) {
        if (a.pasture_id == building_id) ++cnt;
    }
    return cnt;
}

bool VillageSimulation::set_pasture_limit(uint32_t building_id, int max_animals) {
    for (auto& b : buildings_) {
        if (b.id != building_id || b.type != BuildingType::Pasture) continue;
        const int area = building_width(b) * building_height(b);
        const int cap = std::max(4, area / 12);
        b.pasture_max_animals = std::clamp(max_animals, 1, cap);
        return true;
    }
    return false;
}

bool VillageSimulation::split_pasture(uint32_t building_id) {
    const Building* src = find_building_by_id(building_id);
    if (!src || !src->complete || src->type != BuildingType::Pasture) return false;
    const int cur = pasture_animal_count(building_id);
    if (cur < 2) return false;
    Building* dst = nullptr;
    for (auto& b : buildings_) {
        if (b.id != building_id && b.complete && b.type == BuildingType::Pasture && pasture_animal_count(b.id) == 0) {
            dst = &b;
            break;
        }
    }
    if (!dst) return false;
    dst->variant = src->variant;
    int moved = 0;
    const int half = cur / 2;
    const float dcx = static_cast<float>(dst->tx) + static_cast<float>(building_width(*dst)) * 0.5f;
    const float dcy = static_cast<float>(dst->ty) + static_cast<float>(building_height(*dst)) * 0.5f;
    for (auto& a : livestock_) {
        if (a.pasture_id == building_id && moved < half) {
            a.pasture_id = dst->id;
            a.pos = {dcx, dcy, terrain_.height_at_world(dcx, dcy)};
            a.target = a.pos;
            ++moved;
        }
    }
    push_event("Rebanho dividido: " + std::to_string(moved) + " animais movidos!", EventCategory::Town, dcx, dcy, true);
    return moved > 0;
}

int VillageSimulation::trade_value(int item_id) {
    // Official Banished Template\RawMaterial*_value.crs trade values
    static constexpr int VALUES[14] = {
        1,    // 0: Food
        2,    // 1: Logs
        4,    // 2: Firewood
        4,    // 3: Herbs
        5,    // 4: Iron
        6,    // 5: Coal
        7,    // 6: Stone
        8,    // 7: Iron Tools
        8,    // 8: Ale
        15,   // 9: Hide/Wool Coats
        20,   // 10: Warm Coats
        2500, // 11: Crop Seed
        2500, // 12: Orchard Seed
        600,  // 13: Livestock
    };
    if (item_id < 0 || item_id >= 14) return 1;
    return VALUES[item_id];
}

const char* VillageSimulation::trade_item_name(int item_id) {
    static const char* NAMES[14] = {
        "Food", "Logs", "Firewood", "Herbs", "Iron", "Coal", "Stone",
        "Tools", "Ale", "Coats", "Warm Coats", "Crop Seed", "Orchard Seed", "Livestock"
    };
    if (item_id < 0 || item_id >= 14) return "Item";
    return NAMES[item_id];
}

int VillageSimulation::trading_post_stock(int item_id) const {
    if (item_id < 0 || item_id >= static_cast<int>(trade_post_inv_.size())) return 0;
    return trade_post_inv_[static_cast<size_t>(item_id)];
}

bool VillageSimulation::transfer_trading_post_stock(int item_id, int delta) {
    if (item_id < 0 || item_id >= static_cast<int>(trade_post_inv_.size()) || delta == 0) return false;
    int* town_ptr = nullptr;
    switch (item_id) {
        case 0: town_ptr = &resources_.food; break;
        case 1: town_ptr = &resources_.logs; break;
        case 2: town_ptr = &resources_.firewood; break;
        case 3: town_ptr = &resources_.herbs; break;
        case 4: town_ptr = &resources_.iron; break;
        case 5: town_ptr = &resources_.coal; break;
        case 6: town_ptr = &resources_.stone; break;
        case 7: town_ptr = &resources_.tools; break;
        case 8: town_ptr = &resources_.ale; break;
        case 9: town_ptr = &resources_.coats; break;
        case 10: town_ptr = &resources_.warm_coats; break;
        default: return false;
    }
    int& dock = trade_post_inv_[static_cast<size_t>(item_id)];
    if (delta > 0) {
        const int mv = std::min(delta, *town_ptr);
        if (mv <= 0) return false;
        *town_ptr -= mv;
        dock += mv;
    } else {
        const int mv = std::min(-delta, dock);
        if (mv <= 0) return false;
        dock -= mv;
        *town_ptr += mv;
    }
    return true;
}

bool VillageSimulation::execute_value_trade(int buy_item, int buy_qty, int sell_item, int sell_qty, bool is_order) {
    if (!trader_boat_.docked || buy_qty <= 0 || sell_qty <= 0) return false;
    if (sell_item < 0 || sell_item >= static_cast<int>(trade_post_inv_.size())) return false;
    const int base_buy = trade_value(buy_item) * buy_qty;
    const int buy_cost = is_order ? ((base_buy * 125 + 99) / 100) : base_buy; // +25% custom order surcharge
    const int sell_val = trade_value(sell_item) * sell_qty;
    if (sell_val < buy_cost) return false;

    // Pull from TradingPost dock inventory first, then fallback to town stock if player hasn't pre-stocked
    int from_dock = std::min(trade_post_inv_[static_cast<size_t>(sell_item)], sell_qty);
    int rem = sell_qty - from_dock;
    int* town_sell = nullptr;
    switch (sell_item) {
        case 0: town_sell = &resources_.food; break;
        case 1: town_sell = &resources_.logs; break;
        case 2: town_sell = &resources_.firewood; break;
        case 3: town_sell = &resources_.herbs; break;
        case 4: town_sell = &resources_.iron; break;
        case 5: town_sell = &resources_.coal; break;
        case 6: town_sell = &resources_.stone; break;
        case 7: town_sell = &resources_.tools; break;
        case 8: town_sell = &resources_.ale; break;
        case 9: town_sell = &resources_.coats; break;
        case 10: town_sell = &resources_.warm_coats; break;
        default: return false;
    }
    if (rem > *town_sell) return false;
    trade_post_inv_[static_cast<size_t>(sell_item)] -= from_dock;
    *town_sell -= rem;

    switch (buy_item) {
        case 0: add_food(1, buy_qty); break;
        case 1: resources_.logs += buy_qty; break;
        case 2: resources_.firewood += buy_qty; break;
        case 3: resources_.herbs += buy_qty; break;
        case 4: resources_.iron += buy_qty; break;
        case 5: resources_.coal += buy_qty; break;
        case 6: resources_.stone += buy_qty; break;
        case 7: add_tools(false, buy_qty); break;
        case 8: resources_.ale += buy_qty; break;
        case 9: add_coats(1, buy_qty); break;
        case 10: add_coats(2, buy_qty); break;
        case 11: unlocked_crops_[trader_boat_.offered_crop_seed % 8] = true; break;
        case 12: unlocked_orchards_[trader_boat_.offered_orchard_seed % 8] = true; break;
        case 13: unlocked_livestock_[trader_boat_.offered_livestock % 3] = true; break;
        default: break;
    }
    ++trades_completed_;
    push_event(std::string("Escambo concluido: ") + std::to_string(sell_qty) + " " + trade_item_name(sell_item) +
               " -> " + std::to_string(buy_qty) + " " + trade_item_name(buy_item) +
               (is_order ? " (+25% pedido)" : ""), EventCategory::Town, trader_boat_.x, trader_boat_.y, true);
    return true;
}

bool VillageSimulation::dismiss_trader_boat() {
    if (!trader_boat_.active || !trader_boat_.docked) return false;
    trader_boat_.docked = false;
    trader_boat_.departing = true;
    push_event("Barco mercador dispensado da doca.", EventCategory::Town, trader_boat_.x, trader_boat_.y, true);
    return true;
}

void VillageSimulation::trigger_nomads(int count) {
    pending_nomads_ = std::clamp(count, 1, 20);
    push_event(std::to_string(pending_nomads_) + " Nomades chegaram a Prefeitura aguardando decisao!");
}

int VillageSimulation::accept_nomads() {
    if (pending_nomads_ <= 0) return 0;
    const int n = pending_nomads_;
    pending_nomads_ = 0;
    const float cx = static_cast<float>(terrain_.width()) * 0.5f;
    const float cy = static_cast<float>(terrain_.height()) * 0.5f;
    for (int i = 0; i < n && citizens_.size() < 80; ++i) {
        Citizen c;
        c.id = next_id_++;
        c.is_female = (next_rand() % 2 == 1);
        c.name = c.is_female ? FEMALE_NAMES[c.id % 8] : MALE_NAMES[c.id % 8];
        c.age = 16.0f + rand01() * 18.0f;
        c.job = CitizenJob::Laborer;
        c.is_nomad = true;
        const float wx = cx - 3.0f + rand01() * 6.0f;
        const float wy = cy - 3.0f + rand01() * 6.0f;
        c.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
        c.yaw = rand01() * 6.28318f;
        citizens_.push_back(std::move(c));
    }
    push_event(std::to_string(n) + " Nomades aceitos na vila!");
    return n;
}

void VillageSimulation::deny_nomads() {
    if (pending_nomads_ > 0) {
        push_event("Grupo de " + std::to_string(pending_nomads_) + " Nomades recusado.");
        pending_nomads_ = 0;
    }
}

uint32_t VillageSimulation::find_building_at(float wx, float wy) const {
    const int tx = static_cast<int>(std::floor(wx));
    const int ty = static_cast<int>(std::floor(wy));
    for (const auto& b : buildings_) {
        const int fw = building_width(b);
        const int fh = building_height(b);
        if (tx >= b.tx && tx < b.tx + fw && ty >= b.ty && ty < b.ty + fh) {
            return b.id;
        }
    }
    return 0;
}

const Building* VillageSimulation::find_building_by_id(uint32_t id) const {
    for (const auto& b : buildings_) {
        if (b.id == id) return &b;
    }
    return nullptr;
}

int VillageSimulation::mark_harvest_area(int cx, int cy, int radius) {
    int count = 0;
    const int r2 = radius * radius;
    for (auto& n : naturals_) {
        if (!n.alive || n.marked_for_harvest) continue;
        const int dx = n.tx - cx;
        const int dy = n.ty - cy;
        if (dx * dx + dy * dy <= r2) {
            n.marked_for_harvest = true;
            ++count;
        }
    }
    return count;
}

int VillageSimulation::mark_harvest_rect(int x0, int y0, int x1, int y1) {
    const int min_x = std::min(x0, x1);
    const int max_x = std::max(x0, x1);
    const int min_y = std::min(y0, y1);
    const int max_y = std::max(y0, y1);
    int count = 0;
    for (auto& n : naturals_) {
        if (!n.alive || n.marked_for_harvest) continue;
        if (n.tx >= min_x && n.tx <= max_x && n.ty >= min_y && n.ty <= max_y) {
            n.marked_for_harvest = true;
            ++count;
        }
    }
    return count;
}

const char* VillageSimulation::job_name(CitizenJob job) {
    static const char* NAMES[static_cast<size_t>(CitizenJob::Count)] = {
        "Laborer", "Builder", "Woodcutter", "Gatherer", "Forester",
        "Blacksmith", "Fisherman", "Tailor", "Farmer", "Cleric",
        "Teacher", "Herbalist", "Physician", "Herdsman", "Trader",
        "Hunter", "Brewer", "Miner", "Stonecutter", "Vendor",
    };
    return NAMES[static_cast<size_t>(job) % static_cast<size_t>(CitizenJob::Count)];
}

int VillageSimulation::profession_count(CitizenJob job) const {
    int n = 0;
    for (const auto& c : citizens_) {
        if (c.job == job) ++n;
    }
    return n;
}

bool VillageSimulation::adjust_profession(CitizenJob job, int delta) {
    if (job == CitizenJob::Laborer || delta == 0) return false;
    if (delta > 0) {
        int moved = 0;
        for (auto& c : citizens_) {
            if (c.job == CitizenJob::Laborer) {
                c.job = job;
                ++moved;
                if (moved >= delta) break;
            }
        }
        return moved > 0;
    } else {
        int moved = 0;
        for (auto& c : citizens_) {
            if (c.job == job) {
                c.job = CitizenJob::Laborer;
                ++moved;
                if (moved >= -delta) break;
            }
        }
        return moved > 0;
    }
}

std::string VillageSimulation::inspect_at(float wx, float wy) const {
    // Check citizens first (radius 1.4)
    for (const auto& c : citizens_) {
        const float dx = c.pos.x - wx;
        const float dy = c.pos.y - wy;
        if (dx * dx + dy * dy <= 1.96f) {
            static const char* TASK_NAMES[] = {"Idle", "Walking to Build", "Building", "Walking to Harvest", "Harvesting", "Walking to Work", "Working", "Strolling"};
            std::ostringstream oss;
            oss << "Cidadao: " << c.name << " (" << (c.is_female ? "F" : "M")
                << ", idade " << static_cast<int>(c.age)
                << ", " << (c.is_student ? "Estudante" : job_name(c.job))
                << (c.educated ? " [Educado]" : "")
                << (c.is_sick ? " [DOENTE]" : "")
                << ") | Tarefa: " << TASK_NAMES[static_cast<size_t>(c.task) % 8]
                << " | Saude: " << static_cast<int>(c.health * 100.0f) << "% | Felicidade: "
                << static_cast<int>(c.happiness * 100.0f) << "%";
            return oss.str();
        }
    }

    // Check buildings
    const int tx = static_cast<int>(std::floor(wx));
    const int ty = static_cast<int>(std::floor(wy));
    for (const auto& b : buildings_) {
        const auto& sp = spec(b.type);
        const int fw = building_width(b);
        const int fh = building_height(b);
        if (tx >= b.tx && tx < b.tx + fw && ty >= b.ty && ty < b.ty + fh) {
            std::ostringstream oss;
            oss << "Edificio: " << sp.name << " (#" << b.id << ", " << fw << "x" << fh << ") | Status: ";
            if (b.complete) {
                oss << "Concluido";
                if (sp.housing_capacity > 0) {
                    int occ = 0;
                    for (const auto& c : citizens_) if (c.home_id == b.id) ++occ;
                    oss << " | Moradores: " << occ << "/" << sp.housing_capacity;
                }
                if (b.type == BuildingType::CropField) {
                    oss << " | Safra (" << crop_name(b.variant) << "): "
                        << static_cast<int>(b.crop_growth * 100.0f) << "%";
                } else if (b.type == BuildingType::Orchard) {
                    oss << " | Pomar (" << orchard_name(b.variant) << "): "
                        << static_cast<int>(b.crop_growth * 100.0f) << "%";
                } else if (b.type == BuildingType::Pasture) {
                    static const char* SP_NAMES[3] = {"Vacas", "Ovelhas", "Galinhas"};
                    int cnt = 0;
                    for (const auto& a : livestock_) if (a.pasture_id == b.id) ++cnt;
                    oss << " | Rebanho (" << SP_NAMES[b.variant % 3] << "): " << cnt << "/" << std::max(4, (fw * fh) / 8);
                } else if (b.type == BuildingType::IronMine || b.type == BuildingType::Quarry) {
                    oss << " | Deposito: " << (b.remaining_yield < 0 ? std::string("Ilimitado") : std::to_string(b.remaining_yield));
                } else if (sp.max_workers > 0) {
                    oss << " | Vagas: " << sp.max_workers;
                }
            } else {
                const int pct = static_cast<int>(100.0f * b.build_progress / std::max(0.1f, sp.work_required));
                oss << "Em Obra (" << pct << "%, Estagio " << (pct < 50 ? "1/2" : "2/2") << ")";
            }
            return oss.str();
        }
    }
    return {};
}

float VillageSimulation::temperature_c() const {
    static constexpr float TEMPS[12] = {6.0f, 12.0f, 17.0f, 22.0f, 26.0f, 21.0f, 14.0f, 9.0f, 3.0f, -3.0f, -8.0f, -2.0f};
    const float offset = (climate_mode_ == 0) ? 4.0f : ((climate_mode_ == 2) ? -5.0f : 0.0f);
    return TEMPS[month_index_ % 12] + offset;
}

float VillageSimulation::climate_snow_severity() const {
    // Exact decompiled tail floats from Game\Climate\Mild/Fair/Harsh_resource.crs
    if (climate_mode_ == 0) return 0.1f;
    if (climate_mode_ == 2) return 0.6f;
    return 0.4f;
}

void VillageSimulation::record_history_sample() {
    HistorySample s;
    s.year = year_;
    s.population = static_cast<int>(citizens_.size());
    s.food = resources_.food;
    s.logs = resources_.logs;
    s.firewood = resources_.firewood;
    s.stone = resources_.stone;
    s.iron = resources_.iron;
    s.tools = resources_.tools;
    s.coats = resources_.coats;
    if (!citizens_.empty()) {
        float sh = 0.0f, sp = 0.0f;
        for (const auto& c : citizens_) { sh += c.health; sp += c.happiness; }
        s.avg_health = static_cast<int>(100.0f * sh / static_cast<float>(citizens_.size()));
        s.avg_happiness = static_cast<int>(100.0f * sp / static_cast<float>(citizens_.size()));
    }
    history_.push_back(s);
    if (history_.size() > 100) history_.erase(history_.begin());
}

int VillageSimulation::load_achievements(const io::VirtualFS& vfs) {
    achievements_.clear();
    asset::StringTable st;
    if (!st.load(vfs, "Dialog\\StringTable_achievement.crs")) return 0;
    for (const auto& kv : st.entries()) {
        const std::string& k = kv.first;
        if (k.size() > 4 && k.compare(k.size() - 4, 4, "Desc") == 0) continue;
        AchievementEntry e;
        e.key = k;
        e.title = kv.second;
        if (const auto* d = st.find(k + "Desc")) e.description = *d;
        achievements_.push_back(std::move(e));
    }
    return static_cast<int>(achievements_.size());
}

int VillageSimulation::unlocked_achievement_count() const {
    int n = 0;
    for (const auto& a : achievements_) if (a.unlocked) ++n;
    return n;
}

void VillageSimulation::update_achievements() {
    if (achievements_.empty()) return;
    const int pop = static_cast<int>(citizens_.size());
    const int edu = educated_count();
    const int bld = completed_building_count();
    auto check_unlock = [&](const char* key, bool cond) {
        if (!cond) return;
        for (auto& a : achievements_) {
            if (a.key == key && !a.unlocked) {
                a.unlocked = true;
                push_event("Conquista desbloqueada: " + a.title + "!");
                break;
            }
        }
    };
    check_unlock("Settlement", pop >= 20);
    check_unlock("Village", pop >= 40);
    check_unlock("Town", pop >= 48);
    check_unlock("Educated", pop >= 10 && edu >= pop);
    check_unlock("Builder", bld >= 10);
    check_unlock("MasterBuilder", bld >= 20);
    check_unlock("Lumberjack", resources_.logs >= 150 || resources_.firewood >= 200);
    check_unlock("Miner", resources_.iron >= 80 || resources_.coal >= 80);
    check_unlock("Mason", resources_.stone >= 120);
    check_unlock("Blacksmith", resources_.steel_tools >= 10 || resources_.tools >= 50);
    check_unlock("Tailor", resources_.warm_coats >= 5 || resources_.coats >= 40);
    check_unlock("Trader", trades_completed_ >= 1);
    check_unlock("MasterTrader", trades_completed_ >= 5);
    check_unlock("Foodie", diet_variety_count() >= 4 && resources_.food >= 1000);
    check_unlock("Highwaymen", roads_built_ >= 25);
    check_unlock("GoldenGate", bridges_built_ >= 1);
    check_unlock("Firefighter", fires_extinguished_ >= 1);
    check_unlock("MountainMen", tunnels_built_ >= 1);
    check_unlock("Style", [&]() {
        for (const auto& b : buildings_) if (b.complete && b.type == BuildingType::StoneHouse) return true;
        return false;
    }());
}

void VillageSimulation::start_tutorial(int scenario_id) {
    tutorial_ = {};
    tutorial_.active = true;
    tutorial_.scenario = std::clamp(scenario_id, 0, 3);
    tutorial_.step = 0;
    tutorial_.completed = false;
    static const char* TITLES[4] = {
        "Tutorial 1: Getting Started",
        "Tutorial 2: Survival",
        "Tutorial 3: Food Production",
        "Tutorial 4: Trade & Expansion",
    };
    tutorial_.scenario_title = TITLES[tutorial_.scenario];
    update_tutorial();
    push_event("Iniciado " + tutorial_.scenario_title);
}

void VillageSimulation::update_tutorial() {
    if (!tutorial_.active || tutorial_.completed) return;
    auto has_b = [&](BuildingType t) {
        for (const auto& b : buildings_) if (b.type == t) return true;
        return false;
    };
    if (tutorial_.scenario == 0) {
        if (tutorial_.step == 0) {
            tutorial_.step_goal = "Passo 1/2: Construa uma nova Wood House (ou Stone House).";
            int houses = 0;
            for (const auto& b : buildings_) if (b.type == BuildingType::WoodHouse || b.type == BuildingType::StoneHouse) ++houses;
            if (houses >= 3) tutorial_.step = 1;
        }
        if (tutorial_.step == 1) {
            tutorial_.step_goal = "Passo 2/2: Trace uma estrada (DirtRoad ou StoneRoad).";
            if (roads_built_ > 0) { tutorial_.completed = true; tutorial_.step_goal = "Tutorial 1 concluido!"; }
        }
    } else if (tutorial_.scenario == 1) {
        if (tutorial_.step == 0) {
            tutorial_.step_goal = "Passo 1/2: Construa uma Gatherer Hut para coletar alimentos.";
            if (has_b(BuildingType::GathererShelter)) tutorial_.step = 1;
        }
        if (tutorial_.step == 1) {
            tutorial_.step_goal = "Passo 2/2: Atribua ao menos 2 Gatherers na janela Profissoes [F2].";
            if (profession_count(CitizenJob::Gatherer) >= 2) { tutorial_.completed = true; tutorial_.step_goal = "Tutorial 2 concluido!"; }
        }
    } else if (tutorial_.scenario == 2) {
        if (tutorial_.step == 0) {
            tutorial_.step_goal = "Passo 1/2: Demarque um Crop Field (arraste >= 4x4).";
            if (has_b(BuildingType::CropField)) tutorial_.step = 1;
        }
        if (tutorial_.step == 1) {
            tutorial_.step_goal = "Passo 2/2: Demarque um Orchard ou Pasture.";
            if (has_b(BuildingType::Orchard) || has_b(BuildingType::Pasture)) { tutorial_.completed = true; tutorial_.step_goal = "Tutorial 3 concluido!"; }
        }
    } else {
        if (tutorial_.step == 0) {
            tutorial_.step_goal = "Passo 1/2: Construa um Trading Post na margem do rio.";
            if (has_b(BuildingType::TradingPost)) tutorial_.step = 1;
        }
        if (tutorial_.step == 1) {
            tutorial_.step_goal = "Passo 2/2: Conclua uma troca com o Barco Mercador [K].";
            if (trades_completed_ >= 1) { tutorial_.completed = true; tutorial_.step_goal = "Tutorial 4 concluido!"; }
        }
    }
}

math::Vec3 VillageSimulation::sun_direction() const {
    const float phase = (static_cast<float>(month_index_) + month_timer_ / season_length_sec_) / 12.0f;
    const float elev = 0.55f + 0.35f * std::sin(phase * 6.28318f);
    const float azim = -0.65f + 0.4f * std::cos(phase * 6.28318f);
    return math::Vec3{std::cos(azim), std::sin(azim), elev}.normalized();
}

int VillageSimulation::total_housing_capacity() const {
    int cap = 0;
    for (const auto& b : buildings_) {
        if (b.complete) cap += spec(b.type).housing_capacity;
    }
    return cap;
}

int VillageSimulation::completed_building_count() const {
    int cnt = 0;
    for (const auto& b : buildings_) {
        if (b.complete) ++cnt;
    }
    return cnt;
}

int VillageSimulation::educated_count() const {
    int cnt = 0;
    for (const auto& c : citizens_) if (c.educated) ++cnt;
    return cnt;
}

int VillageSimulation::student_count() const {
    int cnt = 0;
    for (const auto& c : citizens_) if (c.is_student) ++cnt;
    return cnt;
}

int VillageSimulation::sick_count() const {
    int cnt = 0;
    for (const auto& c : citizens_) if (c.is_sick) ++cnt;
    return cnt;
}

bool VillageSimulation::trigger_disease_outbreak() {
    for (auto& c : citizens_) {
        if (!c.is_sick) {
            c.is_sick = true;
            c.disease_id = static_cast<uint8_t>(next_rand() % 12);
            c.sick_timer = 18.0f;
            c.health = std::max(0.35f, c.health - 0.25f);
            push_event(c.name + " contraiu " + disease_name(c.disease_id) + "!");
            return true;
        }
    }
    return false;
}

void VillageSimulation::spawn_pasture_livestock(const Building& b, int count) {
    const auto& sp = spec(b.type);
    const int fw = (b.rotation % 2 == 0) ? sp.footprint_w : sp.footprint_h;
    const int fh = (b.rotation % 2 == 0) ? sp.footprint_h : sp.footprint_w;
    for (int i = 0; i < count; ++i) {
        Livestock a;
        a.id = next_id_++;
        a.pasture_id = b.id;
        a.species = static_cast<uint8_t>(b.variant % 3);
        const float wx = static_cast<float>(b.tx) + 1.0f + rand01() * static_cast<float>(std::max(1, fw - 2));
        const float wy = static_cast<float>(b.ty) + 1.0f + rand01() * static_cast<float>(std::max(1, fh - 2));
        a.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
        a.target = a.pos;
        a.yaw = rand01() * 6.28318f;
        a.anim_time = rand01() * 2.0f;
        livestock_.push_back(a);
    }
}

void VillageSimulation::tick(float dt_seconds) {
    if (dt_seconds <= 0.0f) return;

    month_timer_ += dt_seconds;
    while (month_timer_ >= season_length_sec_) {
        month_timer_ -= season_length_sec_;
        month_index_ = (month_index_ + 1) % 12;
        if (month_index_ == 0) {
            ++year_;
            prev_flow_ = cur_flow_;
            cur_flow_ = {};
            record_history_sample();
            // Base Banished ages ~5 yrs/game-year; oneyearisoneyear.pkm overrides aging_factor to 1.2!
            const float age_step = (citizen_aging_factor_ < 1.5f) ? 1.0f : 5.0f;
            for (auto& c : citizens_) {
                c.age += age_step;
            }
            // Natural old-age mortality (>= 78 yrs) with Cemetery burial
            for (size_t ci = 0; ci < citizens_.size(); ) {
                if (citizens_[ci].age >= 78.0f && citizens_.size() > 4) {
                    const std::string dname = citizens_[ci].name;
                    citizens_.erase(citizens_.begin() + static_cast<std::ptrdiff_t>(ci));
                    bool buried = false;
                    for (auto& b : buildings_) {
                        if (b.complete && b.type == BuildingType::Cemetery && b.graves_used < 24) {
                            ++b.graves_used;
                            buried = true;
                            break;
                        }
                    }
                    if (!buried) {
                        for (auto& other : citizens_) other.happiness = std::max(0.25f, other.happiness - 0.05f);
                    }
                    push_event(dname + " faleceu de velhice" + (buried ? " (sepultado no Cemiterio)." : "."));
                } else {
                    ++ci;
                }
            }
            // Occasional Nomads arriving at completed TownHall
            for (const auto& b : buildings_) {
                if (b.complete && b.type == BuildingType::TownHall && pending_nomads_ == 0 && (year_ % 2 == 0)) {
                    trigger_nomads(4 + static_cast<int>(next_rand() % 5));
                    break;
                }
            }
        }
        // Dynamic weather: periodic rain showers during Spring & Autumn
        if (!is_winter() && (month_index_ <= 2 || (month_index_ >= 6 && month_index_ <= 8))) {
            rain_intensity_ = (rand01() < 0.45f) ? (0.45f + rand01() * 0.55f) : 0.0f;
        } else {
            rain_intensity_ = 0.0f;
        }
        const int food_consume = static_cast<int>(citizens_.size()) * 4;
        consume_food(food_consume);
        if (is_winter()) {
            // StoneHouse uses half the winter firewood of WoodHouse!
            int fuel_need = 0;
            for (const auto& b : buildings_) {
                if (!b.complete) continue;
                if (b.type == BuildingType::StoneHouse) fuel_need += 1;
                else if (b.type == BuildingType::WoodHouse || b.type == BuildingType::Hostel) fuel_need += 2;
            }
            const int fuel_consume = std::max(2, fuel_need > 0 ? fuel_need : completed_building_count());
            if (resources_.coal >= fuel_consume / 2 && resources_.coal > 0) {
                resources_.coal -= std::max(1, fuel_consume / 2);
            } else {
                resources_.firewood = std::max(0, resources_.firewood - fuel_consume);
            }
        }

        // Authentic Banished tool & coat wear (SteelTool has 2x durability; WarmCoat gives 2x warmth!)
        if (month_index_ % 3 == 0) {
            if (resources_.steel_tools > 0) {
                if (month_index_ % 6 == 0) --resources_.steel_tools; // 2x durability!
            } else if (resources_.iron_tools > 0) {
                --resources_.iron_tools;
            }
            resources_.tools = resources_.iron_tools + resources_.steel_tools;

            if (is_winter() && resources_.coats > 0) {
                if (resources_.warm_coats > 0) {
                    if (month_index_ == 9) --resources_.warm_coats;
                } else if (resources_.wool_coats > 0) {
                    --resources_.wool_coats;
                } else if (resources_.leather_coats > 0) {
                    --resources_.leather_coats;
                }
                resources_.coats = resources_.leather_coats + resources_.wool_coats + resources_.warm_coats;
            }
        }
        const int diet_groups = diet_variety_count();
        for (auto& c : citizens_) {
            if (resources_.food == 0) {
                c.health = std::max(0.25f, c.health - 0.08f);
                c.happiness = std::max(0.20f, c.happiness - 0.06f);
            } else if (diet_groups >= 4) {
                c.health = std::min(1.0f, c.health + 0.03f); // Balanced 4-group diet bonus!
            } else if (diet_groups <= 1) {
                c.health = std::max(0.45f, c.health - 0.015f); // Monotonous diet penalty
            } else {
                c.health = std::min(1.0f, c.health + 0.015f);
            }
            if (is_winter() && resources_.firewood == 0 && resources_.coats == 0) {
                c.warmth = std::max(0.15f, c.warmth - 0.20f);
                c.health = std::max(0.25f, c.health - 0.05f);
            } else {
                const float coat_bonus = (resources_.warm_coats > 0) ? 0.30f : 0.15f;
                c.warmth = std::min(1.0f, c.warmth + coat_bonus);
            }
        }

        // Household assignment & natural population growth when spare housing + food are available
        const int cap = total_housing_capacity();
        if (static_cast<int>(citizens_.size()) + 2 <= cap && resources_.food >= 80 && citizens_.size() < 48) {
            for (const auto& b : buildings_) {
                if (!b.complete || b.type != BuildingType::WoodHouse) continue;
                int occ = 0;
                for (const auto& c : citizens_) if (c.home_id == b.id) ++occ;
                if (occ < spec(b.type).housing_capacity) {
                    Citizen baby;
                    baby.id = next_id_++;
                    baby.is_female = (next_rand() % 2 == 1);
                    baby.name = baby.is_female ? FEMALE_NAMES[baby.id % 8] : MALE_NAMES[baby.id % 8];
                    baby.age = 1.0f;
                    baby.job = CitizenJob::Laborer;
                    baby.home_id = b.id;
                    const float wx = static_cast<float>(b.tx) + 0.5f;
                    const float wy = static_cast<float>(b.ty) + 0.5f;
                    baby.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
                    baby.yaw = rand01() * 6.28318f;
                    citizens_.push_back(std::move(baby));
                    break;
                }
            }
        }
    }

    update_buildings_and_economy(dt_seconds);
    update_education_and_health(dt_seconds);
    update_trader_and_disasters(dt_seconds);
    update_achievements();
    update_tutorial();
    for (auto& c : citizens_) {
        update_citizen(c, dt_seconds);
    }
    for (auto& w : wildlife_) {
        update_wildlife(w, dt_seconds);
    }
    for (auto& a : livestock_) {
        update_livestock(a, dt_seconds);
    }
}

void VillageSimulation::update_education_and_health(float dt) {
    bool has_school = false;
    bool has_hospital = false;
    for (const auto& b : buildings_) {
        if (!b.complete) continue;
        if (b.type == BuildingType::SchoolHouse) has_school = true;
        if (b.type == BuildingType::Hospital) has_hospital = true;
    }
    const bool school_active = has_school && profession_count(CitizenJob::Teacher) > 0;
    const bool hospital_active = has_hospital && profession_count(CitizenJob::Physician) > 0;

    for (auto& c : citizens_) {
        // SchoolHouse education: children 10..17 enroll as students; graduate educated at 18!
        if (school_active && !c.educated && c.age >= 10.0f && c.age < 18.0f) {
            c.is_student = true;
        }
        if (c.is_student && c.age >= 18.0f) {
            c.is_student = false;
            c.educated = true;
            c.happiness = std::min(1.0f, c.happiness + 0.10f);
        }

        // Disease treatment at Hospital or herbal recovery
        if (c.is_sick) {
            const float cure_rate = hospital_active ? 3.5f : (resources_.herbs > 0 ? 1.0f : 0.35f);
            c.sick_timer -= dt * cure_rate;
            if (!hospital_active) {
                c.health = std::max(0.20f, c.health - dt * 0.008f);
            } else {
                c.health = std::min(1.0f, c.health + dt * 0.03f);
            }
            if (c.sick_timer <= 0.0f) {
                c.is_sick = false;
                c.sick_timer = 0.0f;
                c.health = std::min(1.0f, c.health + 0.20f);
                if (!hospital_active && resources_.herbs > 0) --resources_.herbs;
            }
        }
    }
}

void VillageSimulation::update_livestock(Livestock& a, float dt) {
    a.anim_time += dt;
    if (a.wait_timer > 0.0f) {
        a.wait_timer -= dt;
        return;
    }
    const float dx = a.target.x - a.pos.x;
    const float dy = a.target.y - a.pos.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 0.25f) {
        // Pick a new roaming point inside parent Pasture footprint
        const Building* parent = nullptr;
        for (const auto& b : buildings_) {
            if (b.id == a.pasture_id) { parent = &b; break; }
        }
        if (parent) {
            const int fw = building_width(*parent);
            const int fh = building_height(*parent);
            const float nx = static_cast<float>(parent->tx) + 0.8f + rand01() * static_cast<float>(std::max(1, fw - 2));
            const float ny = static_cast<float>(parent->ty) + 0.8f + rand01() * static_cast<float>(std::max(1, fh - 2));
            a.target = {nx, ny, terrain_.height_at_world(nx, ny)};
        }
        a.wait_timer = 1.5f + rand01() * 3.0f;
        return;
    }
    const float spd = (a.species == 2) ? 1.1f : 0.75f;
    const float step = std::min(dist, spd * dt);
    a.pos.x += (dx / dist) * step;
    a.pos.y += (dy / dist) * step;
    a.pos.z = terrain_.height_at_world(a.pos.x, a.pos.y);
    a.yaw = std::atan2(dy, dx);
}

bool VillageSimulation::summon_trader_boat() {
    const float cy = static_cast<float>(terrain_.height()) * 0.5f;
    trader_boat_ = {};
    trader_boat_.active = true;
    trader_boat_.docked = false;
    trader_boat_.departing = false;
    trader_boat_.x = 3.0f;
    trader_boat_.y = cy - 16.0f + std::sin(3.0f * 0.085f + 0.6f) * 5.5f;
    trader_boat_.yaw = 0.0f;
    trader_boat_.dock_timer = 45.0f;
    // 5 Specialized Banished Merchant Profiles (respecting Custom Orders!)
    static const char* MERCHANTS[5] = {
        "General Goods Merchant", "Resource Merchant", "Food Merchant", "Seed Merchant", "Livestock Merchant"
    };
    int mtype = static_cast<int>(next_rand() % 5);
    if (trade_order_ == 7) mtype = 3;      // Seed order summons Seed Merchant
    else if (trade_order_ == 8) mtype = 4; // Livestock order summons Livestock Merchant
    else if (trade_order_ == 1) mtype = 2; // Food order
    else if (trade_order_ == 2 || trade_order_ == 3) mtype = 1; // Resource order
    trader_boat_.merchant_type = static_cast<MerchantType>(mtype);
    trader_boat_.merchant_name = MERCHANTS[mtype];
    trader_boat_.offered_crop_seed = static_cast<uint8_t>(next_rand() % 8);
    trader_boat_.offered_orchard_seed = static_cast<uint8_t>(next_rand() % 8);
    trader_boat_.offered_livestock = static_cast<uint8_t>(next_rand() % 3);
    if (trader_boat_.merchant_type == MerchantType::Food) trader_boat_.stock_food = 320;
    else if (trader_boat_.merchant_type == MerchantType::Resource) { trader_boat_.stock_stone = 80; trader_boat_.stock_iron = 60; }
    return true;
}

bool VillageSimulation::execute_trade(int offer_logs, int offer_firewood,
                                      int buy_food, int buy_stone, int buy_iron,
                                      int buy_tools, int buy_coats, int buy_herbs) {
    if (!trader_boat_.active || !trader_boat_.docked) return false;
    if (offer_logs < 0 || offer_firewood < 0 || buy_food < 0 || buy_stone < 0 ||
        buy_iron < 0 || buy_tools < 0 || buy_coats < 0 || buy_herbs < 0) return false;
    if (resources_.logs < offer_logs || resources_.firewood < offer_firewood) return false;
    if (trader_boat_.stock_food < buy_food || trader_boat_.stock_stone < buy_stone ||
        trader_boat_.stock_iron < buy_iron || trader_boat_.stock_tools < buy_tools ||
        trader_boat_.stock_coats < buy_coats || trader_boat_.stock_herbs < buy_herbs) return false;

    // Exact Banished barter trade values: Logs=2, Firewood=4, Food=1, Stone=7, Iron=5, Tools=8, Coats=15, Herbs=4
    const int offer_val = offer_logs * 2 + offer_firewood * 4;
    const int buy_val = buy_food * 1 + buy_stone * 7 + buy_iron * 5 +
                        buy_tools * 8 + buy_coats * 15 + buy_herbs * 4;
    if (buy_val <= 0 || offer_val < buy_val) return false;

    resources_.logs -= offer_logs;
    resources_.firewood -= offer_firewood;
    add_food(1, buy_food);
    resources_.stone += buy_stone;
    resources_.iron += buy_iron;
    add_tools(false, buy_tools);
    add_coats(1, buy_coats);
    resources_.herbs += buy_herbs;

    trader_boat_.stock_food -= buy_food;
    trader_boat_.stock_stone -= buy_stone;
    trader_boat_.stock_iron -= buy_iron;
    trader_boat_.stock_tools -= buy_tools;
    trader_boat_.stock_coats -= buy_coats;
    trader_boat_.stock_herbs -= buy_herbs;
    ++trades_completed_;
    return true;
}

bool VillageSimulation::trigger_fire(uint32_t building_id) {
    for (auto& b : buildings_) {
        if (!b.complete || b.on_fire) continue;
        if (b.type == BuildingType::Well || b.type == BuildingType::DirtRoad ||
            b.type == BuildingType::CropField || b.type == BuildingType::Pasture) continue;
        if (building_id != 0 && b.id != building_id) continue;
        b.on_fire = true;
        b.fire_damage = 1.0f;
        return true;
    }
    return false;
}

int VillageSimulation::burning_building_count() const {
    int cnt = 0;
    for (const auto& b : buildings_) if (b.on_fire) ++cnt;
    return cnt;
}

void VillageSimulation::trigger_tornado() {
    tornado_.active = true;
    tornado_.x = 12.0f;
    tornado_.y = static_cast<float>(terrain_.height()) * 0.5f - 10.0f + rand01() * 20.0f;
    tornado_.vx = 3.2f;
    tornado_.vy = (rand01() - 0.5f) * 1.4f;
    tornado_.life = 24.0f;
    tornado_.spin = 0.0f;
}

void VillageSimulation::update_trader_and_disasters(float dt) {
    // 1. TraderBoat navigation along the river channel when a TradingPost exists
    bool has_trading_post = false;
    float dock_x = static_cast<float>(terrain_.width()) * 0.5f;
    for (const auto& b : buildings_) {
        if (b.complete && b.type == BuildingType::TradingPost) {
            has_trading_post = true;
            dock_x = static_cast<float>(b.tx) + 3.0f;
            break;
        }
    }

    if (!trader_boat_.active && has_trading_post) {
        trader_cooldown_ -= dt;
        if (trader_cooldown_ <= 0.0f) {
            summon_trader_boat();
            trader_cooldown_ = 45.0f;
        }
    }

    if (trader_boat_.active) {
        const float cy = static_cast<float>(terrain_.height()) * 0.5f;
        auto river_center_y = [cy](float wx) {
            return cy - 16.0f + std::sin(wx * 0.085f + 0.6f) * 5.5f;
        };
        if (!trader_boat_.docked && !trader_boat_.departing) {
            const float prev_x = trader_boat_.x;
            const float prev_y = trader_boat_.y;
            trader_boat_.x += dt * 4.5f;
            trader_boat_.y = river_center_y(trader_boat_.x);
            trader_boat_.yaw = std::atan2(trader_boat_.y - prev_y, trader_boat_.x - prev_x);
            if (trader_boat_.x >= dock_x) {
                trader_boat_.x = dock_x;
                trader_boat_.docked = true;
                push_event(trader_boat_.merchant_name + " atracou no Trading Post!");
                if (auto_purchase_ && trade_order_ > 0) {
                    bool ok = false;
                    if (trade_order_ == 1) ok = execute_trade(0, 10, 40, 0, 0, 0, 0, 0);
                    else if (trade_order_ == 2) ok = execute_trade(0, 10, 0, 5, 0, 0, 0, 0);
                    else if (trade_order_ == 3) ok = execute_trade(0, 10, 0, 0, 8, 0, 0, 0);
                    else if (trade_order_ == 4) ok = execute_trade(0, 10, 0, 0, 0, 5, 0, 0);
                    else if (trade_order_ == 5) ok = execute_trade(0, 10, 0, 0, 0, 0, 2, 0);
                    else if (trade_order_ == 6) ok = execute_trade(0, 10, 0, 0, 0, 0, 0, 10);
                    else if (trade_order_ == 7) ok = buy_seed_or_livestock(0) || buy_seed_or_livestock(1);
                    else if (trade_order_ == 8) ok = buy_seed_or_livestock(2);
                    if (ok) push_event("Auto-Compra executada no Trading Post!");
                }
            }
        } else if (trader_boat_.docked) {
            trader_boat_.dock_timer -= dt;
            if (trader_boat_.dock_timer <= 0.0f) {
                trader_boat_.docked = false;
                trader_boat_.departing = true;
            }
        } else if (trader_boat_.departing) {
            const float prev_x = trader_boat_.x;
            const float prev_y = trader_boat_.y;
            trader_boat_.x += dt * 4.8f;
            trader_boat_.y = river_center_y(trader_boat_.x);
            trader_boat_.yaw = std::atan2(trader_boat_.y - prev_y, trader_boat_.x - prev_x);
            if (trader_boat_.x >= static_cast<float>(terrain_.width()) - 2.0f) {
                trader_boat_.active = false;
                trader_boat_.departing = false;
            }
        }
    }

    // 2. Building Fires (Well within 20 tiles + citizens douse fire!)
    for (auto& b : buildings_) {
        if (!b.on_fire) continue;
        bool has_well = false;
        for (const auto& w : buildings_) {
            if (!w.complete || w.type != BuildingType::Well) continue;
            const int dx = w.tx - b.tx;
            const int dy = w.ty - b.ty;
            if (dx * dx + dy * dy <= 24 * 24) {
                has_well = true;
                break;
            }
        }
        if (has_well) {
            // Fire buckets from Well extinguish fire safely!
            b.fire_damage -= dt * 6.0f;
            if (b.fire_damage <= 0.0f) {
                b.on_fire = false;
                b.fire_damage = 0.0f;
                ++fires_extinguished_;
            }
        } else {
            b.fire_damage += dt * 7.5f;
            if (b.fire_damage >= 100.0f) {
                b.on_fire = false;
                b.fire_damage = 0.0f;
                b.complete = false;
                b.build_progress = 0.0f;
            }
        }
    }

    // 3. 3D Tornado Disaster (sweeps map, uproots trees in 3-tile radius)
    if (tornado_.active) {
        tornado_.x += tornado_.vx * dt;
        tornado_.y += tornado_.vy * dt;
        tornado_.spin += dt * 8.5f;
        tornado_.life -= dt;
        for (auto& n : naturals_) {
            if (!n.alive) continue;
            const float dx = static_cast<float>(n.tx) + 0.5f - tornado_.x;
            const float dy = static_cast<float>(n.ty) + 0.5f - tornado_.y;
            if (dx * dx + dy * dy <= 9.0f) {
                n.alive = false;
                terrain_.set_tile(n.tx, n.ty, TileState::Free);
            }
        }
        if (tornado_.life <= 0.0f || tornado_.x >= static_cast<float>(terrain_.width()) - 4.0f) {
            tornado_.active = false;
        }
    }
}

void VillageSimulation::update_buildings_and_economy(float dt) {
    const int n_woodcutters = profession_count(CitizenJob::Woodcutter);
    const int n_gatherers   = profession_count(CitizenJob::Gatherer);
    const int n_foresters   = profession_count(CitizenJob::Forester);
    const int n_smiths      = profession_count(CitizenJob::Blacksmith);
    const int n_fishers     = profession_count(CitizenJob::Fisherman);
    const int n_tailors     = profession_count(CitizenJob::Tailor);
    const int n_farmers     = profession_count(CitizenJob::Farmer);
    const int n_clerics     = profession_count(CitizenJob::Cleric);
    const int n_herbalists  = profession_count(CitizenJob::Herbalist);
    const int n_herdsmen    = profession_count(CitizenJob::Herdsman);
    const int n_hunters     = profession_count(CitizenJob::Hunter);
    const int n_brewers     = profession_count(CitizenJob::Brewer);
    const int n_miners      = profession_count(CitizenJob::Miner);
    const int n_stonecutters= profession_count(CitizenJob::Stonecutter);
    const int n_vendors     = profession_count(CitizenJob::Vendor);
    const float edu_mult    = (!citizens_.empty() && educated_count() > 0)
        ? (1.0f + 0.5f * static_cast<float>(educated_count()) / static_cast<float>(citizens_.size()))
        : 1.0f;

    for (auto& b : buildings_) {
        if (!b.complete || b.work_paused) continue;

        // Ensure completed Pastures have their initial livestock herd
        if (b.type == BuildingType::Pasture) {
            int cnt = 0;
            for (const auto& a : livestock_) if (a.pasture_id == b.id) ++cnt;
            if (cnt == 0) {
                spawn_pasture_livestock(b, 2);
                cnt = 2;
            }
            b.production_timer += dt;
            if (b.production_timer >= 8.0f) {
                b.production_timer -= 8.0f;
                const int max_herd = std::max(4, (building_width(b) * building_height(b)) / 8);
                if (n_herdsmen > 0) {
                    if (cnt < max_herd && rand01() < 0.35f) {
                        spawn_pasture_livestock(b, 1);
                        ++cnt;
                    }
                    if (resources_.food < limits_.food) {
                        const int food_yield = static_cast<int>(static_cast<float>(cnt * 8) * edu_mult);
                        add_food(0, food_yield); // Protein (Beef/Mutton/Chicken/Egg)
                    }
                    if (b.variant % 3 == 1) { // Sheep produce Wool!
                        resources_.wool += std::max(1, cnt / 2);
                    } else if (b.variant % 3 == 0) { // Cows also yield Leather!
                        resources_.leather += std::max(1, cnt / 3);
                    }
                }
            }
            continue;
        }

        // Seasonal CropField (8 crops) & Orchard (8 fruit trees) growth scaled by resized area!
        if (b.type == BuildingType::CropField || b.type == BuildingType::Orchard) {
            if (b.infested) {
                b.crop_growth = std::max(0.0f, b.crop_growth - dt * 0.02f);
                continue;
            }
            if (is_winter()) {
                if (b.type == BuildingType::CropField) b.crop_growth = 0.0f;
            } else if (n_farmers > 0) {
                const float rate = (b.type == BuildingType::Orchard ? 0.012f : 0.015f) * static_cast<float>(std::min(n_farmers, 3));
                b.crop_growth = std::min(1.0f, b.crop_growth + dt * rate);
                if (month_index_ >= 6 && b.crop_growth >= 0.85f && resources_.food < limits_.food) {
                    const float area_scale = std::clamp(static_cast<float>(building_width(b) * building_height(b)) / 36.0f, 0.5f, 4.0f);
                    if (b.type == BuildingType::Orchard) {
                        add_food(3, static_cast<int>(70.0f * area_scale)); // Fruit
                        b.crop_growth = 0.35f;
                    } else {
                        const int group = (b.variant % 8 <= 1) ? 1 : 2; // Wheat/Corn=Grain(1), Bean..Squash=Vegetable(2)
                        add_food(group, static_cast<int>(85.0f * area_scale));
                        b.crop_growth = 0.0f;
                    }
                }
            }
            continue;
        }

        b.production_timer += dt;
        if (b.production_timer < 5.0f) continue;
        b.production_timer -= 5.0f;

        switch (b.type) {
            case BuildingType::CutterYard:
                if (n_woodcutters > 0 && resources_.logs >= 2 && resources_.firewood < limits_.firewood) {
                    resources_.logs -= 2;
                    resources_.firewood += 6 * std::min(n_woodcutters, 2);
                }
                break;
            case BuildingType::GathererShelter:
                if (n_gatherers > 0 && resources_.food < limits_.food) {
                    const int amt = (is_winter() ? 10 : 28) * std::min(n_gatherers, 3);
                    add_food(2, amt / 2); // Roots/Mushrooms/Onions (Vegetable)
                    add_food(3, amt - amt / 2); // Berries (Fruit)
                }
                break;
            case BuildingType::ForesterLodge:
                if (n_foresters > 0 && resources_.logs < limits_.logs) {
                    resources_.logs += 3 * std::min(n_foresters, 3);
                }
                break;
            case BuildingType::Blacksmith:
                if (n_smiths > 0 && resources_.logs >= 1 && resources_.iron >= 1 && resources_.tools < limits_.tools) {
                    resources_.logs -= 1;
                    resources_.iron -= 1;
                    const bool make_steel = (b.variant % 2 == 1 || resources_.coal >= 1) && resources_.coal >= 1;
                    if (make_steel) --resources_.coal;
                    add_tools(make_steel, (make_steel ? 3 : 2) * std::min(n_smiths, 2));
                }
                break;
            case BuildingType::FishermansDock:
                if (n_fishers > 0 && resources_.food < limits_.food) {
                    add_food(0, 22 * std::min(n_fishers, 3)); // Fish (Protein)
                }
                break;
            case BuildingType::Tailor:
                if (n_tailors > 0 && resources_.coats < limits_.coats) {
                    const int pref = b.variant % 3;
                    if ((pref == 2 || pref == 0) && resources_.wool >= 1 && resources_.leather >= 1) {
                        --resources_.wool; --resources_.leather;
                        add_coats(2, static_cast<int>(std::round(3.5f * edu_mult)) * std::min(n_tailors, 2)); // Warm Coat!
                    } else if (pref == 1 && resources_.wool >= 1) {
                        --resources_.wool;
                        add_coats(1, static_cast<int>(std::round(3.0f * edu_mult)) * std::min(n_tailors, 2)); // Wool Coat
                    } else if (resources_.leather >= 1) {
                        --resources_.leather;
                        add_coats(0, static_cast<int>(std::round(2.5f * edu_mult)) * std::min(n_tailors, 2)); // Leather Coat
                    } else if (resources_.wool >= 1) {
                        --resources_.wool;
                        add_coats(1, static_cast<int>(std::round(3.0f * edu_mult)) * std::min(n_tailors, 2));
                    } else if (resources_.logs >= 1) {
                        --resources_.logs;
                        add_coats(0, static_cast<int>(std::round(2.0f * edu_mult)) * std::min(n_tailors, 2));
                    }
                }
                break;
            case BuildingType::Herbalist:
                if (n_herbalists > 0 && resources_.herbs < limits_.herbs) {
                    resources_.herbs += static_cast<int>(std::round(2.0f * edu_mult)) * std::min(n_herbalists, 2);
                    for (auto& c : citizens_) {
                        if (!c.is_sick) c.health = std::min(1.0f, c.health + 0.015f);
                    }
                }
                break;
            case BuildingType::HunterLodge:
                if (n_hunters > 0) {
                    if (resources_.food < limits_.food) add_food(0, static_cast<int>(std::round(26.0f * edu_mult)) * std::min(n_hunters, 3));
                    resources_.leather += std::min(n_hunters, 3);
                }
                break;
            case BuildingType::Tavern:
                if (n_brewers > 0 && resources_.food >= 12 && resources_.ale < limits_.ale) {
                    consume_food(12);
                    resources_.ale += static_cast<int>(std::round(5.0f * edu_mult));
                    for (auto& c : citizens_) c.happiness = std::min(1.0f, c.happiness + 0.035f);
                }
                break;
            case BuildingType::IronMine:
                if (n_miners > 0 && (unlimited_mines_ || b.remaining_yield != 0)) {
                    const int amt = static_cast<int>(std::round((b.variant % 2 == 0 ? 3.0f : 4.0f) * edu_mult)) * std::min(n_miners, 4);
                    const int mined = (unlimited_mines_ || b.remaining_yield < 0) ? amt : std::min(amt, b.remaining_yield);
                    if (b.variant % 2 == 0) {
                        if (resources_.iron < limits_.iron) {
                            resources_.iron += mined;
                            if (!unlimited_mines_ && b.remaining_yield > 0) b.remaining_yield -= mined;
                        }
                    } else {
                        if (resources_.coal < limits_.coal) {
                            resources_.coal += mined;
                            if (!unlimited_mines_ && b.remaining_yield > 0) b.remaining_yield -= mined;
                        }
                    }
                }
                break;
            case BuildingType::Quarry:
                if (n_stonecutters > 0 && resources_.stone < limits_.stone && (unlimited_mines_ || b.remaining_yield != 0)) {
                    const int amt = static_cast<int>(std::round(4.0f * edu_mult)) * std::min(n_stonecutters, 4);
                    const int mined = (unlimited_mines_ || b.remaining_yield < 0) ? amt : std::min(amt, b.remaining_yield);
                    resources_.stone += mined;
                    if (!unlimited_mines_ && b.remaining_yield > 0) b.remaining_yield -= mined;
                }
                break;
            case BuildingType::Market:
                if (n_vendors > 0) {
                    // Market Vendors stock local Market inventory & supply nearby homes (radius 18)
                    b.local_food = std::min(400, std::min(resources_.food / 2, b.local_food + 25 * n_vendors));
                    b.local_fuel = std::min(120, std::min(resources_.firewood / 2, b.local_fuel + 8 * n_vendors));
                    b.local_goods = std::min(80, resources_.tools + resources_.coats);
                    for (auto& hb : buildings_) {
                        if (!hb.complete) continue;
                        if (hb.type != BuildingType::WoodHouse && hb.type != BuildingType::StoneHouse && hb.type != BuildingType::Hostel) continue;
                        const int dx = hb.tx - b.tx;
                        const int dy = hb.ty - b.ty;
                        if (dx * dx + dy * dy <= 18 * 18) {
                            hb.local_food = std::min(80, hb.local_food + 12);
                            hb.local_fuel = std::min(30, hb.local_fuel + 4);
                        }
                    }
                    for (auto& c : citizens_) {
                        c.happiness = std::min(1.0f, c.happiness + 0.015f);
                        c.health = std::min(1.0f, c.health + 0.010f);
                    }
                }
                break;
            case BuildingType::TradingPost: {
                const int n_traders = profession_count(CitizenJob::Trader);
                if (n_traders > 0) {
                    b.local_goods = std::min(200, std::min(resources_.firewood + resources_.logs, b.local_goods + 15 * n_traders));
                }
                break;
            }
            case BuildingType::WoodHouse:
            case BuildingType::StoneHouse:
            case BuildingType::Hostel:
                // Restock house local pantry from global/barn storage
                b.local_food = std::min(60, std::min(resources_.food, b.local_food + 6));
                b.local_fuel = std::min(24, std::min(resources_.firewood, b.local_fuel + 2));
                break;
            case BuildingType::Chapel:
                for (auto& c : citizens_) {
                    c.happiness = std::min(1.0f, c.happiness + (n_clerics > 0 ? 0.04f : 0.015f));
                }
                break;
            default:
                break;
        }
    }
}

void VillageSimulation::assign_task(Citizen& c) {
    const GridPos cur{static_cast<int>(c.pos.x), static_cast<int>(c.pos.y)};

    auto find_perimeter_tile = [&](int tx, int ty, int fw, int fh, GridPos& out_goal) -> bool {
        float best_d2 = 1e9f;
        bool found = false;
        for (int y = ty - 1; y <= ty + fh; ++y) {
            for (int x = tx - 1; x <= tx + fw; ++x) {
                if (x >= tx && x < tx + fw && y >= ty && y < ty + fh) continue;
                if (!terrain_.is_walkable(x, y)) continue;
                const float dx = static_cast<float>(x) - c.pos.x;
                const float dy = static_cast<float>(y) - c.pos.y;
                const float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    out_goal = {x, y};
                    found = true;
                }
            }
        }
        return found;
    };

    // Pass 0 (Priority first) then Pass 1 (Normal): check incomplete builds AND worker-driven demolitions!
    for (int prio_pass = 0; prio_pass < 2; ++prio_pass) {
        for (const auto& b : buildings_) {
            const bool need_work = (!b.complete && !b.work_paused) || b.marked_for_demolish;
            if (!need_work) continue;
            if ((prio_pass == 0) != b.high_priority) continue;
            const int fw = building_width(b);
            const int fh = building_height(b);
            GridPos goal{};
            if (find_perimeter_tile(b.tx, b.ty, fw, fh, goal) &&
                Pathfinder::find_path(terrain_, cur, goal, c.path, false)) {
                c.task = CitizenTask::WalkingToBuild;
                c.target_id = b.id;
                c.path_index = 0;
                c.carrying_barrow = (c.job == CitizenJob::Laborer || c.job == CitizenJob::Vendor || c.job == CitizenJob::Trader);
                return;
            }
        }
    }

    float best_d2 = 1e9f;
    const NaturalObject* best_nat = nullptr;
    bool best_prio = false;
    for (const auto& n : naturals_) {
        if (!n.alive || !n.marked_for_harvest) continue;
        const float dx = static_cast<float>(n.tx) - c.pos.x;
        const float dy = static_cast<float>(n.ty) - c.pos.y;
        const float d2 = dx * dx + dy * dy;
        if ((!best_nat) || (n.high_priority && !best_prio) || (n.high_priority == best_prio && d2 < best_d2)) {
            best_d2 = d2;
            best_nat = &n;
            best_prio = n.high_priority;
        }
    }
    if (best_nat) {
        if (Pathfinder::find_path(terrain_, cur, {best_nat->tx, best_nat->ty}, c.path, true)) {
            c.task = CitizenTask::WalkingToHarvest;
            c.target_id = best_nat->id;
            c.path_index = 0;
            c.carrying_barrow = false;
            return;
        }
    }

    if (!buildings_.empty()) {
        const auto& b = buildings_[next_rand() % buildings_.size()];
        const auto& sp = spec(b.type);
        GridPos goal{};
        if (find_perimeter_tile(b.tx, b.ty, sp.footprint_w, sp.footprint_h, goal) &&
            Pathfinder::find_path(terrain_, cur, goal, c.path, false, 1024)) {
            c.task = CitizenTask::Wandering;
            c.target_id = b.id;
            c.path_index = 0;
            return;
        }
    }

    c.task = CitizenTask::Idle;
    c.action_timer = 1.5f;
}

void VillageSimulation::update_citizen(Citizen& c, float dt) {
    c.anim_time += dt;

    auto follow_path = [&](float speed) -> bool {
        if (c.path_index >= c.path.size()) return true;
        const GridPos wp = c.path[c.path_index];
        const float tx = static_cast<float>(wp.x) + 0.5f;
        const float ty = static_cast<float>(wp.y) + 0.5f;
        const float dx = tx - c.pos.x;
        const float dy = ty - c.pos.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < 0.15f) {
            ++c.path_index;
            return c.path_index >= c.path.size();
        }
        const TileState wt = terrain_.tile(wp.x, wp.y);
        const float road_bonus = (wt == TileState::StoneRoad) ? 1.60f
                               : (wt == TileState::Road)      ? 1.35f
                               : (wt == TileState::Bridge)    ? 1.20f : 1.0f;
        const float step = std::min(dist, speed * road_bonus * dt);
        c.pos.x += (dx / dist) * step;
        c.pos.y += (dy / dist) * step;
        const float gz = terrain_.height_at_world(c.pos.x, c.pos.y);
        c.pos.z = (wt == TileState::Bridge) ? std::max(0.22f, gz) : gz;
        c.yaw = std::atan2(dy, dx);
        return false;
    };

    const float move_speed = 2.6f;

    switch (c.task) {
        case CitizenTask::Idle:
            c.action_timer -= dt;
            if (c.action_timer <= 0.0f) assign_task(c);
            break;

        case CitizenTask::WalkingToBuild:
            if (follow_path(move_speed)) c.task = CitizenTask::Building;
            break;

        case CitizenTask::Building: {
            Building* target = nullptr;
            for (auto& b : buildings_) {
                if (b.id == c.target_id) { target = &b; break; }
            }
            if (!target || (target->complete && !target->marked_for_demolish)) {
                c.task = CitizenTask::Idle;
                c.action_timer = 0.4f;
                break;
            }
            if (target->marked_for_demolish) {
                target->build_progress -= dt * 2.4f;
                if (target->build_progress <= 0.0f) {
                    const uint32_t did = target->id;
                    demolish_building(did);
                    c.task = CitizenTask::Idle;
                    c.action_timer = 0.5f;
                }
                break;
            }
            const auto& sp = spec(target->type);
            const int bw = building_width(*target);
            const int bh = building_height(*target);

            // Stage 1: Clear any trees/rocks/iron remaining inside the building footprint!
            NaturalObject* blocker = nullptr;
            for (auto& n : naturals_) {
                if (n.alive && n.tx >= target->tx && n.tx < target->tx + bw &&
                    n.ty >= target->ty && n.ty < target->ty + bh) {
                    blocker = &n;
                    break;
                }
            }
            if (blocker) {
                blocker->alive = false;
                if (blocker->kind == NaturalKind::StoneRock) resources_.stone += blocker->yield_amount;
                else if (blocker->kind == NaturalKind::IronOre) resources_.iron += blocker->yield_amount;
                else resources_.logs += blocker->yield_amount;
                break;
            }

            // Stage 2: Deliver required logs/stone/iron gradually from town stock to construction site!
            if (target->needs_resources()) {
                bool delivered_any = false;
                if (target->delivered_logs < target->cost_logs && resources_.logs > 0) {
                    const int take = std::min(2, std::min(resources_.logs, target->cost_logs - target->delivered_logs));
                    resources_.logs -= take;
                    target->delivered_logs += take;
                    delivered_any = true;
                }
                if (target->delivered_stone < target->cost_stone && resources_.stone > 0) {
                    const int take = std::min(2, std::min(resources_.stone, target->cost_stone - target->delivered_stone));
                    resources_.stone -= take;
                    target->delivered_stone += take;
                    delivered_any = true;
                }
                if (target->delivered_iron < target->cost_iron && resources_.iron > 0) {
                    const int take = std::min(2, std::min(resources_.iron, target->cost_iron - target->delivered_iron));
                    resources_.iron -= take;
                    target->delivered_iron += take;
                    delivered_any = true;
                }
                if (!delivered_any) {
                    // Waiting for town resources to be gathered
                    c.task = CitizenTask::Idle;
                    c.action_timer = 1.0f;
                }
                break;
            }

            // Stage 3: Build structure once footprint is clear and all materials are delivered!
            target->build_progress += dt * 1.8f;
            if (target->build_progress >= sp.work_required) {
                target->build_progress = sp.work_required;
                target->complete = true;
                target->high_priority = false;
                push_event(std::string("Obra concluida: ") + sp.name + "!");
                c.task = CitizenTask::Idle;
                c.action_timer = 0.5f;
            }
            break;
        }

        case CitizenTask::WalkingToHarvest:
            if (follow_path(move_speed)) {
                c.task = CitizenTask::Harvesting;
                c.action_timer = 2.2f;
            }
            break;

        case CitizenTask::Harvesting: {
            NaturalObject* nat = nullptr;
            for (auto& n : naturals_) {
                if (n.id == c.target_id) { nat = &n; break; }
            }
            if (!nat || !nat->alive) {
                c.task = CitizenTask::Idle;
                c.action_timer = 0.3f;
                break;
            }
            c.action_timer -= dt;
            if (c.action_timer <= 0.0f) {
                nat->alive = false;
                terrain_.set_tile(nat->tx, nat->ty, TileState::Free);
                if (nat->kind == NaturalKind::OakTree || nat->kind == NaturalKind::AppleTree ||
                    nat->kind == NaturalKind::BirchTree || nat->kind == NaturalKind::PineTree) {
                    resources_.logs += nat->yield_amount;
                } else if (nat->kind == NaturalKind::StoneRock) {
                    resources_.stone += nat->yield_amount;
                } else if (nat->kind == NaturalKind::IronOre) {
                    resources_.iron += nat->yield_amount;
                } else if (nat->kind == NaturalKind::WildHerb) {
                    resources_.herbs += nat->yield_amount;
                } else if (nat->kind == NaturalKind::Blueberry) {
                    add_food(3, nat->yield_amount * 2);
                } else {
                    add_food(2, nat->yield_amount * 2); // Mushroom/Onion/Root
                }
                c.task = CitizenTask::Idle;
                c.action_timer = 0.3f;
            }
            break;
        }

        case CitizenTask::Wandering:
        case CitizenTask::WalkingToWork:
            if (follow_path(move_speed * 0.85f)) {
                c.task = CitizenTask::Idle;
                c.action_timer = 1.5f + rand01() * 2.5f;
            }
            break;

        case CitizenTask::Working:
            c.action_timer -= dt;
            if (c.action_timer <= 0.0f) c.task = CitizenTask::Idle;
            break;
    }
}

void VillageSimulation::update_wildlife(Wildlife& w, float dt) {
    w.anim_time += dt;
    if (w.wait_timer > 0.0f) {
        w.wait_timer -= dt;
        return;
    }
    const float dx = w.target.x - w.pos.x;
    const float dy = w.target.y - w.pos.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 0.25f) {
        const float ang = rand01() * 6.28318f;
        const float r = 3.0f + rand01() * 5.0f;
        const float nx = std::clamp(w.pos.x + std::cos(ang) * r, 4.0f, static_cast<float>(terrain_.width() - 5));
        const float ny = std::clamp(w.pos.y + std::sin(ang) * r, 4.0f, static_cast<float>(terrain_.height() - 5));
        if (terrain_.is_walkable(static_cast<int>(nx), static_cast<int>(ny))) {
            w.target = {nx, ny, terrain_.height_at_world(nx, ny)};
        }
        w.wait_timer = 2.0f + rand01() * 3.0f;
        return;
    }
    const float spd = w.is_deer ? 1.4f : 0.8f;
    const float step = std::min(dist, spd * dt);
    w.pos.x += (dx / dist) * step;
    w.pos.y += (dy / dist) * step;
    w.pos.z = terrain_.height_at_world(w.pos.x, w.pos.y);
    w.yaw = std::atan2(dy, dx);
}

void VillageSimulation::serialize_state(std::vector<uint8_t>& out) const {
    out.clear();
    auto push_bytes = [&](const void* p, size_t n) {
        const auto* b = reinterpret_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    };
    auto push_pod = [&](const auto& v) { push_bytes(&v, sizeof(v)); };
    auto push_str = [&](const std::string& s) {
        const uint32_t len = static_cast<uint32_t>(s.size());
        push_pod(len);
        if (len > 0) push_bytes(s.data(), len);
    };

    const uint32_t magic = SAVE_MAGIC;
    const uint32_t ver = SAVE_VERSION;
    const uint32_t seed = terrain_.seed();
    const int32_t w = terrain_.width();
    const int32_t h = terrain_.height();
    push_pod(magic);
    push_pod(ver);
    push_pod(seed);
    push_pod(w);
    push_pod(h);
    push_pod(terrain_style_);
    push_str(town_name_);
    push_pod(year_);
    push_pod(month_index_);
    push_pod(month_timer_);
    push_pod(next_id_);
    push_pod(resources_);
    push_pod(limits_);
    push_pod(climate_mode_);
    push_pod(disasters_enabled_);
    push_pod(unlimited_mines_);
    push_pod(trade_order_);
    push_pod(auto_purchase_);
    push_pod(unlocked_crops_);
    push_pod(unlocked_orchards_);
    push_pod(unlocked_livestock_);
    push_pod(trade_post_inv_);

    const uint32_t bcnt = static_cast<uint32_t>(buildings_.size());
    push_pod(bcnt);
    for (const auto& b : buildings_) {
        push_pod(b.id); push_pod(b.type); push_pod(b.tx); push_pod(b.ty);
        push_pod(b.rotation); push_pod(b.width); push_pod(b.height);
        push_pod(b.variant); push_pod(b.custom_template_idx);
        push_pod(b.build_progress); push_pod(b.complete);
        push_pod(b.production_timer); push_pod(b.crop_growth);
        push_pod(b.on_fire); push_pod(b.fire_damage);
        push_pod(b.work_paused); push_pod(b.high_priority);
        push_pod(b.marked_for_demolish); push_pod(b.infested);
        push_pod(b.graves_used); push_pod(b.remaining_yield);
        push_pod(b.local_food); push_pod(b.local_fuel); push_pod(b.local_goods);
        push_pod(b.cost_logs); push_pod(b.cost_stone); push_pod(b.cost_iron);
        push_pod(b.delivered_logs); push_pod(b.delivered_stone); push_pod(b.delivered_iron);
        push_pod(b.target_workers); push_pod(b.season_produced); push_pod(b.prev_year_produced);
        push_pod(b.pasture_max_animals);
    }

    const uint32_t ncnt = static_cast<uint32_t>(naturals_.size());
    push_pod(ncnt);
    for (const auto& n : naturals_) push_pod(n);

    const uint32_t ccnt = static_cast<uint32_t>(citizens_.size());
    push_pod(ccnt);
    for (const auto& c : citizens_) {
        push_pod(c.id);
        push_str(c.name);
        push_pod(c.is_female); push_pod(c.age); push_pod(c.health); push_pod(c.happiness);
        push_pod(c.warmth); push_pod(c.food_meter);
        push_pod(c.educated); push_pod(c.is_student); push_pod(c.is_sick); push_pod(c.is_nomad);
        push_pod(c.carrying_barrow); push_pod(c.disease_id);
        push_pod(c.job); push_pod(c.home_id); push_pod(c.pos); push_pod(c.yaw);
    }

    const uint32_t lcnt = static_cast<uint32_t>(livestock_.size());
    push_pod(lcnt);
    for (const auto& a : livestock_) push_pod(a);

    // Save road, stone road, and tunnel tiles
    std::vector<GridPos> roads, sroads, tunnels;
    for (int y = 0; y < terrain_.height(); ++y) {
        for (int x = 0; x < terrain_.width(); ++x) {
            const TileState ts = terrain_.tile(x, y);
            if (ts == TileState::Road) roads.push_back({x, y});
            else if (ts == TileState::StoneRoad) sroads.push_back({x, y});
            else if (ts == TileState::Tunnel) tunnels.push_back({x, y});
        }
    }
    const uint32_t rcnt = static_cast<uint32_t>(roads.size());
    push_pod(rcnt);
    for (const auto& rp : roads) push_pod(rp);
    const uint32_t srcnt = static_cast<uint32_t>(sroads.size());
    push_pod(srcnt);
    for (const auto& rp : sroads) push_pod(rp);
    const uint32_t tcnt = static_cast<uint32_t>(tunnels.size());
    push_pod(tcnt);
    for (const auto& tp : tunnels) push_pod(tp);
}

bool VillageSimulation::deserialize_state(const std::vector<uint8_t>& in) {
    size_t pos = 0;
    auto read_bytes = [&](void* dst, size_t n) -> bool {
        if (pos + n > in.size()) return false;
        if (n > 0) std::memcpy(dst, in.data() + pos, n);
        pos += n;
        return true;
    };
    auto read_pod = [&](auto& v) -> bool { return read_bytes(&v, sizeof(v)); };
    auto read_str = [&](std::string& s) -> bool {
        uint32_t len = 0;
        if (!read_pod(len) || len > 4096u) return false;
        s.resize(len);
        return (len == 0) ? true : read_bytes(s.data(), len);
    };

    uint32_t magic = 0, ver = 0, seed = 0;
    int32_t w = 0, h = 0;
    if (!read_pod(magic) || magic != SAVE_MAGIC ||
        !read_pod(ver) || (ver < 1u || ver > SAVE_VERSION) ||
        !read_pod(seed) || !read_pod(w) || !read_pod(h)) {
        return false;
    }

    if (ver >= 9u) {
        if (!read_pod(terrain_style_) || !read_str(town_name_)) return false;
        terrain_.generate(w, h, seed, terrain_style_);
        if (!read_pod(year_) || !read_pod(month_index_) || !read_pod(month_timer_) ||
            !read_pod(next_id_) || !read_pod(resources_) || !read_pod(limits_) ||
            !read_pod(climate_mode_) || !read_pod(disasters_enabled_) || !read_pod(unlimited_mines_) ||
            !read_pod(trade_order_) || !read_pod(auto_purchase_) ||
            !read_pod(unlocked_crops_) || !read_pod(unlocked_orchards_) || !read_pod(unlocked_livestock_) ||
            !read_pod(trade_post_inv_)) {
            return false;
        }

        uint32_t bcnt = 0;
        if (!read_pod(bcnt)) return false;
        buildings_.clear();
        buildings_.resize(bcnt);
        for (uint32_t i = 0; i < bcnt; ++i) {
            auto& b = buildings_[i];
            if (!read_pod(b.id) || !read_pod(b.type) || !read_pod(b.tx) || !read_pod(b.ty) ||
                !read_pod(b.rotation) || !read_pod(b.width) || !read_pod(b.height) ||
                !read_pod(b.variant) || !read_pod(b.custom_template_idx) ||
                !read_pod(b.build_progress) || !read_pod(b.complete) ||
                !read_pod(b.production_timer) || !read_pod(b.crop_growth) ||
                !read_pod(b.on_fire) || !read_pod(b.fire_damage) ||
                !read_pod(b.work_paused) || !read_pod(b.high_priority) ||
                !read_pod(b.marked_for_demolish) || !read_pod(b.infested) ||
                !read_pod(b.graves_used) || !read_pod(b.remaining_yield) ||
                !read_pod(b.local_food) || !read_pod(b.local_fuel) || !read_pod(b.local_goods) ||
                !read_pod(b.cost_logs) || !read_pod(b.cost_stone) || !read_pod(b.cost_iron) ||
                !read_pod(b.delivered_logs) || !read_pod(b.delivered_stone) || !read_pod(b.delivered_iron) ||
                !read_pod(b.target_workers) || !read_pod(b.season_produced) || !read_pod(b.prev_year_produced) ||
                !read_pod(b.pasture_max_animals)) {
                return false;
            }
            const int fw = building_width(b);
            const int fh = building_height(b);
            for (int y = b.ty; y < b.ty + fh; ++y) {
                for (int x = b.tx; x < b.tx + fw; ++x) {
                    if (b.type == BuildingType::WoodBridge) terrain_.set_tile(x, y, TileState::Bridge);
                    else if (terrain_.tile(x, y) != TileState::Water) terrain_.set_tile(x, y, TileState::Building);
                }
            }
        }

        uint32_t ncnt = 0;
        if (!read_pod(ncnt)) return false;
        naturals_.resize(ncnt);
        for (uint32_t i = 0; i < ncnt; ++i) {
            if (!read_pod(naturals_[i])) return false;
            if (naturals_[i].alive) {
                TileState ts = TileState::Tree;
                if (naturals_[i].kind == NaturalKind::StoneRock) ts = TileState::Stone;
                else if (naturals_[i].kind == NaturalKind::IronOre) ts = TileState::Iron;
                terrain_.set_tile(naturals_[i].tx, naturals_[i].ty, ts);
            }
        }

        uint32_t ccnt = 0;
        if (!read_pod(ccnt)) return false;
        citizens_.clear();
        citizens_.resize(ccnt);
        for (uint32_t i = 0; i < ccnt; ++i) {
            auto& c = citizens_[i];
            if (!read_pod(c.id) || !read_str(c.name) ||
                !read_pod(c.is_female) || !read_pod(c.age) || !read_pod(c.health) || !read_pod(c.happiness) ||
                !read_pod(c.warmth) || !read_pod(c.food_meter) ||
                !read_pod(c.educated) || !read_pod(c.is_student) || !read_pod(c.is_sick) || !read_pod(c.is_nomad) ||
                !read_pod(c.carrying_barrow) || !read_pod(c.disease_id) ||
                !read_pod(c.job) || !read_pod(c.home_id) || !read_pod(c.pos) || !read_pod(c.yaw)) {
                return false;
            }
            c.task = CitizenTask::Idle;
        }

        uint32_t lcnt = 0;
        if (!read_pod(lcnt)) return false;
        livestock_.resize(lcnt);
        for (uint32_t i = 0; i < lcnt; ++i) {
            if (!read_pod(livestock_[i])) return false;
        }

        auto read_tiles = [&](TileState ts) {
            uint32_t cnt = 0;
            if (pos + sizeof(uint32_t) <= in.size() && read_pod(cnt)) {
                for (uint32_t i = 0; i < cnt; ++i) {
                    GridPos gp{};
                    if (!read_pod(gp)) break;
                    terrain_.set_tile(gp.x, gp.y, ts);
                }
            }
        };
        read_tiles(TileState::Road);
        read_tiles(TileState::StoneRoad);
        read_tiles(TileState::Tunnel);
        return true;
    }

    // Legacy BSAV v1..v8 fallback
    terrain_.generate(w, h, seed);
    if (!read_pod(year_) || !read_pod(month_index_) || !read_pod(month_timer_) ||
        !read_pod(next_id_) || !read_pod(resources_)) {
        return false;
    }

    uint32_t bcnt = 0;
    if (!read_pod(bcnt)) return false;
    buildings_.resize(bcnt);
    for (uint32_t i = 0; i < bcnt; ++i) {
        if (!read_pod(buildings_[i])) return false;
        const int fw = building_width(buildings_[i]);
        const int fh = building_height(buildings_[i]);
        for (int y = buildings_[i].ty; y < buildings_[i].ty + fh; ++y) {
            for (int x = buildings_[i].tx; x < buildings_[i].tx + fw; ++x) {
                terrain_.set_tile(x, y, buildings_[i].type == BuildingType::WoodBridge ? TileState::Bridge : TileState::Building);
            }
        }
    }

    uint32_t ncnt = 0;
    if (!read_pod(ncnt)) return false;
    naturals_.resize(ncnt);
    for (uint32_t i = 0; i < ncnt; ++i) {
        if (!read_pod(naturals_[i])) return false;
        if (naturals_[i].alive) {
            TileState ts = TileState::Tree;
            if (naturals_[i].kind == NaturalKind::StoneRock) ts = TileState::Stone;
            else if (naturals_[i].kind == NaturalKind::IronOre) ts = TileState::Iron;
            terrain_.set_tile(naturals_[i].tx, naturals_[i].ty, ts);
        }
    }

    uint32_t ccnt = 0;
    if (!read_pod(ccnt)) return false;
    citizens_.clear();
    citizens_.resize(ccnt);
    for (uint32_t i = 0; i < ccnt; ++i) {
        auto& c = citizens_[i];
        if (!read_pod(c.id) || !read_str(c.name) ||
            !read_pod(c.is_female) || !read_pod(c.age) || !read_pod(c.health) ||
            !read_pod(c.happiness) || !read_pod(c.job) || !read_pod(c.pos) || !read_pod(c.yaw)) {
            return false;
        }
        c.task = CitizenTask::Idle;
    }

    if (ver >= 3u && pos + sizeof(uint32_t) <= in.size()) {
        uint32_t rcnt = 0;
        if (read_pod(rcnt)) {
            for (uint32_t i = 0; i < rcnt; ++i) {
                GridPos rp{};
                if (!read_pod(rp)) break;
                terrain_.set_tile(rp.x, rp.y, TileState::Road);
            }
        }
    }
    if (ver >= 6u && pos + sizeof(uint32_t) <= in.size()) {
        uint32_t srcnt = 0;
        if (read_pod(srcnt)) {
            for (uint32_t i = 0; i < srcnt; ++i) {
                GridPos rp{};
                if (!read_pod(rp)) break;
                terrain_.set_tile(rp.x, rp.y, TileState::StoneRoad);
            }
        }
    }
    if (ver >= 8u && pos + sizeof(uint32_t) <= in.size()) {
        uint32_t tcnt = 0;
        if (read_pod(tcnt)) {
            for (uint32_t i = 0; i < tcnt; ++i) {
                GridPos tp{};
                if (!read_pod(tp)) break;
                terrain_.set_tile(tp.x, tp.y, TileState::Tunnel);
            }
        }
    }
    return true;
}

bool VillageSimulation::save_to_file(const std::filesystem::path& path) const {
    std::vector<uint8_t> buf;
    serialize_state(buf);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return static_cast<bool>(f);
}

bool VillageSimulation::load_from_file(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const auto sz = f.tellg();
    if (sz <= 0) return false;
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    f.read(reinterpret_cast<char*>(buf.data()), sz);
    if (!f) return false;
    return deserialize_state(buf);
}

bool VillageSimulation::save_banished_sav(const std::filesystem::path& path,
                                          const std::vector<io::ModEntry>& enabled_mods) const {
    io::BanishedSaveFile sf;
    sf.meta.town_name = town_name_;
    sf.meta.game_version = 2;
    sf.meta.thumb_width = 172;
    sf.meta.thumb_height = 128;
    for (const auto& m : enabled_mods) {
        io::SaveModInfo mi;
        mi.mod_name = m.name;
        mi.pkm_path = m.filename;
        mi.crc = m.crc;
        mi.version = m.game_version;
        mi.user_version = m.user_version;
        sf.meta.mods.push_back(std::move(mi));
    }
    serialize_state(sf.state_block);
    return io::BanishedSaveCodec::write_full(path, sf);
}

bool VillageSimulation::export_original_banished_sav(const std::filesystem::path& path,
                                                     const std::vector<io::ModEntry>& enabled_mods) const {
    io::BanishedSaveMeta meta;
    meta.town_name = town_name_;
    meta.game_version = 2;
    meta.thumb_width = 172;
    meta.thumb_height = 128;
    for (const auto& m : enabled_mods) {
        io::SaveModInfo mi;
        mi.mod_name = m.name;
        mi.pkm_path = m.filename;
        mi.crc = m.crc;
        mi.version = m.game_version;
        mi.user_version = m.user_version;
        meta.mods.push_back(std::move(mi));
    }

    io::OriginalSaveWorld ow;
    ow.climate_ref = (climate_mode_ == 0) ? "Game\\Climate\\Mild.rsc:resource"
                   : (climate_mode_ == 2) ? "Game\\Climate\\Harsh.rsc:resource"
                                          : "Game\\Climate\\Fair.rsc:resource";
    ow.start_ref = "Game\\StartCondition\\Medium.rsc:resource";
    ow.terrain_ref = "Game\\Terrain\\Valleys.rsc:resource";
    ow.seed = terrain_.seed();
    ow.grid_size = terrain_.width();
    ow.heightmap_dim = ow.grid_size * 2 + 1;
    ow.month_index = month_index_;
    ow.citizen_count = static_cast<int>(citizens_.size());
    ow.heightmap.resize(static_cast<size_t>(ow.heightmap_dim) * static_cast<size_t>(ow.heightmap_dim), 0);
    for (int vy = 0; vy < ow.heightmap_dim; ++vy) {
        for (int vx = 0; vx < ow.heightmap_dim; ++vx) {
            const float h = terrain_.height_at_world(static_cast<float>(vx) * 0.5f, static_cast<float>(vy) * 0.5f);
            ow.heightmap[static_cast<size_t>(vy) * static_cast<size_t>(ow.heightmap_dim) + static_cast<size_t>(vx)] =
                static_cast<int16_t>(std::clamp(h * 512.0f, -32000.0f, 32000.0f));
        }
    }
    for (const auto& b : buildings_) {
        std::string tname = spec(b.type).template_name;
        if (b.type == BuildingType::CustomMod && b.custom_template_idx < custom_buildings_.size()) {
            tname = custom_buildings_[b.custom_template_idx].template_name;
        }
        if (tname.empty()) continue;
        ow.buildings.push_back({tname, b.tx, b.ty, building_width(b), building_height(b), (b.rotation & 3) * 90});
    }
    return io::BanishedSaveCodec::write_original_world(path, meta, ow);
}

bool VillageSimulation::load_banished_sav(const std::filesystem::path& path,
                                          io::BanishedSaveMeta* out_meta) {
    io::BanishedSaveFile sf;
    if (!io::BanishedSaveCodec::read_full(path, sf)) return false;

    // 1. Native reconstructed BSAV payload
    if (deserialize_state(sf.state_block)) {
        town_name_ = sf.meta.town_name;
        if (out_meta) *out_meta = std::move(sf.meta);
        return true;
    }

    // 2. Original Banished Application-x64.exe Block 1 GameState (0xAAAAAAAA)
    io::OriginalSaveWorld orig;
    if (!io::BanishedSaveCodec::parse_original_gamestate(sf.state_block, orig)) {
        return false;
    }

    auto map_template = [](const std::string& tname, BuildingType& out_bt) -> bool {
        if (tname == "WoodHouse") { out_bt = BuildingType::WoodHouse; return true; }
        if (tname == "StoneHouse") { out_bt = BuildingType::StoneHouse; return true; }
        if (tname == "BoardingHouse" || tname == "Hostel") { out_bt = BuildingType::Hostel; return true; }
        if (tname == "StorageBarn") { out_bt = BuildingType::StorageBarn; return true; }
        if (tname == "Market") { out_bt = BuildingType::Market; return true; }
        if (tname == "StorageYard") { out_bt = BuildingType::StorageYard; return true; }
        if (tname == "CutterYard") { out_bt = BuildingType::CutterYard; return true; }
        if (tname == "GathererShelter") { out_bt = BuildingType::GathererShelter; return true; }
        if (tname == "HunterLodge") { out_bt = BuildingType::HunterLodge; return true; }
        if (tname == "ForesterLodge") { out_bt = BuildingType::ForesterLodge; return true; }
        if (tname == "Well") { out_bt = BuildingType::Well; return true; }
        if (tname == "Chapel") { out_bt = BuildingType::Chapel; return true; }
        if (tname == "TownHall") { out_bt = BuildingType::TownHall; return true; }
        if (tname == "Blacksmith" || tname == "ToolMaker") { out_bt = BuildingType::Blacksmith; return true; }
        if (tname == "FishermansDock") { out_bt = BuildingType::FishermansDock; return true; }
        if (tname == "TradingPost") { out_bt = BuildingType::TradingPost; return true; }
        if (tname == "Tailor") { out_bt = BuildingType::Tailor; return true; }
        if (tname == "CropField") { out_bt = BuildingType::CropField; return true; }
        if (tname == "Orchard") { out_bt = BuildingType::Orchard; return true; }
        if (tname == "SchoolHouse") { out_bt = BuildingType::SchoolHouse; return true; }
        if (tname == "Herbalist") { out_bt = BuildingType::Herbalist; return true; }
        if (tname == "DoctorHouse" || tname == "Hospital") { out_bt = BuildingType::Hospital; return true; }
        if (tname == "Pasture" || tname == "AnimalShelter") { out_bt = BuildingType::Pasture; return true; }
        if (tname == "Tavern") { out_bt = BuildingType::Tavern; return true; }
        if (tname == "IronMine") { out_bt = BuildingType::IronMine; return true; }
        if (tname == "Quarry") { out_bt = BuildingType::Quarry; return true; }
        if (tname == "Cemetery") { out_bt = BuildingType::Cemetery; return true; }
        if (tname == "StorageCart") { out_bt = BuildingType::StorageCart; return true; }
        return false;
    };

    // Phase 17: Load FULL original Banished map size (up to 512x512; for modded 896x896 maps frame a generous 384x384 window around the real town!)
    const int map_sz = (orig.grid_size >= 64 && orig.grid_size <= 512)
        ? orig.grid_size
        : ((orig.grid_size > 512) ? 384 : 256);
    int center_x = orig.grid_size > 0 ? orig.grid_size / 2 : map_sz / 2;
    int center_y = orig.grid_size > 0 ? orig.grid_size / 2 : map_sz / 2;
    {
        double sum_x = 0.0, sum_y = 0.0;
        int cnt = 0;
        BuildingType tmp_bt{};
        for (const auto& ob : orig.buildings) {
            if (map_template(ob.template_name, tmp_bt)) {
                sum_x += static_cast<double>(ob.tx);
                sum_y += static_cast<double>(ob.ty);
                ++cnt;
            }
        }
        if (cnt > 0) {
            center_x = static_cast<int>(sum_x / cnt);
            center_y = static_cast<int>(sum_y / cnt);
        }
    }

    const int ox = std::clamp(center_x - map_sz / 2, 0, std::max(0, orig.grid_size - map_sz));
    const int oy = std::clamp(center_y - map_sz / 2, 0, std::max(0, orig.grid_size - map_sz));

    town_name_ = sf.meta.town_name.empty() ? "BanishedTown" : sf.meta.town_name;
    rng_state_ = orig.seed ? orig.seed : 1337u;
    next_id_ = 1;
    year_ = 1;
    month_index_ = std::clamp(orig.month_index, 0, 11);
    month_timer_ = 0.0f;
    resources_ = {};
    resources_.logs = 120; resources_.stone = 60; resources_.iron = 40;
    resources_.firewood = 120; resources_.food = 900;
    resources_.food_protein = 225; resources_.food_grain = 225; resources_.food_vegetable = 225; resources_.food_fruit = 225;
    resources_.tools = 35; resources_.iron_tools = 35;
    resources_.coats = 35; resources_.leather_coats = 20; resources_.wool_coats = 15;
    unlocked_crops_.fill(true);
    unlocked_orchards_.fill(true);
    unlocked_livestock_.fill(true);
    trade_order_ = 0;
    auto_purchase_ = false;
    buildings_.clear();
    naturals_.clear();
    citizens_.clear();
    wildlife_.clear();
    livestock_.clear();
    trader_boat_ = {};
    tornado_ = {};
    trader_cooldown_ = 25.0f;

    // Load real Banished heightmap window (downsampled 2:1 from 1025x1025 -> 1 tile = 1 unit, signed i16 / 512.0)
    if (orig.heightmap_dim > 0 && !orig.heightmap.empty()) {
        std::vector<float> hgrid(static_cast<size_t>(map_sz + 1) * static_cast<size_t>(map_sz + 1), 0.5f);
        for (int vy = 0; vy <= map_sz; ++vy) {
            const int sy = std::clamp((oy + vy) * 2, 0, orig.heightmap_dim - 1);
            for (int vx = 0; vx <= map_sz; ++vx) {
                const int sx = std::clamp((ox + vx) * 2, 0, orig.heightmap_dim - 1);
                const int16_t raw_h = orig.heightmap[static_cast<size_t>(sy) * static_cast<size_t>(orig.heightmap_dim) + static_cast<size_t>(sx)];
                hgrid[static_cast<size_t>(vy) * static_cast<size_t>(map_sz + 1) + static_cast<size_t>(vx)] =
                    static_cast<float>(raw_h) / 512.0f;
            }
        }
        terrain_.load_from_heightmap(map_sz, map_sz, hgrid, orig.seed);
    } else {
        terrain_.generate(map_sz, map_sz, orig.seed ? orig.seed : 1337u);
    }

    // Phase 17: Place ALL decoded original Banished buildings (preserving real fw/fh!), roads, bridges, tunnels, custom mod buildings, AND real trees/rocks/iron!
    int decoded_naturals = 0;
    for (const auto& ob : orig.buildings) {
        const int lx = ob.tx - ox;
        const int ly = ob.ty - oy;
        if (lx < 1 || ly < 1 || lx >= map_sz - 1 || ly >= map_sz - 1) continue;

        // 1. Roads, Bridges, Tunnels
        if (ob.template_name == "DirtRoad") {
            terrain_.set_tile(lx, ly, TileState::Road);
            continue;
        }
        if (ob.template_name == "StoneRoad") {
            terrain_.set_tile(lx, ly, TileState::StoneRoad);
            continue;
        }
        if (ob.template_name == "Tunnel") {
            terrain_.set_tile(lx, ly, TileState::Tunnel);
            continue;
        }
        if (ob.template_name == "WoodBridge" || ob.template_name == "Bridge") {
            terrain_.set_tile(lx, ly, TileState::Bridge);
            Building b;
            b.id = next_id_++;
            b.type = BuildingType::WoodBridge;
            b.tx = lx; b.ty = ly;
            b.width = std::max(1, ob.fw); b.height = std::max(1, ob.fh);
            b.rotation = (ob.angle_deg >= 45) ? (((ob.angle_deg / 90) % 4 + 4) & 3) : (ob.angle_deg & 3);
            b.complete = true;
            buildings_.push_back(b);
            continue;
        }

        // 2. Real Natural Objects (Trees, Stone Rocks, Iron Ore) from original .sav
        if (ob.template_name.find("Tree") != std::string::npos ||
            ob.template_name.find("Oak") != std::string::npos ||
            ob.template_name.find("Birch") != std::string::npos ||
            ob.template_name.find("Pine") != std::string::npos ||
            ob.template_name.find("Stone") == 0 ||
            ob.template_name.find("Iron") == 0) {
            if (terrain_.tile(lx, ly) == TileState::Free && naturals_.size() < 4500u) {
                NaturalObject no;
                no.id = next_id_++;
                no.tx = lx; no.ty = ly;
                no.yaw = rand01() * 6.28318f;
                no.scale = 0.85f + rand01() * 0.35f;
                if (ob.template_name.find("Stone") == 0) {
                    no.kind = NaturalKind::StoneRock;
                    no.yield_amount = 6;
                    terrain_.set_tile(lx, ly, TileState::Stone);
                } else if (ob.template_name.find("Iron") == 0) {
                    no.kind = NaturalKind::IronOre;
                    no.yield_amount = 6;
                    terrain_.set_tile(lx, ly, TileState::Iron);
                } else {
                    no.kind = (ob.template_name.find("Birch") != std::string::npos) ? NaturalKind::BirchTree
                            : ((ob.template_name.find("Pine") != std::string::npos) ? NaturalKind::PineTree : NaturalKind::OakTree);
                    no.yield_amount = 4;
                    terrain_.set_tile(lx, ly, TileState::Tree);
                }
                naturals_.push_back(no);
                ++decoded_naturals;
            }
            continue;
        }

        // 3. Vanilla OR Custom .pkm Mod Buildings (preserving exact ob.fw & ob.fh!)
        BuildingType bt{};
        uint16_t custom_idx = 0;
        bool matched = map_template(ob.template_name, bt);
        if (!matched) {
            for (size_t ci = 0; ci < custom_buildings_.size(); ++ci) {
                if (custom_buildings_[ci].template_name == ob.template_name) {
                    bt = BuildingType::CustomMod;
                    custom_idx = static_cast<uint16_t>(ci);
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) continue;

        const auto& sp = spec(bt);
        const int rot = (ob.angle_deg >= 45) ? (((ob.angle_deg / 90) % 4 + 4) & 3) : (ob.angle_deg & 3);
        const int fw = (ob.fw > 0 && ob.fw <= 32) ? ob.fw : ((rot % 2 == 0) ? sp.footprint_w : sp.footprint_h);
        const int fh = (ob.fh > 0 && ob.fh <= 32) ? ob.fh : ((rot % 2 == 0) ? sp.footprint_h : sp.footprint_w);
        if (lx + fw >= map_sz - 1 || ly + fh >= map_sz - 1) continue;

        Building b;
        b.id = next_id_++;
        b.type = bt;
        b.custom_template_idx = custom_idx;
        b.tx = lx;
        b.ty = ly;
        b.width = fw;
        b.height = fh;
        b.rotation = rot;
        b.variant = static_cast<uint8_t>(b.id % 3);
        b.target_workers = std::max(1, sp.max_workers);
        b.build_progress = sp.work_required;
        b.complete = true;
        buildings_.push_back(b);
        for (int y = ly; y < ly + fh; ++y) {
            for (int x = lx; x < lx + fw; ++x) {
                if (terrain_.tile(x, y) != TileState::Water) {
                    terrain_.set_tile(x, y, TileState::Building);
                }
            }
        }
    }

    // Only populate fallback forest if the original save didn't yield natural trees in our window
    if (decoded_naturals < 20) {
        populate_forest_and_ore(orig.seed);
    }

    // Spawn villagers matching decoded count (up to 240) right next to the town's actual houses!
    std::vector<const Building*> houses;
    for (const auto& b : buildings_) {
        if (b.type == BuildingType::WoodHouse || b.type == BuildingType::StoneHouse || b.type == BuildingType::Hostel) {
            houses.push_back(&b);
        }
    }
    const int spawn_pop = std::clamp(orig.citizen_count > 0 ? orig.citizen_count : 12, 10, 240);
    for (int i = 0; i < spawn_pop; ++i) {
        Citizen c;
        c.id = next_id_++;
        c.is_female = (i % 2 == 1);
        c.name = c.is_female ? FEMALE_NAMES[i % 8] : MALE_NAMES[i % 8];
        c.age = 16.0f + rand01() * 24.0f;
        c.job = static_cast<CitizenJob>(i % static_cast<int>(CitizenJob::Count));
        float wx = static_cast<float>(map_sz / 2 - 6 + (i % 12)) + 0.5f;
        float wy = static_cast<float>(map_sz / 2 - 4 + ((i / 12) % 8) * 2) + 0.5f;
        if (!houses.empty()) {
            const auto* hb = houses[static_cast<size_t>(i) % houses.size()];
            c.home_id = hb->id;
            wx = static_cast<float>(hb->tx) + static_cast<float>(building_width(*hb)) * 0.5f + (rand01() - 0.5f) * 2.0f;
            wy = static_cast<float>(hb->ty) - 0.6f + (rand01() - 0.5f) * 1.2f;
        }
        c.pos = {wx, wy, terrain_.height_at_world(wx, wy)};
        c.yaw = rand01() * 6.28318f;
        citizens_.push_back(std::move(c));
    }

    if (out_meta) *out_meta = std::move(sf.meta);
    return true;
}

} // namespace bani::game
