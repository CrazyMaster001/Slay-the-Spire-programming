#pragma once

#include "Character.h"

// The numeric values are stored in saves. Keep the order stable.
enum class TowerRole { Legacy = 0, Guardian = 1, Alchemist = 2 };

inline std::unique_ptr<spire::Character> makeTowerCharacter(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: return spire::createCharacter(spire::CharacterType::Ironclad);
    case TowerRole::Alchemist: return spire::createCharacter(spire::CharacterType::Silent);
    default: return nullptr;
    }
}

inline const char* towerRoleName(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: return u8"\u5b88\u5fa1\u8005";
    case TowerRole::Alchemist: return u8"\u6bd2\u672f\u5e08";
    default: return u8"\u65c5\u8005";
    }
}

struct TowerLoadout {
    int maxHp;
    int maxEnergy;
    std::vector<spire::CardDefinition> cards;
    std::vector<int> initialPile;
};

inline TowerLoadout loadTowerRole(TowerRole role) {
    auto character = makeTowerCharacter(role);
    if (!character) {
        return {60, 3, {{"strike", u8"\u6253\u51fb", 1, 6, 0, 0},
                        {"defend", u8"\u9632\u5fa1", 1, 0, 5, 0}},
                {0,0,0,0,0,1,1,1,1,1}};
    }

    TowerLoadout loadout{character->maxHp(), character->maxEnergy(), {}, {}};
    for (const auto& card : character->createInitialDeck()) {
        const auto existing = std::find_if(loadout.cards.begin(), loadout.cards.end(),
            [&card](const spire::CardDefinition& other) { return card.id == other.id; });
        const auto index = static_cast<int>(existing - loadout.cards.begin());
        if (existing == loadout.cards.end()) loadout.cards.push_back(card);
        loadout.initialPile.push_back(index);
    }
    return loadout;
}

inline const TowerLoadout& towerLoadout(TowerRole role) {
    switch (role) {
    case TowerRole::Guardian: {
        static const auto data = loadTowerRole(TowerRole::Guardian);
        return data;
    }
    case TowerRole::Alchemist: {
        static const auto data = loadTowerRole(TowerRole::Alchemist);
        return data;
    }
    default: {
        static const auto data = loadTowerRole(TowerRole::Legacy);
        return data;
    }
    }
}
