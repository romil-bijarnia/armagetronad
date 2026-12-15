// GPL-2.0-or-later.
#include "gCycleMovement.h"
#include "eGrid.h"
#include "doctest.h"
#include <stdexcept>
#include <vector>

namespace
{
// Use the game's turn delays, input queue and direction changes. Only replace
// the straight-line step, so unrelated wall contacts don't affect this test.
class TestRider : public gCycleMovement
{
public:
    explicit TestRider(eGrid* grid)
        : gCycleMovement(grid, eCoord(0, 0), eCoord(1, 0)) {}

    std::vector<REAL> times;
    std::vector<int> directions;

private:
    nNetObjectDescriptorBase const& DoGetDescriptor() const override
    {
        throw std::logic_error("local test rider cannot be transmitted");
    }
    bool TimestepCore(REAL time, bool) override
    {
        lastTime = time;
        return false;
    }
    bool DoTurn(int direction) override
    {
        if (!gCycleMovement::DoTurn(direction))
            return false;
        times.push_back(LastTime());
        directions.push_back(direction);
        return true;
    }
};

TEST_CASE("Buffered turns follow the original one-turn-per-step timing")
{
    tJUST_CONTROLLED_PTR<eGrid> grid = new eGrid();
    grid->Create();
    tJUST_CONTROLLED_PTR<TestRider> rider = new TestRider(grid);
    REQUIRE(rider->Turn(1));
    REQUIRE_FALSE(rider->Turn(-1));
    REQUIRE_FALSE(rider->Turn(1));
    REAL const first = rider->GetNextTurn(-1);
    REAL const finish = first + rider->GetTurnDelay() + rider->GetTurnDelayDb() + 1;
    CHECK_FALSE(rider->Timestep(first));
    REQUIRE(rider->times.size() == 1);
    CHECK_FALSE(rider->Timestep(finish));
    REQUIRE(rider->times.size() == 2);
    CHECK(rider->times[1] == doctest::Approx(first));
    CHECK_FALSE(rider->Timestep(finish + .01f));
    std::vector<int> const expected{1, -1, 1};
    REQUIRE(rider->directions == expected);
    CHECK(rider->times[2] == doctest::Approx(finish));
    rider = nullptr;
    grid->Clear();
}
} // namespace
