import json
import unittest
from typing import Any, Callable, cast

import photo_presets as pp
from photo_presets import CameraOrientation, PhotoPreset, Position, TimeOfDay


class PhotoPresetTests(unittest.TestCase):
    def test_v1_json_round_trip(self):
        preset = PhotoPreset(Position(219.32, -256.91, 32.35),
                            CameraOrientation(-15, 170, 2), TimeOfDay(7, 45, 59), 'CLEAR')
        self.assertEqual(json.loads(preset.to_json()), self.wire_v1())
        self.assertEqual(PhotoPreset.from_json(json.dumps(self.wire_v1())), preset)
        self.assertEqual(PhotoPreset.from_json(preset.to_json()), preset)

    def test_numeric_fields_reject_nonfinite_wrong_types_and_out_of_range(self):
        cases: tuple[tuple[Callable[..., object], tuple[Any, ...], str], ...] = (
            (Position, (float('nan'), 0, 0), 'x'),
            (Position, (0, float('inf'), 0), 'y'),
            (Position, (0, 0, -(10 ** 400)), 'z'),
            (Position, (1_000_001, 0, 0), 'x'),
            (Position, (0, False, 0), 'y'),
            (CameraOrientation, (90.01, 0, 0), 'pitch'),
            (CameraOrientation, (0, 180.01, 0), 'yaw'),
            (CameraOrientation, (0, 0, '-180'), 'roll'),
            (TimeOfDay, (24, 0, 0), 'hour'),
            (TimeOfDay, (0, -1, 0), 'minute'),
            (TimeOfDay, (0, 0, 60), 'second'),
            (TimeOfDay, (0, 0, 0.0), 'second'),
        )
        for model, values, field in cases:
            with self.subTest(model=model.__name__, field=field):
                with self.assertRaisesRegex(ValueError, field):
                    cast(Callable[..., object], model)(*values)

    def test_v1_includes_boundary_values(self):
        preset = PhotoPreset(Position(-1_000_000, 1_000_000, 0),
                            CameraOrientation(-90, -180, 180), TimeOfDay(23, 59, 59), 'MOD_CLEAR-2')
        self.assertEqual(PhotoPreset.from_json(preset.to_json()), preset)

    def test_json_rejects_bad_schema_versions_and_values(self):
        base = json.dumps(self.wire_v1())
        for payload in (
            'null', '[1]', '{', '{}',
            base.replace('"version": 1', '"version": 2'),
            base.replace('"version": 1', '"version": true'),
            base.replace('"version": 1', '"version": 1.0'),
            base.replace('"version": 1', '"version": 1, "version": 1'),
            base.replace('"x": 219.32', '"x": 219.32, "x": 219.32'),
            base.replace('"x": 219.32', '"x": 219.32, "extra": 0'),
            base.replace('"x": 219.32, ', ''),
            base.replace('219.32', 'NaN'),
            base.replace('219.32', '1e1000'),
            base.replace('"CLEAR"', '" CLEAR"'),
            base.replace('"CLEAR"', '"' + 'x' * 65 + '"'),
            base.replace('"weather":', '"unknown": 0, "weather":'),
        ):
            with self.subTest(payload=payload):
                with self.assertRaises(ValueError):
                    PhotoPreset.from_json(payload)

    def test_python_constructor_rejects_untyped_nested_state(self):
        with self.assertRaisesRegex(ValueError, 'position'):
            PhotoPreset({'x': 0, 'y': 0, 'z': 0},  # type: ignore[arg-type]
                        CameraOrientation(0, 0, 0), TimeOfDay(0, 0, 0), 'CLEAR')

    @staticmethod
    def wire_v1():
        return {
            'version': 1,
            'position': {'x': 219.32, 'y': -256.91, 'z': 32.35},
            'camera': {'pitch': -15, 'yaw': 170, 'roll': 2},
            'time': {'hour': 7, 'minute': 45, 'second': 59},
            'weather': 'CLEAR',
        }


class ApplyPlanTests(unittest.TestCase):
    def setUp(self):
        self.preset = PhotoPreset(Position(1, 2, 3), CameraOrientation(4, 5, 6),
                                  TimeOfDay(7, 8, 9), 'CLEAR')

    def test_plan_carries_typed_values_in_order_with_camera_last(self):
        fields = frozenset(pp.PresetField)
        plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=fields, readable=fields))
        self.assertEqual([(step.field, step.target) for step in plan.steps], [
            (pp.PresetField.POSITION, self.preset.position),
            (pp.PresetField.TIME, self.preset.time),
            (pp.PresetField.WEATHER, self.preset.weather),
            (pp.PresetField.CAMERA, self.preset.camera),
        ])
        self.assertEqual(plan.unsupported_writes, ())
        self.assertEqual(plan.unverifiable, ())

    def test_missing_camera_adapter_is_explicit(self):
        position, time, weather, camera = (pp.PresetField.POSITION, pp.PresetField.TIME,
                                           pp.PresetField.WEATHER, pp.PresetField.CAMERA)
        fields = frozenset({position, time, weather})
        plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=fields, readable=fields))
        self.assertEqual(tuple(step.field for step in plan.steps), (position, time, weather))
        self.assertEqual(plan.unsupported_writes, (camera,))
        self.assertEqual(plan.unverifiable, (camera,))

    def test_read_and_write_capabilities_are_independent(self):
        field = pp.PresetField.CAMERA
        caps = pp.Capabilities(writable=frozenset({field}), readable=frozenset({pp.PresetField.TIME}))
        plan = pp.build_apply_plan(self.preset, caps)
        self.assertEqual(tuple(step.field for step in plan.steps), (field,))
        self.assertIn(field, plan.unverifiable)
        self.assertIn(pp.PresetField.TIME, plan.unsupported_writes)
        self.assertNotIn(pp.PresetField.TIME, plan.unverifiable)

    def test_empty_capabilities_produce_no_steps(self):
        plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=frozenset(), readable=frozenset()))
        self.assertEqual(plan.steps, ())
        self.assertEqual(set(plan.unsupported_writes), set(pp.PresetField))
        self.assertEqual(set(plan.unverifiable), set(pp.PresetField))

    def test_invalid_capability_names_are_not_silently_ignored(self):
        with self.assertRaisesRegex(ValueError, 'writable'):
            pp.Capabilities(writable=frozenset({'camrea'}), readable=frozenset())  # type: ignore[arg-type]


class ReadbackTests(unittest.TestCase):
    def setUp(self):
        self.preset = PhotoPreset(Position(1, 2, 3), CameraOrientation(4, 179.9, -179.9),
                                  TimeOfDay(23, 59, 59), 'CLEAR')
        self.fields = frozenset(pp.PresetField)
        self.plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=self.fields, readable=self.fields))

    def test_match_allows_position_drift_angle_wrap_and_midnight(self):
        observed = pp.PhotoReadback(position=Position(1.05, 2, 3),
                                    camera=CameraOrientation(4.1, -179.9, 179.9),
                                    time=TimeOfDay(0, 0, 0), weather='CLEAR')
        result = pp.compare_readback(self.plan, observed)
        self.assertTrue(result.full_match)
        self.assertEqual(self.statuses(result), {field: pp.ReadbackStatus.MATCH for field in self.fields})

    def test_drift_beyond_tolerance_and_weather_case_are_mismatches(self):
        observed = pp.PhotoReadback(position=Position(1.08, 2.08, 3),
                                    camera=CameraOrientation(4.6, 179.9, -179.9),
                                    time=TimeOfDay(0, 0, 2), weather='clear')
        result = pp.compare_readback(self.plan, observed)
        self.assertFalse(result.full_match)
        self.assertEqual(self.statuses(result), {field: pp.ReadbackStatus.MISMATCH for field in self.fields})

    def test_explicit_tolerances_are_inclusive(self):
        observed = pp.PhotoReadback(position=Position(1.25, 2, 3), camera=CameraOrientation(4.25, 179.9, -179.9),
                                    time=TimeOfDay(0, 0, 1), weather='CLEAR')
        tolerances = pp.ReadbackTolerances(position=0.25, orientation=0.25, time=2)
        self.assertTrue(pp.compare_readback(self.plan, observed, tolerances=tolerances).full_match)

    def test_missing_and_unsupported_readback_are_distinct(self):
        fields = self.fields - {pp.PresetField.CAMERA}
        plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=fields, readable=fields))
        result = pp.compare_readback(plan, pp.PhotoReadback(position=self.preset.position,
                                                            camera=self.preset.camera, weather='CLEAR'))
        self.assertFalse(result.full_match)
        self.assertEqual(self.statuses(result), {
            pp.PresetField.POSITION: pp.ReadbackStatus.MATCH,
            pp.PresetField.TIME: pp.ReadbackStatus.MISSING,
            pp.PresetField.WEATHER: pp.ReadbackStatus.MATCH,
            pp.PresetField.CAMERA: pp.ReadbackStatus.UNSUPPORTED,
        })

    def test_matching_read_only_camera_does_not_make_full_match(self):
        fields = self.fields - {pp.PresetField.CAMERA}
        plan = pp.build_apply_plan(self.preset, pp.Capabilities(writable=fields, readable=self.fields))
        result = pp.compare_readback(plan, pp.PhotoReadback(self.preset.position, self.preset.camera,
                                                            self.preset.time, self.preset.weather))
        self.assertEqual(self.statuses(result)[pp.PresetField.CAMERA], pp.ReadbackStatus.MATCH)
        self.assertFalse(result.full_match)

    def test_invalid_tolerances_are_rejected(self):
        for field, value in (('position', float('nan')), ('orientation', float('inf')), ('time', -1)):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, field):
                pp.ReadbackTolerances(**{field: value})

    def test_untyped_readback_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'camera'):
            pp.PhotoReadback(camera=[0, 0, 0])  # type: ignore[arg-type]

    @staticmethod
    def statuses(result: pp.ReadbackReport) -> dict[pp.PresetField, pp.ReadbackStatus]:
        return {check.field: check.status for check in result.checks}
