// SPDX-License-Identifier: GPL-3.0-or-later
// The headless test executable acts as the Rack host. Only this translation
// unit needs the internal constructor. Plugin code uses the public Rack API.
#include <engine/Engine.hpp>

rack::engine::Engine* createTestEngine() {
    return new rack::engine::Engine;
}
