// How much light a place on the ground has under the clouds: 1 in the sun. The renderer sets the parameters on
// every material that has them.

float light_below_clouds() {
    vec4 layer = materialParams.cloudLayer; // Shift of the pattern east and south, cover, height of the base.
    if (layer.z <= 0.0) {
        return 1.0;
    }
    highp vec3 place = getUserWorldPosition();
    highp vec3 sun = materialParams.cloudSun; // Towards it.
    // Through the lower third of the clouds.
    highp vec2 above = place.xz + sun.xz / max(sun.y, 0.08) * max(layer.w - place.y, 0.0);
    float map = textureLod(materialParams_cloudMap, (above + layer.xy) / 65536.0, 0.5).r;
    float heart = (map - 1.0 + layer.z) / max(layer.z, 0.05);
    // The sky still lights the shade; near the horizon there is hardly a sun to hide.
    return 1.0 - 0.62 * smoothstep(0.02, 0.30, heart) * smoothstep(0.02, 0.15, sun.y);
}
