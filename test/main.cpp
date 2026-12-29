// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/plugin.hpp"
#include <catch_amalgamated.hpp>

int main(int argc, char** argv) {
    rack::Plugin plugin;
    init(&plugin);
    return Catch::Session().run(argc, argv);
}
