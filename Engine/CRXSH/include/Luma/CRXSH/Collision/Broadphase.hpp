#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <vector>
#include <utility>

namespace Luma::CRXSH::Collision {

class LUMA_API DynamicAABBTree {
public:
    static constexpr uint32_t NullNode = 0xFFFFFFFF;
    static constexpr Real FatMargin = 0.05f;

    struct Node {
        Math::AABB aabb;
        BodyHandle bodyHandle{};
        uint32_t parent{NullNode};
        uint32_t child1{NullNode};
        uint32_t child2{NullNode};
        int32_t height{-1}; // -1 for free node, 0 for leaf, >0 for internal node

        [[nodiscard]] constexpr bool isLeaf() const noexcept {
            return child1 == NullNode;
        }
    };

    DynamicAABBTree();
    ~DynamicAABBTree() = default;

    uint32_t insertLeaf(BodyHandle handle, const Math::AABB& aabb);
    void removeLeaf(uint32_t nodeIndex);
    bool updateLeaf(uint32_t nodeIndex, const Math::AABB& newAABB);

    [[nodiscard]] const Math::AABB& getFatAABB(uint32_t nodeIndex) const noexcept;
    [[nodiscard]] BodyHandle getBodyHandle(uint32_t nodeIndex) const noexcept;

    void queryOverlaps(const Math::AABB& aabb, std::vector<BodyHandle>& outBodies) const;
    void queryPairs(std::vector<std::pair<BodyHandle, BodyHandle>>& outPairs) const;

    void clear();

private:
    uint32_t allocateNode();
    void freeNode(uint32_t nodeIndex);
    void insertLeafInternal(uint32_t leaf);
    void removeLeafInternal(uint32_t leaf);
    uint32_t balance(uint32_t node);

    std::vector<Node> m_nodes;
    uint32_t m_root{NullNode};
    uint32_t m_freeList{NullNode};
    uint32_t m_nodeCount{0};
};

} // namespace Luma::CRXSH::Collision
