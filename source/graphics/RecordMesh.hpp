#pragma once

#include <cstdint>
#include <vector>

namespace practice::record {

enum class Color : std::uint8_t { Ink, Pink, Cyan, Cream, White, Ice, Teal, Count };

struct Point {
    float x, y, z;

    Point operator+(Point other) const { return {x + other.x, y + other.y, z + other.z}; }
    Point operator-(Point other) const { return {x - other.x, y - other.y, z - other.z}; }
    Point operator*(float scale) const { return {x * scale, y * scale, z * scale}; }
};

struct Vertex {
    Point position;
    Color color;
};

struct Mesh {
    using Index = std::uint16_t;
    std::vector<Vertex> vertices;
    std::vector<Index> indices;

    Index add(Point position, Color color)
    {
        auto index = static_cast<Index>(vertices.size());
        vertices.push_back({position, color});
        return index;
    }

    void triangle(Index a, Index b, Index c) { indices.insert(indices.end(), {a, b, c}); }

    void quad(Index a, Index b, Index c, Index d)
    {
        triangle(a, b, c);
        triangle(a, c, d);
    }
};

inline constexpr float pi = 3.141592654f;
inline constexpr float tiltRow = .415f;
inline constexpr float tiltDepth = .9098214f;

// Screen x and y are in pixels at convergence. Positive z points toward the viewer.
inline float disparity(Point point) { return .48f - .062f * point.z; }

inline Point vinyl(float x, float y, float height = 0)
{
    return {100.7f + x, 79.05f + tiltRow * y - tiltDepth * height, tiltDepth * y + tiltRow * height};
}

inline Point contact() { return vinyl(13.75f, 5.8f); }

Mesh makeMesh();

}
