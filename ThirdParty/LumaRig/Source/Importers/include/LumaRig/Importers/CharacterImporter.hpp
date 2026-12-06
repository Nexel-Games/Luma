// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Assets/CharacterDocument.hpp"
#include "LumaRig/Diagnostics/Logger.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace lrb::importers
{

struct ImportResult
{
    bool success = false;
    std::shared_ptr<assets::CharacterDocument> document;
    std::vector<diagnostics::DiagnosticMessage> diagnostics;
};

/// Host-agnostic character importer interface.
class ICharacterImporter
{
public:
    virtual ~ICharacterImporter() = default;

    [[nodiscard]] virtual bool SupportsExtension(std::string_view extension) const noexcept = 0;
    [[nodiscard]] virtual ImportResult ImportFromFile(
        const std::filesystem::path& path,
        diagnostics::Logger& logger) = 0;
};

/// Validates an imported CharacterDocument before committing it to the editor.
class CharacterImportValidator
{
public:
    /// Returns true if the document has no fatal structural errors (warnings may still be emitted).
    static bool Validate(
        const assets::CharacterDocument& doc,
        diagnostics::Logger& logger,
        std::vector<diagnostics::DiagnosticMessage>* outDiagnostics = nullptr);
};

/// Assimp-backed importer supporting FBX, glTF 2.0, GLB, and OBJ.
class AssimpCharacterImporter final : public ICharacterImporter
{
public:
    [[nodiscard]] bool SupportsExtension(std::string_view extension) const noexcept override;
    [[nodiscard]] ImportResult ImportFromFile(
        const std::filesystem::path& path,
        diagnostics::Logger& logger) override;
};

} // namespace lrb::importers
