// Where on a map of the clouds (clouds.frag), 0..1, what is seen now in the direction `d` was as the map was begun. The wind takes the low ones 35 m/s, 3 degrees a second over one's head.
// now: how high the eye is, from the planet's middle; how high they are; how far from straight up the map goes. then: how far what is at a place came since, along x and z; how high the eye was; how much of that counts.
vec2 on_clouds(vec3 d, vec3 now, vec3 then) {
    const float b = now.x * d.y, in_ = sqrt(max(b * b - now.x * now.x + now.y * now.y, 0.0)), t = max(now.x < now.y ? in_ - b : -b - in_, 200.0);
    const vec3 was = vec3(d.x * t + then.x, d.y * t + now.x - then.z, d.z * t + then.y);
    return was.xz / max(length(was.xz), 1e-3) * (acos(clamp(was.y / length(was), -1.0, 1.0)) / now.z) * 0.5 + 0.5;
}
