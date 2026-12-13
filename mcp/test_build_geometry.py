"""Offline tests for construction geometry."""

import unittest

from build_geometry import Anchor, measure_between, projected_clear_width


class AnchorTests(unittest.TestCase):
    def assertPointAlmostEqual(self, actual, expected):
        self.assertEqual(len(actual), 3)
        for component, target in zip(actual, expected):
            self.assertAlmostEqual(component, target)

    def test_positive_yaw_rotates_local_x_toward_world_y_and_preserves_up(self):
        anchor = Anchor((10, 20, 30), yaw_degrees=90)
        self.assertPointAlmostEqual(anchor.local_to_world((2, 3, 4)), (7, 22, 34))

    def test_inverse_recovers_unsnapped_xyz_at_non_cardinal_yaw(self):
        anchor = Anchor((12, -9, 0.25), yaw_degrees=-37)
        local = (1.25, -5.125, -7.5)
        self.assertPointAlmostEqual(anchor.world_to_local(anchor.local_to_world(local)), local)
        world = (-3.75, 4.5, 65)
        self.assertPointAlmostEqual(anchor.local_to_world(anchor.world_to_local(world)), world)

    def test_rejects_malformed_and_nonfinite_coordinates_or_yaw(self):
        for origin in [(0, 0), (0, 0, 0, 0), (0, 0, True), (0, float('inf'), 0), '000']:
            with self.subTest(origin=origin), self.assertRaises(ValueError):
                Anchor(origin)
        for yaw in [float('nan'), '90', False]:
            with self.subTest(yaw=yaw), self.assertRaises(ValueError):
                Anchor((0, 0, 0), yaw_degrees=yaw)
        anchor = Anchor([0, 0, 0])
        for transform in (anchor.local_to_world, anchor.world_to_local):
            with self.assertRaises(ValueError):
                transform((0, 0, float('nan')))

    def test_grid_snaps_all_local_axes_with_ties_away_from_anchor(self):
        anchor = Anchor((10, 20, 30), yaw_degrees=90)
        self.assertEqual(anchor.snap_local((0.75, -0.75, 0.26), 0.5), (1, -1, 0.5))
        self.assertEqual(anchor.snap_local((0.24, -0.24, 0.25), 0.5), (0, 0, 0.5))

    def test_world_snap_uses_rotated_grid_relative_to_anchor(self):
        anchor = Anchor((10.125, 20.25, 30.375), yaw_degrees=45)
        world = anchor.local_to_world((0.91, 0.13, 0.62))
        self.assertPointAlmostEqual(anchor.snap_world(world, 0.5),
                                    (10.832106781186548, 20.957106781186548, 30.875))

    def test_yaw_snap_returns_new_anchor_with_original_origin(self):
        anchor = Anchor((1, 2, 3), yaw_degrees=-22.5)
        snapped = anchor.with_snapped_yaw(45)
        self.assertEqual(snapped.origin, anchor.origin)
        self.assertEqual(snapped.yaw_degrees, -45)
        self.assertEqual(anchor.yaw_degrees, -22.5)

    def test_snap_rejects_nonpositive_invalid_or_unrepresentable_steps(self):
        anchor = Anchor((0, 0, 0), yaw_degrees=45)
        for step in (0, -0.5, True, '1', float('nan'), float('inf'), 5e-324):
            with self.subTest(step=step):
                with self.assertRaises(ValueError):
                    anchor.snap_local((4, 5, 6), step)
                with self.assertRaises(ValueError):
                    anchor.with_snapped_yaw(step)


class PointMeasurementTests(unittest.TestCase):
    def test_measurement_reports_directed_deltas_and_unsigned_distances(self):
        start, end = [11, -7, 42], (14, -3, 30)
        measurement = measure_between(start, end)
        self.assertEqual(measurement.delta, (3, 4, -12))
        self.assertEqual(measurement.horizontal_distance, 5)
        self.assertEqual(measurement.distance, 13)
        reverse = measure_between(end, start)
        self.assertEqual(reverse.delta, (-3, -4, 12))
        self.assertEqual(reverse.distance, measurement.distance)

    def test_coincident_points_measure_zero(self):
        measurement = measure_between((10, 4, -7), (10, 4, -7))
        self.assertEqual(measurement.delta, (0, 0, 0))
        self.assertEqual(measurement.distance, 0)
        self.assertEqual(measurement.horizontal_distance, 0)

    def test_measurement_rejects_nonfinite_inputs_or_results(self):
        for start, end in [((0, 1), (0, 1, 2)),
                           ((0, 0, float('inf')), (0, 0, 0)),
                           ((-1e308, 0, 0), (1e308, 0, 0)),
                           ((0, 0, 0), (1.1e308, 1.1e308, 1.1e308))]:
            with self.subTest(start=start, end=end), self.assertRaises(ValueError):
                measure_between(start, end)


class ProjectedClearWidthTests(unittest.TestCase):
    def test_width_uses_nearest_projected_boundaries_along_normalized_3d_axis(self):
        # Along unit (2, 1, 2)/3, start has projections 0 and 3;
        # end has projections 12 and 9. Orthogonal offsets do not matter.
        start = [(0, 0, 0), (3, -1, 2)]
        end = [(8, 4, 8), (6, 3, 6)]
        self.assertAlmostEqual(projected_clear_width(start, iter(end), (6, 3, 6)), 6)
        self.assertAlmostEqual(projected_clear_width(end, start, (-2, -1, -2)), 6)

    def test_overlap_or_touch_in_projection_yields_zero_not_collision_evidence(self):
        start = [(0, 0, 0), (2, 0, 0)]
        for boundary_x in (1, 2):
            with self.subTest(boundary_x=boundary_x):
                end = [(boundary_x, 100, 100), (3, 100, 100)]
                self.assertEqual(projected_clear_width(start, end, (1, 0, 0)), 0)

    def test_axis_magnitude_does_not_change_width_even_at_float_extremes(self):
        start, end = [(0, 0, 9)], [(0, 0, 12)]
        for scale in (5e-324, 1, 1e308):
            with self.subTest(scale=scale):
                self.assertEqual(projected_clear_width(start, end, (0, 0, scale)), 3)

    def test_rejects_empty_boundaries_bad_points_or_invalid_axis(self):
        a = [(0, 0, 0)]
        b = [(2, 0, 0)]
        axis = (1, 0, 0)
        for args in [(a, b, (0, 0, 0)), (a, b, (0, float('nan'), 0)),
                     ([], b, axis), (a, iter(()), axis), (a, None, axis),
                     (a, [(1, 0)], axis), (a, [(float('inf'), 0, 0)], axis)]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                projected_clear_width(*args)
