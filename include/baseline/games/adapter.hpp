#pragma once
#include "baseline/games/profile.hpp"
#include "baseline/games/chained.hpp"
#include <memory>

namespace baseline {
inline std::unique_ptr<GameAdapter> make_adapter(const Profile& profile) {
    if(profile.adapter=="flat-records-v1"||profile.adapter=="flat-records-v2")
        return std::make_unique<FlatRecordAdapter>(profile);
    if(profile.adapter=="chained-records-v1")
        return std::make_unique<ChainedRecordAdapter>(profile);
    throw std::invalid_argument("Unsupported adapter: "+profile.adapter);
}
}
