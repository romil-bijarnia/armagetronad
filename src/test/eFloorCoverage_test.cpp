// GPL version 2 or later.
#include "eFloorCoverage.h"
#include "doctest.h"
#include <limits>

TEST_CASE("Only rows entirely inside the projected floor can overwrite their reflection")
{
    // Look along +Y, one unit above the floor. Its far edge at Y=4
    // projects to y=-.25, or row 375 of a 1000 pixel high viewport.
    float m[] = {1,0,0,0, 0,0,-1,0, 0,1,0,0, 0,-1,0,1};
    float p[] = {1,0,0,0, 0,1,0,0, 0,0,-1,-1, 0,0,-.2f,0};
    auto rows = [&] { return eFloorCoverage::CoveredRows(m, p, 1000, -10, -10, 10, 4); };
    CHECK(rows() > 350);
    CHECK(rows() < 375);
    SUBCASE("A narrow floor stops at the side before the far edge")
    {
        int const narrow = eFloorCoverage::CoveredRows(m, p, 1000, -2, -10, 10, 4);
        CHECK(narrow > 200);
        CHECK(narrow < 250);
        p[0] = -1;
        CHECK(eFloorCoverage::CoveredRows(m, p, 1000, -2, -10, 10, 4) == narrow);
    }
    SUBCASE("The near plane clips the bottom") { p[14] = -4; CHECK(rows() == 0); }
    SUBCASE("The camera is at the horizon") { m[13] = 0; CHECK(rows() == 0); }
    SUBCASE("Orthographic and invalid transforms fall back")
    {
        p[11] = 0;
        CHECK(rows() == 0);
        p[11] = -1;
        m[12] = std::numeric_limits<float>::infinity();
        CHECK(rows() == 0);
    }
    SUBCASE("Looking down fills the frame")
    {
        m[5] = 1; m[6] = 0; m[9] = 0; m[10] = 1; m[13] = 0; m[14] = -1;
        CHECK(rows() == 1000);
    }
}
