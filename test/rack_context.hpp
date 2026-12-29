// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <rack.hpp>

rack::engine::Engine* createTestEngine();

// Rack routes ParamQuantity reset and preset values through the engine.
struct TestRackContext {
    rack::Context context;
    rack::Context* previous = rack::contextGet();
    rack::random::Xoroshiro128Plus saved = rack::random::local();

    TestRackContext() {
        rack::contextSet(&context);
        context.engine = createTestEngine();
        rack::random::local().seed(543, 721);
    }

    ~TestRackContext() {
        rack::random::local() = saved;
        rack::contextSet(previous);
    }
};
