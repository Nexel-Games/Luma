#include <Luma/CRXSH/Collision/Broadphase.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Collision {

DynamicAABBTree::DynamicAABBTree() {
    m_nodes.resize(64);
    for (uint32_t i = 0; i < 63; ++i) {
        m_nodes[i].parent = i + 1;
        m_nodes[i].height = -1;
    }
    m_nodes[63].parent = NullNode;
    m_nodes[63].height = -1;
    m_freeList = 0;
}

uint32_t DynamicAABBTree::allocateNode() {
    if (m_freeList == NullNode) {
        const uint32_t oldSize = static_cast<uint32_t>(m_nodes.size());
        m_nodes.resize(oldSize * 2);
        for (uint32_t i = oldSize; i < m_nodes.size() - 1; ++i) {
            m_nodes[i].parent = i + 1;
            m_nodes[i].height = -1;
        }
        m_nodes.back().parent = NullNode;
        m_nodes.back().height = -1;
        m_freeList = oldSize;
    }

    const uint32_t nodeIndex = m_freeList;
    m_freeList = m_nodes[nodeIndex].parent;
    m_nodes[nodeIndex].parent = NullNode;
    m_nodes[nodeIndex].child1 = NullNode;
    m_nodes[nodeIndex].child2 = NullNode;
    m_nodes[nodeIndex].height = 0;
    m_nodeCount++;
    return nodeIndex;
}

void DynamicAABBTree::freeNode(uint32_t nodeIndex) {
    m_nodes[nodeIndex].parent = m_freeList;
    m_nodes[nodeIndex].height = -1;
    m_freeList = nodeIndex;
    m_nodeCount--;
}

void DynamicAABBTree::clear() {
    m_root = NullNode;
    m_nodeCount = 0;
    for (uint32_t i = 0; i < m_nodes.size() - 1; ++i) {
        m_nodes[i].parent = i + 1;
        m_nodes[i].height = -1;
    }
    m_nodes.back().parent = NullNode;
    m_nodes.back().height = -1;
    m_freeList = 0;
}

const Math::AABB& DynamicAABBTree::getFatAABB(uint32_t nodeIndex) const noexcept {
    return m_nodes[nodeIndex].aabb;
}

BodyHandle DynamicAABBTree::getBodyHandle(uint32_t nodeIndex) const noexcept {
    return m_nodes[nodeIndex].bodyHandle;
}

uint32_t DynamicAABBTree::insertLeaf(BodyHandle handle, const Math::AABB& aabb) {
    const uint32_t leaf = allocateNode();
    // Expand bounds with fat margin
    m_nodes[leaf].aabb = Math::AABB{
        aabb.min - Math::Vec3{FatMargin},
        aabb.max + Math::Vec3{FatMargin}
    };
    m_nodes[leaf].bodyHandle = handle;
    m_nodes[leaf].height = 0;

    insertLeafInternal(leaf);
    return leaf;
}

void DynamicAABBTree::removeLeaf(uint32_t nodeIndex) {
    removeLeafInternal(nodeIndex);
    freeNode(nodeIndex);
}

bool DynamicAABBTree::updateLeaf(uint32_t nodeIndex, const Math::AABB& newAABB) {
    // If the new AABB is still within the fat AABB, do not reconstruct
    if (m_nodes[nodeIndex].aabb.contains(newAABB.min) && m_nodes[nodeIndex].aabb.contains(newAABB.max)) {
        return false;
    }

    removeLeafInternal(nodeIndex);
    m_nodes[nodeIndex].aabb = Math::AABB{
        newAABB.min - Math::Vec3{FatMargin},
        newAABB.max + Math::Vec3{FatMargin}
    };
    insertLeafInternal(nodeIndex);
    return true;
}

void DynamicAABBTree::insertLeafInternal(uint32_t leaf) {
    if (m_root == NullNode) {
        m_root = leaf;
        m_nodes[m_root].parent = NullNode;
        return;
    }

    // Find best sibling using surface area heuristic
    const Math::AABB leafAABB = m_nodes[leaf].aabb;
    uint32_t index = m_root;
    while (!m_nodes[index].isLeaf()) {
        const uint32_t child1 = m_nodes[index].child1;
        const uint32_t child2 = m_nodes[index].child2;

        Math::AABB combined = m_nodes[index].aabb;
        combined.encapsulate(leafAABB);

        // Cost of creating a new parent for this node and the new leaf
        const Math::Vec3 ext = combined.extents();
        const Real area = 2.0f * (ext.x * ext.y + ext.y * ext.z + ext.z * ext.x);

        const Math::Vec3 leafExt = leafAABB.extents();
        const Real leafArea = 2.0f * (leafExt.x * leafExt.y + leafExt.y * leafExt.z + leafExt.z * leafExt.x);
        const Real cost = 2.0f * area;
        const Real inheritanceCost = 2.0f * (area - leafArea);

        // Cost of descending into child1
        Math::AABB aabb1 = leafAABB;
        aabb1.encapsulate(m_nodes[child1].aabb);
        const Math::Vec3 ext1 = aabb1.extents();
        const Real area1 = 2.0f * (ext1.x * ext1.y + ext1.y * ext1.z + ext1.z * ext1.x);
        const Real cost1 = (m_nodes[child1].isLeaf() ? area1 : (area1 - leafArea)) + inheritanceCost;

        // Cost of descending into child2
        Math::AABB aabb2 = leafAABB;
        aabb2.encapsulate(m_nodes[child2].aabb);
        const Math::Vec3 ext2 = aabb2.extents();
        const Real area2 = 2.0f * (ext2.x * ext2.y + ext2.y * ext2.z + ext2.z * ext2.x);
        const Real cost2 = (m_nodes[child2].isLeaf() ? area2 : (area2 - leafArea)) + inheritanceCost;

        if (cost < cost1 && cost < cost2) {
            break;
        }
        index = (cost1 < cost2) ? child1 : child2;
    }

    const uint32_t sibling = index;

    // Create a new parent
    const uint32_t oldParent = m_nodes[sibling].parent;
    const uint32_t newParent = allocateNode();
    m_nodes[newParent].parent = oldParent;
    m_nodes[newParent].aabb = leafAABB;
    m_nodes[newParent].aabb.encapsulate(m_nodes[sibling].aabb);
    m_nodes[newParent].height = m_nodes[sibling].height + 1;

    if (oldParent != NullNode) {
        if (m_nodes[oldParent].child1 == sibling) {
            m_nodes[oldParent].child1 = newParent;
        } else {
            m_nodes[oldParent].child2 = newParent;
        }
    } else {
        m_root = newParent;
    }

    m_nodes[newParent].child1 = sibling;
    m_nodes[newParent].child2 = leaf;
    m_nodes[sibling].parent = newParent;
    m_nodes[leaf].parent = newParent;

    // Walk back up and refit / balance
    index = m_nodes[leaf].parent;
    while (index != NullNode) {
        index = balance(index);
        const uint32_t c1 = m_nodes[index].child1;
        const uint32_t c2 = m_nodes[index].child2;

        m_nodes[index].height = 1 + (std::max)(m_nodes[c1].height, m_nodes[c2].height);
        m_nodes[index].aabb = m_nodes[c1].aabb;
        m_nodes[index].aabb.encapsulate(m_nodes[c2].aabb);

        index = m_nodes[index].parent;
    }
}

void DynamicAABBTree::removeLeafInternal(uint32_t leaf) {
    if (leaf == m_root) {
        m_root = NullNode;
        return;
    }

    const uint32_t parent = m_nodes[leaf].parent;
    const uint32_t grandParent = m_nodes[parent].parent;
    const uint32_t sibling = (m_nodes[parent].child1 == leaf) ? m_nodes[parent].child2 : m_nodes[parent].child1;

    if (grandParent != NullNode) {
        if (m_nodes[grandParent].child1 == parent) {
            m_nodes[grandParent].child1 = sibling;
        } else {
            m_nodes[grandParent].child2 = sibling;
        }
        m_nodes[sibling].parent = grandParent;
        freeNode(parent);

        uint32_t index = grandParent;
        while (index != NullNode) {
            index = balance(index);
            const uint32_t c1 = m_nodes[index].child1;
            const uint32_t c2 = m_nodes[index].child2;

            m_nodes[index].aabb = m_nodes[c1].aabb;
            m_nodes[index].aabb.encapsulate(m_nodes[c2].aabb);
            m_nodes[index].height = 1 + (std::max)(m_nodes[c1].height, m_nodes[c2].height);

            index = m_nodes[index].parent;
        }
    } else {
        m_root = sibling;
        m_nodes[sibling].parent = NullNode;
        freeNode(parent);
    }
}

uint32_t DynamicAABBTree::balance(uint32_t iA) {
    Node* A = &m_nodes[iA];
    if (A->isLeaf() || A->height < 2) {
        return iA;
    }

    const uint32_t iB = A->child1;
    const uint32_t iC = A->child2;
    Node* B = &m_nodes[iB];
    Node* C = &m_nodes[iC];

    const int32_t balanceFactor = C->height - B->height;
    // Rotate C up
    if (balanceFactor > 1) {
        const uint32_t iF = C->child1;
        const uint32_t iG = C->child2;
        Node* F = &m_nodes[iF];
        Node* G = &m_nodes[iG];

        C->child1 = iA;
        C->parent = A->parent;
        A->parent = iC;

        if (C->parent != NullNode) {
            if (m_nodes[C->parent].child1 == iA) {
                m_nodes[C->parent].child1 = iC;
            } else {
                m_nodes[C->parent].child2 = iC;
            }
        } else {
            m_root = iC;
        }

        if (F->height > G->height) {
            C->child2 = iF;
            A->child2 = iG;
            G->parent = iA;
            A->aabb = B->aabb; A->aabb.encapsulate(G->aabb);
            C->aabb = A->aabb; C->aabb.encapsulate(F->aabb);
            A->height = 1 + (std::max)(B->height, G->height);
            C->height = 1 + (std::max)(A->height, F->height);
        } else {
            C->child2 = iG;
            A->child2 = iF;
            F->parent = iA;
            A->aabb = B->aabb; A->aabb.encapsulate(F->aabb);
            C->aabb = A->aabb; C->aabb.encapsulate(G->aabb);
            A->height = 1 + (std::max)(B->height, F->height);
            C->height = 1 + (std::max)(A->height, G->height);
        }
        return iC;
    }

    // Rotate B up
    if (balanceFactor < -1) {
        const uint32_t iD = B->child1;
        const uint32_t iE = B->child2;
        Node* D = &m_nodes[iD];
        Node* E = &m_nodes[iE];

        B->child1 = iA;
        B->parent = A->parent;
        A->parent = iB;

        if (B->parent != NullNode) {
            if (m_nodes[B->parent].child1 == iA) {
                m_nodes[B->parent].child1 = iB;
            } else {
                m_nodes[B->parent].child2 = iB;
            }
        } else {
            m_root = iB;
        }

        if (D->height > E->height) {
            B->child2 = iD;
            A->child1 = iE;
            E->parent = iA;
            A->aabb = C->aabb; A->aabb.encapsulate(E->aabb);
            B->aabb = A->aabb; B->aabb.encapsulate(D->aabb);
            A->height = 1 + (std::max)(C->height, E->height);
            B->height = 1 + (std::max)(A->height, D->height);
        } else {
            B->child2 = iE;
            A->child1 = iD;
            D->parent = iA;
            A->aabb = C->aabb; A->aabb.encapsulate(D->aabb);
            B->aabb = A->aabb; B->aabb.encapsulate(E->aabb);
            A->height = 1 + (std::max)(C->height, D->height);
            B->height = 1 + (std::max)(A->height, E->height);
        }
        return iB;
    }

    return iA;
}

void DynamicAABBTree::queryOverlaps(const Math::AABB& aabb, std::vector<BodyHandle>& outBodies) const {
    if (m_root == NullNode) {
        return;
    }

    std::vector<uint32_t> stack;
    stack.reserve(64);
    stack.push_back(m_root);

    while (!stack.empty()) {
        const uint32_t nodeIndex = stack.back();
        stack.pop_back();

        const Node& node = m_nodes[nodeIndex];
        if (node.aabb.intersects(aabb)) {
            if (node.isLeaf()) {
                outBodies.push_back(node.bodyHandle);
            } else {
                stack.push_back(node.child1);
                stack.push_back(node.child2);
            }
        }
    }
}

void DynamicAABBTree::queryPairs(std::vector<std::pair<BodyHandle, BodyHandle>>& outPairs) const {
    if (m_root == NullNode || m_nodes[m_root].isLeaf()) {
        return;
    }

    std::vector<uint32_t> internalNodes;
    internalNodes.reserve(m_nodeCount);
    internalNodes.push_back(m_root);

    std::vector<std::pair<uint32_t, uint32_t>> stack;
    stack.reserve(128);

    while (!internalNodes.empty()) {
        const uint32_t node = internalNodes.back();
        internalNodes.pop_back();

        const uint32_t c1 = m_nodes[node].child1;
        const uint32_t c2 = m_nodes[node].child2;

        if (c1 != NullNode && !m_nodes[c1].isLeaf()) {
            internalNodes.push_back(c1);
        }
        if (c2 != NullNode && !m_nodes[c2].isLeaf()) {
            internalNodes.push_back(c2);
        }

        if (c1 != NullNode && c2 != NullNode) {
            stack.emplace_back(c1, c2);
        }
    }

    while (!stack.empty()) {
        const auto [nodeA, nodeB] = stack.back();
        stack.pop_back();

        if (nodeA == NullNode || nodeB == NullNode) {
            continue;
        }

        const Node& nA = m_nodes[nodeA];
        const Node& nB = m_nodes[nodeB];

        if (!nA.aabb.intersects(nB.aabb)) {
            continue;
        }

        const bool leafA = nA.isLeaf();
        const bool leafB = nB.isLeaf();

        if (leafA && leafB) {
            if (nA.bodyHandle != nB.bodyHandle) {
                outPairs.emplace_back(nA.bodyHandle, nB.bodyHandle);
            }
        } else if (leafA) {
            stack.emplace_back(nodeA, nB.child1);
            stack.emplace_back(nodeA, nB.child2);
        } else if (leafB) {
            stack.emplace_back(nA.child1, nodeB);
            stack.emplace_back(nA.child2, nodeB);
        } else {
            stack.emplace_back(nA.child1, nB.child1);
            stack.emplace_back(nA.child1, nB.child2);
            stack.emplace_back(nA.child2, nB.child1);
            stack.emplace_back(nA.child2, nB.child2);
        }
    }
}

} // namespace Luma::CRXSH::Collision
