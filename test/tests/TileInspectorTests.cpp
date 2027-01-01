/*****************************************************************************
 * Copyright (c) 2014-2027 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TestData.h"

#include <gtest/gtest.h>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/TileInspector.h>
#include <openrct2/world/tile_element/TileElement.h>
#include <openrct2/world/tile_element/TileElementType.h>

using namespace OpenRCT2;

// Regression tests for removal of a tile's surface element. The surface is always the
// first element of a tile; TileElementRemove re-marks the element *before* the removed
// one as the new last element of the tile. Removing the surface of the first tile of
// the map therefore wrote 15 bytes before the tileElements array (heap out-of-bounds
// read-modify-write), and removing the surface of any other tile left it without a
// surface. Reachable through the tile inspector UI, a networked modifyTile action
// (TileModifyType::anyRemove) and the scripting API (tile.removeElement).
class TileInspectorRemoveSurface : public testing::Test
{
protected:
    static void SetUpTestCase()
    {
        std::string parkPath = TestData::GetParkPath("BigMapTest.sv6");
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        bool initialised = _context->Initialise();
        ASSERT_TRUE(initialised);

        bool loaded = _context->LoadParkFromFile(parkPath);
        ASSERT_TRUE(loaded);
        GameLoadInit(); // NB: calls `setActiveScene`

        // Changed in some tests. Store to restore its value
        _gLegacyScene = gLegacyScene;
        SUCCEED();
    }

    static void TearDownTestCase()
    {
        if (_context)
            _context.reset();

        gLegacyScene = _gLegacyScene;
    }

private:
    static std::shared_ptr<IContext> _context;
    static LegacyScene _gLegacyScene;
};

std::shared_ptr<IContext> TileInspectorRemoveSurface::_context;
LegacyScene TileInspectorRemoveSurface::_gLegacyScene;

TEST_F(TileInspectorRemoveSurface, SurfaceOfFirstTileCannotBeRemoved)
{
    // Tile (0, 0) is the first tile of the map, so its elements sit at the very start
    // of the tileElements array. This is the exact configuration the network PoC used.
    const CoordsXY loc{ 0, 0 };

    const auto* firstElement = MapGetFirstElementAt(loc);
    ASSERT_NE(firstElement, nullptr);
    ASSERT_EQ(firstElement->getType(), TileElementType::surface);

    // Execute path (what a networked modifyTile action runs). Before the fix this
    // returned ok and performed the out-of-bounds write.
    const auto result = TileInspector::RemoveElementAt(loc, 0, /*isExecuting=*/true);
    EXPECT_NE(result.error, GameActions::Status::ok);

    // Query path (what the tile inspector validates against) must reject it too.
    const auto queryResult = TileInspector::RemoveElementAt(loc, 0, /*isExecuting=*/false);
    EXPECT_NE(queryResult.error, GameActions::Status::ok);

    // The surface must still be there, untouched.
    const auto* firstElementAfter = MapGetFirstElementAt(loc);
    ASSERT_NE(firstElementAfter, nullptr);
    EXPECT_EQ(firstElementAfter->getType(), TileElementType::surface);
    EXPECT_TRUE(firstElementAfter->isLastForTile());
}

// The surface check must not over-block: removing non-surface elements has to keep
// working. Uses a second park that is known to contain multi-element tiles.
class TileInspectorRemoveNonSurface : public testing::Test
{
protected:
    static void SetUpTestCase()
    {
        std::string parkPath = TestData::GetParkPath("tile-element-tests.sv6");
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        bool initialised = _context->Initialise();
        ASSERT_TRUE(initialised);

        bool loaded = _context->LoadParkFromFile(parkPath);
        ASSERT_TRUE(loaded);
        GameLoadInit(); // NB: calls `setActiveScene`

        // Changed in some tests. Store to restore its value
        _gLegacyScene = gLegacyScene;
        SUCCEED();
    }

    static void TearDownTestCase()
    {
        if (_context)
            _context.reset();

        gLegacyScene = _gLegacyScene;
    }

private:
    static std::shared_ptr<IContext> _context;
    static LegacyScene _gLegacyScene;
};

std::shared_ptr<IContext> TileInspectorRemoveNonSurface::_context;
LegacyScene TileInspectorRemoveNonSurface::_gLegacyScene;

TEST_F(TileInspectorRemoveNonSurface, NonSurfaceElementRemovalStillAllowed)
{
    // Find the first tile with at least two elements and check that query-mode removal
    // of element 1 (necessarily not the surface) is still accepted. Query mode performs
    // no mutation, so the rest of the fixture is unaffected.
    for (int32_t y = 0; y < 255; y++)
    {
        for (int32_t x = 0; x < 255; x++)
        {
            const CoordsXY loc{ x * 32, y * 32 };
            auto* first = MapGetFirstElementAt(loc);
            if (first == nullptr)
            {
                continue;
            }

            int32_t numElements = 0;
            for (auto* element = first;; element++)
            {
                numElements++;
                if (element->isLastForTile())
                {
                    break;
                }
            }

            if (numElements >= 2)
            {
                const auto result = TileInspector::RemoveElementAt(loc, 1, /*isExecuting=*/false);
                EXPECT_EQ(result.error, GameActions::Status::ok);
                return;
            }
        }
    }

    GTEST_SKIP() << "No tile with more than one element found.";
}