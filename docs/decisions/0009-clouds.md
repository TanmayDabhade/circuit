# 0009 Clouds are marched through in a small picture of their own

**Status:** accepted, January 2027

**Context.** The sky was empty and the land looked flat. Clouds must look right from below, inside and above, at 300 m/s, on a
laptop of 2019. Filament has no clouds.

**Decision.** One layer of cumulus, drawn in three steps each frame (`engine/rendering/clouds`, `Renderer::set_clouds`):

1. The depth of the ground alone, at a fraction of the window's size (1/4, 1/3 or 1/2 each way at low, balanced and high).
2. `clouds.mat` follows a ray for each of those pixels through the layer, over the round Earth, up to the ground or 90 km. What is
   there comes from two patterns made at loading: a map that repeats after 65.5 km and a cube of billows. Light from the sun is
   followed for about 750 m at each step; scattering more than once is approximated.
3. `cloud_layer.mat` shows the picture on a sheet in front of the camera, behind the aircraft one looks at.

The ground asks the same map whether a cloud stands between it and the sun (`cloud_shadow.glsl`).

**Alternatives.** Flat pictures of clouds: cheap, but they turn with the camera and nothing is left when one flies into them.
Marching at full size: nine times the work at balanced. Keeping results from earlier frames: sharper, but smears at speed, and
repeatable pictures for the tests would be lost.

**Consequences.**

- Rims are as soft as the small picture. At high they are sharper.
- An aircraft within 400 m of the camera is never hidden by cloud, and one farther away is always behind it.
- Aircraft and airport buildings are not shaded by clouds; ground, pavement and paint are.
- "Clear" costs nothing. The quality level sets size and number of steps.
