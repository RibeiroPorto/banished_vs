#pragma once

#include "io/virtual_fs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bani::asset {

struct BuildRequirement {
    std::string material_ref;
    int32_t count = 0;
};

struct BuildingTemplateData {
    std::vector<BuildRequirement> requirements;
    int32_t work_required = 0;
    int32_t footprint_w = 0;
    int32_t footprint_h = 0;
    int32_t max_families = 0;
    int32_t max_occupants = 0;
    float warmth = 0.0f;
    float fuel_cap = 0.0f;
    bool loaded_build = false;
    bool loaded_map = false;
    bool loaded_residence = false;
};

struct CitizenTemplateData {
    float aging_factor = 2.0f; // Base Banished = 2.0; oneyearisoneyear.pkm overrides to 1.2!
    float base_params[12]{};
    bool loaded = false;
};

struct CustomBuildingTemplate {
    std::string template_name;
    std::string display_name;
    std::string mesh_crs_path;
    int footprint_w = 4;
    int footprint_h = 4;
    int cost_logs = 16;
    int cost_stone = 8;
    int cost_iron = 0;
    float work_required = 10.0f;
    int housing_capacity = 0;
    int max_workers = 0;
};

// Dynamically reads real game parameters from Banished Template\*.crs assets (respecting .pkm mod overrides!).
class TemplateLoader {
public:
    // Loads Template\<template_name>_build.crs, _map.crs, and _residence.crs from VirtualFS.
    static bool load_building_template(const io::VirtualFS& vfs,
                                       const std::string& template_name,
                                       BuildingTemplateData& out);

    // Loads Template\Citizen_citizen.crs from VirtualFS (reflects mods like oneyearisoneyear.pkm).
    static bool load_citizen_template(const io::VirtualFS& vfs, CitizenTemplateData& out);

    // Data-driven discovery of custom buildings added by enabled .pkm mods (e.g. DSSmallVillage, ColonialCharter, MegaMod).
    static int discover_custom_buildings(const io::VirtualFS& vfs,
                                         std::vector<CustomBuildingTemplate>& out,
                                         size_t max_count = 48);
};

} // namespace bani::asset
