#include "Luma/Input/Engine/InputComponent.h"

#include "Luma/Scene/ComponentReflection.h"  // SerialTraits<std::vector<std::string>>

namespace Luma {

template <>
const TypeInfo<Luma::Input::InputComponent>& GetTypeInfo<Luma::Input::InputComponent>() {
    using Luma::Input::InputComponent;
    static const TypeInfo<InputComponent> info = [] {
        TypeBuilder<InputComponent> b("Input");
        b.Property("inputAsset", &InputComponent::inputAsset)
            .Category("Input").DisplayName("Input Actions")
            .Tooltip("The .linput Input Action Asset driving this entity.");
        b.Property("defaultActionMap", &InputComponent::defaultActionMap)
            .Category("Input").DisplayName("Default Action Map");
        b.Property("defaultControlScheme", &InputComponent::defaultControlScheme)
            .Category("Input").DisplayName("Default Control Scheme");
        b.Property("globalMaps", &InputComponent::globalMaps)
            .Category("Input").DisplayName("Global Maps");
        b.Property("autoEnableInput", &InputComponent::autoEnableInput)
            .Category("Input").DisplayName("Auto Enable Input");
        b.Property("inputEnabled", &InputComponent::inputEnabled)
            .Category("Input").DisplayName("Input Enabled");
        b.Property("playerIndex", &InputComponent::playerIndex)
            .Category("Input").DisplayName("Player Index").Range(0.0, 7.0);
        b.Property("deviceAssignmentMode", &InputComponent::deviceAssignmentMode)
            .Category("Input").DisplayName("Device Assignment Mode");
        return b.Build();
    }();
    return info;
}

}  // namespace Luma

namespace Luma::Input {

Luma::RegistrationToken RegisterInputComponent(Luma::ComponentRegistry& registry) {
    Luma::ComponentDesc d;
    d.id = "Input";
    d.displayName = "Input";
    d.category = "Input";
    d.icon = "Asset";
    d.tooltip = "Drives this entity from an Input Action Asset (spec Task 011).";
    d.owner = "Engine";
    return registry.Register<InputComponent>(std::move(d));
}

}  // namespace Luma::Input
