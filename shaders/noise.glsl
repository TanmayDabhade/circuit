// Value noise in [0, 1], shared by the ground materials.

float hash(highp vec2 cell) {
    highp vec3 p = fract(vec3(cell.xyx) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float noise(highp vec2 position) {
    highp vec2 cell = floor(position);
    vec2 f = position - cell;
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1.0, 0.0)), f.x),
               mix(hash(cell + vec2(0.0, 1.0)), hash(cell + vec2(1.0, 1.0)), f.x), f.y);
}

// The same with a pattern that repeats after `period` cells, a whole number.
float periodic_noise(highp vec2 position, highp float period) {
    highp vec2 cell = floor(position);
    vec2 f = position - cell;
    f = f * f * (3.0 - 2.0 * f);
    highp vec2 low = mod(cell, period);
    highp vec2 high = mod(cell + 1.0, period);
    return mix(mix(hash(low), hash(vec2(high.x, low.y)), f.x),
               mix(hash(vec2(low.x, high.y)), hash(high), f.x), f.y);
}
