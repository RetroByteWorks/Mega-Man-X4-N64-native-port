#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* These are the six verified quad_00_search_light.c shape records.  The
 * source stores raw vertices as v0, v1, v2, v3, while POLY_F4 emission maps
 * them to perimeter fields A=x0=v0, B=x1=v1, C=x2=v3, D=x3=v2. */
typedef struct {
    int16_t v[8];
} searchlight_shape_t;

static const searchlight_shape_t shapes[6] = {
    { {    0, -0x100,  0x80, -0x100,  0x28, 0, 0, 0 } },
    { { -0x80, -0x100,    0, -0x100,  0x28, 0, 0, 0 } },
    { {    0, -0x100,  0x50, -0x100,  0x10, 0, 0, 0 } },
    { { -0x50, -0x100,    0, -0x100,  0x10, 0, 0, 0 } },
    { {    0,  -0x50, 0x10,  -0x50,   0x2, 0, 0, 0 } },
    { {  -0x10, -0x50,   0,  -0x50,   0x2, 0, 0, 0 } },
};

typedef struct {
    int32_t x;
    int32_t y;
} point_t;

static point_t raw_point(const searchlight_shape_t *shape, unsigned index)
{
    return (point_t){ shape->v[index * 2u], shape->v[index * 2u + 1u] };
}

static int64_t cross(point_t a, point_t b, point_t c)
{
    return (int64_t)(b.x - a.x) * (c.y - a.y) -
           (int64_t)(b.y - a.y) * (c.x - a.x);
}

static int64_t abs64(int64_t value)
{
    return value < 0 ? -value : value;
}

static int64_t polygon_area2(const point_t *points, unsigned count)
{
    int64_t area = 0;
    for (unsigned index = 0; index < count; index++) {
        unsigned next = (index + 1u) % count;
        area += (int64_t)points[index].x * points[next].y -
                (int64_t)points[index].y * points[next].x;
    }
    return abs64(area);
}

static void test_shape_geometry(const searchlight_shape_t *shape)
{
    point_t a = raw_point(shape, 0);
    point_t b = raw_point(shape, 1);
    point_t d = raw_point(shape, 2);
    point_t c = raw_point(shape, 3);
    point_t perimeter[] = { a, b, d, c };

    /* Correct N64 split: (A,B,D) and (A,D,C). */
    int64_t first_winding = cross(a, b, d);
    int64_t second_winding = cross(a, d, c);
    assert(first_winding != 0);
    assert(second_winding != 0);
    assert((first_winding > 0) == (second_winding > 0));

    /* B and C lie on opposite sides of the shared A-D diagonal, so the
     * interiors cannot overlap. */
    int64_t b_side = cross(a, d, b);
    int64_t c_side = cross(a, d, c);
    assert(b_side != 0);
    assert(c_side != 0);
    assert((b_side > 0) != (c_side > 0));

    /* The two triangles share exactly A-D. */
    point_t first[] = { a, b, d };
    point_t second[] = { a, d, c };
    assert(first[0].x == second[0].x && first[0].y == second[0].y);
    assert(first[2].x == second[1].x && first[2].y == second[1].y);

    assert(abs64(first_winding) + abs64(second_winding) ==
           polygon_area2(perimeter, 4));

    /* Regression proof for the old split (A,B,C)+(A,C,D): B and D were on
     * the same side of A-C, so it had an interior overlap. Its triangle
     * areas still summed to the perimeter area, therefore the visible union
     * necessarily left an equal-area hole elsewhere. */
    int64_t old_first = cross(a, b, c);
    int64_t old_second = cross(a, c, d);
    assert(old_first != 0);
    assert(old_second != 0);
    assert((cross(a, c, b) > 0) == (cross(a, c, d) > 0));
}

int main(void)
{
    for (unsigned index = 0; index < 6u; index++) {
        test_shape_geometry(&shapes[index]);
    }
    puts("stage searchlight geometry regression: PASS shapes=6");
    return 0;
}
