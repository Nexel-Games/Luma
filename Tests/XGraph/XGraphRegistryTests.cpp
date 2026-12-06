#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <unordered_set>

#include "Luma/Serialization/Json.h"
#include "Luma/XGraph/Core/XGraphNodeFactory.h"
#include "Luma/XGraph/Core/XGraphRegistry.h"

using namespace Luma::XGraph;

TEST_CASE("XGraph Registry contains all 702 JSON catalog nodes with zero errors", "[xgraph][registry]") {
    const auto& reg = NodeRegistry::Default();
    REQUIRE(reg.Size() >= 702);

    std::ifstream ifs(std::string(LUMA_SOURCE_DIR) + "/docs/XGRAPH/Luma_XGraph_Node_Registry.json",
                      std::ios::binary);
    REQUIRE(ifs.good());
    std::ostringstream oss;
    oss << ifs.rdbuf();

    std::string parseErr;
    auto parsed = Luma::ParseJson(oss.str(), &parseErr);
    REQUIRE(parsed.has_value());

    const auto* nodesArr = parsed->Find("nodes");
    REQUIRE(nodesArr != nullptr);
    REQUIRE(nodesArr->IsArray());
    REQUIRE(nodesArr->Elements().size() == 702);

    std::unordered_set<std::string> seenIds;
    for (const auto& entry : nodesArr->Elements()) {
        std::string nodeTypeId = entry.Find("nodeTypeId")->AsString();
        REQUIRE(!nodeTypeId.empty());
        REQUIRE(seenIds.insert(nodeTypeId).second);
        const NodeDefinition* def = reg.FindNodeDefinition(nodeTypeId);
        REQUIRE(def != nullptr);
        REQUIRE(!def->displayName.empty());
        REQUIRE(!def->category.empty());
        REQUIRE(!def->iconId.empty());

        // Every registered node must be instantiable via NodeFactory
        PinId nextPin = 1;
        DiagnosticLog diag;
        auto inst = NodeFactory::CreateNode(reg, nodeTypeId, 1, 1, nextPin, {0.0f, 0.0f}, &diag);
        REQUIRE(inst != nullptr);
        REQUIRE(!inst->isUnresolved);
        REQUIRE(!diag.HasErrors());
    }

    DiagnosticLog regDiag;
    reg.ValidateRegistry(regDiag);
    REQUIRE(!regDiag.HasErrors());
}

TEST_CASE("XGraph Registry exposes Unified EngineAPI nodes", "[xgraph][registry][api]") {
    const auto& reg = NodeRegistry::Default();
    auto apiNodes = reg.SearchNodes("", GraphContextKind::All);
    Luma::usize engineApiCount = 0;
    for (const auto* d : apiNodes) {
        if (d->nodeTypeId.rfind("xg.api.", 0) == 0) ++engineApiCount;
    }
    REQUIRE(engineApiCount > 0);
}
