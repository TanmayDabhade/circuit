// Shared by everything that the air shows around a jet. The renderer sets the lights.

float hash3(highp vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// Value noise in [0, 1].
float noise3(highp vec3 position) {
    highp vec3 cell = floor(position);
    vec3 f = position - cell;
    f = f * f * (3.0 - 2.0 * f);
    vec4 low = vec4(hash3(cell), hash3(cell + vec3(1.0, 0.0, 0.0)), hash3(cell + vec3(0.0, 1.0, 0.0)),
                    hash3(cell + vec3(1.0, 1.0, 0.0)));
    cell.z += 1.0;
    vec4 high = vec4(hash3(cell), hash3(cell + vec3(1.0, 0.0, 0.0)), hash3(cell + vec3(0.0, 1.0, 0.0)),
                     hash3(cell + vec3(1.0, 1.0, 0.0)));
    vec4 both = mix(low, high, f.z);
    return mix(mix(both.x, both.y, f.x), mix(both.z, both.w, f.x), f.y);
}

// Takes a direction into the axes that the quaternion came from.
vec3 turn_back(vec4 q, vec3 v) {
    return v + 2.0 * cross(cross(v, q.xyz) + q.w * v, q.xyz);
}

#if defined(MIST_LIGHT)
// Light that mist sends to the eye, exposed. `cosine` is between the line of sight and the way to the sun.
vec3 mist_light(float cosine) {
    float g = 0.6; // Henyey and Greenstein: brightest against the sun.
    float d = 1.0 + g * g - 2.0 * g * cosine;
    float sun = 0.5 * (1.0 - g * g) / (12.566 * d * sqrt(d)) + 0.16; // The rest has lost its direction.
    return (materialParams.sunlight * sun + materialParams.skylight * 0.9) * getExposure();
}
#endif
