#pragma once

#include <hatsune/hatsune.hpp>

#include <array>

namespace hs = hatsune;

// One packed float4 per vertex (position + material), one per pose (translation + yaw).
using Float4 = std::array<float, 4>;
using Poses = std::array<Float4, 4>;
auto animate(float seconds) -> Poses;

struct Scene
{
    explicit Scene(hs::Device device);
    ~Scene();
    Scene(Scene const &) = delete;
    Scene & operator=(Scene const &) = delete;

    hs::Device device;
    hs::BufferId vertices;
    hs::ImageId enamel;
    hs::SamplerId filter;
    std::array<hs::DrawInfo, std::tuple_size_v<Poses>> meshes{};
};
