#pragma once
#include "baseline/games/profile.hpp"

namespace baseline {
inline Json report(const Snapshot& s) {
    Json phases;
    constexpr const char* names[]={"discovery","position","details","camera","diagnostics"};
    for(unsigned i=0;i<s.telemetry.phases.size();++i) {
        const auto& c=s.telemetry.phases[i];
        phases[names[i]]={{"batches",c.batches},{"prepared_ranges",c.prepared},{"failed_ranges",c.failed},
            {"requested_bytes",c.requested_bytes},{"received_bytes",c.received_bytes},
            {"prepare_ms",c.prepare_ms},{"execute_ms",c.execute_ms},{"clear_ms",c.clear_ms}};
    }
    std::size_t skeletons=0,bones=0;for(const auto& e:s.entities){if(!e.bones.empty())++skeletons;bones+=e.bones.size();}
    return {{"sample_ms",s.sample_ms},{"skeleton_entities",skeletons},{"bone_points",bones},{"rejected_skeletons",s.rejected_skeletons},{"sequence",s.sequence},{"generation",s.generation},{"process_connected",s.process_connected},
        {"world_ready",s.world_ready},{"entities",s.entities.size()},{"status",s.status},
        {"counter_scope","cumulative for this Backend instance"},{"phases",phases},
        {"scatter_handles_opened",s.telemetry.handles_opened},{"scatter_handles_closed",s.telemetry.handles_closed},
        {"scatter_clear_failures",s.telemetry.clear_failures}};
}
}
