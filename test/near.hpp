// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <catch_amalgamated.hpp>
#include <cmath>
#include <string>

// Preserve the suite's strict absolute tolerance and float conversions.
class Near : public Catch::Matchers::MatcherBase<float> {
    float expected;
    float tolerance;

public:
    explicit Near(float expected, float tolerance = 0.0001f)
        : expected(expected), tolerance(tolerance) {}

    bool match(const float& actual) const override {
        return std::abs(actual - expected) < tolerance;
    }

    std::string describe() const override {
        return "differs from " + Catch::StringMaker<float>::convert(expected)
            + " by less than " + Catch::StringMaker<float>::convert(tolerance);
    }
};
