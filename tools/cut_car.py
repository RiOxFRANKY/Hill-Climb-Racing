"""Cut a garage car's sprites and shape out of a side-view picture of it.

The picture is a car on a plain light background with its two wheels drawn
apart from the body. This:

  - clears the background that touches the picture's edges;
  - paints the background seen through the windows (larger light patches
    enclosed by the body) as dark glass, taking the glass colour from the
    window around them, so the windows are not white;
  - mirrors the car if it faces left (the game's cars face right);
  - scales it so its tyres are the game's (40 px radius on screen);
  - fits the wheels up into their arches (drawn in front of the body, the
    tyres fill them, with a thin rim of arch showing above);
  - splits it into <name>_body.png (no wheels, cropped) and <name>_wheel.png
    (one wheel, a square the tyre fills edge to edge).

It prints the car's entry for src/quick/game_controller.cpp: the sprite
geometry, and the car's physics shape (wheelbase, and collision circles for
its bumpers, roof, underside and the driver's head) in the car's own
coordinates (x forward, y up, wheel centres at y = -43).

    python tools/cut_car.py picture.png assets/cars/supercar --mirror
    python tools/cut_car.py truck.png assets/cars/monster --tyre 60 --keep-wheels

--tyre sets the tyre radius in the game (default 40, the jeep's); the car
is scaled to match, unless --length sets the body's length on screen, for a
picture whose tyres are drawn too big: then the tyres are --tyre whatever
size the picture draws them. --keep-wheels leaves the wheels where the picture has
them (for a car whose wheels hang below the body, like a monster truck)
instead of fitting them into arches; --raise N then lifts them N screen
pixels towards the body. --clear-gaps makes small enclosed light patches
(the background seen through gaps, say between suspension struts)
transparent instead of leaving them white; --open makes every enclosed
light patch transparent (for an open frame, like a buggy's tubes).
--wheel-x REAR,FRONT puts the wheels at those x positions in the picture
(where the suspension mounts are) instead of where the tyres are drawn;
--wheel-y Y puts their centres at that height (otherwise they are fitted
into the arches at those positions); --arch-top Y fits the tyres under
arches whose openings start at that height in the picture (when struts
hanging in the arches hide them from the automatic fit). --cut-below Y
drops everything of the body below that height in the picture (suspension
arms left hanging once the wheels are fitted up into the arches).

It also prints how picture points map onto the body sprite, for placing
lights and other overlays on it.
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

DRAW_SCALE = 0.5      # the body is drawn at half its pixel size
TYRE = 40.0           # Physics::WheelRadius: tyre radius on screen
WHEEL_LOCAL_Y = -43.0  # Physics::WheelLocalY: wheel centres in the car's frame
WHEEL_SPRITE = 160    # wheel sprite size in pixels
RIM = 0.06            # gap between a tyre's top and its arch, as a share of its radius
GLASS_MIN = 0.002     # enclosed light patches at least this share of the body are glass


def main(source, out, mirror, tyre=TYRE, keep_wheels=False, raise_px=0.0, clear_gaps=False, length=None, open_frame=False,
         wheel_x=None, wheel_y_at=None, arch_top=None, cut_below=None):
    rgba = np.array(Image.open(source).convert('RGBA'))
    rgb = rgba[..., :3].astype(int)

    # The background: light pixels connected to the picture's edges, then
    # its soft fringe.
    light = rgb.min(axis=2) > 232
    labels, _ = ndimage.label(light)
    edge_labels = set(np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]]))) - {0}
    background = np.isin(labels, list(edge_labels))
    fringe = ndimage.binary_dilation(background, iterations=2) & (rgb.min(axis=2) > 200)
    background |= fringe
    rgba[background, 3] = 0

    if mirror:
        rgba = rgba[:, ::-1].copy()
        light = light[:, ::-1]
        background = background[:, ::-1]

    # The pieces left: the body (biggest) and the two wheels.
    solid = rgba[..., 3] > 0
    labels, count = ndimage.label(solid)
    sizes = ndimage.sum(solid, labels, range(1, count + 1))
    boxes = ndimage.find_objects(labels)
    pieces = sorted(range(count), key=lambda i: -sizes[i])
    body_id = pieces[0] + 1
    wheels = []
    for i in pieces[1:]:
        ys, xs = boxes[i]
        h, w = ys.stop - ys.start, xs.stop - xs.start
        if sizes[i] > 0.02 * sizes[body_id - 1] and 0.8 < w / h < 1.25:
            wheels.append(i + 1)
        if len(wheels) == 2:
            break
    if len(wheels) != 2:
        sys.exit('could not find two wheels apart from the body')
    wheels.sort(key=lambda i: boxes[i - 1][1].start)  # rear (left) first
    centres, radii = [], []
    for i in wheels:
        ys, xs = boxes[i - 1]
        centres.append(((xs.start + xs.stop - 1) / 2, (ys.start + ys.stop - 1) / 2))
        radii.append(((xs.stop - xs.start) + (ys.stop - ys.start)) / 4)
    radius = sum(radii) / 2
    # Where the wheels go along the car: where the picture draws its tyres,
    # unless told (the suspension mounts, say).
    mount_x = list(wheel_x) if wheel_x else [c[0] for c in centres]

    keep_body = (labels > 0) & ~np.isin(labels, wheels)
    small = [i + 1 for i in range(count) if sizes[i] < 0.001 * sizes[body_id - 1]]
    keep_body &= ~np.isin(labels, small)
    if cut_below is not None:
        keep_body[int(cut_below):] = False

    # Glass: big light patches inside the body (the background seen through
    # the windows), painted the colour of the darker window pixels around them.
    body_area = keep_body.sum()
    inside, n = ndimage.label(light & ~background & keep_body)
    for k in range(1, n + 1):
        patch = inside == k
        if open_frame:
            rgba[patch, 3] = 0
            keep_body &= ~patch
            continue
        if patch.sum() < GLASS_MIN * body_area:
            if clear_gaps:
                rgba[patch, 3] = 0
                keep_body &= ~patch
            continue
        ring = ndimage.binary_dilation(patch, iterations=6) & ~patch & keep_body
        around = rgba[ring][:, :3].astype(int)
        dark = around[around.sum(axis=1) < 300]
        glass = np.median(dark if len(dark) else around, axis=0).astype(np.uint8)
        rgba[patch, :3] = glass

    body = rgba.copy()
    body[~keep_body, 3] = 0
    ys, xs = np.nonzero(keep_body)
    left, top, right, bottom = xs.min() - 4, ys.min() - 4, xs.max() + 5, ys.max() + 5

    # picture px -> body sprite px: from the body's length if given, else so
    # the picture's tyres come out the game's size.
    if length:
        scale = length / DRAW_SCALE / (right - left)
    else:
        scale = tyre / DRAW_SCALE / radius
    tyre_px = tyre / (scale * DRAW_SCALE)  # the game's tyre radius, in picture px

    # Fit each wheel up into its arch, as the car is meant to look (the
    # wheels are drawn in front of the body): the tyre's top sits a thin rim
    # below the top of the arch's opening. Going up the wheel's centre
    # column from the body's lowest pixel there, the opening is the dark
    # liner; it ends at the first bright, painted pixel.
    tucked = []
    for (_, cy), cx in zip(centres, mount_x):
        column = keep_body[:int(cy), int(cx)]
        y = np.nonzero(column)[0].max()
        while y > 0 and keep_body[y, int(cx)] and rgba[y, int(cx), :3].astype(int).max() < 150:
            y -= 1
        tucked.append(y + RIM * tyre_px + tyre_px)
    wheel_y = sum(tucked) / 2
    if keep_wheels:
        wheel_y = (centres[0][1] + centres[1][1]) / 2
    if arch_top is not None:
        wheel_y = arch_top + RIM * tyre_px + tyre_px
    if wheel_y_at is not None:
        wheel_y = wheel_y_at

    body = body[top:bottom, left:right]
    wheel_y -= raise_px / (scale * DRAW_SCALE)
    size = (round(body.shape[1] * scale), round(body.shape[0] * scale))
    Image.fromarray(body).resize(size, Image.LANCZOS).save(out + '_body.png')

    cx, cy = centres[0]
    wheel = rgba.copy()
    wheel[labels != wheels[0], 3] = 0
    box = (round(cx - radii[0]), round(cy - radii[0]), round(cx + radii[0]) + 1, round(cy + radii[0]) + 1)
    Image.fromarray(wheel).crop(box).resize((WHEEL_SPRITE, WHEEL_SPRITE), Image.LANCZOS).save(out + '_wheel.png')

    rear_x = (mount_x[0] - left) * scale
    front_x = (mount_x[1] - left) * scale
    wy = (wheel_y - top) * scale
    on_screen = scale * DRAW_SCALE  # picture px -> screen px
    wheel_offset = (mount_x[1] - mount_x[0]) / 2 * on_screen
    mid_x = (mount_x[0] + mount_x[1]) / 2

    def local(px, py):
        """A picture point in the car's frame: x forward, y up, wheels at -43."""
        return (px - mid_x) * on_screen, WHEEL_LOCAL_Y + (wheel_y - py) * on_screen

    # Collision circles from the body's outline: its ends at bumper height,
    # its top, its underside between the wheels, and over the front wheel.
    rows = np.nonzero(keep_body.any(axis=1))[0]
    top_y, bottom_y = rows.min(), rows.max()
    def extreme_x(y0, y1, side):
        band = keep_body[int(y0):int(y1)]
        cols = np.nonzero(band.any(axis=0))[0]
        return cols.max() if side > 0 else cols.min()
    body_h = bottom_y - top_y
    low = (top_y + 0.55 * body_h, top_y + 0.85 * body_h)
    front_px = extreme_x(*low, 1)
    rear_px = extreme_x(*low, -1)
    roof_cols = np.nonzero(keep_body[top_y + 2])[0]
    roof_px = roof_cols.mean()
    colliders = []
    def circle(px, py, r_screen, inset, head=False):
        x, y = local(px, py)
        colliders.append((round(x - np.sign(x) * inset, 1), round(y, 1), r_screen, head))
    r = 10
    circle(front_px, sum(low) / 2, r, r, False)                     # front bumper
    circle(rear_px, sum(low) / 2, r, r, False)                      # rear bumper
    circle(roof_px, top_y + r / on_screen, r, 0, False)             # roof
    circle(mid_x, bottom_y - r / on_screen, r, 0, False)            # underside
    circle(mount_x[1] + tyre_px * 0.6, top_y + 0.45 * body_h, r, 0, False)  # bonnet
    circle(mount_x[0] - tyre_px * 0.4, top_y + 0.35 * body_h, r, 0, False)  # rear deck

    print(f'body {size[0]}x{size[1]} px, drawn at {DRAW_SCALE}; wheel centres x {rear_x:.1f} / {front_x:.1f}, '
          f'y {wy:.1f}; wheelbase offset {wheel_offset:.1f}')
    print(f'picture -> body sprite: ((x - {left}) * {scale:.5f}, (y - {top}) * {scale:.5f})')
    print('colliders (x, y, radius, head):')
    for c in colliders:
        print('   ', c)
    print('head: put a head collider where the driver is; see the body sprite.')


if __name__ == '__main__':
    argv = sys.argv[1:]
    tyre = TYRE
    if '--tyre' in argv:
        i = argv.index('--tyre')
        tyre = float(argv[i + 1])
        del argv[i:i + 2]
    raise_px = 0.0
    if '--raise' in argv:
        i = argv.index('--raise')
        raise_px = float(argv[i + 1])
        del argv[i:i + 2]
    wheel_x = None
    if '--wheel-x' in argv:
        i = argv.index('--wheel-x')
        wheel_x = [float(v) for v in argv[i + 1].split(',')]
        del argv[i:i + 2]
    arch_top = None
    if '--arch-top' in argv:
        i = argv.index('--arch-top')
        arch_top = float(argv[i + 1])
        del argv[i:i + 2]
    wheel_y_at = None
    if '--wheel-y' in argv:
        i = argv.index('--wheel-y')
        wheel_y_at = float(argv[i + 1])
        del argv[i:i + 2]
    cut_below = None
    if '--cut-below' in argv:
        i = argv.index('--cut-below')
        cut_below = float(argv[i + 1])
        del argv[i:i + 2]
    length = None
    if '--length' in argv:
        i = argv.index('--length')
        length = float(argv[i + 1])
        del argv[i:i + 2]
    args = [a for a in argv if not a.startswith('--')]
    main(args[0], args[1], '--mirror' in argv, tyre, '--keep-wheels' in argv, raise_px, '--clear-gaps' in argv, length,
         '--open' in argv, wheel_x, wheel_y_at, arch_top, cut_below)
