#pragma once

#include <memory>
#include <string>

#include "Luma/UI/CanvasAsset.h"
#include "Luma/UI/UIRegistry.h"

namespace Luma::UI {

class CanvasInstance {
public:
    static std::unique_ptr<CanvasInstance> Create(std::shared_ptr<const CanvasAsset> asset,
                                                  std::string* error = nullptr);

    const CanvasAsset& Asset() const { return *m_asset; }
    const std::shared_ptr<const CanvasAsset>& AssetResource() const { return m_asset; }
    Registry& Elements() { return m_elements; }
    const Registry& Elements() const { return m_elements; }

    bool IsVisible() const { return m_visible; }
    void SetVisible(bool visible) { m_visible = visible; }
    bool IsEnabled() const { return m_enabled; }
    void SetEnabled(bool enabled) { m_enabled = enabled; }

    // Applies authored animation to this live instance. Source assets stay immutable.
    void SampleAnimation(f32 time);
    void ResetAnimation();

private:
    CanvasInstance(std::shared_ptr<const CanvasAsset> asset, Registry elements)
        : m_asset(std::move(asset)), m_elements(std::move(elements)) {}

    std::shared_ptr<const CanvasAsset> m_asset;
    Registry m_elements;
    bool m_visible = true;
    bool m_enabled = true;
};

}  // namespace Luma::UI
