import json
import unittest
from dataclasses import replace
from typing import Any

import test_start_replay as replay


class TestStartReplayTest(unittest.TestCase):
    def test_preset_has_a_deterministic_versioned_round_trip(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        encoded = ('{"heading":90.0,"noclip":false,"scene_version":"deck-r3",'
                   '"version":1,"xyz":[1.0,2.0,3.0]}')
        self.assertEqual(preset.to_json(), encoded)
        self.assertEqual(replay.StartPreset.from_json(encoded).to_json(), encoded)
        self.assertEqual(replay.StartPreset((1.0, 2.0, 3.0), 90.0, 'deck-r3').to_json(), encoded)

    def test_preset_rejects_bad_schema_revisions_and_noclip(self):
        preset = replay.StartPreset((-0.0, 0, 0), 0, 'deck-r3')
        self.assertEqual(preset.to_json(), replay.StartPreset((0, 0, 0), -0.0, 'deck-r3').to_json())
        encoded = preset.to_json()
        valid = json.loads(encoded)
        for bad in (dict(valid, version=2), dict(valid, version=True), dict(valid, noclip=True),
                    dict(valid, noclip=0), dict(valid, xyz=[True, 2, 3]),
                    dict(valid, xyz=[1, 2]), dict(valid, xyz=[float('nan'), 2, 3]),
                    dict(valid, heading=360), dict(valid, heading=-1),
                    dict(valid, scene_version=' '), dict(valid, extra=0),
                    {key: value for key, value in valid.items() if key != 'noclip'}):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                replay.StartPreset.from_json(json.dumps(bad))
        with self.assertRaisesRegex(ValueError, 'duplicate key'):
            replay.StartPreset.from_json(encoded.replace('"version":1', '"version":1,"version":1'))

    def test_prepare_returns_only_a_pose_comparison(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        same = replay.StartTelemetry(10, (1, 2, 3), 90, 'deck-r3', False)
        different = replay.StartTelemetry(10, (1, 2, 3), 91, 'deck-r3', False)
        self.assertFalse(replay.prepare_start(preset, same).requires_reposition)
        preparation = replay.prepare_start(preset, different)
        self.assertTrue(preparation.requires_reposition)
        self.assertEqual(preparation.preset, preset)
        self.assertEqual(preparation.baseline, different)
        self.assertFalse(hasattr(preparation, 'evidence_started_at'))

    def test_prepare_rejects_missing_invalid_or_incompatible_telemetry(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        valid: dict[str, Any] = dict(timestamp=10, xyz=(1, 2, 3), heading=90, scene_version='deck-r3', noclip=False)
        for field in valid:
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, 'missing_telemetry'):
                replay.prepare_start(preset, replay.StartTelemetry(**dict(valid, **{field: None})))
        for updates, error in (({'timestamp': float('inf')}, 'invalid_telemetry'),
                               ({'xyz': (1, 2, True)}, 'invalid_telemetry'),
                               ({'heading': 360}, 'invalid_telemetry'),
                               ({'noclip': 0}, 'invalid_telemetry'),
                               ({'noclip': True}, 'noclip_enabled'),
                               ({'scene_version': 'Deck-r3'}, 'scene_version_mismatch')):
            with self.subTest(updates=updates), self.assertRaisesRegex(ValueError, error):
                replay.prepare_start(preset, replay.StartTelemetry(**dict(valid, **updates)))
        with self.assertRaisesRegex(ValueError, 'missing_telemetry'):
            replay.prepare_start(preset, None)

    def test_verify_opens_evidence_at_a_fresh_readback_without_setup(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        baseline = replay.StartTelemetry(10, (1, 2, 3), 90, 'deck-r3', False)
        prepared = replay.prepare_start(preset, baseline)
        observed = replace(baseline, timestamp=12)
        verified = replay.verify_start(prepared, observed, reposition_count=0)
        self.assertEqual(verified.evidence_started_at, 12)
        self.assertEqual(verified.evidence_start, observed)
        self.assertEqual(verified.setup_repositions, ())
        self.assertEqual(verified, replay.verify_start(prepared, observed, reposition_count=0))

    def test_verify_records_setup_repositions_separately_even_if_start_already_matched(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        observed = replay.StartTelemetry(13, (1, 2, 3), 90, 'deck-r3', False)
        receipts = (replay.SetupReposition(11, (3, 3, 3), 0),
                    replay.SetupReposition(12, (1, 2, 3), 90))
        for xyz in ((1, 2, 3), (0, 0, 0)):
            with self.subTest(xyz=xyz):
                prepared = replay.prepare_start(preset, replace(observed, timestamp=10, xyz=xyz))
                verified = replay.verify_start(prepared, observed, reposition_count=2, repositions=receipts)
                self.assertEqual(verified.setup_repositions, receipts)
                self.assertEqual(verified.evidence_started_at, 13)
                self.assertEqual(verified.evidence_start.xyz, preset.xyz)

    def test_verify_rejects_bad_readback(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        baseline = replay.StartTelemetry(10, (1, 2, 3), 90, 'deck-r3', False)
        prepared = replay.prepare_start(preset, baseline)
        observed = replace(baseline, timestamp=12)
        for bad, reason in ((None, 'missing_telemetry'),
                            (replace(observed, noclip=None), 'missing_telemetry'),
                            (replace(observed, noclip=True), 'noclip_enabled'),
                            (replace(observed, scene_version='deck-r4'), 'scene_version_mismatch'),
                            (baseline, 'stale_telemetry'),
                            (replace(observed, timestamp=9), 'stale_telemetry'),
                            (replace(observed, xyz=(1, 2, 4)), 'pose_mismatch'),
                            (replace(observed, heading=89), 'pose_mismatch')):
            with self.subTest(bad=bad), self.assertRaisesRegex(replay.PreflightError, reason):
                replay.verify_start(prepared, bad, reposition_count=0)

    def test_verify_rejects_missing_inconsistent_or_out_of_window_setup_records(self):
        preset = replay.StartPreset((1, 2, 3), 90, 'deck-r3')
        observed = replay.StartTelemetry(13, (1, 2, 3), 90, 'deck-r3', False)
        prepared = replay.prepare_start(preset, replace(observed, timestamp=10, heading=30))
        receipt = replay.SetupReposition(12, (1, 2, 3), 90)
        for count, events, reason in (
            (None, (), 'missing_telemetry'),
            (False, (), 'invalid_telemetry'),
            (0, (), 'missing_reposition'),
            (1, (), 'reposition_count_mismatch'),
            (2, (receipt,), 'reposition_count_mismatch'),
            (1, (replace(receipt, timestamp=10),), 'reposition_outside_setup'),
            (1, (replace(receipt, timestamp=13),), 'reposition_outside_setup'),
            (1, (replace(receipt, timestamp=14),), 'reposition_outside_setup'),
            (2, (receipt, replace(receipt, timestamp=11)), 'reposition_outside_setup'),
            (1, (replace(receipt, timestamp=float('nan')),), 'invalid_reposition'),
            (1, (replace(receipt, heading=0),), 'reposition_pose_mismatch'),
        ):
            with self.subTest(count=count, events=events), self.assertRaisesRegex(replay.PreflightError, reason):
                replay.verify_start(prepared, observed, reposition_count=count, repositions=events)
