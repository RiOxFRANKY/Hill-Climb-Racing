#include "terrain_raster.h"

#include <QColor>
#include <QPainter>
#include <QVarLengthArray>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Render {

using namespace Terrain;

namespace {

// Colours for one ground style. The column is drawn top-down as: outline,
// one highlight row, the top layer (grass, sand, snow...), an edge row, then
// the body (soil, rock...) down to the bottom of the screen.
struct Palette {
    QRgb outline;
    QRgb highlight;
    QRgb top;
    QRgb topSpeck;       // scattered through the upper top layer
    QRgb topShade;       // the lower half of the top layer
    QRgb topEdge;
    QRgb body;
    QRgb bodyDark;
    QRgb bodyLight;
    double topThickness; // in image pixels, before slope and jitter
    int bodySpeckRarity; // one dark and one light speck per this many pixels
};

Palette paletteFor(GroundStyle style)
{
    switch (style) {
    case GroundStyle::Sand:
        return {qRgb(92, 62, 30), qRgb(255, 240, 190), qRgb(240, 208, 140), qRgb(226, 186, 112),
                qRgb(220, 182, 108), qRgb(176, 128, 70), qRgb(206, 158, 92), qRgb(186, 136, 76),
                qRgb(224, 182, 116), 6.0, 21};
    case GroundStyle::Swamp:
        return {qRgb(24, 32, 20), qRgb(132, 156, 66), qRgb(80, 106, 44), qRgb(102, 132, 54),
                qRgb(62, 84, 36), qRgb(40, 36, 24), qRgb(74, 58, 38), qRgb(56, 42, 26),
                qRgb(94, 76, 52), 4.0, 15};
    case GroundStyle::Snow:
        return {qRgb(52, 64, 86), qRgb(255, 255, 255), qRgb(234, 242, 252), qRgb(255, 255, 255),
                qRgb(198, 216, 238), qRgb(146, 172, 206), qRgb(108, 118, 140), qRgb(88, 96, 118),
                qRgb(134, 146, 168), 9.0, 19};
    case GroundStyle::Moon:
        return {qRgb(38, 38, 46), qRgb(226, 226, 230), qRgb(178, 178, 184), qRgb(146, 146, 154),
                qRgb(162, 162, 170), qRgb(118, 118, 128), qRgb(128, 128, 136), qRgb(104, 104, 112),
                qRgb(150, 150, 158), 3.0, 9};
    case GroundStyle::Grass:
        break;
    }
    return {qRgb(31, 58, 20), qRgb(178, 226, 60), qRgb(122, 194, 33), qRgb(96, 165, 27),
            qRgb(84, 150, 26), qRgb(46, 98, 22), qRgb(156, 90, 38), qRgb(132, 74, 30),
            qRgb(172, 104, 48), 7.0, 23};
}

void pixel(QImage &image, int x, int y, QRgb colour)
{
    if (x >= 0 && y >= 0 && x < image.width() && y < image.height())
        reinterpret_cast<QRgb *>(image.scanLine(y))[x] = colour;
}

void block(QImage &image, int x, int y, int w, int h, QRgb colour)
{
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            pixel(image, x + i, y + j, colour);
}

// Grass: dirt clusters and small pebbles in the soil.
void decorateGrass(QImage &image, int c, int y, quint32 h)
{
    QPainter art(&image);
    art.setRenderHint(QPainter::Antialiasing, false);
    if (h % 41 == 0) {
        const QPoint centres[] = {{c, y}, {c + 5, y + 1}, {c + 2, y - 3}};
        art.setPen(QColor(110, 60, 24));
        art.setBrush(QColor(222, 158, 96));
        for (const QPoint &centre : centres)
            art.drawEllipse(centre, 3, 3);
        art.setPen(Qt::NoPen);
        art.setBrush(QColor(246, 204, 150));
        for (const QPoint &centre : centres)
            art.drawRect(centre.x() - 1, centre.y() - 2, 1, 1);
    } else {
        art.fillRect(c, y, 3, 2, QColor(66, 62, 70));
        art.fillRect(c + 1, y - 1, 1, 1, QColor(66, 62, 70));
        art.fillRect(c, y, 1, 1, QColor(128, 122, 130));
    }
}

// Sand: buried shells and sandstone pebbles.
void decorateSand(QImage &image, int c, int y, quint32 h)
{
    if (h % 41 == 0) {
        // A little fan-shaped shell.
        const QRgb rim = qRgb(150, 96, 84);
        const QRgb shell = qRgb(250, 226, 214);
        const QRgb ridge = qRgb(232, 176, 168);
        block(image, c - 2, y - 2, 5, 1, rim);
        block(image, c - 3, y - 1, 7, 2, shell);
        block(image, c - 2, y + 1, 5, 1, shell);
        block(image, c - 1, y + 2, 3, 1, rim);
        pixel(image, c - 2, y - 1, ridge);
        pixel(image, c, y - 1, ridge);
        pixel(image, c + 2, y - 1, ridge);
        pixel(image, c - 1, y + 1, ridge);
        pixel(image, c + 1, y + 1, ridge);
    } else {
        block(image, c, y, 3, 2, qRgb(150, 108, 64));
        pixel(image, c + 1, y - 1, qRgb(150, 108, 64));
        pixel(image, c, y, qRgb(238, 204, 150));
    }
}

// Swamp: air bubbles and roots in the mud.
void decorateSwamp(QImage &image, int c, int y, quint32 h)
{
    if (h % 41 == 0) {
        // A few bubbles of trapped gas.
        const QRgb ring = qRgb(118, 132, 96);
        const QRgb shine = qRgb(170, 186, 140);
        const QPoint centres[] = {{c, y}, {c + 4, y - 3}, {c + 2, y + 3}};
        for (const QPoint &p : centres) {
            pixel(image, p.x(), p.y() - 1, ring);
            pixel(image, p.x() - 1, p.y(), ring);
            pixel(image, p.x() + 1, p.y(), ring);
            pixel(image, p.x(), p.y() + 1, ring);
            pixel(image, p.x() - 1, p.y() - 1, shine);
        }
    } else {
        // A crooked root.
        const QRgb root = qRgb(38, 28, 16);
        const int length = 4 + static_cast<int>((h >> 12) % 5);
        const int lean = (h >> 4) % 2 == 0 ? 1 : -1;
        for (int i = 0; i < length; ++i)
            pixel(image, c + (i / 2) * lean, y + i, root);
        pixel(image, c + lean * 2, y + length / 2, root);
    }
}

// Snow: ice crystals and stones in the frozen rock.
void decorateSnow(QImage &image, int c, int y, quint32 h)
{
    if (h % 41 == 0) {
        const QRgb edge = qRgb(120, 170, 214);
        const QRgb ice = qRgb(188, 226, 248);
        const QRgb glint = qRgb(255, 255, 255);
        // A small diamond of ice.
        pixel(image, c, y - 2, edge);
        block(image, c - 1, y - 1, 3, 1, ice);
        block(image, c - 2, y, 5, 1, ice);
        block(image, c - 1, y + 1, 3, 1, ice);
        pixel(image, c, y + 2, edge);
        pixel(image, c - 2, y, edge);
        pixel(image, c + 2, y, edge);
        pixel(image, c - 1, y - 1, glint);
    } else {
        block(image, c, y, 3, 2, qRgb(70, 74, 88));
        pixel(image, c + 1, y - 1, qRgb(70, 74, 88));
        pixel(image, c, y, qRgb(150, 156, 172));
    }
}

// Moon: craters and loose rocks in the regolith.
void decorateMoon(QImage &image, int c, int y, quint32 h)
{
    if (h % 41 == 0 || h % 41 == 20) {
        // A crater: dark bowl, shadowed upper-left rim, lit lower-right rim.
        const int r = 3 + static_cast<int>((h >> 10) % 3);
        const QRgb bowl = qRgb(100, 100, 108);
        const QRgb shadow = qRgb(78, 78, 86);
        const QRgb lit = qRgb(170, 170, 178);
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r - 1; dx <= r + 1; ++dx) {
                const double e = (dx * dx) / double((r + 1) * (r + 1)) + (dy * dy) / double(r * r);
                if (e > 1.0)
                    continue;
                QRgb colour = bowl;
                if (e > 0.55)
                    colour = dx + dy < 0 ? shadow : lit;
                pixel(image, c + dx, y + dy, colour);
            }
        }
    } else {
        block(image, c, y, 2, 2, qRgb(84, 84, 92));
        pixel(image, c + 2, y + 1, qRgb(84, 84, 92));
        pixel(image, c, y, qRgb(170, 170, 178));
    }
}

// Swamp only: reeds and cattails standing on the ground.
void drawReed(QImage &image, int c, int top, quint32 h)
{
    const QRgb stalk = qRgb(64, 112, 38);
    const QRgb stalkDark = qRgb(40, 74, 26);
    const QRgb head = qRgb(108, 64, 28);
    const QRgb headLight = qRgb(146, 92, 44);
    const int height = 6 + static_cast<int>((h >> 6) % 6);
    const int lean = (h >> 3) % 3 == 0 ? 1 : 0;
    for (int i = 1; i <= height; ++i)
        pixel(image, c + (i > height / 2 ? lean : 0), top - i, i % 3 == 0 ? stalkDark : stalk);
    if ((h >> 9) % 2 == 0) {
        // A cattail head on top.
        const int x = c + lean;
        block(image, x, top - height - 3, 1, 3, head);
        pixel(image, x, top - height - 3, headLight);
        pixel(image, x, top - height - 4, stalk);
    } else {
        // A leaf curling off to the side.
        pixel(image, c - 1, top - height / 2, stalk);
        pixel(image, c - 2, top - height / 2 - 1, stalk);
    }
}

QRgb mix(QRgb a, QRgb b, double t)
{
    return qRgb(int(qRed(a) + (qRed(b) - qRed(a)) * t), int(qGreen(a) + (qGreen(b) - qGreen(a)) * t),
                int(qBlue(a) + (qBlue(b) - qBlue(a)) * t));
}

// A 4x4 ordered-dither threshold in [0, 1), fixed to the world so it does not
// crawl as the camera moves.
double bayer(qint64 column, qint64 row)
{
    static constexpr int Matrix[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    return Matrix[((row % 4) + 4) % 4][((column % 4) + 4) % 4] / 16.0;
}

// A frozen lake's water, in seven tones from the teal just under the ice to
// the near-black of the deep, dithered between them. `down` counts rows below
// the ice, `toBed` rows above the chasm's floor.
QRgb lakeWater(qint64 column, qint64 worldRow, int down, int toBed)
{
    static const auto tones = [] {
        std::array<QRgb, 7> t{};
        for (int i = 0; i < 7; ++i)
            t[i] = mix(qRgb(58, 138, 166), qRgb(8, 26, 46), std::pow(i / 6.0, 0.85));
        return t;
    }();
    double f = std::pow(Physics::clampValue(down / 100.0, 0.0, 1.0), 0.8);
    // Silt clouds the water just above the floor.
    if (toBed < 12)
        f += (12 - toBed) / 12.0 * 0.12;
    // Soft shafts of light slanting down from the ice, fading with depth.
    const double slant = column + down * 0.55;
    const qint64 band = static_cast<qint64>(std::floor(slant / 46.0));
    const double into = slant - band * 46.0;
    if (hashValue(band * 7759 + 3) % 3 != 0 && into < 16.0)
        f -= 0.17 * std::sin(3.14159265 * into / 16.0) * std::max(0.0, 1.0 - down / 110.0);
    // Rippling caustics just under the ice.
    if (down < 9) {
        const double k = std::sin(column * 0.6 + 2.2 * std::sin(down * 0.9 + column * 0.17));
        if (std::abs(k) < 0.22)
            f -= 0.2 * (1.0 - down / 9.0);
    }
    // The odd bubble, rising.
    if (down > 4 && toBed > 2 && hashValue(column * 2711 + worldRow * 9157) % 900 == 0)
        return qRgb(150, 210, 232);
    const int index = std::clamp(static_cast<int>(std::floor(Physics::clampValue(f, 0.0, 1.0) * 6.0 + bayer(column, worldRow))), 0, 6);
    return tones[index];
}

} // namespace

GroundStyle groundStyleForMap(int map)
{
    switch (map) {
    case 1: return GroundStyle::Sand;
    case 2: return GroundStyle::Swamp;
    case 3: return GroundStyle::Snow;
    case 4: return GroundStyle::Moon;
    default: return GroundStyle::Grass;
    }
}

TerrainRaster rasterizeTerrain(const Terrain::TerrainManager &terrain, double cameraX, double cameraY,
                               int designWidth, int designHeight, GroundStyle style)
{
    constexpr int Px = TerrainPixel;
    const double snappedX = std::floor(cameraX / Px) * Px;
    const double snappedY = std::floor(cameraY / Px) * Px;
    const int columns = designWidth / Px + 2;
    const int rows = designHeight / Px + 3;
    const qint64 firstColumn = static_cast<qint64>(snappedX / Px);
    const Palette p = paletteFor(style);

    constexpr int NoGround = std::numeric_limits<int>::max();
    QVarLengthArray<int, 520> tops(columns + 2);
    QVarLengthArray<double, 520> slopes(columns + 2);
    for (int c = -1; c <= columns; ++c) {
        const double x = (firstColumn + c + 0.5) * Px;
        if (terrain.gapAt(x)) {
            tops[c + 1] = NoGround;
            slopes[c + 1] = 0.0;
            continue;
        }
        const double screenY = designHeight - (terrain.surfaceHeight(x) - snappedY);
        tops[c + 1] = static_cast<int>(std::floor(screenY / Px)) + 1;
        slopes[c + 1] = terrain.surfaceSlope(x);
    }

    QImage image(columns, rows, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for (int c = 0; c < columns; ++c) {
        const int top = tops[c + 1];
        if (top == NoGround || top >= rows)
            continue;
        const qint64 worldColumn = firstColumn + c;
        const int left = tops[c];
        const int right = tops[c + 2];
        const bool cliff = left == NoGround || right == NoGround;

        int outlineBottom = top;
        if (left != NoGround)
            outlineBottom = std::max(outlineBottom, left - 1);
        if (right != NoGround)
            outlineBottom = std::max(outlineBottom, right - 1);
        const double slope = slopes[c + 1];
        const int topDepth = static_cast<int>(std::lround(p.topThickness * std::sqrt(1.0 + slope * slope)))
                             + (worldColumn % 2 == 0 ? 0 : 2)
                             + static_cast<int>(hashValue(worldColumn * 31) % 2);
        // Sandstone strata wander gently up and down across the screen.
        const int strataShift = static_cast<int>(std::lround(3.0 * std::sin(worldColumn * 0.045)));
        // Swamp: deep mud patches (the ones that sink and slow the tyres)
        // replace the moss with a thick layer of glossy olive-black mud: a wet
        // shine along the top, streaks of standing water, glints and dark
        // swirls, and a dark seam where it meets the soil. At a patch's edges
        // the two mix: the mud layer thins, and pixel by pixel more and more
        // of it gives way to moss, until only a few specks of mud are left.
        const double mudAmount =
            style == GroundStyle::Swamp ? terrain.mudBlendAt((worldColumn + 0.5) * Px) : 0.0;
        const int mudDepth = topDepth + static_cast<int>(std::lround(8.0 * mudAmount));
        // Standing water: short runs of a few columns, a couple of rows down,
        // only in the thick of the mud.
        const quint32 puddle = hashValue((worldColumn / 3) * 92821);
        const int puddleRow = mudAmount > 0.85 && puddle % 5 == 0 ? 2 + static_cast<int>(puddle / 5 % 3) : -1;
        // Arctic: a frozen lake fills a deep chasm. A thick slab of ice lies
        // at the waterline: a bright glaze on top, then translucent ice that
        // deepens in colour, broken into blocks by seams, with diagonal
        // highlights and cracks. Icicles hang from its underside into deep
        // water, dithered from teal to near-black, lit by rippling caustics
        // and soft slanting shafts of light, with the odd bubble.
        // At each shore the bank's rock shelves out under the ice, frosted
        // where the ice holds it and wet and dark below the waterline, and
        // the bank's snow drifts out over the ice, thinning away from it.
        // Silt settles on the chasm's floor.
        const double columnX = (worldColumn + 0.5) * Px;
        const TerrainGap *lakeHere = style == GroundStyle::Snow ? terrain.iceAt(columnX) : nullptr;
        const bool lake = lakeHere != nullptr;
        constexpr int IceRows = LakeIceRows;  // glaze + slab, see terrain_raster.h
        int bedRow = top;
        int snowRows = 0;
        int icicle = 0;
        double frost = 0.0;  // how much the rock under the ice is frosted
        double wetness = 0.0;  // how dark the rock under the water is
        bool flatBed = false;
        if (lake) {
            const auto bedRowAt = [&](double x) {
                return static_cast<int>(std::floor((designHeight - (terrain.lakeBedAt(x) - snappedY)) / Px)) + 1;
            };
            bedRow = std::max(top + 1, bedRowAt(columnX));
            flatBed = std::abs(bedRowAt(columnX - Px) - bedRowAt(columnX + Px)) <= 2;
            const double fromShore = std::min(columnX - lakeHere->start, lakeHere->end - columnX);
            const double drift = Physics::clampValue(1.0 - fromShore / (2.2 * Physics::PixelsPerMetre), 0.0, 1.0);
            snowRows = static_cast<int>(std::lround(p.topThickness * std::pow(drift, 1.6)));
            frost = Physics::clampValue(fromShore / (0.6 * Physics::PixelsPerMetre), 0.0, 1.0);
            wetness = Physics::clampValue(fromShore / (1.5 * Physics::PixelsPerMetre), 0.0, 1.0);
            const quint32 ice = hashValue(worldColumn * 69069 + 11);
            icicle = ice % 9 > 4 && fromShore > 0.8 * Physics::PixelsPerMetre ? static_cast<int>(ice % 9) - 3 : 0;
        }
        const bool seam = lake && worldColumn % 13 == 0;
        // Rows fixed to the world, for dithering that holds still as the camera moves.
        const qint64 worldRowOffset = static_cast<qint64>(std::floor(snappedY / Px));
        for (int r = std::max(top, 0); r < rows; ++r) {
            const int depth = r - top;
            const int below = r - outlineBottom;
            // Whether this pixel is mud: all of them in the thick of a patch,
            // fewer and fewer towards its edges, scattered at random.
            const double grain = (hashValue(worldColumn * 7727 + depth * 3571) % 1000) / 1000.0;
            const bool mud = mudAmount > 0.0 && depth <= mudDepth && grain < mudAmount * 1.25 - 0.1;
            QRgb colour;
            // Snow drifted onto the ice; its lower edge breaks up.
            const bool snowed = lake && below >= 1 && (below < snowRows || (below == snowRows && grain < 0.5));
            if (lake && !cliff && r <= outlineBottom) {
                colour = snowRows > 1 ? p.outline : qRgb(84, 132, 176);  // the bank's or the ice's edge
            } else if (snowed) {
                const quint32 n = hashValue(worldColumn * 7919 + below * 104729) % 7;
                colour = below == 1 ? p.highlight
                       : below >= snowRows - 1 ? p.topShade
                       : n == 0 ? p.topSpeck : p.top;                   // snow drifted onto the ice
            } else if (lake && r >= bedRow) {
                // Rock: the bank's shelf, then the chasm's walls and floor.
                const int k = r - bedRow;
                const bool inIce = below <= IceRows + 1;
                const quint32 h = hashValue(worldColumn * 15485863 + depth * 2038074743LL) % p.bodySpeckRarity;
                const QRgb rock = h == 0 ? p.bodyDark : (h == 1 ? p.bodyLight : p.body);
                if (inIce)
                    colour = mix(rock, k == 0 ? qRgb(120, 152, 184) : qRgb(196, 224, 244), 0.45 * frost);  // frozen in
                else if (k == 0)
                    colour = qRgb(30, 42, 56);                          // the floor's edge
                else if (k <= 2 && flatBed)
                    colour = grain < 0.5 ? qRgb(66, 84, 98) : qRgb(56, 72, 86);  // silt
                else if (k == 1)
                    colour = mix(rock, qRgb(96, 136, 160), 0.5 * wetness);  // light catching the rock's edge
                else {
                    // Wet and in the dark: deepest just below the water, in dithered steps.
                    const double wet = wetness * std::max(0.0, 1.0 - k / 14.0);
                    const int step = std::clamp(
                        static_cast<int>(std::floor(wet * 3.0 + bayer(worldColumn, r - worldRowOffset))), 0, 3);
                    colour = mix(rock, qRgb(14, 34, 54), step * 0.17);
                }
            } else if (lake && below == 1) {
                colour = qRgb(246, 252, 255);                       // glaze
            } else if (lake && below <= IceRows) {
                // The slab: lighter near the top, bluer and deeper below.
                const double f = (below - 2) / double(IceRows - 2);
                colour = qRgb(int(218 - 96 * f), int(240 - 62 * f), int(252 - 30 * f));
                const quint32 n = hashValue(worldColumn * 6151 + below * 3079) % 29;
                if (seam && below > 2 && below < IceRows)
                    colour = qRgb(206, 236, 250);                   // a seam between blocks
                else if ((worldColumn * 2 + below) % 19 <= 1 && below < IceRows - 1)
                    colour = qRgb(238, 249, 255);                   // a highlight streak
                else if (n == 0)
                    colour = qRgb(96, 146, 196);                    // a crack
                else if (n == 1)
                    colour = qRgb(232, 246, 255);                   // a glint
            } else if (lake && below == IceRows + 1) {
                colour = qRgb(92, 148, 196);                        // the slab's underside
            } else if (lake && below <= IceRows + 1 + icicle && r < bedRow) {
                const int along = below - (IceRows + 1);
                colour = along == icicle ? qRgb(150, 204, 236) : qRgb(206, 236, 252);  // an icicle
            } else if (lake) {
                colour = lakeWater(worldColumn, r - worldRowOffset, below - (IceRows + 2), bedRow - r);
            } else if (cliff || r <= outlineBottom) {
                colour = p.outline;
            } else if (mud && r == outlineBottom + 1) {
                colour = qRgb(150, 156, 120);  // wet shine along the top
            } else if (mud && depth == mudDepth && mudAmount > 0.6) {
                colour = qRgb(16, 14, 10);     // seam above the soil
            } else if (mud && depth <= mudDepth) {
                const quint32 n = hashValue(worldColumn * 7919 + depth * 104729) % 13;
                colour = below == puddleRow ? qRgb(70, 92, 84)             // standing water
                       : n == 0 ? qRgb(120, 130, 100)                      // glint
                       : n < 3 ? qRgb(20, 18, 12)                          // darker swirl
                       : depth > mudDepth / 2 ? qRgb(26, 24, 16) : qRgb(34, 32, 22);
            } else if (r == outlineBottom + 1) {
                colour = p.highlight;
            } else if (depth <= topDepth) {
                const bool lower = depth > (outlineBottom - top) + topDepth / 2;
                const quint32 n = hashValue(worldColumn * 7919 + depth * 104729) % 7;
                colour = lower ? (n < 2 ? p.top : p.topShade) : (n == 0 ? p.topSpeck : p.top);
                // Swamp: the odd glint of standing water in the moss.
                if (style == GroundStyle::Swamp && !lower && n == 1 && hashValue(worldColumn * 13) % 5 == 0)
                    colour = qRgb(120, 150, 150);
            } else if (depth <= topDepth + 1) {
                colour = p.topEdge;
            } else {
                const quint32 h = hashValue(worldColumn * 15485863 + depth * 2038074743LL) % p.bodySpeckRarity;
                colour = h == 0 ? p.bodyDark : (h == 1 ? p.bodyLight : p.body);
                if (style == GroundStyle::Sand) {
                    // Layered sandstone: a darker band every 14 rows.
                    const int band = (depth + strataShift) % 14;
                    if (band == 0 || band == 1)
                        colour = h == 1 ? p.body : p.bodyDark;
                } else if (style == GroundStyle::Snow && h == 2 && depth < topDepth + 10) {
                    colour = qRgb(176, 208, 232);  // frost just under the snow
                }
            }
            reinterpret_cast<QRgb *>(image.scanLine(r))[c] = colour;
        }
    }

    // Decorations buried in the body, and reeds on top for the swamp.
    for (int c = 2; c < columns - 2; ++c) {
        const qint64 worldColumn = firstColumn + c;
        const quint32 h = hashValue(worldColumn * 2654435761LL);

        int shallowest = std::numeric_limits<int>::min();
        bool solid = true;
        for (int k = -2; k <= 2; ++k) {
            const int t = tops[c + 1 + k];
            solid = solid && t != NoGround;
            shallowest = std::max(shallowest, t);
        }
        if (!solid)
            continue;
        // Nothing buried in a frozen lake's water: only well down in the rock below it.
        int buriedBelow = shallowest;
        if (style == GroundStyle::Snow && terrain.iceAt((worldColumn + 0.5) * Px)) {
            for (int k = -2; k <= 2; ++k) {
                const double bedY = designHeight - (terrain.lakeBedAt((worldColumn + k + 0.5) * Px) - snappedY);
                buriedBelow = std::max(buriedBelow, static_cast<int>(std::floor(bedY / Px)) + 1);
            }
        }

        if (style == GroundStyle::Swamp && h % 9 == 4 && tops[c + 1] > 12 && tops[c + 1] < rows)
            drawReed(image, c, tops[c + 1], h);

        const bool feature = h % 41 == 0 || (style == GroundStyle::Moon && h % 41 == 20);
        if (!feature && h % 13 != 0)
            continue;
        const int depth = 12 + static_cast<int>((h >> 8) % 26);
        const int y = std::max(tops[c + 1], buriedBelow) + depth;
        if (y - 5 < buriedBelow + 12 || y + 5 >= rows)
            continue;

        switch (style) {
        case GroundStyle::Grass: decorateGrass(image, c, y, h); break;
        case GroundStyle::Sand: decorateSand(image, c, y, h); break;
        case GroundStyle::Swamp: decorateSwamp(image, c, y, h); break;
        case GroundStyle::Snow: decorateSnow(image, c, y, h); break;
        case GroundStyle::Moon: decorateMoon(image, c, y, h); break;
        }
    }

    return {image, QRectF(snappedX - cameraX, (cameraY - snappedY) - Px, columns * Px, rows * Px)};
}

} // namespace Render
