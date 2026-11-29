#version 440

// Arctic Elegance's snowstorm: blowing snow that closes in around the car
// until, at a storm's height, nothing of the ground can be seen at all (the
// car itself is drawn over the snow), and headlights that cut a beam through
// it. Big patches of darker, thicker snow and lighter, thinner
// snow drift past on the wind, fading into each other, so the scenery
// glimmers through here and there at random (never tracing the ground,
// which would give its shape away). Drawn in 4 px pixels with ordered
// dithering, to match the pixel-art ground. Used by qml/Snowstorm.qml.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;        // the item, in px
    vec2 carPos;      // the car's centre, in px
    float carAngle;   // radians, clockwise on screen
    float level;      // 0 calm to 1 the height of the storm
    float lights;     // 1 with headlights
    float time;       // seconds
    vec4 fogColor;
};

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float bayer(vec2 cell)
{
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                  3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    int x = int(mod(cell.x, 4.0));
    int y = int(mod(cell.y, 4.0));
    return m[y * 4 + x] / 16.0;
}

void main()
{
    vec2 cell = floor(qt_TexCoord0 * size / 4.0);
    vec2 px = cell * 4.0 + 2.0;

    // How hard it is blowing: 0 between storms, 1 at a storm's height (its
    // gusts at their weakest still count as its height).
    float storm = smoothstep(0.1, 0.8, level);

    // The car's own frame: along it and up from it.
    vec2 ahead = vec2(cos(carAngle), sin(carAngle));
    vec2 up = vec2(ahead.y, -ahead.x);
    vec2 fromCar = px - carPos;

    // Bands of thicker and thinner snow racing past on the wind.
    vec2 drift = vec2(px.x * 0.004 + time * 1.6, px.y * 0.012 - time * 0.25);
    float gust = noise(drift) * 0.6 + noise(drift * 2.3 + 7.0) * 0.4;

    // What the driver can see is a patch around the car, shaped like it:
    // between storms about 15 m either side and 10 m up and down, fading
    // softly into the snow, and shrinking as a storm builds until, at its
    // height, it is gone.
    float reach = mix(6.0, 0.0, storm);
    vec2 inPatch = vec2(dot(fromCar, ahead) / 220.0, dot(fromCar, up) / 150.0) / max(reach, 0.0001);
    float fog = smoothstep(0.7, 1.5, length(inPatch) + (gust - 0.5) * 0.1);

    // The ground the car stands on always shows: a strip under it, the
    // car's length plus a little and about 1.2 m below its middle (the
    // wheels reach about 1 m down), fading out into the snow at its ends and
    // further down, with ragged edges where the wind drives the snow in.
    float alongCar = abs(dot(fromCar, ahead));
    float belowCar = -dot(fromCar, up);
    float ragged = (gust - 0.5) * 50.0;
    float under = (1.0 - smoothstep(170.0 + ragged, 270.0 + ragged, alongCar))
                * (1.0 - smoothstep(110.0 + ragged * 0.5, 190.0 + ragged * 0.5, belowCar))
                * smoothstep(-60.0, 0.0, belowCar);
    fog *= 1.0 - under;

    // Headlights: a beam from the front of the car, widening as it goes,
    // that clears the snow in front of it. At a storm's height it shows only
    // the 3 m ahead of the bumper; in lighter snow it reaches about 20 m.
    vec2 lamp = carPos + ahead * 165.0 + up * 10.0;
    vec2 rel = px - lamp;
    float along = dot(rel, ahead);
    float side = abs(dot(rel, up));
    float beamLength = mix(1700.0, 240.0, storm);
    float beam = 0.0;
    if (along > 0.0) {
        float spread = 60.0 + along * 0.3;
        beam = (1.0 - smoothstep(spread * 0.55, spread, side))
             * (1.0 - smoothstep(beamLength, beamLength * 1.3, along));
    }
    beam *= lights;
    fog *= 1.0 - beam;

    // Drifting patches, several metres across: dark ones are solid, light
    // ones let about a fifth of what is behind them glimmer through.
    vec2 patchAt = vec2(px.x * 0.0022 + time * 0.35, px.y * 0.0035 - time * 0.06);
    float light = smoothstep(0.35, 0.75, noise(patchAt) * 0.7 + noise(patchAt * 2.1 + 3.0) * 0.3);
    float alpha = fog * min(level / 0.8, 1.0) * mix(1.0, 0.8, light);
    // Dark to light grey-blue across the patches, a little brighter and
    // darker again where the wind drives it, and warm where the beam lights
    // it, brightest near the lamps.
    vec3 colour = mix(fogColor.rgb * 0.72, min(fogColor.rgb * 1.18, vec3(1.0)), light) * (0.95 + 0.1 * gust);
    float glow = beam * level * (0.25 + 0.35 * gust) * (1.0 - smoothstep(0.0, beamLength * 1.3, along));
    colour = mix(colour, vec3(1.0, 0.94, 0.78), clamp(glow * 2.5, 0.0, 1.0));
    alpha = clamp(alpha + glow * 0.45, 0.0, 1.0);

    // In steps, dithered, like the rest of the pixel art.
    alpha = clamp(floor(alpha * 8.0 + bayer(cell)) / 8.0, 0.0, 1.0);
    fragColor = vec4(colour * alpha, alpha) * qt_Opacity;
}
