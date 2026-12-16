#include <doctest/doctest.h>
#include "graphics/RecordMesh.hpp"
#include <algorithm>

using namespace practice::record;

TEST_CASE("Record mesh fits the approved symbol bounds in both eyes")
{
    const auto mesh = makeMesh();
    for (float eye : {-1.f, 0.f, 1.f}) {
        float left = 400, right = 0, top = 240, bottom = 0;
        for (const auto& vertex : mesh.vertices) {
            const auto p = vertex.position;
            float column = p.x + disparity(p) * eye;
            left = std::min(left, column);
            right = std::max(right, column);
            top = std::min(top, p.y);
            bottom = std::max(bottom, p.y);
        }
        CAPTURE(eye);
        CHECK(left >= 55);
        CHECK(right <= 141);
        CHECK(top >= 39);
        CHECK(bottom <= 99);
    }
    CHECK(mesh.indices.size() % 3 == 0);
    CHECK(*std::max_element(mesh.indices.begin(), mesh.indices.end()) < mesh.vertices.size());
}

TEST_CASE("Record mesh keeps the sparkle and stylus point on the tilted vinyl")
{
    const auto mesh = makeMesh();
    const auto touch = contact();
    float rear = -100, front = 100, handle = 100;
    bool sparkleAtContact = false, stylusAtContact = false;
    for (const auto& vertex : mesh.vertices) {
        const auto p = vertex.position;
        if (vertex.color == Color::Pink) {
            rear = std::max(rear, disparity(p));
            front = std::min(front, disparity(p));
        }
        if (vertex.color == Color::White)
            handle = std::min(handle, disparity(p));
        if (p.x == touch.x && p.y == touch.y && p.z == touch.z) {
            sparkleAtContact |= vertex.color == Color::Cyan;
            stylusAtContact |= vertex.color == Color::White;
        }
    }
    CHECK(rear - front > 3.5f);
    CHECK(handle < front - 1.5f);
    CHECK(touch.z == doctest::Approx((touch.y - vinyl(0, 0).y) * tiltDepth / tiltRow));
    CHECK(sparkleAtContact);
    CHECK(stylusAtContact);
}
