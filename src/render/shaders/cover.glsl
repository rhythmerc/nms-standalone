// With several samples a pixel (COVER): how many of them a surface with holes covers, by how far its picture is from where a hole begins.
// Which samples: the first of two, or of four, for the least of it.
int covered(float alpha) {
    const float a = (alpha - 0.35) / max(fwidth(alpha), 1e-3) + 0.5;
    return (a > 0.2 ? 1 : 0) | (a > 0.8 ? 2 : 0) | (a > 0.4 ? 4 : 0) | (a > 0.6 ? 8 : 0);
}
