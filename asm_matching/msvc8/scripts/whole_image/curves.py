"""Reconstruct five adjacent 256-entry lookup tables at 007420d8.

No reference file is read here. The control points are an inferred model
of the original integer samples. The original editor, channel names and
uses are unknown. For each interval [x0, x1], the exact rational line
between the two endpoints must have floor equal to every intermediate
sample. Among exact fits these use the fewest such integer segments.
Ties favor more evenly spaced knots. metadata.table_records verifies all
1,280 expanded values before linking.
"""

import struct
from itertools import pairwise

CURVES = (
    (
        (0, 0),
        (19, 0),
        (40, 3),
        (48, 4),
        (60, 8),
        (70, 15),
        (86, 41),
        (98, 73),
        (111, 116),
        (127, 151),
        (151, 172),
        (171, 181),
        (203, 191),
        (219, 195),
        (235, 197),
        (255, 197),
    ),
    (
        (0, 0),
        (44, 0),
        (61, 2),
        (73, 6),
        (83, 13),
        (92, 19),
        (93, 19),
        (94, 21),
        (96, 24),
        (110, 43),
        (124, 63),
        (141, 82),
        (158, 99),
        (164, 104),
        (174, 112),
        (191, 122),
        (205, 127),
        (219, 129),
        (255, 129),
    ),
    (
        (0, 0),
        (50, 0),
        (73, 2),
        (97, 9),
        (127, 21),
        (140, 26),
        (156, 34),
        (174, 46),
        (188, 53),
        (205, 60),
        (218, 62),
        (237, 63),
        (255, 63),
    ),
    (
        (0, 0),
        (20, 0),
        (42, 6),
        (58, 16),
        (69, 34),
        (83, 55),
        (85, 57),
        (89, 69),
        (101, 103),
        (113, 145),
        (131, 202),
        (150, 231),
        (167, 243),
        (180, 249),
        (197, 252),
        (213, 254),
        (225, 255),
        (255, 255),
    ),
    (
        (0, 197),
        (23, 194),
        (43, 189),
        (67, 180),
        (121, 156),
        (134, 148),
        (151, 135),
        (166, 119),
        (169, 115),
        (180, 99),
        (193, 69),
        (207, 41),
        (222, 22),
        (240, 13),
        (243, 11),
        (246, 11),
        (255, 9),
    ),
)


def interpolate(points):
    if points[0][0] != 0 or points[-1][0] != 255:
        raise ValueError("Missing endpoint")
    for (start, low), (end, high) in pairwise(points):
        if end <= start or not (0 <= low <= 255 and 0 <= high <= 255):
            raise ValueError("Invalid curve")
        for x in range(start, end):
            yield ((end - x) * low + (x - start) * high) // (end - start)
    yield points[-1][1]


def lookup_tables():
    for i, points in enumerate(CURVES):
        yield f"_curve{i}", 0x7420D8 + 1024 * i, struct.pack("<256i", *interpolate(points))
