// A single triangle with clip-space corners (-1, -1), (3, -1) and (-1, 3) covers the whole screen. Its
// depth is 0: the far plane of the reverse-Z projection.
float4 fullscreen_triangle_position(uint vertex_index) {
    const float2 corner = float2((vertex_index << 1) & 2, vertex_index & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}
